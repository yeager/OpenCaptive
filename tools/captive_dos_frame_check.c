#include "dos_vga_reference.h"
#include "png_loader.h"
#include "stb_image.h"

#include <stdio.h>
#include <stdlib.h>

static bool read_dump(const char *path, uint8_t *memory) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = fread(memory, 1, DOS_VGA_MEMORY_SIZE, file) ==
              DOS_VGA_MEMORY_SIZE;
    int extra = fgetc(file);
    fclose(file);
    return ok && extra == EOF;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s MEMDUMP.BIN reference.png\n", argv[0]);
        return 2;
    }
    uint8_t *memory = malloc(DOS_VGA_MEMORY_SIZE);
    uint32_t *frame = malloc(DOS_VGA_FRAME_SIZE * sizeof(*frame));
    if (!memory || !frame || !read_dump(argv[1], memory)) {
        fprintf(stderr, "could not read complete 1 MiB DOSBox-X dump\n");
        free(memory);
        free(frame);
        return 1;
    }
    int width = 0, height = 0;
    unsigned char *reference = load_png_file(argv[2], &width, &height);
    if (!reference || width != DOS_VGA_FRAME_WIDTH ||
        height != DOS_VGA_FRAME_HEIGHT ||
        !dos_vga_reference_decode(memory, DOS_VGA_MEMORY_SIZE, frame,
                                  DOS_VGA_FRAME_SIZE)) {
        fprintf(stderr, "could not decode VGA frame or 320x200 PNG reference\n");
        stbi_image_free(reference);
        free(memory);
        free(frame);
        return 2;
    }
    bool matches = true;
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        const unsigned char *p = reference + i * 4U;
        uint32_t expected = ((uint32_t)p[3] << 24) |
                            ((uint32_t)p[0] << 16) |
                            ((uint32_t)p[1] << 8) | p[2];
        if (frame[i] != expected) {
            matches = false;
            break;
        }
    }
    if (matches) printf("CAPPO VGA frame matches %s\n", argv[2]);
    stbi_image_free(reference);
    free(memory);
    free(frame);
    return matches ? 0 : 1;
}
