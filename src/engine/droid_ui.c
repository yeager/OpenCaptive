#include "captive_probe_slots.h"
#include "droid_ui.h"
#include "captive_components.h"
#include "captive_carried_items.h"
#include "captive_shop.h"
#include "captive_combat_math.h"
#include "captive_data.h"
#include "i18n.h"
#include "xp_level.h"
#include <limits.h>
#include <string.h>
#include <stdio.h>

static void put_px(uint32_t *p, int w, int h, int x, int y, uint32_t c) {
    if (x >= 0 && x < w && y >= 0 && y < h) p[y * w + x] = c;
}

static void fill(uint32_t *p, int w, int h, int rx, int ry, int rw, int rh, uint32_t c) {
    for (int y = ry; y < ry + rh && y < h; y++) {
        if (y < 0) continue;
        for (int x = rx; x < rx + rw && x < w; x++) {
            if (x < 0) continue;
            p[y * w + x] = c;
        }
    }
}

static const uint8_t ui_font[][5] = {
    ['A'] = {0x7C,0x12,0x12,0x12,0x7C}, ['B'] = {0x7E,0x4A,0x4A,0x4A,0x34},
    ['C'] = {0x3C,0x42,0x42,0x42,0x24}, ['D'] = {0x7E,0x42,0x42,0x42,0x3C},
    ['E'] = {0x7E,0x4A,0x4A,0x4A,0x42}, ['F'] = {0x7E,0x0A,0x0A,0x0A,0x02},
    ['G'] = {0x3C,0x42,0x52,0x52,0x34}, ['H'] = {0x7E,0x08,0x08,0x08,0x7E},
    ['I'] = {0x42,0x42,0x7E,0x42,0x42}, ['J'] = {0x20,0x40,0x42,0x3E,0x02},
    ['K'] = {0x7E,0x08,0x14,0x22,0x40},
    ['L'] = {0x7E,0x40,0x40,0x40,0x40}, ['M'] = {0x7E,0x04,0x08,0x04,0x7E},
    ['N'] = {0x7E,0x04,0x08,0x10,0x7E}, ['O'] = {0x3C,0x42,0x42,0x42,0x3C},
    ['P'] = {0x7E,0x12,0x12,0x12,0x0C}, ['Q'] = {0x3C,0x42,0x52,0x22,0x5C},
    ['R'] = {0x7E,0x12,0x32,0x52,0x0C},
    ['S'] = {0x24,0x4A,0x4A,0x4A,0x30}, ['T'] = {0x02,0x02,0x7E,0x02,0x02},
    ['U'] = {0x3E,0x40,0x40,0x40,0x3E}, ['V'] = {0x1E,0x20,0x40,0x20,0x1E},
    ['W'] = {0x3E,0x40,0x30,0x40,0x3E}, ['X'] = {0x42,0x24,0x18,0x24,0x42},
    ['Y'] = {0x06,0x08,0x70,0x08,0x06}, ['Z'] = {0x62,0x52,0x4A,0x46,0x42},
    ['0'] = {0x3C,0x46,0x4A,0x52,0x3C}, ['1'] = {0x00,0x44,0x7E,0x40,0x00},
    ['2'] = {0x64,0x52,0x52,0x52,0x4C}, ['3'] = {0x22,0x42,0x4A,0x4A,0x36},
    ['4'] = {0x1E,0x10,0x10,0x7E,0x10}, ['5'] = {0x2E,0x4A,0x4A,0x4A,0x32},
    ['6'] = {0x3C,0x4A,0x4A,0x4A,0x30}, ['7'] = {0x02,0x62,0x12,0x0A,0x06},
    ['8'] = {0x34,0x4A,0x4A,0x4A,0x34}, ['9'] = {0x0C,0x52,0x52,0x52,0x3C},
    [' '] = {0,0,0,0,0}, [':'] = {0x00,0x28,0x00,0x00,0x00},
    ['/'] = {0x40,0x20,0x10,0x08,0x04}, ['-'] = {0x08,0x08,0x08,0x00,0x00},
    ['!'] = {0x00,0x00,0x5F,0x00,0x00}, ['.'] = {0x00,0x00,0x00,0x00,0x40},
    ['%'] = {0x62,0x14,0x08,0x14,0x46}, ['_'] = {0x40,0x40,0x40,0x40,0x40},
};

static void draw_txt(uint32_t *fb, int pw, int ph,
                     int x, int y, const char *text, uint32_t color) {
    for (int i = 0; text[i]; i++) {
        unsigned char ch = (unsigned char)text[i];
        if (ch >= sizeof(ui_font)/sizeof(ui_font[0])) continue;
        const uint8_t *glyph = ui_font[ch];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row))
                    put_px(fb, pw, ph, x + i * 6 + col, y + row, color);
            }
        }
    }
}

void droid_ui_init(DroidUIState *ui, int droid_idx) {
    if (!ui) return;
    memset(ui, 0, sizeof(*ui));
    ui->droid_idx = droid_idx;
    ui->active = true;
    ui->chip_slot = -1;
    ui->probe_droid = ui->probe_slot = -1;
}

void droid_ui_select_droid(DroidUIState *ui, int droid_idx) {
    if (!ui || droid_idx < 0 || droid_idx >= 4) return;
    int source_droid = ui->probe_droid, source_slot = ui->probe_slot;
    bool return_to_holomap = ui->return_to_holomap;
    droid_ui_init(ui, droid_idx);
    ui->return_to_holomap = return_to_holomap;
    ui->probe_droid = source_droid;
    ui->probe_slot = source_slot;
    if (source_droid >= 0) ui->ui_mode = DROID_UI_INVENTORY;
}

bool droid_ui_cancel_chip(DroidUIState *ui) {
    if (!ui || !ui->active || ui->chip_slot < 0 ||
        ui->chip_slot >= 10 + CAPTIVE_CARRIED_SLOT_COUNT) return false;
    ui->ui_mode = DROID_UI_INVENTORY;
    int slot = ui->chip_slot;
    ui->inventory_page = slot < 10 ? 0 : 1 + (slot - 10) / 10;
    ui->cursor = slot < 10 ? slot : (slot - 10) % 10;
    ui->chip_slot = -1;
    ui->entering_name = false;
    ui->name_entry[0] = '\0';
    return true;
}

bool droid_ui_cancel_probe(DroidUIState *ui) {
    if (!ui || ui->probe_droid < 0) return false;
    ui->probe_droid = ui->probe_slot = -1;
    return true;
}

bool droid_ui_take_probe_for_holomap(DroidUIState *ui, const GameState *gs,
                                     int *droid, int *slot) {
    if (!ui || !gs || !droid || !slot || !ui->active ||
        (!ui->return_to_holomap && !(gs->mode == STATE_INVENTORY &&
          gs->num_levels == 1 && gs->captive_runtime_active)) ||
        gs->game_type != GAME_CAPTIVE || ui->probe_droid < 0 || ui->probe_droid >= 4 ||
        ui->probe_slot < 0 || !captive_probe_at(&gs->droids[ui->probe_droid], (unsigned)ui->probe_slot))
        return false;
    *droid = ui->probe_droid;
    *slot = ui->probe_slot;
    droid_ui_cancel_probe(ui);
    return true;
}

