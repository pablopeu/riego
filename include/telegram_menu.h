#pragma once

#include "controller.h"

namespace TelegramMenu {
inline constexpr char Status[] = "Estado";
inline constexpr char Help[] = "Ayuda";
inline constexpr char Enable[] = "Activar automático";
inline constexpr char Pause[] = "Apagar y pausar";
inline constexpr char Stop[] = "Detener riego";
inline constexpr char Manual[] = "Riego manual";
inline constexpr char Program[] = "Programar horario";
inline constexpr char AddUser[] = "Agregar usuario";

inline constexpr char ManualPrompt[] = "Respondé con la zona y los minutos, por ejemplo 1 5.";
inline constexpr char ProgramPrompt[] =
    "Respondé con la hora y los minutos para cada zona, por ejemplo 06:30 12 8.";
inline constexpr int32_t ShareUserRequest = 1;

Command command(const char *text);
Command promptCommand(const char *text, const char *prompt, int64_t promptDate, int64_t now);
}
