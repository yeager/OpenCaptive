#include "liberation_city_nav.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const int dir_dx[4] = { 0, 1, 0, -1 };
static const int dir_dy[4] = { -1, 0, 1, 0 };
static const float dir_yaw[4] = { 0, (float)(M_PI * 0.5), (float)M_PI, (float)(M_PI * 1.5) };

void city_nav_init(CityNavState *nav, int start_x, int start_y, CityDirection dir) {
    if (!nav) return;
    if (dir < CITY_DIR_NORTH || dir > CITY_DIR_WEST) dir = CITY_DIR_NORTH;
    if (start_x < 0) start_x = 0;
    if (start_x >= CITYGRID_WIDTH) start_x = CITYGRID_WIDTH - 1;
    if (start_y < 0) start_y = 0;
    if (start_y >= CITYGRID_HEIGHT) start_y = CITYGRID_HEIGHT - 1;
    memset(nav, 0, sizeof(*nav));
    nav->cell_x = start_x;
    nav->cell_y = start_y;
    nav->facing = dir;
    nav->smooth_x = start_x * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
    nav->smooth_y = start_y * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
    nav->smooth_yaw = dir_yaw[dir];
}

bool city_nav_teleport(CityNavState *nav, int x, int y) {
    if (!nav || x < 0 || x >= CITYGRID_WIDTH ||
        y < 0 || y >= CITYGRID_HEIGHT) return false;
    nav->cell_x = x;
    nav->cell_y = y;
    nav->moving = false;
    nav->move_progress = 0.0f;
    nav->move_dx = 0;
    nav->move_dy = 0;
    nav->smooth_x = x * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
    nav->smooth_y = y * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
    return true;
}

uint8_t city_nav_get_cell(const CityGridState *grid, int x, int y) {
    if (!grid || x < 0 || x >= CITYGRID_WIDTH || y < 0 || y >= CITYGRID_HEIGHT)
        return CITYGRID_BORDER;
    return grid->cells[y * CITYGRID_WIDTH + x];
}

/* Streets, pavements and open ground, with whatever small thing stands on
 * them. An arch or a bridge spans a street that can be walked. */
bool city_nav_is_road(const CityGridState *grid, int x, int y) {
    switch (city_nav_get_cell(grid, x, y)) {
        case CITYGRID_START: case CITYGRID_PHONE: case CITYGRID_LAMP:
        case CITYGRID_POST_BOX: case CITYGRID_OPEN: case CITYGRID_CORNER:
        case CITYGRID_ROAD: case CITYGRID_ARCH: case CITYGRID_BRIDGE:
            return true;
        default:
            return false;
    }
}

static bool is_railing(uint8_t cell) {
    return cell == CITYGRID_RAIL_A || cell == CITYGRID_RAIL_B ||
           cell == CITYGRID_RAIL_C || cell == CITYGRID_RAIL_AB ||
           cell == CITYGRID_RAIL_BC;
}

bool city_nav_is_wall(const CityGridState *grid, int x, int y) {
    return !city_nav_is_road(grid, x, y) &&
           !is_railing(city_nav_get_cell(grid, x, y));
}

static bool is_door(const CityGridState *grid, int cell) {
    uint8_t kind = grid->cells[cell];
    return (kind == CITYGRID_PREMISES || kind == CITYGRID_HOUSE) &&
           (grid->details[cell] >> 2 & 3) == 1;
}

unsigned city_nav_door(const CityGridState *grid, int x, int y, CityDirection facing) {
    if (!grid || facing < CITY_DIR_NORTH || facing > CITY_DIR_WEST) return 0;
    x += dir_dx[facing];
    y += dir_dy[facing];
    if (x < 0 || x >= CITYGRID_WIDTH || y < 0 || y >= CITYGRID_HEIGHT) return 0;
    int cell = y * CITYGRID_WIDTH + x;
    /* The door looks back at the droids. */
    if (!is_door(grid, cell) || (grid->details[cell] & 3) != ((facing + 2) & 3)) return 0;
    return grid->owners[cell];
}

bool city_nav_find_door(const CityGridState *grid, unsigned address,
                        int *x, int *y, CityDirection *facing) {
    if (!grid || !address) return false;
    for (int cell = 0; cell < CITYGRID_CELLS; cell++) {
        if (!is_door(grid, cell) || grid->owners[cell] != address) continue;
        int d = grid->details[cell] & 3;
        *x = cell % CITYGRID_WIDTH + dir_dx[d];
        *y = cell / CITYGRID_WIDTH + dir_dy[d];
        *facing = (CityDirection)((d + 2) & 3);
        return city_nav_is_road(grid, *x, *y);
    }
    return false;
}

