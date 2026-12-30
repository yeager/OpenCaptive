#include "droid_ui.h"
#include "captive_data.h"
#include "captive_probe_slots.h"
#include "captive_components.h"
#include "captive_probe_slots.h"
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static void test_probe_inventory_drop(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].items[2] = ITEM_ID_PLANET_PROBE;
    gs.droids[1].items[4] = ITEM_ID_DROID_CHIP;
    DroidUIState ui;
    ItemDatabase db;
    item_db_init(&db);
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_inventory_slot_at(164, 47) == 0);
    assert(droid_ui_inventory_slot_at(295, 146) == 9);
    assert(droid_ui_inventory_slot_at(296, 146) == -1);
    assert(droid_ui_inventory_slot_at(164, 147) == -1);
    assert(!droid_ui_drop_probe(&ui, &gs, 2));
    assert(!droid_ui_drop_probe(&ui, &gs, -1));
    droid_ui_select_droid(&ui, 1);
    assert(!droid_ui_drop_probe(&ui, &gs, 4));
    assert(gs.droids[0].items[2] == ITEM_ID_PLANET_PROBE);
    gs.droids[1].captive_components_valid = true;
    gs.droids[1].captive_components[9][1] = 3;
    assert(!droid_ui_drop_probe(&ui, &gs, 9));
    assert(gs.droids[1].captive_components[9][1] == 3);
    gs.droids[1].captive_components[9][1] = 0;
    for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
        gs.droids[1].captive_carried_extra[i][1] = 91u;
    assert(!droid_ui_drop_probe(&ui, &gs, 9));
    assert(gs.droids[0].items[2] == ITEM_ID_PLANET_PROBE &&
           !gs.droids[1].items[9] && ui.probe_droid == 0);
    memset(gs.droids[1].captive_carried_extra, 0, sizeof(gs.droids[1].captive_carried_extra));
    assert(droid_ui_drop_probe(&ui, &gs, 9));
    assert(gs.droids[0].items[2] == 0 && gs.droids[1].items[9] == ITEM_ID_PLANET_PROBE);
    assert(ui.probe_droid == -1 && ui.probe_slot == -1);
    assert(!droid_ui_drop_probe(&ui, &gs, 8));
}

static void test_inactive_ui_cannot_mutate_state(void) {
    DroidUIState ui;
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    ItemDatabase db;

    item_db_init(&db);
    gs.droids[0].items[0] = 8; /* battery */
    gs.droids[0].energy = 10;
    gs.droids[0].energy_max = 100;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;
    ui.active = false;

    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].energy == 10);
    assert(gs.droids[0].items[0] == 8);
}

static void test_captive_chip_name_commit_and_cancel(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].items[0] = ITEM_ID_DROID_CHIP;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.chip_slot == 0 && ui.ui_mode == DROID_UI_EQUIP);
    ui.cursor = 1;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(!ui.entering_name && ui.chip_slot == 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    gs.droids[0].items[1] = 8;
    ui.cursor = 1;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[1] == 8 && ui.chip_slot == 0);
    ui.ui_mode = DROID_UI_EQUIP;
    ui.cursor = 0;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.entering_name);
    assert(!droid_ui_name_key(&ui, &gs, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 'a'));
    assert(droid_ui_name_key(&ui, &gs, 0x1B));
    assert(!gs.droids[0].chip_installed && gs.droids[0].items[0] == ITEM_ID_DROID_CHIP);
    assert(ui.ui_mode == DROID_UI_INVENTORY && ui.cursor == 0);
    assert(!droid_ui_cancel_chip(&ui));
    ui.ui_mode = DROID_UI_INVENTORY;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 'b'));
    assert(droid_ui_name_key(&ui, &gs, 'x'));
    assert(droid_ui_name_key(&ui, &gs, 0x08));
    assert(droid_ui_name_key(&ui, &gs, 0x0D));
    assert(gs.droids[0].chip_installed && gs.droids[0].items[0] == 0);
    assert(strcmp(gs.droids[0].name, "B") == 0);
    assert(gs.droids[0].skill_levels[0] == 1 && gs.droids[0].skill_levels[1] == 1);
}

static void test_captive_carried_probe_selection(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.mode = STATE_HOLAMAP;
    Droid *d = &gs.droids[0];
    d->captive_components_valid = true;
    d->captive_carried_extra[22][1] = 91u;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.return_to_holomap = true;
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.inventory_page = 3;
    ui.cursor = 2;
    assert(droid_ui_probe_slot_at(&ui, &gs, 170, 68) == 32);
    assert(droid_ui_handle_key(&ui, &gs, &db, 'p'));
    assert(ui.probe_droid == 0 && ui.probe_slot == 32);
    int droid, slot;
    assert(droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    assert(droid == 0 && slot == 32 && d->captive_carried_extra[22][1] == 91u);
    assert(droid_ui_handle_key(&ui, &gs, &db, 'p'));
    ui.inventory_page = 0;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(d->items[2] == ITEM_ID_PLANET_PROBE && !d->captive_carried_extra[22][1]);
    d->items[2] = 0u;
    d->captive_components[2][1] = 91u;
    ui.inventory_page = 0;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.probe_droid == 0 && ui.probe_slot == 2);
    assert(droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    assert(droid == 0 && slot == 2 && d->captive_components[2][1] == 91u);
    d->captive_components[3][1] = 93u;
    unsigned clipboard;
    assert(captive_clipboard_at(d, 3u, &clipboard) && clipboard == 1u);
}

static void test_captive_carried_chip_transaction(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    Droid *d = &gs.droids[0];
    d->captive_components_valid = true;
    d->captive_carried_extra[22][1] = 99;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.inventory_page = 3;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.chip_slot == 32 && ui.ui_mode == DROID_UI_EQUIP);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 0x1B));
    assert(ui.inventory_page == 3 && ui.cursor == 2);
    assert(d->captive_carried_extra[22][1] == 99 && !d->chip_installed);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    d->captive_carried_extra[22][2] = 1;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(!d->chip_installed && d->captive_carried_extra[22][2] == 1);
    d->captive_carried_extra[22][2] = 0;
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.inventory_page = 3;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(!droid_ui_name_key(&ui, &gs, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 'a'));
    assert(droid_ui_name_key(&ui, &gs, 0x0D));
    assert(d->chip_installed && d->captive_carried_extra[22][1] == 0);
    assert(strcmp(d->name, "A") == 0);
}

