#ifndef CAPTIVE_CAPPO_SPAWN_DATA_H
#define CAPTIVE_CAPPO_SPAWN_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "captive_step_records.h"
#include "captive_landing_event.h"

#define CAPTIVE_CAPPO_SPAWN_CANDIDATES 64u
#define CAPTIVE_CAPPO_SPAWN_ROWS 3u

/* Ordinary 8D92 hit calculation. Special-mode and 8E21 death continuations
 * remain the caller's responsibility. The accumulator is the 8DB3:8DB5 word pair. */
typedef enum {
    CAPTIVE_GROUP_INVALID = -1, CAPTIVE_GROUP_MISS, CAPTIVE_GROUP_HIT, CAPTIVE_GROUP_DEATH
} CaptiveGroupHitResult;
typedef struct {
    uint8_t state;
    uint16_t health, random;
    uint32_t accumulated;
} CaptiveGroupHitState;
CaptiveGroupHitResult captive_cappo_group_hit(CaptiveGroupHitState *state,
    uint8_t resistance, uint16_t strength);
/* 92AD forces damage, while 9315=1 with 9313=0 bypasses the hit threshold. */
CaptiveGroupHitResult captive_cappo_group_hit_mode(CaptiveGroupHitState *state,
    uint8_t resistance, uint16_t strength, bool forced_damage, bool forced_hit);

/* CS:8E21 through 8E88. The subsequent placement and map effects are separate. */
typedef struct {
    uint32_t xp;
    uint16_t inactive;
    uint8_t wisdom;
} CaptiveDeathPartySlot;
typedef struct {
    CaptiveDeathPartySlot party[4];
    uint32_t kills;
    uint16_t return_result;
} CaptiveDeathRewards;
bool captive_cappo_death_rewards(CaptiveDeathRewards *rewards, uint8_t state,
    uint8_t group_flags, uint8_t value, uint16_t depth);

typedef struct { uint16_t dx; uint8_t al; } CaptiveDeathRedraw;
typedef struct {
    CaptiveDeathRedraw redraw[2];
    unsigned redraw_count;
    bool remove_group, clear_group_flag;
} CaptiveDeathContinuation;
/* CS:8E9E..8F27 and the 8F7F flag condition. redraw_table is the live
 * 64-byte DS:6A0B table, populated during play. */
bool captive_cappo_death_continuation(const uint8_t redraw_table[64],
    uint16_t group_length, uint8_t group_flags, uint8_t value, uint16_t depth,
    uint16_t effect_random, uint16_t selector_random, CaptiveDeathContinuation *out);

typedef struct {
    size_t removed_at, removed_bytes;
    bool removed_header;
} CaptiveGroupRemoval;
/* Compact a complete 6A4F-style chain, including its 8882/8881 terminator.
 * The caller must relocate bindings and any scan cursor using the returned
 * byte range. No bytes are changed on invalid input. */
bool captive_cappo_group_remove(uint8_t *groups, size_t *size, size_t header,
    unsigned instance, CaptiveGroupRemoval *removal);

/* CAPPO's eight-entry damage display queue. */
/* CAPPO stores the matching-instance ordinal and damage. Position is retained
 * additionally for the native viewport projection. */
typedef struct { uint16_t position, damage, ordinal; } CaptiveGroupFeedbackEntry;
typedef struct {
    uint16_t head, count;
    CaptiveGroupFeedbackEntry entries[8];
} CaptiveGroupFeedback;
bool captive_cappo_group_feedback_pop(CaptiveGroupFeedback *queue,
                                     CaptiveGroupFeedbackEntry *entry);

/* Resolve the slot permutation from CS:5626 and the matching party records
 * from CS:93D9. slot_order is the four-byte DS:8DBD permutation. The mask
 * indexes the four runtime records in their iteration order. Inactive bits
 * correspond to records whose state word is 2. No state is changed on failure. */
bool captive_cappo_party_selection(const uint8_t *module, size_t size,
    uint16_t direction, const uint8_t slot_order[4], uint8_t selector,
    uint8_t inactive_mask, uint8_t slots[4], uint8_t *match_mask);

/* CAPPO CS:9A26 resolves a GM candidate through a pointer table. The
 * pointed-to rows are five bytes each. Preserve their fields until the
 * selection and placement context has been resolved. */
typedef struct {
    uint8_t count;
    bool special_path; /* CAPPO branches away when the count has its sign bit set. */
    uint8_t rows[CAPTIVE_CAPPO_SPAWN_ROWS][5];
} CaptiveCappoSpawnTemplate;