static const char *body_part_names[] = {
    "HEAD", "TORSO", "L ARM", "R ARM", "L LEG", "R LEG"
};

enum {
    DROID_TABS_X = 24,
    DROID_TABS_Y = 153,
    DROID_TAB_WIDTH = 68,
    DROID_TAB_HEIGHT = 17,
    NAME_BUTTON_Y = 113,
    NAME_BUTTON_HEIGHT = 20,
    NAME_CONFIRM_X = 60,
    NAME_CANCEL_X = 165,
    NAME_BUTTON_WIDTH = 95
};

bool droid_ui_probe_holomap_target_at(int x, int y) {
    /* Match the command drawn at (28, 178), excluding ESC:CANCEL. */
    return x >= 28 && x < 82 && y >= 177 && y < 186;
}

int droid_ui_inventory_slot_at(int x, int y) {
    if (x < 164 || x >= 296 || y < 47 || y >= 148) return -1;
    int slot = (y - 47) / 10;
    return slot < 10 ? slot : -1;
}

bool droid_ui_move_inventory_slot(GameState *gs, int droid, int source, int destination) {
    return droid_ui_transfer_inventory_slot(gs, droid, source, droid, destination);
}

bool droid_ui_transfer_inventory_slot(GameState *gs, int source_droid, int source,
                                      int destination_droid, int destination) {
    if (!gs || gs->game_type != GAME_CAPTIVE || source_droid < 0 || source_droid >= 4 ||
        destination_droid < 0 || destination_droid >= 4 ||
        source < 0 || source >= 10 || destination < 0 || destination >= 10 ||
        (source_droid == destination_droid && source == destination)) return false;
    Droid *a = &gs->droids[source_droid];
    Droid *b = &gs->droids[destination_droid];
    uint8_t *from = &a->items[source];
    uint8_t *to = &b->items[destination];
    bool native_from = a->captive_components_valid && a->captive_components[source][1];
    bool native_to = b->captive_components_valid && b->captive_components[destination][1];
    /* Starting utility items can occupy a UI slot over a native component.
     * Moving the item to an empty slot must leave that component in place. */
    uint8_t utility_record[4];
    if (*from && *to && (native_from || native_to)) {
        uint8_t other_record[4];
        if (!captive_carried_item_record(*from, utility_record) ||
            !captive_carried_item_record(*to, other_record)) return false;
        uint8_t previous = *to;
        *to = *from;
        *from = previous;
        return true;
    }
    if (*from && !*to && native_from && !native_to &&
        captive_carried_item_record(*from, utility_record)) {
        bool adds_slot = a != b || (native_from && a->captive_components[source][1] > 24u);
        if (adds_slot && droid_captive_carried_count(b) >= CAPTIVE_CARRIED_SLOT_COUNT)
            return false;
        *to = *from;
        *from = 0u;
        return true;
    }
    if ((!*from && !native_from) || (*from && native_from) || (*to && native_to) ||
        (native_from && !b->captive_components_valid) ||
        (native_to && !a->captive_components_valid)) return false;
    bool carried_from = *from || (native_from && a->captive_components[source][1] > 24u);
    bool carried_to = *to || (native_to && b->captive_components[destination][1] > 24u);
    if (a != b && ((carried_from && !carried_to && droid_captive_carried_count(b) >= CAPTIVE_CARRIED_SLOT_COUNT) ||
                   (carried_to && !carried_from && droid_captive_carried_count(a) >= CAPTIVE_CARRIED_SLOT_COUNT)))
        return false;
    if (a->captive_components_valid && b->captive_components_valid) {
        uint8_t outgoing[4], incoming[4];
        memcpy(outgoing, a->captive_components[source], 4u);
        memcpy(incoming, b->captive_components[destination], 4u);
        bool from_energy = outgoing[1] >= 11u && outgoing[1] <= 20u;
        bool to_energy = incoming[1] >= 11u && incoming[1] <= 20u;
        /* 5D88 uses each original owner's energy before either slot moves.
         * Stage both records so a failed preparation leaves the swap intact. */
        if ((from_energy && !combat_captive_prepare_energy_transfer(a, outgoing)) ||
            (to_energy && !combat_captive_prepare_energy_transfer(b, incoming))) return false;
        memcpy(b->captive_components[destination], outgoing, 4u);
        memcpy(a->captive_components[source], incoming, 4u);
        if (from_energy || to_energy) {
            combat_captive_refresh_component_energy(a);
            if (a != b) combat_captive_refresh_component_energy(b);
        }
    }
    uint8_t previous = *to;
    *to = *from;
    *from = previous;
    return true;
}

/* Convert a UI slot to its complete packed representation before swapping. */
static bool droid_ui_read_carried_slot(const Droid *d, int slot, uint8_t raw[4]) {
    memset(raw, 0, 4u);
    if (slot < 10) {
        if (d->items[slot]) return captive_carried_item_record(d->items[slot], raw);
        memcpy(raw, d->captive_components[slot], 4u);
    } else memcpy(raw, d->captive_carried_extra[slot - 10], 4u);
    return true;
}

static void droid_ui_write_carried_slot(Droid *d, int slot, const uint8_t raw[4]) {
    if (slot >= 10) {
        memcpy(d->captive_carried_extra[slot - 10], raw, 4u);
        return;
    }
    d->items[slot] = captive_carried_record_item(raw);
    if (d->items[slot]) memset(d->captive_components[slot], 0, 4u);
    else memcpy(d->captive_components[slot], raw, 4u);
}

