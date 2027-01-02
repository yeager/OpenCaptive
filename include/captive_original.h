#ifndef CAPTIVE_ORIGINAL_H
#define CAPTIVE_ORIGINAL_H

#include <stdbool.h>

#include "data_vfs.h"
#include "renderer.h"

/* Plays Captive by running the DOS programs in the player's data directory on
 * the PC in captive_pc.c. */
typedef struct {
    const char *save_directory; /* CAPTIVE1.SAV is kept here */
    bool intro;
    bool music, effects;        /* both off: silent */
    int volume;                 /* 0-100 */
    const char *capture_path;   /* write one picture after capture_seconds and stop */
    double capture_seconds;
} CaptiveOriginalOptions;

typedef enum {
    CAPTIVE_ORIGINAL_MENU,      /* back to the start menu */
    CAPTIVE_ORIGINAL_QUIT,      /* the window was closed */
    CAPTIVE_ORIGINAL_FAILED     /* captive_original_error() says why */
} CaptiveOriginalResult;

/* Whether the data directory holds the DOS programs and the graphics. */
bool captive_original_available(const DataVFS *vfs);
CaptiveOriginalResult captive_original_run(OpenCaptiveRenderer *renderer,
                                           const OpenCaptiveConfig *config,
                                           const DataVFS *vfs,
                                           const CaptiveOriginalOptions *options);
const char *captive_original_error(void);

/* Set-1 scan code of a key, 0 for keys a PC of 1992 did not have. */
unsigned char captive_original_scancode(int sdl_scancode);

#endif
