#include "captive_password_dialog.h"

uint8_t captive_password_dialog_button_at(int x, int y, int width, int height) {
    if (width < 220 || height < 90) return 0u;
    int left = (width - 220) / 2, top = (height - 76) / 2;
    if (y < top + 49 || y >= top + 70) return 0u;
    if (x >= left + 10 && x < left + 105) return 2u;
    if (x >= left + 115 && x < left + 210) return 27u;
    return 0u;
}

bool captive_password_dialog_open(CaptivePasswordDialog *dialog,
    const CaptiveLandingEventState *event, const CaptivePasswordTables *tables,
    uint16_t mission_word) {
    unsigned record;
    if (!dialog || !tables || !captive_landing_event_prepare(event, &record)) return false;
    CaptivePasswordDialog next = {0};
    next.event = *event;
    next.tables = *tables;
    next.mission_word = mission_word;
    next.result = CAPTIVE_DIALOG_OPEN;
    captive_password_entry_init(&next.entry);
    *dialog = next;
    return true;
}

CaptivePasswordDialogResult captive_password_dialog_key(CaptivePasswordDialog *dialog,
    uint8_t key, uint16_t current_width) {
    if (!dialog) return CAPTIVE_DIALOG_CLOSED;
    if (dialog->result != CAPTIVE_DIALOG_OPEN) return dialog->result;
    CaptivePasswordEditResult edit = captive_password_entry_key(&dialog->entry, key, current_width);
    if (edit == CAPTIVE_PASSWORD_CANCELLED) dialog->result = CAPTIVE_DIALOG_CANCELLED;
    else if (edit == CAPTIVE_PASSWORD_SUBMITTED)
        dialog->result = captive_landing_event_submit(&dialog->event, &dialog->tables,
            dialog->mission_word, &dialog->entry, edit) ?
            CAPTIVE_DIALOG_ACCEPTED : CAPTIVE_DIALOG_REJECTED;
    return dialog->result;
}
