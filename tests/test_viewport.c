#include "object_sprite.h"
#include "viewport.h"
#include "captive_iris.h"
#include "captive_cappo_descriptors.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static Texture test_texture;
static Texture roof_texture;
static Texture wall_set_texture;
static uint32_t *without_ornament;
static uint32_t *wall_less_panel;
static uint32_t *north_view;
static uint32_t *left_wall_from_neighbor;
static uint32_t *floor_ceiling_textures;
static uint32_t *depth_sorted;

const Texture *gfx_get(const GfxData *gfx, int id) {
    if (!gfx || id < 0 || id >= gfx->num_textures) return NULL;
    return &gfx->textures[id];
}
static bool viewport_changed(const uint32_t *framebuffer) {
    for (int y = CAPTIVE_VIEWPORT_Y;
         y < CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT; ++y) {
        for (int x = CAPTIVE_VIEWPORT_X;
             x < CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH; ++x) {
            if (framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] != 0xFF010203)
                return true;
        }
    }
    return false;
}

/* Synthetic load-module fixture. It contains no CAPPO records. */
static void load_test_descriptors(void) {
    const size_t offset = 0x212B0u;
    const size_t size = offset + CAPTIVE_CAPPO_DESCRIPTOR_COUNT * 8u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    module[offset] = 0x34u;
    module[offset + 1u] = 0x12u;
    module[offset + 4u] = 18u;
    module[offset + 5u] = 112u;
    module[offset + 6u] = 2u;
    module[offset + 7u] = 4u;
    /* A synthetic full-width foreground wall for depth-order tests. */
    module[offset + 4u * 8u + 4u] = 18u;
    module[offset + 4u * 8u + 5u] = 112u;
    module[offset + 2u * 8u + 4u] = 18u;
    module[offset + 2u * 8u + 5u] = 112u;
    module[offset + 16u * 8u + 4u] = 18u;
    module[offset + 16u * 8u + 5u] = 112u;
    module[offset + 14u * 8u + 4u] = 18u;
    module[offset + 14u * 8u + 5u] = 112u;
    module[offset + 18u * 8u + 4u] = 18u;
    module[offset + 18u * 8u + 5u] = 112u;
    module[size - 8u] = 0x78u;
    module[size - 7u] = 0x56u;
    assert(!captive_cappo_descriptors_load(module, size - 1u));
    assert(!captive_cappo_descriptors_ready());
    assert(captive_cappo_descriptors_load(module, size));
    free(module);
}

static void test_front_door_hit(void) {
    static GameState gs;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    gs.game_type = GAME_CAPTIVE;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    for (int dir = 0; dir < 4; ++dir) {
        gs.party_dir = (Direction)dir;
        MapCell *front = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
        front->type = CELL_DOOR;
        int hits = 0;
        for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
            for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
                bool hit = viewport_front_door_at(&gs, x, y);
                assert(hit == viewport_front_cell_at(x, y));
                hits += hit;
            }
        assert(hits > 0);
        front->type = CELL_DOOR_LOCKED;
        int locked_hits = 0;
        for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
            for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
                locked_hits += viewport_front_door_at(&gs, x, y);
        assert(locked_hits == hits);
        front->type = CELL_FLOOR;
        assert(!viewport_front_door_at(&gs, 100, 100));
    }
    assert(!viewport_front_door_at(NULL, 100, 100));
    assert(!viewport_front_cell_at(-1, -1));
    assert(!viewport_front_cell_at(CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT));
    gs.party_x = 0;
    gs.party_dir = DIR_WEST;
    assert(!viewport_front_door_at(&gs, 100, 100));
}

static void test_front_shop_hit(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (int dir = 0; dir < 4; ++dir) {
        gs.party_dir = (Direction)dir;
        MapCell *front = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
        front->type = CELL_SHOP;
        for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
            for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
                bool sign = x >= CAPTIVE_VIEWPORT_X + 63 && x < CAPTIVE_VIEWPORT_X + 81 &&
                            y >= CAPTIVE_VIEWPORT_Y + 13 && y < CAPTIVE_VIEWPORT_Y + 37;
                assert(viewport_front_shop_at(&gs, x, y) == sign);
            }
        gs.captive_runtime_active = true;
        gs.captive_runtime.camera_preview = true;
        gs.captive_runtime.camera_preview_direction = (uint8_t)dir;
        gs.captive_runtime.return_clock.phase = 4u;
        gs.captive_runtime.return_position = (12u << 8u) | 11u;
        assert(!viewport_front_shop_at(&gs, CAPTIVE_VIEWPORT_X + 72, CAPTIVE_VIEWPORT_Y + 20));
        gs.captive_runtime.camera_preview = false;
        front->type = CELL_FLOOR;
        assert(!viewport_front_shop_at(&gs, CAPTIVE_VIEWPORT_X + 72, CAPTIVE_VIEWPORT_Y + 20));
    }
    assert(!viewport_front_shop_at(NULL, 0, 0));
}

static void test_feedback_follows_preview_camera(void) {
    static GameState preview, normal;
    memset(&preview, 0, sizeof(preview));
    preview.game_type = GAME_CAPTIVE;
    preview.num_levels = 1;
    preview.party_x = preview.party_y = 10;
    preview.captive_runtime_active = true;
    preview.captive_runtime.camera_preview = true;
    preview.captive_runtime.return_clock.phase = 4u;
    preview.captive_runtime.return_position = (12u << 8u) | 11u;
    for (int y = 6; y <= 16; ++y)
        for (int x = 6; x <= 16; ++x)
            preview.levels[0].cells[y][x].type = CELL_FLOOR;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    for (int dir = 0; dir < 4; ++dir) {
        preview.party_dir = (Direction)dir;
        preview.captive_runtime.camera_preview_direction = (uint8_t)dir;
        int cx, cy;
        captive_view_display_origin(&preview, &cx, &cy);
        assert(cx == 10 && cy == 12);
        normal = preview;
        normal.captive_runtime.camera_preview = false;
        normal.party_x = cx;
        normal.party_y = cy;
        uint16_t position = (uint16_t)(((cy + dy[dir]) << 8) | (cx + dx[dir]));
        int px, py, nx, ny;
        assert(viewport_cell_feedback_position(&normal, position, &nx, &ny));
        assert(viewport_cell_feedback_position(&preview, position, &px, &py));
        assert(px == nx && py == ny);
    }
}

static void test_unaligned_descriptor_source(const TextureAtlas *atlas, uint32_t *framebuffer) {
    TextureAtlas test_atlas = *atlas;
    static uint8_t packed[PL5_FILE_SIZE];
    memset(packed, 0, sizeof(packed));
    const uint8_t group[] = {0x21, 0x42, 0x63, 0x84, 0xa5};
    const uint8_t expected[] = {1, 2, 9, 6, 4, 17, 5, 22};
    memcpy(packed + 1, group, sizeof(group));
    packed[201] = 3;
    test_atlas.gfx.textures[0].packed = packed;
    CaptiveDosDescriptor saved = captive_cappo_descriptors[0];
    captive_cappo_descriptors[0] = (CaptiveDosDescriptor){
        .source_offset = 1, .width_bytes = 1, .height = 2,
        .flags = CAPTIVE_DESC_FLAG_MIRROR_H | CAPTIVE_DESC_FLAG_MASK_ZERO,
        .source_bank = 0
    };
    CaptiveViewWindow window = {0};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) window.hidden[i] = true;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    size_t base = CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH + CAPTIVE_VIEWPORT_X;
    for (int x = 0; x < 8; ++x)
        assert(framebuffer[base + x] == pl5_default_palette[expected[7 - x]]);
    assert(framebuffer[base + CAPTIVE_ORIGINAL_WIDTH + 7] == pl5_default_palette[3]);
    assert(framebuffer[base + CAPTIVE_ORIGINAL_WIDTH] == 0u);
    captive_cappo_descriptors[0].flags |= CAPTIVE_DESC_FLAG_MIRROR_V;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(framebuffer[base + 7] == pl5_default_palette[3]);
    for (int x = 0; x < 8; ++x)
        assert(framebuffer[base + CAPTIVE_ORIGINAL_WIDTH + x] ==
               pl5_default_palette[expected[7 - x]]);
    captive_cappo_descriptors[0] = saved;
}

