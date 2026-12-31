#ifndef CAPTIVE_DOS_MAP_H
#define CAPTIVE_DOS_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "captive_step_records.h"

/* CAPPO's flat dungeon map is 64x32 bytes at DS:7CB3.  This module is an
 * analysis boundary for a caller-owned DOSBox-X memory dump; it deliberately
 * exposes the original byte codes instead of guessing OpenCaptive CellTypes.
 * CAPPO.EXE: map access at 0x4936/0x4949, position at DS:5E80/5E82. */
#define CAPTIVE_DOS_MAP_WIDTH 64
#define CAPTIVE_DOS_MAP_HEIGHT 32
#define CAPTIVE_DOS_MAP_SIZE (CAPTIVE_DOS_MAP_WIDTH * CAPTIVE_DOS_MAP_HEIGHT)
#define CAPTIVE_DOS_MAP_OFFSET 0x7CB3u
#define CAPTIVE_DOS_AUX_OFFSET 0x84D3u
#define CAPTIVE_DOS_POSITION_X_OFFSET 0x5E80u
#define CAPTIVE_DOS_POSITION_Y_OFFSET 0x5E82u
#define CAPTIVE_DOS_FACING_OFFSET 0x5E84u
#define CAPTIVE_DOS_IRIS_RECORD_OFFSET 0x61B5u
#define CAPTIVE_DOS_IRIS_RECORD_COUNT 8u
#define CAPTIVE_DOS_DGROUP_SEGMENT 0x0E3Fu
/* CAPPO's EXEC wrapper writes GM's four words to this fixed low-memory record;
 * GM.EXE reads AX/BX/CX/DX at physical 0000:04F4..04FA. */
#define CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET 0x04F4u
#define CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET 0x04F6u
#define CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET 0x04F8u
#define CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET 0x04FAu
#define CAPTIVE_DOS_POINTER_X_CS_OFFSET 0x001Cu
#define CAPTIVE_DOS_POINTER_Y_CS_OFFSET 0x001Eu
#define CAPTIVE_DOS_NAV_SCALE_OFFSET 0x92DAu
#define CAPTIVE_DOS_NAV_X_OFFSET 0x92DCu
#define CAPTIVE_DOS_NAV_Y_OFFSET 0x92DEu
#define CAPTIVE_DOS_NAV_TRACKING_OFFSET 0x92E0u
#define CAPTIVE_DOS_FLIGHT_WORD_98CE_OFFSET 0x98CEu
#define CAPTIVE_DOS_FLIGHT_WORD_98D0_OFFSET 0x98D0u
#define CAPTIVE_DOS_FLIGHT_WORD_98D6_OFFSET 0x98D6u
#define CAPTIVE_DOS_FLIGHT_WORD_98DE_OFFSET 0x98DEu
#define CAPTIVE_DOS_FLIGHT_WORD_98E0_OFFSET 0x98E0u
#define CAPTIVE_DOS_FLIGHT_ROUTE_COUNT 150u
#define CAPTIVE_DOS_NAV_SYMBOL_TABLE_OFFSET 0xCAD8u
#define CAPTIVE_DOS_NAV_VECTOR_POINTERS_OFFSET 0xCD50u
#define CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET 0xC446u
#define CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET 0xC474u
#define CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET 0xC488u
#define CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT 9u
#define CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET 0xC440u
#define CAPTIVE_DOS_NAV_CHUNKY_POINT_CALLBACK 0xD34Cu
#define CAPTIVE_DOS_NAV_NOOP_POINT_CALLBACK 0xD532u
#define CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK 0xD338u
#define CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK 0xD3C7u
#define CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET 0xC556u
#define CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_OFFSET 0xC5C6u
#define CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT 6u
#define CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK 0xD46Eu
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_CALLBACK 0xD4BFu
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_CALLBACK 0xD4A4u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK 0xD489u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK 0xD456u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_OFFSET 0xC616u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_OFFSET 0xC5E8u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_OFFSET 0xC5D2u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET 0xC576u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT 46u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_COUNT 23u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT 11u
#define CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT 20u
/* Scale 4 uses twenty consecutive (dx, dy) words pairs through D3DF. */
#define CAPTIVE_DOS_NAV_SCALE4_PATTERN_WORD_COUNT (2u * CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT)
#define CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT 4u
#define CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT \
    CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT
#define CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET 0x93F8u
#define CAPTIVE_DOS_NAV_POINT_SET_A_COUNT 50u
#define CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET 0x9650u
#define CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET 0x94C0u
#define CAPTIVE_DOS_NAV_POINT_SET_B_COUNT 100u
#define CAPTIVE_DOS_NAV_POINT_SET_B_METADATA_OFFSET 0x9718u
#define CAPTIVE_DOS_NAV_MARKER_MASK_OFFSET 0x92F2u
#define CAPTIVE_DOS_NAV_MARKER_ENABLED_OFFSET 0x5E8Cu
#define CAPTIVE_DOS_NAV_MARKER_TYPES_OFFSET 0x1456u
#define CAPTIVE_DOS_DISPATCH_RECORD_OFFSET 0x5B82u
#define CAPTIVE_DOS_DISPATCH_RECORD_END 0x5CB2u
#define CAPTIVE_DOS_DISPATCH_RECORD_SIZE 8u
#define CAPTIVE_DOS_DISPATCH_RECORD_COUNT \
    ((CAPTIVE_DOS_DISPATCH_RECORD_END - CAPTIVE_DOS_DISPATCH_RECORD_OFFSET) / \
     CAPTIVE_DOS_DISPATCH_RECORD_SIZE)

typedef struct {
    uint16_t ds_segment;
    uint8_t cells[CAPTIVE_DOS_MAP_SIZE];
    uint8_t auxiliary[CAPTIVE_DOS_MAP_SIZE];
    uint8_t player_x;
    uint8_t player_y;
    uint8_t facing;
} CaptiveDosMapState;

/* Read the two CAPPO step-record lists from the same DGROUP as the map.
 * Records are returned in the order searched by CS:2331 and CS:232C. */
bool captive_dos_step_records_decode(const uint8_t *memory, size_t memory_size,
                                     uint16_t ds_segment, CaptiveStepRecords *out);
bool captive_dos_iris_record_read(const uint8_t *memory, size_t memory_size,
    uint16_t ds_segment, unsigned ordinal, uint16_t *position, uint16_t *record);

/* CAPPO's DOS EXEC block for GM.EXE, reconstructed from its live DGROUP only
 * when a complete initialized dungeon map and player-on-entry checkpoint are
 * present. Navigation-state buffers do not qualify as a dungeon handoff. */
typedef struct {
    uint16_t ax;
    uint16_t bx;
    uint16_t cx;
    uint16_t dx;
} CaptiveDosGmParams;

typedef struct {
    uint16_t x;
    uint16_t y;
} CaptiveDosPointerState;

/* CAPPO's native holomap viewport state. These are world/map transform
 * values, distinct from the hardware pointer coordinates above. */
typedef struct {
    uint16_t scale;
    uint16_t x;
    uint16_t y;
    uint16_t tracking;
    uint16_t marker_mask;
    bool marker_enabled;
} CaptiveDosNavigationState;

/* CAPPO's selected route index (98DE) and navigation phase (98E0) are
 * established; the neighbouring words remain raw observations. */
typedef struct {
    uint16_t word_98ce;
    uint16_t word_98d0;
    uint16_t word_98d6;
    uint16_t word_98de;
    uint16_t word_98e0;
} CaptiveDosFlightWords;

#define CAPTIVE_DOS_NAV_GLYPH_POINT_MAX 256u
#define CAPTIVE_DOS_NAV_WORK_WIDTH 160u
#define CAPTIVE_DOS_NAV_WORK_HEIGHT 112u
#define CAPTIVE_DOS_NAV_VISIBLE_WIDTH 144u
#define CAPTIVE_DOS_NAV_PLANE_BUFFER_SIZE 0x2300u

typedef struct {
    int16_t x;
    int16_t y;
    bool starts_group;
} CaptiveDosNavigationPoint;

typedef enum {
    CAPTIVE_DOS_NAV_POINTS_A = 0,
    CAPTIVE_DOS_NAV_POINTS_B,
} CaptiveDosNavigationPointSet;

typedef struct {
    int16_t world_x;
    int16_t world_y;
    uint8_t marker_x;
    uint8_t marker_y;
    uint8_t marker_flags;
    uint8_t marker_type;
} CaptiveDosNavigationMapPoint;

