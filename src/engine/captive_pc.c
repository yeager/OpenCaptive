#include "captive_pc.h"

#include "opl2_emu.h"
#include "x86_cpu.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    STEPS_PER_SECOND = 20000000, /* about a fast 486, which the game runs well on */
    PIT_HZ = 1193182,
    FRAME_HZ = 70,
    FIRST_PARAGRAPH = 0x0800,
    LAST_PARAGRAPH = 0xA000,
    MAX_BLOCKS = 48,
    MAX_HANDLES = 16,
    MAX_PROCESSES = 4,
    KEY_QUEUE = 32,
    AUDIO_FRAMES = 32768,
    FIRST_HANDLE = 5,
    MAX_FILE = 1 << 20
};

typedef struct { uint16_t segment, size, owner; } Block;

typedef struct {
    bool used, written;
    char name[64];
    uint8_t *data;
    size_t size, position;
} Handle;

typedef struct {
    uint16_t psp;
    uint16_t r[8], s[4], ip; /* the parent, at its EXEC call */
} Process;

/* The part of a Sound Blaster that plays one digitised sound: port 220h,
 * interrupt 7, DMA channel 1. */
typedef struct {
    uint8_t command, parameters[2], wanted, got;
    bool resetting, speaker, playing;
    uint8_t reply[4];
    unsigned replies;
    unsigned rate, left;    /* samples a second, and still to play */
    double fraction;
    uint8_t sample, test, identity, asked;
    uint16_t address, count; /* DMA */
    uint8_t page;
    bool high;
} SoundBlaster;

struct CaptivePc {
    X86Cpu cpu;
    CaptivePcFiles files;
    CaptivePcStatus status;
    char error[128];
    uint8_t memory[X86_MEMORY];
    int next_program;
    uint16_t main_segment;

    Block blocks[MAX_BLOCKS];
    int block_count;
    Handle handles[MAX_HANDLES];
    Process processes[MAX_PROCESSES];
    int process_count;
    uint16_t exit_code;
    uint32_t transfer_address;

    /* Interrupts and timer */
    uint32_t divisor, divisor_low;
    bool divisor_high;
    uint64_t next_tick;
    unsigned pending;     /* bit 0 timer, bit 1 keyboard, bit 2 sound */
    unsigned in_service;
    uint8_t mask;
    uint16_t speaker_divisor;
    bool speaker_high;
    uint8_t port_61;
    double speaker_phase;
    bool counter_high;
    uint16_t counter_latch;

    uint8_t keys[KEY_QUEUE];
    unsigned key_count;
    uint8_t key_now;

    /* VGA */
    uint8_t dac[256][3];
    uint8_t dac_read, dac_write, dac_part;
    uint8_t seq_index, seq[8], gfx_index, gfx[16], crtc_index, crtc[32];
    uint8_t misc, mode;
    bool attribute_data;

    /* Mouse */
    int mouse_x, mouse_y;
    unsigned buttons;
    unsigned presses[2], releases[2];

    /* Sound */
    OPL2 opl;
    uint8_t opl_index, opl_status;
    SoundBlaster sb;
    int sample_rate;
    uint64_t sampled; /* samples made since the start */
    int16_t audio[AUDIO_FRAMES];
    size_t audio_count;
};

/* What CAPTIVE.BAT starts, without INTRO.EXE: that one only asks for the
 * graphics and sound cards, which captive_pc_create() answers. */
enum { PROGRAMS = 2, MAIN_PROGRAM = 1 };
static const char *const programs[PROGRAMS] = { "FILEPLAY.EXE", "CAPPO.EXE" };

static void fail(CaptivePc *pc, const char *format, ...) {
    if (pc->status != CAPTIVE_PC_RUNNING) return;
    va_list args;
    va_start(args, format);
    vsnprintf(pc->error, sizeof(pc->error), format, args);
    va_end(args);
    pc->status = CAPTIVE_PC_FAILED;
    pc->cpu.stop = true;
}

static void carry(X86Cpu *c, bool on) {
    c->flags = (uint16_t)(on ? c->flags | X86_CF : c->flags & ~X86_CF);
}

static void dos_error(X86Cpu *c, uint16_t code) {
    c->r[X86_AX] = code;
    carry(c, true);
}

/* ---- memory blocks ---- */

static void sort_blocks(CaptivePc *pc) {
    for (int i = 1; i < pc->block_count; i++)
        for (int j = i; j > 0 && pc->blocks[j].segment < pc->blocks[j - 1].segment; j--) {
            Block swap = pc->blocks[j];
            pc->blocks[j] = pc->blocks[j - 1];
            pc->blocks[j - 1] = swap;
        }
}

/* First gap of at least `size` paragraphs, or 0 with the largest gap found. */
static uint16_t find_gap(const CaptivePc *pc, uint32_t size, uint16_t *largest) {
    uint32_t at = FIRST_PARAGRAPH;
    *largest = 0;
    for (int i = 0; i <= pc->block_count; i++) {
        uint32_t end = i < pc->block_count ? pc->blocks[i].segment - 1u : LAST_PARAGRAPH;
        uint32_t room = end > at ? end - at : 0;
        if (room > *largest) *largest = (uint16_t)room;
        if (room >= size && size) return (uint16_t)at;
        /* One paragraph between blocks, where DOS keeps its own notes. */
        if (i < pc->block_count) at = pc->blocks[i].segment + pc->blocks[i].size + 1u;
    }
    return 0;
}

