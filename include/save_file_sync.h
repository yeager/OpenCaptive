#ifndef SAVE_FILE_SYNC_H
#define SAVE_FILE_SYNC_H

#include <stdbool.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

/* Include the process ID in fallback names so abandoned temporary files
 * from earlier runs cannot exhaust the ordinary save names. */
static inline unsigned long save_process_id(void) {
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

/* Slot inspection runs on the UI thread. Opening a FIFO for ordinary
 * buffered reading can wait indefinitely for a writer. */
static inline FILE *save_open_regular_read(const char *path, bool reject_link) {
    if (!path || !*path) { errno = EINVAL; return NULL; }
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (reject_link && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))) {
        errno = EINVAL;
        return NULL;
    }
    return fopen(path, "rb");
#else
    struct stat info;
    if ((reject_link ? lstat(path, &info) : stat(path, &info)) != 0) return NULL;
    if (!S_ISREG(info.st_mode)) { errno = EINVAL; return NULL; }
    int flags = O_RDONLY | O_NONBLOCK;
#ifdef O_NOFOLLOW
    if (reject_link) flags |= O_NOFOLLOW;
#endif
    int fd = open(path, flags);
    if (fd < 0) return NULL;
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    FILE *stream = fdopen(fd, "rb");
    if (!stream) { int error = errno; close(fd); errno = error; }
    return stream;
#endif
}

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

/* Replace a checkpoint and request persistence of its directory entry.
 * Once rename succeeds the new file is authoritative, even if the directory
 * cannot be synced on this filesystem. */
static inline bool save_replace_file(const char *temporary, const char *path) {
    if (!temporary || !path || !*path) return false;
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path);
    if (attributes != INVALID_FILE_ATTRIBUTES &&
        (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        errno = EINVAL;
        return false;
    }
#else
    /* A save slot must never replace a directory, device, pipe or symlink. */
    struct stat destination;
    if (lstat(path, &destination) == 0) {
        if (!S_ISREG(destination.st_mode)) { errno = EINVAL; return false; }
    } else if (errno != ENOENT) {
        return false;
    }
#endif
#ifdef _WIN32
    /* A reader or file scanner can briefly hold the destination without
     * delete sharing. Retry only transient Windows sharing failures. */
    for (unsigned attempt = 0u; ; ++attempt) {
        if (MoveFileExA(temporary, path,
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DWORD error = GetLastError();
        if (attempt == 7u ||
            (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION &&
             error != ERROR_ACCESS_DENIED)) {
            errno = error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL ? ENOSPC :
                error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION ||
                error == ERROR_LOCK_VIOLATION ? EACCES : EIO;
            return false;
        }
        Sleep(attempt < 3u ? (10u << attempt) : 80u);
    }
#else
    const char *slash = strrchr(path, '/');
    size_t length = slash ? (size_t)(slash - path) : 0u;
    char *directory = malloc(length + 2u);
    if (!directory) return false;
    if (length) memcpy(directory, path, length);
    else directory[0] = slash ? '/' : '.';
    directory[length ? length : 1u] = '\0';
    int fd = open(directory, O_RDONLY);
    free(directory);
    if (rename(temporary, path) != 0) {
        int error = errno;
        if (fd >= 0) close(fd);
        errno = error;
        return false;
    }
    int result = -1;
    if (fd >= 0) {
        do { result = fsync(fd); } while (result != 0 && errno == EINTR);
        close(fd);
    }
    if (result != 0)
        fprintf(stderr, "Warning: save directory synchronization failed.\n");
    return true;
#endif
}

#endif
