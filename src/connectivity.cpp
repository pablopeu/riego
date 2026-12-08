#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_netif.h>
#include <esp_netif_sta_list.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include "connectivity.h"
#include "device.h"
#include "portal_dns.h"

namespace {
constexpr uint8_t WifiLed = 18;
constexpr uint8_t DnsAddress[] = {192, 168, 4, 1};
const IPAddress Mask(255, 255, 255, 0);

bool due(uint32_t now, uint32_t at) {
    return static_cast<int32_t>(now - at) >= 0;
}

template <size_t Size>
bool terminated(const char (&field)[Size]) {
    return strnlen(field, Size) < Size;
}

template <size_t Size>
void assign(char (&field)[Size], const String &value) {
    memset(field, 0, Size);
    memcpy(field, value.c_str(), value.length());
}

bool offerLocalDns() {
    auto *netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (!netif) return false;
    const auto stopped = esp_netif_dhcps_stop(netif);
    if (stopped != ESP_OK && stopped != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) return false;
    esp_netif_dns_info_t dns{};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = static_cast<uint32_t>(ApAddress);
    uint8_t offer = OFFER_DNS;
    const auto setDns = esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);
    const auto advertise = esp_netif_dhcps_option(netif, ESP_NETIF_OP_SET,
                                                  ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
    const auto started = esp_netif_dhcps_start(netif);
    return setDns == ESP_OK && advertise == ESP_OK &&
           (started == ESP_OK || started == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED);
}

bool validSaved(const NetworkConfig &saved) {
    if (saved.schema != 2 || saved.enabled > 1 || !terminated(saved.apName) || !terminated(saved.password) ||
        !terminated(saved.router) || !terminated(saved.routerPassword) || !terminated(saved.token) ||
        !validSsid(saved.apName) || !validPassword(saved.routerPassword, true) ||
        (*saved.router && !validSsid(saved.router))) return false;
    if (strcmp(saved.password, FactoryPassword) == 0) {
        return !saved.enabled && !*saved.router && !*saved.routerPassword && !*saved.token;
    }
    return validPersonalPassword(saved.password) && strlen(saved.token) == 32 &&
           strspn(saved.token, "0123456789abcdef") == 32 && (!saved.enabled || *saved.router);
}
}

void Connectivity::begin() {
    pinMode(WifiLed, OUTPUT);
    digitalWrite(WifiLed, LOW);
    storageReady_ = storage_.begin("riego-net2", false);
    NetworkConfig saved;
    if (storageReady_ && storage_.getBytesLength("settings") == sizeof(saved) &&
        storage_.getBytes("settings", &saved, sizeof(saved)) == sizeof(saved) && validSaved(saved)) {
        config_ = saved;
    }
    Preferences previous;
    if (previous.begin("riego-net", false)) {
        if (previous.isKey("settings") || previous.isKey("menu-chats")) previous.clear();
    }
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    apAt_ = millis();
    staAt_ = apAt_;
    restartStation_ = config_.enabled;
    update();
}

bool Connectivity::save(const NetworkConfig &candidate) {
    if (!storageReady_ || storage_.putBytes("settings", &candidate, sizeof(candidate)) != sizeof(candidate)) {
        return false;
    }
    config_ = candidate;
    return true;
}

bool Connectivity::pending() const {
    return restartAp_ || recovered_ != recoveryRequests.load();
}

