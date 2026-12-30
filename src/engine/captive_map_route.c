#include "captive_map_route.h"
#include "captive_map_reveal.h"
#include "captive_iris.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* A route can revisit a cell after consuming a link or opening a door.
 * The search state includes those changes for each branch. */
#define MAP_ROUTE_STATE_LIMIT 65536u

typedef struct {
    int position, parent, entry;
    uint16_t consumed;
    uint32_t opened_doors;
    uint64_t door_cells[MAP_WIDTH * MAP_HEIGHT / 64];
    uint64_t door_hash;
    unsigned door_count;
    int opened_cell;
} MapRouteNode;

typedef struct {
    MapRouteNode *nodes;
    size_t count, capacity;
    int *slots;
    size_t slot_count;
} MapRouteSearch;

static size_t map_route_hash(int position, uint16_t consumed, uint32_t doors,
                             uint64_t door_hash, size_t mask) {
    uint32_t key = (uint32_t)consumed * (MAP_WIDTH * MAP_HEIGHT) + (uint32_t)position;
    key ^= doors * UINT32_C(0x9e3779b9);
    key ^= (uint32_t)door_hash ^ (uint32_t)(door_hash >> 32u);
    key ^= key >> 16u;
    key *= UINT32_C(0x7feb352d);
    key ^= key >> 15u;
    return (size_t)key & mask;
}

static uint64_t map_route_door_hash(unsigned position) {
    uint64_t x = (uint64_t)position + UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30u)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27u)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31u);
}

static bool map_route_add(MapRouteSearch *search, MapRouteNode node) {
    /* Bound memory and work on maps with many interacting links. */
    if (!search->slot_count ||
        (search->count < MAP_ROUTE_STATE_LIMIT && (search->count + 1u) * 2u > search->slot_count)) {
        size_t count = search->slot_count ? search->slot_count * 2u : 256u;
        int *slots = calloc(count, sizeof(*slots));
        if (!slots) return false;
        for (size_t i = 0u; i < search->count; ++i) {
            size_t at = map_route_hash(search->nodes[i].position,
                search->nodes[i].consumed, search->nodes[i].opened_doors,
                search->nodes[i].door_hash, count - 1u);
            while (slots[at]) at = (at + 1u) & (count - 1u);
            slots[at] = (int)i + 1;
        }
        free(search->slots);
        search->slots = slots;
        search->slot_count = count;
    }
    size_t at = map_route_hash(node.position, node.consumed, node.opened_doors,
                               node.door_hash, search->slot_count - 1u);
    while (search->slots[at]) {
        const MapRouteNode *old = &search->nodes[search->slots[at] - 1];
        if (old->position == node.position && old->consumed == node.consumed &&
            old->opened_doors == node.opened_doors && old->door_hash == node.door_hash &&
            memcmp(old->door_cells, node.door_cells, sizeof(node.door_cells)) == 0)
            return true;
        at = (at + 1u) & (search->slot_count - 1u);
    }
    if (search->count >= MAP_ROUTE_STATE_LIMIT) return false;
    if (search->count == search->capacity) {
        size_t capacity = search->capacity ? search->capacity * 2u : 128u;
        MapRouteNode *nodes = realloc(search->nodes, capacity * sizeof(*nodes));
        if (!nodes) return false;
        search->nodes = nodes;
        search->capacity = capacity;
    }
    search->nodes[search->count] = node;
    search->slots[at] = (int)++search->count;
    return true;
}

static void map_route_apply_link(GameState *probe, unsigned i) {
    uint8_t *link = probe->captive_runtime.links + i * 6u;
    unsigned x = link[2], y = link[3];
    link[0] = 0xffu;
    if (x >= MAP_WIDTH || y >= MAP_HEIGHT) return;
    MapCell *cell = &probe->levels[0].cells[y][x];
    link[1] = cell->captive_code & 0x7fu;
    cell->type = CELL_FLOOR;
    cell->captive_code = 0u;
    cell->captive_iris_index = 0u;
    cell->flags &= 0x7fu;
}

/* Opening a door can also clear a different cell. Match the live door
 * handler's map changes while keeping the real runtime untouched. */
