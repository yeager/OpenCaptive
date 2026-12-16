#ifndef CAPTIVE_GM_TRANSLATE_H
#define CAPTIVE_GM_TRANSLATE_H

#include <stdint.h>

/*
 * Captive DOS level generation: GM.EXE, and its cell-code translator.
 *
 * MAJOR RE RESULT (see docs/CAPTIVE_DOS_DUNGEON_RE.md, "GM.EXE" section):
 * CAPPO.EXE is only the front-end/menu.  The actual dungeon LEVEL is generated
 * by a child program, GM.EXE, which CAPPO launches via INT 21h AH=4Bh (EXEC)
 * from its level-setup path (0xC9D9 -> 0x0DBC).  GM.EXE receives the mission
 * parameters at fixed low memory (0000:04F4..04FA), generates a 64x32 base map
 * in its own work segment, then copies the result back into CAPPO's DGROUP.
 * This is why CAPPO alone never produced a level: with EXEC stubbed, GM.EXE
 * never ran.  GM.EXE is real game data (ships in the Captive DOS tree); nothing
 * here is synthetic.
 *
 * GM.EXE's generation pipeline (GM_UNP.EXE offsets, verified by emulation):
 *   - 0x2F2  seed/init from the mission parameter,
 *   - 0xEE   the 2048-cell generate+translate loop, and
 *   - 0x129  the per-cell CODE TRANSLATOR transcribed below.
 * The translator maps GM's internal/source cell codes (as produced by the
 * core placement machine at 0x1F00 and read by 0xEE) to the final display/tile
 * codes written into the map.  This function is a byte-for-byte transcription
 * of GM_UNP.EXE 0x129..0x2F1 -- every constant and branch is copied from the
 * original code, not invented.
 *
 * Inputs mirror the original registers at the call site (0xEE, 0x103):
 *   src  = dl : the source cell code (bit 7 is a marker preserved into bit 7
 *              of the result via the 0x80 flag at DS:0x351C).
 *   aux  = dh : an auxiliary byte used by the door (0x22), 0x2C and 0x15 cases.
 *   ax        : a 16-bit selector; the values 0x0000, 0xFFFF and 0xFFFD force
 *              an empty (0) result for most codes (GM 0x169/0x17D/0x185).
 */
uint8_t captive_gm_translate_cell(uint8_t src, uint8_t aux, uint16_t ax);

/* Conservative Captive dungeon-step classifier for GM output.
 *
 * This follows the state-3 branch of CAPPO CS:6284 used by the party step path
 * at CS:7DB5. It is not the holomap draw threshold. A high marker bit is
 * rejected by the caller at CS:7DC0; 0x20 and 0x60 are direct clear cells, and
 * 0x1E returns a nonnegative special status. Explicit negative statuses and
 * position-list-dependent codes are kept blocked. The latter remains
 * conservative until its runtime list semantics are ported. */
static inline int captive_gm_cell_is_blocked(uint8_t code) {
    uint8_t feature = (uint8_t)(code & 0x7Eu);
    uint8_t value = (uint8_t)(code & 0x7Fu);
    if ((code & 0x80u) != 0u)
        return 1;

    if (feature == 0x20u || feature == 0x60u || feature == 0x1Eu)
        return 0;

    if (value >= 0x40u && value <= 0x5Fu)
        return 1;

    /* The observed post-LAND iris blocker is raw 0x44. CAPPO's state-3
     * movement branch returns a negative status throughout 0x40..0x4F. */
    if (value >= 0x40u && value <= 0x4Fu)
        return 1;

    if (value == 0x3Au || feature == 0x2Au || feature == 0x2Cu || feature == 0x2Eu ||
        feature == 0x26u || feature == 0x1Cu || feature == 0x3Cu ||
        value == 0x30u || value <= 0x1Bu)
        return 1;

    return 0;
}

/* CAPPO CS:6284 compares 0x38/0x39 with the low bit of the step
 * direction before its other cell checks. Cardinal directions alternate
 * between the two axes. Marked cells retain the usual blocked result. */
static inline int captive_gm_cell_blocks_step(uint8_t code, int dx, int dy) {
    if ((code & 0x80u) == 0u && (code == 0x38u || code == 0x39u)) {
        int east_west = dx != 0 && dy == 0;
        return code == (east_west ? 0x39u : 0x38u);
    }
    return captive_gm_cell_is_blocked(code);
}

/* CAPPO CS:6284 searches four position records for these cell codes.
 * The 0x1B and 0x50..0x5F cases use different record lists. The caller
 * supplies the selected list in search order and the destination position
 * as y:x. A matching record with state 0 or 1 returns a negative status.
 * The 0x1B branch also returns a negative status when no record matches.
 * The separate high-bit gate remains the caller's responsibility. */
typedef struct {
    uint16_t position;
    uint8_t state;
} CaptiveStepRecord;

static inline int captive_step_record_blocks(
    uint8_t code, uint16_t position, const CaptiveStepRecord records[4]) {
    uint8_t value = (uint8_t)(code & 0x7Fu);
    if (!records || (value != 0x1Bu && (value < 0x50u || value > 0x5Fu)))
        return 0;
    for (unsigned i = 0; i < 4u; ++i)
        if (records[i].position == position)
            return records[i].state <= 1u;
    return value == 0x1Bu;
}

#endif /* CAPTIVE_GM_TRANSLATE_H */
