#include "captive_data_path.h"

#include <stdio.h>
#include <string.h>

static bool file_exists(const char *path) {
    FILE *file = path ? fopen(path, "rb") : NULL;
    if (!file) return false;
    fclose(file);
    return true;
}

bool captive_data_path_resolve(const char *data_path, char *out,
                               size_t out_size) {
    char batch_path[1200];
    int written;
    if (!data_path || !*data_path || !out || out_size == 0 ||
        strchr(data_path, '"') != NULL) return false;

    written = snprintf(batch_path, sizeof(batch_path), "%s/CAPTIVE.BAT",
                       data_path);
    if (written > 0 && (size_t)written < sizeof(batch_path) &&
        file_exists(batch_path)) {
        written = snprintf(out, out_size, "%s", data_path);
        return written > 0 && (size_t)written < out_size;
    }

    char nested_path[1024];
    written = snprintf(nested_path, sizeof(nested_path),
                       "%s/captivedebug/captive", data_path);
    if (written <= 0 || (size_t)written >= sizeof(nested_path)) return false;
    written = snprintf(batch_path, sizeof(batch_path), "%s/CAPTIVE.BAT",
                       nested_path);
    if (written <= 0 || (size_t)written >= sizeof(batch_path) ||
        !file_exists(batch_path)) return false;
    written = snprintf(out, out_size, "%s", nested_path);
    return written > 0 && (size_t)written < out_size;
}
