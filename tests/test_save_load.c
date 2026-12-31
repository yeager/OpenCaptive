#include "save_load.h"
#include "save_format.h"
#include "save_checksum.h"
#include "save_file_sync.h"
#include "test_game_state_fixture.h"
#include "puzzle.h"
#include "captive_dos_map.h"
#include "captive_dos_map_load.h"
#include "captive_iris.h"
#include "captive_dungeon_bridge.h"
#include "captive_actor.h"
#include "combat.h"
#include "inventory.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#define test_process_id _getpid
#else
#include <signal.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#define test_process_id getpid
#endif

/* Separate concurrent CTest runs sharing a build directory. */
static char save_path[80];

/* Windows can briefly deny deletion after a file has been closed, for
 * example while a filesystem scanner has it open. Keep cleanup bounded. */
static int remove_test_temporary(const char *path) {
    int result = remove(path);
#ifdef _WIN32
    for (unsigned attempt = 0; result != 0 && errno == EACCES && attempt < 100; ++attempt) {
        Sleep(20);
        result = remove(path);
    }
#endif
    return result;
}

/* Convert a new save with no selected bank probe to the v24 layout. */
static void strip_bank_probe_view(unsigned char *bytes, size_t *length) {
    for (size_t i = 0; i + 477u <= *length; ++i) {
        if (!memcmp(bytes + i, "OST1", 4) && bytes[i + 4] == 27u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xddu && bytes[i + 7] == 1u) {
            assert(bytes[i + 476u] == 0u);
            bytes[i + 4] = 26u;
            bytes[i + 6] = 0xdcu;
            memmove(bytes + i + 476u, bytes + i + 477u, *length - i - 477u);
            --*length;
            break;
        }
    }
    for (size_t i = 0; i + 476u <= *length; ++i) {
        if (!memcmp(bytes + i, "OST1", 4) && bytes[i + 4] == 26u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xdcu && bytes[i + 7] == 1u) {
            bytes[i + 4] = 25u;
            bytes[i + 6] = 0xdbu;
            memmove(bytes + i + 475u, bytes + i + 476u, *length - i - 476u);
            --*length;
            break;
        }
    }
    for (size_t i = 0; i + 475u <= *length; ++i) {
        if (!memcmp(bytes + i, "OST1", 4) && bytes[i + 4] == 25u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xdb && bytes[i + 7] == 1u) {
            assert(bytes[i + 474u] == 0u);
            bytes[i + 4] = 24u;
            bytes[i + 6] = 0xdau;
            memmove(bytes + i + 474u, bytes + i + 475u, *length - i - 475u);
            --*length;
            return;
        }
    }
}

/* Historical fixtures retain the v16 state extension without record flags. */
static void strip_step_flags(unsigned char *bytes, size_t *length) {
    strip_bank_probe_view(bytes, length);
    for (size_t i = 0; i + 474u <= *length; ++i) {
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 24u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xDAu && bytes[i + 7] == 1u) {
            bytes[i + 4] = 21u;
            bytes[i + 6] = 0xD7u;
            memmove(bytes + i + 471u, bytes + i + 474u, *length - i - 474u);
            *length -= 3u;
            break;
        }
    }
    for (size_t i = 0; i + 471u <= *length; ++i) {
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 21u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xD7u && bytes[i + 7] == 1u) {
            bytes[i + 4] = 20u;
            bytes[i + 6] = 0xD4u;
            memmove(bytes + i + 468u, bytes + i + 471u, *length - i - 471u);
            *length -= 3u;
            break;
        }
    }
    for (size_t i = 0; i + 468u <= *length; ++i) {
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 20u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xD4u && bytes[i + 7] == 1u) {
            bytes[i + 4] = 19u;
            bytes[i + 6] = 0xD3u;
            memmove(bytes + i + 467u, bytes + i + 468u, *length - i - 468u);
            --*length;
            break;
        }
    }
    for (size_t i = 0; i + 467u <= *length; ++i) {
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 19u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xD3u && bytes[i + 7] == 1u) {
            bytes[i + 4] = 17u;
            bytes[i + 6] = 0xCFu;
            memmove(bytes + i + 463u, bytes + i + 467u, *length - i - 467u);
            *length -= 4u;
            break;
        }
    }
    size_t found = *length;
    for (size_t i = 0; i + 455u <= *length; ++i)
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 16u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xC7u && bytes[i + 7] == 1u)
            return;
    for (size_t i = 0; i + 463u <= *length; ++i) {
        if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] == 17u &&
            bytes[i + 5] == 0u && bytes[i + 6] == 0xCFu && bytes[i + 7] == 1u) {
            assert(found == *length);
            found = i;
        }
    }
    if (found == *length) {
        /* A fixture may already have been downgraded further. */
        for (size_t i = 0; i + 8u <= *length; ++i)
            if (memcmp(bytes + i, "OST1", 4) == 0 && bytes[i + 4] <= 16u) return;
        assert(false);
    }
    bytes[found + 4u] = 16u;
    bytes[found + 6u] = 0xC7u;
    memmove(bytes + found + 455u, bytes + found + 463u, *length - found - 463u);
    *length -= 8u;
}

/* Byte-editing compatibility tests use a v17 fixture. Write it through the
 * current serializer first, then remove the v18 checksum and change the
 * version so those tests still exercise the legacy reader. */
static bool save_game_v17_fixture(const GameState *state, const CreatureList *creatures,
                                  const PuzzleList *puzzles, const char *path) {
    if (!save_game(state, creatures, puzzles, path)) return false;
    FILE *f = fopen(path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length > 16 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0 && bytes[4] == 18 &&
           memcmp(bytes + length - 8, "CRC1", 4) == 0);
    bytes[4] = 17;
    size_t size = (size_t)length - 8u;
    strip_step_flags(bytes, &size);
    f = fopen(path, "wb");
    assert(f && fwrite(bytes, 1, size, f) == size &&
           fclose(f) == 0);
    free(bytes);
    return true;
}

static void test_current_save_integrity(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.gold = 10;
    uint8_t first = saved.captive_party_order[0];
    saved.captive_party_order[0] = saved.captive_party_order[2];
    saved.captive_party_order[2] = first;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 10);
    assert(memcmp(loaded.captive_party_order, saved.captive_party_order, 4) == 0);
    /* A changed gold value remains structurally valid. */
    FILE *f = fopen(save_path, "r+b");
    assert(f && fseek(f, 13 * 4, SEEK_SET) == 0 && fputc(11, f) == 11 && fclose(f) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 10);
    uint32_t pixel = 0xff123456u;
    assert(save_game_with_thumbnail(&saved, &creatures, &puzzles, save_path, &pixel, 1, 1));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(save_game_write_thumbnail(save_path, &pixel, 1, 1));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    f = fopen(save_path, "r+b");
    assert(f && fseek(f, 13 * 4, SEEK_SET) == 0 && fputc(11, f) == 11 && fclose(f) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    uint32_t preview[SAVE_THUMB_PIXELS];
    assert(!save_read_thumbnail(save_path, preview));
    assert(!save_game_write_thumbnail(save_path, &pixel, 1, 1));
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "r+b");
    size_t max_size = sizeof(GameState) + sizeof(CreatureList) + sizeof(PuzzleList) +
                      4u + SAVE_THUMB_PIXELS * 4u + 4096u;
    assert(f && fseek(f, (long)max_size, SEEK_SET) == 0 && fputc(0, f) == 0 && fclose(f) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_carried_floor_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    saved.mode = STATE_HOLAMAP;
    saved.droids[0].captive_components_valid = true;
    saved.captive_floor_component_count = 2u;
    saved.levels[0].cells[11][10].item_id = 13u;
    saved.captive_floor_components[0] = (CaptiveFloorComponent){10u, 11u, {0u, 91u, 0u, 0u}, true};
    saved.captive_floor_components[1] = (CaptiveFloorComponent){10u, 11u, {0u, 93u, 0u, 0u}, false};
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 4, SEEK_SET) == 0 &&
           fgetc(f) == SAVE_VERSION_CARRIED_FLOOR && fclose(f) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_floor_component_count == 2u);
    assert(loaded.captive_floor_components[0].raw[1] == 91u);
    assert(loaded.captive_floor_components[1].raw[1] == 93u);
    assert(loaded.levels[0].cells[11][10].item_id == 13u);
    saved.captive_floor_components[1].raw[2] = 1u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_floor_components[1].raw[2] == 1u);
    saved.droids[0].captive_carried_extra[22][1] = 91u;
    saved.droids[0].captive_carried_extra[22][3] = 42u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 4, SEEK_SET) == 0 && fgetc(f) == SAVE_VERSION_CARRIED_BANK && fclose(f) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.droids[0].captive_carried_extra[22][1] == 91u &&
           loaded.droids[0].captive_carried_extra[22][3] == 42u);
    saved.captive_floor_components[1].raw[1] = 114u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_native_components_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.droids[2].captive_components_valid = true;
    saved.droids[2].captive_disabled = true;
    saved.droids[2].captive_drop_resolved = true;
    saved.captive_floor_component_count = 1u;
    saved.captive_floor_components[0] = (CaptiveFloorComponent){10u, 11u, {0u, 3u, 0u, 42u}, true};
    saved.droids[2].captive_components[4][3] = 91u;
    saved.droids[2].captive_energy_fraction = 77u;
    saved.droids[2].energy = 48000;
    saved.droids[2].energy_max = 62720;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 4, SEEK_SET) == 0 &&
           fgetc(f) == SAVE_VERSION_DROP_MARKS && fclose(f) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.droids[2].captive_components_valid);
    assert(loaded.droids[2].captive_disabled);
    assert(loaded.droids[2].captive_drop_resolved);
    assert(loaded.captive_floor_component_count == 1u);
    assert(loaded.captive_floor_components[0].restore_mark);
    assert(memcmp(loaded.captive_floor_components[0].raw,
                  saved.captive_floor_components[0].raw, 4u) == 0);
    assert(loaded.droids[2].captive_energy_fraction == 77u);
    assert(loaded.droids[2].energy == 48000);
    assert(loaded.droids[2].energy_max == 62720);
    assert(memcmp(loaded.droids[2].captive_components,
                  saved.droids[2].captive_components,
                  sizeof(saved.droids[2].captive_components)) == 0);
    assert(!loaded.droids[0].captive_components_valid);
    uint32_t pixel = 0xff123456u;
    assert(save_game_write_thumbnail(save_path, &pixel, 1, 1));
    f = fopen(save_path, "r+b");
    assert(f && fseek(f, 13 * 4, SEEK_SET) == 0 && fputc(42, f) == 42 &&
           fclose(f) == 0);
    assert(!save_game_write_thumbnail(save_path, &pixel, 1, 1));
}

static void test_damaged_optional_preview(void) {
    static GameState saved, loaded;
    static CreatureList creatures, loaded_creatures;
    static PuzzleList puzzles, loaded_puzzles;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.gold = 42;
    uint32_t pixel = 0xff123456u;
    static uint32_t preview[SAVE_THUMB_PIXELS];
    assert(save_game_with_thumbnail(&saved, &creatures, &puzzles, save_path, &pixel, 1, 1));
    FILE *f = fopen(save_path, "r+b");
    const long preview_size = 4L + SAVE_THUMB_PIXELS * 4L;
    assert(f && fseek(f, -preview_size, SEEK_END) == 0);
    assert(fputc('X', f) == 'X' && fclose(f) == 0);
    /* The preview is unusable, but the verified gameplay payload survives. */
    assert(!save_read_thumbnail(save_path, preview));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 42 && loaded.mode == STATE_HOLAMAP);
    assert(save_game_is_captive(save_path));
    CaptiveSaveSummary summary = {0};
    assert(save_game_captive_summary(save_path, &summary));
    assert(summary.mission == saved.mission && summary.mode == STATE_HOLAMAP &&
           !summary.has_dungeon);
    CaptiveSaveSummary unchanged = summary;
    assert(!save_game_captive_summary("missing-save-for-summary-test", &summary));
    assert(summary.mission == unchanged.mission && summary.mode == unchanged.mode &&
           summary.has_dungeon == unchanged.has_dungeon);
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long original_size = ftell(f);
    assert(original_size > preview_size && fclose(f) == 0);
    pixel = 0xffabcdefu;
    assert(save_game_write_thumbnail(save_path, &pixel, 1, 1));
    assert(save_read_thumbnail(save_path, preview) && preview[0] == pixel);
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0 && ftell(f) == original_size && fclose(f) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    /* A damaged payload must still fail even with a full-size preview. */
    f = fopen(save_path, "r+b");
    assert(f && fseek(f, 13 * 4, SEEK_SET) == 0);
    assert(fputc(43, f) == 43 && fclose(f) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 42);
}


static void test_current_dungeon_checkpoint_damage(void) {
    static GameState saved, target, original;
    static CreatureList creatures, target_creatures, original_creatures;
    static PuzzleList puzzles, target_puzzles, original_puzzles;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    uint32_t pixel = 0xff123456u;
    assert(save_game_with_thumbnail(&saved, &creatures, &puzzles, save_path, &pixel, 1, 1));
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    long footer = length - (4L + SAVE_THUMB_PIXELS * 4L) - 8L;
    assert(footer > 1024 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0 && memcmp(bytes + footer, "CRC1", 4) == 0);
    test_game_state_init_with_droids(&target, GAME_CAPTIVE, 1);
    target.mission = 99;
    original = target;
    original_creatures = target_creatures;
    original_puzzles = target_puzzles;

    /* A damaged version field must not make a current checkpoint load as
     * an older format without its integrity check. */
    for (uint32_t version = 0u; version < SAVE_VERSION; ++version) {
        unsigned char saved_version[4];
        memcpy(saved_version, bytes + 4, sizeof(saved_version));
        bytes[4] = (unsigned char)version;
        bytes[5] = bytes[6] = bytes[7] = 0u;
        f = fopen(save_path, "wb");
        assert(f && fwrite(bytes, 1, (size_t)length, f) == (size_t)length && fclose(f) == 0);
        assert(!load_game(&target, &target_creatures, &target_puzzles, save_path));
        assert(memcmp(&target, &original, sizeof(target)) == 0);
        memcpy(bytes + 4, saved_version, sizeof(saved_version));
    }

    /* Exercise current-format payload and checksum corruption with a preview.
     * Each failed load must leave all three destinations untouched. */
    for (unsigned sample = 0; sample < 24u; ++sample) {
        size_t offset = sample < 16u ? 8u + (size_t)(footer - 9) * sample / 15u
                                     : (size_t)footer + (sample - 16u);
        bytes[offset] ^= 0x80u;
        f = fopen(save_path, "wb");
        assert(f && fwrite(bytes, 1, (size_t)length, f) == (size_t)length && fclose(f) == 0);
        assert(!load_game(&target, &target_creatures, &target_puzzles, save_path));
        assert(memcmp(&target, &original, sizeof(target)) == 0);
        assert(memcmp(&target_creatures, &original_creatures, sizeof(target_creatures)) == 0);
        assert(memcmp(&target_puzzles, &original_puzzles, sizeof(target_puzzles)) == 0);
        bytes[offset] ^= 0x80u;
    }
    /* A damaged preview remains independent of the checkpoint payload. */
    bytes[length - 1] ^= 0x80u;
    f = fopen(save_path, "wb");
    assert(f && fwrite(bytes, 1, (size_t)length, f) == (size_t)length && fclose(f) == 0);
    assert(load_game(&target, &target_creatures, &target_puzzles, save_path));
    free(bytes);
}


#ifndef _WIN32
static void test_failed_write_preserves_checkpoint(void) {
    static GameState state;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&state, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&state, 1, 0, 0, 2, 0));
    assert(save_game(&state, &creatures, &puzzles, save_path));
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length > 1024 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *original = malloc((size_t)length);
    unsigned char *actual = malloc((size_t)length);
    assert(original && actual && fread(original, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        struct rlimit limit = {1024, 1024};
        if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || setrlimit(RLIMIT_FSIZE, &limit) != 0)
            _exit(2);
        state.gold++;
        _exit(save_game(&state, &creatures, &puzzles, save_path) ? 1 : 0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    f = fopen(save_path, "rb");
    assert(f && fread(actual, 1, (size_t)length, f) == (size_t)length &&
           fgetc(f) == EOF && fclose(f) == 0);
    assert(memcmp(original, actual, (size_t)length) == 0);
    free(actual);
    free(original);
}
#endif

/* Build old-format fixtures from a current save without the iris index byte
 * appended to each cell in version 17. */
static void strip_iris_indices(unsigned char *bytes, size_t *length) {
    if (bytes[4] == 18) {
        assert(*length >= 8u && memcmp(bytes + *length - 8u, "CRC1", 4) == 0);
        *length -= 8u;
        bytes[4] = 17;
    }
    strip_step_flags(bytes, length);
    const size_t start = 88u + 4u * 72u;
    const size_t count = (size_t)bytes[40] * MAP_WIDTH * MAP_HEIGHT;
    assert(bytes[4] == 17 && *length >= start + count * 9u);
    for (size_t i = 0; i < count; ++i)
        memmove(bytes + start + i * 8u, bytes + start + i * 9u, 8u);
    memmove(bytes + start + count * 8u, bytes + start + count * 9u,
            *length - start - count * 9u);
    *length -= count;
    bytes[4] = 16;
}

static void downgrade_current_save(unsigned char version) {
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length > 0 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0);
    size_t size = (size_t)length;
    strip_iris_indices(bytes, &size);
    bytes[4] = version;
    f = fopen(save_path, "wb");
    assert(f && fwrite(bytes, 1, size, f) == size && fclose(f) == 0);
    free(bytes);
}

static void test_save_preserves_other_writers_temporary_file(void) {
    static GameState state, loaded;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    char busy[80];
    test_game_state_init_with_droids(&state, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&state, 1, 0, 0, 2, 0));
    assert(save_game(&state, &creatures, &puzzles, save_path));
    int previous_gold = state.gold;
    ++state.gold;
    /* A crash can leave many temporary files behind. None may be replaced. */
    for (unsigned i = 0; i < 128u; ++i) {
        snprintf(busy, sizeof(busy), "%s.tmp.%u", save_path, i);
        FILE *f = fopen(busy, "wbx");
        assert(f && fputc('X', f) == 'X' && fclose(f) == 0);
    }
    snprintf(busy, sizeof(busy), "%s.tmp.%lu.0", save_path, save_process_id());
    FILE *foreign = fopen(busy, "wbx");
    assert(foreign && fputc('Y', foreign) == 'Y' && fclose(foreign) == 0);
    assert(save_game(&state, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &creatures, &puzzles, save_path));
    assert(loaded.gold == previous_gold + 1);
    foreign = fopen(busy, "rb");
    assert(foreign && fgetc(foreign) == 'Y' && fclose(foreign) == 0);
    assert(remove_test_temporary(busy) == 0);
    /* A freed ordinary name remains usable. */
    snprintf(busy, sizeof(busy), "%s.tmp.%u", save_path, 127u);
    assert(remove_test_temporary(busy) == 0);
    assert(save_game(&state, &creatures, &puzzles, save_path));
    assert(save_game_is_captive_dungeon(save_path));
    CaptiveSaveSummary summary = {0};
    assert(save_game_captive_summary(save_path, &summary));
    assert(summary.has_dungeon && summary.mission == state.mission &&
           summary.level == state.current_level && summary.party_x == state.party_x &&
           summary.party_y == state.party_y);
    for (unsigned i = 0; i < 128u; ++i) {
        if (i == 127u) continue;
        snprintf(busy, sizeof(busy), "%s.tmp.%u", save_path, i);
        FILE *f = fopen(busy, "rb");
        assert(f && fgetc(f) == 'X' && fgetc(f) == EOF && fclose(f) == 0);
        assert(remove_test_temporary(busy) == 0);
    }
}

#ifndef _WIN32
/* A failed write must leave the previous checkpoint and foreign temporary
 * files untouched. Use an isolated directory and a child-only file limit. */
static void test_atomic_game_save_failure(void) {
    char directory[] = "opencaptive-save-failure-XXXXXX";
    assert(mkdtemp(directory));
    char path[160], temporary[180];
    assert(snprintf(path, sizeof(path), "%s/checkpoint.sav", directory) > 0);
    static GameState state, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&state, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&state, 1, 0, 0, 2, 0));
    assert(save_game(&state, &creatures, &puzzles, path));
    /* A slot name occupied by another kind of filesystem object must survive
     * a failed save, including a symlink to a valid checkpoint. */
    char special[160];
    struct stat info;
    snprintf(special, sizeof(special), "%s/pipe.sav", directory);
    assert(mkfifo(special, 0600) == 0);
    assert(!save_game(&state, &creatures, &puzzles, special));
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, special));
    CaptiveSaveSummary summary;
    uint32_t preview[SAVE_THUMB_PIXELS];
    assert(!save_game_captive_summary(special, &summary));
    assert(!save_read_thumbnail(special, preview));
    assert(!save_game_write_thumbnail(special, preview, 1, 1));
    assert(lstat(special, &info) == 0 && S_ISFIFO(info.st_mode));
    assert(unlink(special) == 0);
    snprintf(special, sizeof(special), "%s/link.sav", directory);
    assert(symlink("checkpoint.sav", special) == 0);
    assert(!save_game(&state, &creatures, &puzzles, special));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, special));
    assert(save_game_captive_summary(special, &summary));
    assert(lstat(special, &info) == 0 && S_ISLNK(info.st_mode));
    assert(unlink(special) == 0);
    Direction original_direction = state.party_dir;
    state.party_dir = DIR_EAST;
    if (original_direction == DIR_EAST) state.party_dir = DIR_WEST;

    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        struct rlimit limit = {1024, 1024};
        if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || setrlimit(RLIMIT_FSIZE, &limit) != 0)
            _exit(2);
        bool saved = save_game(&state, &creatures, &puzzles, path);
        _exit(saved ? 1 : errno == EFBIG ? 0 : 3);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, path));
    assert(loaded.party_dir == original_direction);
    snprintf(temporary, sizeof(temporary), "%s.tmp.0", path);
    assert(access(temporary, F_OK) != 0);

    /* A stale temporary file belongs to another writer and is preserved. */
    FILE *busy = fopen(temporary, "wbx");
    assert(busy && fputc('X', busy) == 'X' && fclose(busy) == 0);
    assert(save_game(&state, &creatures, &puzzles, path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, path));
    assert(loaded.party_dir == state.party_dir);
    for (unsigned i = 1u; i < 128u; ++i) {
        snprintf(temporary, sizeof(temporary), "%s.tmp.%u", path, i);
        busy = fopen(temporary, "wbx");
        assert(busy && fputc('X', busy) == 'X' && fclose(busy) == 0);
    }
    state.party_dir = original_direction;
    assert(save_game(&state, &creatures, &puzzles, path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, path));
    assert(loaded.party_dir == original_direction);
    for (unsigned i = 0u; i < 128u; ++i) {
        snprintf(temporary, sizeof(temporary), "%s.tmp.%u", path, i);
        busy = fopen(temporary, "rb");
        assert(busy && fgetc(busy) == 'X' && fclose(busy) == 0);
        assert(remove(temporary) == 0);
    }
    assert(remove(path) == 0 && rmdir(directory) == 0);
}
#endif

