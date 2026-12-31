#include "viewport.h"
#include "opencaptive.h"
#include "gfx_loader.h"
#include "pl5_decoder.h"
#include "captive_compositor.h"
#include "object_sprite.h"
#include "creature_stats.h"
#include "creature_sprite.h"
#include "captive_cappo_descriptors.h"
#include "captive_iris.h"
#include <stddef.h>
#include <string.h>

/* Captive's original viewport is a panel-based compositor: pre-projected
 * wall/floor/ceiling fragments are copied from PL5 source sheets at specific
 * rectangles determined by a descriptor table in the DOS executable.
 *
 * This renderer uses the hash-verified PL5 panel sheets as source textures.
 * Each cell in the 19-cell trapezoid is drawn as a perspective-correct wall
 * segment sampled from the real source data.  The projection geometry follows
 * the documented view window: 5 rows deep, narrowing from 5 columns at
 * range 4 to 3 columns at range 0.
 *
 * The wall and floor textures come from the first 5 PL5 sheets (banks 0-4)
 * which are the verified interior panel sources. */

static void put_pixel_vp(uint32_t *fb, int fb_w, int fb_h,
                          int x, int y, uint32_t color) {
    if (x >= 0 && x < fb_w && y >= 0 && y < fb_h)
        fb[y * fb_w + x] = color;
}

/* Object sprite frame indices in OBJECTS.PL5 (20-column, 16x16 grid).
 * Mapped from the original sprite sheet layout. */
#define OBJ_STAIRS_UP    0
#define OBJ_STAIRS_DOWN  1
#define OBJ_TELEPORTER   2
#define OBJ_GENERATOR    3
#define OBJ_SHOP_SIGN    4
#define OBJ_TERMINAL     5
#define OBJ_PIT          6
#define OBJ_PRESSURE     7
#define OBJ_FLOOR_ITEM   8

static void blit_object_scaled(const TextureAtlas *atlas, int frame_idx,
                               uint32_t *fb, int fb_w, int fb_h,
                               int dst_x, int dst_y, int dst_w, int dst_h) {
    if (!atlas || !fb || fb_w <= 0 || fb_h <= 0 ||
        dst_w <= 0 || dst_h <= 0 || frame_idx < 0 ||
        atlas->object_sheet < 0) return;
    const Texture *tex = gfx_get(&atlas->gfx, atlas->object_sheet);
    if (!tex || !tex->indices || !tex->pixels) return;
    int col = frame_idx % OBJECT_COLS;
    int row = frame_idx / OBJECT_COLS;
    int src_x0 = col * OBJECT_FRAME_W;
    int src_y0 = row * OBJECT_FRAME_H;
    for (int dy = 0; dy < dst_h; dy++) {
        int sy = src_y0 + dy * OBJECT_FRAME_H / dst_h;
        if (sy >= tex->height) continue;
        int py = dst_y + dy;
        if (py < 0 || py >= fb_h) continue;
        for (int dx = 0; dx < dst_w; dx++) {
            int sx = src_x0 + dx * OBJECT_FRAME_W / dst_w;
            if (sx >= tex->width) continue;
            int px = dst_x + dx;
            if (px < 0 || px >= fb_w) continue;
            if (tex->indices[sy * tex->width + sx] == 0) continue;
            uint32_t c = tex->pixels[sy * tex->width + sx];
            fb[py * fb_w + px] = c;
        }
    }
}

/* Sample a pixel from a PL5 sheet at a given position.  Returns the raw
 * decoded ARGB pixel from the hash-verified source data. */
static uint32_t sample_sheet(const TextureAtlas *atlas, int sheet,
                              int sx, int sy) {
    const Texture *tex = gfx_get(&atlas->gfx, sheet);
    if (!tex || !tex->pixels || sx < 0 || sx >= tex->width || sy < 0 || sy >= tex->height)
        return 0xFF000000;
    return tex->pixels[sy * tex->width + sx];
}

/* PL5 transparency is an index property, not an RGB property. Indices 16
 * and 18 are both opaque black in the Captive palette. */
static uint8_t sample_sheet_index(const TextureAtlas *atlas, int sheet,
                                  int sx, int sy) {
    const Texture *tex = atlas ? gfx_get(&atlas->gfx, sheet) : NULL;
    if (!tex || !tex->indices || !tex->pixels ||
        sx < 0 || sx >= tex->width || sy < 0 || sy >= tex->height)
        return 0;
    return tex->indices[sy * tex->width + sx];
}

/* Map a local floor/ceiling coordinate to a source position in the PL5
 * sheet.  The texture index selects a 80x50 tile within the 320x200 sheet
 * (4 columns x 4 rows). */
static void panel_tile_position(uint8_t texture, int local_x, int local_y,
                                int *sx, int *sy) {
    if (!sx || !sy) return;
    *sx = ((int)(texture % 4) * 80) + (local_x % 80);
    *sy = ((int)(texture / 4) * 50) + (local_y % 50);
}

/* Per-range perspective parameters for the 19-cell trapezoid.
 * These define how large each cell appears and where its walls are drawn. */
typedef struct {
    int left_x;
    int right_x;
    int top_y;
    int bottom_y;
    int wall_width;
    int wall_height;
} RangeParams;

/* Viewport is CAPTIVE_VIEWPORT_WIDTH x CAPTIVE_VIEWPORT_HEIGHT (144x112).
 * The vertical bands below are the recovered CAPPO panel coordinates, not
 * estimates: descriptor records 17-22, 11-16, 5-10 and 43-52 place the
 * active wall bands at y=9/25/37/45 with heights 98/70/49/35. */
static const RangeParams range_params[] = {
    /* Range 0: fills most of the viewport */
    { .left_x = 0, .right_x = 143, .top_y = 0, .bottom_y = 111,
      .wall_width = 48, .wall_height = 112 },
    /* Range 1: medium-large */
    { .left_x = 18, .right_x = 125, .top_y = 9, .bottom_y = 105,
      .wall_width = 36, .wall_height = 98 },
    /* Range 2: medium */
    { .left_x = 32, .right_x = 111, .top_y = 25, .bottom_y = 93,
      .wall_width = 27, .wall_height = 70 },
    /* Range 3: small */
    { .left_x = 40, .right_x = 103, .top_y = 37, .bottom_y = 84,
      .wall_width = 12, .wall_height = 49 },
    /* Range 4: distant */
    { .left_x = 47, .right_x = 96, .top_y = 45, .bottom_y = 79,
      .wall_width = 10, .wall_height = 35 },
};

static bool projected_cell_bounds(int range, int lateral,
                                  int *left, int *top,
                                  int *width, int *height) {
    if (range < 1 || range > 4 || lateral < -2 || lateral > 2 ||
        !left || !top || !width || !height) return false;
    const RangeParams *rp = &range_params[range];
    int total_w = rp->right_x - rp->left_x + 1;
    int cells_at_range = range >= 3 ? 5 : 3;
    int cell_w = total_w / cells_at_range;
    int cell_left = rp->left_x + (lateral + cells_at_range / 2) * cell_w;
    int door_w = cell_w * 2 / 3;
    int door_h = rp->wall_height * 3 / 4;
    *left = cell_left + (cell_w - door_w) / 2;
    *top = rp->top_y + rp->wall_height - door_h;
    *width = door_w;
    *height = door_h;
    return door_w > 0 && door_h > 0;
}

/* The front iris uses a square 64-pixel panel. Center it between the
 * recovered corner hit regions in the 144-by-112 viewport. More distant
 * panels retain the existing perspective projection. */
static bool projected_iris_bounds(int range, int lateral,
                                   int *left, int *top, int *width, int *height) {
    if (!left || !top || !width || !height) return false;
    if (range == 1 && lateral == 0) {
        *left = 40;
        *top = 26;
        *width = *height = 64;
        return true;
    }
    return projected_cell_bounds(range, lateral, left, top, width, height);
}

static bool iris_corner_marked(int x, int y, unsigned pressed) {
    if (x < 0 || x >= 64 || y < 0 || y >= 64 ||
        (x >= 6 && x < 58) || (y >= 6 && y < 58)) return false;
    unsigned corner = (x >= 58 ? 1u : 0u) | (y >= 58 ? 2u : 0u);
    return (pressed & (1u << corner)) != 0u;
}

static void draw_iris_sprite(const TextureAtlas *atlas, uint32_t *framebuffer,
                             int fb_width, int fb_height,
                             int origin_x, int origin_y,
                             int x, int y, int width, int height,
                             bool open, unsigned pressed) {
    if (!atlas || !framebuffer || atlas->door_sheet < 0 ||
        width <= 0 || height <= 0) return;
    const Texture *tex = gfx_get(&atlas->gfx, atlas->door_sheet);
    if (!tex || !tex->indices || !tex->pixels || tex->width < 320 || tex->height < 64) return;

    /* DOORS1.PL5 contains the green iris states in its top row. Use its
     * closed and open artwork directly; the alternate middle frame is kept
     * for the original animation system, which is not yet ported. */
    int source_x = open ? 256 : 128;
    for (int dy = 0; dy < height; ++dy) {
        int sy = dy * 64 / height;
        int local_y = y + dy;
        int py = origin_y + local_y;
        if (local_y < 0 || local_y >= CAPTIVE_VIEWPORT_HEIGHT ||
            py < 0 || py >= fb_height) continue;
        for (int dx = 0; dx < width; ++dx) {
            int sx = source_x + dx * 64 / width;
            int local_x = x + dx;
            int px = origin_x + local_x;
            if (local_x < 0 || local_x >= CAPTIVE_VIEWPORT_WIDTH ||
                px < 0 || px >= fb_width) continue;
            size_t source = (size_t)sy * (size_t)tex->width + (size_t)sx;
            /* The corner controls extend into transparent sprite pixels. */
            bool marked = !open && iris_corner_marked(sx - source_x, sy, pressed);
            if (!marked && tex->indices[source] == 0) continue;
            uint32_t color = marked ? 0xff55ff88u : tex->pixels[source];
            framebuffer[(size_t)py * (size_t)fb_width + (size_t)px] = color;
        }
    }
}

