#ifndef DROID_UI_H
#define DROID_UI_H

#include "game_state.h"
#include "inventory.h"
#include <stdbool.h>

typedef enum {
    DROID_UI_EQUIP,
    DROID_UI_INVENTORY,
} DroidUIMode;

typedef struct {
    int droid_idx;
    DroidUIMode ui_mode;
    int cursor;
    int inventory_page, inventory_anchor;
    bool active;
    int chip_slot;
    int probe_droid, probe_slot;
    bool return_to_holomap;
    bool entering_name;
    char name_entry[DROID_NAME_CAPACITY];
} DroidUIState;

void droid_ui_init(DroidUIState *ui, int droid_idx);
void droid_ui_select_droid(DroidUIState *ui, int droid_idx);
bool droid_ui_cancel_probe(DroidUIState *ui);
/* Cancel a pending chip connection and return to its inventory slot. */
bool droid_ui_cancel_chip(DroidUIState *ui);
bool droid_ui_take_probe_for_holomap(DroidUIState *ui, const GameState *gs,
                                     int *droid, int *slot);
/* The native inventory's Holomap command is also a mouse drop target. */
bool droid_ui_probe_holomap_target_at(int x, int y);
int droid_ui_probe_slot_at(const DroidUIState *ui, const GameState *gs, int x, int y);
/* Return the inventory row under the pointer, including empty slots. */
int droid_ui_inventory_slot_at(int x, int y);
/* The head socket shares the first equipment row. */
bool droid_ui_head_socket_at(int x, int y);
/* Begin naming after dropping the selected droid's chip on its head.
 * The chip remains in inventory until the name is confirmed. */
bool droid_ui_drop_chip_on_head(DroidUIState *ui, const GameState *gs,
                               int source_droid, int source_slot, int x, int y);
/* Move a pending probe to an empty inventory slot on the selected droid. */
bool droid_ui_drop_probe(DroidUIState *ui, GameState *gs, int slot);
/* Reorder two inventory rows without activating either item. */
bool droid_ui_move_inventory_slot(GameState *gs, int droid, int source, int destination);
/* Move or swap inventory rows between two droid records. */
/* Slots 0..9 are primary, 10 onward are the carried bank. */
bool droid_ui_transfer_carried_slot(GameState *gs, int source_droid, int source,
                                     int destination_droid, int destination);
bool droid_ui_transfer_inventory_slot(GameState *gs, int source_droid, int source,
                                      int destination_droid, int destination);
void droid_recalc_weapon_damage(Droid *d, const ItemDatabase *db);
void droid_ui_render(const DroidUIState *ui, const GameState *gs,
                     const ItemDatabase *db, uint32_t *pixels, int width, int height,
                     const uint8_t *module, size_t module_size);
bool droid_ui_handle_key(DroidUIState *ui, GameState *gs, const ItemDatabase *db, int key);
bool droid_ui_handle_click(DroidUIState *ui, GameState *gs, const ItemDatabase *db,
                           int mx, int my, int width, int height);
bool droid_ui_name_key(DroidUIState *ui, GameState *gs, int key);
/* Name dialog buttons use the same canvas coordinates as the rendered panel. */
bool droid_ui_name_click(DroidUIState *ui, GameState *gs, int x, int y);
/* Optional touch keyboard uses the same canvas coordinates for drawing and input. */
int droid_ui_touch_name_key_at(int x, int y);
void droid_ui_render_touch_name(const DroidUIState *ui, uint32_t *pixels, int width, int height);
/* Native Captive tabs represent CAPPO's reorderable party slots. */
int droid_ui_party_slot_at(int x, int y);
int droid_ui_party_record(const GameState *gs, int slot);
/* Inverse of party_record, or -1 for an invalid or ambiguous record. */
int droid_ui_party_slot(const GameState *gs, int record);
bool droid_ui_swap_party_slots(GameState *gs, int first, int second);

#endif
