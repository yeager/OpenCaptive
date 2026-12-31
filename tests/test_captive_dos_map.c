#include "captive_dos_map.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void put_word(uint8_t *memory, size_t offset, uint16_t value) {
    memory[offset] = (uint8_t)value;
    memory[offset + 1U] = (uint8_t)(value >> 8);
}

int main(void) {
    uint8_t *memory = calloc(1, 0x100000u);
    assert(memory);
    const uint16_t ds = 0x2942;
    const size_t base = (size_t)ds * 16U;
    CaptiveStepRecords records;
    put_word(memory, base + 0x5EA3u, 0x1020u);
    memory[base + 0x5EA5u] = 2u;
    memory[base + 0x5EA6u] = 0x31u;
    put_word(memory, base + 0x5EABu, 0x1021u);
    memory[base + 0x5EADu] = 1u;
    memory[base + 0x5EAEu] = 0x12u;
    assert(captive_dos_step_records_decode(memory, 0x100000u, ds, &records));
    assert(records.valid && records.code_1b[0].position == 0x1020u &&
           records.code_1b[0].state == 2u && records.code_1b[0].flags == 0x31u);
    assert(records.code_50[2].position == 0x1021u && records.code_50[2].state == 1u &&
           records.code_50[2].flags == 0x12u);
    assert(!captive_dos_step_records_decode(memory, base + 0x5EB2u, ds, &records));
    assert(records.code_50[2].position == 0x1021u);
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 4;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 5;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = 0x07;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 5 * 64 + 4] = 0xB6;

    CaptiveDosMapState state;
    assert(captive_dos_map_decode(memory, 0x100000u, ds, &state));
    assert(state.player_x == 4 && state.player_y == 5);
    assert(state.facing == 3);
    put_word(memory, CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET, 0x0001);
    put_word(memory, CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET, 0x0006);
    put_word(memory, CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET, 0x0001);
    put_word(memory, CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET, 0x0001);
    CaptiveDosGmParams params;
    assert(captive_dos_gm_params_decode(memory, 0x100000u, &params));
    assert(params.ax == 1 && params.bx == 6 && params.cx == 1 && params.dx == 1);
    /* A parameter record alone is not a dungeon handoff. */
    CaptiveDosMapState handoff_map;
    assert(!captive_dos_dungeon_handoff_decode(memory, 0x100000u,
                                               &handoff_map, &params));
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 7;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 0;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 7] = 0xA0;
    /* The handoff decoder is bound to the documented fixed DGROUP, not this
     * unrelated active segment. */
    assert(!captive_dos_dungeon_handoff_decode(memory, 0x100000u,
                                               &handoff_map, &params));
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 4;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 5;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 7] = 0x1F;
    memory[base + CAPTIVE_DOS_MAP_OFFSET + 7] = 0xA0;
    put_word(memory, CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET, 0);
    put_word(memory, CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET, 0);
    put_word(memory, CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET, 2);
    put_word(memory, CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET, 0);
    assert(captive_dos_gm_params_decode(memory, 0x100000u, &params));
    assert(params.ax == 0 && params.bx == 0 && params.cx == 2 &&
           params.dx == 0);
    assert(!captive_dos_gm_params_decode(memory, 0xFFFFu, &params));
    /* A valid checkpoint is accepted only from the documented dungeon DGROUP. */
    const size_t dungeon_base =
        (size_t)CAPTIVE_DOS_DGROUP_SEGMENT * 16U;
    memory[dungeon_base + CAPTIVE_DOS_POSITION_X_OFFSET] = 9;
    memory[dungeon_base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 0;
    memory[dungeon_base + CAPTIVE_DOS_FACING_OFFSET] = 1;
    memory[dungeon_base + CAPTIVE_DOS_MAP_OFFSET + 9] = 0x1E;
    assert(captive_dos_dungeon_handoff_decode(memory, 0x100000u,
                                              &handoff_map, &params));
    assert(handoff_map.ds_segment == CAPTIVE_DOS_DGROUP_SEGMENT &&
           handoff_map.player_x == 9 && handoff_map.player_y == 0 &&
           params.ax == 0 && params.bx == 0 && params.cx == 2 &&
           params.dx == 0);
    memory[dungeon_base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 1;
    assert(!captive_dos_dungeon_handoff_decode(memory, 0x100000u,
                                               &handoff_map, &params));

    /* A real running dungeon can be several steps past GM's initial 0x20
     * marker and live in CAPPO's active segment. Admit only its richer map
     * signature; the all-0x1E navigation placeholder must remain rejected. */
    const uint16_t runtime_ds = 0x1663;
    const size_t runtime_base = (size_t)runtime_ds * 16U;
    memset(memory + runtime_base + CAPTIVE_DOS_MAP_OFFSET, 0x1E,
           CAPTIVE_DOS_MAP_SIZE);
    for (size_t i = 0; i < 16; ++i)
        memory[runtime_base + CAPTIVE_DOS_MAP_OFFSET + 64u * (8u + i) + 16u] = 0x80;
    for (size_t i = 0; i < 12; ++i)
        memory[runtime_base + CAPTIVE_DOS_MAP_OFFSET + 64u * 16u + 16u + i] = 0x2C;
    for (size_t i = 0; i < 12; ++i)
        memory[runtime_base + CAPTIVE_DOS_MAP_OFFSET + 64u * 17u + 16u + i] = 0x20;
    memory[runtime_base + CAPTIVE_DOS_POSITION_X_OFFSET] = 20;
    memory[runtime_base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 16;
    memory[runtime_base + CAPTIVE_DOS_FACING_OFFSET] = 2;
    memory[runtime_base + CAPTIVE_DOS_MAP_OFFSET + 64u * 16u + 20u] = 0xAC;
    assert(captive_dos_dungeon_snapshot_decode(memory, 0x100000u,
                                                 runtime_ds, &handoff_map));
    assert(handoff_map.ds_segment == runtime_ds && handoff_map.player_x == 20 &&
           handoff_map.player_y == 16 &&
           handoff_map.cells[16u * 64u + 20u] == 0xAC);
    memset(memory + runtime_base + CAPTIVE_DOS_MAP_OFFSET, 0x1E,
           CAPTIVE_DOS_MAP_SIZE);
    assert(!captive_dos_dungeon_snapshot_decode(memory, 0x100000u,
                                                  runtime_ds, &handoff_map));

    const uint16_t cs = 0x0824;
    const size_t code_base = (size_t)cs * 16U;
    memory[code_base + CAPTIVE_DOS_POINTER_X_CS_OFFSET] = 0x30;
    memory[code_base + CAPTIVE_DOS_POINTER_X_CS_OFFSET + 1] = 0x01;
    memory[code_base + CAPTIVE_DOS_POINTER_Y_CS_OFFSET] = 0xC6;
    memory[code_base + CAPTIVE_DOS_POINTER_Y_CS_OFFSET + 1] = 0x00;
    CaptiveDosPointerState pointer;
    assert(captive_dos_pointer_decode(memory, 0x100000u, cs, &pointer));
    assert(pointer.x == 304 && pointer.y == 198);
    memory[code_base + CAPTIVE_DOS_POINTER_X_CS_OFFSET] = 0x31;
    assert(!captive_dos_pointer_decode(memory, 0x100000u, cs, &pointer));
    memory[base + CAPTIVE_DOS_NAV_SCALE_OFFSET] = 8;
    memory[base + CAPTIVE_DOS_NAV_X_OFFSET] = 0x48;
    memory[base + CAPTIVE_DOS_NAV_Y_OFFSET] = 0x38;
    memory[base + CAPTIVE_DOS_NAV_TRACKING_OFFSET] = 0x04;
    memory[base + CAPTIVE_DOS_NAV_MARKER_MASK_OFFSET] = 0x03;
    memory[base + CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET] = 0x01;
    CaptiveDosNavigationState nav;
    assert(captive_dos_navigation_decode(memory, 0x100000u, ds, &nav));
    assert(nav.scale == 8 && nav.x == 0x48 && nav.y == 0x38);
    assert(nav.tracking == 4);
    assert(nav.marker_mask == 3 && nav.marker_enabled);
    memory[base + CAPTIVE_DOS_NAV_X_OFFSET] = 0x44;
    assert(captive_dos_navigation_decode(memory, 0x100000u, ds, &nav));
    assert(nav.x == 0x44); /* one original keypad-left step */
    const uint16_t nav_ds = 0x1663;
    const size_t nav_base = (size_t)nav_ds * 16U;
    CaptiveDosFlightWords flight_words;
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98CE_OFFSET, 0x003A);
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98D0_OFFSET, 0x0020);
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98D6_OFFSET, 0xFFFF);
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98DE_OFFSET, 0xFFFF);
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98E0_OFFSET, 1);
    assert(captive_dos_flight_words_decode(memory, 0x100000u, nav_ds,
                                           &flight_words));
    assert(flight_words.word_98ce == 0x003A &&
           flight_words.word_98d0 == 0x0020 &&
           flight_words.word_98d6 == 0xFFFF &&
           flight_words.word_98de == 0xFFFF &&
           flight_words.word_98e0 == 1);
    assert(!captive_dos_flight_route_arrived(&flight_words));
    flight_words.word_98de = 1;
    flight_words.word_98e0 = 6;
    assert(captive_dos_flight_route_arrived(&flight_words));
    flight_words.word_98de = CAPTIVE_DOS_FLIGHT_ROUTE_COUNT + 1u;
    assert(!captive_dos_flight_route_arrived(&flight_words));
    assert(!captive_dos_flight_route_arrived(NULL));
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98CE_OFFSET, 0x0020);
    put_word(memory, nav_base + CAPTIVE_DOS_FLIGHT_WORD_98E0_OFFSET, 0);
    assert(captive_dos_flight_words_decode(memory, 0x100000u, nav_ds,
                                           &flight_words));
    assert(flight_words.word_98ce == flight_words.word_98d0 &&
           flight_words.word_98e0 == 0 &&
           flight_words.word_98d6 == 0xFFFF &&
           flight_words.word_98de == 0xFFFF);
    assert(!captive_dos_flight_words_decode(memory, 0xFFFFFu, nav_ds,
                                            &flight_words));
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMBOL_TABLE_OFFSET, 0xC100);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMBOL_TABLE_OFFSET + 52U,
             0xC100); /* '0' is glyph index 26, after A..Z. */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMBOL_TABLE_OFFSET + 72U,
             0xC100); /* ':' is glyph index 36. */
    put_word(memory, nav_base + 0xC100, 0);
    put_word(memory, nav_base + 0xC102, 6);
    put_word(memory, nav_base + 0xC104, 0xFFFF);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET, 4);
    put_word(memory, nav_base + 0xCD54, 0xCE00);
    put_word(memory, nav_base + 0xCD5A, 0xCE20);
    put_word(memory, nav_base + 0xCE00, 1); /* CAPPO loop count minus one */
    put_word(memory, nav_base + 0xCE02, 0xFFFD);
    put_word(memory, nav_base + 0xCE04, 0xFFFE);
    put_word(memory, nav_base + 0xCE06, 4);
    put_word(memory, nav_base + 0xCE08, 5);
    put_word(memory, nav_base + 0xCE20, 0);
    put_word(memory, nav_base + 0xCE22, 0);
    put_word(memory, nav_base + 0xCE24, 0);
    CaptiveDosNavigationPoint glyph_points[4];
    size_t glyph_point_count = 0;
    assert(captive_dos_navigation_glyph_decode(
        memory, 0x100000u, nav_ds, 'A', glyph_points, 4,
        &glyph_point_count));
    assert(glyph_point_count == 3);
    assert(glyph_points[0].x == -3 && glyph_points[0].y == -2);
    assert(glyph_points[0].starts_group);
    assert(glyph_points[1].x == 4 && glyph_points[1].y == 5);
    assert(!glyph_points[1].starts_group);
    assert(glyph_points[2].x == 0 && glyph_points[2].y == 0);
    assert(glyph_points[2].starts_group);
    uint8_t nav_work[CAPTIVE_DOS_NAV_WORK_WIDTH *
                     CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    assert(captive_dos_navigation_glyph_plot(
        memory, 0x100000u, nav_ds, 'A', 10, 10, 0x18,
        nav_work, sizeof(nav_work)));
    assert(nav_work[8U * CAPTIVE_DOS_NAV_WORK_WIDTH + 7U] == 0x18);
    assert(nav_work[15U * CAPTIVE_DOS_NAV_WORK_WIDTH + 14U] == 0x18);
    assert(nav_work[10U * CAPTIVE_DOS_NAV_WORK_WIDTH + 10U] == 0x18);
    assert(nav_work[8U * CAPTIVE_DOS_NAV_WORK_WIDTH + 8U] == 0);
    memset(nav_work, 0, sizeof(nav_work));
    assert(captive_dos_navigation_glyph_plot(
        memory, 0x100000u, nav_ds, 'A', 143, 111, 0x11,
        nav_work, sizeof(nav_work)));
    assert(nav_work[109U * CAPTIVE_DOS_NAV_WORK_WIDTH + 140U] == 0x11);
    assert(nav_work[111U * CAPTIVE_DOS_NAV_WORK_WIDTH + 143U] == 0x11);
    size_t clipped_visible_points = 0;
    for (size_t i = 0; i < sizeof(nav_work); ++i)
        clipped_visible_points += nav_work[i] != 0;
    assert(clipped_visible_points == 2);

    /* CAPPO 0xD38A marker pixels require DS:5E8C bit zero and use white. */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET, 0);
    memory[code_base + 0x000A] = 0;
    uint8_t chunky[CAPTIVE_DOS_NAV_WORK_WIDTH *
                   CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    assert(captive_dos_navigation_marker_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2,
        chunky, sizeof(chunky)));
    assert(chunky[2U * CAPTIVE_DOS_NAV_WORK_WIDTH + 9U] == 0);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET, 1);
    assert(captive_dos_navigation_marker_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2,
        chunky, sizeof(chunky)));
    assert(chunky[2U * CAPTIVE_DOS_NAV_WORK_WIDTH + 9U] == 0x1F);

    /* CAPPO 0xD74C's chunky branch writes the supplied color index. */
    memset(chunky, 0, sizeof(chunky));
    assert(captive_dos_navigation_pixel_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2, 0x18,
        chunky, sizeof(chunky)));
    assert(chunky[2U * CAPTIVE_DOS_NAV_WORK_WIDTH + 9U] == 0x18);

    /* D74C gets the mask from DS and color plane pattern from CS. */
    memory[code_base + 0x000A] = 1;
    memory[nav_base + 0x144E + 6U] = 0x40;
    memory[code_base + 0x10AD + 0x18] = 0xA0;
    uint8_t planes[CAPTIVE_DOS_NAV_PLANE_BUFFER_SIZE];
    memset(planes, 0xFF, sizeof(planes));
    assert(captive_dos_navigation_pixel_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2, 0x18,
        planes, sizeof(planes)));
    size_t pixel_byte = (2U * CAPTIVE_DOS_NAV_WORK_WIDTH + 9U) >> 3;
    assert(planes[0x1A40u + pixel_byte] == 0xFF);
    assert(planes[0x1180u + pixel_byte] == 0xBF);
    assert(planes[0x08C0u + pixel_byte] == 0xFF);
    assert(planes[pixel_byte] == 0xBF);
    planes[0x1A40u + pixel_byte] |= 0x80;
    assert(captive_dos_navigation_pixel_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2, 0x18,
        planes, sizeof(planes)));
    assert(planes[0x1A40u + pixel_byte] == 0xFF);
    assert(!captive_dos_navigation_pixel_plot(
        memory, 0x100000u, nav_ds, cs, 9, 2, 0x18,
        planes, sizeof(planes) - 1U));
    assert(captive_dos_navigation_pixel_plot(
        memory, 0x100000u, nav_ds, cs, 0x90, 2, 0x18,
        planes, sizeof(planes)));

    assert(!captive_dos_navigation_glyph_plot(
        memory, 0x100000u, nav_ds, 'A', 10, 10, 0x18,
        nav_work, sizeof(nav_work) - 1U));
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET,
             0xFE00); /* -512 */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 2U,
             0xEE00); /* -4608 */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 4U,
             0x0100);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 6U,
             0xFEFF); /* -257 */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 8U,
             0x7FFF);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 10U,
             0x7FFF);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET + 3U,
             1);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET + 7U,
             2);
    memory[nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET] = 0x11;
    memory[nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET + 1U] = 0x07;
    memory[nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET + 2U] = 0xA5;
    memory[nav_base + CAPTIVE_DOS_NAV_MARKER_TYPES_OFFSET] = 1;
    memory[nav_base + CAPTIVE_DOS_NAV_MARKER_TYPES_OFFSET + 2U] = 2;
    CaptiveDosNavigationMapPoint raw_nav_points[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
    size_t raw_nav_point_count = 0;
    assert(captive_dos_navigation_point_set_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_A,
        raw_nav_points, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT,
        &raw_nav_point_count));
    assert(raw_nav_point_count == CAPTIVE_DOS_NAV_POINT_SET_A_COUNT);
    assert(raw_nav_points[0].world_x == -512 &&
           raw_nav_points[0].world_y == -4608);
    assert(raw_nav_points[0].marker_x == 0x11 &&
           raw_nav_points[0].marker_y == 0x07 &&
           raw_nav_points[0].marker_flags == 0xA5);
    assert(raw_nav_points[0].marker_type == 1);
    assert(raw_nav_points[1].marker_type == 2);
    assert(raw_nav_points[2].marker_type == 0);
    assert(!captive_dos_navigation_point_set_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_A,
        raw_nav_points, CAPTIVE_DOS_NAV_POINT_SET_A_COUNT - 1U,
        &raw_nav_point_count));
    assert(captive_dos_navigation_point_set_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_B,
        raw_nav_points, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT,
        &raw_nav_point_count));
    assert(raw_nav_point_count == CAPTIVE_DOS_NAV_POINT_SET_B_COUNT);
    assert(captive_dos_navigation_point_set_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_A,
        raw_nav_points, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT,
        &raw_nav_point_count));
    static const uint16_t set_a_callbacks[CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT] = {
        0xD4BF, 0xD4A4, 0xD489, 0xD46E, 0xD456, 0xD3C7, 0xD338,
        0xD34C, 0xD34C,
    };
    static const uint16_t set_b_callbacks[CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT] = {
        0xD489, 0xD46E, 0xD456, 0xD3C7, 0xD338, 0xD34C, 0xD34C,
        0xD532, 0xD532,
    };
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT; ++i) {
        put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET +
                          i * 2U, set_a_callbacks[i]);
        put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET +
                          i * 2U, set_b_callbacks[i]);
    }
    CaptiveDosNavigationCallbacks callbacks;
    assert(captive_dos_navigation_callbacks_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_A, &callbacks));
    assert(callbacks.code_offsets[0] == 0xD4BF &&
           callbacks.code_offsets[7] == 0xD34C &&
           callbacks.code_offsets[8] == 0xD34C);
    assert(captive_dos_navigation_callbacks_decode(
        memory, 0x100000u, nav_ds, CAPTIVE_DOS_NAV_POINTS_B, &callbacks));
    assert(callbacks.code_offsets[0] == 0xD489 &&
           callbacks.code_offsets[6] == 0xD34C &&
           callbacks.code_offsets[7] == 0xD532 &&
           callbacks.code_offsets[8] == 0xD532);
    assert(!captive_dos_navigation_callbacks_decode(
        memory, 0x100000u, nav_ds, (CaptiveDosNavigationPointSet)99,
        &callbacks));
    CaptiveDosNavigationState projection_state = {
        .scale = 8, .x = 0x48, .y = 0x38, .tracking = 0,
        .marker_mask = 1, .marker_enabled = true,
    };
    CaptiveDosNavigationScreenPoint projected_nav_points[
        CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
    assert(captive_dos_navigation_points_project(
        raw_nav_points, 3, &projection_state, projected_nav_points,
        CAPTIVE_DOS_NAV_POINT_SET_B_COUNT));
    assert(projected_nav_points[0].x == 70 &&
           projected_nav_points[0].y == 38 &&
           projected_nav_points[0].visible);
    assert(projected_nav_points[1].x == 73 &&
           projected_nav_points[1].y == 54 &&
           projected_nav_points[1].visible);
    assert(projected_nav_points[2].x == 199 &&
           projected_nav_points[2].y == 183 &&
           !projected_nav_points[2].visible);
    bool marker_active = false;
    assert(captive_dos_navigation_marker_active(
        memory, 0x100000u, nav_ds, &projection_state, 1, &marker_active));
    assert(marker_active);
    assert(captive_dos_navigation_marker_active(
        memory, 0x100000u, nav_ds, &projection_state, 2, &marker_active));
    assert(!marker_active);
    assert(captive_dos_navigation_marker_active(
        memory, 0x100000u, nav_ds, &projection_state, 0, &marker_active));
    assert(!marker_active);
    projection_state.marker_mask = 2;
    assert(captive_dos_navigation_marker_active(
        memory, 0x100000u, nav_ds, &projection_state, 2, &marker_active));
    assert(marker_active);
    projection_state.marker_enabled = false;
    assert(captive_dos_navigation_marker_active(
        memory, 0x100000u, nav_ds, &projection_state, 2, &marker_active));
    assert(!marker_active);

    /* At scale 8, set A dispatches to relocated D34C (unpacked D74C), so
     * the original projected color points can be composed. */
    memory[nav_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET] = 0x18;
    memory[code_base + 0x000A] = 0;
    uint8_t composed[CAPTIVE_DOS_NAV_WORK_WIDTH *
                      CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[38U * CAPTIVE_DOS_NAV_WORK_WIDTH + 70U] == 0x18);
    assert(composed[54U * CAPTIVE_DOS_NAV_WORK_WIDTH + 73U] == 0x18);
    assert(composed[100U * CAPTIVE_DOS_NAV_WORK_WIDTH + 90U] == 0);

    /* Planar callbacks write four 1-bit planes rather than indexed bytes.
     * Coverage must remain separate so a plotted black pixel is retained. */
    memory[code_base + 0x000A] = 1U;
    memory[code_base + 0x10ADU + 0x18U] = 0x40U;
    memory[nav_base + 0x144EU + ((~70U) & 7U)] = 0x80U;
    uint8_t coverage[CAPTIVE_DOS_NAV_WORK_WIDTH *
                     CAPTIVE_DOS_NAV_WORK_HEIGHT] = {0};
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot_covered(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed),
        coverage, sizeof(coverage)));
    size_t planar_byte = 38U * (CAPTIVE_DOS_NAV_WORK_WIDTH / 8U) + 70U / 8U;
    assert(composed[0x1180U + planar_byte] & 0x80U);
    assert(coverage[38U * CAPTIVE_DOS_NAV_WORK_WIDTH + 70U] == 1U);
    memory[code_base + 0x000A] = 0U;

    /* Set B selects runtime D532 (unpacked D932), a verified RET no-op. */
    memset(composed, 0x5A, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_B, composed, sizeof(composed)));
    assert(composed[0] == 0x5A);

    /* At scale 6, set A selects runtime D338 (unpacked D738), which emits
     * the center, left, and upper-left pixel through D74C. */
    projection_state.scale = 6;
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[56U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0x18);
    assert(composed[56U * CAPTIVE_DOS_NAV_WORK_WIDTH + 71U] == 0x18);
    assert(composed[55U * CAPTIVE_DOS_NAV_WORK_WIDTH + 71U] == 0x18);

    /* Runtime D3C7 reads eight relative points from DS:C556. Its observed
     * scale-5 path enters D710's no-metadata return when C442 is clear. */
    projection_state.scale = 5;
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET, 0);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 2U, 0);
    put_word(memory, nav_base + 0xC444U, 0x95);
    memory[nav_base + 0xC442U] = 0;
    for (size_t i = 0; i < 8U; ++i) {
        put_word(memory, nav_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET +
                 i * 4U, i == 0U ? 1U : 0U);
        put_word(memory, nav_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET +
                 i * 4U + 2U, i == 0U ? 2U : 0U);
    }
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[58U * CAPTIVE_DOS_NAV_WORK_WIDTH + 73U] == 0x18);

    /* A live scale-5 dump with C442=FF/C444=96 enters D710's label path;
     * keep it unsupported until that continuation is composed. */
    memory[nav_base + 0xC442U] = 0xFFU;
    put_word(memory, nav_base + 0xC444U, 0x96U);
    assert(!captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    memory[nav_base + 0xC442U] = 0U;

    /* At scale 3, D46E draws six C5C6 offsets through eight symmetric
     * D34C pixels, then D710 returns for C442!=0/C444=0x97. */
    projection_state.scale = 3;
    projection_state.x = 0x48;
    projection_state.y = 0x38;
    memory[nav_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET] = 0x18;
    memory[nav_base + 0xC442U] = 0xFF;
    put_word(memory, nav_base + 0xC444U, 0x97);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_OFFSET, 2);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_OFFSET + 2U,
             3);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET, 0);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + 2U, 0);
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[58U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0x18);

    assert(composed[54U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0x18);
    assert(composed[56U * CAPTIVE_DOS_NAV_WORK_WIDTH + 70U] == 0x18);
    assert(composed[59U * CAPTIVE_DOS_NAV_WORK_WIDTH + 73U] == 0x18);

    /* The scale-3 B list uses D3C7's eight C556 vectors and the same early
     * return; labels and marker metadata are not drawn on this path. */
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET, 0);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET + 2U, 0);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET, 1);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET + 2U,
             2);
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_B, composed, sizeof(composed)));
    assert(composed[58U * CAPTIVE_DOS_NAV_WORK_WIDTH + 73U] == 0x18);
    assert(composed[56U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0x18);

    /* Scale 0 uses D4BF's runtime C616 symmetric table and D710's early
     * return when C444 is greater than 0x95. Pattern values stay synthetic
     * here; production reads them from the authenticated local CAPPO image. */
    projection_state.scale = 0;
    put_word(memory, nav_base + 0xC444U, 0x96);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_OFFSET,
             2);
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[58U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0x18);

    /* D456 uses twenty (dx,dy) pairs. D710 returns for C444 > 0x95. */
    projection_state.scale = 4;
    put_word(memory, nav_base + 0xC444U, 0x97);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET, 2);
    put_word(memory, nav_base + CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET + 2U, 3);
    memset(composed, 0, sizeof(composed));
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    assert(composed[59U * CAPTIVE_DOS_NAV_WORK_WIDTH + 74U] == 0x18);
    assert(composed[58U * CAPTIVE_DOS_NAV_WORK_WIDTH + 72U] == 0);
    put_word(memory, nav_base + 0xC444U, 0x96);
    assert(captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    put_word(memory, nav_base + 0xC444U, 0x95);
    assert(!captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));
    projection_state.scale = 0;

    /* D710's shared metadata path is deliberately not composed yet. */
    put_word(memory, nav_base + 0xC444U, 0x95);
    memset(composed, 0, sizeof(composed));
    assert(!captive_dos_navigation_point_set_plot(
        memory, 0x100000u, nav_ds, cs, &projection_state,
        CAPTIVE_DOS_NAV_POINTS_A, composed, sizeof(composed)));

    assert(captive_dos_navigation_glyph_decode(
        memory, 0x100000u, nav_ds, '0', glyph_points, 4,
        &glyph_point_count));
    assert(glyph_point_count == 3);
    assert(captive_dos_navigation_glyph_decode(
        memory, 0x100000u, nav_ds, ':', glyph_points, 4,
        &glyph_point_count));
    assert(glyph_point_count == 3);
    assert(!captive_dos_navigation_glyph_decode(
        memory, 0x100000u, nav_ds, 'A', glyph_points, 2,
        &glyph_point_count));
    assert(!captive_dos_navigation_glyph_decode(
        memory, 0x100000u, nav_ds, 'a', glyph_points, 4,
        &glyph_point_count));
    uint8_t raw = 0;
    assert(captive_dos_map_cell(&state, 4, 5, &raw));
    assert(raw == 0xB6);
    assert(!captive_dos_map_cell(&state, -1, 0, &raw));
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = 4;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = 5;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = 0x07;
    for (int y = 0; y < CAPTIVE_DOS_MAP_HEIGHT; ++y)
        for (int x = 0; x < CAPTIVE_DOS_MAP_WIDTH; ++x)
            memory[base + CAPTIVE_DOS_MAP_OFFSET + y * 64 + x] =
                (uint8_t)(y * 64 + x);
    assert(captive_dos_map_decode(memory, 0x100000u, ds, &state));
    CaptiveDosViewWindow window;
    assert(captive_dos_view_window_build(&state, &window));
    assert(window.facing == 3);
    assert(window.raw[0][0] == (uint8_t)(3 * 64 + 8));
    assert(window.raw[0][4] == (uint8_t)(7 * 64 + 8));
    assert(window.raw[4][0] == (uint8_t)(3 * 64 + 4));
    assert(window.raw[4][4] == (uint8_t)(7 * 64 + 4));
    /* Give each map location a non-periodic test value across this window. */
    for (int i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i)
        state.cells[i] = (uint8_t)((i * 73 + i / 64 * 19) & 255);
    static const int corners[4][4][2] = {
        {{2,1},{6,1},{2,5},{6,5}},
        {{0,7},{0,3},{4,7},{4,3}},
        {{6,9},{2,9},{6,5},{2,5}},
        {{8,3},{8,7},{4,3},{4,7}}
    };
    for (unsigned facing = 0; facing < 4; ++facing) {
        state.facing = (uint8_t)facing;
        assert(captive_dos_view_window_build(&state, &window));
        for (unsigned corner = 0; corner < 4; ++corner) {
            int row = corner / 2 * 4, col = corner % 2 * 4;
            int x = corners[facing][corner][0], y = corners[facing][corner][1];
            assert(!window.outside[row][col]);
            assert(window.raw[row][col] == state.cells[y * 64 + x]);
        }
    }

    state.player_x = 0;
    state.player_y = 0;
    assert(captive_dos_view_window_build(&state, &window));
    assert(window.outside[0][0]);
    assert(captive_dos_cell_route(0x10) == CAPTIVE_DOS_CELL_ROUTE_1E35);
    assert(captive_dos_cell_route_address(0x10) == 0x1E35);
    assert(captive_dos_cell_route(0x90) == CAPTIVE_DOS_CELL_ROUTE_1E35);
    assert(captive_dos_cell_route(0x2F) == CAPTIVE_DOS_CELL_ROUTE_NONE);
    assert(captive_dos_cell_route(0x34) == CAPTIVE_DOS_CELL_ROUTE_201C);
    assert(captive_dos_cell_route_address(0x34) == 0x201C);
    assert(captive_dos_cell_route(0x5F) == CAPTIVE_DOS_CELL_ROUTE_21A9);
    assert(captive_dos_cell_route_address(0x5F) == 0x21A9);
    assert(captive_dos_cell_route(0x3F) == CAPTIVE_DOS_CELL_ROUTE_21A9);
    assert(captive_dos_cell_route_address(0x3F) == 0x21A9);
    assert(captive_dos_cell_route_normal(0x00) == CAPTIVE_DOS_CELL_ROUTE_1C90);
    assert(captive_dos_cell_route_normal_address(0x00) == 0x1C90);
    assert(captive_dos_cell_route_normal(0x0F) == CAPTIVE_DOS_CELL_ROUTE_1D17);
    assert(captive_dos_cell_route_normal_address(0x0F) == 0x1D17);
    assert(captive_dos_cell_route_normal(0x3E) == CAPTIVE_DOS_CELL_ROUTE_1DF2);
    assert(captive_dos_cell_route_normal_address(0x3E) == 0x1DF2);
    assert(CAPTIVE_DOS_DISPATCH_RECORD_COUNT == 38);
    int x = 0, y = 0;
    assert(captive_dos_dispatch_window_xy(0, &x, &y));
    assert(x == 0 && y == 0);
    assert(captive_dos_dispatch_window_xy(12, &x, &y));
    assert(x == 4 && y == 1);
    assert(!captive_dos_dispatch_window_xy(5, &x, &y));
    assert(captive_dos_cell_route(0x00) == CAPTIVE_DOS_CELL_ROUTE_NONE);
    CaptiveDosDispatchRecord record = {
        .word_at_0 = 0x03,
        .byte_at_5 = 0x03,
        .byte_at_6 = 0x03,
    };
    memory[base + 0x5CC2] = 0x03;
    memory[base + 0x5CC3] = 0x04;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = 1;
    memory[base + 0x5CC2 + 4] = 0x03;
    memory[base + 0x5CC2 + 5] = 0x04;
    memory[base + 0x5FF9] = 2; /* cached descriptor table index */
    memory[base + 0x1276 + 3] = 0x4A;
    memory[base + 0x1296 + 3] = 0x15;
    memory[base + 0x144E] = 0xFF;
    memory[base + 0x144E + 2] = 0xFF;
    CaptiveDosDescriptorOperands operands;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x03, &operands));
    assert(operands.handler_address == 0x1D17);
    assert(operands.descriptor_count == 1);
    assert(operands.descriptor_id[0] == 0x0406);
    memory[base + 0x5E95] = 0x56;
    memory[base + 0x6025] = 0x56;
    memory[base + 0x6027] = 3;
    memory[base + 0x5CC2 + 6] = 0x20;
    memory[base + 0x5CC2 + 7] = 0x04;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x03, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x0423);
    memory[base + 0x5E95] = 0;
    record.byte_at_5 = 0x03;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x10, &operands));
    assert(operands.handler_address == 0x1E35);
    assert(operands.descriptor_id[0] == 0x01DC);
    assert(operands.descriptor_id[1] == 0x01E3);
    memory[base + 0x1276 + 3] = 5;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x10, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x197);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x14, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x183);
    memory[base + 0x1276 + 3] = 6;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x14, &operands));
    assert(operands.descriptor_count == 2 && operands.descriptor_id[0] == 0x184 &&
           operands.descriptor_id[1] == 0x18B);
    memory[base + 0x1276 + 3] = 0x4A;
    record.byte_at_4 = 3;
    record.byte_at_5 = 0x08;
    memory[base + 0x8CFD] = 3;
    memory[base + 0x8CFE] = 0;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x28, &operands));
    assert(operands.handler_address == 0x2103);
    assert(operands.descriptor_count == 1);
    assert(operands.descriptor_id[0] == 0x02F2);
    record.byte_at_4 = 3;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x22, &operands));
    assert(operands.handler_address == 0x2171);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x034C);
    assert(operands.descriptor_id[1] == 0x0355);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x36, &operands));
    assert(operands.handler_address == 0x218C);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x035E);
    assert(operands.descriptor_id[1] == 0x036A);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x2C, &operands));
    assert(operands.handler_address == 0x206A);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x006E);
    assert(operands.descriptor_id[1] == 0x0077);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x2E, &operands));
    assert(operands.handler_address == 0x20C7);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x0089);
    assert(operands.descriptor_id[1] == 0x0080);
    memory[0x0E3FU * 16U + 0x5E95U] = 0x34;
    memory[0x0E3FU * 16U + 0x5E96U] = 0x12;
    memory[0x0E3FU * 16U + 0x93AEU] = 0x34;
    memory[0x0E3FU * 16U + 0x93AFU] = 0x12;
    memory[0x0E3FU * 16U + 0x93B0U] = 0x02;
    memory[0x0E3FU * 16U + 0x5E84U] = 0;
    record.byte_at_4 = 3;
    record.byte_at_5 = 9; /* CAPPO overlay dispatch: DL bit 3 is set. */
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x3E, &operands));
    assert(operands.handler_address == 0x2065);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x0316);
    assert(operands.descriptor_id[1] == 0x02FB);
    /* 2089 uses DGROUP facing, independent of the dispatch record's DL. */
    memory[0x0E3FU * 16U + 0x5E84U] = 1;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x3E, &operands));
    assert(operands.descriptor_id[0] == 0x030D);
    memory[0x0E3FU * 16U + 0x5E84U] = 0;
    for (unsigned raw = 0x30; raw <= 0x34; ++raw) {
        assert(captive_dos_dispatch_descriptor_operands(
            memory, 0x100000u, ds, &record, (uint8_t)raw, &operands));
        assert(operands.handler_address == 0x201C);
        const uint16_t expected[5][6] = {
            {0x092, 0x316, 0x2FB}, {0x092, 0x143, 0x316, 0x2FB},
            {0x092, 0x143, 0x09E, 0x13A, 0x316, 0x2FB},
            {0x09E, 0x316, 0x2FB}, {0x09E, 0x13A, 0x316, 0x2FB}
        };
        unsigned count = raw == 0x32 ? 6 : raw == 0x31 || raw == 0x34 ? 4 : 3;
        assert(operands.descriptor_count == count);
        for (unsigned j = 0; j < count; ++j)
            assert(operands.descriptor_id[j] == expected[raw - 0x30][j]);
    }
    memory[(size_t)ds * 16U + 0x5E8CU] = 4;
    memory[(size_t)ds * 16U + 0x5E8DU] = 0;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x26, &operands));
    assert(operands.handler_address == 0x26F8);
    assert(operands.descriptor_count == 3);
    assert(operands.descriptor_id[0] == 0x0057);
    assert(operands.descriptor_id[1] == 0x0316);
    assert(operands.descriptor_id[2] == 0x02FB);
    memory[(size_t)ds * 16U + 0x5EF4U] = 1;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x1C, &operands));
    assert(operands.handler_address == 0x212F);
    assert(operands.descriptor_count == 5);
    assert(operands.descriptor_id[0] == 0x003B);
    assert(operands.descriptor_id[1] == 0x0328);
    assert(operands.descriptor_id[2] == 0x0331);
    assert(operands.descriptor_id[3] == 0x033A);
    assert(operands.descriptor_id[4] == 0x0343);
    memory[(size_t)ds * 16U + CAPTIVE_DOS_FACING_OFFSET] = 0;
    record.byte_at_4 = 0x0C;
    record.byte_at_5 = 0x08;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x3F, &operands));
    assert(operands.handler_address == 0x21A9);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x02AD);
    assert(operands.descriptor_id[1] == 0x02AE);
    /* CAPPO 0x21D1 even-facing branches 0x22AA and 0x229A resolve through
     * 0x20E4 to the real D0/E2 and F4/106 descriptor pairs. */
    memory[0x0E3FU * 16U + 0x93AEU] = 0x99;
    memory[0x0E3FU * 16U + 0x93AFU] = 0x99;
    memory[(size_t)ds * 16U + CAPTIVE_DOS_FACING_OFFSET] = 0;
    record.byte_at_4 = 3;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x42, &operands));
    assert(operands.handler_address == 0x21A9);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x00D3);
    assert(operands.descriptor_id[1] == 0x00E5);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x44, &operands));
    assert(operands.handler_address == 0x21A9);
    assert(operands.descriptor_count == 2);
    assert(operands.descriptor_id[0] == 0x00F7);
    assert(operands.descriptor_id[1] == 0x0109);
    window.outside[0][0] = false;
    window.outside[0][1] = false;
    window.raw[0][0] = 0x1B;
    record.window_index = 0;
    record.byte_at_4 = 1;
    record.byte_at_5 = 3;
    assert(captive_dos_1c90_evaluate(
               &window, &record, 0x10) == CAPTIVE_DOS_1C90_FAIL);
    window.raw[0][1] = 0x1B;
    assert(captive_dos_1c90_evaluate(
               &window, &record, 0x10) == CAPTIVE_DOS_1C90_PASS);
    record.window_index = 4;
    assert(captive_dos_1c90_evaluate(
               &window, &record, 0x10) == CAPTIVE_DOS_1C90_UNKNOWN);
    /* DL=1 runs both neighbour tests, including the DL=3 fallthrough. */
    record.window_index = 0;
    record.byte_at_4 = 7;
    record.byte_at_5 = 1;
    window.outside[1][1] = false;
    window.raw[1][1] = 0x1B;
    window.raw[0][1] = 0x1A;
    assert(captive_dos_1c90_evaluate(&window, &record, 0x10) ==
           CAPTIVE_DOS_1C90_FAIL);
    window.raw[0][1] = 0x1B;
    memory[base + 0x5E88] = 1;
    memory[base + 0x5E8A] = 0;
    uint16_t helper_id = 0;
    assert(captive_dos_1c90_operand(memory, 0x100000u, ds, &window,
           &record, 0x10, &helper_id) == CAPTIVE_DOS_1C90_PASS);
    assert(helper_id == 8);
    record.byte_at_5 = 3;
    assert(captive_dos_1c90_operand(memory, 0x100000u, ds, &window,
           &record, 0x10, &helper_id) == CAPTIVE_DOS_1C90_PASS);
    assert(helper_id == 7);
    record.byte_at_5 = 2;
    window.outside[0][1] = false;
    window.raw[0][1] = 0x1B;
    /* Raw 22 bypasses +7, raw 24 bypasses -1. */
    assert(captive_dos_1c90_operand(memory, 0x100000u, ds, &window,
           &record, 0x24, &helper_id) == CAPTIVE_DOS_1C90_UNKNOWN);
    record.window_index = 1;
    window.raw[0][0] = 0x1B;
    window.outside[0][0] = false;
    window.raw[1][0] = 0x1B;
    window.outside[1][0] = false;
    assert(captive_dos_1c90_operand(memory, 0x100000u, ds, &window,
           &record, 0x24, &helper_id) == CAPTIVE_DOS_1C90_PASS);
    assert(helper_id == 7);
    record.byte_at_5 = 0;
    record.byte_at_6 = 0x10;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x1A, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x2BF);
    record.byte_at_6 = 0x11;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x1A, &operands));
    assert(operands.descriptor_count == 0);
    record.byte_at_6 = 0x80;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x1A, &operands));
    assert(operands.descriptor_id[0] == 0x32F);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x18, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x26D);
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x19, &operands));
    assert(operands.descriptor_count == 1 && operands.descriptor_id[0] == 0x1D7);
    {
        size_t group = 0x0E3Fu * 16u;
        memset(memory + group + 0x5E97, 0, 16);
        put_word(memory, group + 0x5E95, 0x1234);
        put_word(memory, group + 0x5E9F, 0x1234);
        for (unsigned value = 0; value < 4; ++value) {
            memory[group + 0x5EA1] = (uint8_t)value;
            assert(captive_dos_dispatch_descriptor_operands(
                memory, 0x100000u, ds, &record, 0x1B, &operands));
            assert(operands.calls_1c90_first == (value <= 2));
            assert(operands.descriptor_count == (value == 0));
            if (!value) assert(operands.descriptor_id[0] == 0x1E4);
        }
        put_word(memory, group + 0x5E95, 0x5678);
        assert(captive_dos_dispatch_descriptor_operands(
            memory, 0x100000u, ds, &record, 0x1B, &operands));
        assert(operands.calls_1c90_first && operands.descriptor_count == 1);
    }
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x3E, &operands));
    assert(operands.calls_1c90_first);
    memory[base + 0x12DC] = 1;
    assert(captive_dos_dispatch_descriptor_operands(
        memory, 0x100000u, ds, &record, 0x3E, &operands));
    assert(!operands.calls_1c90_first && operands.descriptor_count == 0);
    assert(!captive_dos_map_decode(memory, 0xFFFFFu, ds, &state));
    free(memory);
    return 0;
}