static void test_atomic_save_thumbnail(void) {
    static GameState state, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    static uint32_t frame[160 * 100], preview[SAVE_THUMB_PIXELS];
    for (unsigned i = 0; i < 160u * 100u; ++i) frame[i] = 0xff000000u | i;
    test_game_state_init_with_droids(&state, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&state, 1, 0, 0, 2, 0));
    assert(save_game_with_thumbnail(&state, &creatures, &puzzles, save_path, frame, 160, 100));
    assert(save_read_thumbnail(save_path, preview));
    for (unsigned y = 0; y < SAVE_THUMB_H; ++y)
        for (unsigned x = 0; x < SAVE_THUMB_W; ++x)
            assert(preview[y * SAVE_THUMB_W + x] == frame[(y * 2u) * 160u + x * 2u]);
    assert(!save_game_with_thumbnail(&state, &creatures, &puzzles, save_path, frame, 0, 100));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(save_read_thumbnail(save_path, preview) && preview[1] == frame[2]);
}

static void test_round_trip(void) {
    static GameState saved, loaded;
    static CreatureList saved_creatures, loaded_creatures;
    static PuzzleList saved_puzzles, loaded_puzzles;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.base_id = 3;
    game_state_new_mission(&saved, 17);
    saved.party_x = 11;
    saved.party_y = 7;
    saved.party_dir = DIR_EAST;
    saved.current_level = 0;
    saved.selected_droid = 2;
    saved.tick = 12345;
    saved.move_cooldown = 7u;
    saved.captive_discovery_mask = 0x001Fu;
    saved.captive_ship_x_16_16 = 0xFDFF8DE0u;
    saved.captive_ship_y_16_16 = 0xED418000u;
    saved.captive_ship_heading = 0x0042u;
    saved.gold = 777;
    saved.droids[2].hp = 37;
    saved.droids[0].character_values[0] = 21;
    saved.droids[0].character_values[1] = 34;
    saved.droids[0].character_values[2] = 55;
    saved.droids[0].chip_installed = true;
    saved.droids[0].items[8] = ITEM_ID_PROBE_CLIPBOARD_0;
    saved.droids[0].items[9] = ITEM_ID_PROBE_CLIPBOARD_1;
    saved.droids[0].shield = 58; /* SHIELD MK1 from the project item table */
    saved.droids[0].shield_hp = 123;
    saved.droids[0].status = STATUS_POISON | STATUS_STUN;
    saved.droids[0].poison_timer = 7;
    saved.droids[0].stun_timer = 3;
    saved.score = 123456;
    saved.secondary_obj_type = 2;
    saved.secondary_obj_done = 1;
    saved.secondary_obj_param = 777;
    memcpy(saved.droids[0].name, "CAPTIVE-DROID-01234", 19);
    saved.droids[0].name[19] = '\0';
    saved.levels[0].cells[7][11].type = CELL_FLOOR;
    saved.levels[0].cells[7][12].type = CELL_FLOOR;
    saved.levels[0].cells[7][12].item_id = 57;
    saved.levels[0].cells[7][13].item_id = ITEM_ID_PROBE_CLIPBOARD_1;
    saved.generators_destroyed = 1;
    saved_creatures.num_creatures = 1;
    saved_creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 0, .hp_max = 30,
        .x = 12, .y = 7, .level = 0, .active = false,
        .respawn_timer = 600, .status_attack = STATUS_POISON,
        .is_boss = true,
    };
    saved_puzzles.num_puzzles = 1;
    saved_puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_LEVER, .x = 9, .y = 7, .level = 0,
        .face = DIR_NORTH, .target_x = -1, .target_y = -1,
        .state = 1, .solution = 1, .solved = true,
    };
    saved.levels[0].cells[7][9].type = CELL_FLOOR;

    assert(save_game(&saved, &saved_creatures, &saved_puzzles, save_path));
    /* Version 18 is a fixed little-endian stream, not a dump of C structs.
     * Check the public header bytes so a future refactor cannot silently
     * reintroduce architecture-dependent saves. */
    FILE *encoded = fopen(save_path, "rb");
    assert(encoded != NULL);
    unsigned char header_prefix[16] = {0};
    assert(fread(header_prefix, 1, sizeof(header_prefix), encoded) == sizeof(header_prefix));
    assert(header_prefix[0] == 'V' && header_prefix[1] == 'S' &&
           header_prefix[2] == 'C' && header_prefix[3] == 'O');
    assert(header_prefix[4] == 18 && header_prefix[5] == 0 &&
           header_prefix[6] == 0 && header_prefix[7] == 0);
    assert(header_prefix[12] == 17 && header_prefix[13] == 0 &&
           header_prefix[14] == 0 && header_prefix[15] == 0);
    assert(fclose(encoded) == 0);
    memset(&loaded, 0, sizeof(loaded));
    static const char data_path[] = "/tmp/opencaptive-data";
    loaded.config.render_mode = CAPTIVE_RENDER_ENHANCED;
    loaded.config.scanlines = true;
    loaded.config.brightness = 73;
    loaded.config.data_path = data_path;
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.droids[0].chip_installed && !loaded.droids[1].chip_installed);
    assert(loaded.droids[0].items[8] == ITEM_ID_PROBE_CLIPBOARD_0);
    assert(loaded.droids[0].items[9] == ITEM_ID_PROBE_CLIPBOARD_1);
    assert(loaded.levels[0].cells[7][13].item_id == ITEM_ID_PROBE_CLIPBOARD_1);
    assert(memcmp(loaded.droids[0].character_values,
                  saved.droids[0].character_values,
                  sizeof(saved.droids[0].character_values)) == 0);
    assert(loaded.mission == 17 && loaded.mission_seed == 179);
    assert(loaded.party_x == 11 && loaded.party_y == 7);
    assert(loaded.party_dir == DIR_EAST && loaded.selected_droid == 2);
    assert(loaded.tick == 12345 && loaded.droids[2].hp == 37);
    assert(loaded.move_cooldown == 7u);
    assert(loaded.captive_discovery_mask == saved.captive_discovery_mask);
    assert(loaded.captive_ship_x_16_16 == saved.captive_ship_x_16_16);
    assert(loaded.captive_ship_y_16_16 == saved.captive_ship_y_16_16);
    assert(loaded.captive_ship_heading == saved.captive_ship_heading);
    for (int i = 0; i < 4; ++i)
        assert(loaded.droids[i].items[0] == ITEM_ID_DROID_CHIP);
    assert(loaded.droids[0].shield == 58 && loaded.droids[0].shield_hp == 123);
    assert(loaded.droids[0].status == (STATUS_POISON | STATUS_STUN));
    assert(loaded.droids[0].poison_timer == 7 && loaded.droids[0].stun_timer == 3);
    assert(loaded.score == 123456);
    assert(loaded.secondary_obj_type == 2 && loaded.secondary_obj_done);
    assert(loaded.secondary_obj_param == 777);
    assert(loaded.droids[0].name[sizeof(loaded.droids[0].name) - 1] == '\0');
    assert(strlen(loaded.droids[0].name) == 19);
    assert(strcmp(loaded.droids[0].name, "CAPTIVE-DROID-01234") == 0);
    assert(loaded.gold == 777);
    assert(loaded.levels[0].cells[7][12].type == CELL_FLOOR);
    assert(loaded.levels[0].cells[7][12].item_id == 57);
    assert(loaded.generators_destroyed == 1);
    assert(loaded_creatures.num_creatures == 1);
    assert(!loaded_creatures.creatures[0].active);
    assert(loaded_creatures.creatures[0].status_attack == STATUS_POISON);
    assert(loaded_creatures.creatures[0].is_boss);
    assert(loaded_puzzles.num_puzzles == 1);
    assert(loaded_puzzles.puzzles[0].solved);
    assert(loaded.levels[0].cells[7][9].ornament[DIR_NORTH] == ORNAMENT_PANEL);
    assert(loaded.config.render_mode == CAPTIVE_RENDER_ENHANCED);
    assert(loaded.config.scanlines);
    assert(loaded.config.brightness == 73);
    assert(loaded.config.data_path == data_path);
}

static void test_solved_lever_and_door_survive_round_trip(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 23);
    saved.current_level = 0;
    saved.party_x = 10;
    saved.party_y = 10;
    saved.levels[0].cells[10][10].type = CELL_FLOOR;
    saved.levels[0].cells[10][11].type = CELL_FLOOR;
    saved.levels[0].cells[10][12].type = CELL_DOOR_LOCKED;

    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_LEVER, .x = 11, .y = 10, .level = 0,
        .face = DIR_EAST, .target_x = 12, .target_y = 10,
        .solution = 1, .solved = false,
    };
    saved.levels[0].cells[10][11].ornament[DIR_EAST] = ORNAMENT_PANEL;

    assert(puzzle_interact(&puzzles, &saved, 11, 10, DIR_EAST));
    assert(puzzles.puzzles[0].solved);
    assert(saved.levels[0].cells[10][12].type == CELL_DOOR);
    assert(save_game(&saved, &creatures, &puzzles, save_path));

    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded_puzzles.num_puzzles == 1);
    assert(loaded_puzzles.puzzles[0].solved);
    assert(loaded_puzzles.puzzles[0].target_x == 12);
    assert(loaded_puzzles.puzzles[0].target_y == 10);
    assert(loaded.levels[0].cells[10][12].type == CELL_DOOR);
    assert(loaded.levels[0].cells[10][11].ornament[DIR_EAST] == ORNAMENT_PANEL);
}

static void test_captive_door_interaction_round_trip(void) {
    static GameState saved, loaded;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    for (unsigned variant = 0; variant < 8; ++variant) {
        unsigned dir = variant & 3u;
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
        if (variant & 4u) {
            CaptiveGmWork *work = malloc(sizeof(*work));
            CaptiveCappoPlacementSlots slots;
            assert(work && captive_cappo_placement_reset(&slots, 0u));
            captive_gm_generate(work, 0u, 0u, 2u, 0u);
            assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
                (CaptiveSpawnClock){0}, &slots, 0u, 0u));
            saved.captive_runtime_active = 1u;
            saved.captive_runtime.landing_record_used = 2u;
            saved.captive_runtime.passage_command = 0x1eu;
            free(work);
        }
        saved.party_x = saved.party_y = 10;
        saved.party_dir = (Direction)dir;
        MapCell *origin = &saved.levels[0].cells[10][10];
        origin->type = CELL_FLOOR;
        origin->gm_source_type = origin->gm_selector = UINT16_MAX;
        origin->captive_code = 0x20u;
        MapCell *door = &saved.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
        unsigned raw = (0u - dir) & 3u;
        door->type = CELL_DOOR;
        door->gm_source_type = (uint16_t)(((raw * 2u) << 8u) | 0x22u);
        door->gm_selector = 1u;
        door->captive_code = (uint8_t)(0x10u + raw);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        if (variant & 4u) {
            assert(loaded.captive_runtime.landing_record_used == 2u);
            assert(loaded.captive_runtime.passage_command == 0x1eu);
        }
        assert(game_state_captive_open_door(&loaded));
        /* Save while standing outside the opened door, then cross it. */
        assert(save_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(game_state_can_move_party(&loaded, dx[dir], dy[dir]));
        assert(game_state_move_party(&loaded, dx[dir], dy[dir]));
        assert(save_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(load_game(&saved, &creatures, &puzzles, save_path));
        door = &saved.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
        assert(door->type == CELL_FLOOR && door->captive_code == ((variant & 4u ? 0x14u : 0x10u) + raw));
        assert(game_state_can_move_party(&saved, -dx[dir], -dy[dir]));
    }
}

static void test_landing_record_save_at_generated_cell(void) {
    static GameState saved, loaded, candidate;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    CreatureList actors = {0}, restored_actors = {0};
    PuzzleList puzzles = {0}, restored_puzzles = {0};
    CaptiveGmWork *work = malloc(sizeof(*work));
    CaptiveCappoPlacementSlots slots;
    unsigned checked = 0u, movement_checked = 0u, migrated = 0u;
    assert(work && captive_cappo_placement_reset(&slots, 0u));
    for (unsigned seed = 0u; seed < 48u && checked < 8u; ++seed) {
        static const uint16_t ax_values[] = {0u, 1u, 4u};
        static const uint16_t bx_values[] = {0u, 1u, 15u, 150u};
        uint16_t ax = ax_values[seed % 3u], bx = bx_values[(seed / 3u) % 4u];
        uint16_t delta = (seed / 12u) & 1u ? 7u : 0u;
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        if (!game_state_new_captive_mission_with_gm_params(&saved, 1, ax, bx, 0u, delta)) continue;
        captive_gm_generate(work, ax, bx, 0u, delta);
        assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
            (CaptiveSpawnClock){0}, &slots, 0u, 0u));
        saved.captive_runtime_active = 1u;
        for (unsigned record = 0u; record < 2u; ++record) {
            uint16_t pos = captive_gm_wget(work, CAPTIVE_GM_LANDING_RECORDS + record * 2u);
            int x = pos & 255u, y = pos >> 8u;
            if (x >= MAP_WIDTH || y >= MAP_HEIGHT ||
                (saved.levels[0].cells[y][x].captive_code & 0x7fu) != 0x2eu) continue;
            for (unsigned dir = 0u; dir < 4u; ++dir) {
                int px = x - dx[dir], py = y - dy[dir];
                if (px < 0 || px >= MAP_WIDTH || py < 0 || py >= MAP_HEIGHT ||
                    saved.levels[0].cells[py][px].type != CELL_FLOOR) continue;
                candidate = saved;
                if ((candidate.levels[0].cells[py][px].captive_code & 0x80u) &&
                    (px != saved.party_x || py != saved.party_y)) {
                    /* A prior build could persist this marked floor as a wall. */
                    candidate.levels[0].cells[py][px].type = CELL_WALL;
                    assert(save_game(&candidate, &actors, &puzzles, save_path));
                    assert(load_game(&loaded, &restored_actors, &restored_puzzles, save_path));
                    assert(loaded.levels[0].cells[py][px].type == CELL_FLOOR &&
                           (loaded.levels[0].cells[py][px].flags & 0x80u));
                    ++migrated;
                    candidate = saved;
                }
                if (!movement_checked &&
                    (saved.levels[0].cells[py][px].captive_code & 0x7eu) == 0x20u) {
                    for (unsigned side = 0u; side < 4u && !movement_checked; ++side) {
                        int ox = px - dx[side], oy = py - dy[side];
                        if (ox < 0 || ox >= MAP_WIDTH || oy < 0 || oy >= MAP_HEIGHT) continue;
                        const MapCell *origin = &saved.levels[0].cells[oy][ox];
                        if (origin->type != CELL_FLOOR || (origin->flags & 0x80u) ||
                            (origin->captive_code & 0x7eu) != 0x20u) continue;
                        candidate = saved;
                        assert(game_state_relocate_party(&candidate, ox, oy));
                        MapCell *target = &candidate.levels[0].cells[py][px];
                        target->flags |= 0x80u;
                        assert(!game_state_can_move_party(&candidate, dx[side], dy[side]));
                        target->flags &= 0x7fu;
                        assert(game_state_can_move_party(&candidate, dx[side], dy[side]));
                        ++movement_checked;
                    }
                    candidate = saved;
                }
                /* Simulate the occupant leaving this generated floor cell. */
                candidate.levels[0].cells[py][px].flags &= 0x7fu;
                assert(game_state_relocate_party(&candidate, px, py));
                candidate.party_dir = (Direction)dir;
                candidate.captive_runtime.landing_record_used = (uint8_t)(1u << record);
                assert(save_game(&candidate, &actors, &puzzles, save_path));
                assert(load_game(&loaded, &restored_actors, &restored_puzzles, save_path));
                assert(loaded.party_x == px && loaded.party_y == py &&
                    loaded.party_dir == (Direction)dir &&
                    loaded.captive_runtime.landing_record_used == (1u << record));
                ++checked;
                break;
            }
        }
    }
    free(work);
    assert(checked > 0u && movement_checked > 0u && migrated > 0u);
}

static void test_captive_door_link_round_trip(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, restored_actors = {0};
    PuzzleList puzzles = {0}, restored_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    CaptiveGmWork *work = malloc(sizeof(*work));
    CaptiveCappoPlacementSlots slots;
    assert(work && captive_cappo_placement_reset(&slots, 0u));
    captive_gm_generate(work, 0u, 0u, 2u, 0u);
    assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
        (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    free(work);
    saved.captive_runtime_active = 1u;
    saved.party_x = saved.party_y = 10;
    saved.party_dir = DIR_EAST;
    MapCell *door = &saved.levels[0].cells[10][11];
    door->type = CELL_DOOR;
    door->gm_source_type = 0x0622u;
    door->gm_selector = 1u;
    door->captive_code = 0x13u;
    door->flags = 0u;
    unsigned tx = 0u, ty = 0u;
    bool found = false;
    for (unsigned y = 0; y < MAP_HEIGHT && !found; ++y)
        for (unsigned x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &saved.levels[0].cells[y][x];
            if (cell->type == CELL_WALL && cell->gm_source_type != UINT16_MAX &&
                (cell->captive_code & 0x7fu) != 0x20u) {
                tx = x; ty = y; found = true; break;
            }
        }
    assert(found);
    memset(saved.captive_runtime.door_links, 0xff, sizeof(saved.captive_runtime.door_links));
    uint8_t link[] = {11u, 10u, (uint8_t)tx, (uint8_t)ty};
    memcpy(saved.captive_runtime.door_links, link, sizeof(link));
    memcpy(saved.captive_runtime.door_links + 4u, link, sizeof(link));
    captive_step_records_init(&saved.captive_step_records);
    saved.captive_step_records.code_50[2].position = 0x0a0bu;
    assert(!game_state_can_enter_after_opening_door(&saved, 1, 0));
    assert(!game_state_captive_open_door(&saved));
    saved.captive_step_records.code_50[2].position = 0xffffu;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored_actors, &restored_puzzles, save_path));
    assert(game_state_captive_open_door(&loaded));
    assert(loaded.party_x == 10 && loaded.party_y == 10);
    assert(loaded.levels[0].cells[10][11].captive_code == 0x17u);
    assert(loaded.levels[0].cells[ty][tx].captive_code == 0x20u);
    assert(loaded.levels[0].cells[ty][tx].type == CELL_FLOOR);
    assert(loaded.captive_runtime.door_links[0] == 0xffu &&
           loaded.captive_runtime.door_links[1] == 0xffu);
    assert(memcmp(loaded.captive_runtime.door_links + 4u, link, sizeof(link)) == 0);
    assert(save_game(&loaded, &restored_actors, &restored_puzzles, save_path));
    assert(load_game(&saved, &actors, &puzzles, save_path));
    assert(saved.levels[0].cells[ty][tx].captive_code == 0x20u);
    assert(saved.captive_runtime.door_links[2] == tx &&
           saved.captive_runtime.door_links[3] == ty);
}

static void test_native_captive_landing_round_trip(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 2, 42, 2, 0));
    assert(saved.party_x == 25 && saved.party_y == 0);
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.party_x == 25 && loaded.party_y == 0 && loaded.party_dir == DIR_SOUTH);
    assert(loaded.levels[0].cells[0][25].type == CELL_FLOOR);
    assert(loaded.levels[0].cells[0][25].flags & 0x80u);
    assert(loaded.captive_gm_ax == 2 && loaded.captive_gm_bx == 42);
}

static void test_captive_holomap_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.mission_seed = 65535u;
    saved.captive_discovery_mask = 0x0201u;
    saved.captive_marked_count = 123u;
    saved.captive_gm_bx = 4321u;
    saved.captive_ship_x_16_16 = 0x12345678u;
    saved.captive_ship_y_16_16 = 0xabcdef01u;
    saved.captive_ship_heading = 0x1234u;
    saved.captive_view_valid = 1u;
    saved.captive_view_scale = 3u;
    saved.captive_view_x = 1234u;
    saved.captive_view_y = 4567u;
    saved.captive_view_symbols_valid = 1u;
    saved.captive_view_symbol_mode = 0xFFu;
    saved.captive_view_symbol_limit = 0x1Fu;
    saved.captive_view_focused_discovery = 10u;
    saved.captive_view_cursor_valid = 1u;
    saved.captive_view_cursor_x = 231u;
    saved.captive_view_cursor_y = 117u;
    /* Exercise the current writer as well as the historical fixture below. */
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mode == STATE_HOLAMAP && loaded.num_levels == 0);
    assert(loaded.mission_seed == saved.mission_seed);
    assert(loaded.captive_discovery_mask == saved.captive_discovery_mask);
    assert(loaded.captive_marked_count == saved.captive_marked_count);
    assert(loaded.captive_ship_x_16_16 == saved.captive_ship_x_16_16);
    assert(loaded.captive_ship_y_16_16 == saved.captive_ship_y_16_16);
    assert(loaded.captive_ship_heading == saved.captive_ship_heading);
    assert(loaded.captive_view_valid && loaded.captive_view_scale == 3u &&
           loaded.captive_view_x == 1234u && loaded.captive_view_y == 4567u);
    assert(loaded.captive_view_symbols_valid &&
           loaded.captive_view_symbol_mode == 0xFFu &&
           loaded.captive_view_symbol_limit == 0x1Fu &&
           loaded.captive_view_focused_discovery == 10u);
    assert(loaded.captive_view_cursor_valid && loaded.captive_view_cursor_x == 231u &&
           loaded.captive_view_cursor_y == 117u);
    saved.captive_view_cursor_y = 128u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_view_cursor_y = 117u;
    saved.captive_discovery_mask |= 0x0400u;
    saved.captive_view_focused_discovery = 11u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_view_focused_discovery == 11u);
    saved.captive_discovery_mask &= (uint16_t)~0x0400u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_view_focused_discovery = 10u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mode == STATE_HOLAMAP && loaded.num_levels == 0);
    assert(loaded.mission_seed == saved.mission_seed);
    assert(loaded.captive_discovery_mask == saved.captive_discovery_mask);
    assert(loaded.captive_marked_count == 123u);
    assert(loaded.captive_gm_bx == 4321u);
    assert(loaded.captive_ship_x_16_16 == saved.captive_ship_x_16_16);
    assert(loaded.captive_ship_y_16_16 == saved.captive_ship_y_16_16);
    assert(loaded.captive_ship_heading == saved.captive_ship_heading);
    assert(loaded.captive_view_valid && loaded.captive_view_scale == 3u &&
           loaded.captive_view_x == 1234u && loaded.captive_view_y == 4567u);
    assert(loaded.captive_view_symbols_valid &&
           loaded.captive_view_symbol_mode == 0xFFu &&
           loaded.captive_view_symbol_limit == 0x1Fu);
    assert(loaded.captive_view_focused_discovery == 10u);
    assert(!loaded.captive_view_cursor_valid);
    /* A v15 save has the reveal checkpoint but no marked-count word. */
    FILE *v15 = fopen(save_path, "rb");
    assert(v15 && fseek(v15, 0, SEEK_END) == 0);
    long v15_length = ftell(v15);
    assert(v15_length >= 455 && fseek(v15, 0, SEEK_SET) == 0);
    unsigned char *v15_bytes = malloc((size_t)v15_length);
    assert(v15_bytes && fread(v15_bytes, 1, (size_t)v15_length, v15) == (size_t)v15_length);
    assert(fclose(v15) == 0);
    size_t v15_offset = (size_t)v15_length - 455u;
    v15_bytes[v15_offset + 4u] = 15u;
    v15_bytes[v15_offset + 6u] = 197u;
    v15_bytes[v15_offset + 7u] = 1u;
    v15 = fopen(save_path, "wb");
    assert(v15 && fwrite(v15_bytes, 1, (size_t)v15_length - 2u, v15) == (size_t)v15_length - 2u);
    assert(fclose(v15) == 0);
    free(v15_bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_marked_count == 0u && loaded.captive_view_focused_discovery == 10u);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    /* A v12 file has no probe-focus byte. */
    FILE *old = fopen(save_path, "r+b");
    assert(old && fseek(old, 0, SEEK_END) == 0);
    long old_length = ftell(old);
    assert(old_length >= 455 && fseek(old, -455L + 4L, SEEK_END) == 0);
    assert(fputc(12, old) == 12 && fseek(old, 1, SEEK_CUR) == 0);
    assert(fputc(165, old) == 165 && fputc(1, old) == 1 && fclose(old) == 0);
    old = fopen(save_path, "rb");
    unsigned char *old_bytes = malloc((size_t)old_length - 34u);
    assert(old && old_bytes && fread(old_bytes, 1, (size_t)old_length - 34u, old) ==
           (size_t)old_length - 34u && fclose(old) == 0);
    old = fopen(save_path, "wb");
    assert(old && fwrite(old_bytes, 1, (size_t)old_length - 34u, old) ==
           (size_t)old_length - 34u && fclose(old) == 0);
    free(old_bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(!loaded.captive_view_focused_discovery && loaded.captive_view_x == 1234u);
    saved.captive_view_focused_discovery = 2u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_view_focused_discovery = 10u;
    saved.captive_view_symbol_limit = 0xFFFFu;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_view_symbol_limit = 0x1Fu;
    saved.captive_view_scale = 9u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_view_scale = 3u;
    /* Earlier versions never permitted a level-free navigation save. */
    downgrade_current_save(14);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    saved.mode = STATE_GAME;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.mode = STATE_HOLAMAP;
    creatures.num_creatures = 1;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
}

