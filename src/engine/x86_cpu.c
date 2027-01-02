#include "x86_cpu.h"

#include <string.h>

/* Real-mode x86 interpreter. Addresses wrap at 1 MB and at the end of a
 * segment, as on the 8086. Flags the manuals call undefined are left as the
 * 80286 and later set them where that is simple, and unchanged otherwise. */

#define AX c->r[X86_AX]
#define CX c->r[X86_CX]
#define DX c->r[X86_DX]
#define BX c->r[X86_BX]
#define SP c->r[X86_SP]
#define BP c->r[X86_BP]
#define SI c->r[X86_SI]
#define DI c->r[X86_DI]

static inline uint32_t linear(uint16_t segment, uint16_t offset) {
    return (((uint32_t)segment << 4) + offset) & (X86_MEMORY - 1);
}

uint8_t x86_read8(const X86Cpu *c, uint16_t segment, uint16_t offset) {
    return c->memory[linear(segment, offset)];
}

uint16_t x86_read16(const X86Cpu *c, uint16_t segment, uint16_t offset) {
    return (uint16_t)(c->memory[linear(segment, offset)] |
                      c->memory[linear(segment, (uint16_t)(offset + 1))] << 8);
}

void x86_write8(X86Cpu *c, uint16_t segment, uint16_t offset, uint8_t value) {
    c->memory[linear(segment, offset)] = value;
}

void x86_write16(X86Cpu *c, uint16_t segment, uint16_t offset, uint16_t value) {
    c->memory[linear(segment, offset)] = (uint8_t)value;
    c->memory[linear(segment, (uint16_t)(offset + 1))] = (uint8_t)(value >> 8);
}

static inline uint8_t fetch8(X86Cpu *c) {
    return c->memory[linear(c->s[X86_CS], c->ip++)];
}

static inline uint16_t fetch16(X86Cpu *c) {
    uint16_t low = fetch8(c);
    return (uint16_t)(low | fetch8(c) << 8);
}

static void push(X86Cpu *c, uint16_t value) {
    SP -= 2;
    x86_write16(c, c->s[X86_SS], SP, value);
}

static uint16_t pop(X86Cpu *c) {
    uint16_t value = x86_read16(c, c->s[X86_SS], SP);
    SP += 2;
    return value;
}

static inline void flag(X86Cpu *c, uint16_t bit, bool on) {
    c->flags = (uint16_t)(on ? c->flags | bit : c->flags & ~bit);
}

static void set_szp(X86Cpu *c, unsigned value, bool wide) {
    uint8_t low = (uint8_t)value;
    low ^= (uint8_t)(low >> 4);
    low ^= (uint8_t)(low >> 2);
    low ^= (uint8_t)(low >> 1);
    uint16_t f = (uint16_t)(c->flags & ~(X86_SF | X86_ZF | X86_PF));
    if (value & (wide ? 0x8000u : 0x80u)) f |= X86_SF;
    if (!(value & (wide ? 0xFFFFu : 0xFFu))) f |= X86_ZF;
    if (!(low & 1)) f |= X86_PF;
    c->flags = f;
}

/* The eight two-operand operations in the order of their encoding. */
static unsigned alu(X86Cpu *c, int op, unsigned a, unsigned b, bool wide) {
    unsigned mask = wide ? 0xFFFFu : 0xFFu, sign = wide ? 0x8000u : 0x80u, r;
    unsigned carry = c->flags & X86_CF;
    switch (op) {
    case 1: case 4: case 6:
        r = op == 1 ? a | b : op == 4 ? a & b : a ^ b;
        c->flags &= (uint16_t)~(X86_CF | X86_OF | X86_AF);
        break;
    case 0: case 2:
        r = a + b + (op == 2 ? carry : 0);
        flag(c, X86_CF, r > mask);
        flag(c, X86_OF, (~(a ^ b) & (a ^ r) & sign) != 0);
        flag(c, X86_AF, ((a ^ b ^ r) & 0x10) != 0);
        break;
    default: /* 3 sbb, 5 sub, 7 cmp */
        r = a - b - (op == 3 ? carry : 0);
        flag(c, X86_CF, r > mask);
        flag(c, X86_OF, ((a ^ b) & (a ^ r) & sign) != 0);
        flag(c, X86_AF, ((a ^ b ^ r) & 0x10) != 0);
        break;
    }
    r &= mask;
    set_szp(c, r, wide);
    return r;
}