static void test_captive_primary_packed_chip(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    Droid *d = &gs.droids[0];
    d->captive_components_valid = true;
    d->captive_components[3][1] = 99u;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 3;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 0x1B));
    assert(d->captive_components[3][1] == 99u && !d->chip_installed);
    assert(droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 48));
    assert(droid_ui_name_key(&ui, &gs, 'a'));
    assert(droid_ui_name_key(&ui, &gs, 0x0D));
    assert(d->chip_installed && !d->captive_components[3][1]);
    assert(!strcmp(d->name, "A"));
    d->chip_installed = false;
    d->captive_components[3][1] = 99u;
    d->captive_components[3][3] = 1u;
    assert(!captive_droid_chip_available(d, 3u));
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 48));
    d->chip_installed = false;
    d->items[3] = ITEM_ID_DROID_CHIP;
    d->captive_components[3][1] = 3u;
    assert(captive_droid_connect_chip(d, 3u, "B"));
    assert(!d->items[3] && d->captive_components[3][1] == 3u &&
           d->captive_components[3][3] == 1u);
}

static void test_captive_chip_drop_on_head(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].items[3] = ITEM_ID_DROID_CHIP;
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    assert(droid_ui_head_socket_at(24, 47));
    assert(droid_ui_head_socket_at(159, 56));
    assert(!droid_ui_head_socket_at(23, 47));
    assert(!droid_ui_head_socket_at(160, 47));
    assert(!droid_ui_head_socket_at(24, 46));
    assert(!droid_ui_head_socket_at(24, 57));
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 1, 3, 30, 48));
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 0, 2, 30, 48));
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 58));
    assert(droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 48));
    assert(ui.entering_name && ui.chip_slot == 3 && ui.cursor == 0);
    assert(!droid_ui_name_key(&ui, &gs, 0x0d));
    assert(droid_ui_name_key(&ui, &gs, 0x1b));
    assert(gs.droids[0].items[3] == ITEM_ID_DROID_CHIP && !gs.droids[0].chip_installed);
    assert(droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 48));
    assert(droid_ui_name_key(&ui, &gs, 'a'));
    assert(droid_ui_name_key(&ui, &gs, 0x0d));
    assert(gs.droids[0].chip_installed && !gs.droids[0].items[3]);
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 0, 3, 30, 48));

    /* A chip moved to a carried-inventory page can still be connected
     * directly by dragging it to the head socket. */
    Droid *other = &gs.droids[1];
    other->captive_components_valid = true;
    assert(captive_carried_item_record(ITEM_ID_DROID_CHIP, other->captive_carried_extra[22]));
    droid_ui_init(&ui, 1);
    ui.inventory_page = 3;
    assert(!droid_ui_drop_chip_on_head(&ui, &gs, 1, 33, 30, 48));
    assert(droid_ui_drop_chip_on_head(&ui, &gs, 1, 32, 30, 48));
    assert(ui.chip_slot == 32 && ui.inventory_page == 0 && ui.entering_name);
    assert(droid_ui_name_key(&ui, &gs, 0x1b));
    assert(other->captive_carried_extra[22][1] == 99u && !other->chip_installed);
    assert(droid_ui_drop_chip_on_head(&ui, &gs, 1, 32, 30, 48));
    assert(droid_ui_name_key(&ui, &gs, 'b'));
    assert(droid_ui_name_key(&ui, &gs, 0x0d));
    assert(other->chip_installed && !other->captive_carried_extra[22][1]);
}

static void test_touch_name_keyboard(void) {
    const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 =./";
    for (int i = 0; i < 40; ++i) {
        int x = 10 + (i % 10) * 30, y = 48 + (i / 10) * 26;
        assert(droid_ui_touch_name_key_at(x, y) == keys[i]);
        assert(droid_ui_touch_name_key_at(x + 27, y + 23) == keys[i]);
        assert(!droid_ui_touch_name_key_at(x + 28, y));
        assert(!droid_ui_touch_name_key_at(x, y + 24));
    }
    assert(!droid_ui_touch_name_key_at(308, 130));
    assert(droid_ui_touch_name_key_at(262, 21) == 8);
    assert(droid_ui_touch_name_key_at(309, 42) == 8);
    assert(!droid_ui_touch_name_key_at(261, 21));
    assert(!droid_ui_touch_name_key_at(310, 21));
    assert(!droid_ui_touch_name_key_at(9, 48));
    assert(droid_ui_touch_name_key_at(10, 164) == 13);
    assert(droid_ui_touch_name_key_at(166, 164) == 27);
    assert(!droid_ui_touch_name_key_at(154, 164));
    assert(!droid_ui_touch_name_key_at(10, 194));
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    static uint32_t pixels[320 * 200];
    pixels[0] = 123;
    droid_ui_render_touch_name(&ui, pixels, 320, 200);
    assert(pixels[0] == 123);
    ui.entering_name = true;
    droid_ui_render_touch_name(&ui, pixels, 320, 200);
    assert(pixels[0] == 0xFF0A0A2A);
    assert(pixels[48 * 320 + 10] == 0xFF222266);
}

