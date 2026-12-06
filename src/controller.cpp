#include "controller.h"

#include <cctype>
#include <cstring>
#include <limits>

namespace {
bool validMinutes(unsigned minutes) {
    return minutes >= 1 && minutes <= 60;
}

const char *spaces(const char *text) {
    while (std::isspace(static_cast<unsigned char>(*text))) ++text;
    return text;
}

bool digit(char c) {
    return c >= '0' && c <= '9';
}

int number(const char *&text) {
    if (!digit(*text)) return -1;
    int value = 0;
    while (digit(*text)) {
        value = value * 10 + (*text++ - '0');
        if (value > 60) return -1;
    }
    return value;
}

int64_t localDay(int64_t utc) {
    return (utc + BuenosAiresOffset) / DaySeconds;
}
}

bool validSchedule(const Schedule &s) {
    return s.minute < 1440 && validMinutes(s.zone1) && validMinutes(s.zone2) &&
           s.enabled <= 1 && s.lastDay < 50000;
}

bool authorized(bool privateChat, int64_t sender, const int64_t (&users)[MaxUsers]) {
    if (!privateChat || sender <= 0) return false;
    for (auto id : users) {
        if (id == sender) return true;
    }
    return false;
}

bool fresh(int64_t sent, int64_t now) {
    return sent > 0 && sent <= now && now - sent <= CommandLifetime;
}

bool parseUserId(const char *text, int64_t &id) {
    if (!*text) {
        id = 0;
        return true;
    }
    int64_t value = 0;
    for (; *text; ++text) {
        if (!digit(*text)) return false;
        int d = *text - '0';
        if (value > (std::numeric_limits<int64_t>::max() - d) / 10) return false;
        value = value * 10 + d;
    }
    if (!value) return false;
    id = value;
    return true;
}

Command parseCommand(const char *text) {
    const char *start = spaces(text);
    const char *end = start;
    while (*end && spaces(end) == end) ++end;
    const size_t size = end - start;
    const char *arg = spaces(end);
    const auto is = [&](const char *name) {
        return size == std::strlen(name) && std::strncmp(start, name, size) == 0;
    };
    if (!*arg) {
        if (is("/estado")) return {Action::Status};
        if (is("/activar")) return {Action::Enable};
        if (is("/apagar")) return {Action::Pause};
        if (is("/detener")) return {Action::Stop};
        if (is("/ayuda") || is("/start") || is("/menu")) return {Action::Help};
    }
    if (is("/agregar_usuario")) {
        const char *endId = arg;
        while (digit(*endId)) ++endId;
        const size_t digits = endId - arg;
        char id[20]{};
        if (!digits || digits >= sizeof(id) || *spaces(endId)) return {};
        std::memcpy(id, arg, digits);
        Command command{Action::AddUser};
        return parseUserId(id, command.userId) ? command : Command{};
    }
    if (is("/manual")) {
        int zone = number(arg);
        if (spaces(arg) == arg) return {};
        arg = spaces(arg);
        int minutes = number(arg);
        if ((zone == 1 || zone == 2) && minutes > 0 && !*spaces(arg)) {
            return {Action::Manual, 0, static_cast<uint8_t>(zone), static_cast<uint8_t>(minutes)};
        }
    }
    if (is("/programar") && std::strlen(arg) >= 6 &&
        digit(arg[0]) && digit(arg[1]) && arg[2] == ':' && digit(arg[3]) && digit(arg[4]) &&
        spaces(arg + 5) != arg + 5) {
        int hour = (arg[0] - '0') * 10 + arg[1] - '0';
        int minute = (arg[3] - '0') * 10 + arg[4] - '0';
        arg = spaces(arg + 5);
        int first = number(arg);
        if (spaces(arg) == arg) return {};
        arg = spaces(arg);
        int second = number(arg);
        if (hour < 24 && minute < 60 && first > 0 && second > 0 && !*spaces(arg)) {
            return {Action::Program, static_cast<uint16_t>(hour * 60 + minute),
                    static_cast<uint8_t>(first), static_cast<uint8_t>(second)};
        }
    }
    return {};
}

Controller::Controller(Schedule initial, Save save, Outputs outputs)
    : schedule_(initial), save_(save), outputs_(outputs) {}

void Controller::plan(int64_t utc) {
    nextTurn_ = InvalidTime;
    if (!schedule_.enabled || utc == InvalidTime) return;
    int64_t day = localDay(utc);
    int64_t turn = day * DaySeconds - BuenosAiresOffset + schedule_.minute * 60;
    if (turn <= utc) ++day;
    if (day <= schedule_.lastDay) day = static_cast<int64_t>(schedule_.lastDay) + 1;
    nextTurn_ = day * DaySeconds - BuenosAiresOffset + schedule_.minute * 60;
}

bool Controller::persist(const Schedule &candidate) {
    if (!save_(candidate)) {
        storageError_ = true;
        return false;
    }
    schedule_ = candidate;
    storageError_ = false;
    return true;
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
        } else if (phase_ == Phase::Gap) {
            enter(Phase::Zone2, now, followingMinutes_ * 60000UL);
            followingMinutes_ = 0;
        } else {
            completed = cycle_;
            enter(Phase::Idle, now);
        }
    }

    if (corrected || utc == InvalidTime || nextTurn_ == InvalidTime) {
        plan(utc);
        return completed;
    }
    if (utc < nextTurn_) return completed;
    const bool onTime = utc - nextTurn_ <= 2;
    plan(utc);
    if (!onTime || wasBusy) return completed;

    Schedule candidate = schedule_;
    candidate.lastDay = static_cast<uint32_t>(localDay(utc));
    if (!persist(candidate)) return completed;
    followingMinutes_ = schedule_.zone2;
    cycle_ = Cycle::Automatic;
    enter(Phase::Zone1, now, schedule_.zone1 * 60000UL);
    return completed;
}

Result Controller::apply(Command command, uint32_t now, int64_t utc) {
    Schedule candidate = schedule_;
    switch (command.action) {
        case Action::Pause:
            enter(Phase::Idle, now);
            candidate.enabled = 0;
            schedule_.enabled = 0;
            plan(utc);
            return persist(candidate) ? Result::Ok : Result::StorageError;
        case Action::Stop:
            enter(Phase::Idle, now);
            break;
        case Action::Enable:
            candidate.enabled = 1;
            if (!persist(candidate)) return Result::StorageError;
            plan(utc);
            break;
        case Action::Program: {
            const bool changedTime = candidate.minute != command.minute;
            candidate.minute = command.minute;
            candidate.zone1 = command.first;
            candidate.zone2 = command.second;
            if (!persist(candidate)) return Result::StorageError;
            if (changedTime) plan(utc);
            break;
        }
        case Action::Manual:
            if (phase_ != Phase::Idle) return Result::Busy;
            followingMinutes_ = 0;
            cycle_ = Cycle::Manual;
            enter(command.first == 1 ? Phase::Zone1 : Phase::Zone2, now, command.second * 60000UL);
            break;
        default:
            break;
    }
    return Result::Ok;
}
