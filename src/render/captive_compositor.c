#include "captive_compositor.h"
#include "captive_dos_descriptor.h"
#include "opencaptive.h"
#include "pl5_decoder.h"

/* Intersect the requested interval with both source and destination bounds.
 * Widen coordinates before subtracting so off-screen descriptors cannot
 * overflow or cause work proportional to their unclipped extent. */
static void clip_axis(int source, int destination, int length, int source_limit,
                      int destination_limit, int64_t *first, int64_t *last) {
    int64_t lo = 0, hi = length;
    if (-(int64_t)source > lo) lo = -(int64_t)source;
    if (-(int64_t)destination > lo) lo = -(int64_t)destination;
    if ((int64_t)source_limit - source < hi) hi = (int64_t)source_limit - source;
    if ((int64_t)destination_limit - destination < hi)
        hi = (int64_t)destination_limit - destination;
    *first = lo;
    *last = hi;
}

static bool view_stride_valid(int stride, unsigned minimum) {
    return stride >= 0 && (unsigned)stride >= minimum &&
           (size_t)stride <= SIZE_MAX / sizeof(uint32_t) / CAPTIVE_VIEWPORT_HEIGHT;
}

bool captive_compositor_blit(uint32_t *view, int stride,
                             const CaptivePanelBlit *panel) {
    if (!view || !panel || !panel->pixels || !panel->mask ||
        !view_stride_valid(stride, CAPTIVE_VIEWPORT_WIDTH) ||
        panel->source_width <= 0 || panel->source_height <= 0 ||
        (size_t)panel->source_width > SIZE_MAX / sizeof(uint32_t) /
                                        (size_t)panel->source_height ||
        panel->width < 0 || panel->height < 0) {
        return false;
    }

    int64_t x0, x1, y0, y1;
    clip_axis(panel->source_x, panel->destination_x, panel->width,
              panel->source_width, CAPTIVE_VIEWPORT_WIDTH, &x0, &x1);
    clip_axis(panel->source_y, panel->destination_y, panel->height,
              panel->source_height, CAPTIVE_VIEWPORT_HEIGHT, &y0, &y1);
    for (int64_t y = y0; y < y1; ++y) {
        size_t sy = (size_t)((int64_t)panel->source_y + y);
        size_t dy = (size_t)((int64_t)panel->destination_y + y);
        for (int64_t x = x0; x < x1; ++x) {
            size_t sx = (size_t)((int64_t)panel->source_x + x);
            size_t dx = (size_t)((int64_t)panel->destination_x + x);
            size_t source = sy * (size_t)panel->source_width + sx;
            if (panel->mask[source])
                view[dy * (size_t)stride + dx] = panel->pixels[source];
        }
    }
    return true;
}

bool captive_compositor_blit_all(uint32_t *view, int stride,
                                 const CaptivePanelBlit *panels,
                                 int panel_count) {
    if (!view || !view_stride_valid(stride, CAPTIVE_VIEWPORT_WIDTH) || panel_count < 0 ||
        (panel_count > 0 && !panels)) {
        return false;
    }
    for (int i = 0; i < panel_count; ++i) {
        if (!captive_compositor_blit(view, stride, &panels[i]))
            return false;
    }
    return true;
}

bool captive_compositor_blit_packed(uint32_t *view, int stride,
    const uint8_t *packed, size_t packed_size, const CaptiveDosDescriptor *d,
    const uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE]) {
    CaptiveDosCopyState state = {0};
    return captive_compositor_blit_packed_with_state(view, stride, packed,
                                                     packed_size, d, palette, &state);
}

bool captive_compositor_blit_packed_with_state(uint32_t *view, int stride,
    const uint8_t *packed, size_t packed_size, const CaptiveDosDescriptor *d,
    const uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE], CaptiveDosCopyState *state) {
    int dst_x, dst_y;
    if (!view || !packed || !d || !palette || !d->width_bytes || !d->height ||
        !state || !view_stride_valid(stride, CAPTIVE_DOS_VIEW_STRIDE))
        return false;
    CaptiveDosCopyPlan plan;
    if (!captive_dos_copy_plan(d, state, &plan) ||
        !captive_dos_descriptor_destination_xy(plan.destination_offset, &dst_x, &dst_y))
        return false;
    int width = (int)d->width_bytes * 8;
    for (int y = 0; y < plan.height && dst_y + y < (int)CAPTIVE_DOS_VIEW_HEIGHT; ++y) {
        /* 2DE5 tests the descriptor byte directly. The copy-plan XOR
         * controls split geometry and must not invert this test. */
        int source_y = (d->flags & CAPTIVE_DESC_FLAG_MIRROR_V)
            ? plan.height - 1 - y : y;
        uint16_t source_row = (uint16_t)(plan.source_offset + source_y * plan.source_stride);
        for (int group = 0; group < d->width_bytes; ++group) {
            size_t at = (uint16_t)(source_row + group * 5u);
            if (at > packed_size || packed_size - at < 5u) continue;
            uint8_t indices[8];
            pl5_decode_group(packed + at, indices);
            for (int pixel = 0; pixel < 8; ++pixel) {
                int x = group * 8 + pixel;
                int dx = dst_x + ((plan.flags & CAPTIVE_DESC_FLAG_MIRROR_H) ? width - 1 - x : x);
                if (dx >= CAPTIVE_VIEWPORT_WIDTH || indices[pixel] == 0)
                    continue;
                view[(size_t)(dst_y + y) * (size_t)stride + (size_t)dx] = palette[indices[pixel]];
            }
        }
    }
    return true;
}

bool captive_compositor_blit_indices(
    uint32_t *view, int stride, const uint8_t *indices,
    int source_width, int source_height,
    const uint32_t palette[CAPTIVE_COMPOSITOR_PALETTE_SIZE],
    uint16_t destination_offset, uint8_t flags) {
    int destination_x = 0;
    int destination_y = 0;
    if (!view || !indices || !palette ||
        !view_stride_valid(stride, CAPTIVE_DOS_VIEW_STRIDE) ||
        source_width <= 0 || source_height <= 0 ||
        (size_t)source_width > SIZE_MAX / (size_t)source_height ||
        !captive_dos_descriptor_destination_xy(destination_offset,
                                                &destination_x,
                                                &destination_y))
        return false;

    int rows = source_height;
    int columns = source_width;
    if (rows > (int)CAPTIVE_DOS_VIEW_HEIGHT - destination_y)
        rows = (int)CAPTIVE_DOS_VIEW_HEIGHT - destination_y;
    if (columns > CAPTIVE_VIEWPORT_WIDTH - destination_x)
        columns = CAPTIVE_VIEWPORT_WIDTH - destination_x;
    for (int y = 0; y < rows; ++y) {
        size_t dy = (size_t)(destination_y + y);
        for (int x = 0; x < columns; ++x) {
            int source_x = (flags & CAPTIVE_DESC_FLAG_MIRROR_H) ? source_width - 1 - x : x;
            int source_y = (flags & CAPTIVE_DESC_FLAG_MIRROR_V) ? source_height - 1 - y : y;
            size_t source = (size_t)source_y * (size_t)source_width + (size_t)source_x;
            uint8_t index = indices[source];
            if (index == 0) continue;
            size_t dx = (size_t)(destination_x + x);
            view[dy * (size_t)stride + dx] = palette[index &
                                              (CAPTIVE_COMPOSITOR_PALETTE_SIZE - 1)];
        }
    }
    return true;
}
