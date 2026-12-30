#include "save_paths.h"
#include "data_vfs.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool path_join(const char *directory, const char *leaf,
                      char *path, size_t capacity) {
    if (!leaf || !leaf[0] || !path || capacity == 0) return false;
    if (!directory || !directory[0]) {
        int n = snprintf(path, capacity, "%s", leaf);
        return n >= 0 && (size_t)n < capacity;
    }
    size_t length = strlen(directory);
    const char *separator = (directory[length - 1] == '/' ||
                             directory[length - 1] == '\\') ? "" : "/";
    int n = snprintf(path, capacity, "%s%s%s", directory, separator, leaf);
    return n >= 0 && (size_t)n < capacity;
}

bool save_paths_init(char *directory, size_t capacity) {
    if (!directory || capacity == 0) return false;
    directory[0] = '\0';
    const char *override = SDL_getenv_unsafe("OPEN_CAPTIVE_SAVE_DIR");
    if (override && override[0]) {
        size_t length = strlen(override);
        if (length >= capacity) {
            SDL_SetError("OpenCaptive save directory path is too long");
            return false;
        }
        if (!SDL_CreateDirectory(override)) return false;
        memcpy(directory, override, length + 1u);
        return true;
    }
    char *preference = SDL_GetPrefPath("yeager", "OpenCaptive");
    if (!preference) return false;
    size_t length = strlen(preference);
    bool fits = length < capacity;
    if (fits) memcpy(directory, preference, length + 1);
    SDL_free(preference);
    return fits;
}

bool save_path_for_write(const char *directory, const char *leaf,
                         char *path, size_t capacity) {
    return path_join(directory, leaf, path, capacity);
}

bool save_path_for_read(const char *directory, const char *leaf,
                        char *path, size_t capacity) {
    if (!leaf || !leaf[0] || !path || capacity == 0) return false;
    char preferred[SAVE_DIRECTORY_MAX];
    if (directory && directory[0]) {
        if (!path_join(directory, leaf, preferred, sizeof(preferred))) return false;
        struct stat st;
        if (stat(preferred, &st) == 0) {
            if (!S_ISREG(st.st_mode)) return false;
            return path_join(directory, leaf, path, capacity);
        }
        /* Only a missing preferred save permits the legacy fallback.
         * Permission errors and invalid directories must remain visible. */
        if (errno != ENOENT) return false;
    }

    /* An explicit save directory also isolates reads from legacy CWD files. */
    const char *override = SDL_getenv_unsafe("OPEN_CAPTIVE_SAVE_DIR");
    if (directory && override && override[0] && strcmp(directory, override) == 0)
        return path_join(directory, leaf, path, capacity);

    struct stat legacy;
    if (stat(leaf, &legacy) == 0) {
        if (S_ISREG(legacy.st_mode)) return path_join(NULL, leaf, path, capacity);
        /* With no preferred directory the legacy path is the requested path.
         * Never hand a directory or special file to a save reader. */
        if (!directory || !directory[0]) return false;
    } else if ((!directory || !directory[0]) && errno != ENOENT) {
        return false;
    }

    return path_join(directory, leaf, path, capacity);
}
