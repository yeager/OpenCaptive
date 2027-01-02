#include "liberation_mission.h"
#include "i18n.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint16_t ror16(unsigned v, unsigned n) {
    n &= 15;
    v &= 0xFFFF;
    return (uint16_t)(n ? v >> n | v << (16 - n) : v);
}
static uint16_t step(uint16_t v) { return (uint16_t)(v * 0x5E5u + 0x29u); }

static bool make_name(LibNameSource names, void *user, unsigned kind,
                      uint16_t seed, char *out, size_t size) {
    unsigned subtype;
    if (!size) return false;
    out[0] = '\0';
    return names && names(user, kind, seed, out, size, &subtype);
}

/* ---- records --------------------------------------------------------- */

static LibPlace place_of(unsigned trade) {
    if (trade & 8) return trade & 1 ? LIB_PLACE_POLICE : LIB_PLACE_LIBRARY;
    return (LibPlace)(trade & 7);
}

static void read_room(LibMissionRoom *room, const uint8_t *p) {
    memset(room, 0, sizeof(*room));
    room->flags = be16(p);
    room->target = be16(p + 6);
    for (unsigned i = 0; i < 4; i++) {
        uint8_t c = p[2 + i];
        /* With either of these flags the first byte is a number, not an
         * item, and the second is unused. */
        if ((room->flags & 0x30) && i < 1) continue;
        if (!c || c == 0xFF) continue;
        if (c & 0x80) room->finds[room->find_count++] = c & 0x3F;
        else if (!(c & 0x40)) room->wants[room->want_count++] = c;
    }
}

static bool read_buildings(LibMission *m) {
    const uint8_t *b = m->plot;
    size_t at = m->hard ? be16(b + 2) : 8;
    if (at + 2 > sizeof(m->plot)) return false;
    unsigned n = be16(b + at);
    size_t base = at + 2, p = base;
    if (!n || n > LIB_MISSION_MAX_BUILDINGS) return false;
    for (unsigned i = 0; i < n; i++) {
        if (p + 8 > sizeof(m->plot)) return false;
        LibMissionBuilding *d = &m->buildings[i];
        const uint8_t *r = b + p;
        d->offset = (uint16_t)(p - base);
        d->city = r[0] & 15;
        d->id = r[1];
        d->place = place_of(r[2] & 15);
        d->prison = (r[3] & 0x80) != 0;
        d->known = (r[3] & 0xC0) == 0x40;
        d->room_count = d->prison ? 0 : r[3] & 3;
        if (d->city >= CITYGRID_CITIES) return false;
        p += 8;
        for (unsigned j = 0; j < d->room_count; j++, p += 8) {
            if (p + 8 > sizeof(m->plot)) return false;
            read_room(&d->rooms[j], b + p);
        }
    }
    m->building_count = n;
    /* Occupants point at other records by offset. */
    for (unsigned i = 0; i < n; i++)
        for (unsigned j = 0; j < m->buildings[i].room_count; j++) {
            LibMissionRoom *room = &m->buildings[i].rooms[j];
            int target = -1;
            for (unsigned k = 0; k < n && target < 0; k++)
                if (m->buildings[k].offset == room->target) target = (int)k;
            if (target < 0) return false;
            room->target = target;
        }
    return m->buildings[0].prison;
}

/* ---- text ------------------------------------------------------------ */

static void copy_plain(char *out, size_t size, const uint8_t *in, size_t n) {
    size_t w = 0;
    for (size_t i = 0; i < n && in[i] && w + 1 < size; i++)
        if (in[i] == '\n' || (in[i] >= ' ' && in[i] < 127)) out[w++] = (char)in[i];
    while (w && isspace((unsigned char)out[w - 1])) w--;
    out[w] = '\0';
}

static unsigned number(const char **s) {
    unsigned n = 0;
    while (isdigit((unsigned char)**s)) n = n * 10 + (unsigned)(*(*s)++ - '0');
    return n;
}

