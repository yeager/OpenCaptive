#ifndef CAPTIVE_PASSWORD_H
#define CAPTIVE_PASSWORD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CAPTIVE_PASSWORD_CAPACITY 17u

typedef struct {
    uint8_t fragments[4][64];
} CaptivePasswordTables;

/* Read the four fragment tables from the authenticated CAPPO load module. */
bool captive_password_tables(const uint8_t *module, size_t size,
                             CaptivePasswordTables *tables);
/* CAPPO B6D2/B6D6. The alternate form doubles the index before mixing. */
bool captive_password_generate(const CaptivePasswordTables *tables, uint16_t seed,
    uint16_t index, bool alternate, char output[CAPTIVE_PASSWORD_CAPACITY]);
#endif
