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
    /* 2E50 splits a copy and carries the XOR and row count to the next
     * descriptor. Exercise all branches with an eight-row source. */
    static const struct {
        uint8_t flags, height;
        uint16_t source, destination, split;
        uint8_t next_xor;
    } cases[] = {
        {0x18, 6, 400, 0x800, 2, 0x78},
        {0x38, 4, 800, 0x800, 0, 0},
        {0x58, 2, 1200, 0x800, 0, 0},
        {0x78, 8, 0, 0x800, 0, 0},
        {0x98, 7, 200, 0x800, 0, 0},
        {0xb8, 8, 0, 0x800, 0, 0}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CaptiveDosCopyState state = {0};
        CaptiveDosCopyPlan plan;
        descriptor = (CaptiveDosDescriptor){
            .destination_offset = 0x800, .width_bytes = 1, .height = 8,
            .flags = cases[i].flags
        };
        assert(captive_dos_copy_plan(&descriptor, &state, &plan));
        assert(plan.height == cases[i].height && plan.source_offset == cases[i].source);
        assert(plan.destination_offset == cases[i].destination && plan.source_stride == 200);
        assert(state.split_rows == cases[i].split && state.flag_xor == cases[i].next_xor);
        if (cases[i].flags == 0x18) {
            descriptor.flags = 0;
            assert(captive_dos_copy_plan(&descriptor, &state, &plan));
            assert(plan.flags == 0x78 && plan.destination_offset == 0x6c0);
            assert(state.split_rows == 0);
        }
    }
    CaptiveDosCopyState state = {0};
    CaptiveDosCopyPlan plan;
    descriptor = (CaptiveDosDescriptor){.width_bytes = 1, .height = 8, .flags = 8};
    assert(captive_dos_copy_plan(&descriptor, &state, &plan));
    assert(plan.source_offset == 1400 && plan.source_stride == -200 && plan.height == 8);
    uint8_t split_source[1405] = {0};
    for (unsigned y = 0; y < 8; ++y) {
        split_source[y * 200] = (uint8_t)(y + 1);
        palette[y + 1] = y + 100;
    }
    descriptor = (CaptiveDosDescriptor){
        .destination_offset = 0x800, .width_bytes = 1, .height = 8, .flags = 0x18
    };
    memset(view, 0x55, sizeof(view));
    state = (CaptiveDosCopyState){0};
    assert(captive_compositor_blit_packed_with_state(view, CAPTIVE_DOS_VIEW_STRIDE,
        split_source, sizeof(split_source), &descriptor, palette, &state));
    assert(view[0x800] == palette[3] && view[0x800 + 5 * 160] == palette[8]);
    descriptor.flags = 0;
    assert(captive_compositor_blit_packed_with_state(view, CAPTIVE_DOS_VIEW_STRIDE,
        split_source, sizeof(split_source), &descriptor, palette, &state));
    assert(view[0x6c0] == palette[1] && view[0x6c0 + 7 * 160] == palette[8]);
    assert(state.split_rows == 0);
    /* A split that consumes its only row leaves CH=0. CAPPO's byte
     * countdown then performs 256 iterations, clipped to the viewport. */
    descriptor = (CaptiveDosDescriptor){.width_bytes = 1, .height = 1, .flags = 0x98};
    state = (CaptiveDosCopyState){0};
    assert(captive_dos_copy_plan(&descriptor, &state, &plan));
    assert(plan.height == 256 && plan.source_offset == 200);
    return 0;
}
