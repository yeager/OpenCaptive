#include "captive_compositor.h"
#include "pl5_decoder.h"
#include "opencaptive.h"

#include <assert.h>
#include <limits.h>
#include <string.h>

int main(void) {
    uint32_t view[CAPTIVE_DOS_VIEW_STRIDE * CAPTIVE_DOS_VIEW_HEIGHT];
    uint32_t first_pixels[] = { 0xFF112233, 0xFF445566, 0xFF778899, 0xFFAABBCC };
    uint32_t second_pixels[] = { 0xFF000000, 0xFFDEADBE, 0xFF000000, 0xFF000000 };
    uint8_t first_mask[] = { 1, 1, 1, 1 };
    uint8_t second_mask[] = { 0, 1, 0, 0 };
    CaptivePanelBlit panels[] = {
        { first_pixels, first_mask, 2, 2, 0, 0, 2, 2, 1, 1 },
        { second_pixels, second_mask, 2, 2, 0, 0, 2, 2, 1, 1 },
    };

    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit_all(view, CAPTIVE_VIEWPORT_WIDTH, panels, 2));
    assert(view[1 * CAPTIVE_VIEWPORT_WIDTH + 1] == 0xFF112233);
    assert(view[1 * CAPTIVE_VIEWPORT_WIDTH + 2] == 0xFFDEADBE);
    assert(view[2 * CAPTIVE_VIEWPORT_WIDTH + 1] == 0xFF778899);
    assert(view[2 * CAPTIVE_VIEWPORT_WIDTH + 2] == 0xFFAABBCC);

    panels[0].destination_x = -1;
    panels[0].destination_y = -1;
    assert(captive_compositor_blit(view, CAPTIVE_VIEWPORT_WIDTH, &panels[0]));
    assert(view[0] == 0xFFAABBCC);
    assert(!captive_compositor_blit(NULL, CAPTIVE_VIEWPORT_WIDTH, &panels[0]));
    assert(!captive_compositor_blit(view, CAPTIVE_VIEWPORT_WIDTH - 1, &panels[0]));

    /* Clip before iterating even when the requested rectangle is enormous. */
    CaptivePanelBlit clipped = {first_pixels, first_mask, 2, 2,
                                -1, -1, INT_MAX, INT_MAX, -1, -1};
    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit(view, CAPTIVE_VIEWPORT_WIDTH, &clipped));
    assert(view[0] == first_pixels[0] && view[CAPTIVE_VIEWPORT_WIDTH + 1] == first_pixels[3]);
    clipped.source_x = INT_MIN;
    clipped.destination_x = INT_MAX;
    assert(captive_compositor_blit(view, CAPTIVE_VIEWPORT_WIDTH, &clipped));
    assert(view[0] == first_pixels[0]);

    uint8_t indices[] = {0, 16, 18, 3};
    uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE] = {0};
    palette[3] = 0xFF123456;
    palette[16] = 0xFF000000;
    palette[18] = 0xFF000000;
    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit_indices(view, CAPTIVE_DOS_VIEW_STRIDE,
                                           indices, 4, 1, palette,
                                           2 * CAPTIVE_DOS_VIEW_STRIDE,
                                           CAPTIVE_DESC_FLAG_MIRROR_H));
    assert(view[2 * CAPTIVE_DOS_VIEW_STRIDE + 0] == palette[3]);
    assert(view[2 * CAPTIVE_DOS_VIEW_STRIDE + 1] == palette[18]);
    assert(view[2 * CAPTIVE_DOS_VIEW_STRIDE + 2] == palette[16]);
    assert(view[2 * CAPTIVE_DOS_VIEW_STRIDE + 3] == 0);
    assert(!captive_compositor_blit_indices(view, CAPTIVE_VIEWPORT_WIDTH,
                                            indices, 4, 1, palette, 0, 0));
    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit_indices(view, CAPTIVE_DOS_VIEW_STRIDE,
        indices, 4, 1, palette, CAPTIVE_VIEWPORT_WIDTH - 2, CAPTIVE_DESC_FLAG_MIRROR_H));
    assert(view[CAPTIVE_VIEWPORT_WIDTH - 2] == palette[3] &&
           view[CAPTIVE_VIEWPORT_WIDTH - 1] == palette[18]);
    /* A byte-addressed panel can be unaligned and clipped at the right edge.
     * Mirroring happens before clipping, and transparent pixels preserve the view. */
    const uint8_t packed[] = {0, 0x21, 0x42, 0x63, 0x84, 0xa5};
    CaptiveDosDescriptor descriptor = {
        .source_offset = 1, .destination_offset = CAPTIVE_VIEWPORT_WIDTH - 2,
        .width_bytes = 1, .height = 1, .flags = CAPTIVE_DESC_FLAG_MIRROR_H
    };
    palette[22] = 22;
    palette[5] = 5;
    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit_packed(view, CAPTIVE_DOS_VIEW_STRIDE,
        packed, sizeof(packed), &descriptor, palette));
    assert(view[CAPTIVE_VIEWPORT_WIDTH - 2] == palette[22]);
    assert(view[CAPTIVE_VIEWPORT_WIDTH - 1] == palette[5]);
    assert(!captive_compositor_blit_packed(view, CAPTIVE_VIEWPORT_WIDTH,
        packed, sizeof(packed), &descriptor, palette));
    descriptor.source_offset = 5;
    memset(view, 0, sizeof(view));
    assert(captive_compositor_blit_packed(view, CAPTIVE_DOS_VIEW_STRIDE,
        packed, sizeof(packed), &descriptor, palette));
    assert(view[CAPTIVE_VIEWPORT_WIDTH - 2] == 0);

    /* CAPPO 2DDD: exercise all ordinary copy flag combinations. The high
     * bits alone do not mirror the source. Zero is opaque unless bit 2 is set. */
    uint8_t rows[205] = {0};
    const uint8_t top[5] = {1, 0, 0x63, 4, 5};
    const uint8_t bottom[5] = {6, 7, 0x82, 9, 10};
    memcpy(rows, top, 5);
    memcpy(rows + 200, bottom, 5);
    uint8_t decoded[2][8];
    pl5_decode_group(top, decoded[0]);
    pl5_decode_group(bottom, decoded[1]);
    for (unsigned flags = 0; flags < 16; ++flags) {
        descriptor = (CaptiveDosDescriptor){
            .width_bytes = 1, .height = 2, .flags = (uint8_t)flags
        };
        memset(view, 0x55, sizeof(view));
        assert(captive_compositor_blit_packed(view, CAPTIVE_DOS_VIEW_STRIDE,
                                               rows, sizeof(rows), &descriptor, palette));
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 8; ++x) {
                uint8_t index = decoded[(flags & 8) ? 1 - y : y]
                                       [(flags & 1) ? 7 - x : x];
                uint32_t expected = ((flags & 4) && index == 0)
                    ? 0x55555555u : palette[index];
                assert(view[y * CAPTIVE_DOS_VIEW_STRIDE + x] == expected);
            }
    }
    return 0;
}
