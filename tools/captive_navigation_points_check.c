#include "captive_dos_map.h"
#include "captive_navigation_points.h"

#include <stdio.h>
#include <stdlib.h>

#define DOS_MEMORY_SIZE 0x100000u
#define CAPPO_NAV_B_DISPLACEMENTS_OFFSET 0xC80Au

static uint16_t read_word(const uint8_t *memory, size_t offset) {
    return (uint16_t)(memory[offset] | ((uint16_t)memory[offset + 1u] << 8));
}

static int16_t signed_word(uint16_t value) {
    return value < 0x8000u ? (int16_t)value
                           : (int16_t)((int32_t)value - 0x10000);
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: %s MEMDUMP.BIN [navigation-DS-hex]\n", argv[0]);
        return 2;
    }
    char *end = NULL;
    unsigned long segment = argc == 3 ? strtoul(argv[2], &end, 16) : 0x1663ul;
    if ((argc == 3 && (!end || *end != '\0')) || segment > 0xFFFFul) {
        fprintf(stderr, "navigation DS must be a 16-bit hexadecimal segment\n");
        return 2;
    }

    FILE *file = fopen(argv[1], "rb");
    if (!file) {
        perror("could not open CAPPO memory dump");
        return 1;
    }
    uint8_t *memory = (uint8_t *)malloc(DOS_MEMORY_SIZE);
    if (!memory) {
        fclose(file);
        fprintf(stderr, "could not allocate DOS memory image\n");
        return 1;
    }
    size_t read_count = fread(memory, 1, DOS_MEMORY_SIZE, file);
    int extra = fgetc(file);
    fclose(file);
    if (read_count != DOS_MEMORY_SIZE || extra != EOF) {
        fprintf(stderr, "CAPPO memory dump must be exactly 1 MiB\n");
        free(memory);
        return 1;
    }

    size_t base = (size_t)segment * 16u;
    if (base > DOS_MEMORY_SIZE ||
        CAPPO_NAV_B_DISPLACEMENTS_OFFSET > DOS_MEMORY_SIZE - base ||
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT * 4u >
            DOS_MEMORY_SIZE - base - CAPPO_NAV_B_DISPLACEMENTS_OFFSET) {
        fprintf(stderr, "navigation DS is outside the memory dump\n");
        free(memory);
        return 1;
    }
    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT; ++i) {
        size_t at = base + CAPPO_NAV_B_DISPLACEMENTS_OFFSET + i * 4u;
        if (at + 4u > DOS_MEMORY_SIZE) {
            fprintf(stderr, "navigation DS is outside the memory dump\n");
            free(memory);
            return 1;
        }
        displacements[i] = (CaptiveNavigationPoint){
            signed_word(read_word(memory, at)),
            signed_word(read_word(memory, at + 2u)),
        };
    }

    CaptiveNavigationPointSets generated;
    uint16_t seed = read_word(memory, base + CAPTIVE_DOS_NAV_TRACKING_OFFSET);
    if (!captive_navigation_points_generate(seed, displacements, &generated)) {
        fprintf(stderr, "could not generate CAPPO navigation point sets\n");
        free(memory);
        return 1;
    }

    size_t reserved_at = base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET - 4u;
    bool reserved_matches = generated.reserved_valid &&
        generated.reserved.x == signed_word(read_word(memory, reserved_at)) &&
        generated.reserved.y == signed_word(read_word(memory, reserved_at + 2u));
    printf("CAPPO reserved navigation point: %s\n", reserved_matches ? "match" : "mismatch");
    size_t a_matches = 0, b_matches = 0;
    size_t metadata_matches = 0;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        size_t at = base + CAPTIVE_DOS_NAV_POINT_SET_A_OFFSET + i * 4u;
        if (generated.set_a[i].x == signed_word(read_word(memory, at)) &&
            generated.set_a[i].y == signed_word(read_word(memory, at + 2u)))
            ++a_matches;
        size_t metadata_at = base + CAPTIVE_DOS_NAV_POINT_SET_A_METADATA_OFFSET +
                             i * 4u;
        CaptiveNavigationPointMetadata *metadata = &generated.metadata_a[i];
        if (metadata->marker_x == memory[metadata_at] &&
            metadata->marker_y == memory[metadata_at + 1u] &&
            metadata->flags == memory[metadata_at + 2u] &&
            metadata->type == memory[metadata_at + 3u])
            ++metadata_matches;
    }
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
        size_t at = base + CAPTIVE_DOS_NAV_POINT_SET_B_OFFSET + i * 4u;
        if (generated.set_b[i].x == signed_word(read_word(memory, at)) &&
            generated.set_b[i].y == signed_word(read_word(memory, at + 2u)))
            ++b_matches;
        size_t metadata_at = base + CAPTIVE_DOS_NAV_POINT_SET_B_METADATA_OFFSET +
                             i * 4u;
        CaptiveNavigationPointMetadata *metadata = &generated.metadata_b[i];
        if (metadata->marker_x == memory[metadata_at] &&
            metadata->marker_y == memory[metadata_at + 1u] &&
            metadata->flags == memory[metadata_at + 2u] &&
            metadata->type == memory[metadata_at + 3u])
            ++metadata_matches;
    }

    printf("CAPPO navigation point generation: A=%zu/%u, B=%zu/%u\n",
           a_matches, CAPTIVE_NAVIGATION_POINT_A_COUNT,
           b_matches, CAPTIVE_NAVIGATION_POINT_B_COUNT);
    printf("CAPPO navigation marker metadata generation: %zu/%u\n",
           metadata_matches,
           CAPTIVE_NAVIGATION_POINT_A_COUNT +
               CAPTIVE_NAVIGATION_POINT_B_COUNT);
    free(memory);
    return reserved_matches && a_matches == CAPTIVE_NAVIGATION_POINT_A_COUNT &&
                   b_matches == CAPTIVE_NAVIGATION_POINT_B_COUNT &&
                   metadata_matches == CAPTIVE_NAVIGATION_POINT_A_COUNT +
                                           CAPTIVE_NAVIGATION_POINT_B_COUNT
               ? 0
               : 1;
}
