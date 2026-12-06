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

Command promptCommand(const char *text, const char *prompt, int64_t promptDate, int64_t now) {
    if (promptDate <= 0 || promptDate > now || now - promptDate > 180) return {};

    const char *prefix;
    if (std::strcmp(prompt, ManualPrompt) == 0) {
        prefix = "/manual";
    } else if (std::strcmp(prompt, ProgramPrompt) == 0) {
        prefix = "/programar";
    } else {
        return {};
    }
    char line[64];
    const int length = std::snprintf(line, sizeof(line), "%s %s", prefix, text);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(line)) return {};
    return parseCommand(line);
}
}
