#include "liberation_citygen_grid.h"
#include "liberation_city_nav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Checksums of the cities the original CityGen 1.12 makes when the plot asks
 * for one shop and one home. */
static uint32_t checksum(const CityGridState *s) {
    uint32_t h = 2166136261u;
    const uint8_t *planes[3] = { s->cells, s->details, s->owners };
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < CITYGRID_CELLS; i++)
            h = (h ^ planes[p][i]) * 16777619u;
    return h;
}

static void test_same_cities_as_the_original(void) {
    static const struct { uint16_t mission, city; uint32_t sum; } known[] = {
        { 0, 0, 0xfb55c6adu },
        { 0, 8, 0x0d719aafu },
        { 1, 3, 0xec30a3e3u },
        { 17, 5, 0x3dd45f6fu },
        { 64, 1, 0x3ec615b2u },
        { 128, 7, 0x3da80e4fu },
        { 200, 4, 0xfe830fedu },
        { 255, 2, 0x760c94a6u },
    };
    static CityGridState s;
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        CityGridInput in;
        citygrid_input_init(&in, known[i].mission, known[i].city);
        uint8_t shop[8] = { (uint8_t)known[i].city, 40, 3 };
        uint8_t home[8] = { (uint8_t)known[i].city, 41, 7 };
        in.plot[0] = (CityGridPlotList){ shop, sizeof(shop), 1 };
        in.plot[1] = (CityGridPlotList){ home, sizeof(home), 1 };
        assert(citygrid_generate(&s, &in));
        if (checksum(&s) != known[i].sum)
            printf("mission %u city %u: %08x\n", known[i].mission, known[i].city, checksum(&s));
        assert(checksum(&s) == known[i].sum);
    }
}

static void mark_reachable(const CityGridState *s, bool seen[CITYGRID_CELLS]) {
    static int queue[CITYGRID_CELLS];
    int head = 0, tail = 0;
    memset(seen, 0, CITYGRID_CELLS);
    queue[tail++] = s->start;
    seen[s->start] = true;
    while (head < tail) {
        int c = queue[head++], x = c % CITYGRID_WIDTH, y = c / CITYGRID_WIDTH;
        const int next[4][2] = { {x, y - 1}, {x + 1, y}, {x, y + 1}, {x - 1, y} };
        for (int d = 0; d < 4; d++) {
            if (!city_nav_is_road(s, next[d][0], next[d][1])) continue;
            int o = next[d][1] * CITYGRID_WIDTH + next[d][0];
            if (seen[o]) continue;
            seen[o] = true;
            queue[tail++] = o;
        }
    }
}

static void test_every_address_can_be_visited(void) {
    static CityGridState s;
    static bool seen[CITYGRID_CELLS];
    for (uint16_t mission = 0; mission < 256; mission += 51)
        for (uint16_t city = 0; city < CITYGRID_CITIES; city++) {
            CityGridInput in;
            citygrid_input_init(&in, mission, city);
            assert(citygrid_generate(&s, &in));
            assert(s.start > 0 && s.cells[s.start] == CITYGRID_START);
            mark_reachable(&s, seen);
            for (unsigned a = 1; a <= (unsigned)s.premises + s.houses; a++) {
                int x, y;
                CityDirection facing;
                assert(city_nav_find_door(&s, a, &x, &y, &facing));
                assert(seen[y * CITYGRID_WIDTH + x]);
                assert(city_nav_door(&s, x, y, facing) == a);
            }
            for (int side = 0; side < 4; side++) {
                bool exits = false;
                for (int i = 0; i < CITYGRID_CELLS; i++)
                    exits |= city_nav_exit_side(&s, i % CITYGRID_WIDTH, i / CITYGRID_WIDTH) == side;
                assert(exits == (citygrid_neighbours[city][side] >= 0));
            }
        }
}

static void test_plot_buildings_get_addresses(void) {
    static CityGridState s;
    uint8_t records[16] = { 2, 40, 3, 0, 0, 0, 0, 0,   5, 41, 7, 0, 0, 0, 0, 0 };
    CityGridInput in;
    citygrid_input_init(&in, 7, 2);
    in.plot[0] = (CityGridPlotList){ records, sizeof(records), 2 };
    assert(citygrid_generate(&s, &in));
    assert(records[4] > 0 && records[4] <= s.premises + s.houses);
    assert(s.addresses[records[4] - 1].number & 0x80);
    assert(records[12] == 0); /* in another city */
}

static void test_bad_input(void) {
    static CityGridState s;
    CityGridInput in;
    citygrid_input_init(&in, 1, CITYGRID_CITIES);
    assert(!citygrid_generate(&s, &in));
    citygrid_input_init(&in, 1, 0);
    assert(!citygrid_generate(NULL, &in));
    assert(!citygrid_generate(&s, NULL));
    uint8_t cut[4] = { 0 };
    in.plot[0] = (CityGridPlotList){ cut, sizeof(cut), 50 };
    assert(citygrid_generate(&s, &in));
}

int main(void) {
    test_same_cities_as_the_original();
    test_every_address_can_be_visited();
    test_plot_buildings_get_addresses();
    test_bad_input();
    printf("All liberation_citygen_grid tests passed\n");
    return 0;
}