static uint16_t allocate(CaptivePc *pc, uint16_t size, uint16_t owner, uint16_t *largest) {
    uint16_t segment = pc->block_count < MAX_BLOCKS ? find_gap(pc, size, largest) : 0;
    if (!segment) return 0;
    pc->blocks[pc->block_count++] = (Block){ segment, size, owner };
    sort_blocks(pc);
    return segment;
}

static int block_at(const CaptivePc *pc, uint16_t segment) {
    for (int i = 0; i < pc->block_count; i++)
        if (pc->blocks[i].segment == segment) return i;
    return -1;
}

static void release_block(CaptivePc *pc, int i) {
    memmove(&pc->blocks[i], &pc->blocks[i + 1],
            (size_t)(pc->block_count - i - 1) * sizeof(Block));
    pc->block_count--;
}

/* ---- programs ---- */

static uint16_t word_at(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static bool start_program(CaptivePc *pc, const char *name) {
    X86Cpu *c = &pc->cpu;
    size_t size = 0;
    uint8_t *exe = pc->files.read_file(pc->files.user, name, &size);
    if (!exe) return false;
    bool ok = false;
    uint16_t largest = 0, environment = 0, psp = 0;
    if (pc->process_count >= MAX_PROCESSES || size < 28 || exe[0] != 'M' || exe[1] != 'Z')
        goto done;
    size_t header = (size_t)word_at(exe + 8) * 16;
    size_t image = (size_t)word_at(exe + 4) * 512;
    if (word_at(exe + 2)) image -= 512 - word_at(exe + 2);
    if (image > size) image = size;
    if (header > image) goto done;
    image -= header;
    uint32_t need = 0x10 + (uint32_t)((image + 15) / 16) + word_at(exe + 10);
    environment = allocate(pc, 0x20, 0, &largest);
    (void)find_gap(pc, 0xFFFF, &largest);
    if (!environment || need > largest) goto done;
    uint32_t want = 0x10 + (uint32_t)((image + 15) / 16) + word_at(exe + 12);
    psp = allocate(pc, (uint16_t)(want > largest ? largest : want), 0, &largest);
    if (!psp) goto done;
    uint16_t block_size = pc->blocks[block_at(pc, psp)].size;
    pc->blocks[block_at(pc, psp)].owner = psp;
    pc->blocks[block_at(pc, environment)].owner = psp;

    uint16_t load = (uint16_t)(psp + 0x10);
    memcpy(pc->memory + ((size_t)load << 4), exe + header, image);
    size_t relocations = word_at(exe + 24);
    for (unsigned i = 0; i < word_at(exe + 6); i++) {
        if (relocations + i * 4 + 4 > size) goto done;
        const uint8_t *entry = exe + relocations + i * 4;
        uint16_t segment = (uint16_t)(load + word_at(entry + 2)), offset = word_at(entry);
        x86_write16(c, segment, offset, (uint16_t)(x86_read16(c, segment, offset) + load));
    }
    memset(pc->memory + ((size_t)environment << 4), 0, 0x200);
    memcpy(pc->memory + ((size_t)environment << 4), "PATH=C:\\\0\0\1\0C:\\GAME.EXE", 23);
    uint8_t *prefix = pc->memory + ((size_t)psp << 4);
    memset(prefix, 0, 256);
    prefix[0] = 0xCD;
    prefix[1] = 0x20;
    x86_write16(c, psp, 0x02, (uint16_t)(psp + block_size));
    x86_write16(c, psp, 0x2C, environment);
    prefix[0x81] = 0x0D;

    Process *p = &pc->processes[pc->process_count++];
    p->psp = psp;
    memcpy(p->r, c->r, sizeof(p->r));
    memcpy(p->s, c->s, sizeof(p->s));
    p->ip = c->ip;
    memset(c->r, 0, sizeof(c->r));
    c->s[X86_DS] = c->s[X86_ES] = psp;
    c->s[X86_SS] = (uint16_t)(load + word_at(exe + 14));
    c->r[X86_SP] = word_at(exe + 16);
    c->s[X86_CS] = (uint16_t)(load + word_at(exe + 22));
    c->ip = word_at(exe + 20);
    c->flags = X86_IF | 2;
    if (!strcmp(name, programs[MAIN_PROGRAM])) pc->main_segment = load;
    ok = true;
done:
    free(exe);
    if (!ok)
        for (int i = pc->block_count - 1; i >= 0; i--)
            if (pc->blocks[i].segment == environment || pc->blocks[i].segment == psp)
                release_block(pc, i);
    return ok;
}

static void next_program(CaptivePc *pc) {
    if (pc->next_program >= PROGRAMS) {
        pc->status = CAPTIVE_PC_ENDED;
        pc->cpu.stop = true;
        return;
    }
    const char *name = programs[pc->next_program++];
    pc->cpu.r[X86_SP] = 0x700; /* a stack for the time between programs */
    pc->cpu.s[X86_SS] = 0;
    if (!start_program(pc, name)) fail(pc, "%s could not be started", name);
}

static bool close_handle(CaptivePc *pc, Handle *h) {
    bool ok = !h->written || !pc->files.write_file ||
              pc->files.write_file(pc->files.user, h->name, h->data, h->size);
    free(h->data);
    memset(h, 0, sizeof(*h));
    return ok;
}

static void end_program(CaptivePc *pc, uint8_t code) {
    X86Cpu *c = &pc->cpu;
    if (!pc->process_count) return;
    Process p = pc->processes[--pc->process_count];
    for (int i = pc->block_count - 1; i >= 0; i--)
        if (pc->blocks[i].owner == p.psp) release_block(pc, i);
    pc->exit_code = code;
    if (!pc->process_count) {
        for (int i = 0; i < MAX_HANDLES; i++)
            if (pc->handles[i].used) close_handle(pc, &pc->handles[i]);
        next_program(pc);
        return;
    }
    memcpy(c->r, p.r, sizeof(p.r));
    memcpy(c->s, p.s, sizeof(p.s));
    c->ip = p.ip;
    carry(c, false);
    x86_iret(c, X86_CF);
}

/* ---- DOS ---- */

static void dos_name(const CaptivePc *pc, uint16_t segment, uint16_t offset, char out[64]) {
    size_t n = 0;
    while (n < 63) {
        char ch = (char)x86_read8(&pc->cpu, segment, (uint16_t)(offset + n));
        if (!ch) break;
        out[n++] = (char)toupper((unsigned char)ch);
    }
    out[n] = '\0';
}

static Handle *handle_of(CaptivePc *pc, uint16_t number) {
    if (number < FIRST_HANDLE || number >= FIRST_HANDLE + MAX_HANDLES) return NULL;
    Handle *h = &pc->handles[number - FIRST_HANDLE];
    return h->used ? h : NULL;
}

static void dos_open(CaptivePc *pc, bool create) {
    X86Cpu *c = &pc->cpu;
    for (int i = 0; i < MAX_HANDLES; i++) {
        Handle *h = &pc->handles[i];
        if (h->used) continue;
        memset(h, 0, sizeof(*h));
        dos_name(pc, c->s[X86_DS], c->r[X86_DX], h->name);
        if (!create) {
            h->data = pc->files.read_file(pc->files.user, h->name, &h->size);
            if (!h->data) { dos_error(c, 2); return; }
        }
        h->used = true;
        h->written = create;
        c->r[X86_AX] = (uint16_t)(FIRST_HANDLE + i);
        return;
    }
    dos_error(c, 4);
}

static void dos_read(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    Handle *h = handle_of(pc, c->r[X86_BX]);
    if (!h) {
        if (c->r[X86_BX] < FIRST_HANDLE) c->r[X86_AX] = 0;
        else dos_error(c, 6);
        return;
    }
    size_t left = h->position < h->size ? h->size - h->position : 0;
    uint16_t count = (uint16_t)(left < c->r[X86_CX] ? left : c->r[X86_CX]);
    for (uint16_t i = 0; i < count; i++)
        x86_write8(c, c->s[X86_DS], (uint16_t)(c->r[X86_DX] + i), h->data[h->position + i]);
    h->position += count;
    c->r[X86_AX] = count;
}

static void dos_write(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    Handle *h = handle_of(pc, c->r[X86_BX]);
    uint16_t count = c->r[X86_CX];
    if (!h) {
        if (c->r[X86_BX] < FIRST_HANDLE) c->r[X86_AX] = count;
        else dos_error(c, 6);
        return;
    }
    size_t end = h->position + count;
    if (end > MAX_FILE) { dos_error(c, 5); return; }
    if (end > h->size) {
        uint8_t *bigger = realloc(h->data, end);
        if (!bigger) { dos_error(c, 5); return; }
        memset(bigger + h->size, 0, end - h->size);
        h->data = bigger;
        h->size = end;
    }
    for (uint16_t i = 0; i < count; i++)
        h->data[h->position + i] = x86_read8(c, c->s[X86_DS], (uint16_t)(c->r[X86_DX] + i));
    h->position = end;
    h->written = true;
    c->r[X86_AX] = count;
}

static void dos_seek(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    Handle *h = handle_of(pc, c->r[X86_BX]);
    uint8_t from = x86_lo(c, X86_AX);
    if (!h || from > 2) { dos_error(c, h ? 1 : 6); return; }
    int64_t at = (int32_t)((uint32_t)c->r[X86_CX] << 16 | c->r[X86_DX]);
    at += from == 1 ? (int64_t)h->position : from == 2 ? (int64_t)h->size : 0;
    if (at < 0 || at > MAX_FILE) { dos_error(c, 25); return; }
    h->position = (size_t)at;
    c->r[X86_AX] = (uint16_t)at;
    c->r[X86_DX] = (uint16_t)(at >> 16);
}

static void dos_call(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    uint8_t al = x86_lo(c, X86_AX), ah = x86_hi(c, X86_AX);
    uint16_t largest = 0;
    carry(c, false);
    switch (ah) {
    case 0x00: end_program(pc, 0); return;
    case 0x02: case 0x09: break; /* text, never seen in graphics mode */
    case 0x06: case 0x0B: case 0x0C: c->r[X86_AX] &= 0xFF00; break;
    case 0x0D: case 0x0E: c->r[X86_AX] = (uint16_t)(ah << 8 | 3); break;
    case 0x19: c->r[X86_AX] = (uint16_t)(ah << 8 | 2); break;
    case 0x1A:
        pc->transfer_address = (uint32_t)c->s[X86_DS] << 16 | c->r[X86_DX];
        break;
    case 0x25:
        x86_write16(c, 0, (uint16_t)(al * 4), c->r[X86_DX]);
        x86_write16(c, 0, (uint16_t)(al * 4 + 2), c->s[X86_DS]);
        break;
    case 0x2A: c->r[X86_CX] = 1992; c->r[X86_DX] = 10 << 8 | 7; c->r[X86_AX] = 0x2A03; break;
    case 0x2C: {
        uint32_t ms = (uint32_t)(c->steps / (STEPS_PER_SECOND / 1000));
        c->r[X86_CX] = (uint16_t)((ms / 3600000 % 24) << 8 | ms / 60000 % 60);
        c->r[X86_DX] = (uint16_t)((ms / 1000 % 60) << 8 | ms / 10 % 100);
        break;
    }
    case 0x2F:
        c->s[X86_ES] = (uint16_t)(pc->transfer_address >> 16);
        c->r[X86_BX] = (uint16_t)pc->transfer_address;
        break;
    case 0x30: c->r[X86_AX] = 5; c->r[X86_BX] = c->r[X86_CX] = 0; break;
    case 0x33: c->r[X86_DX] = 0; break;
    case 0x35:
        c->r[X86_BX] = x86_read16(c, 0, (uint16_t)(al * 4));
        c->s[X86_ES] = x86_read16(c, 0, (uint16_t)(al * 4 + 2));
        break;
    case 0x36: c->r[X86_AX] = 2; c->r[X86_BX] = 2000; c->r[X86_CX] = 512; c->r[X86_DX] = 4000; break;
    case 0x3B: break;
    case 0x3C: dos_open(pc, true); break;
    case 0x3D: dos_open(pc, false); break;
    case 0x3E: {
        Handle *h = handle_of(pc, c->r[X86_BX]);
        if (!h) { if (c->r[X86_BX] >= FIRST_HANDLE) dos_error(c, 6); }
        else if (!close_handle(pc, h)) dos_error(c, 5);
        break;
    }
    case 0x3F: dos_read(pc); break;
    case 0x40: dos_write(pc); break;
    case 0x41: dos_error(c, 5); break;
    case 0x42: dos_seek(pc); break;
    case 0x43: {
        char name[64];
        size_t size = 0;
        dos_name(pc, c->s[X86_DS], c->r[X86_DX], name);
        uint8_t *data = pc->files.read_file(pc->files.user, name, &size);
        if (data) c->r[X86_CX] = 0x20;
        else dos_error(c, 2);
        free(data);
        break;
    }
    case 0x44: c->r[X86_DX] = c->r[X86_BX] < FIRST_HANDLE ? 0x80D3 : 2; break;
    case 0x47: x86_write8(c, c->s[X86_DS], c->r[X86_SI], 0); break;
    case 0x48: {
        uint16_t owner = pc->process_count ? pc->processes[pc->process_count - 1].psp : 0;
        uint16_t segment = allocate(pc, c->r[X86_BX], owner, &largest);
        if (segment) c->r[X86_AX] = segment;
        else { dos_error(c, 8); c->r[X86_BX] = largest; }
        break;
    }
    case 0x49: case 0x4A: {
        int i = block_at(pc, c->s[X86_ES]);
        if (i < 0) { dos_error(c, 9); break; }
        if (ah == 0x49) { release_block(pc, i); break; }
        uint32_t end = i + 1 < pc->block_count ? pc->blocks[i + 1].segment - 1u : LAST_PARAGRAPH;
        uint32_t room = end - pc->blocks[i].segment;
        if (c->r[X86_BX] > room) { dos_error(c, 8); c->r[X86_BX] = (uint16_t)room; }
        else pc->blocks[i].size = c->r[X86_BX];
        break;
    }
    case 0x4B: {
        char name[64];
        dos_name(pc, c->s[X86_DS], c->r[X86_DX], name);
        if (al == 0 && start_program(pc, name)) return;
        fail(pc, "%s could not be started", name);
        dos_error(c, 2);
        break;
    }
    case 0x4C: end_program(pc, al); return;
    case 0x4D: c->r[X86_AX] = pc->exit_code; break;
    case 0x4E: case 0x4F: dos_error(c, 18); break;
    case 0x62: c->r[X86_BX] = pc->process_count ? pc->processes[pc->process_count - 1].psp : 0; break;
    default: fail(pc, "DOS call %02X is not supported", ah); break;
    }
    x86_iret(c, X86_CF);
}

/* ---- BIOS ---- */

static void set_mode(CaptivePc *pc, uint8_t mode) {
    pc->mode = mode & 0x7F;
    if (!(mode & 0x80)) memset(pc->memory + 0xA0000, 0, 0x20000);
    pc->memory[0x449] = pc->mode;
    pc->crtc[0x0C] = pc->crtc[0x0D] = 0;
}

static void video_call(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    uint8_t al = x86_lo(c, X86_AX);
    switch (x86_hi(c, X86_AX)) {
    case 0x00: set_mode(pc, al); break;
    case 0x0F:
        c->r[X86_AX] = (uint16_t)(40 << 8 | pc->mode);
        c->r[X86_BX] &= 0x00FF;
        break;
    case 0x10:
        if (al == 0x10) {
            uint8_t *color = pc->dac[c->r[X86_BX] & 0xFF];
            color[0] = x86_hi(c, X86_DX) & 63;
            color[1] = x86_hi(c, X86_CX) & 63;
            color[2] = x86_lo(c, X86_CX) & 63;
        } else if (al == 0x12) {
            for (unsigned i = 0; i < c->r[X86_CX] && i < 256; i++)
                for (unsigned part = 0; part < 3; part++)
                    pc->dac[(c->r[X86_BX] + i) & 255][part] =
                        x86_read8(c, c->s[X86_ES],
                                  (uint16_t)(c->r[X86_DX] + i * 3 + part)) & 63;
        }
        break;
    case 0x1A:
        if (al == 0) { c->r[X86_AX] = 0x101A; c->r[X86_BX] = 0x0008; }
        break;
    default: break;
    }
    x86_iret(c, 0);
}

static void mouse_call(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    switch (c->r[X86_AX]) {
    case 0x00: case 0x21: c->r[X86_AX] = 0xFFFF; c->r[X86_BX] = 2; break;
    case 0x03:
        c->r[X86_BX] = (uint16_t)pc->buttons;
        c->r[X86_CX] = (uint16_t)(pc->mouse_x * 2);
        c->r[X86_DX] = (uint16_t)pc->mouse_y;
        break;
    case 0x05: case 0x06: {
        unsigned *counts = c->r[X86_AX] == 5 ? pc->presses : pc->releases;
        unsigned which = c->r[X86_BX] & 1;
        c->r[X86_AX] = (uint16_t)pc->buttons;
        c->r[X86_BX] = (uint16_t)counts[which];
        counts[which] = 0;
        c->r[X86_CX] = (uint16_t)(pc->mouse_x * 2);
        c->r[X86_DX] = (uint16_t)pc->mouse_y;
        break;
    }
    case 0x0B: {
        /* The game adds the movement, doubled or halved by its mouse speed,
         * to its own pointer. Give it the movement that puts its pointer under
         * the player's. */
        c->r[X86_CX] = c->r[X86_DX] = 0;
        if (!pc->main_segment || c->s[X86_CS] != X86_TRAP_SEGMENT) break;
        uint16_t speed = x86_read16(c, pc->main_segment, 0x58) & 0xFF;
        int dx = pc->mouse_x - x86_read16(c, pc->main_segment, 0x1C);
        int dy = pc->mouse_y - x86_read16(c, pc->main_segment, 0x1E);
        if (speed < 1) { dx /= 2; dy /= 2; }
        else if (speed > 1) { dx *= 2; dy *= 2; }
        c->r[X86_CX] = (uint16_t)dx;
        c->r[X86_DX] = (uint16_t)dy;
        break;
    }
    default: break;
    }
    x86_iret(c, 0);
}

static void trap(X86Cpu *c, uint16_t ip) {
    CaptivePc *pc = c->user;
    switch (ip) {
    case 0x08: {
        uint32_t ticks = x86_read16(c, 0x40, 0x6C) | (uint32_t)x86_read16(c, 0x40, 0x6E) << 16;
        ticks++;
        x86_write16(c, 0x40, 0x6C, (uint16_t)ticks);
        x86_write16(c, 0x40, 0x6E, (uint16_t)(ticks >> 16));
        pc->in_service &= ~1u;
        x86_iret(c, 0);
        break;
    }
    case 0x09: pc->in_service &= ~2u; x86_iret(c, 0); break;
    case 0x0F: pc->in_service &= ~4u; x86_iret(c, 0); break;
    case 0x10: video_call(pc); break;
    case 0x11: c->r[X86_AX] = 0x0021; x86_iret(c, 0); break;
    case 0x12: c->r[X86_AX] = 640; x86_iret(c, 0); break;
    case 0x16:
        if (x86_hi(c, X86_AX) & 1) { c->flags |= X86_ZF; x86_iret(c, X86_ZF); break; }
        c->r[X86_AX] = 0;
        x86_iret(c, 0);
        break;
    case 0x1A:
        c->r[X86_AX] = 0;
        c->r[X86_DX] = x86_read16(c, 0x40, 0x6C);
        c->r[X86_CX] = x86_read16(c, 0x40, 0x6E);
        x86_iret(c, 0);
        break;
    case 0x20: end_program(pc, 0); break;
    case 0x21: dos_call(pc); break;
    case 0x33: mouse_call(pc); break;
    case 0x00: fail(pc, "the game divided by zero"); break;
    default: x86_iret(c, 0); break;
    }
}

/* ---- ports ---- */

static uint8_t sb_next_sample(CaptivePc *pc) {
    SoundBlaster *sb = &pc->sb;
    sb->sample = pc->memory[((uint32_t)sb->page << 16 | sb->address) & (X86_MEMORY - 1)];
    sb->address++;
    sb->count--;
    if (!--sb->left) {
        sb->playing = false;
        pc->pending |= 4;
    }
    return sb->sample;
}

static void sb_reply(SoundBlaster *sb, uint8_t value) {
    if (sb->replies < sizeof(sb->reply)) sb->reply[sb->replies++] = value;
}

static void sb_write(CaptivePc *pc, uint8_t value) {
    SoundBlaster *sb = &pc->sb;
    if (sb->got < sb->wanted) sb->parameters[sb->got++] = value;
    else {
        sb->command = value;
        sb->got = 0;
        sb->wanted = value == 0x10 || value == 0x40 || value == 0xE0 || value == 0xE2 ||
                     value == 0xE4 ? 1
                   : value == 0x14 || value == 0x24 || value == 0x48 || value == 0x80 ? 2 : 0;
    }
    if (sb->got < sb->wanted) return;
    unsigned length = (sb->parameters[0] | sb->parameters[1] << 8) + 1u;
    switch (sb->command) {
    case 0x10: sb->sample = sb->parameters[0]; break;
    case 0x14: case 0x80: /* play, or keep silent */
        sb->left = length;
        sb->playing = true;
        pc->cpu.stop = true;
        break;
    case 0x40: sb->rate = 1000000u / (256u - sb->parameters[0]); break;
    case 0xD0: sb->playing = false; break;
    case 0xD1: sb->speaker = true; break;
    case 0xD3: sb->speaker = false; break;
    case 0xD4: sb->playing = sb->left > 0; break;
    case 0xE0: sb_reply(sb, (uint8_t)~sb->parameters[0]); break;
    case 0xE1: sb_reply(sb, 2); sb_reply(sb, 0); break;
    case 0xE2: {
        /* The card shows it is genuine by writing one byte through DMA. */
        static const int16_t change[4][9] = {
            {  1, -2, -4,  8, -16,  32,  64, -128, -106 },
            { -1,  2, -4,  8,  16, -32,  64, -128,  165 },
            { -1,  2,  4, -8,  16, -32, -64,  128, -151 },
            {  1, -2,  4, -8, -16,  32, -64,  128,   90 }
        };
        const int16_t *row = change[sb->asked++ & 3];
        int identity = sb->identity + row[8];
        for (int i = 0; i < 8; i++)
            if (sb->parameters[0] >> i & 1) identity += row[i];
        sb->identity = (uint8_t)identity;
        pc->memory[((uint32_t)sb->page << 16 | sb->address) & (X86_MEMORY - 1)] = sb->identity;
        sb->address++;
        sb->count--;
        break;
    }
    case 0xE4: sb->test = sb->parameters[0]; break;
    case 0xE8: sb_reply(sb, sb->test); break;
    case 0xF2: pc->pending |= 4; break;
    default: break;
    }
    sb->got = sb->wanted = 0;
}

static void make_sound(CaptivePc *pc) {
    uint64_t due = pc->cpu.steps / 1000 * (uint64_t)pc->sample_rate / (STEPS_PER_SECOND / 1000);
    while (pc->sampled < due) {
        int16_t part[256];
        uint64_t left = due - pc->sampled;
        int count = left < 256 ? (int)left : 256;
        opl2_render(&pc->opl, part, count);
        bool on = (pc->port_61 & 3) == 3 && pc->speaker_divisor > 40;
        double step = on ? (double)PIT_HZ / pc->speaker_divisor / pc->sample_rate : 0;
        for (int i = 0; i < count; i++) {
            int value = part[i];
            if (on) {
                pc->speaker_phase += step;
                pc->speaker_phase -= (int)pc->speaker_phase;
                value += pc->speaker_phase < 0.5 ? 3000 : -3000;
            }
            if (pc->sb.playing) {
                pc->sb.fraction += (double)pc->sb.rate / pc->sample_rate;
                while (pc->sb.fraction >= 1 && pc->sb.playing) {
                    pc->sb.fraction -= 1;
                    if (pc->sb.command == 0x80) {
                        if (!--pc->sb.left) { pc->sb.playing = false; pc->pending |= 4; }
                    } else (void)sb_next_sample(pc);
                }
                if (pc->sb.speaker) value += (pc->sb.sample - 128) * 100;
            }
            part[i] = (int16_t)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
        }
        size_t room = AUDIO_FRAMES - pc->audio_count;
        size_t keep = (size_t)count < room ? (size_t)count : room;
        memcpy(pc->audio + pc->audio_count, part, keep * sizeof(part[0]));
        pc->audio_count += keep;
        pc->sampled += (uint64_t)count;
    }
}

static uint8_t port_in(X86Cpu *c, uint16_t port) {
    CaptivePc *pc = c->user;
    switch (port) {
    case 0x21: return pc->mask;
    case 0x02: make_sound(pc); return (uint8_t)pc->sb.address;
    case 0x03:
        pc->sb.high = !pc->sb.high;
        return (uint8_t)(pc->sb.high ? pc->sb.count : pc->sb.count >> 8);
    case 0x22A: {
        uint8_t value = pc->sb.reply[0];
        if (pc->sb.replies) memmove(pc->sb.reply, pc->sb.reply + 1, --pc->sb.replies);
        return value;
    }
    case 0x22C: return 0x7F;
    case 0x22E: return pc->sb.replies ? 0xFF : 0x7F;
    case 0x40: {
        if (!pc->counter_high) {
            uint64_t left = pc->next_tick > c->steps ? pc->next_tick - c->steps : 0;
            pc->counter_latch = (uint16_t)(left * PIT_HZ / STEPS_PER_SECOND);
        }
        pc->counter_high = !pc->counter_high;
        return (uint8_t)(pc->counter_high ? pc->counter_latch : pc->counter_latch >> 8);
    }
    case 0x60: return pc->key_now;
    case 0x61: pc->port_61 ^= 0x10; return pc->port_61;
    case 0x228: case 0x388: return pc->opl_status;
    case 0x3C5: return pc->seq[pc->seq_index & 7];
    case 0x3C7: case 0x3C8: return pc->dac_write;
    case 0x3C9: {
        uint8_t value = pc->dac[pc->dac_read][pc->dac_part];
        if (++pc->dac_part == 3) { pc->dac_part = 0; pc->dac_read++; }
        return value;
    }
    case 0x3CC: return pc->misc;
    case 0x3CF: return pc->gfx[pc->gfx_index & 15];
    case 0x3D4: return pc->crtc_index;
    case 0x3D5: return pc->crtc[pc->crtc_index & 31];
    case 0x3DA: {
        /* 449 lines a frame, of which 400 are seen. */
        uint32_t frame = STEPS_PER_SECOND / FRAME_HZ;
        uint32_t line = frame / 449, at = (uint32_t)(c->steps % frame);
        uint8_t value = 0;
        pc->attribute_data = false;
        if (at >= line * 412 && at < line * 414) value |= 8;
        if (at >= line * 400 || at % line > line * 4 / 5) value |= 1;
        return value;
    }
    default: return 0xFF;
    }
}

static void port_out(X86Cpu *c, uint16_t port, uint8_t value) {
    CaptivePc *pc = c->user;
    switch (port) {
    case 0x20: if (value & 0x20) pc->in_service &= pc->in_service - 1; break;
    case 0x21: pc->mask = value; break;
    case 0x40:
        if (pc->divisor_high) {
            pc->divisor = pc->divisor_low | (uint32_t)value << 8;
            if (!pc->divisor) pc->divisor = 0x10000;
            pc->next_tick = c->steps + (uint64_t)pc->divisor * STEPS_PER_SECOND / PIT_HZ;
            c->stop = true;
        } else pc->divisor_low = value;
        pc->divisor_high = !pc->divisor_high;
        break;
    case 0x42:
        make_sound(pc);
        pc->speaker_divisor = (uint16_t)(pc->speaker_high
            ? (pc->speaker_divisor & 0x00FF) | value << 8
            : (pc->speaker_divisor & 0xFF00) | value);
        pc->speaker_high = !pc->speaker_high;
        break;
    case 0x43:
        if (value >> 6 == 0) { pc->divisor_high = false; pc->counter_high = false; }
        else if (value >> 6 == 2) pc->speaker_high = false;
        break;
    case 0x61: make_sound(pc); pc->port_61 = value; break;
    case 0x02:
        pc->sb.address = (uint16_t)(pc->sb.high ? (pc->sb.address & 0xFF) | value << 8
                                                : (pc->sb.address & 0xFF00) | value);
        pc->sb.high = !pc->sb.high;
        break;
    case 0x03:
        pc->sb.count = (uint16_t)(pc->sb.high ? (pc->sb.count & 0xFF) | value << 8
                                              : (pc->sb.count & 0xFF00) | value);
        pc->sb.high = !pc->sb.high;
        break;
    case 0x0C: pc->sb.high = false; break;
    case 0x83: pc->sb.page = value & 15; break;
    case 0x226:
        if (value & 1) pc->sb.resetting = true;
        else if (pc->sb.resetting) {
            make_sound(pc);
            uint16_t address = pc->sb.address, count = pc->sb.count;
            uint8_t page = pc->sb.page;
            pc->sb = (SoundBlaster){ .rate = 11025, .sample = 128, .identity = 0xAA, .address = address,
                                     .count = count, .page = page };
            sb_reply(&pc->sb, 0xAA);
        }
        break;
    case 0x22C: make_sound(pc); sb_write(pc, value); break;
    case 0x228: case 0x388: pc->opl_index = value; break;
    case 0x229: case 0x389:
        if (pc->opl_index == 4) {
            /* The timers only matter for finding the card: done at once. */
            if (value & 0x80) pc->opl_status = 0;
            else pc->opl_status = (uint8_t)(((value & 0x41) == 1 ? 0xC0 : 0) |
                                            ((value & 0x22) == 2 ? 0xA0 : 0));
            break;
        }
        make_sound(pc);
        opl2_write(&pc->opl, pc->opl_index, value);
        break;
    case 0x3C2: pc->misc = value; break;
    case 0x3C4: pc->seq_index = value; break;
    case 0x3C5: pc->seq[pc->seq_index & 7] = value; break;
    case 0x3C7: pc->dac_read = value; pc->dac_part = 0; break;
    case 0x3C8: pc->dac_write = value; pc->dac_part = 0; break;
    case 0x3C9:
        pc->dac[pc->dac_write][pc->dac_part] = value & 63;
        if (++pc->dac_part == 3) { pc->dac_part = 0; pc->dac_write++; }
        break;
    case 0x3CE: pc->gfx_index = value; break;
    case 0x3CF: pc->gfx[pc->gfx_index & 15] = value; break;
    case 0x3D4: pc->crtc_index = value; break;
    case 0x3D5: pc->crtc[pc->crtc_index & 31] = value; break;
    default: break;
    }
}

/* ---- the machine ---- */

CaptivePc *captive_pc_create(const CaptivePcFiles *files, bool intro, int sample_rate,
                             bool music, bool effects) {
    if (!files || !files->read_file || sample_rate < 8000) return NULL;
    CaptivePc *pc = calloc(1, sizeof(*pc));
    if (!pc) return NULL;
    pc->files = *files;
    pc->sample_rate = sample_rate;
    pc->divisor = 0x10000;
    pc->next_tick = (uint64_t)pc->divisor * STEPS_PER_SECOND / PIT_HZ;
    X86Cpu *c = &pc->cpu;
    c->memory = pc->memory;
    c->user = pc;
    c->in = port_in;
    c->out = port_out;
    c->trap = trap;
    c->flags = X86_IF | 2;
    for (unsigned i = 0; i < 256; i++) {
        x86_write16(c, 0, (uint16_t)(i * 4), (uint16_t)i);
        x86_write16(c, 0, (uint16_t)(i * 4 + 2), X86_TRAP_SEGMENT);
    }
    x86_write16(c, 0x40, 0x63, 0x3D4);
    x86_write16(c, 0x40, 0x13, 640);
    pc->seq[2] = 15;
    opl2_init(&pc->opl);
    pc->opl.sample_rate = sample_rate;
    set_mode(pc, 3);
    /* INTRO.EXE's answers: VGA, Sound Blaster effects, AdLib music, both on. */
    memcpy(pc->memory + 0x4F0, "\0\0\0\3", 4);
    pc->memory[0x4F4] = (uint8_t)((music ? 1 : 0) | (effects ? 2 : 0));
    if (!music && !effects) pc->memory[0x4F4] = 0x80;
    if (!intro) {
        pc->next_program = MAIN_PROGRAM;
        set_mode(pc, 0x13);
    }
    next_program(pc);
    return pc;
}

void captive_pc_destroy(CaptivePc *pc) {
    if (!pc) return;
    for (int i = 0; i < MAX_HANDLES; i++) free(pc->handles[i].data);
    free(pc);
}

static void deliver(CaptivePc *pc) {
    X86Cpu *c = &pc->cpu;
    if (c->steps >= pc->next_tick) {
        uint64_t period = (uint64_t)pc->divisor * STEPS_PER_SECOND / PIT_HZ;
        if (!period) period = 1;
        pc->next_tick += period;
        if (pc->next_tick <= c->steps) pc->next_tick = c->steps + period;
        pc->pending |= 1;
    }
    if (pc->key_count && !(pc->pending & 2) && !(pc->in_service & 2)) pc->pending |= 2;
    if (!(c->flags & X86_IF)) return;
    if ((pc->pending & 1) && !(pc->mask & 1) && !(pc->in_service & 1)) {
        pc->pending &= ~1u;
        pc->in_service |= 1;
        x86_interrupt(c, 8);
    } else if ((pc->pending & 2) && !(pc->mask & 2) && !pc->in_service) {
        pc->pending &= ~2u;
        pc->in_service |= 2;
        pc->key_now = pc->keys[0];
        memmove(pc->keys, pc->keys + 1, --pc->key_count);
        x86_interrupt(c, 9);
    } else if ((pc->pending & 4) && !(pc->mask & 0x80) && !pc->in_service) {
        pc->pending &= ~4u;
        pc->in_service |= 4;
        x86_interrupt(c, 15);
    }
}

CaptivePcStatus captive_pc_run(CaptivePc *pc, double seconds) {
    if (seconds > 0.25) seconds = 0.25;
    uint64_t end = pc->cpu.steps + (uint64_t)(seconds * STEPS_PER_SECOND);
    while (pc->status == CAPTIVE_PC_RUNNING && pc->cpu.steps < end) {
        deliver(pc);
        uint64_t limit = pc->next_tick < end ? pc->next_tick : end;
        uint64_t count = limit > pc->cpu.steps ? limit - pc->cpu.steps : 1;
        if (pc->sb.playing) {
            make_sound(pc);
            uint64_t end_of_sound = (uint64_t)pc->sb.left * STEPS_PER_SECOND /
                                    (pc->sb.rate ? pc->sb.rate : 1) + 500;
            if (count > end_of_sound) count = end_of_sound;
        }
        if (pc->pending || pc->key_count) count = count < 64 ? count : 64;
        if (pc->cpu.halted) { pc->cpu.steps += count; continue; }
        x86_run(&pc->cpu, (uint32_t)count);
        if (pc->cpu.fault)
            fail(pc, "unknown instruction at %04X:%04X", pc->cpu.s[X86_CS], pc->cpu.ip);
    }
    make_sound(pc);
    return pc->status;
}

const char *captive_pc_error(const CaptivePc *pc) { return pc->error; }

void captive_pc_picture(const CaptivePc *pc, uint32_t *pixels) {
    uint32_t colors[256];
    for (int i = 0; i < 256; i++) {
        const uint8_t *d = pc->dac[i];
        colors[i] = 0xFF000000u | (uint32_t)(d[0] << 2 | d[0] >> 4) << 16 |
                    (uint32_t)(d[1] << 2 | d[1] >> 4) << 8 | (uint32_t)(d[2] << 2 | d[2] >> 4);
    }
    uint32_t start = ((uint32_t)pc->crtc[0x0C] << 8 | pc->crtc[0x0D]) * 4;
    for (uint32_t i = 0; i < CAPTIVE_PC_WIDTH * CAPTIVE_PC_HEIGHT; i++)
        pixels[i] = pc->mode == 0x13 ? colors[pc->memory[0xA0000 + ((start + i) & 0x1FFFF)]]
                                     : 0xFF000000u;
}

size_t captive_pc_audio(CaptivePc *pc, int16_t *samples, size_t frames) {
    size_t count = frames < pc->audio_count ? frames : pc->audio_count;
    memcpy(samples, pc->audio, count * sizeof(samples[0]));
    pc->audio_count -= count;
    memmove(pc->audio, pc->audio + count, pc->audio_count * sizeof(samples[0]));
    return count;
}

void captive_pc_key(CaptivePc *pc, uint8_t scancode, bool down) {
    if (!scancode || scancode > 0x7F || pc->key_count >= KEY_QUEUE) return;
    pc->keys[pc->key_count++] = (uint8_t)(scancode | (down ? 0 : 0x80));
}

void captive_pc_mouse(CaptivePc *pc, int x, int y, bool left, bool right) {
    pc->mouse_x = x < 0 ? 0 : x >= CAPTIVE_PC_WIDTH ? CAPTIVE_PC_WIDTH - 1 : x;
    pc->mouse_y = y < 0 ? 0 : y >= CAPTIVE_PC_HEIGHT ? CAPTIVE_PC_HEIGHT - 1 : y;
    unsigned now = (left ? 1u : 0) | (right ? 2u : 0);
    for (unsigned i = 0; i < 2; i++) {
        if ((now & ~pc->buttons) >> i & 1) pc->presses[i]++;
        if ((pc->buttons & ~now) >> i & 1) pc->releases[i]++;
    }
    pc->buttons = now;
}

uint8_t *captive_pc_memory(CaptivePc *pc) { return pc->memory; }

uint32_t captive_pc_program(const CaptivePc *pc) { return (uint32_t)pc->main_segment << 4; }
