#ifndef CAPTIVE_DUNGEON_RUNTIME_H
#define CAPTIVE_DUNGEON_RUNTIME_H

#include "captive_dungeon_schedule.h"
#include "captive_cappo_spawn_data.h"
#include "captive_gm_spawn_placement.h"
#include "captive_navigation.h"
#include "captive_landing_event.h"

#define CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES (578u + 16u + CAPTIVE_DUNGEON_RECORD_CAPACITY + \
    2u * (CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u))

/* Mutable CAPPO group state. Clock and slot initialization must come from
 * the caller's handoff. The placement ring is retained across scans. */
typedef struct {
    CaptiveDungeonSchedule schedule;
    /* CAPPO DS:7B8F. After consumption the source is FFFF; retain the
     * destination internally as evidence for save-map validation. */
    uint8_t door_links[128];
    uint8_t links[96]; /* CAPPO DS:7C2F, sixteen six-byte records. */
    CaptiveCappoPlacementSlots slots;
    CaptivePassageRecord passages[4];
    uint16_t selector_random;
    uint16_t effect_random; /* CAPPO 5E91, used by placement group effects. */
    CaptiveGroupFeedback group_feedback;
    uint16_t combat_random; /* Native combat compatibility stream, saved with the dungeon. */
    uint16_t special_counter;
    uint16_t return_context; /* CAPPO 8D75 */
    uint16_t return_result;  /* CAPPO 92F6 */
    uint16_t route_aux;      /* CAPPO 92E2 */
    uint8_t navigation_dirty;
    bool placement_gate; /* CAPPO DS:92C4, nonzero skips the placement pass. */
    bool special_selector_mode; /* CAPPO DS:9306 */
    bool forced_component_disable; /* CAPPO DS:92AE, cleared after a damage roll. */
    uint8_t dispatch_state;
    CaptiveNavigationReturnClock return_clock;
    uint16_t return_position;
    uint16_t tick_fraction; /* Host time accumulated toward the next 60 Hz tick. */
    bool event_pending;
    bool party_marker_underlay;
    bool camera_preview;
    bool map_carved; /* Return-map changes survive the animation clock. */
    uint8_t camera_preview_direction;
    uint8_t landing_record_used; /* Two consumed CAPPO 601Dh records. */
    uint8_t selected_panel; /* CAPPO 8D03, one-based, zero before selection. */
    uint8_t passage_command; /* CAPPO 92CF, currently the 1Eh passage selection. */
} CaptiveDungeonRuntime;

typedef enum {
    CAPTIVE_RUNTIME_INVALID = -1,
    CAPTIVE_RUNTIME_DONE,
    CAPTIVE_RUNTIME_GROUP,
    CAPTIVE_RUNTIME_EVENT
} CaptiveDungeonRuntimeResult;

typedef struct {
    CaptiveGmSpawnGroup group;
    uint16_t previous_position;
    CaptiveSpawnDispatchResult dispatch;
    CaptiveCappoPlacementWrites writes;
    CaptiveSpawnPositionResult position;
    CaptiveSpawnUpdate motion;
    CaptiveSpawnSpecial special;
    size_t deferred_placement_offset;
    CaptivePlacementDeferredReason deferred_placement_reason;
    CaptivePlacementFailureSnapshot placement_snapshot;
    bool has_motion, has_special, placement_deferred;
} CaptiveDungeonRuntimeStep;

bool captive_dungeon_runtime_init(CaptiveDungeonRuntime *runtime,
    const CaptiveGmWork *generated, CaptiveSpawnClock clock,
    const CaptiveCappoPlacementSlots *slots, uint16_t selector_random,
    uint8_t dispatch_state);
/* Initialize from the authenticated load image's boot values. Live values
 * should be supplied to init when a prior CAPPO session is available. */
bool captive_dungeon_runtime_cold_start(CaptiveDungeonRuntime *runtime,
    const CaptiveGmWork *generated, const uint8_t *module, size_t module_size);
/* CAPPO C9D9 calls 4B83 on each level handoff. Retain the shared clocks and
 * ring cursor while replacing the group records and clearing the slots. */
bool captive_dungeon_runtime_enter_level(CaptiveDungeonRuntime *runtime,
    const CaptiveGmWork *generated);
/* Apply the modeled active-dungeon fields of CAPPO's 5500 continuation. */
void captive_dungeon_runtime_reset_continuation(CaptiveDungeonRuntime *runtime);
bool captive_dungeon_runtime_begin(CaptiveDungeonRuntime *runtime);
/* Call only after the external effect has been applied. */
bool captive_dungeon_runtime_acknowledge(CaptiveDungeonRuntime *runtime);

/* Process one due group, then return to the caller. EVENT indicates a
 * continuation requiring an external effect handler. The caller must handle
 * it before advancing the scan. map is the live first map; work's second
 * map must contain the current auxiliary bytes. On INVALID the caller must
 * discard the incomplete scan and restore its last known state. */
CaptiveDungeonRuntimeResult captive_dungeon_runtime_next(
    CaptiveDungeonRuntime *runtime, const uint8_t *module, size_t module_size,
    CaptiveGmWork *work, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, uint8_t source_high,
    const CaptiveStepRecords *records, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveDungeonRuntimeStep *step, uint16_t dungeon_mode);
/* Snapshot only between external effects. The live map is saved separately.
 * Decode validates group layout against the regenerated level. */
size_t captive_dungeon_runtime_encode(const CaptiveDungeonRuntime *runtime,
    uint8_t *output, size_t capacity);
bool captive_dungeon_runtime_decode(CaptiveDungeonRuntime *runtime,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated);
#endif
