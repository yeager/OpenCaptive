#include "save_thumbnail.h"
#include "save_file_sync.h"
#include "save_checksum.h"
#include "save_format.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static void write_test_u32(FILE *f, uint32_t value) {
    unsigned char bytes[4] = {(unsigned char)value, (unsigned char)(value >> 8),
        (unsigned char)(value >> 16), (unsigned char)(value >> 24)};
    assert(fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes));
}

static void test_checksum_versions(void) {
    const char *path = "opencaptive-thumbnail-crc-test.sav";
    uint32_t pixels[SAVE_THUMB_PIXELS] = {0}, result[SAVE_THUMB_PIXELS];
    assert(!save_version_has_checksum(SAVE_VERSION - 1u));
    assert(!save_version_has_checksum(SAVE_VERSION_CARRIED_BANK_EXTENDED + 1u));
    for (uint32_t version = SAVE_VERSION; version <= SAVE_VERSION_CARRIED_BANK_EXTENDED; ++version) {
        FILE *f = fopen(path, "w+b");
        assert(f);
        write_test_u32(f, SAVE_MAGIC);
        write_test_u32(f, version);
        write_test_u32(f, 0x12345678u);
        assert(fflush(f) == 0);
        uint32_t crc;
        assert(save_payload_crc(f, 12, &crc));
        assert(fseek(f, 0, SEEK_END) == 0);
        write_test_u32(f, 0x31435243u);
        write_test_u32(f, crc);
        assert(fclose(f) == 0);
        assert(save_game_write_thumbnail(path, pixels, SAVE_THUMB_W, SAVE_THUMB_H));
        assert(save_read_thumbnail(path, result));
        f = fopen(path, "r+b");
        assert(f && fseek(f, 8, SEEK_SET) == 0 && fputc(0, f) == 0 && fclose(f) == 0);
        assert(!save_read_thumbnail(path, result));
        assert(!save_game_write_thumbnail(path, pixels, SAVE_THUMB_W, SAVE_THUMB_H));
        assert(remove(path) == 0);
    }
}

static void test_save_payload_crc(void) {
    FILE *stream = tmpfile();
    assert(stream);
    assert(fwrite("123456789", 1, 9, stream) == 9 && fflush(stream) == 0);
    uint32_t crc;
    assert(save_payload_crc(stream, 9, &crc) && crc == 0xCBF43926u);
    assert(save_payload_crc(stream, 0, &crc) && crc == 0u);
    assert(!save_payload_crc(stream, -1, &crc));
    assert(!save_payload_crc(stream, 10, &crc));
    assert(fseek(stream, 0, SEEK_SET) == 0);
    uint32_t reference = UINT32_MAX;
    for (unsigned i = 0; i < 16387u; ++i) {
        unsigned char byte = (unsigned char)(i * 73u + (i >> 5));
        assert(fputc(byte, stream) != EOF);
        reference ^= byte;
        for (unsigned bit = 0; bit < 8u; ++bit)
            reference = (reference >> 1) ^ (0xEDB88320u & (0u - (reference & 1u)));
    }
    assert(fflush(stream) == 0);
    assert(save_payload_crc(stream, 16387, &crc) && crc == ~reference);
    assert(fclose(stream) == 0);
}

#ifdef _WIN32
static DWORD WINAPI release_checkpoint_reader(LPVOID handle) {
    Sleep(60);
    CloseHandle((HANDLE)handle);
    return 0;
}

