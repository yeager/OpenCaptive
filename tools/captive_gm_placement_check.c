#include "captive_cappo_navigation_data.h"
#include "captive_gm_spawn_placement.h"
#include "captive_dungeon_schedule.h"
#include "captive_dungeon_runtime.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool word_argument(const char *text, uint16_t *value) {
    char *end = NULL;
    errno = 0;
    unsigned long n = strtoul(text, &end, 0);
    if (errno || !*text || !end || *end || n > UINT16_MAX) return false;
    *value = (uint16_t)n;
    return true;
}

static int check_runtime(const uint8_t *module, size_t module_size,
    CaptiveGmWork *work, uint8_t x, uint8_t y, uint16_t random_word,
    uint16_t selector_random, uint16_t mode, unsigned ticks, bool boot) {
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    CaptiveDungeonRuntime runtime;
    CaptiveSpawnClock clock = {.random_word = random_word, .mode_word = mode};
    CaptiveStepRecords records;
    captive_step_records_init(&records);
    if (boot ? !captive_dungeon_runtime_cold_start(&runtime, work, module, module_size)
             : !captive_dungeon_runtime_init(&runtime, work, clock, &slots, selector_random, 0u))
        return 1;
    CaptiveCappoSpawnInstanceResult instances[512];
    size_t groups = 0u, moves = 0u, turns = 0u, writes = 0u;
    for (unsigned tick = 0; tick < ticks; ++tick) {
        if (boot) ++runtime.schedule.clock.mode_word; /* 63D7 frame counter */
        if (!captive_dungeon_runtime_begin(&runtime)) return 1;
        for (;;) {
            CaptiveDungeonRuntimeStep step;
            CaptiveDungeonRuntimeResult result = captive_dungeon_runtime_next(
                &runtime, module, module_size, work, work->b + CAPTIVE_GM_OUTPUT_MAP,
                2048u, x, y, 0u, &records, instances, 512u, &step, 3u);
            if (result == CAPTIVE_RUNTIME_DONE) break;
            if (result == CAPTIVE_RUNTIME_INVALID || result == CAPTIVE_RUNTIME_EVENT) {
                fprintf(stderr, "Runtime stopped at tick %u after %zu groups (%s)\n",
                    tick, groups, result == CAPTIVE_RUNTIME_EVENT ? "effect required" : "unavailable");
                if (result == CAPTIVE_RUNTIME_EVENT)
                    fprintf(stderr, "boundary=%x writes=%zu special=%d motion=%d\n",
                        step.dispatch.boundary, step.writes.written,
                        step.has_special ? (int)step.special.action : -1,
                        step.has_motion ? (int)step.motion.action : -1);
                return 3;
            }
            ++groups;
            writes += step.writes.written;
            if (step.has_motion && step.motion.action == CAPTIVE_SPAWN_MOVED) ++moves;
            if (step.has_motion && step.motion.action == CAPTIVE_SPAWN_TURNED) ++turns;
        }
    }
    printf("runtime ticks=%u groups=%zu moves=%zu turns=%zu writes=%zu random=%u\n",
        ticks, groups, moves, turns, writes, runtime.schedule.clock.random_word);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--expire-pass") == 0) {
        unsigned value;
        if (scanf("%x", &value) != 1 || value > 255u) return 2;
        uint8_t gate = (uint8_t)value;
        CaptiveCappoPlacementSlots slots = {0};
        while (scanf("%x", &value) == 1) {
            if (value > 255u) return 2;
            slots.slots[0] = (uint8_t)value;
            for (size_t i = 1u; i < sizeof(slots.slots); ++i) {
                if (scanf("%x", &value) != 1 || value > 255u) return 2;
                slots.slots[i] = (uint8_t)value;
            }
            size_t offset;
            bool done = captive_cappo_placement_expire_pass(&slots, gate, &offset);
            printf("%u %zu", (unsigned)done, offset);
            for (size_t i = 0u; i < sizeof(slots.slots); ++i) printf(" %02x", slots.slots[i]);
            putchar('\n');
            return 0;
        }
        return 2;
    }
    if (argc == 2 && strcmp(argv[1], "--expire") == 0) {
        unsigned value;
        while (scanf("%x", &value) == 1) {
            uint8_t record[8];
            if (value > 255u) return 2;
            record[0] = (uint8_t)value;
            for (unsigned i = 1u; i < 8u; ++i) {
                if (scanf("%x", &value) != 1 || value > 255u) return 2;
                record[i] = (uint8_t)value;
            }
            printf("%u", (unsigned)captive_cappo_placement_expire(record));
            for (unsigned i = 0u; i < 8u; ++i) printf(" %02x", record[i]);
            putchar('\n');
        }
        return ferror(stdin) ? 1 : 0;
    }
    uint16_t args[6];
    bool boot_mode = argc == 10 && strcmp(argv[6], "--runtime-boot") == 0;
    bool runtime_mode = boot_mode || (argc == 13 && strcmp(argv[6], "--runtime") == 0);
    bool schedule_mode = runtime_mode || (argc == 13 && strcmp(argv[6], "--schedule") == 0);
    bool dispatch_mode = schedule_mode || (argc == 11 && strcmp(argv[6], "--dispatch") == 0);
    uint16_t player_x = 0u, player_y = 0u, selector_random = 0u, mode_word = 0u, ticks = 1u;
    if (argc != 8 && !dispatch_mode) goto usage;
    for (size_t i = 0; i < (dispatch_mode ? 4u : 6u); ++i)
        if (!word_argument(argv[i + 2u], &args[i])) goto usage;
    if (boot_mode) {
        if (!word_argument(argv[7], &player_x) || player_x >= 64u ||
            !word_argument(argv[8], &player_y) || player_y >= 32u ||
            !word_argument(argv[9], &ticks) || !ticks) goto usage;
        args[5] = 0u;
    } else if (dispatch_mode) {
        if (!word_argument(argv[7], &player_x) || player_x >= 64u ||
            !word_argument(argv[8], &player_y) || player_y >= 32u ||
            !word_argument(argv[9], &args[5]) ||
            !word_argument(argv[10], &selector_random)) goto usage;
        if (schedule_mode && (!word_argument(argv[11], &mode_word) ||
                              !word_argument(argv[12], &ticks) || !ticks)) goto usage;
    } else if (args[4] >= 4u) goto usage;
    FILE *file = fopen(argv[1], "rb");
    if (!file) return 1;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return 1; }
    long length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) { fclose(file); return 1; }
    uint8_t *exe = malloc((size_t)length), *module = NULL;
    size_t module_size = 0u;
    bool ok = exe && fread(exe, 1, (size_t)length, file) == (size_t)length;
    fclose(file);
    if (ok) ok = captive_cappo_load_module_from_exe(exe, (size_t)length,
                                                     &module, &module_size);
    free(exe);
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!ok || !work) { free(module); free(work); return 1; }
    captive_gm_generate(work, args[0], args[1], args[2], args[3]);
    if (runtime_mode) {
        int result = check_runtime(module, module_size, work, (uint8_t)player_x,
            (uint8_t)player_y, args[5], selector_random, mode_word, ticks, boot_mode);
        free(module);
        free(work);
        return result;
    }
    CaptiveGmSpawnGroup groups[512];
    size_t count = 0u, written = 0u, rejected = 0u, special = 0u;
    ok = captive_gm_spawn_groups_decode(work, groups, 512u, &count);
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xFF, sizeof(slots));
    slots.cursor = 0u;
    uint16_t random_word = args[5];
    uint8_t dispatch_state = 0u;
    size_t boundaries[7] = {0};
    size_t position_accepted = 0u, position_rejected = 0u, position_unavailable = 0u;
    size_t moved = 0u, events = 0u, turned = 0u, update_unavailable = 0u;
    CaptiveStepRecords records;
    captive_step_records_init(&records);
    CaptiveDungeonSchedule schedule;
    CaptiveSpawnClock clock = {.random_word = random_word, .mode_word = mode_word};
    if (schedule_mode && !captive_dungeon_schedule_init(&schedule, work, clock)) ok = false;
    size_t dispatches = 0u;
    for (unsigned tick = 0; ok && tick < ticks; ++tick) {
      if (schedule_mode) {
          schedule.clock.random_word = random_word;
          if (!captive_dungeon_schedule_begin(&schedule)) { ok = false; break; }
          random_word = schedule.clock.random_word;
      }
      size_t index = 0u;
      while (ok) {
        size_t i;
        CaptiveGmSpawnGroup scheduled_group;
        CaptiveGmSpawnGroup *group;
        if (schedule_mode) {
            CaptiveSpawnScheduleResult result = captive_dungeon_schedule_next(
                &schedule, &scheduled_group);
            if (result == CAPTIVE_SCHEDULE_DONE) break;
            if (result != CAPTIVE_SCHEDULE_DUE ||
                !captive_dungeon_schedule_restore_work(&schedule, work)) { ok = false; break; }
            group = &scheduled_group;
        } else {
            if (index >= count) break;
            i = index++;
            group = &groups[i];
        }
        ++dispatches;
        CaptiveCappoSpawnInstanceResult instances[512];
        CaptiveCappoPlacementWrites writes;
        if (group->instance_count > 512u) { ok = false; break; }
        if (dispatch_mode) {
            CaptiveSpawnDispatchResult dispatch;
            ok = captive_gm_spawn_dispatch_group(module, module_size, work, group,
                (uint8_t)player_x, (uint8_t)player_y, 0u, &random_word,
                &selector_random, &dispatch_state, &slots, instances, 512u,
                &writes, &dispatch, 3u);
            if (ok) {
                static const int codes[] = {CAPTIVE_SPAWN_SPECIAL, CAPTIVE_SPAWN_CHECK_POSITION,
                    CAPTIVE_SPAWN_DIAGONAL, CAPTIVE_SPAWN_RANGE,
                    CAPTIVE_SPAWN_DIRECTION_TURNED, CAPTIVE_SPAWN_UPDATE,
                    CAPTIVE_SPAWN_PLACE};
                for (size_t k = 0; k < 7u; ++k)
                    if ((int)dispatch.boundary == codes[k]) ++boundaries[k];
                if (dispatch.boundary == CAPTIVE_SPAWN_CHECK_POSITION ||
                    dispatch.boundary == CAPTIVE_SPAWN_UPDATE) {
                    CaptiveSpawnPositionResult position;
                    CaptiveSpawnUpdate update;
                    bool checked = dispatch.boundary == CAPTIVE_SPAWN_CHECK_POSITION;
                    if (!captive_gm_spawn_continue_motion(module, module_size, work, group,
                            work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, (uint8_t)player_x,
                            (uint8_t)player_y, &records, &dispatch, random_word,
                            &position, &update, 3u)) {
                        if (checked) ++position_unavailable;
                        else ++update_unavailable;
                    } else {
                        if (checked) {
                            if (position.accepted) ++position_accepted;
                            else ++position_rejected;
                        }
                        if (update.action == CAPTIVE_SPAWN_MOVED) ++moved;
                        else if (update.action == CAPTIVE_SPAWN_EVENT) ++events;
                        else ++turned;
                    }
                }
            }
        } else {
            ok = captive_gm_spawn_place_group(module, module_size, work, group,
                (uint8_t)args[4], &random_word, 0u, &slots, instances, 512u, &writes);
        }
        if (ok && schedule_mode)
            ok = captive_dungeon_schedule_capture_work(&schedule, work);
        if (!ok) break;
        written += writes.written;
        rejected += writes.rejected;
        if (!dispatch_mode)
            for (size_t j = 0; j < group->instance_count; ++j)
                if (instances[j].special_path) ++special;
      }
    }
    if (ok) printf("groups=%zu written=%zu full-ring=%zu special=%zu\n",
                   count, written, rejected, special);
    if (ok && dispatch_mode)
        printf("boundaries special/check-position/diagonal/range/turned/update/place="
               "%zu/%zu/%zu/%zu/%zu/%zu/%zu\n", boundaries[0], boundaries[1],
               boundaries[2], boundaries[3], boundaries[4], boundaries[5], boundaries[6]);
    if (ok && dispatch_mode)
        printf("position accepted/rejected/unavailable=%zu/%zu/%zu\n",
               position_accepted, position_rejected, position_unavailable);
    if (ok && dispatch_mode)
        printf("update moved/event/turned/unavailable=%zu/%zu/%zu/%zu\n",
               moved, events, turned, update_unavailable);
    if (ok && schedule_mode)
        printf("ticks=%u dispatches=%zu random=%u\n", ticks, dispatches, random_word);
    if (!ok) fprintf(stderr, "Could not resolve the generated placement groups\n");
    free(module);
    free(work);
    return ok ? 0 : 1;

usage:
    fprintf(stderr, "usage: %s CAPPO.EXE AX BX CX DX DIRECTION RANDOM_WORD\n", argv[0]);
    fprintf(stderr, "       %s CAPPO.EXE AX BX CX DX --dispatch X Y RANDOM SELECTOR_RANDOM\n", argv[0]);
    fprintf(stderr, "       %s CAPPO.EXE AX BX CX DX --runtime X Y RANDOM SELECTOR_RANDOM MODE TICKS\n", argv[0]);
    fprintf(stderr, "       %s CAPPO.EXE AX BX CX DX --runtime-boot X Y TICKS\n", argv[0]);
    fprintf(stderr, "       %s CAPPO.EXE AX BX CX DX --schedule X Y RANDOM SELECTOR_RANDOM MODE TICKS\n", argv[0]);
    return 2;
}
