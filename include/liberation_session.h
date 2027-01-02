#ifndef LIBERATION_SESSION_H
#define LIBERATION_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "game_state.h"
#include "liberation_city_nav.h"
#include "liberation_citygen.h"
#include "liberation_mission.h"

/* The player's side of a Liberation mission: walking the nine cities,
 * visiting buildings and asking around until the victim is found. It owns
 * the screens as plain text and choices, so the front end only draws them
 * and passes key presses on. */

#define LIB_MENU_LINES (LIB_MISSION_MAX_BUILDINGS + 4)
#define LIB_MISSIONS 255 /* as many as a save game can hold */

typedef enum {
    LIB_SCREEN_STREET = 0,  /* walking, no menu */
    LIB_SCREEN_NEWS,
    LIB_SCREEN_BOOK,        /* known addresses */
    LIB_SCREEN_ITEMS,
    LIB_SCREEN_TAXI,
    LIB_SCREEN_BUILDING,
    LIB_SCREEN_PERSON,
    LIB_SCREEN_FREED,
} LibScreen;

typedef enum {
    LIB_EVENT_NONE = 0,
    LIB_EVENT_MOVED,        /* the droids stand somewhere else */
    LIB_EVENT_GUARDS,       /* a fight the caller has to settle */
    LIB_EVENT_COUNTER,      /* open the ordinary shop, bar or desk */
    LIB_EVENT_MISSION_DONE,
    LIB_EVENT_DIFFICULTY,   /* start this mission over with the other plot */
} LibEvent;

typedef enum {
    LIB_ACT_CLOSE,
    LIB_ACT_GO,             /* value: building */
    LIB_ACT_CITY,           /* value: city */
    LIB_ACT_PERSON,         /* value: room */
    LIB_ACT_COUNTER,
    LIB_ACT_REPAIR,
    LIB_ACT_TALK,
    LIB_ACT_GIVE,
    LIB_ACT_PAY,
    LIB_ACT_SEARCH,
    LIB_ACT_BACK,
    LIB_ACT_DIFFICULTY,
} LibAction;

typedef struct {
    char label[128];
    uint8_t action;
    int value;
} LibMenuLine;

typedef struct {
    LibScreen screen;
    char title[128];
    char text[LIB_MISSION_NEWS];
    unsigned line_count;
    unsigned cursor;
    LibMenuLine lines[LIB_MENU_LINES];
} LibMenu;

typedef struct {
    LibMission mission;
    bool loaded;
    unsigned city;
    CityGridState grid;
    CityNavState nav;
    bool person_gone[CITYGRID_MAX_PEOPLE];
    /* The building being visited. */
    unsigned address;
    int building;            /* in the plot, or -1 */
    unsigned room;
    LibPlace place;
    char place_name[64];
    int opponent;            /* person in the street, or -1 for guards */
    LibMenu menu;
} LibSession;

/* mission counts from zero. The session starts in the first city with the
 * newspaper open. */
bool lib_session_start(LibSession *s, uint16_t mission, bool hard,
                       const uint8_t plot[LIBERATION_PLOT_BYTES],
                       LibNameSource names, void *user);
/* from: the city the droids walked out of, or -1 to arrive by taxi. */
bool lib_session_enter_city(LibSession *s, unsigned city, int from);

void lib_session_open(LibSession *s, LibScreen screen);
/* Step one cell ahead or back; walking off the map leads to the next city. */
LibEvent lib_session_step(LibSession *s, bool forward);
/* Call when a step has been completed. Reports gangs and, when the droids
 * are wanted, police in the way. */
LibEvent lib_session_arrived(LibSession *s, const GameState *gs);
/* Use what the droids face: a door, a phone box or the taxi. */
LibEvent lib_session_use(LibSession *s, GameState *gs);

void lib_session_move_cursor(LibSession *s, int by);
LibEvent lib_session_choose(LibSession *s, GameState *gs, unsigned line);
LibEvent lib_session_back(LibSession *s);

/* The fight is over and the droids won. */
void lib_session_fight_won(LibSession *s, GameState *gs);
/* How dangerous the opponents of the present fight are, 0-7. */
unsigned lib_session_threat(const LibSession *s);

/* The visited building in the form the shop code understands. */
void lib_session_counter(const LibSession *s, CityBuilding *out, uint16_t *seed);

int lib_session_repair_price(const GameState *gs);

/* Saved progress: the city and everything learnt so far. */
#define LIB_SESSION_PROGRESS_MAX (1 + 10 + LIB_MISSION_MAX_BUILDINGS)
size_t lib_session_get_progress(const LibSession *s, uint8_t *out);
bool lib_session_set_progress(LibSession *s, const uint8_t *in, size_t size,
                              int x, int y, CityDirection facing);

#endif