static void render_iris_cell(const CaptiveViewWindow *window, int i,
                             const TextureAtlas *atlas, uint32_t *framebuffer,
                             int fb_width, int fb_height, int origin_x, int origin_y) {
    const MapCell *cell = &window->visible[i];
    if (!captive_iris_is_locked(cell->type) && !captive_iris_is_open(cell->type))
        return;
    int x, y, w, h;
    if (!projected_iris_bounds(captive_visible_cell_positions[i].forward,
                               captive_visible_cell_positions[i].lateral,
                               &x, &y, &w, &h)) return;
    draw_iris_sprite(atlas, framebuffer, fb_width, fb_height, origin_x, origin_y,
                     x, y, w, h, captive_iris_is_open(cell->type),
                     captive_iris_pressed_mask(cell));
}

/* Draw a floor/ceiling strip for a cell at a given range.
 * Samples from the PL5 panel sheet to get authentic textures. */
static void draw_floor_ceiling(uint32_t *fb, int fb_w, int fb_h,
                                const TextureAtlas *atlas,
                                int range, int lateral,
                                int cell_left, int cell_right,
                                uint8_t floor_tex, uint8_t ceil_tex,
                                int vp_x, int vp_y) {
    (void)lateral;
    const RangeParams *rp = &range_params[range];
    /* CAPPO descriptor records route floor and ceiling strips through source
     * bank 4, which resolves to ROOFS.PL5.  Range selects the descriptor
     * geometry, not the source sheet. */
    int sheet = atlas->roof_sheet;
    if (sheet < 0) return;

    int floor_y = rp->bottom_y;
    int ceil_y = rp->top_y;
    int strip_h = 4 + range;

    for (int y = 0; y < strip_h; y++) {
        for (int x = cell_left; x <= cell_right; x++) {
            /* Project each cell from its own local origin.  Using the
             * viewport-relative x coordinate here shifted the PL5 sample
             * phase for lateral cells and produced visible floor/ceiling
             * seams when otherwise identical cells were adjacent. */
            int local_x = (x - cell_left) * 64 /
                          (cell_right - cell_left + 1);
            int sy_floor = 160 + y + range * 8;
            int sy_ceil = 40 - y - range * 8;
            if (sy_floor >= 0 && sy_floor < 200) {
                int sx, sy;
                panel_tile_position(floor_tex, local_x, sy_floor, &sx, &sy);
                uint32_t c = sample_sheet(atlas, sheet, sx, sy);
                if (sample_sheet_index(atlas, sheet, sx, sy) != 0)
                    put_pixel_vp(fb, fb_w, fb_h,
                                 vp_x + x, vp_y + floor_y + y, c);
            }
            if (sy_ceil >= 0 && sy_ceil < 200) {
                int sx, sy;
                panel_tile_position(ceil_tex, local_x, sy_ceil, &sx, &sy);
                uint32_t c = sample_sheet(atlas, sheet, sx, sy);
                if (sample_sheet_index(atlas, sheet, sx, sy) != 0)
                    put_pixel_vp(fb, fb_w, fb_h,
                                 vp_x + x, vp_y + ceil_y - y, c);
            }
        }
    }
}

/* Draw a wall face for a cell.  Samples wall texture from the PL5 panel
 * sheet corresponding to the cell's wall_tex value. */
static void draw_wall(uint32_t *fb, int fb_w, int fb_h,
                       const TextureAtlas *atlas,
                       int wall_x, int wall_y, int wall_w, int wall_h,
                       int vp_x, int vp_y,
                       uint8_t wall_tex, int range) {
    /* Map generation stores the selected WALLA-WALLE set in wall_tex.  The
     * view range changes projection size, not the source wall set. */
    (void)range;
    int wall_set = wall_tex < 5U ? wall_tex : 4;
    int sheet = atlas->wall_sheets[wall_set];
    if (sheet < 0) return;

    int src_base_x = (wall_tex % 4) * 80;
    int src_base_y = (wall_tex / 4) * 50;

    for (int y = 0; y < wall_h; y++) {
        int sy = src_base_y + (y * 50) / wall_h;
        if (sy >= 200) sy = 199;
        for (int x = 0; x < wall_w; x++) {
            int sx = src_base_x + (x * 80) / wall_w;
            if (sx >= 320) sx = 319;
            uint32_t c = sample_sheet(atlas, sheet, sx, sy);
            if (sample_sheet_index(atlas, sheet, sx, sy) != 0)
                put_pixel_vp(fb, fb_w, fb_h,
                             vp_x + wall_x + x, vp_y + wall_y + y, c);
        }
    }
}

/* Draw a door.  Uses the door PL5 sheet. */
static void draw_door(uint32_t *fb, int fb_w, int fb_h,
                       const TextureAtlas *atlas,
                       int door_x, int door_y, int door_w, int door_h,
                       int vp_x, int vp_y) {
    int sheet = atlas->door_sheet;
    if (sheet < 0) return;

    for (int y = 0; y < door_h; y++) {
        int sy = (y * 80) / door_h;
        if (sy >= 200) sy = 199;
        for (int x = 0; x < door_w; x++) {
            int sx = (x * 64) / door_w;
            if (sx >= 320) sx = 319;
            uint32_t c = sample_sheet(atlas, sheet, sx, sy);
            if (sample_sheet_index(atlas, sheet, sx, sy) != 0)
                put_pixel_vp(fb, fb_w, fb_h,
                             vp_x + door_x + x, vp_y + door_y + y, c);
        }
    }
}

/* Draw ornament on a wall. */
static void draw_ornament(uint32_t *fb, int fb_w, int fb_h,
                           const TextureAtlas *atlas,
                           int ox, int oy, int ow, int oh,
                           int vp_x, int vp_y, OrnamentType ornament) {
    if (ornament == ORNAMENT_NONE) return;

    int sheet = atlas->icon_sheet;
    if (sheet < 0) return;

    int src_x = ((int)ornament - 1) * 32;
    int src_y = 0;

    for (int y = 0; y < oh; y++) {
        int sy = src_y + (y * 32) / oh;
        if (sy >= 200) sy = 199;
        for (int x = 0; x < ow; x++) {
            int sx = src_x + (x * 32) / ow;
            if (sx >= 320) sx = 319;
            uint32_t c = sample_sheet(atlas, sheet, sx, sy);
            if (sample_sheet_index(atlas, sheet, sx, sy) != 0)
                put_pixel_vp(fb, fb_w, fb_h,
                             vp_x + ox + x, vp_y + oy + y, c);
        }
    }
}

static const MapCell *visible_cell_at(const CaptiveViewWindow *window,
                                      int forward, int lateral) {
    if (!window) return NULL;
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; i++) {
        if (captive_visible_cell_positions[i].forward == forward &&
            captive_visible_cell_positions[i].lateral == lateral)
            return window->hidden[i] ? NULL : &window->visible[i];
    }
    return NULL;
}

static void front_ornament_bounds(int forward, int lateral, int *x, int *y,
                                   int *width, int *height) {
    const RangeParams *rp = &range_params[forward];
    int columns = forward >= 3 ? 5 : 3;
    int cell_w = (rp->right_x - rp->left_x + 1) / columns;
    int cell_left = rp->left_x + (lateral + columns / 2) * cell_w;
    *width = cell_w / 3;
    *height = rp->wall_height / 4;
    *x = cell_left + (cell_w - *width) / 2;
    *y = rp->top_y + (rp->wall_height - *height) / 2;
}

/* Controls are stored on the floor cell facing the wall. Draw them during
 * the wall's depth pass so nearer panels can cover them. */
static void render_front_ornament(const CaptiveViewWindow *window,
                                  const TextureAtlas *atlas, int forward,
                                  int lateral, uint32_t *fb, int fb_w,
                                  int fb_h, int origin_x, int origin_y) {
    if (!window || forward < 1 || forward > 4) return;
    const MapCell *source = visible_cell_at(window, forward - 1, lateral);
    if (!source) return;
    OrnamentType ornament = source->ornament[window->facing];
    if (ornament == ORNAMENT_NONE) return;
    int x, y, w, h;
    front_ornament_bounds(forward, lateral, &x, &y, &w, &h);
    draw_ornament(fb, fb_w, fb_h, atlas, x, y, w, h, origin_x, origin_y, ornament);
}

/* The current cell's forward ornament is drawn on the floor when
 * there is no wall directly ahead. Keep its click area on the same pixels. */
static void party_floor_ornament_bounds(int *x, int *y, int *width, int *height) {
    const RangeParams *rp = &range_params[0];
    int cell_w = (rp->right_x - rp->left_x + 1) / 3;
    *width = cell_w / 3;
    *height = rp->wall_height / 5;
    *x = rp->left_x + cell_w + (cell_w - *width) / 2;
    *y = rp->bottom_y - *height - 2;
}

