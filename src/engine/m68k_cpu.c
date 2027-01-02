#include "m68k_cpu.h"

#include <string.h>

/* Return address that marks the end of a call. Odd, so never a real one. */
#define RETURN_MARK 0xFFFFFFF1u

void m68k_init(M68kCpu *cpu, uint8_t *mem, uint32_t size) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->mem = mem;
    cpu->size = size;
}

static bool in_range(M68kCpu *cpu, uint32_t at, unsigned bytes) {
    if (at < cpu->size && cpu->size - at >= bytes) return true;
    cpu->fault = true;
    return false;
}

uint32_t m68k_read(M68kCpu *cpu, uint32_t at, unsigned bytes) {
    if (!in_range(cpu, at, bytes)) return 0;
    uint32_t v = 0;
    for (unsigned i = 0; i < bytes; i++) v = v << 8 | cpu->mem[at + i];
    return v;
}

void m68k_write(M68kCpu *cpu, uint32_t at, unsigned bytes, uint32_t value) {
    if (!in_range(cpu, at, bytes)) return;
    for (unsigned i = bytes; i-- > 0; value >>= 8) cpu->mem[at + i] = (uint8_t)value;
}

static uint32_t mask_of(unsigned s) { return s == 1 ? 0xFFu : s == 2 ? 0xFFFFu : 0xFFFFFFFFu; }
static uint32_t sign_of(unsigned s) { return 1u << (s * 8 - 1); }
static uint32_t extend(uint32_t v, unsigned s) {
    if (s == 1) return (uint32_t)(int32_t)(int8_t)v;
    if (s == 2) return (uint32_t)(int32_t)(int16_t)v;
    return v;
}

static uint32_t fetch(M68kCpu *cpu, unsigned bytes) {
    uint32_t v = m68k_read(cpu, cpu->pc, bytes < 2 ? 2 : bytes);
    cpu->pc += bytes < 2 ? 2 : bytes;
    return v & mask_of(bytes);
}

static void push(M68kCpu *cpu, uint32_t v) {
    cpu->a[7] -= 4;
    m68k_write(cpu, cpu->a[7], 4, v);
}

static uint32_t pop(M68kCpu *cpu) {
    uint32_t v = m68k_read(cpu, cpu->a[7], 4);
    cpu->a[7] += 4;
    return v;
}

/* ---- operands -------------------------------------------------------- */

typedef enum { OP_DATA, OP_ADDR, OP_MEM, OP_IMM } OperandKind;
typedef struct { OperandKind kind; uint32_t at; } Operand;

static uint32_t indexed(M68kCpu *cpu, uint32_t base) {
    uint16_t ext = (uint16_t)fetch(cpu, 2);
    if (ext & 0x100) { cpu->fault = true; return 0; } /* 68020 full format */
    unsigned r = ext >> 12 & 7;
    uint32_t index = ext & 0x8000 ? cpu->a[r] : cpu->d[r];
    if (!(ext & 0x800)) index = extend(index, 2);
    return base + (index << (ext >> 9 & 3)) + extend(ext, 1);
}

static Operand operand(M68kCpu *cpu, unsigned mode, unsigned reg, unsigned s) {
    Operand o = { OP_MEM, 0 };
    unsigned step = s == 1 && reg == 7 ? 2 : s;
    switch (mode) {
        case 0: o.kind = OP_DATA; o.at = reg; break;
        case 1: o.kind = OP_ADDR; o.at = reg; break;
        case 2: o.at = cpu->a[reg]; break;
        case 3: o.at = cpu->a[reg]; cpu->a[reg] += step; break;
        case 4: cpu->a[reg] -= step; o.at = cpu->a[reg]; break;
        case 5: { uint32_t base = cpu->a[reg]; o.at = base + extend(fetch(cpu, 2), 2); break; }
        case 6: o.at = indexed(cpu, cpu->a[reg]); break;
        default: {
            uint32_t base = cpu->pc;
            switch (reg) {
                case 0: o.at = extend(fetch(cpu, 2), 2); break;
                case 1: o.at = fetch(cpu, 4); break;
                case 2: o.at = base + extend(fetch(cpu, 2), 2); break;
                case 3: o.at = indexed(cpu, base); break;
                case 4: o.kind = OP_IMM; o.at = fetch(cpu, s); break;
                default: cpu->fault = true; break;
            }
        }
    }
    return o;
}

