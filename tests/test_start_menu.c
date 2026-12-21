#include "start_menu.h"
#include "save_load.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#include <fcntl.h>
#define getcwd _getcwd
#define chdir _chdir
#define unlink _unlink
#define rmdir _rmdir
#else
#include <unistd.h>
#endif

#ifdef _WIN32
static int test_set_file_times(const char *path, const struct timespec times[2]) {
    HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return -1;
    FILETIME converted[2];
    for (unsigned i = 0; i < 2; ++i) {
        ULARGE_INTEGER ticks;
        ticks.QuadPart = UINT64_C(116444736000000000) +
            (uint64_t)times[i].tv_sec * UINT64_C(10000000) +
            (uint64_t)times[i].tv_nsec / 100u;
        converted[i].dwLowDateTime = ticks.LowPart;
        converted[i].dwHighDateTime = ticks.HighPart;
    }
    BOOL ok = SetFileTime(file, NULL, &converted[0], &converted[1]);
    CloseHandle(file);
    return ok ? 0 : -1;
}
static int test_truncate_file(const char *path, long size) {
    int fd = _open(path, _O_RDWR | _O_BINARY);
    if (fd < 0) return -1;
    int result = _chsize_s(fd, size);
    _close(fd);
    return result;
}
#else
static int test_set_file_times(const char *path, const struct timespec times[2]) {
    return utimensat(AT_FDCWD, path, times, 0);
}
static int test_truncate_file(const char *path, long size) {
    return truncate(path, size);
}
#endif

/* Model a save rejected by the runtime's checkpoint validation. */
static bool reject_slot9(GameState *gs, CreatureList *creatures,
                         PuzzleList *puzzles, const char *path) {
    if (strstr(path, "opencaptive_slot9.sav")) return false;
    return load_game(gs, creatures, puzzles, path);
}

static SDL_Event key_event(SDL_Keycode key) {
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = key;
    return event;
}

