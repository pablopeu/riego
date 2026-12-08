#pragma once

#include <cstddef>
#include "controller.h"

struct StoredProgram {
    uint32_t schema = 2;
    uint32_t firmwareId;
    ResumePoint resume;
    Schedule schedule;
};

bool decodeProgram(const void *blob, size_t length, bool legacy, uint32_t firmwareId,
                   Schedule &schedule, ResumePoint &resume);