static void test_original_descriptor_depth_bands(const TextureAtlas *atlas,
                                                 uint32_t *framebuffer) {
    TextureAtlas test_atlas = *atlas;
    test_atlas.roof_sheet = 1;
    static CaptiveDosDescriptor saved[CAPTIVE_CAPPO_DESCRIPTOR_COUNT];
    static const int wall[] = {16, 10, 4, 44};
    static const int floor[] = {74, 68, 62, 54};
    memcpy(saved, captive_cappo_descriptors, sizeof(saved));
    memset(captive_cappo_descriptors, 0, sizeof(saved));
    captive_cappo_descriptors[0] = (CaptiveDosDescriptor){
        .width_bytes = 1, .height = 1, .source_bank = 4
    };
    CaptiveViewWindow empty = {0};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) empty.hidden[i] = true;
    viewport_render_original_descriptors(&empty, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH +
                       CAPTIVE_VIEWPORT_X] == atlas->gfx.textures[1].pixels[0]);
    for (int range = 1; range <= 4; ++range) {
        for (int kind = 0; kind < 2; ++kind) {
            memset(captive_cappo_descriptors, 0, sizeof(saved));
            int id = kind == 0 ? wall[range - 1] : floor[range - 1];
            captive_cappo_descriptors[id].width_bytes = 1;
            captive_cappo_descriptors[id].height = 1;
            captive_cappo_descriptors[id].source_bank = kind == 0 ? 0 : 4;
            CaptiveViewWindow window = {0};
            for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
                window.hidden[i] = true;
                if (captive_visible_cell_positions[i].forward == range &&
                    captive_visible_cell_positions[i].lateral == 0) {
                    window.hidden[i] = false;
                    window.visible[i].type = kind == 0 ? CELL_WALL : CELL_FLOOR;
                }
            }
            viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
            if (framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH + CAPTIVE_VIEWPORT_X] !=
                atlas->gfx.textures[kind == 0 ? 0 : 1].pixels[0])
                fprintf(stderr, "descriptor depth test range=%d kind=%d id=%d\n", range, kind, id);
            assert(framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH +
                               CAPTIVE_VIEWPORT_X] ==
                   atlas->gfx.textures[kind == 0 ? 0 : 1].pixels[0]);
        }
    }
    /* Each of the five far-row positions has its own front and floor panel. */
    for (int lateral = -2; lateral <= 2; ++lateral) {
        for (int floor_panel = 0; floor_panel <= 1; ++floor_panel) {
            memset(captive_cappo_descriptors, 0, sizeof(saved));
            int id = (floor_panel ? 50 : 40) + (lateral + 2) * 2;
            captive_cappo_descriptors[id].width_bytes = 1;
            captive_cappo_descriptors[id].height = 1;
            captive_cappo_descriptors[id].source_bank = floor_panel ? 4 : 0;
            CaptiveViewWindow window = {0};
            for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
                window.hidden[i] = true;
                if (captive_visible_cell_positions[i].forward == 4 &&
                    captive_visible_cell_positions[i].lateral == lateral) {
                    window.hidden[i] = false;
                    window.visible[i].type = floor_panel ? CELL_FLOOR : CELL_WALL;
                }
            }
            viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
            assert(framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH +
                               CAPTIVE_VIEWPORT_X] ==
                   atlas->gfx.textures[floor_panel ? 1 : 0].pixels[0]);
        }
    }
    static const int side_panel[4][2] = {{26, 34}, {24, 32}, {22, 30}, {20, 28}};
    test_atlas.wall_sheets[1] = 2;
    for (int range = 0; range < 4; ++range) {
        for (int side = 0; side < 2; ++side) {
            for (int facing = 0; facing < 4; ++facing) {
                memset(captive_cappo_descriptors, 0, sizeof(saved));
                CaptiveDosDescriptor *panel =
                    &captive_cappo_descriptors[side_panel[range][side]];
                panel->width_bytes = 1;
                panel->height = 1;
                CaptiveViewWindow window = {0};
                window.facing = (Direction)facing;
                for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
                    window.hidden[i] = true;
                    if (captive_visible_cell_positions[i].forward != range) continue;
                    int lateral = captive_visible_cell_positions[i].lateral;
                    if (lateral == 0) {
                        window.hidden[i] = false;
                        window.visible[i].type = CELL_FLOOR;
                    } else if (lateral == (side == 0 ? -1 : 1)) {
                        window.hidden[i] = false;
                        window.visible[i].type = CELL_WALL;
                        window.visible[i].wall_tex[(facing + (side == 0 ? 1 : 3)) & 3] = 1;
                    }
                }
                viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                assert(framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH +
                                   CAPTIVE_VIEWPORT_X] == atlas->gfx.textures[2].pixels[0]);
            }
        }
    }
    memcpy(captive_cappo_descriptors, saved, sizeof(saved));
}

static void test_original_draw_cell_order(const TextureAtlas *atlas, uint32_t *framebuffer) {
    const size_t descriptor_at = 0x212B0u;
    const size_t order_at = 0xE3F0u + CAPTIVE_DOS_DISPATCH_RECORD_OFFSET;
    size_t size = descriptor_at + CAPTIVE_CAPPO_DESCRIPTOR_COUNT * 8u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    /* Synthetic records visit each row right-to-left. */
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
        CaptiveViewCellPosition p = captive_visible_cell_positions[i];
        module[order_at + (size_t)i * 8u + 7u] =
            (uint8_t)((4 - p.forward) * 8 + 2 - p.lateral);
    }
    assert(captive_cappo_descriptors_load(module, size));
    free(module);
    CaptiveDosDispatchRecord record;
    assert(captive_cappo_dispatch_record(0, &record) && record.window_index == 4);
    assert(!captive_cappo_dispatch_record(CAPTIVE_DOS_DISPATCH_RECORD_COUNT, &record));
    captive_cappo_descriptors[50] = (CaptiveDosDescriptor){
        .width_bytes = 1, .height = 1, .source_bank = 0
    };
    captive_cappo_descriptors[58] = (CaptiveDosDescriptor){
        .width_bytes = 1, .height = 1, .source_bank = 4
    };
    CaptiveViewWindow window = {0};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) {
        CaptiveViewCellPosition p = captive_visible_cell_positions[i];
        window.hidden[i] = !(p.forward == 4 && (p.lateral == -2 || p.lateral == 2));
        window.visible[i].type = CELL_FLOOR;
    }
    TextureAtlas test_atlas = *atlas;
    test_atlas.roof_sheet = 1;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    size_t at = CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH + CAPTIVE_VIEWPORT_X;
    assert(framebuffer[at] == atlas->gfx.textures[0].pixels[0]);
    load_test_descriptors();
}