static uint32_t get(M68kCpu *cpu, Operand o, unsigned s) {
    switch (o.kind) {
        case OP_DATA: return cpu->d[o.at] & mask_of(s);
        case OP_ADDR: return cpu->a[o.at] & mask_of(s);
        case OP_IMM:  return o.at;
        default:      return m68k_read(cpu, o.at, s);
    }
}

static void put(M68kCpu *cpu, Operand o, unsigned s, uint32_t v) {
    switch (o.kind) {
        case OP_DATA: cpu->d[o.at] = (cpu->d[o.at] & ~mask_of(s)) | (v & mask_of(s)); break;
        case OP_ADDR: cpu->a[o.at] = extend(v, s); break;
        case OP_IMM:  cpu->fault = true; break;
        default:      m68k_write(cpu, o.at, s, v); break;
    }
}

/* ---- arithmetic ------------------------------------------------------ */

static uint32_t logic(M68kCpu *cpu, uint32_t v, unsigned s) {
    v &= mask_of(s);
    cpu->n = (v & sign_of(s)) != 0;
    cpu->z = v == 0;
    cpu->v = cpu->c = false;
    return v;
}

static uint32_t add(M68kCpu *cpu, uint32_t a, uint32_t b, unsigned s, bool extended) {
    uint64_t sum = (uint64_t)a + b + (extended && cpu->x ? 1 : 0);
    uint32_t r = (uint32_t)sum & mask_of(s);
    cpu->c = cpu->x = (sum >> (s * 8)) != 0;
    cpu->v = (~(a ^ b) & (a ^ r) & sign_of(s)) != 0;
    cpu->n = (r & sign_of(s)) != 0;
    cpu->z = extended ? cpu->z && r == 0 : r == 0;
    return r;
}

/* a - b */
static uint32_t subtract(M68kCpu *cpu, uint32_t a, uint32_t b, unsigned s, bool extended) {
    uint64_t take = (uint64_t)b + (extended && cpu->x ? 1 : 0);
    uint32_t r = (uint32_t)(a - take) & mask_of(s);
    cpu->c = cpu->x = take > a;
    cpu->v = ((a ^ b) & (a ^ r) & sign_of(s)) != 0;
    cpu->n = (r & sign_of(s)) != 0;
    cpu->z = extended ? cpu->z && r == 0 : r == 0;
    return r;
}

static void compare(M68kCpu *cpu, uint32_t a, uint32_t b, unsigned s) {
    bool x = cpu->x;
    subtract(cpu, a, b, s, false);
    cpu->x = x;
}

static uint32_t decimal(M68kCpu *cpu, uint32_t a, uint32_t b, bool minus) {
    int carry = cpu->x ? 1 : 0;
    int r;
    if (minus) {
        int low = (int)(a & 15) - (int)(b & 15) - carry;
        r = (int)a - (int)b - carry;
        bool borrow = r < 0;
        if (low < 0) r -= 6;
        if (borrow) r -= 0x60;
        cpu->c = cpu->x = borrow || r < 0;
    } else {
        int low = (int)(a & 15) + (int)(b & 15) + carry;
        r = (int)a + (int)b + carry;
        if (low > 9) r += 6;
        cpu->c = cpu->x = r > 0x99;
        if (r > 0x99) r += 0x60;
    }
    r &= 0xFF;
    if (r) cpu->z = false;
    cpu->n = (r & 0x80) != 0;
    return (uint32_t)r;
}