typedef struct {
    /* Relocated same-segment offsets selected by CAPPO for scales 0 through 8.
     * Keep these as raw offsets; their meaning depends on list and draw phase. */
    uint16_t code_offsets[CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT];
} CaptiveDosNavigationCallbacks;

typedef struct {
    uint16_t x;
    uint16_t y;
    bool visible;
} CaptiveDosNavigationScreenPoint;

typedef struct {
    uint16_t dx;
    uint16_t dy;
} CaptiveDosNavigationRelativePoint;

/* CAPPO's copied neighbourhood at DS:12F1 contains five map bytes per row,
 * with three bytes of workspace padding between rows.  The raw window keeps
 * the original orientation transform and does not classify the bytes. */
typedef struct {
    uint8_t raw[5][5];
    bool outside[5][5];
    uint8_t facing;
} CaptiveDosViewWindow;

/* One raw eight-byte record consumed by CAPPO at 0x1A4F/0x1A93.  The field
 * names remain byte/word offsets because the disassembly does not establish
 * higher-level meanings for every field. */
typedef struct {
    uint16_t word_at_0;
    uint16_t word_at_2;
    uint8_t byte_at_4;
    uint8_t byte_at_5;
    uint8_t byte_at_6;
    uint8_t window_index;
} CaptiveDosDispatchRecord;

#define CAPTIVE_DOS_DESCRIPTOR_OPERAND_MAX 5u

/* Descriptor operands emitted by one recovered CAPPO cell handler.  These
 * are analysis results, not renderer commands: CAPPO calls 0x1C90 first, but
 * the handler may continue with its own descriptor logic afterward. */
typedef struct {
    uint16_t handler_address;
    uint16_t descriptor_id[CAPTIVE_DOS_DESCRIPTOR_OPERAND_MAX];
    uint8_t descriptor_count;
    bool calls_1c90_first;
} CaptiveDosDescriptorOperands;

typedef enum {
    CAPTIVE_DOS_1C90_UNKNOWN = 0,
    CAPTIVE_DOS_1C90_FAIL,
    CAPTIVE_DOS_1C90_PASS,
} CaptiveDos1c90Result;

/* First-stage CAPPO raw-cell dispatch.  These names intentionally describe
 * code addresses, not guessed gameplay meanings. */
typedef enum {
    CAPTIVE_DOS_CELL_ROUTE_NONE = 0,
    CAPTIVE_DOS_CELL_ROUTE_1C90,
    CAPTIVE_DOS_CELL_ROUTE_1D17,
    CAPTIVE_DOS_CELL_ROUTE_1B06,
    CAPTIVE_DOS_CELL_ROUTE_1DF2,
    CAPTIVE_DOS_CELL_ROUTE_1E35,
    CAPTIVE_DOS_CELL_ROUTE_1DFC,
    CAPTIVE_DOS_CELL_ROUTE_1E13,
    CAPTIVE_DOS_CELL_ROUTE_1DC9,
    CAPTIVE_DOS_CELL_ROUTE_1D72,
    CAPTIVE_DOS_CELL_ROUTE_212F,
    CAPTIVE_DOS_CELL_ROUTE_2701,
    CAPTIVE_DOS_CELL_ROUTE_2171,
    CAPTIVE_DOS_CELL_ROUTE_21A0,
    CAPTIVE_DOS_CELL_ROUTE_26F8,
    CAPTIVE_DOS_CELL_ROUTE_2103,
    CAPTIVE_DOS_CELL_ROUTE_206A,
    CAPTIVE_DOS_CELL_ROUTE_20C7,
    CAPTIVE_DOS_CELL_ROUTE_201C,
    CAPTIVE_DOS_CELL_ROUTE_218C,
    CAPTIVE_DOS_CELL_ROUTE_445A,
    CAPTIVE_DOS_CELL_ROUTE_2065,
    CAPTIVE_DOS_CELL_ROUTE_21A9,
    CAPTIVE_DOS_CELL_ROUTE_272E,
} CaptiveDosCellRoute;

/* Decode only the proven CAPPO fields from one complete 1 MiB dump. */
bool captive_dos_map_decode(const uint8_t *memory, size_t memory_size,
                            uint16_t ds_segment, CaptiveDosMapState *out);

/* Read GM.EXE's four authenticated input words from CAPPO's fixed physical
 * 0000:04F4..04FA record. Campaign mission is not part of this structure. */
