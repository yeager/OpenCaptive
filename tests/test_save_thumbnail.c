#include "save_thumbnail.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *path = "opencaptive-thumbnail-test.sav";
    const char *temporary = "opencaptive-thumbnail-test.sav.thumb.tmp";
    const char payload[] = "save payload";
    uint32_t first[SAVE_THUMB_PIXELS], second[SAVE_THUMB_PIXELS];
    uint32_t result[SAVE_THUMB_PIXELS];
    for (size_t i = 0; i < SAVE_THUMB_PIXELS; ++i) {
        first[i] = 0xff000000u | (uint32_t)i;
        second[i] = 0xff100000u | (uint32_t)i;
    }
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(payload, 1, sizeof(payload), f) == sizeof(payload));
    assert(fclose(f) == 0);

    /* A busy temporary path must leave both files untouched. */
    f = fopen(temporary, "wb");
    assert(f && fputc('X', f) == 'X' && fclose(f) == 0);
    assert(!save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    f = fopen(temporary, "rb");
    assert(f && fgetc(f) == 'X' && fclose(f) == 0);
    assert(remove(temporary) == 0);
    f = fopen(path, "rb");
    char actual[sizeof(payload)];
    assert(f && fread(actual, 1, sizeof(actual), f) == sizeof(actual));
    assert(memcmp(actual, payload, sizeof(payload)) == 0 && fgetc(f) == EOF);
    assert(fclose(f) == 0);

    assert(save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    assert(save_read_thumbnail(path, result));
    assert(memcmp(first, result, sizeof(first)) == 0);
    assert(save_game_write_thumbnail(path, second, SAVE_THUMB_W, SAVE_THUMB_H));
    assert(save_read_thumbnail(path, result));
    assert(memcmp(second, result, sizeof(second)) == 0);
    f = fopen(path, "rb");
    assert(f && fread(actual, 1, sizeof(actual), f) == sizeof(actual));
    assert(memcmp(actual, payload, sizeof(payload)) == 0);
    assert(fseek(f, 0, SEEK_END) == 0);
    assert(ftell(f) == (long)(sizeof(payload) + 4 + SAVE_THUMB_PIXELS * 4));
    assert(fclose(f) == 0 && remove(path) == 0);
    return 0;
}
