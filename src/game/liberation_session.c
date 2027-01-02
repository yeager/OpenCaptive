#include "liberation_session.h"
#include "i18n.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { TAXI_FARE = 20, TAXI_CITY_FARE = 50 };

static const int8_t dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };

/* ---- menus ----------------------------------------------------------- */

static void open_menu(LibSession *s, LibScreen screen, const char *title) {
    LibMenu *m = &s->menu;
    m->screen = screen;
    m->line_count = m->cursor = 0;
    m->text[0] = '\0';
    snprintf(m->title, sizeof(m->title), "%s", title);
}

static void close_menu(LibSession *s) { open_menu(s, LIB_SCREEN_STREET, ""); }

static void add_line(LibSession *s, LibAction action, int value,
                     const char *format, ...) {
    LibMenu *m = &s->menu;
    if (m->line_count >= LIB_MENU_LINES) return;
    LibMenuLine *line = &m->lines[m->line_count++];
    line->action = (uint8_t)action;
    line->value = value;
    va_list args;
    va_start(args, format);
    vsnprintf(line->label, sizeof(line->label), format, args);
    va_end(args);
}

static void say(LibSession *s, const char *format, ...) {
    LibMenu *m = &s->menu;
    char line[sizeof(m->text)];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    /* Choosing the same thing twice does not repeat the answer. */
    size_t used = strlen(m->text), size = strlen(line);
    if (size && used >= size && !strcmp(m->text + used - size, line)) return;
    snprintf(m->text + used, sizeof(m->text) - used, "%s%s", used ? "\n" : "", line);
}

static void open_news(LibSession *s) {
    const LibMission *m = &s->mission;
    open_menu(s, LIB_SCREEN_NEWS,
              m->newspaper[0] ? m->newspaper : _("MISSION BRIEFING"));
    say(s, "%s", m->news);
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Continue"));
}

static void address_line(LibSession *s, LibAction action, unsigned building) {
    char address[128];
    lib_mission_address(&s->mission, building, address, sizeof(address));
    add_line(s, action, (int)building, "%s", address);
}

static void open_book(LibSession *s) {
    open_menu(s, LIB_SCREEN_BOOK, _("ADDRESS BOOK"));
    say(s, _("Find %s. These are the addresses you know."), s->mission.victim);
    for (unsigned i = 0; i < s->mission.building_count; i++)
        if (s->mission.buildings[i].known) address_line(s, LIB_ACT_CLOSE, i);
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Close"));
}

static void open_items(LibSession *s) {
    open_menu(s, LIB_SCREEN_ITEMS, _("EVIDENCE"));
    bool any = false;
    for (unsigned i = 0; i < LIB_MISSION_ITEMS; i++) {
        if (!(s->mission.items >> i & 1)) continue;
        any = true;
        say(s, "%s", s->mission.item_names[i]);
    }
    if (!any) say(s, "%s", _("You have not found anything yet."));
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Close"));
}

static void open_taxi(LibSession *s) {
    open_menu(s, LIB_SCREEN_TAXI, _("TAXI"));
    say(s, _("Where to? A ride costs %d credits, or %d to another zone."),
        TAXI_FARE, TAXI_CITY_FARE);
    for (unsigned i = 0; i < s->mission.building_count; i++)
        if (s->mission.buildings[i].known) address_line(s, LIB_ACT_GO, i);
    for (unsigned city = 0; city < CITYGRID_CITIES; city++)
        if (city != s->city)
            add_line(s, LIB_ACT_CITY, (int)city, _("%s zone"), lib_mission_zone(city));
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Stay here"));
}

static void open_building(LibSession *s) {
    open_menu(s, LIB_SCREEN_BUILDING, s->place_name);
    bool talk = s->building >= 0 && s->mission.buildings[s->building].room_count;
    say(s, "%s", talk ? _("Who do you want to see?") : _("Nobody here knows anything."));
    if (talk)
        for (unsigned r = 0; r < s->mission.buildings[s->building].room_count; r++) {
            char person[64];
            lib_mission_person(&s->mission, (unsigned)s->building, r, person, sizeof(person));
            add_line(s, LIB_ACT_PERSON, (int)r, "%s", person);
        }
    if (s->place != LIB_PLACE_HOME)
        add_line(s, LIB_ACT_COUNTER, 0, "%s",
                 s->place == LIB_PLACE_SHOP ? _("Go shopping")
                 : s->place == LIB_PLACE_BAR ? _("Go to the bar") : _("Go to the front desk"));
    if (s->place == LIB_PLACE_SHOP || s->place == LIB_PLACE_FACTORY)
        add_line(s, LIB_ACT_REPAIR, 0, "%s", _("Have the droids repaired"));
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Leave"));
}