bool captive_dos_gm_params_decode(const uint8_t *memory, size_t memory_size,
                                 CaptiveDosGmParams *out);

/* Decode a candidate entry handoff from CAPPO's documented DGROUP, using the
 * fixed low-memory GM arguments and a nonzero north-boundary player cell. Native
 * import must regenerate and compare the complete output map to authenticate it. */
bool captive_dos_dungeon_handoff_decode(const uint8_t *memory,
                                        size_t memory_size,
                                        CaptiveDosMapState *map,
                                        CaptiveDosGmParams *params);

/* The executable's DGROUP segment is relocated when DOS loads CAPPO.
 * The caller supplies the observed segment for the candidate handoff. */
bool captive_dos_dungeon_handoff_decode_at(const uint8_t *memory,
    size_t memory_size, uint16_t ds_segment, CaptiveDosMapState *map,
    CaptiveDosGmParams *params);

/* Decode a live CAPPO dungeon snapshot from its observed active data segment.
 * This accepts an already-generated runtime map without claiming its GM.EXE
 * input words are recoverable. Navigation buffers and uninitialized maps are
 * rejected by a conservative map signature check. */
bool captive_dos_dungeon_snapshot_decode(const uint8_t *memory,
                                         size_t memory_size,
                                         uint16_t ds_segment,
                                         CaptiveDosMapState *map);

/* Decode CAPPO's clamped mouse/pointer position from the original code
 * segment. Its input routine writes CS:001C/001E and clamps to 304x198. */
bool captive_dos_pointer_decode(const uint8_t *memory, size_t memory_size,
                                uint16_t cs_segment,
                                CaptiveDosPointerState *out);

/* Decode the live holomap transform at DS:92DA/92DC/92DE and the associated
 * CAPPO tracking value at DS:92E0. The latter is also consumed by the map
 * symbol/vector compositor, so it must be captured with the transform. */
bool captive_dos_navigation_decode(const uint8_t *memory, size_t memory_size,
                                   uint16_t ds_segment,
                                   CaptiveDosNavigationState *out);

/* Read five observed route/transit words without assigning phase semantics. */
bool captive_dos_flight_words_decode(const uint8_t *memory,
                                     size_t memory_size,
                                     uint16_t ds_segment,
                                     CaptiveDosFlightWords *out);
/* A selected original route in phase 6 is CAPPO's arrived/orbit state. */
bool captive_dos_flight_route_arrived(const CaptiveDosFlightWords *flight);

/* Decode CAPPO's original vector points for one uppercase letter, digit or
 * colon from the live holomap data segment. Points are relative to the symbol
 * origin; starts_group marks each independent selector/vector list. */
bool captive_dos_navigation_glyph_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    char glyph, CaptiveDosNavigationPoint *points, size_t point_capacity,
    size_t *point_count);

/* Apply CAPPO's single-pixel glyph plotting to its 160x112 byte work buffer.
 * Coordinates outside its 144x112 visible bounds are clipped. */
bool captive_dos_navigation_glyph_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    char glyph, uint16_t origin_x, uint16_t origin_y, uint8_t color,
    uint8_t *work_buffer, size_t work_buffer_size);

/* Reproduce CAPPO 0xD74C's color-indexed point plot. The draw-mode byte and
 * color-to-plane table come from CS; the planar bit mask comes from DS:144E. */
bool captive_dos_navigation_pixel_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, uint16_t x, uint16_t y, uint8_t color,
    uint8_t *work_buffer, size_t work_buffer_size);

/* Reproduce CAPPO 0xD38A's gated white marker-pixel operation. */
bool captive_dos_navigation_marker_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, uint16_t x, uint16_t y,
    uint8_t *work_buffer, size_t work_buffer_size);

/* Decode either fixed raw coordinate list used by CAPPO's holomap renderer.
 * These names intentionally do not assign star/planet semantics. */
bool captive_dos_navigation_point_set_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    CaptiveDosNavigationPointSet set, CaptiveDosNavigationMapPoint *points,
    size_t point_capacity, size_t *point_count);

/* Decode the original scale-to-handler table for one point list. The returned
 * words are relocated code offsets; no callback semantics are inferred. */
bool captive_dos_navigation_callbacks_decode(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    CaptiveDosNavigationPointSet set, CaptiveDosNavigationCallbacks *out);

/* Compose one raw point list with a recovered plot callback or verified no-op.
 * Unknown callback variants fail closed. */
