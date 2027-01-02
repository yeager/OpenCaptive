#include "liberation_session.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* A small plot in PlotGen's layout, written for this test. Records:
 * 0 prison, 1 records office (known, talks, knows 2), 2 bar (wants item 5,
 * knows 3), 3 home (item 5 lies here, asks for money, knows 0). */
static uint8_t plot[LIBERATION_PLOT_BYTES];

static void put16(size_t at, unsigned v) {
    plot[at] = (uint8_t)(v >> 8);
    plot[at + 1] = (uint8_t)v;
}

static size_t put_building(size_t at, unsigned city, unsigned id, unsigned trade,
                           unsigned flags) {
    plot[at] = (uint8_t)city;
    plot[at + 1] = (uint8_t)id;
    plot[at + 2] = (uint8_t)trade;
    plot[at + 3] = (uint8_t)flags;
    return at + 8;
}

static size_t put_room(size_t at, unsigned flags, unsigned a, unsigned b, unsigned target) {
    put16(at, flags);
    plot[at + 2] = (uint8_t)a;
    plot[at + 3] = (uint8_t)b;
    put16(at + 6, target);
    return at + 8;
}

static void make_plot(void) {
    memset(plot, 0, sizeof(plot));
    enum { PRISON = 0, OFFICE = 8, BAR = 24, HOME = 40 };
    put16(8, 4);
    size_t at = put_building(10, 1, 10, 5, 0x80);
    at = put_building(at, 0, 11, 0, 0x41);
    at = put_room(at, 0x8000, 0, 0, BAR);
    at = put_building(at, 0, 12, 4, 0x01);
    at = put_room(at, 0x8040, 5, 0, HOME);
    at = put_building(at, 8, 13, 7, 0x01);
    at = put_room(at, 0x8020, 20, 0x80 | 5, PRISON);
    put16(2, (unsigned)at); /* the hard plot is a copy of the first record */
    put16(at, 1);
    at = put_building(at + 2, 1, 10, 5, 0x80);
    put16(4, (unsigned)at);
    static const char names[] = "@CcTest City\0@VvMr Innocent\0@NnThe Test\0";
    memcpy(plot + at, names, sizeof(names) - 1);
    at += sizeof(names) - 1;
    static const char item[] = { '@', 'T', 5, 0, 1, 'r', 'i', 'n', 'g', 0 };
    memcpy(plot + at, item, sizeof(item));
    at += sizeof(item);
    put16(6, (unsigned)at);
    static const char news[] = "Mr Innocent is {C}innocent{/}.";
    memcpy(plot + at, news, sizeof(news));
    at += sizeof(news);
    put16(0, (unsigned)at);
}

static bool test_name(void *user, unsigned kind, uint16_t seed, char *out,
                      size_t size, unsigned *subtype) {
    (void)user;
    *subtype = 0;
    snprintf(out, size, "N%u-%04x", kind, seed);
    return true;
}

static LibSession s;
static GameState gs;

static void start(void) {
    make_plot();
    memset(&gs, 0, sizeof(gs));
    gs.gold = 1000;
    assert(lib_session_start(&s, 3, false, plot, test_name, NULL));
}

static LibEvent pick(LibAction action) {
    for (unsigned i = 0; i < s.menu.line_count; i++)
        if (s.menu.lines[i].action == action) return lib_session_choose(&s, &gs, i);
    assert(!"choice not offered");
    return LIB_EVENT_NONE;
}

static bool offered(LibAction action) {
    for (unsigned i = 0; i < s.menu.line_count; i++)
        if (s.menu.lines[i].action == action) return true;
    return false;
}

static LibEvent ride_and_enter(int building) {
    lib_session_open(&s, LIB_SCREEN_TAXI);
    bool found = false;
    for (unsigned i = 0; i < s.menu.line_count && !found; i++)
        if (s.menu.lines[i].action == LIB_ACT_GO && s.menu.lines[i].value == building) {
            assert(lib_session_choose(&s, &gs, i) == LIB_EVENT_MOVED);
            found = true;
        }
    assert(found);
    assert(s.menu.screen == LIB_SCREEN_STREET);
    LibEvent event = lib_session_use(&s, &gs);
    assert(s.building == building);
    return event;
}