/* module must be the authenticated, unpacked CAPPO load module. An empty
 * template succeeds with count zero. Invalid pointers and unsupported row
 * counts fail without modifying out. */
bool captive_cappo_spawn_template_decode(const uint8_t *module, size_t size,
                                         uint8_t candidate,
                                         CaptiveCappoSpawnTemplate *out);

/* Apply CS:99E5..9A0F's direction-dependent six-entry comparison to the
 * second GM instance byte. On a match, return the placement byte selected
 * by the original three-way direction adjustment. */
bool captive_cappo_spawn_direction_placement(const uint8_t *module, size_t size,
                                             uint8_t direction, uint8_t selector,
                                             uint8_t *placement);

typedef struct {
    uint8_t source;
    uint8_t ordinal;
    uint8_t packed_placement;
    uint16_t value;
} CaptiveCappoSpawnPlacement;

/* CS:8F9B prepares a placement writer call using the state descriptor at
 * DS:A227. scratch_source is the retained byte at DS:A163. */
bool captive_cappo_death_placement(const uint8_t *module, size_t size,
    uint8_t state, uint8_t selector, uint8_t scratch_source,
    CaptiveCappoSpawnPlacement *placement, uint8_t *source_high);

/* CS:8F4A..8F71 clears occupancy and may mark a 20h floor for redraw. */
bool captive_cappo_death_removed_cell(const uint8_t *module, size_t size,
    uint8_t state, uint16_t depth, uint8_t *cell);

/* Apply the map-byte part of 71A6 for the 7237/74A5 clear-bit families.
 * Returns false for other families, which require their own dispatch. */
bool captive_cappo_redraw_clear_cell(uint8_t *cell);

/* Resolve the placement-writer calls made by CS:9A26..9ACD for one GM
 * instance. The caller supplies the live CAPPO random word and direction.
 * This does not execute the separate object-event or special-path handlers.
 * On failure, neither the random word nor the output is changed. */
bool captive_cappo_spawn_resolve(const uint8_t *module, size_t size,
                                 uint8_t candidate, uint8_t selector,
                                 uint8_t chance, uint8_t direction,
                                 uint16_t *random_word,
                                 CaptiveCappoSpawnPlacement out[CAPTIVE_CAPPO_SPAWN_ROWS * 3u],
                                 size_t *count, bool *special_path);

typedef struct {
    CaptiveCappoSpawnPlacement placements[CAPTIVE_CAPPO_SPAWN_ROWS * 3u];
    size_t count;
    uint8_t selector_flags; /* bits added to the instance's second byte */
    bool special_path;
} CaptiveCappoSpawnInstanceResult;

/* CAPPO 972D updates the selector flags in each eight-byte instance using
 * a separate random word. A group without bit 2 leaves both unchanged. */
bool captive_cappo_spawn_prepare_selectors(uint8_t group_flags,
    uint8_t *instances, size_t count, uint16_t *selector_random);

/* Resolve CS:99C5's ordered eight-byte instances. group_flags is byte 5
 * of the GM group header. Instance bytes remain unchanged. Output may be
 * partially written on failure, but the random word is committed only on
 * success. The separate object-event handler is not executed. */
bool captive_cappo_spawn_resolve_group(
    const uint8_t *module, size_t size, uint8_t group_flags,
    const uint8_t *instances, size_t instance_count, uint8_t direction,
    uint16_t *random_word, CaptiveCappoSpawnInstanceResult *out,
    size_t capacity);
/* Native combat can retire individual instances without changing record
 * offsets. Retired entries produce no placements or random draws. */
bool captive_cappo_spawn_resolve_group_live(
    const uint8_t *module, size_t size, uint8_t group_flags,
    const uint8_t *instances, const uint8_t *retired, size_t instance_count,
    uint8_t direction, uint16_t *random_word,
    CaptiveCappoSpawnInstanceResult *out, size_t capacity);

/* CAPPO CS:4FD1's 32 eight-byte placement slots. A slot is free when
 * bit 7 of its second byte is set. The cursor is a byte offset into slots.
 * Initialize the slot bytes and cursor from the caller's runtime state. */
typedef struct {
    uint8_t slots[256];
    uint16_t cursor;
} CaptiveCappoPlacementSlots;

