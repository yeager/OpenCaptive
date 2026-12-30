/* LZEXE 0.91 load-module decoding follows the format and reference
 * implementation by Fabrice Bellard (1989-1990), distributed under the MIT
 * license. The MIT notice is preserved in docs/licenses/LZEXE-MIT.txt. */
#include "captive_cappo_navigation_data.h"

#include "sha256.h"

#include <stdlib.h>
#include <string.h>

#define CAPPO_PACKED_SHA256 \
    "71bcf404103f1ac2920800a8bc166939bb49a1204cf51bebce8aca7dd5faafde"
#define CAPPO_PACKED_SIZE 73379u
#define CAPPO_NAVIGATION_DGROUP 0x0E3Fu
#define CAPPO_NAVIGATION_SEED_OFFSET 0x92E0u
#define CAPPO_NAVIGATION_DISPLACEMENT_OFFSET 0xC80Au
#define CAPPO_NAVIGATION_EIGHT_POINT_PATTERN_OFFSET 0xC556u
#define CAPPO_NAVIGATION_SIX_POINT_PATTERN_OFFSET 0xC5C6u
#define CAPPO_NAVIGATION_SYMMETRIC_SCALE0_PATTERN_OFFSET 0xC616u
#define CAPPO_NAVIGATION_SYMMETRIC_SCALE1_PATTERN_OFFSET 0xC5E8u
#define CAPPO_NAVIGATION_SYMMETRIC_SCALE2_PATTERN_OFFSET 0xC5D2u
#define CAPPO_NAVIGATION_SYMMETRIC_SCALE4_PATTERN_OFFSET 0xC576u
#define CAPPO_NAVIGATION_A_CALLBACKS_OFFSET 0xC474u
#define CAPPO_NAVIGATION_B_CALLBACKS_OFFSET 0xC488u
#define CAPPO_NAVIGATION_PIXEL_MASKS_OFFSET 0x144Eu
#define CAPPO_NAVIGATION_ORBIT_TABLE_OFFSET 0xC672u
#define CAPPO_NAVIGATION_STEP_THRESHOLDS_OFFSET 0xC7D4u
#define CAPPO_UNPACKED_MODULE_LIMIT (2u * 1024u * 1024u)
#define CAPPO_DOS_MEMORY_SIZE 0x100000u

typedef struct {
    const uint8_t *bytes;
    size_t size;
    size_t position;
    uint16_t bits;
    unsigned bit_count;
} CappoLzexeBits;

static uint16_t read_u16(const uint8_t *bytes) {
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

bool captive_cappo_flight_style_from_module(const uint8_t *module, size_t size,
    CaptiveCappoFlightStyle *style) {
    const size_t at = (size_t)CAPPO_NAVIGATION_DGROUP * 16u + 0xC532u;
    if (!module || !style || at > size || size - at < 9u * 4u ||
        size <= 0x10ADu + 0x0Au) return false;
    CaptiveCappoFlightStyle result = {0};
    result.ship = (CaptiveNavigationPoint){(int16_t)read_u16(module + at),
        (int16_t)read_u16(module + at + 2u)};
    for (size_t i = 0; i < 8u; ++i) {
        const uint8_t *p = module + at + 4u + i * 4u;
        result.target[i] = (CaptiveNavigationPoint){(int16_t)read_u16(p),
            (int16_t)read_u16(p + 2u)};
    }
    const size_t outline = (size_t)CAPPO_NAVIGATION_DGROUP * 16u + 0xC732u;
    const size_t rotation = (size_t)CAPPO_NAVIGATION_DGROUP * 16u + 0xC672u;
    if (outline <= size && size - outline >= 2u + 11u * 4u &&
        rotation <= size && size - rotation >= sizeof(result.rotation) &&
        read_u16(module + outline) == 9u) {
        for (size_t i = 0; i < 11u; ++i) {
            const uint8_t *p = module + outline + 2u + i * 4u;
            result.ship_outline[i] = (CaptiveNavigationPoint){
                (int16_t)read_u16(p), (int16_t)read_u16(p + 2u)};
        }
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT; ++i)
            result.rotation[i] = read_u16(module + rotation + 2u * i);
        result.outline_valid = true;
    }
    const size_t landing = (size_t)CAPPO_NAVIGATION_DGROUP * 16u + 0xC760u;
    if (result.outline_valid && landing <= size && size - landing >= 2u + 14u * 4u &&
        read_u16(module + landing) == 12u) {
        for (size_t i = 0; i < 14u; ++i) {
            const uint8_t *p = module + landing + 2u + i * 4u;
            result.landing_outline[i] = (CaptiveNavigationPoint){
                (int16_t)read_u16(p), (int16_t)read_u16(p + 2u)};
        }
        result.landing_outline_valid = true;
    }
    result.palette_index = (uint8_t)(16u + (module[0x10ADu + 0x0Au] >> 4u));
    result.valid = true;
    *style = result;
    return true;
}

