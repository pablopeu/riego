#include <Arduino.h>
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>

#include "device.h"
#include "program_store.h"
#include "recovery_button.h"
#include "rtc.h"

std::atomic<uint32_t> recoveryRequests{0};

namespace {
constexpr gpio_num_t Relay1 = GPIO_NUM_23;
constexpr gpio_num_t Relay2 = GPIO_NUM_19;
constexpr uint8_t RecoveryPin = 4;
constexpr uint32_t RequestLifetime = 500;

struct Request {
    Command command;
    uint32_t id;
    uint32_t created;
    uint32_t recovery;
};
struct Reply {
    Status status;
    uint32_t id;
    Result result;
};

QueueHandle_t requests;
QueueHandle_t replies;
Preferences storage;
Controller *controller;
uint32_t firmwareId;
bool storageReady;
bool bootStorageError;
Clock rtc;
RecoveryButton button;

void outputs(uint8_t zone) {
    if (zone != 1) gpio_set_level(Relay1, 0);
    if (zone != 2) gpio_set_level(Relay2, 0);
    if (zone == 1) gpio_set_level(Relay1, 1);
    if (zone == 2) gpio_set_level(Relay2, 1);
}

bool saveProgram(const Schedule &schedule, const ResumePoint &resume) {
    const StoredProgram program{2, firmwareId, resume, schedule};
    const bool ok = storageReady && storage.putBytes("program2", &program, sizeof(program)) == sizeof(program);
    if (ok) bootStorageError = false;
    return ok;
}

void loadProgram(Schedule &schedule, ResumePoint &resume) {
    if (!storageReady) {
        bootStorageError = true;
        return;
    }
    const bool legacy = !storage.isKey("program2");
    const char *key = legacy ? "schedule" : "program2";
    if (!storage.isKey(key)) return;
    uint8_t blob[sizeof(StoredProgram)]{};
    const size_t length = storage.getBytesLength(key);
    if (!length || length > sizeof(blob) || storage.getBytes(key, blob, length) != length ||
        !decodeProgram(blob, length, legacy, firmwareId, schedule, resume)) {
        bootStorageError = true;
        return;
    }
    if (legacy && !saveProgram(schedule, {})) {
        schedule.enabled = 0;
        bootStorageError = true;
    }
}

Result apply(Command command, uint32_t now) {
    if (command.action == Action::Status) return Result::Ok;
    if (command.action != Action::Sync) return controller->apply(command, now, rtc.utc());
    if (!validUtc(command.value)) return Result::Invalid;
    if (!controller->clearCheckpoint()) return Result::StorageError;
    const bool synced = rtc.set(command.value, now);
    controller->tick(millis(), rtc.utc(), true);
    return synced ? Result::Ok : Result::ClockError;
}

void handleRequest() {
    Request request;
    if (xQueueReceive(requests, &request, 0) != pdTRUE) return;
    const uint32_t now = millis();
    if (now - request.created >= RequestLifetime) return;
    const auto result = request.recovery == recoveryRequests.load() ? apply(request.command, now) : Result::Busy;
    const Status snapshot{controller->schedule(), controller->phase(), rtc.utc(), controller->nextTurn(),
                          (controller->remaining(millis()) + 999) / 1000,
                          static_cast<uint64_t>(esp_timer_get_time() / 1000000), rtc.reason(),
                          controller->storageError() || bootStorageError};
    const Reply reply{snapshot, request.id, result};
    xQueueOverwrite(replies, &reply);
}
}

bool exchange(Command command, Status &status, Result &result) {
    static uint32_t id = 0;
    const Request request{command, ++id, millis(), recoveryRequests.load()};
    xQueueReset(replies);
    if (xQueueSend(requests, &request, 0) != pdTRUE) return false;
    Reply reply;
    while (xQueueReceive(replies, &reply, pdMS_TO_TICKS(750)) == pdTRUE) {
        if (reply.id != id) continue;
        status = reply.status;
        result = reply.result;
        return true;
    }
    return false;
}

void setup() {
    outputs(0);
    gpio_set_direction(Relay1, GPIO_MODE_OUTPUT);
    gpio_set_direction(Relay2, GPIO_MODE_OUTPUT);
    pinMode(RecoveryPin, INPUT_PULLUP);
    Serial.begin(115200);
    Serial.println("\nRiego " RIEGO_VERSION " · salidas apagadas");

    storageReady = storage.begin("riego", false);
    memcpy(&firmwareId, esp_ota_get_app_description()->app_elf_sha256, sizeof(firmwareId));
    Schedule saved;
    ResumePoint resume;
    loadProgram(saved, resume);
    static Controller irrigation(saved, saveProgram, outputs, resume);
    controller = &irrigation;

    rtc.begin();
    const auto reason = esp_reset_reason();
    const bool powerReset = reason == ESP_RST_POWERON || reason == ESP_RST_BROWNOUT;
    // Una segunda lectura antes de reanudar confirma que el RTC sigue avanzando.
    if (powerReset && resume.phase != Phase::Idle && rtc.utc() != InvalidTime) {
        const int64_t first = rtc.utc();
        delay(1100); // Solo al arrancar, con las dos salidas apagadas.
        rtc.update(millis());
        if (rtc.utc() <= first || rtc.utc() - first > 2) {
            controller->restore(millis(), InvalidTime, false);
        } else {
            controller->restore(millis(), rtc.utc(), true);
        }
    } else {
        controller->restore(millis(), rtc.utc(), powerReset);
    }

    requests = xQueueCreate(1, sizeof(Request));
    replies = xQueueCreate(1, sizeof(Reply));
    if (requests && replies) {
        if (xTaskCreatePinnedToCore(networkTask, "riego-red", 10240, nullptr, 1, nullptr, 0) != pdPASS) {
            Serial.println("No se pudo iniciar la tarea de red.");
        }
    }
}

void loop() {
    const bool corrected = rtc.update(millis());
    const uint32_t now = millis();
    controller->tick(now, rtc.utc(), corrected);
    if (button.update(digitalRead(RecoveryPin) == LOW, now)) ++recoveryRequests;
    if (requests && replies) handleRequest();
    delay(5);
}
