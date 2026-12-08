#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <WiFi.h>

#include "access.h"
#include "connectivity.h"
#include "device.h"
#include "web_assets.h"

namespace {
constexpr char ApUrl[] = "http://192.168.4.1/";
constexpr char Mdns[] = "riego.local";
constexpr char FormType[] = "application/x-www-form-urlencoded";

std::string_view view(const String &value) {
    return {value.c_str(), value.length()};
}

bool matchesHost(const String &host, const String &address) {
    return host.equalsIgnoreCase(address) || host.equalsIgnoreCase(address + ":80");
}

class LocalServer {
public:
    void run() {
        network.begin();
        const char *headers[] = {"Origin", "X-Riego", "Content-Type", "Cookie"};
        http.collectHeaders(headers, sizeof(headers) / sizeof(*headers));
        http.on("/", HTTP_GET, [&] { asset("text/html; charset=utf-8", WebIndex, sizeof(WebIndex)); });
        http.on("/style.css", HTTP_GET, [&] { asset("text/css; charset=utf-8", WebStyle, sizeof(WebStyle)); });
        http.on("/app.js", HTTP_GET, [&] { asset("text/javascript; charset=utf-8", WebScript, sizeof(WebScript)); });
        http.on("/api/access", HTTP_GET, [&] { if (hostAllowed()) describeAccess(); });
        http.on("/api/access", HTTP_POST, [&] { if (mutation()) changeAccess(); });
        http.on("/api/login", HTTP_POST, [&] { if (mutation()) login(); });
        http.on("/api/status", HTTP_GET, [&] { if (authorized()) control({}); });
        http.on("/api/settings", HTTP_GET, [&] { if (authorized()) settings(); });
        http.on("/api/schedule", HTTP_POST, [&] { if (authorizedMutation()) schedule(); });
        http.on("/api/automatic", HTTP_POST, [&] { if (authorizedMutation()) automatic(); });
        http.on("/api/manual", HTTP_POST, [&] { if (authorizedMutation()) manual(); });
        http.on("/api/stop", HTTP_POST, [&] { if (authorizedMutation()) control({Action::Stop}); });
        http.on("/api/sync", HTTP_POST, [&] { if (authorizedMutation()) clock(Action::Sync); });
        http.on("/api/offset", HTTP_POST, [&] { if (authorizedMutation()) clock(Action::Offset); });
        http.on("/api/router", HTTP_POST, [&] { if (authorizedMutation()) router(); });
        http.on("/api/scan", HTTP_POST, [&] {
            if (authorizedMutation()) {
                if (network.scan()) okay();
                else error(503, "No se pudo buscar. Podés ingresar el nombre de la red.");
            }
        });
        http.onNotFound([&] {
            if (!hostAllowed()) return;
            if (portalProbe()) redirect();
            else error(404, "Ruta desconocida.");
        });
        http.begin();
        for (;;) {
            network.update();
            http.handleClient();
            delay(4);
        }
    }

private:
    void headers() {
        http.sendHeader("Cache-Control", "no-store");
        http.sendHeader("X-Content-Type-Options", "nosniff");
        http.sendHeader("X-Frame-Options", "DENY");
        http.sendHeader("Referrer-Policy", "no-referrer");
        http.sendHeader("Content-Security-Policy",
                        "default-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'");
    }

    void json(int code, const JsonDocument &doc) {
        String payload;
        serializeJson(doc, payload);
        headers();
        http.send(code, "application/json; charset=utf-8", payload);
    }

    void error(int code, const char *message) {
        JsonDocument doc;
        doc["error"] = message;
        json(code, doc);
    }

    void okay() {
        JsonDocument doc;
        doc["ok"] = true;
        json(200, doc);
    }

    void redirect() {
        headers();
        http.sendHeader("Location", ApUrl, true);
        http.send(302, "text/plain", "Abrí http://192.168.4.1/");
    }

    bool isDirect() {
        auto client = http.client();
        return network.direct(client.localIP(), client.remoteIP());
    }

    bool portalProbe() {
        // Redirigir HTTP ayuda al detector cautivo. Esto no otorga acceso a la API.
        auto client = http.client();
        return (http.method() == HTTP_GET || http.method() == HTTP_HEAD) &&
               network.apEndpoint(client.localIP(), client.remoteIP()) && !http.uri().startsWith("/api/");
    }