bool viewport_wall_control_at(const GameState *gs, int canvas_x, int canvas_y,
                              int *map_x, int *map_y, int *face) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        canvas_x < CAPTIVE_VIEWPORT_X || canvas_x >= CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH ||
        canvas_y < CAPTIVE_VIEWPORT_Y || canvas_y >= CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT)
        return false;
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    /* Wall controls are operated from the party's current cell. A displaced
     * preview must not activate a control at the undisplayed position. */
    if (camera_x != gs->party_x || camera_y != gs->party_y) return false;
    const MapCell *party = &gs->levels[gs->current_level].cells[gs->party_y][gs->party_x];
    for (int side = 0; side < 3; ++side) {
        int dir = (gs->party_dir + (side == 1 ? 3 : side == 2 ? 1 : 0)) & 3;
        int x = gs->party_x + dx[dir], y = gs->party_y + dy[dir];
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
            (party->ornament[dir] != ORNAMENT_BUTTON && party->ornament[dir] != ORNAMENT_PANEL))
            continue;
        CellType type = gs->levels[gs->current_level].cells[y][x].type;
        /* A locked iris is drawn with a frontal wall ornament. Side panels
         * still require an adjacent wall. */
        bool wall = type == CELL_WALL || (side == 0 && captive_iris_is_locked(type));
        if (!wall && side != 0) continue;
        if (!wall) {
            int left, top, w, h;
            party_floor_ornament_bounds(&left, &top, &w, &h);
            int px = canvas_x - CAPTIVE_VIEWPORT_X, py = canvas_y - CAPTIVE_VIEWPORT_Y;
            if (px < left || px >= left + w || py < top || py >= top + h) continue;
            if (map_x) *map_x = gs->party_x;
            if (map_y) *map_y = gs->party_y;
            if (face) *face = dir;
            return true;
        }
        const RangeParams *rp = &range_params[side == 0 ? 1 : 0];
        int cell_w = (rp->right_x - rp->left_x + 1) / 3;
        int left = rp->left_x + cell_w, top, w, h;
        if (side == 0) {
            w = cell_w / 3;
            h = rp->wall_height / 4;
            left += (cell_w - w) / 2;
            top = rp->top_y + (rp->wall_height - h) / 2;
        } else {
            w = cell_w / 4;
            if (w < 2) w = 2;
            h = rp->wall_height / 4;
            if (side == 2) left += cell_w - w;
            top = rp->top_y + rp->wall_height / 3;
        }
        int px = canvas_x - CAPTIVE_VIEWPORT_X, py = canvas_y - CAPTIVE_VIEWPORT_Y;
        if (px < left || px >= left + w || py < top || py >= top + h) continue;
        if (map_x) *map_x = gs->party_x;
        if (map_y) *map_y = gs->party_y;
        if (face) *face = dir;
        return true;
    }
    return false;
}

bool viewport_front_cell_at(int canvas_x, int canvas_y) {
    int x, y, w, h;
    if (!projected_cell_bounds(1, 0, &x, &y, &w, &h)) return false;
    x += CAPTIVE_VIEWPORT_X;
    y += CAPTIVE_VIEWPORT_Y;
    return canvas_x >= x && canvas_x < x + w &&
           canvas_y >= y && canvas_y < y + h &&
           canvas_x >= CAPTIVE_VIEWPORT_X &&
           canvas_x < CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH &&
           canvas_y >= CAPTIVE_VIEWPORT_Y &&
           canvas_y < CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT;
}

bool viewport_front_door_at(const GameState *gs, int canvas_x, int canvas_y) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    if (camera_x != gs->party_x || camera_y != gs->party_y) return false;
    int tx = gs->party_x + dx[gs->party_dir];
    int ty = gs->party_y + dy[gs->party_dir];
    if (tx < 0 || tx >= MAP_WIDTH || ty < 0 || ty >= MAP_HEIGHT) return false;
    CellType type = gs->levels[gs->current_level].cells[ty][tx].type;
    if (type != CELL_DOOR && type != CELL_DOOR_LOCKED) return false;
    return viewport_front_cell_at(canvas_x, canvas_y);
}

bool viewport_iris_button_at(const GameState *gs, int canvas_x, int canvas_y,
                             int *map_x, int *map_y, unsigned *corner) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;

    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    if (camera_x != gs->party_x || camera_y != gs->party_y) return false;
    int x = gs->party_x + dx[gs->party_dir];
    int y = gs->party_y + dy[gs->party_dir];
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    CellType type = gs->levels[gs->current_level].cells[y][x].type;
    /* CAPPO dispatches the fixed panel only for the cell directly ahead. */
    if (!captive_iris_is_locked(type) && !captive_iris_is_open(type)) return false;
    unsigned selected;
    if (!captive_iris_corner_at(canvas_x, canvas_y, &selected)) return false;
    if (map_x) *map_x = x;
    if (map_y) *map_y = y;
    if (corner) *corner = selected;
    return true;
}

int viewport_descriptor_source_sheet(const TextureAtlas *atlas,
                                     uint8_t source_bank) {
    if (!atlas) return -1;
    if (source_bank < 4U)
        return atlas->wall_sheets[source_bank];
    if (source_bank == 4U)
        return atlas->roof_sheet;
    return -1;
}

/* Blit one descriptor panel from a decoded PL5 sheet into the viewport
 * work buffer.  source_offset is in packed PL5 byte space (200 bytes/row);
 * we convert to decoded pixel coordinates (320 pixels/row). */
static void descriptor_blit_sheet(const CaptiveDosDescriptor *desc,
                                  const TextureAtlas *atlas,
                                  int source_sheet,
                                  uint32_t *vp_buf, int vp_stride,
                                  CaptiveDosCopyState *copy_state) {
    if (!desc || !atlas || !vp_buf || desc->width_bytes == 0 || desc->height == 0)
        return;
    int sheet = source_sheet >= 0 ? source_sheet
        : viewport_descriptor_source_sheet(atlas, desc->source_bank);
    if (sheet < 0) return;
    const Texture *tex = gfx_get(&atlas->gfx, sheet);
    if (!tex || !tex->indices || !tex->pixels) return;

    int pixel_w = (int)desc->width_bytes * 8;
    int dst_x, dst_y;
    if (!captive_dos_descriptor_destination_xy(desc->destination_offset, &dst_x, &dst_y))
        return;

    /* Descriptor sources are byte addresses. A source may start inside a
     * five-byte PL5 group, where slicing the decoded sheet changes the colors.
     * Decode from the actual byte address when the original bytes are present. */
    if (tex->packed && tex->width == PL5_WIDTH && tex->height == PL5_HEIGHT) {
        (void)captive_compositor_blit_packed_with_state(vp_buf, vp_stride, tex->packed,
            PL5_FILE_SIZE, desc, pl5_default_palette, copy_state);
        return;
    }
    /* Synthetic textures without packed bytes can represent aligned groups. */
    if (desc->source_offset % 5u != 0u) return;
    CaptiveDosCopyPlan plan;
    if (!captive_dos_copy_plan(desc, copy_state, &plan) ||
        !captive_dos_descriptor_destination_xy(plan.destination_offset, &dst_x, &dst_y))
        return;
    bool mirror = (plan.flags & CAPTIVE_DESC_FLAG_MIRROR_H) != 0;
    int src_col = (int)((plan.source_offset % CAPTIVE_DOS_PACKED_SOURCE_STRIDE) * 8U / 5U);

    for (int y = 0; y < (int)plan.height; y++) {
        int source_y = (desc->flags & CAPTIVE_DESC_FLAG_MIRROR_V)
            ? plan.height - 1 - y : y;
        int sy = (uint16_t)(plan.source_offset + source_y * plan.source_stride) /
                 CAPTIVE_DOS_PACKED_SOURCE_STRIDE;
        int dy = dst_y + y;
        if (sy < 0 || sy >= tex->height || dy < 0 || dy >= (int)CAPTIVE_DOS_VIEW_HEIGHT)
            continue;
        for (int x = 0; x < pixel_w; x++) {
            int sx = mirror ? src_col + pixel_w - 1 - x : src_col + x;
            if (sx < 0 || sx >= tex->width) continue;
            int dx = dst_x + x;
            if (dx < 0 || dx >= CAPTIVE_VIEWPORT_WIDTH) continue;
            uint8_t idx = tex->indices[sy * tex->width + sx];
            if (idx == 0) continue;
            vp_buf[dy * vp_stride + dx] = tex->pixels[sy * tex->width + sx];
        }
    }
}

static void descriptor_blit(const CaptiveDosDescriptor *desc,
                            const TextureAtlas *atlas,
                            uint32_t *vp_buf, int vp_stride,
                            CaptiveDosCopyState *copy_state) {
    descriptor_blit_sheet(desc, atlas, -1, vp_buf, vp_stride, copy_state);
}

static int original_wall_descriptor(int range, int lateral) {
    /* These are the fixed panel bands recovered from CAPPO's descriptor
     * table.  The source selector for the individual wall graphic is still
     * carried by the verified PL5 bank; no procedural wall is introduced.
     * IDs are runtime DS:00c0 indices, not raw file-record indices. */
    static const int groups[4][3][2] = {
        {{14, 15}, {16, 17}, {18, 19}},
        {{8, 9}, {10, 11}, {12, 13}},
        {{2, 3}, {4, 5}, {6, 7}},
        {{40, 41}, {44, 45}, {48, 49}},
    };
    /* The farthest row has five distinct front panels across the view. */
    if (range == 4 && lateral >= -2 && lateral <= 2)
        return 40 + (lateral + 2) * 2;
    int band = range - 1;
    if (band < 0 || band >= 4) return -1;
    int side = lateral < 0 ? 0 : lateral > 0 ? 2 : 1;
    return groups[band][side][0];
}

static int original_floor_descriptor(int range, int lateral) {
    static const int floor_groups[4][3] = {
        {72, 74, 76}, {66, 68, 70}, {60, 62, 64}, {50, 54, 58}
    };
    if (range == 4 && lateral >= -2 && lateral <= 2)
        return 50 + (lateral + 2) * 2;
    int band = range - 1;
    if (band < 0 || band >= 4) return -1;
    int side = lateral < 0 ? 0 : lateral > 0 ? 2 : 1;
    return floor_groups[band][side];
}