static void map_route_apply_door(GameState *probe, unsigned i) {
    uint8_t *link = probe->captive_runtime.door_links + i * 4u;
    unsigned x = link[0], y = link[1], tx = link[2], ty = link[3];
    if (x >= MAP_WIDTH || y >= MAP_HEIGHT) return;
    MapCell *door = &probe->levels[0].cells[y][x];
    door->type = CELL_FLOOR;
    door->captive_code |= 4u;
    link[0] = link[1] = 0xffu;
    if (tx < MAP_WIDTH && ty < MAP_HEIGHT) {
        MapCell *target = &probe->levels[0].cells[ty][tx];
        target->captive_code = 0x20u;
        target->flags &= 0x7fu;
        target->type = CELL_FLOOR;
        target->captive_iris_index = 0u;
    }
}

static void map_route_apply_plain_door(GameState *probe, int position) {
    MapCell *door = &probe->levels[0].cells[position / MAP_WIDTH][position % MAP_WIDTH];
    door->type = CELL_FLOOR;
    door->captive_code |= 4u;
}

static void map_route_restore_cell(GameState *probe, const GameState *gs,
                                   unsigned x, unsigned y) {
    if (x < MAP_WIDTH && y < MAP_HEIGHT)
        probe->levels[0].cells[y][x] = gs->levels[0].cells[y][x];
}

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

