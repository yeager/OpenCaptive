#include "captive_dos_map.h"

#include <string.h>

#define DOS_MEMORY_SIZE 0x100000u

static bool range_inside(size_t offset, size_t length, size_t size) {
    return offset <= size && length <= size - offset;
}

bool captive_dos_iris_record_read(const uint8_t *memory, size_t memory_size,
    uint16_t ds_segment, unsigned ordinal, uint16_t *position, uint16_t *record) {
    size_t at = (size_t)ds_segment * 16u + CAPTIVE_DOS_IRIS_RECORD_OFFSET +
                (size_t)ordinal * 4u;
    if (!memory || !position || !record || ordinal >= CAPTIVE_DOS_IRIS_RECORD_COUNT ||
        !range_inside(at, 4u, memory_size)) return false;
    *position = (uint16_t)(memory[at] | ((uint16_t)memory[at + 1u] << 8u));
    *record = (uint16_t)(memory[at + 2u] | ((uint16_t)memory[at + 3u] << 8u));
    return true;
}

bool captive_dos_step_records_decode(const uint8_t *memory, size_t memory_size,
                                     uint16_t ds_segment, CaptiveStepRecords *out) {
    size_t base = (size_t)ds_segment * 16U;
    if (!memory || !out || !range_inside(base + 0x5E97U, 0x20U, memory_size))
        return false;
    CaptiveStepRecords result = {0};
    for (unsigned i = 0; i < 4U; ++i) {
        size_t a = base + 0x5EA3U - 4U * i;
        size_t b = base + 0x5EB3U - 4U * i;
        result.code_1b[i].position = (uint16_t)(memory[a] | (memory[a+1] << 8));
        result.code_1b[i].state = memory[a+2];
        result.code_1b[i].flags = memory[a+3];
        result.code_50[i].position = (uint16_t)(memory[b] | (memory[b+1] << 8));
        result.code_50[i].state = memory[b+2];
        result.code_50[i].flags = memory[b+3];
    }
    result.valid = 1u;
    *out = result;
    return true;
}

static uint16_t route_address(CaptiveDosCellRoute route);

static bool captive_bp_20e4(uint8_t input, uint8_t *adjusted) {
    if (!adjusted || input == 0U || input > 10U || input == 4U)
        return false;
    *adjusted = input > 4U ? (uint8_t)(input - 1U) : input;
    return true;
}

static bool captive_bp_20f3(uint8_t input, uint8_t *adjusted) {
    if (!adjusted || input == 4U) return false;
    *adjusted = input > 4U ? (uint8_t)(input - 1U) : input;
    return true;
}

static bool captive_descriptor_append(CaptiveDosDescriptorOperands *out,
                                      uint16_t descriptor_id) {
    if (!out || out->descriptor_count >= CAPTIVE_DOS_DESCRIPTOR_OPERAND_MAX)
        return false;
    out->descriptor_id[out->descriptor_count++] = descriptor_id;
    return true;
}

static bool captive_2089_operands(
    const uint8_t *memory, size_t memory_size,
    const CaptiveDosDispatchRecord *record,
    CaptiveDosDescriptorOperands *out) {
    /* CAPPO 0x2089 switches DS to 0x0E3F, finds the current state in the
     * four-entry table at DS:93AE, and emits two 0x20E4 operands. */
    const size_t base = (size_t)0x0E3FU * 16U;
    if (!range_inside(base + 0x5E95U, 2, memory_size) ||
        !range_inside(base + 0x93AEU, 16, memory_size))
        return false;
    uint16_t state = (uint16_t)(memory[base + 0x5E95U] |
                                ((uint16_t)memory[base + 0x5E96U] << 8));
    for (size_t i = 0; i < 4U; ++i) {
        size_t entry = base + 0x93AEU + i * 4U;
        uint16_t key = (uint16_t)(memory[entry] |
                                  ((uint16_t)memory[entry + 1U] << 8));
        if (key != state) continue;
        /* 2089 switches to DGROUP before reading the facing byte. */
        uint8_t direction = (uint8_t)((memory[entry + 2U] -
                                       memory[base + 0x5E84U]) & 3U);
        uint8_t bp;
        if (captive_bp_20e4(record->byte_at_4, &bp)) {
            if (!captive_descriptor_append(out,
                    (uint16_t)(0x301U + (uint16_t)direction * 9U + bp)))
                return false;
            if (!captive_descriptor_append(out, (uint16_t)(0x2F8U + bp)))
                return false;
        }
        return true;
    }
    return true;
}

static bool captive_2715_operand(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosDispatchRecord *record, uint16_t descriptor_base,
    CaptiveDosDescriptorOperands *out) {
    size_t base = (size_t)ds_segment * 16U;
    if (!range_inside(base + 0x5E8CU, 2, memory_size)) return false;
    uint16_t dx = (uint16_t)(record->byte_at_5 & 7U);
    uint16_t state = (uint16_t)(memory[base + 0x5E8CU] |
                                ((uint16_t)memory[base + 0x5E8DU] << 8));
    dx = (uint16_t)(dx - state);
    uint16_t adjustment = (dx & 4U) ? 1U : 0U;
    return captive_descriptor_append(out,
        (uint16_t)(descriptor_base + (uint16_t)record->byte_at_4 * 2U +
                   adjustment));
}

static bool captive_21d1_2259_operands(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosDispatchRecord *record, uint8_t raw,
    CaptiveDosDescriptorOperands *out) {
    size_t base = (size_t)ds_segment * 16U;
    if (!range_inside(base + CAPTIVE_DOS_FACING_OFFSET, 1, memory_size))
        return false;
    uint16_t ax = raw;
    uint8_t low = (uint8_t)(ax & 0x0FU);
    uint8_t dh = memory[base + CAPTIVE_DOS_FACING_OFFSET];
    if (low == 1U) ax = (uint16_t)(ax + 8U);
    if (ax & 8U) ++dh;
    if ((dh & 1U) == 0U) {
        /* CAPPO 0x21D1's even-facing branch has two fully resolved paths:
         * 0x22AA (AX&7 == 2) calls 0x236E with D0/E2, and 0x229A
         * (AX&7 == 4) calls it with F4/106.  0x236E -> 0x2578 sees DH=0
         * on both paths, so 0x20E4 applies the ordinary BP acceptance and
         * decrement rule to each operand.  Do not infer the remaining
         * branches here: 0x2220/0x232F/0x2345 depend on runtime tables. */
        if (record->byte_at_4 == 0U) return true;
        uint8_t bp;
        if (!captive_bp_20e4(record->byte_at_4, &bp)) return true;
        switch ((uint8_t)(ax & 7U)) {
            case 2U:
                if (!captive_descriptor_append(out,
                        (uint16_t)(0x0D0U + bp)) ||
                    !captive_descriptor_append(out,
                        (uint16_t)(0x0E2U + bp))) return false;
                break;
            case 4U:
                if (!captive_descriptor_append(out,
                        (uint16_t)(0x0F4U + bp)) ||
                    !captive_descriptor_append(out,
                        (uint16_t)(0x106U + bp))) return false;
                break;
            default:
                break;
        }
        return true;
    }
    if (record->byte_at_4 != 0x0CU) return true;

    /* CAPPO 0x2259 is reached only for BP=0x0C. Its 0x2DD7 calls select
     * fixed pairs from AX&7; other 0x21D1 branches remain unresolved. */
    switch ((uint8_t)(ax & 7U)) {
        case 2U:
            if (!captive_descriptor_append(out, 0x119U) ||
                !captive_descriptor_append(out, 0x11AU)) return false;
            break;
        case 7U:
            if (!captive_descriptor_append(out, 0x2ADU) ||
                !captive_descriptor_append(out, 0x2AEU)) return false;
            break;
        default:
            if (!captive_descriptor_append(out, 0x0D0U)) return false;
            break;
    }
    return true;
}

bool captive_dos_map_decode(const uint8_t *memory, size_t memory_size,
                            uint16_t ds_segment, CaptiveDosMapState *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;

    size_t base = (size_t)ds_segment * 16U;
    size_t map_offset = base + CAPTIVE_DOS_MAP_OFFSET;
    size_t auxiliary_offset = base + CAPTIVE_DOS_AUX_OFFSET;
    size_t x_offset = base + CAPTIVE_DOS_POSITION_X_OFFSET;
    size_t y_offset = base + CAPTIVE_DOS_POSITION_Y_OFFSET;
    size_t facing_offset = base + CAPTIVE_DOS_FACING_OFFSET;
    if (!range_inside(map_offset, CAPTIVE_DOS_MAP_SIZE, memory_size) ||
        !range_inside(auxiliary_offset, CAPTIVE_DOS_MAP_SIZE, memory_size) ||
        !range_inside(x_offset, 1, memory_size) ||
        !range_inside(y_offset, 1, memory_size) ||
        !range_inside(facing_offset, 1, memory_size))
        return false;

    memset(out, 0, sizeof(*out));
    out->ds_segment = ds_segment;
    memcpy(out->cells, memory + map_offset, CAPTIVE_DOS_MAP_SIZE);
    memcpy(out->auxiliary, memory + auxiliary_offset, CAPTIVE_DOS_MAP_SIZE);
    out->player_x = memory[x_offset];
    out->player_y = memory[y_offset];
    out->facing = (uint8_t)(memory[facing_offset] & 0x03U);
    return out->player_x < CAPTIVE_DOS_MAP_WIDTH &&
           out->player_y < CAPTIVE_DOS_MAP_HEIGHT;
}

