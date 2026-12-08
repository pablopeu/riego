#include "program_store.h"

#include <cstring>

namespace {
struct LegacySchedule {
    uint32_t lastDay;
    uint16_t minute;
    uint8_t zone1;
    uint8_t zone2;
    uint8_t enabled;
    uint8_t reserved[3];
};
struct LegacyProgram {
    ResumePoint resume;
    LegacySchedule schedule;
    uint32_t firmwareId;
};
static_assert(sizeof(LegacySchedule) == 12 && sizeof(LegacyProgram) == 32);
}

bool decodeProgram(const void *blob, size_t length, bool legacy, uint32_t firmwareId,
                   Schedule &schedule, ResumePoint &resume) {
    if (legacy) {
        LegacySchedule previous{};
        if (length == sizeof(previous)) {
            std::memcpy(&previous, blob, length);
        } else if (length == sizeof(LegacyProgram)) {
            LegacyProgram wrapped{};
            std::memcpy(&wrapped, blob, length);
            previous = wrapped.schedule;
        } else {
            return false;
        }
        const Schedule migrated{previous.lastDay, previous.minute, previous.zone1,
                                previous.zone2, previous.enabled};
        if (!validSchedule(migrated)) return false;
        schedule = migrated;
        resume = {};
        return true;
    }

    if (length != sizeof(StoredProgram)) return false;
    StoredProgram saved{};
    std::memcpy(&saved, blob, length);
    if (saved.schema != 2 || !validSchedule(saved.schedule)) return false;
    schedule = saved.schedule;
    resume = saved.firmwareId == firmwareId ? saved.resume : ResumePoint{};
    return true;
}
