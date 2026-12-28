#include "captive_shop.h"

static uint16_t shop_word(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

bool captive_shop_record(const uint8_t *module, size_t size, unsigned index,
                         CaptiveShopRecord *record) {
    /* B08B scans at most 0x2f8 bytes of the DGROUP catalogue. */
    const size_t start = 0x0e3fu * 16u + 0x9e60u;
    if (!module || !record || index >= 0x2f8u / 8u ||
        start > size || size - start < (index + 1u) * 8u) return false;
    const uint8_t *p = module + start + index * 8u;
    *record = (CaptiveShopRecord){shop_word(p), shop_word(p + 2),
                                  shop_word(p + 4), shop_word(p + 6)};
    return true;
}

uint16_t captive_shop_quote(CaptiveShopRecord r, uint16_t mission,
                            uint16_t selection, uint16_t variant) {
    /* B1EF returns a 16-bit price in DX. Multiplication and additions
     * following the capped mission surcharge use the original word wrap. */
    uint16_t price = r.base;
    if (!price) return 0u;
    if (r.flags & 0x20u) {
        uint32_t surcharge = (uint32_t)mission * r.increment;
        if (surcharge > 0x8000u) surcharge = 0x8000u;
        price = (uint16_t)(price + surcharge);
    }
    if (r.flags & 1u) {
        uint16_t factor = (uint16_t)((uint16_t)(selection << 5) + variant);
        price = (uint16_t)(price + (uint32_t)factor * r.increment);
    }
    return price;
}

bool captive_shop_available(CaptiveShopRecord r, uint16_t mission, unsigned shop) {
    /* B0D6 returns a nonzero DL when this catalogue entry is listed. */
    if (shop < 1u || shop > 9u) return false;
    uint8_t kind = (uint8_t)(r.base >> 8);
    if (!kind) return true;
    unsigned level = (mission > 100u ? 100u : mission) + 1u;
    if (kind == 1u) {
        unsigned tier = shop - 1u;
        return level / 2u > tier;
    }
    if (kind == shop) kind = (uint8_t)(kind - 2u);
    else if (kind == shop + 1u || kind == shop + 2u) kind = (uint8_t)(kind + 1u);
    else return false;
    return level > kind;
}

unsigned captive_shop_selection_limit(uint16_t mission, unsigned shop) {
    if (shop < 1u || shop > 9u) return 0u;
    unsigned half = ((mission > 100u ? 100u : mission) + 1u) / 2u;
    if (half <= shop - 1u) return 0u;
    unsigned limit = shop == 1u ? half : half - shop;
    return limit > 9u ? 9u : limit;
}

uint8_t captive_shop_variant_mask(const uint8_t *module, size_t size,
                                 unsigned index, uint16_t selection, uint16_t mission, unsigned shop) {
    const size_t table = 0x0e3fu * 16u + 0x144eu;
    CaptiveShopRecord r;
    if (size < table + 8u || shop < 1u || shop > 9u ||
        !captive_shop_record(module, size, index, &r)) return 0u;
    /* B363 seeds the option pattern from the selection, catalogue identity,
     * shop and mission. 867B advances the 16-bit generator once. */
    uint8_t mask;
    if (!selection && index <= 5u) mask = 0x80u;
    else {
        uint16_t word = (uint16_t)((selection << 4u) | (selection >> 12u));
        word = (uint16_t)(word + index + r.identity + shop);
        word = (uint16_t)((word << 4u) | (word >> 12u));
        word = (uint16_t)(word + mission);
        word = (uint16_t)((uint32_t)word * 0x5e5u + 0x29u);
        word = (uint16_t)((word >> 3u) | (word << 13u));
        mask = (uint8_t)word;
        if (!mask) mask = 0x80u;
    }
    uint8_t result = 0u;
    for (unsigned i = 0u; i < 8u; ++i)
        if (module[table + 7u - i] & mask) result |= (uint8_t)(1u << i);
    return result;
}

bool captive_shop_label(const uint8_t *module, size_t size, unsigned index,
                        char *label, size_t capacity) {
    size_t pos = 0x0e3fu * 16u + 0xb8b0u;
    if (!module || !label || !capacity || index >= 0x2f8u / 8u || pos >= size)
        return false;
    for (unsigned i = 0; i < index; ++i) {
        while (pos < size && module[pos]) ++pos;
        if (size - pos < 3u || !module[pos + 2u]) return false;
        pos += 2u;
    }
    if (pos >= size) return false;
    /* The leading byte is the record's drawing attribute when nonprinting. */
    if (module[pos] < 32u) ++pos;
    size_t n = 0u;
    while (pos < size && module[pos] && n + 1u < capacity) {
        uint8_t ch = module[pos++];
        if (ch >= 32u && ch <= 126u) label[n++] = (char)ch;
    }
    label[n] = '\0';
    return n != 0u;
}

bool captive_shop_component(const uint8_t *module, size_t size, unsigned index,
                            uint16_t selection, uint16_t variant, uint8_t raw[4]) {
    CaptiveShopRecord r;
    if (!raw || !captive_shop_record(module, size, index, &r)) return false;
    uint16_t value = (uint16_t)(index + 1u);
    uint8_t rotated = (uint8_t)variant;
    rotated = (uint8_t)((rotated >> 3u) | (rotated << 5u));
    if (value == 1u) value = (uint16_t)(value + selection);
    else if (value == 2u) value = (uint16_t)(value + selection + 9u);
    else value = (uint16_t)(value + 0x12u);
    raw[0] = (uint8_t)(value >> 8u);
    raw[1] = (uint8_t)value;
    if (index < 2u || (uint8_t)value <= 0x18u) {
        raw[2] = index < 2u ? rotated : (uint8_t)(rotated | selection);
        raw[3] = 0xffu;
    } else if ((uint8_t)value == 0x1au) {
        raw[2] = rotated;
        raw[3] = 0x40u;
    } else if (r.flags & 8u) {
        size_t at = 0x0e3fu * 16u + (uint16_t)((uint8_t)((uint8_t)value - 0x4du) - 0x475eu);
        if (at >= size) return false;
        raw[2] = 0u;
        raw[3] = module[at];
    } else if (!(r.flags & 1u)) {
        raw[2] = raw[3] = 0u;
    } else {
        raw[2] = rotated;
        raw[3] = (r.flags & 4u) ? 0xffu : 0u;
    }
    return true;
}
