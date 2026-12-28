#include "captive_landing_event.h"
#include "captive_direction.h"
#include "captive_map_reveal.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--passage-select-commit")) {
        unsigned position, cell, p[4], d[4], f[4], a[4];
        while (scanf("%u %u", &position, &cell) == 2) {
            if (position > 65535u || cell > 255u) return 2;
            CaptivePassageRecord records[4];
            for (unsigned i = 0; i < 4; ++i) {
                if (scanf("%u %u %u %u", &p[i], &d[i], &f[i], &a[i]) != 4 ||
                    p[i] > 65535u || d[i] > 255u || f[i] > 255u || a[i] > 255u) return 2;
                records[i] = (CaptivePassageRecord){(uint16_t)p[i], (uint8_t)d[i],
                                                    (uint8_t)f[i], (uint8_t)a[i]};
            }
            uint8_t raw = (uint8_t)cell;
            bool ok = captive_landing_passage_select_commit(records, (uint16_t)position, &raw);
            printf("%u %u", (unsigned)ok, (unsigned)raw);
            for (unsigned i = 0; i < 4; ++i)
                printf(" %u %u %u %u", (unsigned)records[i].position,
                    (unsigned)records[i].direction, (unsigned)records[i].flags,
                    (unsigned)records[i].active);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-select")) {
        unsigned x, cell, active, command, position, p[4];
        while (scanf("%u %u %u %u %u %u %u %u %u", &x, &cell, &active,
                     &command, &position, &p[0], &p[1], &p[2], &p[3]) == 9) {
            if (x > 65535u || cell > 255u || active > 1u || command > 255u ||
                position > 65535u) return 2;
            CaptivePassageRecord records[4] = {0};
            for (unsigned i = 0; i < 4; ++i) {
                if (p[i] > 65535u) return 2;
                records[i].position = (uint16_t)p[i];
            }
            uint8_t selected = 0;
            bool ok = captive_landing_passage_select((uint16_t)x, (uint8_t)cell,
                active != 0, (uint8_t)command, (uint16_t)position, records, &selected);
            printf("%u %u\n", (unsigned)ok, (unsigned)selected);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-input")) {
        unsigned cell, x, direction, latch, command, both, equal;
        while (scanf("%u %u %u %u %u %u %u", &cell, &x, &direction, &latch,
                     &command, &both, &equal) == 7) {
            if (cell > 255u || x > 65535u || direction > 255u || latch > 1u ||
                command > 255u || both > 1u || equal > 1u) return 2;
            uint8_t raw = 0xfeu;
            unsigned branch = captive_landing_passage_input((uint8_t)cell, (uint16_t)x,
                (uint8_t)direction, latch != 0u, (uint8_t)command, both != 0u,
                equal != 0u, &raw);
            printf("%u %u\n", branch, (unsigned)raw);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-allocate")) {
        unsigned position, direction, bh, raw_cell;
        while (scanf("%u %u %u %u", &position, &direction, &bh, &raw_cell) == 4) {
            CaptivePassageRecord records[4];
            if (position > 65535u || direction > 255u || bh > 255u || raw_cell > 255u)
                return 2;
            for (unsigned i = 0u; i < 4u; ++i) {
                unsigned p, d, f, a;
                if (scanf("%u %u %u %u", &p, &d, &f, &a) != 4 ||
                    p > 65535u || d > 255u || f > 255u || a > 255u) return 2;
                records[i] = (CaptivePassageRecord){(uint16_t)p, (uint8_t)d,
                                                    (uint8_t)f, (uint8_t)a};
            }
            uint8_t cell = (uint8_t)raw_cell;
            int allocated = captive_landing_passage_allocate(records, (uint16_t)position,
                (uint8_t)direction, (uint8_t)bh, &cell);
            printf("%d %u", allocated, (unsigned)cell);
            for (unsigned i = 0u; i < 4u; ++i)
                printf(" %u %u %u %u", (unsigned)records[i].position,
                    (unsigned)records[i].direction, (unsigned)records[i].flags,
                    (unsigned)records[i].active);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-continue")) {
        unsigned position, gate, busy, counter, raw_cell;
        while (scanf("%u %u %u %u %u", &position, &gate, &busy, &counter, &raw_cell) == 5) {
            CaptivePassageRecord records[4];
            if (position > 65535u || gate > 1u || busy > 65535u || counter > 255u ||
                raw_cell > 255u)
                return 2;
            uint8_t cell = (uint8_t)raw_cell;
            for (unsigned i = 0u; i < 4u; ++i) {
                unsigned p, d, f, a;
                if (scanf("%u %u %u %u", &p, &d, &f, &a) != 4 ||
                    p > 65535u || d > 255u || f > 255u || a > 255u) return 2;
                records[i] = (CaptivePassageRecord){(uint16_t)p, (uint8_t)d,
                                                    (uint8_t)f, (uint8_t)a};
            }
            CaptivePassageContinuation next;
            unsigned count = 0u;
            while (count < 4u && captive_landing_passage_continue((uint16_t)position,
                    gate != 0u, (uint16_t)busy, (uint8_t)counter, records, &cell, &next)) {
                printf("%u %u ", next.index, (unsigned)next.ordinal);
                ++count;
            }
            printf("%u %u", count, (unsigned)cell);
            for (unsigned i = 0u; i < 4u; ++i)
                printf(" %u %u %u %u", (unsigned)records[i].position,
                    (unsigned)records[i].direction, (unsigned)records[i].flags,
                    (unsigned)records[i].active);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-ordinal")) {
        unsigned depth, random_high, gate;
        while (scanf("%u %u %u", &depth, &random_high, &gate) == 3) {
            if (depth > 65535u || random_high > 255u || gate > 255u) return 2;
            printf("%u\n", (unsigned)captive_landing_passage_ordinal(
                (uint16_t)depth, (uint8_t)random_high, (uint8_t)gate));
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--discover")) {
        unsigned mask, enabled;
        while (scanf("%u %u", &mask, &enabled) == 2) {
            if (mask > 65535u || enabled > 1u) return 2;
            uint16_t result = (uint16_t)mask;
            int changed = captive_landing_discover(&result, enabled != 0u);
            printf("%d %u\n", changed, (unsigned)result);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--redraw-cell")) {
        unsigned cell;
        while (scanf("%u", &cell) == 1) {
            if (cell > 255u) return 2;
            printf("%u\n", (unsigned)captive_landing_redraw_cell((uint8_t)cell));
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--link")) {
        unsigned source, seed;
        while (scanf("%u %u", &source, &seed) == 2) {
            uint8_t records[96], map[2048];
            if (source > 65535u || seed > 255u) return 2;
            for (unsigned i = 0; i < 2048u; ++i) map[i] = (uint8_t)(i * 37u + seed);
            for (unsigned i = 0; i < 16u; ++i) {
                unsigned from, to, extra;
                if (scanf("%u %u %u", &from, &to, &extra) != 3 ||
                    from > 65535u || to > 65535u || extra > 65535u) return 2;
                records[i*6] = (uint8_t)from; records[i*6+1] = (uint8_t)(from >> 8);
                records[i*6+2] = (uint8_t)to; records[i*6+3] = (uint8_t)(to >> 8);
                records[i*6+4] = (uint8_t)extra; records[i*6+5] = (uint8_t)(extra >> 8);
            }
            uint16_t position = 0;
            int matched = captive_landing_link_enter((uint16_t)source, records, map,
                                                     sizeof(map), &position);
            unsigned sum = 0;
            for (unsigned i = 0; i < 2048u; ++i) sum += map[i];
            printf("%d %u %u", matched, (unsigned)position, sum);
            for (unsigned i = 0; i < 96u; ++i) printf(" %u", (unsigned)records[i]);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--panel")) {
        unsigned phase, position;
        while (scanf("%u %u", &phase, &position) == 2) {
            uint16_t positions[9];
            if (phase > 65535u || position > 65535u) return 2;
            for (unsigned i = 0u; i < 9u; ++i) {
                unsigned value;
                if (scanf("%u", &value) != 1 || value > 65535u) return 2;
                positions[i] = (uint16_t)value;
            }
            unsigned selection = 0u;
            (void)captive_panel_selection((uint16_t)phase, (uint16_t)position,
                                          positions, &selection);
            printf("%u\n", selection);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--reveal")) {
        int x, y;
        unsigned code;
        while (scanf("%d %d %u", &x, &y, &code) == 3) {
            unsigned indices[5];
            unsigned count = captive_map_reveal_indices(x, y, (uint8_t)code, indices);
            printf("%u", count);
            for (unsigned i = 0; i < count; ++i) printf(" %u", indices[i]);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--return-edge")) {
        unsigned x, y, facing, target, phase, dirty;
        while (scanf("%u %u %u %u %u %u", &x, &y, &facing, &target,
                     &phase, &dirty) == 6) {
            if (x > 65535u || y > 65535u || facing > 255u ||
                target > 65535u || phase > 65535u || dirty > 255u) return 2;
            uint8_t result = (uint8_t)dirty;
            captive_landing_check_return_edge((uint16_t)x, (uint16_t)y,
                (uint8_t)facing, (uint16_t)target, (uint16_t)phase, &result);
            printf("%u\n", (unsigned)result);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--directions")) {
        for (unsigned d = 0; d < 4; ++d)
            printf("%u\n", captive_raw_direction((Direction)d));
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--forward")) {
        unsigned x, y, direction;
        while (scanf("%u %u %u", &x, &y, &direction) == 3) {
            uint16_t position;
            if (x > 255u || y > 255u ||
                !captive_landing_event_forward_position((uint8_t)x, (uint8_t)y,
                                                        direction, &position)) return 2;
            printf("%u\n", (unsigned)position);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc != 1) return 2;
    unsigned count, position, a, b, event, aux, confirmed;
    while (scanf("%u %u %u %u %u %u %u", &count, &position, &a, &b,
                 &event, &aux, &confirmed) == 7) {
        if (count > 65535u || position > 65535u || a > 65535u || b > 65535u ||
            event > 65535u || aux > 65535u || confirmed > 1u) return 2;
        CaptiveLandingEventState state = {
            .interaction_count = (uint16_t)count, .position = (uint16_t)position,
            .records = {(uint16_t)a, (uint16_t)b}, .event = (uint16_t)event,
            .event_aux = (uint16_t)aux
        };
        unsigned record = 0;
        int ready = captive_landing_event_prepare(&state, &record);
        int committed = captive_landing_event_commit(&state, confirmed != 0u);
        printf("%d %d %u %u %u %u\n", ready, committed, state.records[0],
               state.records[1], state.event, state.event_aux);
    }
    return ferror(stdin) ? 2 : 0;
}