/* Side panels border the central corridor cell. Their texture belongs to the
 * neighboring wall's face toward the corridor. */
static const CaptiveDosDescriptor *original_side_panel(
    const CaptiveViewWindow *window, int range, int side_index, unsigned *wall_set) {
    static const int panel[4][2] = {{26, 34}, {24, 32}, {22, 30}, {20, 28}};
    if (!window || !wall_set || range < 0 || range > 3 || side_index < 0 || side_index > 1)
        return NULL;
    int center = -1, side[2] = {-1, -1};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
        if (captive_visible_cell_positions[i].forward != range) continue;
        int lateral = captive_visible_cell_positions[i].lateral;
        if (lateral == 0) center = i;
        if (lateral == -1) side[0] = i;
        if (lateral == 1) side[1] = i;
    }
    if (center < 0 || window->hidden[center]) return NULL;
    CellType center_type = window->visible[center].type;
    if (center_type == CELL_WALL || center_type == CELL_DOOR ||
        center_type == CELL_DOOR_LOCKED || captive_iris_is_locked(center_type)) return NULL;
    int i = side[side_index];
    if (i < 0 || window->hidden[i] || window->visible[i].type != CELL_WALL) return NULL;
    int face = (window->facing + (side_index == 0 ? 1 : 3)) & 3;
    *wall_set = window->visible[i].wall_tex[face];
    if (*wall_set >= 5u) *wall_set = 0u;
    return &captive_cappo_descriptors[panel[range][side_index]];
}

static void side_ornament_bounds(int range, int side, int *x, int *y,
                                 int *width, int *height) {
    const RangeParams *rp = &range_params[range];
    int columns = range >= 3 ? 5 : 3;
    int cell_w = (rp->right_x - rp->left_x + 1) / columns;
    int left = rp->left_x + (columns / 2) * cell_w;
    int side_w = cell_w / 4;
    if (side_w < 2) side_w = 2;
    *x = side == 0 ? left : left + cell_w - side_w;
    *y = rp->top_y + rp->wall_height / 3;
    *width = side_w;
    *height = rp->wall_height / 4;
}

static void render_original_side_panels(const CaptiveViewWindow *window,
                                         const TextureAtlas *atlas, int range,
                                         uint32_t *work, CaptiveDosCopyState *copy_state) {
    for (int side = 0; side < 2; ++side) {
        unsigned wall_set;
        const CaptiveDosDescriptor *panel = original_side_panel(window, range, side, &wall_set);
        if (!panel) continue;
        descriptor_blit_sheet(panel, atlas, atlas->wall_sheets[wall_set],
                              work, CAPTIVE_DOS_VIEW_STRIDE, copy_state);
        const MapCell *center = visible_cell_at(window, range, 0);
        if (!center) continue;
        int face = (window->facing + (side == 0 ? 3 : 1)) & 3;
        int x, y, width, height;
        side_ornament_bounds(range, side, &x, &y, &width, &height);
        draw_ornament(work, CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT,
                      atlas, x, y, width, height, 0, 0, center->ornament[face]);
    }
}

/* Compatibility projection for OBJECTS.PL5. Rendering and foreground
 * occlusion share these rectangles and source frames. */
typedef struct {
    int frame, x, y, width, height;
} CellObjectProjection;

static int cell_object_projections(const MapCell *cell, const RangeParams *rp,
                                   int left, int width, CellObjectProjection out[2]) {
    int count = 0, w = 0, h = 0, frame = -1;
    int y = rp->top_y;
    switch (cell->type) {
        case CELL_STAIRS_UP: case CELL_STAIRS_DOWN:
            w = width / 2; h = rp->wall_height / 3;
            if (w < 4) w = 4;
            if (h < 4) h = 4;
            y = rp->bottom_y - h - 2;
            frame = cell->type == CELL_STAIRS_UP ? OBJ_STAIRS_UP : OBJ_STAIRS_DOWN;
            break;
        case CELL_TELEPORTER:
            w = width / 3; h = rp->wall_height; frame = OBJ_TELEPORTER;
            break;
        case CELL_GENERATOR:
            w = width / 3; h = rp->wall_height / 2;
            y += rp->wall_height / 4; frame = OBJ_GENERATOR;
            break;
        case CELL_SHOP:
            w = width / 2; h = rp->wall_height / 4;
            y += 4; frame = OBJ_SHOP_SIGN;
            break;
        case CELL_TERMINAL:
            w = width / 3; h = rp->wall_height / 3;
            y += rp->wall_height / 4; frame = OBJ_TERMINAL;
            break;
        case CELL_PIT:
            w = width * 2 / 3; h = rp->wall_height / 4;
            y += rp->wall_height - h; frame = OBJ_PIT;
            break;
        case CELL_PRESSURE_PLATE:
            w = width / 3; h = rp->wall_height / 6;
            if (h < 2) h = 2;
            y += rp->wall_height - h; frame = OBJ_PRESSURE;
            break;
        default: break;
    }
    if (frame >= 0 && w > 0 && h > 0)
        out[count++] = (CellObjectProjection){frame, left + (width - w) / 2, y, w, h};
    if (cell->item_id > 0) {
        w = width / 4; h = rp->wall_height / 4;
        if (w < 4) w = 4;
        if (h < 4) h = 4;
        out[count++] = (CellObjectProjection){OBJ_FLOOR_ITEM,
            left + (width - w) / 2, rp->bottom_y - h - 1, w, h};
    }
    return count;
}

bool viewport_front_shop_at(const GameState *gs, int canvas_x, int canvas_y) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    if (camera_x != gs->party_x || camera_y != gs->party_y) return false;
    int x = gs->party_x + dx[gs->party_dir], y = gs->party_y + dy[gs->party_dir];
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
    if (cell->type != CELL_SHOP) return false;
    const RangeParams *rp = &range_params[1];
    int width = (rp->right_x - rp->left_x + 1) / 3;
    CellObjectProjection objects[2];
    if (!cell_object_projections(cell, rp, rp->left_x + width, width, objects))
        return false;
    /* The first projection is the shop sign. A floor item may follow it. */
    CellObjectProjection sign = objects[0];
    int px = canvas_x - CAPTIVE_VIEWPORT_X, py = canvas_y - CAPTIVE_VIEWPORT_Y;
    return px >= sign.x && px < sign.x + sign.width &&
           py >= sign.y && py < sign.y + sign.height;
}

static void render_cell_objects(const MapCell *cell, const RangeParams *rp,
                                int left, int width, const TextureAtlas *atlas,
                                uint32_t *framebuffer, int fb_width, int fb_height,
                                int origin_x, int origin_y) {
    CellObjectProjection objects[2];
    int count = cell_object_projections(cell, rp, left, width, objects);
    for (int i = 0; i < count; ++i) {
        CellObjectProjection p = objects[i];
        blit_object_scaled(atlas, p.frame, framebuffer, fb_width, fb_height,
                           origin_x + p.x, origin_y + p.y, p.width, p.height);
    }
}

/* Use the first occurrence of each visible cell in CAPPO's draw list.
 * The native pass still groups each cell's panels together. If the local
 * module does not supply the complete list, retain the canonical order. */
static void original_cell_order(int order[CAPTIVE_VISIBLE_CELL_COUNT]) {
    bool seen[CAPTIVE_VISIBLE_CELL_COUNT] = {false};
    int count = 0;
    for (size_t n = 0; n < CAPTIVE_DOS_DISPATCH_RECORD_COUNT; ++n) {
        CaptiveDosDispatchRecord record;
        if (!captive_cappo_dispatch_record(n, &record)) break;
        int row = record.window_index / 8;
        int col = record.window_index % 8;
        for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
            CaptiveViewCellPosition p = captive_visible_cell_positions[i];
            if (!seen[i] && row == 4 - p.forward && col == 2 + p.lateral) {
                seen[i] = true;
                order[count++] = i;
                break;
            }
        }
    }
    if (count != CAPTIVE_VISIBLE_CELL_COUNT)
        for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) order[i] = i;
}