static void test_captive_name_dialog_buttons(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].items[0] = ITEM_ID_DROID_CHIP;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.entering_name);
    assert(!droid_ui_name_click(&ui, &gs, 105, 122)); /* Empty name. */
    assert(droid_ui_name_key(&ui, &gs, 'a'));
    assert(droid_ui_name_key(&ui, &gs, '='));
    assert(droid_ui_name_key(&ui, &gs, '.'));
    assert(droid_ui_name_key(&ui, &gs, '/'));
    assert(!droid_ui_name_key(&ui, &gs, '-'));
    for (int i = 0; i < 3; ++i) assert(droid_ui_name_key(&ui, &gs, 8));
    assert(!droid_ui_name_click(&ui, &gs, 155, 122)); /* Gap. */
    assert(!droid_ui_name_click(&ui, &gs, 105, 133));
    assert(droid_ui_name_click(&ui, &gs, 210, 122));
    assert(!ui.entering_name && !gs.droids[0].chip_installed);
    assert(gs.droids[0].items[0] == ITEM_ID_DROID_CHIP);
    ui.ui_mode = DROID_UI_INVENTORY;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_name_key(&ui, &gs, 'b'));
    assert(droid_ui_name_click(&ui, &gs, 105, 122));
    assert(gs.droids[0].chip_installed && strcmp(gs.droids[0].name, "B") == 0);
}

static void test_pending_chip_removed_before_socket_selection(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].items[3] = ITEM_ID_DROID_CHIP;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 3;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    gs.droids[0].items[3] = 0;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.chip_slot == -1 && !ui.entering_name && !gs.droids[0].chip_installed);
    gs.droids[0].items[3] = ITEM_ID_DROID_CHIP;
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 3;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_cancel_chip(&ui));
    assert(ui.ui_mode == DROID_UI_INVENTORY && ui.cursor == 3 && ui.chip_slot == -1);
    assert(gs.droids[0].items[3] == ITEM_ID_DROID_CHIP);
}

static void test_droid_selector_clicks(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    for (unsigned i = 0; i < 4; ++i) gs.captive_party_order[i] = (uint8_t)i;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    for (int i = 0; i < 4; ++i) {
        assert(droid_ui_handle_click(&ui, &gs, &db, 24 + i * 68 + 7,
                                     160, 320, 200));
        assert(gs.selected_droid == i && ui.droid_idx == i);
        assert(!droid_ui_handle_click(&ui, &gs, &db, 24 + i * 68 + 66,
                                      160, 320, 200));
    }
    ui.entering_name = true;
    assert(!droid_ui_handle_click(&ui, &gs, &db, 30, 160, 320, 200));
    assert(gs.selected_droid == 3 && ui.droid_idx == 3);
}

static void test_captive_party_slots(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    for (unsigned i = 0; i < 4; ++i) gs.captive_party_order[i] = (uint8_t)i;
    assert(droid_ui_party_slot_at(24, 153) == 0);
    assert(droid_ui_party_slot_at(90, 153) == -1);
    assert(droid_ui_party_slot_at(24, 170) == -1);
    assert(droid_ui_swap_party_slots(&gs, 0, 2));
    assert(droid_ui_party_record(&gs, 0) == 2);
    assert(droid_ui_party_record(&gs, 2) == 0);
    assert(droid_ui_party_slot(&gs, 2) == 0);
    assert(droid_ui_party_slot(&gs, 0) == 2);
    assert(droid_ui_party_slot(&gs, -1) == -1);
    assert(droid_ui_party_slot(&gs, 4) == -1);
    assert(droid_ui_party_record(&gs, -1) == -1);
    assert(droid_ui_party_record(&gs, 4) == -1);
    assert(!droid_ui_swap_party_slots(&gs, 0, 0));
    assert(!droid_ui_swap_party_slots(&gs, 0, 4));
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    assert(droid_ui_handle_click(&ui, &gs, &db, 30, 160, 320, 200));
    assert(ui.droid_idx == 2 && gs.selected_droid == 2);
    static uint32_t before[320 * 200], after[320 * 200];
    memset(before, 0, sizeof(before));
    memset(after, 0, sizeof(after));
    droid_ui_render(&ui, &gs, &db, before, 320, 200, NULL, 0);
    assert(droid_ui_swap_party_slots(&gs, 0, 2));
    droid_ui_select_droid(&ui, 0);
    droid_ui_render(&ui, &gs, &db, after, 320, 200, NULL, 0);
    /* The same displayed slot has the same label after changing records. */
    assert(memcmp(before + 153 * 320, after + 153 * 320,
                  17 * 320 * sizeof(*before)) == 0);
    assert(droid_ui_swap_party_slots(&gs, 0, 2));
    gs.captive_party_order[1] = gs.captive_party_order[0];
    assert(droid_ui_party_slot(&gs, 2) == -1);
    assert(!droid_ui_swap_party_slots(&gs, 0, 3));
}

static void test_battery_rejects_invalid_energy_state(void) {
    DroidUIState ui;
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    ItemDatabase db;
    item_db_init(&db);
    gs.droids[0].items[0] = 8;
    gs.droids[0].energy = 101;
    gs.droids[0].energy_max = 100;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].energy == 101);
    assert(gs.droids[0].items[0] == 8);
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].energy = 100;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].energy == 100 && gs.droids[0].items[0] == 8);
    gs.droids[0].energy = 90;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].energy == 100 && gs.droids[0].items[0] == 0);
    gs.droids[0].items[0] = 8;
    gs.droids[0].energy = gs.droids[0].energy_max = 0;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[0] == 8);
}

