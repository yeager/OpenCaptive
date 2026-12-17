#include "captive_landing_event.h"
#include <string.h>

bool captive_landing_event_password(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t seed, uint16_t index,
    bool alternate, const char *entered) {
    unsigned record;
    char expected[CAPTIVE_PASSWORD_CAPACITY];
    if (!entered || !captive_landing_event_prepare(state, &record) ||
        !captive_password_generate(tables, seed, index, alternate, expected) ||
        strcmp(expected, entered) != 0) return false;
    return captive_landing_event_commit(state, true);
}

bool captive_landing_event_confirm(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t mission_word, const char *entered) {
    unsigned record;
    if (!captive_landing_event_prepare(state, &record)) return false;
    return captive_landing_event_password(state, tables, (uint16_t)record,
                                          mission_word, true, entered);
}

bool captive_landing_event_submit(CaptiveLandingEventState *state,
    const CaptivePasswordTables *tables, uint16_t mission_word,
    const CaptivePasswordEntry *entry, CaptivePasswordEditResult result) {
    if (!entry || result != CAPTIVE_PASSWORD_SUBMITTED ||
        entry->length > CAPTIVE_PASSWORD_ENTRY_MAX || entry->text[entry->length] != '\0')
        return false;
    return captive_landing_event_confirm(state, tables, mission_word, entry->text);
}