static uint32_t shift(M68kCpu *cpu, uint32_t v, unsigned kind, bool left,
                      unsigned count, unsigned s) {
    uint32_t top = sign_of(s), mask = mask_of(s);
    v &= mask;
    cpu->v = false;
    cpu->c = kind == 2 && cpu->x; /* ROXd by zero copies X */
    while (count-- > 0) {
        bool out = (v & (left ? top : 1u)) != 0;
        uint32_t next = left ? v << 1 & mask : v >> 1;
        switch (kind) {
            case 0: /* arithmetic */
                if (!left) next |= v & top;
                else if ((next ^ v) & top) cpu->v = true;
                cpu->x = out;
                break;
            case 1: cpu->x = out; break;
            case 2:
                if (cpu->x) next |= left ? 1u : top;
                cpu->x = out;
                break;
            default: if (out) next |= left ? 1u : top; break;
        }
        cpu->c = out;
        v = next;
    }
    cpu->n = (v & top) != 0;
    cpu->z = v == 0;
    return v;
}

static bool condition(const M68kCpu *cpu, unsigned cc) {
    bool r;
    switch (cc >> 1) {
        case 0: r = true; break;
        case 1: r = !cpu->c && !cpu->z; break;       /* HI */
        case 2: r = !cpu->c; break;                  /* CC */
        case 3: r = !cpu->z; break;                  /* NE */
        case 4: r = !cpu->v; break;                  /* VC */
        case 5: r = !cpu->n; break;                  /* PL */
        case 6: r = cpu->n == cpu->v; break;         /* GE */
        default: r = cpu->n == cpu->v && !cpu->z;    /* GT */
    }
    return cc & 1 ? !r : r;
}

static uint8_t flags(const M68kCpu *cpu) {
    return (uint8_t)(cpu->x << 4 | cpu->n << 3 | cpu->z << 2 | cpu->v << 1 | cpu->c);
}

static void set_flags(M68kCpu *cpu, uint32_t v) {
    cpu->x = v >> 4 & 1; cpu->n = v >> 3 & 1; cpu->z = v >> 2 & 1;
    cpu->v = v >> 1 & 1; cpu->c = v & 1;
}

/* ---- instruction groups ---------------------------------------------- */

static unsigned size_bits(unsigned op) {
    static const uint8_t bytes[4] = { 1, 2, 4, 0 };
    return bytes[op >> 6 & 3];
}

static void bit_operation(M68kCpu *cpu, unsigned op, uint32_t bit) {
    unsigned mode = op >> 3 & 7, reg = op & 7;
    unsigned s = mode == 0 ? 4 : 1;
    Operand o = operand(cpu, mode, reg, s);
    uint32_t v = get(cpu, o, s), m = 1u << (bit & (s * 8 - 1));
    cpu->z = !(v & m);
    switch (op >> 6 & 3) {
        case 1: put(cpu, o, s, v ^ m); break;
        case 2: put(cpu, o, s, v & ~m); break;
        case 3: put(cpu, o, s, v | m); break;
        default: break;
    }
}