static void test_native_battery_updates_component(void) {
    size_t size = 0xe3f0u + 0x9c52u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    module[0xe3f0u + 0x9ba8u + 3u] = 20u;
    assert(combat_captive_configure_components(module, size));
    free(module);
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    Droid *d = &gs.droids[0];
    d->captive_components_valid = true;
    d->captive_components[0][1] = 11u;
    d->captive_energy_fraction = 77u;
    d->energy = 90;
    d->energy_max = 100;
    d->items[0] = 8u;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(d->energy == 100 && d->captive_energy_fraction == 0u);
    unsigned packed = ((unsigned)d->captive_components[0][2] << 8u) |
                      d->captive_components[0][3];
    assert(((packed >> 6u) & 127u) == ((100u << 8u) >> 9u) / 20u);
    d->captive_disabled = true;
    d->energy = 1;
    d->items[0] = 8u;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(d->energy == 1 && d->items[0] == 8u);
    d->captive_disabled = false;
    d->items[0] = 0u;
    const uint8_t battery[4] = {0u, 26u, 0x20u, 0xffu};
    memcpy(d->captive_components[0], battery, 4u);
    d->energy = 100;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(!memcmp(d->captive_components[0], battery, 4u));
    d->energy = 30;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(d->energy == 80 && !d->captive_components[0][1]);
    memcpy(d->captive_carried_extra[22], battery, 4u);
    ui.inventory_page = 3;
    ui.cursor = 2;
    assert(droid_ui_handle_click(&ui, &gs, &db, 32, 182, 320, 200));
    assert(d->energy == 100 && !d->captive_carried_extra[22][1]);
    memcpy(d->captive_components[0], battery, 4u);
    ui.inventory_page = 0;
    ui.cursor = 0;
    d->energy = 20;
    assert(droid_ui_handle_key(&ui, &gs, &db, 'u'));
    assert(d->energy == 70 && !d->captive_components[0][1]);
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_unknown_inventory_item_is_not_equipped(void) {
    DroidUIState ui;
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    ItemDatabase db;
    item_db_init(&db);
    gs.droids[0].items[0] = 255;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[0] == 255);
    assert(gs.droids[0].weapons[0] == 0);
    assert(gs.droids[0].weapons[1] == 0);
}

static void test_non_weapon_item_is_not_equipped_as_weapon(void) {
    DroidUIState ui;
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    ItemDatabase db;
    item_db_init(&db);
    gs.droids[0].items[0] = 40; /* cartridges */
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[0] == 40);
    assert(gs.droids[0].weapons[0] == 0);
    assert(gs.droids[0].weapons[1] == 0);
}

static void test_weapon_damage_uses_product_not_packed_order(void) {
    ItemDatabase db = {0};
    db.num_defs = 2;
    db.defs[0].id = 100;
    db.defs[0].category = ITEM_WEAPON_HANDGUN;
    db.defs[0].damage_min = 200;
    db.defs[0].damage_max = 1;
    db.defs[1].id = 101;
    db.defs[1].category = ITEM_WEAPON_HANDGUN;
    db.defs[1].damage_min = 1;
    db.defs[1].damage_max = 2;

    Droid d = {0};
    d.weapons[0] = 100;
    d.weapons[1] = 101;
    droid_recalc_weapon_damage(&d, &db);
    assert(d.weapon_damage == (uint16_t)(200 | (1u << 8)));

    db.defs[0].damage_min = -1;
    db.defs[0].damage_max = 255;
    d.weapons[1] = 0;
    droid_recalc_weapon_damage(&d, &db);
    assert(d.weapon_damage == 0);
}

static void test_unequip_armor_preserves_item_when_inventory_full(void) {
    DroidUIState ui;
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    ItemDatabase db;
    item_db_init(&db);
    gs.droids[0].body_parts[0] = 1; /* HEAD */
    for (int i = 0; i < 10; i++) gs.droids[0].items[i] = 40;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_EQUIP;
    ui.cursor = 0;

    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].body_parts[0] == 1);
    for (int i = 0; i < 10; i++) assert(gs.droids[0].items[i] == 40);
    memset(gs.droids[0].items, 0, sizeof(gs.droids[0].items));
    gs.droids[0].captive_components_valid = true;
    for (int i = 0; i < 10; i++) gs.droids[0].captive_components[i][1] = 3;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].body_parts[0] == 1);
    gs.droids[0].captive_components[7][1] = 0;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[7] == 1 && gs.droids[0].body_parts[0] == 0);
}

static void test_shield_can_be_equipped_and_removed(void) {
    DroidUIState ui;
    GameState gs = {0};
    ItemDatabase db;
    item_db_init(&db);
    gs.droids[0].items[0] = 58; /* SHIELD MK1, defense/durability 15 */
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;

    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].shield == 58);
    assert(gs.droids[0].shield_hp == 15);
    assert(gs.droids[0].items[0] == 0);

    ui.ui_mode = DROID_UI_EQUIP;
    ui.cursor = 8;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].shield == 0);
    assert(gs.droids[0].shield_hp == 0);
    assert(gs.droids[0].items[0] == 58);
}

static void test_malformed_shield_durability_is_rejected(void) {
    DroidUIState ui;
    GameState gs = {0};
    ItemDatabase db;
    item_db_init(&db);
    db.defs[56].defense = -1; /* malformed record for shield id 58 */
    gs.droids[0].items[0] = 58;
    gs.droids[0].shield = 57;
    gs.droids[0].shield_hp = 9;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 0;

    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[0] == 58);
    assert(gs.droids[0].shield == 57);
    assert(gs.droids[0].shield_hp == 9);
}

