#include "pl5_decoder.h"
#include "captive_cappo_navigation_data.h"
#include "captive_cappo_spawn_data.h"

#include "captive_dos_map.h"
#include "captive_dos_map_load.h"
#include "captive_navigation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOS_MEMORY_SIZE 0x100000u

static uint16_t read_word(const uint8_t *memory, size_t offset) {
    return (uint16_t)(memory[offset] | ((uint16_t)memory[offset + 1u] << 8));
}

static int16_t signed_word(uint16_t value) {
    return value < 0x8000u ? (int16_t)value
                           : (int16_t)((int32_t)value - 0x10000);
}

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    uint8_t *data = (uint8_t *)malloc((size_t)length);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static int check_scale5_label(const char *path) {
    size_t size = 0u;
    uint8_t *exe = read_file(path, &size);
    CaptiveCappoScale5Label label = {0};
    bool ok = exe && captive_cappo_scale5_label_from_exe(exe, size, &label) &&
              label.valid && label.advance_16_16 == 0x14000u &&
              label.offset_x == -3 && label.offset_y == 2 &&
              label.palette_index < PL5_COLORS && strlen(label.text) == 7u;
    printf("CAPPO scale-5 label layout: %s\n", ok ? "verified" : "invalid");
    free(exe);
    return ok ? 0 : 1;
}

static int report_exe_styles(const char *path) {
    size_t exe_size = 0u;
    uint8_t *exe = read_file(path, &exe_size);
    if (!exe) {
        fprintf(stderr, "could not read local CAPPO.EXE\n");
        return 1;
    }
    for (uint16_t style = 0u; style <= 32u; ++style) {
        CaptiveCappoNavigationGlyph glyphs[
            CAPTIVE_CAPPO_NAV_GLYPH_COUNT];
        if (!captive_cappo_navigation_glyphs_from_exe(
                exe, exe_size, style, glyphs)) {
            free(exe);
            fprintf(stderr, "could not decode CAPPO glyph style table\n");
            return 1;
        }
        size_t available = 0u, vector_count = 0u;
        for (size_t i = 0; i < CAPTIVE_CAPPO_NAV_GLYPH_COUNT; ++i) {
            if (!glyphs[i].valid) continue;
            ++available;
            vector_count += glyphs[i].point_count;
        }
        if (available > 0u)
            printf("style=0x%04X glyphs=%zu/%u vectors=%zu\n", style,
                   available, CAPTIVE_CAPPO_NAV_GLYPH_COUNT, vector_count);
    }
    free(exe);
    return 0;
}