int city_nav_exit_side(const CityGridState *grid, int x, int y) {
    if (!grid || x < 0 || x >= CITYGRID_WIDTH || y < 0 || y >= CITYGRID_HEIGHT ||
        grid->cells[y * CITYGRID_WIDTH + x] != CITYGRID_BORDER ||
        !(grid->details[y * CITYGRID_WIDTH + x] >> 2)) return -1;
    return y == 0 ? 0 : x == CITYGRID_WIDTH - 1 ? 1 : y == CITYGRID_HEIGHT - 1 ? 2 :
           x == 0 ? 3 : -1;
}

bool city_nav_can_move_forward(const CityNavState *nav, const CityGridState *grid) {
    if (!nav || !grid || nav->facing < CITY_DIR_NORTH || nav->facing > CITY_DIR_WEST ||
        nav->moving || nav->cell_x < 0 || nav->cell_x >= CITYGRID_WIDTH ||
        nav->cell_y < 0 || nav->cell_y >= CITYGRID_HEIGHT) return false;
    int nx = nav->cell_x + dir_dx[nav->facing];
    int ny = nav->cell_y + dir_dy[nav->facing];
    return city_nav_is_road(grid, nx, ny);
}

bool city_nav_can_move_backward(const CityNavState *nav, const CityGridState *grid) {
    if (!nav || !grid || nav->facing < CITY_DIR_NORTH || nav->facing > CITY_DIR_WEST ||
        nav->moving || nav->cell_x < 0 || nav->cell_x >= CITYGRID_WIDTH ||
        nav->cell_y < 0 || nav->cell_y >= CITYGRID_HEIGHT) return false;
    int back = (nav->facing + 2) & 3;
    int nx = nav->cell_x + dir_dx[back];
    int ny = nav->cell_y + dir_dy[back];
    return city_nav_is_road(grid, nx, ny);
}

void city_nav_move_forward(CityNavState *nav, const CityGridState *grid) {
    if (!city_nav_can_move_forward(nav, grid)) return;
    nav->moving = true;
    nav->move_progress = 0;
    nav->move_dx = dir_dx[nav->facing];
    nav->move_dy = dir_dy[nav->facing];
}

void city_nav_move_backward(CityNavState *nav, const CityGridState *grid) {
    if (!city_nav_can_move_backward(nav, grid)) return;
    int back = (nav->facing + 2) & 3;
    nav->moving = true;
    nav->move_progress = 0;
    nav->move_dx = dir_dx[back];
    nav->move_dy = dir_dy[back];
}

void city_nav_turn_left(CityNavState *nav) {
    if (!nav || nav->facing < CITY_DIR_NORTH || nav->facing > CITY_DIR_WEST || nav->moving) return;
    nav->facing = (CityDirection)((nav->facing + 3) & 3);
    nav->smooth_yaw = dir_yaw[nav->facing];
}

void city_nav_turn_right(CityNavState *nav) {
    if (!nav || nav->facing < CITY_DIR_NORTH || nav->facing > CITY_DIR_WEST || nav->moving) return;
    nav->facing = (CityDirection)((nav->facing + 1) & 3);
    nav->smooth_yaw = dir_yaw[nav->facing];
}

void city_nav_turn_around(CityNavState *nav) {
    if (!nav || nav->facing < CITY_DIR_NORTH || nav->facing > CITY_DIR_WEST || nav->moving) return;
    nav->facing = (CityDirection)((nav->facing + 2) & 3);
    nav->smooth_yaw = dir_yaw[nav->facing];
}

void city_nav_update(CityNavState *nav, float dt) {
    if (!nav || !nav->moving || !isfinite(dt) || dt < 0.0f) return;
    if (nav->cell_x < 0 || nav->cell_x >= CITYGRID_WIDTH ||
        nav->cell_y < 0 || nav->cell_y >= CITYGRID_HEIGHT ||
        nav->move_dx < -1 || nav->move_dx > 1 ||
        nav->move_dy < -1 || nav->move_dy > 1 ||
        (nav->move_dx != 0 && nav->move_dy != 0) ||
        (nav->move_dx == 0 && nav->move_dy == 0) ||
        !isfinite(nav->move_progress) || nav->move_progress < 0.0f ||
        nav->move_progress > 1.0f) {
        if (nav) nav->moving = false;
        nav->move_progress = 0.0f;
        return;
    }

    nav->move_progress += dt * 4.0f;
    if (nav->move_progress >= 1.0f) {
        int next_x = nav->cell_x + nav->move_dx;
        int next_y = nav->cell_y + nav->move_dy;
        if (next_x < 0 || next_x >= CITYGRID_WIDTH ||
            next_y < 0 || next_y >= CITYGRID_HEIGHT) {
            nav->moving = false;
            nav->move_progress = 0;
            nav->smooth_x = nav->cell_x * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
            nav->smooth_y = nav->cell_y * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
            return;
        }
        nav->cell_x = next_x;
        nav->cell_y = next_y;
        nav->smooth_x = nav->cell_x * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
        nav->smooth_y = nav->cell_y * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
        nav->moving = false;
        nav->move_progress = 0;
    } else {
        float base_x = nav->cell_x * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
        float base_y = nav->cell_y * CITY_CELL_SIZE + CITY_CELL_SIZE * 0.5f;
        nav->smooth_x = base_x + nav->move_dx * CITY_CELL_SIZE * nav->move_progress;
        nav->smooth_y = base_y + nav->move_dy * CITY_CELL_SIZE * nav->move_progress;
    }
}