static void test_captive_probe_transfer(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    for (unsigned i = 0; i < 4; ++i) gs.captive_party_order[i] = (uint8_t)i;
    gs.droids[0].items[2] = ITEM_ID_PLANET_PROBE;
    gs.droids[2].items[1] = ITEM_ID_DROID_CHIP;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 2;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.probe_droid == 0 && ui.probe_slot == 2);
    assert(gs.droids[0].items[2] == ITEM_ID_PLANET_PROBE);
    assert(droid_ui_handle_click(&ui, &gs, &db, 24 + 2 * 68 + 7, 158, 320, 200));
    assert(ui.droid_idx == 2 && ui.ui_mode == DROID_UI_INVENTORY);
    ui.cursor = 1;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[2].items[1] == ITEM_ID_DROID_CHIP);
    ui.cursor = 4;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[2] == 0 && gs.droids[2].items[4] == ITEM_ID_PLANET_PROBE);
    assert(ui.probe_droid == -1 && ui.probe_slot == -1);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(droid_ui_cancel_probe(&ui));
    assert(gs.droids[2].items[4] == ITEM_ID_PLANET_PROBE);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    gs.droids[2].items[4] = 0;
    ui.cursor = 5;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(ui.probe_droid == -1 && gs.droids[2].items[5] == 0);
}

