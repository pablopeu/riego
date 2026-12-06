#include "portal_dns.h"

#include <cstring>

size_t portalDnsReply(uint8_t *packet, size_t size, size_t capacity, const uint8_t (&address)[4]) {
    constexpr size_t Header = 12;
    if (size > capacity || size < Header + 5 || (packet[2] & 0xfa) ||
        packet[4] != 0 || packet[5] != 1 || packet[6] || packet[7] || packet[8] || packet[9]) {
        return 0;
    }

    size_t end = Header;
    for (;;) {
        if (end >= size || end - Header >= 255) return 0;
        const uint8_t label = packet[end++];
        if (!label) break;
        if (label > 63 || size - end < label) return 0;
        end += label;
    }
    if (size - end < 4) return 0;
    const bool ipv4 = packet[end] == 0 && packet[end + 1] == 1 &&
                      packet[end + 2] == 0 && packet[end + 3] == 1;
    end += 4;
    constexpr uint8_t Answer[] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4};
    if (ipv4 && capacity - end < sizeof(Answer) + sizeof(address)) return 0;

    packet[2] = 0x80 | (packet[2] & 0x01); // Respuesta local, sin recursión ni caché.
    packet[3] = 0;
    packet[7] = ipv4 ? 1 : 0;
    packet[10] = packet[11] = 0; // El portal no usa registros adicionales como EDNS.
    if (!ipv4) return end;
    std::memcpy(packet + end, Answer, sizeof(Answer));
    std::memcpy(packet + end + sizeof(Answer), address, sizeof(address));
    return end + sizeof(Answer) + sizeof(address);
}