bool captive_cappo_reveal_style_from_module(const uint8_t *module, size_t size,
    CaptiveCappoRevealStyle *style) {
    const size_t at = (size_t)CAPPO_NAVIGATION_DGROUP * 16u + 0xC79Au;
    if (!module || !style || at > size || size - at < 2u) return false;
    size_t count = (size_t)read_u16(module + at) + 2u;
    if (count > CAPTIVE_CAPPO_REVEAL_STYLE_MAX_POINTS ||
        count * 4u > size - at - 2u || count * 4u + 2u > 0x3Au) return false;
    CaptiveCappoRevealStyle result = {.point_count = count};
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *p = module + at + 2u + i * 4u;
        result.points[i].x = (int16_t)read_u16(p);
        result.points[i].y = (int16_t)read_u16(p + 2u);
    }
    *style = result;
    return true;
}

static bool read_byte(const uint8_t *bytes, size_t size, size_t *position,
                      uint8_t *value) {
    if (*position >= size) return false;
    *value = bytes[(*position)++];
    return true;
}

static bool next_bit(CappoLzexeBits *bits, unsigned *value) {
    if (bits->bit_count == 0u) {
        if (bits->position > bits->size || bits->size - bits->position < 2u)
            return false;
        bits->bits = read_u16(bits->bytes + bits->position);
        bits->position += 2u;
        bits->bit_count = 16u;
    }
    *value = bits->bits & 1u;
    if (bits->bit_count == 1u) {
        /* The original depacker prefetches the next 16-bit control word on
         * the same call that consumes the current word's final bit. This is
         * significant because literals and match bytes share the input. */
        if (bits->position > bits->size || bits->size - bits->position < 2u)
            return false;
        bits->bits = read_u16(bits->bytes + bits->position);
        bits->position += 2u;
        bits->bit_count = 16u;
    } else {
        bits->bits >>= 1;
        --bits->bit_count;
    }
    return true;
}

static bool grow_module(uint8_t **module, size_t *capacity, size_t needed) {
    if (needed <= *capacity) return true;
    if (needed > CAPPO_UNPACKED_MODULE_LIMIT) return false;
    size_t next = *capacity ? *capacity : 16384u;
    while (next < needed) {
        if (next > CAPPO_UNPACKED_MODULE_LIMIT / 2u) {
            next = CAPPO_UNPACKED_MODULE_LIMIT;
            break;
        }
        next *= 2u;
    }
    uint8_t *resized = (uint8_t *)realloc(*module, next);
    if (!resized) return false;
    memset(resized + *capacity, 0, next - *capacity);
    *module = resized;
    *capacity = next;
    return true;
}