void viewport_render_original_descriptors(const CaptiveViewWindow *window,
                                          const TextureAtlas *atlas,
                                          uint32_t *framebuffer,
                                          int fb_width, int fb_height) {
    if (!window || !atlas || !atlas->loaded || !framebuffer ||
        !captive_cappo_descriptors_ready() || fb_width <= 0 || fb_height <= 0)
        return;

    uint32_t work[CAPTIVE_DOS_VIEW_STRIDE * CAPTIVE_DOS_VIEW_HEIGHT];
    memset(work, 0, sizeof(work));
    CaptiveDosCopyState copy_state = {0};

    /* Runtime record 0 supplies the upper background. Depth-specific floor
     * panels below occupy the lower part of the work buffer. */
    descriptor_blit(&captive_cappo_descriptors[0], atlas, work,
                    CAPTIVE_DOS_VIEW_STRIDE, &copy_state);

    int order[CAPTIVE_VISIBLE_CELL_COUNT];
    original_cell_order(order);
    for (int range = 4; range >= 1; --range) {
        for (int n = 0; n < CAPTIVE_VISIBLE_CELL_COUNT; ++n) {
            int cell_index = order[n];
            CaptiveViewCellPosition p = captive_visible_cell_positions[cell_index];
            if (p.forward != range || window->hidden[cell_index]) continue;
            int lateral = p.lateral;
            const MapCell *cell = &window->visible[cell_index];
            int floor_id = original_floor_descriptor(range, lateral);
            if (floor_id >= 0)
                descriptor_blit(&captive_cappo_descriptors[floor_id], atlas,
                                work, CAPTIVE_DOS_VIEW_STRIDE, &copy_state);

            if (cell->type == CELL_WALL || cell->type == CELL_DOOR ||
                cell->type == CELL_DOOR_LOCKED ||
                captive_iris_is_locked(cell->type)) {
                int wall_id = original_wall_descriptor(range, lateral);
                if (wall_id >= 0) {
                    int face = (window->facing + 2) & 3;
                    int wall_set = cell->wall_tex[face] < 5U
                        ? cell->wall_tex[face] : 0;
                    descriptor_blit_sheet(
                        &captive_cappo_descriptors[wall_id], atlas,
                        atlas->wall_sheets[wall_set], work,
                        CAPTIVE_DOS_VIEW_STRIDE, &copy_state);
                }
                if ((cell->type == CELL_WALL || captive_iris_is_locked(cell->type)) &&
                    (range != 1 || lateral != 0))
                    render_front_ornament(window, atlas, range, lateral, work,
                        CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT, 0, 0);
                /* Draw the door in the same back-to-front pass as its wall.
                 * The click target uses this projection as well. */
                if (cell->type == CELL_DOOR || cell->type == CELL_DOOR_LOCKED) {
                    int x, y, w, h;
                    if (projected_cell_bounds(range, lateral, &x, &y, &w, &h))
                        draw_door(work, CAPTIVE_DOS_VIEW_STRIDE,
                                  CAPTIVE_DOS_VIEW_HEIGHT, atlas,
                                  x, y, w, h, 0, 0);
                }
            }
            const RangeParams *rp = &range_params[range];
            int columns = range >= 3 ? 5 : 3;
            int cell_w = (rp->right_x - rp->left_x + 1) / columns;
            int cell_left = rp->left_x + (lateral + columns / 2) * cell_w;
            if (cell->type != CELL_WALL && !captive_iris_is_locked(cell->type))
                render_cell_objects(cell, rp, cell_left, cell_w, atlas, work,
                                    CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT, 0, 0);
            render_iris_cell(window, cell_index, atlas, work,
                             CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT, 0, 0);
        }
        render_original_side_panels(window, atlas, range, work, &copy_state);
    }
    render_original_side_panels(window, atlas, 0, work, &copy_state);
    const MapCell *party_cell = visible_cell_at(window, 0, 0);
    /* Objects on the party's own cell remain visible at their feet. The
     * descriptor pass above covers ranges one through four, so use the
     * shared object projection for this nearest cell as in the other view. */
    if (party_cell) {
        const RangeParams *rp = &range_params[0];
        int width = (rp->right_x - rp->left_x + 1) / 3;
        render_cell_objects(party_cell, rp, rp->left_x + width, width,
                            atlas, work, CAPTIVE_DOS_VIEW_STRIDE,
                            CAPTIVE_DOS_VIEW_HEIGHT, 0, 0);
    }
    const MapCell *front_cell = visible_cell_at(window, 1, 0);
    if (front_cell && (front_cell->type == CELL_WALL ||
                       captive_iris_is_locked(front_cell->type)))
        render_front_ornament(window, atlas, 1, 0, work,
                              CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT, 0, 0);
    if (party_cell && (!front_cell || (front_cell->type != CELL_WALL &&
                                      !captive_iris_is_locked(front_cell->type)))) {
        int x, y, w, h;
        party_floor_ornament_bounds(&x, &y, &w, &h);
        draw_ornament(work, CAPTIVE_DOS_VIEW_STRIDE, CAPTIVE_DOS_VIEW_HEIGHT,
                      atlas, x, y, w, h, 0, 0,
                      party_cell->ornament[window->facing]);
    }

    /* The descriptor destination is in the original 160-byte work stride;
     * the VGA copy exposes the first 144 pixels at the documented viewport
     * origin. */
    for (int y = 0; y < CAPTIVE_VIEWPORT_HEIGHT &&
                    CAPTIVE_VIEWPORT_Y + y < fb_height; ++y) {
        for (int x = 0; x < CAPTIVE_VIEWPORT_WIDTH &&
                        CAPTIVE_VIEWPORT_X + x < fb_width; ++x) {
            framebuffer[(size_t)(CAPTIVE_VIEWPORT_Y + y) * (size_t)fb_width +
                        (size_t)(CAPTIVE_VIEWPORT_X + x)] =
                work[(size_t)y * CAPTIVE_DOS_VIEW_STRIDE + (size_t)x];
        }
    }
}