bool droid_ui_transfer_carried_slot(GameState *gs, int sd, int source, int dd, int dest) {
    if (!gs || gs->game_type != GAME_CAPTIVE || sd < 0 || sd >= 4 || dd < 0 || dd >= 4 ||
        source < 0 || source >= 10 + (int)CAPTIVE_CARRIED_SLOT_COUNT || dest < 0 ||
        dest >= 10 + (int)CAPTIVE_CARRIED_SLOT_COUNT || (sd == dd && source == dest))
        return false;
    if (source < 10 && dest < 10)
        return droid_ui_transfer_inventory_slot(gs, sd, source, dd, dest);
    Droid *a = &gs->droids[sd], *b = &gs->droids[dd];
    if (!a->captive_components_valid || !b->captive_components_valid) return false;
    /* Preserve installed components beneath utility items when crossing banks. */
    if (source < 10 && dest >= 10 && a->items[source] && a->captive_components[source][1] &&
        b->captive_carried_extra[dest - 10][1]) {
        uint8_t outgoing[4];
        uint8_t incoming = captive_carried_record_item(b->captive_carried_extra[dest - 10]);
        if (!incoming || !captive_carried_item_record(a->items[source], outgoing)) return false;
        a->items[source] = incoming;
        memcpy(b->captive_carried_extra[dest - 10], outgoing, 4u);
        return true;
    }
    if (source >= 10 && dest < 10 && b->items[dest] && b->captive_components[dest][1]) {
        uint8_t outgoing = captive_carried_record_item(a->captive_carried_extra[source - 10]);
        uint8_t incoming[4];
        if (!outgoing || !captive_carried_item_record(b->items[dest], incoming)) return false;
        memcpy(a->captive_carried_extra[source - 10], incoming, 4u);
        b->items[dest] = outgoing;
        return true;
    }
    if (source < 10 && dest >= 10 && a->items[source] &&
        a->captive_components[source][1] && !b->captive_carried_extra[dest - 10][1]) {
        uint8_t raw[4];
        if (!captive_carried_item_record(a->items[source], raw) ||
            ((sd != dd || a->captive_components[source][1] > 24u) &&
             droid_captive_carried_count(b) >= CAPTIVE_CARRIED_SLOT_COUNT)) return false;
        memcpy(b->captive_carried_extra[dest - 10], raw, 4u);
        a->items[source] = 0u;
        return true;
    }
    uint8_t outgoing[4], incoming[4];
    if (!droid_ui_read_carried_slot(a, source, outgoing) || !outgoing[1] ||
        !droid_ui_read_carried_slot(b, dest, incoming)) return false;
    bool from_installed = source < 10 && !a->items[source] && outgoing[1] <= 24u;
    bool to_installed = dest < 10 && !b->items[dest] && incoming[1] && incoming[1] <= 24u;
    if ((from_installed && !combat_captive_prepare_energy_transfer(a, outgoing)) ||
        (to_installed && !combat_captive_prepare_energy_transfer(b, incoming))) return false;
    /* Stage both owners so capacity and energy updates are atomic, including
     * swaps within the same droid. */
    Droid next_a = *a, next_b = *b;
    Droid *target = sd == dd ? &next_a : &next_b;
    droid_ui_write_carried_slot(&next_a, source, incoming);
    droid_ui_write_carried_slot(target, dest, outgoing);
    if (droid_captive_carried_count(&next_a) > CAPTIVE_CARRIED_SLOT_COUNT ||
        (sd != dd && droid_captive_carried_count(&next_b) > CAPTIVE_CARRIED_SLOT_COUNT))
        return false;
    bool installs_component = (dest < 10 && outgoing[1] <= 24u) ||
                              (source < 10 && incoming[1] && incoming[1] <= 24u);
    if (from_installed || to_installed || installs_component) {
        combat_captive_refresh_component_energy(&next_a);
        if (sd != dd) combat_captive_refresh_component_energy(&next_b);
    }
    *a = next_a;
    if (sd != dd) *b = next_b;
    return true;
}

int droid_ui_probe_slot_at(const DroidUIState *ui, const GameState *gs, int x, int y) {
    if (!ui || !gs || !ui->active || ui->entering_name ||
        gs->game_type != GAME_CAPTIVE || ui->droid_idx < 0 || ui->droid_idx >= 4) return -1;
    int slot = droid_ui_inventory_slot_at(x, y);
    if (slot < 0) return -1;
    unsigned encoded = ui->inventory_page > 0
        ? 10u + (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)slot : (unsigned)slot;
    return captive_probe_at(&gs->droids[ui->droid_idx], encoded) ? (int)encoded : -1;
}

bool droid_ui_drop_probe(DroidUIState *ui, GameState *gs, int slot) {
    if (!ui || !gs || !ui->active || ui->entering_name || gs->game_type != GAME_CAPTIVE ||
        ui->ui_mode != DROID_UI_INVENTORY || ui->droid_idx < 0 || ui->droid_idx >= 4 ||
        ui->probe_droid < 0 || ui->probe_droid >= 4 || ui->probe_slot < 0 ||
        slot < 0 || slot >= 10) return false;
    const Droid *source = &gs->droids[ui->probe_droid];
    if (!captive_probe_at(source, (unsigned)ui->probe_slot) ||
        droid_inventory_slot_occupied(&gs->droids[ui->droid_idx], (unsigned)slot)) return false;
    if (ui->probe_slot >= 10) {
        Droid *from = &gs->droids[ui->probe_droid];
        if (ui->probe_droid != ui->droid_idx &&
            droid_captive_carried_count(&gs->droids[ui->droid_idx]) >= CAPTIVE_CARRIED_SLOT_COUNT)
            return false;
        gs->droids[ui->droid_idx].items[slot] = ITEM_ID_PLANET_PROBE;
        memset(from->captive_carried_extra[ui->probe_slot - 10], 0, 4u);
        droid_ui_cancel_probe(ui);
        return true;
    }
    /* Probe dragging uses the same capacity and packed-record checks as
     * ordinary inventory transfers. Keep the pending drag on failure. */
    if (!droid_ui_transfer_inventory_slot(gs, ui->probe_droid, ui->probe_slot,
                                          ui->droid_idx, slot)) return false;
    droid_ui_cancel_probe(ui);
    return true;
}

bool droid_ui_head_socket_at(int x, int y) {
    return x >= 24 && x < 160 && y >= 47 && y < 57;
}

bool droid_ui_drop_chip_on_head(DroidUIState *ui, const GameState *gs,
                               int source_droid, int source_slot, int x, int y) {
    if (!ui || !gs || !ui->active || ui->entering_name ||
        gs->game_type != GAME_CAPTIVE || ui->chip_slot >= 0 || ui->probe_droid >= 0 ||
        source_droid < 0 || source_droid >= 4 || ui->droid_idx != source_droid ||
        source_slot < 0 || source_slot >= 10 + (int)CAPTIVE_CARRIED_SLOT_COUNT ||
        !droid_ui_head_socket_at(x, y))
        return false;
    const Droid *d = &gs->droids[source_droid];
    if (!captive_droid_chip_available(d, (unsigned)source_slot)) return false;
    ui->chip_slot = source_slot;
    ui->ui_mode = DROID_UI_EQUIP;
    ui->inventory_page = 0;
    ui->cursor = 0;
    ui->entering_name = true;
    ui->name_entry[0] = '\0';
    return true;
}

int droid_ui_party_slot_at(int x, int y) {
    if (y < DROID_TABS_Y || y >= DROID_TABS_Y + DROID_TAB_HEIGHT ||
        x < DROID_TABS_X || x >= DROID_TABS_X + 4 * DROID_TAB_WIDTH ||
        (x - DROID_TABS_X) % DROID_TAB_WIDTH >= DROID_TAB_WIDTH - 2) return -1;
    return (x - DROID_TABS_X) / DROID_TAB_WIDTH;
}