static bool unpack_load_module(const uint8_t *packed, size_t packed_size,
                               uint8_t **out_module, size_t *out_size) {
    if (packed_size < 32u || !out_module || !out_size) return false;
    const size_t header_paragraphs = read_u16(packed + 8u);
    const size_t entry_cs = read_u16(packed + 22u);
    const size_t relocation_offset = read_u16(packed + 24u);
    const size_t overlay_number = read_u16(packed + 26u);
    if ((read_u16(packed) != 0x5A4Du && read_u16(packed) != 0x4D5Au) ||
        relocation_offset != 0x1Cu || overlay_number != 0u ||
        memcmp(packed + 28u, "LZ91", 4u) != 0)
        return false;

    size_t info_offset;
    if (entry_cs > SIZE_MAX - header_paragraphs ||
        (entry_cs + header_paragraphs) > SIZE_MAX / 16u)
        return false;
    info_offset = (entry_cs + header_paragraphs) * 16u;
    if (info_offset > packed_size || packed_size - info_offset < 16u)
        return false;
    const uint16_t compressed_paragraphs = read_u16(packed + info_offset + 8u);
    if (compressed_paragraphs == 0u || entry_cs < compressed_paragraphs)
        return false;
    size_t stream_position = entry_cs - compressed_paragraphs + header_paragraphs;
    if (stream_position > SIZE_MAX / 16u) return false;
    stream_position *= 16u;
    if (stream_position >= packed_size) return false;

    CappoLzexeBits bits = {
        .bytes = packed,
        .size = packed_size,
        .position = stream_position,
        .bits = 0u,
        .bit_count = 0u,
    };
    uint8_t *module = NULL;
    size_t module_size = 0u, capacity = 0u;

    for (;;) {
        unsigned literal;
        uint8_t byte;
        if (!next_bit(&bits, &literal)) goto fail;
        if (literal) {
            if (!read_byte(packed, packed_size, &bits.position, &byte) ||
                !grow_module(&module, &capacity, module_size + 1u))
                goto fail;
            module[module_size++] = byte;
            continue;
        }

        unsigned long_form;
        if (!next_bit(&bits, &long_form)) goto fail;
        unsigned length;
        int16_t displacement;
        if (!long_form) {
            unsigned high, low;
            if (!next_bit(&bits, &high) || !next_bit(&bits, &low) ||
                !read_byte(packed, packed_size, &bits.position, &byte))
                goto fail;
            length = (high << 1) | low;
            length += 2u;
            displacement = (int16_t)(0xFF00u | byte);
        } else {
            uint8_t encoded_length;
            if (!read_byte(packed, packed_size, &bits.position, &byte) ||
                !read_byte(packed, packed_size, &bits.position,
                           &encoded_length))
                goto fail;
            uint16_t span = (uint16_t)(byte |
                ((uint16_t)(encoded_length & 0xF8u) << 5) | 0xE000u);
            displacement = (int16_t)span;
            length = (encoded_length & 7u) + 2u;
            if (length == 2u) {
                uint8_t extended;
                if (!read_byte(packed, packed_size, &bits.position,
                               &extended))
                    goto fail;
                if (extended == 0u) break;
                if (extended == 1u) continue;
                length = (unsigned)extended + 1u;
            }
        }

        if (length > CAPPO_UNPACKED_MODULE_LIMIT - module_size ||
            !grow_module(&module, &capacity, module_size + length))
            goto fail;
        for (unsigned i = 0; i < length; ++i) {
            int64_t source = (int64_t)module_size + displacement;
            if (source >= 0 && (uint64_t)source >= module_size) goto fail;
            /* The original 16-bit unpacker starts with a zeroed 0x4500-byte
             * scratch buffer. Its first back-reference can address the
             * pre-output portion of that buffer. */
            module[module_size++] = source < 0 ? 0u : module[(size_t)source];
        }
    }

    if (module_size == 0u) goto fail;
    *out_module = module;
    *out_size = module_size;
    return true;

fail:
    free(module);
    return false;
}

bool captive_cappo_load_module_from_exe(const uint8_t *packed_exe,
                                        size_t packed_size,
                                        uint8_t **module,
                                        size_t *module_size) {
    if (!packed_exe || !module || !module_size ||
        packed_size != CAPPO_PACKED_SIZE)
        return false;
    uint8_t digest[32];
    sha256_digest(packed_exe, packed_size, digest);
    if (!sha256_matches_hex(digest, CAPPO_PACKED_SHA256)) return false;
    return unpack_load_module(packed_exe, packed_size, module, module_size);
}

