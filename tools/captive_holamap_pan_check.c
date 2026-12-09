#include "captive_cappo_navigation_data.h"
#include "captive_dos_map.h"
#include "captive_navigation_points.h"
#include "dos_vga_reference.h"
#include "holamap.h"
#include "png_loader.h"
#include "stb_image.h"

#include <stdio.h>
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

int main(int argc, char **argv) {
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
        for (int y = 35; y < 147; ++y) {
            for (int x = 3; x < 147; ++x) {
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
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        const uint8_t *pixel = opening_rgba + i * 4u;
        opening_pixels[i] = ((uint32_t)pixel[3] << 24) |
                            ((uint32_t)pixel[0] << 16) |
                            ((uint32_t)pixel[1] << 8) | pixel[2];
    }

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
            ((size_t)point->y + 35u) * DOS_VGA_FRAME_WIDTH +
            (size_t)point->x + 3u];
        if ((pixel & 0x00FFFFFFu) != 0u) ++colored_source_points;
    }

    Holamap hm;
    holamap_init(&hm, seed);
    holamap_set_reference_frame(&hm, opening_rgba,
                                DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    hm.navigation = panned_view;
    holamap_render(&hm, actual, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);

    size_t map_diff = 0u, outside_diff = 0u, native_changed = 0u;
    size_t original_map_change = 0u, original_outside_change = 0u;
    for (int y = 0; y < DOS_VGA_FRAME_HEIGHT; ++y) {
        for (int x = 0; x < DOS_VGA_FRAME_WIDTH; ++x) {
            size_t i = (size_t)y * DOS_VGA_FRAME_WIDTH + (size_t)x;
            if (opening_pixels[i] != expected[i]) {
                if (x >= 3 && x < 147 && y >= 35 && y < 147)
                    ++original_map_change;
                else
                    ++original_outside_change;
            }
            if (opening_pixels[i] != actual[i]) ++native_changed;
            if (actual[i] == expected[i]) continue;
            if (x >= 3 && x < 147 && y >= 35 && y < 147)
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