bool Connectivity::startAp() {
    dns_.stop();
    if (apUp_) WiFi.softAPdisconnect(true);
    if (!WiFi.softAP(config_.apName, config_.password)) {
        Serial.println("No se pudo iniciar el punto de acceso WPA2.");
        return false;
    }
    // ESP-IDF ya crea esta interfaz con IP 192.168.4.1/24 y DHCP activo.
    // Evitamos reiniciar el DHCP para volver a configurar los mismos valores.
    if (WiFi.softAPIP() != ApAddress || WiFi.softAPSubnetMask() != Mask) {
        if (!WiFi.softAPConfig(ApAddress, ApAddress, Mask)) {
            Serial.println("No se pudo configurar la dirección del punto de acceso.");
            return false;
        }
    }
    const bool announced = offerLocalDns();
    const bool listening = dns_.begin(ApAddress, 53);
    if (announced && listening) Serial.println("Red propia activa en 192.168.4.1 · DNS del portal activo.");
    else Serial.printf("Red propia activa en 192.168.4.1 · DNS anunciado: %d, escucha: %d.\n", announced, listening);
    return true;
}

bool Connectivity::personalize(const String &name, const String &password) {
    NetworkConfig candidate = config_;
    if (!name.isEmpty()) assign(candidate.apName, name);
    if (!password.isEmpty() && password != config_.password) {
        assign(candidate.password, password);
        uint8_t bytes[16];
        esp_fill_random(bytes, sizeof(bytes));
        for (size_t i = 0; i < sizeof(bytes); ++i) {
            snprintf(candidate.token + i * 2, 3, "%02x", bytes[i]);
        }
    }
    if (strcmp(candidate.apName, config_.apName) == 0 &&
        strcmp(candidate.password, config_.password) == 0) return true;
    if (!save(candidate)) return false;
    restartAp_ = true;
    apAt_ = millis() + 750;
    return true;
}

bool Connectivity::configureRouter(bool enabled, bool forget, const String &ssid, const String &password) {
    NetworkConfig candidate = config_;
    candidate.enabled = enabled && !forget;
    if (forget) {
        assign(candidate.router, "");
        assign(candidate.routerPassword, "");
    } else {
        const bool changedName = !ssid.isEmpty() && ssid != candidate.router;
        if (!ssid.isEmpty()) assign(candidate.router, ssid);
        if (changedName || !password.isEmpty()) assign(candidate.routerPassword, password);
    }
    if (candidate.enabled == config_.enabled && strcmp(candidate.router, config_.router) == 0 &&
        strcmp(candidate.routerPassword, config_.routerPassword) == 0) return true;
    if (!save(candidate)) return false;
    restartStation_ = true;
    staAt_ = millis() + 350;
    return true;
}

bool Connectivity::connected() const {
    return config_.enabled && WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
}

const char *Connectivity::routerState() const {
    if (!config_.enabled) return *config_.router ? "Deshabilitado" : "Sin configurar";
    if (connected()) return "Conectado";
    return (connecting_ || restartStation_) ? "Conectando…" : "Sin conexión · reintento automático";
}

bool Connectivity::apEndpoint(const IPAddress &local, const IPAddress &peer) const {
    return local == ApAddress && sameSubnet(uint32_t(peer), uint32_t(ApAddress), uint32_t(Mask));
}

bool Connectivity::direct(const IPAddress &local, const IPAddress &peer) const {
    if (!apUp_ || !apEndpoint(local, peer)) return false;
    // Con el AP como única interfaz Wi-Fi no hay otra red por la que se
    // pueda llegar. El alta funciona aunque todavía no figure el lease DHCP.
    if (WiFi.getMode() == WIFI_MODE_AP) return true;
    // En AP+STA verificamos además que la IP de origen pertenezca a una
    // estación asociada a nuestro AP por DHCP.
    wifi_sta_list_t stations{};
    esp_netif_sta_list_t leases{};
    if (esp_wifi_ap_get_sta_list(&stations) != ESP_OK ||
        esp_netif_get_sta_list(&stations, &leases) != ESP_OK) return false;
    for (int i = 0; i < leases.num; ++i) {
        if (leases.sta[i].ip.addr == uint32_t(peer)) return true;
    }
    return false;
}

