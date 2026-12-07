#pragma once

#include <cstdint>

class RecoveryButton {
public:
    bool update(bool pressed, uint32_t now) {
        if (pressed != rawPressed_) {
            rawPressed_ = pressed;
            changedAt_ = now;
        }
        if (now - changedAt_ < 35) return false;
        if (rawPressed_ != pressed_) {
            pressed_ = rawPressed_;
            pressedAt_ = changedAt_;
            triggered_ = false;
        }
        if (!pressed_ || triggered_ || now - pressedAt_ < 5000) return false;
        triggered_ = true;
        return true;
    }

private:
    bool rawPressed_ = false;
    bool pressed_ = false;
    bool triggered_ = false;
    uint32_t changedAt_ = 0;
    uint32_t pressedAt_ = 0;
};