void viewport_render(const CaptiveViewWindow *window,
                     const TextureAtlas *atlas,
                     uint32_t *framebuffer, int fb_width, int fb_height) {
    if (!window || !atlas || !atlas->loaded || !framebuffer ||
        fb_width <= 0 || fb_height <= 0) return;

    int vp_x = CAPTIVE_VIEWPORT_X;
    int vp_y = CAPTIVE_VIEWPORT_Y;
    int vp_w = CAPTIVE_VIEWPORT_WIDTH;
    int vp_h = CAPTIVE_VIEWPORT_HEIGHT;

    /* Fill viewport background with ceiling/floor gradient sampled from
     * the roof PL5 sheet if available. */
    int roof_sheet = atlas->roof_sheet;
    for (int y = 0; y < vp_h; y++) {
        for (int x = 0; x < vp_w; x++) {
            /* Sampled from the original roof sheet only.  The old invented
             * two-tone gradient is gone: the atlas is hash-verified and
             * all-or-nothing, so roof_sheet is always present here. */
            if (roof_sheet < 0) continue;
            uint32_t c = sample_sheet(atlas, roof_sheet, x % 320, y % 200);
            put_pixel_vp(framebuffer, fb_width, fb_height,
                         vp_x + x, vp_y + y, c);
        }
    }

    /* Draw cells back to front (range 4 to range 0) using the 19-cell
     * trapezoid order from the view window. */
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; i++) {
        if (window->hidden[i]) continue;

        const MapCell *cell = &window->visible[i];
        int forward = captive_visible_cell_positions[i].forward;
        int lateral = captive_visible_cell_positions[i].lateral;
        int range = forward;

        if (range < 0 || range > 4) continue;
        const RangeParams *rp = &range_params[range];

        /* Calculate cell screen bounds based on lateral position. */
        int total_w = rp->right_x - rp->left_x + 1;
        int cells_at_range;
        if (range >= 3) cells_at_range = 5;
        else if (range >= 1) cells_at_range = 3;
        else cells_at_range = 3;

        int cell_w = total_w / cells_at_range;
        int center_offset = lateral + cells_at_range / 2;
        int cell_left = rp->left_x + center_offset * cell_w;
        int cell_right = cell_left + cell_w - 1;

        if (cell->type == CELL_WALL || captive_iris_is_locked(cell->type)) {
            uint8_t seg = cell->ca_segments;
            if (seg == 0 || seg == 0x1F) {
                /* Full wall or no segment data — draw solid */
                draw_wall(framebuffer, fb_width, fb_height, atlas,
                          cell_left, rp->top_y, cell_w, rp->wall_height,
                          /* A solid wall cell is viewed from the side facing
                           * the party.  wall_tex is stored in map (N/E/S/W)
                           * order, so that face is opposite the party's
                           * viewing direction. */
                          vp_x, vp_y,
                          cell->wall_tex[(window->facing + 2) & 3], range);
            } else {
                /* Partial wall: draw only the active CA segments.
                 * 5 segments divide the cell width into 5 columns:
                 *   bit 4=left, bit 3=left-center, bit 2=center,
                 *   bit 1=right-center, bit 0=right */
                int seg_w = cell_w / 5;
                if (seg_w < 1) seg_w = 1;

                /* Thickness: 0x10=1px, 0x18=2px, 0x80/0xC0=wider */
                int thick = 1;
                if (cell->ca_thickness >= 0x80) thick = 3;
                else if (cell->ca_thickness >= 0x18) thick = 2;
                int draw_w = seg_w * thick;
                if (draw_w > cell_w) draw_w = cell_w;

                for (int s = 0; s < 5; s++) {
                    if (!(seg & (1 << s))) continue;
                    int sx = cell_left + (4 - s) * seg_w;
                    int sw = (thick > 1) ? draw_w / 5 + 1 : seg_w;
                    if (sw < 1) sw = 1;
                    draw_wall(framebuffer, fb_width, fb_height, atlas,
                              sx, rp->top_y, sw, rp->wall_height,
                              vp_x, vp_y,
                              cell->wall_tex[(window->facing + 2) & 3], range);
                }
            }

            /* Wall ornaments belong to the adjacent floor cell, where the
             * map generator and Captive puzzle placement store them.  For a
             * frontal wall that cell is one step nearer to the party.  At
             * range zero, the visible side walls are backed by the party's
             * cell instead. */
            if (forward > 0 && (forward != 1 || lateral != 0)) {
                render_front_ornament(window, atlas, forward, lateral,
                    framebuffer, fb_width, fb_height, vp_x, vp_y);
            } else if (lateral == -1 || lateral == 1) {
                const MapCell *ornament_cell = visible_cell_at(window, 0, 0);
                int ornament_face = lateral < 0
                    ? (window->facing + 3) & 3 : (window->facing + 1) & 3;
                OrnamentType ornament = ornament_cell
                    ? ornament_cell->ornament[ornament_face] : ORNAMENT_NONE;
                if (ornament != ORNAMENT_NONE) {
                    int orn_w = cell_w / 3;
                    int orn_h = rp->wall_height / 4;
                    int orn_x = cell_left + (cell_w - orn_w) / 2;
                    int orn_y = rp->top_y + (rp->wall_height - orn_h) / 2;
                    draw_ornament(framebuffer, fb_width, fb_height, atlas,
                                  orn_x, orn_y, orn_w, orn_h,
                                  vp_x, vp_y, ornament);
                }
            }
        } else {
            /* Floor/corridor cell — draw floor and ceiling */
            draw_floor_ceiling(framebuffer, fb_width, fb_height, atlas,
                               range, lateral, cell_left, cell_right,
                               cell->floor_tex, cell->ceil_tex,
                               vp_x, vp_y);

            /* Left side wall if the cell to our left is a wall or edge */
            int left_cell_idx = -1;
            for (int j = 0; j < CAPTIVE_VISIBLE_CELL_COUNT; j++) {
                if (captive_visible_cell_positions[j].forward == forward &&
                    captive_visible_cell_positions[j].lateral == lateral - 1) {
                    left_cell_idx = j;
                    break;
                }
            }
            if (left_cell_idx < 0 ||
                (!window->hidden[left_cell_idx] &&
                 window->visible[left_cell_idx].type == CELL_WALL)) {
                int side_w = cell_w / 4;
                if (side_w < 2) side_w = 2;
                /* The visible face belongs to the adjacent wall cell, not
                 * the floor cell being projected.  Facing north, for
                 * example, a left wall exposes its east face. */
                uint8_t side_wall_tex = cell->wall_tex[(window->facing + 3) & 3];
                if (left_cell_idx >= 0 &&
                    window->visible[left_cell_idx].type == CELL_WALL)
                    side_wall_tex = window->visible[left_cell_idx].wall_tex[
                        (window->facing + 1) & 3];
                draw_wall(framebuffer, fb_width, fb_height, atlas,
                          cell_left, rp->top_y, side_w, rp->wall_height,
                          vp_x, vp_y,
                          side_wall_tex, range);
                if (cell->ornament[(window->facing + 3) & 3] != ORNAMENT_NONE)
                    draw_ornament(framebuffer, fb_width, fb_height, atlas,
                                  cell_left, rp->top_y + rp->wall_height / 3,
                                  side_w, rp->wall_height / 4, vp_x, vp_y,
                                  cell->ornament[(window->facing + 3) & 3]);
            }

            /* Right side wall */
            int right_cell_idx = -1;
            for (int j = 0; j < CAPTIVE_VISIBLE_CELL_COUNT; j++) {
                if (captive_visible_cell_positions[j].forward == forward &&
                    captive_visible_cell_positions[j].lateral == lateral + 1) {
                    right_cell_idx = j;
                    break;
                }
            }
            if (right_cell_idx < 0 ||
                (!window->hidden[right_cell_idx] &&
                 window->visible[right_cell_idx].type == CELL_WALL)) {
                int side_w = cell_w / 4;
                if (side_w < 2) side_w = 2;
                /* The right wall exposes the opposite side of its own map
                 * cell; use the floor cell only for a synthetic edge wall. */
                uint8_t side_wall_tex = cell->wall_tex[(window->facing + 1) & 3];
                if (right_cell_idx >= 0 &&
                    window->visible[right_cell_idx].type == CELL_WALL)
                    side_wall_tex = window->visible[right_cell_idx].wall_tex[
                        (window->facing + 3) & 3];
                draw_wall(framebuffer, fb_width, fb_height, atlas,
                          cell_right - side_w + 1, rp->top_y,
                          side_w, rp->wall_height,
                          vp_x, vp_y,
                          side_wall_tex, range);
                if (cell->ornament[(window->facing + 1) & 3] != ORNAMENT_NONE)
                    draw_ornament(framebuffer, fb_width, fb_height, atlas,
                                  cell_right - side_w + 1,
                                  rp->top_y + rp->wall_height / 3,
                                  side_w, rp->wall_height / 4, vp_x, vp_y,
                                  cell->ornament[(window->facing + 1) & 3]);
            }

            /* Door */
            /* A last-resort puzzle control may live on a completely open
             * floor cell.  Wall-backed ornaments are drawn from the wall
             * branch above; render this wall-less north-facing panel on the
             * floor surface instead of leaving the interaction invisible. */
            if (forward == 0 && lateral == 0 &&
                cell->ornament[window->facing] != ORNAMENT_NONE) {
                const MapCell *front = visible_cell_at(window, 1, 0);
                if (!front || (front->type != CELL_WALL &&
                               !captive_iris_is_locked(front->type))) {
                    int x, y, w, h;
                    party_floor_ornament_bounds(&x, &y, &w, &h);
                    draw_ornament(framebuffer, fb_width, fb_height,
                                  atlas, x, y, w, h, vp_x, vp_y,
                                  cell->ornament[window->facing]);
                }
            }

            if (cell->type == CELL_DOOR || cell->type == CELL_DOOR_LOCKED) {
                int door_w = cell_w * 2 / 3;
                int door_h = rp->wall_height * 3 / 4;
                int door_x = cell_left + (cell_w - door_w) / 2;
                int door_y = rp->top_y + rp->wall_height - door_h;
                draw_door(framebuffer, fb_width, fb_height, atlas,
                          door_x, door_y, door_w, door_h, vp_x, vp_y);

            }

            render_cell_objects(cell, rp, cell_left, cell_w, atlas,
                                framebuffer, fb_width, fb_height, vp_x, vp_y);
        }
        render_iris_cell(window, i, atlas, framebuffer, fb_width, fb_height,
                         vp_x, vp_y);
    }
    /* The range-zero floor pass can cover the near frontal ornament.
     * Draw that control after the floor so its visible position matches
     * the wall-control hit test. */
    const MapCell *front = visible_cell_at(window, 1, 0);
    if (front && (front->type == CELL_WALL || captive_iris_is_locked(front->type)))
        render_front_ornament(window, atlas, 1, 0, framebuffer, fb_width, fb_height,
                              vp_x, vp_y);
}

typedef struct {
    const CaptiveDosDescriptor *descriptor;
    const Texture *texture;
    CaptiveDosCopyPlan plan;
    int forward;
} ForegroundPanel;

#define CAPTIVE_FOREGROUND_PANEL_COUNT (CAPTIVE_VISIBLE_CELL_COUNT + 8)

/* Advance the same copy state as descriptor_blit_sheet, including copies
 * that do not themselves form a foreground wall. */
static const Texture *foreground_plan(const CaptiveDosDescriptor *d,
    const TextureAtlas *atlas, int sheet, CaptiveDosCopyState *state,
    CaptiveDosCopyPlan *plan) {
    if (!d || !atlas || !d->width_bytes || !d->height) return NULL;
    if (sheet < 0) sheet = viewport_descriptor_source_sheet(atlas, d->source_bank);
    const Texture *tex = gfx_get(&atlas->gfx, sheet);
    int x, y;
    if (!tex || !tex->indices || !tex->pixels ||
        !captive_dos_descriptor_destination_xy(d->destination_offset, &x, &y))
        return NULL;
    if (!(tex->packed && tex->width == PL5_WIDTH && tex->height == PL5_HEIGHT) &&
        d->source_offset % 5u) return NULL;
    if (!captive_dos_copy_plan(d, state, plan) ||
        !captive_dos_descriptor_destination_xy(plan->destination_offset, &x, &y))
        return NULL;
    return tex;
}

static int foreground_panels(const CaptiveViewWindow *window, const TextureAtlas *atlas,
                             ForegroundPanel panels[CAPTIVE_FOREGROUND_PANEL_COUNT]) {
    if (!atlas || !captive_cappo_descriptors_ready()) return 0;
    int count = 0;
    CaptiveDosCopyState state = {0};
    CaptiveDosCopyPlan plan;
    int order[CAPTIVE_VISIBLE_CELL_COUNT];
    original_cell_order(order);
    (void)foreground_plan(&captive_cappo_descriptors[0], atlas, -1, &state, &plan);
    for (int range = 4; range >= 0; --range) {
        for (int n = 0; range > 0 && n < CAPTIVE_VISIBLE_CELL_COUNT; ++n) {
            int i = order[n];
            CaptiveViewCellPosition p = captive_visible_cell_positions[i];
            if (window->hidden[i] || p.forward != range) continue;
            int floor_id = original_floor_descriptor(range, p.lateral);
            if (floor_id >= 0)
                (void)foreground_plan(&captive_cappo_descriptors[floor_id], atlas,
                                      -1, &state, &plan);
            CellType type = window->visible[i].type;
            if (type != CELL_WALL && type != CELL_DOOR && type != CELL_DOOR_LOCKED &&
                !captive_iris_is_locked(type)) continue;
            int id = original_wall_descriptor(range, p.lateral);
            if (id < 0) continue;
            unsigned wall_set = window->visible[i].wall_tex[(window->facing + 2) & 3];
            if (wall_set >= 5u) wall_set = 0u;
            const CaptiveDosDescriptor *desc = &captive_cappo_descriptors[id];
            const Texture *tex = foreground_plan(desc, atlas, atlas->wall_sheets[wall_set],
                                                  &state, &plan);
            if (tex) panels[count++] = (ForegroundPanel){desc, tex, plan, range};
        }
        for (int side = 0; side < 2; ++side) {
            unsigned wall_set;
            const CaptiveDosDescriptor *desc = original_side_panel(window, range, side, &wall_set);
            if (!desc) continue;
            const Texture *tex = foreground_plan(desc, atlas, atlas->wall_sheets[wall_set],
                                                  &state, &plan);
            if (tex) panels[count++] = (ForegroundPanel){desc, tex, plan, range - 1};
        }
    }
    return count;
}

