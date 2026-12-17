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
