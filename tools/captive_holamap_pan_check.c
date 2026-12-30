#include "captive_navigation_grid.h"
#include "captive_cappo_navigation_data.h"
#include "captive_dos_map.h"
#include "captive_navigation_points.h"
#include "dos_vga_reference.h"
#include "holamap.h"
#include "png_loader.h"
#include "pl5_decoder.h"
#include "stb_image.h"

#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return NULL; }
    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    uint8_t *data = (uint8_t *)malloc((size_t)length ? (size_t)length : 1u);
    if (!data || fread(data, 1u, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static bool accepted_single_pan(const CaptiveDosNavigationState *before,
                                const CaptiveDosNavigationState *after) {
    if (!before || !after || before->scale != 8u || after->scale != 8u)
        return false;
    int16_t dx = (int16_t)(after->x - before->x);
    int16_t dy = (int16_t)(after->y - before->y);
    return (dx == 4 && dy == 0) || (dx == -4 && dy == 0) ||
           (dx == 0 && dy == 4) || (dx == 0 && dy == -4);
}

/* Compare the live indexed map windows under small translations. Count only
 * pairs with at least one nonblack pixel so the empty background cannot
 * dominate the result. No frame data is written by this diagnostic. */
static void report_map_translation(const uint8_t *opening, const uint8_t *panned) {
    size_t best_matches = 0u, best_pairs = 0u;
    int best_dx = 0, best_dy = 0;
    for (int dy = -8; dy <= 8; ++dy) {
        for (int dx = -8; dx <= 8; ++dx) {
            size_t matches = 0u, pairs = 0u;
            for (int y = CAPTIVE_NAVIGATION_FRAME_TOP; y < CAPTIVE_NAVIGATION_FRAME_TOP + 112; ++y) {
                for (int x = CAPTIVE_NAVIGATION_FRAME_LEFT; x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144; ++x) {
                    int ox = x - dx, oy = y - dy;
                    if (ox < CAPTIVE_NAVIGATION_FRAME_LEFT || ox >= CAPTIVE_NAVIGATION_FRAME_LEFT + 144 || oy < CAPTIVE_NAVIGATION_FRAME_TOP || oy >= CAPTIVE_NAVIGATION_FRAME_TOP + 112) continue;
                    unsigned a = opening[DOS_VGA_FRAME_OFFSET +
                        (size_t)oy * DOS_VGA_FRAME_WIDTH + (size_t)ox] & 31u;
                    unsigned b = panned[DOS_VGA_FRAME_OFFSET +
                        (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x] & 31u;
                    uint32_t ca = pl5_default_palette[a] & 0x00FFFFFFu;
                    uint32_t cb = pl5_default_palette[b] & 0x00FFFFFFu;
                    if (!ca && !cb) continue;
                    ++pairs;
                    if (ca == cb) ++matches;
                }
            }
            /* Rank by matched nonblack pixels. Prefer smaller shifts on ties. */
            if (matches > best_matches ||
                (matches == best_matches && abs(dx) + abs(dy) <
                 abs(best_dx) + abs(best_dy))) {
                best_matches = matches;
                best_pairs = pairs;
                best_dx = dx;
                best_dy = dy;
            }
        }
    }
    printf("Live map best translation=(%d,%d), matching nonblack pixels=%zu/%zu\n",
           best_dx, best_dy, best_matches, best_pairs);
    int min_x = CAPTIVE_NAVIGATION_FRAME_LEFT + 144, min_y = CAPTIVE_NAVIGATION_FRAME_TOP + 112, max_x = -1, max_y = -1;
    size_t changed = 0u, transitions[32][32] = {{0}};
    for (int y = CAPTIVE_NAVIGATION_FRAME_TOP; y < CAPTIVE_NAVIGATION_FRAME_TOP + 112; ++y) {
        for (int x = CAPTIVE_NAVIGATION_FRAME_LEFT; x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144; ++x) {
            size_t at = DOS_VGA_FRAME_OFFSET + (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
            unsigned a = opening[at] & 31u, b = panned[at] & 31u;
            if ((pl5_default_palette[a] & 0x00FFFFFFu) ==
                (pl5_default_palette[b] & 0x00FFFFFFu)) continue;
            ++changed;
            ++transitions[a][b];
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
        }
    }
    if (!changed) return;
    printf("Live map changed bounds=(%d,%d)-(%d,%d), pixels=%zu\n",
           min_x, min_y, max_x, max_y, changed);
    for (unsigned rank = 0; rank < 4u; ++rank) {
        size_t count = 0u;
        unsigned from = 0u, to = 0u;
        for (unsigned a = 0; a < 32u; ++a)
            for (unsigned b = 0; b < 32u; ++b)
                if (transitions[a][b] > count) {
                    count = transitions[a][b]; from = a; to = b;
                }
        if (!count) break;
        printf("Live map palette transition %u->%u: %zu\n", from, to, count);
        transitions[from][to] = 0u;
    }
}

static unsigned nearest_projected_origin(
    const CaptiveDosNavigationScreenPoint *points, size_t count, int x, int y) {
    unsigned nearest = UINT_MAX;
    for (size_t i = 0; i < count; ++i) {
        int dx = (int16_t)points[i].x - x;
        int dy = (int16_t)points[i].y - y;
        unsigned ax = (unsigned)(dx < 0 ? -dx : dx);
        unsigned ay = (unsigned)(dy < 0 ? -dy : dy);
        unsigned distance = ax > ay ? ax : ay;
        if (distance < nearest) nearest = distance;
    }
    return nearest;
}

/* Compare native projection with a paired live VGA capture. Use the opening
 * indexed frame as the reference so screenshot scaling and RGB conversion
 * cannot introduce unrelated differences. All captures remain caller-owned. */
static int check_native_frame(const char *exe_path, const char *opening_path,
                              const char *dump_path, bool allow_retained_art) {
    size_t exe_size = 0, opening_size = 0, dump_size = 0;
    uint8_t *exe = read_file(exe_path, &exe_size);
    uint8_t *opening = read_file(opening_path, &opening_size);
    uint8_t *dump = read_file(dump_path, &dump_size);
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4u);
    uint32_t expected[DOS_VGA_FRAME_SIZE], actual[DOS_VGA_FRAME_SIZE];
    CaptiveDosNavigationState state, opening_state;
    CaptiveDosNavigationCallbacks a, b;
    CaptiveDosNavigationRelativePoint vectors[8];
    uint16_t six[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT];
    uint16_t symmetric[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                      [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT];
    uint8_t masks[8];
    CaptiveNavigationPoint displacement[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveNavigationPointSets points;
    uint16_t seed;
    int result = 1;
    if (!exe || !opening || !dump || !rgba ||
        opening_size != DOS_VGA_MEMORY_SIZE ||
        !captive_cappo_navigation_data_from_exe(exe, exe_size, &seed, displacement) ||
        !captive_navigation_points_generate(seed, displacement, &points) ||
        !captive_cappo_navigation_render_data_from_exe(
            exe, exe_size, &a, &b, masks, vectors, six, symmetric) ||
        !captive_dos_navigation_decode(opening, opening_size, 0x1663, &opening_state) ||
        opening_state.scale != 8u ||
        !captive_dos_navigation_decode(dump, dump_size, 0x1663, &state) ||
        !dos_vga_reference_decode(dump, dump_size, expected, DOS_VGA_FRAME_SIZE)) {
        fprintf(stderr, "Invalid native frame inputs\n");
        goto done;
    }
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        uint32_t color = pl5_default_palette[opening[DOS_VGA_FRAME_OFFSET + i] & 31u];
        rgba[4*i] = (uint8_t)(color >> 16);
        rgba[4*i+1] = (uint8_t)(color >> 8);
        rgba[4*i+2] = (uint8_t)color;
        rgba[4*i+3] = 0xff;
    }
    CaptiveDosNavigationMapPoint projected_input[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveDosNavigationScreenPoint projected[CAPTIVE_NAVIGATION_POINT_A_COUNT];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        projected_input[i] = (CaptiveDosNavigationMapPoint){
            .world_x = points.set_a[i].x, .world_y = points.set_a[i].y};
    size_t visible = 0, nonblack = 0;
    if (captive_dos_navigation_points_project(projected_input,
            CAPTIVE_NAVIGATION_POINT_A_COUNT, &opening_state, projected,
            CAPTIVE_NAVIGATION_POINT_A_COUNT)) {
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
            if (!projected[i].visible || projected[i].x >= 144u ||
                projected[i].y >= 112u) continue;
            ++visible;
            size_t at = DOS_VGA_FRAME_OFFSET +
                (projected[i].y + CAPTIVE_NAVIGATION_FRAME_TOP) * DOS_VGA_FRAME_WIDTH + projected[i].x + CAPTIVE_NAVIGATION_FRAME_LEFT;
            if (pl5_default_palette[opening[at] & 31u] & 0x00ffffffu) ++nonblack;
        }
    }
    printf("Opening scale=%u offset=(%u,%u) seed=%u visible=%zu colored=%zu\n",
           opening_state.scale, opening_state.x, opening_state.y, seed, visible, nonblack);
    Holamap hm;
    holamap_init(&hm, seed);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_eight_point_pattern(&hm, vectors);
    static CaptiveCappoNavigationLabels labels;
    if (captive_cappo_navigation_labels_from_exe(exe, exe_size, &labels))
        holamap_set_navigation_labels(&hm, &labels);
    holamap_set_six_point_pattern(&hm, six);
    holamap_set_symmetric_patterns(&hm, symmetric);
    while (hm.navigation.scale > state.scale) holamap_zoom_in(&hm);
    hm.navigation = state;
    size_t base = 0x1663u * 16u;
    hm.navigation_symbol_mode = dump[base + 0xC442u];
    hm.navigation_symbol_limit = (uint16_t)(dump[base + 0xC444u] |
                                    ((uint16_t)dump[base + 0xC445u] << 8));
    printf("Native label data=%s symbol mode=%u limit=%u point palette=%u/%u\n",
           labels.valid ? "ready" : "unavailable",
           hm.navigation_symbol_mode, hm.navigation_symbol_limit,
           labels.point_palette[0], labels.point_palette[1]);
    printf("Native view scale=%u offset=(%u,%u)\n", state.scale, state.x, state.y);
    if (getenv("CAPTIVE_NATIVE_STYLE_DIAGNOSTICS"))
        printf("CAPPO marker gate=%u mask=%04x native discovery=%04x\n",
               state.marker_enabled, state.marker_mask, hm.discovery_mask);
    for (unsigned set = 0; set < 2; ++set) {
        CaptiveDosNavigationMapPoint live[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
        size_t count = 0, matched = 0, visible_count = 0, metadata_matches = 0;
        if (!captive_dos_navigation_point_set_decode(dump, dump_size, 0x1663,
                set ? CAPTIVE_DOS_NAV_POINTS_B : CAPTIVE_DOS_NAV_POINTS_A,
                live, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT, &count)) continue;
        CaptiveDosNavigationScreenPoint projected_live[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
        if (!captive_dos_navigation_points_project(live, count, &state,
                projected_live, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT)) continue;
        for (size_t i = 0; i < count; ++i) {
            CaptiveNavigationPoint p = set ? points.set_b[i] : points.set_a[i];
            if (live[i].world_x == p.x && live[i].world_y == p.y) ++matched;
            CaptiveNavigationPointMetadata meta = set ? points.metadata_b[i] : points.metadata_a[i];
            if (live[i].marker_type == meta.type && live[i].marker_x == meta.marker_x &&
                live[i].marker_y == meta.marker_y && live[i].marker_flags == meta.flags)
                ++metadata_matches;
            if (projected_live[i].visible) ++visible_count;
        }
        printf("Native set %c coordinates match=%zu/%zu live visible=%zu\n",
               set ? 'B' : 'A', matched, count, visible_count);
        if (getenv("CAPTIVE_NATIVE_STYLE_DIAGNOSTICS"))
            printf("Native set %c metadata match=%zu/%zu\n", set ? 'B' : 'A', metadata_matches, count);
    }
    uint8_t *module = NULL;
    size_t module_size = 0u;
    CaptiveCappoFlightStyle flight_style;
    bool ship_ready = captive_cappo_load_module_from_exe(exe, exe_size, &module, &module_size) &&
        captive_cappo_flight_style_from_module(module, module_size, &flight_style);
    free(module);
    /* The counter can advance after the VGA redraw. Compare both possible
     * marker phases, retaining the one that matches the captured frame best. */
    bool composed = false;
    size_t best_score = SIZE_MAX;
    for (unsigned phase = 0; phase < 2u; ++phase) {
        uint32_t candidate[DOS_VGA_FRAME_SIZE] = {0};
        hm.navigation.marker_enabled = phase != 0u;
        bool rendered = holamap_render_navigation_points(
            &hm, candidate, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
        if (!rendered) holamap_render(&hm, candidate, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
        if (ship_ready)
            holamap_render_flight_markers(&hm, &flight_style, NULL, candidate,
                                          DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
        size_t score = 0u;
        for (int y = CAPTIVE_NAVIGATION_FRAME_TOP; y < CAPTIVE_NAVIGATION_FRAME_TOP + 112; ++y)
            for (int x = CAPTIVE_NAVIGATION_FRAME_LEFT; x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144; ++x) {
                size_t at = (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
                if (candidate[at] != expected[at]) ++score;
            }
        if (score < best_score) {
            best_score = score;
            composed = rendered;
            memcpy(actual, candidate, sizeof(actual));
        }
    }
    printf("Native point composition=%s\n", composed ? "active" : "unsupported");
    size_t differences = 0, original_changes = 0, native_changes = 0, retained = 0;
    size_t missed = 0, extra = 0;
    size_t mismatch_colors[33][33] = {{0}};
    int white_min_x = 320, white_min_y = 200, white_max_x = -1, white_max_y = -1;
    size_t original_palette[32] = {0};
    CaptiveDosNavigationMapPoint all_points[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT +
                                          CAPTIVE_DOS_NAV_POINT_SET_A_COUNT];
    CaptiveDosNavigationScreenPoint old_origins[sizeof(all_points) / sizeof(all_points[0])];
    CaptiveDosNavigationScreenPoint new_origins[sizeof(all_points) / sizeof(all_points[0])];
    size_t origin_count = sizeof(all_points) / sizeof(all_points[0]);
    for (size_t i = 0; i < origin_count; ++i) {
        CaptiveNavigationPoint p = i < CAPTIVE_NAVIGATION_POINT_A_COUNT
            ? points.set_a[i] : points.set_b[i - CAPTIVE_NAVIGATION_POINT_A_COUNT];
        all_points[i] = (CaptiveDosNavigationMapPoint){.world_x = p.x, .world_y = p.y};
    }
    if (!captive_dos_navigation_points_project(all_points, origin_count, &opening_state,
            old_origins, origin_count) ||
        !captive_dos_navigation_points_project(all_points, origin_count, &state,
            new_origins, origin_count)) goto done;
    size_t old_distance[4] = {0}, new_distance[4] = {0};
    for (int y = CAPTIVE_NAVIGATION_FRAME_TOP; y < CAPTIVE_NAVIGATION_FRAME_TOP + 112; ++y)
        for (int x = CAPTIVE_NAVIGATION_FRAME_LEFT; x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144; ++x) {
            size_t i = (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
            uint32_t before = pl5_default_palette[opening[DOS_VGA_FRAME_OFFSET + i] & 31u];
            if (expected[i] != before) {
                ++original_changes;
                unsigned index = dump[DOS_VGA_FRAME_OFFSET + i] & 31u;
                ++original_palette[index];
                unsigned old_d = nearest_projected_origin(old_origins, origin_count, x - CAPTIVE_NAVIGATION_FRAME_LEFT, y - CAPTIVE_NAVIGATION_FRAME_TOP);
                unsigned new_d = nearest_projected_origin(new_origins, origin_count, x - CAPTIVE_NAVIGATION_FRAME_LEFT, y - CAPTIVE_NAVIGATION_FRAME_TOP);
                ++old_distance[old_d <= 4 ? 0 : old_d <= 8 ? 1 : old_d <= 16 ? 2 : 3];
                ++new_distance[new_d <= 4 ? 0 : new_d <= 8 ? 1 : new_d <= 16 ? 2 : 3];
            }
            if (actual[i] != before) ++native_changes;
            if (actual[i] != expected[i]) {
                /* The right edge of the opening artwork can remain in VGA
                 * during a zoom redraw. Report these pixels separately. */
                if (allow_retained_art && x >= CAPTIVE_NAVIGATION_FRAME_LEFT + 128 &&
                    expected[i] == before &&
                    (actual[i] == pl5_default_palette[16] ||
                     actual[i] == pl5_default_palette[20])) {
                    ++retained;
                    continue;
                }
                unsigned expected_index = dump[DOS_VGA_FRAME_OFFSET + i] & 31u;
                unsigned actual_index = 32u;
                for (unsigned c = 0; c < 32u; ++c)
                    if (actual[i] == pl5_default_palette[c]) {
                        actual_index = c;
                        break;
                    }
                ++mismatch_colors[expected_index][actual_index];
                if (getenv("CAPTIVE_NATIVE_STYLE_DIAGNOSTICS") && differences < 32u)
                    printf("Mismatch (%d,%d) expected=%u actual=%u\n",
                           x, y, expected_index, actual_index);
                if (expected_index == 16u && actual_index == 17u) {
                    if (x < white_min_x) white_min_x = x;
                    if (x > white_max_x) white_max_x = x;
                    if (y < white_min_y) white_min_y = y;
                    if (y > white_max_y) white_max_y = y;
                }
                ++differences;
                if (actual[i] == before) ++missed;
                if (expected[i] == before) ++extra;
            }
        }
    printf("Native scale-%u differences=%zu original changes=%zu native changes=%zu missed=%zu extra=%zu\n",
           state.scale, differences, original_changes, native_changes, missed, extra);
    if (retained) printf("Retained opening artwork pixels=%zu (full-frame parity unverified)\n", retained);
    printf("Changed VGA palette indices:");
    for (unsigned index = 0; index < 32; ++index)
        if (original_palette[index]) printf(" %u=%zu", index, original_palette[index]);
    putchar('\n');
    if (getenv("CAPTIVE_NATIVE_STYLE_DIAGNOSTICS")) {
        printf("Most frequent mismatches (expected/actual palette):");
        for (unsigned rank = 0; rank < 6u; ++rank) {
            size_t best = 0u;
            unsigned expected_index = 0u, actual_index = 0u;
            for (unsigned e = 0; e < 32u; ++e)
                for (unsigned a = 0; a <= 32u; ++a)
                    if (mismatch_colors[e][a] > best) {
                        best = mismatch_colors[e][a];
                        expected_index = e;
                        actual_index = a;
                    }
            if (!best) break;
            printf(" %u/%u=%zu", expected_index, actual_index, best);
            mismatch_colors[expected_index][actual_index] = 0u;
        }
        putchar('\n');
        if (white_max_x >= 0)
            printf("Black/white mismatch bounds=(%d,%d)-(%d,%d)\n",
                   white_min_x, white_min_y, white_max_x, white_max_y);
    }
    printf("Changed pixel distance to origins (<=4/8/16/>16): old=%zu/%zu/%zu/%zu new=%zu/%zu/%zu/%zu\n",
           old_distance[0], old_distance[1], old_distance[2], old_distance[3],
           new_distance[0], new_distance[1], new_distance[2], new_distance[3]);
    result = differences ? 1 : 0;
done:
    free(rgba);
    free(dump);
    free(opening);
    free(exe);
    return result;
}

int main(int argc, char **argv) {
    if (argc == 7 && strcmp(argv[1], "--ship-outline") == 0) {
        size_t size = 0u, module_size = 0u;
        uint8_t *exe = read_file(argv[2], &size), *module = NULL;
        CaptiveCappoFlightStyle style;
        bool ok = exe && captive_cappo_load_module_from_exe(exe, size, &module, &module_size) &&
                  captive_cappo_flight_style_from_module(module, module_size, &style) &&
                  style.outline_valid;
        unsigned long scale = strtoul(argv[3], NULL, 0);
        if (!ok || scale > 8u) { free(module); free(exe); return 1; }
        Holamap hm;
        holamap_init(&hm, 0u);
        hm.navigation.scale = (uint16_t)scale;
        hm.ship_world_x_16_16 = (uint32_t)(uint16_t)strtol(argv[4], NULL, 0) << 16u;
        hm.ship_world_y_16_16 = (uint32_t)(uint16_t)strtol(argv[5], NULL, 0) << 16u;
        hm.ship_heading = (uint16_t)strtoul(argv[6], NULL, 0);
        static uint32_t pixels[DOS_VGA_FRAME_SIZE];
        holamap_render_flight_markers(&hm, &style, NULL, pixels,
                                      DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
        for (int y = 0; y < 112; ++y)
            for (int x = 0; x < 144; ++x)
                if (pixels[(y + CAPTIVE_NAVIGATION_FRAME_TOP) * DOS_VGA_FRAME_WIDTH +
                           x + CAPTIVE_NAVIGATION_FRAME_LEFT] == pl5_default_palette[31])
                    printf("%d %d\n", x, y);
        free(module); free(exe);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--label-info") == 0) {
        size_t size = 0u;
        uint8_t *exe = read_file(argv[2], &size);
        CaptiveCappoFixedLabel labels[2];
        bool ok = exe && captive_cappo_scale4_label_from_exe(exe, size, &labels[0]) &&
                  captive_cappo_scale5_label_from_exe(exe, size, &labels[1]);
        free(exe);
        if (!ok) return 1;
        for (size_t i = 0; i < 2u; ++i) {
            printf("%d %d %u %u %u ", labels[i].offset_x, labels[i].offset_y,
                   (unsigned)labels[i].advance_16_16, labels[i].palette_index,
                   (unsigned)labels[i].square);
            for (size_t j = 0; j < sizeof(labels[i].text) && labels[i].text[j]; ++j)
                printf("%02x", (unsigned)(unsigned char)labels[i].text[j]);
            putchar('\n');
        }
        return 0;
    }
    if (argc == 5 && (strcmp(argv[1], "--native-frame") == 0 ||
                      strcmp(argv[1], "--native-frame-retained") == 0))
        return check_native_frame(argv[2], argv[3], argv[4],
                                  strcmp(argv[1], "--native-frame-retained") == 0);
    if (argc == 4 &&
        (strcmp(argv[1], "--callback-frame") == 0 ||
         strcmp(argv[1], "--scale3-frame") == 0)) {
        size_t exe_size = 0u, memory_size = 0u;
        uint8_t *exe = read_file(argv[2], &exe_size);
        uint8_t *memory = read_file(argv[3], &memory_size);
        uint32_t expected[DOS_VGA_FRAME_SIZE];
        uint32_t actual[DOS_VGA_FRAME_SIZE];
        CaptiveDosNavigationState state;
        CaptiveDosNavigationCallbacks callbacks_a, callbacks_b;
        CaptiveDosNavigationRelativePoint vectors[8];
        uint16_t symmetric[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT];
        uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                                   [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT];
        uint8_t masks[8];
        int result = 1;
        if (!exe || !memory ||
            !captive_cappo_navigation_render_data_from_exe(
                exe, exe_size, &callbacks_a, &callbacks_b, masks, vectors,
                symmetric, symmetric_patterns) ||
            memory_size != DOS_VGA_MEMORY_SIZE ||
            !captive_dos_navigation_decode(memory, memory_size, 0x1663u,
                                           &state) ||
            (strcmp(argv[1], "--scale3-frame") == 0 && state.scale != 3u) ||
            !dos_vga_reference_decode(memory, memory_size, expected,
                                      DOS_VGA_FRAME_SIZE)) {
            fprintf(stderr, "CAPPO inputs or runtime callback state are invalid\n");
            goto scale3_cleanup;
        }
        memcpy(actual, expected, sizeof(actual));
        if (!holamap_render_cappo_points(
                memory, memory_size, 0x1663u, 0x0824u, actual,
                DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT)) {
            fprintf(stderr, "CAPPO callback compositor rejected scale %u\n",
                    state.scale);
            goto scale3_cleanup;
        }
        size_t differences = 0u;
        int first_x = -1, first_y = -1;
        size_t shown = 0u;
        bool reported_draw_state = false;
        for (int y = CAPTIVE_NAVIGATION_FRAME_TOP; y < CAPTIVE_NAVIGATION_FRAME_TOP + 112; ++y) {
            for (int x = CAPTIVE_NAVIGATION_FRAME_LEFT; x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144; ++x) {
                size_t at = (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
                if (actual[at] == expected[at]) continue;
                if (first_x < 0) { first_x = x; first_y = y; }
                if (shown < 12u) {
                    fprintf(stderr,
                            "  (%d,%d) composed=%08x CAPPO=%08x\n", x, y,
                            actual[at], expected[at]);
                    ++shown;
                }
                if (!reported_draw_state) {
                    size_t data_base = 0x1663U * 16U;
                    size_t code_base = 0x0824U * 16U;
                    uint8_t source_color =
                        memory[data_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET];
                    size_t color_at = code_base + 0x10ADU + source_color;
                    fprintf(stderr,
                            "  draw state: CS:000A=%02x C440=%02x color-map=%02x C442=%02x C444=%02x%02x\n",
                            memory[code_base + 0x000AU], source_color,
                            color_at < memory_size ? memory[color_at] : 0U,
                            memory[data_base + 0xC442U],
                            memory[data_base + 0xC445U],
                            memory[data_base + 0xC444U]);
                    reported_draw_state = true;
                }
                ++differences;
            }
        }
        if (differences == 0u) {
            printf("Scale-%u CAPPO callbacks match the same-run VGA map window\n",
                   state.scale);
            result = 0;
        } else {
            fprintf(stderr,
                    "scale-%u CAPPO callbacks differ at %zu map-window pixels; first at (%d,%d)\n",
                    state.scale, differences, first_x, first_y);
        }
scale3_cleanup:
        free(memory);
        free(exe);
        return result;
    }
    if (argc != 6) {
        fprintf(stderr,
                "usage: %s --callback-frame LOCAL_CAPPO.EXE MEMDUMP.BIN\n"
                "       %s --scale3-frame LOCAL_CAPPO.EXE MEMDUMP.BIN\n"
                "       %s LOCAL_CAPPO.EXE OPENING_DUMP PAN_DUMP REFERENCE_PNG DS_HEX\n",
                argv[0], argv[0],
                argv[0]);
        return 2;
    }

    char *end = NULL;
    unsigned long ds_value = strtoul(argv[5], &end, 16);
    if (!end || *end != '\0' || ds_value > 0xFFFFul) {
        fprintf(stderr, "DS must be a 16-bit hexadecimal segment\n");
        return 2;
    }
    uint16_t ds = (uint16_t)ds_value;

    size_t exe_size = 0u, opening_size = 0u, pan_size = 0u;
    uint8_t *exe = read_file(argv[1], &exe_size);
    uint8_t *opening = read_file(argv[2], &opening_size);
    uint8_t *panned = read_file(argv[3], &pan_size);
    int reference_width = 0, reference_height = 0;
    uint8_t *opening_rgba = load_png_file(argv[4], &reference_width,
                                          &reference_height);
    uint16_t seed = 0u;
    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    CaptiveNavigationPointSets points;
    CaptiveDosNavigationState opening_view, panned_view;
    uint32_t *opening_pixels = NULL, *expected = NULL, *actual = NULL;
    int result = 1;

    if (!exe || !opening || !panned ||
        opening_size != DOS_VGA_MEMORY_SIZE ||
        pan_size != DOS_VGA_MEMORY_SIZE ||
        reference_width != DOS_VGA_FRAME_WIDTH ||
        reference_height != DOS_VGA_FRAME_HEIGHT || !opening_rgba ||
        !captive_cappo_navigation_data_from_exe(
            exe, exe_size, &seed, displacements) ||
        !captive_navigation_points_generate(seed, displacements, &points) ||
        !captive_dos_navigation_decode(opening, opening_size, ds,
                                       &opening_view) ||
        !captive_dos_navigation_decode(panned, pan_size, ds, &panned_view) ||
        !accepted_single_pan(&opening_view, &panned_view)) {
        fprintf(stderr,
                "could not authenticate the local CAPPO inputs or one scale-8 pan\n");
        goto cleanup;
    }

    opening_pixels = (uint32_t *)malloc(
        DOS_VGA_FRAME_SIZE * sizeof(*opening_pixels));
    expected = (uint32_t *)malloc(DOS_VGA_FRAME_SIZE * sizeof(*expected));
    actual = (uint32_t *)malloc(DOS_VGA_FRAME_SIZE * sizeof(*actual));
    if (!opening_pixels || !expected || !actual || !opening_rgba ||
        !dos_vga_reference_decode(panned, pan_size, expected,
                                  DOS_VGA_FRAME_SIZE)) {
        fprintf(stderr, "could not decode the opening reference or CAPPO VGA frame\n");
        goto cleanup;
    }
    size_t reference_differences = 0u;
    bool same_session = getenv("CAPTIVE_PAN_SAME_SESSION") != NULL;
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        uint8_t *pixel = opening_rgba + i * 4u;
        uint32_t live_color = pl5_default_palette[opening[DOS_VGA_FRAME_OFFSET + i] & 31u];
        uint32_t reference_color = ((uint32_t)pixel[3] << 24) |
                                   ((uint32_t)pixel[0] << 16) |
                                   ((uint32_t)pixel[1] << 8) | pixel[2];
        if (reference_color != live_color) ++reference_differences;
        if (same_session) {
            pixel[0] = (uint8_t)(live_color >> 16);
            pixel[1] = (uint8_t)(live_color >> 8);
            pixel[2] = (uint8_t)live_color;
            pixel[3] = 0xFFu;
        }
        opening_pixels[i] = ((uint32_t)pixel[3] << 24) |
                            ((uint32_t)pixel[0] << 16) |
                            ((uint32_t)pixel[1] << 8) | pixel[2];
    }
    printf("Opening reference differs from live VGA at %zu pixels%s\n",
           reference_differences, same_session ? " (using live opening frame)" : "");
    size_t ds_base = 0x1663u * 16u, cs_base = 0x0824u * 16u;
    printf("Live draw state: mode=%u color=%02x mapped=%02x\n",
           panned[cs_base + 0x000Au], panned[ds_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET],
           panned[cs_base + 0x10ADu + panned[ds_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET]]);
    if (same_session) report_map_translation(opening, panned);

    CaptiveDosNavigationMapPoint map_points[
        CAPTIVE_NAVIGATION_POINT_A_COUNT];
    CaptiveDosNavigationScreenPoint projected_points[
        CAPTIVE_NAVIGATION_POINT_A_COUNT];
    size_t visible_points = 0u, colored_source_points = 0u;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        map_points[i] = (CaptiveDosNavigationMapPoint){
            .world_x = points.set_a[i].x,
            .world_y = points.set_a[i].y,
            .marker_type = 0u,
        };
    if (!captive_dos_navigation_points_project(
            map_points, CAPTIVE_NAVIGATION_POINT_A_COUNT, &opening_view,
            projected_points, CAPTIVE_NAVIGATION_POINT_A_COUNT)) {
        fprintf(stderr, "could not project the authenticated point set\n");
        goto cleanup;
    }
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        const CaptiveDosNavigationScreenPoint *point = &projected_points[i];
        if (!point->visible || point->x >= 144u || point->y >= 112u) continue;
        ++visible_points;
        uint32_t pixel = opening_pixels[
            ((size_t)point->y + CAPTIVE_NAVIGATION_FRAME_TOP) * DOS_VGA_FRAME_WIDTH +
            (size_t)point->x + CAPTIVE_NAVIGATION_FRAME_LEFT];
        if ((pixel & 0x00FFFFFFu) != 0u) ++colored_source_points;
    }

    Holamap hm;
    holamap_init(&hm, seed);
    holamap_set_reference_frame(&hm, opening_rgba,
                                DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    static CaptiveCappoNavigationLabels pan_labels;
    if (captive_cappo_navigation_labels_from_exe(exe, exe_size, &pan_labels))
        holamap_set_navigation_labels(&hm, &pan_labels);
    hm.navigation = panned_view;
    holamap_render(&hm, actual, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);

    size_t map_diff = 0u, outside_diff = 0u, native_changed = 0u;
    size_t original_map_change = 0u, original_outside_change = 0u;
    for (int y = 0; y < DOS_VGA_FRAME_HEIGHT; ++y) {
        for (int x = 0; x < DOS_VGA_FRAME_WIDTH; ++x) {
            size_t i = (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
            if (opening_pixels[i] != expected[i]) {
                if (x >= CAPTIVE_NAVIGATION_FRAME_LEFT && x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144 && y >= CAPTIVE_NAVIGATION_FRAME_TOP && y < CAPTIVE_NAVIGATION_FRAME_TOP + 112)
                    ++original_map_change;
                else
                    ++original_outside_change;
            }
            if (opening_pixels[i] != actual[i]) ++native_changed;
            if (actual[i] == expected[i]) continue;
            if (x >= CAPTIVE_NAVIGATION_FRAME_LEFT && x < CAPTIVE_NAVIGATION_FRAME_LEFT + 144 && y >= CAPTIVE_NAVIGATION_FRAME_TOP && y < CAPTIVE_NAVIGATION_FRAME_TOP + 112)
                ++map_diff;
            else
                ++outside_diff;
        }
    }
    printf("CAPPO scale-8 pan (%d,%d)->(%d,%d): visible opening points=%zu colored=%zu native changed pixels=%zu; original changed pixels map=%zu/outside=%zu; native differences map=%zu/outside=%zu\n",
           opening_view.x, opening_view.y, panned_view.x, panned_view.y,
           visible_points, colored_source_points, native_changed,
           original_map_change, original_outside_change,
           map_diff, outside_diff);
    if (map_diff == 0u) {
        puts("Native scale-8 holomap pan matches the same-session CAPPO map window");
        result = 0;
    } else {
        fprintf(stderr, "native scale-8 holomap pan differs from CAPPO\n");
    }

cleanup:
    free(actual);
    free(expected);
    free(opening_pixels);
    stbi_image_free(opening_rgba);
    free(exe);
    free(opening);
    free(panned);
    return result;
}