static void test_replace_after_reader_releases(void) {
    const char *destination = "opencaptive-replace-destination.tmp";
    const char *source = "opencaptive-replace-source.tmp";
    FILE *f = fopen(destination, "wb");
    assert(f && fputc('A', f) == 'A' && fclose(f) == 0);
    f = fopen(source, "wb");
    assert(f && fputc('B', f) == 'B' && fclose(f) == 0);
    HANDLE reader = CreateFileA(destination, GENERIC_READ, FILE_SHARE_READ,
                                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(reader != INVALID_HANDLE_VALUE);
    HANDLE thread = CreateThread(NULL, 0, release_checkpoint_reader, reader, 0, NULL);
    assert(thread);
    assert(save_replace_file(source, destination));
    assert(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    CloseHandle(thread);
    f = fopen(destination, "rb");
    assert(f && fgetc(f) == 'B' && fclose(f) == 0);
    assert(remove(destination) == 0);
}
#endif

int main(void) {
    test_save_payload_crc();
    test_checksum_versions();
#ifdef _WIN32
    test_replace_after_reader_releases();
#endif
#ifndef _WIN32
    char directory[] = "opencaptive-save-directory-XXXXXX";
    assert(mkdtemp(directory));
    char destination[128], temporary_path[128];
    assert(snprintf(destination, sizeof(destination), "%s/save", directory) > 0);
    assert(snprintf(temporary_path, sizeof(temporary_path), "%s/temporary", directory) > 0);
    FILE *checkpoint = fopen(destination, "wb");
    assert(checkpoint && fputc('A', checkpoint) == 'A' && fclose(checkpoint) == 0);
    checkpoint = fopen(temporary_path, "wb");
    assert(checkpoint && fputc('B', checkpoint) == 'B' && save_file_sync(checkpoint));
    assert(fclose(checkpoint) == 0 && save_replace_file(temporary_path, destination));
    assert(!save_replace_file(temporary_path, destination));
    checkpoint = fopen(destination, "rb");
    assert(checkpoint && fgetc(checkpoint) == 'B' && fclose(checkpoint) == 0);
    uint32_t pixel = 0xff123456u;
    assert(unlink(destination) == 0);
    assert(mkfifo(destination, 0600) == 0);
    assert(!save_game_write_thumbnail(destination, &pixel, 1, 1));
    struct stat info;
    assert(lstat(destination, &info) == 0 && S_ISFIFO(info.st_mode));
    assert(unlink(destination) == 0);
    checkpoint = fopen(temporary_path, "wb");
    assert(checkpoint && fputc('C', checkpoint) == 'C' && fclose(checkpoint) == 0);
    assert(symlink("temporary", destination) == 0);
    assert(!save_game_write_thumbnail(destination, &pixel, 1, 1));
    assert(lstat(destination, &info) == 0 && S_ISLNK(info.st_mode));
    checkpoint = fopen(temporary_path, "rb");
    assert(checkpoint && fgetc(checkpoint) == 'C' && fclose(checkpoint) == 0);
    assert(remove(destination) == 0 && remove(temporary_path) == 0 && rmdir(directory) == 0);
#endif
    assert(!save_file_sync(NULL));
    FILE *temporary_stream = tmpfile();
    assert(temporary_stream && fputc('X', temporary_stream) == 'X');
    assert(save_file_sync(temporary_stream) && fclose(temporary_stream) == 0);
#ifdef __linux__
    FILE *full = fopen("/dev/full", "wb");
    if (full) {
        (void)fputc('X', full);
        assert(!save_file_sync(full));
        (void)fclose(full);
    }
#endif
    const char *path = "opencaptive-thumbnail-test.sav";
    const char *temporary = "opencaptive-thumbnail-test.sav.thumb.tmp.0";
    const char payload[] = "save payload";
    uint32_t first[SAVE_THUMB_PIXELS], second[SAVE_THUMB_PIXELS];
    uint32_t result[SAVE_THUMB_PIXELS];
    for (size_t i = 0; i < SAVE_THUMB_PIXELS; ++i) {
        first[i] = 0xff000000u | (uint32_t)i;
        second[i] = 0xff100000u | (uint32_t)i;
    }
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(payload, 1, sizeof(payload), f) == sizeof(payload));
    assert(fclose(f) == 0);

    /* A busy temporary path must be preserved while another name is used. */
    f = fopen(temporary, "wb");
    assert(f && fputc('X', f) == 'X' && fclose(f) == 0);
    assert(save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    f = fopen(temporary, "rb");
    assert(f && fgetc(f) == 'X' && fclose(f) == 0);
    assert(remove(temporary) == 0);
    f = fopen(path, "rb");
    char actual[sizeof(payload)];
    assert(f && fread(actual, 1, sizeof(actual), f) == sizeof(actual));
    assert(memcmp(actual, payload, sizeof(payload)) == 0);
    assert(fclose(f) == 0);

    assert(save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    assert(save_read_thumbnail(path, result));
    assert(memcmp(first, result, sizeof(first)) == 0);
    assert(save_game_write_thumbnail(path, second, SAVE_THUMB_W, SAVE_THUMB_H));
    assert(save_read_thumbnail(path, result));
    assert(memcmp(second, result, sizeof(second)) == 0);
#ifndef _WIN32
    /* A real write failure must preserve the previous preview and payload. */
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        struct rlimit limit = {1024, 1024};
        if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || setrlimit(RLIMIT_FSIZE, &limit) != 0)
            _exit(2);
        _exit(save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H) ? 1 : 0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(save_read_thumbnail(path, result) && memcmp(second, result, sizeof(second)) == 0);
#endif
    /* Exhausting temporary names must leave the existing preview intact. */
    char busy[128];
    for (unsigned i = 0; i < 128u; ++i) {
        snprintf(busy, sizeof(busy), "%s.thumb.tmp.%u", path, i);
        f = fopen(busy, "wb");
        assert(f && fputc('X', f) == 'X' && fclose(f) == 0);
    }
    assert(!save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    assert(save_read_thumbnail(path, result));
    assert(memcmp(second, result, sizeof(second)) == 0);
    for (unsigned i = 0; i < 128u; ++i) {
        snprintf(busy, sizeof(busy), "%s.thumb.tmp.%u", path, i);
        f = fopen(busy, "rb");
        assert(f && fgetc(f) == 'X' && fclose(f) == 0);
        assert(remove(busy) == 0);
    }
    f = fopen(path, "rb");
    assert(f && fread(actual, 1, sizeof(actual), f) == sizeof(actual));
    assert(memcmp(actual, payload, sizeof(payload)) == 0);
    assert(fseek(f, 0, SEEK_END) == 0);
    assert(ftell(f) == (long)(sizeof(payload) + 4 + SAVE_THUMB_PIXELS * 4));
    assert(fclose(f) == 0 && remove(path) == 0);

    /* A valid unadorned save may contain CTMB at the apparent trailer
     * offset. Replacing its preview must preserve the complete payload. */
    static unsigned char payload_with_collision[4 + SAVE_THUMB_PIXELS * 4 + 64];
    static unsigned char copy[sizeof(payload_with_collision)];
    memcpy(payload_with_collision, "OCSV", 4);
    memcpy(payload_with_collision + 64, "CTMB", 4);
    f = fopen(path, "w+b");
    assert(f && fwrite(payload_with_collision, 1, sizeof(payload_with_collision) - 8, f) ==
           sizeof(payload_with_collision) - 8 && fflush(f) == 0);
    uint32_t crc;
    assert(save_payload_crc(f, (long)sizeof(payload_with_collision) - 8, &crc));
    memcpy(payload_with_collision + sizeof(payload_with_collision) - 8, "CRC1", 4);
    for (unsigned i = 0; i < 4; ++i)
        payload_with_collision[sizeof(payload_with_collision) - 4 + i] = (unsigned char)(crc >> (8u*i));
    assert(fseek(f, (long)sizeof(payload_with_collision) - 8, SEEK_SET) == 0 &&
           fwrite(payload_with_collision + sizeof(payload_with_collision) - 8, 1, 8, f) == 8 &&
           fclose(f) == 0);
    assert(!save_read_thumbnail(path, result));
    assert(save_game_write_thumbnail(path, first, SAVE_THUMB_W, SAVE_THUMB_H));
    f = fopen(path, "rb");
    assert(f && fread(copy, 1, sizeof(copy), f) == sizeof(copy) &&
           memcmp(copy, payload_with_collision, sizeof(copy)) == 0 && fclose(f) == 0);
    assert(save_read_thumbnail(path, result) && memcmp(first, result, sizeof(first)) == 0);
    assert(remove(path) == 0);
    return 0;
}
