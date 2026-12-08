#pragma once

#include "controller.h"

class Clock {
public:
    void begin();
    bool update(uint32_t now);
    bool set(int64_t epoch, uint32_t now);
    int64_t utc() const { return utc_; }
    const char *reason() const { return reason_; }

private:
    int64_t read();
    int64_t utc_ = InvalidTime;
    int64_t lastObserved_ = InvalidTime;
    uint32_t lastRead_ = 0;
    uint32_t lastChange_ = 0;
    const char *reason_ = "Sin lectura";
};