int droid_ui_party_record(const GameState *gs, int slot) {
    if (!gs || slot < 0 || slot >= 4) return -1;
    if (gs->game_type != GAME_CAPTIVE) return slot;
    return gs->captive_party_order[slot] < 4u ? gs->captive_party_order[slot] : -1;
}

int droid_ui_party_slot(const GameState *gs, int record) {
    if (!gs || record < 0 || record >= 4) return -1;
    int slot = -1;
    for (int i = 0; i < 4; ++i) {
        if (droid_ui_party_record(gs, i) != record) continue;
        if (slot >= 0) return -1;
        slot = i;
    }
    return slot;
}

bool droid_ui_swap_party_slots(GameState *gs, int first, int second) {
    if (!gs || gs->game_type != GAME_CAPTIVE || first < 0 || first >= 4 ||
        second < 0 || second >= 4 || first == second) return false;
    uint8_t seen = 0u;
    for (unsigned i = 0u; i < 4u; ++i) {
        unsigned value = gs->captive_party_order[i];
        if (value >= 4u || (seen & (1u << value))) return false;
        seen |= (uint8_t)(1u << value);
    }
    uint8_t previous = gs->captive_party_order[first];
    gs->captive_party_order[first] = gs->captive_party_order[second];
    gs->captive_party_order[second] = previous;
    return true;
}