static void list_items(const LibMission *m, const uint8_t *items, unsigned n,
                       char *out, size_t size) {
    size_t used = 0;
    out[0] = '\0';
    for (unsigned i = 0; i < n && used < size; i++) {
        int w = snprintf(out + used, size - used, "%s%s", i ? _(" or ") : "",
                         m->item_names[items[i] & (LIB_MISSION_ITEMS - 1)]);
        if (w < 0) return;
        used += (size_t)w;
    }
}

static void tell_target(LibSession *s) {
    const LibMission *m = &s->mission;
    const LibMissionRoom *room = &m->buildings[s->building].rooms[s->room];
    unsigned target = (unsigned)room->target;
    char address[128], person[64];
    lib_mission_address(m, target, address, sizeof(address));
    if (m->buildings[target].prison) {
        say(s, _("\"%s may be locked up here: %s.\""), m->victim, address);
    } else {
        lib_mission_person(m, target, 0, person, sizeof(person));
        say(s, _("\"Ask for %s: %s.\""), person, address);
    }
}

static void open_person(LibSession *s) {
    const LibMission *m = &s->mission;
    unsigned b = (unsigned)s->building;
    const LibMissionRoom *room = &m->buildings[b].rooms[s->room];
    char person[64], wanted[256];
    lib_mission_person(m, b, s->room, person, sizeof(person));
    open_menu(s, LIB_SCREEN_PERSON, person);
    switch (lib_mission_mood(m, b, s->room)) {
        case LIB_ROOM_TALKED:
            tell_target(s);
            break;
        case LIB_ROOM_WILLING:
            say(s, _("\"Is this about %s? I can tell you something.\""), m->victim);
            add_line(s, LIB_ACT_TALK, 0, "%s", _("Ask"));
            break;
        case LIB_ROOM_WANTS_ITEM:
            list_items(m, room->wants, room->want_count, wanted, sizeof(wanted));
            say(s, _("\"Bring me this and we can talk: %s.\""), wanted);
            if (lib_mission_offer(m, b, s->room) >= 0)
                add_line(s, LIB_ACT_GIVE, 0, _("Hand over: %s"),
                         m->item_names[lib_mission_offer(m, b, s->room)]);
            add_line(s, LIB_ACT_PAY, 0, _("Offer %u credits"),
                     lib_mission_bribe(m, b, s->room));
            break;
        case LIB_ROOM_WANTS_MONEY:
            say(s, _("\"What I know will cost you %u credits.\""),
                lib_mission_bribe(m, b, s->room));
            add_line(s, LIB_ACT_PAY, 0, _("Pay %u credits"),
                     lib_mission_bribe(m, b, s->room));
            break;
    }
    if (!room->searched) add_line(s, LIB_ACT_SEARCH, 0, "%s", _("Look around the room"));
    add_line(s, LIB_ACT_BACK, 0, "%s", _("Back"));
}

static void open_freed(LibSession *s) {
    open_menu(s, LIB_SCREEN_FREED, _("FREE AT LAST"));
    say(s, _("You found %s and brought them out. The name is cleared and the case is closed."),
        s->mission.victim);
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Continue"));
}

void lib_session_open(LibSession *s, LibScreen screen) {
    if (!s || !s->loaded) return;
    switch (screen) {
        case LIB_SCREEN_NEWS:  open_news(s); break;
        case LIB_SCREEN_BOOK:  open_book(s); break;
        case LIB_SCREEN_ITEMS: open_items(s); break;
        case LIB_SCREEN_TAXI:  open_taxi(s); break;
        default:               close_menu(s); break;
    }
}

void lib_session_move_cursor(LibSession *s, int by) {
    if (!s || !s->menu.line_count) return;
    int n = (int)s->menu.line_count, at = ((int)s->menu.cursor + by) % n;
    s->menu.cursor = (unsigned)(at < 0 ? at + n : at);
}

/* ---- the city -------------------------------------------------------- */