static bool map_route_search(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], uint8_t passage, unsigned frontier, bool approach,
    int *target_x, int *target_y, Direction *facing, CaptiveMapPassageCheck check,
    void *context, int *first_direction, const int *waypoint, unsigned *steps,
    const bool *occupied, bool track_plain_doors, bool *retry) {
    if (retry) *retry = false;
    if (steps) *steps = 0u;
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
        (!(gs->levels[0].cells[gy][gx].flags & 0x80u) &&
         !(occupied && occupied[gy * MAP_WIDTH + gx])) ||
        (gs->party_x == gx && gs->party_y == gy))) return false;
    if (frontier && (!visible || !target_x || !target_y)) return false;
    int frontier_lower_bound = INT_MAX;
    if (frontier == 1u) {
        /* Any revealed frontier must border an unknown cell. Ignore terrain
         * here because a link or door may change its reveal code on a branch.
         * This gives a lower bound even for those changed cells. */
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x) {
                if (!visible[y * MAP_WIDTH + x]) continue;
                unsigned indices[5];
                unsigned count = captive_map_reveal_indices(x, y, 0x20u, indices);
                for (unsigned i = 0; i < count; ++i) {
                    if (visible[indices[i]]) continue;
                    int distance = abs(x - gx) + abs(y - gy);
                    if (distance < frontier_lower_bound) frontier_lower_bound = distance;
                    break;
                }
            }
        /* A visible link can lead beyond the explored region even when its
         * entrance has no unexplored cardinal neighbor. */
        for (unsigned i = 0u; i < 16u; ++i) {
            const uint8_t *link = gs->captive_runtime.links + i * 6u;
            unsigned x = link[0], y = link[1], ex = link[2], ey = link[3];
            if (x >= MAP_WIDTH || y >= MAP_HEIGHT || ex >= MAP_WIDTH || ey >= MAP_HEIGHT ||
                !visible[y * MAP_WIDTH + x] || visible[ey * MAP_WIDTH + ex]) continue;
            int distance = abs((int)x - gx) + abs((int)y - gy);
            if (distance < frontier_lower_bound) frontier_lower_bound = distance;
        }
        if (frontier_lower_bound == INT_MAX) return false;
    }
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *gs;
    MapRouteSearch search = {0};
    signed char checked[MAP_WIDTH * MAP_HEIGHT] = {0};
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    int goal = -1;
    int terminal_entry_from = -1;
    int frontier_link_entry = -1;
    int best_distance = INT_MAX;
    if (!map_route_add(&search, (MapRouteNode){
            .position = start, .parent = -1, .entry = start, .opened_cell = -1})) {
        free(probe);
        return false;
    }
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    uint16_t applied = 0u;
    uint32_t opened = 0u;
    MapRouteNode previous = {0};
    int *history = NULL;
    bool saw_plain_door = false, saw_transition = false;
    for (size_t head = 0u; head < search.count && (frontier == 1u || goal < 0) &&
         terminal_entry_from < 0; ++head) {
        /* Each branch sees the link changes made along its own path.
         * A consumed source becomes an ordinary traversable cell on later
         * visits, and the destination has been cleared by the runtime. */
        for (unsigned i = 0u; i < 16u; ++i) {
            if (!(applied & (1u << i))) continue;
            const uint8_t *link = gs->captive_runtime.links + i * 6u;
            map_route_restore_cell(probe, gs, link[2], link[3]);
        }
        for (unsigned i = 0u; i < 32u; ++i) {
            if (!(opened & (UINT32_C(1) << i))) continue;
            const uint8_t *link = gs->captive_runtime.door_links + i * 4u;
            map_route_restore_cell(probe, gs, link[0], link[1]);
            map_route_restore_cell(probe, gs, link[2], link[3]);
        }
        if (previous.door_count) {
            for (unsigned word = 0u; word < MAP_WIDTH * MAP_HEIGHT / 64; ++word) {
                uint64_t bits = previous.door_cells[word];
                for (unsigned bit = 0u; bits; ++bit, bits >>= 1u) {
                    if (!(bits & 1u)) continue;
                    unsigned position = word * 64u + bit;
                    map_route_restore_cell(probe, gs, position % MAP_WIDTH, position / MAP_WIDTH);
                }
            }
        }
        MapCell *origin = &probe->levels[0].cells[gs->party_y][gs->party_x];
        *origin = gs->levels[0].cells[gs->party_y][gs->party_x];
        if (head != 0u)
            origin->flags = (uint8_t)((origin->flags & 0x7fu) |
                (gs->captive_runtime.party_marker_underlay ? 0x80u : 0u));
        memcpy(probe->captive_runtime.links, gs->captive_runtime.links,
               sizeof(probe->captive_runtime.links));
        memcpy(probe->captive_runtime.door_links, gs->captive_runtime.door_links,
               sizeof(probe->captive_runtime.door_links));
        MapRouteNode node = search.nodes[head];
        int pos = node.position;
        applied = node.consumed;
        opened = node.opened_doors;
        if (node.door_count || node.opened_doors) {
            /* Door and passage targets may overlap. Replay changes in walk
             * order so the last transition wins, as in the live map. */
            if (!history) history = malloc(MAP_ROUTE_STATE_LIMIT * sizeof(*history));
            if (!history) {
                free(search.nodes); free(search.slots); free(probe);
                return false;
            }
            size_t count = 0u;
            for (int at = (int)head; at > 0; at = search.nodes[at].parent)
                history[count++] = at;
            while (count) {
                MapRouteNode current = search.nodes[history[--count]];
                MapRouteNode parent = search.nodes[current.parent];
                uint32_t doors = current.opened_doors & ~parent.opened_doors;
                uint16_t links = (uint16_t)(current.consumed & ~parent.consumed);
                if (current.opened_cell >= 0 && !doors)
                    map_route_apply_plain_door(probe, current.opened_cell);
                for (unsigned i = 0u; i < 32u; ++i)
                    if (doors & (UINT32_C(1) << i)) map_route_apply_door(probe, i);
                for (unsigned i = 0u; i < 16u; ++i)
                    if (links & (1u << i)) map_route_apply_link(probe, i);
            }
        } else {
            for (unsigned i = 0u; i < 16u; ++i)
                if (applied & (1u << i)) map_route_apply_link(probe, i);
        }
        previous = node;
        probe->party_x = pos % MAP_WIDTH;
        probe->party_y = pos / MAP_WIDTH;
        if (!passage && !frontier && !approach && pos == gy * MAP_WIDTH + gx) {
            goal = (int)head;
            break;
        }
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
                goal = (int)head;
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
            if (head != 0u && unexplored_neighbor && distance < best_distance) {
                best_distance = distance;
                goal = (int)head;
                frontier_link_entry = -1;
                /* The queue is breadth-first. For the nearest-frontier mode
                 * the first match already has the shortest known walk. */
                /* BFS already gives the shortest walk among equally close
                 * frontiers. No later state can improve this lower bound. */
                if (frontier == 2u || distance == frontier_lower_bound) break;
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
                goal = (int)head;
                *target_x = x;
                *target_y = y;
                *facing = (Direction)d;
                break;
            }
            if (goal >= 0) break;
        }
        /* At the work limit, still inspect the nodes already queued. A
         * reachable goal or frontier may be among them. Dropping the whole
         * search here would discard a valid route already discovered. */
        if (search.count >= MAP_ROUTE_STATE_LIMIT) continue;
        for (int d = 0; d < 4; ++d) {
            if (search.count >= MAP_ROUTE_STATE_LIMIT) break;
            int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                (visible && !visible[y * MAP_WIDTH + x])) continue;
            /* A previous linked step or door may have cleared this marker
             * in this branch even while the actor list retains its record. */
            if (occupied && occupied[y * MAP_WIDTH + x] &&
                (!gs->captive_runtime_active ||
                 !(gs->levels[0].cells[y][x].flags & 0x80u) ||
                 (probe->levels[0].cells[y][x].flags & 0x80u))) continue;
            if (!game_state_can_move_party(probe, dx[d], dy[d]) &&
                !game_state_can_enter_after_opening_door(probe, dx[d], dy[d]) &&
                !captive_iris_can_open_for_step(probe, dx[d], dy[d])) continue;
            int ex, ey;
            game_state_captive_step_endpoint(probe, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            /* Entering a known link can reveal an unknown destination. Treat
             * the entrance as a frontier without exploring the destination
             * in the planner or displaying its hidden coordinates. */
            if (frontier && visible && !visible[next] && next != y * MAP_WIDTH + x) {
                int distance = frontier == 2u ? 0 : abs(x - gx) + abs(y - gy);
                if (distance < best_distance) {
                    best_distance = distance;
                    goal = (int)head;
                    frontier_link_entry = y * MAP_WIDTH + x;
                    if (frontier == 2u || distance == frontier_lower_bound) break;
                }
                continue;
            }
            /* A native linked step clears the arrival cell's marker as part
             * of the transition. The entry still has to be unoccupied.
             * Legacy movement checks both endpoints. */
            if (occupied && occupied[next] &&
                (!gs->captive_runtime_active || next == y * MAP_WIDTH + x)) continue;
            /* An explicitly selected waypoint may name a passage entrance.
             * A setup or return destination requires the actual party position
             * to match, so continue searching after a linked step for those. */
            if (waypoint && !passage && !frontier && !approach && y * MAP_WIDTH + x == gy * MAP_WIDTH + gx &&
                next != gy * MAP_WIDTH + gx) {
                terminal_entry_from = (int)head;
                break;
            }
            if (visible && !visible[next]) continue;
            MapRouteNode next_node = node;
            next_node.position = next;
            next_node.parent = (int)head;
            next_node.entry = y * MAP_WIDTH + x;
            next_node.opened_cell = -1;
            if (game_state_can_enter_after_opening_door(probe, dx[d], dy[d])) {
                unsigned position = (unsigned)(y * MAP_WIDTH + x);
                bool linked = false;
                uint16_t source = (uint16_t)((y << 8) | x);
                for (unsigned i = 0u; i < 32u; ++i) {
                    const uint8_t *link = probe->captive_runtime.door_links + i * 4u;
                    if (((unsigned)link[1] << 8u | link[0]) == source) {
                        next_node.opened_doors |= UINT32_C(1) << i;
                        linked = true;
                        saw_transition = true;
                        break;
                    }
                }
                if (!linked) saw_plain_door = true;
                if (track_plain_doors) {
                    uint64_t bit = UINT64_C(1) << (position % 64u);
                    next_node.door_cells[position / 64u] |= bit;
                    next_node.door_hash ^= map_route_door_hash(position);
                    ++next_node.door_count;
                    next_node.opened_cell = (int)position;
                }
            }
            if ((probe->levels[0].cells[y][x].captive_code & 0x7fu) == 0x36u) {
                uint16_t source = (uint16_t)((y << 8) | x);
                for (unsigned i = 0u; i < 16u; ++i) {
                    const uint8_t *link = probe->captive_runtime.links + i * 6u;
                    if (((unsigned)link[1] << 8u | link[0]) == source) {
                        next_node.consumed |= (uint16_t)(1u << i);
                        saw_transition = true;
                        break;
                    }
                }
            }
            if (!map_route_add(&search, next_node)) {
                free(history);
                free(search.nodes);
                free(search.slots);
                free(probe);
                return false;
            }
        }
    }
    bool found = terminal_entry_from >= 0 || goal >= 0;
    /* Without a reachable topology-changing transition, retracing an
     * opened plain door cannot expose a new destination. */
    if (retry) *retry = saw_plain_door && saw_transition;
    if (found) {
        int end = terminal_entry_from >= 0 ? terminal_entry_from : goal;
        if (frontier_link_entry >= 0) {
            route[frontier_link_entry / MAP_WIDTH][frontier_link_entry % MAP_WIDTH] = true;
            if (steps) ++*steps;
            if (first_direction && end == 0)
                for (int d = 0; d < 4; ++d)
                    if (dx[d] == frontier_link_entry % MAP_WIDTH - gs->party_x &&
                        dy[d] == frontier_link_entry / MAP_WIDTH - gs->party_y)
                        *first_direction = d;
        }
        if (steps && terminal_entry_from >= 0) ++*steps;
        if (terminal_entry_from >= 0) {
            route[gy][gx] = true;
            if (first_direction && end == 0)
                for (int d = 0; d < 4; ++d)
                    if (dx[d] == gx - gs->party_x && dy[d] == gy - gs->party_y)
                        *first_direction = d;
        }
        for (int at = end; at != 0; at = search.nodes[at].parent) {
            if (steps) ++*steps;
            MapRouteNode node = search.nodes[at];
            int pos = node.position;
            route[pos / MAP_WIDTH][pos % MAP_WIDTH] = true;
            route[node.entry / MAP_WIDTH][node.entry % MAP_WIDTH] = true;
            if (first_direction && node.parent == 0) {
                int entry = node.entry;
                int x = entry % MAP_WIDTH - gs->party_x;
                int y = entry / MAP_WIDTH - gs->party_y;
                for (int d = 0; d < 4; ++d)
                    if (dx[d] == x && dy[d] == y) *first_direction = d;
            }
        }
        if (frontier || approach) {
            int position = frontier_link_entry >= 0 ? frontier_link_entry : search.nodes[goal].position;
            *target_x = position % MAP_WIDTH;
            *target_y = position / MAP_WIDTH;
        } else if (!passage) route[gy][gx] = true;
    }
    free(history);
    free(search.nodes);
    free(search.slots);
    free(probe);
    return found;
}

