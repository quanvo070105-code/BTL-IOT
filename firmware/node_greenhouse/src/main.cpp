#include <Arduino.h>
#include "app/app_controller.h"

void setup() {
    if (!AppController::begin()) {
        Serial.println("# FATAL: Greenhouse Node initialization failed");
        while (true) delay(1000);
    }
}

void loop() {
    AppController::update();
}