static void test_captive_reveal_checkpoint(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.num_levels = 0;
    saved.captive_view_valid = 1u;
    saved.captive_reveal_mask = (uint16_t)(saved.captive_discovery_mask | 2u);
    saved.captive_reveal_symbol_mode = 0xffu;
    saved.captive_reveal_symbol_limit = 0x97u;
    saved.captive_reveal_focus = 2u;
    CaptiveNavigationReveal *reveal = &saved.captive_saved_reveal;
    captive_navigation_reveal_start(reveal, 65530u, 50u, 100u, 140u);
    assert(!captive_navigation_reveal_tick(reveal));
    saved.captive_navigation_fraction_ms = 73u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_navigation_fraction_ms == 73u);
    saved.captive_navigation_fraction_ms = 74u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_navigation_fraction_ms = 73u;
    /* A structurally plausible vector with a corrupted fractional position
     * must not replace the previous checkpoint. */
    uint32_t valid_x = reveal->x;
    reveal->x ^= 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    reveal->x = valid_x;
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_reveal.x == valid_x);
    /* A single probe can reveal only the next missing destination. */
    uint16_t valid_mask = saved.captive_reveal_mask;
    saved.captive_reveal_mask |= 4u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_reveal_mask = (uint16_t)(saved.captive_discovery_mask | 4u);
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    /* A rejected checkpoint must leave the previous save usable. */
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_reveal_mask == valid_mask);
    saved.captive_reveal_mask = valid_mask;
    /* The reveal cannot pan or zoom while it is running. */
    saved.captive_reveal_x = 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_reveal_x = saved.captive_view_x;
    saved.captive_reveal_y = 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_reveal_y = saved.captive_view_y;
    saved.captive_reveal_scale = 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_reveal_scale = saved.captive_view_scale;
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_reveal_mask == valid_mask);
    CaptiveNavigationReveal restored = loaded.captive_saved_reveal;
    CaptiveNavigationReveal expected = *reveal;
    for (unsigned tick = 0; tick < 200u; ++tick) {
        bool a = captive_navigation_reveal_tick(&expected);
        bool b = captive_navigation_reveal_tick(&restored);
        assert(a == b && expected.active == restored.active &&
               expected.x == restored.x && expected.y == restored.y &&
               expected.remaining == restored.remaining);
        if (a) break;
        assert(tick < 199u);
    }
    /* Include zero distance and the signed-word boundary in both axes. */
    static const uint16_t targets[][2] = {{0u, 0u}, {0x8000u, 0u},
        {0u, 0x8000u}, {0x7fffu, 0xffffu}, {1u, 0x7fffu}};
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        captive_navigation_reveal_start(reveal, 0u, 0u, targets[i][0], targets[i][1]);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.captive_saved_reveal.remaining == reveal->remaining &&
               loaded.captive_saved_reveal.step_x == reveal->step_x &&
               loaded.captive_saved_reveal.step_y == reveal->step_y);
    }
    reveal->remaining = 0x8001u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    reveal->remaining = 0u;
    reveal->step_x = 0x10001u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    reveal->step_x = reveal->step_y = 0u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_captive_orbit_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.captive_view_valid = 1u;
    saved.captive_view_scale = 2u;
    saved.captive_view_symbols_valid = 1u;
    saved.captive_view_symbol_mode = 0xFFu;
    saved.captive_view_symbol_limit = 0x97u;
    saved.captive_saved_orbit_valid = 1u;
    CaptiveNavigationFlight *flight = &saved.captive_saved_orbit;
    *flight = (CaptiveNavigationFlight){
        .active = true, .orbit_leg_active = true, .phase = 6u,
        .route_index = 149u, .orbit_angle = 254u, .heading = 62u,
        .target_heading = 62u, .point_x = -123, .point_y = 456,
        .target_x = -321, .target_y = 654,
        .ship_x_16_16 = 0xfffe1234u, .ship_y_16_16 = 0x12345678u,
        .vector = {0xffff0000u, 0x00001234u, 123u},
        .schedule = {123u, 12u, 9u}
    };
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    const CaptiveNavigationFlight *result = &loaded.captive_saved_orbit;
    assert(loaded.captive_saved_orbit_valid && result->active && result->orbit_leg_active);
    assert(result->phase == 6u && result->route_index == 149u &&
           result->orbit_angle == 254u && result->heading == 62u &&
           result->target_heading == 62u && result->point_x == -123 &&
           result->point_y == 456 && result->target_x == -321 && result->target_y == 654);
    assert(result->ship_x_16_16 == flight->ship_x_16_16 &&
           result->ship_y_16_16 == flight->ship_y_16_16 &&
           result->vector.x == flight->vector.x && result->vector.y == flight->vector.y &&
           result->vector.magnitude == 123u && result->schedule.remaining == 123u &&
           result->schedule.step_count == 12u && result->schedule.step_delay == 9u);
    flight->route_index = 0u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_orbit_valid && loaded.captive_saved_orbit.route_index == 0u);
    flight->route_index = 149u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    CaptiveNavigationFixedVector valid_vector = flight->vector;
    flight->vector.x = 0u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    flight->vector = valid_vector;
    flight->vector.y = 0x12345678u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    flight->vector = valid_vector;
    flight->target_heading = 64u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    flight->target_heading = 62u;
    flight->orbit_angle = 255u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    flight->orbit_angle = 254u;
    /* A v9 save retains the orbit checkpoint without the symbol gate. */
    FILE *file = fopen(save_path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length >= 455 && fseek(file, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length);
    assert(fclose(file) == 0);
    size_t extension = (size_t)length - 455u;
    /* A v10 save retains symbols and orbit without the route index. */
    bytes[extension + 4u] = 10u;
    bytes[extension + 6u] = 10u;
    bytes[extension + 7u] = 1u;
    file = fopen(save_path, "wb");
    assert(file && fwrite(bytes, 1, (size_t)length - 189u, file) == (size_t)length - 189u);
    assert(fclose(file) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_orbit_valid && loaded.captive_view_symbols_valid &&
           loaded.captive_route_index == 0u);
    bytes[extension + 4u] = 9u;
    bytes[extension + 6u] = 6u;
    bytes[extension + 7u] = 1u;
    file = fopen(save_path, "wb");
    assert(file && fwrite(bytes, 1, (size_t)length - 193u, file) == (size_t)length - 193u);
    assert(fclose(file) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_orbit_valid && loaded.captive_saved_orbit.route_index == 149u &&
           !loaded.captive_view_symbols_valid);
    /* A v8 navigation save has the viewport but no orbit checkpoint. */
    bytes[extension + 4u] = 8u;
    bytes[extension + 6u] = 217u;
    bytes[extension + 7u] = 0u;
    file = fopen(save_path, "wb");
    assert(file && fwrite(bytes, 1, (size_t)length - 238u, file) == (size_t)length - 238u);
    assert(fclose(file) == 0);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mode == STATE_HOLAMAP && !loaded.captive_saved_orbit_valid);
    flight->route_index = 151u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    flight->route_index = 1u;
    flight->schedule.step_count = 0u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
}

static void test_captive_transit_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mode = STATE_HOLAMAP;
    saved.captive_saved_orbit_valid = 1u;
    for (unsigned phase = 1u; phase <= 5u; ++phase) {
        CaptiveNavigationFlight *flight = &saved.captive_saved_orbit;
        *flight = (CaptiveNavigationFlight){
            .active = true, .phase = phase, .route_index = 1u,
            .point_x = -123, .point_y = 456, .target_x = -123,
            .target_y = phase >= 3u ? 376 : 456,
            .heading = 64u, .target_heading = phase == 5u ? 64u : 128u,
            .ship_x_16_16 = 0xfffe1234u, .ship_y_16_16 = 0x12345678u,
            .vector = {0xffff0000u, 0x00001234u, 123u},
            .schedule = {123u, phase == 1u ? 0u : 12u, 9u}
        };
        if (phase == 1u) {
            flight->target_x = flight->point_x;
            flight->target_y = flight->point_y;
            flight->vector = (CaptiveNavigationFixedVector){0};
            flight->schedule = (CaptiveNavigationTransitSchedule){0};
        }
        assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        const CaptiveNavigationFlight *result = &loaded.captive_saved_orbit;
        assert(loaded.mode == STATE_SPACE_FLIGHT && loaded.captive_saved_orbit_valid);
        assert(result->active && result->phase == phase && result->route_index == 1u);
        assert(result->ship_x_16_16 == flight->ship_x_16_16 &&
               result->ship_y_16_16 == flight->ship_y_16_16 &&
               result->vector.x == flight->vector.x && result->vector.y == flight->vector.y &&
               result->schedule.step_count == flight->schedule.step_count &&
               result->schedule.remaining == flight->schedule.remaining);
    }
    /* Reject a target angle that can never be reached by two-unit turns,
     * both before writing and when reading a damaged checkpoint. */
    ++saved.captive_saved_orbit.target_x;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    --saved.captive_saved_orbit.target_x;
    ++saved.captive_saved_orbit.target_y;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    --saved.captive_saved_orbit.target_y;
    saved.captive_saved_orbit.target_heading |= 1u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.target_heading &= (uint16_t)~1u;
    saved.captive_saved_orbit.target_heading = 66u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.target_heading = 64u;
    saved.captive_saved_orbit.orbit_angle = 2u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.orbit_angle = 0u;
    const uint16_t delays[] = {0u, 11u, UINT16_MAX};
    uint16_t valid_delay = saved.captive_saved_orbit.schedule.step_delay;
    for (size_t i = 0; i < sizeof(delays) / sizeof(delays[0]); ++i) {
        saved.captive_saved_orbit.schedule.step_delay = delays[i];
        assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    }
    saved.captive_saved_orbit.schedule.step_delay = valid_delay;
    /* A transit cannot have more distance remaining than its initial vector.
     * The completed-leg sentinel is permitted only outside active transit. */
    CaptiveNavigationFlight original_flight = saved.captive_saved_orbit;
    saved.captive_saved_orbit.phase = 2u;
    saved.captive_saved_orbit.target_y = saved.captive_saved_orbit.point_y;
    saved.captive_saved_orbit.target_heading = 128u;
    saved.captive_saved_orbit.schedule.remaining = 124u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.schedule.remaining = 123u;
    saved.captive_saved_orbit.vector.magnitude = 0x8001u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit = original_flight;
    FILE *damaged = fopen(save_path, "r+b");
    assert(damaged && fseek(damaged, -455L, SEEK_END) == 0);
    unsigned char state_bytes[455];
    assert(fread(state_bytes, 1, sizeof(state_bytes), damaged) == sizeof(state_bytes));
    const unsigned char prefix[] = {1, 1, 0, 5, 0, 1, 0, 0, 0, 64, 0, 64, 0};
    size_t found = sizeof(state_bytes);
    for (size_t i = 0; i + sizeof(prefix) <= sizeof(state_bytes); ++i)
        if (!memcmp(state_bytes + i, prefix, sizeof(prefix))) {
            assert(found == sizeof(state_bytes));
            found = i;
        }
    assert(found < sizeof(state_bytes));
    assert(fseek(damaged, -(long)sizeof(state_bytes) + (long)found + 11L, SEEK_END) == 0);
    assert(fputc(129, damaged) == 129 && fclose(damaged) == 0);
    loaded.gold = 123;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 123);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    damaged = fopen(save_path, "r+b");
    assert(damaged && fseek(damaged, -(long)sizeof(state_bytes) + (long)found + 43L,
                           SEEK_END) == 0);
    assert(fputc(255, damaged) == 255 && fputc(255, damaged) == 255 &&
           fclose(damaged) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 123);
    saved.captive_saved_orbit.orbit_leg_active = true;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.orbit_leg_active = false;
    saved.captive_saved_orbit.phase = 1u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_orbit.phase = 0u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
}

static void test_flight_checkpoints_resume(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    uint16_t directions[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT];
    uint16_t steps[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT];
    uint16_t orbit[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT];
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT; ++i)
        orbit[i] = (uint16_t)(i * 1024u);
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        directions[i] = (uint16_t)((i + 1u) * 4096u);
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        steps[i] = (uint16_t)((i + 1u) * 200u);
    CaptiveNavigationPointSets points = {0};
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    for (unsigned route = 1u; route <= 51u; route += 50u) {
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        saved.mode = STATE_HOLAMAP;
        saved.captive_saved_orbit_valid = 1u;
        CaptiveNavigationFlight *flight = &saved.captive_saved_orbit;
        assert(captive_navigation_flight_start(flight, (uint16_t)route, &points, directions));
        unsigned seen = 0u;
        for (unsigned tick = 0u; tick < 10000u; ++tick) {
            unsigned bit = 1u << flight->phase;
            if (!(seen & bit)) {
                seen |= bit;
                assert(save_game(&saved, &creatures, &puzzles, save_path));
                assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
                CaptiveNavigationFlight original = *flight;
                CaptiveNavigationFlight restored = loaded.captive_saved_orbit;
                assert(captive_navigation_flight_update(&original, directions, steps, orbit));
                assert(captive_navigation_flight_update(&restored, directions, steps, orbit));
                assert(original.phase == restored.phase &&
                    original.heading == restored.heading &&
                    original.target_heading == restored.target_heading &&
                    original.orbit_angle == restored.orbit_angle &&
                    original.orbit_leg_active == restored.orbit_leg_active &&
                    original.ship_x_16_16 == restored.ship_x_16_16 &&
                    original.ship_y_16_16 == restored.ship_y_16_16 &&
                    original.target_x == restored.target_x && original.target_y == restored.target_y &&
                    original.schedule.remaining == restored.schedule.remaining &&
                    original.schedule.step_count == restored.schedule.step_count &&
                    original.schedule.step_delay == restored.schedule.step_delay &&
                    original.vector.x == restored.vector.x && original.vector.y == restored.vector.y &&
                    original.vector.magnitude == restored.vector.magnitude);
            }
            if (seen == 0x7Eu) break;
            assert(captive_navigation_flight_update(flight, directions, steps, orbit));
        }
        assert(seen == 0x7Eu);
        assert(captive_navigation_flight_update(flight, directions, steps, orbit));
        assert(flight->phase == 6u && flight->orbit_leg_active);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.captive_saved_orbit.orbit_leg_active);
        /* Continue both copies through multiple orbit legs and checkpoints. */
        CaptiveNavigationFlight restored = loaded.captive_saved_orbit;
        unsigned legs = 0u, wraps = 0u;
        for (unsigned tick = 0u; tick < 10000u; ++tick) {
            uint16_t previous_angle = flight->orbit_angle;
            assert(captive_navigation_flight_update(flight, directions, steps, orbit));
            assert(captive_navigation_flight_update(&restored, directions, steps, orbit));
            if (flight->orbit_angle != previous_angle) ++legs;
            if (flight->orbit_angle < previous_angle) ++wraps;
            assert(flight->phase == restored.phase && flight->orbit_angle == restored.orbit_angle &&
                flight->heading == restored.heading && flight->target_heading == restored.target_heading &&
                flight->target_x == restored.target_x && flight->target_y == restored.target_y &&
                flight->ship_x_16_16 == restored.ship_x_16_16 &&
                flight->ship_y_16_16 == restored.ship_y_16_16 &&
                flight->orbit_leg_active == restored.orbit_leg_active &&
                flight->schedule.remaining == restored.schedule.remaining &&
                flight->schedule.step_count == restored.schedule.step_count &&
                flight->schedule.step_delay == restored.schedule.step_delay &&
                flight->vector.x == restored.vector.x && flight->vector.y == restored.vector.y &&
                flight->vector.magnitude == restored.vector.magnitude);
            if (tick % 137u == 0u || flight->orbit_angle < previous_angle) {
                assert(save_game(&saved, &creatures, &puzzles, save_path));
                assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
                restored = loaded.captive_saved_orbit;
            }
        }
        assert(legs > 1u && wraps > 0u);
    }
}

static void test_captive_dungeon_orbit_checkpoint(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    saved.captive_route_index = 136u;
    saved.captive_saved_orbit_valid = 1u;
    saved.captive_saved_orbit = (CaptiveNavigationFlight){
        .active = true, .phase = 6u, .route_index = 136u,
        .target_heading = 0x40u,
        .point_x = 123, .point_y = -456, .vector = {0x10000u, 0x10000u, 0u},
        .schedule = {.step_count = 1u, .step_delay = 1u}
    };
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.num_levels == 1 && loaded.captive_saved_orbit_valid &&
           loaded.captive_route_index == 136u &&
           loaded.captive_saved_orbit.point_y == -456);
    saved.captive_route_index = 135u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_captive_v14_dungeon_compatibility(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    downgrade_current_save(14);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mode == STATE_GAME && loaded.num_levels == 1);
    assert(loaded.party_x == saved.party_x && loaded.party_y == saved.party_y);
}

static void test_captive_step_records_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    saved.party_x = 10;
    saved.party_y = 10;
    saved.levels[0].cells[10][10].type = CELL_FLOOR;
    MapCell *target = &saved.levels[0].cells[10][11];
    target->type = CELL_WALL;
    target->captive_code = 0x50u;
    target->gm_source_type = target->gm_selector = UINT16_MAX;
    /* Fresh CAPPO state has empty records, so an unlisted 0x50 is clear. */
    assert(saved.captive_step_records.valid);
    for (unsigned i = 0; i < 4u; ++i) {
        assert(saved.captive_step_records.code_1b[i].position == UINT16_MAX);
        assert(saved.captive_step_records.code_1b[i].state == UINT8_MAX);
        assert(saved.captive_step_records.code_50[i].position == UINT16_MAX);
        assert(saved.captive_step_records.code_50[i].state == UINT8_MAX);
    }
    assert(game_state_can_move_party(&saved, 1, 0));
    target->captive_code = 0x1Bu;
    assert(!game_state_can_move_party(&saved, 1, 0));
    saved.captive_step_records.code_1b[0] = (CaptiveStepRecord){0x0A0Bu, 2u};
    assert(game_state_can_move_party(&saved, 1, 0));
    target->captive_code = 0x50u;
    saved.captive_step_records.valid = 1u;
    for (unsigned i = 0; i < 4u; ++i) {
        saved.captive_step_records.code_1b[i].position = UINT16_MAX;
        saved.captive_step_records.code_50[i].position = UINT16_MAX;
    }
    assert(game_state_can_move_party(&saved, 1, 0));
    saved.captive_step_records.code_50[1] = (CaptiveStepRecord){0x0A0Bu, 1u};
    saved.captive_step_records.code_50[1].flags = 0x31u;
    saved.captive_step_records.code_1b[0].flags = 0x12u;
    assert(!game_state_can_move_party(&saved, 1, 0));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_step_records.valid);
    assert(loaded.captive_step_records.code_50[1].flags == 0x31u &&
           loaded.captive_step_records.code_1b[0].flags == 0x12u);
    assert(!game_state_can_move_party(&loaded, 1, 0));
    loaded.captive_step_records.code_50[1].state = 2u;
    assert(game_state_can_move_party(&loaded, 1, 0));
    assert(game_state_move_party(&loaded, 1, 0));
    assert(save_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(load_game(&saved, &creatures, &puzzles, save_path));
    assert(saved.party_x == 11 && saved.party_y == 10);
    assert(saved.captive_step_records.code_50[1].state == 2u);
}

/* Rewrite a deliberately edited test save with a valid checksum. */
static void write_test_save_with_crc(unsigned char *bytes, size_t length) {
    assert(length >= 8u && memcmp(bytes + length - 8u, "CRC1", 4) == 0);
    FILE *f = fopen(save_path, "w+b");
    assert(f && fwrite(bytes, 1, length, f) == length);
    uint32_t crc;
    assert(save_payload_crc(f, (long)length - 8L, &crc));
    assert(fseek(f, (long)length - 4L, SEEK_SET) == 0);
    for (unsigned i = 0u; i < 4u; ++i) assert(fputc((int)(crc >> (8u * i)) & 255, f) != EOF);
    assert(fclose(f) == 0);
}

static void test_partial_cooldown_round_trip(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, restored = {0};
    PuzzleList puzzles = {0}, restored_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    saved.move_cooldown = 2u;
    saved.captive_move_fraction = 940u;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.move_cooldown == 2u && loaded.captive_move_fraction == 940u);
    GameMoveCooldownClock clock = {0};
    game_state_update_native_move_cooldown(&loaded, &clock, 100u);
    game_state_update_native_move_cooldown(&loaded, &clock, 101u);
    assert(loaded.move_cooldown == 1u && loaded.captive_move_fraction == 0u);
    FILE *f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length > 467 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length && fclose(f) == 0);
    size_t fixture_length = (size_t)length;
    strip_bank_probe_view(bytes, &fixture_length);
    length = (long)fixture_length;
    size_t extension = (size_t)length;
    for (size_t i = 0u; i + 467u <= (size_t)length; ++i)
        if (!memcmp(bytes + i, "OST1", 4) && bytes[i + 4u] == 24u) { extension = i; break; }
    assert(extension < (size_t)length);
    /* Work with a v20 fixture for the historical movement checks. */
    memmove(bytes + extension + 471u, bytes + extension + 474u,
            (size_t)length - extension - 474u);
    length -= 3;
    bytes[extension + 4u] = 20u;
    bytes[extension + 6u] = 0xd4u;
    memmove(bytes + extension + 468u, bytes + extension + 471u,
            (size_t)length - extension - 471u);
    length -= 3;
    /* A retained-orbit flag without a dungeon runtime and orbit is invalid. */
    bytes[extension + 467u] = 1u;
    write_test_save_with_crc(bytes, (size_t)length);
    assert(!load_game(&loaded, &restored, &restored_puzzles, save_path));
    bytes[extension + 467u] = 0u;
    /* Version 19 retains fractional movement without the orbit-view byte. */
    unsigned char *v19 = malloc((size_t)length);
    assert(v19);
    memcpy(v19, bytes, (size_t)length);
    v19[extension + 4u] = 19u;
    v19[extension + 6u] = 0xd3u;
    memmove(v19 + extension + 467u, v19 + extension + 468u,
            (size_t)length - extension - 468u);
    write_test_save_with_crc(v19, (size_t)length - 1u);
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.move_cooldown == 2u && loaded.captive_move_fraction == 940u);
    free(v19);
    size_t movement = (size_t)length;
    for (size_t i = extension + 8u; i + 4u <= extension + 467u; ++i)
        if (bytes[i] == 2u && bytes[i + 1u] == 0u &&
            bytes[i + 2u] == 0xacu && bytes[i + 3u] == 3u) { movement = i; break; }
    assert(movement < (size_t)length);
    bytes[movement + 2u] = 0xe8u; /* 1000 is outside the fractional range. */
    write_test_save_with_crc(bytes, (size_t)length);
    assert(!load_game(&loaded, &restored, &restored_puzzles, save_path));
    bytes[extension + 4u] = 18u;
    bytes[extension + 6u] = 0xd3u;
    bytes[movement + 2u] = bytes[movement + 3u] = 0u;
    memmove(bytes + extension + 467u, bytes + extension + 468u,
            (size_t)length - extension - 468u);
    write_test_save_with_crc(bytes, (size_t)length - 1u);
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.move_cooldown == 2u && loaded.captive_move_fraction == 0u);
    free(bytes);
    saved.captive_move_fraction = 1000u;
    assert(!save_game(&saved, &actors, &puzzles, save_path));
    saved.move_cooldown = 0u;
    saved.captive_move_fraction = 1u;
    assert(!save_game(&saved, &actors, &puzzles, save_path));
}

