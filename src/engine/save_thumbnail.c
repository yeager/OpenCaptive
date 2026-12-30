#include "save_thumbnail.h"
#include "save_file_sync.h"
#include "save_checksum.h"
#include "save_format.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* Trailer format: 4-byte magic + SAVE_THUMB_PIXELS little-endian uint32
 * pixels (0xAARRGGBB), appended after whatever a save_load.c writer put
 * in the file. Self-describing so load_game() can tell an old save
 * (no trailer) apart from a save with a preview, without either format
 * needing a version bump. */
#define SAVE_THUMB_MAGIC 0x424D5443u /* "CTMB" */
#define SAVE_THUMB_BLOCK_SIZE (4 + (long)SAVE_THUMB_PIXELS * 4)

static bool write_u32_le(FILE *f, uint32_t value) {
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8),
                        (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return f && fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
}

static bool read_u32_le(FILE *f, uint32_t *value) {
    uint8_t bytes[4];
    if (!f || !value || fread(bytes, 1, sizeof(bytes), f) != sizeof(bytes)) return false;
    *value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    return true;
}

/* Current saves carry a checksum before the optional preview. Legacy saves
 * have no checksum and remain readable by the full save loader. */
static bool thumbnail_payload_valid(FILE *f, long end) {
    uint32_t magic, version;
    if (end < 8) return true;
    if (fseek(f, 0, SEEK_SET) != 0 || !read_u32_le(f, &magic) ||
        !read_u32_le(f, &version)) return false;
    if (magic != SAVE_MAGIC || !save_version_has_checksum(version)) return true;
    if (save_checksum_at_end(f, end)) return true;
    if (end < SAVE_THUMB_BLOCK_SIZE) return false;
    /* A damaged preview signature can be replaced when the preceding
     * checksummed payload is intact. */
    return save_checksum_at_end(f, end - SAVE_THUMB_BLOCK_SIZE);
}

/* Updating a preview must never block on a pipe or follow a slot symlink. */
static FILE *thumbnail_open_regular(const char *path) {
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return NULL;
    return fopen(path, "rb");
#else
    struct stat info;
    if (lstat(path, &info) != 0 || !S_ISREG(info.st_mode)) return NULL;
    int flags = O_RDONLY | O_NONBLOCK;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    int fd = open(path, flags);
    if (fd < 0) return NULL;
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        close(fd);
        return NULL;
    }
    FILE *stream = fdopen(fd, "rb");
    if (!stream) close(fd);
    return stream;
#endif
}

bool save_thumbnail_write_stream(FILE *stream, const uint32_t *framebuffer,
                                 int fb_width, int fb_height) {
    if (!stream || !framebuffer || fb_width <= 0 || fb_height <= 0) return false;
    if (!write_u32_le(stream, SAVE_THUMB_MAGIC)) return false;
    for (int y = 0; y < SAVE_THUMB_H; ++y) {
        size_t sy = (size_t)y * (size_t)fb_height / SAVE_THUMB_H;
        for (int x = 0; x < SAVE_THUMB_W; ++x) {
            size_t sx = (size_t)x * (size_t)fb_width / SAVE_THUMB_W;
            if (!write_u32_le(stream, framebuffer[sy * (size_t)fb_width + sx]))
                return false;
        }
    }
    return true;
}

bool save_game_write_thumbnail(const char *path, const uint32_t *framebuffer,
                               int fb_width, int fb_height) {
    if (!path || !framebuffer || fb_width <= 0 || fb_height <= 0) return false;

    FILE *f = thumbnail_open_regular(path);
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long file_end = ftell(f);
    if (file_end < 0) { fclose(f); return false; }
    if (!thumbnail_payload_valid(f, file_end)) { fclose(f); return false; }

    /* Replace-not-append: drop a previously written trailer first so
     * repeated saves do not grow the file by one trailer every time. */
    if (file_end >= SAVE_THUMB_BLOCK_SIZE) {
        long maybe_trailer = file_end - SAVE_THUMB_BLOCK_SIZE;
        uint32_t existing_magic = 0;
        if (fseek(f, maybe_trailer, SEEK_SET) == 0 &&
            read_u32_le(f, &existing_magic) &&
            (existing_magic == SAVE_THUMB_MAGIC || save_checksum_at_end(f, maybe_trailer)) &&
            !save_checksum_at_end(f, file_end)) {
            file_end = maybe_trailer;
        }
    }

    size_t path_length = strlen(path);
    if (path_length > SIZE_MAX - 16u) { fclose(f); return false; }
    char *temporary = malloc(path_length + 16u);
    if (!temporary) { fclose(f); return false; }
    /* A crashed writer can leave a temporary file behind. Try another name
     * without truncating or removing a file owned by another writer. */
    FILE *out = NULL;
    for (unsigned attempt = 0; attempt < 128u; ++attempt) {
        snprintf(temporary, path_length + 16u, "%s.thumb.tmp.%u", path, attempt);
        out = fopen(temporary, "wbx");
        if (out || errno != EEXIST) break;
    }
    if (!out) { free(temporary); fclose(f); return false; }
    bool ok = fseek(f, 0, SEEK_SET) == 0;
    unsigned char buffer[8192];
    for (long remaining = file_end; ok && remaining > 0;) {
        size_t count = remaining > (long)sizeof(buffer)
            ? sizeof(buffer) : (size_t)remaining;
        ok = fread(buffer, 1, count, f) == count &&
             fwrite(buffer, 1, count, out) == count;
        remaining -= (long)count;
    }
    if (fclose(f) != 0) ok = false;
    if (ok) ok = save_thumbnail_write_stream(out, framebuffer, fb_width, fb_height);
    if (ok) ok = save_file_sync(out);
    if (fclose(out) != 0) ok = false;
    if (ok) ok = save_replace_file(temporary, path);
    if (!ok) remove(temporary);
    free(temporary);
    return ok;
}

bool save_read_thumbnail(const char *path, uint32_t *out_pixels) {
    if (!path || !out_pixels) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    bool ok = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        long file_end = ftell(f);
        if (file_end >= SAVE_THUMB_BLOCK_SIZE && thumbnail_payload_valid(f, file_end)) {
            long trailer = file_end - SAVE_THUMB_BLOCK_SIZE;
            uint32_t magic = 0;
            if (fseek(f, trailer, SEEK_SET) == 0 &&
                read_u32_le(f, &magic) && magic == SAVE_THUMB_MAGIC &&
                !save_checksum_at_end(f, file_end) && fseek(f, trailer + 4, SEEK_SET) == 0) {
                ok = true;
                for (int i = 0; ok && i < SAVE_THUMB_PIXELS; i++)
                    ok = read_u32_le(f, &out_pixels[i]);
            }
        }
    }
    fclose(f);
    return ok;
}
