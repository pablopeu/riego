#pragma once

#include <Arduino.h>
#include <atomic>
#include "network_config.h"

enum class SetupRequest : uint8_t { Open, Clear, Recover };

struct Request {
    Command command;
    int64_t chat;
    int64_t sender;
    int64_t sent;
    uint32_t received;
};

struct Reply {
    int64_t chat;
    int64_t sender;
    uint32_t created;
    char text[512];
};

struct FinishedCycle {
    Cycle cycle = Cycle::None;
    uint32_t completed = 0;
    int64_t chat = 0;
    int64_t sender = 0;
};

extern QueueHandle_t requests;
extern QueueHandle_t replies;
extern QueueHandle_t finishedCycles;
extern QueueHandle_t setupRequests;
extern std::atomic<uint8_t> telegramMenuState;

constexpr int64_t EarliestUtc = 1704067200; // 2024-01-01
constexpr int64_t LatestUtc = 2145916799;  // Antes del límite de time_t en Arduino-ESP32 2.x
bool validUtc(int64_t utc);
bool validBotToken(const char *token);
void networkTask(void *);
