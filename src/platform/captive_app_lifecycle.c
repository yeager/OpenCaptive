#include "captive_app_lifecycle.h"

/* SDL can call this on a platform thread. Keep the transition and its
 * timestamp together while the main thread consumes them. */
static bool SDLCALL captive_lifecycle_watch(void *userdata, SDL_Event *event) {
    CaptiveAppLifecycle *lifecycle = userdata;
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type == SDL_EVENT_DID_ENTER_BACKGROUND) {
        SDL_LockMutex(lifecycle->mutex);
        if (!(lifecycle->state & CAPTIVE_APP_BACKGROUND)) {
            if (!(lifecycle->state & CAPTIVE_APP_SUSPENSION_OBSERVED))
                lifecycle->suspended_ms = SDL_GetTicks();
            lifecycle->state |= CAPTIVE_APP_SUSPENSION_OBSERVED;
        }
        lifecycle->state |= CAPTIVE_APP_BACKGROUND | CAPTIVE_APP_LIFECYCLE_CHANGED;
        SDL_UnlockMutex(lifecycle->mutex);
    } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        SDL_LockMutex(lifecycle->mutex);
        lifecycle->state &= ~CAPTIVE_APP_BACKGROUND;
        lifecycle->state |= CAPTIVE_APP_LIFECYCLE_CHANGED;
        SDL_UnlockMutex(lifecycle->mutex);
    }
    return true;
}

bool captive_app_lifecycle_start(CaptiveAppLifecycle *lifecycle) {
    if (!lifecycle || lifecycle->watching) return false;
    lifecycle->state = 0;
    lifecycle->suspended_ms = 0;
    lifecycle->mutex = SDL_CreateMutex();
    if (!lifecycle->mutex) return false;
    lifecycle->watching = SDL_AddEventWatch(captive_lifecycle_watch, lifecycle);
    if (!lifecycle->watching) {
        SDL_DestroyMutex(lifecycle->mutex);
        lifecycle->mutex = NULL;
    }
    return lifecycle->watching;
}

void captive_app_lifecycle_stop(CaptiveAppLifecycle *lifecycle) {
    if (!lifecycle || !lifecycle->watching) return;
    SDL_RemoveEventWatch(captive_lifecycle_watch, lifecycle);
    SDL_DestroyMutex(lifecycle->mutex);
    lifecycle->mutex = NULL;
    lifecycle->watching = false;
}

int captive_app_lifecycle_take(CaptiveAppLifecycle *lifecycle, uint64_t *suspended_ms) {
    if (!lifecycle || !lifecycle->watching) return 0;
    SDL_LockMutex(lifecycle->mutex);
    int state = lifecycle->state;
    if (suspended_ms && (state & CAPTIVE_APP_SUSPENSION_OBSERVED))
        *suspended_ms = lifecycle->suspended_ms;
    lifecycle->state &= CAPTIVE_APP_BACKGROUND;
    SDL_UnlockMutex(lifecycle->mutex);
    return state;
}