int main(void) {
    StartMenu menu = {0};
    uint32_t tiny_pixels[16 * 16];
    start_menu_free(NULL);
    start_menu_render(NULL, NULL, 0, 0);
    start_menu_init(&menu);
    assert(menu.music_enabled && menu.sfx_enabled);
    assert(menu.num_items == 9);

    /* Re-entry preserves the user's path and remains valid for a menu that
     * has already initialized its resources. */
    snprintf(menu.data_path, sizeof(menu.data_path), "/tmp/opencaptive-data");
    start_menu_reinit(&menu);
    assert(strcmp(menu.data_path, "/tmp/opencaptive-data") == 0);
    assert(menu.data_path_cursor == (int)strlen(menu.data_path));

    /* Re-entry while the background scanner is active must release its VFS
       before start_menu_reset clears the menu state. */
    start_menu_start_scan(&menu, ".", false);
    assert(menu.scanner_vfs_ready && menu.scanner_background);
    start_menu_reinit(&menu);
    assert(!menu.scanner_vfs_ready && !menu.scanner_background);

    /* Small targets must not make the fixed-size popups write out of bounds. */
    menu.show_setup_popup = true;
    start_menu_render(&menu, tiny_pixels, 16, 16);
    assert(start_menu_handle_click(&menu, 480.0f, 300.0f) == MENU_RESULT_NONE);
    assert(!menu.show_setup_popup);
    menu.selected_item = 4;
    menu.show_setup_popup = true;
    start_menu_handle_mouse_motion(&menu, 200.0f, 200.0f);
    assert(menu.selected_item == 4);
    menu.show_setup_popup = false;
    int menu_logo_h = 45;
    if (menu.logo_img && menu.logo_img_w > 0 && menu.logo_img_h > 0) {
        float scale = 920.0f / menu.logo_img_w;
        if (menu.logo_img_h * scale > 60.0f)
            scale = 60.0f / menu.logo_img_h;
        menu_logo_h = 6 + (int)(menu.logo_img_h * scale);
    }
    assert(start_menu_handle_click(&menu, 480.0f, (float)(menu_logo_h + 456)) ==
           MENU_RESULT_START_CAPTIVE_EMULATOR);
    menu.selected_item = 6;
    SDL_Event event = key_event(SDLK_DOWN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.selected_item == 8);
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) ==
           MENU_RESULT_START_CAPTIVE_EMULATOR);
    menu.show_setup_popup = true;
    menu.show_setup_popup = false;
    menu.show_version_popup = true;
    start_menu_render(&menu, tiny_pixels, 16, 16);
    menu.show_version_popup = false;
    /* A stale image pointer with invalid dimensions must fall back safely. */
    menu.logo_img = (uint32_t *)(uintptr_t)1;
    menu.logo_img_w = 0;
    menu.logo_img_h = 0;
    start_menu_render(&menu, tiny_pixels, 16, 16);
    menu.logo_img = NULL;
    menu.in_scanner = true;
    menu.scanner_done = false;
    menu.scanner_total = 1;
    menu.scanner_progress = 1;
    start_menu_render(&menu, tiny_pixels, 16, 16);
    menu.in_scanner = false;

    menu.captive_data_ok = true;
    menu.liberation_data_ok = true;
    menu.captive_source_mask = 7U;
    menu.liberation_source_mask = 7U;
    start_menu_check_data(&menu, "/path/that/does/not/exist");
    assert(!menu.captive_data_ok && !menu.liberation_data_ok);
    assert(menu.captive_source_mask == 0U && menu.liberation_source_mask == 0U);

    /* A new background scan must not leave stale availability indicators when
       the edited path is empty and therefore cannot be scanned. */
    menu.captive_data_ok = true;
    menu.liberation_data_ok = true;
    menu.captive_source_mask = 7U;
    menu.liberation_source_mask = 7U;
    start_menu_start_scan(&menu, "", false);
    assert(!menu.scanner_background && menu.scanner_done);
    assert(!menu.captive_data_ok && !menu.liberation_data_ok);
    assert(menu.captive_source_mask == 0U && menu.liberation_source_mask == 0U);
    assert(menu.scanner_zip_count == 0 && menu.scanner_progress == 0);

    menu.in_settings = true;
    menu.settings_cursor = 15; /* SFX */
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(!menu.sfx_enabled);
    assert(menu.music_enabled);

    menu.settings_cursor = 23; /* Back */
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(!menu.in_settings);

    /* A click just above the first settings row must not be truncated toward
       row zero by C integer division. */
    menu.in_settings = true;
    menu.settings_cursor = 7;
    assert(start_menu_handle_click(&menu, 20.0f, 89.0f) == MENU_RESULT_NONE);
    assert(menu.settings_cursor == 7);
    menu.in_settings = false;

    /* Keyboard navigation: item 0 = Captive card */
    menu.selected_item = 0;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_START_CAPTIVE);

    /* item 1 = Liberation card */
    menu.selected_item = 1;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_START_LIBERATION);

    /* A Captive version popup must return the selected platform. */
    menu.show_version_popup = true;
    menu.version_popup_game = GAME_CAPTIVE;
    menu.version_popup_selection = 1;
    menu.captive_source_mask = (1U << CAPTIVE_PLATFORM_DOS) |
                               (1U << CAPTIVE_PLATFORM_AMIGA);
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_START_CAPTIVE);
    assert(menu.platform == CAPTIVE_PLATFORM_AMIGA);

    /* A popup with only one verified source must map row zero to that source,
       rather than silently selecting the first hard-coded row. */
    menu.show_version_popup = true;
    menu.version_popup_game = GAME_CAPTIVE;
    menu.version_popup_selection = 0;
    menu.captive_source_mask = (1U << CAPTIVE_PLATFORM_AMIGA);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_START_CAPTIVE);
    assert(menu.platform == CAPTIVE_PLATFORM_AMIGA);

    /* Mouse selection uses visible popup rows.  With only the second source
       available, Amiga is rendered on row zero and must remain selectable. */
    menu.show_version_popup = true;
    menu.version_popup_game = GAME_CAPTIVE;
    menu.version_popup_selection = 0;
    menu.captive_source_mask = (1U << CAPTIVE_PLATFORM_AMIGA);
    assert(start_menu_handle_click(&menu, 480.0f, 250.0f) == MENU_RESULT_NONE);
    assert(menu.version_popup_selection == 0);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_START_CAPTIVE);
    assert(menu.platform == CAPTIVE_PLATFORM_AMIGA);

    /* The non-popup path must also retain a concrete Liberation source when
       exactly one source is available.  The data scanner uses this same
       preference when it finishes an incremental scan. */
    menu.liberation_source_mask = (1U << LIBERATION_SOURCE_AMIGA_ADF);
    menu.liberation_data_ok = true;
    menu.liberation_source_choice = LIBERATION_SOURCE_NONE;
    menu.liberation_source_choice =
        start_menu_preferred_liberation_source(menu.liberation_source_mask);
    assert(menu.liberation_source_choice == LIBERATION_SOURCE_AMIGA_ADF);
    assert(start_menu_preferred_liberation_source(
               (1U << LIBERATION_SOURCE_CD32) |
               (1U << LIBERATION_SOURCE_AMIGA_ADF)) == LIBERATION_SOURCE_CD32);
    assert(start_menu_preferred_liberation_source(0U) ==
           LIBERATION_SOURCE_NONE);

    /* item 4 = Settings */
    menu.selected_item = 4;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.in_settings);
    menu.in_settings = false;

    /* A custom SCALE request takes precedence over the window preset, while
       choosing WINDOW SIZE returns control to the preset list. */
    menu.in_settings = true;
    menu.settings_cursor = 2;
    event = key_event(SDLK_RIGHT);
    start_menu_handle_event(&menu, &event);
    assert(menu.scale_factor == 4 && menu.scale_custom);
    menu.settings_cursor = 1;
    start_menu_handle_event(&menu, &event);
    assert(!menu.scale_custom);
    menu.in_settings = false;

    /* item 5 = About */
    menu.selected_item = 5;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.in_about);
    event = key_event(SDLK_ESCAPE);
    start_menu_handle_event(&menu, &event);
    assert(!menu.in_about);

    /* item 6 = Controls */
    menu.selected_item = 6;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.in_controls);
    event = key_event(SDLK_ESCAPE);
    start_menu_handle_event(&menu, &event);
    assert(!menu.in_controls);

    /* Mouse hit testing must use the rendered logo aspect ratio.  A very
       wide, short installed logo makes the cards start much higher than the
       old fixed 66-pixel assumption. */
    menu.logo_img = (uint32_t *)(uintptr_t)1;
    menu.logo_img_w = 1000;
    menu.logo_img_h = 20;
    menu.selected_item = 1;
    start_menu_handle_mouse_motion(&menu, 200.0f, 43.0f);
    assert(menu.selected_item == 0);
    menu.logo_img = NULL;
    menu.logo_img_w = menu.logo_img_h = 0;

    /* Card artwork must be contained, not stretched to 410x300.  A 2:1
       source should occupy 410x205 and leave equal letterbox bands. */
    static uint32_t wide_card[2] = {0xFF0000FF, 0xFFFF0000};
    static uint32_t menu_pixels[MENU_WIDTH * MENU_HEIGHT];
    menu.captive_img = wide_card;
    menu.captive_img_w = 2;
    menu.captive_img_h = 1;
    menu.liberation_img = NULL;
    menu.liberation_img_w = menu.liberation_img_h = 0;
    memset(menu_pixels, 0, sizeof(menu_pixels));
    start_menu_render(&menu, menu_pixels, MENU_WIDTH, MENU_HEIGHT);
    const int card_x = (MENU_WIDTH - (410 * 2 + 20)) / 2;
    const int card_y = 45 + 18; /* no logo image is installed in this test */
    assert(menu_pixels[(card_y + 4) * MENU_WIDTH + card_x + 100] ==
           0xFF1A1020);
    assert(menu_pixels[(card_y + 60) * MENU_WIDTH + card_x + 100] !=
           0xFF1A1020);
    /* Preserve both outer rows of square artwork. The cover must not crop
       away titles or other content at the image edges. */
    static uint32_t square_card[4] = {
        0xFF0000FF, 0xFF0000FF, 0xFFFF0000, 0xFFFF0000
    };
    menu.captive_img = square_card;
    menu.captive_img_w = menu.captive_img_h = 2;
    start_menu_render(&menu, menu_pixels, MENU_WIDTH, MENU_HEIGHT);
    assert(menu_pixels[(card_y + 4) * MENU_WIDTH + card_x + 100] == 0xFFFF0000);
    assert(menu_pixels[(card_y + 295) * MENU_WIDTH + card_x + 100] == 0xFF0000FF);
    menu.captive_img = NULL;
    menu.captive_img_w = menu.captive_img_h = 0;

    snprintf(menu.data_path, sizeof(menu.data_path), ".");

    /* Automatic startup verification must share the bounded scanner without
       replacing the first menu frame with the scanner screen. */
    start_menu_start_scan(&menu, menu.data_path, false);
    assert(!menu.in_scanner && menu.scanner_background && !menu.scanner_done);
    int background_progress = menu.scanner_progress;
    start_menu_update(&menu);
    assert(menu.scanner_progress == background_progress + 1);

    /* Explicit D scanning shows the same bounded progress operation. */
    event = key_event(SDLK_D);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.in_scanner && !menu.scanner_done);
    int scan_progress = menu.scanner_progress;
    start_menu_update(&menu);
    assert(menu.scanner_progress == scan_progress + 1);
    event = key_event(SDLK_ESCAPE);
    start_menu_handle_event(&menu, &event);
    assert(!menu.in_scanner && !menu.scanner_vfs_ready);

    /* item 7 = Quit */
    menu.selected_item = 7;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_QUIT);

    /* Continue only works when save exists */
    menu.selected_item = 2;
    menu.captive_save_exists = false;
    event = key_event(SDLK_RETURN);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    menu.captive_save_exists = true;
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_CONTINUE_CAPTIVE);

    /* A file with the right name but no valid dungeon header must not make
       Continue available. */
    char cwd[1024];
    assert(getcwd(cwd, sizeof(cwd)));