static void test_split_panel_depth(const TextureAtlas *atlas) {
    static GameState gs;
    static CreatureList actors;
    static uint32_t open_view[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    static uint32_t wall_view[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    TextureAtlas test_atlas = *atlas;
    memset(&gs, 0, sizeof(gs));
    memset(&actors, 0, sizeof(actors));
    gs.game_type = GAME_CAPTIVE;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    gs.party_dir = DIR_NORTH;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) gs.levels[0].cells[y][x].type = CELL_FLOOR;
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .active = true,
        .level = 0, .x = 10, .y = 8};
    for (int i = 0; i < 6; ++i) test_atlas.alien_sheets[i] = 0;
    for (int i = 0; i < 5; ++i) test_atlas.wall_sheets[i] = 0;
    CaptiveDosDescriptor saved = captive_cappo_descriptors[18];
    captive_cappo_descriptors[18] = (CaptiveDosDescriptor){
        .destination_offset = 25 * 160, .width_bytes = 18, .height = 64, .flags = 0x18
    };
    for (size_t i = 0; i < sizeof(open_view) / sizeof(open_view[0]); ++i)
        open_view[i] = wall_view[i] = 0xff010203u;
    viewport_render_creatures_original(&gs, &actors, &test_atlas, open_view,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    gs.levels[0].cells[9][11].type = CELL_WALL;
    viewport_render_creatures_original(&gs, &actors, &test_atlas, wall_view,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    unsigned covered = 0, visible = 0;
    for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
            size_t at = (size_t)y * CAPTIVE_ORIGINAL_WIDTH + x;
            if (open_view[at] == 0xff010203u) continue;
            bool panel = x >= CAPTIVE_VIEWPORT_X && x < CAPTIVE_VIEWPORT_X + 144 &&
                y >= CAPTIVE_VIEWPORT_Y + 25 && y < CAPTIVE_VIEWPORT_Y + 73;
            if (panel) {
                assert(wall_view[at] == 0xff010203u);
                ++covered;
            } else {
                assert(wall_view[at] == open_view[at]);
                ++visible;
            }
        }
    assert(covered && visible);
    captive_cappo_descriptors[18] = saved;
}

static void test_original_view_current_cell_objects(const TextureAtlas *atlas,
                                                      uint32_t *framebuffer) {
    TextureAtlas test_atlas = *atlas;
    test_atlas.object_sheet = 2; /* Synthetic green sheet. */
    CaptiveViewWindow window = {0};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) window.hidden[i] = true;
    window.hidden[17] = false; /* Party cell, range zero and center. */
    window.visible[17].type = CELL_FLOOR;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT *
           sizeof(*framebuffer));
    for (unsigned kind = 0u; kind < 2u; ++kind) {
        window.visible[17].type = kind ? CELL_PRESSURE_PLATE : CELL_FLOOR;
        window.visible[17].item_id = kind ? 0u : 1u;
        viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        int x = CAPTIVE_VIEWPORT_X + 72;
        int y = CAPTIVE_VIEWPORT_Y + 95;
        assert(framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] ==
               atlas->gfx.textures[2].pixels[0]);
        assert(depth_sorted[y * CAPTIVE_ORIGINAL_WIDTH + x] !=
               framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x]);
        assert(framebuffer[(CAPTIVE_VIEWPORT_Y + 70) * CAPTIVE_ORIGINAL_WIDTH + x] ==
               depth_sorted[(CAPTIVE_VIEWPORT_Y + 70) * CAPTIVE_ORIGINAL_WIDTH + x]);
    }
    /* Transparent source indices leave the underlying floor visible. */
    static uint8_t mask[320 * 200];
    memset(mask, 0, sizeof(mask));
    for (int y = 0; y < OBJECT_FRAME_H; ++y)
        for (int x = 0; x < OBJECT_FRAME_W / 2; ++x)
            mask[y * 320 + 8 * OBJECT_FRAME_W + x] = 1u;
    test_atlas.gfx.textures[2].indices = mask;
    window.visible[17].type = CELL_FLOOR;
    window.visible[17].item_id = 1u;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    int row = CAPTIVE_VIEWPORT_Y + 95;
    int left = CAPTIVE_VIEWPORT_X + 62, right = CAPTIVE_VIEWPORT_X + 82;
    assert(framebuffer[row * CAPTIVE_ORIGINAL_WIDTH + left] ==
           atlas->gfx.textures[2].pixels[0]);
    assert(framebuffer[row * CAPTIVE_ORIGINAL_WIDTH + right] ==
           depth_sorted[row * CAPTIVE_ORIGINAL_WIDTH + right]);
    window.hidden[17] = true;
    viewport_render_original_descriptors(&window, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT *
                  sizeof(*framebuffer)) == 0);
}

static void test_current_cell_object_occludes_distant_sprite(const TextureAtlas *atlas,
                                                              uint32_t *framebuffer) {
    TextureAtlas test_atlas = *atlas;
    test_atlas.object_sheet = 2;
    for (int i = 0; i < 6; ++i) test_atlas.alien_sheets[i] = 0;
    static GameState state;
    static CreatureList creatures;
    memset(&state, 0, sizeof(state));
    memset(&creatures, 0, sizeof(creatures));
    state.game_type = GAME_CAPTIVE;
    state.num_levels = 1;
    state.party_x = state.party_y = 10;
    state.party_dir = DIR_NORTH;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            state.levels[0].cells[y][x].type = CELL_FLOOR;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .active = true,
        .level = 0, .x = 10, .y = 9};
    size_t bytes = CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT * sizeof(*framebuffer);
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));
    memcpy(depth_sorted, framebuffer, bytes);
    state.levels[0].cells[10][10].item_id = 1u;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    bool covered = false;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i)
        if (depth_sorted[i] != 0xFF010203u && framebuffer[i] == 0xFF010203u) covered = true;
    assert(covered);
    static uint8_t transparent[320 * 200];
    test_atlas.gfx.textures[2].indices = transparent;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, bytes) == 0);
}

static void test_front_ornament_occludes_distant_sprite(const TextureAtlas *atlas,
                                                         uint32_t *framebuffer) {
    TextureAtlas test_atlas = *atlas;
    for (int i = 0; i < 5; ++i) test_atlas.wall_sheets[i] = -1;
    for (int i = 0; i < 6; ++i) test_atlas.alien_sheets[i] = 0;
    test_atlas.icon_sheet = 2;
    static uint8_t icon_indices[320 * 200];
    test_atlas.gfx.textures[2].indices = icon_indices;
    static GameState state;
    static CreatureList creatures;
    memset(&state, 0, sizeof(state));
    memset(&creatures, 0, sizeof(creatures));
    state.game_type = GAME_CAPTIVE;
    state.num_levels = 1;
    state.party_x = state.party_y = 10;
    state.party_dir = DIR_NORTH;
    creatures.num_creatures = 1;
    size_t bytes = CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT * sizeof(*framebuffer);
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            state.levels[0].cells[y][x] = (MapCell){.type = CELL_FLOOR};
    /* A left-hand wall control overlaps the projected sprite one row back. */
    state.levels[0].cells[9][9].type = CELL_WALL;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .active = true,
        .level = 0, .x = 9, .y = 8};
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));
    memcpy(depth_sorted, framebuffer, bytes);
    state.levels[0].cells[10][9].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, bytes) == 0);
    memset(icon_indices, 1, sizeof(icon_indices));
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    bool covered = false;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i)
        if (depth_sorted[i] != 0xFF010203u && framebuffer[i] == 0xFF010203u) covered = true;
    assert(covered);
    memset(icon_indices, 0, sizeof(icon_indices));

    /* A floor ornament in the party cell is drawn last when the front is
     * open. It must mask only opaque pixels of a sprite one cell ahead. */
    state.levels[0].cells[10][9].type = CELL_FLOOR;
    state.levels[0].cells[10][9].ornament[DIR_NORTH] = ORNAMENT_NONE;
    creatures.creatures[0].x = 10;
    creatures.creatures[0].y = 9;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, bytes);
    state.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, bytes) == 0);
    memset(icon_indices, 1, sizeof(icon_indices));
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i) framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&state, &creatures, &test_atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    covered = false;
    for (size_t i = 0; i < bytes / sizeof(*framebuffer); ++i)
        if (depth_sorted[i] != 0xFF010203u && framebuffer[i] == 0xFF010203u) covered = true;
    assert(covered);
    memset(icon_indices, 0, sizeof(icon_indices));
}

