#include "portal.h"
#include <WiFi.h>
#include <esp_system.h>

namespace {
constexpr char PageTop[] = R"HTML(<!doctype html>
<html lang="es-AR">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Configurar riego</title>
<style>
:root{color-scheme:light;--ink:#182f28;--muted:#435b51;--line:#738d81;--action:#176347;accent-color:var(--action)}
*{box-sizing:border-box}
body{margin:0;background:#edf3ee;color:var(--ink);font:1rem/1.5 system-ui,sans-serif}
main{max-width:38rem;margin:0 auto;padding:clamp(1rem,5vw,2rem)}
h1{font-size:2rem;line-height:1.12;letter-spacing:-.035em;margin:0 0 .6rem;text-wrap:balance}
h2{font-size:1.2rem;margin:0 0 .65rem}
p{margin:0 0 1rem;color:var(--muted)}
section{border-top:1px solid #aec0b5;padding:1.2rem 0 .65rem}
label{display:block;font-weight:650;margin-bottom:.25rem}
input:not([type=checkbox]),button{width:100%;min-height:2.85rem;border-radius:.45rem;font:inherit}
input:not([type=checkbox]){color:var(--ink);background:#fff;border:1px solid var(--line);padding:.55rem .7rem}
input:focus-visible,button:focus-visible{outline:3px solid #19694b;outline-offset:3px}
.field{margin-bottom:.8rem}
.check{display:flex;align-items:center;gap:.5rem;min-height:2.75rem}
.check input{width:1.15rem;height:1.15rem;margin:0}
.users{display:grid;gap:.65rem;grid-template-columns:repeat(2,minmax(0,1fr))}
button{background:var(--action);color:#fff;border:0;padding:.65rem 1rem;font-weight:700;cursor:pointer}
button:hover{background:#124f39}
button:active{background:#0c3c2b}
.error{border:1px solid #a13226;background:#fff4f1;color:#872c22;padding:.65rem .8rem;border-radius:.45rem}
::selection{background:#d0e9d7;color:var(--ink)}
@media(max-width:25rem){.users{grid-template-columns:1fr}}
</style>
<main><h1>Configurar riego</h1>)HTML";

String escapeHtml(const char *text) {
    String escaped;
    while (*text) {
        switch (*text) {
            case '&': escaped += F("&amp;"); break;
            case '<': escaped += F("&lt;"); break;
            case '>': escaped += F("&gt;"); break;
            case '"': escaped += F("&quot;"); break;
            case '\'': escaped += F("&#39;"); break;
            default: escaped += *text; break;
        }
        ++text;
    }
    return escaped;
}
}

Portal::Portal(NetworkConfig &config, Preferences &storage) : config_(config), storage_(storage) {
    server_.on("/", HTTP_GET, [this] { if (checkInterface()) form(); });
    server_.on("/guardar", HTTP_POST, [this] { if (checkInterface()) save(); });
    server_.onNotFound([this] {
        if (checkInterface()) server_.send(404, "text/plain", "Abrí http://192.168.4.1/");
    });
}

bool Portal::start() {
    uint8_t random[16];
    esp_fill_random(random, sizeof(random));
    for (size_t i = 0; i < sizeof(random); ++i) snprintf(nonce_ + i * 2, 3, "%02x", random[i]);

    char password[21]{};
    if (storage_.getString("ap-pass", password, sizeof(password)) != sizeof(password)) {
        esp_fill_random(random, sizeof(random));
        for (size_t i = 0; i < 10; ++i) snprintf(password + i * 2, 3, "%02x", random[i]);
        if (storage_.putString("ap-pass", password) != strlen(password)) {
            Serial.println("No se pudo guardar la clave del AP. Esta clave vale hasta reiniciar.");
        }
    }
    char name[24];
    snprintf(name, sizeof(name), "Riego-%06lx", static_cast<unsigned long>(ESP.getEfuseMac() & 0xffffff));
    if (!WiFi.softAP(name, password, 1, false, 2)) return false;
    server_.begin();
    opened_ = millis();
    active_ = true;
    Serial.printf("Portal %s · clave Wi-Fi %s · http://%s/ · ventana 10 min\n",
                  name, password, WiFi.softAPIP().toString().c_str());
    return true;
}

void Portal::stop() {
    server_.stop();
    WiFi.softAPdisconnect(true);
    active_ = false;
    Serial.println("Portal cerrado");
}

bool Portal::takeSave() {
    const bool result = saved_;
    saved_ = false;
    return result;
}

bool Portal::checkInterface() {
    if (active_ && server_.client().localIP() == WiFi.softAPIP()) return true;
    server_.send(403, "text/plain", "Solo desde el Wi-Fi de configuración.");
    return false;
}

void Portal::headers() {
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("Referrer-Policy", "no-referrer");
    server_.sendHeader("X-Content-Type-Options", "nosniff");
    server_.sendHeader("Content-Security-Policy",
                       "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'");
}

void Portal::form(int status, const char *error) {
    String page;
    page.reserve(5900);
    page = FPSTR(PageTop);
    if (*error) page += String(F("<p class=error role=alert>")) + error + F("</p>");
    page += String(F("<form method=post action=/guardar><input type=hidden name=nonce value=\"")) +
        nonce_ + F("\"><section aria-labelledby=wifi><h2 id=wifi>Wi-Fi</h2>"
                    "<div class=field><label for=ssid>Nombre de la red</label>"
                    "<input id=ssid name=ssid required maxlength=32 value=\"") +
        escapeHtml(config_.ssid) + F("\"></div><div class=field>"
        "<label for=wifi-pass>Contraseña de la red</label>"
        "<input id=wifi-pass name=wifi_pass type=password maxlength=64 autocomplete=new-password "
        "aria-describedby=wifi-help></div>"
        "<p id=wifi-help>Si la red es la misma, dejá la contraseña vacía para conservarla.</p>"
        "</section><section aria-labelledby=telegram><h2 id=telegram>Telegram</h2>"
        "<div class=field><label for=token>Token del bot</label>"
        "<input id=token name=token type=password maxlength=128 autocomplete=new-password "
        "aria-describedby=token-help></div><p id=token-help>");
    page += config_.token[0] ? F("Ya hay un token guardado. Dejá el campo vacío para conservarlo.") :
                              F("Pegá el token de BotFather para habilitar el bot.");
    page += F("</p><label class=check><input type=checkbox name=clear_bot value=1>"
              "Borrar el token guardado</label><p id=users-help>"
              "Ingresá hasta cinco IDs numéricos de Telegram. Cada campo vacío queda sin acceso.</p><div class=users>");
    for (size_t i = 0; i < MaxUsers; ++i) {
        char field[250];
        char value[22]{};
        if (config_.users[i]) snprintf(value, sizeof(value), "%lld", static_cast<long long>(config_.users[i]));
        const unsigned slot = i + 1;
        snprintf(field, sizeof(field),
                 "<div class=field><label for=u%u>Usuario %u</label><input id=u%u name=u%u "
                 "inputmode=numeric pattern=\"[0-9]+\" maxlength=19 aria-describedby=users-help value=\"%s\"></div>",
                 slot, slot, slot, slot, value);
        page += field;
    }
    page += F("</div></section><button type=submit>Guardar configuración</button></form></main></html>");
    headers();
    server_.send(status, "text/html; charset=utf-8", page);
}

void Portal::save() {
    if (server_.arg("nonce") != nonce_) {
        form(403, "La sesión venció. Volvé a completar el formulario.");
        return;
    }

    NetworkConfig candidate = config_;
    const String ssid = server_.arg("ssid");
    const String password = server_.arg("wifi_pass");
    const String token = server_.arg("token");
    if (!ssid.length() || ssid.length() >= sizeof(candidate.ssid) ||
        ssid.length() != strlen(ssid.c_str()) || password.length() != strlen(password.c_str()) ||
        (password.length() && (password.length() < 8 || password.length() > 63))) {
        form(400, "Ingresá una red de hasta 32 bytes y una contraseña de 8 a 63 caracteres si corresponde.");
        return;
    }
    if (password.length() || ssid != candidate.ssid) {
        snprintf(candidate.password, sizeof(candidate.password), "%s", password.c_str());
    }
    snprintf(candidate.ssid, sizeof(candidate.ssid), "%s", ssid.c_str());
    if (server_.hasArg("clear_bot")) {
        memset(candidate.token, 0, sizeof(candidate.token));
    } else if (token.length()) {
        if (token.length() >= sizeof(candidate.token) || token.length() != strlen(token.c_str()) ||
            !validBotToken(token.c_str())) {
            form(400, "El token no tiene el formato de BotFather. Revisalo y volvé a ingresarlo.");
            return;
        }
        snprintf(candidate.token, sizeof(candidate.token), "%s", token.c_str());
    }

    for (size_t i = 0; i < MaxUsers; ++i) {
        const String id = server_.arg(String("u") + (i + 1));
        if (id.length() > 19 || id.length() != strlen(id.c_str()) ||
            !parseUserId(id.c_str(), candidate.users[i])) {
            form(400, "Los IDs deben ser números positivos de hasta 64 bits.");
            return;
        }
        if (!candidate.users[i]) continue;
        for (size_t j = 0; j < i; ++j) {
            if (candidate.users[j] == candidate.users[i]) {
                form(400, "Ingresá cada ID una sola vez.");
                return;
            }
        }
    }
    if (storage_.putBytes("settings", &candidate, sizeof(candidate)) != sizeof(candidate)) {
        form(500, "No se pudo guardar la configuración. Volvé a intentarlo.");
        return;
    }
    config_ = candidate;
    saved_ = true;
    headers();
    server_.send(200, "text/html; charset=utf-8",
                 String(FPSTR(PageTop)) + F("<p>Configuración guardada. El portal se cierra cuando el ESP32 "
                 "se conecta a tu red. Si no logra conectarse, podés corregir los datos "
                 "mientras la ventana siga abierta.</p><p><a href=/>Volver al formulario</a></p></main></html>"));
}
