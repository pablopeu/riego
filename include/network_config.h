#pragma once

#include "controller.h"

enum class AddUserResult { Added, NotAdmin, InvalidId, AlreadyAuthorized, Full };

struct NetworkConfig {
    char ssid[33]{};
    char password[65]{};
    char token[129]{};
    int64_t users[MaxUsers]{};

    bool needsSetup() const { return !ssid[0] && !token[0]; }
    bool isAdmin(int64_t sender) const;
    AddUserResult addUser(int64_t sender, int64_t id);
};
