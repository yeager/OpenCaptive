#include "captive_password.h"

#include <string.h>

bool captive_password_tables(const uint8_t *module, size_t size,
                             CaptivePasswordTables *tables) {
    static const size_t offsets[4] = {0xbf0fu, 0xbf4fu, 0xbf2fu, 0xbf8fu};
    const size_t base = 0x0e3fu * 16u;
    if (!module || !tables || size < base + offsets[3] + 64u) return false;
    for (unsigned i = 0; i < 4u; ++i)
        memcpy(tables->fragments[i], module + base + offsets[i], 64u);
    return true;
}

bool captive_password_generate(const CaptivePasswordTables *tables, uint16_t seed,
    uint16_t index, bool alternate, char output[CAPTIVE_PASSWORD_CAPACITY]) {
    if (!tables || !output) return false;
    uint16_t value;
    uint16_t addend = alternate ? (uint16_t)(index * 2u) : index;
    /* The original exchanges AX and CX. AX contains seed, CX contains index
     * at the helper boundary. Keep all arithmetic at word precision. */
    value = addend;
    value = (uint16_t)((uint32_t)value * 0x5e5u + 0x29u + seed);
    value = (uint16_t)((uint32_t)value * 0x5e5u + 0x29u);
    value = (uint16_t)((uint32_t)value * 0x5e5u + 0x29u);
    unsigned order[4] = {0u, 1u, 2u, 3u};
    unsigned count = 4u;
    if (!alternate) { order[2] = 3u; count = 3u; }
    memset(output, 0, CAPTIVE_PASSWORD_CAPACITY);
    size_t written = 0u;
    for (unsigned i = 0; i < count; ++i) {
        unsigned offset = (value & 15u) * 4u;
        for (unsigned j = 0; j < 4u; ++j) {
            uint8_t c = tables->fragments[order[i]][offset + j];
            if (c == 0x20u) break;
            output[written++] = (char)c;
        }
        value = (uint16_t)((value >> 4u) | (value << 12u));
    }
    return true;
}

void captive_password_entry_init(CaptivePasswordEntry *entry) {
    if (entry) memset(entry, 0, sizeof(*entry));
}

CaptivePasswordEditResult captive_password_entry_key(CaptivePasswordEntry *entry,
    uint8_t key, uint16_t current_width) {
    if (!entry || entry->length > CAPTIVE_PASSWORD_ENTRY_MAX ||
        entry->text[entry->length] != '\0') return CAPTIVE_PASSWORD_CANCELLED;
    if (key == 27u) return CAPTIVE_PASSWORD_CANCELLED;
    if (key == 2u) return CAPTIVE_PASSWORD_SUBMITTED;
    if (key == 1u) {
        if (entry->length) entry->text[--entry->length] = '\0';
    } else if (key && entry->length < CAPTIVE_PASSWORD_ENTRY_MAX && current_width <= 0x71u) {
        entry->text[entry->length++] = (char)key;
        entry->text[entry->length] = '\0';
    }
    return CAPTIVE_PASSWORD_EDITING;
}