static void group_0(M68kCpu *cpu, unsigned op) {
    unsigned mode = op >> 3 & 7, reg = op & 7, top = op >> 9 & 7;
    if (op & 0x100) {
        if (mode != 1) { bit_operation(cpu, op, cpu->d[top]); return; }
        /* MOVEP */
        uint32_t at = cpu->a[reg] + extend(fetch(cpu, 2), 2);
        unsigned n = op & 0x40 ? 4 : 2;
        if (op & 0x80) {
            for (unsigned i = 0; i < n; i++)
                m68k_write(cpu, at + i * 2, 1, cpu->d[top] >> ((n - 1 - i) * 8));
        } else {
            uint32_t v = 0;
            for (unsigned i = 0; i < n; i++) v = v << 8 | m68k_read(cpu, at + i * 2, 1);
            cpu->d[top] = n == 4 ? v : (cpu->d[top] & 0xFFFF0000u) | v;
        }
        return;
    }
    if (top == 4) { bit_operation(cpu, op, fetch(cpu, 2)); return; }
    unsigned s = size_bits(op);
    if (!s || top == 7) { cpu->fault = true; return; }
    uint32_t imm = fetch(cpu, s);
    if (mode == 7 && reg == 4) { /* to CCR */
        if (s != 1) { cpu->fault = true; return; }
        uint8_t f = flags(cpu);
        if (top == 0) set_flags(cpu, f | imm);
        else if (top == 1) set_flags(cpu, f & imm);
        else if (top == 5) set_flags(cpu, f ^ imm);
        else cpu->fault = true;
        return;
    }
    Operand o = operand(cpu, mode, reg, s);
    uint32_t v = get(cpu, o, s);
    switch (top) {
        case 0: put(cpu, o, s, logic(cpu, v | imm, s)); break;
        case 1: put(cpu, o, s, logic(cpu, v & imm, s)); break;
        case 2: put(cpu, o, s, subtract(cpu, v, imm, s, false)); break;
        case 3: put(cpu, o, s, add(cpu, v, imm, s, false)); break;
        case 5: put(cpu, o, s, logic(cpu, v ^ imm, s)); break;
        default: compare(cpu, v, imm, s); break;
    }
}

static void move(M68kCpu *cpu, unsigned op) {
    unsigned s = op >> 12 == 1 ? 1 : op >> 12 == 3 ? 2 : 4;
    uint32_t v = get(cpu, operand(cpu, op >> 3 & 7, op & 7, s), s);
    unsigned mode = op >> 6 & 7;
    Operand to = operand(cpu, mode, op >> 9 & 7, s);
    if (mode != 1) logic(cpu, v, s);
    put(cpu, to, s, v);
}

static void move_many(M68kCpu *cpu, unsigned op) {
    unsigned s = op & 0x40 ? 4 : 2, mode = op >> 3 & 7, reg = op & 7;
    uint16_t list = (uint16_t)fetch(cpu, 2);
    bool load = (op & 0x400) != 0;
    uint32_t at = mode == 3 || mode == 4 ? cpu->a[reg]
                                         : operand(cpu, mode, reg, s).at;
    for (unsigned i = 0; i < 16; i++) {
        if (!(list >> i & 1)) continue;
        unsigned r = mode == 4 ? 15 - i : i;
        uint32_t *slot = r < 8 ? &cpu->d[r] : &cpu->a[r - 8];
        if (mode == 4) { at -= s; m68k_write(cpu, at, s, *slot); continue; }
        if (load) *slot = extend(m68k_read(cpu, at, s), s);
        else m68k_write(cpu, at, s, *slot);
        at += s;
    }
    if (mode == 3 || mode == 4) cpu->a[reg] = at;
}