typedef enum {
    CAPTIVE_PLACEMENT_SKIPPED,
    CAPTIVE_PLACEMENT_EXPIRED,
    CAPTIVE_PLACEMENT_DEFERRED,
    CAPTIVE_PLACEMENT_UPDATED
} CaptivePlacementExpiry;

/* Handle the effect-free expiration and countdown branches of the CAPPO slot pass.
 * Deferred records are unchanged and require the remaining runtime effects. */
CaptivePlacementExpiry captive_cappo_placement_expire(uint8_t record[8]);

/* Resolve additional effect-free countdowns using the unpacked CAPPO table
 * and the current 64 by 32 map. Unresolved effects leave the record unchanged. */
CaptivePlacementExpiry captive_cappo_placement_expire_on_map(uint8_t record[8],
    const uint8_t *module, size_t module_size, uint8_t *map, size_t map_size,
    uint16_t dungeon_mode, CaptiveStepRecords *records);

typedef enum {
    CAPTIVE_PLACEMENT_REASON_NONE,
    CAPTIVE_PLACEMENT_REASON_RECORD,
    CAPTIVE_PLACEMENT_REASON_TABLE,
    CAPTIVE_PLACEMENT_REASON_BOUNDARY,
    CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER,
    CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER,
    CAPTIVE_PLACEMENT_REASON_MAP_EFFECT,
    CAPTIVE_PLACEMENT_REASON_STEP_RECORD,
    CAPTIVE_PLACEMENT_REASON_EXPIRATION_EFFECT,
    CAPTIVE_PLACEMENT_REASON_PENDING_REDRAW,
    CAPTIVE_PLACEMENT_REASON_POSITION_EFFECT
} CaptivePlacementDeferredReason;

const char *captive_cappo_placement_reason_name(CaptivePlacementDeferredReason reason);

typedef struct {
    uint8_t record[8];
    uint8_t map_cell;
    uint8_t target_cell; /* 0xff when the proposed step is outside the map */
    bool valid;
} CaptivePlacementFailureSnapshot;

/* Apply the CS:5042 slot pass only when every required effect is known.
 * A nonzero gate (DS:92C4) skips the pass. On a deferred record the
 * entire ring is unchanged and its byte offset is returned if requested. */
bool captive_cappo_placement_expire_pass(CaptiveCappoPlacementSlots *slots,
                                         uint8_t gate, size_t *deferred_offset);
bool captive_cappo_placement_expire_pass_on_map(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records);
bool captive_cappo_placement_expire_pass_detailed(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason);
/* Capture the failing slot from the staged pass before it is rolled back. */
/* Resolve effect-free party-marker cases using the packed party position.
 * UINT16_MAX leaves party-dependent continuations unresolved. */
bool captive_cappo_placement_expire_pass_at_party(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    uint16_t party, unsigned party_facing);
/* Party order and inactive bits correspond to the four native droid slots. */
typedef struct {
    uint16_t position;
    unsigned facing;
    uint8_t order[4], inactive_mask;
} CaptivePlacementParty;
bool captive_cappo_placement_expire_pass_with_party(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    const CaptivePlacementParty *party);
typedef struct {
    CaptivePassageRecord *records; /* Four live 93AE/93BE entries. */
    uint16_t depth;
    uint8_t random_high;
    /* Live 6A4F group chain used by 29F3, including its 8882/8881 end. */
    uint8_t *groups;
    size_t groups_size;
    uint8_t *dispatch_state; /* Live 5D13; required for a group-header effect. */
    uint16_t *selector_random; /* Live 8D8B. */
    uint16_t *effect_random;   /* Live 5E91. */
    CaptiveGroupFeedback *feedback; /* Live 8DAD/8DAF and 8D8D. */
    /* Optional live schedule and reward state for placement-triggered deaths.
     * The pass stages both and commits them only when all effects succeed. */
    struct CaptiveDungeonSchedule *schedule;
    CaptiveDeathRewards *death_rewards;
    CaptiveCappoPlacementSlots *placement_slots; /* Set by the staged pass. */
    bool (*remove_instance)(struct CaptiveDungeonSchedule *, uint16_t, uint16_t,
                            uint16_t, CaptiveGroupRemoval *);
    uint8_t *redraw_map; /* Staged 64x32 map for death redraw validation. */
    const CaptiveStepRecords *redraw_records; /* Staged 1Bh position bank. */
    const uint8_t *redraw_tables; /* Live 36-byte GM quadrant and offset tables. */
    const CaptivePlacementParty *redraw_party;
    uint8_t opening_depth; /* Bound recursive 71A6 passage continuations. */
    size_t protected_header; /* Enclosing group must keep its record address. */
    unsigned protected_instance; /* Earlier instances must retain their addresses. */
    bool removed_member;
    size_t removed_header;
    uint8_t removed_state;
    bool passage_opened;
    uint16_t opened_position;
    uint32_t last_accumulated; /* Live 8DB3/8DB5 after the most recent lookup. */
    uint8_t last_group_selector; /* 5E68 selector retained by nested 8933 calls. */
    uint16_t last_group_ordinal; /* 8DB1 is shared by nested group lookups. */
    bool special_5354; /* 5354 supplies 1019h and sets the 9306 word. */
    bool forced_damage; /* Live 92AD environmental effect context. */
    bool *special_selector_mode; /* Live 9306 word, staged with the pass. */
    /* Optional live 8933 party-hit handler. The caller stages its state
     * until the complete placement pass succeeds. */
    bool (*party_hit)(void *context, uint8_t selector, uint16_t damage_word,
                      uint8_t source_type, uint8_t source_variant, CaptiveDeathRewards *rewards);
    void *party_hit_context;
} CaptivePlacementPassages;
/* Execute the 98E8/985C passage redraw at an existing map position.
 * The supplied context and map are committed only on success. */
