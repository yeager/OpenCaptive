#ifndef CAPTIVE_APP_LIFECYCLE_H
#define CAPTIVE_APP_LIFECYCLE_H

#include <stdbool.h>
#include <SDL3/SDL.h>

enum {
    CAPTIVE_APP_BACKGROUND = 1,
    CAPTIVE_APP_LIFECYCLE_CHANGED = 2
};

typedef struct {
    SDL_AtomicInt state;
    bool watching;
} CaptiveAppLifecycle;

bool captive_app_lifecycle_start(CaptiveAppLifecycle *lifecycle);
void captive_app_lifecycle_stop(CaptiveAppLifecycle *lifecycle);
/* Consume the transition notification while retaining the background state. */
int captive_app_lifecycle_take(CaptiveAppLifecycle *lifecycle);

#endif
