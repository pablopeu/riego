#include "access.h"

bool sameSubnet(uint32_t first, uint32_t second, uint32_t mask) {
    return (first & mask) == (second & mask);
}

bool validSsid(std::string_view value) {
    if (value.empty() || value.size() > 32) return false;
    for (unsigned char byte : value) {
        if (byte < 32 || byte == 127) return false;
    }
    return true;
}

bool validPassword(std::string_view value, bool allowEmpty) {
    if (value.empty()) return allowEmpty;
    if (value.size() < 8 || value.size() > 63) return false;
    for (unsigned char byte : value) {
        if (byte < 32 || byte > 126) return false;
    }
    return true;
}

bool validPersonalPassword(std::string_view value) {
    return validPassword(value, false) && value != FactoryPassword;
}

bool sameSecret(std::string_view supplied, std::string_view expected) {
    if (supplied.size() != expected.size()) return false;
    unsigned diff = 0;
    for (size_t i = 0; i < expected.size(); ++i) diff |= supplied[i] ^ expected[i];
    return diff == 0;
}

bool hasSession(std::string_view cookies, std::string_view token) {
    if (token.empty()) return false;
    constexpr std::string_view Prefix = "riego_session=";
    while (!cookies.empty()) {
        const auto end = cookies.find(';');
        auto field = cookies.substr(0, end);
        while (!field.empty() && field.front() == ' ') field.remove_prefix(1);
        if (field.substr(0, Prefix.size()) == Prefix && sameSecret(field.substr(Prefix.size()), token)) {
            return true;
        }
        if (end == std::string_view::npos) break;
        cookies.remove_prefix(end + 1);
    }
    return false;
}

bool localMutation(std::string_view host, std::string_view origin, std::string_view marker,
                   std::string_view contentType) {
    constexpr std::string_view Scheme = "http://";
    if (host.empty() || marker != "1" || contentType != "application/x-www-form-urlencoded") return false;
    if (origin.empty()) return true; // El encabezado personalizado exige preflight de otros orígenes.
    if (host.size() > 3 && host.substr(host.size() - 3) == ":80") host.remove_suffix(3);
    return origin.substr(0, Scheme.size()) == Scheme && origin.substr(Scheme.size()) == host;
}

Access accessLevel(bool direct, bool personal, bool session, bool resetting) {
    if (resetting) return Access::Pending;
    if (!personal) return direct ? Access::Setup : Access::Blocked;
    return direct || session ? Access::Authorized : Access::Login;
}

bool parseInteger(std::string_view value, int64_t min, int64_t max, int64_t &out) {
    if (value.empty()) return false;
    const bool negative = value.front() == '-';
    if (negative) value.remove_prefix(1);
    if (value.empty() || value.size() > 10) return false;
    int64_t number = 0;
    for (char digit : value) {
        if (digit < '0' || digit > '9') return false;
        number = number * 10 + digit - '0';
    }
    if (negative) number = -number;
    if (number < min || number > max) return false;
    out = number;
    return true;
}
