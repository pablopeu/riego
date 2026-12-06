#include "network_config.h"

bool NetworkConfig::isAdmin(int64_t sender) const {
    for (const auto id : users) {
        if (id > 0) return id == sender;
    }
    return false;
}

AddUserResult NetworkConfig::addUser(int64_t sender, int64_t id) {
    if (!isAdmin(sender)) return AddUserResult::NotAdmin;
    if (id <= 0) return AddUserResult::InvalidId;
    if (authorized(true, id, users)) return AddUserResult::AlreadyAuthorized;

    size_t count = 0;
    for (const auto user : users) {
        if (user > 0) users[count++] = user;
    }
    if (count == MaxUsers) return AddUserResult::Full;
    users[count++] = id;
    while (count < MaxUsers) users[count++] = 0;
    return AddUserResult::Added;
}
