#include "portal.h"
#include "portal_dns.h"
#include <WiFi.h>
#include <esp_netif.h>
#include <esp_system.h>
#include <dhcpserver/dhcpserver.h>

namespace {
constexpr char PageTop[] = R"HTML(<!doctype html>
<html lang="es-AR">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Configurar Riego Allende</title>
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
input,button{width:100%;min-height:2.85rem;border-radius:.45rem;font:inherit}
input{color:var(--ink);background:#fff;border:1px solid var(--line);padding:.55rem .7rem}
input:focus-visible,button:focus-visible{outline:3px solid #19694b;outline-offset:3px}
.field{margin-bottom:.8rem}
.users{display:grid;gap:.65rem;grid-template-columns:repeat(2,minmax(0,1fr))}
button{background:var(--action);color:#fff;border:0;padding:.65rem 1rem;font-weight:700;cursor:pointer}
button:hover{background:#124f39}
button:active{background:#0c3c2b}
.error{border:1px solid #a13226;background:#fff4f1;color:#872c22;padding:.65rem .8rem;border-radius:.45rem}
::selection{background:#d0e9d7;color:var(--ink)}
@media(max-width:25rem){.users{grid-template-columns:1fr}}
</style>
<main><h1>Configurar Riego Allende</h1>)HTML";

constexpr char PortalSsid[] = "Riego Allende";
constexpr uint8_t Address[] = {192, 168, 4, 1};
constexpr char PortalUrl[] = "http://192.168.4.1/";

bool offerLocalDns(IPAddress address) {
    auto *netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (!netif) return false;
    const auto stopped = esp_netif_dhcps_stop(netif);
    if (stopped != ESP_OK && stopped != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) return false;
    esp_netif_dns_info_t dns{};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = static_cast<uint32_t>(address);
    uint8_t offer = OFFER_DNS;
    const auto dnsResult = esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);
    const auto offerResult = esp_netif_dhcps_option(netif, ESP_NETIF_OP_SET,
                                                  ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
    const auto started = esp_netif_dhcps_start(netif);
    return dnsResult == ESP_OK && offerResult == ESP_OK && started == ESP_OK;
}
}

Portal::Portal(NetworkConfig &config, Preferences &storage) : config_(config), storage_(storage) {
    server_.on("/", HTTP_GET, [this] {
        if (!checkInterface()) return;
        const String host = server_.hostHeader();
        const String ip = WiFi.softAPIP().toString();
        if (host.isEmpty() || host == ip || host == ip + ":80") {
            form();
        } else {
            redirect();
        }
    });
    server_.on("/guardar", HTTP_POST, [this] { if (checkInterface()) save(); });
    server_.onNotFound([this] {
        if (!checkInterface()) return;
        if (server_.method() == HTTP_GET || server_.method() == HTTP_HEAD) {
            redirect();
        } else {
            server_.send(404, "text/plain", "Ruta desconocida.");
        }
    });
}

bool Portal::start() {
    if (!config_.needsSetup()) return false;
    uint8_t random[16];
    esp_fill_random(random, sizeof(random));
    for (size_t i = 0; i < sizeof(random); ++i) snprintf(nonce_ + i * 2, 3, "%02x", random[i]);

    const IPAddress address(Address);
    if (!WiFi.softAPConfig(address, address, IPAddress(255, 255, 255, 0)) ||
        !WiFi.softAP(PortalSsid, nullptr, 1, false, 2)) {
        WiFi.softAPdisconnect(true);
        return false;
    }
    const bool dnsReady = dns_.begin(address, 53);
    const bool advertised = dnsReady && offerLocalDns(address);
    if (!advertised) Serial.println("Aviso: detección automática del portal no disponible.");
    server_.begin();
    opened_ = millis();
    active_ = true;
    Serial.printf("Portal %s · red abierta · http://%s/ · ventana 10 min\n",
                  PortalSsid, WiFi.softAPIP().toString().c_str());
    return true;
}

void Portal::stop() {
    dns_.stop();
    server_.stop();
    WiFi.softAPdisconnect(true);
    active_ = false;
    Serial.println("Portal cerrado");
}

void Portal::process() {
    const int pending = dns_.parsePacket();
    if (pending > 0) {
        uint8_t packet[512];
        if (static_cast<size_t>(pending) <= sizeof(packet) &&
            dns_.read(packet, pending) == pending) {
            const size_t length = portalDnsReply(packet, pending, sizeof(packet), Address);
            if (length && dns_.beginPacket(dns_.remoteIP(), dns_.remotePort())) {
                dns_.write(packet, length);
                dns_.endPacket();
            }
        } else {
            dns_.flush();
        }
    }
    server_.handleClient();
}

void Portal::redirect() {
    server_.sendHeader("Location", PortalUrl);
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(302, "text/plain", "Configurá Riego Allende en http://192.168.4.1/");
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
                    "<input id=ssid name=ssid required maxlength=32></div><div class=field>"
        "<label for=wifi-pass>Contraseña de la red</label>"
        "<input id=wifi-pass name=wifi_pass type=password maxlength=64 autocomplete=new-password "
        "aria-describedby=wifi-help></div>"
        "<p id=wifi-help>Dejá la contraseña vacía si tu red Wi-Fi es abierta.</p>"
        "</section><section aria-labelledby=telegram><h2 id=telegram>Telegram</h2>"
        "<div class=field><label for=token>Token del bot</label>"
        "<input id=token name=token type=password maxlength=128 autocomplete=new-password "
        "aria-describedby=token-help></div><p id=token-help>"
        "Pegá el token de BotFather. Si lo dejás vacío, Telegram queda deshabilitado.</p><p id=users-help>"
        "Ingresá hasta cinco IDs numéricos de Telegram. El primero será el administrador. "
        "Cada campo vacío queda sin acceso.</p><div class=users>");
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
    if (!config_.needsSetup()) {
        server_.send(409, "text/plain", "La configuración ya está guardada.");
        return;
    }
    if (server_.arg("nonce") != nonce_) {
        form(403, "La sesión venció. Volvé a completar el formulario.");
        return;
    }

    NetworkConfig candidate;
    const String ssid = server_.arg("ssid");
    const String password = server_.arg("wifi_pass");
    const String token = server_.arg("token");
    if (!ssid.length() || ssid.length() >= sizeof(candidate.ssid) ||
        ssid.length() != strlen(ssid.c_str()) || password.length() != strlen(password.c_str()) ||
        (password.length() && (password.length() < 8 || password.length() > 63))) {
        form(400, "Ingresá una red de hasta 32 bytes y una contraseña de 8 a 63 caracteres si corresponde.");
        return;
    }
    snprintf(candidate.password, sizeof(candidate.password), "%s", password.c_str());
    snprintf(candidate.ssid, sizeof(candidate.ssid), "%s", ssid.c_str());
    if (token.length()) {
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
                 String(FPSTR(PageTop)) + F("<p>Configuración guardada. El portal se cierra y el ESP32 "
                 "intenta conectarse a tu red Wi-Fi.</p></main></html>"));
}