bool captive_dos_dungeon_handoff_decode(const uint8_t *memory,
                                        size_t memory_size,
                                        CaptiveDosMapState *map,
                                        CaptiveDosGmParams *params) {
    return captive_dos_dungeon_handoff_decode_at(memory, memory_size,
        CAPTIVE_DOS_DGROUP_SEGMENT, map, params);
}

bool captive_dos_dungeon_handoff_decode_at(const uint8_t *memory,
    size_t memory_size, uint16_t ds_segment, CaptiveDosMapState *map,
    CaptiveDosGmParams *params) {
    if (!map || !params ||
        !captive_dos_map_decode(memory, memory_size, ds_segment, map) ||
        !captive_dos_gm_params_decode(memory, memory_size, params))
        return false;
    if (ds_segment != CAPTIVE_DOS_DGROUP_SEGMENT) {
        /* A relocated navigation buffer can occupy the same offsets.
         * Require dungeon geometry before attempting the full GM comparison
         * performed by the native importer. */
        size_t walls = 0u, floors = 0u;
        for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i) {
            uint8_t code = map->cells[i] & 0x7Fu;
            walls += code == 0x1Eu;
            floors += code == 0u;
        }
        if (walls < 32u || floors < 4u) return false;
    }
    /* GM selects its boundary entry from the parameter-dependent map passes;
     * the output byte is not constant across generator branches. Require a
     * boundary player candidate here. The native importer authenticates the
     * exact selected coordinate and every map byte by regenerating GM output. */
    size_t position = (size_t)map->player_y * CAPTIVE_DOS_MAP_WIDTH +
                      map->player_x;
    return (map->player_y == 0u && map->cells[position] != 0u) ||
           (ds_segment != CAPTIVE_DOS_DGROUP_SEGMENT &&
            (map->cells[position] & 0x7Fu) == 0x2Eu);
}

bool captive_dos_dungeon_snapshot_decode(const uint8_t *memory,
                                         size_t memory_size,
                                         uint16_t ds_segment,
                                         CaptiveDosMapState *map) {
    if (!memory || !map || memory_size < DOS_MEMORY_SIZE ||
        !captive_dos_map_decode(memory, memory_size, ds_segment, map))
        return false;

    /* A phase-6 navigation buffer can contain a mostly 0x1E-filled placeholder
     * at the same offsets. Require a live dungeon's byte families and enough
     * interior content to distinguish it from that uninitialized window. */
    size_t base = (size_t)ds_segment * 16U + CAPTIVE_DOS_MAP_OFFSET;
    size_t wall_border = 0;
    size_t interior_floor = 0;
    size_t door_or_special = 0;
    for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i) {
        uint8_t cell = memory[base + i];
        wall_border += cell == 0x1Eu;
        interior_floor += cell == 0x80u;
        door_or_special += cell == 0x20u || cell == 0x21u ||
                           cell == 0x2Cu || cell == 0x2Eu;
    }
    uint8_t player_cell = map->cells[
        (size_t)map->player_y * CAPTIVE_DOS_MAP_WIDTH + map->player_x];
    bool player_cell_known = player_cell == 0x20u || player_cell == 0x21u ||
                             player_cell == 0xA0u || player_cell == 0xA1u ||
                             player_cell == 0xA6u ||
                             player_cell == 0x2Cu || player_cell == 0x2Eu ||
                             player_cell == 0x80u || player_cell == 0xACu ||
                             player_cell == 0xAEu;
    return wall_border >= 32u && interior_floor >= 4u &&
           door_or_special >= 8u && player_cell_known;
}

bool captive_dos_gm_params_decode(const uint8_t *memory, size_t memory_size,
                                  CaptiveDosGmParams *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;
    const size_t offsets[4] = {
        CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET,
        CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET,
        CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET,
        CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET,
    };
    for (size_t i = 0; i < 4; ++i)
        if (!range_inside(offsets[i], 2, memory_size)) return false;

    uint16_t values[4];
    for (size_t i = 0; i < 4; ++i) {
        size_t at = offsets[i];
        values[i] = (uint16_t)(memory[at] |
                               ((uint16_t)memory[at + 1U] << 8));
    }

    *out = (CaptiveDosGmParams){values[0], values[1], values[2], values[3]};
    return true;
}

bool captive_dos_pointer_decode(const uint8_t *memory, size_t memory_size,
                                uint16_t cs_segment,
                                CaptiveDosPointerState *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;

    size_t base = (size_t)cs_segment * 16U;
    size_t x_at = base + CAPTIVE_DOS_POINTER_X_CS_OFFSET;
    size_t y_at = base + CAPTIVE_DOS_POINTER_Y_CS_OFFSET;
    if (!range_inside(x_at, 2, memory_size) ||
        !range_inside(y_at, 2, memory_size)) return false;

    uint16_t x = (uint16_t)(memory[x_at] |
                            ((uint16_t)memory[x_at + 1U] << 8));
    uint16_t y = (uint16_t)(memory[y_at] |
                            ((uint16_t)memory[y_at + 1U] << 8));
    if (x > 304u || y > 198u) return false;
    *out = (CaptiveDosPointerState){x, y};
    return true;
}

bool captive_dos_navigation_decode(const uint8_t *memory, size_t memory_size,
                                   uint16_t ds_segment,
                                   CaptiveDosNavigationState *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;
    size_t base = (size_t)ds_segment * 16U;
    size_t first = base + CAPTIVE_DOS_NAV_SCALE_OFFSET;
    size_t mask_at = base + CAPTIVE_DOS_NAV_MARKER_MASK_OFFSET;
    size_t marker_enable_at = base + CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET;
    if (!range_inside(first, 8, memory_size) ||
        !range_inside(mask_at, 2, memory_size) ||
        !range_inside(marker_enable_at, 2, memory_size)) return false;
    CaptiveDosNavigationState state = {
        .scale = (uint16_t)(memory[first] |
                            ((uint16_t)memory[first + 1U] << 8)),
        .x = (uint16_t)(memory[first + 2U] |
                        ((uint16_t)memory[first + 3U] << 8)),
        .y = (uint16_t)(memory[first + 4U] |
                        ((uint16_t)memory[first + 5U] << 8)),
        .tracking = (uint16_t)(memory[first + 6U] |
                               ((uint16_t)memory[first + 7U] << 8)),
        .marker_mask = (uint16_t)(memory[mask_at] |
                                  ((uint16_t)memory[mask_at + 1U] << 8)),
        .marker_enabled = (memory[marker_enable_at] & 1U) != 0,
    };
    if (state.scale > 8u) return false;
    *out = state;
    return true;
}

static bool captive_dos_segment_word(const uint8_t *memory, size_t memory_size,
                                    size_t segment_base, uint16_t offset,
                                    uint16_t *out);

bool captive_dos_flight_words_decode(const uint8_t *memory,
                                     size_t memory_size,
                                     uint16_t ds_segment,
                                     CaptiveDosFlightWords *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;
    size_t base = (size_t)ds_segment * 16U;
    const uint16_t offsets[] = {
        CAPTIVE_DOS_FLIGHT_WORD_98CE_OFFSET,
        CAPTIVE_DOS_FLIGHT_WORD_98D0_OFFSET,
        CAPTIVE_DOS_FLIGHT_WORD_98D6_OFFSET,
        CAPTIVE_DOS_FLIGHT_WORD_98DE_OFFSET,
        CAPTIVE_DOS_FLIGHT_WORD_98E0_OFFSET,
    };
    uint16_t values[sizeof(offsets) / sizeof(offsets[0])];
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (!captive_dos_segment_word(memory, memory_size, base,
                                      offsets[i], &values[i]))
            return false;
    }
    *out = (CaptiveDosFlightWords){
        .word_98ce = values[0],
        .word_98d0 = values[1],
        .word_98d6 = values[2],
        .word_98de = values[3],
        .word_98e0 = values[4],
    };
    return true;
}

bool captive_dos_flight_route_arrived(const CaptiveDosFlightWords *flight) {
    return flight && flight->word_98de >= 1u &&
           flight->word_98de <= CAPTIVE_DOS_FLIGHT_ROUTE_COUNT &&
           flight->word_98e0 == 6u;
}

static bool captive_dos_segment_word(const uint8_t *memory, size_t memory_size,
                                    size_t segment_base, uint16_t offset,
                                    uint16_t *out) {
    size_t at = segment_base + (size_t)offset;
    if (!range_inside(at, 2, memory_size)) return false;
    *out = (uint16_t)(memory[at] | ((uint16_t)memory[at + 1U] << 8));
    return true;
}

