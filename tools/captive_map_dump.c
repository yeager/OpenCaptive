#include "captive_dos_map.h"
#include "captive_dos_descriptor.h"
#include "captive_gm_generator.h"
#include "captive_iris.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool read_file(const char *path, uint8_t *buffer, size_t size) {
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size != (off_t)size) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = fread(buffer, 1, size, file) == size;
    fclose(file);
    return ok;
}

static bool parse_word(const char *text, int base, uint16_t *value) {
    char *end = NULL;
    errno = 0;
    unsigned long number = strtoul(text, &end, base);
    if (errno || !end || end == text || *end || number > UINT16_MAX)
        return false;
    *value = (uint16_t)number;
    return true;
}

static int compare_gm_map(int argc, char **argv) {
    uint16_t ds, words[4];
    if (argc != 8 || !parse_word(argv[3], 16, &ds)) {
        fprintf(stderr, "usage: %s --compare-gm DUMP DS-hex AX BX CX DX\n", argv[0]);
        return 2;
    }
    for (int i = 0; i < 4; ++i)
        if (!parse_word(argv[4 + i], 0, &words[i])) {
            fprintf(stderr, "GM parameters must be 16-bit integers\n");
            return 2;
        }
    const size_t base = (size_t)ds * 16u;
    const size_t memory_size = 0x100000u;
    uint8_t *memory = malloc(memory_size);
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!memory || !work || base + CAPTIVE_DOS_MAP_OFFSET + CAPTIVE_DOS_MAP_SIZE > memory_size ||
        !read_file(argv[2], memory, memory_size)) {
        fprintf(stderr, "could not read bounded CAPPO map\n");
        free(memory);
        free(work);
        return 1;
    }
    captive_gm_generate(work, words[0], words[1], words[2], words[3]);
    size_t low_matches = 0u, exact_matches = 0u;
    size_t marker_added = 0u, marker_removed = 0u;
    for (size_t i = 0; i < CAPTIVE_DOS_MAP_SIZE; ++i) {
        uint8_t actual = memory[base + CAPTIVE_DOS_MAP_OFFSET + i];
        uint8_t generated = work->b[CAPTIVE_GM_OUTPUT_MAP + i];
        low_matches += (actual & 0x7Fu) == (generated & 0x7Fu);
        exact_matches += actual == generated;
        marker_added += !(generated & 0x80u) && (actual & 0x80u);
        marker_removed += (generated & 0x80u) && !(actual & 0x80u);
    }
    unsigned x = memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] |
                 ((unsigned)memory[base + CAPTIVE_DOS_POSITION_X_OFFSET + 1u] << 8);
    unsigned y = memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] |
                 ((unsigned)memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET + 1u] << 8);
    printf("CAPPO/GM map comparison: low-seven-bit=%zu/%u exact=%zu/%u "
           "CAPPO position=(%u,%u) GM landing=(%u,%u)\n",
           low_matches, CAPTIVE_DOS_MAP_SIZE, exact_matches, CAPTIVE_DOS_MAP_SIZE,
           x, y, (unsigned)captive_gm_wget(work, 0x306Cu),
           (unsigned)captive_gm_wget(work, 0x306Eu));
    printf("CAPPO/GM marker differences: added=%zu removed=%zu\n",
           marker_added, marker_removed);
    free(memory);
    free(work);
    return low_matches == CAPTIVE_DOS_MAP_SIZE ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--compare-gm") == 0)
        return compare_gm_map(argc, argv);
    bool raw_window = argc == 4 &&
        strcmp(argv[1], "--raw-window") == 0;
    bool snapshot = argc == 4 &&
        strcmp(argv[1], "--dungeon-snapshot-at") == 0;
    bool relocated_handoff = argc == 4 &&
        strcmp(argv[1], "--dungeon-handoff-at") == 0;
    bool dungeon_handoff = relocated_handoff || (argc == 3 &&
        strcmp(argv[1], "--dungeon-handoff") == 0);
    if ((!dungeon_handoff && !raw_window && !snapshot && (argc < 2 || argc > 4)) ||
        (dungeon_handoff && argc != 3 && !relocated_handoff)) {
        fprintf(stderr, "usage: %s MEMDUMP.BIN [DS-segment-hex] "
                "[source-bank-segment-hex]\n"
                "       %s --raw-window MEMDUMP.BIN DS-segment-hex\n"
                "       %s --dungeon-snapshot-at MEMDUMP.BIN DS-segment-hex\n"
                "       %s --dungeon-handoff MEMDUMP.BIN\n"
                "       %s --dungeon-handoff-at MEMDUMP.BIN DS-segment-hex\n",
                argv[0], argv[0], argv[0], argv[0], argv[0]);
        return 2;
    }
    uint16_t ds = 0x0E3F;
    if (raw_window || snapshot || relocated_handoff || (!dungeon_handoff && argc >= 3)) {
        char *end = NULL;
        const char *segment = raw_window || snapshot || relocated_handoff ? argv[3] : argv[2];
        unsigned long value = strtoul(segment, &end, 16);
        if (!end || *end || value > 0xFFFFUL) {
            fprintf(stderr, "invalid DS segment: %s\n", segment);
            return 2;
        }
        ds = (uint16_t)value;
    }
    uint16_t source_bank_segment = 0x0824;
    if (!dungeon_handoff && !raw_window && !snapshot && argc >= 4) {
        char *end = NULL;
        unsigned long value = strtoul(argv[3], &end, 16);
        if (!end || *end || value > 0xFFFFUL) {
            fprintf(stderr, "invalid source-bank segment: %s\n", argv[3]);
            return 2;
        }
        source_bank_segment = (uint16_t)value;
    }

    uint8_t *memory = malloc(0x100000u);
    if (!memory) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    const char *dump_path = dungeon_handoff || raw_window || snapshot ? argv[2] : argv[1];
    if (!read_file(dump_path, memory, 0x100000u)) {
        fprintf(stderr, "could not read complete 1 MiB dump %s: %s\n",
                dump_path, errno ? strerror(errno) : "short file");
        free(memory);
        return 1;
    }

    CaptiveDosMapState state;
    CaptiveDosGmParams params;
    bool map_valid = snapshot
        ? captive_dos_dungeon_snapshot_decode(memory, 0x100000u, ds, &state)
        : dungeon_handoff
        ? captive_dos_dungeon_handoff_decode_at(memory, 0x100000u, ds,
                                                &state, &params)
        : captive_dos_map_decode(memory, 0x100000u, ds, &state);
    unsigned iris_records = 0u;
    if (map_valid && dungeon_handoff) {
        CaptiveGmWork *work = malloc(sizeof(*work));
        if (!work) {
            free(memory);
            return 1;
        }
        captive_gm_generate(work, params.ax, params.bx, params.cx, params.dx);
        size_t position = (size_t)state.player_y * CAPTIVE_DOS_MAP_WIDTH +
                          state.player_x;
        bool landing = (state.cells[position] & 0x7Fu) == 0x2Eu;
        map_valid = landing
            ? captive_gm_wget(work, 0x306Cu) == state.player_x &&
              captive_gm_wget(work, 0x306Eu) == state.player_y
            : captive_gm_wget(work, 0x0020u) == state.player_x;
        for (size_t i = 0; map_valid && i < CAPTIVE_DOS_MAP_SIZE; ++i) {
            uint8_t actual = state.cells[i];
            uint8_t expected = work->b[CAPTIVE_GM_OUTPUT_MAP + i];
            map_valid = (actual & 0x7Fu) == (expected & 0x7Fu);
        }
        free(work);
        for (unsigned i = 0; map_valid && i < CAPTIVE_DOS_IRIS_RECORD_COUNT; ++i) {
            uint16_t pos, record;
            if (!captive_dos_iris_record_read(memory, 0x100000u, ds, i,
                                               &pos, &record)) {
                map_valid = false;
                break;
            }
            if (!pos && !record) continue;
            unsigned x = pos & 255u, y = pos >> 8u;
            if (x >= CAPTIVE_DOS_MAP_WIDTH || y >= CAPTIVE_DOS_MAP_HEIGHT) continue;
            unsigned kind = state.cells[y * CAPTIVE_DOS_MAP_WIDTH + x] & 0x6Fu;
            if (kind != 0x42u && kind != 0x44u) continue;
            MapCell cell = {0};
            map_valid = captive_iris_restore_record(&cell, record,
                (state.cells[y * CAPTIVE_DOS_MAP_WIDTH + x] & 0x10u) != 0u);
            ++iris_records;
        }
    }
    if (!map_valid) {
        if (dungeon_handoff)
            fprintf(stderr, "dump does not contain a dungeon handoff at DS:%04X\n",
                    ds);
        else
            fprintf(stderr, "dump does not contain a valid CAPPO map at DS:%04X\n",
                    ds);
        free(memory);
        return 1;
    }
    if (raw_window) {
        if (state.player_x >= CAPTIVE_DOS_MAP_WIDTH ||
            state.player_y >= CAPTIVE_DOS_MAP_HEIGHT) {
            fprintf(stderr, "CAPPO coordinates are outside the 64x32 map\n");
            free(memory);
            return 1;
        }
        printf("DS:%04X player=(%u,%u) facing=%u\n", state.ds_segment,
               state.player_x, state.player_y, state.facing);
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                int x = (int)state.player_x + dx;
                int y = (int)state.player_y + dy;
                if (x < 0 || x >= CAPTIVE_DOS_MAP_WIDTH ||
                    y < 0 || y >= CAPTIVE_DOS_MAP_HEIGHT) {
                    fputs("..", stdout);
                } else {
                    printf("%02X", state.cells[y * CAPTIVE_DOS_MAP_WIDTH + x]);
                }
                if (dx != 2) putchar(' ');
            }
            putchar('\n');
        }
        free(memory);
        return 0;
    }
    uint8_t current = state.cells[state.player_y * CAPTIVE_DOS_MAP_WIDTH +
                                   state.player_x];
    printf("DS:%04X player=(%u,%u) facing=%u raw=%02X\n", state.ds_segment,
           state.player_x, state.player_y, state.facing, current);
    if (dungeon_handoff)
        printf("GM handoff ax=%u bx=%u cx=%u dx=%u iris-records=%u\n",
               params.ax, params.bx, params.cx, params.dx, iris_records);
    if (dungeon_handoff || snapshot) {
        free(memory);
        return 0;
    }
    CaptiveDosViewWindow window;
    if (captive_dos_view_window_build(&state, &window)) {
        puts("CAPPO raw 5x5 window:");
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x) {
                if (window.outside[y][x]) fputs("..", stdout);
                else printf("%02X", window.raw[y][x]);
                if (x != 4) putchar(' ');
            }
            putchar('\n');
        }
        puts("CAPPO dispatch handlers:");
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x) {
                if (window.outside[y][x]) fputs("------", stdout);
                else printf("%04X", captive_dos_cell_route_address(window.raw[y][x]));
                if (x != 4) putchar(' ');
            }
            putchar('\n');
        }
        puts("CAPPO draw-order records:");
        for (size_t i = 0; i < CAPTIVE_DOS_DISPATCH_RECORD_COUNT; ++i) {
            CaptiveDosDispatchRecord record;
            int x = 0, y = 0;
            if (!captive_dos_dispatch_record_read(
                    memory, 0x100000u, ds, i, &record))
                break;
            if (!captive_dos_dispatch_window_xy(record.window_index, &x, &y)) {
                printf("%02zu index=%02X invalid-window-index\n", i,
                       record.window_index);
                continue;
            }
            uint8_t raw = window.raw[y][x];
            uint16_t handler = (record.byte_at_5 & 0x08U)
                ? captive_dos_cell_route_address(raw)
                : captive_dos_cell_route_normal_address(raw);
            printf("%02zu index=%02X cell=%02X flags=%02X handler=%04X "
                   "w0=%04X w2=%04X b4=%02X b6=%02X\n", i,
                   record.window_index, raw, record.byte_at_5, handler,
                   record.word_at_0, record.word_at_2, record.byte_at_4,
                   record.byte_at_6);
            CaptiveDosDescriptorOperands operands;
            if (captive_dos_dispatch_descriptor_operands(
                    memory, 0x100000u, ds, &record, raw, &operands) &&
                operands.descriptor_count != 0) {
                printf("   descriptor-operands:");
                for (uint8_t n = 0; n < operands.descriptor_count; ++n)
                    printf(" %04X", operands.descriptor_id[n]);
                puts(" (handler-preconditions-pass)");
                for (uint8_t n = 0; n < operands.descriptor_count; ++n) {
                    CaptiveDosDescriptor descriptor;
                    if (!captive_dos_descriptor_read(
                            memory, 0x100000u, ds, source_bank_segment,
                            operands.descriptor_id[n], &descriptor)) {
                        printf("   descriptor %04X: unavailable\n",
                               operands.descriptor_id[n]);
                        continue;
                    }
                    const char *sentinel =
                        descriptor.width_bytes == 0 || descriptor.height == 0
                        ? "sentinel/non-drawable" : "drawable-record";
                    printf("   descriptor %04X: src=%04X dst=%04X "
                           "size=%ux%u flags=%02X bank=%u %s\n",
                           operands.descriptor_id[n], descriptor.source_offset,
                           descriptor.destination_offset,
                           descriptor.width_bytes, descriptor.height,
                           descriptor.flags, descriptor.source_bank, sentinel);
                }
            }
            uint16_t helper_id = 0;
            CaptiveDos1c90Result guard = captive_dos_1c90_operand(
                memory, 0x100000u, ds, &window, &record, raw, &helper_id);
            printf("   1C90-helper: %s",
                   guard == CAPTIVE_DOS_1C90_PASS ? "would-draw" :
                   guard == CAPTIVE_DOS_1C90_FAIL ? "no-draw" : "unknown");
            if (guard == CAPTIVE_DOS_1C90_PASS) printf(" descriptor=%04X", helper_id);
            putchar('\n');
        }
    }
    for (int y = 0; y < CAPTIVE_DOS_MAP_HEIGHT; ++y) {
        printf("%02d ", y);
        for (int x = 0; x < CAPTIVE_DOS_MAP_WIDTH; ++x)
            printf("%02X", state.cells[y * CAPTIVE_DOS_MAP_WIDTH + x]);
        putchar('\n');
    }
    free(memory);
    return 0;
}
