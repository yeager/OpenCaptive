#include "captive_app_lifecycle.h"

/* SDL can call this on a platform thread. Only atomic state is touched here. */
static bool SDLCALL captive_lifecycle_watch(void *userdata, SDL_Event *event) {
    CaptiveAppLifecycle *lifecycle = userdata;
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type == SDL_EVENT_DID_ENTER_BACKGROUND) {
        SDL_SetAtomicInt(&lifecycle->state,
            CAPTIVE_APP_BACKGROUND | CAPTIVE_APP_LIFECYCLE_CHANGED);
    } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        SDL_SetAtomicInt(&lifecycle->state, CAPTIVE_APP_LIFECYCLE_CHANGED);
    }
    return true;
}

bool captive_app_lifecycle_start(CaptiveAppLifecycle *lifecycle) {
    if (!lifecycle || lifecycle->watching) return false;
    SDL_SetAtomicInt(&lifecycle->state, 0);
    lifecycle->watching = SDL_AddEventWatch(captive_lifecycle_watch, lifecycle);
    return lifecycle->watching;
}

void captive_app_lifecycle_stop(CaptiveAppLifecycle *lifecycle) {
    if (!lifecycle || !lifecycle->watching) return;
    SDL_RemoveEventWatch(captive_lifecycle_watch, lifecycle);
    lifecycle->watching = false;
}

int captive_app_lifecycle_take(CaptiveAppLifecycle *lifecycle) {
    if (!lifecycle) return 0;
    for (;;) {
        int state = SDL_GetAtomicInt(&lifecycle->state);
        int remaining = state & CAPTIVE_APP_BACKGROUND;
        if (SDL_CompareAndSwapAtomicInt(&lifecycle->state, state, remaining)) return state;
    }
}
