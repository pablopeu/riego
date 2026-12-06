#include "telegram_menu.h"

#include <cstdio>
#include <cstring>

namespace TelegramMenu {
Command command(const char *text) {
    if (std::strcmp(text, Status) == 0) return {Action::Status};
    if (std::strcmp(text, Help) == 0) return {Action::Help};
    if (std::strcmp(text, Enable) == 0) return {Action::Enable};
    if (std::strcmp(text, Pause) == 0) return {Action::Pause};
    if (std::strcmp(text, Stop) == 0) return {Action::Stop};
    return parseCommand(text);
}

bool Entry::active(uint32_t now) const {
    return input != Input::None && now - opened <= 180000;
}

Command Entry::command(const char *text, uint32_t now) const {
    if (!active(now)) return {};
    const char *prefix = input == Input::Manual ? "/manual" : "/programar";
    char line[64];
    const int length = std::snprintf(line, sizeof(line), "%s %s", prefix, text);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(line)) return {};
    return parseCommand(line);
}
}
