#ifndef CAPTIVE_DUNGEON_SCHEDULE_H
#define CAPTIVE_DUNGEON_SCHEDULE_H

#include "captive_gm_generator.h"
#include "captive_spawn_dispatch.h"
#include "captive_cappo_spawn_data.h"

#define CAPTIVE_DUNGEON_RECORD_CAPACITY 0xFFCu
#define CAPTIVE_DUNGEON_RECORD_START 0x3FE4u

/* Runtime copy of GM's mutable group records. Offsets in the scan are relative
 * to records. Persist fields explicitly; the C struct is not a file format. */
typedef struct CaptiveDungeonSchedule {
    uint8_t records[CAPTIVE_DUNGEON_RECORD_CAPACITY];
    /* Initial selector, bit 7 for positive initial HP and bit 6 for
     * a live zero-health instance, indexed by
     * instance offset / 8. Rebuilt from GM on load. */
    uint8_t initial_selectors[(CAPTIVE_DUNGEON_RECORD_CAPACITY + 7u) / 8u];
    /* Rebuilt from the generated level on load, like initial_selectors. */
    uint16_t initial_health[(CAPTIVE_DUNGEON_RECORD_CAPACITY + 7u) / 8u];
    /* Original eight-byte block indices, retained when death compacts the chain. */
    uint16_t origin_blocks[CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u];
    size_t size, cursor;
    uint32_t death_count;
    CaptiveSpawnClock clock;
    bool valid, scanning, compacted;
} CaptiveDungeonSchedule;

bool captive_dungeon_schedule_init(CaptiveDungeonSchedule *schedule,
    const CaptiveGmWork *work, CaptiveSpawnClock clock);
/* Resolve an absolute work-segment offset only at a record boundary.
 * species is the initial selector's low five bits, used for actor bindings. */
bool captive_dungeon_schedule_group_at(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, CaptiveGmSpawnGroup *group, uint8_t *species);
bool captive_dungeon_schedule_instance_species(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint8_t *species);
/* Decode the current HP and original species of a bound instance. */
bool captive_dungeon_schedule_instance_stats(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint8_t *species, uint16_t *hp);
bool captive_dungeon_schedule_initial_health(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t *health);
/* Zero HP on an initially live instance records its defeat in the snapshot. */
bool captive_dungeon_schedule_retire_instance(CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t position);
/* Remove a physical instance and retain original species/health metadata.
 * Bindings must be relocated using removal before the next actor scan. */
bool captive_dungeon_schedule_remove_instance(CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t position, CaptiveGroupRemoval *removal);
/* Record a live instance's reduced health without changing its binding. */
bool captive_dungeon_schedule_update_health(CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint16_t instance, uint16_t position, uint16_t health);
bool captive_dungeon_schedule_retired_instances(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, uint8_t *retired, size_t capacity);
bool captive_dungeon_schedule_position_occupied(const CaptiveDungeonSchedule *schedule,
    uint16_t position);
/* Recover an old save's binding only when position and initial species are unique. */
bool captive_dungeon_schedule_find_unique_instance(const CaptiveDungeonSchedule *schedule,
    uint8_t x, uint8_t y, uint8_t species, uint16_t *offset, uint16_t *instance);
bool captive_dungeon_schedule_begin(CaptiveDungeonSchedule *schedule);
CaptiveSpawnScheduleResult captive_dungeon_schedule_next(
    CaptiveDungeonSchedule *schedule, CaptiveGmSpawnGroup *group);
/* Transfer mutable records to/from the generator work segment for dispatch.
 * Capture rejects changes to record boundaries. */
bool captive_dungeon_schedule_restore_work(const CaptiveDungeonSchedule *schedule,
    CaptiveGmWork *work);
bool captive_dungeon_schedule_capture_work(CaptiveDungeonSchedule *schedule,
    const CaptiveGmWork *work);
/* Versioned little-endian snapshot. Decode validates record boundaries against
 * the regenerated level before replacing the destination. */
size_t captive_dungeon_schedule_encode(const CaptiveDungeonSchedule *schedule,
    uint8_t *output, size_t capacity);
bool captive_dungeon_schedule_decode(CaptiveDungeonSchedule *schedule,
    const uint8_t *input, size_t size, const CaptiveGmWork *generated);
#endif