static unsigned inc_dec(X86Cpu *c, unsigned a, bool dec, bool wide) {
    uint16_t carry = c->flags & X86_CF;
    unsigned r = alu(c, dec ? 5 : 0, a, 1, wide);
    c->flags = (uint16_t)((c->flags & ~X86_CF) | carry);
    return r;
}

static unsigned shift(X86Cpu *c, int op, unsigned a, unsigned count, bool wide) {
    unsigned bits = wide ? 16 : 8, sign = 1u << (bits - 1), mask = (sign << 1) - 1;
    count &= 31; /* as the 80186 and later */
    if (!count) return a;
    bool carry = (c->flags & X86_CF) != 0;
    unsigned r = a;
    for (unsigned i = 0; i < count; i++) {
        bool out;
        switch (op) {
        case 0: out = (r & sign) != 0; r = (r << 1 | out) & mask; break;
        case 1: out = r & 1; r = r >> 1 | (out ? sign : 0); break;
        case 2: out = (r & sign) != 0; r = (r << 1 | carry) & mask; break;
        case 3: out = r & 1; r = r >> 1 | (carry ? sign : 0); break;
        case 5: out = r & 1; r >>= 1; break;
        case 7: out = r & 1; r = r >> 1 | (r & sign); break;
        default: out = (r & sign) != 0; r = r << 1 & mask; break;
        }
        carry = out;
    }
    flag(c, X86_CF, carry);
    bool top = (r & sign) != 0;
    if (op == 0 || op == 2 || op == 4 || op == 6) flag(c, X86_OF, top != carry);
    else if (op == 1 || op == 3) flag(c, X86_OF, top != ((r & sign >> 1) != 0));
    else if (op == 5) flag(c, X86_OF, count == 1 && (a & sign));
    else flag(c, X86_OF, false);
    if (op >= 4) set_szp(c, r, wide);
    return r;
}

typedef struct { bool reg; uint8_t rm, field; uint16_t segment, offset; } Operand;

static Operand modrm(X86Cpu *c, int override) {
    uint8_t byte = fetch8(c);
    Operand o = { .rm = byte & 7, .field = byte >> 3 & 7 };
    unsigned mod = byte >> 6;
    if (mod == 3) { o.reg = true; return o; }
    int segment = X86_DS;
    switch (o.rm) {
    case 0: o.offset = (uint16_t)(BX + SI); break;
    case 1: o.offset = (uint16_t)(BX + DI); break;
    case 2: o.offset = (uint16_t)(BP + SI); segment = X86_SS; break;
    case 3: o.offset = (uint16_t)(BP + DI); segment = X86_SS; break;
    case 4: o.offset = SI; break;
    case 5: o.offset = DI; break;
    case 6:
        if (mod == 0) o.offset = fetch16(c);
        else { o.offset = BP; segment = X86_SS; }
        break;
    default: o.offset = BX; break;
    }
    if (mod == 1) o.offset = (uint16_t)(o.offset + (int8_t)fetch8(c));
    else if (mod == 2) o.offset = (uint16_t)(o.offset + fetch16(c));
    o.segment = c->s[override >= 0 ? override : segment];
    return o;
}

static uint8_t reg8(const X86Cpu *c, int n) {
    return (uint8_t)(n & 4 ? c->r[n & 3] >> 8 : c->r[n & 3]);
}

static void set_reg8(X86Cpu *c, int n, uint8_t v) {
    uint16_t *r = &c->r[n & 3];
    *r = (uint16_t)(n & 4 ? (*r & 0xFF) | v << 8 : (*r & 0xFF00) | v);
}