void droid_ui_render(const DroidUIState *ui, const GameState *gs,
                     const ItemDatabase *db, uint32_t *pixels, int width, int height,
                     const uint8_t *module, size_t module_size) {
    if (!ui || !gs || !db || !pixels || width <= 0 || height <= 0 ||
        ui->droid_idx < 0 || ui->droid_idx >= 4) return;
    // Dark overlay
    size_t pixel_count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = (pixels[i] & 0xFF000000) | ((pixels[i] & 0xFEFEFE) >> 1);

    const Droid *d = &gs->droids[ui->droid_idx];

    // Panel background
    int px = 20, py = 10, pw = 280, ph = 180;
    fill(pixels, width, height, px, py, pw, ph, 0xFF0A0A2A);

    // Border
    for (int x = px; x < px + pw; x++) {
        put_px(pixels, width, height, x, py, 0xFF4444AA);
        put_px(pixels, width, height, x, py + ph - 1, 0xFF4444AA);
    }
    for (int y = py; y < py + ph; y++) {
        put_px(pixels, width, height, px, y, 0xFF4444AA);
        put_px(pixels, width, height, px + pw - 1, y, 0xFF4444AA);
    }

    // Droid name and stats
    char buf[64];
    int slot = droid_ui_party_slot(gs, ui->droid_idx);
    snprintf(buf, sizeof(buf), "DROID %d: %s", slot + 1, d->name);
    draw_txt(pixels, width, height, px + 8, py + 4, buf, 0xFFFFAA00);

    snprintf(buf, sizeof(buf), "HP:%d/%d  EN:%d/%d  LV:%u  XP:%u",
             d->hp, d->hp_max, d->energy, d->energy_max,
             (unsigned)xp_to_display_level(d->xp), (unsigned)d->xp);
    draw_txt(pixels, width, height, px + 8, py + 14, buf, 0xFFAAAAFF);

    // Equipment section
    draw_txt(pixels, width, height, px + 8, py + 28, _("EQUIPMENT"), 0xFF88FF88);

    // Body parts
    for (int i = 0; i < 6; i++) {
        int iy = py + 38 + i * 10;
        bool sel = (ui->ui_mode == DROID_UI_EQUIP && ui->cursor == i);
        if (sel) fill(pixels, width, height, px + 4, iy - 1, pw/2 - 8, 10, 0xFF222266);

        const Item *item = d->body_parts[i] ? item_db_get(db, d->body_parts[i]) : NULL;
        int pct = d->body_part_hp[i] * 100 / 255;
        snprintf(buf, sizeof(buf), "%s: %s %d%%", body_part_names[i],
                 item ? item->name : _("EMPTY"), pct);
        uint32_t color = sel ? 0xFFFFFF00 : (pct > 50 ? 0xFFCCCCCC :
                          (pct > 20 ? 0xFFAAAA00 : 0xFFFF4444));
        draw_txt(pixels, width, height, px + 8, iy, buf, color);
    }

    // Weapons
    for (int i = 0; i < 2; i++) {
        int iy = py + 38 + (6 + i) * 10;
        bool sel = (ui->ui_mode == DROID_UI_EQUIP && ui->cursor == 6 + i);
        if (sel) fill(pixels, width, height, px + 4, iy - 1, pw/2 - 8, 10, 0xFF222266);

        const Item *item = d->weapons[i] ? item_db_get(db, d->weapons[i]) : NULL;
        snprintf(buf, sizeof(buf), "%s HAND: %s", i == 0 ? "L" : "R",
                 item ? item->name : _("EMPTY"));
        draw_txt(pixels, width, height, px + 8, iy, buf,
                 sel ? 0xFFFFFF00 : 0xFFCCCCCC);
    }
    {
        int iy = py + 38 + 8 * 10;
        bool sel = (ui->ui_mode == DROID_UI_EQUIP && ui->cursor == 8);
        if (sel) fill(pixels, width, height, px + 4, iy - 1, pw/2 - 8, 10, 0xFF222266);
        const Item *item = d->shield ? item_db_get(db, d->shield) : NULL;
        snprintf(buf, sizeof(buf), "SHIELD: %s %d/%d",
                 item ? item->name : _("EMPTY"), d->shield_hp,
                 item ? item->defense : 0);
        draw_txt(pixels, width, height, px + 8, iy, buf,
                 sel ? 0xFFFFFF00 : 0xFFCCCCCC);
    }

    // Inventory section (right side)
    unsigned condition;
    if (gs->game_type == GAME_CAPTIVE && !ui->inventory_page && d->captive_components_valid &&
        ui->ui_mode == DROID_UI_INVENTORY && ui->cursor >= 0 && ui->cursor < 10 &&
        !d->items[ui->cursor] &&
        captive_combat_condition_percent(d->captive_components[ui->cursor], &condition)) {
        snprintf(buf, sizeof(buf), "%s %u%%", _("INVENTORY"), condition);
        draw_txt(pixels, width, height, px + pw/2 + 8, py + 28, buf, 0xFF88FF88);
    } else {
        draw_txt(pixels, width, height, px + pw/2 + 8, py + 28, _("INVENTORY"), 0xFF88FF88);
    }

    for (int i = 0; i < 10; i++) {
        int iy = py + 38 + i * 10;
        bool sel = (ui->ui_mode == DROID_UI_INVENTORY && ui->cursor == i);
        if (sel) fill(pixels, width, height, px + pw/2 + 4, iy - 1, pw/2 - 8, 10, 0xFF222266);

        if (gs->game_type == GAME_CAPTIVE && ui->inventory_page > 0) {
            unsigned slot = (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)i;
            const uint8_t *raw = slot < CAPTIVE_CARRIED_SLOT_COUNT ? d->captive_carried_extra[slot] : NULL;
            unsigned index;
            uint16_t selection, variant;
            char label[48];
            if (raw && raw[1] && captive_shop_decode(raw, &index, &selection, &variant) &&
                captive_shop_label(module, module_size, index, label, sizeof(label)))
                snprintf(buf, sizeof(buf), "%u: %.15s", slot + 1u, label);
            else if (raw && raw[1]) snprintf(buf, sizeof(buf), "%u: ITEM %u", slot + 1u, raw[1]);
            else if (raw) snprintf(buf, sizeof(buf), "%u: ---", slot + 1u);
            else snprintf(buf, sizeof(buf), "---");
            draw_txt(pixels, width, height, px + pw/2 + 8, iy, buf,
                     sel ? 0xFFFFFF00 : 0xFFAAAAAA);
            continue;
        }
        uint8_t display_id = gs->game_type == GAME_CAPTIVE
            ? captive_primary_carried_item(d, (unsigned)i) : d->items[i];
        const Item *item = display_id ? item_db_get(db, display_id) : NULL;
        if (!item && gs->game_type == GAME_CAPTIVE && d->captive_components_valid &&
            d->captive_components[i][1]) {
            const uint8_t *raw = d->captive_components[i];
            unsigned index;
            uint16_t selection, variant;
            char label[48];
            if (captive_shop_decode(raw, &index, &selection, &variant) &&
                captive_shop_label(module, module_size, index, label, sizeof(label)))
                snprintf(buf, sizeof(buf), "%d: %.15s", i + 1, label);
            else
                snprintf(buf, sizeof(buf), "%d: %s %u", i + 1, _("COMPONENT"),
                         (unsigned)raw[1]);
        } else
            snprintf(buf, sizeof(buf), "%d: %s", i + 1, item ? item->name : "---");
        draw_txt(pixels, width, height, px + pw/2 + 8, iy, buf,
                 sel ? 0xFFFFFF00 : 0xFFAAAAAA);
    }

    /* Keep the selector visible for mouse and keyboard users alike. */
    for (int i = 0; gs->game_type == GAME_CAPTIVE && i < 4; ++i) {
        int x = DROID_TABS_X + i * DROID_TAB_WIDTH;
        unsigned record = gs->captive_party_order[i];
        if (record >= 4u) continue;
        bool selected = record == (unsigned)ui->droid_idx;
        fill(pixels, width, height, x, DROID_TABS_Y,
             DROID_TAB_WIDTH - 2, DROID_TAB_HEIGHT,
             selected ? 0xFF222266 : 0xFF15153A);
        snprintf(buf, sizeof(buf), "DROID %d", i + 1);
        draw_txt(pixels, width, height, x + 7, DROID_TABS_Y + 5, buf,
                 selected ? 0xFFFFFF00 : 0xFFAAAAAA);
    }

    // The name dialog also provides controls on devices without a keyboard
    // Return or Escape key.
    if (ui->entering_name) {
        fill(pixels, width, height, 40, 56, 240, 85, 0xFF4444AA);
        fill(pixels, width, height, 42, 58, 236, 81, 0xFF0A0A2A);
        draw_txt(pixels, width, height, 52, 66, _("NAME YOUR CHARACTER"), 0xFFFFFF00);
        fill(pixels, width, height, 50, 79, 220, 22, 0xFF222266);
        snprintf(buf, sizeof(buf), "%s_", ui->name_entry);
        draw_txt(pixels, width, height, 56, 86, buf, 0xFFFFFFFF);
        fill(pixels, width, height, NAME_CONFIRM_X, NAME_BUTTON_Y,
             NAME_BUTTON_WIDTH, NAME_BUTTON_HEIGHT, 0xFF222266);
        fill(pixels, width, height, NAME_CANCEL_X, NAME_BUTTON_Y,
             NAME_BUTTON_WIDTH, NAME_BUTTON_HEIGHT, 0xFF222266);
        draw_txt(pixels, width, height, NAME_CONFIRM_X + 12, NAME_BUTTON_Y + 6,
                 _("CONFIRM"), 0xFFFFFF00);
        draw_txt(pixels, width, height, NAME_CANCEL_X + 12, NAME_BUTTON_Y + 6,
                 _("CANCEL"), 0xFFFFFFFF);
    } else if (ui->probe_droid >= 0) {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 gs->game_type == GAME_CAPTIVE &&
                 (ui->return_to_holomap || gs->captive_runtime_active)
                     ? _("H:HOLOMAP ESC:CANCEL") :
                       _("SELECT EMPTY SLOT TO MOVE PROBE"), 0xFFFFFF00);
    } else if (ui->chip_slot >= 0) {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 _("SELECT HEAD SOCKET  ESC:CANCEL"), 0xFFFFFF00);
    } else if (gs->game_type == GAME_CAPTIVE && ui->inventory_page > 0) {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 _("P:PROBE U:USE D:DROP ENTER:SWAP"), 0xFFFFFF00);
    } else if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
               !ui->return_to_holomap && combat_captive_components_ready() &&
               ui->ui_mode == DROID_UI_INVENTORY && ui->cursor >= 0 && ui->cursor < 10 &&
               d->captive_components_valid && d->captive_components[ui->cursor][1] &&
               !d->items[ui->cursor]) {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 _("U:BATTERY D:DROP ESC:CLOSE"), 0xFFFFFF00);
    } else if (gs->game_type == GAME_CAPTIVE && ui->droid_idx >= 0 &&
               ui->droid_idx < 4 && !gs->droids[ui->droid_idx].chip_installed &&
               ui->ui_mode == DROID_UI_INVENTORY && ui->cursor >= 0 &&
               ui->cursor < 10 &&
               captive_droid_chip_available(&gs->droids[ui->droid_idx], (unsigned)ui->cursor)) {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 _("ENTER:SELECT DROID CHIP  ESC:CLOSE"), 0xFFFFFF00);
    } else {
        draw_txt(pixels, width, height, px + 8, py + ph - 12,
                 _("TAB:SWITCH ENTER:EQUIP/USE ESC:CLOSE"), 0xFF666688);
    }
    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY) {
        snprintf(buf, sizeof(buf), "[%d>]", ui->inventory_page + 1);
        fill(pixels, width, height, 270, 178, 26, 12, 0xFF222266);
        draw_txt(pixels, width, height, 272, 180, buf, 0xFFFFFF00);
    }
}

/* Touch-only name entry. Each cell has a gap so adjacent keys do not overlap. */
static const char touch_name_keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 =./";