bool captive_dos_navigation_glyph_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    char glyph, CaptiveDosNavigationPoint *points, size_t point_capacity,
    size_t *point_count) {
    if (!memory || !points || !point_count || memory_size < DOS_MEMORY_SIZE)
        return false;

    unsigned glyph_index;
    if (glyph >= 'A' && glyph <= 'Z')
        glyph_index = (unsigned)(glyph - 'A');
    else if (glyph >= '0' && glyph <= '9')
        glyph_index = 26U + (unsigned)(glyph - '0');
    else if (glyph == ':')
        glyph_index = 36U;
    else
        return false;

    const size_t segment_base = (size_t)ds_segment * 16U;
    uint16_t record_offset;
    if (!captive_dos_segment_word(
            memory, memory_size, segment_base,
            (uint16_t)(CAPTIVE_DOS_NAV_SYMBOL_TABLE_OFFSET +
                       glyph_index * 2U), &record_offset))
        return false;

    uint16_t style_offset;
    if (!captive_dos_segment_word(memory, memory_size, segment_base,
                                  CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET,
                                  &style_offset))
        return false;

    size_t decoded_count = 0;
    bool terminated = false;
    for (size_t selector_index = 0; selector_index < 64U; ++selector_index) {
        uint16_t selector;
        if (!captive_dos_segment_word(
                memory, memory_size, segment_base,
                (uint16_t)(record_offset + selector_index * 2U), &selector))
            return false;
        if (selector & 0x8000U) {
            terminated = true;
            break;
        }

        /* CAPPO's `[selector + style - 0x32B0]` lookup at unpacked 0xD6F3
         * wraps to DS:CD50, then indexes the live vector-pointer table. */
        uint16_t lookup_offset = (uint16_t)(
            CAPTIVE_DOS_NAV_VECTOR_POINTERS_OFFSET + selector + style_offset);
        uint16_t vectors_offset;
        if (!captive_dos_segment_word(memory, memory_size, segment_base,
                                     lookup_offset, &vectors_offset))
            return false;

        uint16_t count_minus_one;
        if (!captive_dos_segment_word(memory, memory_size, segment_base,
                                     vectors_offset, &count_minus_one))
            return false;
        size_t vector_count = (size_t)count_minus_one + 1U;
        if (decoded_count > point_capacity ||
            vector_count > point_capacity - decoded_count)
            return false;

        for (size_t i = 0; i < vector_count; ++i) {
            uint16_t x_word, y_word;
            uint16_t point_offset = (uint16_t)(vectors_offset + 2U + i * 4U);
            if (!captive_dos_segment_word(memory, memory_size, segment_base,
                                         point_offset, &x_word) ||
                !captive_dos_segment_word(memory, memory_size, segment_base,
                                         (uint16_t)(point_offset + 2U),
                                         &y_word))
                return false;
            points[decoded_count] = (CaptiveDosNavigationPoint){
                .x = (int16_t)(x_word < 0x8000U
                                   ? (int32_t)x_word
                                   : (int32_t)x_word - 0x10000),
                .y = (int16_t)(y_word < 0x8000U
                                   ? (int32_t)y_word
                                   : (int32_t)y_word - 0x10000),
                .starts_group = i == 0U,
            };
            ++decoded_count;
        }
    }
    if (!terminated || decoded_count == 0U) return false;
    *point_count = decoded_count;
    return true;
}

bool captive_dos_navigation_glyph_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    char glyph, uint16_t origin_x, uint16_t origin_y, uint8_t color,
    uint8_t *work_buffer, size_t work_buffer_size) {
    const size_t required_size =
        CAPTIVE_DOS_NAV_WORK_WIDTH * CAPTIVE_DOS_NAV_WORK_HEIGHT;
    if (!work_buffer || work_buffer_size < required_size) return false;

    CaptiveDosNavigationPoint points[CAPTIVE_DOS_NAV_GLYPH_POINT_MAX];
    size_t point_count = 0;
    if (!captive_dos_navigation_glyph_decode(
            memory, memory_size, ds_segment, glyph, points,
            CAPTIVE_DOS_NAV_GLYPH_POINT_MAX, &point_count))
        return false;

    /* CAPPO 0xD74C plots one byte at y*0xA0+x after unsigned x<=0x8F and
     * y<=0x6F checks. Signed vector coordinates are added modulo 16 bits. */
    for (size_t i = 0; i < point_count; ++i) {
        uint16_t x = (uint16_t)(origin_x + points[i].x);
        uint16_t y = (uint16_t)(origin_y + points[i].y);
        if (x > 0x8FU || y > 0x6FU) continue;
        work_buffer[(size_t)y * CAPTIVE_DOS_NAV_WORK_WIDTH + x] = color;
    }
    return true;
}

bool captive_dos_navigation_pixel_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, uint16_t x, uint16_t y, uint8_t color,
    uint8_t *work_buffer, size_t work_buffer_size) {
    if (!memory || !work_buffer || memory_size < DOS_MEMORY_SIZE)
        return false;

    if (x > 0x8FU || y > 0x6FU) return true;

    const size_t data_base = (size_t)ds_segment * 16U;
    const size_t code_base = (size_t)cs_segment * 16U;
    const size_t mode_at = code_base + 0x000Au;
    if (!range_inside(mode_at, 1, memory_size)) return false;
    const size_t pixel = (size_t)y * CAPTIVE_DOS_NAV_WORK_WIDTH + x;
    if (memory[mode_at] == 0U) {
        const size_t required = CAPTIVE_DOS_NAV_WORK_WIDTH *
                                CAPTIVE_DOS_NAV_WORK_HEIGHT;
        if (work_buffer_size < required) return false;
        work_buffer[pixel] = color;
        return true;
    }

    /* CAPPO D74C gets the VGA mask from DS and the four destination color
     * bits from CS. Each plane is overwritten while preserving neighbors. */
    const size_t mask_index = (size_t)((~x) & 7U);
    const size_t mask_at = data_base + 0x144Eu + mask_index;
    const size_t color_at = code_base + 0x10ADu + color;
    if (!range_inside(mask_at, 1, memory_size) ||
        !range_inside(color_at, 1, memory_size) ||
        work_buffer_size < CAPTIVE_DOS_NAV_PLANE_BUFFER_SIZE)
        return false;

    static const size_t plane_offsets[4] = {0x1A40u, 0x1180u,
                                              0x08C0u, 0x0000u};
    const size_t byte_index = pixel >> 3;
    const uint8_t pixel_mask = memory[mask_at];
    uint8_t color_planes = memory[color_at];
    for (size_t plane = 0; plane < 4U; ++plane) {
        uint8_t *destination = &work_buffer[plane_offsets[plane] + byte_index];
        *destination |= pixel_mask;
        if ((color_planes & 0x80U) == 0U)
            *destination &= (uint8_t)~pixel_mask;
        color_planes <<= 1;
    }
    return true;
}

bool captive_dos_navigation_marker_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, uint16_t x, uint16_t y,
    uint8_t *work_buffer, size_t work_buffer_size) {
    if (!memory || !work_buffer || memory_size < DOS_MEMORY_SIZE)
        return false;

    const size_t data_base = (size_t)ds_segment * 16U;
    const size_t marker_gate_at = data_base +
                                  CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET;
    if (!range_inside(marker_gate_at, 2, memory_size)) return false;
    uint16_t marker_gate = (uint16_t)(memory[marker_gate_at] |
        ((uint16_t)memory[marker_gate_at + 1U] << 8));
    if ((marker_gate & 1U) == 0U) return true;
    if (x > 0x8FU || y > 0x6FU) return true;

    const size_t code_base = (size_t)cs_segment * 16U;
    const size_t mode_at = code_base + 0x000Au;
    if (!range_inside(mode_at, 1, memory_size)) return false;
    const size_t pixel = (size_t)y * CAPTIVE_DOS_NAV_WORK_WIDTH + x;
    if (memory[mode_at] == 0U) {
        const size_t required = CAPTIVE_DOS_NAV_WORK_WIDTH *
                                CAPTIVE_DOS_NAV_WORK_HEIGHT;
        if (work_buffer_size < required) return false;
        work_buffer[pixel] = 0x1FU;
        return true;
    }

    const size_t mask_index = (size_t)((~x) & 7U);
    const size_t mask_at = data_base + 0x144Eu + mask_index;
    if (!range_inside(mask_at, 1, memory_size) ||
        work_buffer_size < CAPTIVE_DOS_NAV_PLANE_BUFFER_SIZE)
        return false;

    static const size_t plane_offsets[4] = {0x0000u, 0x08C0u,
                                              0x1180u, 0x1A40u};
    const size_t byte_index = pixel >> 3;
    const uint8_t pixel_mask = memory[mask_at];
    for (size_t plane = 0; plane < 4U; ++plane)
        work_buffer[plane_offsets[plane] + byte_index] |= pixel_mask;
    return true;
}

