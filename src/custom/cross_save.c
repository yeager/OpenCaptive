#include "custom_features.h"
#include "game_state.h"
#include "inventory.h"
#include "save_file_sync.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CROSS_SAVE_MAGIC 0x4F435356 /* "OCSV" */
#define CROSS_SAVE_VERSION 10
#define CROSS_SAVE_VERSION_PARTY_ORDER 10
#define CROSS_SAVE_VERSION_IRIS_INDEX 9
#define CROSS_SAVE_VERSION_IRIS_MASK 8
#define CROSS_SAVE_VERSION_PREVIOUS 6
#define CROSS_SAVE_VERSION_IRIS 6
#define CROSS_SAVE_VERSION_DROID_CHARACTER 7
#define CROSS_SAVE_VERSION_DROID_20 5
#define CROSS_SAVE_VERSION_V4 4
#define CROSS_SAVE_VERSION_V3 3
#define CROSS_SAVE_VERSION_V2 2
#define CROSS_SAVE_VERSION_LEGACY 1
#define CROSS_SAVE_DROID_V1_SIZE 58U
#define CROSS_SAVE_DROID_V2_SIZE 64U
#define CROSS_SAVE_DROID_V3_SIZE 67U
#define CROSS_SAVE_DROID_V4_SIZE 67U
#define CROSS_SAVE_DROID_V5_SIZE 71U
#define CROSS_SAVE_DROID_V7_SIZE 74U

static bool read_exact(FILE *fp, void *dst, size_t size, size_t count);
static bool write_exact(FILE *fp, const void *src, size_t size, size_t count);

static bool valid_item_id(const ItemDatabase *db, uint8_t item_id) {
    return item_id == 0 || (db && item_db_get(db, item_id) != NULL);
}

static bool valid_body_part_id(const ItemDatabase *db, size_t slot,
                               uint8_t item_id) {
    if (item_id == 0) return true;
    const Item *item = db ? item_db_get(db, item_id) : NULL;
    return item && slot < 6 &&
           item->category == (ItemCategory)(ITEM_ARMOR_HEAD + slot);
}

static bool valid_weapon_id(const ItemDatabase *db, uint8_t item_id) {
    if (item_id == 0) return true;
    const Item *item = db ? item_db_get(db, item_id) : NULL;
    return item && item->category >= ITEM_WEAPON_MELEE &&
           item->category <= ITEM_WEAPON_SPRAY;
}

static bool valid_shield_id(const ItemDatabase *db, uint8_t item_id) {
    if (item_id == 0) return true;
    const Item *item = db ? item_db_get(db, item_id) : NULL;
    return item && item->category == ITEM_SHIELD;
}

static bool valid_droid_items(const ItemDatabase *db, const Droid *droid) {
    if (!db || !droid) return false;
    for (size_t i = 0; i < sizeof(droid->body_parts); ++i)
        if (!valid_body_part_id(db, i, droid->body_parts[i])) return false;
    for (size_t i = 0; i < sizeof(droid->weapons); ++i)
        if (!valid_weapon_id(db, droid->weapons[i])) return false;
    for (size_t i = 0; i < sizeof(droid->items); ++i)
        if (!valid_item_id(db, droid->items[i])) return false;
    return true;
}

