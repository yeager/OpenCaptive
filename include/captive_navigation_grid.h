#ifndef CAPTIVE_NAVIGATION_GRID_H
#define CAPTIVE_NAVIGATION_GRID_H

#include <stdint.h>
#include <stddef.h>

#define CAPTIVE_NAVIGATION_FRAME_LEFT 32
#define CAPTIVE_NAVIGATION_FRAME_TOP 55
#define CAPTIVE_NAVIGATION_GRID_WIDTH 144u
#define CAPTIVE_NAVIGATION_GRID_HEIGHT 112u

/* Draw CAPPO's navigation grid into a caller-owned visible work window.
 * The stride is measured in pixels. Existing pixels outside the lines remain
 * unchanged. The caller supplies the palette color and clears the window. */
void captive_navigation_grid_draw(uint32_t *pixels, size_t stride,
    uint16_t scale, uint16_t offset_x, uint16_t offset_y, uint32_t color);

#endif