static void test_whole_mission(void) {
    start();
    assert(s.menu.screen == LIB_SCREEN_NEWS);
    assert(strcmp(s.menu.title, "The Test") == 0);
    assert(strcmp(s.menu.text, "Mr Innocent is innocent.") == 0);
    lib_session_back(&s);

    /* Only the address from the newspaper is known. */
    assert(s.mission.buildings[1].known && !s.mission.buildings[2].known);
    assert(ride_and_enter(1) == LIB_EVENT_NONE);
    assert(gs.gold == 980 && s.city == 0);
    pick(LIB_ACT_PERSON);
    pick(LIB_ACT_TALK);
    assert(s.mission.buildings[2].known && !offered(LIB_ACT_TALK));
    lib_session_back(&s);
    lib_session_back(&s);

    ride_and_enter(2);
    assert(offered(LIB_ACT_COUNTER)); /* it is a bar */
    pick(LIB_ACT_PERSON);
    assert(strstr(s.menu.text, "ring") && !offered(LIB_ACT_GIVE));
    pick(LIB_ACT_PAY);
    assert(s.mission.buildings[3].known);
    lib_session_back(&s);
    lib_session_back(&s);

    ride_and_enter(3);
    assert(s.city == 8);
    pick(LIB_ACT_PERSON);
    pick(LIB_ACT_SEARCH);
    assert(s.mission.items == UINT64_C(1) << 5);
    assert(!offered(LIB_ACT_SEARCH));
    gs.gold = 0;
    pick(LIB_ACT_PAY);
    assert(!s.mission.buildings[0].known);
    gs.gold = 1000;
    pick(LIB_ACT_PAY);
    assert(s.mission.buildings[0].known && gs.gold < 1000);
    lib_session_back(&s);
    lib_session_back(&s);

    assert(ride_and_enter(0) == LIB_EVENT_GUARDS);
    assert(lib_session_threat(&s) > 0);
    lib_session_fight_won(&s, &gs);
    assert(s.mission.victim_found && s.menu.screen == LIB_SCREEN_FREED);
    assert(pick(LIB_ACT_CLOSE) == LIB_EVENT_MISSION_DONE);
}

static void test_item_is_handed_over(void) {
    start();
    s.mission.buildings[2].known = true;
    s.mission.items = UINT64_C(1) << 5;
    int gold = gs.gold;
    ride_and_enter(2);
    pick(LIB_ACT_PERSON);
    pick(LIB_ACT_GIVE);
    assert(s.mission.items == 0 && s.mission.buildings[3].known);
    assert(gs.gold == gold - 20);
}

static void test_taxi_needs_money(void) {
    start();
    gs.gold = 5;
    lib_session_open(&s, LIB_SCREEN_TAXI);
    assert(lib_session_choose(&s, &gs, 0) == LIB_EVENT_NONE);
    assert(s.menu.screen == LIB_SCREEN_TAXI && gs.gold == 5);
}

/* Walk out of the city on every side that has a neighbour and back again. */
static void test_borders_lead_to_the_neighbours(void) {
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    start();
    for (unsigned city = 0; city < CITYGRID_CITIES; city++)
        for (int side = 0; side < 4; side++) {
            int to = citygrid_neighbours[city][side];
            if (to < 0) continue;
            assert(lib_session_enter_city(&s, city, -1));
            bool left = false;
            for (int i = 0; i < CITYGRID_CELLS && !left; i++) {
                int x = i % CITYGRID_WIDTH, y = i / CITYGRID_WIDTH;
                if (city_nav_exit_side(&s.grid, x, y) != side ||
                    !city_nav_is_road(&s.grid, x - dx[side], y - dy[side])) continue;
                city_nav_init(&s.nav, x - dx[side], y - dy[side], (CityDirection)side);
                assert(lib_session_step(&s, true) == LIB_EVENT_MOVED);
                left = true;
            }
            assert(left && s.city == (unsigned)to);
            city_nav_turn_around(&s.nav);
            assert(lib_session_step(&s, true) == LIB_EVENT_MOVED);
            assert(s.city == city);
        }
}