void Connectivity::answerDns() {
    const int pending = dns_.parsePacket();
    if (pending <= 0) return;
    uint8_t packet[512];
    if (pending > static_cast<int>(sizeof(packet)) || dns_.read(packet, pending) != pending) {
        dns_.flush();
        return;
    }
    const size_t length = portalDnsReply(packet, pending, sizeof(packet), DnsAddress);
    if (length && dns_.beginPacket(dns_.remoteIP(), dns_.remotePort())) {
        dns_.write(packet, length);
        dns_.endPacket();
    }
}

bool Connectivity::scan() {
    if (scanning_) return true;
    for (auto &network : networks_) network = "";
    if (connecting_) WiFi.disconnect(false, false);
    connecting_ = false;
    retryAt_ = millis() + 16000;
    scanning_ = WiFi.scanNetworks(true, false, false, 120) == WIFI_SCAN_RUNNING;
    scanState_ = scanning_ ? "Buscando redes…" : "No se pudo buscar. Podés ingresar el nombre.";
    if (!scanning_ && !config_.enabled) WiFi.enableSTA(false);
    return scanning_;
}

void Connectivity::updateScan() {
    if (!scanning_) return;
    const int count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return;
    size_t used = 0;
    for (int i = 0; i < count && used < ScanLimit; ++i) {
        const String name = WiFi.SSID(i);
        if (!validSsid({name.c_str(), name.length()})) continue;
        size_t position = 0;
        while (position < used && networks_[position] != name) ++position;
        if (position == used) networks_[used++] = name;
    }
    scanState_ = used ? "Elegí una red o ingresá su nombre." : "No se encontraron redes. Podés ingresar el nombre.";
    cancelScan();
    if (!config_.enabled) WiFi.enableSTA(false);
    else if (!connected()) retryAt_ = millis();
}

void Connectivity::cancelScan() {
    if (scanning_) {
        if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) esp_wifi_scan_stop();
        WiFi.scanDelete();
    }
    scanning_ = false;
}

void Connectivity::startStation() {
    WiFi.setHostname("riego");
    WiFi.begin(config_.router, *config_.routerPassword ? config_.routerPassword : nullptr);
    connecting_ = true;
    retryAt_ = millis() + 15000;
}

void Connectivity::updateStation(uint32_t now) {
    if (restartStation_ && due(now, staAt_)) {
        restartStation_ = false;
        cancelScan();
        WiFi.disconnect(!config_.enabled, false);
        connecting_ = false;
        retryAt_ = now;
    }
    if (restartStation_) return;
    const IPAddress address = connected() ? WiFi.localIP() : IPAddress();
    if (address != mdnsIp_) {
        if (mdnsIp_ != IPAddress()) MDNS.end();
        mdnsIp_ = IPAddress();
        if (address != IPAddress() && MDNS.begin("riego")) {
            MDNS.addService("http", "tcp", 80);
            mdnsIp_ = address;
        }
    }
    if (!config_.enabled || scanning_) return;
    if (address != IPAddress()) {
        connecting_ = false;
        retryAt_ = now + 30000;
    } else if (due(now, retryAt_)) {
        if (connecting_) {
            WiFi.disconnect(false, false);
            connecting_ = false;
            retryAt_ = now + 120000;
        } else {
            startStation();
        }
    }
}

void Connectivity::update() {
    const uint32_t now = millis();
    const uint32_t recovery = recoveryRequests.load();
    if (recovered_ != recovery && due(now, recoveryRetry_)) {
        if (save(NetworkConfig{})) {
            recovered_ = recovery;
            restartStation_ = restartAp_ = true;
            staAt_ = apAt_ = now;
            Serial.println("Acceso restablecido.");
        } else {
            recoveryRetry_ = now + 2000;
            Serial.println("No se pudo restablecer el acceso en NVS.");
        }
    }
    if (restartAp_ && due(now, apAt_)) {
        cancelScan();
        apUp_ = startAp();
        restartAp_ = !apUp_;
        apAt_ = now + 2000;
    }
    updateScan();
    updateStation(now);
    if (apUp_) answerDns();
    digitalWrite(WifiLed, apUp_ ? HIGH : LOW);
}
