#ifndef CAPTIVE_PASSWORD_DIALOG_H
#define CAPTIVE_PASSWORD_DIALOG_H

#include "captive_landing_event.h"

typedef enum {
    CAPTIVE_DIALOG_CLOSED,
    CAPTIVE_DIALOG_OPEN,
    CAPTIVE_DIALOG_ACCEPTED,
    CAPTIVE_DIALOG_REJECTED,
    CAPTIVE_DIALOG_CANCELLED
} CaptivePasswordDialogResult;

typedef struct {
    CaptiveLandingEventState event;
    CaptivePasswordTables tables;
    CaptivePasswordEntry entry;
    uint16_t mission_word;
    CaptivePasswordDialogResult result;
} CaptivePasswordDialog;

/* The caller supplies the live position records and authenticated tables.
 * The result event is published only on successful submission. */
bool captive_password_dialog_open(CaptivePasswordDialog *dialog,
    const CaptiveLandingEventState *event, const CaptivePasswordTables *tables,
    uint16_t mission_word);
CaptivePasswordDialogResult captive_password_dialog_key(CaptivePasswordDialog *dialog,
    uint8_t key, uint16_t current_width);
/* Return the edit key for a visible dialog button, or zero outside it. */
uint8_t captive_password_dialog_button_at(int x, int y, int width, int height);
/* Touch keyboard keys use the same edit codes as the dialog. */
uint8_t captive_password_touch_key_at(int x, int y);
uint8_t captive_password_touch_key_index(unsigned index);
#endif