/* Colours for the plain city view; the droids tell a building's trade by its
 * walls. */
enum {
    C_ROAD, C_PAVEMENT, C_OPEN, C_START, C_DOOR, C_WINDOW, C_RAIL, C_LAMP,
    C_LIGHT, C_PHONE, C_POST_BOX, C_BORDER, C_ROOF, C_GANG, C_POLICE, C_PERSON,
    C_WALL /* eight trades, four shades each */
};
const uint32_t city_nav_palette[CITY_NAV_COLORS] = {
    0xFF3A3A40, 0xFF6E6E72, 0xFF4C5A3C, 0xFF8A7A20, 0xFF241810, 0xFF9CC4D8,
    0xFF30363C, 0xFF505860, 0xFFF0E090, 0xFFC02020, 0xFFA01818, 0xFF505058,
    0xFF2C2C34, 0xFFC04020, 0xFF2050C0, 0xFFC0A070,
    0xFF7A7068, 0xFF6C625A, 0xFF5E564E, 0xFF504842, /* records, police, library */
    0xFF5A6E94, 0xFF4E6084, 0xFF425274, 0xFF364464,
    0xFF8A8060, 0xFF7A7054, 0xFF6A6248, 0xFF5A523C,
    0xFF9A6C3C, 0xFF8A6034, 0xFF7A542C, 0xFF6A4824, /* shop */
    0xFF8C4A6A, 0xFF7C405C, 0xFF6C3650, 0xFF5C2C44, /* bar */
    0xFF5C8080, 0xFF507070, 0xFF446262, 0xFF385454, /* office */
    0xFF70706C, 0xFF60605C, 0xFF52524E, 0xFF444442, /* factory */
    0xFF96644C, 0xFF865842, 0xFF764C38, 0xFF66402E, /* home */
};

/* The grid's y axis grows towards the south, while the 3D view looks along
 * +z at yaw zero, which is north. Everything handed to lib3d therefore uses
 * z = -y. */
static X3gVertex city_vertex(float x, float height, float grid_y) {
    X3gVertex v = { (int16_t)x, (int16_t)height, (int16_t)-grid_y, 0, {0,0,0,0} };
    return v;
}

static void draw_quad(Lib3dState *render, const X3gVertex v[4], unsigned color) {
    X3gVertex verts[4] = { v[0], v[1], v[2], v[3] };
    X3gPolygon poly = { 0 };
    poly.vertex_count = 4;
    for (unsigned i = 0; i < 4; i++) poly.vertex_indices[i] = (uint8_t)i;
    poly.color = (uint16_t)color;
    X3gObject obj = { 0 };
    obj.vertices = verts;
    obj.vertex_count = 4;
    obj.parsed_polys = &poly;
    obj.polygon_count = 1;
    lib3d_render_object(render, &obj, 0, 0, 0, render->palette, render->pal_size);
}

static void draw_flat(Lib3dState *render, float x0, float y0, float x1, float y1,
                      float height, unsigned color) {
    draw_quad(render, (X3gVertex[4]){
        city_vertex(x0, height, y0), city_vertex(x1, height, y0),
        city_vertex(x1, height, y1), city_vertex(x0, height, y1) }, color);
}

static void draw_wall(Lib3dState *render, float x0, float y0, float x1, float y1,
                      float bottom, float top, unsigned color) {
    draw_quad(render, (X3gVertex[4]){
        city_vertex(x0, bottom, y0), city_vertex(x1, bottom, y1),
        city_vertex(x1, top, y1), city_vertex(x0, top, y0) }, color);
}