static bool foreground_panel_covers(const ForegroundPanel *panels, int count,
                                    int forward, int x, int y) {
    for (int i = 0; i < count; ++i) {
        if (panels[i].forward >= forward) continue;
        const CaptiveDosDescriptor *d = panels[i].descriptor;
        const CaptiveDosCopyPlan *plan = &panels[i].plan;
        const Texture *tex = panels[i].texture;
        int dx = x - plan->destination_offset % CAPTIVE_DOS_VIEW_STRIDE;
        int dy = y - plan->destination_offset / CAPTIVE_DOS_VIEW_STRIDE;
        int width = d->width_bytes * 8;
        if (dx < 0 || dx >= width || dy < 0 || dy >= plan->height) continue;
        int source_x = (plan->flags & CAPTIVE_DESC_FLAG_MIRROR_H) ? width - 1 - dx : dx;
        int source_y = (d->flags & CAPTIVE_DESC_FLAG_MIRROR_V)
            ? plan->height - 1 - dy : dy;
        uint16_t source_row = (uint16_t)(plan->source_offset + source_y * plan->source_stride);
        uint8_t index;
        if (tex->packed && tex->width == PL5_WIDTH && tex->height == PL5_HEIGHT) {
            size_t at = (uint16_t)(source_row + (source_x / 8) * 5u);
            if (at > PL5_FILE_SIZE - 5u) continue;
            uint8_t group[8];
            pl5_decode_group(tex->packed + at, group);
            index = group[source_x % 8];
        } else {
            int sx = (plan->source_offset % CAPTIVE_DOS_PACKED_SOURCE_STRIDE) * 8 / 5 + source_x;
            int sy = source_row / 200u;
            if (sx < 0 || sx >= tex->width || sy < 0 || sy >= tex->height) continue;
            index = tex->indices[sy * tex->width + sx];
        }
        if (!index) continue;
        return true;
    }
    return false;
}

typedef struct {
    const Texture *texture;
    int x, y, width, height, source_x, source_y, source_width, source_height, forward;
    unsigned iris_pressed;
} ForegroundSprite;

#define CAPTIVE_FOREGROUND_SPRITE_COUNT (CAPTIVE_VISIBLE_CELL_COUNT * 4 + 11)

/* Side ornaments are drawn after their wall panel and can extend beyond
 * its descriptor. Include their opaque pixels in the same foreground pass. */
static void foreground_side_ornament(const CaptiveViewWindow *window,
    const TextureAtlas *atlas, int range, int side, ForegroundSprite *sprites,
    int *count) {
    unsigned wall_set;
    if (!original_side_panel(window, range, side, &wall_set)) return;
    const MapCell *center = visible_cell_at(window, range, 0);
    const Texture *icons = gfx_get(&atlas->gfx, atlas->icon_sheet);
    if (!center || !icons || !icons->indices || !icons->pixels) return;
    int ornament = center->ornament[(window->facing + (side == 0 ? 3 : 1)) & 3];
    if (ornament <= ORNAMENT_NONE || ornament > ORNAMENT_PANEL ||
        icons->width < 320 || icons->height < 32) return;
    int x, y, width, height;
    side_ornament_bounds(range, side, &x, &y, &width, &height);
    sprites[(*count)++] = (ForegroundSprite){icons, x, y, width, height,
        (ornament - 1) * 32, 0, 32, 32, range - 1};
}

/* Match the source rectangles and transparency used by the viewport pass.
 * Nearer floor objects must also cover distant sprites. */
static int foreground_sprites(const CaptiveViewWindow *window, const TextureAtlas *atlas,
                               ForegroundSprite sprites[CAPTIVE_FOREGROUND_SPRITE_COUNT]) {
    if (!atlas) return 0;
    const Texture *doors = gfx_get(&atlas->gfx, atlas->door_sheet);
    const Texture *objects = gfx_get(&atlas->gfx, atlas->object_sheet);
    const Texture *icons = gfx_get(&atlas->gfx, atlas->icon_sheet);
    int count = 0;
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
        int forward = captive_visible_cell_positions[i].forward;
        int lateral = captive_visible_cell_positions[i].lateral;
        if (window->hidden[i] || forward < 1) continue;
        const MapCell *cell = &window->visible[i];
        CellType type = cell->type;
        /* Front controls are drawn over their wall panel. Their opaque
         * pixels must also cover any more distant creature sprite. */
        if ((type == CELL_WALL || captive_iris_is_locked(type)) &&
            icons && icons->indices && icons->pixels) {
            const MapCell *source = visible_cell_at(window, forward - 1, lateral);
            unsigned ornament = source ? source->ornament[window->facing] : ORNAMENT_NONE;
            if (ornament > ORNAMENT_NONE && ornament <= ORNAMENT_PANEL &&
                count < CAPTIVE_FOREGROUND_SPRITE_COUNT) {
                ForegroundSprite sprite = {.texture = icons, .forward = forward,
                    .source_x = ((int)ornament - 1) * 32, .source_y = 0,
                    .source_width = 32, .source_height = 32};
                front_ornament_bounds(forward, lateral, &sprite.x, &sprite.y,
                                      &sprite.width, &sprite.height);
                sprites[count++] = sprite;
            }
        }
        bool iris_open = captive_iris_is_open(type);
        bool iris = iris_open || captive_iris_is_locked(type);
        if ((iris || type == CELL_DOOR || type == CELL_DOOR_LOCKED) &&
            doors && doors->indices && doors->pixels &&
            doors->width >= 320 && doors->height >= 80) {
            ForegroundSprite sprite = {.texture = doors, .forward = forward,
                .source_x = iris ? (iris_open ? 256 : 128) : 0,
                .source_width = 64, .source_height = iris ? 64 : 80,
                .iris_pressed = iris && !iris_open ? captive_iris_pressed_mask(cell) : 0u};
            bool projected = iris
                ? projected_iris_bounds(forward, lateral, &sprite.x, &sprite.y,
                                        &sprite.width, &sprite.height)
                : projected_cell_bounds(forward, lateral, &sprite.x, &sprite.y,
                                        &sprite.width, &sprite.height);
            if (projected)
                sprites[count++] = sprite;
        }
        if (!objects || !objects->indices || !objects->pixels ||
            type == CELL_WALL || captive_iris_is_locked(type)) continue;
        const RangeParams *rp = &range_params[forward];
        int columns = forward >= 3 ? 5 : 3;
        int width = (rp->right_x - rp->left_x + 1) / columns;
        int left = rp->left_x + (lateral + columns / 2) * width;
        CellObjectProjection projected[2];
        int n = cell_object_projections(cell, rp, left, width, projected);
        for (int j = 0; j < n; ++j) {
            CellObjectProjection p = projected[j];
            int sx = (p.frame % OBJECT_COLS) * OBJECT_FRAME_W;
            int sy = (p.frame / OBJECT_COLS) * OBJECT_FRAME_H;
            if (sx + OBJECT_FRAME_W > objects->width ||
                sy + OBJECT_FRAME_H > objects->height) continue;
            sprites[count++] = (ForegroundSprite){objects, p.x, p.y, p.width, p.height,
                sx, sy, OBJECT_FRAME_W, OBJECT_FRAME_H, forward};
        }
    }
    /* The descriptor view also draws objects beneath the party. Their
     * opaque pixels cover more distant sprites just like other floor objects. */
    const MapCell *party_cell = visible_cell_at(window, 0, 0);
    const MapCell *front_cell = visible_cell_at(window, 1, 0);
    /* The floor ornament is drawn after the depth passes when the front
     * cell is open. Its opaque pixels also cover more distant sprites. */
    if (party_cell && (!front_cell || (front_cell->type != CELL_WALL &&
            !captive_iris_is_locked(front_cell->type))) && icons && icons->indices &&
        icons->pixels && count < CAPTIVE_FOREGROUND_SPRITE_COUNT) {
        unsigned ornament = party_cell->ornament[window->facing];
        if (ornament > ORNAMENT_NONE && ornament <= ORNAMENT_PANEL) {
            ForegroundSprite sprite = {.texture = icons, .forward = 0,
                .source_x = ((int)ornament - 1) * 32, .source_y = 0,
                .source_width = 32, .source_height = 32};
            party_floor_ornament_bounds(&sprite.x, &sprite.y, &sprite.width, &sprite.height);
            sprites[count++] = sprite;
        }
    }
    if (party_cell && objects && objects->indices && objects->pixels) {
        const RangeParams *rp = &range_params[0];
        int width = (rp->right_x - rp->left_x + 1) / 3;
        CellObjectProjection projected[2];
        int n = cell_object_projections(party_cell, rp, rp->left_x + width,
                                        width, projected);
        for (int j = 0; j < n && count < CAPTIVE_FOREGROUND_SPRITE_COUNT; ++j) {
            CellObjectProjection p = projected[j];
            int sx = (p.frame % OBJECT_COLS) * OBJECT_FRAME_W;
            int sy = (p.frame / OBJECT_COLS) * OBJECT_FRAME_H;
            if (sx + OBJECT_FRAME_W > objects->width ||
                sy + OBJECT_FRAME_H > objects->height) continue;
            sprites[count++] = (ForegroundSprite){objects, p.x, p.y, p.width, p.height,
                sx, sy, OBJECT_FRAME_W, OBJECT_FRAME_H, 0};
        }
    }
    for (int range = 0; range < 4; ++range)
        for (int side = 0; side < 2; ++side)
            foreground_side_ornament(window, atlas, range, side, sprites, &count);
    return count;
}