static unsigned get(const X86Cpu *c, const Operand *o, bool wide) {
    if (o->reg) return wide ? c->r[o->rm] : reg8(c, o->rm);
    return wide ? x86_read16(c, o->segment, o->offset) : x86_read8(c, o->segment, o->offset);
}

static void put(X86Cpu *c, const Operand *o, unsigned v, bool wide) {
    if (o->reg) {
        if (wide) c->r[o->rm] = (uint16_t)v;
        else set_reg8(c, o->rm, (uint8_t)v);
    } else if (wide) x86_write16(c, o->segment, o->offset, (uint16_t)v);
    else x86_write8(c, o->segment, o->offset, (uint8_t)v);
}

static unsigned get_reg(const X86Cpu *c, int n, bool wide) {
    return wide ? c->r[n] : reg8(c, n);
}

static void put_reg(X86Cpu *c, int n, unsigned v, bool wide) {
    if (wide) c->r[n] = (uint16_t)v;
    else set_reg8(c, n, (uint8_t)v);
}

static bool condition(const X86Cpu *c, int n) {
    bool cf = c->flags & X86_CF, zf = c->flags & X86_ZF;
    bool sf = c->flags & X86_SF, of = c->flags & X86_OF, on;
    switch (n >> 1) {
    case 0: on = of; break;
    case 1: on = cf; break;
    case 2: on = zf; break;
    case 3: on = cf || zf; break;
    case 4: on = sf; break;
    case 5: on = (c->flags & X86_PF) != 0; break;
    case 6: on = sf != of; break;
    default: on = zf || sf != of; break;
    }
    return on != (n & 1);
}

void x86_interrupt(X86Cpu *c, uint8_t number) {
    push(c, (uint16_t)(c->flags | 0xF002));
    push(c, c->s[X86_CS]);
    push(c, c->ip);
    c->flags &= (uint16_t)~(X86_IF | X86_TF);
    c->ip = x86_read16(c, 0, (uint16_t)(number * 4));
    c->s[X86_CS] = x86_read16(c, 0, (uint16_t)(number * 4 + 2));
    c->halted = false;
}

void x86_iret(X86Cpu *c, uint16_t keep) {
    c->ip = pop(c);
    c->s[X86_CS] = pop(c);
    uint16_t f = pop(c);
    c->flags = (uint16_t)((f & ~keep) | (c->flags & keep));
}

enum { NO_REPEAT, WHILE_EQUAL, WHILE_DIFFERENT };

static void string_op(X86Cpu *c, uint8_t op, int repeat, int override) {
    bool wide = op & 1;
    uint16_t step = (uint16_t)(wide ? 2 : 1);
    if (c->flags & X86_DF) step = (uint16_t)-step;
    uint16_t from = c->s[override >= 0 ? override : X86_DS];
    Operand src = { .segment = from }, dst = { .segment = c->s[X86_ES] };
    if (repeat && !CX) return;
    for (;;) {
        src.offset = SI;
        dst.offset = DI;
        bool compare = false;
        switch (op & 0xFE) {
        case 0x6C:
            put(c, &dst, c->in ? c->in(c, DX) : 0xFF, false);
            DI += step;
            break;
        case 0x6E:
            if (c->out) c->out(c, DX, (uint8_t)get(c, &src, false));
            SI += step;
            break;
        case 0xA4: put(c, &dst, get(c, &src, wide), wide); SI += step; DI += step; break;
        case 0xA6:
            alu(c, 7, get(c, &src, wide), get(c, &dst, wide), wide);
            SI += step; DI += step; compare = true;
            break;
        case 0xAA: put(c, &dst, get_reg(c, 0, wide), wide); DI += step; break;
        case 0xAC: put_reg(c, 0, get(c, &src, wide), wide); SI += step; break;
        default:
            alu(c, 7, get_reg(c, 0, wide), get(c, &dst, wide), wide);
            DI += step; compare = true;
            break;
        }
        if (!repeat || !--CX) return;
        if (compare && ((c->flags & X86_ZF) != 0) != (repeat == WHILE_EQUAL)) return;
    }
}