static void test_cooldown_extension_compatibility(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    saved.move_cooldown = CAPTIVE_MOVE_COOLDOWN_MAX;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));

    FILE *f = fopen(save_path, "r+b");
    assert(f && fseek(f, -284L, SEEK_END) == 0);
    assert(fputc(255, f) != EOF && fclose(f) == 0);
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    loaded.mission = 99;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 99);

    /* A v7 extension retains movement records and ship state without a viewport. */
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long v7_length = ftell(f);
    assert(v7_length >= 455 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *v7_bytes = malloc((size_t)v7_length);
    assert(v7_bytes && fread(v7_bytes, 1, (size_t)v7_length, f) == (size_t)v7_length);
    assert(fclose(f) == 0);
    size_t v7_extension = (size_t)v7_length - 455u;
    v7_bytes[v7_extension + 4u] = 7u;
    v7_bytes[v7_extension + 6u] = 210u;
    v7_bytes[v7_extension + 7u] = 0u;
    f = fopen(save_path, "wb");
    assert(f && fwrite(v7_bytes, 1, (size_t)v7_length - 245u, f) == (size_t)v7_length - 245u);
    assert(fclose(f) == 0);
    free(v7_bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_step_records.valid == saved.captive_step_records.valid);
    assert(loaded.captive_ship_heading == saved.captive_ship_heading);
    assert(!loaded.captive_view_valid);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "r+b");
    assert(f && fseek(f, -245L, SEEK_END) == 0);
    assert(fputc(255, f) != EOF && fclose(f) == 0);
    loaded.mission = 99;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 99);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "r+b");
    assert(f && fseek(f, -284L, SEEK_END) == 0);
    assert(fputc(255, f) != EOF && fclose(f) == 0);

    /* Recreate the preceding extension version without its new final word. */
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long length = ftell(f);
    assert(length >= 185 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0);
    size_t extension = (size_t)length - 455u;
    assert(bytes[extension] == 'O' && bytes[extension + 1u] == 'S' &&
           bytes[extension + 2u] == 'T' && bytes[extension + 3u] == '1');
    bytes[extension + 4u] = 4u;
    bytes[extension + 6u] = 171u;
    bytes[extension + 7u] = 0u;
    f = fopen(save_path, "wb");
    assert(f && fwrite(bytes, 1, (size_t)length - 284u, f) == (size_t)length - 284u);
    assert(fclose(f) == 0);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.move_cooldown == 0u);
    assert(loaded.captive_ship_x_16_16 == 0x00008000u);
    assert(loaded.captive_ship_y_16_16 == 0x00008000u);
    assert(loaded.captive_ship_heading == 0x0040u);

    /* A v5 extension retains cooldown and defaults the new ship state. */
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    f = fopen(save_path, "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    length = ftell(f);
    assert(length >= 185 && fseek(f, 0, SEEK_SET) == 0);
    bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, f) == (size_t)length);
    assert(fclose(f) == 0);
    extension = (size_t)length - 455u;
    bytes[extension + 4u] = 5u;
    bytes[extension + 6u] = 175u;
    bytes[extension + 7u] = 0u;
    f = fopen(save_path, "wb");
    assert(f && fwrite(bytes, 1, (size_t)length - 280u, f) == (size_t)length - 280u);
    assert(fclose(f) == 0);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.move_cooldown == CAPTIVE_MOVE_COOLDOWN_MAX);
    assert(loaded.captive_ship_heading == 0x0040u);
}

static void test_later_campaign_landing_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 2);
    saved.mission_seed = 1u;
    assert(game_state_new_captive_mission_at_landing(&saved, 2, 11u, 150u, 2u, 1u));
    saved.captive_route_index = 1u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 2 && loaded.mission_seed == 1u);
    assert(loaded.captive_gm_ax == 11u && loaded.captive_gm_bx == 150u &&
           loaded.captive_gm_cx == 2u && loaded.captive_gm_dx == 1u);
    assert(loaded.party_x == saved.party_x && loaded.party_y == saved.party_y);
    assert(loaded.captive_route_index == 1u);
    saved.captive_route_index = 151u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_partial_iris_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    MapCell *iris = &saved.levels[0].cells[21][22];
    assert(captive_iris_mark_locked(iris));
    assert(captive_iris_press_at(&saved, 22, 21, 0));
    assert(captive_iris_press_at(&saved, 22, 21, 2));
    assert(iris->type == CELL_IRIS_LOCKED_2);
    /* A second synthetic GM iris must retain independent input progress. */
    MapCell *second = &saved.levels[0].cells[0][0];
    *second = *iris;
    second->type = CELL_WALL;
    assert(captive_iris_mark_locked(second));
    second->captive_iris_index = 10u;
    assert(captive_iris_press_at(&saved, 0, 0, 1));
    assert(second->type == CELL_IRIS_INVALID_1 + 1);
    assert(second->captive_iris_index == 10u);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    iris = &loaded.levels[0].cells[21][22];
    second = &loaded.levels[0].cells[0][0];
    assert(iris->type == CELL_IRIS_LOCKED_2);
    assert(second->type == CELL_IRIS_INVALID_1 + 1);
    assert(second->captive_iris_index == 10u);
    assert(captive_iris_press_at(&loaded, 22, 21, 1));
    assert(captive_iris_press_at(&loaded, 22, 21, 3));
    assert(captive_iris_is_open(iris->type));
    assert(second->type == CELL_IRIS_INVALID_1 + 1);
    assert(captive_iris_press_at(&loaded, 0, 0, 2));
    assert(captive_iris_press_at(&loaded, 0, 0, 0));
    assert(!captive_iris_press_at(&loaded, 0, 0, 3));
    assert(second->type == CELL_IRIS_LOCKED_0);
    assert(captive_iris_press_at(&loaded, 0, 0, 3));
    assert(captive_iris_press_at(&loaded, 0, 0, 2));
    assert(captive_iris_press_at(&loaded, 0, 0, 1));
    assert(captive_iris_press_at(&loaded, 0, 0, 0));
    assert(captive_iris_is_open(second->type));
    downgrade_current_save(16);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    second = &loaded.levels[0].cells[0][0];
    iris = &loaded.levels[0].cells[21][22];
    assert(iris->captive_iris_index == 9u && iris->type == CELL_IRIS_LOCKED_2);
    assert(captive_iris_press_at(&loaded, 22, 21, 1));
    assert(captive_iris_press_at(&loaded, 22, 21, 3));
    assert(captive_iris_is_open(iris->type));
    assert(second->type == CELL_IRIS_INVALID_1 + 1 &&
           second->captive_iris_index == 0u);

    /* A changed cell must not inherit the regenerated panel's index. */
    iris = &saved.levels[0].cells[21][22];
    iris->type = CELL_FLOOR;
    iris->captive_iris_index = 0u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    downgrade_current_save(16);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    iris = &loaded.levels[0].cells[21][22];
    assert(iris->type == CELL_FLOOR && iris->captive_iris_index == 0u);
    assert(save_game_v17_fixture(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_all_iris_indices_current_save(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    MapCell template = saved.levels[0].cells[21][22];
    for (unsigned index = 1u; index <= 24u; ++index) {
        MapCell *panel = &saved.levels[0].cells[0][0];
        *panel = template;
        panel->type = CELL_WALL;
        assert(captive_iris_mark_locked(panel));
        panel->captive_iris_index = (uint8_t)index;
        assert(captive_iris_press(panel, 0u));
        assert(captive_iris_press(panel, 1u));
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        MapCell *restored = &loaded.levels[0].cells[0][0];
        assert(restored->type == panel->type);
        assert(restored->captive_iris_index == index);
        for (unsigned corner = 0u; corner < 4u; ++corner) {
            MapCell before = *panel, after = *restored;
            bool a = captive_iris_press(&before, corner);
            bool b = captive_iris_press(&after, corner);
            assert(a == b && before.type == after.type);
        }
    }
}

static void test_navigation_return_snapshot(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    CaptiveNavigationPoint displacement[CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT] = {{0}};
    CaptiveNavigationPointSets points, restored;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    saved.mission_seed = 123u;
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    assert(captive_navigation_points_generate(123u, displacement, &points));
    uint16_t index = 0u;
    for (uint16_t i = 1u; i <= CAPTIVE_NAVIGATION_POINT_COUNT; ++i) {
        uint8_t type = i <= CAPTIVE_NAVIGATION_POINT_A_COUNT
            ? points.metadata_a[i - 1u].type
            : points.metadata_b[i - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u].type;
        if (type) { index = i; break; }
    }
    assert(index);
    uint16_t marked = 0u;
    bool advanced = false;
    assert(game_state_apply_captive_navigation_return(&saved, &points, index,
        2u, 1u, &marked, &advanced));
    assert(advanced && saved.mission_seed == 124u && marked == 1u);
    assert(saved.captive_navigation_snapshot.valid &&
           saved.captive_navigation_snapshot.map_seed == 123u);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission_seed == 124u);
    assert(captive_navigation_points_restore(&loaded.captive_navigation_snapshot,
                                            displacement, &restored));
    assert(memcmp(points.set_a, restored.set_a, sizeof(points.set_a)) == 0);
    assert(memcmp(points.set_b, restored.set_b, sizeof(points.set_b)) == 0);
    assert(memcmp(points.metadata_a, restored.metadata_a, sizeof(points.metadata_a)) == 0);
    assert(memcmp(points.metadata_b, restored.metadata_b, sizeof(points.metadata_b)) == 0);
    assert(!captive_navigation_points_restore(&(CaptiveNavigationPointSnapshot){0},
                                              displacement, &restored));
    /* A v11 extension has no point snapshot and still loads its route word. */
    FILE *file = fopen(save_path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length >= 455 && fseek(file, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length);
    assert(fclose(file) == 0);
    size_t extension = (size_t)length - 455u;
    bytes[extension + 4u] = 11u;
    bytes[extension + 6u] = 12u;
    bytes[extension + 7u] = 1u;
    file = fopen(save_path, "wb");
    assert(file && fwrite(bytes, 1, (size_t)length - 187u, file) == (size_t)length - 187u);
    assert(fclose(file) == 0);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(!loaded.captive_navigation_snapshot.valid && loaded.mission_seed == 124u);
}

static void test_native_movement_preserves_raw_cell_marker(void) {
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&gs, 1, 2, 42, 2, 0));
    int x = gs.party_x, y = gs.party_y;
    assert(y + 2 < MAP_HEIGHT);
    MapCell *marked = &gs.levels[0].cells[y + 1][x];
    MapCell *next = &gs.levels[0].cells[y + 2][x];
    marked->type = next->type = CELL_FLOOR;
    marked->gm_source_type = next->gm_source_type = 0;
    marked->captive_code = 0x9Eu;
    marked->flags = 0x80u;
    next->captive_code = 0x20u;
    assert(game_state_move_party(&gs, 0, 1));
    assert(game_state_move_party(&gs, 0, 1));
    assert((marked->flags & 0x80u) != 0u);
    assert((next->flags & 0x80u) != 0u);

    /* Rebuild valid GM metadata before saving. Every raw marker must be
     * reconstructed even when it is far from the party. */
    assert(game_state_new_captive_mission_at_landing(&gs, 1, 2, 42, 2, 0));
    static GameState loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    assert(save_game(&gs, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    int markers = 0;
    for (int row = 0; row < MAP_HEIGHT; ++row) {
        for (int col = 0; col < MAP_WIDTH; ++col) {
            const MapCell *cell = &loaded.levels[0].cells[row][col];
            if (cell->captive_code & 0x80u) {
                ++markers;
                assert(cell->flags & 0x80u);
            }
        }
    }
    assert(markers > 1);
}

static void test_captive_runtime_marker_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    int x = (saved.party_x + 2) % MAP_WIDTH;
    int y = saved.party_y;
    MapCell *cell = &saved.levels[0].cells[y][x];
    assert(cell->gm_source_type != UINT16_MAX);
    uint8_t original = cell->captive_code;
    cell->captive_code ^= 0x80u;
    cell->flags ^= 0x80u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    const MapCell *restored = &loaded.levels[0].cells[y][x];
    assert(restored->captive_code == (uint8_t)(original ^ 0x80u));
    assert(restored->gm_source_type == cell->gm_source_type);
    assert(restored->gm_selector == cell->gm_selector);

    /* A change to the base code still invalidates the provenance. */
    cell->captive_code ^= 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_captive_auxiliary_reveal_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    bool moved = false;
    for (unsigned d = 0; d < 4u && !moved; ++d)
        moved = game_state_move_party(&saved, dx[d], dy[d]);
    assert(moved);
    assert(saved.levels[0].cells[saved.party_y][saved.party_x].captive_aux & 0x80u);
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            assert(saved.levels[0].cells[y][x].captive_aux ==
                   loaded.levels[0].cells[y][x].captive_aux);
}

static void test_additional_native_bases_round_trip(void) {
    static GameState saved, loaded;
    static CreatureList creatures, loaded_creatures;
    static PuzzleList puzzles, loaded_puzzles;
    /* Handoffs produced by native Mission 0001 routes 108, 124 and 136. */
    static const uint16_t handoffs[][4] = {
        {8, 107, 2, 0}, {3, 123, 2, 0}, {5, 135, 2, 0}
    };
    for (size_t route = 0; route < sizeof(handoffs) / sizeof(handoffs[0]); ++route) {
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        combat_init(&creatures);
        memset(&puzzles, 0, sizeof(puzzles));
        const uint16_t *h = handoffs[route];
        assert(game_state_new_captive_mission_at_landing(&saved, 1, h[0], h[1], h[2], h[3]));
        assert(combat_import_captive_gm_entities(&saved, &creatures));
        assert(creatures.num_creatures > 0);
        bool wall_spawn = false;
        for (int i = 0; i < creatures.num_creatures; ++i) {
            const Creature *c = &creatures.creatures[i];
            const MapCell *cell = &saved.levels[0].cells[c->y][c->x];
            if (captive_gm_is_wall_spawn_cell(cell)) wall_spawn = true;
        }
        assert(wall_spawn == (route == 0u));
        int start_x = saved.party_x, start_y = saved.party_y;
        static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
        bool moved = false;
        for (size_t dir = 0; dir < 4u && !moved; ++dir) {
            int x = start_x + dx[dir], y = start_y + dy[dir];
            if (!combat_cell_occupied(&creatures, 0, x, y))
                moved = game_state_move_party(&saved, dx[dir], dy[dir]);
        }
        assert(moved);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
        combat_init(&loaded_creatures);
        memset(&loaded_puzzles, 0, sizeof(loaded_puzzles));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.party_x == saved.party_x && loaded.party_y == saved.party_y);
        assert(loaded.captive_gm_ax == h[0] && loaded.captive_gm_bx == h[1]);
        assert(loaded_creatures.num_creatures == creatures.num_creatures);
        for (int i = 0; i < creatures.num_creatures; ++i) {
            const Creature *a = &creatures.creatures[i], *b = &loaded_creatures.creatures[i];
            assert(a->type == b->type && a->hp == b->hp && a->hp_max == b->hp_max &&
                   a->x == b->x && a->y == b->y && a->active == b->active);
            if (captive_gm_is_wall_spawn_cell(&saved.levels[0].cells[a->y][a->x]))
                assert(captive_gm_is_wall_spawn_cell(&loaded.levels[0].cells[b->y][b->x]));
        }
    }
}

static void test_native_captive_pickup_checkpoint(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, loaded_actors = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    CaptiveGmWork *work = malloc(sizeof(*work));
    CaptiveCappoPlacementSlots slots;
    assert(work);
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 16u;
    captive_gm_generate(work, 0u, 0u, 2u, 0u);
    assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
        (CaptiveSpawnClock){.random_word = 42u, .mode_word = 1u}, &slots, 17u, 1u));
    free(work);
    saved.captive_runtime_active = 1u;
    saved.captive_party_order[0] = 2u;
    saved.captive_party_order[1] = 3u;
    saved.selected_droid = 2;
    memset(saved.droids[2].items, 0, sizeof(saved.droids[2].items));
    MapCell *cell = &saved.levels[0].cells[saved.party_y][saved.party_x];
    cell->item_id = ITEM_ID_PLANET_PROBE;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_actors, &loaded_puzzles, save_path));
    assert(loaded.levels[0].cells[loaded.party_y][loaded.party_x].item_id ==
           ITEM_ID_PLANET_PROBE);
    assert(game_state_captive_collect_floor_item(&loaded) == CAPTIVE_PICKUP_COLLECTED);
    assert(save_game(&loaded, &loaded_actors, &loaded_puzzles, save_path));
    assert(load_game(&saved, &actors, &puzzles, save_path));
    assert(saved.selected_droid == 2 && saved.captive_party_order[0] == 2u &&
           saved.captive_party_order[1] == 3u);
    assert(saved.droids[2].items[0] == ITEM_ID_PLANET_PROBE);
    assert(saved.levels[0].cells[saved.party_y][saved.party_x].item_id == 0u);
    assert(game_state_captive_collect_floor_item(&saved) == CAPTIVE_PICKUP_EMPTY);
}

static void test_native_captive_moved_party_round_trip(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    /* Exercise persistence of non-zero GM parameters. The (0,1,1) values are
     * a generator fixture here, not an authenticated Mission 1 CAPPO handoff. */
    assert(game_state_new_captive_mission_with_gm_params(&saved, 1, 0x15, 0, 1, 1));
    assert(saved.captive_gm_ax == 0x15);
    assert(saved.captive_gm_bx == 0 && saved.captive_gm_cx == 1 &&
           saved.captive_gm_dx == 1);
    int entry_x = saved.party_x;
    int entry_y = saved.party_y;
    Direction entry_dir = saved.party_dir;
    /* GM does not guarantee that the cell south of the entry is open for every
     * parameter set, so exercise its generated cardinal exits directly. */
    bool moved = false;
    const int move_dx[] = {0, 1, 0, -1};
    const int move_dy[] = {-1, 0, 1, 0};
    for (size_t i = 0; i < sizeof(move_dx) / sizeof(move_dx[0]); ++i) {
        if (game_state_move_party(&saved, move_dx[i], move_dy[i])) {
            moved = true;
            break;
        }
    }
    assert(moved);
    assert(saved.party_x != entry_x || saved.party_y != entry_y);
    int moved_x = saved.party_x;
    int moved_y = saved.party_y;
    assert(!game_state_move_party(&saved, 1, 1));
    assert(!game_state_move_party(&saved, 0, 0));
    assert(!game_state_move_party(&saved, 0, -1)); /* north edge */
    assert(saved.party_x == moved_x && saved.party_y == moved_y);

    /* Save at a known live position, then mutate every runtime component that
     * should be restored before loading. This proves resume behavior rather
     * than merely comparing a load to the still-unchanged source state. */
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    Direction saved_dir = saved.party_dir;
    uint8_t saved_cell = saved.levels[0].cells[entry_y][entry_x].captive_code;
    saved.party_dir = (Direction)((saved.party_dir + 1) % 4);
    for (size_t i = 0; i < sizeof(move_dx) / sizeof(move_dx[0]); ++i)
        (void)game_state_move_party(&saved, move_dx[i], move_dy[i]);
    saved.levels[0].cells[entry_y][entry_x].captive_code ^= 0x01u;
    assert(saved.party_x != moved_x || saved.party_y != moved_y ||
           saved.party_dir != saved_dir ||
           saved.levels[0].cells[entry_y][entry_x].captive_code != saved_cell);
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.party_x == moved_x && loaded.party_y == moved_y);
    assert(loaded.levels[0].cells[moved_y][moved_x].flags & MAP_CELL_FLAG_VISITED);
    assert(loaded.levels[0].cells[entry_y][entry_x].flags & MAP_CELL_FLAG_VISITED);
    assert((loaded.levels[0].cells[moved_y][moved_x].flags & 0x80u) != 0u);
    assert(loaded.party_dir == saved_dir && loaded.party_dir == entry_dir);
    assert(loaded.captive_gm_ax == 0x15);
    assert(loaded.captive_return_target == saved.captive_return_target);
    assert(loaded.levels[0].cells[entry_y][entry_x].type == CELL_FLOOR);
    assert(loaded.captive_gm_bx == 0 && loaded.captive_gm_cx == 1 &&
           loaded.captive_gm_dx == 1);
    assert(loaded.levels[0].cells[entry_y][entry_x].captive_code == saved_cell);
    assert(loaded.levels[0].cells[entry_y][entry_x].captive_aux ==
           saved.levels[0].cells[entry_y][entry_x].captive_aux);
    assert(loaded.levels[0].cells[entry_y][entry_x].gm_source_type ==
           saved.levels[0].cells[entry_y][entry_x].gm_source_type);
    assert(loaded.levels[0].cells[entry_y][entry_x].gm_selector ==
           saved.levels[0].cells[entry_y][entry_x].gm_selector);
    assert(loaded.levels[0].cells[entry_y][entry_x].gm_source_type !=
           UINT16_MAX);
}