    bool hostAllowed() {
        const auto host = http.hostHeader();
        const auto endpoint = http.client().localIP();
        if (endpoint == ApAddress && matchesHost(host, "192.168.4.1")) return true;
        if (endpoint != ApAddress && network.connected() && endpoint == WiFi.localIP() &&
            (matchesHost(host, Mdns) || matchesHost(host, endpoint.toString()))) return true;
        if (portalProbe()) redirect();
        else error(403, "Abrí la interfaz desde la dirección local del controlador.");
        return false;
    }

    bool mutation() {
        if (!hostAllowed()) return false;
        if (!localMutation(view(http.hostHeader()), view(http.header("Origin")), view(http.header("X-Riego")),
                           view(http.header("Content-Type")))) {
            error(403, "Solicitud rechazada.");
            return false;
        }
        return true;
    }

    Access access() {
        const auto &config = network.config();
        return accessLevel(isDirect(), strcmp(config.password, FactoryPassword) != 0,
                           hasSession(view(http.header("Cookie")), config.token), network.pending());
    }

    bool authorized() {
        if (!hostAllowed()) return false;
        switch (access()) {
            case Access::Authorized: return true;
            case Access::Login: error(401, "Ingresá la contraseña personal."); break;
            case Access::Setup: error(403, "Primero establecé tu contraseña personal."); break;
            case Access::Pending: error(503, "La red propia se está actualizando."); break;
            case Access::Blocked: error(403, "Conectate a la red Wi-Fi propia de Riego para configurar el acceso."); break;
        }
        return false;
    }

    bool authorizedMutation() {
        return mutation() && authorized();
    }

    void asset(const char *type, const uint8_t *bytes, size_t size) {
        if (!hostAllowed()) return;
        headers();
        http.sendHeader("Content-Encoding", "gzip");
        http.send_P(200, type, reinterpret_cast<const char *>(bytes), size);
    }

    void describeAccess() {
        JsonDocument doc;
        switch (access()) {
            case Access::Setup: doc["access"] = "setup"; break;
            case Access::Login: doc["access"] = "login"; break;
            case Access::Authorized: doc["access"] = "authorized"; break;
            case Access::Pending: doc["access"] = "pending"; break;
            case Access::Blocked: doc["access"] = "blocked"; break;
        }
        doc["version"] = RIEGO_VERSION;
        json(200, doc);
    }

    void setSession() {
        http.sendHeader("Set-Cookie", String(AdminCookie) + "=" + network.config().token +
                        "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict");
    }

    void login() {
        if (access() != Access::Login) {
            error(403, "El inicio de sesión está disponible desde la red doméstica.");
            return;
        }
        const uint32_t now = millis();
        if (http.client().remoteIP() == lastLoginIp && now - lastLoginFailure < 1500) {
            error(429, "Esperá un momento y volvé a intentar.");
            return;
        }
        if (!sameSecret(view(http.arg("password")), network.config().password)) {
            lastLoginIp = http.client().remoteIP();
            lastLoginFailure = now;
            error(401, "Contraseña incorrecta.");
            return;
        }
        setSession();
        okay();
    }

    void changeAccess() {
        const auto current = access();
        if (current != Access::Authorized && current != Access::Setup) {
            error(403, "Acceso restringido.");
            return;
        }
        const String name = http.arg("name");
        const String password = http.arg("password");
        if ((!name.isEmpty() && !validSsid(view(name))) ||
            ((current == Access::Setup || !password.isEmpty()) && !validPersonalPassword(view(password)))) {
            error(400, "Usá una contraseña personal de 8 a 63 caracteres ASCII y un nombre de hasta 32 bytes.");
            return;
        }
        const bool direct = isDirect();
        const bool changed = (!name.isEmpty() && name != network.config().apName) ||
                             (!password.isEmpty() && password != network.config().password);
        if (!network.personalize(name, password)) {
            error(500, "No se pudo guardar el acceso.");
            return;
        }
        if (!direct && !password.isEmpty()) setSession();
        JsonDocument doc;
        doc["ok"] = true;
        doc["reconnect"] = direct && changed;
        doc["name"] = network.config().apName;
        json(200, doc);
    }

    bool integer(const char *key, int64_t min, int64_t max, int64_t &out) {
        return parseInteger(view(http.arg(key)), min, max, out);
    }