static void multiply_divide(X86Cpu *c, const Operand *o, bool wide, uint16_t start) {
    unsigned v = get(c, o, wide);
    switch (o->field) {
    case 0: case 1:
        alu(c, 4, v, wide ? fetch16(c) : fetch8(c), wide);
        return;
    case 2: put(c, o, ~v, wide); return;
    case 3: put(c, o, alu(c, 5, 0, v, wide), wide); return;
    case 4: case 5: {
        bool big;
        if (wide) {
            uint32_t r = o->field == 4 ? (uint32_t)AX * v
                                       : (uint32_t)((int32_t)(int16_t)AX * (int16_t)v);
            AX = (uint16_t)r;
            DX = (uint16_t)(r >> 16);
            big = o->field == 4 ? DX != 0 : (int32_t)r != (int16_t)r;
        } else {
            uint16_t r = (uint16_t)(o->field == 4 ? (AX & 0xFF) * v
                                                  : (unsigned)((int8_t)AX * (int8_t)v));
            AX = r;
            big = o->field == 4 ? r > 0xFF : (int16_t)r != (int8_t)r;
        }
        flag(c, X86_CF, big);
        flag(c, X86_OF, big);
        return;
    }
    default: break;
    }
    /* Divisions. An impossible one is interrupt 0 with the address of the
     * instruction itself on the stack, as from the 80286 on. */
    if (wide) {
        uint32_t n = (uint32_t)DX << 16 | AX;
        if (o->field == 6) {
            if (v && n / v <= 0xFFFF) { AX = (uint16_t)(n / v); DX = (uint16_t)(n % v); return; }
        } else if (v) {
            int64_t q = (int64_t)(int32_t)n / (int16_t)v;
            if (q >= -32768 && q <= 32767) {
                DX = (uint16_t)((int64_t)(int32_t)n % (int16_t)v);
                AX = (uint16_t)q;
                return;
            }
        }
    } else if (o->field == 6) {
        if (v && AX / v <= 0xFF) { AX = (uint16_t)((AX % v) << 8 | AX / v); return; }
    } else if (v) {
        int q = (int16_t)AX / (int8_t)v;
        if (q >= -128 && q <= 127) {
            AX = (uint16_t)(((int16_t)AX % (int8_t)v & 0xFF) << 8 | (q & 0xFF));
            return;
        }
    }
    c->ip = start;
    x86_interrupt(c, 0);
}

