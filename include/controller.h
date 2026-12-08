#pragma once

#include <cstdint>

constexpr int64_t InvalidTime = -1;
constexpr int64_t DaySeconds = 86400;
constexpr int16_t BuenosAiresMinutes = -180;
constexpr int64_t BuenosAiresOffset = BuenosAiresMinutes * 60;
constexpr int64_t EarliestUtc = 1704067200; // 2024-01-01
constexpr int64_t LatestUtc = 2145916799; // Límite elegido para time_t de 32 bits.

struct Schedule {
    uint32_t lastDay = 0; // Día local desde 1970. Protege también ante retrocesos del RTC.
    uint16_t minute = 390;
    uint8_t zone1 = 12;
    uint8_t zone2 = 8;
    uint8_t enabled = 0;
    uint8_t days = 0x7f; // Bit 0: lunes. Bit 6: domingo.
    int16_t offset = BuenosAiresMinutes;
};

enum class Phase : uint8_t { Idle, Zone1, Gap, Zone2 };
enum class Cycle { None, Automatic, Manual };
struct ResumePoint {
    int64_t savedUtc = InvalidTime;
    uint32_t remainingMs = 0;
    Phase phase = Phase::Idle;
    uint8_t zone2Minutes = 0;
    uint8_t reserved[2]{};
};

enum class Result : uint8_t { Ok, Busy, StorageError, Invalid, ClockError };
enum class Action : uint8_t { Status, Program, Enable, Pause, Manual, Stop, Offset, Sync };
struct Command {
    Action action = Action::Status;
    int64_t value = 0;
    uint8_t first = 0;
    uint8_t second = 0;
    uint8_t days = 0;
};

bool validSchedule(const Schedule &schedule);
bool validUtc(int64_t utc);
bool validOffset(int64_t offset);

class Controller {
public:
    using Save = bool (*)(const Schedule &, const ResumePoint &);
    using Outputs = void (*)(uint8_t zone);

    Controller(Schedule initial, Save save, Outputs outputs, ResumePoint resume = {});
    bool restore(uint32_t now, int64_t utc, bool powerReset);
    Cycle tick(uint32_t now, int64_t utc, bool corrected = false);
    Result apply(Command command, uint32_t now, int64_t utc);
    bool clearCheckpoint();
    const Schedule &schedule() const { return schedule_; }
    Phase phase() const { return phase_; }
    int64_t nextTurn() const { return nextTurn_; }
    bool storageError() const { return storageError_; }
    uint32_t remaining(uint32_t now) const;

private:
    void plan(int64_t utc);
    bool persist(const Schedule &candidate, const ResumePoint &progress);
    bool checkpoint(Phase phase, uint32_t now, int64_t utc, uint32_t duration);
    void enter(Phase phase, uint32_t now, uint32_t duration = 0);

    Schedule schedule_;
    ResumePoint resume_;
    Save save_;
    Outputs outputs_;
    Phase phase_ = Phase::Idle;
    Cycle cycle_ = Cycle::None;
    uint32_t deadline_ = 0;
    uint32_t lastCheckpoint_ = 0;
    uint8_t followingMinutes_ = 0;
    int64_t nextTurn_ = InvalidTime;
    bool storageError_ = false;
};
