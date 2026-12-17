#include "captive_password_dialog.h"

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