/* An item's name may ask for a number, a person or a company. */
static void item_name(LibMission *m, char *out, size_t size,
                      const uint8_t *in, size_t n, uint16_t seed) {
    char raw[128];
    copy_plain(raw, sizeof(raw), in, n);
    size_t w = 0;
    const char *s = raw;
    while (*s == ' ') s++;
    while (*s && w + 1 < size) {
        if (*s != '^') { out[w++] = *s++; continue; }
        char what = s[1];
        if (!what) break;
        s += 2;
        char text[64] = "";
        seed = step(seed);
        if (what == 'N' || what == 'B') {
            unsigned low = number(&s), high = low;
            if (*s == '-') { s++; high = number(&s); }
            if (high < low) high = low;
            unsigned value = low + seed % (high - low + 1);
            if (what == 'N') snprintf(text, sizeof(text), "%u", value);
            else make_name(m->names, m->names_user, value + 1, seed, text, sizeof(text));
        } else if (what == 'P') {
            make_name(m->names, m->names_user, 1, seed, text, sizeof(text));
        }
        for (const char *t = text; *t && w + 1 < size; t++) out[w++] = *t;
    }
    out[w] = '\0';
}

static void read_items(LibMission *m, size_t at, size_t end) {
    for (unsigned i = 0; i < LIB_MISSION_ITEMS; i++) m->item_kind[i] = (uint8_t)i;
    const uint8_t *b = m->plot;
    for (size_t p = at; p + 6 < end; p++) {
        if (b[p] != '@' || b[p + 1] != 'T') continue;
        unsigned id = b[p + 2];
        if (id >= LIB_MISSION_ITEMS) continue;
        if (b[p + 5] == '|') {
            if (b[p + 6] < LIB_MISSION_ITEMS) m->item_kind[id] = b[p + 6];
            p += 6;
        } else {
            size_t n = 0;
            while (p + 5 + n < end && b[p + 5 + n]) n++;
            item_name(m, m->item_names[id], sizeof(m->item_names[id]),
                      b + p + 5, n, be16(b + p + 3));
            p += 5 + n;
        }
    }
    for (unsigned i = 0; i < LIB_MISSION_ITEMS; i++) {
        unsigned kind = i;
        for (unsigned hops = 0; hops < LIB_MISSION_ITEMS && m->item_kind[kind] != kind; hops++)
            kind = m->item_kind[kind];
        if (kind != i) memcpy(m->item_names[i], m->item_names[kind], sizeof(m->item_names[i]));
    }
    for (unsigned i = 0; i < LIB_MISSION_ITEMS; i++) {
        unsigned hops = 0;
        while (m->item_kind[m->item_kind[i]] != m->item_kind[i] && hops++ < LIB_MISSION_ITEMS)
            m->item_kind[i] = m->item_kind[m->item_kind[i]];
        if (!m->item_names[i][0])
            snprintf(m->item_names[i], sizeof(m->item_names[i]), "%s", _("sealed package"));
    }
}

static void read_news(LibMission *m, size_t at, size_t end) {
    /* {..} marks the spots other text refers back to. {C}, {$} and {/} sit
     * around words that belong to the story, so only the marks go. */
    size_t w = 0;
    for (size_t p = at; p < end && m->plot[p] && w + 1 < sizeof(m->news); p++) {
        uint8_t c = m->plot[p];
        if (c == '{') {
            size_t q = p + 1;
            while (q < end && q < p + 8 && m->plot[q] && m->plot[q] != '}') q++;
            if (q < end && m->plot[q] == '}') { p = q; continue; }
        }
        if (c == '\n' || (c >= ' ' && c < 127)) m->news[w++] = (char)c;
    }
    while (w && isspace((unsigned char)m->news[w - 1])) w--;
    m->news[w] = '\0';
}