bool lib_session_start(LibSession *s, uint16_t mission, bool hard,
                       const uint8_t plot[LIBERATION_PLOT_BYTES],
                       LibNameSource names, void *user) {
    if (!s) return false;
    memset(s, 0, sizeof(*s));
    s->building = -1;
    s->opponent = -1;
    s->loaded = lib_mission_load(&s->mission, mission, hard, plot, names, user) &&
                lib_session_enter_city(s, s->mission.buildings[1 % s->mission.building_count].city, -1);
    if (!s->loaded) return false;
    /* Begin where the first address in the newspaper is. */
    for (unsigned i = 0; i < s->mission.building_count; i++)
        if (s->mission.buildings[i].known) {
            s->loaded = lib_session_enter_city(s, s->mission.buildings[i].city, -1);
            break;
        }
    if (s->loaded) {
        open_news(s);
        add_line(s, LIB_ACT_DIFFICULTY, 0, "%s",
                 hard ? _("Give me an easier case") : _("Give me a harder case"));
    }
    return s->loaded;
}

static CityDirection open_direction(const CityGridState *grid, int x, int y) {
    for (int d = 0; d < 4; d++)
        if (city_nav_is_road(grid, x + dx[d], y + dy[d])) return (CityDirection)d;
    return CITY_DIR_NORTH;
}

bool lib_session_enter_city(LibSession *s, unsigned city, int from) {
    if (!s || city >= CITYGRID_CITIES) return false;
    CityGridInput in;
    lib_mission_city_input(&s->mission, &in, city);
    if (!citygrid_generate(&s->grid, &in)) return false;
    s->city = city;
    memset(s->person_gone, 0, sizeof(s->person_gone));
    int x = s->grid.start % CITYGRID_WIDTH, y = s->grid.start / CITYGRID_WIDTH;
    CityDirection facing = open_direction(&s->grid, x, y);
    for (int side = 0; from >= 0 && side < 4; side++) {
        if (citygrid_neighbours[city][side] != from) continue;
        for (int i = 0; i < CITYGRID_CELLS; i++) {
            int ex = i % CITYGRID_WIDTH - dx[side], ey = i / CITYGRID_WIDTH - dy[side];
            if (city_nav_exit_side(&s->grid, i % CITYGRID_WIDTH, i / CITYGRID_WIDTH) != side ||
                !city_nav_is_road(&s->grid, ex, ey)) continue;
            x = ex;
            y = ey;
            facing = (CityDirection)((side + 2) & 3);
            break;
        }
        break;
    }
    city_nav_init(&s->nav, x, y, facing);
    return true;
}

LibEvent lib_session_step(LibSession *s, bool forward) {
    if (!s || !s->loaded || s->nav.moving) return LIB_EVENT_NONE;
    int d = (s->nav.facing + (forward ? 0 : 2)) & 3;
    int side = city_nav_exit_side(&s->grid, s->nav.cell_x + dx[d], s->nav.cell_y + dy[d]);
    if (side >= 0 && side == d && citygrid_neighbours[s->city][side] >= 0) {
        unsigned from = s->city;
        if (!lib_session_enter_city(s, (unsigned)citygrid_neighbours[from][side], (int)from))
            return LIB_EVENT_NONE;
        return LIB_EVENT_MOVED;
    }
    if (forward) city_nav_move_forward(&s->nav, &s->grid);
    else city_nav_move_backward(&s->nav, &s->grid);
    return LIB_EVENT_NONE;
}

static bool is_gang(uint8_t type) { return type == 0xA6 || type == 0xB3; }
static bool is_police(uint8_t type) { return type == 0xB5 || type == 0xBA; }

LibEvent lib_session_arrived(LibSession *s, const GameState *gs) {
    if (!s || !s->loaded) return LIB_EVENT_NONE;
    unsigned pos = (unsigned)(s->nav.cell_y * CITYGRID_WIDTH + s->nav.cell_x);
    for (unsigned i = 0; i < s->grid.person_count; i++) {
        const CityGridPerson *p = &s->grid.people[i];
        /* A position with height bits belongs to somebody overhead. */
        if (s->person_gone[i] || p->pos != pos) continue;
        if (!is_gang(p->type) && !(is_police(p->type) && gs && gs->wanted)) continue;
        s->opponent = (int)i;
        return LIB_EVENT_GUARDS;
    }
    return LIB_EVENT_NONE;
}

static LibEvent enter_building(LibSession *s, unsigned address) {
    s->address = address;
    s->building = lib_mission_building_at(&s->mission, s->city, address);
    s->place = (LibPlace)LIB_PLACE_HOME;
    if (s->building >= 0) {
        s->place = s->mission.buildings[s->building].place;
        s->mission.buildings[s->building].known = true;
        lib_mission_place_name(&s->mission, (unsigned)s->building,
                               s->place_name, sizeof(s->place_name));
        if (s->mission.buildings[s->building].prison) {
            s->opponent = -1;
            return LIB_EVENT_GUARDS;
        }
    } else {
        lib_city_place_name(&s->grid, address, s->mission.names, s->mission.names_user,
                            &s->place, s->place_name, sizeof(s->place_name));
    }
    open_building(s);
    return LIB_EVENT_NONE;
}

