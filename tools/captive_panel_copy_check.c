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
    /* A split can advance beyond the supplied rows. The synthetic source
     * segment is zero-filled, as in the emulator fixture. */
    unsigned char header[3], packed[65536] = {0};
    uint32_t view[CAPTIVE_DOS_VIEW_STRIDE * CAPTIVE_DOS_VIEW_HEIGHT];
    uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE];
    if (fread(header, 1, sizeof(header), stdin) != sizeof(header)) return 1;
    unsigned groups = header[0], height = header[1];
    if (!groups || groups > 8 || !height || height > 32 ||
        fread(packed + 1, 200, height, stdin) != height) return 1;
    for (unsigned i = 0; i < CAPTIVE_COMPOSITOR_PALETTE_SIZE; ++i) palette[i] = i;
    for (size_t i = 0; i < sizeof(view) / sizeof(view[0]); ++i) view[i] = 127;
    CaptiveDosDescriptor descriptor = {
        .source_offset = 1, .width_bytes = (uint8_t)groups,
        .height = (uint8_t)height, .flags = header[2]
    };
    if (!captive_compositor_blit_packed(view, CAPTIVE_DOS_VIEW_STRIDE, packed,
        sizeof(packed), &descriptor, palette)) return 1;
    unsigned rows = height;
    if (height == 1u && (header[2] & 0x18u) == 0x18u &&
        (header[2] & 0xe0u) == 0x80u)
        rows = CAPTIVE_DOS_VIEW_HEIGHT;
    for (unsigned y = 0; y < rows; ++y)
        for (unsigned x = 0; x < groups * 8; ++x)
            if (putchar((int)view[y * CAPTIVE_DOS_VIEW_STRIDE + x]) == EOF) return 1;
    return 0;
}