static bool foreground_sprite_covers(const ForegroundSprite *sprites, int count,
                                     int forward, int x, int y) {
    for (int i = 0; i < count; ++i) {
        const ForegroundSprite *s = &sprites[i];
        if (s->forward >= forward || x < s->x || y < s->y ||
            x >= s->x + s->width || y >= s->y + s->height) continue;
        int sx = s->source_x + (x - s->x) * s->source_width / s->width;
        int sy = s->source_y + (y - s->y) * s->source_height / s->height;
        if (s->iris_pressed && iris_corner_marked(sx - s->source_x,
                                                   sy - s->source_y, s->iris_pressed))
            return true;
        if (sx >= 0 && sx < s->texture->width && sy >= 0 && sy < s->texture->height &&
            s->texture->indices[(size_t)sy * s->texture->width + sx]) return true;
    }
    return false;
}

bool viewport_cell_feedback_position(const GameState *gs, uint16_t position, int *x, int *y) {
    if (!gs || !x || !y || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST) return false;
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    if (camera_x < 0 || camera_x >= MAP_WIDTH || camera_y < 0 || camera_y >= MAP_HEIGHT)
        return false;
    static const int fx[] = {0, 1, 0, -1}, fy[] = {-1, 0, 1, 0};
    static const int lx[] = {1, 0, -1, 0}, ly[] = {0, 1, 0, -1};
    int dx = (int)(position & 255u) - camera_x, dy = (int)(position >> 8u) - camera_y;
    int forward = dx * fx[gs->party_dir] + dy * fy[gs->party_dir];
    int lateral = dx * lx[gs->party_dir] + dy * ly[gs->party_dir];
    if (forward < 0 || forward > 4 || lateral < -2 || lateral > 2) return false;
    CaptiveViewWindow view;
    captive_view_window_build(gs, &view);
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
        if (captive_visible_cell_positions[i].forward != forward ||
            captive_visible_cell_positions[i].lateral != lateral || view.hidden[i]) continue;
        CellType type = view.visible[i].type;
        if (type == CELL_WALL || type == CELL_DOOR || type == CELL_DOOR_LOCKED || captive_iris_is_locked(type))
            return false;
        const RangeParams *rp = &range_params[forward];
        int columns = forward >= 3 ? 5 : 3;
        int width = (rp->right_x - rp->left_x + 1) / columns;
        *x = CAPTIVE_VIEWPORT_X + rp->left_x + (lateral + columns / 2) * width + width / 2;
        *y = CAPTIVE_VIEWPORT_Y + rp->top_y + rp->wall_height / 2;
        return true;
    }
    return false;
}

void viewport_render_creatures_at(const GameState *gs, const CreatureList *cl,
                             const TextureAtlas *atlas, uint32_t *framebuffer,
                             int fb_width, int fb_height, int camera_x, int camera_y,
                             bool original) {
    if (!gs || !cl || !framebuffer || fb_width <= 0 || fb_height <= 0 ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        camera_x < 0 || camera_x >= MAP_WIDTH || camera_y < 0 || camera_y >= MAP_HEIGHT)
        return;

    CaptiveViewWindow view_window;
    captive_view_window_build_at(gs, camera_x, camera_y, &view_window);
    ForegroundPanel panels[CAPTIVE_FOREGROUND_PANEL_COUNT];
    int panel_count = original ? foreground_panels(&view_window, atlas, panels) : 0;
    ForegroundSprite sprites[CAPTIVE_FOREGROUND_SPRITE_COUNT];
    int sprite_count = original ? foreground_sprites(&view_window, atlas, sprites) : 0;

    int vp_x = CAPTIVE_VIEWPORT_X;
    int vp_y = CAPTIVE_VIEWPORT_Y;

    int dx_table[] = {0, 1, 0, -1};
    int dy_table[] = {-1, 0, 1, 0};
    /* Positive lateral is the party's right, as in captive_view_window_build. */
    int lx_table[] = {1, 0, -1, 0};
    int ly_table[] = {0, 1, 0, -1};

    int safe_dir = (gs->party_dir >= DIR_NORTH && gs->party_dir <= DIR_WEST)
        ? gs->party_dir : DIR_NORTH;
    int fwd_dx = dx_table[safe_dir];
    int fwd_dy = dy_table[safe_dir];
    int lat_dx = lx_table[safe_dir];
    int lat_dy = ly_table[safe_dir];

    int creature_count = cl->num_creatures;
    if (creature_count < 0) creature_count = 0;
    if (creature_count > MAX_CREATURES) creature_count = MAX_CREATURES;
    /* Painter's order matters when projected sprites overlap.  Captive's
     * original panel compositor is back-to-front, so sort only the active
     * current-level creatures by forward distance before drawing them.  Keep
     * list order for equal depths to retain deterministic behaviour. */
    int render_order[MAX_CREATURES];
    int render_forward[MAX_CREATURES];
    int render_count = 0;
    for (int i = 0; i < creature_count; i++) {
        const Creature *c = &cl->creatures[i];
        if (!c->active || c->level != gs->current_level ||
            c->x < 0 || c->x >= MAP_WIDTH || c->y < 0 || c->y >= MAP_HEIGHT)
            continue;
        int rel_x = c->x - camera_x;
        int rel_y = c->y - camera_y;
        int forward = rel_x * fwd_dx + rel_y * fwd_dy;
        if (forward < 0 || forward > 4) continue;
        int insert = render_count++;
        while (insert > 0 && render_forward[insert - 1] < forward) {
            render_order[insert] = render_order[insert - 1];
            render_forward[insert] = render_forward[insert - 1];
            --insert;
        }
        render_order[insert] = i;
        render_forward[insert] = forward;
    }

    for (int order = 0; order < render_count; order++) {
        const Creature *c = &cl->creatures[render_order[order]];
        if (!c->active || c->level != gs->current_level) continue;
        if (c->x < 0 || c->x >= MAP_WIDTH || c->y < 0 || c->y >= MAP_HEIGHT)
            continue;

        int rel_x = c->x - camera_x;
        int rel_y = c->y - camera_y;
        int forward = rel_x * fwd_dx + rel_y * fwd_dy;
        int lateral = rel_x * lat_dx + rel_y * lat_dy;

        if (forward < 0 || forward > 4) continue;
        if (lateral < -2 || lateral > 2) continue;

        int visible_index = -1;
        for (int vi = 0; vi < CAPTIVE_VISIBLE_CELL_COUNT; vi++) {
            if (captive_visible_cell_positions[vi].forward == forward &&
                captive_visible_cell_positions[vi].lateral == lateral) {
                visible_index = vi;
                break;
            }
        }
        if (visible_index < 0 || view_window.hidden[visible_index]) continue;
        CellType visible_type = view_window.visible[visible_index].type;
        if (visible_type == CELL_WALL || visible_type == CELL_DOOR ||
            visible_type == CELL_DOOR_LOCKED || captive_iris_is_locked(visible_type))
            continue;

        const RangeParams *rp = &range_params[forward];
        int total_w = rp->right_x - rp->left_x + 1;
        int cells_at_range = (forward >= 3) ? 5 : 3;
        int cell_w = total_w / cells_at_range;
        int center_offset = lateral + cells_at_range / 2;
        int cell_cx = rp->left_x + center_offset * cell_w + cell_w / 2;

        int sprite_w = cell_w / 2;
        int sprite_h = rp->wall_height / 2;
        int sx = cell_cx - sprite_w / 2;
        int sy = rp->top_y + rp->wall_height - sprite_h;

        /* ReDMCSB/CAPPO disassembly: DS:0xA16E stores a graphic_id per
         * creature type.  The enum value is not the source-sheet selector;
         * types 7..24 deliberately reuse ALIEN2-5 resources. */
        int alien_idx = creature_sprite_sheet_index(c->type);
        int sheet = (atlas && alien_idx >= 0 && alien_idx < 6)
            ? atlas->alien_sheets[alien_idx] : -1;

        if (sheet >= 0) {
            /* CAPPO DS:0xA16E stores the animation frame as the second byte
             * after graphic_id. The old path always used frame zero, so
             * several creature types displayed the wrong pose. */
            int frame_x = 0, frame_y = 0;
            int frame_index = creature_sprite_frame_index(c->type);
            if (!creature_sprite_frame_origin(frame_index, &frame_x, &frame_y))
                continue;
            for (int py = 0; py < sprite_h; py++) {
                int src_y = frame_y + py * CREATURE_FRAME_H / sprite_h;
                for (int px = 0; px < sprite_w; px++) {
                    if (foreground_panel_covers(panels, panel_count, forward,
                                                sx + px, sy + py) ||
                        foreground_sprite_covers(sprites, sprite_count, forward,
                                                 sx + px, sy + py)) continue;
                    int src_x = frame_x + px * CREATURE_FRAME_W / sprite_w;
                    uint32_t pixel = sample_sheet(atlas, sheet, src_x, src_y);
                    if (sample_sheet_index(atlas, sheet, src_x, src_y) == 0)
                        continue;
                    put_pixel_vp(framebuffer, fb_width, fb_height,
                                 vp_x + sx + px, vp_y + sy + py, pixel);
                }
            }
        }
        /* No fallback: the atlas is an all-or-nothing hash-verified contract,
           so a creature is drawn from its original sheet or not at all.  The
           previous procedural body/head/eye rectangles invented sprite data
           the game data already provides. */
    }
}

void viewport_render_creatures(const GameState *gs, const CreatureList *cl,
                               const TextureAtlas *atlas,
                               uint32_t *framebuffer, int fb_width, int fb_height) {
    if (gs) viewport_render_creatures_at(gs, cl, atlas, framebuffer, fb_width, fb_height,
                                         gs->party_x, gs->party_y, false);
}

void viewport_render_creatures_original(const GameState *gs, const CreatureList *cl,
                                        const TextureAtlas *atlas,
                                        uint32_t *framebuffer, int fb_width, int fb_height) {
    if (gs) viewport_render_creatures_at(gs, cl, atlas, framebuffer, fb_width, fb_height,
                                         gs->party_x, gs->party_y, true);
}