static void test_incomplete_viewport_sheets(const TextureAtlas *atlas,
                                             uint32_t *framebuffer) {
    TextureAtlas incomplete = *atlas;
    CaptiveDosDescriptor saved = captive_cappo_descriptors[0];
    captive_cappo_descriptors[0] = (CaptiveDosDescriptor){
        .width_bytes = 1, .height = 1, .source_bank = 4
    };
    incomplete.roof_sheet = 0;
    CaptiveViewWindow window = {0};
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i) window.hidden[i] = true;
    for (unsigned missing = 0; missing < 2; ++missing) {
        incomplete.gfx.textures[0] = atlas->gfx.textures[0];
        if (missing == 0) incomplete.gfx.textures[0].pixels = NULL;
        else incomplete.gfx.textures[0].indices = NULL;
        viewport_render_original_descriptors(&window, &incomplete, framebuffer,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        assert(framebuffer[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH +
                           CAPTIVE_VIEWPORT_X] == 0u);
        viewport_render(&window, &incomplete, framebuffer,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    }
    captive_cappo_descriptors[0] = saved;
}

static void test_adjacent_wall_controls(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (int facing = 0; facing < 4; ++facing) {
        gs.party_dir = (Direction)facing;
        for (int side = 0; side < 3; ++side) {
            int dir = (facing + (side == 1 ? 3 : side == 2 ? 1 : 0)) & 3;
            MapCell *wall = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
            wall->type = CELL_WALL;
            gs.levels[0].cells[10][10].ornament[dir] = ORNAMENT_BUTTON;
            int x = CAPTIVE_VIEWPORT_X + (side == 0 ? 72 : side == 1 ? 54 : 90);
            int y = CAPTIVE_VIEWPORT_Y + (side == 0 ? 50 : 45);
            int mx = -1, my = -1, face = -1;
            assert(viewport_wall_control_at(&gs, x, y, &mx, &my, &face));
            assert(mx == 10 && my == 10 && face == dir);
            gs.captive_runtime_active = true;
        gs.captive_runtime.camera_preview = true;
            gs.captive_runtime.camera_preview_direction = (uint8_t)facing;
            gs.captive_runtime.return_clock.phase = 4u;
            gs.captive_runtime.return_position = (12u << 8u) | 11u;
            assert(!viewport_wall_control_at(&gs, x, y, NULL, NULL, NULL));
            gs.captive_runtime.camera_preview = false;
            assert(viewport_wall_control_at(&gs, x, y, NULL, NULL, NULL));
            wall->type = CELL_FLOOR;
            assert(!viewport_wall_control_at(&gs, x, y, NULL, NULL, NULL));
            if (side == 0) {
                /* A forward control without a wall is drawn at the feet. */
                int floor_x = CAPTIVE_VIEWPORT_X + 64;
                int floor_y = CAPTIVE_VIEWPORT_Y + 87;
                assert(viewport_wall_control_at(&gs, floor_x, floor_y, &mx, &my, &face));
                assert(mx == 10 && my == 10 && face == dir);
                assert(viewport_wall_control_at(&gs, floor_x + 15, floor_y + 21,
                                                NULL, NULL, NULL));
                assert(!viewport_wall_control_at(&gs, floor_x + 16, floor_y,
                                                 NULL, NULL, NULL));
                assert(!viewport_wall_control_at(&gs, floor_x, floor_y - 1,
                                                 NULL, NULL, NULL));
                gs.levels[0].cells[10][10].ornament[dir] = ORNAMENT_PANEL;
                assert(viewport_wall_control_at(&gs, floor_x, floor_y, NULL, NULL, NULL));
                /* A locked iris has the same frontal ornament projection
                 * as a wall. It must not also expose a floor control. */
                wall->type = CELL_IRIS_LOCKED_0;
                assert(viewport_wall_control_at(&gs, x, y, &mx, &my, &face));
                assert(mx == 10 && my == 10 && face == dir);
                assert(!viewport_wall_control_at(&gs, floor_x, floor_y, NULL, NULL, NULL));
                wall->type = CELL_IRIS_OPEN;
                assert(!viewport_wall_control_at(&gs, x, y, NULL, NULL, NULL));
                assert(viewport_wall_control_at(&gs, floor_x, floor_y, NULL, NULL, NULL));
                wall->type = CELL_FLOOR;
            }
            gs.levels[0].cells[10][10].ornament[dir] = ORNAMENT_NONE;
        }
    }
    assert(!viewport_wall_control_at(NULL, 0, 0, NULL, NULL, NULL));
    assert(!viewport_wall_control_at(&gs, -1, -1, NULL, NULL, NULL));
}

static void test_captive_iris_panel_coordinates(void) {
    static const int bounds[4][4] = {
        {66, 76, 76, 85}, {130, 140, 76, 85},
        {66, 76, 139, 151}, {130, 140, 139, 151}
    };
    for (unsigned i = 0u; i < 4u; ++i) {
        int actual[4];
        assert(captive_iris_corner_bounds(i, actual));
        assert(!memcmp(actual, bounds[i], sizeof(actual)));
    }
    int unchanged[4] = {1, 2, 3, 4};
    assert(!captive_iris_corner_bounds(4u, unchanged));
    assert(unchanged[0] == 1 && unchanged[3] == 4);
    assert(!captive_iris_corner_bounds(0u, NULL));
    for (int y = -1; y <= 200; ++y) {
        for (int x = -1; x <= 320; ++x) {
            unsigned expected = 4u, actual = 9u;
            for (unsigned i = 0; i < 4u; ++i)
                if (x >= bounds[i][0] && x <= bounds[i][1] &&
                    y >= bounds[i][2] && y <= bounds[i][3]) expected = i;
            assert(captive_iris_corner_at(x, y, &actual) == (expected < 4u));
            assert(expected == 4u ? actual == 9u : actual == expected);
        }
    }
    assert(!captive_iris_corner_at(66, 76, NULL));

    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (int dir = 0; dir < 4; ++dir) {
        gs.party_dir = (Direction)dir;
        int x = 10 + dx[dir], y = 10 + dy[dir];
        MapCell *front = &gs.levels[0].cells[y][x];
        front->type = CELL_IRIS_LOCKED_0;
        /* An unindexed front iris still opens the panel's notice. */
        assert(viewport_iris_button_at(&gs, bounds[0][0], bounds[0][2],
                                       NULL, NULL, NULL));
        front->captive_iris_index = 9u;
        for (unsigned i = 0; i < 4u; ++i) {
            int hit_x, hit_y;
            unsigned corner;
            assert(viewport_iris_button_at(&gs, bounds[i][0], bounds[i][2],
                                           &hit_x, &hit_y, &corner));
            assert(hit_x == x && hit_y == y && corner == i);
        }
        assert(!viewport_iris_button_at(&gs, 100, 110, NULL, NULL, NULL));
        gs.captive_runtime_active = true;
        gs.captive_runtime.camera_preview = true;
        gs.captive_runtime.camera_preview_direction = (uint8_t)dir;
        gs.captive_runtime.return_clock.phase = 4u;
        gs.captive_runtime.return_position = (12u << 8u) | 11u;
        assert(!viewport_iris_button_at(&gs, bounds[0][0], bounds[0][2],
                                        NULL, NULL, NULL));
        gs.captive_runtime.camera_preview = false;
        front->type = CELL_FLOOR;
        front->captive_iris_index = 0u;
    }
}

int main(void) {
    test_feedback_follows_preview_camera();
    test_captive_iris_panel_coordinates();
    test_adjacent_wall_controls();
    test_front_door_hit();
    test_front_shop_hit();
    load_test_descriptors();
    TextureAtlas bank_atlas;
    memset(&bank_atlas, 0, sizeof(bank_atlas));
    bank_atlas.wall_sheets[0] = 10;
    bank_atlas.wall_sheets[3] = 13;
    bank_atlas.wall_sheets[4] = 14;
    bank_atlas.roof_sheet = 99;
    assert(viewport_descriptor_source_sheet(&bank_atlas, 0) == 10);
    assert(viewport_descriptor_source_sheet(&bank_atlas, 3) == 13);
    assert(viewport_descriptor_source_sheet(&bank_atlas, 4) == 99);
    assert(viewport_descriptor_source_sheet(&bank_atlas, 5) == -1);

    static uint32_t texture_pixels[320 * 200];
    static uint8_t texture_indices[320 * 200];
    static uint32_t roof_pixels[320 * 200];
    static uint8_t roof_indices[320 * 200];
    static uint32_t wall_set_pixels[320 * 200];
    static uint8_t wall_set_indices[320 * 200];
    static uint32_t framebuffer[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    static GameState gs;
    static CreatureList creatures;
    without_ornament = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*without_ornament));
    wall_less_panel = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*wall_less_panel));
    north_view = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*north_view));
    left_wall_from_neighbor = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*left_wall_from_neighbor));
    floor_ceiling_textures = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*floor_ceiling_textures));
    depth_sorted = calloc(CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT, sizeof(*depth_sorted));
    assert(without_ornament && wall_less_panel && north_view &&
           left_wall_from_neighbor && floor_ceiling_textures &&
           depth_sorted);
    for (size_t i = 0; i < sizeof(texture_pixels) / sizeof(texture_pixels[0]); i++)
        texture_pixels[i] = 0xFF101010;
    memset(texture_indices, 1, sizeof(texture_indices));
    for (size_t i = 0; i < sizeof(roof_pixels) / sizeof(roof_pixels[0]); i++) {
        roof_pixels[i] = 0xFF0000FF;
        roof_indices[i] = 3;
    }
    for (size_t i = 0; i < sizeof(wall_set_pixels) / sizeof(wall_set_pixels[0]); i++) {
        wall_set_pixels[i] = 0xFF00FF00;
        wall_set_indices[i] = 4;
    }
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            texture_pixels[y * 320 + x] = 0xFFFF0000;
            texture_indices[y * 320 + x] = 2;
        }
    }
    memset(&gs, 0, sizeof(gs));
    memset(&creatures, 0, sizeof(creatures));

    test_texture.pixels = texture_pixels;
    test_texture.indices = texture_indices;
    test_texture.width = 320;
    test_texture.height = 200;
    test_texture.loaded = true;
    roof_texture.pixels = roof_pixels;
    roof_texture.indices = roof_indices;
    roof_texture.width = 320;
    roof_texture.height = 200;
    roof_texture.loaded = true;
    wall_set_texture.pixels = wall_set_pixels;
    wall_set_texture.indices = wall_set_indices;
    wall_set_texture.width = 320;
    wall_set_texture.height = 200;
    wall_set_texture.loaded = true;

    TextureAtlas atlas;
    memset(&atlas, 0, sizeof(atlas));
    atlas.gfx.num_textures = 3;
    atlas.gfx.textures[0] = test_texture;
    atlas.gfx.textures[1] = roof_texture;
    atlas.gfx.textures[2] = wall_set_texture;
    atlas.loaded = true;
    for (int i = 0; i < 5; ++i) atlas.wall_sheets[i] = 0;
    atlas.roof_sheet = 0;
    atlas.door_sheet = 0;
    atlas.icon_sheet = 0;
    atlas.object_sheet = 0;
    for (int i = 0; i < 6; ++i) atlas.alien_sheets[i] = 0;

    /* A hidden floor cell cannot supply an ornament to a visible wall. */
    CaptiveViewWindow ornament_window = {0};
    ornament_window.facing = DIR_NORTH;
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i)
        ornament_window.hidden[i] = true;
    ornament_window.hidden[11] = false; /* two forward, center wall */
    ornament_window.visible[11].type = CELL_WALL;
    ornament_window.visible[14].type = CELL_FLOOR; /* one forward, center */
    viewport_render(&ornament_window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    ornament_window.visible[14].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    viewport_render(&ornament_window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) == 0);
    ornament_window.hidden[14] = false;
    viewport_render(&ornament_window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    ornament_window.visible[14].ornament[DIR_NORTH] = ORNAMENT_NONE;
    viewport_render(&ornament_window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);

    /* A distant iris must be covered by a nearer wall in both renderers.
     * The same fixture without the wall confirms the sprite was drawn. */
    CaptiveViewWindow depth_window;
    for (int y = 0; y < 64; ++y)
        for (int x = 128; x < 320; ++x)
            texture_pixels[y * 320 + x] = 0xFFFF00FFu;
    memset(&depth_window, 0, sizeof(depth_window));
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i)
        depth_window.hidden[i] = true;
    depth_window.hidden[11] = false; /* range 2, center */
    depth_window.visible[11].type = CELL_IRIS_LOCKED_0;
    for (int original = 0; original < 2; ++original) {
        depth_window.hidden[14] = true; /* range 1, center */
        for (int wall = 0; wall < 2; ++wall) {
            depth_window.hidden[14] = !wall;
            depth_window.visible[14].type = CELL_WALL;
            for (int sprite = 0; sprite < 2; ++sprite) {
                atlas.door_sheet = sprite ? 0 : -1;
                memset(framebuffer, 0, sizeof(framebuffer));
                if (original)
                    viewport_render_original_descriptors(&depth_window, &atlas,
                        framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                else
                    viewport_render(&depth_window, &atlas, framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                if (!sprite) memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
                else if (wall) assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) == 0);
                else assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
            }
        }
    }
    atlas.door_sheet = 0;
    /* The front panel is centered between its fixed corner controls. Both
     * renderers must use the same square bounds. */
    for (int y = 0; y < 64; ++y)
        for (int x = 128; x < 192; ++x)
            texture_pixels[y * 320 + x] = 0xFFEE00EEu;
    depth_window.hidden[11] = true;
    depth_window.hidden[14] = false;
    depth_window.visible[14].type = CELL_IRIS_LOCKED_0;
    for (int original = 0; original < 2; ++original) {
        if (original)
            viewport_render_original_descriptors(&depth_window, &atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        else
            viewport_render(&depth_window, &atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        assert(framebuffer[81 * CAPTIVE_ORIGINAL_WIDTH + 72] == 0xFFEE00EEu);
        assert(framebuffer[144 * CAPTIVE_ORIGINAL_WIDTH + 135] == 0xFFEE00EEu);
        assert(framebuffer[110 * CAPTIVE_ORIGINAL_WIDTH + 100] == 0xFFEE00EEu);
        assert(framebuffer[110 * CAPTIVE_ORIGINAL_WIDTH + 71] != 0xFFEE00EEu);
        depth_window.visible[14].type = CELL_IRIS_LOCKED_1;
        depth_window.visible[14].captive_iris_index = 1u;
        uint8_t sequence[4];
        assert(captive_iris_sequence_from_record(0u, sequence));
        int source_x = (sequence[0] & 1u) ? 191 : 128;
        int source_y = (sequence[0] & 2u) ? 63 : 0;
        uint8_t saved_index = texture_indices[source_y * 320 + source_x];
        texture_indices[source_y * 320 + source_x] = 0u;
        if (original)
            viewport_render_original_descriptors(&depth_window, &atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        else
            viewport_render(&depth_window, &atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        int corner_x = (sequence[0] & 1u) ? 135 : 72;
        int corner_y = (sequence[0] & 2u) ? 144 : 81;
        assert(framebuffer[corner_y * CAPTIVE_ORIGINAL_WIDTH + corner_x] == 0xff55ff88u);
        assert(framebuffer[110 * CAPTIVE_ORIGINAL_WIDTH + 100] == 0xFFEE00EEu);
        texture_indices[source_y * 320 + source_x] = saved_index;
        depth_window.visible[14].type = CELL_IRIS_LOCKED_0;
    }
    for (int y = 0; y < 64; ++y)
        for (int x = 128; x < 320; ++x)
            texture_pixels[y * 320 + x] = 0xFF101010u;

    gs.num_levels = 1;
    gs.current_level = 0;
    gs.party_x = 10;
    gs.party_y = 10;
    gs.party_dir = DIR_NORTH;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    gs.game_type = GAME_CAPTIVE;
    {
        static const int forward_x[4] = {0, 1, 0, -1};
        static const int forward_y[4] = {-1, 0, 1, 0};
        static const int right_x[4] = {1, 0, -1, 0};
        static const int right_y[4] = {0, 1, 0, -1};
        for (int direction = 0; direction < 4; ++direction) {
            gs.party_dir = (Direction)direction;
            int target_x = gs.party_x + 2 * forward_x[direction] +
                           right_x[direction];
            int target_y = gs.party_y + 2 * forward_y[direction] +
                           right_y[direction];
            gs.levels[0].cells[target_y][target_x].type = CELL_IRIS_LOCKED_0;
            /* The viewport corners lie outside this projected iris. */
            for (int corner = 0; corner < 4; ++corner) {
                int x = CAPTIVE_VIEWPORT_X + ((corner & 1) ? CAPTIVE_VIEWPORT_WIDTH - 1 : 0);
                int y = CAPTIVE_VIEWPORT_Y + ((corner & 2) ? CAPTIVE_VIEWPORT_HEIGHT - 1 : 0);
                assert(!viewport_iris_button_at(&gs, x, y, NULL, NULL, NULL));
            }
            for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
                for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
                    assert(!viewport_iris_button_at(&gs, x, y, NULL, NULL, NULL));
            gs.levels[0].cells[target_y][target_x].type = CELL_FLOOR;
        }
    }
    gs.party_dir = DIR_NORTH;
    /* Both open foreground and locked background iris controls project onto
     * this pixel. The foreground control is drawn last and must receive it. */
    gs.levels[0].cells[9][10].type = CELL_IRIS_OPEN;
    gs.levels[0].cells[8][10].type = CELL_IRIS_LOCKED_0;
    {
        int hit_x = -1, hit_y = -1;
        unsigned corner = 4u;
        assert(viewport_iris_button_at(&gs, 66, 76, &hit_x, &hit_y, &corner));
        assert(hit_x == 10 && hit_y == 9 && corner == 0u);
    }
    gs.levels[0].cells[9][10].type = CELL_FLOOR;
    gs.levels[0].cells[8][10].type = CELL_FLOOR;
    gs.levels[0].cells[9][10].type = CELL_WALL;
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;

    CaptiveViewWindow window;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));

    /* The live original-mode compositor must execute the recovered CAPPO
     * descriptor bands rather than the compatibility projection. */
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));

    /* The descriptor compositor must include visible cell sprites and
     * disregard hidden cells. Use a distinct synthetic sheet. */
    CaptiveViewWindow object_window = {0};
    object_window.facing = DIR_NORTH;
    for (int i = 0; i < CAPTIVE_VISIBLE_CELL_COUNT; ++i)
        object_window.hidden[i] = true;
    object_window.hidden[14] = false; /* one forward, center */
    object_window.visible[14].type = CELL_FLOOR;
    TextureAtlas object_atlas = atlas;
    object_atlas.object_sheet = 1;
    viewport_render_original_descriptors(&object_window, &object_atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    object_window.visible[14].type = CELL_STAIRS_UP;
    viewport_render_original_descriptors(&object_window, &object_atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    object_window.hidden[14] = true;
    viewport_render_original_descriptors(&object_window, &object_atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    object_window.visible[14].type = CELL_FLOOR;
    viewport_render_original_descriptors(&object_window, &object_atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) == 0);

    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    /* A door must be visible in the original descriptor renderer too. */
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[9][10].type = CELL_DOOR;
    captive_view_window_build(&gs, &window);
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    gs.levels[0].cells[9][10].type = CELL_WALL;
    captive_view_window_build(&gs, &window);
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);

    /* Native descriptor mode must show the control on the wall ahead too. */
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_NONE;
    captive_view_window_build(&gs, &window);
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    captive_view_window_build(&gs, &window);
    memset(framebuffer, 0, sizeof(framebuffer));
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);

    memcpy(without_ornament, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_NONE;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(without_ornament, framebuffer, sizeof(framebuffer)) != 0);

    /* Wall-less fallback controls are rendered on the floor surface. */
    gs.levels[0].cells[9][10].type = CELL_FLOOR;
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    captive_view_window_build(&gs, &window);
    memset(framebuffer, 0, sizeof(framebuffer));
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_NONE;
    captive_view_window_build(&gs, &window);
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_PANEL;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(wall_less_panel, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));
    gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_NONE;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(wall_less_panel, framebuffer, sizeof(framebuffer)) != 0);

    /* A locked iris uses the frontal ornament, without a duplicate at
     * the party's feet, in both rendering paths. */
    TextureAtlas iris_atlas = atlas;
    iris_atlas.icon_sheet = 2;
    MapCell neighborhood[3][3];
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) {
            neighborhood[y][x] = gs.levels[0].cells[9 + y][9 + x];
            gs.levels[0].cells[9 + y][9 + x].type = CELL_FLOOR;
        }
    gs.levels[0].cells[9][10].type = CELL_IRIS_LOCKED_0;
    for (int original = 0; original < 2; ++original) {
        gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_NONE;
        captive_view_window_build(&gs, &window);
        memset(framebuffer, 0, sizeof(framebuffer));
        if (original)
            viewport_render_original_descriptors(&window, &iris_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        else
            viewport_render(&window, &iris_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
        gs.levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
        captive_view_window_build(&gs, &window);
        memset(framebuffer, 0, sizeof(framebuffer));
        if (original)
            viewport_render_original_descriptors(&window, &iris_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        else
            viewport_render(&window, &iris_atlas, framebuffer,
                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
        for (int y = CAPTIVE_VIEWPORT_Y + 87; y < CAPTIVE_VIEWPORT_Y + 109; ++y)
            for (int x = CAPTIVE_VIEWPORT_X + 64; x < CAPTIVE_VIEWPORT_X + 80; ++x)
                assert(depth_sorted[y * CAPTIVE_ORIGINAL_WIDTH + x] ==
                       framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x]);
    }
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x)
            gs.levels[0].cells[9 + y][9 + x] = neighborhood[y][x];

    /* Directional wall textures must rotate with the player.  The fixture
     * uses a distinct source panel for each absolute map direction; a fixed
     * [0]/[1]/[3] lookup would render the same wall after turning. */
    static const uint32_t panel_colors[] = {
        0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFFFFFF00
    };
    for (int panel = 0; panel < 4; ++panel)
        for (int y = 0; y < 200; ++y)
            for (int x = panel * 80; x < (panel + 1) * 80; ++x)
                texture_pixels[y * 320 + x] = panel_colors[panel];
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    for (int d = 0; d < 4; ++d)
        gs.levels[0].cells[10][10].wall_tex[d] = (uint8_t)d;
    for (int d = 0; d < 4; ++d)
        gs.levels[0].cells[9][10].wall_tex[d] = (uint8_t)d;
    gs.levels[0].cells[9][10].type = CELL_WALL;
    gs.party_dir = DIR_NORTH;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(north_view, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));

    gs.party_dir = DIR_EAST;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(north_view, framebuffer, sizeof(framebuffer)) != 0);

    /* Side walls must use the neighboring wall cell's exposed face, not the
     * adjacent floor cell's default texture. */
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    gs.party_dir = DIR_NORTH;
    gs.levels[0].cells[10][9].type = CELL_WALL; /* left of the party */
    gs.levels[0].cells[10][9].wall_tex[DIR_EAST] = 1;
    gs.levels[0].cells[10][10].wall_tex[DIR_WEST] = 0;
    gs.levels[0].cells[10][10].ornament[DIR_WEST] = ORNAMENT_BUTTON;
    captive_view_window_build(&gs, &window);
    memset(framebuffer, 0, sizeof(framebuffer));
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[10][10].ornament[DIR_WEST] = ORNAMENT_NONE;
    captive_view_window_build(&gs, &window);
    viewport_render_original_descriptors(&window, &atlas, framebuffer,
                                         CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(left_wall_from_neighbor, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));
    gs.levels[0].cells[10][9].wall_tex[DIR_EAST] = 0;
    gs.levels[0].cells[10][10].wall_tex[DIR_WEST] = 1;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(left_wall_from_neighbor, framebuffer,
                  ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t))) != 0);

    /* Floor and ceiling texture selectors must affect their own source
     * regions.  They are serialized map data and must not be ignored by the
     * compatibility viewport. */
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
            gs.levels[0].cells[y][x].floor_tex = 0;
            gs.levels[0].cells[y][x].ceil_tex = 0;
        }
    gs.levels[0].cells[10][10].floor_tex = 1;
    gs.levels[0].cells[10][10].ceil_tex = 2;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(floor_ceiling_textures, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));
    gs.levels[0].cells[10][10].floor_tex = 0;
    gs.levels[0].cells[10][10].ceil_tex = 0;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(floor_ceiling_textures, framebuffer,
                  ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t))) != 0);

    /* Floor and ceiling strips use the recovered descriptor bank 4, which is
     * ROOFS.PL5, rather than the range-indexed wall sheets. */
    atlas.roof_sheet = 1;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(framebuffer[(CAPTIVE_VIEWPORT_Y + 98) * CAPTIVE_ORIGINAL_WIDTH +
                       CAPTIVE_VIEWPORT_X + 54] == 0xFF0000FF);
    atlas.roof_sheet = 0;

    /* Floor/ceiling projection must restart sampling at each cell's local
     * origin.  A viewport-relative source x made the left and center cells
     * below begin at different texture phases despite identical map data. */
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
            gs.levels[0].cells[y][x].floor_tex = 0;
            gs.levels[0].cells[y][x].ceil_tex = 0;
        }
    for (int x = 0; x < 80; ++x) {
        texture_pixels[168 * 320 + x] = 0xFF000000 | (uint32_t)x;
        texture_indices[168 * 320 + x] = 3;
    }
    gs.party_dir = DIR_NORTH;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    const int floor_strip_y = CAPTIVE_VIEWPORT_Y + 98;
    const uint32_t left_cell_first =
        framebuffer[floor_strip_y * CAPTIVE_ORIGINAL_WIDTH +
                    CAPTIVE_VIEWPORT_X + 18];
    const uint32_t center_cell_first =
        framebuffer[floor_strip_y * CAPTIVE_ORIGINAL_WIDTH +
                    CAPTIVE_VIEWPORT_X + 54];
    assert(left_cell_first == center_cell_first);

    /* wall_tex identifies the WALLA-WALLE source set. It must not be
     * replaced by the current depth range when drawing a wall. */
    atlas.wall_sheets[2] = 2;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
            for (int d = 0; d < 4; ++d)
                gs.levels[0].cells[y][x].wall_tex[d] = 2;
        }
    gs.levels[0].cells[9][10].type = CELL_WALL;
    captive_view_window_build(&gs, &window);
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render(&window, &atlas, framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    bool found_wall_set_color = false;
    for (int y = CAPTIVE_VIEWPORT_Y + 13;
         y < CAPTIVE_VIEWPORT_Y + 98 && !found_wall_set_color; ++y) {
        for (int x = CAPTIVE_VIEWPORT_X + 54;
             x < CAPTIVE_VIEWPORT_X + 90; ++x) {
            if (framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] == 0xFF00FF00) {
                found_wall_set_color = true;
                break;
            }
        }
    }
    assert(found_wall_set_color);
    for (int i = 0; i < 5; ++i) atlas.wall_sheets[i] = 0;

    gs.levels[0].cells[10][9].type = CELL_FLOOR;
    gs.levels[0].cells[9][10].type = CELL_WALL;
    gs.party_dir = DIR_NORTH;
    creatures.num_creatures = 1;
    creatures.creatures[0].type = CREATURE_ALIEN1;
    creatures.creatures[0].active = true;
    creatures.creatures[0].level = 0;
    creatures.creatures[0].x = 11;
    creatures.creatures[0].y = 10;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                              CAPTIVE_ORIGINAL_WIDTH,
                              CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));

    creatures.creatures[0].x = 10;
    creatures.creatures[0].y = 9; /* Wall directly ahead of the party. */
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                              CAPTIVE_ORIGINAL_WIDTH,
                              CAPTIVE_ORIGINAL_HEIGHT);
    assert(!viewport_changed(framebuffer));

    /* A visible lateral cell can still project behind a nearer wall panel.
     * The synthetic descriptor covers the sprite completely. */
    gs.levels[0].cells[9][10].type = CELL_FLOOR;
    gs.levels[0].cells[9][9].type = CELL_WALL;
    creatures.creatures[0].x = 10;
    creatures.creatures[0].y = 8;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                              CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer)); /* The cell itself remains visible. */
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
                                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(!viewport_changed(framebuffer));
    gs.levels[0].cells[9][9].type = CELL_FLOOR;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
                                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));

    /* A nearer side panel also masks the original-mode sprite layer. */
    CaptiveDosDescriptor saved_side = captive_cappo_descriptors[26];
    captive_cappo_descriptors[26] = (CaptiveDosDescriptor){
        .width_bytes = 18, .height = 112
    };
    gs.levels[0].cells[10][9].type = CELL_WALL;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
                                       CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(!viewport_changed(framebuffer));
    gs.levels[0].cells[10][9].type = CELL_FLOOR;
    captive_cappo_descriptors[26] = saved_side;

    /* The view window defines positive lateral as the party's right.
     * Rendered creatures must appear on that same side in every rotation. */
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    static const int forward_x[4] = {0, 1, 0, -1};
    static const int forward_y[4] = {-1, 0, 1, 0};
    for (int dir = 0; dir < 4; ++dir) {
        gs.party_dir = (Direction)dir;
        int right = (dir + 1) & 3;
        for (int side = -1; side <= 1; side += 2) {
            creatures.creatures[0].x = gs.party_x + 2 * forward_x[dir] +
                side * forward_x[right];
            creatures.creatures[0].y = gs.party_y + 2 * forward_y[dir] +
                side * forward_y[right];
            for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
                framebuffer[i] = 0xFF010203;
            viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                                      CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
            int pixels = 0, sum_x = 0;
            for (int y = CAPTIVE_VIEWPORT_Y; y < CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT; ++y)
                for (int x = CAPTIVE_VIEWPORT_X; x < CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH; ++x)
                    if (framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] != 0xFF010203) {
                        ++pixels;
                        sum_x += x - CAPTIVE_VIEWPORT_X;
                    }
            assert(pixels > 0);
            assert(side < 0 ? sum_x < pixels * (CAPTIVE_VIEWPORT_WIDTH / 2)
                            : sum_x > pixels * (CAPTIVE_VIEWPORT_WIDTH / 2));
            MapCell *cell = &gs.levels[0].cells[creatures.creatures[0].y]
                                                 [creatures.creatures[0].x];
            cell->type = CELL_DOOR;
            for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
                framebuffer[i] = 0xFF010203;
            viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                                      CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
            assert(!viewport_changed(framebuffer));
            cell->type = CELL_FLOOR;
        }
    }

    gs.party_dir = DIR_NORTH;
    /* A side ornament may extend past its wall descriptor. Its opaque
     * artwork must cover a distant creature at the same projected pixels. */
    gs.party_dir = DIR_NORTH;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            gs.levels[0].cells[y][x].type = CELL_FLOOR;
    gs.levels[0].cells[10][9].type = CELL_WALL;
    gs.levels[0].cells[10][10].ornament[DIR_WEST] = ORNAMENT_NONE;
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .active = true,
        .level = 0, .x = 9, .y = 8};
    atlas.icon_sheet = 2;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[10][10].ornament[DIR_WEST] = ORNAMENT_BUTTON;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) wall_set_indices[y * 320 + x] = 0u;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) == 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) wall_set_indices[y * 320 + x] = 4u;
    gs.levels[0].cells[10][9].type = CELL_FLOOR;
    gs.levels[0].cells[10][10].ornament[DIR_WEST] = ORNAMENT_NONE;
    atlas.icon_sheet = 0;

    /* An open iris still has opaque artwork around its opening. The
     * foreground mask must follow the sheet's indices, including index zero. */
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .active = true,
        .level = 0, .x = 10, .y = 8};
    gs.levels[0].cells[9][10].type = CELL_IRIS_OPEN;
    atlas.door_sheet = 0;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    for (int y = 81; y < 145; ++y)
        for (int x = 72; x < 136; ++x)
            assert(framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] == 0xFF010203u);
    for (int y = 0; y < 64; ++y)
        for (int x = 256; x < 320; ++x) texture_indices[y * 320 + x] = 0;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    bool visible_through_iris = false;
    for (int y = 81; y < 145; ++y)
        for (int x = 72; x < 136; ++x)
            if (framebuffer[y * CAPTIVE_ORIGINAL_WIDTH + x] != 0xFF010203u)
                visible_through_iris = true;
    assert(visible_through_iris);
    for (int y = 0; y < 64; ++y)
        for (int x = 256; x < 320; ++x) texture_indices[y * 320 + x] = 1;
    gs.levels[0].cells[9][10].type = CELL_FLOOR;
    /* A nearer floor object covers only its opaque source pixels when a
     * distant creature is composited. Use a separate object sheet. */
    atlas.object_sheet = 2;
    gs.levels[0].cells[9][10].item_id = 0u;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));
    memcpy(depth_sorted, framebuffer, sizeof(framebuffer));
    gs.levels[0].cells[9][10].item_id = 1u;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(viewport_changed(framebuffer));
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) != 0);
    /* Frame 8 is the floor-item projection. Zero indices are transparent. */
    for (int y = 0; y < OBJECT_FRAME_H; ++y)
        for (int x = 8 * OBJECT_FRAME_W; x < 9 * OBJECT_FRAME_W; ++x)
            wall_set_indices[y * 320 + x] = 0u;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203u;
    viewport_render_creatures_original(&gs, &creatures, &atlas, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, sizeof(framebuffer)) == 0);
    for (int y = 0; y < OBJECT_FRAME_H; ++y)
        for (int x = 8 * OBJECT_FRAME_W; x < 9 * OBJECT_FRAME_W; ++x)
            wall_set_indices[y * 320 + x] = 4u;
    gs.levels[0].cells[9][10].item_id = 0u;
    atlas.object_sheet = 0;
    /* An invalid view must not draw sprites against a zeroed visibility
     * window. Exercise both compositing modes with a valid creature sheet. */
    creatures.num_creatures = 1;
    creatures.creatures[0] = (Creature){.type = CREATURE_ALIEN1,
        .active = true, .level = 0, .x = 10, .y = 9};
    for (int mode = 0; mode < 2; ++mode) {
        for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
            framebuffer[i] = 0xFF010203;
        gs.party_dir = (Direction)99;
        viewport_render_creatures_at(&gs, &creatures, &atlas, framebuffer,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT, 10, 10, mode != 0);
        assert(!viewport_changed(framebuffer));
        gs.party_dir = DIR_NORTH;
        gs.num_levels = 0;
        viewport_render_creatures_at(&gs, &creatures, &atlas, framebuffer,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT, 10, 10, mode != 0);
        assert(!viewport_changed(framebuffer));
        gs.num_levels = 1;
    }
    /* Overlapping sprites must be depth-stable rather than dependent on the
     * order in CreatureList.  The nearer creature is drawn last. */
    for (int i = 0; i < 6; ++i) atlas.alien_sheets[i] = -1;
    memset(&creatures, 0, sizeof(creatures));
    creatures.num_creatures = 2;
    creatures.creatures[0] = (Creature){
        .type = CREATURE_ALIEN1, .active = true, .level = 0,
        .x = 10, .y = 8
    }; /* far, green fallback */
    creatures.creatures[1] = (Creature){
        .type = CREATURE_ALIEN2, .active = true, .level = 0,
        .x = 10, .y = 9
    }; /* near, blue fallback */
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                              CAPTIVE_ORIGINAL_WIDTH,
                              CAPTIVE_ORIGINAL_HEIGHT);
    memcpy(depth_sorted, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t)));
    Creature far = creatures.creatures[0];
    creatures.creatures[0] = creatures.creatures[1];
    creatures.creatures[1] = far;
    for (size_t i = 0; i < sizeof(framebuffer) / sizeof(framebuffer[0]); ++i)
        framebuffer[i] = 0xFF010203;
    viewport_render_creatures(&gs, &creatures, &atlas, framebuffer,
                              CAPTIVE_ORIGINAL_WIDTH,
                              CAPTIVE_ORIGINAL_HEIGHT);
    assert(memcmp(depth_sorted, framebuffer, ((CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT) * sizeof(uint32_t))) == 0);

    assert(captive_cappo_descriptors_ready());
    const CaptiveDosDescriptor *first = &captive_cappo_descriptors[0];
    assert(first->source_offset == 0x1234u && first->destination_offset == 0u);
    assert(first->width_bytes == 18u && first->height == 112u);
    assert(first->flags == 2u && first->source_bank == 4u);
    assert(captive_cappo_descriptors[CAPTIVE_CAPPO_DESCRIPTOR_COUNT - 1]
               .source_offset == 0x5678u);

    test_unaligned_descriptor_source(&atlas, framebuffer);
    test_original_descriptor_depth_bands(&atlas, framebuffer);
    test_original_view_current_cell_objects(&atlas, framebuffer);
    test_current_cell_object_occludes_distant_sprite(&atlas, framebuffer);
    test_front_ornament_occludes_distant_sprite(&atlas, framebuffer);
    test_incomplete_viewport_sheets(&atlas, framebuffer);
    test_original_draw_cell_order(&atlas, framebuffer);
    test_split_panel_depth(&atlas);

    return 0;
}
