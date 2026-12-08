#pragma once

#include <cstdint>
#include <string_view>
#include "controller.h"

constexpr char FactorySsid[] = "Riego";
constexpr char FactoryPassword[] = "riego123";
constexpr char AdminCookie[] = "riego_session";

enum class Access { Setup, Login, Authorized, Pending, Blocked };

bool sameSubnet(uint32_t first, uint32_t second, uint32_t mask);
bool validSsid(std::string_view value);
bool validPassword(std::string_view value, bool allowEmpty);
bool validPersonalPassword(std::string_view value);
bool sameSecret(std::string_view supplied, std::string_view expected);
bool hasSession(std::string_view cookies, std::string_view token);
bool localMutation(std::string_view host, std::string_view origin, std::string_view marker,
                   std::string_view contentType);
Access accessLevel(bool direct, bool personal, bool session, bool resetting);
bool parseInteger(std::string_view value, int64_t min, int64_t max, int64_t &out);