static bool read_text(LibMission *m) {
    const uint8_t *b = m->plot;
    size_t end = be16(b), at = be16(b + 4), news = be16(b + 6);
    if (end > sizeof(m->plot) || at >= end || news < at || news >= end) return false;
    for (size_t p = at; p + 2 < news; p++) {
        char *out = NULL;
        if (b[p] != '@') continue;
        if (b[p + 1] == 'C' && b[p + 2] == 'c') out = m->city_name;
        else if (b[p + 1] == 'V' && b[p + 2] == 'v') out = m->victim;
        else if (b[p + 1] == 'N' && b[p + 2] == 'n') out = m->newspaper;
        else if (b[p + 1] == 'T') break; /* item definitions hold raw bytes */
        if (out) copy_plain(out, sizeof(m->city_name), b + p + 3, news - p - 3);
    }
    read_items(m, at, news);
    read_news(m, news, end);
    return m->city_name[0] && m->victim[0];
}

bool lib_mission_load(LibMission *m, uint16_t mission, bool hard,
                      const uint8_t plot[LIBERATION_PLOT_BYTES],
                      LibNameSource names, void *user) {
    if (!m || !plot) return false;
    memset(m, 0, sizeof(*m));
    m->mission = mission;
    m->hard = hard;
    m->names = names;
    m->names_user = user;
    memcpy(m->plot, plot, sizeof(m->plot));
    return read_buildings(m) && read_text(m);
}

/* ---- the city -------------------------------------------------------- */

void lib_mission_city_input(LibMission *m, CityGridInput *in, unsigned city) {
    citygrid_input_init(in, m->mission, (uint16_t)city);
    size_t second = be16(m->plot + 2);
    size_t text = be16(m->plot + 4);
    if (second < 10 || text < second + 2 || text > sizeof(m->plot)) return;
    in->plot[0] = (CityGridPlotList){ m->plot + 10, second - 10, be16(m->plot + 8) };
    in->plot[1] = (CityGridPlotList){ m->plot + second + 2, text - second - 2,
                                      be16(m->plot + second) };
}

static size_t list_base(const LibMission *m) {
    return m->hard ? be16(m->plot + 2) + 2u : 10u;
}

unsigned lib_mission_address_of(const LibMission *m, unsigned building) {
    if (!m || building >= m->building_count) return 0;
    return m->plot[list_base(m) + m->buildings[building].offset + 4];
}

int lib_mission_building_at(const LibMission *m, unsigned city, unsigned address) {
    if (!m || !address) return -1;
    for (unsigned i = 0; i < m->building_count; i++)
        if (m->buildings[i].city == city && lib_mission_address_of(m, i) == address)
            return (int)i;
    return -1;
}

const char *lib_mission_zone(unsigned city) {
    static const char *const zones[CITYGRID_CITIES] = {
        "Alpha", "Beta", "Gamma", "Delta", "Epsilon", "Zeta", "Eta", "Theta", "Iota"
    };
    return city < CITYGRID_CITIES ? zones[city] : "";
}

/* ---- names ----------------------------------------------------------- */

static void place_name(LibNameSource names, void *user, LibPlace place,
                       uint16_t seed, char *out, size_t size) {
    switch (place) {
        case LIB_PLACE_RECORDS: snprintf(out, size, "%s", _("City Records Office")); return;
        case LIB_PLACE_POLICE:  snprintf(out, size, "%s", _("Security station")); return;
        case LIB_PLACE_LIBRARY: snprintf(out, size, "%s", _("Library")); return;
        case LIB_PLACE_HOME:    snprintf(out, size, "%s", _("Private home")); return;
        default: break;
    }
    if (!make_name(names, user, (unsigned)place + 1, seed, out, size))
        snprintf(out, size, "%s", _("Business"));
}

static uint16_t building_seed(const LibMission *m, const LibMissionBuilding *d) {
    unsigned trade = m->plot[list_base(m) + d->offset + 2] & 15;
    uint8_t low = (uint8_t)(d->city * 16 + trade + m->mission);
    return step(ror16((unsigned)d->id << 8 | low, low));
}

void lib_mission_place_name(const LibMission *m, unsigned building,
                            char *out, size_t size) {
    if (!size) return;
    out[0] = '\0';
    if (!m || building >= m->building_count) return;
    const LibMissionBuilding *d = &m->buildings[building];
    place_name(m->names, m->names_user, d->place, building_seed(m, d), out, size);
}