static void test_imported_captive_handoff_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    const size_t memory_size = 0x100000U;
    uint8_t *memory = calloc(1, memory_size);
    assert(memory);
    CaptiveDosGmParams params = {0u, 0u, 2u, 0u};
    DungeonLevel generated;
    int entry_x = -1, entry_y = -1;
    assert(captive_gm_build_level_with_params(&generated, &params,
                                              &entry_x, &entry_y) == 0);
    assert(entry_x >= 0 && entry_x < MAP_WIDTH && entry_y == 0);
    const size_t base = (size_t)CAPTIVE_DOS_DGROUP_SEGMENT * 16U;
    memory[base + CAPTIVE_DOS_POSITION_X_OFFSET] = (uint8_t)entry_x;
    memory[base + CAPTIVE_DOS_POSITION_Y_OFFSET] = (uint8_t)entry_y;
    memory[base + CAPTIVE_DOS_FACING_OFFSET] = DIR_EAST;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            memory[base + CAPTIVE_DOS_MAP_OFFSET + y * MAP_WIDTH + x] =
                generated.cells[y][x].captive_code;
    memory[CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET] = (uint8_t)params.ax;
    memory[CAPTIVE_DOS_GM_AX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.ax >> 8);
    memory[CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET] = (uint8_t)params.bx;
    memory[CAPTIVE_DOS_GM_BX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.bx >> 8);
    memory[CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET] = (uint8_t)params.cx;
    memory[CAPTIVE_DOS_GM_CX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.cx >> 8);
    memory[CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET] = (uint8_t)params.dx;
    memory[CAPTIVE_DOS_GM_DX_PHYSICAL_OFFSET + 1U] = (uint8_t)(params.dx >> 8);

    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_dos_handoff(&saved, memory, memory_size));
    combat_init(&creatures);
    assert(combat_import_captive_gm_entities(&saved, &creatures));
    assert(creatures.num_creatures == 16);
    int start_x = saved.party_x;
    int start_y = saved.party_y;
    const int move_dx[] = {0, 1, 0, -1};
    const int move_dy[] = {-1, 0, 1, 0};
    bool moved = false;
    for (size_t i = 0; i < sizeof(move_dx) / sizeof(move_dx[0]); ++i) {
        int next_x = saved.party_x + move_dx[i];
        int next_y = saved.party_y + move_dy[i];
        if (next_x < 0 || next_x >= MAP_WIDTH || next_y < 0 ||
            next_y >= MAP_HEIGHT ||
            combat_cell_occupied(&creatures, saved.current_level,
                                 next_x, next_y))
            continue;
        if (game_state_move_party(&saved, move_dx[i], move_dy[i])) {
            moved = true;
            break;
        }
    }
    assert(moved);
    assert(saved.party_x != start_x || saved.party_y != start_y);
    int saved_party_x = saved.party_x;
    int saved_party_y = saved.party_y;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(save_game_is_captive_dungeon(save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 1 && loaded.party_x == saved_party_x &&
           loaded.party_y == saved_party_y);
    assert(loaded.party_dir == DIR_WEST && loaded.captive_gm_ax == 0 &&
           loaded.captive_gm_bx == 0 && loaded.captive_gm_cx == 2 &&
           loaded.captive_gm_dx == 0);
    assert(loaded_creatures.num_creatures == 16);
    for (int i = 0; i < loaded_creatures.num_creatures; ++i) {
        const Creature *before = &creatures.creatures[i];
        const Creature *after = &loaded_creatures.creatures[i];
        assert(after->type == CREATURE_TYPE20 && after->active &&
               after->hp == before->hp && after->hp_max == before->hp_max &&
               after->x == before->x && after->y == before->y);
        assert(loaded.levels[0].cells[after->y][after->x].type == CELL_FLOOR &&
               loaded.levels[0].cells[after->y][after->x].captive_code == 0x9Eu);
    }
    assert(loaded.levels[0].cells[0][entry_x].type == CELL_FLOOR &&
           loaded.levels[0].cells[0][entry_x].captive_code ==
               generated.cells[0][entry_x].captive_code &&
           loaded.levels[0].cells[0][entry_x].gm_source_type != UINT16_MAX &&
           loaded.levels[0].cells[0][entry_x].gm_selector != UINT16_MAX);
    free(memory);
}

static unsigned char *read_saved_bytes(long *length) {
    FILE *file = fopen(save_path, "rb");
    assert(file != NULL && fseek(file, 0, SEEK_END) == 0);
    *length = ftell(file);
    assert(*length > 88 && fseek(file, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)*length);
    assert(bytes != NULL && fread(bytes, 1, (size_t)*length, file) == (size_t)*length);
    assert(fclose(file) == 0);
    size_t current_length = (size_t)*length;
    strip_iris_indices(bytes, &current_length);
    *length = (long)current_length;
    /* Compatibility fixtures below start with the v12 wire layout. */
    assert(bytes[4] == 16 && *length >= 88 + 4 * 72);
    for (size_t i = 0; i < 4; ++i)
        memmove(bytes + 88 + i * 71, bytes + 88 + i * 72, 71);
    memmove(bytes + 88 + 4 * 71, bytes + 88 + 4 * 72,
            (size_t)*length - (88 + 4 * 72));
    *length -= 4;
    bytes[4] = 12;
    /* Earlier versions stored only the cell type in this byte. */
    size_t cell_start = 88u + 4u * 71u;
    size_t cell_count = (size_t)bytes[40] * MAP_WIDTH * MAP_HEIGHT;
    assert((size_t)*length >= cell_start + cell_count * 8u);
    for (size_t i = 0; i < cell_count; ++i)
        bytes[cell_start + i * 8u] &= 0x7Fu;
    return bytes;
}

static void write_saved_bytes(const unsigned char *bytes, long length) {
    FILE *file = fopen(save_path, "wb");
    assert(file != NULL);
    assert(fwrite(bytes, 1, (size_t)length, file) == (size_t)length);
    assert(fclose(file) == 0);
}

static long compact_v10_droid_names_to_v9(unsigned char *bytes, long length) {
    const size_t header_size = 88u;
    const size_t new_droid_size = 71u;
    const size_t old_droid_size = 64u;
    const size_t droid_count = 4u;
    const size_t new_payload = header_size + droid_count * new_droid_size;
    const size_t old_payload = header_size + droid_count * old_droid_size;
    assert(length >= 0 && (size_t)length >= new_payload);
    for (size_t i = 0; i < droid_count; ++i) {
        size_t src = header_size + i * new_droid_size;
        size_t dst = header_size + i * old_droid_size;
        unsigned char record[71];
        memcpy(record, bytes + src, sizeof(record));
        memset(bytes + dst, 0, old_droid_size);
        size_t name_length = strnlen((const char *)record, 15u);
        memcpy(bytes + dst, record, name_length);
        memcpy(bytes + dst + 16u, record + 20u, new_droid_size - 23u);
    }
    memmove(bytes + old_payload, bytes + new_payload,
            (size_t)length - new_payload);
    length -= (long)(new_payload - old_payload);
    bytes[4] = 9; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    return length;
}

static long compact_v12_character_values_to_v11(unsigned char *bytes,
                                                long length) {
    const size_t header_size = 88u;
    const size_t current_droid_size = 71u;
    const size_t previous_droid_size = 68u;
    const size_t droid_count = 4u;
    const size_t current_payload = header_size + droid_count * current_droid_size;
    const size_t previous_payload = header_size + droid_count * previous_droid_size;
    assert(length >= 0 && (size_t)length >= current_payload);
    for (size_t i = 0; i < droid_count; ++i) {
        size_t src = header_size + i * current_droid_size;
        size_t dst = header_size + i * previous_droid_size;
        memmove(bytes + dst, bytes + src, previous_droid_size);
    }
    memmove(bytes + previous_payload, bytes + current_payload,
            (size_t)length - current_payload);
    length -= (long)(current_payload - previous_payload);
    bytes[4] = 11; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    return length;
}

static long compact_v9_cells_to_v8(unsigned char *bytes, long length,
                                   int num_levels) {
    const size_t cell_count = (size_t)num_levels * MAP_WIDTH * MAP_HEIGHT;
    length = compact_v10_droid_names_to_v9(bytes, length);
    size_t read_at = 88u + 4u * 64u;
    size_t write_at = read_at;
    assert(length >= 0 && (size_t)length >= read_at + cell_count * 8u);
    for (size_t i = 0; i < cell_count; ++i) {
        memmove(bytes + write_at, bytes + read_at, 4u);
        read_at += 8u;
        write_at += 4u;
    }
    memmove(bytes + write_at, bytes + read_at, (size_t)length - read_at);
    length -= (long)(cell_count * 4u);
    bytes[4] = 8; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    return length;
}

static long compact_v7_cells_to_v6(unsigned char *bytes, long length,
                                   int num_levels) {
    const size_t cell_count = (size_t)num_levels * MAP_WIDTH * MAP_HEIGHT;
    size_t read_at = 84u + 4u * 64u;
    size_t write_at = read_at;
    assert(length >= 0 && (size_t)length >= read_at + cell_count * 4u);
    for (size_t i = 0; i < cell_count; ++i) {
        memmove(bytes + write_at, bytes + read_at, 2u);
        read_at += 4u;
        write_at += 2u;
    }
    memmove(bytes + write_at, bytes + read_at, (size_t)length - read_at);
    length -= (long)(cell_count * 2u);
    bytes[4] = 6; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    return length;
}

static long compact_v8_to_v7(unsigned char *bytes, long length) {
    assert(length > 88);
    memmove(bytes + 72u, bytes + 76u, (size_t)length - 76u);
    length -= 4;
    bytes[4] = 7; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    return length;
}

static void test_v6_save_compatibility(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_with_gm_params(&saved, 1, 0x15, 0, 1, 1));
    assert(save_game(&saved, &creatures, &puzzles, save_path));

    long length;
    unsigned char *bytes = read_saved_bytes(&length);
    length = compact_v9_cells_to_v8(bytes, length, saved.num_levels);
    length = compact_v8_to_v7(bytes, length);
    length = compact_v7_cells_to_v6(bytes, length, saved.num_levels);
    write_saved_bytes(bytes, length);
    free(bytes);

    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 1);
    assert(loaded.captive_gm_ax == 1); /* v6 predates the separate GM ax */
    assert(loaded.captive_gm_bx == 0 && loaded.captive_gm_cx == 1 &&
           loaded.captive_gm_dx == 1);
}

static void test_v9_droid_name_compatibility(void) {
    static GameState saved, loaded;
    static CreatureList creatures, loaded_creatures;
    static PuzzleList puzzles, loaded_puzzles;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_with_gm_params(
        &saved, 1, 0x15, 0, 1, 1));
    memcpy(saved.droids[0].name, "CAPTIVE-DROID-01234", 19);
    saved.droids[0].name[19] = '\0';
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    long length;
    unsigned char *bytes = read_saved_bytes(&length);
    saved.levels[0].cells[0][0].type = CELL_IRIS_OPEN;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    free(bytes);
    bytes = read_saved_bytes(&length);
    unsigned char *v11_bytes = malloc((size_t)length);
    assert(v11_bytes);
    memcpy(v11_bytes, bytes, (size_t)length);
    long v11_length = compact_v12_character_values_to_v11(v11_bytes, length);
    write_saved_bytes(v11_bytes, v11_length);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.levels[0].cells[0][0].type == CELL_IRIS_OPEN);
    assert(loaded.droids[0].character_values[0] == 0 &&
           loaded.droids[0].character_values[1] == 0 &&
           loaded.droids[0].character_values[2] == 0);
    free(v11_bytes);

    /* Iris cells were introduced in v11. Build the v9 fixture from a valid
     * pre-iris state so this compatibility check isolates the droid-name
     * layout change. */
    saved.levels[0].cells[0][0].type = CELL_FLOOR;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    free(bytes);
    bytes = read_saved_bytes(&length);
    length = compact_v10_droid_names_to_v9(bytes, length);
    write_saved_bytes(bytes, length);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(strcmp(loaded.droids[0].name, "CAPTIVE-DROID-0") == 0);
}

static void test_v5_save_compatibility(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_with_gm_params(&saved, 1, 0x15, 0, 1, 1));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    long length;
    unsigned char *bytes = read_saved_bytes(&length);
    length = compact_v9_cells_to_v8(bytes, length, saved.num_levels);
    length = compact_v8_to_v7(bytes, length);
    length = compact_v7_cells_to_v6(bytes, length, saved.num_levels);
    /* A v5 header has 18 u32 fields and predates GM parameter persistence. */
    memmove(bytes + 72u, bytes + 84u, (size_t)length - 84u);
    length -= 12;
    bytes[4] = 5; bytes[5] = 0; bytes[6] = 0; bytes[7] = 0;
    write_saved_bytes(bytes, length);
    free(bytes);

    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.mission == 1);
    assert(loaded.captive_gm_bx == 0 && loaded.captive_gm_cx == 0 &&
           loaded.captive_gm_dx == 0);
}

static void test_round_trip_preserves_inner_floor_transitions(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_mission_seeded(&saved, 1, 17));
    assert(saved.num_levels > 2);

    int down_x = -1, down_y = -1;
    for (int y = 0; y < MAP_HEIGHT && down_x < 0; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (saved.levels[1].cells[y][x].type == CELL_STAIRS_DOWN) {
                down_x = x;
                down_y = y;
                break;
            }
        }
    }
    assert(down_x >= 0 && down_y >= 0);
    saved.current_level = 1;
    saved.party_x = down_x;
    saved.party_y = down_y;
    assert(save_game(&saved, &creatures, &puzzles, save_path));

    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.current_level == 1);
    assert(loaded.party_x == down_x && loaded.party_y == down_y);
    assert(game_state_change_floor(&loaded, 1));
    assert(loaded.current_level == 2);
    assert(game_state_change_floor(&loaded, -1));
    assert(loaded.current_level == 1);

    int up_x = -1, up_y = -1;
    for (int y = 0; y < MAP_HEIGHT && up_x < 0; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (loaded.levels[1].cells[y][x].type == CELL_STAIRS_UP) {
                up_x = x;
                up_y = y;
                break;
            }
        }
    }
    assert(up_x >= 0 && up_y >= 0);
    loaded.party_x = up_x;
    loaded.party_y = up_y;
    assert(game_state_change_floor(&loaded, -1));
    assert(loaded.current_level == 0);
    assert(game_state_change_floor(&loaded, 1));
    assert(loaded.current_level == 1);
}

static void test_corrupt_save_preserves_state(void) {
    static GameState before, target;
    static CreatureList creatures, target_creatures;
    static PuzzleList puzzles, target_puzzles;
    test_game_state_init_with_droids(&before, GAME_CAPTIVE, 1);
    before.base_id = 3;
    game_state_new_mission(&before, 17);
    assert(save_game_v17_fixture(&before, &creatures, &puzzles, save_path));

    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    assert(fputc(0, file) != EOF);
    assert(fclose(file) == 0);

    test_game_state_init_with_droids(&target, GAME_CAPTIVE, 1);
    target.mission = 99;
    target.party_x = 55;
    assert(!load_game(&target, &target_creatures, &target_puzzles, save_path));
    assert(target.mission == 99 && target.party_x == 55);
}

static void test_truncated_checkpoint_preserves_state(bool navigation) {
    static GameState saved, target, original_target;
    static CreatureList creatures, target_creatures, original_creatures;
    static PuzzleList puzzles, target_puzzles, original_puzzles;
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    if (navigation) {
        saved.mode = STATE_HOLAMAP;
        saved.captive_view_valid = 1u;
        saved.captive_view_scale = 3u;
    } else {
        assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    }
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    FILE *file = fopen(save_path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 256 && fseek(file, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length);
    assert(fclose(file) == 0);
    test_game_state_init_with_droids(&target, GAME_CAPTIVE, 1);
    target.mission = 99;
    original_target = target;
    original_creatures = target_creatures;
    original_puzzles = target_puzzles;
    /* Check every header boundary, evenly spaced payload cuts, and the tail. */
    for (unsigned sample = 0; sample < 208u; ++sample) {
        size_t cut = sample < 128u ? sample : sample < 192u
            ? (size_t)length * (sample - 128u) / 64u
            : (size_t)length - (sample - 191u);
        file = fopen(save_path, "wb");
        assert(file && fwrite(bytes, 1, cut, file) == cut && fclose(file) == 0);
        assert(!load_game(&target, &target_creatures, &target_puzzles, save_path));
        assert(memcmp(&target, &original_target, sizeof(target)) == 0);
        assert(memcmp(&target_creatures, &original_creatures, sizeof(target_creatures)) == 0);
        assert(memcmp(&target_puzzles, &original_puzzles, sizeof(target_puzzles)) == 0);
    }
    free(bytes);
}

static void test_load_recomputes_derived_weapon_damage(void) {
    GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    saved.droids[0].weapons[0] = 13; /* KNUCKLE-DUSTER */
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));

    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    /* v9 header is 22 little-endian u32 fields; weapon_damage is the final
     * two bytes of the first 64-byte droid record. */
    assert(fseek(file, 88 + 62, SEEK_SET) == 0);
    assert(fputc(0xFF, file) != EOF && fputc(0xFF, file) != EOF);
    assert(fclose(file) == 0);

    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.droids[0].weapons[0] == 13);
    assert(loaded.droids[0].weapon_damage != UINT16_MAX);
}

static void test_trailing_save_bytes_rejected(void) {
    GameState saved;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));

    FILE *file = fopen(save_path, "ab");
    assert(file != NULL);
    assert(fwrite("X", 1, 1, file) == 1);
    assert(fclose(file) == 0);

    GameState loaded;
    CreatureList loaded_creatures = {0};
    PuzzleList loaded_puzzles = {0};
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_unknown_item_id_rejected(void) {
    GameState saved;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    game_state_new_mission(&saved, 1);
    saved.droids[0].items[0] = 255;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));

    saved.droids[0].items[0] = 0;
    saved.levels[0].cells[0][0].item_id = 255;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
}

static void test_droid_slots_use_matching_item_categories(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);

    for (int i = 0; i < 6; i++)
        assert(gs.droids[0].body_parts[i] == (uint8_t)(i + 1));
    assert(save_game(&gs, &creatures, &puzzles, save_path));

    gs.droids[0].body_parts[0] = 18; /* handgun cannot occupy armor slot */
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.droids[0].body_parts[0] = 1;
    gs.droids[0].body_parts[0] = 6; /* hand armor cannot occupy head slot */
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.droids[0].body_parts[0] = 1;
    gs.droids[0].weapons[0] = 2; /* chest armor cannot occupy weapon slot */
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_state_load_would_reject(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.party_x = MAP_WIDTH;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.party_x = 0;
    gs.generators_destroyed = 2;
    gs.generators_total = 1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.generators_destroyed = 0;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .x = 1, .y = 1, .level = 0,
        .hp = -1, .hp_max = 10
    };
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_header_identifies_dungeon_continue(void) {
    char path[100];
    int length = snprintf(path, sizeof(path), "%s.header", save_path);
    assert(length > 0 && (size_t)length < sizeof(path));
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    combat_init(&creatures);
    puzzle_init(&puzzles);
    assert(save_game_v17_fixture(&gs, &creatures, &puzzles, path));
    assert(save_game_is_captive_dungeon(path));

    FILE *f = fopen(path, "r+b");
    assert(f);
    assert(fseek(f, 40L, SEEK_SET) == 0); /* num_levels */
    uint8_t zero_levels[4] = {0, 0, 0, 0};
    assert(fwrite(zero_levels, 1, sizeof(zero_levels), f) == sizeof(zero_levels));
    assert(fclose(f) == 0);
    assert(!save_game_is_captive_dungeon(path));
    remove(path);
}

static void test_save_rejects_invalid_droid_runtime_state(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);

    gs.droids[0].shield = 255;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.droids[0].shield = 58;
    gs.droids[0].shield_hp = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.droids[0].shield_hp = 10;
    gs.droids[0].status = 0x80;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_creature_overlap(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 2;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = gs.party_x, .y = gs.party_y, .level = gs.current_level,
        .active = true
    };
    assert(!save_game(&gs, &creatures, &puzzles, save_path));

    creatures.creatures[0].x = 2;
    creatures.creatures[0].y = 1;
    creatures.creatures[1] = creatures.creatures[0];
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_invalid_identifiers(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);

    gs.mission = 0;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    gs.mission = 1;
    gs.base_id = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_invalid_puzzle(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_BUTTON, .x = MAP_WIDTH, .y = 1,
        .level = 0, .face = DIR_NORTH, .target_x = -1, .target_y = -1
    };
    assert(!save_game(&gs, &creatures, &puzzles, save_path));

    puzzles.puzzles[0].x = 1;
    puzzles.puzzles[0].target_y = MAP_HEIGHT;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));

    puzzles.puzzles[0].target_y = 1;
    puzzles.puzzles[0].target_x = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));

    puzzles.puzzles[0].target_x = 1;
    puzzles.puzzles[0].target_y = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_invalid_creature_damage(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 1;
    creatures.creatures[0].type = CREATURE_ALIEN1;
    creatures.creatures[0].hp = 10;
    creatures.creatures[0].hp_max = 10;
    creatures.creatures[0].x = 1;
    creatures.creatures[0].y = 1;
    creatures.creatures[0].level = 0;
    creatures.creatures[0].damage_min = -1;
    creatures.creatures[0].damage_max = 10;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_negative_creature_defense(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = 1, .y = 1, .level = 0, .defense = -1
    };
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_invalid_creature_runtime_fields(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = 1, .y = 1, .level = 0, .active = true,
        .speed = 61
    };
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].speed = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].speed = 0;
    creatures.creatures[0].range = 8;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].range = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].range = 0;
    creatures.creatures[0].cooldown = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].cooldown = 0;
    creatures.creatures[0].active = false;
    creatures.creatures[0].hp = 10;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].hp = 0;
    creatures.creatures[0].respawn_timer = 0;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
    creatures.creatures[0].respawn_timer = -1;
    assert(!save_game(&gs, &creatures, &puzzles, save_path));
}

static void test_save_rejects_blocked_runtime_positions(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);

    gs.levels[gs.current_level].cells[gs.party_y][gs.party_x].type = CELL_WALL;
    assert(!save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));

    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = gs.party_x, .y = gs.party_y, .level = gs.current_level,
        .active = true,
    };
    gs.levels[gs.current_level].cells[gs.party_y][gs.party_x].type = CELL_DOOR;
    assert(!save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));

    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 0;
    assert(save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));
    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    long cell_offset = 88L + 4L * 72L +
        ((long)gs.current_level * MAP_HEIGHT * MAP_WIDTH +
         (long)gs.party_y * MAP_WIDTH + gs.party_x) * 8L;
    assert(fseek(file, cell_offset, SEEK_SET) == 0);
    assert(fputc(CELL_WALL, file) != EOF);
    assert(fclose(file) == 0);
    GameState loaded;
    CreatureList loaded_creatures = {0};
    PuzzleList loaded_puzzles = {0};
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_load_rejects_partial_gm_source_metadata(void) {
    GameState gs, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&gs, 1));
    assert(gs.levels[0].cells[0][0].gm_source_type != UINT16_MAX);
    assert(save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));

    /* A v9 cell stores type/item/output/aux, then the source-type and
     * selector words. Mark the source unknown but leave a known selector. */
    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    const long cell_zero = 88L + 4L * 72L;
    assert(fseek(file, cell_zero + 4L, SEEK_SET) == 0);
    assert(fputc(0xFF, file) != EOF && fputc(0xFF, file) != EOF);
    assert(fseek(file, cell_zero + 6L, SEEK_SET) == 0);
    assert(fputc(0, file) != EOF && fputc(0, file) != EOF);
    assert(fclose(file) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_load_rejects_noncanonical_creature_flag(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .hp = 10, .hp_max = 10,
        .x = 1, .y = 1, .level = 0, .active = true
    };
    gs.levels[0].cells[1][1].type = CELL_FLOOR;
    assert(save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));

    /* Header (88) + four 64-byte droids + all serialized dungeon levels. */
    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    long creature_offset = 88L + 4L * 72L +
                            (long)gs.num_levels * MAP_WIDTH * MAP_HEIGHT * 9L;
    /* Creature v5: type(4), hp fields(8), damage/defense(6), speed/range(2),
     * coordinates/level(12), cooldown(1), active(1). */
    assert(fseek(file, creature_offset + 29, SEEK_SET) == 0);
    assert(fputc(2, file) != EOF);
    assert(fclose(file) == 0);

    GameState loaded;
    CreatureList loaded_creatures = {0};
    PuzzleList loaded_puzzles = {0};
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_load_rejects_noncanonical_puzzle_flag(void) {
    GameState gs;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_LEVER, .x = 1, .y = 1, .level = 0,
        .face = DIR_NORTH, .target_x = -1, .target_y = -1,
        .solved = false
    };
    assert(save_game_v17_fixture(&gs, &creatures, &puzzles, save_path));

    FILE *file = fopen(save_path, "r+b");
    assert(file != NULL);
    long puzzle_offset = 88L + 4L * 72L +
        (long)gs.num_levels * MAP_WIDTH * MAP_HEIGHT * 9L;
    /* Puzzle v5: solved is the final byte after type, four coordinates,
     * state, solution and two target coordinates. */
    assert(fseek(file, puzzle_offset + 30, SEEK_SET) == 0);
    assert(fputc(2, file) != EOF);
    assert(fclose(file) == 0);

    GameState loaded;
    CreatureList loaded_creatures = {0};
    PuzzleList loaded_puzzles = {0};
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
}

