#include "captive_password.h"
#include "captive_landing_event.h"
#include "captive_password_dialog.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    CaptivePasswordEntry entry;
    captive_password_entry_init(&entry);
    assert(captive_password_entry_key(&entry, 'A', 0x71) == CAPTIVE_PASSWORD_EDITING);
    assert(captive_password_entry_key(&entry, 'B', 0x72) == CAPTIVE_PASSWORD_EDITING);
    assert(strcmp(entry.text, "A") == 0);
    assert(captive_password_entry_key(&entry, 1, 0xffff) == CAPTIVE_PASSWORD_EDITING);
    assert(entry.length == 0 && entry.text[0] == 0);
    for (unsigned i = 0; i < CAPTIVE_PASSWORD_ENTRY_MAX + 1; ++i)
        (void)captive_password_entry_key(&entry, 'A', 0);
    assert(entry.length == CAPTIVE_PASSWORD_ENTRY_MAX);
    assert(captive_password_entry_key(&entry, 2, 0) == CAPTIVE_PASSWORD_SUBMITTED);
    assert(captive_password_entry_key(&entry, 27, 0) == CAPTIVE_PASSWORD_CANCELLED);
    CaptivePasswordTables tables;
    memset(&tables, 'A', sizeof(tables));
    for (unsigned i = 0; i < 4; ++i) memset(tables.fragments[i], 'A' + i, 64);
    char output[CAPTIVE_PASSWORD_CAPACITY];
    assert(captive_password_generate(&tables, 0, 0, false, output));
    assert(strcmp(output, "AAAABBBBDDDD") == 0);
    CaptiveLandingEventState event = {.position = 42, .records = {42, 99}};
    assert(!captive_landing_event_password(&event, &tables, 0, 0, false, "wrong"));
    assert(event.records[0] == 42 && event.event == 0);
    assert(captive_landing_event_password(&event, &tables, 0, 0, false, output));
    assert(event.records[0] == 65535 && event.event == 0x5b);
    assert(!captive_landing_event_password(&event, &tables, 0, 0, false, output));
    for (unsigned i = 0; i < 64; ++i) tables.fragments[0][i] = (uint8_t)('A' + i / 4);
    char first[CAPTIVE_PASSWORD_CAPACITY], second[CAPTIVE_PASSWORD_CAPACITY];
    assert(captive_password_generate(&tables, 0, 123, true, first));
    assert(captive_password_generate(&tables, 1, 123, true, second));
    assert(strcmp(first, second) != 0);
    event = (CaptiveLandingEventState){.position = 99, .records = {42, 99}};
    assert(!captive_landing_event_confirm(&event, &tables, 123, first));
    captive_password_entry_init(&entry);
    for (size_t i = 0; second[i]; ++i)
        assert(captive_password_entry_key(&entry, (uint8_t)second[i], 0) == CAPTIVE_PASSWORD_EDITING);
    assert(!captive_landing_event_submit(&event, &tables, 123, &entry, CAPTIVE_PASSWORD_CANCELLED));
    assert(!captive_landing_event_submit(&event, &tables, 123, &entry, CAPTIVE_PASSWORD_EDITING));
    assert(captive_landing_event_submit(&event, &tables, 123, &entry, CAPTIVE_PASSWORD_SUBMITTED));
    assert(event.records[0] == 42 && event.records[1] == 65535 && event.event == 0x5b);
    assert(captive_password_dialog_button_at(60, 111, 320, 200) == 2);
    assert(captive_password_dialog_button_at(154, 131, 320, 200) == 2);
    assert(captive_password_dialog_button_at(155, 122, 320, 200) == 0);
    assert(captive_password_dialog_button_at(165, 111, 320, 200) == 27);
    assert(captive_password_dialog_button_at(260, 122, 320, 200) == 0);
    assert(captive_password_dialog_button_at(100, 132, 320, 200) == 0);
    assert(captive_password_dialog_button_at(100, 122, 219, 200) == 0);
    const char touch_keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
    for (unsigned i = 0u; i < sizeof(touch_keys) - 1u; ++i) {
        int x = 10 + (int)(i % 10u) * 30, y = 48 + (int)(i / 10u) * 26;
        assert(captive_password_touch_key_index(i) == (uint8_t)touch_keys[i]);
        assert(captive_password_touch_key_at(x, y) == (uint8_t)touch_keys[i]);
        assert(captive_password_touch_key_at(x + 27, y + 23) == (uint8_t)touch_keys[i]);
        assert(!captive_password_touch_key_at(x + 28, y));
        assert(!captive_password_touch_key_at(x, y + 24));
    }
    assert(!captive_password_touch_key_index(37));
    assert(!captive_password_touch_key_at(280, 130));
    assert(captive_password_touch_key_at(262, 21) == 1);
    assert(!captive_password_touch_key_at(261, 21));
    assert(captive_password_touch_key_at(10, 164) == 2);
    assert(captive_password_touch_key_at(309, 193) == 27);
    assert(!captive_password_touch_key_at(154, 164));
    CaptivePasswordDialog dialog = {0};
    event = (CaptiveLandingEventState){.position = 99, .records = {42, 99}};
    assert(captive_password_dialog_open(&dialog, &event, &tables, 123));
    assert(captive_password_dialog_key(&dialog, 'A', 0) == CAPTIVE_DIALOG_OPEN);
    assert(captive_password_dialog_key(&dialog, 27, 0) == CAPTIVE_DIALOG_CANCELLED);
    assert(dialog.event.records[1] == 99 && dialog.event.event == 0);
    assert(captive_password_dialog_open(&dialog, &event, &tables, 123));
    assert(captive_password_dialog_key(&dialog, 2, 0) == CAPTIVE_DIALOG_REJECTED);
    assert(dialog.event.records[1] == 99 && dialog.event.event == 0);
    memset(tables.fragments[0], 'A', 64);
    assert(captive_password_generate(&tables, 65535, 65535, true, output));
    assert(strcmp(output, "AAAABBBBCCCCDDDD") == 0);
    memset(tables.fragments[0], ' ', 64);
    assert(captive_password_generate(&tables, 123, 456, false, output));
    assert(strcmp(output, "BBBBDDDD") == 0);
    assert(!captive_password_generate(NULL, 0, 0, false, output));
    assert(!captive_password_generate(&tables, 0, 0, false, NULL));
    size_t size = 0xe3fu * 16u + 0xbf8fu + 64u;
    uint8_t *module = calloc(size, 1);
    assert(module);
    module[0xe3fu * 16u + 0xbf0fu] = 'Z';
    assert(!captive_password_tables(module, size - 1, &tables));
    assert(captive_password_tables(module, size, &tables));
    assert(tables.fragments[0][0] == 'Z');
    free(module);
    return 0;
}
