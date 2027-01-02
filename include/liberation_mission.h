#ifndef LIBERATION_MISSION_H
#define LIBERATION_MISSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "liberation_citygen_grid.h"
#include "liberation_modules.h"

/* One Liberation mission as PlotGen wrote it: somebody has been jailed for a
 * crime they did not commit, and a chain of people in nine cities can tell
 * the droids where they are held. Reading the records, names and addresses
 * follows the original; how an occupant is persuaded is described below. */

#define LIB_MISSION_MAX_BUILDINGS 128
#define LIB_MISSION_MAX_ROOMS 3
#define LIB_MISSION_ITEMS 64
#define LIB_MISSION_NEWS 4096

typedef enum {
    LIB_PLACE_RECORDS = 0,
    LIB_PLACE_POLICE = 1,
    LIB_PLACE_LIBRARY = 2,
    LIB_PLACE_SHOP = 3,
    LIB_PLACE_BAR = 4,
    LIB_PLACE_OFFICE = 5,
    LIB_PLACE_FACTORY = 6,
    LIB_PLACE_HOME = 7,
} LibPlace;

/* Produces a name from a seed; see liberation_modules_name. */
typedef bool (*LibNameSource)(void *user, unsigned kind, uint16_t seed,
                              char *out, size_t size, unsigned *subtype);

typedef struct {
    uint16_t flags;
    uint8_t wants[4], finds[4];  /* item numbers */
    uint8_t want_count, find_count;
    int target;                  /* building this occupant knows about */
    bool searched;
    bool talked;                 /* has told what they know */
} LibMissionRoom;

typedef struct {
    uint16_t offset;
    uint8_t city, id;
    LibPlace place;
    bool prison;
    bool known;                  /* the player has the address */
    uint8_t room_count;
    LibMissionRoom rooms[LIB_MISSION_MAX_ROOMS];
} LibMissionBuilding;

typedef struct {
    uint16_t mission;
    bool hard;                   /* the longer of the two plots */
    LibNameSource names;
    void *names_user;
    uint8_t plot[LIBERATION_PLOT_BYTES];
    unsigned building_count;
    LibMissionBuilding buildings[LIB_MISSION_MAX_BUILDINGS];
    char city_name[40], victim[40], newspaper[40];
    char news[LIB_MISSION_NEWS];
    char item_names[LIB_MISSION_ITEMS][64];
    uint8_t item_kind[LIB_MISSION_ITEMS]; /* items of one kind are equal */
    uint64_t items;              /* carried */
    bool victim_found;
} LibMission;

typedef enum {
    LIB_ROOM_TALKED,      /* nothing more to say */
    LIB_ROOM_WILLING,     /* talks for free */
    LIB_ROOM_WANTS_ITEM,  /* talks for one of wants[], or for money */
    LIB_ROOM_WANTS_MONEY,
} LibRoomMood;

/* plot is PlotGen's buffer for that mission, generated with the same
 * difficulty. False when it is malformed. */
bool lib_mission_load(LibMission *m, uint16_t mission, bool hard,
                      const uint8_t plot[LIBERATION_PLOT_BYTES],
                      LibNameSource names, void *user);

/* Point the city generator at this mission's building lists. */
void lib_mission_city_input(LibMission *m, CityGridInput *in, unsigned city);

/* Building behind an address of the generated city, or -1 when the plot has
 * no interest in it. */
int lib_mission_building_at(const LibMission *m, unsigned city, unsigned address);
/* Address number of a building in the city last generated, or 0. */
unsigned lib_mission_address_of(const LibMission *m, unsigned building);

const char *lib_mission_zone(unsigned city);
void lib_mission_place_name(const LibMission *m, unsigned building,
                            char *out, size_t size);
/* "Epsilon zone: Name, 3 Mannson Corner" */
void lib_mission_address(const LibMission *m, unsigned building,
                         char *out, size_t size);
void lib_mission_person(const LibMission *m, unsigned building, unsigned room,
                        char *out, size_t size);

/* The same for an address the plot does not use. */
void lib_city_place_name(const CityGridState *grid, unsigned address,
                         LibNameSource names, void *user,
                         LibPlace *place, char *out, size_t size);
void lib_city_street_name(const CityGridState *grid, unsigned street,
                          LibNameSource names, void *user,
                          char *out, size_t size);

LibRoomMood lib_mission_mood(const LibMission *m, unsigned building, unsigned room);
unsigned lib_mission_bribe(const LibMission *m, unsigned building, unsigned room);
/* An item the occupant would take and the droids carry, or -1. */
int lib_mission_offer(const LibMission *m, unsigned building, unsigned room);
/* Persuade the occupant. Returns the building they name, or -1. */
int lib_mission_talk(LibMission *m, unsigned building, unsigned room);
int lib_mission_give(LibMission *m, unsigned building, unsigned room);
int lib_mission_pay(LibMission *m, unsigned building, unsigned room, int *gold);
/* Pick up what lies in the room. Returns the number of items found. */
unsigned lib_mission_search(LibMission *m, unsigned building, unsigned room,
                            uint8_t found[4]);

/* The victim is held in the first record's building. */
bool lib_mission_is_victim_here(const LibMission *m, unsigned building);

/* Progress for a save game: 1 + 1 + 8 bytes, then one per building. */
size_t lib_mission_progress_size(const LibMission *m);
void lib_mission_get_progress(const LibMission *m, uint8_t *out);
bool lib_mission_set_progress(LibMission *m, const uint8_t *in, size_t size);

#endif
