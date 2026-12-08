#ifndef APP_CONTROLLER_H
#define APP_CONTROLLER_H

namespace AppController {

    // Initializes the application layers and starts the worker tasks.
    bool begin();

    // Called continuously from Arduino loop(). It is the only place where
    // incoming application events are serialized to the Gateway over Serial.
    void update();

    // Stops tasks and releases application/transport resources.
    void shutdown();
}

#endif // APP_CONTROLLER_H
