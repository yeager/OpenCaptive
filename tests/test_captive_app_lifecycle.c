#include "captive_app_lifecycle.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Lifecycle check failed at line %d\n", __LINE__); return 1; \
} } while (0)

static bool push_lifecycle_event(SDL_EventType type) {
    SDL_Event event = {0};
    event.type = type;
    return SDL_PushEvent(&event);
}

int main(void) {
    CaptiveAppLifecycle lifecycle = {0};
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    CHECK(captive_app_lifecycle_start(&lifecycle));
    CHECK(!captive_app_lifecycle_start(&lifecycle));
    CHECK(captive_app_lifecycle_take(&lifecycle) == 0);
    CHECK(push_lifecycle_event(SDL_EVENT_WILL_ENTER_BACKGROUND));
    CHECK(captive_app_lifecycle_take(&lifecycle) ==
          (CAPTIVE_APP_BACKGROUND | CAPTIVE_APP_LIFECYCLE_CHANGED));
    CHECK(captive_app_lifecycle_take(&lifecycle) == CAPTIVE_APP_BACKGROUND);
    CHECK(push_lifecycle_event(SDL_EVENT_DID_ENTER_FOREGROUND));
    CHECK(captive_app_lifecycle_take(&lifecycle) == CAPTIVE_APP_LIFECYCLE_CHANGED);
    CHECK(captive_app_lifecycle_take(&lifecycle) == 0);
    /* A complete suspension between frames must still notify the game. */
    CHECK(push_lifecycle_event(SDL_EVENT_DID_ENTER_BACKGROUND));
    CHECK(push_lifecycle_event(SDL_EVENT_DID_ENTER_FOREGROUND));
    CHECK(captive_app_lifecycle_take(&lifecycle) == CAPTIVE_APP_LIFECYCLE_CHANGED);
    captive_app_lifecycle_stop(&lifecycle);
    CHECK(push_lifecycle_event(SDL_EVENT_WILL_ENTER_BACKGROUND));
    CHECK(captive_app_lifecycle_take(&lifecycle) == 0);
    SDL_Quit();
    return 0;
}
