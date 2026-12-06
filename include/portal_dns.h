#pragma once

#include <cstddef>
#include <cstdint>

// Devuelve cero si la consulta no se puede responder. Escribe en el mismo búfer.
size_t portalDnsReply(uint8_t *packet, size_t size, size_t capacity, const uint8_t (&address)[4]);
