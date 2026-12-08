#include "controller.h"

namespace {
constexpr uint32_t CheckpointInterval = 10000;
constexpr uint32_t ReservedWatering = CheckpointInterval + 1000;
constexpr int64_t ResumeWindow = 60;

bool validMinutes(unsigned minutes) {
    return minutes >= 1 && minutes <= 60;
}

int64_t localDay(int64_t utc, int16_t offset) {
    return (utc + offset * 60) / DaySeconds;
}

ResumePoint point(Phase phase, int64_t utc, uint32_t duration, uint8_t zone2Minutes) {
    if (utc == InvalidTime) return {};
    // Da por consumido el tramo hasta el próximo guardado, con margen para el bucle de control.
    const uint32_t left = duration > ReservedWatering ? duration - ReservedWatering : 0;
    return {utc, left, phase, static_cast<uint8_t>(phase == Phase::Zone2 ? 0 : zone2Minutes), {}};
}

bool canResume(const Schedule &schedule, const ResumePoint &progress, int64_t utc) {
    if (!schedule.enabled || !schedule.lastDay || progress.savedUtc <= 0 ||
        utc < progress.savedUtc || utc - progress.savedUtc >= ResumeWindow ||
        progress.remainingMs > 60 * 60000UL) return false;
    if (progress.phase == Phase::Zone2) return progress.remainingMs > 0 && progress.zone2Minutes == 0;
    return (progress.phase == Phase::Zone1 || progress.phase == Phase::Gap) &&
           validMinutes(progress.zone2Minutes);
}
}

bool validSchedule(const Schedule &s) {
    return s.minute < 1440 && validMinutes(s.zone1) && validMinutes(s.zone2) &&
           s.enabled <= 1 && s.days <= 0x7f && validOffset(s.offset) && s.lastDay < 50000;
}

bool validUtc(int64_t utc) {
    return utc >= EarliestUtc && utc <= LatestUtc;
}

bool validOffset(int64_t offset) {
    return offset >= -720 && offset <= 840;
}

Controller::Controller(Schedule initial, Save save, Outputs outputs, ResumePoint resume)
    : schedule_(initial), resume_(resume), save_(save), outputs_(outputs) {}

bool Controller::restore(uint32_t now, int64_t utc, bool powerReset) {
    plan(utc);
    if (resume_.phase == Phase::Idle) return false;
    if (!powerReset || !canResume(schedule_, resume_, utc)) {
        persist(schedule_, {});
        return false;
    }
    followingMinutes_ = resume_.zone2Minutes;
    const Phase phase = resume_.phase == Phase::Zone1 && !resume_.remainingMs ? Phase::Gap : resume_.phase;
    const uint32_t duration = phase == Phase::Gap ? 1000 : resume_.remainingMs;
    if (!checkpoint(phase, now, utc, duration)) return false;
    cycle_ = Cycle::Automatic;
    enter(phase, now, duration);
    return true;
}

void Controller::plan(int64_t utc) {
    nextTurn_ = InvalidTime;
    if (!schedule_.enabled || !schedule_.days || utc == InvalidTime) return;
    const int offsetSeconds = schedule_.offset * 60;
    int64_t day = localDay(utc, schedule_.offset);
    const int64_t start = schedule_.minute * 60 - offsetSeconds;
    if (day * DaySeconds + start <= utc) ++day;
    if (day <= schedule_.lastDay) day = static_cast<int64_t>(schedule_.lastDay) + 1;
    for (int i = 0; i < 7; ++i, ++day) {
        const int weekday = (day + 3) % 7; // 1970-01-01 fue jueves.
        if (schedule_.days & (1U << weekday)) {
            const int64_t turn = day * DaySeconds + start;
            if (validUtc(turn)) nextTurn_ = turn;
            return;
        }
    }
}

bool Controller::persist(const Schedule &candidate, const ResumePoint &progress) {
    if (!save_(candidate, progress)) {
        storageError_ = true;
        return false;
    }
    schedule_ = candidate;
    resume_ = progress;
    storageError_ = false;
    return true;
}

bool Controller::checkpoint(Phase phase, uint32_t now, int64_t utc, uint32_t duration) {
    lastCheckpoint_ = now;
    if (utc == InvalidTime && resume_.phase == Phase::Idle) return true;
    if (persist(schedule_, point(phase, utc, duration, followingMinutes_))) return true;
    if (cycle_ == Cycle::Automatic) enter(Phase::Idle, now);
    return false;
}