    void schedule() {
        int64_t minute, zone1, zone2, days;
        if (!integer("minute", 0, 1439, minute) || !integer("zone1", 1, 60, zone1) ||
            !integer("zone2", 1, 60, zone2) || !integer("days", 0, 127, days)) {
            error(400, "Revisá el horario, los días y las duraciones de 1 a 60 minutos.");
            return;
        }
        control({Action::Program, minute, static_cast<uint8_t>(zone1), static_cast<uint8_t>(zone2),
                 static_cast<uint8_t>(days)});
    }

    void automatic() {
        int64_t enabled;
        if (integer("enabled", 0, 1, enabled)) control({enabled ? Action::Enable : Action::Pause});
        else error(400, "Modo automático inválido.");
    }

    void manual() {
        int64_t zone;
        if (integer("zone", 1, 2, zone)) control({Action::Manual, zone});
        else error(400, "Zona inválida.");
    }

    void clock(Action action) {
        int64_t value;
        const bool valid = action == Action::Sync ? integer("utc", EarliestUtc, LatestUtc, value) :
                                                   integer("offset", -720, 840, value);
        if (valid) control({action, value});
        else error(400, "Fecha, hora o desplazamiento fuera de rango.");
    }

    void router() {
        int64_t enabled = 0;
        const bool forget = http.arg("forget") == "1";
        if (!forget && !integer("enabled", 0, 1, enabled)) {
            error(400, "Estado de conexión inválido.");
            return;
        }
        const String ssid = http.arg("ssid");
        const String password = http.arg("password");
        if (!forget && ((!ssid.isEmpty() && !validSsid(view(ssid))) || !validPassword(view(password), true) ||
                        (enabled && ssid.isEmpty() && !*network.config().router))) {
            error(400, "Revisá el nombre y la contraseña de la red doméstica.");
            return;
        }
        if (network.configureRouter(!forget && enabled, forget, ssid, password)) okay();
        else error(500, "No se pudo guardar la red doméstica.");
    }

    void control(Command command) {
        Status status{};
        Result result;
        if (!exchange(command, status, result)) {
            error(503, "El controlador no respondió. Verificá el estado antes de volver a intentar.");
            return;
        }
        switch (result) {
            case Result::StorageError:
                if (command.action == Action::Pause || command.action == Action::Stop) {
                    error(500, "Riego detenido. No se pudo guardar el cambio.");
                } else {
                    error(500, "No se pudo guardar el cambio.");
                }
                return;
            case Result::Busy: error(409, "El controlador está ocupado."); return;
            case Result::Invalid: error(400, "Datos fuera de rango."); return;
            case Result::ClockError: error(500, "No se pudo sincronizar el RTC."); return;
            case Result::Ok: break;
        }

        JsonDocument doc;
        doc["version"] = RIEGO_VERSION;
        doc["utc"] = status.utc;
        doc["rtc"] = status.rtcReason;
        doc["next"] = status.next;
        doc["phase"] = static_cast<uint8_t>(status.phase);
        doc["remaining"] = status.remainingSeconds;
        doc["storageError"] = status.storageError;
        doc["uptime"] = status.uptimeSeconds;
        auto schedule = doc["schedule"].to<JsonObject>();
        schedule["enabled"] = status.schedule.enabled != 0;
        schedule["minute"] = status.schedule.minute;
        schedule["days"] = status.schedule.days;
        schedule["zone1"] = status.schedule.zone1;
        schedule["zone2"] = status.schedule.zone2;
        schedule["offset"] = status.schedule.offset;
        json(200, doc);
    }

    void settings() {
        JsonDocument doc;
        const auto &config = network.config();
        doc["ap"] = config.apName;
        doc["direct"] = isDirect();
        doc["enabled"] = config.enabled != 0;
        doc["ssid"] = config.router;
        doc["state"] = network.routerState();
        doc["scan"] = network.scanState();
        const bool connected = network.connected();
        doc["ip"] = connected ? WiFi.localIP().toString() : String();
        doc["mdns"] = connected ? Mdns : "";
        if (connected) doc["rssi"] = WiFi.RSSI();
        auto networks = doc["networks"].to<JsonArray>();
        for (size_t i = 0; i < Connectivity::ScanLimit && !network.networks()[i].isEmpty(); ++i) {
            networks.add(network.networks()[i]);
        }
        json(200, doc);
    }

    Connectivity network;
    WebServer http{80};
    IPAddress lastLoginIp;
    uint32_t lastLoginFailure = 0;
};
}

void networkTask(void *) {
    static LocalServer server;
    server.run();
}