bool captive_dos_navigation_point_set_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    CaptiveDosNavigationPointSet set, CaptiveDosNavigationMapPoint *points,
    size_t point_capacity, size_t *point_count) {
    if (!memory || !points || !point_count || memory_size < DOS_MEMORY_SIZE)
        return false;

    size_t table_offset, metadata_offset, count;
    switch (set) {
        case CAPTIVE_DOS_NAV_POINTS_A:
            table_offset = CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET;
            metadata_offset = CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET;
            count = CAPTIVE_DOS_NAV_POINT_SET_A_COUNT;
            break;
        case CAPTIVE_DOS_NAV_POINTS_B:
            table_offset = CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET;
            metadata_offset = CAPTIVE_DOS_NAV_POINT_SET_B_METADATA_OFFSET;
            count = CAPTIVE_DOS_NAV_POINT_SET_B_COUNT;
            break;
        default:
            return false;
    }
    if (point_capacity < count) return false;

    size_t segment_base = (size_t)ds_segment * 16U;
    size_t table = segment_base + table_offset;
    size_t metadata = segment_base + metadata_offset;
    if (!range_inside(table, count * 4U, memory_size) ||
        !range_inside(metadata, count * 4U, memory_size)) return false;
    for (size_t i = 0; i < count; ++i) {
        size_t at = table + i * 4U;
        uint16_t x = (uint16_t)(memory[at] |
                                ((uint16_t)memory[at + 1U] << 8));
        uint16_t y = (uint16_t)(memory[at + 2U] |
                                ((uint16_t)memory[at + 3U] << 8));
        points[i] = (CaptiveDosNavigationMapPoint){
            .world_x = (int16_t)(x < 0x8000U
                                     ? (int32_t)x
                                     : (int32_t)x - 0x10000),
            .world_y = (int16_t)(y < 0x8000U
                                     ? (int32_t)y
                                     : (int32_t)y - 0x10000),
            .marker_x = memory[metadata + i * 4U],
            .marker_y = memory[metadata + i * 4U + 1U],
            .marker_flags = memory[metadata + i * 4U + 2U],
            .marker_type = memory[metadata + i * 4U + 3U],
        };
    }
    *point_count = count;
    return true;
}

bool captive_dos_navigation_callbacks_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    CaptiveDosNavigationPointSet set, CaptiveDosNavigationCallbacks *out) {
    if (!memory || !out || memory_size < DOS_MEMORY_SIZE) return false;

    size_t table_offset;
    switch (set) {
        case CAPTIVE_DOS_NAV_POINTS_A:
            table_offset = CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET;
            break;
        case CAPTIVE_DOS_NAV_POINTS_B:
            table_offset = CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET;
            break;
        default:
            return false;
    }

    size_t table = (size_t)ds_segment * 16U + table_offset;
    if (!range_inside(table, CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT * 2U,
                      memory_size))
        return false;

    CaptiveDosNavigationCallbacks callbacks;
    for (size_t scale = 0;
         scale < CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT; ++scale) {
        size_t at = table + scale * 2U;
        callbacks.code_offsets[scale] = (uint16_t)(memory[at] |
            ((uint16_t)memory[at + 1U] << 8));
    }
    *out = callbacks;
    return true;
}

static int32_t captive_dos_arithmetic_shift(int16_t value, uint16_t shift) {
    int32_t signed_value = value;
    if (shift == 0U) return signed_value;
    if (signed_value >= 0)
        return signed_value >> shift;
    int32_t divisor = (int32_t)1 << shift;
    return -((-signed_value + divisor - 1) / divisor);
}

bool captive_dos_navigation_points_project(
    const CaptiveDosNavigationMapPoint *points, size_t point_count,
    const CaptiveDosNavigationState *state,
    CaptiveDosNavigationScreenPoint *projected, size_t projected_capacity) {
    if (!points || !state || !projected || point_count > projected_capacity ||
        state->scale > 8U)
        return false;

    for (size_t i = 0; i < point_count; ++i) {
        uint16_t x = (uint16_t)(captive_dos_arithmetic_shift(
            points[i].world_x, state->scale) + state->x);
        uint16_t y = (uint16_t)(captive_dos_arithmetic_shift(
            points[i].world_y, state->scale) + state->y);
        projected[i] = (CaptiveDosNavigationScreenPoint){
            .x = x,
            .y = y,
            .visible = x <= 0x8FU && y <= 0x6FU,
        };
    }
    return true;
}

bool captive_dos_navigation_marker_active(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosNavigationState *state, uint8_t marker_type,
    bool *active) {
    if (!memory || !state || !active || memory_size < DOS_MEMORY_SIZE ||
        state->scale > 8U)
        return false;
    *active = false;
    if (marker_type == 0U || marker_type == (uint8_t)(state->scale >> 8) ||
        !state->marker_enabled)
        return true;

    uint16_t type_index = (uint16_t)(marker_type - 1U);
    uint16_t offset = (uint16_t)(CAPTIVE_DOS_NAV_MARKER_TYPES_OFFSET +
                                 type_index * 2U);
    uint16_t type_mask;
    if (!captive_dos_segment_word(memory, memory_size,
                                 (size_t)ds_segment * 16U, offset,
                                 &type_mask))
        return false;
    *active = (type_mask & state->marker_mask) != 0;
    return true;
}

static void captive_dos_navigation_mark_coverage(
    uint8_t *coverage, size_t coverage_size, uint16_t x, uint16_t y) {
    if (!coverage || x > 0x8FU || y > 0x6FU) return;
    size_t pixel = (size_t)y * CAPTIVE_DOS_NAV_WORK_WIDTH + x;
    if (pixel < coverage_size) coverage[pixel] = 1U;
}

static bool captive_dos_navigation_pixel_plot_covered(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, uint16_t x, uint16_t y, uint8_t color,
    uint8_t *work_buffer, size_t work_buffer_size,
    uint8_t *coverage_buffer, size_t coverage_buffer_size) {
    if (!captive_dos_navigation_pixel_plot(
            memory, memory_size, ds_segment, cs_segment, x, y, color,
            work_buffer, work_buffer_size))
        return false;
    captive_dos_navigation_mark_coverage(
        coverage_buffer, coverage_buffer_size, x, y);
    return true;
}

