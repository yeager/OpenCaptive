#include "captive_map_route.h"
#include "captive_map_reveal.h"
#include "captive_iris.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

CaptiveMapStep captive_map_step(const GameState *gs, int direction) {
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS || direction < 0 || direction >= 4)
        return CAPTIVE_MAP_STEP_BLOCKED;
    int x = gs->party_x + dx[direction], y = gs->party_y + dy[direction];
    if (gs->party_x < 0 || gs->party_x >= MAP_WIDTH || gs->party_y < 0 ||
        gs->party_y >= MAP_HEIGHT || x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
        return CAPTIVE_MAP_STEP_BLOCKED;
    if (game_state_can_move_party(gs, dx[direction], dy[direction]))
        return CAPTIVE_MAP_STEP_WALK;
    if (game_state_can_enter_after_opening_door(gs, dx[direction], dy[direction]))
        return CAPTIVE_MAP_STEP_DOOR;
    if (!captive_iris_is_locked(gs->levels[gs->current_level].cells[y][x].type))
        return CAPTIVE_MAP_STEP_BLOCKED;
    /* The iris check simulates clicks, so keep the live state untouched. */
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return CAPTIVE_MAP_STEP_BLOCKED;
    *probe = *gs;
    bool can_open = captive_iris_can_open_for_step(probe, dx[direction], dy[direction]);
    free(probe);
    return can_open ? CAPTIVE_MAP_STEP_IRIS : CAPTIVE_MAP_STEP_BLOCKED;
}

