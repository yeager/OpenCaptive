#ifndef SAVE_CHECKSUM_H
#define SAVE_CHECKSUM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* CRC-32 over the serialized payload, excluding the footer and preview. */
static inline bool save_payload_crc(FILE *f, long length, uint32_t *result) {
    if (!f || !result || length < 0 || fseek(f, 0, SEEK_SET) != 0) return false;
    uint32_t crc = UINT32_MAX;
    uint8_t bytes[8192];
    while (length > 0) {
        size_t count = length > (long)sizeof(bytes) ? sizeof(bytes) : (size_t)length;
        if (fread(bytes, 1, count, f) != count) return false;
        for (size_t i = 0; i < count; ++i) {
            crc ^= bytes[i];
            for (unsigned bit = 0; bit < 8u; ++bit)
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
        length -= (long)count;
    }
    *result = ~crc;
    return true;
}

/* The caller must reposition the stream after this check. */
static inline bool save_checksum_at_end(FILE *f, long end) {
    uint8_t footer[8];
    uint32_t actual;
    if (!f || end < 8 || fseek(f, end - 8, SEEK_SET) != 0 ||
        fread(footer, 1, sizeof(footer), f) != sizeof(footer) ||
        footer[0] != 'C' || footer[1] != 'R' || footer[2] != 'C' || footer[3] != '1')
        return false;
    uint32_t stored = (uint32_t)footer[4] | ((uint32_t)footer[5] << 8u) |
                      ((uint32_t)footer[6] << 16u) | ((uint32_t)footer[7] << 24u);
    return save_payload_crc(f, end - 8, &actual) && actual == stored;
}

#endif
