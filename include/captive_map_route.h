#ifndef CAPTIVE_MAP_ROUTE_H
#define CAPTIVE_MAP_ROUTE_H

#include "game_state.h"

typedef enum {
    CAPTIVE_MAP_STEP_BLOCKED,
    CAPTIVE_MAP_STEP_WALK,
    CAPTIVE_MAP_STEP_DOOR,
    CAPTIVE_MAP_STEP_IRIS
} CaptiveMapStep;

/* Describe the interaction needed before taking a planned first step. */
CaptiveMapStep captive_map_step(const GameState *gs, int direction);

/* Find a route through currently visible cells. Openable doors may be crossed.
 * The output marks the cells to enter, including linked passage endpoints. */
bool captive_map_route(const GameState *gs, const bool *visible,
                       bool route[MAP_HEIGHT][MAP_WIDTH]);

/* As above, also report the first direction to enter, before any linked
 * passage changes the party position. A value of -1 means already at goal. */
bool captive_map_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction);

/* Guide to a selected visible cell without changing the game state. */
bool captive_map_waypoint_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction);

/* Avoid occupied entry and landing cells while planning an ordinary walk.
 * The occupancy map uses row-major map coordinates and may be NULL. */
bool captive_map_waypoint_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction);

/* Approach an occupied waypoint without entering any occupied cell. */
bool captive_map_waypoint_approach_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *first_direction, int *approach_x, int *approach_y);

/* Count movement steps, including a linked passage as one step. */
bool captive_map_waypoint_route_length(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction, unsigned *steps);

/* Approach a visible occupied waypoint without entering its cell. */
bool captive_map_waypoint_approach_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction,
    int *approach_x, int *approach_y);

/* Find a reachable cell next to a visible occupied destination. The
 * destination itself is never included in the trail. */
bool captive_map_approach_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *approach_x, int *approach_y);

/* Find a reachable explored frontier near the setup or return target.
 * The search never reads terrain in unexplored cells. The current cell may
 * itself be the best frontier, in which case there is no route to display. */
bool captive_map_exploration_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y);

/* Find the nearest reachable frontier, including a known link entrance whose
 * destination is unexplored. The route never marks the hidden destination. */
bool captive_map_nearest_frontier(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y);

/* Route to the accessible neighbor of an occupied destination. */
bool captive_map_approach_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *approach_x, int *approach_y, int *first_direction);

/* Route toward a known destination using only explored frontiers. */
bool captive_map_exploration_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y, int *first_direction);

/* Return the first ordinary movement direction toward the nearest frontier. */
bool captive_map_nearest_frontier_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y, int *first_direction);

typedef enum {
    CAPTIVE_GUIDE_DESTINATION, CAPTIVE_GUIDE_APPROACH,
    CAPTIVE_GUIDE_EXPLORATION, CAPTIVE_GUIDE_NEAREST_FRONTIER
} CaptiveMapGuide;

/* Plan a live guide without walking through occupied cells. */
bool captive_map_guide_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, CaptiveMapGuide guide, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *target_x, int *target_y, int *first_direction);

typedef bool (*CaptiveMapPassageCheck)(const GameState *gs, uint16_t position, void *context);

/* Route to a selected interaction from an unoccupied neighboring cell.
 * command is the masked CAPPO cell code (28h, 2Ch or 2Eh). */
bool captive_map_waypoint_interaction_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, uint8_t command,
    bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

/* Find a checked interaction while avoiding occupied walking cells. */
bool captive_map_interaction_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, uint8_t command, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

/* Find a visible passage command from a reachable adjacent cell. An optional
 * check can reject commands whose current transition cannot finish. */
bool captive_map_passage_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

/* Find a visible probe computer from an adjacent reachable cell. The check
 * validates its unused generated record before it can become a target. */
bool captive_map_probe_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

/* Approach a particular visible probe computer with a valid unused record. */
bool captive_map_waypoint_probe_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

/* Approach a generated computer panel from a cell where it can be selected. */
bool captive_map_waypoint_computer_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction);

#endif