bool captive_cappo_starting_energy_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoStartingEnergy energy[4]) {
    if (!energy) return false;
    uint8_t *module = NULL;
    size_t size = 0u;
    if (!captive_cappo_load_module_from_exe(packed_exe, packed_size,
                                           &module, &size)) return false;
    const size_t base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    const size_t templates[2] = {0x9AF6u, 0x9B0Cu};
    CaptiveCappoStartingEnergy decoded[2] = {{0}};
    bool ok = base + 0x9BD0u <= size;
    for (size_t t = 0; ok && t < 2u; ++t) {
        bool found = false, terminated = false;
        for (size_t i = 0; i <= 10u; ++i) {
            uint16_t word = read_u16(module + base + templates[t] + i * 2u);
            if (word == 0u) { terminated = true; break; }
            unsigned first = word >> 8, second = word & 0xFFu;
            if (first < 11u || first > 20u) continue;
            /* CS:6239 decodes the second family. CS:5E43 obtains the
             * scale and CS:5DC4 writes the two 8.8 energy values. */
            unsigned index = first - 11u;
            unsigned variant = index ? ((second << 3 | second >> 5) & 7u) : 0u;
            unsigned scale = (module[base + 0x9BA8u + index * 4u + 3u] +
                              variant) & 0xFFu;
            unsigned factor = ((second & 31u) << 2) | 3u;
            decoded[t].current_8_8 = factor * scale * 512u;
            decoded[t].maximum_8_8 = scale << 16;
            found = true;
        }
        ok = found && terminated && decoded[t].maximum_8_8 != 0u &&
             decoded[t].maximum_8_8 <= 0xFFFF00u &&
             decoded[t].current_8_8 <= decoded[t].maximum_8_8;
    }
    if (ok)
        for (size_t i = 0; i < 4u; ++i) energy[i] = decoded[i % 2u];
    free(module);
    return ok;
}

bool captive_cappo_starting_components_from_module(
    const uint8_t *module, size_t size, uint8_t components[4][10][4]) {
    const size_t base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    const size_t templates[2] = {0x9AF6u, 0x9B0Cu};
    uint8_t decoded[2][10][4];
    if (!module || !components || size < base + templates[1] + 22u)
        return false;
    for (unsigned t = 0; t < 2u; ++t) {
        const uint8_t *source = module + base + templates[t];
        for (unsigned i = 0; i < 10u; ++i) {
            uint16_t word = read_u16(source + 2u * i);
            if (!word) return false;
            /* 4B56 loads a word, exchanges its bytes and stores it between
             * the zero marker and the initial condition byte. */
            decoded[t][i][0] = 0u;
            decoded[t][i][1] = (uint8_t)(word >> 8u);
            decoded[t][i][2] = (uint8_t)word;
            decoded[t][i][3] = UINT8_MAX;
        }
        if (read_u16(source + 20u) != 0u) return false;
    }
    for (unsigned i = 0; i < 4u; ++i)
        memcpy(components[i], decoded[i % 2u], sizeof(decoded[0]));
    return true;
}

bool captive_cappo_navigation_data_from_exe(
    const uint8_t *packed_exe, size_t packed_size, uint16_t *seed,
    CaptiveNavigationPoint b_displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT]) {
    if (!packed_exe || !seed || !b_displacements ||
        packed_size != CAPPO_PACKED_SIZE)
        return false;

    uint8_t digest[32];
    sha256_digest(packed_exe, packed_size, digest);
    if (!sha256_matches_hex(digest, CAPPO_PACKED_SHA256)) return false;

    uint8_t *module = NULL;
    size_t module_size = 0u;
    if (!unpack_load_module(packed_exe, packed_size, &module, &module_size))
        return false;

    const size_t data_base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    /* The decoder returns load-module bytes (the MZ header is not part of
     * that buffer), so segment-relative runtime offsets map directly to it. */
    const size_t seed_offset = data_base + CAPPO_NAVIGATION_SEED_OFFSET;
    const size_t displacement_offset = data_base +
        CAPPO_NAVIGATION_DISPLACEMENT_OFFSET;
    bool ok = displacement_offset <= module_size &&
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT * 4u <=
            module_size - displacement_offset &&
        seed_offset <= module_size && 2u <= module_size - seed_offset;
    if (ok) {
        *seed = read_u16(module + seed_offset);
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT; ++i) {
            size_t at = displacement_offset + i * 4u;
            b_displacements[i].x = (int16_t)read_u16(module + at);
            b_displacements[i].y = (int16_t)read_u16(module + at + 2u);
        }
    }
    free(module);
    return ok;
}