LibEvent lib_session_use(LibSession *s, GameState *gs) {
    (void)gs;
    if (!s || !s->loaded || s->nav.moving) return LIB_EVENT_NONE;
    int x = s->nav.cell_x, y = s->nav.cell_y, d = s->nav.facing & 3;
    unsigned address = city_nav_door(&s->grid, x, y, s->nav.facing);
    if (address) return enter_building(s, address);
    uint8_t here = city_nav_get_cell(&s->grid, x, y);
    uint8_t ahead = city_nav_get_cell(&s->grid, x + dx[d], y + dy[d]);
    if (here == CITYGRID_PHONE || ahead == CITYGRID_PHONE || here == CITYGRID_START)
        open_taxi(s);
    return LIB_EVENT_NONE;
}

/* ---- choices --------------------------------------------------------- */

static bool charge(LibSession *s, GameState *gs, int price) {
    if (gs->gold >= price) {
        gs->gold -= price;
        return true;
    }
    say(s, _("You only have %d credits."), gs->gold);
    return false;
}

static LibEvent ride(LibSession *s, GameState *gs, int building, unsigned city) {
    if (city >= CITYGRID_CITIES) return LIB_EVENT_NONE;
    if (!charge(s, gs, city == s->city ? TAXI_FARE : TAXI_CITY_FARE)) return LIB_EVENT_NONE;
    if (city != s->city && !lib_session_enter_city(s, city, -1)) return LIB_EVENT_NONE;
    if (building >= 0) {
        int x, y;
        CityDirection facing;
        unsigned address = lib_mission_address_of(&s->mission, (unsigned)building);
        if (city_nav_find_door(&s->grid, address, &x, &y, &facing))
            city_nav_init(&s->nav, x, y, facing);
    }
    close_menu(s);
    return LIB_EVENT_MOVED;
}

int lib_session_repair_price(const GameState *gs) {
    int missing = 0;
    for (int i = 0; i < 4; i++) {
        missing += gs->droids[i].hp_max - gs->droids[i].hp;
        missing += gs->droids[i].energy_max - gs->droids[i].energy;
    }
    return (missing + 7) / 8;
}

static void repair(LibSession *s, GameState *gs) {
    int price = lib_session_repair_price(gs);
    if (price <= 0) {
        say(s, "%s", _("The droids are in perfect order."));
        return;
    }
    /* Nobody is turned away: a party that is broke gets what it can pay for
     * and would otherwise have no way on. */
    if (price > gs->gold) price = gs->gold < 0 ? 0 : gs->gold;
    gs->gold -= price;
    for (int i = 0; i < 4; i++) {
        gs->droids[i].hp = gs->droids[i].hp_max;
        gs->droids[i].energy = gs->droids[i].energy_max;
    }
    say(s, _("The droids are repaired for %d credits."), price);
}

static void search_room(LibSession *s) {
    uint8_t found[4];
    unsigned n = lib_mission_search(&s->mission, (unsigned)s->building, s->room, found);
    open_person(s);
    if (!n) say(s, "%s", _("There is nothing of interest here."));
    for (unsigned i = 0; i < n; i++)
        say(s, _("You found: %s."),
            s->mission.item_names[found[i] & (LIB_MISSION_ITEMS - 1)]);
}

LibEvent lib_session_choose(LibSession *s, GameState *gs, unsigned index) {
    if (!s || !gs || !s->loaded || index >= s->menu.line_count) return LIB_EVENT_NONE;
    LibMenuLine line = s->menu.lines[index];
    s->menu.cursor = index;
    unsigned b = (unsigned)s->building;
    switch ((LibAction)line.action) {
        case LIB_ACT_CLOSE:  return lib_session_back(s);
        case LIB_ACT_BACK:   open_building(s); break;
        case LIB_ACT_GO:
            return ride(s, gs, line.value, s->mission.buildings[line.value].city);
        case LIB_ACT_CITY:   return ride(s, gs, -1, (unsigned)line.value);
        case LIB_ACT_COUNTER: return LIB_EVENT_COUNTER;
        case LIB_ACT_REPAIR: repair(s, gs); break;
        case LIB_ACT_PERSON:
            s->room = (unsigned)line.value;
            open_person(s);
            break;
        case LIB_ACT_TALK:
            if (lib_mission_talk(&s->mission, b, s->room) >= 0) open_person(s);
            break;
        case LIB_ACT_GIVE:
            if (lib_mission_give(&s->mission, b, s->room) >= 0) open_person(s);
            break;
        case LIB_ACT_PAY:
            if (lib_mission_pay(&s->mission, b, s->room, &gs->gold) >= 0) open_person(s);
            else say(s, _("You only have %d credits."), gs->gold);
            break;
        case LIB_ACT_SEARCH: search_room(s); break;
        case LIB_ACT_DIFFICULTY: return LIB_EVENT_DIFFICULTY;
    }
    return LIB_EVENT_NONE;
}

