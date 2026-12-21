#include "custom_features.h"
#include "game_state.h"
#include <math.h>
#include <string.h>

static uint32_t alpha_blend(uint32_t bg, uint32_t fg, float opacity) {
    uint8_t fr = (fg >> 16) & 0xFF;
    uint8_t fg_ = (fg >> 8) & 0xFF;
    uint8_t fb = fg & 0xFF;
    uint8_t br = (bg >> 16) & 0xFF;
    uint8_t bg_ = (bg >> 8) & 0xFF;
    uint8_t bb = bg & 0xFF;
    uint8_t r = (uint8_t)(fr * opacity + br * (1.0f - opacity));
    uint8_t g = (uint8_t)(fg_ * opacity + bg_ * (1.0f - opacity));
    uint8_t b = (uint8_t)(fb * opacity + bb * (1.0f - opacity));
    return 0xFF000000 | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static uint32_t minimap_cell_color(CellType type) {
    CellType ct = type;
    if (ct >= CELL_IRIS_INVALID_1 && ct <= CELL_IRIS_INVALID_14)
        ct = CELL_IRIS_LOCKED_0;
    switch (ct) {
        case CELL_WALL:        return 0xFF404040;
        case CELL_FLOOR:       return 0xFF808080;
        case CELL_DOOR:        return 0xFF8B4513;
        case CELL_DOOR_LOCKED: return 0xFFFF4500;
        case CELL_IRIS_LOCKED_0:
        case CELL_IRIS_LOCKED_1:
        case CELL_IRIS_LOCKED_2:
        case CELL_IRIS_LOCKED_3: return 0xFF146B55;
        case CELL_IRIS_OPEN:     return 0xFF00CC88;
        case CELL_STAIRS_UP:   return 0xFF00FF00;
        case CELL_STAIRS_DOWN: return 0xFF00CC00;
        case CELL_SHOP:        return 0xFFFFD700;
        case CELL_TELEPORTER:  return 0xFF8A2BE2;
        case CELL_GENERATOR:   return 0xFFFF0000;
        case CELL_TERMINAL:    return 0xFF00BFFF;
        case CELL_ELEVATOR:    return 0xFF00FF88;
        case CELL_PRESSURE_PLATE: return 0xFF888844;
        case CELL_PIT:         return 0xFF330000;
        default:               return 0xFF101010;
    }
}

void minimap_render(uint32_t *fb, int fb_w, int fb_h,
                    const void *level_ptr, int party_x, int party_y,
                    int party_dir, const bool *visited,
                    const CustomFeatures *feat) {
    if (!feat || !feat->minimap || !fb || fb_w <= 0 || fb_h <= 0 || !level_ptr) return;

    const DungeonLevel *level = (const DungeonLevel *)level_ptr;
    int size = feat->minimap_size;
    if (size < 32) size = 32;
    if (size > 192) size = 192;
    float opacity = feat->minimap_opacity;
    if (!isfinite(opacity)) opacity = 0.5f;
    if (opacity < 0.1f) opacity = 0.1f;
    if (opacity > 1.0f) opacity = 1.0f;

    int map_x = fb_w - size - 4;
    int map_y = 4;

    int view_radius = size / 4;
    int cx = party_x;
    int cy = party_y;

    for (int py = 0; py < size; py++) {
        for (int px = 0; px < size; px++) {
            int mx = cx - view_radius + (px * view_radius * 2) / size;
            int my = cy - view_radius + (py * view_radius * 2) / size;

            uint32_t color = 0xFF101010;

            if (mx >= 0 && mx < MAP_WIDTH && my >= 0 && my < MAP_HEIGHT) {
                bool show = true;
                if (visited && level->level >= 0 && level->level < MAX_LEVELS) {
                    int idx = level->level * MAP_WIDTH * MAP_HEIGHT + my * MAP_WIDTH + mx;
                    show = visited[idx];
                }

                if (show) {
                    color = minimap_cell_color(level->cells[my][mx].type);
                }

                if (mx == party_x && my == party_y) {
                    color = 0xFFFFFFFF;
                }
            }

            int dx = map_x + px;
            int dy = map_y + py;
            if (dx >= 0 && dx < fb_w && dy >= 0 && dy < fb_h) {
                fb[dy * fb_w + dx] = alpha_blend(fb[dy * fb_w + dx], color, opacity);
            }
        }
    }

    // Draw direction indicator
    int arrow_cx = map_x + size / 2;
    int arrow_cy = map_y + size / 2;
    int arrow_len = 3;
    static const int dir_dx[] = {0, 1, 0, -1};
    static const int dir_dy[] = {-1, 0, 1, 0};
    int safe_dir = party_dir & 3;
    for (int i = 1; i <= arrow_len; i++) {
        int ax = arrow_cx + dir_dx[safe_dir] * i;
        int ay = arrow_cy + dir_dy[safe_dir] * i;
        if (ax >= 0 && ax < fb_w && ay >= 0 && ay < fb_h)
            fb[ay * fb_w + ax] = 0xFFFFFF00;
    }
}

/* Full-level map requested by the player's map toggle. The caller supplies
 * one level of discovery flags; a null pointer explicitly reveals the map. */
bool dungeon_map_cell_at(int width, int height, int canvas_x, int canvas_y,
                         int *map_x, int *map_y) {
    if (!map_x || !map_y || width < MAP_WIDTH + 4 || height < MAP_HEIGHT + 4)
        return false;
    int sx = (width - 4) / MAP_WIDTH, sy = (height - 4) / MAP_HEIGHT;
    int scale = sx < sy ? sx : sy;
    if (scale > 8) scale = 8;
    int left = (width - MAP_WIDTH * scale) / 2;
    int top = (height - MAP_HEIGHT * scale) / 2;
    if (canvas_x < left || canvas_y < top || canvas_x >= left + MAP_WIDTH * scale ||
        canvas_y >= top + MAP_HEIGHT * scale) return false;
    *map_x = (canvas_x - left) / scale;
    *map_y = (canvas_y - top) / scale;
    return true;
}

/* Mark the keyboard cursor without revealing the cell underneath it. */
void dungeon_map_cursor_render(uint32_t *fb, int width, int height, int map_x, int map_y) {
    if (!fb || width < MAP_WIDTH + 4 || height < MAP_HEIGHT + 4 ||
        map_x < 0 || map_x >= MAP_WIDTH || map_y < 0 || map_y >= MAP_HEIGHT) return;
    int sx = (width - 4) / MAP_WIDTH, sy = (height - 4) / MAP_HEIGHT;
    int scale = sx < sy ? sx : sy;
    if (scale > 8) scale = 8;
    int left = (width - MAP_WIDTH * scale) / 2 + map_x * scale;
    int top = (height - MAP_HEIGHT * scale) / 2 + map_y * scale;
    for (int i = 0; i < scale; ++i) {
        fb[(size_t)top * width + left + i] = 0xFFFFAA44u;
        fb[(size_t)(top + scale - 1) * width + left + i] = 0xFFFFAA44u;
        fb[(size_t)(top + i) * width + left] = 0xFFFFAA44u;
        fb[(size_t)(top + i) * width + left + scale - 1] = 0xFFFFAA44u;
    }
}

void dungeon_map_overlay_render(uint32_t *fb, int width, int height,
                                const DungeonLevel *level, int party_x, int party_y,
                                Direction direction, const bool *visited) {
    if (!fb || !level || width < MAP_WIDTH + 4 || height < MAP_HEIGHT + 4)
        return;
    int scale_x = (width - 4) / MAP_WIDTH;
    int scale_y = (height - 4) / MAP_HEIGHT;
    int scale = scale_x < scale_y ? scale_x : scale_y;
    if (scale > 8) scale = 8;
    int left = (width - MAP_WIDTH * scale) / 2;
    int top = (height - MAP_HEIGHT * scale) / 2;
    for (int y = -1; y <= MAP_HEIGHT * scale; ++y) {
        for (int x = -1; x <= MAP_WIDTH * scale; ++x) {
            uint32_t color = 0xFFCCCCCCu;
            if (x >= 0 && y >= 0 && x < MAP_WIDTH * scale && y < MAP_HEIGHT * scale) {
                int mx = x / scale, my = y / scale;
                color = !visited || visited[my * MAP_WIDTH + mx]
                    ? minimap_cell_color(level->cells[my][mx].type) : 0xFF101010u;
                if (mx == party_x && my == party_y) color = 0xFFFFFFFFu;
            }
            fb[(size_t)(top + y) * (size_t)width + (size_t)(left + x)] = color;
        }
    }
    if (party_x < 0 || party_x >= MAP_WIDTH || party_y < 0 || party_y >= MAP_HEIGHT ||
        direction < DIR_NORTH || direction > DIR_WEST) return;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int cx = left + party_x * scale + (scale - 1) / 2;
    int cy = top + party_y * scale + (scale - 1) / 2;
    int distance = (scale - 1) / 2;
    for (int i = 0; i <= distance; ++i)
        fb[(size_t)(cy + dy[direction] * i) * (size_t)width +
           (size_t)(cx + dx[direction] * i)] = 0xFFFFFF00u;
}

void dungeon_map_route_render(uint32_t *fb, int width, int height,
                              const bool route[MAP_HEIGHT][MAP_WIDTH],
                              int party_x, int party_y, int target_x, int target_y) {
    if (!fb || !route || width < MAP_WIDTH + 4 || height < MAP_HEIGHT + 4) return;
    int sx = (width - 4) / MAP_WIDTH, sy = (height - 4) / MAP_HEIGHT;
    int scale = sx < sy ? sx : sy;
    if (scale > 8) scale = 8;
    int left = (width - MAP_WIDTH * scale) / 2;
    int top = (height - MAP_HEIGHT * scale) / 2;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            if (!route[y][x] || (x == party_x && y == party_y)) continue;
            int cx = left + x * scale + (scale - 1) / 2;
            int cy = top + y * scale + (scale - 1) / 2;
            fb[(size_t)cy * (size_t)width + (size_t)cx] = 0xFF00FFFFu;
        }
    if (target_x >= 0 && target_x < MAP_WIDTH && target_y >= 0 && target_y < MAP_HEIGHT) {
        int cx = left + target_x * scale + (scale - 1) / 2;
        int cy = top + target_y * scale + (scale - 1) / 2;
        fb[(size_t)cy * (size_t)width + (size_t)cx] = 0xFFFFFF00u;
    }
}
