#ifndef CAPTIVE_PC_H
#define CAPTIVE_PC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A small PC that runs the DOS release of Captive from the player's own files:
 * an x86 processor, VGA mode 13h, timer, keyboard, mouse, AdLib and PC speaker,
 * and the DOS and BIOS calls the game makes. Nothing of the game is included.
 */
typedef struct CaptivePc CaptivePc;

enum { CAPTIVE_PC_WIDTH = 320, CAPTIVE_PC_HEIGHT = 200 };

typedef enum {
    CAPTIVE_PC_RUNNING,
    CAPTIVE_PC_ENDED,   /* the player chose to quit to DOS */
    CAPTIVE_PC_FAILED
} CaptivePcStatus;

typedef struct {
    void *user;
    /* Return a malloc'ed copy of a file named as the game names it, with
     * backslashes and in capitals, or NULL. */
    uint8_t *(*read_file)(void *user, const char *name, size_t *size);
    /* Keep a file the game wrote (its saved game). */
    bool (*write_file)(void *user, const char *name, const uint8_t *data, size_t size);
} CaptivePcFiles;

/* With `intro`, the title pictures and animations run first. */
CaptivePc *captive_pc_create(const CaptivePcFiles *files, bool intro, int sample_rate,
                             bool music, bool effects);
void captive_pc_destroy(CaptivePc *pc);

/* Let the machine run for a span of time. */
CaptivePcStatus captive_pc_run(CaptivePc *pc, double seconds);
const char *captive_pc_error(const CaptivePc *pc);

/* CAPTIVE_PC_WIDTH x CAPTIVE_PC_HEIGHT pixels, 0xFFRRGGBB. */
void captive_pc_picture(const CaptivePc *pc, uint32_t *pixels);
/* Take up to `frames` mono samples that running has produced. */
size_t captive_pc_audio(CaptivePc *pc, int16_t *samples, size_t frames);

/* PC keyboard scan code (set 1). */
void captive_pc_key(CaptivePc *pc, uint8_t scancode, bool down);
/* Pointer in picture coordinates, and the two buttons. */
void captive_pc_mouse(CaptivePc *pc, int x, int y, bool left, bool right);

/* For tests and tools. */
uint8_t *captive_pc_memory(CaptivePc *pc);
/* Linear address of the main program's code, 0 before it has started. */
uint32_t captive_pc_program(const CaptivePc *pc);

#endif
