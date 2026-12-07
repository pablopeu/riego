#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <atomic>
#include <ctime>
#include <sys/time.h>
#include <driver/gpio.h>
#include <esp_ota_ops.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include "device.h"
#include "recovery_button.h"
#include "telegram_menu.h"

QueueHandle_t requests;
QueueHandle_t replies;
QueueHandle_t finishedCycles;
QueueHandle_t setupRequests;
std::atomic<uint8_t> telegramMenuState{0};

namespace {
constexpr gpio_num_t Relay1 = GPIO_NUM_23;
constexpr gpio_num_t Relay2 = GPIO_NUM_19;
constexpr uint8_t RecoveryPin = 4;
constexpr uint8_t RtcAddress = 0x68;
constexpr uint8_t RtcControl = 0x0e;
constexpr uint8_t RtcStatus = 0x0f;
constexpr uint8_t OscillatorStopped = 0x80;

struct StoredProgram {
    ResumePoint resume;
    Schedule schedule;
    uint32_t firmwareId;
};

Preferences storage;
Controller *controller;
uint32_t firmwareId;
std::atomic<bool> ntpPending{false};
int64_t utc = InvalidTime;
int64_t lastObserved = InvalidTime;
const char *rtcReason = "sin lectura";
uint32_t lastRead;
uint32_t lastChange;
bool ntpSeen;
int64_t manualChat;
int64_t manualSender;
RecoveryButton recoveryButton;

void outputs(uint8_t zone) {
    if (zone != 1) gpio_set_level(Relay1, 0);
    if (zone != 2) gpio_set_level(Relay2, 0);
    if (zone == 1) gpio_set_level(Relay1, 1);
    if (zone == 2) gpio_set_level(Relay2, 1);
}

bool saveSchedule(const Schedule &schedule, const ResumePoint &resume) {
    const StoredProgram program{resume, schedule, firmwareId};
    return storage.putBytes("schedule", &program, sizeof(program)) == sizeof(program);
}

bool rtcRead(uint8_t address, uint8_t *data, uint8_t size) {
    Wire.beginTransmission(RtcAddress);
    Wire.write(address);
    if (Wire.endTransmission(false) || Wire.requestFrom(RtcAddress, size) != size) return false;
    for (uint8_t i = 0; i < size; ++i) data[i] = Wire.read();
    return true;
}

bool rtcWrite(uint8_t address, const uint8_t *data, uint8_t size) {
    Wire.beginTransmission(RtcAddress);
    Wire.write(address);
    Wire.write(data, size);
    return Wire.endTransmission() == 0;
}

int fromBcd(uint8_t value) {
    if ((value & 0x0f) > 9 || (value >> 4) > 9) return -1;
    return (value >> 4) * 10 + (value & 0x0f);
}

uint8_t bcd(int value) {
    return (value / 10) * 16 + value % 10;
}

int64_t readClock() {
    uint8_t data[7], status;
    if (!rtcRead(0, data, sizeof(data)) || !rtcRead(RtcStatus, &status, 1)) {
        rtcReason = "DS3231 sin comunicación";
        return InvalidTime;
    }
    if (status & OscillatorStopped) {
        rtcReason = "el DS3231 perdió la hora";
        return InvalidTime;
    }
    rtcReason = "fecha u hora fuera de rango";
    if ((data[2] & 0xc0) || (data[5] & 0xe0)) return InvalidTime;
    tm fields{};
    fields.tm_year = 100 + fromBcd(data[6]);
    fields.tm_mon = fromBcd(data[5]) - 1;
    fields.tm_mday = fromBcd(data[4]);
    fields.tm_hour = fromBcd(data[2]);
    fields.tm_min = fromBcd(data[1]);
    fields.tm_sec = fromBcd(data[0]);
    if (fields.tm_year < 124 || fields.tm_mon < 0 || fields.tm_mon > 11 ||
        fields.tm_mday < 1 || fields.tm_mday > 31 || fields.tm_hour < 0 ||
        fields.tm_hour > 23 || fields.tm_min < 0 || fields.tm_min > 59 ||
        fields.tm_sec < 0 || fields.tm_sec > 59) return InvalidTime;
    tm normalized = fields;
    const int64_t epoch = mktime(&normalized); // TZ se fija a UTC para todo el firmware.
    if (!validUtc(epoch) || normalized.tm_mon != fields.tm_mon ||
        normalized.tm_mday != fields.tm_mday) return InvalidTime;
    rtcReason = "válido";
    return epoch;
}

bool setClock(time_t epoch) {
    uint8_t control, status;
    if (!rtcRead(RtcControl, &control, 1) || !rtcRead(RtcStatus, &status, 1)) return false;
    tm fields{};
    if (!gmtime_r(&epoch, &fields)) return false;
    const uint8_t data[] = {
        bcd(fields.tm_sec), bcd(fields.tm_min), bcd(fields.tm_hour),
        bcd(fields.tm_wday + 1), bcd(fields.tm_mday), bcd(fields.tm_mon + 1),
        bcd(fields.tm_year - 100),
    };
    control &= ~uint8_t{0x80}; // EOSC a cero para que siga oscilando con la pila.
    status &= ~OscillatorStopped;
    return rtcWrite(RtcControl, &control, 1) && rtcWrite(0, data, sizeof(data)) &&
           rtcWrite(RtcStatus, &status, 1);
}

bool updateClock(uint32_t now) {
    if (now - lastRead < 200) return false;
    const uint32_t elapsed = now - lastRead;
    lastRead = now;
    const int64_t previous = utc;
    utc = readClock();
    bool corrected = false;
    if (ntpPending.exchange(false)) {
        const time_t ntp = time(nullptr);
        if (validUtc(ntp)) {
            ntpSeen = true;
            corrected = utc == InvalidTime || llabs(ntp - utc) > 1;
            if (corrected && setClock(ntp)) utc = readClock();
        }
    }
    if (utc != lastObserved) {
        lastObserved = utc;
        lastChange = now;
    }
    if (utc != InvalidTime && now - lastChange > 3000) {
        rtcReason = "el DS3231 no avanza";
        utc = InvalidTime;
    }
    if (utc != InvalidTime && previous != InvalidTime) {
        corrected = corrected || utc < previous || utc - previous > elapsed / 1000 + 2;
    }
    return corrected;
}

void dateText(int64_t epoch, char *buffer, size_t size) {
    if (!validUtc(epoch)) {
        snprintf(buffer, size, "—");
        return;
    }
    const time_t local = epoch + BuenosAiresOffset;
    tm fields{};
    gmtime_r(&local, &fields);
    strftime(buffer, size, "%d/%m/%Y %H:%M:%S", &fields);
}

void statusText(char *buffer, size_t size, uint32_t now, int64_t scheduleTime) {
    const auto &schedule = controller->schedule();
    char clock[32], next[32], active[64];
    dateText(scheduleTime, clock, sizeof(clock));
    dateText(controller->nextTurn(), next, sizeof(next));
    const auto phase = controller->phase();
    const auto seconds = static_cast<unsigned long>((controller->remaining(now) + 999) / 1000);
    if (phase == Phase::Idle) {
        snprintf(active, sizeof(active), "sin riego en curso");
    } else if (phase == Phase::Gap) {
        snprintf(active, sizeof(active), "ambas zonas apagadas, zona 2 en %lu s", seconds);
    } else {
        snprintf(active, sizeof(active), "zona %d, faltan %lu s", phase == Phase::Zone1 ? 1 : 2, seconds);
    }
    snprintf(buffer, size,
             "Automático %s\nHora Buenos Aires %s\nRTC %s\nHorario %02u:%02u\n"
             "Zona 1 %u min · Zona 2 %u min\nPróximo turno %s\nEn curso %s%s",
             schedule.enabled ? "activo" : "pausado", clock, rtcReason,
             schedule.minute / 60, schedule.minute % 60, schedule.zone1, schedule.zone2,
             next, active, controller->storageError() ? "\nError al guardar en NVS" : "");
}

void publishMenuState() {
    const uint8_t mode = controller->schedule().enabled ? TelegramMenu::AutoEnabled : 0;
    const uint8_t zone = controller->phase() == Phase::Idle ? 0 : TelegramMenu::Watering;
    telegramMenuState.store(mode | zone, std::memory_order_relaxed);
}

void handleRequest(int64_t scheduleTime) {
    Request request;
    if (xQueueReceive(requests, &request, 0) != pdTRUE) return;
    const uint32_t now = millis();
    if (now - request.received > 1000) return;
    const int64_t messageTime = ntpSeen ? time(nullptr) : scheduleTime;
    if (!fresh(request.sent, messageTime)) return;
    Reply reply{request.chat, request.sender, now, {}};
    const auto result = controller->apply(request.command, now, scheduleTime);
    publishMenuState();
    if (result == Result::StorageError) {
        const char *error = "No se pudo guardar el cambio en NVS.";
        if (request.command.action == Action::Pause) {
            error = "Riego detenido y pausado en esta sesión. Falló el guardado de la pausa en NVS.";
        } else if (request.command.action == Action::Stop) {
            error = "Riego detenido. Falló el borrado del punto de reanudación en NVS.";
        }
        snprintf(reply.text, sizeof(reply.text), "%s", error);
    } else if (result == Result::Busy) {
        snprintf(reply.text, sizeof(reply.text), "Ya hay un ciclo en curso. Usá /detener para cortarlo.");
    } else {
        switch (request.command.action) {
            case Action::Help:
                snprintf(reply.text, sizeof(reply.text),
                         "/estado · Ver reloj, programa y riego en curso\n"
                         "/programar 06:30 12 8 · Hora y minutos por zona (1–60)\n"
                         "/activar · Habilitar el próximo turno futuro\n"
                         "/apagar · Detener y pausar el automático\n"
                         "/manual 1 5 · Regar zona 1 por cinco minutos\n"
                         "/detener · Cortar el ciclo en curso\n"
                         "/agregar_usuario 123456789 · Autorizar un ID (solo administrador)");
                break;
            case Action::Invalid:
                snprintf(reply.text, sizeof(reply.text), "Comando o valores inválidos. Consultá /ayuda.");
                break;
            case Action::Manual:
                manualChat = request.chat;
                manualSender = request.sender;
                statusText(reply.text, sizeof(reply.text), now, scheduleTime);
                break;
            case Action::Program: {
                constexpr char saved[] = "Horario guardado.\n";
                memcpy(reply.text, saved, sizeof(saved) - 1);
                statusText(reply.text + sizeof(saved) - 1, sizeof(reply.text) - sizeof(saved) + 1, now, scheduleTime);
                break;
            }
            default:
                statusText(reply.text, sizeof(reply.text), now, scheduleTime);
                break;
        }
    }
    xQueueSend(replies, &reply, 0);
}
}

