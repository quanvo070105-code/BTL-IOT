#include "services/tinyml_service.h"

#include <Arduino.h>
#include <math.h>
#include <new>

#include "common/app_config.h"
#include "protocol.h"

#if GH_ENABLE_TINYML
#include "model/model_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"
#endif

#if GH_ENABLE_TINYML
namespace {
alignas(16) static uint8_t gTensorArena[GH_TINYML_TENSOR_ARENA_BYTES];
static tflite::MicroMutableOpResolver<2> gOpResolver;
static tflite::MicroInterpreter* gInterpreter = nullptr;
static TfLiteTensor* gInput = nullptr;
static TfLiteTensor* gOutput = nullptr;
alignas(tflite::MicroInterpreter) static uint8_t gInterpreterStorage[sizeof(tflite::MicroInterpreter)];
}
#endif

void TinyMlService::begin() {
#if GH_ENABLE_TINYML
    const tflite::Model* model = tflite::GetModel(g_trend_model);
    if (model == nullptr || model->version() != TFLITE_SCHEMA_VERSION) {
        Serial.println("# TinyML ERROR: invalid model or schema version mismatch");
        modelReady_ = false;
        return;
    }

    if (gOpResolver.AddFullyConnected() != kTfLiteOk ||
        gOpResolver.AddSoftmax() != kTfLiteOk) {
        Serial.println("# TinyML ERROR: failed to register model operators");
        modelReady_ = false;
        return;
    }

    gInterpreter = new (gInterpreterStorage) tflite::MicroInterpreter(
        model, gOpResolver, gTensorArena, sizeof(gTensorArena));

    if (gInterpreter->AllocateTensors() != kTfLiteOk) {
        Serial.println("# TinyML ERROR: AllocateTensors failed; increase tensor arena if needed");
        gInterpreter = nullptr;
        modelReady_ = false;
        return;
    }

    gInput = gInterpreter->input(0);
    gOutput = gInterpreter->output(0);
    if (gInput == nullptr || gOutput == nullptr ||
        gInput->type != kTfLiteInt8 || gOutput->type != kTfLiteInt8 ||
        gInput->bytes != TREND_N_INPUT || gOutput->bytes != TREND_N_CLASS ||
        TREND_IN_SCALE <= 0.0f || TREND_OUT_SCALE <= 0.0f) {
        Serial.println("# TinyML ERROR: input/output tensor shape or quantization mismatch");
        gInterpreter = nullptr;
        gInput = nullptr;
        gOutput = nullptr;
        modelReady_ = false;
        return;
    }

    modelReady_ = true;
    Serial.printf("# TinyML ready: input=%u int8, output=%u int8, model=%u bytes\n",
                  static_cast<unsigned>(gInput->bytes),
                  static_cast<unsigned>(gOutput->bytes),
                  static_cast<unsigned>(g_trend_model_len));
#else
    modelReady_ = false;
    Serial.println("# TinyML disabled by GH_ENABLE_TINYML");
#endif
}

void TinyMlService::resetHistory() {
    historyCount_ = 0;
    nextIndex_ = 0;
    bucketActive_ = false;
    bucketStartMs_ = 0;
    bucketCount_ = 0;
    bucketTemperatureSum_ = 0.0f;
    bucketHumiditySum_ = 0.0f;
    bucketLightSum_ = 0;
    result_.label = AI_NOT_READY;
    result_.confidencePercent = 0;
}

void TinyMlService::appendMinute(const MinuteSample& sample) {
    history_[nextIndex_] = sample;
    nextIndex_ = static_cast<uint8_t>((nextIndex_ + 1U) % kHistoryWindow);
    if (historyCount_ < kHistoryWindow) ++historyCount_;
    if (historyCount_ == kHistoryWindow) runInference();
}

void TinyMlService::seedSimulationHistory(
    const SensorData& current,
    float temperatureSlopePerMinute
) {
    resetHistory();
    for (uint8_t i = 0; i < kHistoryWindow; ++i) {
        const int minutesFromNow = static_cast<int>(i) - (kHistoryWindow - 1);
        MinuteSample sample = {};
        sample.temperatureC = current.temperatureC +
            static_cast<float>(minutesFromNow) * temperatureSlopePerMinute;
        sample.humidityPercent = current.humidityPercent;
        sample.lightPercent = current.lightPercent;
        appendMinute(sample);
    }
    if (isReady()) {
        Serial.println("# TinyML history primed with 15 synthetic 1-minute samples (SIM only)");
    }
}