static bool map_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], uint8_t passage, unsigned frontier, bool approach,
    int *target_x, int *target_y, Direction *facing, CaptiveMapPassageCheck check,
    void *context, int *first_direction, const int *waypoint, unsigned *steps,
    const bool *occupied) {
    bool retry = false;
    /* Most routes do not need to retrace a plain door. Keep that search
     * small, then retain all opened doors when a transition may make a
     * retrace useful. */
    bool found = map_route_search(gs, visible, route, passage, frontier, approach,
        target_x, target_y, facing, check, context, first_direction, waypoint, steps,
        occupied, false, &retry);
    if (!retry) return found;
    bool exact = map_route_search(gs, visible, route, passage, frontier, approach,
        target_x, target_y, facing, check, context, first_direction, waypoint, steps,
        occupied, true, NULL);
    if (exact || !found) return exact;
    /* A large history search can hit its work bound. Retain the valid route
     * from the smaller search if that happens. */
    return map_route_search(gs, visible, route, passage, frontier, approach,
        target_x, target_y, facing, check, context, first_direction, waypoint, steps,
        occupied, false, NULL);
}

bool captive_map_guide_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, CaptiveMapGuide guide, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *target_x, int *target_y, int *first_direction) {
    if (!first_direction || guide < CAPTIVE_GUIDE_DESTINATION ||
        guide > CAPTIVE_GUIDE_NEAREST_FRONTIER) return false;
    *first_direction = -1;
    if (target_x) *target_x = -1;
    if (target_y) *target_y = -1;
    unsigned frontier = guide == CAPTIVE_GUIDE_EXPLORATION ? 1u :
                        guide == CAPTIVE_GUIDE_NEAREST_FRONTIER ? 2u : 0u;
    return map_route(gs, visible, route, 0u, frontier, guide == CAPTIVE_GUIDE_APPROACH,
        target_x, target_y, NULL, NULL, NULL, first_direction, NULL, NULL, occupied);
}

