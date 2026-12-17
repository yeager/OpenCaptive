#ifndef SAVE_PATHS_H
#define SAVE_PATHS_H

#include <stdbool.h>
#include <stddef.h>

#define SAVE_DIRECTORY_MAX 1024

/* OPEN_CAPTIVE_SAVE_DIR overrides SDL's per-user preference directory. */
bool save_paths_init(char *directory, size_t capacity);

/* Writes target the supplied directory. Reads prefer its existing files,
 * then legacy CWD files unless OPEN_CAPTIVE_SAVE_DIR selected the directory. */
bool save_path_for_write(const char *directory, const char *leaf,
                         char *path, size_t capacity);
bool save_path_for_read(const char *directory, const char *leaf,
                        char *path, size_t capacity);

#endif
