#ifndef SAVE_FILE_SYNC_H
#define SAVE_FILE_SYNC_H

#include <stdbool.h>
#include <stdio.h>
#include <errno.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

/* Flush a temporary save before replacing the previous checkpoint.
 * The caller still owns the stream and must check fclose as well. */
static inline bool save_file_sync(FILE *stream) {
    if (!stream || fflush(stream) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(stream)) == 0;
#else
    int result;
    do {
        result = fsync(fileno(stream));
    } while (result != 0 && errno == EINTR);
    return result == 0;
#endif
}

#endif