bool captive_map_route(const GameState *gs, const bool *visible,
                       bool route[MAP_HEIGHT][MAP_WIDTH]) {
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, NULL, NULL, NULL);
}

bool captive_map_waypoint_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, waypoint, NULL, NULL);
}

bool captive_map_waypoint_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, waypoint, NULL, occupied);
}

bool captive_map_waypoint_route_length(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction, unsigned *steps) {
    if (!first_direction || !steps) return false;
    *first_direction = -1;
    *steps = 0u;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, false, NULL, NULL, NULL,
                     NULL, NULL, first_direction, waypoint, steps, NULL);
}

bool captive_map_waypoint_approach_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *first_direction, int *approach_x, int *approach_y) {
    if (!first_direction || !approach_x || !approach_y) return false;
    *first_direction = *approach_x = *approach_y = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, true, approach_x, approach_y,
                     NULL, NULL, NULL, first_direction, waypoint, NULL, occupied);
}

bool captive_map_waypoint_approach_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], int *first_direction,
    int *approach_x, int *approach_y) {
    if (!first_direction || !approach_x || !approach_y) return false;
    *first_direction = *approach_x = *approach_y = -1;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, false, false, true, approach_x, approach_y,
                     NULL, NULL, NULL, first_direction, waypoint, NULL, NULL);
}

