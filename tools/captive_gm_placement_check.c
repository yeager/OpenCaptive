#include "captive_cappo_navigation_data.h"
#include "captive_gm_spawn_placement.h"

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

int main(int argc, char **argv) {
    uint16_t args[6];
    if (argc != 8) goto usage;
    for (size_t i = 0; i < 6u; ++i)
        if (!word_argument(argv[i + 2u], &args[i])) goto usage;
    if (args[4] >= 4u) goto usage;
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
    CaptiveGmSpawnGroup groups[512];
    size_t count = 0u, written = 0u, rejected = 0u, special = 0u;
    ok = captive_gm_spawn_groups_decode(work, groups, 512u, &count);
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xFF, sizeof(slots));
    slots.cursor = 0u;
    uint16_t random_word = args[5];
    for (size_t i = 0; ok && i < count; ++i) {
        CaptiveCappoSpawnInstanceResult instances[512];
        CaptiveCappoPlacementWrites writes;
        if (groups[i].instance_count > 512u) { ok = false; break; }
        ok = captive_gm_spawn_place_group(module, module_size, work, &groups[i],
            (uint8_t)args[4], &random_word, 0u, &slots, instances, 512u, &writes);
        if (!ok) break;
        written += writes.written;
        rejected += writes.rejected;
        for (size_t j = 0; j < groups[i].instance_count; ++j)
            if (instances[j].special_path) ++special;
    }
    if (ok) printf("groups=%zu written=%zu full-ring=%zu special=%zu\n",
                   count, written, rejected, special);
    else fprintf(stderr, "Could not resolve the generated placement groups\n");
    free(module);
    free(work);
    return ok ? 0 : 1;

usage:
    fprintf(stderr, "usage: %s CAPPO.EXE AX BX CX DX DIRECTION RANDOM_WORD\n", argv[0]);
    return 2;
}