static void group_4(M68kCpu *cpu, unsigned op) {
    unsigned mode = op >> 3 & 7, reg = op & 7, top = op >> 9 & 7;
    if ((op & 0x1C0) == 0x1C0) { /* LEA */
        if (mode == 0 && top == 4) { /* EXTB.L */
            cpu->d[reg] = logic(cpu, extend(cpu->d[reg], 1), 4);
            return;
        }
        uint32_t at = operand(cpu, mode, reg, 4).at;
        cpu->a[top] = at;
        return;
    }
    if (op & 0x100) { cpu->fault = true; return; }
    switch (op) {
        case 0x4E71: return;
        case 0x4E75: cpu->pc = pop(cpu); return;
        case 0x4E77: set_flags(cpu, m68k_read(cpu, cpu->a[7], 2)); cpu->a[7] += 2;
                     cpu->pc = pop(cpu); return;
        default: break;
    }
    if ((op & 0xFFF8) == 0x4E50) { /* LINK */
        push(cpu, cpu->a[reg]);
        cpu->a[reg] = cpu->a[7];
        cpu->a[7] += extend(fetch(cpu, 2), 2);
        return;
    }
    if ((op & 0xFFF8) == 0x4E58) { cpu->a[7] = cpu->a[reg]; cpu->a[reg] = pop(cpu); return; }
    if ((op & 0xFF80) == 0x4E80) { /* JSR, JMP */
        uint32_t to = operand(cpu, mode, reg, 4).at;
        if (!(op & 0x40)) push(cpu, cpu->pc);
        cpu->pc = to;
        return;
    }
    if ((op & 0xFFF8) == 0x4840) {
        cpu->d[reg] = logic(cpu, cpu->d[reg] << 16 | cpu->d[reg] >> 16, 4);
        return;
    }
    if ((op & 0xFFC0) == 0x4840) { push(cpu, operand(cpu, mode, reg, 4).at); return; }
    if ((op & 0xFFF8) == 0x4880) {
        cpu->d[reg] = (cpu->d[reg] & 0xFFFF0000u) | logic(cpu, extend(cpu->d[reg], 1), 2);
        return;
    }
    if ((op & 0xFFF8) == 0x48C0) { cpu->d[reg] = logic(cpu, extend(cpu->d[reg], 2), 4); return; }
    if ((op & 0xFB80) == 0x4880) { move_many(cpu, op); return; }
    if ((op & 0xFFC0) == 0x4800) { /* NBCD */
        Operand o = operand(cpu, mode, reg, 1);
        put(cpu, o, 1, decimal(cpu, 0, get(cpu, o, 1), true));
        return;
    }
    if ((op & 0xFFC0) == 0x44C0) { set_flags(cpu, get(cpu, operand(cpu, mode, reg, 2), 2)); return; }
    if ((op & 0xFFC0) == 0x40C0) { put(cpu, operand(cpu, mode, reg, 2), 2, flags(cpu)); return; }
    if ((op & 0xFFC0) == 0x4AC0) { /* TAS */
        Operand o = operand(cpu, mode, reg, 1);
        put(cpu, o, 1, logic(cpu, get(cpu, o, 1), 1) | 0x80);
        return;
    }
    unsigned s = size_bits(op);
    if (!s) { cpu->fault = true; return; }
    if (top > 3 && top != 5) { cpu->fault = true; return; }
    Operand o = operand(cpu, mode, reg, s);
    uint32_t v = top == 1 ? 0 : get(cpu, o, s);
    switch (top) {
        case 0: put(cpu, o, s, subtract(cpu, 0, v, s, true)); break;
        case 1: put(cpu, o, s, logic(cpu, 0, s)); break;
        case 2: put(cpu, o, s, subtract(cpu, 0, v, s, false)); break;
        case 3: put(cpu, o, s, logic(cpu, ~v, s)); break;
        default: logic(cpu, v, s); break; /* TST */
    }
}

static void group_5(M68kCpu *cpu, unsigned op) {
    unsigned mode = op >> 3 & 7, reg = op & 7, s = size_bits(op);
    if (!s) {
        bool yes = condition(cpu, op >> 8 & 15);
        if (mode == 1) { /* DBcc */
            uint32_t base = cpu->pc;
            uint32_t to = base + extend(fetch(cpu, 2), 2);
            if (yes) return;
            uint16_t left = (uint16_t)(cpu->d[reg] - 1);
            cpu->d[reg] = (cpu->d[reg] & 0xFFFF0000u) | left;
            if (left != 0xFFFF) cpu->pc = to;
            return;
        }
        put(cpu, operand(cpu, mode, reg, 1), 1, yes ? 0xFF : 0);
        return;
    }
    uint32_t n = op >> 9 & 7;
    if (!n) n = 8;
    if (mode == 1) { cpu->a[reg] += op & 0x100 ? 0u - n : n; return; }
    Operand o = operand(cpu, mode, reg, s);
    uint32_t v = get(cpu, o, s);
    put(cpu, o, s, op & 0x100 ? subtract(cpu, v, n, s, false) : add(cpu, v, n, s, false));
}