static void test_puzzle_interact_rejects_invalid_state(void) {
    PuzzleList puzzles = {0};
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    assert(!puzzle_interact(NULL, &gs, 0, 0, 0));
    assert(!puzzle_interact(&puzzles, NULL, 0, 0, 0));
    puzzle_check_step(NULL, &gs, 0, 0);
    assert(!puzzle_get_clipboard_hint(NULL, &gs, 0, 0, 0, NULL, 0));

    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_BUTTON, .x = 1, .y = 1, .level = gs.current_level,
        .face = DIR_NORTH, .target_x = MAP_WIDTH, .target_y = 1
    };
    assert(puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));

    puzzles.puzzles[0].type = PUZZLE_FLOOR_TRAP;
    gs.selected_droid = 99;
    assert(!puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));

    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_POWER_SOCKET, .x = 1, .y = 1, .level = gs.current_level,
        .face = DIR_NORTH, .state = 3
    };
    assert(!puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));
    assert(puzzles.puzzles[0].state == 3);
}

static void test_power_socket_recharges_420_energy(void) {
    size_t module_size = 0xe3f0u + 0x9c52u;
    uint8_t *module = calloc(module_size, 1u);
    assert(module);
    module[0xe3f0u + 0x9ba8u + 3u] = 20u;
    assert(combat_captive_configure_components(module, module_size));
    free(module);
    PuzzleList puzzles = {0};
    GameState gs;
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    gs.selected_droid = 0;
    gs.droids[0].energy = 100;
    gs.droids[0].energy_max = 1000;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].captive_components[0][1] = 11u;
    gs.droids[0].captive_energy_fraction = 77u;
    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_POWER_SOCKET, .x = 1, .y = 1, .level = gs.current_level,
        .face = DIR_NORTH, .state = 1
    };

    assert(puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));
    assert(gs.droids[0].energy == 520);
    unsigned packed = ((unsigned)gs.droids[0].captive_components[0][2] << 8u) |
                      gs.droids[0].captive_components[0][3];
    assert(((packed >> 6u) & 127u) == (((520u << 8u) | 77u) >> 9u) / 20u);
    assert(gs.droids[0].captive_energy_fraction == 77u);
    assert(puzzles.puzzles[0].state == 0);

    gs.droids[0].energy = 900;
    puzzles.puzzles[0].state = 1;
    assert(puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));
    assert(gs.droids[0].energy == 1000);
    assert(gs.droids[0].captive_energy_fraction == 0u);
    gs.droids[0].captive_disabled = true;
    gs.droids[0].energy = 0;
    puzzles.puzzles[0].state = 1;
    assert(!puzzle_interact(&puzzles, &gs, 1, 1, DIR_NORTH));
    assert(gs.droids[0].energy == 0 && puzzles.puzzles[0].state == 1);
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_binary_lever_hint_uses_bit_zero(void) {
    PuzzleList puzzles = {0};
    GameState gs;
    char hint[64];
    test_game_state_init_with_droids(&gs, GAME_CAPTIVE, 1);
    game_state_new_mission(&gs, 1);
    puzzles.num_puzzles = 1;
    puzzles.puzzles[0] = (Puzzle){
        .type = PUZZLE_LEVER, .x = 1, .y = 1, .level = gs.current_level,
        .face = DIR_NORTH, .solution = 2
    };

    assert(puzzle_get_clipboard_hint(&puzzles, &gs, 1, 1, DIR_NORTH,
                                     hint, (int)sizeof(hint)));
    assert(strcmp(hint, "Solution: OFF") == 0);
}

static void test_captive_waypoint_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    assert(!game_state_captive_return_ready(&saved));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(!game_state_captive_return_ready(&loaded));
    int landing_x = saved.party_x, landing_y = saved.party_y;
    saved.captive_route_index = 1u;
    assert(game_state_relocate_party(&saved, 22, 22));
    assert(game_state_captive_setup_pending(&saved));
    assert(!game_state_captive_return_ready(&saved));
    assert(game_state_relocate_party(&saved, landing_x, landing_y));
    assert(!game_state_captive_setup_pending(&saved));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(!game_state_captive_return_ready(&loaded));
}

static void test_captive_setup_phase_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    saved.captive_route_index = 1u;
    assert(game_state_relocate_party(&saved, saved.captive_setup_x, saved.captive_setup_y));
    assert(game_state_captive_advance_setup(&saved));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_gm_cx == 0u && loaded.captive_route_index == 1u);
    assert(loaded.party_x == saved.party_x && loaded.party_y == saved.party_y);
    assert(!game_state_captive_setup_pending(&loaded));
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            const MapCell *a = &saved.levels[0].cells[y][x];
            const MapCell *b = &loaded.levels[0].cells[y][x];
            assert(a->type == b->type && a->captive_code == b->captive_code &&
                   a->captive_aux == b->captive_aux &&
                   a->gm_source_type == b->gm_source_type &&
                   a->gm_selector == b->gm_selector &&
                   a->captive_iris_index == b->captive_iris_index);
        }
    }
}

static void test_v13_save_compatibility(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            saved.levels[0].cells[y][x].flags &= (uint8_t)~MAP_CELL_FLAG_VISITED;
    saved.move_cooldown = 2;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    downgrade_current_save(13);
    assert(save_game_is_captive_dungeon(save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.move_cooldown == 2);
    assert(!(loaded.levels[0].cells[loaded.party_y][loaded.party_x].flags &
             MAP_CELL_FLAG_VISITED));
}

static void test_setup_target_checkpoint(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    saved.captive_route_index = 1u;
    assert(game_state_relocate_party(&saved, saved.captive_setup_x, saved.captive_setup_y));
    assert(game_state_captive_setup_pending(&saved));
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(game_state_captive_setup_pending(&loaded));
    assert(game_state_captive_advance_setup(&saved));
    assert(game_state_captive_advance_setup(&loaded));
    assert(saved.captive_gm_cx == 0u && loaded.captive_gm_cx == 0u);
    assert(saved.party_x == loaded.party_x && saved.party_y == loaded.party_y);
    assert(memcmp(&saved.levels[0], &loaded.levels[0], sizeof(saved.levels[0])) == 0);
    assert(!game_state_captive_setup_pending(&loaded));
}

static void test_turn_clears_camera_preview(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.captive_runtime_active = 1u;
    gs.party_dir = DIR_NORTH;
    gs.captive_runtime.return_clock.phase = 4u;
    gs.captive_runtime.camera_preview = true;
    gs.captive_runtime.camera_preview_direction = DIR_NORTH;
    assert(game_state_turn_party(&gs, 4));
    assert(gs.captive_runtime.camera_preview && gs.party_dir == DIR_NORTH);
    assert(game_state_turn_party(&gs, -1));
    assert(!gs.captive_runtime.camera_preview && gs.party_dir == DIR_WEST);
    assert(gs.captive_runtime.return_clock.phase == 4u);
    assert(game_state_turn_party(&gs, 1) && gs.party_dir == DIR_NORTH);
    assert(!game_state_turn_party(NULL, 1));
}

static void test_live_passage_cell_round_trip(void) {
    static GameState saved, loaded;
    for (unsigned variant = 0u; variant < 4u; ++variant) {
        CreatureList creatures = {0}, loaded_creatures = {0};
        PuzzleList puzzles = {0}, loaded_puzzles = {0};
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
        CaptiveGmWork *work = malloc(sizeof(*work));
        assert(work);
        captive_gm_generate(work, 0u, 0u, 2u, 0u);
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
            (CaptiveSpawnClock){0}, &slots, 0u, 0u));
        saved.captive_runtime_active = 1u;
        free(work);
        MapCell *passage = NULL;
        int px = -1, py = -1;
        for (int y = 0; y < MAP_HEIGHT && !passage; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x) {
                MapCell *cell = &saved.levels[0].cells[y][x];
                if (cell->type == CELL_FLOOR && x != saved.party_x && y != saved.party_y) {
                    passage = cell; px = x; py = y; break;
                }
            }
        assert(passage);
        /* Supply a GM input that translates to the passage code. The generated
         * fixture need not contain this uncommon tile. */
        passage->gm_source_type = (variant & 1u) ? 0x232cu : 0x0024u;
        passage->gm_selector = 1u;
        passage->captive_code = captive_gm_translate_cell(
            (uint8_t)passage->gm_source_type, (uint8_t)(passage->gm_source_type >> 8u), 1u);
        assert(passage->captive_code == (0x22u + (variant & 1u)));
        if (variant & 2u) passage->flags |= 0x80u;
        uint8_t original = passage->captive_code;
        passage->captive_code = (uint8_t)(original - 2u);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[py][px].captive_code == passage->captive_code);
        assert(loaded.levels[0].cells[py][px].gm_source_type == passage->gm_source_type);
        assert((loaded.levels[0].cells[py][px].flags & 0x80u) == (passage->flags & 0x80u));
        /* Other changes to the authenticated low bits remain invalid. */
        passage->captive_code = (uint8_t)(original - 4u);
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
    }
}

static void test_directional_wall_party_save(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, loaded_actors = {0};
    PuzzleList level_puzzles = {0}, loaded_puzzles = {0};
    const uint8_t sources[] = {0x26u, 0x30u, 0x2fu};
    const uint8_t codes[] = {0x1cu, 0x3cu, 0x30u};
    for (unsigned i = 0u; i < sizeof(sources); ++i) {
        test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
        assert(game_state_new_captive_mission_with_gm_params(&saved, 1, 0, 0, 0, 0));
        CaptiveGmWork *work = malloc(sizeof(*work));
        CaptiveCappoPlacementSlots slots;
        assert(work && captive_cappo_placement_reset(&slots, 0u));
        captive_gm_generate(work, 0u, 0u, 0u, 0u);
        assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
            (CaptiveSpawnClock){0}, &slots, 0u, 0u));
        free(work);
        saved.captive_runtime_active = 1u;
        bool moved = false;
        for (int y = 1; y < MAP_HEIGHT && !moved; ++y) {
            for (int x = 1; x < MAP_WIDTH - 1 && !moved; ++x) {
                MapCell *origin = &saved.levels[0].cells[y][x];
                MapCell *target = &saved.levels[0].cells[y][x + 1];
                if (origin->type != CELL_FLOOR || (target->flags & 0x80u)) continue;
                assert(game_state_relocate_party(&saved, x, y));
                MapCell original = *target;
                target->gm_source_type = sources[i];
                target->gm_selector = 1u;
                target->captive_code = captive_gm_translate_cell(sources[i], 0u, 1u);
                target->type = CELL_WALL;
                assert((target->captive_code & 0x7fu) == codes[i]);
                if (game_state_can_move_party(&saved, 1, 0))
                    moved = game_state_move_party(&saved, 1, 0);
                if (!moved) *target = original;
            }
        }
        assert(moved);
        assert(save_game(&saved, &actors, &level_puzzles, save_path));
        assert(load_game(&loaded, &loaded_actors, &loaded_puzzles, save_path));
        assert(loaded.party_x == saved.party_x && loaded.party_y == saved.party_y);
        assert(loaded.levels[0].cells[loaded.party_y][loaded.party_x].captive_code == codes[i]);
        saved.captive_runtime.party_marker_underlay = true;
        assert(!save_game(&saved, &actors, &level_puzzles, save_path));
    }
}