static void draw_box(Lib3dState *render, float cx, float cy, float half,
                     float bottom, float top, unsigned color) {
    draw_wall(render, cx - half, cy - half, cx + half, cy - half, bottom, top, color);
    draw_wall(render, cx + half, cy - half, cx + half, cy + half, bottom, top, color);
    draw_wall(render, cx + half, cy + half, cx - half, cy + half, bottom, top, color);
    draw_wall(render, cx - half, cy + half, cx - half, cy - half, bottom, top, color);
}

/* The part of a cell's side between two fractions, moved out of the wall. */
static void draw_on_side(Lib3dState *render, float wx, float wy, int side,
                         float from, float to, float bottom, float top,
                         float out, unsigned color) {
    const float s = CITY_CELL_SIZE;
    switch (side) {
        case 0: draw_wall(render, wx + s * from, wy - out, wx + s * to, wy - out, bottom, top, color); break;
        case 1: draw_wall(render, wx + s + out, wy + s * from, wx + s + out, wy + s * to, bottom, top, color); break;
        case 2: draw_wall(render, wx + s * from, wy + s + out, wx + s * to, wy + s + out, bottom, top, color); break;
        default: draw_wall(render, wx - out, wy + s * from, wx - out, wy + s * to, bottom, top, color); break;
    }
}

static void draw_building(Lib3dState *render, const CityGridState *grid, int x, int y) {
    int cell = y * CITYGRID_WIDTH + x;
    uint8_t kind = grid->cells[cell];
    float wx = x * CITY_CELL_SIZE, wy = y * CITY_CELL_SIZE;
    bool house = kind == CITYGRID_HOUSE, premises = kind == CITYGRID_PREMISES;
    unsigned trade = house ? 7 : 0;
    if ((premises || house) && grid->owners[cell] &&
        grid->owners[cell] <= CITYGRID_MAX_ADDRESSES) {
        trade = grid->addresses[grid->owners[cell] - 1].trade & 15;
        trade = trade & 8 ? 1 + (~trade & 1) : trade & 7;
    }
    float height = house ? CITY_WALL_HEIGHT : CITY_WALL_HEIGHT * (1.5f + 0.5f * (trade % 3));
    if (!house && !premises) height = CITY_WALL_HEIGHT;
    for (int side = 0; side < 4; side++) {
        int nx = x + dir_dx[side], ny = y + dir_dy[side];
        if (city_nav_is_wall(grid, nx, ny)) continue;
        unsigned color = house || premises ? C_WALL + trade * 4 + (unsigned)side : C_BORDER;
        draw_on_side(render, wx, wy, side, 0, 1, 0, height, 0, color);
        if (!house && !premises) continue;
        if (is_door(grid, cell) && (grid->details[cell] & 3) == side) {
            draw_on_side(render, wx, wy, side, 0.35f, 0.65f, 0, 88, 2, C_DOOR);
        } else {
            draw_on_side(render, wx, wy, side, 0.15f, 0.4f, 52, 92, 2, C_WINDOW);
            draw_on_side(render, wx, wy, side, 0.6f, 0.85f, 52, 92, 2, C_WINDOW);
        }
        if (height > CITY_WALL_HEIGHT * 1.4f)
            draw_on_side(render, wx, wy, side, 0.1f, 0.9f, 142, 172, 2, C_WINDOW);
    }
}

static void draw_ground(Lib3dState *render, uint8_t kind, int x, int y) {
    float wx = x * CITY_CELL_SIZE, wy = y * CITY_CELL_SIZE;
    float cx = wx + CITY_CELL_SIZE / 2, cy = wy + CITY_CELL_SIZE / 2;
    bool street = kind == CITYGRID_ROAD || kind == CITYGRID_ARCH || kind == CITYGRID_BRIDGE;
    draw_flat(render, wx, wy, wx + CITY_CELL_SIZE, wy + CITY_CELL_SIZE, 0,
              street ? C_ROAD : kind == CITYGRID_START ? C_START :
              kind == CITYGRID_CORNER ? C_PAVEMENT : C_OPEN);
    switch (kind) {
        case CITYGRID_LAMP:
            draw_box(render, cx, cy, 4, 0, 110, C_LAMP);
            draw_box(render, cx, cy, 12, 110, 122, C_LIGHT);
            break;
        case CITYGRID_POST_BOX: draw_box(render, cx, cy, 12, 0, 44, C_POST_BOX); break;
        case CITYGRID_PHONE:
            draw_box(render, cx, cy, 20, 0, 84, C_PHONE);
            draw_box(render, cx, cy, 21, 36, 72, C_WINDOW);
            break;
        case CITYGRID_ARCH:
            draw_box(render, cx, cy, CITY_CELL_SIZE / 2, CITY_WALL_HEIGHT, CITY_WALL_HEIGHT * 1.5f, C_BORDER);
            draw_flat(render, wx, wy, wx + CITY_CELL_SIZE, wy + CITY_CELL_SIZE, CITY_WALL_HEIGHT, C_ROOF);
            break;
        case CITYGRID_BRIDGE:
            draw_box(render, cx, cy, CITY_CELL_SIZE / 2, CITY_WALL_HEIGHT, CITY_WALL_HEIGHT + 16, C_RAIL);
            break;
        default: break;
    }
}

