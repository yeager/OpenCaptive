#ifndef LIBERATION_CITYGEN_H
#define LIBERATION_CITYGEN_H

#include <stdint.h>

/* What the shops, bars and front desks need to know about a building. */
typedef enum {
    BUILDING_SHOP       = 0,
    BUILDING_BAR        = 1,
    BUILDING_BUSINESS   = 2,
    BUILDING_INDUSTRIAL = 3,
    BUILDING_RESIDENCE  = 4,
    BUILDING_LIBRARY    = 5,
    BUILDING_POLICE     = 6,
    BUILDING_RECORDS    = 7,
    BUILDING_SPECIAL    = 8,
} BuildingType;

typedef struct {
    uint8_t type;       /* BuildingType */
    char name[64];
} CityBuilding;

#endif