bool captive_dos_navigation_point_set_plot_covered(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, const CaptiveDosNavigationState *state,
    CaptiveDosNavigationPointSet set,
    uint8_t *work_buffer, size_t work_buffer_size,
    uint8_t *coverage_buffer, size_t coverage_buffer_size) {
    if (!memory || !state || !work_buffer || memory_size < DOS_MEMORY_SIZE ||
        state->scale >= CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT ||
        (coverage_buffer && coverage_buffer_size <
            CAPTIVE_DOS_NAV_WORK_WIDTH * CAPTIVE_DOS_NAV_WORK_HEIGHT) ||
        (!coverage_buffer && coverage_buffer_size != 0U))
        return false;

    CaptiveDosNavigationCallbacks callbacks;
    if (!captive_dos_navigation_callbacks_decode(
            memory, memory_size, ds_segment, set, &callbacks))
        return false;
    uint16_t callback = callbacks.code_offsets[state->scale];
    if (callback == CAPTIVE_DOS_NAV_NOOP_POINT_CALLBACK) return true;
    bool symmetric_symbol =
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK ||
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_CALLBACK ||
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_CALLBACK ||
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK ||
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK;
    if (callback != CAPTIVE_DOS_NAV_CHUNKY_POINT_CALLBACK &&
        callback != CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK &&
        callback != CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK &&
        callback != CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK &&
        !symmetric_symbol)
        return false;

    size_t color_at = (size_t)ds_segment * 16U +
                      CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET;
    if (!range_inside(color_at, 1, memory_size)) return false;

    CaptiveDosNavigationMapPoint points[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
    size_t point_count = 0;
    if (!captive_dos_navigation_point_set_decode(
            memory, memory_size, ds_segment, set, points,
            CAPTIVE_DOS_NAV_POINT_SET_B_COUNT, &point_count))
        return false;

    CaptiveDosNavigationScreenPoint projected[
        CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
    if (!captive_dos_navigation_points_project(
            points, point_count, state, projected,
            CAPTIVE_DOS_NAV_POINT_SET_B_COUNT))
        return false;

    if (callback == CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK ||
        callback == CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK ||
        symmetric_symbol) {
        /* CAPPO D3C7 checks a wider signed clip rectangle, plots eight
         * relative vectors from DS:C556 through D3DF/D34C, then enters
         * D710 with BX=10. D710 skips label drawing for BX=10 when C442 is
         * clear; other C442/C444 combinations continue into shared metadata
         * and label handling and fail closed here. */
        uint16_t continuation_limit;
        size_t continuation_mode_at =
            (size_t)ds_segment * 16U + 0xC442U;
        if (!captive_dos_segment_word(memory, memory_size,
                (size_t)ds_segment * 16U, 0xC444U,
                &continuation_limit) ||
            !range_inside(continuation_mode_at, 1U, memory_size))
            return false;
        bool scale3_no_label = state->scale == 3U &&
                               memory[continuation_mode_at] != 0U &&
                               continuation_limit == 0x97U;
        bool scale5_no_label = state->scale == 5U &&
                               memory[continuation_mode_at] == 0U &&
                               continuation_limit <= 0x95U;
        bool symmetric_early_return = symmetric_symbol &&
                                      continuation_limit > 0x95U;
        /* D456 also enters D710 with BX=8. D710 returns immediately
         * when C444 exceeds 0x95, before examining C442. */
        if ((callback == CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK &&
             !scale3_no_label && !symmetric_early_return) ||
            (callback == CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK &&
             !scale3_no_label && !scale5_no_label) ||
            (symmetric_symbol && !symmetric_early_return))
            return false;

        if (callback == CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK) {
            const size_t pattern_at = (size_t)ds_segment * 16U +
                                      CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET;
            if (!range_inside(pattern_at, 8U * 4U, memory_size)) return false;
            for (size_t i = 0; i < point_count; ++i) {
                int16_t origin_x = (int16_t)projected[i].x;
                int16_t origin_y = (int16_t)projected[i].y;
                if (origin_x < -16 || origin_x > 159 ||
                    origin_y < -16 || origin_y > 127)
                    continue;
                for (size_t vector = 0; vector < 8U; ++vector) {
                    size_t at = pattern_at + vector * 4U;
                    uint16_t dx = (uint16_t)(memory[at] |
                        ((uint16_t)memory[at + 1U] << 8));
                    uint16_t dy = (uint16_t)(memory[at + 2U] |
                        ((uint16_t)memory[at + 3U] << 8));
                    if (!captive_dos_navigation_pixel_plot_covered(
                            memory, memory_size, ds_segment, cs_segment,
                            (uint16_t)(projected[i].x + dx),
                            (uint16_t)(projected[i].y + dy), memory[color_at],
                            work_buffer, work_buffer_size, coverage_buffer,
                            coverage_buffer_size))
                        return false;
                }
            }
        } else if (callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK) {
            const size_t pattern_at = (size_t)ds_segment * 16U +
                CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET;
            if (!range_inside(pattern_at,
                    CAPTIVE_DOS_NAV_SCALE4_PATTERN_WORD_COUNT * 2U, memory_size))
                return false;
            for (size_t i = 0; i < point_count; ++i) {
                int16_t x = (int16_t)projected[i].x, y = (int16_t)projected[i].y;
                if (x < -16 || x > 159 || y < -16 || y > 127) continue;
                for (size_t p = 0; p < CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT; ++p) {
                    size_t at = pattern_at + p * 4U;
                    uint16_t dx = (uint16_t)(memory[at] | ((uint16_t)memory[at + 1U] << 8));
                    uint16_t dy = (uint16_t)(memory[at + 2U] | ((uint16_t)memory[at + 3U] << 8));
                    uint16_t px = (uint16_t)(projected[i].x + dx);
                    uint16_t py = (uint16_t)(projected[i].y + dy);
                    if (px < CAPTIVE_DOS_NAV_WORK_WIDTH && py < CAPTIVE_DOS_NAV_WORK_HEIGHT &&
                        !captive_dos_navigation_pixel_plot_covered(
                            memory, memory_size, ds_segment, cs_segment, px, py,
                            memory[color_at], work_buffer, work_buffer_size,
                            coverage_buffer, coverage_buffer_size))
                        return false;
                }
            }
        } else {
            size_t pattern_offset = CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_OFFSET;
            size_t pattern_count = CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT;
            if (callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_CALLBACK) {
                pattern_offset = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_OFFSET;
                pattern_count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT;
            } else if (callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_CALLBACK) {
                pattern_offset = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_OFFSET;
                pattern_count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_COUNT;
            } else if (callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK) {
                pattern_offset = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_OFFSET;
                pattern_count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT;
            } else if (callback == CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK) {
                pattern_offset = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET;
                pattern_count = CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT;
            } else if (callback != CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK) {
                return false;
            }
            const size_t pattern_at = (size_t)ds_segment * 16U + pattern_offset;
            if (!range_inside(pattern_at, pattern_count * 2U, memory_size))
                return false;
            for (size_t i = 0; i < point_count; ++i) {
                int32_t origin_x = (int16_t)projected[i].x;
                int32_t origin_y = (int16_t)projected[i].y;
                if (origin_x < -80 || origin_x > 223 ||
                    origin_y < -110 || origin_y > 181)
                    continue;
                for (size_t si = 0; si < pattern_count; ++si) {
                    size_t at = pattern_at + si * 2U;
                    uint16_t offset = (uint16_t)(memory[at] |
                        ((uint16_t)memory[at + 1U] << 8));
                    const int32_t plots[8][2] = {
                        {origin_x + (int32_t)si, origin_y + offset},
                        {origin_x - (int32_t)si, origin_y - offset},
                        {origin_x - offset, origin_y + (int32_t)si},
                        {origin_x + offset, origin_y - (int32_t)si},
                        {origin_x + (int32_t)si, origin_y - offset},
                        {origin_x - (int32_t)si, origin_y + offset},
                        {origin_x - offset, origin_y - (int32_t)si},
                        {origin_x + offset, origin_y + (int32_t)si},
                    };
                    for (size_t vector = 0; vector < 8U; ++vector)
                        if (plots[vector][0] >= 0 && plots[vector][0] <= 0x8F &&
                            plots[vector][1] >= 0 && plots[vector][1] <= 0x6F &&
                            !captive_dos_navigation_pixel_plot_covered(
                                memory, memory_size, ds_segment, cs_segment,
                                (uint16_t)plots[vector][0],
                                (uint16_t)plots[vector][1],
                                memory[color_at], work_buffer,
                                work_buffer_size, coverage_buffer,
                                coverage_buffer_size))
                            return false;
                }
            }
        }
        return true;
    }

    for (size_t i = 0; i < point_count; ++i) {
        if (!projected[i].visible) continue;
        if (!captive_dos_navigation_pixel_plot_covered(
                memory, memory_size, ds_segment, cs_segment,
                projected[i].x, projected[i].y, memory[color_at],
                work_buffer, work_buffer_size, coverage_buffer,
                coverage_buffer_size))
            return false;
        if (callback == CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK) {
            uint16_t left = (uint16_t)(projected[i].x - 1U);
            uint16_t upper_left = (uint16_t)(projected[i].y - 1U);
            if (!captive_dos_navigation_pixel_plot_covered(
                    memory, memory_size, ds_segment, cs_segment,
                    left, projected[i].y, memory[color_at],
                    work_buffer, work_buffer_size, coverage_buffer,
                    coverage_buffer_size) ||
                !captive_dos_navigation_pixel_plot_covered(
                    memory, memory_size, ds_segment, cs_segment,
                    left, upper_left, memory[color_at],
                    work_buffer, work_buffer_size, coverage_buffer,
                    coverage_buffer_size))
                return false;
        }

        bool marker_active = false;
        if (!captive_dos_navigation_marker_active(
                memory, memory_size, ds_segment, state,
                points[i].marker_type, &marker_active))
            return false;
        if (marker_active) {
            if (!captive_dos_navigation_marker_plot(
                    memory, memory_size, ds_segment, cs_segment,
                    projected[i].x, projected[i].y,
                    work_buffer, work_buffer_size))
                return false;
            captive_dos_navigation_mark_coverage(
                coverage_buffer, coverage_buffer_size,
                projected[i].x, projected[i].y);
        }
    }
    return true;
}

bool captive_dos_navigation_point_set_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, const CaptiveDosNavigationState *state,
    CaptiveDosNavigationPointSet set,
    uint8_t *work_buffer, size_t work_buffer_size) {
    return captive_dos_navigation_point_set_plot_covered(
        memory, memory_size, ds_segment, cs_segment, state, set,
        work_buffer, work_buffer_size, NULL, 0U);
}

bool captive_dos_map_cell(const CaptiveDosMapState *state, int x, int y,
                          uint8_t *out_raw) {
    if (!state || !out_raw || x < 0 || x >= CAPTIVE_DOS_MAP_WIDTH ||
        y < 0 || y >= CAPTIVE_DOS_MAP_HEIGHT)
        return false;
    *out_raw = state->cells[y * CAPTIVE_DOS_MAP_WIDTH + x];
    return true;
}

bool captive_dos_view_window_build(const CaptiveDosMapState *state,
                                   CaptiveDosViewWindow *out) {
    if (!state || !out || state->facing > 3) return false;
    memset(out, 0, sizeof(*out));
    out->facing = state->facing;

    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 5; ++col) {
            int x = state->player_x;
            int y = state->player_y;
            /* CAPPO 1818 writes a fixed 5x5 buffer. For east/west
             * the inner loop walks map rows, for north/south columns.
             * Each outer iteration skips three buffer padding bytes. */
            switch (state->facing) {
                case 0:
                    x += col - 2;
                    y += row - 4;
                    break;
                case 1:
                    x += row - 4;
                    y += 2 - col;
                    break;
                case 2:
                    x += 2 - col;
                    y += 4 - row;
                    break;
                case 3:
                    x += 4 - row;
                    y += col - 2;
                    break;
                default:
                    return false;
            }
            if (x < 0 || x >= CAPTIVE_DOS_MAP_WIDTH ||
                y < 0 || y >= CAPTIVE_DOS_MAP_HEIGHT) {
                out->outside[row][col] = true;
                /* Keep an outside cell distinguishable from a real 0x00
                 * CAPPO cell.  No guessed map value is emitted. */
                continue;
            }
            out->raw[row][col] = state->cells[y * CAPTIVE_DOS_MAP_WIDTH + x];
        }
    }
    return true;
}

