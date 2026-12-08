#pragma once

#include <Arduino.h>

class RelayDriver {
public:
    void begin();
    void setPump(bool enabled);
    void setFan(bool enabled);
    void setLed(bool enabled);

    bool pumpOn() const { return pumpOn_; }
    bool fanOn() const { return fanOn_; }
    bool ledOn() const { return ledOn_; }

private:
    bool pumpOn_ = false;
    bool fanOn_ = false;
    bool ledOn_ = false;

    void writeRelay(int pin, bool enabled);
};