int droid_ui_touch_name_key_at(int x, int y) {
    /* Keep deletion available above the character grid. */
    if (x >= 262 && x < 310 && y >= 21 && y < 43) return 0x08;
    if (y >= 48 && y < 152 && x >= 10 && x < 310) {
        int col = (x - 10) / 30, row = (y - 48) / 26;
        if ((x - 10) % 30 >= 28 || (y - 48) % 26 >= 24) return 0;
        int index = row * 10 + col;
        if (index < (int)sizeof(touch_name_keys) - 1) return touch_name_keys[index];
        return 0;
    }
    if (y >= 164 && y < 194) {
        if (x >= 10 && x < 154) return 0x0d;
        if (x >= 166 && x < 310) return 0x1b;
    }
    return 0;
}

void droid_ui_render_touch_name(const DroidUIState *ui, uint32_t *pixels, int width, int height) {
    if (!ui || !ui->entering_name || !pixels || width != 320 || height != 200) return;
    fill(pixels, width, height, 0, 0, width, height, 0xFF0A0A2A);
    draw_txt(pixels, width, height, 12, 8, _("NAME YOUR CHARACTER"), 0xFFFFFF00);
    fill(pixels, width, height, 10, 21, 300, 22, 0xFF222266);
    char entry[DROID_NAME_CAPACITY + 1];
    snprintf(entry, sizeof(entry), "%s_", ui->name_entry);
    draw_txt(pixels, width, height, 16, 28, entry, 0xFFFFFFFF);
    fill(pixels, width, height, 262, 21, 48, 22, 0xFF222266);
    draw_txt(pixels, width, height, 272, 28, "DEL", 0xFFFFFFFF);
    for (int i = 0; i < 40; ++i) {
        int x = 10 + (i % 10) * 30, y = 48 + (i / 10) * 26;
        fill(pixels, width, height, x, y, 28, 24, 0xFF222266);
        char label[5] = {0};
        if (i == 36) snprintf(label, sizeof(label), "SP");
        else if (i < (int)sizeof(touch_name_keys) - 1) label[0] = touch_name_keys[i];
        draw_txt(pixels, width, height, x + 5, y + 8, label, 0xFFFFFFFF);
    }
    fill(pixels, width, height, 10, 164, 144, 30, 0xFF222266);
    fill(pixels, width, height, 166, 164, 144, 30, 0xFF222266);
    draw_txt(pixels, width, height, 20, 175, _("CONFIRM"), 0xFFFFFF00);
    draw_txt(pixels, width, height, 176, 175, _("CANCEL"), 0xFFFFFFFF);
}

bool droid_ui_name_click(DroidUIState *ui, GameState *gs, int x, int y) {
    if (!ui || !gs || !ui->entering_name ||
        y < NAME_BUTTON_Y || y >= NAME_BUTTON_Y + NAME_BUTTON_HEIGHT) return false;
    if (x >= NAME_CONFIRM_X && x < NAME_CONFIRM_X + NAME_BUTTON_WIDTH)
        return droid_ui_name_key(ui, gs, 0x0D);
    if (x >= NAME_CANCEL_X && x < NAME_CANCEL_X + NAME_BUTTON_WIDTH)
        return droid_ui_name_key(ui, gs, 0x1B);
    return false;
}

bool droid_ui_name_key(DroidUIState *ui, GameState *gs, int key) {
    if (!ui || !gs || !ui->active || !ui->entering_name ||
        ui->droid_idx < 0 || ui->droid_idx >= 4) return false;
    if (key == 0x1B) {
        return droid_ui_cancel_chip(ui);
    }
    size_t length = strlen(ui->name_entry);
    if (key == 0x0D) {
        if (ui->chip_slot < 0 || !captive_droid_connect_chip(
                &gs->droids[ui->droid_idx], (unsigned)ui->chip_slot,
                ui->name_entry)) return false;
        ui->entering_name = false;
        ui->chip_slot = -1;
        ui->name_entry[0] = '\0';
        return true;
    }
    if (key == 0x08 && length > 0) {
        ui->name_entry[length - 1] = '\0';
        return true;
    }
    if (key >= 'a' && key <= 'z') key = key - 'a' + 'A';
    if (length < DROID_NAME_MAX_LENGTH &&
        ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ||
         key == ' ' || key == '=' || key == '.' || key == '/')) {
        ui->name_entry[length] = (char)key;
        ui->name_entry[length + 1] = '\0';
        return true;
    }
    return false;
}

void droid_recalc_weapon_damage(Droid *d, const ItemDatabase *db) {
    if (!d || !db) return;
    uint16_t best = 0;
    int best_damage = 0;
    for (int w = 0; w < 2; w++) {
        if (d->weapons[w] == 0) continue;
        const Item *item = item_db_get(db, d->weapons[w]);
        if (!item) continue;
        /* Combat stores both components in one byte.  Do not let a malformed
         * signed database value wrap into a high-damage weapon. */
        if (item->damage_min < 0 || item->damage_min > UINT8_MAX ||
            item->damage_max < 0 || item->damage_max > UINT8_MAX)
            continue;
        uint8_t lo = (uint8_t)item->damage_min;
        uint8_t hi = (uint8_t)item->damage_max;
        uint16_t encoded = (uint16_t)lo | ((uint16_t)hi << 8);
        int damage = (int)lo * (int)hi;
        if (damage > best_damage || (damage == best_damage && encoded > best)) {
            best_damage = damage;
            best = encoded;
        }
    }
    d->weapon_damage = best;
}

/* Keep the live energy and its native component record in sync. */
static bool droid_ui_charge_battery(GameState *gs, Droid *d) {
    if (d->captive_components_valid && d->captive_disabled) return false;
    if (d->energy < 0 || d->energy_max < 0 || d->energy >= d->energy_max)
        return false;
    int charged = (int)d->energy + 50;
    if (charged > d->energy_max) charged = d->energy_max;
    if (charged > INT16_MAX) charged = INT16_MAX;
    d->energy = charged;
    if (charged == d->energy_max) d->captive_energy_fraction = 0u;
    combat_captive_sync_energy(d);
    combat_captive_resolve_disabled(gs);
    return true;
}