bool captive_dos_dispatch_record_read(const uint8_t *memory, size_t memory_size,
                                      uint16_t ds_segment, size_t ordinal,
                                      CaptiveDosDispatchRecord *out) {
    if (!memory || !out || ordinal >= CAPTIVE_DOS_DISPATCH_RECORD_COUNT ||
        memory_size < DOS_MEMORY_SIZE)
        return false;
    size_t offset = (size_t)ds_segment * 16U +
                    CAPTIVE_DOS_DISPATCH_RECORD_OFFSET +
                    ordinal * CAPTIVE_DOS_DISPATCH_RECORD_SIZE;
    if (!range_inside(offset, CAPTIVE_DOS_DISPATCH_RECORD_SIZE, memory_size))
        return false;
    const uint8_t *raw = memory + offset;
    out->word_at_0 = (uint16_t)(raw[0] | ((uint16_t)raw[1] << 8));
    out->word_at_2 = (uint16_t)(raw[2] | ((uint16_t)raw[3] << 8));
    out->byte_at_4 = raw[4];
    out->byte_at_5 = raw[5];
    out->byte_at_6 = raw[6];
    out->window_index = raw[7];
    return true;
}

bool captive_dos_dispatch_window_xy(uint8_t window_index, int *x, int *y) {
    if (!x || !y || window_index >= 40U ||
        (window_index % 8U) >= 5U)
        return false;
    *x = window_index % 8U;
    *y = window_index / 8U;
    return true;
}

static CaptiveDos1c90Result window_relative_byte(
    const CaptiveDosViewWindow *window, uint8_t window_index, int delta,
    uint8_t *out) {
    if (!window || !out || window_index >= 40U ||
        (window_index % 8U) >= 5U)
        return CAPTIVE_DOS_1C90_UNKNOWN;
    int offset = (int)window_index + delta;
    if (offset < 0 || offset >= 40 || (offset % 8) >= 5)
        return CAPTIVE_DOS_1C90_UNKNOWN;
    int x = offset % 8;
    int y = offset / 8;
    if (window->outside[y][x]) return CAPTIVE_DOS_1C90_UNKNOWN;
    *out = window->raw[y][x];
    return CAPTIVE_DOS_1C90_PASS;
}

CaptiveDos1c90Result captive_dos_1c90_evaluate(
    const CaptiveDosViewWindow *window,
    const CaptiveDosDispatchRecord *record, uint8_t raw) {
    if (!window || !record) return CAPTIVE_DOS_1C90_UNKNOWN;
    /* CAPPO 0x1C90 starts with `or bp,bp`; BP is record byte +4. */
    if (record->byte_at_4 == 0U) return CAPTIVE_DOS_1C90_FAIL;

    raw &= 0x7FU;
    uint8_t neighbour = 0;
    switch (record->byte_at_5) {
        case 1:
        case 3:
            /* DL=1 falls through to the DL=3 test at 1CB0. */
            if (record->byte_at_5 == 1U && raw != 0x1AU) {
                if (window_relative_byte(window, record->window_index, 9,
                                         &neighbour) != CAPTIVE_DOS_1C90_PASS)
                    return CAPTIVE_DOS_1C90_UNKNOWN;
                if (neighbour <= 0x1AU) return CAPTIVE_DOS_1C90_FAIL;
            }
            if (raw != 0x1CU) {
                if (window_relative_byte(window, record->window_index, 1,
                                         &neighbour) != CAPTIVE_DOS_1C90_PASS)
                    return CAPTIVE_DOS_1C90_UNKNOWN;
                if (neighbour <= 0x1AU) return CAPTIVE_DOS_1C90_FAIL;
            }
            return CAPTIVE_DOS_1C90_PASS;
        case 2:
            /* `raw == 22 || [di+7] > 1A`, then
             * `raw == 24 || [di-1] > 1A`. */
            if (raw != 0x22U) {
                if (window_relative_byte(window, record->window_index, 7,
                                          &neighbour) != CAPTIVE_DOS_1C90_PASS)
                    return CAPTIVE_DOS_1C90_UNKNOWN;
                if (neighbour <= 0x1AU) return CAPTIVE_DOS_1C90_FAIL;
            }
            if (raw != 0x24U) {
                if (window_relative_byte(window, record->window_index, -1,
                                          &neighbour) != CAPTIVE_DOS_1C90_PASS)
                    return CAPTIVE_DOS_1C90_UNKNOWN;
                if (neighbour <= 0x1AU) return CAPTIVE_DOS_1C90_FAIL;
            }
            return CAPTIVE_DOS_1C90_PASS;
        default:
            return CAPTIVE_DOS_1C90_FAIL;
    }
}

CaptiveDos1c90Result captive_dos_1c90_operand(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosViewWindow *window,
    const CaptiveDosDispatchRecord *record, uint8_t raw, uint16_t *descriptor) {
    size_t base = (size_t)ds_segment * 16U;
    if (!memory || !descriptor || !record ||
        !range_inside(base + 0x5E88U, 4, memory_size))
        return CAPTIVE_DOS_1C90_UNKNOWN;
    CaptiveDos1c90Result result = captive_dos_1c90_evaluate(window, record, raw);
    if (result != CAPTIVE_DOS_1C90_PASS) return result;
    unsigned parity;
    if (record->byte_at_5 == 2U) {
        parity = (memory[base + 0x5E88U] + 1U) & 1U;
    } else if (record->byte_at_5 == 3U) {
        parity = memory[base + 0x5E8AU] & 1U;
    } else {
        parity = memory[base + 0x5E88U] & 1U;
    }
    *descriptor = (uint16_t)(record->byte_at_4 + parity);
    return CAPTIVE_DOS_1C90_PASS;
}