static void draw_railing(Lib3dState *render, int x, int y) {
    float cx = x * CITY_CELL_SIZE + CITY_CELL_SIZE / 2, cy = y * CITY_CELL_SIZE + CITY_CELL_SIZE / 2;
    draw_box(render, cx, cy, 6, 0, 48, C_RAIL);
    draw_box(render, cx, cy, CITY_CELL_SIZE / 2, 40, 48, C_RAIL);
    draw_box(render, cx, cy, CITY_CELL_SIZE / 2, 16, 22, C_RAIL);
}

static void draw_person(Lib3dState *render, const CityGridPerson *p) {
    /* Someone in the droids' own cell would only fill the view. */
    float cx = (p->pos & 63) * CITY_CELL_SIZE + CITY_CELL_SIZE / 2;
    float cy = (p->pos >> 6 & 63) * CITY_CELL_SIZE + CITY_CELL_SIZE / 2;
    float up = (float)(p->pos >> 12) * 100;
    unsigned color = p->type == 0xA6 || p->type == 0xB3 ? C_GANG :
                     p->type == 0xB5 || p->type == 0xBA ? C_POLICE : C_PERSON;
    draw_box(render, cx, cy, 14, up, up + 48, color);
    draw_box(render, cx, cy, 8, up + 48, up + 66, C_PERSON);
}

void city_nav_render(const CityNavState *nav, const CityGridState *grid,
                     Lib3dState *render, const bool *person_gone,
                     const uint32_t *palette, unsigned pal_size) {
    if (!nav || !grid || !render || nav->cell_x < 0 ||
        nav->cell_x >= CITYGRID_WIDTH || nav->cell_y < 0 ||
        nav->cell_y >= CITYGRID_HEIGHT || !isfinite(nav->smooth_x) ||
        !isfinite(nav->smooth_y) || !isfinite(nav->smooth_yaw)) return;
    if (palette && pal_size > 0) {
        render->palette = palette;
        render->pal_size = pal_size;
    }
    lib3d_set_camera(render, nav->smooth_x, CITY_EYE_HEIGHT, -nav->smooth_y,
                     nav->smooth_yaw);
    lib3d_clear(render,
        render->sky_color ? render->sky_color : 0xFF4466AA,
        render->ground_color ? render->ground_color : 0xFF446644);

    /* Nothing behind the droids can be seen, which leaves room in the
     * polygon lists for a longer view ahead. */
    enum { AHEAD = 11, ASIDE = 9 };
    int d = nav->facing & 3, r = (d + 1) & 3;
    for (int ahead = -1; ahead <= AHEAD; ahead++) {
        for (int aside = -ASIDE; aside <= ASIDE; aside++) {
            if (aside > ahead + 2 || -aside > ahead + 2) continue;
            int x = nav->cell_x + dir_dx[d] * ahead + dir_dx[r] * aside;
            int y = nav->cell_y + dir_dy[d] * ahead + dir_dy[r] * aside;
            if (x < 0 || x >= CITYGRID_WIDTH || y < 0 || y >= CITYGRID_HEIGHT) continue;
            uint8_t kind = city_nav_get_cell(grid, x, y);
            if (city_nav_is_wall(grid, x, y)) {
                draw_building(render, grid, x, y);
            } else {
                draw_ground(render, kind, x, y);
                if (is_railing(kind)) draw_railing(render, x, y);
            }
        }
    }
    for (unsigned i = 0; i < grid->person_count && i < CITYGRID_MAX_PEOPLE; i++) {
        const CityGridPerson *p = &grid->people[i];
        if (person_gone && person_gone[i]) continue;
        int px = (p->pos & 63) - nav->cell_x, py = (p->pos >> 6 & 63) - nav->cell_y;
        int ahead = px * dir_dx[d] + py * dir_dy[d], aside = px * dir_dx[r] + py * dir_dy[r];
        if (ahead < 1 || ahead > AHEAD || aside > ASIDE || -aside > ASIDE) continue;
        draw_person(render, p);
    }
}
