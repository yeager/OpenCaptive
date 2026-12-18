#include "captive_navigation_grid.h"

static int32_t grid_signed_word(uint16_t word) {
    return word < 0x8000u ? (int32_t)word : (int32_t)word - 0x10000;
}

/* Arithmetic right shift of the signed DOS word. */
static int32_t grid_shift(int32_t value, uint16_t scale) {
    int32_t divisor = (int32_t)1 << scale;
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}

static void grid_line(uint32_t *pixels, size_t stride, int32_t x, int32_t y,
    uint16_t offset_x, uint16_t offset_y, int32_t length, int vertical,
    uint32_t color) {
    uint16_t raw_x = (uint16_t)(x + offset_x);
    uint16_t raw_y = (uint16_t)(y + offset_y);
    /* D0BB's caller branches on ZF from the unsigned bounds checks. */
    if (raw_x == 143u || (raw_x > 143u && raw_y >= 111u)) return;
    x = grid_signed_word(raw_x);
    y = grid_signed_word(raw_y);
    int32_t fixed = vertical ? x : y;
    int32_t start = vertical ? y : x;
    int32_t fixed_limit = vertical ? 144 : 112;
    int32_t limit = vertical ? 112 : 144;
    if (fixed < 0 || fixed >= fixed_limit) return;
    int32_t end = start + length;
    if (start < 0) start = 0;
    if (end >= limit) end = limit - 1;
    for (int32_t i = start; i <= end; ++i) {
        size_t row = (size_t)(vertical ? i : fixed);
        size_t col = (size_t)(vertical ? fixed : i);
        pixels[row * stride + col] = color;
    }
}

void captive_navigation_grid_draw(uint32_t *pixels, size_t stride,
    uint16_t scale, uint16_t offset_x, uint16_t offset_y, uint32_t color) {
    if (!pixels || stride < CAPTIVE_NAVIGATION_GRID_WIDTH || scale > 8u) return;
    /* D036 draws the four edges, followed by seven lines in each direction.
     * D0D0 and D13E include the final pixel of each clipped segment. */
    int32_t length = grid_shift(0x5000, scale);
    int32_t edge = grid_shift(-0x2800, scale);
    grid_line(pixels, stride, edge, edge, offset_x, offset_y, length, 1, color);
    grid_line(pixels, stride, -edge, edge, offset_x, offset_y, length, 1, color);
    grid_line(pixels, stride, edge, edge, offset_x, offset_y, length, 0, color);
    grid_line(pixels, stride, edge, -edge, offset_x, offset_y, length, 0, color);
    for (int32_t i = 0; i < 7; ++i) {
        int32_t coordinate = grid_shift(-0x1e00 + i * 0x0a00, scale);
        grid_line(pixels, stride, coordinate, edge, offset_x, offset_y, length, 1, color);
        grid_line(pixels, stride, edge, coordinate, offset_x, offset_y, length, 0, color);
    }
}
