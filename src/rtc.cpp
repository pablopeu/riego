#include <Arduino.h>
#include <Wire.h>
#include <ctime>
#include "rtc.h"

namespace {
constexpr uint8_t RtcAddress = 0x68;
constexpr uint8_t RtcControl = 0x0e;
constexpr uint8_t RtcStatus = 0x0f;
constexpr uint8_t OscillatorStopped = 0x80;

bool rtcRead(uint8_t address, uint8_t *data, uint8_t size) {
    Wire.beginTransmission(RtcAddress);
    Wire.write(address);
    if (Wire.endTransmission(false) || Wire.requestFrom(RtcAddress, size) != size) return false;
    for (uint8_t i = 0; i < size; ++i) data[i] = Wire.read();
    return true;
}

bool rtcWrite(uint8_t address, const uint8_t *data, uint8_t size) {
    Wire.beginTransmission(RtcAddress);
    Wire.write(address);
    Wire.write(data, size);
    return Wire.endTransmission() == 0;
}

int fromBcd(uint8_t value) {
    if ((value & 0x0f) > 9 || (value >> 4) > 9) return -1;
    return (value >> 4) * 10 + (value & 0x0f);
}

uint8_t bcd(int value) {
    return (value / 10) * 16 + value % 10;
}

}

int64_t Clock::read() {
    uint8_t data[7], status;
    if (!rtcRead(0, data, sizeof(data)) || !rtcRead(RtcStatus, &status, 1)) {
        reason_ = "DS3231 sin comunicación";
        return InvalidTime;
    }
    if (status & OscillatorStopped) {
        reason_ = "el DS3231 perdió la hora";
        return InvalidTime;
    }
    reason_ = "fecha u hora fuera de rango";
    if ((data[2] & 0xc0) || (data[5] & 0xe0)) return InvalidTime;
    tm fields{};
    fields.tm_year = 100 + fromBcd(data[6]);
    fields.tm_mon = fromBcd(data[5]) - 1;
    fields.tm_mday = fromBcd(data[4]);
    fields.tm_hour = fromBcd(data[2]);
    fields.tm_min = fromBcd(data[1]);
    fields.tm_sec = fromBcd(data[0]);
    if (fields.tm_year < 124 || fields.tm_mon < 0 || fields.tm_mon > 11 ||
        fields.tm_mday < 1 || fields.tm_mday > 31 || fields.tm_hour < 0 ||
        fields.tm_hour > 23 || fields.tm_min < 0 || fields.tm_min > 59 ||
        fields.tm_sec < 0 || fields.tm_sec > 59) return InvalidTime;
    tm normalized = fields;
    const int64_t epoch = mktime(&normalized); // TZ se fija a UTC para todo el firmware.
    if (!validUtc(epoch) || normalized.tm_mon != fields.tm_mon ||
        normalized.tm_mday != fields.tm_mday) return InvalidTime;
    reason_ = "válido";
    return epoch;
}

bool Clock::set(int64_t value, uint32_t now) {
    if (!validUtc(value)) return false;
    const time_t epoch = value;
    uint8_t control, status;
    if (!rtcRead(RtcControl, &control, 1) || !rtcRead(RtcStatus, &status, 1)) return false;
    tm fields{};
    if (!gmtime_r(&epoch, &fields)) return false;
    const uint8_t data[] = {
        bcd(fields.tm_sec), bcd(fields.tm_min), bcd(fields.tm_hour),
        bcd(fields.tm_wday + 1), bcd(fields.tm_mday), bcd(fields.tm_mon + 1),
        bcd(fields.tm_year - 100),
    };
    control &= ~uint8_t{0x80}; // EOSC a cero para que siga oscilando con la pila.
    status &= ~OscillatorStopped;
    const bool written = rtcWrite(RtcControl, &control, 1) && rtcWrite(0, data, sizeof(data)) &&
                         rtcWrite(RtcStatus, &status, 1);
    utc_ = lastObserved_ = read();
    lastRead_ = lastChange_ = now;
    return written && utc_ >= value && utc_ - value <= 1;
}

void Clock::begin() {
    setenv("TZ", "UTC0", 1);
    tzset();
    Wire.begin(21, 22, 100000);
    Wire.setTimeOut(25);
    utc_ = lastObserved_ = read();
    lastRead_ = lastChange_ = millis();
}

bool Clock::update(uint32_t now) {
    const uint32_t elapsed = now - lastRead_;
    if (elapsed < 200) return false;
    lastRead_ = now;
    const int64_t previous = utc_;
    utc_ = read();
    if (utc_ != lastObserved_) {
        lastObserved_ = utc_;
        lastChange_ = now;
    }
    if (utc_ != InvalidTime && now - lastChange_ > 3000) {
        reason_ = "El DS3231 no avanza";
        utc_ = InvalidTime;
    }
    return utc_ != InvalidTime && previous != InvalidTime &&
           (utc_ < previous || utc_ - previous > elapsed / 1000 + 2);
}
