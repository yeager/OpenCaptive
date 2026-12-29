/* Binary stdin/stdout adapter for the local original panel-copy comparison. */
#include "captive_compositor.h"
#include "pl5_decoder.h"
#include "opencaptive.h"

#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void) {
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
    unsigned char header[3], packed[200 * 32], indices[64 * 32];
    uint32_t view[CAPTIVE_DOS_VIEW_STRIDE * CAPTIVE_DOS_VIEW_HEIGHT];
    uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE];
    if (fread(header, 1, sizeof(header), stdin) != sizeof(header)) return 1;
    unsigned groups = header[0], height = header[1];
    if (!groups || groups > 8 || !height || height > 32 ||
        fread(packed, 200, height, stdin) != height) return 1;
    for (unsigned y = 0; y < height; ++y)
        for (unsigned group = 0; group < groups; ++group)
            pl5_decode_group(packed + y * 200 + group * 5,
                             indices + y * groups * 8 + group * 8);
    for (unsigned i = 0; i < CAPTIVE_COMPOSITOR_PALETTE_SIZE; ++i) palette[i] = i;
    for (size_t i = 0; i < sizeof(view) / sizeof(view[0]); ++i) view[i] = 127;
    if (!captive_compositor_blit_indices(view, CAPTIVE_DOS_VIEW_STRIDE, indices,
        (int)groups * 8, (int)height, palette, 0, header[2])) return 1;
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < groups * 8; ++x)
            if (putchar((int)view[y * CAPTIVE_DOS_VIEW_STRIDE + x]) == EOF) return 1;
    return 0;
}