static void recalc_weapon_damage(const ItemDatabase *db, Droid *droid) {
    if (!db || !droid) return;
    uint16_t best = 0;
    int best_damage = 0;
    for (size_t i = 0; i < sizeof(droid->weapons); ++i) {
        const Item *item = item_db_get(db, droid->weapons[i]);
        if (!item || item->damage_min < 0 || item->damage_min > UINT8_MAX ||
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
    droid->weapon_damage = best;
}

/* Cross-save is explicitly portable. Do not write native integer object
 * representations: the old implementation happened to work on the current
 * little-endian runners but produced unreadable files on big-endian hosts. */
static bool write_le16(FILE *fp, uint16_t value) {
    uint8_t bytes[2] = { (uint8_t)value, (uint8_t)(value >> 8) };
    return write_exact(fp, bytes, 1, sizeof(bytes));
}

static bool write_le32(FILE *fp, uint32_t value) {
    uint8_t bytes[4] = { (uint8_t)value, (uint8_t)(value >> 8),
                         (uint8_t)(value >> 16), (uint8_t)(value >> 24) };
    return write_exact(fp, bytes, 1, sizeof(bytes));
}

static bool read_le16(FILE *fp, uint16_t *value) {
    uint8_t bytes[2];
    if (!read_exact(fp, bytes, 1, sizeof(bytes))) return false;
    *value = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
    return true;
}

static bool read_le32(FILE *fp, uint32_t *value) {
    uint8_t bytes[4];
    if (!read_exact(fp, bytes, 1, sizeof(bytes))) return false;
    *value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    return true;
}

static int16_t decode_i16(uint16_t raw) {
    if (raw <= (uint16_t)INT16_MAX) return (int16_t)raw;
    if (raw == UINT16_C(0x8000)) return INT16_MIN;
    return (int16_t)-(int)(UINT32_C(0x10000) - raw);
}

static bool read_exact(FILE *fp, void *dst, size_t size, size_t count) {
    return fp && dst && fread(dst, size, count, fp) == count;
}

static bool write_exact(FILE *fp, const void *src, size_t size, size_t count) {
    return fp && src && fwrite(src, size, count, fp) == count;
}

bool cross_save_export(const void *game_state_ptr, const char *path) {
    const GameState *gs = (const GameState *)game_state_ptr;
    ItemDatabase item_db;
    item_db_init(&item_db);
    /* Version 1 stores dungeon/party state only.  Liberation uses a
     * different city-navigation state and must not be advertised as
     * exportable through this Captive-only format. */
    if (!gs || !path || !*path || gs->game_type != GAME_CAPTIVE ||
        gs->num_levels < 1 || gs->num_levels > MAX_LEVELS ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST || gs->mission < 1 ||
        gs->base_id < 0 || gs->gold < 0 ||
        gs->generators_total < 0 || gs->generators_destroyed < 0 ||
        gs->generators_destroyed > gs->generators_total) return false;
    unsigned seen = 0u;
    for (unsigned i = 0; i < 4u; ++i) {
        unsigned value = gs->captive_party_order[i];
        if (value >= 4u || (seen & (1u << value))) return false;
        seen |= 1u << value;
    }
    for (int d = 0; d < 4; d++) {
        const Droid *dr = &gs->droids[d];
        if (dr->hp < 0 || dr->hp_max < 0 || dr->hp > dr->hp_max ||
            dr->energy < 0 || dr->energy_max < 0 ||
            dr->energy > dr->energy_max || dr->shield_hp < 0 ||
            !valid_shield_id(&item_db, dr->shield) ||
            !valid_droid_items(&item_db, dr))
            return false;
    }
    for (int l = 0; l < gs->num_levels; l++) {
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                if (gs->levels[l].cells[y][x].type < CELL_WALL ||
                    gs->levels[l].cells[y][x].type > CELL_IRIS_INVALID_14 ||
                    gs->levels[l].cells[y][x].captive_iris_index > 24u ||
                    (gs->levels[l].cells[y][x].captive_iris_index &&
                     gs->levels[l].cells[y][x].type < CELL_IRIS_LOCKED_0) ||
                    !valid_item_id(&item_db, gs->levels[l].cells[y][x].item_id))
                    return false;
            }
        }
    }
    size_t path_length = strlen(path);
    const size_t suffix_capacity = sizeof(unsigned) * CHAR_BIT + sizeof(".tmp.");
    if (path_length > SIZE_MAX - suffix_capacity) return false;
    char *temporary_path = malloc(path_length + suffix_capacity);
    if (!temporary_path) return false;
    FILE *fp = NULL;
    for (unsigned attempt = 0u;; ++attempt) {
        snprintf(temporary_path, path_length + suffix_capacity, "%s.tmp.%u", path, attempt);
        fp = fopen(temporary_path, "wbx");
        if (fp || errno != EEXIST || attempt == UINT_MAX) break;
    }
    if (!fp) {
        free(temporary_path);
        return false;
    }

#define WRITE_OR_FAIL(src, size, count) \
    do { \
        if (!write_exact(fp, (src), (size), (count))) { \
            fclose(fp); \
            remove(temporary_path); \
            free(temporary_path); \
            return false; \
        } \
    } while (0)

    if (!write_le32(fp, CROSS_SAVE_MAGIC) ||
        !write_le32(fp, CROSS_SAVE_VERSION)) {
        fclose(fp);
        remove(temporary_path);
        free(temporary_path);
        return false;
    }

    uint8_t game_type = (uint8_t)gs->game_type;
    WRITE_OR_FAIL(&game_type, 1, 1);

    int32_t vals[] = {
        gs->party_x, gs->party_y, gs->party_dir,
        gs->current_level, gs->mission,
        gs->num_levels, gs->base_id,
        gs->generators_total, gs->generators_destroyed, gs->gold
    };
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
        if (!write_le32(fp, (uint32_t)vals[i])) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
    if (!write_le32(fp, gs->mission_seed) || !write_le32(fp, gs->tick)) {
        fclose(fp);
        remove(temporary_path);
        free(temporary_path);
        return false;
    }

    for (int d = 0; d < 4; d++) {
        const Droid *dr = &gs->droids[d];
        WRITE_OR_FAIL(dr->name, sizeof(dr->name), 1);
        if (!write_le16(fp, (uint16_t)dr->hp) ||
            !write_le16(fp, (uint16_t)dr->hp_max) ||
            !write_le16(fp, (uint16_t)dr->energy) ||
            !write_le16(fp, (uint16_t)dr->energy_max)) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
        WRITE_OR_FAIL(dr->body_parts, 6, 1);
        WRITE_OR_FAIL(dr->body_part_hp, 6, 1);
        WRITE_OR_FAIL(dr->weapons, 2, 1);
        WRITE_OR_FAIL(dr->items, 10, 1);
        WRITE_OR_FAIL(dr->skill_levels, 10, 1);
        if (!write_le32(fp, dr->xp) ||
            !write_le16(fp, dr->weapon_damage)) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
        if (!write_exact(fp, &dr->shield, 1, 1) ||
            !write_le16(fp, (uint16_t)dr->shield_hp)) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
        if (!write_exact(fp, dr->character_values, 1,
                         sizeof(dr->character_values))) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
    }

    for (int l = 0; l < gs->num_levels && l < MAX_LEVELS; l++) {
        const DungeonLevel *lvl = &gs->levels[l];
        if (!write_le32(fp, (uint32_t)lvl->level) ||
            !write_le32(fp, lvl->seed)) {
            fclose(fp);
            remove(temporary_path);
            free(temporary_path);
            return false;
        }
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                const MapCell *c = &lvl->cells[y][x];
                uint8_t ct = (uint8_t)c->type;
                WRITE_OR_FAIL(&ct, 1, 1);
                WRITE_OR_FAIL(c->wall_tex, 4, 1);
                WRITE_OR_FAIL(&c->floor_tex, 1, 1);
                WRITE_OR_FAIL(&c->ceil_tex, 1, 1);
                WRITE_OR_FAIL(&c->item_id, 1, 1);
                WRITE_OR_FAIL(&c->creature_id, 1, 1);
                WRITE_OR_FAIL(&c->flags, 1, 1);
            }
        }
    }

    uint8_t diff = gs->difficulty > 2 ? 2 : gs->difficulty;
    WRITE_OR_FAIL(&diff, 1, 1);
    for (int l = 0; l < gs->num_levels; ++l)
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x)
                WRITE_OR_FAIL(&gs->levels[l].cells[y][x].captive_iris_index, 1, 1);
    WRITE_OR_FAIL(gs->captive_party_order, 1, 4);

    bool ok = save_file_sync(fp);
    if (fclose(fp) != 0) ok = false;
    if (!ok) {
        remove(temporary_path);
        free(temporary_path);
        return false;
    }
    ok = save_replace_file(temporary_path, path);
    if (!ok) remove(temporary_path);
    free(temporary_path);