void lib_mission_address(const LibMission *m, unsigned building,
                         char *out, size_t size) {
    if (!size) return;
    out[0] = '\0';
    if (!m || building >= m->building_count) return;
    const LibMissionBuilding *d = &m->buildings[building];
    char place[64], street[64];
    lib_mission_place_name(m, building, place, sizeof(place));
    uint16_t seed = (uint16_t)(m->mission << 8 | d->id);
    make_name(m->names, m->names_user, 8, seed, street, sizeof(street));
    unsigned number = seed ^ 0x1234u, low = number & 0xFF;
    number = (number & 0xFF00) | ((low >> 3 | low << 5) & 0xFF);
    snprintf(out, size, _("%s zone: %s, %u %s"), lib_mission_zone(d->city),
             place, number % 14 + 1, street);
}

void lib_mission_person(const LibMission *m, unsigned building, unsigned room,
                        char *out, size_t size) {
    if (!size) return;
    out[0] = '\0';
    if (!m || building >= m->building_count) return;
    uint16_t seed;
    if (room == 0) {
        /* The person the newspaper names for this building. */
        seed = building_seed(m, &m->buildings[building]);
        if (!(seed & 8)) seed = step(seed);
    } else {
        seed = (uint16_t)((m->mission << 8 | m->buildings[building].id) ^ 0x542A);
        for (unsigned i = 0; i < (room & 3) + 2; i++) seed = step(seed);
    }
    unsigned kind = seed * 3u >> 16;
    if (!make_name(m->names, m->names_user, kind ? kind - 1 : 3, seed, out, size))
        snprintf(out, size, "%s", _("Resident"));
}

void lib_city_place_name(const CityGridState *grid, unsigned address,
                         LibNameSource names, void *user,
                         LibPlace *place, char *out, size_t size) {
    if (size) out[0] = '\0';
    if (!grid || !size || !address || address > CITYGRID_MAX_ADDRESSES) return;
    unsigned trade = grid->addresses[address - 1].trade & 15;
    LibPlace p = place_of(trade);
    uint8_t low = (uint8_t)((grid->city & 15) * 16 + trade + grid->mission);
    uint16_t seed = step(ror16(((address + 0x96) & 0xFF) << 8 | low, low));
    if (place) *place = p;
    place_name(names, user, p, seed, out, size);
}

void lib_city_street_name(const CityGridState *grid, unsigned street,
                          LibNameSource names, void *user,
                          char *out, size_t size) {
    if (size) out[0] = '\0';
    if (!grid || !size) return;
    int index = (int)(street & 0x7F) - grid->main_streets;
    uint16_t seed;
    if (index >= 0 && index < CITYGRID_MAX_STREETS && grid->street_names[index] != 0xFF)
        seed = (uint16_t)(grid->mission << 8 | grid->street_names[index]);
    else
        seed = (uint16_t)(grid->city * 0x32 + index + (grid->mission << 8) +
                          grid->mission + 0x96);
    make_name(names, user, 8, seed, out, size);
}

/* ---- people ---------------------------------------------------------- */

static LibMissionRoom *room_of(LibMission *m, unsigned building, unsigned room) {
    if (!m || building >= m->building_count ||
        room >= m->buildings[building].room_count) return NULL;
    return &m->buildings[building].rooms[room];
}

LibRoomMood lib_mission_mood(const LibMission *m, unsigned building, unsigned room) {
    const LibMissionRoom *r = room_of((LibMission *)m, building, room);
    if (!r || r->talked) return LIB_ROOM_TALKED;
    if (r->flags & 0x20) return LIB_ROOM_WANTS_MONEY;
    return (r->flags & 0x40) && r->want_count ? LIB_ROOM_WANTS_ITEM : LIB_ROOM_WILLING;
}

unsigned lib_mission_bribe(const LibMission *m, unsigned building, unsigned room) {
    switch (lib_mission_mood(m, building, room)) {
        case LIB_ROOM_WANTS_MONEY: {
            size_t at = list_base(m) + m->buildings[building].offset + 8 + room * 8u + 2;
            return (m->plot[at] & 0x7Fu) * 5u + 10u;
        }
        case LIB_ROOM_WANTS_ITEM: return 100; /* the item may be out of reach */
        default: return 0;
    }
}

