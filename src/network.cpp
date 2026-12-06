#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ctime>
#include "portal.h"
#include "telegram_ca.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
constexpr uint8_t WifiLed = 27;
constexpr uint32_t RecoveryDelay = 300000;
constexpr uint32_t ForgetCursorAfter = 6UL * 24 * 60 * 60 * 1000;

NetworkConfig loadConfig(Preferences &storage) {
    NetworkConfig config;
    if (storage.getBytesLength("settings") == sizeof(config) &&
        storage.getBytes("settings", &config, sizeof(config)) == sizeof(config)) {
        config.ssid[sizeof(config.ssid) - 1] = '\0';
        config.password[sizeof(config.password) - 1] = '\0';
        config.token[sizeof(config.token) - 1] = '\0';
        if (!validBotToken(config.token)) config.token[0] = '\0';
        return config;
    }

    constexpr char token[] = TELEGRAM_BOT_TOKEN;
    constexpr int64_t ids[MaxUsers] = TELEGRAM_ALLOWED_USER_IDS;
    static_assert(sizeof(token) <= sizeof(config.token), "Token demasiado largo");
    if (validBotToken(token)) memcpy(config.token, token, sizeof(token));
    memcpy(config.users, ids, sizeof(ids));
    return config;
}

bool telegramEnabled(const NetworkConfig &config) {
    if (!config.token[0]) return false;
    for (auto id : config.users) {
        if (id > 0) return true;
    }
    return false;
}

class Telegram {
public:
    void reset() {
        ready_ = false;
        cursor_ = 0;
        lastPoll_ = 0;
        xQueueReset(replies);
    }

    void process(const NetworkConfig &config, uint32_t now) {
        if (!telegramEnabled(config) || !validUtc(time(nullptr))) return;
        if (now - lastPoll_ < 1500) return;
        lastPoll_ = now;
        if (ready_ && now - lastUpdate_ >= ForgetCursorAfter) reset();

        JsonDocument filter;
        filter["ok"] = true;
        filter["result"][0]["update_id"] = true;
        auto message = filter["result"][0]["message"];
        message["date"] = true;
        message["text"] = true;
        message["chat"]["id"] = true;
        message["chat"]["type"] = true;
        message["from"]["id"] = true;
        message["from"]["is_bot"] = true;

        JsonDocument body;
        body["offset"] = ready_ ? cursor_ : -1;
        body["limit"] = 1;
        body["timeout"] = 0;
        body["allowed_updates"][0] = "message";

        JsonDocument response;
        if (!call(config, "getUpdates", body, filter, response)) {
            reset();
            lastPoll_ = millis();
            return;
        }

        const JsonArrayConst result = response["result"].as<JsonArrayConst>();
        if (result.isNull()) {
            reset();
            lastPoll_ = millis();
            return;
        }
        const JsonObjectConst update = result[0];
        const int64_t id = update["update_id"] | int64_t{0};
        if (id > 0 && id >= cursor_) {
            // Avanzar el cursor antes de encolar. Ante reinicio o reconexión se descarta la cola remota.
            cursor_ = id + 1;
            lastUpdate_ = millis();
            if (ready_) dispatch(update);
        }
        if (!ready_) {
            lastUpdate_ = millis();
            ready_ = true;
        }

        Reply reply;
        if (xQueueReceive(replies, &reply, 0) == pdTRUE) {
            JsonDocument send;
            send["chat_id"] = reply.chat;
            send["text"] = reply.text;
            JsonDocument replyFilter;
            replyFilter["ok"] = true;
            JsonDocument ack;
            call(config, "sendMessage", send, replyFilter, ack);
        }
    }