void Controller::enter(Phase phase, uint32_t now, uint32_t duration) {
    outputs_(phase == Phase::Zone1 ? 1 : phase == Phase::Zone2 ? 2 : 0);
    phase_ = phase;
    if (phase == Phase::Idle) cycle_ = Cycle::None;
    deadline_ = now + duration;
}

uint32_t Controller::remaining(uint32_t now) const {
    if (phase_ == Phase::Idle) return 0;
    int32_t difference = static_cast<int32_t>(deadline_ - now);
    return difference > 0 ? static_cast<uint32_t>(difference) : 0;
}

Cycle Controller::tick(uint32_t now, int64_t utc, bool corrected) {
    Cycle completed = Cycle::None;
    const bool wasBusy = phase_ != Phase::Idle;
    if (wasBusy && remaining(now) == 0) {
        if (phase_ == Phase::Zone1 && followingMinutes_) {
            enter(Phase::Gap, now, 1000);
            checkpoint(Phase::Gap, now, utc, 1000);
        } else if (phase_ == Phase::Gap) {
            const uint32_t duration = followingMinutes_ * 60000UL;
            if (checkpoint(Phase::Zone2, now, utc, duration)) {
                enter(Phase::Zone2, now, duration);
                followingMinutes_ = 0;
            }
        } else {
            completed = cycle_;
            enter(Phase::Idle, now);
            if (completed == Cycle::Automatic && resume_.phase != Phase::Idle) persist(schedule_, {});
        }
    } else if (cycle_ == Cycle::Automatic &&
               (corrected || now - lastCheckpoint_ >= CheckpointInterval ||
                (utc == InvalidTime && resume_.phase != Phase::Idle))) {
        checkpoint(phase_, now, utc, remaining(now));
    }

    if (corrected || utc == InvalidTime || nextTurn_ == InvalidTime) {
        plan(utc);
        return completed;
    }
    if (utc < nextTurn_) return completed;
    const int64_t nextTurn = nextTurn_;
    const bool onTime = utc - nextTurn <= 2;
    plan(utc);
    if (!onTime || wasBusy) return completed;

    Schedule candidate = schedule_;
    candidate.lastDay = static_cast<uint32_t>(localDay(nextTurn, schedule_.offset));
    const uint32_t duration = candidate.zone1 * 60000UL;
    if (!persist(candidate, point(Phase::Zone1, utc, duration, candidate.zone2))) return completed;
    lastCheckpoint_ = now;
    followingMinutes_ = candidate.zone2;
    cycle_ = Cycle::Automatic;
    enter(Phase::Zone1, now, duration);
    return completed;
}

bool Controller::clearCheckpoint() {
    return resume_.phase == Phase::Idle || persist(schedule_, {});
}

Result Controller::apply(Command command, uint32_t now, int64_t utc) {
    Schedule candidate = schedule_;
    switch (command.action) {
        case Action::Pause:
            enter(Phase::Idle, now);
            candidate.enabled = 0;
            schedule_.enabled = 0;
            plan(utc);
            return persist(candidate, {}) ? Result::Ok : Result::StorageError;
        case Action::Stop:
            enter(Phase::Idle, now);
            return clearCheckpoint() ? Result::Ok : Result::StorageError;
        case Action::Enable:
            if (candidate.enabled && !storageError_) return Result::Ok;
            candidate.enabled = 1;
            break;
        case Action::Program:
            if (command.value < 0 || command.value >= 1440 ||
                !validMinutes(command.first) || !validMinutes(command.second) || command.days > 0x7f) {
                return Result::Invalid;
            }
            if (!storageError_ && candidate.minute == command.value && candidate.zone1 == command.first &&
                candidate.zone2 == command.second && candidate.days == command.days) return Result::Ok;
            candidate.minute = command.value;
            candidate.zone1 = command.first;
            candidate.zone2 = command.second;
            candidate.days = command.days;
            break;
        case Action::Offset:
            if (!validOffset(command.value)) return Result::Invalid;
            if (candidate.offset == command.value && !storageError_) return Result::Ok;
            candidate.offset = command.value;
            break;
        case Action::Manual:
            if (command.value != 1 && command.value != 2) return Result::Invalid;
            if (phase_ != Phase::Idle) return Result::Busy;
            followingMinutes_ = 0;
            cycle_ = Cycle::Manual;
            enter(command.value == 1 ? Phase::Zone1 : Phase::Zone2, now,
                  (command.value == 1 ? candidate.zone1 : candidate.zone2) * 60000UL);
            return Result::Ok;
        default:
            return Result::Invalid;
    }
    if (!persist(candidate, cycle_ == Cycle::Automatic ? resume_ : ResumePoint{})) return Result::StorageError;
    plan(utc);
    return Result::Ok;
}