int lib_mission_offer(const LibMission *m, unsigned building, unsigned room) {
    const LibMissionRoom *r = room_of((LibMission *)m, building, room);
    if (!r || lib_mission_mood(m, building, room) != LIB_ROOM_WANTS_ITEM) return -1;
    for (unsigned i = 0; i < r->want_count; i++)
        for (unsigned item = 0; item < LIB_MISSION_ITEMS; item++)
            if ((m->items >> item & 1) && m->item_kind[item] == m->item_kind[r->wants[i]])
                return (int)item;
    return -1;
}

static int reveal(LibMission *m, LibMissionRoom *r) {
    r->talked = true;
    m->buildings[r->target].known = true;
    return r->target;
}

int lib_mission_talk(LibMission *m, unsigned building, unsigned room) {
    return lib_mission_mood(m, building, room) == LIB_ROOM_WILLING
               ? reveal(m, room_of(m, building, room)) : -1;
}

int lib_mission_give(LibMission *m, unsigned building, unsigned room) {
    int item = lib_mission_offer(m, building, room);
    if (item < 0) return -1;
    m->items &= ~(UINT64_C(1) << item);
    return reveal(m, room_of(m, building, room));
}

int lib_mission_pay(LibMission *m, unsigned building, unsigned room, int *gold) {
    unsigned price = lib_mission_bribe(m, building, room);
    if (!price || !gold || *gold < 0 || (unsigned)*gold < price) return -1;
    *gold -= (int)price;
    return reveal(m, room_of(m, building, room));
}

unsigned lib_mission_search(LibMission *m, unsigned building, unsigned room,
                            uint8_t found[4]) {
    LibMissionRoom *r = room_of(m, building, room);
    if (!r || r->searched) return 0;
    r->searched = true;
    for (unsigned i = 0; i < r->find_count; i++) {
        found[i] = r->finds[i];
        m->items |= UINT64_C(1) << r->finds[i];
    }
    return r->find_count;
}

bool lib_mission_is_victim_here(const LibMission *m, unsigned building) {
    return m && m->building_count && building == 0 && !m->victim_found;
}

/* ---- progress -------------------------------------------------------- */

size_t lib_mission_progress_size(const LibMission *m) {
    return m ? 10u + m->building_count : 0;
}

void lib_mission_get_progress(const LibMission *m, uint8_t *out) {
    out[0] = (uint8_t)m->building_count;
    out[1] = m->victim_found;
    for (unsigned i = 0; i < 8; i++) out[2 + i] = (uint8_t)(m->items >> (i * 8));
    for (unsigned i = 0; i < m->building_count; i++) {
        uint8_t v = m->buildings[i].known;
        for (unsigned j = 0; j < LIB_MISSION_MAX_ROOMS; j++)
            v |= (uint8_t)(m->buildings[i].rooms[j].searched << (1 + j * 2) |
                           m->buildings[i].rooms[j].talked << (2 + j * 2));
        out[10 + i] = v;
    }
}

bool lib_mission_set_progress(LibMission *m, const uint8_t *in, size_t size) {
    if (!m || !in || size < 10 || in[0] != m->building_count ||
        size < lib_mission_progress_size(m)) return false;
    m->victim_found = in[1] != 0;
    m->items = 0;
    for (unsigned i = 0; i < 8; i++) m->items |= (uint64_t)in[2 + i] << (i * 8);
    for (unsigned i = 0; i < m->building_count; i++) {
        uint8_t v = in[10 + i];
        m->buildings[i].known = v & 1;
        for (unsigned j = 0; j < LIB_MISSION_MAX_ROOMS; j++) {
            m->buildings[i].rooms[j].searched = v >> (1 + j * 2) & 1;
            m->buildings[i].rooms[j].talked = v >> (2 + j * 2) & 1;
        }
    }
    return true;
}
