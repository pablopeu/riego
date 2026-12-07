#pragma once

#include <Preferences.h>
#include <WebServer.h>
#include <WiFiUdp.h>
#include "device.h"

class Portal {
public:
    Portal(NetworkConfig &config, Preferences &storage);
    bool start(bool recovery = false);
    void stop();
    bool active() const { return active_; }
    bool expired(uint32_t now) const { return now - opened_ >= 600000; }
    bool takeSave(bool &botChanged);
    void process();

private:
    bool checkInterface();
    void redirect();
    void form(int status = 200, const char *error = "");
    void save();
    void headers();

    NetworkConfig &config_;
    Preferences &storage_;
    WebServer server_{80};
    WiFiUDP dns_;
    char nonce_[33]{};
    uint32_t opened_ = 0;
    bool active_ = false;
    bool recovery_ = false;
    bool saved_ = false;
    bool botChanged_ = false;
};
