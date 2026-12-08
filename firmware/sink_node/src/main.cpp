#include <Arduino.h>

#include "app/app_controller.h"

void setup() {
    if (!AppController::begin()) {
        // A failed application-level allocation/task creation is fatal.
        while (true) {
            delay(1000);
        }
    }
}

void loop() {
    AppController::update();
}


// #include <Arduino.h>

// void setup() {
//     Serial.begin(115200);

//     delay(500);

//     Serial.println();
//     Serial.println("========================");
//     Serial.println(" NEW SINK PROJECT START ");
//     Serial.println("========================");
// }

// void loop() {
//     static uint32_t lastPrint = 0;

//     if (millis() - lastPrint >= 1000) {
//         lastPrint = millis();

//         Serial.printf(
//             "Heartbeat: %lu ms\n",
//             static_cast<unsigned long>(millis())
//         );
//     }

//     delay(10);
// }