LibEvent lib_session_back(LibSession *s) {
    if (!s) return LIB_EVENT_NONE;
    LibScreen was = s->menu.screen;
    if (was == LIB_SCREEN_PERSON) {
        open_building(s);
        return LIB_EVENT_NONE;
    }
    close_menu(s);
    return was == LIB_SCREEN_FREED ? LIB_EVENT_MISSION_DONE : LIB_EVENT_NONE;
}

/* ---- fights ---------------------------------------------------------- */

unsigned lib_session_threat(const LibSession *s) {
    if (!s) return 0;
    unsigned threat = s->mission.mission / 64u; /* 0-3 */
    if (s->opponent < 0) return threat + (s->mission.hard ? 4 : 3);
    if ((unsigned)s->opponent >= s->grid.person_count) return threat;
    /* Later patrols carry better arms: 0x80, 0xE0 and then 0xC0. */
    uint8_t arms = s->grid.people[s->opponent].data;
    return threat + (arms == 0xC0 ? 3 : arms == 0xE0 ? 2 : arms == 0x80 ? 0 : 1);
}

void lib_session_fight_won(LibSession *s, GameState *gs) {
    if (!s || !gs) return;
    int opponent = s->opponent;
    int reward = 60 + 30 * (int)lib_session_threat(s);
    s->opponent = -1;
    if (opponent >= 0) {
        if (opponent < CITYGRID_MAX_PEOPLE) s->person_gone[opponent] = true;
        gs->gold += reward;
        return;
    }
    if (s->building < 0) return;
    gs->gold += reward;
    if (lib_mission_is_victim_here(&s->mission, (unsigned)s->building)) {
        s->mission.victim_found = true;
        open_freed(s);
        return;
    }
    open_menu(s, LIB_SCREEN_BUILDING, s->place_name);
    if (s->mission.victim_found) say(s, "%s", _("The cells are empty."));
    else say(s, _("The cells are open, but %s is not here."), s->mission.victim);
    add_line(s, LIB_ACT_CLOSE, 0, "%s", _("Leave"));
}

void lib_session_counter(const LibSession *s, CityBuilding *out, uint16_t *seed) {
    static const uint8_t types[] = {
        [LIB_PLACE_RECORDS] = BUILDING_RECORDS, [LIB_PLACE_POLICE] = BUILDING_POLICE,
        [LIB_PLACE_LIBRARY] = BUILDING_LIBRARY, [LIB_PLACE_SHOP] = BUILDING_SHOP,
        [LIB_PLACE_BAR] = BUILDING_BAR, [LIB_PLACE_OFFICE] = BUILDING_BUSINESS,
        [LIB_PLACE_FACTORY] = BUILDING_INDUSTRIAL, [LIB_PLACE_HOME] = BUILDING_RESIDENCE,
    };
    if (!s || !out) return;
    memset(out, 0, sizeof(*out));
    out->type = types[s->place & 7];
    snprintf(out->name, sizeof(out->name), "%s", s->place_name);
    if (seed)
        *seed = (uint16_t)((s->mission.mission * 9u + s->city) * 0x5E5u +
                           s->address * 0x29u + 1u);
}

/* ---- saves ----------------------------------------------------------- */

size_t lib_session_get_progress(const LibSession *s, uint8_t *out) {
    if (!s || !s->loaded || !out) return 0;
    out[0] = (uint8_t)s->city;
    lib_mission_get_progress(&s->mission, out + 1);
    return 1 + lib_mission_progress_size(&s->mission);
}

bool lib_session_set_progress(LibSession *s, const uint8_t *in, size_t size,
                              int x, int y, CityDirection facing) {
    if (!s || !s->loaded || !in || size < 1 || in[0] >= CITYGRID_CITIES ||
        !lib_mission_set_progress(&s->mission, in + 1, size - 1) ||
        !lib_session_enter_city(s, in[0], -1)) return false;
    if (city_nav_is_road(&s->grid, x, y)) city_nav_init(&s->nav, x, y, facing);
    close_menu(s);
    return true;
}
