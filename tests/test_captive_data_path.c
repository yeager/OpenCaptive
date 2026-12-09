#define _POSIX_C_SOURCE 200809L

#include "captive_data_path.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__APPLE__)
extern char *mkdtemp(char *template_name);
#endif

static void make_directory(const char *path) {
    assert(mkdir(path, 0700) == 0);
}

static void make_batch(const char *directory) {
    char path[1024];
    int written = snprintf(path, sizeof(path), "%s/CAPTIVE.BAT", directory);
    assert(written > 0 && (size_t)written < sizeof(path));
    FILE *file = fopen(path, "wb");
    assert(file);
    assert(fputs("test-only\n", file) >= 0);
    assert(fclose(file) == 0);
}

static void remove_batch(const char *directory) {
    char path[1024];
    int written = snprintf(path, sizeof(path), "%s/CAPTIVE.BAT", directory);
    assert(written > 0 && (size_t)written < sizeof(path));
    assert(unlink(path) == 0);
}

int main(int argc, char **argv) {
    char root_template[] = "/tmp/opencaptive-data-path.XXXXXX";
    char *root = mkdtemp(root_template);
    assert(root);

    char debug_dir[1024];
    char dos_dir[1024];
    char save_dir[1024];
    char empty_dir[1024];
    char resolved[1024];
    assert(snprintf(debug_dir, sizeof(debug_dir), "%s/captivedebug", root) > 0);
    assert(snprintf(dos_dir, sizeof(dos_dir), "%s/captivedebug/captive", root) > 0);
    assert(snprintf(save_dir, sizeof(save_dir), "%s/captive-save-work", root) > 0);
    assert(snprintf(empty_dir, sizeof(empty_dir), "%s/empty", root) > 0);
    make_directory(debug_dir);
    make_directory(dos_dir);
    make_directory(save_dir);
    make_directory(empty_dir);
    make_batch(dos_dir);
    make_batch(save_dir);

    /* Root lookup chooses only the documented DOS install, not a save copy. */
    assert(captive_data_path_resolve(root, resolved, sizeof(resolved)));
    assert(strcmp(resolved, dos_dir) == 0);

    /* A direct data directory takes precedence over nested candidates. */
    make_batch(root);
    assert(captive_data_path_resolve(root, resolved, sizeof(resolved)));
    assert(strcmp(resolved, root) == 0);

    assert(!captive_data_path_resolve(empty_dir, resolved, sizeof(resolved)));
    assert(!captive_data_path_resolve(root, resolved, 1));
    assert(!captive_data_path_resolve(NULL, resolved, sizeof(resolved)));

    /* Optional local smoke check: pass a user's data root to verify its known
     * layout without reading or copying any game file contents. */
    if (argc > 1) {
        char expected[1024];
        int written = snprintf(expected, sizeof(expected),
                               "%s/captivedebug/captive", argv[1]);
        assert(written > 0 && (size_t)written < sizeof(expected));
        assert(captive_data_path_resolve(argv[1], resolved, sizeof(resolved)));
        assert(strcmp(resolved, expected) == 0);
    }

    remove_batch(root);
    remove_batch(dos_dir);
    remove_batch(save_dir);
    assert(rmdir(empty_dir) == 0);
    assert(rmdir(save_dir) == 0);
    assert(rmdir(dos_dir) == 0);
    assert(rmdir(debug_dir) == 0);
    assert(rmdir(root) == 0);
    return 0;
}