static int report_transit_tables(const char *path) {
    size_t exe_size = 0u;
    uint8_t *exe = read_file(path, &exe_size);
    if (!exe) {
        fprintf(stderr, "could not read local CAPPO.EXE\n");
        return 1;
    }
    CaptiveCappoTransitTables tables;
    if (!captive_cappo_navigation_transit_tables_from_exe(
            exe, exe_size, &tables)) {
        free(exe);
        fprintf(stderr, "could not decode authenticated CAPPO transit tables\n");
        return 1;
    }
    free(exe);

    bool direction_monotonic = true;
    bool step_monotonic = true;
    for (size_t i = 1u;
         i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        if (tables.direction_thresholds[i] <
            tables.direction_thresholds[i - 1u])
            direction_monotonic = false;
    for (size_t i = 1u;
         i < CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        if (tables.step_thresholds[i] < tables.step_thresholds[i - 1u])
            step_monotonic = false;

    printf("Local CAPPO transit tables: direction=%u/%u monotonic=%s, "
           "steps=%u/%u monotonic=%s (values withheld)\n",
           CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT,
           CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT,
           direction_monotonic ? "yes" : "no",
           CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT,
           CAPTIVE_CAPPO_TRANSIT_STEP_THRESHOLD_COUNT,
           step_monotonic ? "yes" : "no");
    return direction_monotonic && step_monotonic ? 0 : 1;
}

static bool same_navigation_points(const CaptiveNavigationPointSets *a,
                                   const CaptiveNavigationPointSets *b) {
    if (a->reserved_valid != b->reserved_valid || a->reserved.x != b->reserved.x ||
        a->reserved.y != b->reserved.y) return false;
    for (unsigned i = 0u; i < CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++i) {
        bool set_a = i < CAPTIVE_NAVIGATION_POINT_A_COUNT;
        unsigned j = set_a ? i : i - CAPTIVE_NAVIGATION_POINT_A_COUNT;
        CaptiveNavigationPoint p = set_a ? a->set_a[j] : a->set_b[j];
        CaptiveNavigationPoint q = set_a ? b->set_a[j] : b->set_b[j];
        CaptiveNavigationPointMetadata m = set_a ? a->metadata_a[j] : a->metadata_b[j];
        CaptiveNavigationPointMetadata n = set_a ? b->metadata_a[j] : b->metadata_b[j];
        if (p.x != q.x || p.y != q.y || m.marker_x != n.marker_x ||
            m.marker_y != n.marker_y || m.flags != n.flags || m.type != n.type)
            return false;
    }
    return true;
}

/* Exercise the same GM entry builders used by native LAND. These are
 * hypothetical seeds and action flags, not authenticated campaign saves. */
static int check_landing_sweep(const char *path) {
    size_t size = 0u;
    uint8_t *exe = read_file(path, &size);
    CaptiveNavigationPoint displacements[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveNavigationPointSets points;
    DungeonLevel *level = malloc(sizeof(*level));
    uint16_t initial;
    bool ready = exe && level && captive_cappo_navigation_data_from_exe(
        exe, size, &initial, displacements);
    free(exe);
    if (!ready) {
        free(level);
        fprintf(stderr, "Could not decode local CAPPO navigation data\n");
        return 1;
    }
    unsigned failed = 0u, setup_checked = 0u;
    for (unsigned offset = 0u; offset < 10u; ++offset) {
        uint16_t seed = (uint16_t)(initial + offset);
        if (!captive_navigation_points_generate(seed, displacements, &points)) {
            free(level);
            return 1;
        }
        unsigned accepted[2] = {0u, 0u}, rejected[2] = {0u, 0u};
        for (uint16_t route = 1u; route <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++route) {
            const CaptiveNavigationPointMetadata *marker =
                route <= CAPTIVE_NAVIGATION_POINT_A_COUNT
                ? &points.metadata_a[route - 1u]
                : &points.metadata_b[route - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
            if (!marker->type) continue;
            for (unsigned action = 0u; action < 2u; ++action) {
                CaptiveNavigationSurfaceSelection selection;
                CaptiveNavigationGmHandoff handoff;
                int x, y, wx, wy;
                uint16_t target, restored;
                bool ok = captive_navigation_surface_selection(seed, route, 0u,
                    marker->type, action ? 2u : 0u, &selection) &&
                    captive_navigation_gm_handoff(&selection, &handoff) &&
                    captive_navigation_handoff_route(&points, &handoff, &restored) &&
                    restored == route;
                if (ok) {
                    CaptiveDosGmParams params = {handoff.ax, handoff.bx, handoff.cx, handoff.dx};
                    int result = handoff.cx == 2u
                        ? captive_gm_build_level_with_waypoint(level, &params, true,
                            &x, &y, &target, &wx, &wy)
                        : captive_gm_build_level_with_return_target(level, &params, true,
                            &x, &y, &target);
                    ok = result == 0;
                    if (ok && handoff.cx == 2u) {
                        CaptiveNavigationGmHandoff interior;
                        ++setup_checked;
                        ok = captive_navigation_setup_handoff(1u, 0u,
                            (uint16_t)wx, (uint16_t)wy, (uint16_t)wx, (uint16_t)wy,
                            route, &handoff, &interior) &&
                            interior.cx == 0u;
                        if (ok) {
                            params = (CaptiveDosGmParams){interior.ax, interior.bx,
                                                         interior.cx, interior.dx};
                            ok = captive_gm_build_level_with_return_target(level, &params,
                                false, &x, &y, &target) == 0;
                        }
                    }
                }
                if (ok) ++accepted[action];
                else { ++rejected[action]; ++failed; }
            }
        }
        printf("Seed offset %u: action 1 %u accepted/%u rejected, "
               "action 2 %u accepted/%u rejected\n", offset,
               accepted[0], rejected[0], accepted[1], rejected[1]);
    }
    free(level);
    printf("Landing sweep: %u setup continuations checked, "
           "%u rejected generated handoffs\n", setup_checked, failed);
    return failed ? 1 : 0;
}

static int check_flight_sweep(const char *path) {
    size_t size = 0u;
    uint8_t *exe = read_file(path, &size);
    CaptiveCappoTransitTables tables;
    CaptiveNavigationPoint displacements[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveNavigationPointSets points;
    uint16_t seed = 0u;
    bool decoded = exe && captive_cappo_navigation_transit_tables_from_exe(exe, size, &tables) &&
        captive_cappo_navigation_data_from_exe(exe, size, &seed, displacements);
    free(exe);
    if (!decoded) {
        fprintf(stderr, "Could not decode local CAPPO navigation tables\n");
        return 1;
    }
    unsigned completed = 0u, maximum = 0u;
    static const uint16_t extra_seeds[] = {0u, 1u, 0x7fffu, 0x8000u, 0xffffu,
        0x1234u, 0x2345u, 0x3456u, 0x4567u, 0x5678u, 0x6789u, 0x789au};
    for (size_t sample = 0u; sample <= sizeof(extra_seeds) / sizeof(extra_seeds[0]); ++sample) {
        uint16_t map_seed = sample ? extra_seeds[sample - 1u] : seed;
        if (!captive_navigation_points_generate(map_seed, displacements, &points)) {
            fprintf(stderr, "Could not generate navigation points for sample %zu\n", sample);
            return 1;
        }
        /* A return can change point flags and advance the live seed while
         * retaining the original map. Restore must preserve the whole table. */
        for (unsigned i = 0u; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
            points.metadata_a[i].flags = (uint8_t)((i & 1u) ? 2u : 0u);
        for (unsigned i = 0u; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
            points.metadata_b[i].flags = (uint8_t)((i & 1u) ? 2u : 0u);
        CaptiveNavigationPointSnapshot snapshot;
        CaptiveNavigationPointSets restored;
        if (!captive_navigation_points_capture(&snapshot, map_seed, &points) ||
            !captive_navigation_points_restore(&snapshot, displacements, &restored) ||
            !same_navigation_points(&points, &restored)) {
            fprintf(stderr, "Navigation snapshot mismatch for sample %zu\n", sample);
            return 1;
        }
        points = restored;
        uint32_t x = 0x8000u, y = 0x8000u;
        uint16_t heading = 0x40u;
        for (unsigned pass = 0u; pass < 2u; ++pass) {
            for (unsigned n = 0u; n <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++n) {
                uint16_t route = pass ? (uint16_t)(CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT - n)
                                      : (uint16_t)n;
                CaptiveNavigationFlight flight;
                if (!captive_navigation_flight_start_from(&flight, route, &points,
                        tables.direction_thresholds, x, y, heading)) return 1;
                unsigned ticks = 0u;
                while (flight.phase != 6u && ticks < 10000u) {
                    if (!captive_navigation_flight_update(&flight, tables.direction_thresholds,
                            tables.step_thresholds, tables.orbit_table)) break;
                    ++ticks;
                }
                if (flight.phase != 6u || flight.route_index != route) {
                    fprintf(stderr, "Flight did not reach orbit: sample=%zu pass=%u route=%u ticks=%u\n",
                            sample, pass, (unsigned)route, ticks);
                    return 1;
                }
                if (ticks > maximum) maximum = ticks;
                ++completed;
                /* Subsequent routes start at the actual orbit position. */
                if (!captive_navigation_flight_update(&flight, tables.direction_thresholds,
                        tables.step_thresholds, tables.orbit_table)) return 1;
                x = flight.ship_x_16_16;
                y = flight.ship_y_16_16;
                heading = flight.heading;
            }
        }
    }
    printf("Local CAPPO flight sweep: %u routes reached orbit, max updates=%u\n",
           completed, maximum);
    return 0;
}

static int report_flight_route(const char *path) {
    size_t exe_size = 0u;
    uint8_t *exe = read_file(path, &exe_size);
    if (!exe) {
        fprintf(stderr, "could not read local CAPPO.EXE\n");
        return 1;
    }

    CaptiveCappoTransitTables tables;
    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveNavigationPointSets points;
    CaptiveNavigationFlight flight;
    uint16_t seed = 0u;
    bool decoded = captive_cappo_navigation_transit_tables_from_exe(
        exe, exe_size, &tables) &&
        captive_cappo_navigation_data_from_exe(
            exe, exe_size, &seed, displacements) &&
        captive_navigation_points_generate(seed, displacements, &points) &&
        captive_navigation_flight_start(&flight, 1u, &points,
                                        tables.direction_thresholds);
    free(exe);
    if (!decoded) {
        fprintf(stderr, "could not decode authenticated Mission 0001 route\n");
        return 1;
    }

    bool matched_240_tick = false;
    bool matched_1920_tick = false;
    bool matched_2160_tick = false;
    for (unsigned update = 1u; update <= 424u; ++update) {
        if (!captive_navigation_flight_update(
                &flight, tables.direction_thresholds,
                tables.step_thresholds, tables.orbit_table)) {
            fprintf(stderr, "native route stopped before orbit entry\n");
            return 1;
        }
        if (update == 49u || update == 50u) {
            bool matches_live_checkpoint = false;
            if (update == 49u)
                matches_live_checkpoint = flight.phase == 2u &&
                flight.schedule.remaining == 3550u &&
                flight.schedule.step_count == 25u &&
                flight.schedule.step_delay == 10u &&
                flight.ship_x_16_16 == 0xFF8AF4FEu &&
                flight.ship_y_16_16 == 0xFBDE8000u &&
                flight.heading == 0x003Cu &&
                flight.target_x == -512 && flight.target_y == -4608 &&
                flight.vector.x == 0x00001C71u &&
                flight.vector.y == 0x00010000u;
            else
                matches_live_checkpoint = flight.phase == 2u &&
                flight.schedule.remaining == 3525u &&
                flight.schedule.step_count == 25u &&
                flight.schedule.step_delay == 10u &&
                flight.ship_x_16_16 == 0xFF882DF5u &&
                flight.ship_y_16_16 == 0xFBC58000u &&
                flight.heading == 0x003Cu &&
                flight.target_x == -512 && flight.target_y == -4608 &&
                flight.vector.x == 0x00001C71u &&
                flight.vector.y == 0x00010000u;
            if (!matches_live_checkpoint) {
                fprintf(stderr,
                        "native route differs from the original 240-tick checkpoint\n");
                return 1;
            }
            matched_240_tick = true;
        }
        if (update == 377u) {
            bool matches_live_checkpoint = flight.phase == 4u &&
                flight.schedule.remaining == 4u &&
                flight.schedule.step_count == 1u &&
                flight.schedule.step_delay == 1u &&
                flight.ship_x_16_16 == 0xFE008E00u &&
                flight.ship_y_16_16 == 0xEDB48000u &&
                flight.heading == 0x0040u &&
                flight.target_heading == 0x0040u &&
                flight.target_x == -512 && flight.target_y == -4688 &&
                flight.vector.x == 0u &&
                flight.vector.y == 0x00010000u;
            if (!matches_live_checkpoint) {
                fprintf(stderr,
                        "native route differs from the original 1920-tick checkpoint\n");
                return 1;
            }
            matched_1920_tick = true;
        }
        if (update == 424u) {
            bool matches_live_checkpoint = flight.phase == 6u &&
                flight.orbit_leg_active && flight.orbit_angle == 0x0016u &&
                flight.schedule.remaining == 0u &&
                flight.schedule.step_count == 1u &&
                flight.schedule.step_delay == 1u &&
                flight.ship_x_16_16 == 0xFDD78E00u &&
                flight.ship_y_16_16 == 0xEDBB7FFBu &&
                flight.heading == 0x0056u &&
                flight.target_heading == 0x0056u &&
                flight.target_x == -553 && flight.target_y == -4677 &&
                flight.vector.x == 0x00010000u &&
                flight.vector.y == 0xFFFF5556u;
            if (!matches_live_checkpoint || !matched_240_tick ||
                !matched_1920_tick) {
                fprintf(stderr,
                        "native route differs from the original 2160-tick orbit checkpoint\n");
                return 1;
            }
            matched_2160_tick = true;
        }
    }

    if (!matched_2160_tick)
        fprintf(stderr, "native route did not match all original checkpoints\n");
    else
        printf("Local Mission 0001 flight replay: 240-tick phase-2 "
               "checkpoint matched at native update 49 or 50; 1920-tick "
               "phase-4 checkpoint at 377; 2160-tick orbit checkpoint at "
               "424 (all coordinates, vectors and scheduler words matched)\n");
    return matched_2160_tick ? 0 : 1;
}

static int report_starting_energy(const char *path) {
    size_t size = 0u;
    uint8_t *exe = read_file(path, &size);
    CaptiveCappoStartingEnergy energy[4];
    bool ok = exe && captive_cappo_starting_energy_from_exe(exe, size, energy);
    free(exe);
    if (!ok) return 1;
    for (size_t i = 0; i < 4u; ++i)
        printf("%u %u\n", (unsigned)energy[i].current_8_8,
               (unsigned)energy[i].maximum_8_8);
    return 0;
}

static int report_starting_components(const char *path) {
    size_t size = 0u, module_size = 0u;
    uint8_t *exe = read_file(path, &size), *module = NULL;
    uint8_t components[4][10][4];
    bool ok = exe && captive_cappo_load_module_from_exe(exe, size, &module, &module_size) &&
        captive_cappo_starting_components_from_module(module, module_size, components);
    free(exe);
    free(module);
    if (!ok) return 1;
    return fwrite(components, 1, sizeof(components), stdout) == sizeof(components) ? 0 : 1;
}

static int check_gm_handoff(const char *exe_path, const char *dump_path,
                            const char *segment_text) {
    char *end = NULL;
    unsigned long segment = segment_text ? strtoul(segment_text, &end, 16) : 0x1663ul;
    if ((segment_text && (!end || end == segment_text || *end != '\0')) ||
        segment > 0xFFFFul) {
        fprintf(stderr, "navigation DS must be a 16-bit hexadecimal segment\n");
        return 2;
    }
    size_t exe_size = 0u, dump_size = 0u;
    uint8_t *exe = read_file(exe_path, &exe_size);
    uint8_t *dump = read_file(dump_path, &dump_size);
    CaptiveNavigationPoint displacements[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    uint16_t seed;
    size_t base = (size_t)segment * 16u;
    if (!exe || !dump || dump_size != DOS_MEMORY_SIZE ||
        base > dump_size || 0x98E0u + 2u > dump_size - base ||
        !captive_cappo_navigation_data_from_exe(exe, exe_size, &seed, displacements)) {
        fprintf(stderr, "could not authenticate CAPPO or read the bounded handoff dump\n");
        free(exe);
        free(dump);
        return 1;
    }
    uint16_t index = read_word(dump, base + 0x98DEu);
    uint16_t type = read_word(dump, base + 0x98B6u);
    uint16_t flags = read_word(dump, base + 0x98B8u);
    CaptiveNavigationSurfaceSelection selection;
    CaptiveNavigationGmHandoff handoff;
    size_t metadata = 0u;
    if (index >= 1u && index <= CAPTIVE_NAVIGATION_POINT_A_COUNT)
        metadata = base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET + (index - 1u) * 4u;
    else if (index > CAPTIVE_NAVIGATION_POINT_A_COUNT &&
             index <= CAPTIVE_NAVIGATION_POINT_A_COUNT + CAPTIVE_NAVIGATION_POINT_B_COUNT)
        metadata = base + CAPTIVE_DOS_NAV_POINT_SET_B_METADATA_OFFSET +
                   (index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u) * 4u;
    bool ok = metadata != 0u && metadata + 4u <= dump_size &&
        read_word(dump, base + 0x92E4u) == index &&
        dump[metadata + 3u] == type && dump[metadata + 2u] == flags &&
        flags <= UINT8_MAX &&
        captive_navigation_surface_selection(seed, index, 0u, type, (uint8_t)flags,
                                              &selection) &&
        captive_navigation_gm_handoff(&selection, &handoff);
    if (ok) {
        /* At CS:CA36 the wrapper has not yet rearranged these DGROUP words.
         * The captured state must come from that breakpoint, after LAND. */
        ok = read_word(dump, base + 0x5E86u) == handoff.ax &&
             read_word(dump, base + 0x92ECu) == handoff.bx &&
             read_word(dump, base + 0x9320u) == handoff.cx &&
             read_word(dump, base + 0x92E0u) == handoff.dx &&
             read_word(dump, base + 0x8CFDu) == selection.action;
    }
    printf("CAPPO GM handoff at point %u: %s\n", (unsigned)index,
           ok ? "verified" : "mismatch");
    free(exe);
    free(dump);
    return ok ? 0 : 1;
}

static int report_spawn_templates(const char *path) {
    size_t exe_size = 0u, module_size = 0u;
    uint8_t *exe = read_file(path, &exe_size), *module = NULL;
    if (!exe || !captive_cappo_load_module_from_exe(
            exe, exe_size, &module, &module_size)) {
        free(exe);
        return 1;
    }
    unsigned empty = 0u, populated = 0u, special = 0u, rejected = 0u;
    for (unsigned i = 0; i < CAPTIVE_CAPPO_SPAWN_CANDIDATES; ++i) {
        CaptiveCappoSpawnTemplate decoded;
        if (!captive_cappo_spawn_template_decode(module, module_size,
                                                   (uint8_t)i, &decoded))
            ++rejected;
        else if (decoded.special_path) ++special;
        else if (decoded.count == 0u) ++empty;
        else ++populated;
    }
    printf("CAPPO spawn templates: populated=%u empty=%u special=%u rejected=%u\n",
           populated, empty, special, rejected);
    free(module);
    free(exe);
    return populated > 0u && empty > 0u && special == 1u && rejected == 0u ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--landing-sweep") == 0)
        return check_landing_sweep(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--starting-components") == 0)
        return report_starting_components(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--spawn-templates") == 0)
        return report_spawn_templates(argv[2]);
    if ((argc == 4 || argc == 5) && strcmp(argv[1], "--gm-handoff") == 0)
        return check_gm_handoff(argv[2], argv[3], argc == 5 ? argv[4] : NULL);
    if (argc == 3 && strcmp(argv[1], "--starting-energy") == 0)
        return report_starting_energy(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--scale5-label") == 0)
        return check_scale5_label(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--styles") == 0)
        return report_exe_styles(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--transit-tables") == 0)
        return report_transit_tables(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--flight-route") == 0)
        return report_flight_route(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--flight-sweep") == 0)
        return check_flight_sweep(argv[2]);
    if (argc != 3 && argc != 4) {
        fprintf(stderr,
                "usage: %s CAPPO.EXE MEMDUMP.BIN [navigation-DS-hex]\n"
                "       %s --styles CAPPO.EXE\n"
                "       %s --transit-tables CAPPO.EXE\n"
                "       %s --starting-energy CAPPO.EXE\n"
                "       %s --spawn-templates CAPPO.EXE\n"
                "       %s --flight-route CAPPO.EXE\n"
                "       %s --flight-sweep CAPPO.EXE\n"
                "       %s --landing-sweep CAPPO.EXE\n"
                "       %s --gm-handoff CAPPO.EXE MEMDUMP.BIN [navigation-DS-hex]\n",
                argv[0],
                argv[0],
                argv[0],
                argv[0],
                argv[0],
                argv[0],
                argv[0],
                argv[0],
                argv[0]);
        return 2;
    }
    char *end = NULL;
    unsigned long segment = argc == 4 ? strtoul(argv[3], &end, 16) : 0x1663ul;
    if ((argc == 4 && (!end || *end != '\0')) || segment > 0xFFFFul) {
        fprintf(stderr, "navigation DS must be a 16-bit hexadecimal segment\n");
        return 2;
    }

    size_t exe_size = 0, memory_size = 0;
    uint8_t *exe = read_file(argv[1], &exe_size);
    uint8_t *memory = read_file(argv[2], &memory_size);
    if (!exe || !memory || memory_size != DOS_MEMORY_SIZE) {
        fprintf(stderr, "could not read CAPPO.EXE and an exact 1 MiB dump\n");
        free(exe);
        free(memory);
        return 1;
    }

    const size_t base = (size_t)segment * 16U;
    if (base > memory_size ||
        CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET > memory_size - base ||
        2U > memory_size - base - CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET) {
        fprintf(stderr, "navigation DS is outside the memory dump\n");
        free(exe);
        free(memory);
        return 1;
    }

    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveDosNavigationCallbacks set_a_callbacks, set_b_callbacks;
    uint8_t pixel_masks[8];
    CaptiveDosNavigationRelativePoint eight_point_pattern[8];
    uint16_t six_point_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT];
    uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                               [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT];
    CaptiveCappoNavigationGlyph exe_glyphs[
        CAPTIVE_CAPPO_NAV_GLYPH_COUNT];
    uint16_t seed = 0;
    const uint16_t runtime_style_offset = read_word(
        memory, base + CAPTIVE_DOS_NAV_VECTOR_STYLE_OFFSET);
    const uint16_t runtime_tracking_word = read_word(
        memory, base + CAPTIVE_DOS_NAV_TRACKING_OFFSET);
    CaptiveNavigationPointSets generated;
    if (!captive_cappo_navigation_data_from_exe(
            exe, exe_size, &seed, displacements) ||
        !captive_cappo_navigation_render_data_from_exe(
            exe, exe_size, &set_a_callbacks, &set_b_callbacks,
            pixel_masks, eight_point_pattern, six_point_pattern,
            symmetric_patterns) ||
        !captive_cappo_navigation_glyphs_from_exe(
            exe, exe_size,
            runtime_style_offset,
            exe_glyphs) ||
        !captive_navigation_points_generate(seed, displacements, &generated)) {
        fprintf(stderr, "could not decode local CAPPO navigation data\n");
        free(exe);
        free(memory);
        return 1;
    }

    const size_t last_needed = base + CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET +
        CAPTIVE_DOS_NAV_POINT_SET_B_COUNT * 4u;
    const size_t render_data_end = base +
        CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET +
        CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT * 2u;
    const size_t symmetric_offsets[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT] = {
        0xC616u, 0xC5E8u, 0xC5D2u, 0xC576u,
    };
    const size_t symmetric_counts[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT] = {
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_COUNT,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_COUNT,
    };
    if (last_needed > memory_size || render_data_end > memory_size ||
        base + 0x144Eu + sizeof(pixel_masks) > memory_size) {
        fprintf(stderr, "navigation DS is outside the memory dump\n");
        free(exe);
        free(memory);
        return 1;
    }
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT; ++i)
        if (base + symmetric_offsets[i] > memory_size ||
            symmetric_counts[i] * 2u >
                memory_size - base - symmetric_offsets[i]) {
            fprintf(stderr, "symmetric pattern table is outside memory dump\n");
            free(exe);
            free(memory);
            return 1;
        }
    size_t a_matches = 0, b_matches = 0;
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_POINT_SET_A_COUNT; ++i) {
        size_t at = base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + i * 4u;
        if (generated.set_a[i].x == signed_word(read_word(memory, at)) &&
            generated.set_a[i].y == signed_word(read_word(memory, at + 2u)))
            ++a_matches;
    }
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_POINT_SET_B_COUNT; ++i) {
        size_t at = base + CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET + i * 4u;
        if (generated.set_b[i].x == signed_word(read_word(memory, at)) &&
            generated.set_b[i].y == signed_word(read_word(memory, at + 2u)))
            ++b_matches;
    }
    size_t callback_a_matches = 0, callback_b_matches = 0, mask_matches = 0;
    size_t pattern_matches = 0, symmetric_pattern_matches = 0;
    size_t exe_glyphs_available = 0, runtime_glyphs_available = 0;
    size_t glyphs_compared = 0;
    size_t glyph_matches = 0;
    size_t glyph_point_matches = 0, glyph_point_total = 0;
    char glyphs_without_exe_data[CAPTIVE_CAPPO_NAV_GLYPH_COUNT + 1u];
    char glyphs_without_runtime_data[CAPTIVE_CAPPO_NAV_GLYPH_COUNT + 1u];
    size_t missing_exe_count = 0u;
    size_t missing_runtime_count = 0u;
    for (size_t i = 0; i < CAPTIVE_CAPPO_NAV_GLYPH_COUNT; ++i) {
        if (exe_glyphs[i].valid) ++exe_glyphs_available;
        else glyphs_without_exe_data[missing_exe_count++] = exe_glyphs[i].glyph;
        CaptiveDosNavigationPoint live_points[
            CAPTIVE_DOS_NAV_GLYPH_POINT_MAX];
        size_t live_count = 0u;
        if (!captive_dos_navigation_glyph_decode(
                memory, memory_size, (uint16_t)segment,
                exe_glyphs[i].glyph, live_points,
                CAPTIVE_DOS_NAV_GLYPH_POINT_MAX, &live_count)) {
            glyphs_without_runtime_data[missing_runtime_count++] =
                exe_glyphs[i].glyph;
            continue;
        }
        ++runtime_glyphs_available;
        if (!exe_glyphs[i].valid) continue;
        ++glyphs_compared;
        glyph_point_total += exe_glyphs[i].point_count;
        bool matches = live_count == exe_glyphs[i].point_count;
        if (matches) {
            for (size_t j = 0; j < live_count; ++j) {
                bool point_matches =
                    live_points[j].x == exe_glyphs[i].points[j].x &&
                    live_points[j].y == exe_glyphs[i].points[j].y &&
                    live_points[j].starts_group ==
                        exe_glyphs[i].points[j].starts_group;
                if (point_matches) ++glyph_point_matches;
                else matches = false;
            }
        }
        if (matches) ++glyph_matches;
    }
    glyphs_without_exe_data[missing_exe_count] = '\0';
    glyphs_without_runtime_data[missing_runtime_count] = '\0';
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT; ++i) {
        size_t a_at = base + CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET + i * 2u;
        size_t b_at = base + CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET + i * 2u;
        if (set_a_callbacks.code_offsets[i] == read_word(memory, a_at))
            ++callback_a_matches;
        if (set_b_callbacks.code_offsets[i] == read_word(memory, b_at))
            ++callback_b_matches;
    }
    for (size_t i = 0; i < sizeof(pixel_masks); ++i)
        if (pixel_masks[i] == memory[base + 0x144Eu + i]) ++mask_matches;
    for (size_t i = 0; i < 8u; ++i) {
        size_t at = base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET + i * 4u;
        if (eight_point_pattern[i].dx == read_word(memory, at) &&
            eight_point_pattern[i].dy == read_word(memory, at + 2u))
            ++pattern_matches;
    }
    for (size_t set = 0; set < CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT;
         ++set)
        for (size_t i = 0; i < symmetric_counts[set]; ++i)
            if (symmetric_patterns[set][i] == read_word(
                    memory, base + symmetric_offsets[set] + i * 2u))
                ++symmetric_pattern_matches;
    printf("Local CAPPO.EXE navigation parity: A=%zu/%u, B=%zu/%u\n",
           a_matches, CAPTIVE_DOS_NAV_POINT_SET_A_COUNT,
           b_matches, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT);
    printf("Local CAPPO.EXE static render-data parity: callbacks A=%zu/%u, "
           "B=%zu/%u, pixel masks=%zu/8, eight-point vectors=%zu/8, "
           "symmetric words=%zu/100\n",
           callback_a_matches, CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT,
           callback_b_matches, CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT,
           mask_matches, pattern_matches, symmetric_pattern_matches);
    printf("Local CAPPO.EXE vector glyph probe: static=%zu/%u, "
           "runtime=%zu/%u, parity=%zu/%zu, vectors=%zu/%zu\n",
           exe_glyphs_available, CAPTIVE_CAPPO_NAV_GLYPH_COUNT,
           runtime_glyphs_available, CAPTIVE_CAPPO_NAV_GLYPH_COUNT,
           glyph_matches, glyphs_compared,
           glyph_point_matches, glyph_point_total);
    if (missing_exe_count > 0u)
        printf("Glyphs without static EXE vectors at this style: %s\n",
               glyphs_without_exe_data);
    if (missing_runtime_count > 0u)
        printf("Glyphs without runtime vectors at this style: %s\n",
               glyphs_without_runtime_data);
    printf("CAPPO vector state DS:%04lX style=0x%04X tracking=0x%04X\n",
           segment, runtime_style_offset, runtime_tracking_word);
    free(exe);
    free(memory);
    return a_matches == CAPTIVE_DOS_NAV_POINT_SET_A_COUNT &&
                   b_matches == CAPTIVE_DOS_NAV_POINT_SET_B_COUNT &&
                   callback_a_matches == CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT &&
                   callback_b_matches == CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT &&
                   mask_matches == 8u && pattern_matches == 8u &&
                   symmetric_pattern_matches == 100u
               ? 0
               : 1;
}
