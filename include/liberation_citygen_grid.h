#ifndef LIBERATION_CITYGEN_GRID_H
#define LIBERATION_CITYGEN_GRID_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CITYGRID_WIDTH  64
#define CITYGRID_HEIGHT 64
#define CITYGRID_CELLS  (CITYGRID_WIDTH * CITYGRID_HEIGHT)

#define CITYGRID_CITIES 9          /* each mission spans nine cities */
#define CITYGRID_MAX_ADDRESSES 115
#define CITYGRID_MAX_STREETS 51
#define CITYGRID_MAX_PEOPLE 40
#define CITYGRID_MAX_GATES 16
#define CITYGRID_MAX_SAVED_PATROLS 16

/* What stands on a cell of the finished city. */
typedef enum {
    CITYGRID_PREMISES  = 0x01, /* shop, bar, bank, office...; detail 1 = door */
    CITYGRID_HOUSE     = 0x02, /* detail 1 = front door, 2 = back door */
    CITYGRID_BORDER    = 0x06, /* detail 0x20/0x21 = road out of the city */
    CITYGRID_START     = 0x0A, /* where the taxi sets the droids down */
    CITYGRID_PHONE     = 0x0B,
    CITYGRID_LAMP      = 0x0D,
    CITYGRID_POST_BOX  = 0x0E,
    CITYGRID_OPEN      = 0x10,
    CITYGRID_CORNER    = 0x11, /* pavement corner */
    CITYGRID_ROAD      = 0x12,
    CITYGRID_ARCH      = 0x13, /* premises built over a street */
    CITYGRID_RAIL_A    = 0x16,
    CITYGRID_RAIL_B    = 0x17,
    CITYGRID_RAIL_C    = 0x18,
    CITYGRID_BRIDGE    = 0x19, /* railing carried over a street */
    CITYGRID_RAIL_AB   = 0x1A,
    CITYGRID_RAIL_BC   = 0x1B,
} CityGridKind;

/* A building on the map. Addresses 1..premises are premises, the rest are
 * houses; that number is also what owners[] holds for their cells. */
typedef struct {
    uint16_t pos;    /* street cell outside the door */
    uint8_t  number; /* street number, bit 7 set when the plot uses it */
    uint8_t  trade;  /* bits 0-3: 7 is a home; bit 4 back door, 5 visitor */
} CityGridAddress;

typedef struct {
    uint16_t pos;  /* cell, with the height in bits 12-13 */
    uint8_t  type;
    uint8_t  slot;
    uint8_t  kind;
    uint8_t  data;
} CityGridPerson;

typedef struct {
    bool present;
    uint8_t record; /* index in the plot list, bit 7 set for the second list */
    uint16_t pos;
} CityGridVisitor;

typedef struct { uint16_t pos; uint8_t owner; } CityGridGate;

/* One of PlotGen's building lists: 8 bytes per building, followed by 8 bytes
 * per room. The generator writes the chosen address back into the records. */
typedef struct {
    uint8_t *records;
    size_t bytes;
    unsigned count;
} CityGridPlotList;

typedef struct {
    bool present;
    uint16_t pos;
    uint8_t type, state;
} CityGridSavedPatrol;

typedef struct {
    uint16_t mission;
    uint16_t city;           /* 0-8 */
    CityGridPlotList plot[2];
    uint8_t police_heat, gang_heat;
    uint8_t people_seed;
    int start;               /* cell to start in, 0 to choose one, -1 for none */
    bool revisit;            /* same city as last time: use saved patrols */
    CityGridSavedPatrol saved[CITYGRID_MAX_SAVED_PATROLS];
} CityGridInput;

typedef struct {
    uint8_t cells[CITYGRID_CELLS];   /* CityGridKind */
    uint8_t details[CITYGRID_CELLS]; /* direction in bits 0-1, detail above */
    uint8_t owners[CITYGRID_CELLS];  /* street number or address number */

    uint16_t mission, city;
    int16_t start;
    uint8_t main_streets, side_streets;
    uint8_t premises, houses;
    CityGridAddress addresses[CITYGRID_MAX_ADDRESSES];
    uint8_t street_names[CITYGRID_MAX_STREETS];

    unsigned person_count;
    CityGridPerson people[CITYGRID_MAX_PEOPLE];
    CityGridVisitor visitors[2];
    unsigned gate_count;
    CityGridGate gates[CITYGRID_MAX_GATES];
} CityGridState;

extern const int8_t citygrid_neighbours[CITYGRID_CITIES][4];

void citygrid_input_init(CityGridInput *in, uint16_t mission, uint16_t city);
bool citygrid_generate(CityGridState *out, const CityGridInput *in);

#endif
