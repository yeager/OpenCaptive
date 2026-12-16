#include "captive_cappo_spawn_data.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    const size_t base = 0x0E3Fu * 16u;
    const size_t size = base + 0xA400u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    size_t entry = base + 0xA32Fu + 2u * 7u;
    module[entry] = 0xB0u;
    module[entry + 1u] = 0xA3u;
    module[base + 0xA3B0u] = 2u;
    for (size_t i = 0; i < 10u; ++i)
        module[base + 0xA3B1u + i] = (uint8_t)(i + 1u);
    CaptiveCappoSpawnTemplate decoded = {0};
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.count == 2u && decoded.rows[0][0] == 1u &&
           decoded.rows[1][4] == 10u);
    CaptiveCappoSpawnTemplate previous = decoded;
    assert(!captive_cappo_spawn_template_decode(module, size, 64u, &decoded));
    assert(!captive_cappo_spawn_template_decode(module, base + 0xA3B4u, 7u, &decoded));
    module[base + 0xA3B0u] = 4u;
    assert(!captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(memcmp(&previous, &decoded, sizeof(decoded)) == 0);
    module[base + 0xA3B0u] = 255u;
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.special_path && decoded.count == 0u);
    module[base + 0xA3B0u] = 0u;
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.count == 0u);
    free(module);
    return 0;
}