static void test_captive_probe_holomap_handoff(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    for (unsigned i = 0; i < 4; ++i) gs.captive_party_order[i] = (uint8_t)i;
    gs.droids[1].items[3] = ITEM_ID_PLANET_PROBE;
    ItemDatabase db;
    item_db_init(&db);
    DroidUIState ui;
    droid_ui_init(&ui, 1);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 3;
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    int droid = -1, slot = -1;
    assert(!droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    gs.mode = STATE_INVENTORY;
    gs.num_levels = 1;
    gs.captive_runtime_active = 1u;
    assert(droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    assert(droid == 1 && slot == 3 && gs.droids[1].items[3] == ITEM_ID_PLANET_PROBE);
    ui.probe_droid = 1;
    ui.probe_slot = 3;
    gs.captive_runtime_active = 0u;
    ui.return_to_holomap = true;
    droid_ui_select_droid(&ui, 2);
    assert(ui.return_to_holomap);
    assert(droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    assert(droid == 1 && slot == 3 && gs.droids[1].items[3] == ITEM_ID_PLANET_PROBE);
    assert(!droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
    ui.probe_droid = 1;
    ui.probe_slot = 3;
    gs.droids[1].items[3] = 0;
    assert(!droid_ui_take_probe_for_holomap(&ui, &gs, &droid, &slot));
}

static void test_captive_probe_mouse_targets(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[2].items[0] = ITEM_ID_PLANET_PROBE;
    gs.droids[2].items[9] = ITEM_ID_PLANET_PROBE;
    DroidUIState ui;
    droid_ui_init(&ui, 2);
    assert(droid_ui_probe_slot_at(&ui, &gs, 164, 47) == 0);
    assert(droid_ui_probe_slot_at(&ui, &gs, 295, 146) == 9);
    assert(droid_ui_probe_slot_at(&ui, &gs, 164, 57) == -1);
    assert(droid_ui_probe_slot_at(&ui, &gs, 163, 47) == -1);
    assert(droid_ui_probe_slot_at(&ui, &gs, 296, 47) == -1);
    assert(droid_ui_probe_slot_at(&ui, &gs, 164, 147) == -1);
    assert(droid_ui_probe_holomap_target_at(28, 177));
    assert(droid_ui_probe_holomap_target_at(81, 185));
    assert(!droid_ui_probe_holomap_target_at(82, 185));
    assert(!droid_ui_probe_holomap_target_at(28, 186));
    ui.entering_name = true;
    assert(droid_ui_probe_slot_at(&ui, &gs, 164, 47) == -1);
    ui.entering_name = false;
    gs.game_type = GAME_LIBERATION;
    assert(droid_ui_probe_slot_at(&ui, &gs, 164, 47) == -1);
}

static void test_captive_inventory_reordering(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[1].items[2] = 8u;
    gs.droids[1].items[5] = 9u;
    assert(droid_ui_move_inventory_slot(&gs, 1, 2, 4));
    assert(gs.droids[1].items[2] == 0u && gs.droids[1].items[4] == 8u);
    assert(droid_ui_move_inventory_slot(&gs, 1, 4, 5));
    assert(gs.droids[1].items[4] == 9u && gs.droids[1].items[5] == 8u);
    assert(!droid_ui_move_inventory_slot(&gs, 1, 2, 5));
    assert(!droid_ui_move_inventory_slot(&gs, 1, 5, 5));
    assert(!droid_ui_move_inventory_slot(&gs, 4, 5, 0));
    assert(!droid_ui_move_inventory_slot(&gs, 1, 5, 10));
    assert(!droid_ui_move_inventory_slot(NULL, 1, 5, 0));
    gs.droids[3].items[1] = 7u;
    assert(droid_ui_transfer_inventory_slot(&gs, 1, 5, 3, 0));
    assert(gs.droids[1].items[5] == 0u && gs.droids[3].items[0] == 8u);
    assert(droid_ui_transfer_inventory_slot(&gs, 3, 1, 1, 4));
    assert(gs.droids[3].items[1] == 9u && gs.droids[1].items[4] == 7u);
    assert(!droid_ui_transfer_inventory_slot(&gs, 3, 2, 1, 4));
    assert(!droid_ui_transfer_inventory_slot(&gs, 3, 1, -1, 4));
    assert(droid_ui_transfer_inventory_slot(&gs, 3, 0, 1, 5));
    assert(droid_ui_transfer_inventory_slot(&gs, 3, 1, 1, 4));
    gs.game_type = GAME_LIBERATION;
    assert(!droid_ui_move_inventory_slot(&gs, 1, 5, 0));
    assert(gs.droids[1].items[4] == 9u && gs.droids[1].items[5] == 8u);
}

static void test_captive_component_inventory_transfer(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].captive_components_valid = true;
    gs.droids[1].captive_components_valid = true;
    const uint8_t component[4] = { 7, 42, 3, 9 };
    memcpy(gs.droids[0].captive_components[2], component, 4);
    gs.droids[1].items[4] = 8;
    assert(droid_ui_transfer_inventory_slot(&gs, 0, 2, 1, 4));
    assert(gs.droids[0].items[2] == 8);
    assert(!memcmp(gs.droids[1].captive_components[4], component, 4));
    assert(!gs.droids[0].captive_components[2][1]);
    assert(droid_ui_transfer_inventory_slot(&gs, 0, 2, 1, 4));
    assert(gs.droids[1].items[4] == 8);
    assert(!memcmp(gs.droids[0].captive_components[2], component, 4));
    GameState before = gs;
    assert(!droid_ui_transfer_inventory_slot(&gs, 0, 2, 2, 0));
    assert(!memcmp(&gs, &before, sizeof(gs)));
    gs.droids[0].items[2] = 1;
    before = gs;
    assert(!droid_ui_transfer_inventory_slot(&gs, 0, 2, 1, 4));
    assert(!memcmp(&gs, &before, sizeof(gs)));
    /* A starting utility item can move without removing the native part
     * underneath its UI slot. */
    gs.droids[0].items[2] = ITEM_ID_PLANET_PROBE;
    assert(droid_ui_transfer_inventory_slot(&gs, 0, 2, 1, 5));
    assert(!gs.droids[0].items[2] && gs.droids[1].items[5] == ITEM_ID_PLANET_PROBE);
    assert(!memcmp(gs.droids[0].captive_components[2], component, 4u));
    assert(!gs.droids[1].captive_components[5][1]);
    gs.droids[0].items[2] = ITEM_ID_PLANET_PROBE;
    assert(droid_ui_transfer_carried_slot(&gs, 0, 2, 1, 32));
    assert(!gs.droids[0].items[2] && !memcmp(gs.droids[0].captive_components[2], component, 4u) &&
           gs.droids[1].captive_carried_extra[22][1] == 91u);
    assert(droid_ui_transfer_carried_slot(&gs, 1, 32, 0, 6));
    assert(gs.droids[0].items[6] == ITEM_ID_PLANET_PROBE);
    gs.droids[0].items[2] = ITEM_ID_DROID_CHIP;
    gs.droids[1].items[7] = ITEM_ID_PROBE_CLIPBOARD_0;
    gs.droids[1].captive_components[7][1] = 3u;
    assert(droid_ui_transfer_inventory_slot(&gs, 0, 2, 1, 7));
    assert(gs.droids[0].items[2] == ITEM_ID_PROBE_CLIPBOARD_0 &&
           gs.droids[1].items[7] == ITEM_ID_DROID_CHIP);
    assert(!memcmp(gs.droids[0].captive_components[2], component, 4u) &&
           gs.droids[1].captive_components[7][1] == 3u);
    assert(droid_ui_transfer_carried_slot(&gs, 0, 2, 1, 10));
    assert(!gs.droids[0].items[2] && gs.droids[1].captive_carried_extra[0][1] == 92u);
    assert(droid_ui_transfer_carried_slot(&gs, 1, 10, 1, 7));
    assert(gs.droids[1].items[7] == ITEM_ID_PROBE_CLIPBOARD_0 &&
           gs.droids[1].captive_components[7][1] == 3u &&
           gs.droids[1].captive_carried_extra[0][1] == 99u);
    assert(droid_ui_transfer_carried_slot(&gs, 1, 7, 1, 10));
    assert(gs.droids[1].items[7] == ITEM_ID_DROID_CHIP &&
           gs.droids[1].captive_components[7][1] == 3u &&
           gs.droids[1].captive_carried_extra[0][1] == 92u);
    gs.droids[1].captive_carried_extra[0][2] = 1u;
    before = gs;
    assert(!droid_ui_transfer_carried_slot(&gs, 1, 10, 1, 7));
    assert(!memcmp(&gs, &before, sizeof(gs)));
}

static void test_captive_clipboard_slots(void) {
    Droid d = {0};
    unsigned index = 99u;
    d.captive_components_valid = true;
    d.items[3] = ITEM_ID_PROBE_CLIPBOARD_0;
    assert(captive_carried_item_record(ITEM_ID_PROBE_CLIPBOARD_1, d.captive_carried_extra[22]));
    assert(captive_clipboard_at(&d, 3u, &index) && index == 0u);
    assert(captive_clipboard_at(&d, 32u, &index) && index == 1u);
    d.captive_carried_extra[22][3] = 1u;
    assert(!captive_clipboard_at(&d, 32u, &index));
    assert(!captive_clipboard_at(&d, 33u, &index));
    assert(!captive_clipboard_at(&d, 0u, &index));
    assert(!captive_clipboard_at(&d, 3u, NULL));
}

static void test_captive_carried_bank_transfer(void) {
    static GameState gs, before;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].captive_components_valid = true;
    gs.droids[1].captive_components_valid = true;
    const uint8_t packed[4] = {7u, 42u, 3u, 9u};
    memcpy(gs.droids[0].captive_carried_extra[22], packed, 4u);
    gs.droids[1].items[2] = ITEM_ID_PLANET_PROBE;
    assert(droid_ui_transfer_carried_slot(&gs, 0, 32, 1, 2));
    assert(!memcmp(gs.droids[1].captive_components[2], packed, 4u));
    assert(!gs.droids[1].items[2]);
    assert(gs.droids[0].captive_carried_extra[22][1] == 91u);
    assert(droid_ui_transfer_carried_slot(&gs, 1, 2, 0, 32));
    assert(!memcmp(gs.droids[0].captive_carried_extra[22], packed, 4u));
    assert(gs.droids[1].items[2] == ITEM_ID_PLANET_PROBE);
    assert(droid_ui_transfer_carried_slot(&gs, 0, 32, 0, 10));
    assert(!memcmp(gs.droids[0].captive_carried_extra[0], packed, 4u));
    before = gs;
    assert(!droid_ui_transfer_carried_slot(&gs, 0, 32, 1, 0));
    assert(!droid_ui_transfer_carried_slot(&gs, 0, 33, 1, 0));
    assert(!memcmp(&gs, &before, sizeof(gs)));
    for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
        gs.droids[1].captive_carried_extra[i][1] = 42u;
    before = gs;
    assert(!droid_ui_transfer_carried_slot(&gs, 0, 10, 1, 0));
    assert(!memcmp(&gs, &before, sizeof(gs)));
}

static void test_native_energy_transfer(void) {
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    size_t size = 0xe3f0u + 0x9c73u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    module[0xe3f0u + 0x9ba8u + 3u] = 20u;
    assert(combat_captive_configure_components(module, size));
    for (unsigned i = 0u; i < 2u; ++i) {
        gs.droids[i].captive_components_valid = true;
        gs.droids[i].captive_components[0][1] = 11u;
        gs.droids[i].energy_max = 5120;
    }
    gs.droids[0].energy = 3000;
    gs.droids[1].energy = 1000;
    assert(droid_ui_transfer_inventory_slot(&gs, 0, 0, 1, 0));
    assert(gs.droids[0].energy == 1000 && gs.droids[1].energy == 3000);
    assert(gs.droids[0].energy_max == 5120 && gs.droids[1].energy_max == 5120);
    /* Move the installed energy record through the carried bank. */
    assert(droid_ui_transfer_carried_slot(&gs, 0, 0, 0, 10));
    assert(!gs.droids[0].captive_components[0][1]);
    assert(gs.droids[0].captive_carried_extra[0][1] == 11u);
    assert(droid_ui_transfer_carried_slot(&gs, 0, 10, 1, 0));
    assert(gs.droids[1].energy == 1000);
    assert(gs.droids[0].captive_carried_extra[0][1] == 11u);
    assert(!combat_captive_configure_components(NULL, 0u));
    GameState before = gs;
    assert(!droid_ui_transfer_inventory_slot(&gs, 0, 0, 1, 0));
    assert(!memcmp(&gs, &before, sizeof(gs)));
    free(module);
}

static void test_native_component_placement(void) {
    size_t size = 0xe3f0u + 0x9c73u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    module[0xe3f0u + 0x9ba8u + 2u] = 20u;
    assert(combat_captive_configure_components(module, size));
    free(module);
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.captive_runtime_active = 1u;
    gs.num_levels = 1;
    gs.party_x = gs.party_y = 10;
    Droid *d = &gs.droids[0];
    d->captive_components_valid = true;
    d->captive_components[3][1] = 1u;
    d->captive_components[3][3] = 42u;
    MapCell *cell = &gs.levels[0].cells[10][10];
    cell->captive_code = 0x10u;
    DroidUIState ui;
    ItemDatabase db;
    item_db_init(&db);
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 3;
    assert(!droid_ui_handle_key(&ui, &gs, &db, 'd'));
    assert(d->captive_components[3][1] == 1u && !gs.captive_floor_component_count);
    cell->captive_code = 0x20u;
    assert(droid_ui_handle_click(&ui, &gs, &db, 60, 180, 320, 200));
    assert(!d->captive_components[3][1] && gs.captive_floor_component_count == 1u);
    assert(gs.captive_floor_components[0].raw[1] == 1u &&
           gs.captive_floor_components[0].raw[3] == 42u && cell->captive_code == 0x21u);
    assert(!droid_ui_handle_key(&ui, &gs, &db, 'd'));
    assert(!combat_captive_configure_components(NULL, 0u));
}

static void test_native_component_catalogue_render(void) {
    static GameState gs;
    static uint32_t first[320 * 200], second[320 * 200];
    ItemDatabase db;
    DroidUIState ui;
    size_t size = 0xe3f0u + 0xb8c0u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].captive_components[0][1] = 1u;
    memcpy(module + 0xe3f0u + 0xb8b0u, "TEST COMPONENT", 14u);
    item_db_init(&db);
    droid_ui_init(&ui, 0);
    memset(first, 0, sizeof(first));
    memset(second, 0, sizeof(second));
    droid_ui_render(&ui, &gs, &db, first, 320, 200, module, size);
    droid_ui_render(&ui, &gs, &db, second, 320, 200, NULL, 0u);
    assert(memcmp(first, second, sizeof(first)) != 0);
    free(module);
}

static void test_native_carried_weight(void) {
    size_t size = 0xe3f0u + 0x9e60u + 95u * 8u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    /* Synthetic catalogue weight for type 99, the droid chip. */
    size_t at = 0xe3f0u + 0x9e60u + 80u * 8u;
    module[at] = 600u & 255u;
    module[at + 1u] = 600u >> 8u;
    size_t clipboard_at = 0xe3f0u + 0x9e60u + 73u * 8u;
    module[clipboard_at] = 1100u & 255u;
    module[clipboard_at + 1u] = 1100u >> 8u;
    assert(combat_captive_configure_components(module, size));
    static GameState gs;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.captive_runtime_active = true;
    for (unsigned d = 0; d < 4u; ++d) {
        gs.droids[d].captive_components_valid = true;
        gs.droids[d].energy = 1;
        const unsigned slots[] = {1u, 4u, 8u};
        for (unsigned j = 0; j < 3u; ++j) {
            gs.droids[d].captive_components[slots[j]][1] = 1u;
            gs.droids[d].captive_components[slots[j]][3] = 255u;
        }
    }
    unsigned delay = 0u;
    assert(combat_captive_movement_delay(&gs, &delay) && delay == 1u);
    gs.droids[0].items[0] = ITEM_ID_DROID_CHIP;
    assert(combat_captive_movement_delay(&gs, &delay) && delay == 3u);
    gs.droids[0].items[0] = ITEM_ID_PROBE_CLIPBOARD_0;
    assert(combat_captive_movement_delay(&gs, &delay) && delay == 4u);
    gs.droids[0].items[0] = 0u;
    gs.droids[0].captive_carried_extra[22][1] = 99u;
    assert(combat_captive_movement_delay(&gs, &delay) && delay == 3u);
    gs.droids[0].captive_carried_extra[22][1] = 0u;
    gs.droids[0].items[0] = 255u;
    assert(!combat_captive_movement_delay(&gs, &delay));
    assert(!combat_captive_configure_components(NULL, 0u));
    free(module);
}

static void test_carried_bank_pages(void) {
    static GameState gs;
    ItemDatabase db;
    DroidUIState ui;
    memset(&gs, 0, sizeof(gs));
    gs.game_type = GAME_CAPTIVE;
    gs.droids[0].captive_components_valid = true;
    gs.droids[0].items[2] = ITEM_ID_PLANET_PROBE;
    gs.droids[0].captive_carried_extra[22][1] = 55u;
    item_db_init(&db);
    droid_ui_init(&ui, 0);
    ui.ui_mode = DROID_UI_INVENTORY;
    ui.cursor = 2;
    for (unsigned i = 0; i < 3u; ++i) assert(droid_ui_handle_key(&ui, &gs, &db, ']'));
    assert(ui.inventory_page == 3 && ui.inventory_anchor == 2);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x51));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x51));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(!gs.droids[0].items[2] && gs.droids[0].captive_components[2][1] == 55u);
    assert(gs.droids[0].captive_carried_extra[22][1] == 91u);
    assert(droid_ui_handle_key(&ui, &gs, &db, ']'));
    assert(ui.inventory_page == 0 && ui.cursor == 2);
    size_t size = 0xe3f0u + 0x9c73u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    module[0xe3f0u + 0x9ba8u + 3u] = 20u;
    assert(combat_captive_configure_components(module, size));
    free(module);
    memset(gs.droids[0].captive_components[2], 0, 4u);
    gs.droids[0].captive_components[2][1] = 1u;
    assert(droid_ui_handle_key(&ui, &gs, &db, ']'));
    assert(droid_ui_handle_key(&ui, &gs, &db, ']'));
    assert(droid_ui_handle_key(&ui, &gs, &db, ']'));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x51));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x51));
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].items[2] == ITEM_ID_PLANET_PROBE &&
           gs.droids[0].captive_carried_extra[22][1] == 1u);
    gs.droids[0].items[2] = 0u;
    memset(gs.droids[0].captive_components[2], 0, 4u);
    memcpy(gs.droids[0].captive_carried_extra[22], (uint8_t[]){0u, 11u, 0u, 0xc0u}, 4u);
    assert(droid_ui_handle_key(&ui, &gs, &db, 0x0D));
    assert(gs.droids[0].energy == 120 && gs.droids[0].energy_max == 5120);
    assert(!combat_captive_configure_components(NULL, 0u));
}

