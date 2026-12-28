#include "captive_shop.h"

static uint16_t shop_word(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

bool captive_shop_decode(const uint8_t raw[4], unsigned *index,
                         uint16_t *selection, uint16_t *variant) {
    if (!raw || !index || !selection || !variant || !raw[1]) return false;
    unsigned id = raw[1], choice = 0u, kind;
    uint8_t detail = raw[2];
    if (id <= 10u || id >= 128u) { kind = 1u; choice = id - 1u; }
    else if (id <= 20u) { kind = 2u; choice = id - 11u; }
    else {
        kind = id - 18u;
        choice = detail & 15u;
    }
    unsigned option = ((unsigned)detail >> 5u) & 7u;
    if (id > 20u && id < 128u && (kind == 7u || kind == 74u || kind == 75u)) choice = option = 0u;
    if (kind <= 6u && !choice) option = 0u;
    if (!kind || kind > 95u) return false;
    *index = kind - 1u;
    *selection = (uint16_t)choice;
    *variant = (uint16_t)option;
    return true;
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

/* B363 seeds a 16-bit generator from the selection and catalogue entry. */
static uint16_t shop_pattern(CaptiveShopRecord r, unsigned index, uint16_t selection,
                             uint16_t mission, unsigned shop) {
    if (!selection && index <= 5u) return 0x80u;
    uint16_t word = (uint16_t)((selection << 4u) | (selection >> 12u));
    word = (uint16_t)(word + index + r.identity + shop);
    word = (uint16_t)((word << 4u) | (word >> 12u));
    word = (uint16_t)(word + mission);
    word = (uint16_t)((uint32_t)word * 0x5e5u + 0x29u);
    word = (uint16_t)((word >> 3u) | (word << 13u));
    word ^= 0x0800u;
    if (!(word & 255u)) word |= 0x80u;
    return word;
}

uint8_t captive_shop_variant_mask(const uint8_t *module, size_t size,
                                 unsigned index, uint16_t selection, uint16_t mission, unsigned shop) {
    const size_t table = 0x0e3fu * 16u + 0x144eu;
    CaptiveShopRecord r;
    if (size < table + 8u || shop < 1u || shop > 9u ||
        !captive_shop_record(module, size, index, &r)) return 0u;
    uint8_t mask = (uint8_t)shop_pattern(r, index, selection, mission, shop), result = 0u;
    for (unsigned i = 0u; i < 8u; ++i)
        if (module[table + 7u - i] & mask) result |= (uint8_t)(1u << i);
    return result;
}

static uint16_t shop_condition_quote(const uint8_t *module, size_t size, const uint8_t raw[4],
                                      uint16_t mission, unsigned shop, bool repair) {
    const size_t table = 0x0e3fu * 16u + 0x144eu;
    unsigned index;
    uint16_t selection, variant;
    CaptiveShopRecord r;
    if (shop < 1u || shop > 9u || size < table + 8u ||
        !captive_shop_decode(raw, &index, &selection, &variant) || variant >= 8u ||
        !captive_shop_record(module, size, index, &r)) return 0u;
    uint16_t pattern = shop_pattern(r, index, selection, mission, shop);
    /* AE13 checks the record's availability before using the pattern. */
    CaptiveShopRecord availability = {.base = (uint16_t)(r.flags & 0xff00u)};
    unsigned kind = r.flags >> 8u;
    uint16_t limit = kind == 0u ? pattern : kind == 1u
        ? (uint16_t)captive_shop_selection_limit(mission, shop)
        : (uint16_t)((mission > 100u ? 100u : mission) + 1u);
    if (!captive_shop_available(availability, mission, shop) ||
        ((r.flags & 2u) && selection >= (uint16_t)(limit + 1u))) pattern &= 0xff00u;
    uint16_t price = captive_shop_quote(r, mission, selection, variant);
    if (!price || !(r.flags & 0x10u)) return 0u;
    /* B24A and B28D scale the offer by the stored condition when applicable. */
    uint8_t condition = 0xffu;
    if ((r.flags & 0x10u) && (r.flags & 4u)) {
        condition = raw[3];
        if (index == 1u) condition = (uint8_t)((condition & 0x3fu) << 2u);
    }
    if (repair) {
        /* B270 charges for the missing condition. AE4B rejects a full record. */
        if (condition > 0xfbu) return 0u;
        uint16_t scaled = (uint16_t)(((uint32_t)160u * price) >> 8u);
        price = (uint16_t)((((uint32_t)(255u - condition) * scaled) >> 8u) + 1u);
        if (!(module[table + 7u - variant] & (uint8_t)pattern)) price = (uint16_t)(price << 1u);
        return price;
    }
    if (!(condition & 0x80u)) {
        uint16_t scaled = (uint16_t)(((uint32_t)210u * price) >> 8u);
        uint16_t remainder = (uint16_t)(price - scaled);
        price = (uint16_t)(remainder + (((uint32_t)(condition + 1u) * scaled) >> 8u));
    }
    if (!(module[table + 7u - variant] & (uint8_t)pattern) && (r.flags & 1u))
        price = (uint16_t)((price >> 1u) + 1u);
    return price;
}

uint16_t captive_shop_sell_quote(const uint8_t *module, size_t size, const uint8_t raw[4],
                                 uint16_t mission, unsigned shop) {
    return shop_condition_quote(module, size, raw, mission, shop, false);
}

uint16_t captive_shop_repair_quote(const uint8_t *module, size_t size, const uint8_t raw[4],
                                   uint16_t mission, unsigned shop) {
    return shop_condition_quote(module, size, raw, mission, shop, true);
}

bool captive_shop_repair(const uint8_t *module, size_t size, uint8_t raw[4]) {
    unsigned index;
    uint16_t selection, variant;
    CaptiveShopRecord r;
    if (!captive_shop_decode(raw, &index, &selection, &variant) ||
        !captive_shop_record(module, size, index, &r) || !(r.flags & 4u)) return false;
    /* ACDE preserves the upper two bits for the second catalogue entry. */
    raw[3] = index == 1u ? (uint8_t)(raw[3] | 0x3fu) : 0xffu;
    return true;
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