void TinyMlService::observe(const SensorData& sample) {
    if (!modelReady_) return;

    const uint32_t now = millis();
    if (!bucketActive_) {
        bucketActive_ = true;
        bucketStartMs_ = now;
        bucketCount_ = 0;
        bucketTemperatureSum_ = 0.0f;
        bucketHumiditySum_ = 0.0f;
        bucketLightSum_ = 0;
    }

    bucketTemperatureSum_ += sample.temperatureC;
    bucketHumiditySum_ += sample.humidityPercent;
    bucketLightSum_ += sample.lightPercent;
    ++bucketCount_;

    if (static_cast<uint32_t>(now - bucketStartMs_) < GH_TINYML_MINUTE_MS) return;

    MinuteSample minute = {};
    const float divisor = bucketCount_ > 0 ? static_cast<float>(bucketCount_) : 1.0f;
    minute.temperatureC = bucketTemperatureSum_ / divisor;
    minute.humidityPercent = bucketHumiditySum_ / divisor;
    minute.lightPercent = static_cast<uint8_t>(bucketLightSum_ / bucketCount_);
    appendMinute(minute);

    bucketStartMs_ = now;
    bucketCount_ = 0;
    bucketTemperatureSum_ = 0.0f;
    bucketHumiditySum_ = 0.0f;
    bucketLightSum_ = 0;
}

void TinyMlService::runInference() {
#if GH_ENABLE_TINYML
    if (!modelReady_ || gInterpreter == nullptr || gInput == nullptr || gOutput == nullptr) {
        result_.label = AI_NOT_READY;
        result_.confidencePercent = 0;
        return;
    }

    // Reconstruct chronological order (oldest -> newest) from the circular buffer.
    float features[TREND_N_INPUT] = {};
    const uint8_t oldest = nextIndex_; // buffer is full; next slot is oldest
    const uint8_t newest = static_cast<uint8_t>((nextIndex_ + TREND_WINDOW - 1U) % TREND_WINDOW);
    const float currentTemperature = history_[newest].temperatureC;
    const float currentHumidity = history_[newest].humidityPercent;

    for (uint8_t i = 0; i < TREND_WINDOW; ++i) {
        const uint8_t index = static_cast<uint8_t>((oldest + i) % TREND_WINDOW);
        features[i] = history_[index].temperatureC - currentTemperature;
        features[TREND_WINDOW + i] = history_[index].humidityPercent - currentHumidity;
        features[2U * TREND_WINDOW + i] = history_[index].lightPercent / 100.0f;
    }

    for (uint8_t i = 0; i < TREND_N_INPUT; ++i) {
        const float normalized = (features[i] - TREND_MEAN[i]) / TREND_STD[i];
        const int32_t quantized = static_cast<int32_t>(lroundf(
            normalized / TREND_IN_SCALE)) + TREND_IN_ZERO;
        const int32_t clipped = quantized < -128 ? -128 : (quantized > 127 ? 127 : quantized);
        gInput->data.int8[i] = static_cast<int8_t>(clipped);
    }

    const uint32_t startUs = micros();
    if (gInterpreter->Invoke() != kTfLiteOk) {
        result_.label = AI_NOT_READY;
        result_.confidencePercent = 0;
        Serial.println("# TinyML ERROR: Invoke failed");
        return;
    }
    const uint32_t inferenceUs = micros() - startUs;

    uint8_t bestIndex = 0;
    float bestProbability = -1.0f;
    for (uint8_t i = 0; i < TREND_N_CLASS; ++i) {
        const float probability =
            (static_cast<int32_t>(gOutput->data.int8[i]) - TREND_OUT_ZERO) * TREND_OUT_SCALE;
        if (probability > bestProbability) {
            bestProbability = probability;
            bestIndex = i;
        }
    }

    int confidence = static_cast<int>(lroundf(bestProbability * 100.0f));
    if (confidence < 0) confidence = 0;
    if (confidence > 100) confidence = 100;

    result_.label = bestIndex; // 0 cooling, 1 stable, 2 warming
    result_.confidencePercent = static_cast<uint8_t>(confidence);
    Serial.printf("# TinyML: %s (%u%%), inference=%lu us\n",
                  TREND_LABELS[bestIndex],
                  static_cast<unsigned>(result_.confidencePercent),
                  static_cast<unsigned long>(inferenceUs));
#endif
}