static bool map_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], uint8_t passage, unsigned frontier, bool approach,
    int *target_x, int *target_y, Direction *facing, CaptiveMapPassageCheck check,
    void *context, int *first_direction, const int *waypoint) {
    if (!route) return false;
    memset(route, 0, sizeof(bool) * MAP_WIDTH * MAP_HEIGHT);
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    int gx = -1, gy = -1;
    if (passage) {
        unsigned phase = gs->captive_runtime.return_clock.phase;
        if (!target_x || !target_y || !facing ||
            (passage == 0x28u && gs->captive_gm_cx != 0u) ||
            (passage == 0x2eu && phase > 1u)) return false;
        if (waypoint && (waypoint[0] < 0 || waypoint[0] >= MAP_WIDTH ||
            waypoint[1] < 0 || waypoint[1] >= MAP_HEIGHT ||
            (visible && !visible[waypoint[1] * MAP_WIDTH + waypoint[0]]) ||
            (gs->levels[0].cells[waypoint[1]][waypoint[0]].captive_code & 0x7eu) != passage))
            return false;
        *target_x = *target_y = -1;
    } else if (waypoint) {
        gx = waypoint[0];
        gy = waypoint[1];
    } else if (frontier == 2u) {
        /* General exploration has no known destination. */
        gx = gy = 0;
    } else if (gs->captive_gm_cx == 2u) {
        gx = gs->captive_setup_x;
        gy = gs->captive_setup_y;
    } else if (gs->captive_gm_cx == 0u && gs->captive_route_index) {
        gx = gs->captive_return_target;
        gy = 0;
    } else return false;
    if (!passage && (gx < 0 || gx >= MAP_WIDTH || gy < 0 || gy >= MAP_HEIGHT ||
        (!frontier && visible && !visible[gy * MAP_WIDTH + gx]))) return false;
    if (approach && (!target_x || !target_y ||
        !(gs->levels[0].cells[gy][gx].flags & 0x80u) ||
        (gs->party_x == gx && gs->party_y == gy))) return false;
    if (frontier && (!visible || !target_x || !target_y)) return false;
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *gs;
    int parent[MAP_WIDTH * MAP_HEIGHT], via[MAP_WIDTH * MAP_HEIGHT];
    int queue[MAP_WIDTH * MAP_HEIGHT];
    uint16_t consumed[MAP_WIDTH * MAP_HEIGHT] = {0};
    signed char checked[MAP_WIDTH * MAP_HEIGHT] = {0};
    for (int i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    int goal = passage || frontier || approach ? -1 : gy * MAP_WIDTH + gx, head = 0, tail = 0;
    int terminal_entry_from = -1;
    int best_distance = INT_MAX;
    parent[start] = start;
    queue[tail++] = start;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    uint16_t applied = 0u;
    while (head < tail && terminal_entry_from < 0 && (frontier || goal < 0 || parent[goal] < 0)) {
        /* Each branch sees the link changes made along its own path.
         * A consumed source becomes an ordinary traversable cell on later
         * visits, and the destination has been cleared by the runtime. */
        for (unsigned i = 0u; i < 16u; ++i) {
            if (!(applied & (1u << i))) continue;
            const uint8_t *link = gs->captive_runtime.links + i * 6u;
            unsigned x = link[2], y = link[3];
            if (x < MAP_WIDTH && y < MAP_HEIGHT)
                probe->levels[0].cells[y][x] = gs->levels[0].cells[y][x];
        }
        memcpy(probe->captive_runtime.links, gs->captive_runtime.links,
               sizeof(probe->captive_runtime.links));
        int pos = queue[head++];
        applied = consumed[pos];
        for (unsigned i = 0u; i < 16u; ++i) {
            if (!(applied & (1u << i))) continue;
            uint8_t *link = probe->captive_runtime.links + i * 6u;
            unsigned x = link[2], y = link[3];
            link[0] = 0xffu;
            if (x >= MAP_WIDTH || y >= MAP_HEIGHT) continue;
            MapCell *cell = &probe->levels[0].cells[y][x];
            link[1] = cell->captive_code & 0x7fu;
            cell->type = CELL_FLOOR;
            cell->captive_code = 0u;
            cell->captive_iris_index = 0u;
            cell->flags &= 0x7fu;
        }
        probe->party_x = pos % MAP_WIDTH;
        probe->party_y = pos / MAP_WIDTH;
        if (approach && abs(probe->party_x - gx) + abs(probe->party_y - gy) == 1) {
            MapCell *destination = &probe->levels[0].cells[gy][gx];
            uint8_t flags = destination->flags;
            destination->flags &= (uint8_t)~0x80u;
            int dx_goal = gx - probe->party_x, dy_goal = gy - probe->party_y;
            bool enterable = game_state_can_move_party(probe, dx_goal, dy_goal) ||
                game_state_can_enter_after_opening_door(probe, dx_goal, dy_goal) ||
                captive_iris_can_open_for_step(probe, dx_goal, dy_goal);
            destination->flags = flags;
            if (enterable) {
                goal = pos;
                break;
            }
        }
        if (frontier) {
            bool unexplored_neighbor = false;
            unsigned indices[5];
            uint8_t code = probe->levels[0].cells[probe->party_y][probe->party_x].captive_code;
            unsigned count = captive_map_reveal_indices(probe->party_x, probe->party_y,
                                                         code, indices);
            for (unsigned i = 0u; i < count; ++i)
                if (!visible[indices[i]]) unexplored_neighbor = true;
            int distance = frontier == 2u ? 0 :
                abs(probe->party_x - gx) + abs(probe->party_y - gy);
            /* A stationary party cannot reveal a new cell by walking here.
             * BFS order breaks ties in favour of the shorter known walk. */
            if (pos != start && unexplored_neighbor && distance < best_distance) {
                best_distance = distance;
                goal = pos;
                /* The queue is breadth-first. For the nearest-frontier mode
                 * the first match already has the shortest known walk. */
                if (frontier == 2u) break;
            }
        }
        if (passage) {
            for (int d = 0; d < 4; ++d) {
                int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
                if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                    (visible && !visible[y * MAP_WIDTH + x])) continue;
                if (waypoint && (x != waypoint[0] || y != waypoint[1])) continue;
                if ((probe->levels[0].cells[y][x].captive_code & 0x7eu) != passage)
                    continue;
                if (check) {
                    int at = y * MAP_WIDTH + x;
                    if (!checked[at])
                        checked[at] = check(gs, (uint16_t)((y << 8) | x), context) ? 1 : -1;
                    if (checked[at] < 0) continue;
                }
                goal = pos;
                *target_x = x;
                *target_y = y;
                *facing = (Direction)d;
                break;
            }
            if (goal >= 0) break;
        }
        for (int d = 0; d < 4; ++d) {
            int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                (visible && !visible[y * MAP_WIDTH + x])) continue;
            if (!game_state_can_move_party(probe, dx[d], dy[d]) &&
                !game_state_can_enter_after_opening_door(probe, dx[d], dy[d]) &&
                !captive_iris_can_open_for_step(probe, dx[d], dy[d])) continue;
            int ex, ey;
            game_state_captive_step_endpoint(probe, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            /* A waypoint can be the passage entrance itself. Entering it
             * relocates the party, so it will never be queued as a position. */
            if (!passage && !frontier && !approach && y * MAP_WIDTH + x == goal &&
                next != goal) {
                terminal_entry_from = pos;
                break;
            }
            if (parent[next] >= 0 || (visible && !visible[next])) continue;
            parent[next] = pos;
            via[next] = y * MAP_WIDTH + x;
            consumed[next] = consumed[pos];
            if ((probe->levels[0].cells[y][x].captive_code & 0x7fu) == 0x36u) {
                uint16_t source = (uint16_t)((y << 8) | x);
                for (unsigned i = 0u; i < 16u; ++i) {
                    const uint8_t *link = probe->captive_runtime.links + i * 6u;
                    if (((unsigned)link[1] << 8u | link[0]) == source) {
                        consumed[next] |= (uint16_t)(1u << i);
                        break;
                    }
                }
            }
            queue[tail++] = next;
        }
    }
    bool found = terminal_entry_from >= 0 ||
        (goal >= 0 && parent[goal] >= 0 && (!frontier || goal != start));
    if (found) {
        int end = terminal_entry_from >= 0 ? terminal_entry_from : goal;
        if (terminal_entry_from >= 0) {
            route[gy][gx] = true;
            if (first_direction && end == start)
                for (int d = 0; d < 4; ++d)
                    if (dx[d] == gx - gs->party_x && dy[d] == gy - gs->party_y)
                        *first_direction = d;
        }
        for (int pos = end; pos != start; pos = parent[pos]) {
            route[pos / MAP_WIDTH][pos % MAP_WIDTH] = true;
            route[via[pos] / MAP_WIDTH][via[pos] % MAP_WIDTH] = true;
            if (first_direction && parent[pos] == start) {
                int entry = via[pos];
                int x = entry % MAP_WIDTH - gs->party_x;
                int y = entry / MAP_WIDTH - gs->party_y;
                for (int d = 0; d < 4; ++d)
                    if (dx[d] == x && dy[d] == y) *first_direction = d;
            }
        }
        if (frontier || approach) {
            *target_x = goal % MAP_WIDTH;
            *target_y = goal / MAP_WIDTH;
        } else if (!passage) route[gy][gx] = true;
    }
    free(probe);
    return found;
}