static void test_patrols(void) {
    start();
    bool gang = false, police = false;
    for (unsigned city = 0; city < CITYGRID_CITIES; city++) {
        assert(lib_session_enter_city(&s, city, -1));
        for (unsigned i = 0; i < s.grid.person_count; i++) {
            CityGridPerson p = s.grid.people[i];
            if (p.pos >= CITYGRID_CELLS) continue;
            bool is_gang = p.type == 0xA6 || p.type == 0xB3;
            bool is_police = p.type == 0xB5 || p.type == 0xBA;
            if (!is_gang && !is_police) continue;
            s.grid.person_count = 1;
            s.grid.people[0] = p;
            city_nav_teleport(&s.nav, p.pos % CITYGRID_WIDTH, p.pos / CITYGRID_WIDTH);
            s.person_gone[0] = false;
            gs.wanted = 0;
            assert(lib_session_arrived(&s, &gs) == (is_gang ? LIB_EVENT_GUARDS : LIB_EVENT_NONE));
            gs.wanted = 1;
            assert(lib_session_arrived(&s, &gs) == LIB_EVENT_GUARDS);
            lib_session_fight_won(&s, &gs);
            assert(lib_session_arrived(&s, &gs) == LIB_EVENT_NONE);
            gang |= is_gang;
            police |= is_police;
            break;
        }
    }
    assert(gang || police);
}

static void test_progress_survives_a_save(void) {
    start();
    s.mission.buildings[2].known = true;
    s.mission.buildings[2].rooms[0].talked = true;
    s.mission.items = UINT64_C(1) << 5;
    assert(lib_session_enter_city(&s, 8, -1));
    int x = s.nav.cell_x, y = s.nav.cell_y;
    uint8_t saved[LIB_SESSION_PROGRESS_MAX];
    size_t size = lib_session_get_progress(&s, saved);
    assert(size > 0 && size <= sizeof(saved));

    start();
    assert(lib_session_set_progress(&s, saved, size, x, y, CITY_DIR_WEST));
    assert(s.city == 8 && s.nav.cell_x == x && s.nav.cell_y == y);
    assert(s.nav.facing == CITY_DIR_WEST && s.menu.screen == LIB_SCREEN_STREET);
    assert(s.mission.buildings[2].known && s.mission.buildings[2].rooms[0].talked);
    assert(!s.mission.buildings[3].known && s.mission.items == UINT64_C(1) << 5);

    assert(!lib_session_set_progress(&s, saved, size - 1, x, y, CITY_DIR_WEST));
    saved[0] = CITYGRID_CITIES;
    assert(!lib_session_set_progress(&s, saved, size, x, y, CITY_DIR_WEST));
}

static void test_repairs(void) {
    start();
    for (int i = 0; i < 4; i++) gs.droids[i].hp_max = gs.droids[i].energy_max = 100;
    assert(lib_session_repair_price(&gs) == 100);
    s.place = LIB_PLACE_SHOP;
    gs.gold = 30; /* not enough, but nobody is turned away */
    s.menu.lines[0] = (LibMenuLine){ .action = LIB_ACT_REPAIR };
    s.menu.line_count = 1;
    lib_session_choose(&s, &gs, 0);
    assert(gs.gold == 0 && gs.droids[3].hp == 100 && gs.droids[0].energy == 100);
}

static void test_damaged_plots_are_refused(void) {
    make_plot();
    assert(!lib_session_start(&s, 3, false, NULL, test_name, NULL));
    for (size_t at = 0; at < 120; at++)
        for (unsigned v = 0; v < 256; v += 51) {
            make_plot();
            plot[at] = (uint8_t)v;
            /* Whatever it makes of it, it must not read or write outside. */
            (void)lib_session_start(&s, 3, false, plot, test_name, NULL);
        }
    make_plot();
    put16(8, 0);
    assert(!lib_session_start(&s, 3, false, plot, test_name, NULL));
    assert(lib_session_use(&s, &gs) == LIB_EVENT_NONE);
}

int main(void) {
    test_whole_mission();
    test_item_is_handed_over();
    test_taxi_needs_money();
    test_borders_lead_to_the_neighbours();
    test_patrols();
    test_progress_survives_a_save();
    test_repairs();
    test_damaged_plots_are_refused();
    printf("All liberation_session tests passed\n");
    return 0;
}