static void test_dungeon_runtime_round_trip(void) {
    static GameState saved, loaded;
    CreatureList creatures = {0}, loaded_creatures = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    assert(combat_import_captive_gm_entities(&saved, &creatures));
    assert(creatures.num_creatures > 0 && creatures.creatures[0].captive_group_offset);
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 0u, 0u, 2u, 0u);
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 16u;
    CaptiveSpawnClock clock = {.random_word = 42u, .mode_word = 1u};
    assert(captive_dungeon_runtime_init(&saved.captive_runtime, work, clock,
                                        &slots, 17u, 1u));
    saved.captive_runtime_active = 1u;
    /* A nonlethal hit must survive both saving and rematerialization. */
    {
        static GameState probe;
        static CreatureList actors;
        probe = saved;
        actors = creatures;
        int index = -1;
        for (int i = 0; i < actors.num_creatures; ++i) {
            Creature *c = &actors.creatures[i];
            if (c->active && c->captive_group_offset && c->hp > 32 && c->x > 0) {
                index = i;
                break;
            }
        }
        assert(index >= 0);
        Creature *target = &actors.creatures[index];
        for (int i = 0; i < actors.num_creatures; ++i)
            if (i != index) actors.creatures[i].active = false;
        probe.current_level = 0;
        probe.party_x = target->x - 1;
        probe.party_y = target->y;
        probe.party_dir = DIR_EAST;
        probe.levels[0].cells[probe.party_y][probe.party_x].type = CELL_FLOOR;
        probe.levels[0].cells[target->y][target->x].type = CELL_FLOOR;
        memset(&probe.droids[0], 0, sizeof(probe.droids[0]));
        probe.droids[0].chip_installed = true;
        probe.droids[0].energy = 100;
        probe.droids[0].weapons[0] = 13u;
        probe.droids[0].weapon_damage = 0x0101u;
        probe.captive_runtime.combat_random = UINT16_MAX;
        int before = target->hp;
        assert(combat_droid_attack(&probe, &actors, 0));
        assert(target->hp > 0 && target->hp < before);
        uint8_t species;
        uint16_t hp;
        assert(captive_dungeon_schedule_instance_stats(&probe.captive_runtime.schedule,
            target->captive_group_offset, target->captive_group_instance, &species, &hp));
        assert(hp == target->hp);
        /* Simulate an older save with a damaged actor and unchanged schedule. */
        probe = saved;
        actors = creatures;
        actors.creatures[index].hp = (int16_t)(before - 1);
        assert(save_game(&probe, &actors, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(captive_dungeon_schedule_instance_stats(&loaded.captive_runtime.schedule,
            actors.creatures[index].captive_group_offset,
            actors.creatures[index].captive_group_instance, &species, &hp));
        assert(hp == before - 1);
        /* CAPPO health is an unsigned word. Preserve its high bit through
         * actor materialization, damage and the save trailer. */
        probe = saved;
        actors = creatures;
        target = &actors.creatures[index];
        CaptiveDungeonSchedule *schedule = &probe.captive_runtime.schedule;
        size_t at = target->captive_group_offset - CAPTIVE_DUNGEON_RECORD_START;
        size_t instance = at + 8u + 8u * target->captive_group_instance;
        schedule->records[instance + 2u] = (uint8_t)60000u;
        schedule->records[instance + 3u] = (uint8_t)(60000u >> 8u);
        schedule->initial_health[at / 8u + target->captive_group_instance] = 60000u;
        target->hp = target->hp_max = 60000u;
        assert(save_game(&probe, &actors, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded_creatures.creatures[index].hp == 60000u &&
               loaded_creatures.creatures[index].hp_max == 60000u);
        actors = loaded_creatures;
        probe = loaded;
        target = &actors.creatures[index];
        probe.party_x = target->x - 1;
        probe.party_y = target->y;
        probe.party_dir = DIR_EAST;
        probe.levels[0].cells[probe.party_y][probe.party_x].type = CELL_FLOOR;
        probe.levels[0].cells[target->y][target->x].type = CELL_FLOOR;
        probe.droids[0].chip_installed = true;
        probe.droids[0].energy = 100;
        probe.droids[0].weapons[0] = 13u;
        probe.droids[0].weapon_damage = 0x2104u;
        probe.captive_runtime.combat_random = UINT16_MAX;
        for (int i = 0; i < actors.num_creatures; ++i)
            if (i != index) actors.creatures[i].active = false;
        assert(combat_droid_attack(&probe, &actors, 0));
        assert(target->hp < 60000u && target->hp > 32767u);
    }
    saved.captive_waypoint_valid = 1u;
    saved.captive_waypoint_x = 23u;
    saved.captive_waypoint_y = 18u;
    saved.captive_saved_guide = 3u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_waypoint_valid && loaded.captive_waypoint_x == 23u &&
           loaded.captive_waypoint_y == 18u && loaded.captive_saved_guide == 3u);
    saved.captive_saved_guide = 4u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_saved_guide = 0u;
    assert(!loaded.map_overlay);
    saved.map_overlay = true;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.map_overlay && loaded.captive_waypoint_valid);
    saved.captive_waypoint_valid = 0u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.map_overlay && !loaded.captive_waypoint_valid);
    saved.map_overlay = false;
    uint8_t previous_item = saved.droids[3].items[9];
    saved.droids[3].items[9] = ITEM_ID_PLANET_PROBE;
    saved.captive_saved_probe_view = 41u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_probe_view == 41u &&
           loaded.droids[3].items[9] == ITEM_ID_PLANET_PROBE);
    saved.droids[3].items[9] = previous_item;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    bool old_components_valid = saved.droids[3].captive_components_valid;
    saved.droids[3].captive_components_valid = true;
    saved.droids[3].items[9] = 0u;
    uint8_t old_primary[4];
    memcpy(old_primary, saved.droids[3].captive_components[9], 4u);
    memcpy(saved.droids[3].captive_components[9], (uint8_t[]){0u, 91u, 0u, 0u}, 4u);
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_probe_view == 41u &&
           loaded.droids[3].captive_components[9][1] == 91u);
    memcpy(saved.droids[3].captive_components[9], old_primary, 4u);
    saved.droids[3].items[9] = previous_item;
    uint8_t old_bank[4];
    memcpy(old_bank, saved.droids[3].captive_carried_extra[22], 4u);
    memcpy(saved.droids[3].captive_carried_extra[22], (uint8_t[]){0u, 91u, 0u, 0u}, 4u);
    saved.captive_saved_probe_view = 133u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_saved_probe_view == 133u &&
           loaded.droids[3].captive_carried_extra[22][1] == 91u);
    saved.droids[3].captive_carried_extra[22][2] = 1u;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    memcpy(saved.droids[3].captive_carried_extra[22], old_bank, 4u);
    saved.droids[3].captive_components_valid = old_components_valid;
    saved.captive_saved_probe_view = 0u;
    saved.captive_waypoint_valid = 1u;
    /* A v22 waypoint used to reopen the map on load. The same byte was
     * strictly boolean in that version. */
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    {
        FILE *file = fopen(save_path, "rb");
        assert(file && fseek(file, 0, SEEK_END) == 0);
        long length = ftell(file);
        assert(length > 474 && fseek(file, 0, SEEK_SET) == 0);
        unsigned char *bytes = malloc((size_t)length);
        assert(bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length);
        assert(fclose(file) == 0);
        size_t fixture_length = (size_t)length;
        strip_bank_probe_view(bytes, &fixture_length);
        length = (long)fixture_length;
        size_t at = 0;
        while (at + 474u <= (size_t)length &&
               (memcmp(bytes + at, "OST1", 4) || bytes[at + 4] != 24u)) ++at;
        assert(at + 474u <= (size_t)length && bytes[at + 471u] == 1u);
        bytes[at + 4] = 22u;
        bytes[at + 471u] = 2u;
        write_test_save_with_crc(bytes, (size_t)length);
        assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        bytes[at + 471u] = 1u;
        write_test_save_with_crc(bytes, (size_t)length);
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.map_overlay && loaded.captive_waypoint_valid);
        bytes[at + 4] = 23u;
        bytes[at + 471u] = 4u;
        write_test_save_with_crc(bytes, (size_t)length);
        assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        free(bytes);
    }
    saved.captive_waypoint_y = MAP_HEIGHT;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    saved.captive_waypoint_valid = 0u;
    /* Two native groups can occupy the same cell after its marker clears. */
    {
        static GameState original;
        static CreatureList original_creatures;
        original = saved;
        original_creatures = creatures;
        int first = -1, second = -1;
        for (int i = 0; i < creatures.num_creatures; ++i) {
            Creature *c = &creatures.creatures[i];
            if (!c->active || !c->captive_group_offset) continue;
            if (first < 0) first = i;
            else if (c->captive_group_offset != creatures.creatures[first].captive_group_offset) {
                second = i;
                break;
            }
        }
        assert(first >= 0 && second >= 0);
        Creature target = creatures.creatures[first];
        uint16_t offset = creatures.creatures[second].captive_group_offset;
        size_t at = offset - CAPTIVE_DUNGEON_RECORD_START;
        saved.captive_runtime.schedule.records[at] = (uint8_t)target.x;
        saved.captive_runtime.schedule.records[at + 1u] = (uint8_t)target.y;
        for (int i = 0; i < creatures.num_creatures; ++i)
            if (creatures.creatures[i].captive_group_offset == offset) {
                creatures.creatures[i].x = target.x;
                creatures.creatures[i].y = target.y;
            }
        saved.levels[0].cells[target.y][target.x].flags &= 0x7fu;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded_creatures.creatures[second].x == target.x &&
               loaded_creatures.creatures[second].y == target.y);
        creatures.creatures[second].captive_group_offset = 0u;
        creatures.creatures[second].captive_group_instance = 0u;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        saved = original;
        creatures = original_creatures;
    }
    /* A timed iris can close after the party has entered it. */
    {
        static GameState on_iris;
        on_iris = saved;
        int ix = -1, iy = -1;
        for (int y = 0; y < MAP_HEIGHT && ix < 0; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x) {
                const MapCell *candidate = &on_iris.levels[0].cells[y][x];
                if (candidate->type != CELL_FLOOR || (candidate->flags & 0x80u) ||
                    (x == on_iris.party_x && y == on_iris.party_y)) continue;
                bool occupied = false;
                for (int i = 0; i < creatures.num_creatures; ++i)
                    if (creatures.creatures[i].level == 0 && creatures.creatures[i].x == x &&
                        creatures.creatures[i].y == y) occupied = true;
                if (!occupied) { ix = x; iy = y; break; }
            }
        assert(ix >= 0);
        MapCell *panel = &on_iris.levels[0].cells[iy][ix];
        panel->gm_source_type = 0x0415u;
        panel->gm_selector = 1u;
        panel->captive_iris_index = 9u;
        panel->captive_code = 0x54u;
        panel->type = CELL_IRIS_OPEN;
        on_iris.captive_runtime.map_carved = true;
        assert(game_state_relocate_party(&on_iris, ix, iy));
        /* Closing the panel leaves its animated raw passage open until the
         * timer expires. The party may have crossed during that interval. */
        panel->type = CELL_IRIS_LOCKED_0;
        assert(save_game(&on_iris, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.party_x == ix && loaded.party_y == iy);
        assert(loaded.levels[0].cells[iy][ix].captive_code == 0x54u);
        assert(loaded.levels[0].cells[iy][ix].type == CELL_IRIS_LOCKED_0);
        panel->captive_code = 0x44u;
        panel->type = CELL_IRIS_LOCKED_0;
        assert(save_game(&on_iris, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.party_x == ix && loaded.party_y == iy);
        assert(loaded.levels[0].cells[iy][ix].type == CELL_IRIS_LOCKED_0);
        panel->flags &= 0x7fu;
        assert(!save_game(&on_iris, &creatures, &puzzles, save_path));
    }
    /* A generated link must retain its consumed record and map changes
     * when saving after the party crosses it. */
    {
        static GameState linked, before;
        CreatureList linked_actors = {0};
        static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
        bool crossed = false;
        for (unsigned parameter = 0u; parameter < 32u && !crossed; ++parameter) {
            test_game_state_init_with_droids(&linked, GAME_CAPTIVE, 1);
            if (!game_state_new_captive_mission_with_gm_params(&linked, 1, 1u,
                    (uint16_t)parameter, 0u, 0u)) continue;
            captive_gm_generate(work, 1u, (uint16_t)parameter, 0u, 0u);
            assert(captive_dungeon_runtime_init(&linked.captive_runtime, work, clock,
                                               &slots, 17u, 1u));
            linked.captive_runtime_active = 1u;
            size_t skipped = 0u;
            memset(&linked_actors, 0, sizeof(linked_actors));
            if (combat_import_captive_native_groups(&linked, &linked_actors, &skipped) !=
                CAPTIVE_IMPORT_OK) continue;
            for (unsigned i = 0u; i < 16u && !crossed; ++i) {
                const uint8_t *link = linked.captive_runtime.links + i * 6u;
                if (link[0] >= MAP_WIDTH || link[1] >= MAP_HEIGHT ||
                    link[2] >= MAP_WIDTH || link[3] >= MAP_HEIGHT ||
                    (linked.levels[0].cells[link[1]][link[0]].captive_code & 0x7fu) != 0x36u)
                    continue;
                for (unsigned d = 0u; d < 4u && !crossed; ++d) {
                    int x = (int)link[0] - dx[d], y = (int)link[1] - dy[d];
                    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                        (linked.levels[0].cells[y][x].flags & 0x80u)) continue;
                    before = linked;
                    if (game_state_relocate_party(&linked, x, y) &&
                        game_state_move_party(&linked, dx[d], dy[d]) &&
                        linked.party_x == link[2] && linked.party_y == link[3]) {
                        assert(linked.captive_runtime.links[i * 6u] == 0xffu);
                        assert(save_game(&linked, &linked_actors, &puzzles, save_path));
                        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
                        assert(loaded.party_x == linked.party_x && loaded.party_y == linked.party_y &&
                            loaded.captive_runtime.map_carved &&
                            !memcmp(loaded.captive_runtime.links, linked.captive_runtime.links,
                                    sizeof(linked.captive_runtime.links)));
                        const MapCell *destination =
                            &loaded.levels[0].cells[loaded.party_y][loaded.party_x];
                        assert(destination->captive_code == 0u &&
                               (destination->flags & 0x80u) &&
                               loaded.captive_runtime.links[i * 6u + 1u] <= 0x7fu);
                        crossed = true;
                    }
                    linked = before;
                }
            }
        }
        assert(crossed);
        captive_gm_generate(work, 0u, 0u, 2u, 0u);
    }
    /* A scheduled actor can share an unmarked cell with the party. */
    {
        static GameState original;
        original = saved;
        int index = -1;
        for (int i = 0; i < creatures.num_creatures; ++i) {
            const Creature *actor = &creatures.creatures[i];
            const MapCell *cell = &saved.levels[0].cells[actor->y][actor->x];
            CaptiveGmSpawnGroup group;
            uint8_t species;
            if (actor->active && actor->captive_group_offset &&
                cell->type == CELL_FLOOR &&
                captive_dungeon_schedule_group_at(&saved.captive_runtime.schedule,
                    actor->captive_group_offset, &group, &species) &&
                !(group.header_bytes[1] & 4u) &&
                (actor->x != saved.party_x || actor->y != saved.party_y)) {
                index = i;
                break;
            }
        }
        assert(index >= 0);
        Creature *actor = &creatures.creatures[index];
        /* Simulate the live marker having cleared since the initial map. */
        saved.levels[0].cells[actor->y][actor->x].flags &= 0x7fu;
        assert(game_state_relocate_party(&saved, actor->x, actor->y));
        assert(!saved.captive_runtime.party_marker_underlay);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.party_x == actor->x && loaded.party_y == actor->y);
        saved.captive_runtime.party_marker_underlay = true;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        saved.captive_runtime.party_marker_underlay = false;
        uint16_t offset = actor->captive_group_offset;
        actor->captive_group_offset = 0u;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        actor->captive_group_offset = offset;
        saved = original;
    }
    /* A bound native actor may stand on a blocked translated surface.
     * The same position without its group binding must remain invalid. */
    {
        Creature *actor = &creatures.creatures[0];
        MapCell *cell = &saved.levels[0].cells[actor->y][actor->x];
        MapCell original = *cell;
        uint16_t selector = 0u;
        while (selector < 255u && captive_gm_translate_cell(0x27u, 0u, selector) != 0x26u)
            ++selector;
        assert(captive_gm_translate_cell(0x27u, 0u, selector) == 0x26u);
        cell->type = CELL_WALL;
        cell->captive_code = 0x26u;
        cell->gm_source_type = 0x27u;
        cell->gm_selector = selector;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        uint16_t offset = actor->captive_group_offset;
        actor->captive_group_offset = 0u;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        actor->captive_group_offset = offset;
        /* A second translated wall code can carry the same kind of binding. */
        cell->gm_source_type = 0x0087u;
        cell->gm_selector = 854u;
        cell->captive_code = captive_gm_translate_cell(0x87u, 0u, 854u);
        assert((cell->captive_code & 0x7fu) == 0x20u);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        *cell = original;
    }
    /* A scheduled actor can be on an iris when its panel closes. */
    {
        Creature *actor = &creatures.creatures[0];
        MapCell *cell = &saved.levels[0].cells[actor->y][actor->x];
        MapCell original = *cell;
        bool carved = saved.captive_runtime.map_carved;
        cell->gm_source_type = 0x0415u;
        cell->gm_selector = 1u;
        cell->captive_iris_index = 9u;
        cell->captive_code = 0x54u;
        cell->type = CELL_IRIS_LOCKED_0;
        saved.captive_runtime.map_carved = true;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        cell->captive_code = 0x44u;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        cell->captive_code = 0x54u;
        uint16_t offset = actor->captive_group_offset;
        actor->captive_group_offset = 0u;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        actor->captive_group_offset = offset;
        *cell = original;
        saved.captive_runtime.map_carved = carved;
    }
    {
        MapCell *cell = &saved.levels[0].cells[3][4];
        MapCell original = *cell;
        bool carved = saved.captive_runtime.map_carved;
        assert(captive_gm_translate_cell(0x0du, 0u, 1u) == 0x21u);
        cell->gm_source_type = 0x0du;
        cell->gm_selector = 1u;
        cell->captive_code = 0x20u;
        cell->type = CELL_FLOOR;
        saved.captive_runtime.map_carved = true;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[3][4].captive_code == 0x20u);
        cell->captive_code = 0x24u;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        *cell = original;
        saved.captive_runtime.map_carved = carved;
    }
    saved.captive_runtime.party_marker_underlay = true;
    saved.captive_runtime.placement_gate = true;
    saved.captive_runtime.selected_panel = 9u;
    saved.captive_runtime.combat_random = 0x7261u;
    saved.captive_runtime.effect_random = 0x9137u;
    saved.captive_runtime.group_feedback = (CaptiveGroupFeedback){.head = 3u, .count = 1u,
        .entries = {[3] = {0x0a0bu, 37u, 2u}}};
    saved.captive_runtime.return_clock = (CaptiveNavigationReturnClock){2u, 9u};
    saved.captive_runtime.return_position = 0x0a0bu;
    /* A live CAPPO selector can change while the imported actor retains
     * its original identity. Saving must preserve the binding. */
    size_t bound_at = creatures.creatures[0].captive_group_offset -
                      CAPTIVE_DUNGEON_RECORD_START;
    saved.captive_runtime.schedule.records[bound_at + 9u] ^= 1u;
    /* Live marker bits may differ from the original GM code after movement. */
    saved.levels[0].cells[3][4].flags ^= 0x80u;
    saved.levels[0].cells[7][8].flags ^= 0x80u;
    assert(captive_dungeon_runtime_begin(&saved.captive_runtime));
    /* A live actor detached from its group cannot resume safely. */
    int16_t original_x = creatures.creatures[0].x;
    creatures.creatures[0].x = (original_x + 1) % MAP_WIDTH;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    creatures.creatures[0].x = original_x;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    /* Older runtime blocks omit bindings, and CDR1 also omits markers. */
    FILE *legacy = fopen(save_path, "rb");
    assert(legacy && fseek(legacy, 0, SEEK_END) == 0);
    long length = ftell(legacy);
    assert(length > 0 && fseek(legacy, 0, SEEK_SET) == 0);
    unsigned char *bytes = malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, legacy) == (size_t)length);
    assert(fclose(legacy) == 0);
    size_t binding_bytes = 64u * 2u;
    size_t marker_bytes = MAP_WIDTH * MAP_HEIGHT / 8u;
    size_t magic = (size_t)length - binding_bytes - marker_bytes -
                   CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES - 6u;
    assert(memcmp(bytes + magic, "CDRE", 4u) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.selected_panel == 9u);
    assert(loaded.captive_runtime.combat_random == 0x7261u);
    assert(loaded.captive_runtime.effect_random == 0x9137u);
    assert(loaded.captive_runtime.group_feedback.count == 1u &&
           loaded.captive_runtime.group_feedback.entries[3].position == 0x0a0bu &&
           loaded.captive_runtime.group_feedback.entries[3].damage == 37u &&
           loaded.captive_runtime.group_feedback.entries[3].ordinal == 2u);
    /* Remove the additional compacted-schedule capacity for older trailers. */
    size_t extra = 2u * (CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u);
    size_t old_capacity = CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES - extra;
    memmove(bytes + magic + 6u + old_capacity,
            bytes + magic + 6u + CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES,
            (size_t)length - (magic + 6u + CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES));
    length -= (long)extra;
    /* Construct the previous CDRC trailer without the feedback queue. */
    memmove(bytes + magic + 6u + 526u, bytes + magic + 6u + 578u,
            (size_t)length - (magic + 6u + 578u));
    length -= 52;
    bytes[magic + 3u] = 'C';
    bytes[magic + 6u] = 17u;
    size_t previous_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 52u;
    bytes[magic + 4u] = (unsigned char)previous_size;
    bytes[magic + 5u] = (unsigned char)(previous_size >> 8u);
    /* Remove the placement stream to construct a CDRB fixture. */
    memmove(bytes + magic + 6u + 524u, bytes + magic + 6u + 526u,
            (size_t)length - (magic + 6u + 526u));
    length -= 2;
    bytes[magic + 3u] = 'B';
    bytes[magic + 6u] = 16u;
    size_t effect_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 2u;
    bytes[magic + 4u] = (unsigned char)effect_size;
    bytes[magic + 5u] = (unsigned char)(effect_size >> 8u);
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(bytes, 1, (size_t)length, legacy) == (size_t)length &&
           fclose(legacy) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.combat_random == 0x7261u &&
           loaded.captive_runtime.effect_random == 0u && !loaded.captive_runtime.group_feedback.count);
    /* Remove the combat stream to construct a CDRA fixture. */
    memmove(bytes + magic + 6u + 522u, bytes + magic + 6u + 524u,
            (size_t)length - (magic + 6u + 524u));
    length -= 2;
    bytes[magic + 3u] = 'A';
    bytes[magic + 6u] = 14u;
    size_t combat_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 2u;
    bytes[magic + 4u] = (unsigned char)combat_size;
    bytes[magic + 5u] = (unsigned char)(combat_size >> 8u);
    /* Convert the passage table extension to the preceding CDR9 format. */
    memmove(bytes + magic + 6u + 502u, bytes + magic + 6u + 522u,
            (size_t)length - (magic + 6u + 522u));
    length -= 20;
    bytes[magic + 3u] = '9';
    bytes[magic + 6u] = 13u;
    size_t passage_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 20u;
    bytes[magic + 4u] = (unsigned char)passage_size;
    bytes[magic + 5u] = (unsigned char)(passage_size >> 8u);
    /* Convert to the preceding CDR8 format before testing older fixtures. */
    memmove(bytes + magic + 6u + 501u, bytes + magic + 6u + 502u,
            (size_t)length - (magic + 6u + 502u));
    --length;
    bytes[magic + 3u] = '8';
    bytes[magic + 6u] = 12u;
    size_t panel_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 1u;
    bytes[magic + 4u] = (unsigned char)panel_size;
    bytes[magic + 5u] = (unsigned char)(panel_size >> 8u);
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(bytes, 1, (size_t)length, legacy) == (size_t)length && fclose(legacy) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.placement_gate);
    /* A valid older runtime header cannot describe a CDR8 block. */
    legacy = fopen(save_path, "r+b");
    assert(legacy && fseek(legacy, (long)(magic + 6u), SEEK_SET) == 0 &&
           fputc(8, legacy) == 8 && fclose(legacy) == 0);
    loaded.gold = 123;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 123);
    legacy = fopen(save_path, "r+b");
    assert(legacy && fseek(legacy, (long)(magic + 6u), SEEK_SET) == 0 &&
           fputc(bytes[magic + 6u], legacy) == bytes[magic + 6u] && fclose(legacy) == 0);
    assert(loaded.captive_runtime.return_clock.phase == 2u &&
           loaded.captive_runtime.return_clock.countdown == 9u &&
           loaded.captive_runtime.return_position == 0x0a0bu);
    /* Remove the door-link extension to construct a CDR7 fixture. */
    memmove(bytes + magic + 6u + 373u, bytes + magic + 6u + 501u,
            (size_t)length - (magic + 6u + 501u));
    length -= 128;
    bytes[magic + 3u] = '7';
    bytes[magic + 6u] = 10u;
    size_t return_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 128u;
    bytes[magic + 4u] = (unsigned char)return_size;
    bytes[magic + 5u] = (unsigned char)(return_size >> 8u);
    /* A CDR6 save predates the six dispatcher bytes but retains links. */
    unsigned char *old_links = malloc((size_t)length);
    assert(old_links);
    memcpy(old_links, bytes, (size_t)length);
    memmove(old_links + magic + 6u + 367u, old_links + magic + 6u + 373u,
            (size_t)length - (magic + 6u + 373u));
    old_links[magic + 3u] = '6';
    old_links[magic + 6u] = 8u;
    old_links[magic + 6u + 5u] &= (unsigned char)~0x10u;
    size_t old_links_size = (old_links[magic + 4u] | ((size_t)old_links[magic + 5u] << 8u)) - 6u;
    old_links[magic + 4u] = (unsigned char)old_links_size;
    old_links[magic + 5u] = (unsigned char)(old_links_size >> 8u);
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(old_links, 1, (size_t)length - 6u, legacy) == (size_t)length - 6u &&
           fclose(legacy) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(!loaded.captive_runtime.return_context && !loaded.captive_runtime.return_result &&
           !loaded.captive_runtime.route_aux && !loaded.captive_runtime.placement_gate);
    free(old_links);
    /* Convert to CDR5 first, removing the link snapshot from the header. */
    size_t link_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 102u;
    memmove(bytes + magic + 6u + 271u, bytes + magic + 6u + 373u,
            (size_t)length - (magic + 6u + 373u));
    length -= 102;
    bytes[magic + 3u] = '5';
    bytes[magic + 6u] = 7u;
    bytes[magic + 6u + 5u] &= (unsigned char)~0x10u;
    bytes[magic + 4u] = (unsigned char)link_size;
    bytes[magic + 5u] = (unsigned char)(link_size >> 8u);
    /* Convert the old block to the fixed-size CDR4 layout. */
    size_t old_size = (bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u)) - 6u;
    memmove(bytes + magic + 6u + 265u, bytes + magic + 6u + 271u,
            (size_t)length - (magic + 6u + 271u));
    length -= 6;
    bytes[magic + 3u] = '4';
    bytes[magic + 6u] = 3u;
    bytes[magic + 4u] = (unsigned char)old_size;
    bytes[magic + 5u] = (unsigned char)(old_size >> 8u);
    /* A structurally valid group position can still disagree with its actor. */
    size_t runtime_size = bytes[magic + 4u] | ((size_t)bytes[magic + 5u] << 8u);
    assert(runtime_size >= 16u + saved.captive_runtime.schedule.size);
    size_t runtime_header = runtime_size - (16u + saved.captive_runtime.schedule.size);
    size_t group_x = magic + 6u + runtime_header + 16u + bound_at;
    unsigned char original_group_x = bytes[group_x];
    bytes[group_x] = (unsigned char)((original_group_x + 1u) % MAP_WIDTH);
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(bytes, 1, (size_t)length, legacy) == (size_t)length &&
           fclose(legacy) == 0);
    loaded.gold = 123;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 123);
    bytes[group_x] = original_group_x;
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(bytes, 1, (size_t)length, legacy) == (size_t)length &&
           fclose(legacy) == 0);
    bytes[magic + 3u] = '3';
    legacy = fopen(save_path, "wb");
    assert(legacy && fwrite(bytes, 1, (size_t)length, legacy) == (size_t)length &&
           fclose(legacy) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded_creatures.creatures[0].captive_group_instance == 0u);
    bytes[magic + 3u] = '2';
    legacy = fopen(save_path, "wb");
    size_t legacy_size = (size_t)length - binding_bytes;
    assert(legacy && fwrite(bytes, 1, legacy_size, legacy) == legacy_size &&
           fclose(legacy) == 0);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded_creatures.creatures[0].captive_group_offset ==
           creatures.creatures[0].captive_group_offset);
    bytes[magic + 3u] = '1';
    legacy = fopen(save_path, "wb");
    legacy_size -= marker_bytes;
    assert(legacy && fwrite(bytes, 1, legacy_size, legacy) == legacy_size &&
           fclose(legacy) == 0);
    free(bytes);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime_active == 1u);
    assert(loaded.captive_runtime.party_marker_underlay);
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    /* Reject bindings that point inside a group or outside the schedule. */
    legacy = fopen(save_path, "r+b");
    assert(legacy && fseek(legacy, -(long)binding_bytes, SEEK_END) == 0);
    assert(fputc(1, legacy) == 1 && fputc(0, legacy) == 0 && fclose(legacy) == 0);
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    uint32_t pixel = 0xff123456u;
    assert(save_game_write_thumbnail(save_path, &pixel, 1, 1));
    assert(save_game_is_captive_dungeon(save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime_active == 1u);
    assert(loaded_creatures.num_creatures == creatures.num_creatures);
    for (int i = 0; i < creatures.num_creatures; ++i)
        assert(loaded_creatures.creatures[i].captive_group_offset ==
               creatures.creatures[i].captive_group_offset);
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            assert((loaded.levels[0].cells[y][x].flags & 0x80u) ==
                   (saved.levels[0].cells[y][x].flags & 0x80u));
    uint8_t a[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES], b[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    size_t na = captive_dungeon_runtime_encode(&saved.captive_runtime, a, sizeof(a));
    size_t nb = captive_dungeon_runtime_encode(&loaded.captive_runtime, b, sizeof(b));
    assert(na && na == nb && memcmp(a, b, na) == 0);
    /* A damaged runtime block must leave the current game untouched. */
    FILE *f = fopen(save_path, "r+b");
    assert(f && fseek(f, -(long)(6u + CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES +
                                MAP_WIDTH * MAP_HEIGHT / 8u + 64u * 2u + 4u + SAVE_THUMB_PIXELS * 4u), SEEK_END) == 0);
    assert(fputc('X', f) == 'X' && fclose(f) == 0);
    loaded.gold = 123;
    assert(!load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.gold == 123 && loaded.captive_runtime_active == 1u);
    /* A generated marker can be cleared before entering a record cell.
     * Saving on that cell must use the live marker state. */
    bool found_record_cell = false;
    for (int y = 0; y < MAP_HEIGHT && !found_record_cell; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &saved.levels[0].cells[y][x];
            if (cell->type != CELL_WALL || cell->captive_iris_index) continue;
            bool occupied = false;
            for (int i = 0; i < creatures.num_creatures; ++i)
                if (creatures.creatures[i].level == 0 && creatures.creatures[i].x == x &&
                    creatures.creatures[i].y == y) occupied = true;
            if (occupied) continue;
            cell->gm_source_type = 0x1095u;
            cell->gm_selector = 1u;
            cell->captive_code = captive_gm_translate_cell(0x95u, 0x10u, 1u);
            cell->flags &= (uint8_t)~0x80u;
            if (saved.party_x == x && saved.party_y == y) continue;
            assert(game_state_relocate_party(&saved, x, y));
            assert(!saved.captive_runtime.party_marker_underlay);
            assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
            assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
            assert(loaded.party_x == x && loaded.party_y == y);
            found_record_cell = true;
            break;
        }
    }
    assert(found_record_cell);
    /* A carving change must round-trip with its original GM provenance.
     * The same change is rejected when the carving clock is inactive. */
    MapCell *carved = NULL;
    int carved_x = -1, carved_y = -1;
    for (int y = 0; y < MAP_HEIGHT && !carved; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &saved.levels[0].cells[y][x];
            if (cell->type == CELL_FLOOR && x != saved.party_x && y != saved.party_y) {
                carved = cell; carved_x = x; carved_y = y; break;
            }
        }
    assert(carved);
    /* A passage opened during a dungeon scan remains open after saving,
     * even after the return animation has finished. */
    MapCell before_passage = *carved;
    bool before_carving = saved.captive_runtime.map_carved;
    unsigned before_phase = saved.captive_runtime.return_clock.phase;
    carved->gm_source_type = 0x0024u;
    carved->gm_selector = 1u;
    carved->captive_code = 0x20u;
    carved->type = CELL_FLOOR;
    saved.captive_runtime.map_carved = true;
    saved.captive_runtime.return_clock.phase = 0u;
    assert(captive_gm_translate_cell(0x24u, 0u, 1u) == 0x22u);
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.map_carved);
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x20u);
    assert(loaded.levels[0].cells[carved_y][carved_x].gm_source_type == 0x0024u);
    /* A redirected 7237 redraw can toggle the marker on another cell. */
    for (unsigned bit = 0u; bit < 2u; ++bit) {
        carved->gm_source_type = (uint16_t)(0x0cu + bit);
        carved->gm_selector = 1u;
        carved->captive_code = (uint8_t)(0x20u + (bit ^ 1u));
        carved->type = CELL_FLOOR;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == carved->captive_code);
        saved.captive_runtime.map_carved = false;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        saved.captive_runtime.map_carved = true;
    }
    /* A passage marked by 6E37 must survive a save before it opens. */
    for (unsigned bit = 0u; bit < 2u; ++bit) {
        carved->gm_source_type = (uint16_t)(0x0cu + bit); /* 20h or 21h */
        carved->gm_selector = 1u;
        uint8_t baseline = captive_gm_translate_cell((uint8_t)carved->gm_source_type, 0u, 1u);
        assert(baseline == 0x20u + bit);
        carved->captive_code = baseline | 2u;
        carved->type = captive_gm_output_cell_is_blocked(carved->captive_code) ? CELL_WALL : CELL_FLOOR;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == (baseline | 2u));
        saved.captive_runtime.map_carved = false;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        saved.captive_runtime.map_carved = true;
    }
    /* Both allocation and selection change bit 2 of a passage cell. */
    for (unsigned bit = 0u; bit < 2u; ++bit) {
        carved->gm_source_type = (uint16_t)(0x0cu + bit);
        carved->gm_selector = 1u;
        carved->captive_code = (uint8_t)(0x24u + bit);
        carved->type = CELL_FLOOR;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x24u + bit);
        carved->gm_source_type = (uint16_t)(((0x24u + bit) << 8u) | 0x2cu);
        carved->captive_code = (uint8_t)(0x20u + bit);
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x20u + bit);
    }
    *carved = before_passage;
    saved.captive_runtime.map_carved = before_carving;
    saved.captive_runtime.return_clock.phase = before_phase;
    carved->gm_source_type = 0x0016u;
    carved->gm_selector = 1u;
    carved->captive_code = 0x20u;
    assert(captive_gm_translate_cell(0x16u, 0u, 1u) == 0x1Bu);
    saved.captive_runtime.return_clock.phase = 0u;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    saved.captive_runtime.return_clock.phase = 2u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x20u);
    /* The same map survives the subsequent camera animation phase. */
    saved.captive_runtime.return_clock.phase = 4u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.return_clock.phase == 4u);
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x20u);
    /* The map remains changed after the animation has stopped. */
    saved.captive_runtime.map_carved = true;
    saved.captive_runtime.return_clock.phase = 0u;
    assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.captive_runtime.map_carved);
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x20u);
    carved->captive_code = 0x7Eu;
    assert(!save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
    const uint8_t marked_baselines[] = {0x40u, 0x48u, 0x47u, 0x4fu};
    for (unsigned variant = 0u; variant < sizeof(marked_baselines); ++variant) {
        uint8_t baseline = marked_baselines[variant];
        carved->gm_source_type = (uint16_t)((baseline << 8u) | 0x2Cu);
        carved->gm_selector = 1u;
        assert(captive_gm_translate_cell(0x2Cu, baseline, 1u) == baseline);
        carved->captive_code = baseline | 0x10u;
        carved->type = CELL_WALL;
        assert(save_game_v17_fixture(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == (baseline | 0x10u));
    }
    carved->gm_source_type = 0x572Cu;
    carved->gm_selector = 1u;
    carved->captive_code = 0x47u;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0x47u);
    /* A consumed link can clear a destination whose original code was 1B.
     * Only the matching retired record authorizes that change. */
    carved->gm_source_type = 0x0016u;
    carved->gm_selector = 1u;
    carved->captive_code = 0u;
    carved->type = CELL_FLOOR;
    uint8_t *link = saved.captive_runtime.links;
    memset(link, 0xff, 6u);
    link[1] = 0x1bu;
    link[2] = (uint8_t)carved_x;
    link[3] = (uint8_t)carved_y;
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    assert(loaded.levels[0].cells[carved_y][carved_x].captive_code == 0u);
    {
        static GameState before_link_position;
        before_link_position = saved;
        assert(game_state_relocate_party(&saved, carved_x, carved_y));
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
        assert(loaded.party_x == carved_x && loaded.party_y == carved_y);
        link[1] = 0x1cu;
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        saved = before_link_position;
    }
    link[1] = 0x1cu;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    /* A cleared floor or link tile also needs a matching retired record.
     * The record may retain a value produced by an earlier map change. */
    for (unsigned variant = 0u; variant < 2u; ++variant) {
        uint8_t expected = variant ? 0x36u : 0x20u;
        bool found = false;
        for (unsigned source = 0u; source < 256u && !found; ++source)
            for (unsigned selector = 0u; selector < 256u; ++selector)
                if ((captive_gm_translate_cell((uint8_t)source, 0u, (uint16_t)selector) & 0x7fu) == expected) {
                    carved->gm_source_type = (uint16_t)source;
                    carved->gm_selector = (uint16_t)selector;
                    found = true;
                    break;
                }
        assert(found);
        memset(saved.captive_runtime.links, 0xff, sizeof(saved.captive_runtime.links));
        assert(!save_game(&saved, &creatures, &puzzles, save_path));
        link[1] = expected;
        link[2] = (uint8_t)carved_x;
        link[3] = (uint8_t)carved_y;
        assert(save_game(&saved, &creatures, &puzzles, save_path));
        assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    }
    carved->gm_source_type = 0x0016u;
    carved->gm_selector = 1u;
    link[1] = 0x20u; /* The original 1B had already been carved to 20. */
    assert(save_game(&saved, &creatures, &puzzles, save_path));
    assert(load_game(&loaded, &loaded_creatures, &loaded_puzzles, save_path));
    link[1] = 0x7eu;
    assert(!save_game(&saved, &creatures, &puzzles, save_path));
    free(work);
}