bool captive_dos_dispatch_descriptor_operands(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosDispatchRecord *record, uint8_t raw,
    CaptiveDosDescriptorOperands *out) {
    if (!memory || !record || !out || memory_size < DOS_MEMORY_SIZE)
        return false;

    memset(out, 0, sizeof(*out));
    raw &= 0x7FU;
    CaptiveDosCellRoute route = (record->byte_at_5 & 0x08U)
        ? captive_dos_cell_route(raw)
        : captive_dos_cell_route_normal(raw);
    out->handler_address = route_address(route);
    /* Only these entries unconditionally enter the shared helper before
     * their own descriptor work. Other handlers may call it conditionally
     * or use a different rendering path. */
    out->calls_1c90_first = route == CAPTIVE_DOS_CELL_ROUTE_1C90 ||
        route == CAPTIVE_DOS_CELL_ROUTE_1D17 ||
        route == CAPTIVE_DOS_CELL_ROUTE_1E35 ||
        route == CAPTIVE_DOS_CELL_ROUTE_1DFC ||
        route == CAPTIVE_DOS_CELL_ROUTE_1E13 ||
        route == CAPTIVE_DOS_CELL_ROUTE_1DC9 ||
        route == CAPTIVE_DOS_CELL_ROUTE_1DF2 ||
        route == CAPTIVE_DOS_CELL_ROUTE_445A;

    /* 1DC9 calls the shared helper, then draws 2AF + the record's
     * byte at SI when its signed comparison with 10h succeeds. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1DC9) {
        uint8_t value = record->byte_at_6;
        if (value <= 0x10U || value >= 0x80U) {
            out->descriptor_id[0] = (uint16_t)(0x2AFU + value);
            out->descriptor_count = 1;
        }
        return true;
    }

    /* 1D72 searches the four DGROUP records through 2531. A missing
     * match takes the same continuation as value zero, without setting
     * the 5E8E drawing flags. The flag affects copying, not operand IDs. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1D72) {
        const size_t base = 0x0E3FU * 16U;
        if (!range_inside(base + 0x5E97U, 16, memory_size)) return false;
        uint16_t key = (uint16_t)(memory[base + 0x5E95U] |
                                  ((uint16_t)memory[base + 0x5E96U] << 8));
        unsigned value = 0;
        for (size_t i = 0; i < 4; ++i) {
            size_t entry = base + 0x5EA3U - 4U * i;
            uint16_t candidate = (uint16_t)(memory[entry] |
                                           ((uint16_t)memory[entry + 1U] << 8));
            if (candidate == key) {
                value = memory[entry + 2U];
                break;
            }
        }
        out->calls_1c90_first = value <= 2U;
        if (value == 0U && (int8_t)record->byte_at_6 <= 12) {
            out->descriptor_id[0] = (uint16_t)(0x164U + record->byte_at_6);
            out->descriptor_count = 1;
        }
        return true;
    }

    /* 1DF2 either returns when DS:12DC is nonzero or tail-calls
     * 1C90. It has no additional descriptor after the helper. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1DF2) {
        size_t at = (size_t)ds_segment * 16U + 0x12DCU;
        if (!range_inside(at, 2, memory_size)) return false;
        out->calls_1c90_first = memory[at] == 0 && memory[at + 1U] == 0;
        return true;
    }

    /* CAPPO 0x2103 calls 0x2761, then selects 0x2E6 or 0x2EF from the real
     * planet/state parity before entering 0x20E4.  0x20E4 rejects BP=0, BP>10
     * and BP=4, decrements BP for values 5..10, and adds it to the base. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_2103) {
        uint8_t bp = record->byte_at_4;
        if (!captive_bp_20e4(bp, &bp)) return true;
        size_t base = (size_t)ds_segment * 16U;
        if (!range_inside(base + 0x8CFDU, 2, memory_size) ||
            !range_inside(base + CAPTIVE_DOS_POSITION_X_OFFSET, 2,
                          memory_size) ||
            !range_inside(base + 0x5E8CU, 1, memory_size))
            return false;
        uint16_t mode = (uint16_t)(memory[base + 0x8CFDU] |
                                   ((uint16_t)memory[base + 0x8CFEU] << 8));
        uint16_t planet_sum = (uint16_t)(memory[base +
                                                CAPTIVE_DOS_POSITION_X_OFFSET] |
                                         ((uint16_t)memory[base +
                                            CAPTIVE_DOS_POSITION_X_OFFSET + 1U] << 8));
        uint16_t y_word = (uint16_t)(memory[base +
                                             CAPTIVE_DOS_POSITION_Y_OFFSET] |
                                     ((uint16_t)memory[base +
                                        CAPTIVE_DOS_POSITION_Y_OFFSET + 1U] << 8));
        planet_sum = (uint16_t)(planet_sum + y_word);
        uint16_t descriptor_base;
        if (mode == 3U) descriptor_base = 0x2EFU;
        else descriptor_base = (planet_sum & 1U) ? 0x2EFU : 0x2E6U;
        out->descriptor_id[0] = (uint16_t)(descriptor_base + bp);
        out->descriptor_count = 1;
        return true;
    }

    /* CAPPO 0x2171 surrounds both 0x20E4 calls with BP saves, so both
     * descriptor bases use the original record byte +4 and the same exact
     * adjustment. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_2171) {
        uint8_t bp = record->byte_at_4;
        if (!captive_bp_20e4(bp, &bp)) return true;
        out->descriptor_id[0] = (uint16_t)(0x349U + bp);
        out->descriptor_id[1] = (uint16_t)(0x352U + bp);
        out->descriptor_count = 2;
        return true;
    }

    /* CAPPO 0x218C uses 0x20F3, whose only rejection is BP==4; values above
     * four are decremented before the two descriptor calls. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_218C) {
        uint8_t bp = record->byte_at_4;
        if (!captive_bp_20f3(bp, &bp)) return true;
        out->descriptor_id[0] = (uint16_t)(0x35BU + bp);
        out->descriptor_id[1] = (uint16_t)(0x367U + bp);
        out->descriptor_count = 2;
        return true;
    }

    /* CAPPO 0x206A enters 0x207C, which makes two 0x20E4 calls. The
     * preceding 0x2768 call is a renderer-side side effect, not an operand
     * source or a condition for these two real descriptor IDs. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_206A) {
        uint8_t bp = record->byte_at_4;
        if (!captive_bp_20e4(bp, &bp)) return true;
        out->descriptor_id[0] = (uint16_t)(0x06BU + bp);
        out->descriptor_id[1] = (uint16_t)(0x074U + bp);
        out->descriptor_count = 2;
        return true;
    }

    /* CAPPO 0x20C7 enters 0x20D9, again producing two descriptors through
     * 0x20E4 after its mode-dependent 0x2768 side effect. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_20C7) {
        uint8_t bp = record->byte_at_4;
        if (!captive_bp_20e4(bp, &bp)) return true;
        out->descriptor_id[0] = (uint16_t)(0x086U + bp);
        out->descriptor_id[1] = (uint16_t)(0x07DU + bp);
        out->descriptor_count = 2;
        return true;
    }

    /* 201C branches on the raw cell byte retained in AL across 2768.
     * 20F3 accepts BP=0 and values above 10, unlike 20E4. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_201C) {
        uint8_t bp;
        if (!record->byte_at_4)
            return captive_2089_operands(memory, memory_size, record, out);
        if (raw <= 0x32U && captive_bp_20f3(record->byte_at_4, &bp) &&
            !captive_descriptor_append(out, (uint16_t)(0x08FU + bp)))
            return false;
        if (raw != 0x30U && raw <= 0x32U &&
            captive_bp_20e4(record->byte_at_4, &bp) &&
            !captive_descriptor_append(out, (uint16_t)(0x140U + bp)))
            return false;
        if (raw > 0x31U) {
            if (captive_bp_20f3(record->byte_at_4, &bp) &&
                !captive_descriptor_append(out, (uint16_t)(0x09BU + bp)))
                return false;
            if (raw != 0x33U && captive_bp_20e4(record->byte_at_4, &bp) &&
                !captive_descriptor_append(out, (uint16_t)(0x137U + bp)))
                return false;
        }
        return captive_2089_operands(memory, memory_size, record, out);
    }

    if (route == CAPTIVE_DOS_CELL_ROUTE_2065 ||
        route == CAPTIVE_DOS_CELL_ROUTE_21A0) {
        return captive_2089_operands(memory, memory_size, record, out);
    }

    if (route == CAPTIVE_DOS_CELL_ROUTE_26F8 ||
        route == CAPTIVE_DOS_CELL_ROUTE_2701) {
        uint16_t descriptor_base =
            route == CAPTIVE_DOS_CELL_ROUTE_26F8 ? 0x50U : 0x34U;
        if (!captive_2715_operand(memory, memory_size, ds_segment, record,
                                  descriptor_base, out))
            return false;
        return captive_2089_operands(memory, memory_size, record, out);
    }

    if (route == CAPTIVE_DOS_CELL_ROUTE_212F) {
        if (!captive_2715_operand(memory, memory_size, ds_segment, record,
                                  0x34U, out))
            return false;
        uint8_t bp;
        if (captive_bp_20e4(record->byte_at_4, &bp)) {
            if (!captive_descriptor_append(out, (uint16_t)(0x325U + bp)) ||
                !captive_descriptor_append(out, (uint16_t)(0x32EU + bp)))
                return false;
            size_t base = (size_t)ds_segment * 16U;
            if (!range_inside(base + 0x5EF4U, 1, memory_size)) return false;
            if ((memory[base + 0x5EF4U] & 1U) != 0U) {
                if (!captive_descriptor_append(out, (uint16_t)(0x337U + bp)) ||
                    !captive_descriptor_append(out, (uint16_t)(0x340U + bp)))
                    return false;
            }
        }
        return true;
    }

    if (route == CAPTIVE_DOS_CELL_ROUTE_21A9) {
        if (!captive_21d1_2259_operands(memory, memory_size, ds_segment,
                                       record, raw, out))
            return false;
        /* CAPPO 0x21A9 always calls 0x2089 after 0x21D1. */
        return captive_2089_operands(memory, memory_size, record, out);
    }

    /* CAPPO 0x1D17: after the 0x1C90 call, AL is byte 6 and the
     * orientation-adjusted word at DS:5CC2 is added before 0x2DD7. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1D17) {
        size_t base = (size_t)ds_segment * 16U;
        uint8_t direction = (uint8_t)((record->byte_at_5 -
                                       (memory[base + CAPTIVE_DOS_FACING_OFFSET] & 3U)) & 3U);
        if (record->byte_at_6 > 0x0CU) return true;
        if (!range_inside(base + 0x144EU + direction, 1, memory_size) ||
            !(memory[base + 0x144EU + direction] &
              (uint8_t)record->word_at_0))
            return true;
        uint16_t state = (uint16_t)(memory[base + 0x5E95U] |
                                    ((uint16_t)memory[base + 0x5E96U] << 8));
        uint16_t cached = (uint16_t)(memory[base + 0x5FF7U] |
                                     ((uint16_t)memory[base + 0x5FF8U] << 8));
        uint8_t table_index = memory[base + 0x5FF9U];
        bool cache_match = state == cached;
        if (!cache_match) {
            for (size_t i = 0; i < 100U; ++i) {
                size_t entry = base + 0x6025U + i * 4U;
                if (!range_inside(entry, 4, memory_size)) return false;
                uint16_t key = (uint16_t)(memory[entry] |
                                          ((uint16_t)memory[entry + 1] << 8));
                if (key == state) {
                    cache_match = true;
                    table_index = memory[entry + 2U];
                    break;
                }
            }
        }
        if (!cache_match) return true;
        size_t table = base + 0x5CC2u + (size_t)table_index * 2U;
        if (!range_inside(table, 2, memory_size)) return false;
        uint16_t adjustment = (uint16_t)(memory[table] |
                                          ((uint16_t)memory[table + 1] << 8));
        out->descriptor_id[0] = (uint16_t)(adjustment + record->byte_at_6);
        out->descriptor_count = 1;
        return true;
    }

    /* CAPPO 0x1E35.  0x1C90 is called first.  The handler then indexes the
     * caller-owned DS:1276 table with record byte 6; that table value, not
     * the cell code, is the operand carried into 0x2DD7. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1E35) {
        if (record->byte_at_6 > 0x0CU) return true;
        size_t table = (size_t)ds_segment * 16U + 0x1276u +
                       (size_t)record->byte_at_6;
        if (!range_inside(table, 1, memory_size)) return false;
        uint8_t table_value = memory[table];
        if (table_value & 0x80U) return true;
        size_t orientation_table = (size_t)ds_segment * 16U + 0x1296U +
                                    (size_t)record->byte_at_5;
        if (!range_inside(orientation_table, 1, memory_size)) return false;
        uint8_t orientation = memory[orientation_table];
        uint8_t facing = memory[(size_t)ds_segment * 16U +
                                CAPTIVE_DOS_FACING_OFFSET] & 3U;
        if (((uint8_t)(raw - 0x12U - orientation - facing) & 3U) != 0U)
            return true;
        if (raw & 0x04U) {
            out->descriptor_id[0] = (uint16_t)(table_value + 0x17EU);
            out->descriptor_count = 1;
            if (table_value >= 6U) {
                out->descriptor_id[1] = (uint16_t)(table_value - 6U + 0x18BU);
                out->descriptor_count = 2;
            }
        } else {
            out->descriptor_id[0] = (uint16_t)(table_value + 0x192U);
            out->descriptor_count = 1;
            if (table_value > 6U) {
                out->descriptor_id[1] = (uint16_t)(table_value + 0x199U);
                out->descriptor_count = 2;
            }
        }
        return true;
    }

    /* CAPPO 0x1DFC: the direct descriptor call is reached for cells <= 0x0C
     * after the shared guard. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1DFC && (int8_t)record->byte_at_6 <= 12) {
        out->descriptor_id[0] = (uint16_t)(record->byte_at_6 + 0x1EDU);
        out->descriptor_count = 1;
        return true;
    }

    /* CAPPO 0x1E13 has a direct 0x157 band; raw 0x0C additionally invokes
     * its special 0x42E2/0x432D path, which remains intentionally opaque. */
    if (route == CAPTIVE_DOS_CELL_ROUTE_1E13 && (int8_t)record->byte_at_6 <= 12) {
        out->descriptor_id[0] = (uint16_t)(record->byte_at_6 + 0x157U);
        out->descriptor_count = 1;
        return true;
    }

    return true;
}

