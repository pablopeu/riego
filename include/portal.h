#pragma once

#include <Preferences.h>
#include <WebServer.h>
#include "device.h"

class Portal {
public:
    Portal(NetworkConfig &config, Preferences &storage);
    bool start();
    void stop();
    bool active() const { return active_; }
    bool expired(uint32_t now) const { return now - opened_ >= 600000; }
    bool takeSave();
    void process() { server_.handleClient(); }

private:
    bool checkInterface();
    void form(int status = 200, const char *error = "");
    void save();
    void headers();

    NetworkConfig &config_;
    Preferences &storage_;
    WebServer server_{80};
    char nonce_[33]{};
    uint32_t opened_ = 0;
    bool active_ = false;
    bool saved_ = false;
};