bool captive_map_approach_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *approach_x, int *approach_y) {
    if (approach_x) *approach_x = -1;
    if (approach_y) *approach_y = -1;
    return map_route(gs, visible, route, false, false, true, approach_x, approach_y,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_exploration_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y) {
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, false, true, false, frontier_x, frontier_y, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_nearest_frontier(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y) {
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, 0, 2u, false, frontier_x, frontier_y,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}

bool captive_map_passage_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (first_direction) *first_direction = -1;
    return map_route(gs, visible, route, 0x28u, false, false, target_x, target_y, facing, check, context, first_direction, NULL, NULL, NULL);
}

bool captive_map_probe_route(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (first_direction) *first_direction = -1;
    if (!check) return false;
    return map_route(gs, visible, route, 0x2eu, false, false, target_x, target_y, facing,
                     check, context, first_direction, NULL, NULL, NULL);
}

bool captive_map_interaction_route_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, uint8_t command, bool route[MAP_HEIGHT][MAP_WIDTH],
    int *target_x, int *target_y, Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (!gs || !check || !facing || !first_direction ||
        (command != 0x28u && command != 0x2cu && command != 0x2eu) ||
        (command == 0x2cu && gs->captive_gm_cx != 0u && gs->captive_gm_cx != 1u))
        return false;
    *first_direction = -1;
    return map_route(gs, visible, route, command, false, false, target_x, target_y,
                     facing, check, context, first_direction, NULL, NULL, occupied);
}

bool captive_map_waypoint_interaction_avoiding(const GameState *gs, const bool *visible,
    const bool *occupied, int x, int y, uint8_t command,
    bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (!gs || !check || !facing || !first_direction ||
        (command != 0x28u && command != 0x2cu && command != 0x2eu) ||
        (command == 0x2cu && gs->captive_gm_cx != 0u && gs->captive_gm_cx != 1u))
        return false;
    *first_direction = -1;
    int target_x, target_y;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, command, false, false, &target_x, &target_y,
                     facing, check, context, first_direction, waypoint, NULL, occupied);
}

bool captive_map_waypoint_probe_route(const GameState *gs, const bool *visible,
    int x, int y, bool route[MAP_HEIGHT][MAP_WIDTH], Direction *facing,
    CaptiveMapPassageCheck check, void *context, int *first_direction) {
    if (!check || !first_direction) return false;
    *first_direction = -1;
    int target_x, target_y;
    const int waypoint[2] = {x, y};
    return map_route(gs, visible, route, 0x2eu, false, false, &target_x, &target_y,
                     facing, check, context, first_direction, waypoint, NULL, NULL);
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
                     facing, check, context, first_direction, waypoint, NULL, NULL);
}

bool captive_map_nearest_frontier_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *frontier_x, int *frontier_y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (frontier_x) *frontier_x = -1;
    if (frontier_y) *frontier_y = -1;
    return map_route(gs, visible, route, 0, 2u, false, frontier_x, frontier_y,
                     NULL, NULL, NULL, first_direction, NULL, NULL, NULL);
}

bool captive_map_approach_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *x, int *y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (x) *x = -1;
    if (y) *y = -1;
    return map_route(gs, visible, route, 0, 0u, true, x, y,
                     NULL, NULL, NULL, first_direction, NULL, NULL, NULL);
}

bool captive_map_exploration_route_step(const GameState *gs, const bool *visible,
    bool route[MAP_HEIGHT][MAP_WIDTH], int *x, int *y, int *first_direction) {
    if (!first_direction) return false;
    *first_direction = -1;
    if (x) *x = -1;
    if (y) *y = -1;
    return map_route(gs, visible, route, 0, 1u, false, x, y,
                     NULL, NULL, NULL, first_direction, NULL, NULL, NULL);
}