#undef WRITE_OR_FAIL
    return ok;
}

bool cross_save_import(void *game_state_ptr, const char *path) {
    GameState *destination = (GameState *)game_state_ptr;
    if (!destination || !path) return false;
    /* Runtime/display options are deliberately not serialized. Preserve the
     * active session configuration while importing the gameplay snapshot. */
    OpenCaptiveConfig active_config = destination->config;
    /* Import reconstructs every serialized field.  Do not copy the caller's
     * possibly uninitialised state before validation; failed imports leave
     * the destination untouched and successful imports receive deterministic
     * values for fields not present in the cross-save format. */
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    GameState *gs = calloc(1, sizeof(*gs));
    if (!gs) {
        fclose(fp);
        return false;
    }
    ItemDatabase item_db;
    item_db_init(&item_db);
#define IMPORT_FAIL() do { fclose(fp); free(gs); return false; } while (0)

    uint32_t magic, version;
    if (!read_le32(fp, &magic) || magic != CROSS_SAVE_MAGIC) {
        IMPORT_FAIL();
    }
    if (!read_le32(fp, &version) ||
        (version != CROSS_SAVE_VERSION && version != CROSS_SAVE_VERSION_IRIS_INDEX && version != 8u &&
         version != CROSS_SAVE_VERSION_DROID_CHARACTER &&
         version != CROSS_SAVE_VERSION_PREVIOUS &&
         version != CROSS_SAVE_VERSION_DROID_20 &&
         version != CROSS_SAVE_VERSION_V4 &&
         version != CROSS_SAVE_VERSION_V3 &&
         version != CROSS_SAVE_VERSION_V2 &&
         version != CROSS_SAVE_VERSION_LEGACY)) {
        IMPORT_FAIL();
    }

    uint8_t game_type;
    if (fread(&game_type, 1, 1, fp) != 1 || game_type != GAME_CAPTIVE) {
        IMPORT_FAIL();
    }

    uint32_t raw_vals[10];
    int32_t vals[10];
    bool vals_fit = true;
    for (size_t i = 0; i < sizeof(raw_vals) / sizeof(raw_vals[0]); i++) {
        if (!read_le32(fp, &raw_vals[i]) || raw_vals[i] > INT32_MAX) {
            vals_fit = false;
            break;
        }
        vals[i] = (int32_t)raw_vals[i];
    }
    if (!vals_fit ||
        vals[0] < 0 || vals[0] >= MAP_WIDTH || vals[1] < 0 || vals[1] >= MAP_HEIGHT ||
        vals[2] < DIR_NORTH || vals[2] > DIR_WEST ||
        vals[3] < 0 || vals[3] >= MAX_LEVELS || vals[4] < 1 ||
        vals[5] < 1 || vals[5] > MAX_LEVELS || vals[3] >= vals[5] ||
        vals[6] < 0 || vals[9] < 0 ||
        vals[7] < 0 || vals[8] < 0 || vals[8] > vals[7]) {
        IMPORT_FAIL();
    }
    gs->game_type = (GameType)game_type;
    gs->party_x = vals[0];
    gs->party_y = vals[1];
    gs->party_dir = (Direction)vals[2];
    gs->current_level = vals[3];
    gs->mission = vals[4];
    gs->num_levels = vals[5];
    gs->base_id = vals[6];
    gs->generators_total = vals[7];
    gs->generators_destroyed = vals[8];
    gs->gold = vals[9];
    if (!read_le32(fp, &gs->mission_seed) ||
        !read_le32(fp, &gs->tick)) {
        IMPORT_FAIL();
    }

    long payload_start = ftell(fp);
    if (payload_start < 0 || fseek(fp, 0, SEEK_END) != 0) {
        IMPORT_FAIL();
    }
    long file_end = ftell(fp);
    long long level_bytes = (long long)vals[5] *
                            (8LL + (long long)MAP_WIDTH * MAP_HEIGHT * 10);
    uint32_t droid_record_size = version >= CROSS_SAVE_VERSION_DROID_CHARACTER
        ? CROSS_SAVE_DROID_V7_SIZE
        : (version >= CROSS_SAVE_VERSION_DROID_20
        ? CROSS_SAVE_DROID_V5_SIZE
        : (version >= CROSS_SAVE_VERSION_V4 ? CROSS_SAVE_DROID_V4_SIZE
           : (version >= CROSS_SAVE_VERSION_V3 ? CROSS_SAVE_DROID_V3_SIZE
           : (version == CROSS_SAVE_VERSION_V2 ? CROSS_SAVE_DROID_V2_SIZE
                                               : CROSS_SAVE_DROID_V1_SIZE))));
    long long difficulty_size = version >= CROSS_SAVE_VERSION_V4 ? 1LL : 0LL;
    long long required_end = (long long)payload_start +
                             4LL * droid_record_size + level_bytes +
                             difficulty_size;
    if (file_end < 0 || (long long)file_end < required_end ||
        fseek(fp, payload_start, SEEK_SET) != 0) {
        IMPORT_FAIL();
    }

    for (int d = 0; d < 4; d++) {
        Droid *dr = &gs->droids[d];
        uint16_t hp, hp_max, energy, energy_max, weapon_damage, shield_hp;
        char legacy_name[16];
        memset(dr->name, 0, sizeof(dr->name));
        bool name_ok;
        if (version >= CROSS_SAVE_VERSION_DROID_20) {
            name_ok = read_exact(fp, dr->name, sizeof(dr->name), 1);
        } else {
            name_ok = read_exact(fp, legacy_name, sizeof(legacy_name), 1);
            if (name_ok) memcpy(dr->name, legacy_name, sizeof(legacy_name));
        }
        if (!name_ok ||
            !read_le16(fp, &hp) || !read_le16(fp, &hp_max) ||
            !read_le16(fp, &energy) || !read_le16(fp, &energy_max) ||
            !read_exact(fp, dr->body_parts, 6, 1) ||
            (version >= CROSS_SAVE_VERSION_V2 &&
             !read_exact(fp, dr->body_part_hp, 6, 1)) ||
            !read_exact(fp, dr->weapons, 2, 1) ||
            !read_exact(fp, dr->items, 10, 1) ||
            !read_exact(fp, dr->skill_levels, 10, 1) ||
            !read_le32(fp, &dr->xp) || !read_le16(fp, &weapon_damage)) {
            IMPORT_FAIL();
        }
        if (version >= CROSS_SAVE_VERSION_V3 &&
            (!read_exact(fp, &dr->shield, 1, 1) ||
             !read_le16(fp, &shield_hp))) {
            IMPORT_FAIL();
        }
        if (version >= CROSS_SAVE_VERSION_DROID_CHARACTER &&
            !read_exact(fp, dr->character_values, 1,
                        sizeof(dr->character_values))) {
            IMPORT_FAIL();
        }
        if (version == CROSS_SAVE_VERSION_LEGACY)
            memset(dr->body_part_hp, UINT8_MAX, sizeof(dr->body_part_hp));
        dr->hp = decode_i16(hp);
        dr->hp_max = decode_i16(hp_max);
        dr->energy = decode_i16(energy);
        dr->energy_max = decode_i16(energy_max);
        dr->weapon_damage = weapon_damage;
        if (version >= CROSS_SAVE_VERSION_V3)
            dr->shield_hp = decode_i16(shield_hp);
        if (dr->hp < 0 || dr->hp_max < 0 || dr->hp > dr->hp_max ||
            dr->energy < 0 || dr->energy_max < 0 || dr->energy > dr->energy_max ||
            dr->shield_hp < 0 || !valid_shield_id(&item_db, dr->shield) ||
            !valid_droid_items(&item_db, dr)) {
            IMPORT_FAIL();
        }
        /* weapon_damage is derived from the equipped weapons. Do not trust
         * the serialized cache when importing a portable save. */
        recalc_weapon_damage(&item_db, dr);
        dr->name[sizeof(dr->name) - 1] = '\0';
    }

    for (int l = 0; l < gs->num_levels && l < MAX_LEVELS; l++) {
        DungeonLevel *lvl = &gs->levels[l];
        uint32_t level, seed;
        if (!read_le32(fp, &level) || level > INT32_MAX ||
            !read_le32(fp, &seed) || level >= MAX_LEVELS ||
            level != (uint32_t)l) {
            IMPORT_FAIL();
        }
        lvl->level = (int)level;
        lvl->seed = seed;
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                MapCell *c = &lvl->cells[y][x];
                uint8_t ct;
                uint8_t max_cell_type = version >= CROSS_SAVE_VERSION_IRIS_MASK
                    ? CELL_IRIS_INVALID_14 : version >= CROSS_SAVE_VERSION_IRIS
                    ? CELL_IRIS_OPEN : CELL_PIT;
                if (!read_exact(fp, &ct, 1, 1) || ct > max_cell_type ||
                    !read_exact(fp, c->wall_tex, 1, 4) ||
                    !read_exact(fp, &c->floor_tex, 1, 1) ||
                    !read_exact(fp, &c->ceil_tex, 1, 1) ||
                    !read_exact(fp, &c->item_id, 1, 1) ||
                    !read_exact(fp, &c->creature_id, 1, 1) ||
                    !read_exact(fp, &c->flags, 1, 1)) {
                    IMPORT_FAIL();
                }
                if (!valid_item_id(&item_db, c->item_id))
                    IMPORT_FAIL();
                c->type = (CellType)ct;
                c->gm_source_type = UINT16_MAX;
                c->gm_selector = UINT16_MAX;
            }
        }
    }

    if (version >= CROSS_SAVE_VERSION_V4) {
        uint8_t diff;
        if (!read_exact(fp, &diff, 1, 1) || diff > 2)
            IMPORT_FAIL();
        gs->difficulty = diff;
    }
    if (version >= CROSS_SAVE_VERSION_IRIS_INDEX) {
        for (int l = 0; l < gs->num_levels; ++l)
            for (int y = 0; y < MAP_HEIGHT; ++y)
                for (int x = 0; x < MAP_WIDTH; ++x) {
                    MapCell *cell = &gs->levels[l].cells[y][x];
                    if (!read_exact(fp, &cell->captive_iris_index, 1, 1) ||
                        cell->captive_iris_index > 24u ||
                        (cell->captive_iris_index &&
                         (cell->type < CELL_IRIS_LOCKED_0 ||
                          (cell->type > CELL_IRIS_INVALID_14))))
                        IMPORT_FAIL();
                }
    }

    for (unsigned i = 0; i < 4u; ++i) gs->captive_party_order[i] = (uint8_t)i;
    if (version >= CROSS_SAVE_VERSION_PARTY_ORDER) {
        unsigned seen = 0u;
        if (!read_exact(fp, gs->captive_party_order, 1, 4)) IMPORT_FAIL();
        for (unsigned i = 0; i < 4u; ++i) {
            unsigned value = gs->captive_party_order[i];
            if (value >= 4u || (seen & (1u << value))) IMPORT_FAIL();
            seen |= 1u << value;
        }
    }

    long payload_end = ftell(fp);
    if (payload_end < 0 || payload_end != file_end) {
        IMPORT_FAIL();
    }
    if (fclose(fp) != 0) {
        free(gs);
        return false;
    }
    gs->mode = STATE_GAME;
    gs->config = active_config;
    *destination = *gs;
    free(gs);
#undef IMPORT_FAIL
    return true;
}
