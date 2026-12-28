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