bool captive_cappo_navigation_render_data_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveDosNavigationCallbacks *set_a_callbacks,
    CaptiveDosNavigationCallbacks *set_b_callbacks,
    uint8_t pixel_masks[8],
    CaptiveDosNavigationRelativePoint eight_point_pattern[8],
    uint16_t six_point_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT],
    uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                              [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT]) {
    if (!packed_exe || !set_a_callbacks || !set_b_callbacks || !pixel_masks ||
        !eight_point_pattern || !six_point_pattern || !symmetric_patterns ||
        packed_size != CAPPO_PACKED_SIZE)
        return false;

    uint8_t digest[32];
    sha256_digest(packed_exe, packed_size, digest);
    if (!sha256_matches_hex(digest, CAPPO_PACKED_SHA256)) return false;

    uint8_t *module = NULL;
    size_t module_size = 0u;
    if (!unpack_load_module(packed_exe, packed_size, &module, &module_size))
        return false;

    const size_t data_base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    const size_t a_offset = data_base + CAPPO_NAVIGATION_A_CALLBACKS_OFFSET;
    const size_t b_offset = data_base + CAPPO_NAVIGATION_B_CALLBACKS_OFFSET;
    const size_t masks_offset = data_base + CAPPO_NAVIGATION_PIXEL_MASKS_OFFSET;
    const size_t pattern_offset =
        data_base + CAPPO_NAVIGATION_EIGHT_POINT_PATTERN_OFFSET;
    const size_t six_pattern_offset =
        data_base + CAPPO_NAVIGATION_SIX_POINT_PATTERN_OFFSET;
    const size_t symmetric_offsets[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT] = {
        data_base + CAPPO_NAVIGATION_SYMMETRIC_SCALE0_PATTERN_OFFSET,
        data_base + CAPPO_NAVIGATION_SYMMETRIC_SCALE1_PATTERN_OFFSET,
        data_base + CAPPO_NAVIGATION_SYMMETRIC_SCALE2_PATTERN_OFFSET,
        data_base + CAPPO_NAVIGATION_SYMMETRIC_SCALE4_PATTERN_OFFSET,
    };
    const size_t symmetric_counts[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT] = {
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SCALE4_PATTERN_WORD_COUNT,
    };
    const size_t callback_bytes =
        CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT * sizeof(uint16_t);
    bool ok = a_offset <= module_size && callback_bytes <= module_size - a_offset &&
        b_offset <= module_size && callback_bytes <= module_size - b_offset &&
        masks_offset <= module_size &&
        8u <= module_size - masks_offset &&
        pattern_offset <= module_size &&
        8u * 4u <= module_size - pattern_offset &&
        six_pattern_offset <= module_size &&
        CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT * 2u <=
            module_size - six_pattern_offset;
    for (size_t i = 0; ok && i < CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT; ++i)
        ok = symmetric_offsets[i] <= module_size &&
             symmetric_counts[i] * 2u <= module_size - symmetric_offsets[i];
    if (ok) {
        for (size_t i = 0; i < CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT; ++i) {
            set_a_callbacks->code_offsets[i] = read_u16(module + a_offset + i * 2u);
            set_b_callbacks->code_offsets[i] = read_u16(module + b_offset + i * 2u);
        }
        memcpy(pixel_masks, module + masks_offset, 8u);
        for (size_t i = 0; i < 8u; ++i) {
            eight_point_pattern[i] = (CaptiveDosNavigationRelativePoint){
                .dx = read_u16(module + pattern_offset + i * 4u),
                .dy = read_u16(module + pattern_offset + i * 4u + 2u),
            };
        }
        for (size_t i = 0;
             i < CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT; ++i)
            six_point_pattern[i] = read_u16(module + six_pattern_offset + i * 2u);
        memset(symmetric_patterns, 0,
               CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT *
               CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT * sizeof(uint16_t));
        for (size_t set = 0; set < CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT;
             ++set)
            for (size_t i = 0; i < symmetric_counts[set]; ++i)
                symmetric_patterns[set][i] =
                    read_u16(module + symmetric_offsets[set] + i * 2u);
    }
    free(module);
    return ok;
}