static void branch(M68kCpu *cpu, unsigned op) {
    uint32_t base = cpu->pc, off = extend(op, 1);
    if ((op & 0xFF) == 0) off = extend(fetch(cpu, 2), 2);
    else if ((op & 0xFF) == 0xFF) off = fetch(cpu, 4);
    unsigned cc = op >> 8 & 15;
    if (cc == 1) push(cpu, cpu->pc);
    else if (cc != 0 && !condition(cpu, cc)) return;
    cpu->pc = base + off;
}

static void divide(M68kCpu *cpu, unsigned reg, uint32_t by, bool is_signed) {
    uint32_t n = cpu->d[reg];
    cpu->c = false;
    if (!by) { cpu->fault = true; return; }
    if (is_signed) {
        int64_t d = (int16_t)by, q = (int32_t)n / d, r = (int32_t)n % d;
        if (q < -32768 || q > 32767) { cpu->v = true; return; }
        logic(cpu, (uint32_t)q, 2);
        cpu->d[reg] = (uint32_t)r << 16 | ((uint32_t)q & 0xFFFF);
    } else {
        uint32_t q = n / by;
        if (q > 0xFFFF) { cpu->v = true; return; }
        logic(cpu, q, 2);
        cpu->d[reg] = n % by << 16 | q;
    }
}

/* ADDX, SUBX, ABCD and SBCD between registers or with predecrement. */
static void extended_pair(M68kCpu *cpu, unsigned op, unsigned s, int kind) {
    unsigned mode = op & 8 ? 4 : 0;
    Operand from = operand(cpu, mode, op & 7, s);
    uint32_t b = get(cpu, from, s);
    Operand to = operand(cpu, mode, op >> 9 & 7, s);
    uint32_t a = get(cpu, to, s);
    uint32_t r = kind == 0 ? add(cpu, a, b, s, true)
               : kind == 1 ? subtract(cpu, a, b, s, true)
               : decimal(cpu, a, b, kind == 3);
    put(cpu, to, s, r);
}

/* Groups 8, 9, B, C and D: one data register and one operand. */
static void two_operand(M68kCpu *cpu, unsigned op) {
    unsigned group = op >> 12, mode = op >> 3 & 7, reg = op & 7, top = op >> 9 & 7;
    unsigned s = size_bits(op);
    bool to_memory = (op & 0x100) != 0;
    Operand d = { OP_DATA, top };

    if (!s) {
        if (group == 8 || group == 0xC) {
            uint32_t v = get(cpu, operand(cpu, mode, reg, 2), 2);
            if (group == 8) { divide(cpu, top, v, to_memory); return; }
            uint32_t n = cpu->d[top];
            cpu->d[top] = logic(cpu, to_memory
                ? (uint32_t)((int32_t)(int16_t)n * (int32_t)(int16_t)v)
                : (n & 0xFFFF) * v, 4);
            return;
        }
        /* ADDA, SUBA, CMPA */
        s = to_memory ? 4 : 2;
        uint32_t v = extend(get(cpu, operand(cpu, mode, reg, s), s), s);
        if (group == 9) cpu->a[top] -= v;
        else if (group == 0xD) cpu->a[top] += v;
        else compare(cpu, cpu->a[top], v, 4);
        return;
    }
    if (to_memory && mode <= 1) {
        if (group == 9) { extended_pair(cpu, op, s, 1); return; }
        if (group == 0xD) { extended_pair(cpu, op, s, 0); return; }
        if (group == 0xB && mode == 1) { /* CMPM */
            uint32_t b = get(cpu, operand(cpu, 3, reg, s), s);
            uint32_t a = get(cpu, operand(cpu, 3, top, s), s);
            compare(cpu, a, b, s);
            return;
        }
        if (group == 0xC && (op & 0xC0) != 0) { /* EXG */
            unsigned how = op >> 3 & 31;
            uint32_t *l = how == 9 ? &cpu->a[top] : &cpu->d[top];
            uint32_t *r = how == 8 ? &cpu->d[reg] : &cpu->a[reg];
            uint32_t t = *l; *l = *r; *r = t;
            return;
        }
        if (group == 8 || group == 0xC) {
            if (s != 1) { cpu->fault = true; return; }
            extended_pair(cpu, op, 1, group == 8 ? 3 : 2);
            return;
        }
    }
    Operand o = operand(cpu, mode, reg, s);
    uint32_t v = get(cpu, o, s), n = get(cpu, d, s), r;
    if (group == 0xB && !to_memory) { compare(cpu, n, v, s); return; }
    uint32_t a = to_memory ? v : n, b = to_memory ? n : v;
    switch (group) {
        case 8:   r = logic(cpu, a | b, s); break;
        case 9:   r = subtract(cpu, a, b, s, false); break;
        case 0xB: r = logic(cpu, a ^ b, s); break;
        case 0xC: r = logic(cpu, a & b, s); break;
        default:  r = add(cpu, a, b, s, false); break;
    }
    put(cpu, to_memory ? o : d, s, r);
}

