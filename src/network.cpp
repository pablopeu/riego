#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <array>
#include <ctime>
#include "portal.h"
#include "telegram_ca.h"
#include "telegram_menu.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace {
constexpr uint8_t WifiLed = 18;
constexpr uint32_t ForgetCursorAfter = 6UL * 24 * 60 * 60 * 1000;
constexpr uint32_t ReplyLifetime = 30000;
constexpr uint32_t ReplyRetryDelay = 1000;
constexpr uint8_t ReplyAttempts = 3;
constexpr uint32_t MenuRefreshDelay = 250;
constexpr uint32_t MenuRetryDelay = 10000;

struct MenuChat {
    int64_t sender = 0;
    int64_t chat = 0;
};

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
        entries_.fill({});
    }

    void configurationChanged() {
        pendingReply_ = {};
        xQueueReset(replies);
        menuChats_.fill({});
        shownMenus_.fill(TelegramMenu::UnknownState);
        menuRetryAt_.fill(0);
        storage_.remove("menu-chats");
    }

    void sendQueuedReply() {
        if (!telegramEnabled(config_) || !validUtc(time(nullptr))) return;
        if (pendingReply_.chat == 0) {
            if (xQueueReceive(replies, &pendingReply_, 0) != pdTRUE) return;
            attempts_ = 0;
        }

        const uint32_t now = millis();
        if (now - pendingReply_.created >= ReplyLifetime ||
            !authorized(true, pendingReply_.sender, config_.users)) {
            pendingReply_ = {};
            return;
        }
        if (attempts_ && now - lastReplyAttempt_ < ReplyRetryDelay) return;

        ++attempts_;
        const bool sent = sendMessage(pendingReply_.chat, pendingReply_.sender, pendingReply_.text);
        lastReplyAttempt_ = millis();
        if (sent) {
            Serial.printf("Telegram: respuesta enviada (%lu ms en cola).\n",
                          static_cast<unsigned long>(lastReplyAttempt_ - pendingReply_.created));
        }
        if (sent || attempts_ >= ReplyAttempts) pendingReply_ = {};
    }

    void refreshMenus(uint32_t now) {
        if (!ready_) return;
        const uint8_t state = telegramMenuState.load(std::memory_order_relaxed);
        if (observedMenuState_ != state) {
            observedMenuState_ = state;
            nextMenuRefresh_ = now + MenuRefreshDelay;
            return;
        }
        if (static_cast<int32_t>(now - nextMenuRefresh_) < 0) return;

        for (size_t i = 0; i < menuChats_.size(); ++i) {
            const auto &menu = menuChats_[i];
            if (menu.chat <= 0 || shownMenus_[i] == state ||
                !authorized(true, menu.sender, config_.users)) continue;
            if (menuRetryAt_[i] && static_cast<int32_t>(now - menuRetryAt_[i]) < 0) continue;

            char text[72];
            snprintf(text, sizeof(text), "Automático %s · %s",
                     state & TelegramMenu::AutoEnabled ? "activo" : "desactivado",
                     state & TelegramMenu::Watering ? "riego en curso" : "sin riego en curso");
            if (!sendMessage(menu.chat, menu.sender, text)) {
                menuRetryAt_[i] = millis() + MenuRetryDelay;
            }
            nextMenuRefresh_ = millis() + MenuRefreshDelay;
            return;
        }
    }

    void process(uint32_t now) {
        if (!telegramEnabled(config_) || !validUtc(time(nullptr))) return;
        if (now - lastPoll_ < 1500) return;
        if (ready_ && (now - lastUpdate_ >= ForgetCursorAfter ||
                       now - lastSuccessfulPoll_ >= CommandLifetime * 1000)) {
            reset();
        }
        lastPoll_ = now;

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
        message["users_shared"]["request_id"] = true;
        message["users_shared"]["users"][0]["user_id"] = true;

        JsonDocument body;
        body["offset"] = ready_ ? cursor_ : -1;
        body["limit"] = 1;
        body["timeout"] = 0;
        body["allowed_updates"][0] = "message";

        JsonDocument response;
        if (!call(config_, "getUpdates", body, filter, response)) {
            lastPoll_ = millis();
            return;
        }

        const JsonArrayConst result = response["result"].as<JsonArrayConst>();
        if (result.isNull()) {
            lastPoll_ = millis();
            return;
        }
        lastSuccessfulPoll_ = millis();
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
            Serial.println("Telegram conectado");
        }
    }

    Telegram(NetworkConfig &config, Preferences &storage) : config_(config), storage_(storage) {
        shownMenus_.fill(TelegramMenu::UnknownState);
        if (storage_.getBytesLength("menu-chats") == sizeof(menuChats_)) {
            storage_.getBytes("menu-chats", menuChats_.data(), sizeof(menuChats_));
        }
    }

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

    bool sendMessage(int64_t chat, int64_t sender, const char *text, bool editing = false) {
        const uint8_t state = telegramMenuState.load(std::memory_order_relaxed);
        JsonDocument body;
        body["chat_id"] = chat;
        body["text"] = text;
        auto markup = body["reply_markup"].to<JsonObject>();
        auto keyboard = markup["keyboard"].to<JsonArray>();
        const char *rows[][2] = {
            {TelegramMenu::autoLabel(state), TelegramMenu::manualLabel(state)},
            {TelegramMenu::Program, TelegramMenu::Status},
        };
        for (const auto &buttons : rows) {
            auto row = keyboard.add<JsonArray>();
            row.add(buttons[0]);
            row.add(buttons[1]);
        }
        auto lastRow = keyboard.add<JsonArray>();
        lastRow.add(TelegramMenu::Help);
        if (config_.isAdmin(sender)) {
            auto button = lastRow.add<JsonObject>();
            button["text"] = TelegramMenu::AddUser;
            button["request_users"]["request_id"] = TelegramMenu::ShareUserRequest;
            button["request_users"]["user_is_bot"] = false;
            button["request_users"]["max_quantity"] = 1;
        }
        markup["resize_keyboard"] = true;
        markup["is_persistent"] = true;
        if (editing) markup["input_field_placeholder"] = "Escribí los datos acá";
        JsonDocument filter;
        filter["ok"] = true;
        JsonDocument response;
        if (call(config_, "sendMessage", body, filter, response)) {
            for (size_t i = 0; i < menuChats_.size(); ++i) {
                if (menuChats_[i].sender == sender && menuChats_[i].chat == chat) {
                    shownMenus_[i] = state;
                    menuRetryAt_[i] = 0;
                    break;
                }
            }
            return true;
        }
        Serial.println("Telegram: no se pudo enviar una respuesta.");
        return false;
    }

    void rememberMenuChat(int64_t sender, int64_t chat) {
        for (size_t i = 0; i < menuChats_.size(); ++i) {
            auto &menu = menuChats_[i];
            if (menu.sender == sender && menu.chat == chat) return;
            if (menu.sender == sender || !authorized(true, menu.sender, config_.users)) {
                menu = {sender, chat};
                shownMenus_[i] = TelegramMenu::UnknownState;
                menuRetryAt_[i] = 0;
                nextMenuRefresh_ = millis() + MenuRefreshDelay;
                storage_.putBytes("menu-chats", menuChats_.data(), sizeof(menuChats_));
                return;
            }
        }
    }

    TelegramMenu::Entry &entryFor(int64_t sender) {
        // Solo entran remitentes autorizados y la lista admite la misma cantidad de entradas.
        for (auto &entry : entries_) {
            if (entry.sender == sender || entry.sender == 0) {
                entry.sender = sender;
                return entry;
            }
        }
        entries_.front() = {sender};
        return entries_.front();
    }

    const char *addUser(int64_t sender, int64_t id) {
        NetworkConfig updated = config_;
        switch (updated.addUser(sender, id)) {
            case AddUserResult::NotAdmin:
                return "Solo el administrador puede agregar usuarios.";
            case AddUserResult::InvalidId:
                return "Ingresá un ID numérico válido.";
            case AddUserResult::AlreadyAuthorized:
                return "Ese usuario ya está autorizado.";
            case AddUserResult::Full:
                return "La lista ya tiene el máximo de cinco usuarios.";
            case AddUserResult::Added:
                if (storage_.putBytes("settings", &updated, sizeof(updated)) != sizeof(updated)) {
                    return "No se pudo guardar el usuario.";
                }
                config_ = updated;
                return "Usuario agregado a la lista de autorizados.";
        }
        return "No se pudo agregar el usuario.";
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
        const int64_t now = time(nullptr);
        if (chatId <= 0 || !fresh(sent, now)) return;
        rememberMenuChat(sender, chatId);

        const auto shared = message["users_shared"];
        if ((shared["request_id"] | 0) == TelegramMenu::ShareUserRequest) {
            const auto users = shared["users"].as<JsonArrayConst>();
            if (users.size() == 1) {
                sendMessage(chatId, sender, addUser(sender, users[0]["user_id"] | int64_t{0}));
            }
            return;
        }

        const char *text = message["text"] | "";
        if (!*text) return;
        auto &entry = entryFor(sender);
        const uint32_t received = millis();
        if (strcmp(text, TelegramMenu::Cancel) == 0 || strcmp(text, "/cancelar") == 0) {
            entry.input = TelegramMenu::Input::None;
            sendMessage(chatId, sender, "Operación cancelada.");
            return;
        }

        TelegramMenu::Input input = TelegramMenu::Input::None;
        if (strcmp(text, TelegramMenu::Manual) == 0 || strcmp(text, "/manual") == 0) {
            input = TelegramMenu::Input::Manual;
        } else if (strcmp(text, TelegramMenu::Program) == 0 || strcmp(text, "/programar") == 0) {
            input = TelegramMenu::Input::Program;
        }
        if (input != TelegramMenu::Input::None) {
            entry.input = TelegramMenu::Input::None;
            const char *prompt = input == TelegramMenu::Input::Manual ?
                                 TelegramMenu::ManualPrompt : TelegramMenu::ProgramPrompt;
            if (sendMessage(chatId, sender, prompt, true)) {
                entry = {sender, input, millis()};
            }
            return;
        }

        auto command = TelegramMenu::command(text);
        if (command.action == Action::Invalid && *text != '/' && entry.input != TelegramMenu::Input::None) {
            if (!entry.active(received)) {
                entry.input = TelegramMenu::Input::None;
                sendMessage(chatId, sender, "Venció la espera. Volvé a tocar Programar horario o Riego manual.");
                return;
            }
            command = entry.command(text, received);
            if (command.action == Action::Invalid) {
                const char *hint = entry.input == TelegramMenu::Input::Manual ?
                    "Usá una zona (1 o 2) y minutos (1 a 60). Ejemplo: 1 5." :
                    "Usá hora HH:MM y dos duraciones de 1 a 60 minutos. Ejemplo: 06:30 12 8.";
                sendMessage(chatId, sender, hint, true);
                return;
            }
        }
        entry.input = TelegramMenu::Input::None;
        if (command.action == Action::AddUser) {
            sendMessage(chatId, sender, addUser(sender, command.userId));
            return;
        }
        Request request{command, chatId, sender, sent, received};
        if (xQueueSend(requests, &request, 0) != pdTRUE) {
            sendMessage(chatId, sender, "El controlador está ocupado. Volvé a enviar la orden.");
        }
    }

    NetworkConfig &config_;
    Preferences &storage_;
    bool ready_ = false;
    int64_t cursor_ = 0;
    uint32_t lastUpdate_ = 0;
    uint32_t lastPoll_ = 0;
    uint32_t lastSuccessfulPoll_ = 0;
    std::array<TelegramMenu::Entry, MaxUsers> entries_{};
    std::array<MenuChat, MaxUsers> menuChats_{};
    std::array<uint8_t, MaxUsers> shownMenus_{};
    std::array<uint32_t, MaxUsers> menuRetryAt_{};
    uint8_t observedMenuState_ = TelegramMenu::UnknownState;
    uint32_t nextMenuRefresh_ = 0;
    Reply pendingReply_{};
    uint32_t lastReplyAttempt_ = 0;
    uint8_t attempts_ = 0;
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
    Telegram telegram(config, storage);
    connect(config);

    bool wasConnected = false;
    bool ntpStarted = false;
    if (config.needsSetup() && !portal.start()) Serial.println("No se pudo abrir el portal.");
    for (;;) {
        SetupRequest request;
        if (xQueueReceive(setupRequests, &request, 0) == pdTRUE) {
            if (request == SetupRequest::Clear) {
                const NetworkConfig blank;
                if (storage.putBytes("settings", &blank, sizeof(blank)) != sizeof(blank)) {
                    Serial.println("No se pudo borrar la configuración de Wi-Fi y Telegram.");
                    continue;
                }
                if (portal.active()) portal.stop();
                config = blank;
                connect(config);
                xQueueReset(requests);
                telegram.reset();
                telegram.configurationChanged();
                Serial.println("Configuración de Wi-Fi y Telegram borrada.");
            }
            if (!config.needsSetup()) {
                Serial.println("Portal cerrado: ya hay una configuración de Wi-Fi o Telegram.");
            } else if (!portal.active() && !portal.start()) {
                Serial.println("No se pudo abrir el portal.");
            }
        }

        const uint32_t now = millis();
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
            }
        }

        const bool ledOn = portal.active() ? (now / 400) % 2 != 0 : connected;
        digitalWrite(WifiLed, ledOn ? HIGH : LOW);
        if (portal.active()) {
            if (portal.expired(now)) {
                portal.stop();
            } else {
                portal.process();
                if (portal.takeSave()) {
                    delay(200); // Dar tiempo a que el navegador reciba la confirmación.
                    portal.stop();
                    connect(config);
                    telegram.reset();
                    telegram.configurationChanged();
                }
            }
        } else if (connected) {
            telegram.sendQueuedReply();
            telegram.refreshMenus(millis());
            telegram.process(millis());
        }
        delay(20);
    }
}