static void test_return_map_save_continuation(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, restored = {0};
    PuzzleList puzzles = {0}, restored_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission_at_landing(&saved, 1, 0, 0, 2, 0));
    assert(combat_import_captive_gm_entities(&saved, &actors));
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 0u, 0u, 2u, 0u);
    CaptiveCappoPlacementSlots slots;
    assert(captive_cappo_placement_reset(&slots, 0u));
    assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
        (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    saved.captive_runtime_active = 1u;
    /* Choose an unoccupied cell with valid GM provenance for the passage. */
    int x = -1, y = -1;
    for (int row = 1; row < MAP_HEIGHT && x < 0; ++row) {
        for (int col = 1; col < MAP_WIDTH; ++col) {
            if (col == saved.party_x && row == saved.party_y) continue;
            bool occupied = false;
            for (int i = 0; i < actors.num_creatures; ++i)
                if (actors.creatures[i].level == 0 && actors.creatures[i].x == col &&
                    actors.creatures[i].y == row) occupied = true;
            if (!occupied) { x = col; y = row; break; }
        }
    }
    assert(x >= 0);
    MapCell *cell = &saved.levels[0].cells[y][x];
    cell->gm_source_type = 0x0024u;
    cell->gm_selector = 1u;
    assert(captive_gm_translate_cell(0x24u, 0u, 1u) == 0x22u);
    cell->captive_code = 0x22u;
    cell->type = CELL_WALL;
    saved.captive_runtime.return_clock = (CaptiveNavigationReturnClock){4u, 195u};
    saved.captive_runtime.return_position = (uint16_t)((y << 8) | x);
    bool opened = false;
    assert(game_state_captive_return_view_open(&saved, saved.captive_runtime.return_position,
        &opened) && opened);
    assert(cell->captive_code == 0x20u && cell->type == CELL_FLOOR);
    assert(saved.captive_runtime.map_carved);
    assert(save_game(&saved, &actors, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.captive_runtime.return_clock.phase == 4u &&
           loaded.captive_runtime.return_clock.countdown == 195u);
    /* A displayed return camera must retain the facing that produced it.
     * Reject stale context without replacing the last usable checkpoint. */
    saved.captive_runtime.camera_preview = true;
    saved.captive_runtime.camera_preview_direction = (uint8_t)saved.party_dir;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    saved.captive_runtime.camera_preview_direction = (uint8_t)((saved.party_dir + 1) & 3);
    assert(!save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.captive_runtime.camera_preview &&
           loaded.captive_runtime.camera_preview_direction == (uint8_t)loaded.party_dir);
    /* A valid checksum cannot make an inconsistent camera context valid. */
    FILE *edited = fopen(save_path, "r+b");
    assert(edited && fseek(edited, 0, SEEK_END) == 0);
    long length = ftell(edited);
    assert(length > 40 && fseek(edited, 32, SEEK_SET) == 0);
    assert(fputc((saved.party_dir + 1) & 3, edited) != EOF && fflush(edited) == 0);
    uint32_t crc;
    assert(save_payload_crc(edited, length - 8, &crc));
    assert(fseek(edited, length - 4, SEEK_SET) == 0);
    for (unsigned byte = 0; byte < 4u; ++byte)
        assert(fputc((int)((crc >> (8u * byte)) & 255u), edited) != EOF);
    assert(fclose(edited) == 0);
    Direction loaded_direction = loaded.party_dir;
    assert(!load_game(&loaded, &restored, &restored_puzzles, save_path));
    assert(loaded.party_dir == loaded_direction && loaded.captive_runtime.camera_preview);
    assert(save_game(&saved, &actors, &puzzles, save_path) == false);
    saved.captive_runtime.camera_preview_direction = (uint8_t)saved.party_dir;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    saved.captive_runtime.camera_preview = false;
    loaded.captive_runtime.camera_preview = false;
    assert(loaded.levels[0].cells[y][x].captive_code == 0x20u &&
           loaded.levels[0].cells[y][x].type == CELL_FLOOR);
    assert(game_state_captive_return_view_open(&loaded, loaded.captive_runtime.return_position,
        &opened) && !opened);
    uint16_t loaded_frame = 0u, saved_frame = 0u;
    CaptiveNavigationReturnTick loaded_tick =
        captive_navigation_return_tick(&loaded.captive_runtime.return_clock, &loaded_frame);
    CaptiveNavigationReturnTick saved_tick =
        captive_navigation_return_tick(&saved.captive_runtime.return_clock, &saved_frame);
    assert(loaded_tick == saved_tick && loaded_frame == saved_frame);
    assert(loaded.captive_runtime.return_clock.countdown ==
           saved.captive_runtime.return_clock.countdown);

    /* A saved map-walk phase must continue with the same auxiliary map
     * and commit the same cells after loading. */
    saved.captive_runtime.return_clock = (CaptiveNavigationReturnClock){2u, 13u};
    saved.captive_runtime.return_position = 0x0a0au;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored, &restored_puzzles, save_path));
    uint8_t tail[32] = {0}, quadrant[16];
    uint16_t directions[12] = {1u, 1u, 1u, 1u}, special[8] = {1u};
    unsigned direction = saved.levels[0].cells[10][42].captive_aux & 7u;
    memset(quadrant, direction == 5u ? 2 : 1, sizeof(quadrant));
    uint16_t saved_position = saved.captive_runtime.return_position;
    uint16_t loaded_position = loaded.captive_runtime.return_position;
    CaptiveNavigationReturnStep saved_step = game_state_captive_return_map_step(
        &saved, tail, directions, quadrant, special, &saved_position);
    CaptiveNavigationReturnStep loaded_step = game_state_captive_return_map_step(
        &loaded, tail, directions, quadrant, special, &loaded_position);
    assert(saved_step == CAPTIVE_RETURN_STEP_MOVED && loaded_step == saved_step);
    assert(saved_position == loaded_position);
    for (int row = 0; row < MAP_HEIGHT; ++row)
        for (int col = 0; col < MAP_WIDTH; ++col) {
            const MapCell *a = &saved.levels[0].cells[row][col];
            const MapCell *b = &loaded.levels[0].cells[row][col];
            assert(a->captive_code == b->captive_code && a->type == b->type &&
                   a->flags == b->flags);
        }
    free(work);
}

static void test_mixed_group_binding_round_trip(void) {
    static GameState saved, loaded;
    CreatureList actors = {0}, restored = {0};
    PuzzleList puzzles = {0}, loaded_puzzles = {0};
    test_game_state_init_with_droids(&saved, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&saved, 1));
    size_t omitted = 0u;
    assert(combat_import_captive_native_groups(&saved, &actors, &omitted) == CAPTIVE_IMPORT_OK);
    assert(actors.num_creatures > 64);
    actors.creatures[actors.num_creatures - 1].status_attack = STATUS_STUN;
    actors.creatures[actors.num_creatures - 1].is_boss = true;
    bool multiple = false;
    for (int i = 0; i < actors.num_creatures; ++i)
        if (actors.creatures[i].captive_group_instance) multiple = true;
    assert(multiple);
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, saved.captive_gm_ax, saved.captive_gm_bx,
                        saved.captive_gm_cx, saved.captive_gm_dx);
    CaptiveCappoPlacementSlots slots;
    assert(captive_cappo_placement_reset(&slots, 0u));
    assert(captive_dungeon_runtime_init(&saved.captive_runtime, work,
        (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    saved.captive_runtime_active = 1u;
    /* A 64-entry checkpoint still uses the original version-18 layout. */
    CreatureList legacy = actors;
    legacy.num_creatures = 64;
    assert(save_game(&saved, &legacy, &puzzles, save_path));
    FILE *header = fopen(save_path, "rb");
    assert(header && fseek(header, 4, SEEK_SET) == 0 && fgetc(header) == SAVE_VERSION && fclose(header) == 0);
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
    assert(restored.num_creatures == 64);
    for (int i = 0; i < 64; ++i)
        assert(restored.creatures[i].captive_group_offset == legacy.creatures[i].captive_group_offset &&
               restored.creatures[i].captive_group_instance == legacy.creatures[i].captive_group_instance);
    assert(save_game(&saved, &actors, &puzzles, save_path));
    test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
    assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
    assert(restored.num_creatures == actors.num_creatures);
    for (int i = 0; i < actors.num_creatures; ++i) {
        assert(restored.creatures[i].captive_group_offset == actors.creatures[i].captive_group_offset);
        assert(restored.creatures[i].captive_group_instance == actors.creatures[i].captive_group_instance);
        assert(restored.creatures[i].status_attack == actors.creatures[i].status_attack);
        assert(restored.creatures[i].is_boss == actors.creatures[i].is_boss);
    }
    uint32_t pixel = 0xff123456u, preview[SAVE_THUMB_PIXELS];
    assert(save_game_with_thumbnail(&saved, &actors, &puzzles, save_path, &pixel, 1, 1));
    assert(save_read_thumbnail(save_path, preview));
    assert(save_game_write_thumbnail(save_path, &pixel, 1, 1));
    assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
    FILE *damaged = fopen(save_path, "r+b");
    assert(damaged && fseek(damaged, 13 * 4, SEEK_SET) == 0 &&
           fputc(123, damaged) == 123 && fclose(damaged) == 0);
    assert(!load_game(&loaded, &restored, &loaded_puzzles, save_path));
    assert(!save_read_thumbnail(save_path, preview));
    /* A compacted chain and all relocated actor tokens survive the full
     * file format, including its regenerated-level validation. */
    {
        GameState *compact = malloc(sizeof(*compact));
        CreatureList *bound = malloc(sizeof(*bound));
        assert(compact && bound);
        *compact = saved;
        *bound = actors;
        int victim = -1;
        for (int i = 0; i < bound->num_creatures; ++i) {
            Creature *c = &bound->creatures[i];
            if (c->active && c->captive_group_offset &&
                combat_remove_captive_instance(bound, &compact->captive_runtime.schedule,
                    c->captive_group_offset, c->captive_group_instance,
                    (uint16_t)((c->y << 8) | c->x))) { victim = i; break; }
        }
        assert(victim >= 0);
        assert(save_game(compact, bound, &puzzles, save_path));
        test_game_state_init_with_droids(&loaded, GAME_CAPTIVE, 1);
        assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
        assert(loaded.captive_runtime.schedule.compacted && !restored.creatures[victim].active);
        for (int i = 0; i < bound->num_creatures; ++i) {
            assert(restored.creatures[i].captive_group_offset == bound->creatures[i].captive_group_offset);
            assert(restored.creatures[i].captive_group_instance == bound->creatures[i].captive_group_instance);
        }
        free(bound);
        free(compact);
    }
    /* A killed singleton stays retired after a real save/load. */
    int killed = -1;
    for (int i = 0; i < actors.num_creatures; ++i) {
        Creature *actor = &actors.creatures[i];
        CaptiveDungeonSchedule probe = saved.captive_runtime.schedule;
        uint16_t pos = (uint16_t)((actor->y << 8) | actor->x);
        if (actor->active && captive_dungeon_schedule_retire_instance(&probe,
                actor->captive_group_offset, actor->captive_group_instance, pos) &&
            !captive_dungeon_schedule_position_occupied(&probe, pos)) {
            killed = i;
            actor->hp = 0;
            combat_register_kill(&saved, &actors, actor);
            break;
        }
    }
    assert(killed >= 0);
    assert(save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
    assert(!restored.creatures[killed].active && !restored.creatures[killed].respawn_timer);
    Creature *dead = &restored.creatures[killed];
    assert(!(loaded.levels[0].cells[dead->y][dead->x].flags & 0x80u));
    assert(!captive_dungeon_schedule_position_occupied(&loaded.captive_runtime.schedule,
        (uint16_t)((dead->y << 8) | dead->x)));
    int partial = -1;
    for (int i = 0; i < actors.num_creatures && partial < 0; ++i) {
        Creature *actor = &actors.creatures[i];
        CaptiveGmSpawnGroup group;
        uint8_t species;
        if (!actor->active || !captive_dungeon_schedule_group_at(&saved.captive_runtime.schedule,
                actor->captive_group_offset, &group, &species) || group.instance_count < 2u)
            continue;
        partial = i;
        actor->hp = 0;
        combat_register_kill(&saved, &actors, actor);
    }
    assert(partial >= 0);
    Creature *killed_part = &actors.creatures[partial];
    assert(!killed_part->captive_group_offset && !killed_part->captive_group_instance);
    assert(captive_dungeon_schedule_position_occupied(&saved.captive_runtime.schedule,
        (uint16_t)((killed_part->y << 8) | killed_part->x)));
    killed_part->active = true;
    assert(!save_game(&saved, &actors, &puzzles, save_path));
    killed_part->active = false;
    assert(save_game(&saved, &actors, &puzzles, save_path));
    assert(load_game(&loaded, &restored, &loaded_puzzles, save_path));
    assert(!restored.creatures[partial].active && !restored.creatures[partial].respawn_timer);
    assert(!restored.creatures[partial].captive_group_offset);
    for (int i = 0; i < actors.num_creatures; ++i) {
        if (!actors.creatures[i].captive_group_instance) continue;
        actors.creatures[i].captive_group_instance = 0u;
        assert(!save_game(&saved, &actors, &puzzles, save_path));
        break;
    }
    free(work);
}

static void test_native_single_actor_kill(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(gs && work);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_dungeon_schedule_init(&gs->captive_runtime.schedule, work,
                                        (CaptiveSpawnClock){0}));
    CaptiveGmSpawnGroup groups[512];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &count));
    size_t chosen = count;
    uint8_t species = 0u;
    for (size_t i = 0u; i < count; ++i) {
        CaptiveDungeonSchedule probe = gs->captive_runtime.schedule;
        if (groups[i].instance_count == 1u &&
            captive_dungeon_schedule_instance_species(&probe, groups[i].record_offset, 0u, &species) &&
            captive_dungeon_schedule_retire_instance(&probe, groups[i].record_offset, 0u,
                                                    groups[i].packed_position) &&
            !captive_dungeon_schedule_position_occupied(&probe, groups[i].packed_position)) {
            chosen = i;
            break;
        }
    }
    assert(chosen < count);
    gs->game_type = GAME_CAPTIVE;
    gs->captive_runtime_active = true;
    gs->num_levels = 1;
    unsigned x = groups[chosen].packed_position & 255u;
    unsigned y = groups[chosen].packed_position >> 8u;
    gs->levels[0].cells[y][x].flags = 0x80u;
    CreatureList actors = {0};
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){.type = species, .hp_max = 10, .hp = 0,
        .x = (int)x, .y = (int)y, .level = 0, .active = true,
        .captive_group_offset = groups[chosen].record_offset};
    CaptiveDungeonSchedule before_kill = gs->captive_runtime.schedule;
    Creature before_actor = actors.creatures[0];
    combat_register_kill(gs, &actors, &actors.creatures[0]);
    assert(!actors.creatures[0].active && !actors.creatures[0].respawn_timer);
    assert(!(gs->levels[0].cells[y][x].flags & 0x80u));
    assert(!captive_dungeon_schedule_position_occupied(&gs->captive_runtime.schedule,
                                                       groups[chosen].packed_position));
    combat_tick(&actors, gs);
    assert(!actors.creatures[0].active);
    /* A caller that sets HP to zero directly must follow the same retirement
     * path on the next tick, without leaving a respawn timer or map marker. */
    gs->captive_runtime.schedule = before_kill;
    gs->levels[0].cells[y][x].flags = 0x80u;
    actors.creatures[0] = before_actor;
    combat_tick(&actors, gs);
    assert(!actors.creatures[0].active && !actors.creatures[0].respawn_timer);
    assert(actors.creature_killed);
    assert(!(gs->levels[0].cells[y][x].flags & 0x80u));
    assert(!captive_dungeon_schedule_position_occupied(&gs->captive_runtime.schedule,
                                                       groups[chosen].packed_position));
    free(work);
    free(gs);
}

int main(void) {
    int length = snprintf(save_path, sizeof(save_path), "opencaptive-test-save-%ld.bin",
                          (long)test_process_id());
    assert(length > 0 && (size_t)length < sizeof(save_path));
    test_carried_floor_round_trip();
    test_native_single_actor_kill();
#ifndef _WIN32
    test_failed_write_preserves_checkpoint();
#endif
    test_captive_auxiliary_reveal_round_trip();
    test_captive_door_interaction_round_trip();
    test_landing_record_save_at_generated_cell();
    test_captive_door_link_round_trip();
    test_mixed_group_binding_round_trip();
    test_setup_target_checkpoint();
    test_turn_clears_camera_preview();
    test_live_passage_cell_round_trip();
    test_current_save_integrity();
    test_native_components_round_trip();
    test_damaged_optional_preview();
    test_current_dungeon_checkpoint_damage();
    test_directional_wall_party_save();
    test_dungeon_runtime_round_trip();
    test_return_map_save_continuation();
    test_captive_waypoint_round_trip();
    test_captive_setup_phase_round_trip();
    test_save_preserves_other_writers_temporary_file();
#ifndef _WIN32
    test_atomic_game_save_failure();
#endif
    test_atomic_save_thumbnail();
    test_v13_save_compatibility();
    test_save_header_identifies_dungeon_continue();
    test_round_trip();
    test_native_captive_landing_round_trip();
    test_captive_holomap_round_trip();
    test_captive_reveal_checkpoint();
    test_captive_orbit_round_trip();
    test_captive_transit_round_trip();
    test_flight_checkpoints_resume();
    test_captive_dungeon_orbit_checkpoint();
    test_captive_v14_dungeon_compatibility();
    test_captive_step_records_round_trip();
    test_partial_iris_round_trip();
    test_all_iris_indices_current_save();
    test_navigation_return_snapshot();
    test_later_campaign_landing_round_trip();
    test_partial_cooldown_round_trip();
    test_cooldown_extension_compatibility();
    test_native_movement_preserves_raw_cell_marker();
    test_captive_runtime_marker_round_trip();
    test_additional_native_bases_round_trip();
    test_native_captive_pickup_checkpoint();
    test_native_captive_moved_party_round_trip();
    test_imported_captive_handoff_round_trip();
    test_v9_droid_name_compatibility();
    test_v6_save_compatibility();
    test_v5_save_compatibility();
    test_solved_lever_and_door_survive_round_trip();
    test_round_trip_preserves_inner_floor_transitions();
    test_corrupt_save_preserves_state();
    test_truncated_checkpoint_preserves_state(false);
    test_truncated_checkpoint_preserves_state(true);
    test_load_recomputes_derived_weapon_damage();
    test_trailing_save_bytes_rejected();
    test_unknown_item_id_rejected();
    test_droid_slots_use_matching_item_categories();
    test_save_rejects_state_load_would_reject();
    test_save_rejects_invalid_droid_runtime_state();
    test_save_rejects_creature_overlap();
    test_save_rejects_invalid_identifiers();
    test_save_rejects_invalid_puzzle();
    test_save_rejects_invalid_creature_damage();
    test_save_rejects_negative_creature_defense();
    test_save_rejects_invalid_creature_runtime_fields();
    test_save_rejects_blocked_runtime_positions();
    test_load_rejects_partial_gm_source_metadata();
    test_load_rejects_noncanonical_creature_flag();
    test_load_rejects_noncanonical_puzzle_flag();
    test_puzzle_interact_rejects_invalid_state();
    test_power_socket_recharges_420_energy();
    test_binary_lever_hint_uses_bit_zero();
    remove(save_path);
    puts("All save/load tests passed");
    return 0;
}