bool validUtc(int64_t epoch) {
    return epoch >= EarliestUtc && epoch <= LatestUtc;
}

void setup() {
    outputs(0);
    gpio_set_direction(Relay1, GPIO_MODE_OUTPUT);
    gpio_set_direction(Relay2, GPIO_MODE_OUTPUT);
    pinMode(RecoveryPin, INPUT_PULLUP);
    Serial.begin(115200);
    Serial.println("\nRiego ESP32 · salidas apagadas");

    storage.begin("riego", false);
    memcpy(&firmwareId, esp_ota_get_app_description()->app_elf_sha256, sizeof(firmwareId));
    Schedule saved;
    ResumePoint resume;
    const size_t storedLength = storage.getBytesLength("schedule");
    if (storedLength == sizeof(StoredProgram)) {
        StoredProgram previous;
        if (storage.getBytes("schedule", &previous, sizeof(previous)) == sizeof(previous) &&
            validSchedule(previous.schedule)) {
            saved = previous.schedule;
            if (previous.firmwareId == firmwareId) resume = previous.resume;
        }
    } else if (storedLength == sizeof(Schedule)) {
        Schedule previous;
        if (storage.getBytes("schedule", &previous, sizeof(previous)) == sizeof(previous) &&
            validSchedule(previous)) saved = previous;
    }
    static Controller irrigation(saved, saveSchedule, outputs, resume);
    controller = &irrigation;

    setenv("TZ", "UTC0", 1);
    tzset();
    Wire.begin(21, 22, 100000);
    Wire.setTimeOut(25);
    utc = readClock();
    const auto reason = esp_reset_reason();
    const bool powerReset = reason == ESP_RST_POWERON || reason == ESP_RST_BROWNOUT;
    if (powerReset && resume.phase != Phase::Idle && utc != InvalidTime) {
        const int64_t firstReading = utc;
        delay(1100);
        utc = readClock();
        if (utc != InvalidTime && (utc <= firstReading || utc - firstReading > 2)) {
            utc = InvalidTime;
            rtcReason = "lecturas incoherentes al volver la energía";
        }
    }
    lastObserved = utc;
    if (utc != InvalidTime) {
        timeval initial{static_cast<time_t>(utc), 0};
        settimeofday(&initial, nullptr);
    }
    lastRead = lastChange = millis();
    const bool resumed = controller->restore(lastRead, utc, powerReset);
    publishMenuState();
    Serial.printf("RTC %s · automático %s\n", rtcReason, saved.enabled ? "activo" : "pausado");
    if (resumed) Serial.println("Riego automático retomado tras un corte breve");
    sntp_set_time_sync_notification_cb([](timeval *) { ntpPending = true; });

    requests = xQueueCreate(4, sizeof(Request));
    replies = xQueueCreate(4, sizeof(Reply));
    finishedCycles = xQueueCreate(4, sizeof(FinishedCycle));
    setupRequests = xQueueCreate(1, sizeof(SetupRequest));
    if (requests && replies && finishedCycles && setupRequests) {
        if (xTaskCreatePinnedToCore(networkTask, "riego-red", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
            Serial.println("No se pudo iniciar la tarea de red.");
        }
    }
}

void loop() {
    const uint32_t now = millis();
    const bool corrected = updateClock(now);
    const uint32_t current = millis();
    const Cycle completed = controller->tick(current, utc, corrected);
    publishMenuState();
    if (completed != Cycle::None && finishedCycles) {
        const FinishedCycle notice{completed, millis(), manualChat, manualSender};
        xQueueSend(finishedCycles, &notice, 0);
    }
    if (requests) handleRequest(utc);
    if (setupRequests && recoveryButton.update(digitalRead(RecoveryPin) == LOW, millis())) {
        const auto request = SetupRequest::Recover;
        xQueueOverwrite(setupRequests, &request);
    }
    static char line[16];
    static size_t length = 0;
    static bool overflow = false;
    for (int i = 0; i < 16 && Serial.available(); ++i) {
        const int c = Serial.read();
        if (c == '\r' || c == '\n') {
            line[length] = '\0';
            if (!overflow && setupRequests) {
                if (strcmp(line, "config") == 0) {
                    const auto request = SetupRequest::Open;
                    xQueueOverwrite(setupRequests, &request);
                } else if (strcmp(line, "borrar-config") == 0) {
                    const auto request = SetupRequest::Clear;
                    xQueueOverwrite(setupRequests, &request);
                }
            }
            length = 0;
            overflow = false;
        } else if (length < sizeof(line) - 1) {
            line[length++] = c;
        } else {
            overflow = true;
        }
    }
    delay(5);
}
