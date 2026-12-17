#ifndef CAPTIVE_DUNGEON_SCHEDULE_H
#define CAPTIVE_DUNGEON_SCHEDULE_H

#include "captive_gm_generator.h"
#include "captive_spawn_dispatch.h"

#define CAPTIVE_DUNGEON_RECORD_CAPACITY 0xFFCu
#define CAPTIVE_DUNGEON_RECORD_START 0x3FE4u

/* Runtime copy of GM's mutable group records. Offsets in the scan are relative
 * to records. Persist fields explicitly; the C struct is not a file format. */
typedef struct {
    uint8_t records[CAPTIVE_DUNGEON_RECORD_CAPACITY];
    size_t size, cursor;
    CaptiveSpawnClock clock;
    bool valid, scanning;
} CaptiveDungeonSchedule;

bool captive_dungeon_schedule_init(CaptiveDungeonSchedule *schedule,
    const CaptiveGmWork *work, CaptiveSpawnClock clock);
/* Resolve an absolute work-segment offset only at a record boundary. */
bool captive_dungeon_schedule_group_at(const CaptiveDungeonSchedule *schedule,
    uint16_t offset, CaptiveGmSpawnGroup *group, uint8_t *species);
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
