#include "captive_map_route.h"

#include <stdlib.h>
#include <string.h>

bool captive_map_route(const GameState *gs, const bool *visible,
                       bool route[MAP_HEIGHT][MAP_WIDTH]) {
    if (!route) return false;
    memset(route, 0, sizeof(bool) * MAP_WIDTH * MAP_HEIGHT);
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    int gx, gy;
    if (gs->captive_gm_cx == 2u) {
        gx = gs->captive_setup_x;
        gy = gs->captive_setup_y;
    } else if (gs->captive_gm_cx == 0u && gs->captive_route_index) {
        gx = gs->captive_return_target;
        gy = 0;
    } else return false;
    if (gx < 0 || gx >= MAP_WIDTH || gy < 0 || gy >= MAP_HEIGHT ||
        (visible && !visible[gy * MAP_WIDTH + gx])) return false;
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *gs;
    int parent[MAP_WIDTH * MAP_HEIGHT], via[MAP_WIDTH * MAP_HEIGHT];
    int queue[MAP_WIDTH * MAP_HEIGHT];
    for (int i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    int goal = gy * MAP_WIDTH + gx, head = 0, tail = 0;
    parent[start] = start;
    queue[tail++] = start;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    while (head < tail && parent[goal] < 0) {
        int pos = queue[head++];
        probe->party_x = pos % MAP_WIDTH;
        probe->party_y = pos / MAP_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                (visible && !visible[y * MAP_WIDTH + x])) continue;
            if (!game_state_can_move_party(probe, dx[d], dy[d]) &&
                !game_state_can_enter_after_opening_door(probe, dx[d], dy[d])) continue;
            int ex, ey;
            game_state_captive_step_endpoint(probe, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            if (parent[next] >= 0 || (visible && !visible[next])) continue;
            parent[next] = pos;
            via[next] = y * MAP_WIDTH + x;
            queue[tail++] = next;
        }
    }
    bool found = parent[goal] >= 0;
    if (found) {
        for (int pos = goal; pos != start; pos = parent[pos]) {
            route[pos / MAP_WIDTH][pos % MAP_WIDTH] = true;
            route[via[pos] / MAP_WIDTH][via[pos] % MAP_WIDTH] = true;
        }
        route[gy][gx] = true;
    }
    free(probe);
    return found;
}
