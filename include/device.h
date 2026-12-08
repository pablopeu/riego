#pragma once

#include <atomic>
#include "controller.h"

struct Status {
    Schedule schedule;
    Phase phase;
    int64_t utc;
    int64_t next;
    uint32_t remainingSeconds;
    uint64_t uptimeSeconds;
    const char *rtcReason;
    bool storageError;
};

extern std::atomic<uint32_t> recoveryRequests;

// Llamado solo por la tarea web. Las solicitudes tienen un límite antes de ejecutarse.
bool exchange(Command command, Status &status, Result &result);
void networkTask(void *);