CaptiveDosCellRoute captive_dos_cell_route(uint8_t raw) {
    switch (raw & 0x7FU) {
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x14: case 0x15: case 0x16: case 0x17:
            return CAPTIVE_DOS_CELL_ROUTE_1E35;
        case 0x18: return CAPTIVE_DOS_CELL_ROUTE_1DFC;
        case 0x19: return CAPTIVE_DOS_CELL_ROUTE_1E13;
        case 0x1A: return CAPTIVE_DOS_CELL_ROUTE_1DC9;
        case 0x1B: return CAPTIVE_DOS_CELL_ROUTE_1D72;
        case 0x1C: return CAPTIVE_DOS_CELL_ROUTE_212F;
        case 0x1E: return CAPTIVE_DOS_CELL_ROUTE_2701;
        case 0x22: return CAPTIVE_DOS_CELL_ROUTE_2171;
        case 0x24: return CAPTIVE_DOS_CELL_ROUTE_21A0;
        case 0x26: return CAPTIVE_DOS_CELL_ROUTE_26F8;
        case 0x28: return CAPTIVE_DOS_CELL_ROUTE_2103;
        case 0x2C: return CAPTIVE_DOS_CELL_ROUTE_206A;
        case 0x2E: return CAPTIVE_DOS_CELL_ROUTE_20C7;
        case 0x30: case 0x31: case 0x32:
        case 0x33: case 0x34:
            return CAPTIVE_DOS_CELL_ROUTE_201C;
        case 0x36: return CAPTIVE_DOS_CELL_ROUTE_218C;
        case 0x37: case 0x38: case 0x39: case 0x3A:
            return CAPTIVE_DOS_CELL_ROUTE_445A;
        case 0x3C: case 0x3E:
            return CAPTIVE_DOS_CELL_ROUTE_2065;
        case 0x3F: case 0x40: case 0x41: case 0x42: case 0x43:
        case 0x44: case 0x45: case 0x46: case 0x47:
        case 0x48: case 0x49: case 0x4A: case 0x4B:
        case 0x4C: case 0x4D: case 0x4E: case 0x4F:
        case 0x50: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x56: case 0x57:
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            return CAPTIVE_DOS_CELL_ROUTE_21A9;
        case 0x60: return CAPTIVE_DOS_CELL_ROUTE_272E;
        default: return CAPTIVE_DOS_CELL_ROUTE_NONE;
    }
}

CaptiveDosCellRoute captive_dos_cell_route_normal(uint8_t raw) {
    switch (raw & 0x7FU) {
        case 0x00: return CAPTIVE_DOS_CELL_ROUTE_1C90;
        case 0x01: case 0x02: case 0x03: case 0x04:
        case 0x05: case 0x06: case 0x07: case 0x08:
        case 0x09: case 0x0A: case 0x0B: case 0x0C:
        case 0x0D: case 0x0E: case 0x0F:
            return CAPTIVE_DOS_CELL_ROUTE_1D17;
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x14: case 0x15: case 0x16: case 0x17:
            return CAPTIVE_DOS_CELL_ROUTE_1E35;
        case 0x18: return CAPTIVE_DOS_CELL_ROUTE_1DFC;
        case 0x19: return CAPTIVE_DOS_CELL_ROUTE_1E13;
        case 0x1A: return CAPTIVE_DOS_CELL_ROUTE_1DC9;
        case 0x1B: return CAPTIVE_DOS_CELL_ROUTE_1D72;
        case 0x3E: return CAPTIVE_DOS_CELL_ROUTE_1DF2;
        default: return CAPTIVE_DOS_CELL_ROUTE_NONE;
    }
}

static uint16_t route_address(CaptiveDosCellRoute route) {
    switch (route) {
        case CAPTIVE_DOS_CELL_ROUTE_1C90: return 0x1C90;
        case CAPTIVE_DOS_CELL_ROUTE_1D17: return 0x1D17;
        case CAPTIVE_DOS_CELL_ROUTE_1B06: return 0x1B06;
        case CAPTIVE_DOS_CELL_ROUTE_1DF2: return 0x1DF2;
        case CAPTIVE_DOS_CELL_ROUTE_1E35: return 0x1E35;
        case CAPTIVE_DOS_CELL_ROUTE_1DFC: return 0x1DFC;
        case CAPTIVE_DOS_CELL_ROUTE_1E13: return 0x1E13;
        case CAPTIVE_DOS_CELL_ROUTE_1DC9: return 0x1DC9;
        case CAPTIVE_DOS_CELL_ROUTE_1D72: return 0x1D72;
        case CAPTIVE_DOS_CELL_ROUTE_212F: return 0x212F;
        case CAPTIVE_DOS_CELL_ROUTE_2701: return 0x2701;
        case CAPTIVE_DOS_CELL_ROUTE_2171: return 0x2171;
        case CAPTIVE_DOS_CELL_ROUTE_21A0: return 0x21A0;
        case CAPTIVE_DOS_CELL_ROUTE_26F8: return 0x26F8;
        case CAPTIVE_DOS_CELL_ROUTE_2103: return 0x2103;
        case CAPTIVE_DOS_CELL_ROUTE_206A: return 0x206A;
        case CAPTIVE_DOS_CELL_ROUTE_20C7: return 0x20C7;
        case CAPTIVE_DOS_CELL_ROUTE_201C: return 0x201C;
        case CAPTIVE_DOS_CELL_ROUTE_218C: return 0x218C;
        case CAPTIVE_DOS_CELL_ROUTE_445A: return 0x445A;
        case CAPTIVE_DOS_CELL_ROUTE_2065: return 0x2065;
        case CAPTIVE_DOS_CELL_ROUTE_21A9: return 0x21A9;
        case CAPTIVE_DOS_CELL_ROUTE_272E: return 0x272E;
        case CAPTIVE_DOS_CELL_ROUTE_NONE: return 0;
    }
    return 0;
}

uint16_t captive_dos_cell_route_address(uint8_t raw) {
    return route_address(captive_dos_cell_route(raw));
}

uint16_t captive_dos_cell_route_normal_address(uint8_t raw) {
    return route_address(captive_dos_cell_route_normal(raw));
}
