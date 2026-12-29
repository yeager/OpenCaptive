#ifndef CAPTIVE_APP_LIFECYCLE_H
#define CAPTIVE_APP_LIFECYCLE_H

#include <stdbool.h>
#include <SDL3/SDL.h>

enum {
    CAPTIVE_APP_BACKGROUND = 1,
    CAPTIVE_APP_LIFECYCLE_CHANGED = 2,
    CAPTIVE_APP_SUSPENSION_OBSERVED = 4
};

typedef struct {
    SDL_Mutex *mutex;
    int state;
    uint64_t suspended_ms;
    bool watching;
} CaptiveAppLifecycle;

bool captive_app_lifecycle_start(CaptiveAppLifecycle *lifecycle);
void captive_app_lifecycle_stop(CaptiveAppLifecycle *lifecycle);
/* Consume transitions while retaining the background state. A suspension
 * remains observable even if foreground arrives before the next frame. */
int captive_app_lifecycle_take(CaptiveAppLifecycle *lifecycle, uint64_t *suspended_ms);

#endif
