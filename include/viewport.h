#ifndef VIEWPORT_H
#define VIEWPORT_H

#include "captive_view_window.h"
#include "texture_atlas.h"
#include <stdint.h>
#include <stdbool.h>

/* Render the first-person dungeon viewport into the framebuffer.
 * Uses the 19-cell view window and hash-verified PL5 panel sheets.
 *
 * The viewport area is CAPTIVE_VIEWPORT_WIDTH x CAPTIVE_VIEWPORT_HEIGHT
 * pixels at position (CAPTIVE_VIEWPORT_X, CAPTIVE_VIEWPORT_Y) in the
 * 320x200 framebuffer. */
void viewport_render(const CaptiveViewWindow *window,
                     const TextureAtlas *atlas,
                     uint32_t *framebuffer, int fb_width, int fb_height);

/* Render the recovered CAPPO panel compositor.  This path uses the original
 * descriptor draw list and verified PL5 sheets; it is intentionally separate
 * from viewport_render(), whose compatibility geometry remains covered by
 * the legacy unit fixtures. */
void viewport_render_original_descriptors(const CaptiveViewWindow *window,
                                          const TextureAtlas *atlas,
                                          uint32_t *framebuffer,
                                          int fb_width, int fb_height);

/* Resolve a recovered DOS descriptor source bank to its content-addressed
 * panel sheet. Bank 4 is the ROOFS sheet in CAPPO's descriptor table. */
int viewport_descriptor_source_sheet(const TextureAtlas *atlas,
                                     uint8_t source_bank);

/* Test native iris-button hit regions in the same projection used to render
 * the first-base controls. Coordinates are in the 320x200 game canvas. */
bool viewport_iris_button_at(const GameState *gs, int canvas_x, int canvas_y,
                             int *map_x, int *map_y, unsigned *corner);
/* Hit-test the adjacent door directly ahead in the native viewport. */
bool viewport_front_door_at(const GameState *gs, int canvas_x, int canvas_y);
/* Hit the projected sign of a shop directly ahead. */
bool viewport_front_shop_at(const GameState *gs, int canvas_x, int canvas_y);
/* Hit region of the cell directly ahead, in original canvas coordinates. */
bool viewport_front_cell_at(int canvas_x, int canvas_y);
/* Project a visible dungeon cell into original canvas coordinates. */
bool viewport_cell_feedback_position(const GameState *gs, uint16_t position, int *x, int *y);
/* Hit-test a control on a wall adjacent to the party. The returned cell
 * owns the ornament and face is its absolute map direction. */
bool viewport_wall_control_at(const GameState *gs, int canvas_x, int canvas_y,
                              int *map_x, int *map_y, int *face);

#include "combat.h"

void viewport_render_creatures(const GameState *gs, const CreatureList *cl,
                               const TextureAtlas *atlas,
                               uint32_t *framebuffer, int fb_width, int fb_height);
/* Use the descriptor compositor's actual wall panels for sprite occlusion. */
void viewport_render_creatures_original(const GameState *gs, const CreatureList *cl,
                                        const TextureAtlas *atlas,
                                        uint32_t *framebuffer, int fb_width, int fb_height);
void viewport_render_creatures_at(const GameState *gs, const CreatureList *cl,
    const TextureAtlas *atlas, uint32_t *framebuffer, int fb_width, int fb_height,
    int camera_x, int camera_y, bool original);

#endif