bool droid_ui_handle_key(DroidUIState *ui, GameState *gs, const ItemDatabase *db, int key) {
    if (!ui || !gs || !db || !ui->active || ui->droid_idx < 0 || ui->droid_idx >= 4 ||
        ui->cursor < 0 ||
        (ui->ui_mode != DROID_UI_EQUIP && ui->ui_mode != DROID_UI_INVENTORY)) return false;
    int max_cursor = (ui->ui_mode == DROID_UI_EQUIP) ? 8 : 9;
    if (ui->cursor > max_cursor) return false;
    if (ui->entering_name) return false;

    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
        ui->chip_slot < 0 && (key == '[' || key == ']')) {
        if (!ui->inventory_page) ui->inventory_anchor = ui->cursor;
        ui->inventory_page = (ui->inventory_page + (key == ']' ? 1 : 3)) % 4;
        ui->cursor = ui->inventory_page ? 0 : ui->inventory_anchor;
        return true;
    }
    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
        key == 'u' && ui->probe_droid < 0 && ui->chip_slot < 0) {
        Droid *d = &gs->droids[ui->droid_idx];
        if (!d->captive_components_valid) return false;
        uint8_t *raw;
        if (ui->inventory_page > 0) {
            unsigned slot = (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)ui->cursor;
            if (slot >= CAPTIVE_CARRIED_SLOT_COUNT) return false;
            raw = d->captive_carried_extra[slot];
        } else {
            if (d->items[ui->cursor]) return false;
            raw = d->captive_components[ui->cursor];
        }
        if (raw[1] != 26u || !droid_ui_charge_battery(gs, d)) return false;
        memset(raw, 0, 4u);
        return true;
    }
    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY && ui->inventory_page > 0) {
        unsigned slot = (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)ui->cursor;
        if (key == 0x50) { if (ui->cursor > 0) --ui->cursor; return true; }
        if (key == 0x51) { if (slot + 1u < CAPTIVE_CARRIED_SLOT_COUNT && ui->cursor < 9) ++ui->cursor; return true; }
        if (key == 'd') return !ui->return_to_holomap &&
            combat_captive_drop_carried_extra(gs, (unsigned)ui->droid_idx, slot);
        if (key == 'p' && ui->probe_droid < 0 && slot < CAPTIVE_CARRIED_SLOT_COUNT &&
            captive_probe_at(&gs->droids[ui->droid_idx], 10u + slot)) {
            ui->probe_droid = ui->droid_idx;
            ui->probe_slot = (int)(10u + slot);
            return true;
        }
        if (key == 0x0D && slot < CAPTIVE_CARRIED_SLOT_COUNT) {
            Droid *d = &gs->droids[ui->droid_idx];
            if (ui->probe_droid >= 0) {
                if (ui->probe_droid == ui->droid_idx && ui->probe_slot == (int)(10u + slot))
                    return droid_ui_cancel_probe(ui);
                return false;
            }
            if (captive_droid_chip_available(d, 10u + slot)) {
                ui->chip_slot = (int)(10u + slot);
                ui->ui_mode = DROID_UI_EQUIP;
                ui->inventory_page = 0;
                ui->cursor = 0;
                return true;
            }
            unsigned anchor = (unsigned)ui->inventory_anchor;
            if (!d->captive_components_valid || anchor >= 10u) return false;
            uint8_t *incoming = d->captive_carried_extra[slot];
            uint8_t previous[4] = {0};
            bool installed = !d->items[anchor] && d->captive_components[anchor][1] &&
                             d->captive_components[anchor][1] <= 24u;
            if (installed) {
                /* Moving an installed record into the carried bank consumes
                 * a carried slot unless another component takes its place. */
                if ((!incoming[1] || incoming[1] > 24u) &&
                    droid_captive_carried_count(d) >= CAPTIVE_CARRIED_SLOT_COUNT && !incoming[1])
                    return false;
                if (incoming[1] > 24u &&
                    droid_captive_carried_count(d) >= CAPTIVE_CARRIED_SLOT_COUNT) return false;
            }
            if (d->items[anchor]) {
                if (!captive_carried_item_record(d->items[anchor], previous)) return false;
            } else {
                memcpy(previous, d->captive_components[anchor], 4u);
                if (installed && !combat_captive_prepare_energy_transfer(d, previous)) return false;
            }
            bool incoming_energy = incoming[1] >= 11u && incoming[1] <= 20u;
            uint8_t id = captive_carried_record_item(incoming);
            d->items[anchor] = id;
            if (id) memset(d->captive_components[anchor], 0, 4u);
            else memcpy(d->captive_components[anchor], incoming, 4u);
            memcpy(incoming, previous, 4u);
            if (installed || incoming_energy) combat_captive_refresh_component_energy(d);
            return true;
        }
        if (key != 0x09) return false;
    }

    switch (key) {
        case 'd':
            return gs->game_type == GAME_CAPTIVE && !ui->return_to_holomap &&
                ui->ui_mode == DROID_UI_INVENTORY &&
                ui->probe_droid < 0 && ui->chip_slot < 0 &&
                combat_captive_drop_inventory_component(gs, (unsigned)ui->droid_idx,
                                                       (unsigned)ui->cursor);
        case 0x50:
            if (ui->cursor > 0) ui->cursor--;
            return true;
        case 0x51:
            if (ui->cursor < max_cursor) ui->cursor++;
            return true;
        case 0x09:
            ui->ui_mode = (ui->ui_mode == DROID_UI_EQUIP) ?
                          DROID_UI_INVENTORY : DROID_UI_EQUIP;
            ui->cursor = 0;
            ui->inventory_page = 0;
            return true;
        case 0x0D: {
            Droid *d = &gs->droids[ui->droid_idx];
            if (gs->game_type == GAME_CAPTIVE && ui->probe_droid >= 0) {
                if (ui->probe_droid >= 4 || ui->probe_slot < 0 ||
                    !captive_probe_at(&gs->droids[ui->probe_droid], (unsigned)ui->probe_slot)) {
                    droid_ui_cancel_probe(ui);
                    return false;
                }
                if (ui->ui_mode != DROID_UI_INVENTORY || ui->inventory_page) return false;
                if (ui->probe_droid == ui->droid_idx && ui->probe_slot == ui->cursor)
                    return droid_ui_cancel_probe(ui);
                return droid_ui_drop_probe(ui, gs, ui->cursor);
            }
            if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
                captive_probe_at(d, (unsigned)ui->cursor)) {
                ui->probe_droid = ui->droid_idx;
                ui->probe_slot = ui->cursor;
                return true;
            }
            /* Keep the pending chip transaction intact until the head
             * socket is selected or the player cancels it. */
            if (gs->game_type == GAME_CAPTIVE && ui->chip_slot >= 0) {
                if (!captive_droid_chip_available(d, (unsigned)ui->chip_slot)) {
                    ui->chip_slot = -1;
                    return false;
                }
                if (ui->ui_mode != DROID_UI_EQUIP || ui->cursor != 0)
                    return false;
                ui->entering_name = true;
                ui->name_entry[0] = '\0';
                return true;
            }
            if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
                captive_droid_chip_available(d, (unsigned)ui->cursor)) {
                ui->chip_slot = ui->cursor;
                ui->ui_mode = DROID_UI_EQUIP;
                ui->cursor = 0;
                return true;
            }
            if (ui->ui_mode == DROID_UI_INVENTORY) {
                uint8_t item_id = d->items[ui->cursor];
                /* A native battery keeps its condition bytes until consumed.
                 * Other packed records must not be reduced to a UI item ID. */
                bool native_battery = !item_id && gs->game_type == GAME_CAPTIVE &&
                    d->captive_components_valid && d->captive_components[ui->cursor][1] == 26u;
                if (native_battery) item_id = 8u;
                if (item_id == 0) return true;
                const Item *use_item = item_db_get(db, item_id);
                if (!use_item) return false;
                if (use_item && use_item->category == ITEM_BATTERY) {
                    if (!droid_ui_charge_battery(gs, d)) return false;
                    if (native_battery) memset(d->captive_components[ui->cursor], 0, 4u);
                    else d->items[ui->cursor] = 0;
                    return true;
                }
                if (use_item && use_item->category >= ITEM_ARMOR_HEAD &&
                    use_item->category <= ITEM_ARMOR_HAND) {
                    int slot = use_item->category - ITEM_ARMOR_HEAD;
                    if (slot >= 0 && slot < 6) {
                        uint8_t old = d->body_parts[slot];
                        d->body_parts[slot] = item_id;
                        d->body_part_hp[slot] = 255;
                        d->items[ui->cursor] = old;
                        return true;
                    }
                }
                if (use_item->category == ITEM_SHIELD) {
                    /* Shield durability is signed in the runtime state; reject
                     * malformed database records instead of equipping a shield
                     * that starts with negative durability. */
                    if (use_item->defense < 0) return false;
                    uint8_t old = d->shield;
                    d->shield = item_id;
                    d->shield_hp = use_item->defense;
                    d->items[ui->cursor] = old;
                    return true;
                }
                if (use_item->category < ITEM_WEAPON_MELEE ||
                    use_item->category > ITEM_WEAPON_SPRAY)
                    return false;
                for (int w = 0; w < 2; w++) {
                    if (d->weapons[w] == 0) {
                        d->weapons[w] = item_id;
                        d->items[ui->cursor] = 0;
                        droid_recalc_weapon_damage(d, db);
                        return true;
                    }
                }
                uint8_t old = d->weapons[0];
                d->weapons[0] = item_id;
                d->items[ui->cursor] = old;
                droid_recalc_weapon_damage(d, db);
            } else if (ui->cursor < 6) {
                uint8_t item_id = d->body_parts[ui->cursor];
                if (item_id == 0) return true;
                int empty_slot = -1;
                for (int i = 0; i < 10; i++) {
                    if (!droid_inventory_slot_occupied(d, (unsigned)i)) {
                        empty_slot = i;
                        break;
                    }
                }
                /* Do not remove an equipped body part unless its replacement
                 * has somewhere to go.  The old one was silently discarded
                 * when all inventory slots were occupied. */
                if (empty_slot < 0) return false;
                d->items[empty_slot] = item_id;
                d->body_parts[ui->cursor] = 0;
                return true;
            } else if (ui->cursor < 8) {
                int wi = ui->cursor - 6;
                uint8_t item_id = d->weapons[wi];
                if (item_id == 0) return true;
                for (int i = 0; i < 10; i++) {
                    if (!droid_inventory_slot_occupied(d, (unsigned)i)) {
                        d->items[i] = item_id;
                        d->weapons[wi] = 0;
                        droid_recalc_weapon_damage(d, db);
                        return true;
                    }
                }
            } else {
                if (d->shield == 0) return true;
                for (int i = 0; i < 10; i++) {
                    if (!droid_inventory_slot_occupied(d, (unsigned)i)) {
                        d->items[i] = d->shield;
                        d->shield = 0;
                        d->shield_hp = 0;
                        return true;
                    }
                }
                return false;
            }
            return false;
        }
        default:
            return false;
    }
}