bool captive_cappo_navigation_transit_tables_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoTransitTables *tables) {
    if (!packed_exe || !tables || packed_size != CAPPO_PACKED_SIZE)
        return false;

    uint8_t digest[32];
    sha256_digest(packed_exe, packed_size, digest);
    if (!sha256_matches_hex(digest, CAPPO_PACKED_SHA256)) return false;

    uint8_t *module = NULL;
    size_t module_size = 0u;
    if (!unpack_load_module(packed_exe, packed_size, &module, &module_size))
        return false;

    const size_t data_base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    const size_t direction_offset = data_base +
        CAPPO_NAVIGATION_ORBIT_TABLE_OFFSET;
    const size_t step_offset = data_base + CAPPO_NAVIGATION_STEP_THRESHOLDS_OFFSET;
    const size_t direction_bytes =
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT * sizeof(uint16_t);
    const size_t orbit_bytes =
        CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT * sizeof(uint16_t);
    const size_t step_bytes =
        CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT * sizeof(uint16_t);
    bool ok = direction_offset <= module_size &&
        orbit_bytes <= module_size - direction_offset &&
        direction_bytes <= orbit_bytes &&
        step_offset <= module_size && step_bytes <= module_size - step_offset;
    CaptiveCappoTransitTables decoded;
    if (ok) {
        for (size_t i = 0;
             i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
            decoded.direction_thresholds[i] =
                read_u16(module + direction_offset + i * 2u);
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT; ++i)
            decoded.orbit_table[i] =
                read_u16(module + direction_offset + i * 2u);
        for (size_t i = 0; i < CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
            decoded.step_thresholds[i] = read_u16(module + step_offset + i * 2u);
        *tables = decoded;
    }
    free(module);
    return ok;
}

static uint8_t captive_cappo_label_palette(const uint8_t *module) {
    /* D34C writes the byte directly in chunky mode. */
    return module[0x0Au] == 0u ? 0x18u : (uint8_t)(module[0x10ADu + 0x18u] >> 4u);
}

static bool captive_cappo_fixed_label_from_exe(
    const uint8_t *packed_exe, size_t packed_size, unsigned scale_index,
    CaptiveCappoScale5Label *label) {
    if (!label) return false;
    uint8_t *module = NULL;
    size_t size = 0u;
    if (!captive_cappo_load_module_from_exe(packed_exe, packed_size,
                                           &module, &size)) return false;
    const size_t base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    CaptiveCappoScale5Label decoded = {0};
    size_t advance_at = 0xC832u + 4u * scale_index;
    bool ok = base + advance_at + 4u <= size && base + 0xCA50u +
              sizeof(decoded.text) <= size && 0x10ADu + 0x18u < size;
    size_t length = 0u;
    if (ok) {
        while (length < sizeof(decoded.text) - 1u &&
               module[base + 0xCA50u + length] != 0u) {
            decoded.text[length] = (char)module[base + 0xCA50u + length];
            ++length;
        }
        ok = length > 0u && module[base + 0xCA50u + length] == 0u;
    }
    if (ok) {
        /* D710 subtracts two from the callback's label style.
         * D681 returns the fixed string and D78D centers its origin.
         * D29B uses the 16.16 advance for each non-space character. */
        uint16_t scale = read_u16(module + base + 0xC4C0u + 2u * scale_index);
        decoded.offset_x = -(int16_t)(((length - 1u) * scale) >> 3u);
        decoded.offset_y = (int16_t)read_u16(module + base + 0xC4D4u + 2u * scale_index);
        decoded.advance_16_16 = (uint32_t)read_u16(module + base + advance_at) |
            ((uint32_t)read_u16(module + base + advance_at + 2u) << 16u);
        decoded.palette_index = captive_cappo_label_palette(module);
        decoded.square = scale_index == 3u;
        decoded.valid = decoded.advance_16_16 != 0u;
        ok = decoded.valid;
    }
    if (ok) *label = decoded;
    free(module);
    return ok;
}

bool captive_cappo_scale4_label_from_exe(
    const uint8_t *packed_exe, size_t packed_size, CaptiveCappoScale5Label *label) {
    return captive_cappo_fixed_label_from_exe(packed_exe, packed_size, 3u, label);
}

bool captive_cappo_scale5_label_from_exe(
    const uint8_t *packed_exe, size_t packed_size, CaptiveCappoScale5Label *label) {
    return captive_cappo_fixed_label_from_exe(packed_exe, packed_size, 4u, label);
}

bool captive_cappo_label_tables_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveNavigationLabelTables *tables) {
    if (!tables) return false;
    uint8_t *module = NULL;
    size_t size = 0u;
    if (!captive_cappo_load_module_from_exe(packed_exe, packed_size,
                                           &module, &size)) return false;
    const size_t base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    bool ok = base + 0xCB18u <= size;
    CaptiveNavigationLabelTables decoded = {0};
    if (ok) {
        memcpy(decoded.fixed, module + base + 0xCA50u, sizeof(decoded.fixed));
        ok = memchr(decoded.fixed, 0, sizeof(decoded.fixed)) != NULL;
        for (size_t i = 0; i < 4u; ++i)
            memcpy(decoded.syllables[i], module + base + 0xCA58u + i * 0x20u,
                   sizeof(decoded.syllables[i]));
    }
    if (ok) *tables = decoded;
    free(module);
    return ok;
}

