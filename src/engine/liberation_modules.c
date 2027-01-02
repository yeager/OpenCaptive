#include "liberation_modules.h"
#include "m68k_cpu.h"

#include <stdlib.h>
#include <string.h>

/* Memory map of the interpreter. The addresses are ours; the modules are
 * relocatable. */
enum {
    MEMORY_SIZE  = 0x200000,
    EXEC_TAIL    = 0x7000,   /* library calls sit below each base */
    EXEC_BASE    = 0x8000,   /* also used for dos.library */
    GAME_BASE    = 0x010000,
    GAME_LIMIT   = 0x100000,
    PLOT_BASE    = 0x100000,
    PLOT_LIMIT   = 0x118000,
    BUILD_BASE   = 0x118000,
    BUILD_LIMIT  = 0x130000,
    BUFFER       = 0x130000,
    HEAP         = 0x140000,
    HEAP_LIMIT   = 0x180000,
    STACK_TOP    = 0x1FF000,
};

#define MAX_HUNKS 32

typedef struct {
    unsigned count;
    uint32_t at[MAX_HUNKS], size[MAX_HUNKS];
} Segments;

typedef struct { uint8_t *bytes; uint32_t base, size, entry; } Image;

struct LiberationModules {
    M68kCpu cpu;
    uint32_t names;          /* entry of the name generator */
    Image plot, build;
    const uint8_t *text;
    size_t text_size;
    uint8_t *text_copy;
    uint8_t memory[MEMORY_SIZE];
};

/* ---- loading --------------------------------------------------------- */

typedef struct { const uint8_t *data; size_t size, pos; bool bad; } Reader;