bool captive_cappo_redraw_passage(CaptiveCappoPlacementSlots *slots, uint16_t position,
    const uint8_t *module, size_t size, uint8_t map[2048],
    const CaptivePlacementParty *party, CaptivePlacementPassages *passages);
/* Execute the 5354 group effect. The caller stages all mutable inputs.
 * Returns -1 for an unresolved effect, 0 for no match, and 1 for a match. */
int captive_cappo_special_group(const uint8_t *module, size_t size,
    CaptivePlacementPassages *passages, uint16_t position);
/* True when 8933's party-position branch has no active matching droid. */
bool captive_cappo_special_party_unmatched(const uint8_t *module, size_t size,
    const CaptivePlacementParty *party, uint16_t position);
/* 9887 prepares the damage word used by passage 8933 calls. */
uint16_t captive_cappo_passage_damage_word(uint16_t depth, uint8_t random_high);
/* As above, with the live passage table and 9887 inputs. Passage changes
 * commit with the rest of the pass, or all changes are discarded. */
bool captive_cappo_placement_expire_pass_with_passages(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot,
    const CaptivePlacementParty *party, const CaptivePlacementPassages *passages);
bool captive_cappo_placement_expire_pass_inspect(CaptiveCappoPlacementSlots *slots,
    uint8_t gate, size_t *deferred_offset, const uint8_t *module, size_t module_size,
    uint8_t *map, size_t map_size, uint16_t dungeon_mode, CaptiveStepRecords *records,
    CaptivePlacementDeferredReason *reason, CaptivePlacementFailureSnapshot *snapshot);

/* Finish CS:9666..972C on a packed group. Direction is the live DL
 * direction, and random_word is DS:9308. Mutations are atomic on failure. */
bool captive_cappo_spawn_finish_group(const uint8_t *module, size_t module_size,
    uint8_t *group, size_t group_size, uint8_t direction, uint16_t random_word);
bool captive_cappo_spawn_finish_group_live(const uint8_t *module, size_t module_size,
    uint8_t *group, size_t group_size, uint8_t direction, uint16_t random_word,
    const uint8_t *retired);

/* CAPPO 4B83 clears each slot to 8888/0000/0000/0000. The ring
 * cursor survives a level change and is supplied as a byte offset. */
bool captive_cappo_placement_reset(CaptiveCappoPlacementSlots *slots,
                                    uint16_t cursor);

/* Returns false when all slots are occupied or arguments are invalid.
 * A full scan advances the cursor as in CAPPO. */
bool captive_cappo_placement_write(CaptiveCappoPlacementSlots *slots,
                                   uint16_t position,
                                   uint8_t source_high,
                                   const CaptiveCappoSpawnPlacement *placement);

typedef struct {
    size_t written;
    size_t rejected;
} CaptiveCappoPlacementWrites;

/* Apply a resolved group's writer calls in order. Special paths and object
 * events require separate handling. A full ring rejects each remaining write. */
bool captive_cappo_placement_write_group(
    CaptiveCappoPlacementSlots *slots, uint16_t position, uint8_t source_high,
    const CaptiveCappoSpawnInstanceResult *instances, size_t count,
    CaptiveCappoPlacementWrites *writes);

#endif
