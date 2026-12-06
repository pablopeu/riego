#pragma once

#include "controller.h"

namespace TelegramMenu {
inline constexpr char Status[] = "Estado";
inline constexpr char Help[] = "Ayuda";
inline constexpr char Enable[] = "Activar automático";
inline constexpr char Disable[] = "Desactivar automático";
inline constexpr char Stop[] = "Detener riego";
inline constexpr char Manual[] = "Riego manual";
inline constexpr char Program[] = "Programar horario";
inline constexpr char AddUser[] = "Agregar usuario";
inline constexpr char Cancel[] = "Cancelar";

inline constexpr char ManualPrompt[] =
    "Escribí la zona y los minutos. Ejemplo\n1 5\n\nEso riega la zona 1 durante 5 minutos.";
inline constexpr char ProgramPrompt[] =
    "Escribí la hora y los minutos de cada zona. Ejemplo\n06:30 12 8\n\n"
    "Eso programa las 06:30, con 12 minutos para la zona 1 y 8 para la zona 2.";
inline constexpr int32_t ShareUserRequest = 1;

inline constexpr uint8_t AutoEnabled = 1;
inline constexpr uint8_t Watering = 2;
inline constexpr uint8_t UnknownState = UINT8_MAX;

const char *autoLabel(uint8_t state);
const char *manualLabel(uint8_t state);

enum class Input { None, Manual, Program };

struct Entry {
    int64_t sender = 0;
    Input input = Input::None;
    uint32_t opened = 0;

    bool active(uint32_t now) const;
    Command command(const char *text, uint32_t now) const;
};

Command command(const char *text);
}