bool droid_ui_handle_click(DroidUIState *ui, GameState *gs, const ItemDatabase *db,
                           int mx, int my, int width, int height) {
    if (!ui || !gs || !db || !ui->active || ui->entering_name) return false;
    (void)width; (void)height;
    int px = 20, py = 10, pw = 280;
    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
        mx >= 270 && mx < 296 && my >= 178 && my < 190)
        return droid_ui_handle_key(ui, gs, db, ']');
    if (gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
        ui->probe_droid < 0 && ui->chip_slot < 0 && mx >= px + 4 && mx < px + 70 &&
        my >= 178 && my < 190 && ui->droid_idx >= 0 && ui->droid_idx < 4 &&
        ui->cursor >= 0 && ui->cursor < 10) {
        const Droid *d = &gs->droids[ui->droid_idx];
        unsigned slot = ui->inventory_page > 0
            ? (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)ui->cursor : 0u;
        bool battery = d->captive_components_valid && (ui->inventory_page > 0
            ? slot < CAPTIVE_CARRIED_SLOT_COUNT && d->captive_carried_extra[slot][1] == 26u
            : !d->items[ui->cursor] && d->captive_components[ui->cursor][1] == 26u);
        if (battery) return droid_ui_handle_key(ui, gs, db, 'u');
    }
    if (ui->droid_idx >= 0 && ui->droid_idx < 4 &&
        mx >= px + 4 && mx < px + pw - 4 && my >= 178 && my < 190 &&
        gs->game_type == GAME_CAPTIVE && ui->ui_mode == DROID_UI_INVENTORY &&
        ui->probe_droid < 0 && ui->chip_slot < 0 && ui->cursor >= 0 && ui->cursor < 10 &&
        gs->droids[ui->droid_idx].captive_components_valid &&
        gs->droids[ui->droid_idx].captive_components[ui->cursor][1])
        return droid_ui_handle_key(ui, gs, db, 'd');
    int slot_y_start = py + 38;

    if (my >= DROID_TABS_Y && my < DROID_TABS_Y + DROID_TAB_HEIGHT &&
        mx >= DROID_TABS_X && mx < DROID_TABS_X + 4 * DROID_TAB_WIDTH) {
        int slot = droid_ui_party_slot_at(mx, my);
        if (slot < 0) return false;
        int di = droid_ui_party_record(gs, slot);
        if (di < 0) return false;
        gs->selected_droid = di;
        droid_ui_select_droid(ui, di);
        return true;
    }

    if (my < slot_y_start - 1 || my >= slot_y_start + 10 * 10) return false;
    int row = (my - slot_y_start + 1) / 10;
    if (row < 0 || row > 9) return false;

    if (mx >= px + 4 && mx < px + pw / 2) {
        ui->ui_mode = DROID_UI_EQUIP;
        ui->inventory_page = 0;
        if (row <= 8) {
            ui->cursor = row;
            return droid_ui_handle_key(ui, gs, db, 0x0D);
        }
        return false;
    } else if (mx >= px + pw / 2 + 4 && mx < px + pw - 4) {
        ui->ui_mode = DROID_UI_INVENTORY;
        if (gs->game_type == GAME_CAPTIVE && ui->inventory_page > 0 &&
            (unsigned)(ui->inventory_page - 1) * 10u + (unsigned)row >= CAPTIVE_CARRIED_SLOT_COUNT)
            return false;
        if (row <= 9) ui->cursor = row;
        return droid_ui_handle_key(ui, gs, db, 0x0D);
    }
    return false;
}
