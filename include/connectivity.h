#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <WiFiUdp.h>
#include "access.h"

struct NetworkConfig {
    uint32_t schema = 2;
    uint8_t enabled = 0;
    char apName[33] = "Riego";
    char password[64] = "riego123";
    char token[33]{};
    char router[33]{};
    char routerPassword[64]{};
};

const IPAddress ApAddress(192, 168, 4, 1);

class Connectivity {
public:
    void begin();
    void update();
    bool personalize(const String &name, const String &password);
    bool configureRouter(bool enabled, bool forget, const String &ssid, const String &password);
    bool scan();
    bool apEndpoint(const IPAddress &local, const IPAddress &peer) const;
    bool direct(const IPAddress &local, const IPAddress &peer) const;
    bool pending() const;
    bool connected() const;
    const char *routerState() const;
    const NetworkConfig &config() const { return config_; }
    const String *networks() const { return networks_; }
    const char *scanState() const { return scanState_; }
    static constexpr size_t ScanLimit = 16;
private:
    bool save(const NetworkConfig &candidate);
    bool startAp();
    void startStation();
    void updateStation(uint32_t now);
    void updateScan();
    void cancelScan();
    void answerDns();

    Preferences storage_;
    NetworkConfig config_;
    WiFiUDP dns_;
    String networks_[ScanLimit];
    const char *scanState_ = "";
    IPAddress mdnsIp_;
    uint32_t recovered_ = 0;
    uint32_t recoveryRetry_ = 0;
    uint32_t apAt_ = 0;
    uint32_t staAt_ = 0;
    uint32_t retryAt_ = 0;
    bool restartAp_ = true;
    bool restartStation_ = false;
    bool apUp_ = false;
    bool scanning_ = false;
    bool connecting_ = false;
    bool storageReady_ = false;
};