static uint32_t next_long(Reader *r) {
    if (r->size - r->pos < 4) { r->bad = true; return 0; }
    const uint8_t *p = r->data + r->pos;
    r->pos += 4;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* Load an Amiga executable the way LoadSeg does, with the size and the next
 * segment pointer in front of each hunk, which a packed file relies on. */
static bool load_segments(M68kCpu *cpu, LiberationModuleFile file,
                          uint32_t base, uint32_t limit, Segments *seg) {
    Reader r = { file.data, file.size, 0, file.data == NULL };
    if (r.bad || next_long(&r) != 0x3F3 || next_long(&r) != 0) return false;
    seg->count = next_long(&r);
    if (next_long(&r) != 0 || seg->count == 0 || seg->count > MAX_HUNKS ||
        next_long(&r) != seg->count - 1) return false;
    uint32_t at = base;
    for (unsigned i = 0; i < seg->count; i++) {
        uint32_t longs = next_long(&r) & 0x3FFFFFFF;
        if (r.bad || longs > (limit - base) / 4) return false;
        seg->at[i] = at + 8;
        seg->size[i] = longs * 4;
        at = (at + 8 + longs * 4 + 15) & ~15u;
        if (at > limit) return false;
    }
    memset(cpu->mem + base, 0, limit - base);
    for (unsigned i = 0; i < seg->count; i++) {
        m68k_write(cpu, seg->at[i] - 8, 4, seg->size[i] + 8);
        m68k_write(cpu, seg->at[i] - 4, 4,
                   i + 1 < seg->count ? (seg->at[i + 1] - 4) >> 2 : 0);
    }
    unsigned h = 0;
    while (r.pos < r.size && h < seg->count) {
        uint32_t type = next_long(&r) & 0x3FFFFFFF;
        if (type == 0x3E9 || type == 0x3EA) {
            uint32_t bytes = next_long(&r);
            if (r.bad || bytes > seg->size[h] / 4 || bytes > (r.size - r.pos) / 4)
                return false;
            bytes *= 4;
            memcpy(cpu->mem + seg->at[h], r.data + r.pos, bytes);
            r.pos += bytes;
        } else if (type == 0x3EB) {
            next_long(&r);
        } else if (type == 0x3EC) {
            for (uint32_t n; (n = next_long(&r)) != 0 && !r.bad;) {
                uint32_t target = next_long(&r);
                if (target >= seg->count || n > (r.size - r.pos) / 4) return false;
                while (n-- > 0) {
                    uint32_t where = next_long(&r);
                    if (r.bad || seg->size[h] < 4 || where > seg->size[h] - 4)
                        return false;
                    where += seg->at[h];
                    m68k_write(cpu, where, 4,
                               m68k_read(cpu, where, 4) + seg->at[target]);
                }
            }
        } else if (type == 0x3F2) {
            h++;
        } else {
            return false;
        }
        if (r.bad) return false;
    }
    return h == seg->count && !cpu->fault;
}

static bool load_image(M68kCpu *cpu, LiberationModuleFile file, uint32_t base,
                       uint32_t limit, Image *image) {
    Segments seg;
    if (!load_segments(cpu, file, base, limit, &seg)) return false;
    image->base = base;
    image->size = limit - base;
    image->entry = seg.at[0] + 2; /* each module starts with a bare RTS */
    image->bytes = malloc(image->size);
    if (!image->bytes) return false;
    memcpy(image->bytes, cpu->mem + base, image->size);
    return true;
}

static uint32_t find_names(const LiberationModules *m) {
    /* movem.l d3-d7/a0-a1/a3-a6,-(sp); lea state(pc),a5; cmp.w 2(a5),d1 */
    static const uint8_t save[4] = { 0x48, 0xE7, 0x1F, 0xDE };
    static const uint8_t test[4] = { 0xB2, 0x6D, 0x00, 0x02 };
    for (uint32_t at = GAME_BASE + 6; at + 16 < GAME_LIMIT; at += 2) {
        const uint8_t *p = m->memory + at;
        if (memcmp(p, save, 4) == 0 && p[4] == 0x4B && p[5] == 0xFA &&
            memcmp(p + 8, test, 4) == 0)
            return p[-6] == 0x3B && p[-5] == 0x7C ? at - 6 : at;
    }
    return 0;
}

static void reset_registers(M68kCpu *cpu) {
    memset(cpu->d, 0, sizeof(cpu->d));
    memset(cpu->a, 0, sizeof(cpu->a));
    cpu->a[7] = STACK_TOP;
}

static bool load_game(LiberationModules *m, LiberationModuleFile file) {
    Segments seg;
    if (!load_segments(&m->cpu, file, GAME_BASE, GAME_LIMIT, &seg)) return false;
    m->names = find_names(m);
    if (m->names) return true;
    /* A packed executable unpacks itself over its own hunks and then jumps
     * to the first one. Run it that far and no further. */
    reset_registers(&m->cpu);
    return m68k_call(&m->cpu, seg.at[0], seg.at[0], 200000000u) &&
           (m->names = find_names(m)) != 0;
}

/* ---- the few system calls the modules make --------------------------- */

static bool system_call(M68kCpu *cpu, uint32_t address, void *user) {
    LiberationModules *m = user;
    uint32_t result = 0;
    switch ((int)(EXEC_BASE - address)) {
        case 0x228: result = EXEC_BASE; break;            /* OpenLibrary */
        case 0x19E: case 0xD2: break;                     /* CloseLibrary, FreeMem */
        case 0xC6:                                        /* AllocMem */
            if (cpu->d[0] <= HEAP_LIMIT - HEAP) result = HEAP;
            break;
        case 0x54: case 0x1E: result = 1; break;          /* Lock, Open */
        case 0x5A: case 0x24: break;                      /* UnLock, Close */
        case 0x66:                                        /* Examine */
            m68k_write(cpu, cpu->d[2] + 4, 4, (uint32_t)-3); /* a file */
            m68k_write(cpu, cpu->d[2] + 0x7C, 4, (uint32_t)m->text_size);
            m68k_write(cpu, cpu->d[2] + 0x90, 4, 0);      /* no comment */
            result = 0xFFFFFFFFu;
            break;
        case 0x2A: {                                      /* Read */
            uint32_t n = cpu->d[3], to = cpu->d[2];
            if (n > m->text_size) n = (uint32_t)m->text_size;
            if (to >= cpu->size || n > cpu->size - to) return false;
            memcpy(cpu->mem + to, m->text, n);
            result = n;
            break;
        }
        case 0: case 0x106: case 0x84: case 0x8A:         /* cache and multitasking */
        case 0x27C: break;
        default: break;
    }
    cpu->d[0] = result;
    return !cpu->fault;
}

LiberationModules *liberation_modules_open(const LiberationModuleFiles *files) {
    if (!files) return NULL;
    LiberationModules *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    M68kCpu *cpu = &m->cpu;
    m68k_init(cpu, m->memory, MEMORY_SIZE);
    cpu->hook_lo = EXEC_TAIL;
    cpu->hook_hi = EXEC_BASE;
    cpu->hook = system_call;
    cpu->user = m;
    m68k_write(cpu, 4, 4, EXEC_BASE);

    bool ok = files->plot_text.data && files->plot_text.size > 0 &&
              files->plot_text.size < HEAP_LIMIT - HEAP &&
              (m->text_copy = malloc(files->plot_text.size)) != NULL;
    if (ok) {
        memcpy(m->text_copy, files->plot_text.data, files->plot_text.size);
        m->text = m->text_copy;
        m->text_size = files->plot_text.size;
        ok = load_game(m, files->game) &&
             load_image(cpu, files->plot_gen, PLOT_BASE, PLOT_LIMIT, &m->plot);
    }
    if (ok && files->building_gen.data)
        ok = load_image(cpu, files->building_gen, BUILD_BASE, BUILD_LIMIT, &m->build);
    if (!ok) {
        liberation_modules_close(m);
        return NULL;
    }
    return m;
}

void liberation_modules_close(LiberationModules *m) {
    if (!m) return;
    free(m->plot.bytes);
    free(m->build.bytes);
    free(m->text_copy);
    free(m);
}

bool liberation_modules_name(LiberationModules *m, unsigned kind, uint16_t seed,
                             char *out, size_t size, unsigned *subtype) {
    if (!m || !out || !size) return false;
    out[0] = '\0';
    if (kind > 8) return false;
    M68kCpu *cpu = &m->cpu;
    reset_registers(cpu);
    cpu->a[5] = BUFFER; /* the game's variables; one word is written there */
    cpu->d[0] = kind;
    cpu->d[1] = seed;
    if (!m68k_call(cpu, m->names, 0, 1000000)) return false;
    size_t n = 0;
    for (uint32_t at = cpu->a[0]; n + 1 < size && at < cpu->size; at++) {
        uint8_t c = m->memory[at];
        if (!c) break;
        if (n == 0 && c == ' ') continue; /* business names start with one */
        out[n++] = (char)c;
    }
    out[n] = '\0';
    if (subtype) *subtype = cpu->d[2] & 0xFFFF;
    return n > 0;
}

bool liberation_modules_plot(LiberationModules *m, uint16_t mission,
                             bool hard, uint8_t out[LIBERATION_PLOT_BYTES]) {
    if (!m || !out) return false;
    M68kCpu *cpu = &m->cpu;
    memcpy(m->memory + m->plot.base, m->plot.bytes, m->plot.size);
    memset(m->memory + BUFFER, 0, LIBERATION_PLOT_BYTES);
    memset(m->memory + HEAP, 0, HEAP_LIMIT - HEAP);
    m68k_write(cpu, BUFFER, 2, 0x4D4D);
    m68k_write(cpu, BUFFER + 2, 2, mission);
    m68k_write(cpu, BUFFER + 4, 2, hard ? 0 : 1);
    reset_registers(cpu);
    cpu->a[0] = BUFFER;
    cpu->a[1] = m->names;
    if (!m68k_call(cpu, m->plot.entry, 0, 50000000)) return false;
    memcpy(out, m->memory + BUFFER, LIBERATION_PLOT_BYTES);
    return true;
}
