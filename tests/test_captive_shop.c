#include "captive_shop.h"
#include "captive_combat_math.h"
#include <assert.h>
#include <stdlib.h>

int main(void) {
    uint8_t condition_raw[4] = {0u, 11u, 0u, 0xffu};
    unsigned percent = 0u;
    assert(captive_combat_condition_percent(condition_raw, &percent) && percent == 100u);
    condition_raw[3] = 0x20u;
    assert(captive_combat_condition_percent(condition_raw, &percent) && percent == 51u);
    condition_raw[1] = 1u;
    condition_raw[3] = 0x80u;
    assert(captive_combat_condition_percent(condition_raw, &percent) && percent == 50u);
    condition_raw[1] = 0u;
    assert(!captive_combat_condition_percent(condition_raw, &percent));
    uint8_t energy_raw[4] = {0u, 11u, 0x1fu, 0xffu};
    uint32_t current, maximum;
    assert(captive_combat_decode_energy(energy_raw, 40u, &current, &maximum));
    assert(current == 127u * 40u * 512u && maximum == 40u * 65536u);
    energy_raw[1] = 10u;
    assert(!captive_combat_decode_energy(energy_raw, 40u, &current, &maximum));
    CaptiveShopRecord r = {0, 100, 10, 0x21};
    assert(captive_shop_quote(r, 3, 2, 4) == 810);
    assert(captive_shop_quote(r, 65535, 0, 0) == 32868);
    r.base = 0;
    assert(captive_shop_quote(r, 3, 2, 4) == 0);
    r = (CaptiveShopRecord){0, 65530, 10, 1};
    assert(captive_shop_quote(r, 0, 0, 1) == 4);
    assert(!captive_shop_record(NULL, 0, 0, &r));
    assert(!captive_shop_record((const uint8_t *)"", 1, 0, &r));
    uint8_t raw[4];
    size_t size = 0x0e3fu * 16u + 0x9e60u + 95u * 8u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    assert(!captive_shop_component(NULL, size, 0, 0, 0, raw));
    assert(!captive_shop_component(module, size, 95, 0, 0, raw));
    assert(captive_shop_component(module, size, 0, 3, 1, raw));
    assert(raw[0] == 0 && raw[1] == 4 && raw[2] == 32 && raw[3] == 255);
    assert(captive_shop_component(module, size, 1, 2, 0, raw));
    assert(raw[0] == 0 && raw[1] == 13 && raw[2] == 0 && raw[3] == 255);
    assert(captive_shop_component(module, size, 8, 0, 1, raw));
    assert(raw[1] == 27 && raw[2] == 0 && raw[3] == 0);
    /* Synthetic catalogue entries exercise condition handling without game data. */
    size_t catalogue = 0x0e3fu * 16u + 0x9e60u;
    module[catalogue + 2u] = 100u;
    module[catalogue + 6u] = 0x14u;
    module[catalogue + 8u + 2u] = 100u;
    module[catalogue + 8u + 6u] = 0x14u;
    uint8_t first[4] = {0u, 1u, 0u, 0u};
    uint8_t second[4] = {0u, 12u, 0u, 0x80u};
    assert(captive_shop_repair_quote(module, size, first, 1u, 1u) > 0u);
    assert(captive_shop_repair(module, size, first) && first[3] == 0xffu);
    assert(!captive_shop_repair_quote(module, size, first, 1u, 1u));
    assert(captive_shop_repair_quote(module, size, second, 1u, 1u) > 0u);
    assert(captive_shop_repair(module, size, second) && second[3] == 0xbfu);
    assert(!captive_shop_repair_quote(module, size, second, 1u, 1u));
    assert(!captive_shop_repair_quote(NULL, 0u, first, 1u, 1u));
    free(module);
    return 0;
}
