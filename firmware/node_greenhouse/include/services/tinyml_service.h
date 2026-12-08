#pragma once

#include <stdint.h>
#include "domain/ai_result.h"
#include "domain/sensor_data.h"
#include "protocol.h"

class TinyMlService {
public:
    void begin();
    void resetHistory();
    void seedSimulationHistory(const SensorData& current, float temperatureSlopePerMinute);
    void observe(const SensorData& sample);

    AiResult currentResult() const { return result_; }
    bool isReady() const { return modelReady_ && historyCount_ == kHistoryWindow; }

private:
    static constexpr uint8_t kHistoryWindow = 15;

    struct MinuteSample {
        float temperatureC;
        float humidityPercent;
        uint8_t lightPercent;
    };

    void appendMinute(const MinuteSample& sample);
    void runInference();

    MinuteSample history_[kHistoryWindow] = {};
    uint8_t historyCount_ = 0;
    uint8_t nextIndex_ = 0;
    bool modelReady_ = false;
    AiResult result_ = {AI_NOT_READY, 0};

    bool bucketActive_ = false;
    uint32_t bucketStartMs_ = 0;
    uint32_t bucketCount_ = 0;
    float bucketTemperatureSum_ = 0.0f;
    float bucketHumiditySum_ = 0.0f;
    uint32_t bucketLightSum_ = 0;
};