bool captive_cappo_navigation_labels_from_exe(
    const uint8_t *packed_exe, size_t packed_size,
    CaptiveCappoNavigationLabels *labels) {
    if (!labels) return false;
    memset(labels, 0, sizeof(*labels));
    if (!captive_cappo_label_tables_from_exe(packed_exe, packed_size,
                                             &labels->tables)) return false;
    uint8_t *module = NULL;
    size_t size = 0u;
    if (!captive_cappo_load_module_from_exe(packed_exe, packed_size,
                                           &module, &size)) return false;
    const size_t base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    bool ok = base + 0xC940u <= size && base + 0xC848u <= size && base + 0xC4DEu <= size &&
              0x10ADu + 0x18u < size;
    if (ok) {
        /* D710 subtracts two from the callback's BX in symbol mode.
         * D29B uses the resulting BX as the style-table byte offset. */
        for (size_t i = 0; i < 2u; ++i) {
            size_t bx = i == 0u ? 4u : 6u;
            labels->center_scale[i] = read_u16(module + base + 0xC4C0u + bx);
            labels->offset_y[i] = (int16_t)read_u16(module + base +
                (i == 0u ? 0xC4CAu : 0xC4D4u) + bx);
            labels->advance[i] = read_u16(module + base + 0xC832u + bx * 2u) |
                ((uint32_t)read_u16(module + base + 0xC834u + bx * 2u) << 16u);
            if (!labels->advance[i])
                ok = false;
        }
        /* Style 4 uses vector glyphs. Style 6 uses D338's square primitive. */
        if (!captive_cappo_navigation_glyphs_from_exe(
                packed_exe, packed_size, 4u, labels->glyphs)) ok = false;
        labels->coordinate_valid = true;
        for (size_t i = 0; i < 3u; ++i) {
            size_t style = 2u * i;
            size_t at = base + 0xC832u + 2u * style;
            if (at + 4u > size) {
                labels->coordinate_valid = false;
                break;
            }
            labels->coordinate_advance[i] = read_u16(module + at) |
                ((uint32_t)read_u16(module + at + 2u) << 16u);
            if (!labels->coordinate_advance[i]) labels->coordinate_valid = false;
        }
        const uint8_t *title = module + base + 0xC920u;
        const uint8_t *end = memchr(title, 0, sizeof(labels->mission_title));
        if (!end || (size_t)(end - title) < 20u)
            labels->coordinate_valid = false;
        else
            memcpy(labels->mission_title, title, (size_t)(end - title));
        if (!captive_cappo_navigation_glyphs_from_exe(
                packed_exe, packed_size, 0u, labels->coordinate_glyphs[0]) ||
            !captive_cappo_navigation_glyphs_from_exe(
                packed_exe, packed_size, 2u, labels->coordinate_glyphs[1]))
            labels->coordinate_valid = false;
        labels->palette_index = captive_cappo_label_palette(module);
        /* CF18 and CF08 select colors 0x11 and 0x14. The planar
         * color table supplies the low four bits of the holomap's
         * VGA palette bank, observed at indices 16 through 31. */
        labels->point_palette[0] = (uint8_t)(16u + (module[0x10ADu + 0x11u] >> 4u));
        labels->point_palette[1] = (uint8_t)(16u + (module[0x10ADu + 0x14u] >> 4u));
    }
    free(module);
    labels->valid = ok;
    return ok;
}

