#include "custom_features.h"
#include "save_file_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define REPLAY_MAGIC 0x4F435250 /* "OCRP" */
#define REPLAY_VERSION 1

static bool write_u32_le(FILE *fp, uint32_t value) {
    uint8_t bytes[4] = {
        (uint8_t)value, (uint8_t)(value >> 8),
        (uint8_t)(value >> 16), (uint8_t)(value >> 24)
    };
    return fp && fwrite(bytes, 1, sizeof(bytes), fp) == sizeof(bytes);
}

static bool read_u32_le(FILE *fp, uint32_t *value) {
    uint8_t bytes[4];
    if (!fp || !value || fread(bytes, 1, sizeof(bytes), fp) != sizeof(bytes))
        return false;
    *value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    return true;
}

void replay_init(ReplaySystem *rs) {
    if (!rs) return;
    memset(rs, 0, sizeof(*rs));
}

void replay_record_input(ReplaySystem *rs, uint32_t tick, uint8_t action, uint8_t param) {
    if (!rs) return;
    if (!rs->recording) return;
    if (rs->count >= REPLAY_MAX_INPUTS) {
        rs->overflowed = true;
        return;
    }
    rs->inputs[rs->count].tick = tick;
    rs->inputs[rs->count].action = action;
    rs->inputs[rs->count].param = param;
    rs->count++;
}

bool replay_save(const ReplaySystem *rs, const char *path) {
    if (!rs || !path || rs->overflowed ||
        rs->count < 0 || rs->count > REPLAY_MAX_INPUTS) return false;
    for (int i = 1; i < rs->count; i++) {
        if (rs->inputs[i].tick < rs->inputs[i - 1].tick) return false;
    }
    size_t path_length = strlen(path);
    if (path_length > SIZE_MAX - 16u) return false;
    char *temporary_path = malloc(path_length + 16u);
    if (!temporary_path) return false;
    FILE *fp = NULL;
    for (unsigned attempt = 0u; attempt < 128u; ++attempt) {
        snprintf(temporary_path, path_length + 16u, "%s.tmp.%u", path, attempt);
        fp = fopen(temporary_path, "wbx");
        if (fp || errno != EEXIST) break;
    }
    if (!fp) {
        free(temporary_path);
        return false;
    }

    uint32_t count = (uint32_t)rs->count;

    if (!write_u32_le(fp, REPLAY_MAGIC) ||
        !write_u32_le(fp, REPLAY_VERSION) ||
        !write_u32_le(fp, rs->seed) ||
        !write_u32_le(fp, count)) {
        fclose(fp);
        remove(temporary_path);
        free(temporary_path);
        return false;
    }

    for (int i = 0; i < rs->count; i++) {
        if (!write_u32_le(fp, rs->inputs[i].tick) ||
            fwrite(&rs->inputs[i].action, 1, 1, fp) != 1 ||
            fwrite(&rs->inputs[i].param, 1, 1, fp) != 1) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
    }

    bool synced = save_file_sync(fp);
    if (fclose(fp) != 0 || !synced) {
        remove(temporary_path);
        free(temporary_path);
        return false;
    }
    bool ok = save_replace_file(temporary_path, path);
    if (!ok) remove(temporary_path);
    free(temporary_path);
    return ok;
}

bool replay_load(ReplaySystem *destination, const char *path) {
    if (!destination || !path) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    /* Stage the complete input on the heap so failed loads leave the current
     * session unchanged and small platform thread stacks remain sufficient. */
    ReplaySystem *restored = calloc(1u, sizeof(*restored));
    uint32_t magic, version, seed, count;
    bool ok = restored && read_u32_le(fp, &magic) && magic == REPLAY_MAGIC &&
        read_u32_le(fp, &version) && version == REPLAY_VERSION &&
        read_u32_le(fp, &seed) && read_u32_le(fp, &count) &&
        count <= REPLAY_MAX_INPUTS;
    if (ok) {
        long payload_start = ftell(fp);
        ok = payload_start >= 0 && fseek(fp, 0, SEEK_END) == 0;
        long file_end = ok ? ftell(fp) : -1;
        long long expected = (long long)payload_start + (long long)count * 6LL;
        ok = ok && file_end >= 0 && (long long)file_end == expected &&
            fseek(fp, payload_start, SEEK_SET) == 0;
    }
    if (ok) {
        restored->count = (int)count;
        restored->seed = seed;
        restored->playing = true;
        for (int i = 0; ok && i < restored->count; ++i) {
            ReplayInput *input = &restored->inputs[i];
            ok = read_u32_le(fp, &input->tick) &&
                fread(&input->action, 1, 1, fp) == 1 &&
                fread(&input->param, 1, 1, fp) == 1 &&
                (i == 0 || input->tick >= restored->inputs[i - 1].tick);
        }
    }
    if (fclose(fp) != 0) ok = false;
    if (ok) *destination = *restored;
    free(restored);
    return ok;
}

const ReplayInput *replay_next(ReplaySystem *rs, uint32_t tick) {
    if (!rs || !rs->playing || rs->playback_pos < 0 ||
        rs->count < 0 || rs->count > REPLAY_MAX_INPUTS ||
        rs->playback_pos >= rs->count) return NULL;
    if (rs->inputs[rs->playback_pos].tick <= tick) {
        return &rs->inputs[rs->playback_pos++];
    }
    return NULL;
}