bool captive_map_route(const GameState *gs, const bool *visible,
                       bool route[MAP_HEIGHT][MAP_WIDTH]) {
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, NULL);
}

bool captive_map_waypoint_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, waypoint);
}

bool captive_map_waypoint_approach_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction,
    int *approach_x, int *approach_y) {
    if (!first_direction || !approach_x || !approach_y) return false;
    *first_direction = *approach_x = *approach_y = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, true, approach_x, approach_y,
                     NULL, NULL, NULL, first_direction, waypoint);
}

bool captive_map_approach_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *approach_x, int *approach_y) {
    if (approach_x) *approach_x = -1;
    if (approach_y) *approach_y = -1;
    return map_route(gs, visible, route, false, false, true, approach_x, approach_y,
                     NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_exploration_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y) {
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, false, true, false, frontier_x, frontier_y, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_nearest_frontier(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y) {
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, 0, 2u, false, frontier_x, frontier_y,
                     NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_passage_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (first_direction) *first_direction = -1;
    return map_route(gs, visible, route, 0x28u, false, false, target_x, target_y, facing, check, context, first_direction, NULL);
}

bool captive_map_probe_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (first_direction) *first_direction = -1;
    if (!check) return false;
    return map_route(gs, visible, route, 0x2eu, false, false, target_x, target_y, facing,
                     check, context, first_direction, NULL);
}

bool captive_map_waypoint_probe_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (!check || !first_direction) return false;
    *first_direction = -1;
    int target_x, target_y;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, 0x2eu, false, false, &target_x, &target_y,
                     facing, check, context, first_direction, waypoint);
}

bool captive_map_waypoint_computer_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (!gs || !check || !first_direction ||
        (gs->captive_gm_cx != 0u && gs->captive_gm_cx != 1u)) return false;
    *first_direction = -1;
    int target_x, target_y;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, 0x2cu, false, false, &target_x, &target_y,
                     facing, check, context, first_direction, waypoint);
}

bool captive_map_nearest_frontier_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, 0, 2u, false, frontier_x, frontier_y,
                     NULL, NULL, NULL, first_direction, NULL);
}

bool captive_map_approach_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *x, int *y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (x) *x = -1;
    if (y) *y = -1;
    return map_route(gs, visible, route, 0, 0u, true, x, y,
                     NULL, NULL, NULL, first_direction, NULL);
}

bool captive_map_exploration_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *x, int *y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (x) *x = -1;
    if (y) *y = -1;
    return map_route(gs, visible, route, 0, 1u, false, x, y,
                     NULL, NULL, NULL, first_direction, NULL);
}