int main(void) {
    test_carried_bank_pages();
    test_native_carried_weight();
    test_native_component_catalogue_render();
    test_native_component_placement();
    test_captive_component_inventory_transfer();
    test_captive_clipboard_slots();
    test_captive_carried_bank_transfer();
    test_native_energy_transfer();
    test_captive_inventory_reordering();
    test_probe_inventory_drop();
    test_captive_probe_mouse_targets();
    test_captive_party_slots();
    test_captive_probe_transfer();
    test_captive_probe_holomap_handoff();
    test_droid_selector_clicks();
    test_captive_chip_name_commit_and_cancel();
    test_captive_carried_probe_selection();
    test_captive_carried_chip_transaction();
    test_captive_primary_packed_chip();
    test_captive_chip_drop_on_head();
    test_touch_name_keyboard();
    test_captive_name_dialog_buttons();
    test_pending_chip_removed_before_socket_selection();
    test_inactive_ui_cannot_mutate_state();
    test_battery_rejects_invalid_energy_state();
    test_native_battery_updates_component();
    test_unknown_inventory_item_is_not_equipped();
    test_non_weapon_item_is_not_equipped_as_weapon();
    test_weapon_damage_uses_product_not_packed_order();
    test_unequip_armor_preserves_item_when_inventory_full();
    test_shield_can_be_equipped_and_removed();
    test_malformed_shield_durability_is_rejected();
    return 0;
}
