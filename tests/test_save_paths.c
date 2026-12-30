#include "save_paths.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    char root[128], nested[160], invalid[180], output[256];
    SDL_PathInfo info;
    snprintf(root, sizeof(root), "save-path-test-%llu",
             (unsigned long long)SDL_GetTicksNS());
    assert(!SDL_GetPathInfo(root, &info));
    assert(SDL_CreateDirectory(root));
    snprintf(nested, sizeof(nested), "%s/nested", root);
    assert(SDL_setenv_unsafe("OPEN_CAPTIVE_SAVE_DIR", nested, 1) == 0);
    assert(save_paths_init(output, sizeof(output)) && strcmp(output, nested) == 0);
    assert(SDL_GetPathInfo(nested, &info) && info.type == SDL_PATHTYPE_DIRECTORY);
    assert(save_paths_init(output, sizeof(output)));
    assert(!save_paths_init(output, 2));
    assert(save_path_for_write(nested, "slot.sav", output, sizeof(output)));
    assert(!save_path_for_read(nested, NULL, output, sizeof(output)));
    /* A legacy path without a profile directory must also be a regular file. */
    assert(!save_path_for_read(NULL, root, output, sizeof(output)));
    assert(!save_path_for_read("", root, output, sizeof(output)));
    assert(save_path_for_read(NULL, "missing-save.sav", output, sizeof(output)));
    assert(strcmp(output, "missing-save.sav") == 0);

    /* A legacy file must not leak into an explicitly isolated profile. */
    char legacy_leaf[160], preferred[256];
    snprintf(legacy_leaf, sizeof(legacy_leaf), "%s.sav", root);
    FILE *legacy = fopen(legacy_leaf, "wbx");
    assert(legacy && fclose(legacy) == 0);
    assert(save_path_for_write(nested, legacy_leaf, preferred, sizeof(preferred)));
    assert(save_path_for_read(nested, legacy_leaf, output, sizeof(output)));
    assert(strcmp(output, preferred) == 0);
    assert(SDL_setenv_unsafe("OPEN_CAPTIVE_SAVE_DIR", "", 1) == 0);
    assert(save_path_for_read(nested, legacy_leaf, output, sizeof(output)));
    assert(strcmp(output, legacy_leaf) == 0);
    /* A directory occupying the preferred filename must never cause a
     * different legacy save to be loaded. */
    assert(SDL_CreateDirectory(preferred));
    assert(!save_path_for_read(nested, legacy_leaf, output, sizeof(output)));
    assert(SDL_RemovePath(preferred));
    assert(remove(legacy_leaf) == 0);

    snprintf(invalid, sizeof(invalid), "%s/file", root);
    FILE *file = fopen(invalid, "wb");
    assert(file && fclose(file) == 0);
    size_t length = strlen(invalid);
    snprintf(invalid + length, sizeof(invalid) - length, "/child");
    assert(SDL_setenv_unsafe("OPEN_CAPTIVE_SAVE_DIR", invalid, 1) == 0);
    assert(!save_paths_init(output, sizeof(output)));
    invalid[length] = '\0';
    assert(SDL_RemovePath(invalid));
    assert(SDL_RemovePath(nested));
    assert(SDL_RemovePath(root));
    return 0;
}