#ifdef _WIN32
    char temp_dir[1200];
    assert(snprintf(temp_dir, sizeof(temp_dir), "%s/opencaptive-menu-save-%llu",
                    cwd, (unsigned long long)SDL_GetTicksNS()) > 0);
    assert(SDL_CreateDirectory(temp_dir));
#else
    char temp_dir[] = "/tmp/opencaptive-menu-save-XXXXXX";
    assert(mkdtemp(temp_dir));
#endif
    assert(chdir(temp_dir) == 0);
    FILE *invalid_save = fopen("opencaptive.sav", "wb");
    assert(invalid_save);
    assert(fputs("not an OpenCaptive save", invalid_save) >= 0);
    assert(fclose(invalid_save) == 0);
    start_menu_check_saves(&menu);
    assert(!menu.captive_save_exists);
    GameState saved_game;
    CreatureList saved_creatures = {0};
    PuzzleList saved_puzzles = {0};
    game_state_init(&saved_game, GAME_CAPTIVE, 1);
    assert(game_state_new_captive_mission(&saved_game, 1));
    assert(save_game(&saved_game, &saved_creatures, &saved_puzzles,
                     "opencaptive.sav"));

    /* Continue must select the newest valid Captive dungeon save.
       A newer file with a save-slot name but invalid contents is ignored. */
    assert(save_game(&saved_game, &saved_creatures, &saved_puzzles,
                     "opencaptive_slot2.sav"));
    assert(save_game(&saved_game, &saved_creatures, &saved_puzzles,
                     "opencaptive_slot5.sav"));
    const struct timespec slot2_times[2] = {
        {.tv_sec = 100, .tv_nsec = 100}, {.tv_sec = 100, .tv_nsec = 100}
    };
    const struct timespec slot5_times[2] = {
        {.tv_sec = 100, .tv_nsec = 900}, {.tv_sec = 100, .tv_nsec = 900}
    };
    const struct timespec invalid_slot_times[2] = {
        {.tv_sec = 300, .tv_nsec = 0}, {.tv_sec = 300, .tv_nsec = 0}
    };
    const struct timespec older_times[2] = {
        {.tv_sec = 90, .tv_nsec = 0}, {.tv_sec = 90, .tv_nsec = 0}
    };
    assert(test_set_file_times("opencaptive.sav", older_times) == 0);
    assert(test_set_file_times("opencaptive_slot2.sav", slot2_times) == 0);
    assert(test_set_file_times("opencaptive_slot5.sav", slot5_times) == 0);
    /* Keep a valid header while cutting off the map payload. */
    assert(save_game(&saved_game, &saved_creatures, &saved_puzzles,
                     "opencaptive_slot9.sav"));
    struct stat damaged;
    assert(stat("opencaptive_slot9.sav", &damaged) == 0);
    assert(damaged.st_size > 100);
    assert(test_truncate_file("opencaptive_slot9.sav", damaged.st_size - 100) == 0);
    assert(test_set_file_times("opencaptive_slot9.sav", invalid_slot_times) == 0);
    start_menu_check_saves(&menu);
    assert(menu.captive_save_exists);
    assert(menu.captive_save_slot == 5);
    event = key_event(SDLK_F6);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == -1 && menu.selected_item == 2);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 2);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 5);
    /* The visible Next control cycles without starting Continue. */
    assert(start_menu_handle_click(&menu, 70.0f, 415.0f) ==
           MENU_RESULT_NONE);
    assert(menu.captive_save_slot == -1 && menu.selected_item == 2);
    assert(start_menu_handle_click(&menu, 200.0f, 415.0f) ==
           MENU_RESULT_CONTINUE_CAPTIVE);
    event = key_event(SDLK_F6);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 2);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 5);
    /* The advertised slot can disappear after the menu scan. Continue
       must retry the next valid numbered save and retain its slot. */
    assert(rename("opencaptive_slot5.sav", "hidden-slot5") == 0);
    static GameState restored_game;
    CreatureList restored_creatures = {0};
    PuzzleList restored_puzzles = {0};
    int loaded_slot = -2;
    bool used_fallback = false;
    assert(start_menu_load_captive_save(&menu, &restored_game,
        &restored_creatures, &restored_puzzles, load_game, &loaded_slot, &used_fallback));
    assert(loaded_slot == 2 && used_fallback && restored_game.mission == 1);
    assert(rename("hidden-slot5", "opencaptive_slot5.sav") == 0);
    /* An unnumbered save made after numbered saves must take precedence. */
    assert(test_set_file_times("opencaptive.sav", invalid_slot_times) == 0);
    start_menu_check_saves(&menu);
    assert(menu.captive_save_exists && menu.captive_save_slot == -1);
    /* If every valid save disappears, leave the destination untouched. */
    assert(rename("opencaptive.sav", "hidden-legacy") == 0);
    assert(rename("opencaptive_slot2.sav", "hidden-slot2") == 0);
    assert(rename("opencaptive_slot5.sav", "hidden-slot5") == 0);
    loaded_slot = -2;
    used_fallback = false;
    restored_game.gold = 123;
    assert(!start_menu_load_captive_save(&menu, &restored_game,
        &restored_creatures, &restored_puzzles, load_game, &loaded_slot, &used_fallback));
    assert(!menu.captive_save_exists && loaded_slot == -2 &&
           !used_fallback && restored_game.gold == 123);
    assert(rename("hidden-legacy", "opencaptive.sav") == 0);
    assert(rename("hidden-slot2", "opencaptive_slot2.sav") == 0);
    assert(rename("hidden-slot5", "opencaptive_slot5.sav") == 0);
    /* A newer navigation checkpoint must also be offered by Continue. */
    static GameState navigation;
    game_state_init(&navigation, GAME_CAPTIVE, 1);
    navigation.mode = STATE_HOLAMAP;
    navigation.captive_saved_orbit_valid = 1u;
    navigation.captive_saved_orbit.active = true;
    navigation.captive_saved_orbit.phase = 6u;
    navigation.captive_saved_orbit.target_heading = 0x40u;
    navigation.captive_saved_orbit.route_index = 42u;
    navigation.captive_saved_orbit.vector.x = 0x10000u;
    navigation.captive_saved_orbit.vector.y = 0x10000u;
    navigation.captive_saved_orbit.schedule.step_count = 10u;
    navigation.captive_saved_orbit.schedule.step_delay = 1u;
    assert(save_game(&navigation, &saved_creatures, &saved_puzzles,
                     "opencaptive_slot9.sav"));
    assert(save_game_is_captive("opencaptive_slot9.sav"));
    assert(!save_game_is_captive_dungeon("opencaptive_slot9.sav"));
    assert(test_set_file_times("opencaptive_slot9.sav", invalid_slot_times) == 0);
    start_menu_check_saves(&menu);
    assert(menu.captive_save_exists && menu.captive_save_slot == 9);
    loaded_slot = -2;
    used_fallback = false;
    assert(start_menu_load_captive_save(&menu, &restored_game,
        &restored_creatures, &restored_puzzles, load_game, &loaded_slot, &used_fallback));
    assert(loaded_slot == 9 && !used_fallback &&
           restored_game.mode == STATE_ORBIT &&
           restored_game.captive_saved_orbit_valid &&
           restored_game.captive_saved_orbit.route_index == 42u);
    /* Navigate both ways through existing slots, including the quick save. */
    event = key_event(SDLK_F6);
    event.key.mod = SDL_KMOD_SHIFT;
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 5);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 2);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == -1);
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == 9);
    event.key.mod = 0;
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == -1);
    event.key.repeat = true;
    assert(start_menu_handle_event(&menu, &event) == MENU_RESULT_NONE);
    assert(menu.captive_save_slot == -1);
    start_menu_check_saves(&menu);
    assert(menu.captive_save_slot == 9);
    /* A structurally readable checkpoint rejected by the runtime must
       fall back to another save, just like a truncated file. */
    loaded_slot = -2;
    used_fallback = false;
    assert(start_menu_load_captive_save(&menu, &restored_game,
        &restored_creatures, &restored_puzzles, reject_slot9,
        &loaded_slot, &used_fallback));
    assert(loaded_slot != 9 && loaded_slot >= -1 && used_fallback);
    start_menu_check_saves(&menu);
    assert(menu.captive_save_slot == 9);
    /* A stale invalid selection must leave the loaded state untouched and
       restore the menu's normal scan results. */
    int previous_mode = restored_game.mode;
    menu.captive_save_slot = 100;
    loaded_slot = -2;
    used_fallback = false;
    assert(!start_menu_load_captive_save(&menu, &restored_game,
        &restored_creatures, &restored_puzzles, load_game, &loaded_slot, &used_fallback));
    assert(loaded_slot == -2 && !used_fallback && menu.captive_save_slot == 9 &&
           restored_game.mode == previous_mode);
    assert(chdir(cwd) == 0);
    const char *test_saves[] = {
        "opencaptive.sav", "opencaptive_slot2.sav",
        "opencaptive_slot5.sav", "opencaptive_slot9.sav"
    };
    for (size_t i = 0; i < sizeof(test_saves) / sizeof(test_saves[0]); ++i) {
        char save_path[1200];
        assert(snprintf(save_path, sizeof(save_path), "%s/%s", temp_dir,
                        test_saves[i]) > 0);
        assert(unlink(save_path) == 0);
    }
    assert(rmdir(temp_dir) == 0);

    puts("All start menu tests passed");
    return 0;
}