bool captive_cappo_navigation_glyphs_from_exe(
    const uint8_t *packed_exe, size_t packed_size, uint16_t style_offset,
    CaptiveCappoNavigationGlyph glyphs[CAPTIVE_CAPPO_NAV_GLYPH_COUNT]) {
    if (!packed_exe || !glyphs || packed_size != CAPPO_PACKED_SIZE)
        return false;

    uint8_t digest[32];
    sha256_digest(packed_exe, packed_size, digest);
    if (!sha256_matches_hex(digest, CAPPO_PACKED_SHA256)) return false;

    uint8_t *module = NULL;
    size_t module_size = 0u;
    if (!unpack_load_module(packed_exe, packed_size, &module, &module_size))
        return false;
    const size_t data_base = (size_t)CAPPO_NAVIGATION_DGROUP * 16u;
    const size_t style_at = data_base + CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET;
    bool ok = module_size <= CAPPO_DOS_MEMORY_SIZE &&
        style_at <= module_size && 2u <= module_size - style_at;
    uint8_t *memory = ok ? (uint8_t *)calloc(CAPPO_DOS_MEMORY_SIZE, 1u) : NULL;
    CaptiveCappoNavigationGlyph *decoded = ok
        ? (CaptiveCappoNavigationGlyph *)calloc(
              CAPTIVE_CAPPO_NAV_GLYPH_COUNT, sizeof(*decoded))
        : NULL;
    ok = ok && memory && decoded;
    if (ok) {
        memcpy(memory, module, module_size);
        memory[style_at] = (uint8_t)style_offset;
        memory[style_at + 1u] = (uint8_t)(style_offset >> 8);
        for (size_t i = 0; i < CAPTIVE_CAPPO_NAV_GLYPH_COUNT; ++i) {
            char glyph = i < 26u ? (char)('A' + i)
                : i < 36u ? (char)('0' + i - 26u) : ':';
            decoded[i].glyph = glyph;
            decoded[i].valid = captive_dos_navigation_glyph_decode(
                    memory, CAPPO_DOS_MEMORY_SIZE,
                    (uint16_t)CAPPO_NAVIGATION_DGROUP, glyph,
                    decoded[i].points, CAPTIVE_DOS_NAV_GLYPH_POINT_MAX,
                    &decoded[i].point_count);
        }
    }
    if (ok)
        memcpy(glyphs, decoded,
               CAPTIVE_CAPPO_NAV_GLYPH_COUNT * sizeof(*glyphs));
    free(decoded);
    free(memory);
    free(module);
    return ok;
}
