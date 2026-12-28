#include "captive_components.h"
#include "captive_combat_math.h"
#include <string.h>

static uint8_t captive_component_scales[64], captive_component_steps[10];
static bool captive_components_configured;

/* 8D69 checks the second inventory record's cached current byte and the
 * droid-wide 32-bit energy. 835A sets status 2 when either is zero. */
static void captive_check_disabled(Droid *droid) {
    if (!droid || !droid->captive_components_valid || !droid->chip_installed ||
        droid->captive_disabled) return;
    uint16_t cached = 0u;
    uint8_t current = 0u;
    if (droid->captive_components[1][1] &&
        !captive_combat_slot_cache(droid->captive_components[1],
            captive_component_scales, &cached, &current)) return;
    uint32_t energy = droid->energy > 0 ? (uint32_t)(uint16_t)droid->energy << 8u : 0u;
    energy |= droid->captive_energy_fraction;
    if (!captive_combat_should_disable(0u, current, energy)) return;
    /* 835A prepares each inventory record with 5D88 before attempting
     * to place it on the map. Retain the prepared records until placement
     * is supported, so disabling cannot silently destroy equipment. */
    for (unsigned i = 0; i < CAPTIVE_COMBAT_SLOT_COUNT; ++i) {
        uint8_t *raw = droid->captive_components[i];
        if (raw[1]) (void)captive_combat_prepare_transfer(raw, captive_component_scales, energy);
    }
    droid->captive_disabled = true;
    droid->energy = 0;
    droid->captive_energy_fraction = 0u;
}

bool combat_captive_configure_components(const uint8_t *module, size_t size) {
    const size_t base = 0xe3f0u;
    captive_components_configured = false;
    if (!module || size < base + 0x9c48u + sizeof(captive_component_steps))
        return false;
    memcpy(captive_component_scales, module + base + 0x9ba8u,
           sizeof(captive_component_scales));
    memcpy(captive_component_steps, module + base + 0x9c48u,
           sizeof(captive_component_steps));
    captive_components_configured = true;
    return true;
}

bool combat_captive_damage_component(Droid *droid, unsigned start, uint16_t damage) {
    if (!captive_components_configured || !droid || !droid->captive_components_valid ||
        start >= CAPTIVE_COMBAT_SLOT_COUNT) return false;
    uint16_t cached[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    uint8_t current[CAPTIVE_COMBAT_SLOT_COUNT] = {0};
    for (unsigned i = 0; i < CAPTIVE_COMBAT_SLOT_COUNT; ++i) {
        const uint8_t *raw = droid->captive_components[i];
        if (raw[1] && !captive_combat_slot_cache(raw, captive_component_scales,
                                                 &cached[i], &current[i]))
            return false;
    }
    uint8_t slot = captive_combat_select_slot(cached, captive_component_steps,
                                              sizeof(captive_component_steps), (uint8_t)start);
    if (slot == UINT8_MAX || !cached[slot]) return false;
    uint8_t *raw = droid->captive_components[slot];
    raw[3] = captive_combat_damage_slot(raw[3], raw[1], cached[slot],
                                        current[slot], damage);
    captive_check_disabled(droid);
    return true;
}

void combat_captive_sync_energy(Droid *droid) {
    if (!captive_components_configured || !droid || !droid->captive_components_valid ||
        droid->captive_disabled ||
        droid->energy < 0) return;
    uint32_t energy = ((uint32_t)(uint16_t)droid->energy << 8u) |
                      droid->captive_energy_fraction;
    /* 5D46 visits slots in order. The last energy record owns the
     * droid-wide energy value. */
    for (unsigned i = CAPTIVE_COMBAT_SLOT_COUNT; i > 0u; --i) {
        uint8_t *raw = droid->captive_components[i - 1u];
        if (raw[1] < 11u || raw[1] > 20u) continue;
        uint8_t scale = captive_combat_energy_scale(raw, captive_component_scales);
        captive_combat_encode_energy(raw, scale, energy);
        captive_check_disabled(droid);
        return;
    }
}

bool combat_captive_components_ready(void) { return captive_components_configured; }
