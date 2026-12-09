#include "captive_cappo_navigation_data.h"

#include <stdio.h>
#include <stdlib.h>

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return NULL; }
    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    uint8_t *data = malloc((size_t)length ? (size_t)length : 1u);
    if (!data || fread(data, 1u, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s LOCAL_CAPPO.EXE OUTPUT_MODULE\n", argv[0]);
        return 2;
    }
    size_t packed_size = 0u, module_size = 0u;
    uint8_t *packed = read_file(argv[1], &packed_size);
    uint8_t *module = NULL;
    if (!packed || !captive_cappo_load_module_from_exe(
                       packed, packed_size, &module, &module_size)) {
        fprintf(stderr, "could not authenticate and unpack local CAPPO.EXE\n");
        free(packed);
        return 1;
    }
    FILE *output = fopen(argv[2], "wb");
    bool ok = output && fwrite(module, 1u, module_size, output) == module_size;
    if (output && fclose(output) != 0) ok = false;
    if (!ok) {
        fprintf(stderr, "could not write unpacked analysis image\n");
        remove(argv[2]);
        free(module);
        free(packed);
        return 1;
    }
    fprintf(stderr, "wrote authenticated unpacked analysis image (%zu bytes)\n",
            module_size);
    free(module);
    free(packed);
    return 0;
}
