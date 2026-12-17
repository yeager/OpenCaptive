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

/* B444's text buffer permits at most 21 characters. Width is the current
 * rendered text width before the key is applied. */
#define CAPTIVE_PASSWORD_ENTRY_MAX 21u
typedef struct {
    char text[CAPTIVE_PASSWORD_ENTRY_MAX + 1u];
    size_t length;
} CaptivePasswordEntry;
typedef enum {
    CAPTIVE_PASSWORD_EDITING,
    CAPTIVE_PASSWORD_SUBMITTED,
    CAPTIVE_PASSWORD_CANCELLED
} CaptivePasswordEditResult;
void captive_password_entry_init(CaptivePasswordEntry *entry);
/* key 1 is backspace, 2 is submit, 27 is cancel, 0 is ignored. */
CaptivePasswordEditResult captive_password_entry_key(CaptivePasswordEntry *entry,
    uint8_t key, uint16_t current_width);
#endif