bool captive_dos_navigation_point_set_plot(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, const CaptiveDosNavigationState *state,
    CaptiveDosNavigationPointSet set,
    uint8_t *work_buffer, size_t work_buffer_size);

/* As above, while marking pixels actually written by the callback. Coverage
 * distinguishes a plotted palette index zero from an untouched work pixel. */
bool captive_dos_navigation_point_set_plot_covered(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    uint16_t cs_segment, const CaptiveDosNavigationState *state,
    CaptiveDosNavigationPointSet set,
    uint8_t *work_buffer, size_t work_buffer_size,
    uint8_t *coverage_buffer, size_t coverage_buffer_size);

/* Apply CAPPO's signed arithmetic scale shift and map offsets to raw points. */
bool captive_dos_navigation_points_project(
    const CaptiveDosNavigationMapPoint *points, size_t point_count,
    const CaptiveDosNavigationState *state,
    CaptiveDosNavigationScreenPoint *projected, size_t projected_capacity);

/* Apply CAPPO's metadata, runtime-mask and 5E8C gate for marker overlays. */
bool captive_dos_navigation_marker_active(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosNavigationState *state, uint8_t marker_type,
    bool *active);

/* Return the original unmasked CAPPO cell byte. */
bool captive_dos_map_cell(const CaptiveDosMapState *state, int x, int y,
                          uint8_t *out_raw);

/* Build CAPPO's exact 5x5 raw neighbourhood from DS:7CB3 and DS:5E80/82.
 * CAPPO.EXE: 0x1818, orientation branches 0x1837/0x18BC/0x1925/0x199F. */
bool captive_dos_view_window_build(const CaptiveDosMapState *state,
                                   CaptiveDosViewWindow *out);

/* Read the original draw-order records iterated by CAPPO 0x2D09. */
bool captive_dos_dispatch_record_read(const uint8_t *memory, size_t memory_size,
                                      uint16_t ds_segment, size_t ordinal,
                                      CaptiveDosDispatchRecord *out);

/* Convert the record's DS:12F1 byte index to a 5x5 position. */
bool captive_dos_dispatch_window_xy(uint8_t window_index, int *x, int *y);

/* Recover descriptor IDs from the handler formulas in the unpacked CAPPO
 * image.  The normal 0x1D17 path reads DS:5CC2 from the caller-owned dump;
 * the other recovered paths use the raw record/table bytes and fixed
 * immediates from the disassembly. No synthetic descriptor IDs are invented. */
bool captive_dos_dispatch_descriptor_operands(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosDispatchRecord *record, uint8_t raw,
    CaptiveDosDescriptorOperands *out);

/* Evaluate CAPPO 0x1C90's own special-case helper against the copied 5x5
 * window. UNKNOWN is returned whenever the original neighbour offset lands
 * in the three-byte row padding or outside the supplied window; callers must
 * not turn it into a wall, floor, or visible sprite. */
CaptiveDos1c90Result captive_dos_1c90_evaluate(
    const CaptiveDosViewWindow *window,
    const CaptiveDosDispatchRecord *record, uint8_t raw);

/* Resolve the descriptor operand drawn by 1C90 itself. The parity words
 * are read from the caller's DS, and the output is valid only on PASS. */
CaptiveDos1c90Result captive_dos_1c90_operand(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment,
    const CaptiveDosViewWindow *window,
    const CaptiveDosDispatchRecord *record, uint8_t raw, uint16_t *descriptor);

/* Apply CAPPO's proven `raw & 0x7f` dispatch gate from 0x1A93. */
CaptiveDosCellRoute captive_dos_cell_route(uint8_t raw);

/* Apply the non-overlay branch at 0x1AC0.  The overlay branch is exposed by
 * captive_dos_cell_route(); CAPPO selects it when DL bit 3 is set at 0x1ABB.
 * Keeping both branches explicit prevents a raw cell code from being given a
 * false universal visual meaning. */
CaptiveDosCellRoute captive_dos_cell_route_normal(uint8_t raw);

/* Return the original CAPPO handler address for a dispatch route.  Zero is
 * reserved for the proven no-route case; addresses are labels from the
 * unpacked CAPPO.EXE, not semantic guesses. */
uint16_t captive_dos_cell_route_address(uint8_t raw);

uint16_t captive_dos_cell_route_normal_address(uint8_t raw);

#endif
