#ifndef CAPTIVE_CAPPO_SPAWN_DATA_H
#define CAPTIVE_CAPPO_SPAWN_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CAPTIVE_CAPPO_SPAWN_CANDIDATES 64u
#define CAPTIVE_CAPPO_SPAWN_ROWS 3u

/* CAPPO CS:9A26 resolves a GM candidate through a pointer table. The
 * pointed-to rows are five bytes each. Preserve their fields until the
 * selection and placement context has been resolved. */
typedef struct {
    uint8_t count;
    bool special_path; /* CAPPO branches away when the count has its sign bit set. */
    uint8_t rows[CAPTIVE_CAPPO_SPAWN_ROWS][5];
} CaptiveCappoSpawnTemplate;

/* module must be the authenticated, unpacked CAPPO load module. An empty
 * template succeeds with count zero. Invalid pointers and unsupported row
 * counts fail without modifying out. */
bool captive_cappo_spawn_template_decode(const uint8_t *module, size_t size,
                                         uint8_t candidate,
                                         CaptiveCappoSpawnTemplate *out);

#endif
