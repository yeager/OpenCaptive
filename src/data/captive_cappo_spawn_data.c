#include "captive_cappo_spawn_data.h"

#include <string.h>

bool captive_cappo_spawn_template_decode(const uint8_t *module, size_t size,
                                         uint8_t candidate,
                                         CaptiveCappoSpawnTemplate *out) {
    const size_t base = 0x0E3Fu * 16u;
    const size_t table = base + 0xA32Fu;
    if (!module || !out || candidate >= CAPTIVE_CAPPO_SPAWN_CANDIDATES ||
        table > size || size - table < (size_t)candidate * 2u + 2u)
        return false;
    size_t entry = table + (size_t)candidate * 2u;
    uint16_t pointer = (uint16_t)(module[entry] | (module[entry + 1u] << 8u));
    size_t offset = base + pointer;
    /* The pointer table is followed by the template storage. Reject pointers
     * into code or back into the pointer table. */
    if (pointer < 0xA3AFu || offset >= size) return false;
    uint8_t count = module[offset];
    CaptiveCappoSpawnTemplate result = {0};
    if (count & 0x80u) {
        result.special_path = true;
        *out = result;
        return true;
    }
    if (count > CAPTIVE_CAPPO_SPAWN_ROWS ||
        size - offset - 1u < (size_t)count * 5u) return false;
    result.count = count;
    for (size_t i = 0; i < count; ++i)
        memcpy(result.rows[i], module + offset + 1u + i * 5u, 5u);
    *out = result;
    return true;
}

bool captive_cappo_spawn_direction_placement(const uint8_t *module, size_t size,
                                             uint8_t direction, uint8_t selector,
                                             uint8_t *placement) {
    const size_t table = 0x0E3Fu * 16u + 0xA30Fu;
    if (!module || !placement || direction >= 4u || table > size ||
        size - table < 32u) return false;
    const uint8_t *row = module + table + (size_t)direction * 8u;
    for (unsigned i = 0; i < 6u; ++i) {
        if (row[i] == (selector & 0x1Fu)) {
            *placement = row[i < 3u ? i : i - 3u];
            return true;
        }
    }
    return false;
}