static void step(X86Cpu *c) {
    uint16_t start = c->ip;
    int override = -1, repeat = NO_REPEAT;
    uint8_t op;
    for (;;) {
        op = fetch8(c);
        if ((op & 0xE7) == 0x26) override = op >> 3 & 3;
        else if (op == 0xF2) repeat = WHILE_DIFFERENT;
        else if (op == 0xF3) repeat = WHILE_EQUAL;
        else if (op != 0xF0) break;
        if ((uint16_t)(c->ip - start) > 14) { c->fault = true; return; }
    }
    bool wide = op & 1;
    Operand o;
    unsigned v;
    if (op < 0x40 && (op & 7) < 6) {
        int which = op >> 3;
        if ((op & 7) < 4) {
            o = modrm(c, override);
            unsigned a = get(c, &o, wide), b = get_reg(c, o.field, wide);
            if (op & 2) {
                v = alu(c, which, b, a, wide);
                if (which != 7) put_reg(c, o.field, v, wide);
            } else {
                v = alu(c, which, a, b, wide);
                if (which != 7) put(c, &o, v, wide);
            }
        } else {
            v = alu(c, which, get_reg(c, 0, wide), wide ? fetch16(c) : fetch8(c), wide);
            if (which != 7) put_reg(c, 0, v, wide);
        }
        return;
    }
    switch (op) {
    case 0x06: case 0x0E: case 0x16: case 0x1E: push(c, c->s[op >> 3]); break;
    case 0x07: case 0x17: case 0x1F: c->s[op >> 3] = pop(c); break;
    case 0x27: case 0x2F: { /* daa, das */
        uint8_t al = (uint8_t)AX;
        bool cf = c->flags & X86_CF, sub = op == 0x2F;
        uint8_t r = al;
        bool low = (al & 15) > 9 || (c->flags & X86_AF);
        if (low) r = (uint8_t)(sub ? r - 6 : r + 6);
        bool high = al > 0x99 || cf;
        if (high) r = (uint8_t)(sub ? r - 0x60 : r + 0x60);
        else if (sub && low && al < 6) high = true;
        set_reg8(c, 0, r);
        flag(c, X86_AF, low);
        flag(c, X86_CF, high);
        set_szp(c, r, false);
        break;
    }
    case 0x37: case 0x3F: { /* aaa, aas */
        bool adjust = (AX & 15) > 9 || (c->flags & X86_AF);
        if (adjust) AX = (uint16_t)(op == 0x37 ? AX + 0x106 : AX - 0x106);
        flag(c, X86_AF, adjust);
        flag(c, X86_CF, adjust);
        AX &= 0xFF0F;
        break;
    }
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
    case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F:
        c->r[op & 7] = (uint16_t)inc_dec(c, c->r[op & 7], op & 8, true);
        break;
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
        push(c, c->r[op & 7]);
        break;
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:
        v = pop(c);
        c->r[op & 7] = (uint16_t)v;
        break;
    case 0x60: {
        uint16_t sp = SP;
        for (int i = 0; i < 8; i++) push(c, i == X86_SP ? sp : c->r[i]);
        break;
    }
    case 0x61:
        for (int i = 7; i >= 0; i--) {
            v = pop(c);
            if (i != X86_SP) c->r[i] = (uint16_t)v;
        }
        break;
    case 0x62: { /* bound */
        o = modrm(c, override);
        int16_t at = (int16_t)c->r[o.field];
        if (at < (int16_t)x86_read16(c, o.segment, o.offset) ||
            at > (int16_t)x86_read16(c, o.segment, (uint16_t)(o.offset + 2))) {
            c->ip = start;
            x86_interrupt(c, 5);
        }
        break;
    }
    case 0x68: push(c, fetch16(c)); break;
    case 0x6A: push(c, (uint16_t)(int8_t)fetch8(c)); break;
    case 0x69: case 0x6B: {
        o = modrm(c, override);
        int32_t a = (int16_t)get(c, &o, true);
        int32_t r = a * (op == 0x69 ? (int16_t)fetch16(c) : (int8_t)fetch8(c));
        c->r[o.field] = (uint16_t)r;
        flag(c, X86_CF, r != (int16_t)r);
        flag(c, X86_OF, r != (int16_t)r);
        break;
    }
    case 0x6C: case 0x6E: case 0xA4: case 0xA5: case 0xA6: case 0xA7:
    case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
        string_op(c, op, repeat, override);
        break;
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
        int8_t to = (int8_t)fetch8(c);
        if (condition(c, op & 15)) c->ip = (uint16_t)(c->ip + to);
        break;
    }
    case 0x80: case 0x81: case 0x82: case 0x83: {
        o = modrm(c, override);
        unsigned a = get(c, &o, wide);
        unsigned b = op == 0x81 ? fetch16(c) : op == 0x83 ? (uint16_t)(int8_t)fetch8(c) : fetch8(c);
        v = alu(c, o.field, a, b, wide);
        if (o.field != 7) put(c, &o, v, wide);
        break;
    }
    case 0x84: case 0x85:
        o = modrm(c, override);
        alu(c, 4, get(c, &o, wide), get_reg(c, o.field, wide), wide);
        break;
    case 0x86: case 0x87:
        o = modrm(c, override);
        v = get(c, &o, wide);
        put(c, &o, get_reg(c, o.field, wide), wide);
        put_reg(c, o.field, v, wide);
        break;
    case 0x88: case 0x89:
        o = modrm(c, override);
        put(c, &o, get_reg(c, o.field, wide), wide);
        break;
    case 0x8A: case 0x8B:
        o = modrm(c, override);
        put_reg(c, o.field, get(c, &o, wide), wide);
        break;
    case 0x8C:
        o = modrm(c, override);
        put(c, &o, c->s[o.field & 3], true);
        break;
    case 0x8D:
        o = modrm(c, override);
        if (o.reg) c->fault = true;
        else c->r[o.field] = o.offset;
        break;
    case 0x8E:
        o = modrm(c, override);
        c->s[o.field & 3] = (uint16_t)get(c, &o, true);
        break;
    case 0x8F:
        v = pop(c);
        o = modrm(c, override);
        put(c, &o, v, true);
        break;
    case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
        v = c->r[op & 7];
        c->r[op & 7] = AX;
        AX = (uint16_t)v;
        break;
    case 0x98: AX = (uint16_t)(int8_t)AX; break;
    case 0x99: DX = AX & 0x8000 ? 0xFFFF : 0; break;
    case 0x9A: {
        uint16_t ip = fetch16(c), cs = fetch16(c);
        push(c, c->s[X86_CS]);
        push(c, c->ip);
        c->ip = ip;
        c->s[X86_CS] = cs;
        break;
    }
    case 0x9B: break;
    case 0x9C: push(c, (uint16_t)(c->flags | 0xF002)); break;
    case 0x9D: c->flags = pop(c); break;
    case 0x9E: c->flags = (uint16_t)((c->flags & 0xFF00) | (AX >> 8 & 0xD5)); break;
    case 0x9F: set_reg8(c, 4, (uint8_t)((c->flags & 0xD5) | 2)); break;
    case 0xA0: case 0xA1: case 0xA2: case 0xA3:
        o = (Operand){ .segment = c->s[override >= 0 ? override : X86_DS], .offset = fetch16(c) };
        if (op & 2) put(c, &o, get_reg(c, 0, wide), wide);
        else put_reg(c, 0, get(c, &o, wide), wide);
        break;
    case 0xA8: case 0xA9:
        alu(c, 4, get_reg(c, 0, wide), wide ? fetch16(c) : fetch8(c), wide);
        break;
    case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
        set_reg8(c, op & 7, fetch8(c));
        break;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
        c->r[op & 7] = fetch16(c);
        break;
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        o = modrm(c, override);
        unsigned a = get(c, &o, wide);
        unsigned count = op < 0xD0 ? fetch8(c) : op < 0xD2 ? 1 : x86_lo(c, X86_CX);
        put(c, &o, shift(c, o.field, a, count, wide), wide);
        break;
    }
    case 0xC2: case 0xC3:
        v = op == 0xC2 ? fetch16(c) : 0;
        c->ip = pop(c);
        SP = (uint16_t)(SP + v);
        break;
    case 0xC4: case 0xC5:
        o = modrm(c, override);
        if (o.reg) { c->fault = true; break; }
        c->r[o.field] = x86_read16(c, o.segment, o.offset);
        c->s[op == 0xC4 ? X86_ES : X86_DS] = x86_read16(c, o.segment, (uint16_t)(o.offset + 2));
        break;
    case 0xC6: case 0xC7:
        o = modrm(c, override);
        put(c, &o, wide ? fetch16(c) : fetch8(c), wide);
        break;
    case 0xC8: {
        uint16_t size = fetch16(c);
        unsigned level = fetch8(c) & 31;
        push(c, BP);
        uint16_t frame = SP;
        if (level) {
            while (--level) { BP -= 2; push(c, x86_read16(c, c->s[X86_SS], BP)); }
            push(c, frame);
        }
        BP = frame;
        SP = (uint16_t)(SP - size);
        break;
    }
    case 0xC9: SP = BP; BP = pop(c); break;
    case 0xCA: case 0xCB:
        v = op == 0xCA ? fetch16(c) : 0;
        c->ip = pop(c);
        c->s[X86_CS] = pop(c);
        SP = (uint16_t)(SP + v);
        break;
    case 0xCC: x86_interrupt(c, 3); break;
    case 0xCD: x86_interrupt(c, fetch8(c)); break;
    case 0xCE: if (c->flags & X86_OF) x86_interrupt(c, 4); break;
    case 0xCF: x86_iret(c, 0); break;
    case 0xD4: {
        uint8_t base = fetch8(c), al = (uint8_t)AX;
        if (!base) { c->ip = start; x86_interrupt(c, 0); break; }
        AX = (uint16_t)((al / base) << 8 | al % base);
        set_szp(c, AX & 0xFF, false);
        break;
    }
    case 0xD5:
        AX = (uint16_t)((uint8_t)(AX + (AX >> 8) * fetch8(c)));
        set_szp(c, AX, false);
        break;
    case 0xD6: set_reg8(c, 0, c->flags & X86_CF ? 0xFF : 0); break;
    case 0xD7:
        set_reg8(c, 0, x86_read8(c, c->s[override >= 0 ? override : X86_DS],
                                 (uint16_t)(BX + (AX & 0xFF))));
        break;
    case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
        (void)modrm(c, override); /* no coprocessor */
        break;
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: {
        int8_t to = (int8_t)fetch8(c);
        bool zf = c->flags & X86_ZF, take;
        if (op == 0xE3) take = !CX;
        else take = --CX && (op == 0xE2 || zf == (op == 0xE1));
        if (take) c->ip = (uint16_t)(c->ip + to);
        break;
    }
    case 0xE4: case 0xE5: case 0xEC: case 0xED: {
        uint16_t port = op & 8 ? DX : fetch8(c);
        set_reg8(c, 0, c->in ? c->in(c, port) : 0xFF);
        if (wide) set_reg8(c, 4, c->in ? c->in(c, (uint16_t)(port + 1)) : 0xFF);
        break;
    }
    case 0xE6: case 0xE7: case 0xEE: case 0xEF: {
        uint16_t port = op & 8 ? DX : fetch8(c);
        if (!c->out) break;
        c->out(c, port, x86_lo(c, X86_AX));
        if (wide) c->out(c, (uint16_t)(port + 1), x86_hi(c, X86_AX));
        break;
    }
    case 0xE8:
        v = fetch16(c);
        push(c, c->ip);
        c->ip = (uint16_t)(c->ip + v);
        break;
    case 0xE9: v = fetch16(c); c->ip = (uint16_t)(c->ip + v); break;
    case 0xEA: {
        uint16_t ip = fetch16(c);
        c->s[X86_CS] = fetch16(c);
        c->ip = ip;
        break;
    }
    case 0xEB: { int8_t to = (int8_t)fetch8(c); c->ip = (uint16_t)(c->ip + to); break; }
    case 0xF4: c->halted = true; break;
    case 0xF5: c->flags ^= X86_CF; break;
    case 0xF6: case 0xF7:
        o = modrm(c, override);
        multiply_divide(c, &o, wide, start);
        break;
    case 0xF8: case 0xF9: flag(c, X86_CF, op & 1); break;
    case 0xFA: case 0xFB: flag(c, X86_IF, op & 1); break;
    case 0xFC: case 0xFD: flag(c, X86_DF, op & 1); break;
    case 0xFE: case 0xFF:
        o = modrm(c, override);
        if (o.field < 2) {
            put(c, &o, inc_dec(c, get(c, &o, wide), o.field, wide), wide);
            break;
        }
        if (!wide || o.field == 7 || (o.reg && (o.field == 3 || o.field == 5))) {
            c->fault = true;
            break;
        }
        v = get(c, &o, true);
        if (o.field == 6) { push(c, (uint16_t)v); break; }
        if (o.field & 1) { /* far */
            uint16_t cs = x86_read16(c, o.segment, (uint16_t)(o.offset + 2));
            if (o.field == 3) push(c, c->s[X86_CS]);
            if (o.field == 3) push(c, c->ip);
            c->s[X86_CS] = cs;
        } else if (o.field == 2) push(c, c->ip);
        c->ip = (uint16_t)v;
        break;
    default: c->fault = true; break;
    }
    if (c->fault) c->ip = start;
}

void x86_run(X86Cpu *c, uint32_t steps) {
    c->stop = false;
    while (steps-- && !c->halted && !c->fault && !c->stop) {
        if (c->s[X86_CS] == X86_TRAP_SEGMENT && c->trap) c->trap(c, c->ip);
        else step(c);
        c->steps++;
    }
}