    explicit Telegram(const NetworkConfig &config) : config_(config) {}

private:
    static bool call(const NetworkConfig &config, const char *method, const JsonDocument &body,
                     const JsonDocument &filter, JsonDocument &response) {
        WiFiClientSecure tls;
        tls.setCACert(TelegramRoot);
        tls.setHandshakeTimeout(5);
        HTTPClient http;
        http.setConnectTimeout(3500);
        http.setTimeout(3000);
        http.setReuse(false);
        http.useHTTP10(true); // Un cuerpo sin chunked se puede leer directo desde el socket.
        const String url = String("https://api.telegram.org/bot") + config.token + '/' + method;
        if (!http.begin(tls, url)) return false;
        http.addHeader("Content-Type", "application/json");
        String payload;
        serializeJson(body, payload);
        const int status = http.POST(payload);
        if (status != HTTP_CODE_OK || http.getSize() > 24576) {
            http.end();
            return false;
        }
        // HTTPClient fija el timeout del socket en segundos. El parser usa Stream en milisegundos.
        auto &stream = http.getStream();
        static_cast<Stream &>(stream).setTimeout(3000);
        const auto error = deserializeJson(response, stream, DeserializationOption::Filter(filter),
                                           DeserializationOption::NestingLimit(12));
        http.end();
        return !error && (response["ok"] | false);
    }

    void dispatch(JsonObjectConst update) {
        const auto message = update["message"];
        const auto from = message["from"];
        const auto chat = message["chat"];
        const char *type = chat["type"] | "";
        const int64_t sender = from["id"] | int64_t{0};
        if ((from["is_bot"] | true) || !authorized(strcmp(type, "private") == 0, sender, config_.users)) return;
        const int64_t chatId = chat["id"] | int64_t{0};
        const int64_t sent = message["date"] | int64_t{0};
        const char *text = message["text"] | "";
        if (chatId <= 0 || !*text || !fresh(sent, time(nullptr))) return;
        Request request{parseCommand(text), chatId, sent, millis()};
        xQueueSend(requests, &request, 0);
    }

    const NetworkConfig &config_;
    bool ready_ = false;
    int64_t cursor_ = 0;
    uint32_t lastUpdate_ = 0;
    uint32_t lastPoll_ = 0;
};

void connect(const NetworkConfig &config) {
    WiFi.disconnect();
    if (config.ssid[0]) WiFi.begin(config.ssid, config.password);
}
}

bool validBotToken(const char *token) {
    const char *start = token;
    while (*token >= '0' && *token <= '9') ++token;
    if (token == start || *token++ != ':' || !*token) return false;
    for (; *token; ++token) {
        const char c = *token;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

void networkTask(void *) {
    pinMode(WifiLed, OUTPUT);
    digitalWrite(WifiLed, LOW);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    Preferences storage;
    storage.begin("riego-net", false);
    NetworkConfig config = loadConfig(storage);
    Portal portal(config, storage);
    Telegram telegram(config);
    connect(config);

    bool wasConnected = false;
    bool keepPortal = false;
    bool ntpStarted = false;
    uint32_t disconnected = millis();
    if (!config.ssid[0] && !portal.start()) Serial.println("No se pudo abrir el portal.");
    for (;;) {
        uint32_t now = millis();
        const bool connected = WiFi.status() == WL_CONNECTED;
        if (connected != wasConnected) {
            wasConnected = connected;
            telegram.reset();
            if (connected) {
                Serial.println("Wi-Fi conectado");
                if (!ntpStarted) {
                    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
                    ntpStarted = true;
                }
            } else {
                Serial.println("Wi-Fi desconectado");
                disconnected = now;
            }
        }

        uint8_t request;
        if (xQueueReceive(openPortal, &request, 0) == pdTRUE) {
            if (!portal.active() && !portal.start()) Serial.println("No se pudo abrir el portal.");
            keepPortal = portal.active();
        }

        if (!connected && !portal.active() && now - disconnected >= RecoveryDelay) {
            keepPortal = false;
            disconnected = now;
            if (!portal.start()) Serial.println("No se pudo abrir el portal.");
        }

        const bool ledOn = portal.active() ? (now / 400) % 2 != 0 : connected;
        digitalWrite(WifiLed, ledOn ? HIGH : LOW);
        if (portal.active()) {
            if (portal.expired(now) || (connected && !keepPortal)) {
                portal.stop();
                telegram.reset();
                disconnected = millis();
            } else {
                portal.process();
                if (portal.takeSave()) {
                    keepPortal = false;
                    connect(config);
                    telegram.reset();
                    wasConnected = false;
                    disconnected = millis();
                }
            }
        } else if (connected) {
            telegram.process(config, now);
        }
        delay(20);
    }
}
