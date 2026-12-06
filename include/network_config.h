#pragma once

#include "controller.h"

struct NetworkConfig {
    char ssid[33]{};
    char password[65]{};
    char token[129]{};
    int64_t users[MaxUsers]{};

    bool needsSetup() const { return !ssid[0] && !token[0]; }
};