static void group_e(M68kCpu *cpu, unsigned op) {
    unsigned s = size_bits(op), reg = op & 7, n = op >> 9 & 7;
    bool left = (op & 0x100) != 0;
    if (!s) {
        if (op & 0x800) { cpu->fault = true; return; } /* 68020 bit fields */
        Operand o = operand(cpu, op >> 3 & 7, reg, 2);
        put(cpu, o, 2, shift(cpu, get(cpu, o, 2), n & 3, left, 1, 2));
        return;
    }
    unsigned count = op & 0x20 ? cpu->d[n] & 63 : n ? n : 8;
    Operand o = { OP_DATA, reg };
    put(cpu, o, s, shift(cpu, cpu->d[reg], op >> 3 & 3, left, count, s));
}

static void step(M68kCpu *cpu) {
    unsigned op = fetch(cpu, 2);
    switch (op >> 12) {
        case 0x0: group_0(cpu, op); break;
        case 0x1: case 0x2: case 0x3: move(cpu, op); break;
        case 0x4: group_4(cpu, op); break;
        case 0x5: group_5(cpu, op); break;
        case 0x6: branch(cpu, op); break;
        case 0x7:
            if (op & 0x100) cpu->fault = true;
            else cpu->d[op >> 9 & 7] = logic(cpu, extend(op, 1), 4);
            break;
        case 0x8: case 0x9: case 0xB: case 0xC: case 0xD: two_operand(cpu, op); break;
        case 0xE: group_e(cpu, op); break;
        default: cpu->fault = true; break;
    }
}

bool m68k_call(M68kCpu *cpu, uint32_t pc, uint32_t stop_at,
               uint64_t max_instructions) {
    cpu->fault = false;
    push(cpu, RETURN_MARK);
    cpu->pc = pc;
    for (uint64_t i = 0; i < max_instructions && !cpu->fault; i++) {
        uint32_t at = cpu->pc;
        if (at >= cpu->hook_lo && at < cpu->hook_hi) {
            if (!cpu->hook || !cpu->hook(cpu, at, cpu->user)) cpu->fault = true;
            else cpu->pc = pop(cpu);
        } else if (at & 1) {
            cpu->fault = true;
        } else {
            step(cpu);
        }
        cpu->executed++;
        if (cpu->fault) { cpu->fault_pc = at; return false; }
        if (cpu->pc == RETURN_MARK || (stop_at && cpu->pc == stop_at)) return true;
    }
    cpu->fault_pc = cpu->pc;
    return false;
}
