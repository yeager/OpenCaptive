# Native port of GM.EXE (Captive DOS level generator) — plan

GM.EXE is the child program CAPPO.EXE execs (INT 21h AH=4Bh) to generate each
Captive dungeon level (see `CAPTIVE_DOS_DUNGEON_RE.md`).  Its generation is fully
DETERMINISTIC per mission parameter (fixed seeds 0x8882/0x8881, no entropy), so a
native C transcription can be verified byte-for-byte against the real GM.EXE for
every mission.  This document is the roadmap for that port.

## Verification oracle

`opencaptive-re/gm_oracle.py` runs the real (LZEXE-unpacked) GM_UNP.EXE headless
for a mission param and snapshots its work segment (absolute segment 0x2CF, 0x6AAC
bytes) at labelled breakpoints, with SHA fingerprints:

| label          | breakpoint | meaning                                   |
|----------------|-----------|-------------------------------------------|
| pre_seed       | 0x2F2     | after image load + pointer-table setup    |
| post_seed      | 0x3B1     | after the 0x2F2 seed/init                  |
| pre_generate   | 0xB9      | after the whole pass chain (0x3B1..0x45F) |
| post_generate  | 0x128     | after the 0xEE generate+translate loop    |

The native port must reproduce each snapshot exactly.  Each transcribed pass is
landed only once its post-state SHA matches the oracle for several mission params.

IMPORTANT: the work segment 0x2CF OVERLAPS GM's own loaded image, so at `pre_seed`
it already holds ~1459 non-zero bytes = BAKED CONSTANT TABLES from GM.EXE that the
passes read.  These tables are real game data and are extracted from GM_UNP.EXE's
image (offsets within the 0x2CF paragraph) into C `const` arrays — not invented.

## Memory model (work segment 0x2CF)

- input map:   words at 0x0038.. (2048 words, read by 0xEE at si+0x38)
- parallel arrays at si+0x1048, si+0x2058 (aux/flags used by 0xEE and 0x129)
- output map:  bytes at 0x5A68 (2048 = 64x32, di=word[0x3578]) — the level
- pointer table 0x357E..0x3594 -> buffer offsets 0x3DE2..0x6288 (set at entry)
- mission param at word[0x3078]=ax; word[0x307C]=bx; word[0x33E0]=cx; word[0x33DE]=dx
- seed constants written by 0x2F2: [0x3588]=0x1000,0xFF8,0x8882,0x8881;
  [0x358C]=0x800,0x7F8,0x8882,0x8881; and 0x353C=0xC7,0x3540=7,0x3542=4,0x3398=0x3F

## Generation pipeline (transcribe in order; verify each against the oracle)

Seed:
- `0x2F2`  seed/init from mission param (buffer clears + constant seeds) [DONE-DOC]

Pass chain (called from 0x3B1..0x45F, in order):
- 0x14C9, 0x45F, 0x526, 0x5D4        (early setup)
- 0x1CB5 (di=0x38, si=0x1048)         map-array pass
- 0x1617, 0xD12
- 0x2589, 0x26BE, 0x28B2, 0x29F6, 0x28B2, 0x2888, 0x164C, 0x2940
- 0x1314, 0xE12, 0x1736, 0x1806, 0x2A9D, 0x2ABC, 0xA2A  [0xE12..0xA2A LANDED, byte-exact]
- 0x2595, 0x9C3, 0x967, 0xF61  [LANDED, byte-exact]
- 0x2284, 0x22BA, 0x22EB, 0x2310, 0x2400, 0x242E
- 0x2595, 0x157E, 0x13E3, 0x237F, 0x23B4, 0x1460  [LANDED, byte-exact — PASS CHAIN COMPLETE]
- core placement state machine `0x1F00`+ (writers 0x1F2B/0x05E7/0x26B5;
  placers 0x1F95/0x1F8D/0x24A9/0x2055/0x1FB6/0x1FA6) — fills the input map

Generate:
- `0xEE`   2048-cell loop: per cell calls the translator `0x129` -> output map [DONE]

## Map-writing passes (which passes build the visible dungeon)

The 0xEE driver translates the cell-type map at work[0x1048] (gated by the selector
map at work[0x38], with aux at work[0x2058]) into the output map at 0x5A68.  A write
trace (opencaptive-re/whichpass.py) shows which passes touch those map regions:

- work[0x38] (selector):   0x5D4 [done], and many of the 0x1048 passes also update it.
- work[0x1048] (cell type): 0xD12, 0x26BE, 0x28B2, 0x29F6, 0x2940, 0xE12, 0x1736,
  0x1806, 0x2A9D, 0x2ABC, 0xA2A, 0x2595, 0x9C3, 0x967, 0xF61, 0x22BA, 0x22EB, 0x157E,
  0x1F00.
- work[0x2058] (aux):       0x26BE.

The remaining pass-chain routines (0x1CB5, 0x1617, 0x2589, 0x2888, 0x164C, 0x1314,
0x2284, 0x2310, 0x2400, 0x242E, 0x13E3, 0x237F, 0x23B4, 0x1460) build the supporting
data structures (region graph, connection lists, work buffers) the map passes read,
and must still be transcribed in order because the pipeline is stateful.

## Landed so far

- `src/data/captive_gm_translate.c` — the `0x129` per-cell code translator,
  verified against the full 256-entry GM.EXE ground truth (`test_captive_gm_translate`).
- `opencaptive-re/gm_oracle.py` — the byte-exact verification oracle.
- `src/data/captive_gm_generator.c` (`test_captive_gm_generator`), all oracle-verified:
  - `captive_gm_init` — baked-table loader (0x6D16/0x6D20/0x6D2E/0x6D36/0x6D3E).
  - `captive_gm_entry_setup` + `captive_gm_seed` — entry pointer table, mission
    params, seed constants (GM 0x08..0x3B0).
  - `captive_gm_rng_next` / `captive_gm_rng_pos` — the generation RNG (0x1C6E/0x1C97).
  - `captive_gm_pass_14c9` — room/cell selector.
  - `captive_gm_pass_45f` — the 16-cell room grid (region growing) + helpers.
  - `captive_gm_pass_526` — region-connection vectors + entry cell.
  - `captive_gm_pass_5d4` — the full 2048-word input map (selector map at 0x38).

## Status: generator COMPLETE (byte-exact end-to-end, 2026-08-20)

The entire GM.EXE generator is transcribed and verified byte-identical to the real
GM.EXE for missions 1/2/3, from seed through the whole pass chain (0x3B1..0x45E) to the
0xEE translate driver.  `captive_gm_run(w, mission)` runs it all; the finished 64x32
output map is at `work[CAPTIVE_GM_OUTPUT_MAP]` (0x5A68).  `captive_gm_build_level()`
converts it into a `DungeonLevel`.  Tests: `test_pass_*`, `test_pass_group_242e`,
`test_pass_group_1460`, `test_full_pipeline_output`, `test_build_level_from_generator`.

## Native engine entry placement

Pass 0x526's selected boundary column (`word[0x20]`) is the GM walk origin.
Pass 0xD12 starts its placement walk at `(word[0x20], 0)`. The older
boundary-based constructor opens that tile for compatibility. GM output conversion
also follows the common state-3 cell-step outcomes decoded from CAPPO at
`CS:6284`, preserves the unmarked `0x10..13` output door codes as native doors,
and keeps position-list-dependent codes blocked until their records are
available. The native LAND path uses the separate landing marker described
below and preserves the party position through save/load.

The boundary walk origin and the CAPPO landing position are separate.
`captive_gm_build_level_with_landing` reads GM's landing marker words
`306C/306E` and verifies the corresponding translated cell and source type.
The native LAND path now uses this position. Local CAPPO runs for Mission 0001
points 1 and 43 matched all 2,048 low-seven-bit map cells and the GM landing
coordinates. Both checkpoints faced south. Point 43's entry and entity import
are covered by native tests. The native UI also admits point 43 and allows
movement and saving there. Its iris is rendered locked and reports that its
sequence is unverified when clicked. The complete playable flow through that
iris remains open. `--captive-route-43-check` exercises native navigation,
landing, entity import and a movement step for this route.

The iris state machine accepts an explicit four-corner permutation and
stores partial progress in the existing cell type. Tests cover all 24
permutations and saving midway through the first-base sequence. The UI still
uses the documented first-base sequence only. Other iris codes require
independent verification before enabling them.
The input gate also checks mission 1, route 1 and the verified iris position
at (22,21), so matching generator parameters alone cannot unlock another iris.

Run `python3 tools/audit_captive_landings.py GAME_EXECUTABLE LOCAL_DATA_DIR`
to exercise all 150 Mission 0001 route indices. The audit exits nonzero while
any marked route fails. Add `--check-setup` to require the live setup walk
where a setup waypoint is generated. This enables simulation ticks during the
walk and separates an unreachable setup waypoint from a successful landing.
The audit reports verified live walks independently.
Use `--explain-setup` to include counts of distinct raw cell codes bordering
each reachable region when no setup path exists. This also enables the live
setup check. Counts describe the boundary and do not establish which cells
can be opened or traversed in CAPPO. Keep audit output local.

The local run with `--check-saves --check-setup` passed point 1. Points
43, 60, 108, 124 and 128 had unreachable setup waypoints. Points 68, 88 and
140 had no immediate passage, and point 136 led to a dead end on its first
step. The other 140 points had no landing marker. All ten landed points
passed save/load. Only point 1 verified a live setup walk.

This checks native reachability and movement. It does not establish original
CAPPO parity for the additional routes.

Add `--check-saves` to verify save/load for each successfully landed point,
including isolated checkpoints. The audit uses and removes a dedicated
temporary directory. A missing save verification fails the corresponding
route. The summary reports save results independently of movement results.

Landing exit validation recognizes adjacent ordinary doors that can be opened
after turning. The absence of an immediate passage no longer rejects the
generated map. For two Mission 0001 routes, local emulation of GM.EXE produced
the same map and landing coordinates as the native generator, including the
blocked neighbors. LAND and save/load now work there. The movement audit still
reports the absence of an immediate passage. A strict CAPPO run for one route
resolved the route without authenticating a dungeon handoff.
The route checker also queries the ordinary door-opening gate when no step
succeeds. Neither point 68 nor point 88 has an adjacent openable door in the
native run. This does not establish how CAPPO handles these landing states.

For a map-only comparison, install the optional Python `unicorn` package and
run the following with a local GM executable and four handoff words.

```sh
python3 tools/verify_captive_gm_map.py LOCAL_GM_EXE BUILD_DIR/captive_gm_map_fingerprint AX BX CX DX
```

The verifier accepts both LZEXE-packed and unpacked MZ GM executables. It checks
the unpacked startup before running the local comparison.

The native route checker can print the handoff words locally when
`OPEN_CAPTIVE_LANDING_PARAMETERS=1` is set. The oracle compares the complete
translated map and landing position in memory. It does not verify subsequent
CAPPO behavior or other generated state. No executable or map bytes are written.

Use `captive_map_dump --compare-gm DUMP DS-hex AX BX CX DX` on a local
post-LAND dump to compare map cells and report both landing positions. The
command exits successfully when all low-seven-bit cells match and reports
full-byte matches separately. It also counts marker bits added and removed
relative to GM's output. These counts describe the supplied checkpoint and
do not establish when the markers changed.

For the original route verifier, set `CAPPO_COMPARE_GM_PARAMS` to four
space-separated GM input words to run the same comparison on the live local
snapshot. `CAPPO_REPORT_RETURN_STATE=1` reports the navigation state and
`CAPPO_COMPACT_POST_LAND=1` keeps ordered-step reports compact. These options
are diagnostic and leave the strict handoff gate in place.

A local Mission 0001 point-1 run with GM inputs `0 0 2 0` matched all 2,048
low-seven-bit cells and 2,019 full bytes. Both landing positions were (23,18).
The ordered scans `4D,48,48` then produced (22,18), (22,19), and (22,20).
The navigation phase remained 1 and the return phase remained 0 at each
checkpoint. This run does not establish a completed dungeon return.
The first-base native route check now replays the corresponding five movement
attempts on a copy of the landed state. It checks the three positions above
and two further blocked attempts at (22,20), preserving the south facing.
This compares movement state through the game-state API, without checking
SDL key translation or iris activation.

## GM spawn-group buffer (selected runtime mapping integrated)

The pointer table entry `word[0x3588]` starts at work offset `0x3FE0`. Seed
initialization writes `0x1000` at that base, `0x0FF8` at `+2`, and the
`0x8882/0x8881` sentinel pair at `+4/+6`. GM's `0xFE2` spawn writer computes
`size = (count + 1) * 8`, subtracts that value from the remaining-capacity word,
then `0x11E1` advances four bytes past the header and follows each
record's encoded length until the negative terminator at `+2`. It writes the input position word and computed size,
emits category-dependent and per-instance data, and terminates the current
append area with `0x8882/0x8881`. The writer therefore creates a packed,
sentinel-terminated structure, not a flat array of fixed eight-byte records.

A local byte-exact generator run for GM inputs `0/0/2/0` left the remaining
capacity as `0x0EF8` and the sentinel at `0x40E4`. Its 16 groups begin at
`0x3FE4` and advance by `0x10`; each has a packed `(x,y)` word at `+0`, an
encoded byte size at `+2`, four bytes at `+4..+7`, and one eight-byte instance
at `+8`. For this run each size is `0x10`, so the size rule is
`(instance_count + 1) * 8`. The verified packed positions, in emitted order,
are `161C, 0B04, 1F2A, 0B00, 1E1A, 1E01, 1202, 143F, 123B, 1D31, 1B11,
0B01, 1D16, 073E, 1838, 0D2B` (hex words, low byte x). The generator output's
candidate byte, species byte, hit-point word, two stat bytes and trailing word
are exposed as raw fields by `captive_gm_spawn_instance_decode`; only their
byte positions and this run's values are established. Their meanings, the
four group header bytes, and translation into CAPPO runtime entities remain
open beyond the supported case below. The bounded decoder validates the
capacity, sentinel, group sizes and map coordinates before returning records.
The native level adapter still exports the two translated map planes and
translator provenance; the combat importer independently regenerates and
validates the entity list against the level.

For all 16 decoded positions in this oracle-matched run, the translated map
contains raw code `0x9E` (`0x1E` with its high marker bit set). The regression
test checks the coordinate-to-map relation directly. This establishes that
spawn-group coordinates coincide with marked map cells for this parameter set;
it does not establish that every high-bit marker in other maps is a creature,
or that the marker can be cleared to permit party movement.

The native party-step path now moves the live party marker between GM-backed
cells after a successful step. It leaves the original GM code and translator
inputs intact. Loading reconstructs the party marker from the saved position.
Blocked steps leave both cells unchanged. This covers the primary marker only.

Native combat now imports this verified case only when the complete generated
map matches and every group contains exactly one recognized creature type with
positive representable GM HP. It retains the raw map byte, changes the
recognized entity cell's movement surface to floor, and relies on the active
creature list to block entry until the entity is removed. Import stages all
creatures before changing game state and rejects unsupported groups without a
partial import. The regression and save/load tests verify all 16 type-20
entities, their GM HP/coordinates, marker preservation, reachability through
the connected map topology, an enemy combat tick that damages a droid, a
successful counterattack/kill followed by entry into the cleared cell,
occupancy, and round-trip persistence. The native main renderer now layers
those creature sprites after either the descriptor compositor or enhanced
viewport, so the imported list reaches the actual frame. Other parameter
sets, multi-instance groups, item groups, and the remaining stat/header
meanings still require decoding; they are not interpreted as creatures.

The normal native Mission 1 generator run (`1/0/0/0`) emits 63 groups and 251
instances; 46 groups contain multiple instances, and the emitted species byte
includes raw value `0` alongside creature IDs. The higher-mission run
(`0x15/0/1/1`) emits 171 groups and 330 instances. These are not safe to flatten
into `CreatureList` until GM's per-instance placement fields and non-creature
records are decoded. A regression confirms the current importer rejects the
normal Mission 1 level atomically, retaining both its map and empty actor list.

(One scratch byte `work[0x351C]` is left non-zero by the last spawn and cleared by GM
later; it is outside every map/entity region and does not affect the level.)

## Full per-level GM params and native handoff

The generator takes four params (ax/bx/cx/dx via `captive_gm_entry_setup`). The
low-level oracle and `captive_gm_build_level` use **ax=mission, bx=cx=dx=0**.
CAPPO's `0x0DBC` wrapper does not pass its low-memory argument record as the DOS
EXEC parameter block: it writes words at physical `0000:04F0..04FA`, then calls
INT 21h/AH=4Bh with `ES:BX` pointing to a separate, zeroed block in DGROUP. The
unpacked child GM.EXE entry explicitly loads its four inputs from physical
`0000:04F4..04FA` into AX/BX/CX/DX. Traced CAPPO's exec path (CAPPO_CODE.bin,
CS=0): per-state setup `0xC9D9` sets, right before `call 0x0DBC`:
  - `ax = word[DG:0x5E86]`  (planet / mission number)
  - `bx = word[DG:0x9320]`  (from the phase var word[DG:0x8CFD]: 2->6, 0->0xE, 3->1,
                             else 2; forced 1 when word[DG:0x92E4]!=0)
  - `cx = word[DG:0x92EC]`
  - `dx = word[DG:0x92E0]`
`0x0DBC` then does `INT 21 AH=4Bh` on "GM.EXE". At the direct post-LAND
breakpoint immediately before that interrupt (`CS:0824:0E14`), the live record
at `0000:04F0` was `1204,1663,0000,0000,0002,0000` (little-endian words).
Thus GM reads **AX=0, BX=0, CX=2, DX=0** on this route. Its seed setup masks
CX into word `0x33DC`; bit 1 selects GM's alternate generator at `0x684` instead
of the normal generation chain. The alternate routine seeds a map, places
special cells and entities, then returns to GM's output translator. It is not an
error/exit branch. `captive_gm_generate()` now dispatches this branch and the full
`0/0/2/0` result matches authentic GM.EXE byte-for-byte through translation at
`0x128` (`test_full_pipeline_alt_0_0_2_0`). Its output map has 1,979 nonzero
cells and byte sum 64,061. The parameter set is now faithfully generated, but
the live CAPPO route still has no authenticated player-on-entry checkpoint, so
this does not yet prove that Mission 0001 reaches a playable campaign dungeon.

GM `0x8D8` (randomized map walk) is ported as `captive_gm_pass_alt_walk`; the
following `0x74A/0x787` selection and entry-placement sub-chain is
`captive_gm_pass_alt_entry`; and the `0x74A/0x759/0x6DF` landing marker and
isolated-cell fill are `captive_gm_pass_alt_finish_map`. Local instruction-level
runs of authentic GM.EXE with `0/0/2/0` were stopped at `0x6BD`, `0x6D2`, and
`0x6DB`. Native type, selector, aux, and entity buffers match byte-for-byte at
all three checkpoints, along with the RNG word and selector counter. Regression
hashes are in `test_alt_walk_planet0_cx2`, `test_alt_entry_planet0_cx2`, and
`test_alt_finish_map_planet0_cx2`. GM `0xEEE` now uses the existing byte-exact
`0xFE2` spawn engine and is covered by the final-output oracle comparison. Other
parameter combinations through alternate sub-branches still need oracle coverage;
the observed `0/0/2/0` generator result is now suitable for native map creation.

The four words are confirmed as GM inputs by disassembly of GM.EXE's entry,
not by DOS EXEC parameter passing. CAPPO writes them to physical
`0000:04F4..04FA`, and GM reads that fixed record. The raw
`captive_dos_gm_params_decode()` accessor now reads those four low-memory words
instead of the unrelated `DS:5E86/9320/92EC/92E0` state that earlier code
misidentified as GM parameters. The player-flow boundary,
`captive_dos_dungeon_handoff_decode()`, combines the record with the documented
dungeon DGROUP (`0x0E3F`) and requires the player to be on the north boundary;
the exact entry column and raw code depend on GM's parameter-selected passes.
The native importer authenticates both by regenerating and comparing the full
map. It treats AX as an independent generator word
(the observed Mission 0001 alternate branch uses `0/0/2/0`) and keeps the
campaign mission from native game state. The native handoff regenerates and
compares the complete captured output map before accepting the checkpoint.
`captive_gm_build_level_with_params()` passes the recovered words through the
byte-exact generator.
The mission-only convenience functions still use zero for bx/cx/dx.
The player-facing `game_state_new_captive_mission_with_params()` accepts only
planet/mission values 1 through 10; broader values remain useful only in the
generator's direct oracle tests and cannot create an invalid campaign mission.

Both decoded surface actions now reach native map validation. The alternate
action supplies CX=6 rather than CX=2. The flow check exercises map construction
with the alternate action using a synthetic marker flag. It does not establish
an original CAPPO landing or complete entity import for that synthetic route.

The opening Mission 0001 navigation state does execute GM.EXE after the projected
LAND action. A read-only post-EXEC trace returned with CF clear and showed GM's
translated special map at the runtime CAPPO segment `0x1663:0x7CB3`; the map
contains the alternate-path cell family. CAPPO still displayed `LANDING
SUCCESSFUL`, remained in phase 6/action state 3, and did not expose a player-on-
entry checkpoint or campaign mission number. An Enter scan also left that
dispatcher state unchanged. This establishes that the child ran and wrote a map,
not that the requested native flow has reached a playable dungeon.

The real DOS load layout uses runtime DGROUP `0x1663` in this DOSBox-X session;
the fixed `0x0E3F` segment is a separate verified analysis layout and is not a
valid universal runtime segment. The handoff decoder's hardcoded segment and
the dynamic low-memory pointer written by CAPPO's EXEC wrapper need reconciliation
before it can authenticate runtime captures.

A fresh local Mission 0001 point-1 route reached navigation phase 6. Reading the
presumed parameter slots from `0x0E3F` in that orbit dump gives
`word[0x8CFD]=0`, `word[0x9320]=2`, `word[0x92EC]=0x0400`, and
`word[0x92E0]=0xFFC0`. The recovered `0xC9D9` rule requires `word[0x9320]=0xE`
when `word[0x8CFD]=0`; the observed pair contradicts that invariant. The
official `captive_dos_dungeon_handoff_decode()` also rejects the dump because
there is no initialized GM `0x20` entry/player checkpoint. These words are
therefore stale or unrelated data in the navigation phase and must not be fed
to the native GM generator. Capture parameters only at the actual EXEC/GM
handoff after CAPPO has initialized its dungeon DGROUP.

A fresh 2160-tick point-1 orbit dump also reads `DS=0x0E3F:0x5E86=0xB10A` and
`DS=0x1663:0x5E86=0`, so neither live segment supplies an authenticated
`planet=0x15` value at this phase. The real CAPPO parameter set
`(0x15,0,1,1)` covered by the GM oracle is therefore not yet identified as
Mission 0001's Butre handoff. Do not select it for the player flow based only
on the mission's planet name or the test's `planet 0x15` label.

The native Captive state keeps campaign mission separate from GM's `ax/bx/cx/dx`
words. Version-8 saves preserve all four words, and load rebuilds a one-level GM
dungeon with those exact values before restoring mutable cell state. Older saves
derive `ax` from their mission field. A mission-only entry explicitly stores zero
for unresolved words; it does not pretend those defaults came from CAPPO.
The same native cell state retains GM's translated map byte and parallel expanded
auxiliary byte per cell; the v7+ save format preserves both without assigning them
unverified gameplay meanings.
The original player-on-entry checkpoint and CAPPO droid roster are still not
authenticated. Runtime GM inputs are accepted only from low memory when the
complete translated map reproduces from those words; values are not inferred
from the map image or substituted from another test mission.

## Live runtime-map handoff (2026-12-08)

A later CAPPO route run confirms that LAND executes the child generator and
leaves a dungeon map and player state in the relocated runtime segment. The
strict `0x0E3F` handoff decoder still rejects that snapshot because its exact
GM entry/player checkpoint is absent. The four GM inputs are captured from
their separate physical low-memory record and accepted only after regeneration
matches the complete map. The
managed emulator resolves the runtime segment by matching the full authentic
navigation point and callback tables, then offers F11 to import a unique
structurally valid dungeon snapshot into native play. A local round trip
verified movement plus save/load for that imported snapshot. A paired runtime
capture recovered GM inputs `0/0/2/0`; all 2,048 low-seven-bit map codes match
the native generator byte-for-byte. The importer now keeps those inputs and GM
source/selector/auxiliary provenance only when that complete comparison passes.
CAPPO had changed the high status bit on 29 cells. The active entity roster and
per-entity identity/health remain unresolved and are not imported, so combat
parity is still incomplete.

## 0xD12 — the core placement machine (LANDED, byte-exact 2026-08-20)

The largest generator subsystem: a drunkard's-walk room/corridor placer.  Fully
transcribed as `captive_gm_pass_d12` and verified byte-for-byte against the real
GM.EXE — after 0xD12 the cell-type map (0x1048), selector map (0x38), and aux map
(0x2058) are byte-identical to GM for missions 1/2/3, and both RNG states match
(map1048 m1 550/0x42D6, m2 280/0x17FE, m3 191/0x10DE; `test_pass_d12`).

Verification method that closed the last mile: an instruction-level diff harness
(`gm_call.py` for isolated sub-routines; a Unicorn full-run hook tagging every
word[0x3074] draw by call-site and every 0x1048 write by cell) pinned each divergence
to a single routine.  Bugs found and fixed: carve's 0x25B5 must relocate the *stepped*
cursor; the 0x2055 mode-0 tail must reload word[0x6DE4] and step with the leftover
bp=0xFFFF; the 0x2055 draw scan must decrement word[0x33CE] per row; and the ws:0x6D5E
skip-pattern table had to be baked (it was reading zeros).

Note: 43 pre-0xD12 scratch bytes (word[0x3070], ws:0x6AB2..0x6AFF) are set by an earlier
pass and neither read nor written by 0xD12, so they do not affect its output; resolve
them when transcribing the passes after 0xD12.

Historical structure notes (offsets in NOTE/CS=0 space, +0x600 vs the CS=BASE disasm):

Structure (GM_UNP.EXE offsets):
- `0xD12` driver: sets word[0x3510]=0 (mode 0), reads the entry cell (word[0x20]/
  [0x22] from pass 0x526), budgets word[0x307E]=0x12C and word[0x3080]=0x384, then
  loops the dispatcher until word[0x6DE2] >= 0x3001 or a budget is exhausted.  Uses a
  SECOND RNG (`0x1C57`, state at word[0x355C]) alongside the main RNG (word[0x3074]).
- `0x1F00` / `0x1F29`: two entries to the same walker/dispatcher (ax&3 vs ax&7).  Both
  save (cl,ch,dh) to work[0x30]/[0x32]/[0x34], then dispatch by direction to the
  carve-block entries, or (by RNG thresholds on word[0x308A]) to `0x24A9` / `0x2055`.
- Carve block `0x1F7E..0x2054`: plain step (0x1F7E), or carve a cell — bounds check,
  region match (`0x1BD2`), neighbour count == 4 (`0x2681`), stamp selector (`0x26AE`),
  then write the room code into the cell-type map (codes 4/5, 0x35/0x36, 6, 0x37,
  +0x31), and post-process (`0x25B5`).
- `0x24A9`: feature/door placer (code 0x11 or 0x14) using `0x255D` (mark), `0x250D`
  (place satellites via the `0x1F00` walker), `0x2590` (cleanup 0xFFFE markers).
- Helpers: `0x2854` (step back by connection vector; bp from the ORIGINAL dh, then
  dh--), `0x286E` (step forward; dh++ then bp), `0x25A8` (restore cursor from
  work[0x30/32/34]).

Verification: `opencaptive-re/gm_call.py` invokes any GM sub-routine with a controlled
work-segment state and registers and reads back the result, so each transcribed
routine is checked against the real GM code in isolation before assembly (the same
method used for the 0x129 translator).  Full-pass target: map1048 non-zero/checksum
after 0xD12 — m1 550/0x42D6, m2 280/0x17FE, m3 191/0x10DE.

## CAPPO spawn template lookup

GM's eight-byte instance fields are inputs to CAPPO's placement routine.
At `CS:99C5` the routine tests a group flag, compares a masked instance
byte against a direction-dependent table, and at `CS:9A26` follows the
candidate-indexed pointer table. The pointed-to records have a count and
five-byte rows. A signed count takes a separate branch. The native decoder
now reads this structure from the authenticated local CAPPO load module.
It preserves the row bytes without assigning unverified meanings to them.
The direction helper also ports the six-entry masked comparison and its
three-position placement adjustment using the local CAPPO table.

The resolver now advances CAPPO's 16-bit random word for each template row,
applies the chance test and emits the ordered placement-writer arguments.
It preserves the special branch separately. A local Unicorn comparison
checks the writer arguments, final random word and special branch over all
candidate, direction and five-bit selector combinations at two chance
values. Run it with `python3 tools/verify_captive_spawn_oracle.py CAPPO.EXE
BUILD/captive_cappo_unpack`. It requires Python Unicorn and a C compiler.
The comparison intercepts object-event calls and the writer itself, so it
does not verify slot allocation, event side effects or live initialization.

The group resolver also ports the `CS:99C5` header gate and ordered traversal
of eight-byte GM instances. It reports selector flag changes per instance and
threads the random word through the group. The Unicorn comparison additionally
checks 500 generated groups for writer order, selector changes, final random
state and the special-path flag. Direction and initial random state still come
from the caller. Object events and the special handler remain unimplemented.

The `CS:4FD1` placement writer now has a native implementation for the
32-slot ring. It scans from the next cursor position, tests the sign bit of
the second position byte, and preserves the eight-byte record layout. The
local execution comparison checks 1,000 synthetic slot states, including
full rings and wraparound. The caller must supply the initial slot state and
the high byte of the source word. Live object allocation is still pending.

The ordered group results can now be applied to the slot ring, with separate
counts for successful and rejected writes. The group oracle executes the
original writer as well as the selection routine and compares the resulting
ring and cursor across 500 synthetic initial states. Object events remain
intercepted and must be implemented before using this path for live entities.

`captive_gm_spawn_place_group` connects the validated GM group format to
the CAPPO resolver and placement ring. It checks the group header and bounds,
preserves per-instance flags and special paths, and commits the random word
after successful resolution. Its test feeds a generated multi-instance group
with synthetic instance and template values through the adapter. The live
direction, random state and object-event processing still need integration.
`captive_gm_placement_check CAPPO.EXE AX BX CX DX DIRECTION RANDOM_WORD`
runs the adapter against a locally authenticated executable and a generated
GM map. It reports aggregate write counts using an initially empty ring.
The supplied direction and random word are diagnostic inputs and do not
establish CAPPO's live initialization state.

`captive_navigation_exe_check --spawn-templates CAPPO.EXE` checks the
pointer table and reports populated, empty and special entries without
exporting original data. The decoder is not yet used to populate the dungeon.
The direction filter, random state, special branch and packed subcell
placement still need to be verified together before replacing the current
compatibility importer.

The proximity gate at CS:946D..951F now has a native implementation. It
reports the next continuation, direction and dispatch-state byte. The group
adapter can run this gate before placement using the local module's candidate
table. It applies the 972D selector updates to a mutable work buffer and
tracks their independent random word. The special branch bypasses 972D.
Failed dispatch leaves the work buffer, random words and placement ring unchanged.
The optional local Unicorn comparison
`python3 tools/verify_captive_spawn_dispatch.py LOCAL_UNPACKED_CAPPO_MODULE`
checks 5,000 synthetic states across all seven reported boundaries. It bypasses
972D for the gate and stops before each continuation. The same tool separately
compares 1,000 selector updates at 972D, including its independent random word.
The live scheduler, object events and
other continuations remain to be integrated.

The group adapter also advances the 95C2 random branch. It returns either
the 95F7 position-check boundary or the 9610 update boundary and preserves
the updated flags and random word. The position-check direction word is
available in the result. The same local verifier compares 2,000 random steps.
The diagnostic tool accepts
`captive_gm_placement_check CAPPO.EXE AX BX CX DX --dispatch X Y RANDOM SELECTOR_RANDOM`
to exercise the adapter over generated groups. This supplies one fixed player
position and an empty placement ring for diagnosis. It does not simulate the
live scheduler.

The adapter now also completes in-bounds 95F7 checks using the current map,
the step records and the local candidate table. It retains the direction and
group flag changes from 978B/960D. The 6291 helper models dungeon mode 3,
including the direction-dependent source cell and record lookups. The local
Unicorn tool compares 10,000 step statuses and 6,000 position results.
The diagnostic reports accepted, rejected and unavailable checks. Its
generated map and initially empty records are diagnostic inputs. Targets
outside the map remain unavailable until the sentinel path is verified.
The live scheduler and remaining continuations are still open.

The 9610 update now applies in-bounds moves to the map and group position,
or retains the position and updates the turn timer and direction. An event
request is reported to the caller for separate handling. The diagnostic
counts these outcomes. The local verifier compares 4,000 update continuations
and checks the event-request flag against the original position handler.

The 9412..9461 scheduler advances the shared random clock and scans packed
group timers in order. A caller dispatches each due group before continuing
the scan. The local verifier compares 1,000 clock and timer scans with CAPPO,
intercepting the group callback. The diagnostic can run multiple scans with
`captive_gm_placement_check CAPPO.EXE AX BX CX DX --schedule X Y RANDOM SELECTOR_RANDOM MODE TICKS`.
It uses a fixed player position and initially empty step records and slots.
Other dispatcher boundaries and event requests remain unhandled in this
diagnostic. It does not establish a complete live simulation.

## Landing parameter sweep

The local GM map oracle can compare AX 0–9 and BX 0–149 with CX=2 and
DX=0 in one run.

```sh
python3 tools/verify_captive_gm_map.py LOCAL_GM_EXE BUILD_DIR/captive_gm_map_fingerprint --landing-sweep
```

All 1,500 combinations matched the translated map and landing coordinates
in a local run. This checks generator inputs, including combinations that
may never be selected by the navigation system. It does not verify the
subsequent CAPPO handoff or campaign transitions. Separate synthetic checks
with AX=BX=DX=0 and CX in 0, 1, 4, 5 found map differences. Those inputs
remain outside the verified landing domain.

Use `--sweep-cx` and `--sweep-dx` to test other word values. Two additional
local sweeps, with CX=6/DX=1 and CX=2/DX=65535, each matched all 1,500
maps and landing coordinates. These checks cover generation, including
nonzero navigation seeds, and do not establish campaign progression.

### Isolated landing recovery

When a newly landed native checkpoint has no adjacent passage or ordinary
door openable from the current side, the pause menu offers Return to Orbit. This is a native recovery option
for isolated checkpoints. It preserves the current orbit selection and
allows another landing attempt without changing generated walls. The route
check exercises this transition for isolated checkpoints. Original CAPPO
exit behavior at such checkpoints remains unverified. New dungeon saves retain
the orbit checkpoint and can recover to the selected orbit after loading.
Recovery restores the ship position and target and restarts the orbit clock
so time spent in the dungeon does not advance the resumed orbit.
The checkpoint must match the saved route and generated navigation point.
Older saves without a checkpoint return to the holomap using the saved ship
position and discovery state. The route save check exercises orbit recovery.

The adjacent-door query checks the approach direction against the door's
encoded facing, matching the native interaction dispatcher. The movement
tests cover every approach and door orientation.

### Terrain reachability

The local route audit reports the number of cells reachable from each
constructed landing and whether a locked iris has an adjacent reachable
cell. It uses the native movement and door-approach gates. Transient
occupants are ignored, and locked irises remain closed. A reachable adjacent
cell does not establish that the iris can be opened or that the whole base
is connected. A passed route check still requires an immediate movement
step and does not establish campaign completion.

The audit also counts distinct cells along the reachable area's boundary by
category. This helps distinguish walls, marked cells, doors and record-dependent
steps. These counts describe the native map interpretation and do not establish
original CAPPO behavior.

The local `tools/verify_captive_landing_routes.py DATA BUILD GM.EXE CAPPO.EXE`
check compares the four initial movement directions for each marked route
against CAPPO's movement helper on the GM-generated map. It obtains the
handoff words from the native route diagnostic. All 36 directions matched in
the local run. Routes 68, 88 and 140 had zero initial passages in that check.
Route 136 had one. This comparison precedes runtime map changes and does not
establish how the original game exits these locations.

Add `--all-cells` to compare all in-bounds movements on each generated map.
The local run covered 72,000 directions across the nine marked routes with
zero differences or unresolved directions. This checks movement against the
initial GM maps. Runtime events, subsequent map changes and campaign departure
remain outside the comparison.

The native route 1 check also walks a copy of the live game state to the
first iris, respecting occupied cells. It enters the verified four-button
sequence and steps onto the open iris. This checks ordinary movement and
the iris state transition together. It does not simulate the full SDL
interaction loop or runtime actor updates.

The SDL Continue check now saves after stepping beyond the first iris,
returns to the iris, reloads the far-side position and returns again.
A fresh process then loads that far-side save from the start menu.
The SDL check uses right-click and left-click on the native disk icon for
holomap and far-side dungeon save/load. The same dialog is available in orbit
and suspends native orbit updates while open. The native slot dialog pauses play, supports
preview thumbnails and allows cancellation. The check changes a slot and
cancels before saving. An occupied slot also prompts for overwrite confirmation.
The SDL check cancels that prompt, then confirms a subsequent attempt.
Its hit area follows the visible icon. The original
dialog and exact CAPPO mouse bounds remain unverified.

### Loading a native session

Loading from the menu, holomap or dungeon clears the previous session's flight
and landing tokens and resets both host clocks. The saved gameplay state remains
intact. The SDL flow check exercises holomap loading with stale flight and clock
state, then continues through landing and dungeon save/load.

### Native orbit checkpoints

F5 in native orbit saves the complete flight state, including the route,
position, heading, orbit leg and movement schedule. F9 rebuilds the holomap
from local data and resumes orbit when the saved route matches the generated
point. If the required tables or point do not match, loading remains on the
holomap. Version 9 of the runtime save extension adds the checkpoint.
Version 8 saves remain readable. The SDL flow check saves and reloads in orbit
before landing, and the save tests cover the serialized fields and legacy format.

Continue validates complete Captive saves and selects the newest valid slot,
including holomap and orbit checkpoints. Dungeon-only validation remains
available separately. The SDL flow check returns to the start menu and
continues from an orbit checkpoint before landing.

### First-base interior walk

The native route check now walks from the opened first-base iris to the
farthest cell found by breadth-first search, respecting current actor
occupancy and the native step gate. The isolated save check compares the
restored map and movement rules at that position. The local run reached
1,797 cells and walked 90 steps to (63,31). This is a terrain and save
check for the native implementation. It does not simulate time, authenticate
the original iris interaction or establish campaign departure.

### Return-point save recovery

Loading a dungeon save at the north return coordinate while facing north
restores access to the existing native recovery action. The action remains
limited to the native return-point check and uses the saved orbit checkpoint
when available. The route diagnostic saves after requesting recovery, loads
the save and checks that recovery returns to the matching orbit. This does
not establish the original campaign dispatch or advance the campaign.

### Iris input and saved panels

The local iris input now retains distinct incorrect button presses until
the fourth button, then clears the panel if the order is wrong. A repeated
button clears the panel immediately. This follows the panel accumulation
and duplicate checks in CAPPO CS:7A3C–7B0E. The native first-base sequence
remains the only enabled sequence. The mapping of other bases is unverified.

Save version 16 preserves the incorrect-button mask as well as valid
prefixes. Version 15 remains readable. Cross-save version 8 adds the same
cell states and retains readers for earlier versions. Tests cover all
24 supplied sequences, incorrect orders, repeated buttons and a save/load
during an incorrect sequence.

### Iris combination indices

CAPPO compares a packed three-corner input against a 24-entry table.
The native decoder derives the permutation by enumerating the first three
corners in packed-byte order, then taking the remaining corner. The record's
index is split between bits 12–15 and bit 0. The optional local check
`tools/verify_captive_iris_codes.py CAPPO.EXE SHARED_LIBRARY` compares all
24 decoded permutations against the authenticated executable's lookup.
Build the library from `src/engine/captive_iris.c` with `include` on the
include path. No executable data is exported.

The first-base index is inferred from the published walkthrough sequence.
The original runtime record initialization and per-base index assignment
remain unverified. A local DOSBox landing probe did not reach the required
authenticated handoff in this run.

### First waypoint and north-edge return

The authenticated first-base handoff places the party at the landing marker
and reports the first waypoint at the GM header coordinates 3068/306A.
CAPPO compares the current position with the waypoint before advancing its
dungeon phase. The native recovery action now requires the waypoint cell
to have been visited as well as the north-edge condition. Visited cells
survive save/load. The first-base route check verifies both the early rejection
and the walk through the waypoint. This models the initial phase only.
The full campaign dispatch and later phase transitions remain unverified.

A local CAPPO handoff capture contains the first iris record at packed
position 0x1516 with word 0x8000, confirming the previously inferred first-base
combination. Indexed iris panels now accept input only when directly ahead
of the party and use CAPPO's fixed coordinate regions. Unindexed front
panels use the same regions to report the missing sequence. Distant panels
never receive clicks. The optional
`tools/verify_captive_iris_hitboxes.py CAPPO.EXE SHARED_LIBRARY` compares
all 64,000 canvas coordinates against the original hit-region branch.
Physical mouse mapping remains unverified.

Isolated-landing recovery checks the actual GM landing coordinates from
306C/306E. Other cells with the same translated marker do not qualify. Tests
cover the landing, a cardinal neighbor, a diagonal neighbor and a lookalike
marker. This remains an explicit recovery action while campaign departure is
unresolved.


### Generated iris combinations

The GM buffer addressed by work word 3584 contains eight position/record
pairs. CAPPO copies its 32 bytes into its iris table. The native level
builder now associates each valid record's five-bit combination index with
the matching iris cell. Indexed cells retain their combinations in saves.

The local CPU oracle compares the copied table with the native buffer using
`tools/verify_captive_return_target.py GM.EXE CAPPO.EXE NATIVE_HELPER
--landing-sweep`. This verifies the table for the 150 first-mission landing
parameters (0, route, 2, 0). Other generator parameter combinations are not
covered by this iris comparison. Some synthetic combinations differ, so
general GM iris parity remains unverified.

### Persistent group scheduling

`CaptiveDungeonSchedule` keeps the mutable GM group records, scan cursor and
CAPPO clock across scans. Its versioned snapshot validates record boundaries
against the regenerated level before accepting a restore. Dispatch can transfer
the records to and from the GM work segment without changing their layout.

The scheduler is currently a standalone component. Native dungeon entry still
requires integration of live dispatch, event handling and save-file state.
The scheduler test compares 200 scans with the CAPPO scan primitive and
checks resuming partway through a scan and rejecting damaged snapshots.

The placement diagnostic's `--schedule` mode now exercises the persistent
scheduler and transfers each due group through the dispatch adapter. Its
200-scan local run for GM parameters 1/0/0/0 matched the previous diagnostic
counts, including movement and unavailable continuations. This comparison uses
fixed diagnostic inputs and does not verify live CAPPO initialization.

### Special group dispatch

The 9853 entry now models clearing the group flag, recording the position,
and the map-byte change before the first effect call. It distinguishes the
finalization path, the pending-effect recheck and an immediate return.
The effect itself and its subsequent finalization still require integration.
The local Unicorn verifier checks all 256 map bytes with both pending states
and stops before the effect call.

### Direction mismatch continuation

The group adapter now resolves the 9532 direction mismatch through the
turn or placement branch. It retains the timer and flag changes, including
the opposite-direction path. The local Unicorn verifier covers every
direction pair and threshold cases through the return or placement call.
The placement adapter has separate tests for both outcomes. Other
proximity branches and live event processing remain open.

### Diagonal, range and motion continuations

The group adapter now follows 9571/9597 using the second map's auxiliary byte,
including the pending flag and dispatch-state changes. The direction
continuation handles the pending path through 9610. The local oracle checks
these branches against CAPPO with varied modes, distances, flags and auxiliary
values. The motion adapter also follows the 95F7 fallthrough into 9610, with
rollback if the continuation cannot be evaluated.

The placement diagnostic exercises these combined paths over multiple scans.
The generated second map is used in the diagnostic; a live session must supply
its current auxiliary map and implement the remaining event effects.

### Dungeon runtime driver

The runtime driver combines the persistent scan, proximity dispatch, placement
ring and motion continuation. It returns an explicit event result and prevents
advancing the scan until the caller acknowledges the effect. Its snapshot
contains the scan and ring state and rejects saves with an outstanding effect.
The map and step records remain separate runtime inputs.

The 2ABA out-of-map lookup uses the authenticated zero byte at DS:1321.
The local instruction comparison covers all source bytes at each map edge.
The diagnostic can run the driver with
`captive_gm_placement_check CAPPO.EXE AX BX CX DX --runtime X Y RANDOM SELECTOR_RANDOM MODE TICKS`.
It stops when an external effect is required. A local 200-scan run for
1/0/0/0 completed 927 groups with fixed diagnostic inputs. This does not
verify the live CAPPO initialization or event handlers. The game loop and
save-file format still need integration with the runtime driver.

### Runtime save integration

An initialized dungeon runtime is saved in an optional CDR1 block after the
existing state extension and before the thumbnail. Saves without an initialized
runtime retain the previous layout. Loading validates the record layout against
the regenerated GM level and rejects damaged blocks without replacing the
current game. Saving while an external effect is pending is rejected.

The save/load test exercises a mid-scan round trip, thumbnail handling and
corruption rejection. Runtime initialization and event effects still need
connection to the native landing and game loop.

### Game-state bridge

The bridge converts the current level's raw map and auxiliary bytes into the
runtime workspace and applies changed occupancy bits back to the level.
An invalid scan restores the runtime state and leaves the level unchanged.
An event returns its group and placement results for handling before the scan
resumes. Tests cover event suspension, resumption and rollback with synthetic
inputs. The bridge is available to the game loop once authentic initialization
and event handling are connected.

### Runtime level initialization

The runtime can initialize from the authenticated module's boot words and
4B83 slot layout. A subsequent level handoff retains the shared clocks and
slot cursor while clearing the slots and replacing the group schedule.
The scan-start dispatch state now follows 5063..506E, retaining the previous
attention bit. The local oracle checks all 256 state bytes and the slot reset.

Cold-start values do not reconstruct random draws from an earlier navigation
session. Live handoffs must carry their current state. The runtime also handles
the no-effect 9853 path directly. For an effect it returns the proposed cell
change in the step, which the caller must apply before acknowledging it.
Placement writes also require an external handler.

### Native loop integration and group finalization

The native phase-three handoff now initializes the dungeon runtime and drives
the bridge on native ticks. The authenticated module is retained in memory
for table lookups. A pending effect or invalid continuation pauses the game
with a diagnostic message. Earlier setup phases still use the existing
entity importer.

The 9666 continuation clears the pending flag and updates instance selectors
after placement, movement or turning. The local Unicorn comparison checks
2,500 generated group continuations against CAPPO. The boot diagnostic also
runs 200 scans on several generated levels.

The first dungeon handoff currently starts the runtime from module boot
words. Random draws made during preceding navigation and setup are still
missing from that initialization. Placement and special effects require
live handlers, and the complete interactive campaign remains unverified.

### Live marker persistence

CDR2 adds a 2,048-bit live marker plane to the dungeon runtime trailer.
The original GM code bytes remain available as baseline metadata while the
marker plane records the current map state. CDR1 saves remain readable with
their original baseline behavior. Tests cover both formats and thumbnails.

### Interactive flow verification

The SDL flow check now recognizes the setup waypoint's actual level handoff.
It verifies a move and a save/load round trip on the newly generated dungeon
instead of waiting for coordinates from the previous map. The original
same-map branch remains available for routes without a handoff.

Mission 0001 route 1 passes this menu-to-dungeon check with local reference
frames. The separate route checks still report unsupported multiple-instance
imports for some landing points. Live placement and special-effect handling
remain incomplete.

### Setup-mode scheduling

LAND now initializes the group schedule for setup modes as well as the final
dungeon. The bridge passes the CAPPO mode into proximity and cell checks.
The 6284 oracle covers modes 0 through 3. The old single-instance actor
presentation is retained when it can be imported, and the complete generated
schedule is retained in every case. Actor presentation and live placement
effects still need a unified implementation.

Navigation-only saves discard the dungeon runtime along with the map.
The route verifier covers multiple-instance landings 60 and 128, isolated
landing 140, and all 150 Mission 0001 point-table entries in exhaustive mode.

### Represented actor movement

The native bridge now stages updates to legacy single-instance actors when
the corresponding CAPPO group moves. Matching uses the previous position and
species, and conflicting destinations reject the scan without committing actor
or map changes. Tests cover movement, missing actors, duplicate matches and
occupied destinations. Groups without a legacy actor presentation still need
a live placement handler.

### Persistent actor bindings

Represented actors now retain their group record offset. Movement checks the
binding and the previous position, so actors of the same species cannot be
confused after a group changes position. CDR3 saves the bindings and validates
their record boundaries and species on load. CDR1 and CDR2 remain readable.
Bindings are recovered where position and initial species uniquely identify an
instance, including within a group containing several instances. Actors that
resolve to the same instance remain unbound. Tests cover legacy formats,
instance resolution and invalid bindings.

Actor bindings use the initial GM selector, reconstructed from the generated
level on load. CAPPO may change the live selector during group processing.
Movement and save validation retain the imported actor's binding across that
change. The live selector remains in the runtime snapshot.

### Mixed group presentation

Native landing and setup handoffs import representable instances on mixed
levels. Instances share their group's tile and move together with the CAPPO
group. The importer reports groups with unsupported instances or placement.
The actor limit remains 64. CDR4 stores instance bindings in the existing
binding table and reads CDR1–CDR3 saves. Save validation permits shared tiles
only for distinct instances of the same bound group.

The presentation currently draws instances on the same tile. Authentic
subcell rendering and live placement effects remain unverified.

### Recoverable event pause

The live UI rolls back a dungeon scan when an unsupported event is encountered.
The diagnostic step remains available to the caller, while the last safe
runtime, map and actor state can be saved. Resuming without an event handler
can encounter the same event again. The lower-level bridge retains its
acknowledge-and-resume interface for handlers under development.
The pause screen shows the event position and supports F5 for saving.
The interactive flow check exercises saving from pause and restarting.

### Party marker underlay

Native movement retains the live marker beneath the party when entering a
tile and restores it on departure. Runtime snapshot version 2 stores this bit
in the existing header. Version 1 loads use the generated cell's marker as
a fallback because the previous format omitted the underlay.

The route save check compares the live marker plane and instance bindings
after loading. It also compares the marker plane after the same movement
on the original and restored states.

### Native tick transactions

The route verifier now advances the native dungeon simulation between inputs
on the first-base setup walk, including movement cooldown. It reports the
number of ticks and fails on an unsupported runtime event. Other routes
without a static path remain reported as such. Set
`OPEN_CAPTIVE_VERIFY_LIVE_WALK=1` alongside `OPEN_CAPTIVE_VERIFY_SETUP_WALK=1`
to enable this check in the route-index diagnostic.
The live setup walk replans around occupied cells using the same movement,
door and indexed-iris checks as the initial search. When no detour exists it
waits for the actor to move, with a bounded retry count. The report includes
the number of replanning attempts. The first-base run currently needs none.
The initial live path can include an occupied cell because the actor may
move before the party reaches it. A separate first-base check inserts a
temporary blocker, verifies the detour excludes it and checks the path again
after removing the blocker.
The setup verifier uses forward, backward and strafe inputs without changing
facing while walking. It temporarily turns toward an opening for interaction
and restores the previous facing afterward. Set
`OPEN_CAPTIVE_TRACE_SETUP_PATH=1` to print the local path and facing before
each step. A local original run matched the first three positions and facing.
The attempted host clicks did not establish that the original iris opened.
The original interaction and the subsequent setup handoff remain unverified.
`OPEN_CAPTIVE_VERIFY_LIVE_WALK=1` also advances the simulation on the phase-three return walk,
including turns and movement cooldown. The route script requires a positive
tick count for both first-base walks.
With `OPEN_CAPTIVE_VERIFY_REENTRY_TICKS=1`, the first-base check also advances
452 ticks after reentry, checks the camera-frame cadence and round-trips a
save during the transition. The route script enables this check. Pixel parity
of the original scrolling composition remains unverified.
`OPEN_CAPTIVE_VERIFY_INTERIOR_TICKS=1` also walks the first-base interior
with the simulation running. The diagnostic replans when a moving actor
occupies the next cell and checks the final save. The route script enables
this check and reports the number of steps, replans and ticks.

The live loop commits the game tick and spawn mode word together with each
successful scan. If a scan encounters an unsupported event or fails, both
counters return to their previous values. Earlier successful scans in the same
host frame remain committed. Tests cover both outcomes.

During a return transition, the live loop also checkpoints the game, actors
and bridge before each tick. A failed carving step restores that checkpoint
before pausing, so retrying the transition starts from the same simulation
state. The checkpoint is released after each tick.

### Indexed iris activation

`tools/verify_captive_iris_presses.py CAPPO.EXE SHARED_LIBRARY` compares
24,576 native press transitions with the local CAPPO input routine in
Unicorn. Build the shared library from `src/engine/captive_iris.c` with the
project include directory. The comparison covers every four-click sequence
for all 24 indices, including repeated and out-of-order controls. The
presentation call is skipped and execution stops before the redraw
continuation. This checks input state and acceptance, and leaves map updates,
rendering and live input delivery unverified by this particular tool.

Native panel activation requires a valid combination index imported from
the generated GM iris table. A matching translated tile without a table
entry remains a wall. Reapplying activation preserves partial input and open
panels. The generated index and activation test covers all 150 landing
parameter sets for Mission 0001.

### Atomic save previews

The native UI writes the preview into the same temporary file as the game
state before replacing the destination. Dungeon and navigation saves therefore
publish their state and preview together. Saves without previews and the
standalone thumbnail API remain supported.

### Flight checkpoint validation

Flight saves validate phase-specific initialization. Phase 1 must retain its
initial target and empty transit schedule, and an active orbit leg is only
valid in phase 6. The checkpoint test saves and resumes each of the six phases
for both point sets and compares the next model update. Its tables are
synthetic, so it checks state continuity rather than original flight timing.

### Setup route connectivity

The pause menu offers **Abandon landing** during the initial selector-two
phase when the saved orbit token matches the route. This discards the current
landing on the next LAND and restores the selected orbit. It does not advance
the setup phase or resolve disconnected terrain. The route verifier checks
the transition for point 43, rejects a missing orbit token and verifies
that a subsequent LAND reconstructs the same route and entry.
With the route save directory enabled, the check saves the retained dungeon
from orbit and verifies that loading restores its runtime, position and
flight token. Leaving orbit for a new destination still discards that dungeon.
After the setup handoff, the same menu offers **Abandon dungeon** when
the orbit token still matches the route. Selecting it discards the current
dungeon on the next LAND. This is an explicit recovery option for an
unsupported runtime event, and it does not advance the campaign. The
first-base live walk verifies the transition after the setup handoff.

The route diagnostic now checks static connectivity to the generated setup
waypoint with indexed iris panels opened using their decoded sequences.
The first-base walk also executes the native setup handoff, initializes the
next runtime and verifies its save round trip.

For Mission 0001, route 1 reaches the waypoint in this check. Routes 43, 60,
108, 124 and 128 do not. This search omits moving actors and dynamic events.
Some landing components are small and disconnected from the waypoint.
The cause and original transition behavior remain unresolved.

Set `OPEN_CAPTIVE_VERIFY_SETUP_WALK=1` when running
`--captive-route-index-check N` to replay static paths through dungeon keyboard input,
indexed panels and doors, then stage the actual setup handoff. The first-base
fixture must reach the handoff. Other routes report when no static path exists.
The route verification script enables this check for its first four routes.
The replay sends turn and forward inputs through the normal input handler.
The check holds actors fixed and does not advance dungeon time. On the sampled
routes, point 1 reached the handoff in five steps with one panel opening.
Points 43, 60, 108, 124 and 128 had no static path to the setup waypoint.

### Setup handoff retry and original movement comparison

The native setup handoff stages the next map, runtime and actors before
committing them. If staging fails, Enter retries while the party remains on
the target, including after loading a save at that position.
The handoff rejects party and target coordinates outside the map, including
when a malformed checkpoint places both at the same invalid coordinate.

The optional local `verify_captive_landing_steps.py --all-cells
--setup-connectivity` compares the original and native static movement graphs
from the GM landing position to the GM setup waypoint. Supply the actual four
handoff words for the selected route. The comparison excludes dynamic events,
opening panels and actor motion. For routes 1, 43, 60, 108, 124 and 128 the
8,000 in-bounds directed steps per map matched the local CAPPO instruction
comparison. Static waypoint reachability was false in both graphs.

### Legacy iris index restoration

Saves before version 17 omit iris indices. When loading versions with GM
cell provenance, the loader restores an index from the regenerated map only
when the saved cell has matching source, selector and raw code and remains
an iris. Other cells retain no index. A version-16 fixture verifies that a
partially entered panel can be completed after loading.

The iris input API also requires a valid imported index. An unindexed panel
cannot silently use the first-base combination. Callers with an explicitly
supplied sequence can use the separate sequence API.

### Native minimap visibility

The optional minimap uses the native visited-cell flags even when the
custom automap option is disabled. Unvisited cells remain hidden unless
`reveal_map` is enabled. Loading reconstructs the automap from saved flags
and clears stale entries from the previous session.

### Native GM door interaction

Adjacent GM doors open only from their encoded direction. CAPPO 7054h
also rejects phases above one and positions present in the 50h record bank.
Opening sets bit 2 of the raw door code while preserving GM provenance. A
matching 7B8Fh record clears its destination to 20h without moving the party.
The native snapshot retains the consumed destination for save validation.
The CDR8 runtime block stores these records and older blocks regenerate them.

The local `tools/verify_captive_door_links.py CAPPO.EXE` check covers 150
synthetic original-handler cases across phases, record slots, destinations
and marker states. Native tests cover linked opening and save/load.

A save/load regression test exercises all four door facings before and after
opening and stepping through the door. It uses synthetic, internally consistent
GM metadata to isolate persistence from procedural placement.

Exit checks also account for the live marker on a door. Opening remains
available from the encoded side, but the marked cell cannot be entered until
the marker clears. The game-state test covers both states.

### Auxiliary map marking during movement

CAPPO at 659F marks the auxiliary byte under the party and its in-bounds
cardinal neighbors with bit 7, except on cells whose masked code is 0x60.
The native movement and landing paths now preserve those marks in the
auxiliary map passed to the dungeon runtime and stored in saves. This is
separate from the native minimap's visited-cell flag.

The local `verify_captive_map_reveal.py CAPPO.EXE NATIVE_HELPER` compares
all 2,048 positions with six representative codes against the original
instructions. Tests also cover movement at the map edge and save/load of
the auxiliary plane. Exact timing of the original frame-level marking
and imported DOS snapshot auxiliary state remain unverified.

### Live markers for record-dependent steps

For the 0x1B and 0x50–0x5F record-dependent cells, the movement gate now
uses the current map marker when GM provenance is available. The original
GM byte remains available for provenance and save validation. The local
step-record oracle compares both baseline and live marker combinations
against the CAPPO status and its subsequent marker gate.

Active dungeon runtimes also use live markers for direct-status cells.
The local movement oracle checks all direct codes, directions and baseline
marker combinations. Legacy maps without a live runtime retain their
previous marked-floor compatibility behavior. The comparison uses floor
cells and does not establish the behavior of opened doors or iris panels.

### Held dungeon controls

Native dungeon turns on A/D, the arrow keys and keypad 7/9 now share the
movement repeat clock. Keypad movement and turns are recorded using their
corresponding replay actions. The SDL keyboard test covers held-key lookup.

### Saving on record-dependent cells

Party-position validation uses the live marker underlay for GM cells in an
active dungeon. This permits restoring a party on a record-dependent wall cell
whose original GM marker was cleared during play. A round-trip test covers
this case using synthetic GM metadata.

The landing-step comparison now initializes CAPPO's relocated position
records with the original fresh-state FFFF fill. Record-dependent cells
are included in the comparison instead of being skipped. The sampled
generated maps contained no such destination steps; the separate
`verify_captive_step_records.py` check exercises synthetic record states.

### Runtime continuity after loading

The route save diagnostic now advances one native runtime tick on copies of
the original and restored states. It compares the result, serialized runtime,
map flags and represented actor positions, including rolled-back event scans.
This checks continuity across a save boundary and does not establish support
for effects that pause the runtime.

### Loading from pause

Native dungeon pause now accepts F9 as well as F5. Loading from pause can
restore a previous save even when the current runtime paused on an unsupported
event. The SDL flow check saves and loads from pause and verifies the return
to gameplay.

### Quick slot selection across views

When multiple quicksave slots are enabled, F6 cycles the selected slot in
the holomap, transit, orbit and native dungeon pause as well as in gameplay.
The SDL flow check exercises the orbit shortcut.

### Flight checkpoint target validation

The save reader and writer reject odd target headings. Native turns clear
the low bit after each step, so an odd target could leave a damaged
checkpoint turning indefinitely. A regression test also verifies that a
rejected checkpoint leaves the current game unchanged.

Flight checkpoints also validate the target coordinates in phases 1–5.
The first leg targets the route point and the approach leg targets its
route-dependent vertical offset. Orbit targets can change each leg.

### Phase-three return-edge walk

The first-base route check now walks off the generated phase-three entry
and back, faces north and sends the normal interaction input. It verifies
the recovery prompt and a save round trip at that position. This confirms
the native recovery interaction, while the original campaign dispatch
after the edge flag remains unverified.

### Landing import failure

Landing now aborts the staged transaction if native entity import fails.
The previous navigation state remains active so the player can retry.
Successful imports retain the existing runtime schedule for groups without
a legacy presentation.

### Party marker at generated entry

Both landing and setup handoffs mark the party's entry cell in the live map.
The native runtime retains the original GM marker bit as the underlay so
moving away restores the underlying state. The first-base phase-three walk
checks the entry marker and its underlay before leaving and returning.

### Live markers on cells without GM provenance

An active dungeon runtime now tracks and restores the party marker on every
cell, including cells without GM provenance. Movement checks the live marker
on those cells too. The regression test covers entering, leaving and revisiting
such a cell with an existing marker beneath the party.

### Occupied teleport destinations

Dungeon input now checks destination occupancy before a puzzle teleports the
party, for both step triggers and interaction. A blocked destination leaves
its visited and auxiliary flags unchanged. The game-state test covers both
blocked triggers and a successful subsequent teleport.

### Local runtime boundary audit

Set `OPEN_CAPTIVE_RUNTIME_AUDIT_ROUTE` to a route index when running
`--captive-route-index-check N` to advance a copy of the freshly landed
state for up to 600 ticks. The diagnostic reports the number of completed
ticks and the first boundary category. It leaves the route check state
unchanged and does not export map or module bytes. The audit stops at the
first unsupported boundary and does not prove continuous gameplay beyond it.
Set `OPEN_CAPTIVE_RUNTIME_AUDIT_TICKS` to a value from 1 to 60000 to change
the limit. Setting `OPEN_CAPTIVE_RUNTIME_AUDIT_WALK` also exercises the native
movement gate along a deterministic least-visited route. This diagnostic
walk uses a two-tick cadence and bypasses UI input, energy consumption,
interactions and combat actions.

For flight checkpoints, set `OPEN_CAPTIVE_FLIGHT_CHECKPOINT_ROUTE` to the
desired route and `OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR` to an empty isolated
directory. The route check saves and reloads at each phase transition and
during the first orbit leg, then compares 32 subsequent updates. Checkpoint
files are removed after each comparison. The check uses the local flight
tables. The save/load unit test also exercises repeated orbit angle wraps
with synthetic tables.

### Special template continuation

CAPPO's special template branch sets the navigation dirty byte and the
return counter, then returns directly. The native runtime now retains those
values and continues the group scan. Runtime save blocks at version 3
preserve both values and still read versions 1 and 2. Level handoffs retain
them as well. The navigation return dispatcher remains separate and its
live campaign integration is still unverified.

The local placement oracle checks the dirty byte on the special branch.
Synthetic runtime tests cover scan continuation, save decoding and level
handoff persistence.

Runtime saves also validate the position of each active bound actor against
its scheduled group on both write and read. Inactive actors may retain their
last position. A damaged save with a valid record layout but a mismatched
active actor is rejected without replacing the current game state.

### Navigation restoration without an orbit token

Dungeon loads rebuild the holomap point set from the saved navigation snapshot
even when no orbit token is present. The setup-resume route check clears the
previous UI point set and verifies that the restored route remains valid.

Returning from an isolated landing to the holomap now clears the abandoned
dungeon runtime, route and orbit token. Navigation saves share the same
cleanup. The route checks cover the no-orbit recovery state.

### Final reserved reveal

CAPPO's reveal target lookup returns point zero after the ten ordinary
marker types. Native probe launch now uses the reserved point for this
last animation and saves its completion bit. The flow check exercises
launch, saving mid-animation, restoration and completion. Ordinary route
lookup now distinguishes point zero from a missing point, matching CAPPO.
Native flight and flight checkpoints support the reserved point. CAPPO's
special selection checks the marked counter against ten and derives the
world ID from the seed. The local execution verifier checks this gate and
the world ID and GM handoff against 1,000 CAPPO cases each. The native
landing stages selector-one generation at the generated boundary. The route
check exercises the locked gate, landing, movement, save/load and return to
orbit. The previous surface route word is retained across navigation saves.
The special base's original endgame sequence and uninterrupted campaign
completion still require verification and implementation.

The reserved base also handles the selector-one special-counter seed advance.
Its generated world retains the original GM seed after navigation advances.
The route check exercises the counter boundary and saves and restores the
older orbit token with the newer navigation seed.

### Navigation return counter

The native return path retains CAPPO's marked counter across reentry and
save/load and clears it on a navigation seed reset. Older saves initialize
the unavailable counter to zero. The route lookup verifier now compares
reserved and missing points separately against local CAPPO execution.

### Native defeat recovery

When every droid is dead in a native dungeon, the game shows a recovery
screen with F9 to load the current quicksave and Escape to return to the menu.
This is a native fallback screen. The original result frame remains unverified.
The SDL flow check injects party defeat and verifies loading restores the
saved dungeon and living party. Starting health is supplied by the diagnostic
until the original health initialization has been recovered. An uninitialized
party is excluded from defeat detection.

### Loading with a selected probe

Loading clears the transient holomap probe selection even when the save opens
in a dungeon. The dungeon presentation check seeds a stale selection and
verifies that it is cleared during restoration. Inventory contents remain
part of the loaded save.

### Sustained save continuity check

Route save checks compare up to 64 runtime ticks after loading, including
map codes, auxiliary bytes, markers, actor bindings and encoded runtime.
The comparison stops at the first unsupported event and checks that both
states reach the same boundary. This checks save continuity and does not
establish uninterrupted campaign play.

### Reentry with an active counter

The selector-zero reentry path passes the live special counter to the
return dispatcher. The route check covers both a pending counter and its
40-to-41 boundary, including the resulting dirty flag and save/load.
Other campaign dispatch branches remain unverified.

### Open passage cell state

The committed 0x22/0x23 passage change also updates the native cell type
to floor. Previously a generated wall could retain its collision type after
its raw code changed to 0x20/0x21. The transactional runtime test now checks
both representations after the tick.

### Saving during the return camera phase

The carved map remains live during return phase four. Save validation
accepts the same recorded map changes in that phase as in phases two
and three. The save test checks a round trip during phase four and still
rejects changes outside the accepted set.

### Setup waypoint handoff

The selector-two map and its setup waypoint now come from the same
generated GM work buffer. An invalid waypoint or allocation failure rejects
the staged handoff before the active map changes. Tests compare the map,
entry, return target and waypoint with the separate query for both landing
and ordinary entry.

### Navigation while the window is unfocused

Native flight, orbit and probe reveal suspend while the window is unfocused
or minimized. The host timestamp is refreshed during suspension so returning
to the window does not replay elapsed background time. The SDL flow check
injects focus loss during flight, verifies the flight state remains unchanged,
then restores focus and continues through landing. Timing within the measured
74 ms cadence remains an approximation of the original runtime.

### Waiting at the phase-three entry

The live return-walk diagnostic now advances up to 256 dungeon ticks when
the entry has no available exit. It stops on an unsupported runtime event
and reports the elapsed ticks and bridge result. In the local data, point 68
stopped at an event after 33 ticks. Points 108 and 136 remained blocked
through 256 ticks. These bounded observations leave the three return walks
unverified. The diagnostic uses a copy of the game state.

The live walk now uses the same transactional transition tick as the game.
Carving reads the bridge supplied to that tick, so isolated diagnostics use
their own generated map header without changing the live bridge. The
first-base carving check verifies rollback and a 452-tick reentry simulation.

### Occupied linked destinations

Interactive movement checks both the stepped cell and the linked destination
for an occupied position before committing a step. A blocked link remains
available for a later attempt. The game-state test covers rejection and a
subsequent successful traversal.

### Save previews and checksum collisions

The preview writer checks the complete save checksum before treating a
matching `CTMB` sequence as an existing preview. The reader also rejects a
preview when that sequence belongs to an intact unadorned save. A regression
test verifies that adding a preview preserves the original payload.

### Dungeon settings suspension

The F10 settings panel suspends native Captive dungeon ticks. Closing the
panel reanchors the host clock while retaining the saved fractional tick.
The SDL flow check opens the panel, verifies that the dungeon tick remains
unchanged, then closes it and continues through the first iris.

### Saving after a linked step

A consumed link clears its destination cell. Save and load validation now
accept that change when the retired link retains the matching destination
and original cell value. The save test also rejects a mismatched record.

### Navigation seed audits

Use `--seed N` with `tools/audit_captive_landings.py` to select a navigation seed (0–65535). The default retains the existing fixture. Combine it with `--check-saves --check-setup --check-return` for live checks. Seed selection affects the diagnostic route check only. Results can fail for other seeds, and the audit covers Mission 0001 routes only. Keep local game data and diagnostic output private.

For a failed static setup path, `--compare-static-original GM_EXE CAPPO_EXE NATIVE_HELPER`
also compares the native movement graph with the locally emulated original.
Use the built `captive_step_fingerprint` executable as the native helper.
JSON reports include the bounded comparison results under `static_comparisons`.
It requires the same Python Unicorn dependency as `verify_captive_landing_steps.py`.
The audit still fails when the waypoint cannot be reached. Agreement between
static graphs does not establish a successful live transition. Set
`OPEN_CAPTIVE_TRACE_SETUP_PATH=1` for additional local target diagnostics.
With `--summary`, requested static comparisons are shown per seed and route.

The audit reports `live setup goal occupied` when the live walk exhausts
its 4,096-tick goal wait. With `--explain-setup --json`, `occupied_goals`
records the wait duration and the party and goal coordinates. This is a
failed live walk even if the static path exists. It does not prove that the
goal is permanently occupied.

For seeds 96–111, the local Mission 0001 audit checked 2,400 route entries.
Of 160 entries with landing markers, 152 passed the requested save, setup
and return checks. Four walks exhausted the occupied-goal wait, one had
no static setup path, and three stopped at an unfinished runtime pass.
These results do not establish full campaign parity.

Repeat `--seed N` to audit multiple seeds and use `--jobs N` to run them concurrently. Reports retain the requested order. Each seed receives a separate temporary save directory, including when save checks are disabled. The directories are removed after the audit.

An explicit `OPEN_CAPTIVE_SAVE_DIR` also disables the legacy working-directory read fallback, so isolated runs cannot pick up an unrelated save.

The initial local seed 1 audit found ten landing markers. All ten passed save/load,
nine passed the live setup walk and five passed the live return walk.
Route 44 failed setup and routes 55, 83, 127 and 140 failed the live return
walk. The original and native generator work buffers differed for the
parameters reached during the route 44 setup. This was subsequently resolved by correcting the record-chain traversal.

A subsequent save validation fix initially accepted a blocked surface of code 0x26 only
for a live actor whose group, instance, species and position match the native
schedule and whose cell retains valid GM provenance. This brought seed 1
return verification to nine of ten routes. Route 44 still failed during setup at that point.
The seed 0 audit remains at seven of ten live return walks.

### Direct return at the generated edge

When a generated phase starts on the return edge and return is already
available, the audit now exercises the edge interaction directly. A reversible
step is still required for the separate walking result. Seed 0 verifies seven
walks and three direct edge returns (68, 108, 136). Seed 1 verifies nine walks
and one setup failure at route 44. Direct returns exercise the same interaction,
checkpoint and orbit recovery checks as walked returns.

The unpacked local GM executable also matched native map geometry and landing
positions for all 1,500 combinations of AX 0–9 and BX 0–149 with CX 0 and DX 1.
This comparison does not cover runtime schedules or subsequent movement.

### Record traversal correction

The native record scanner now follows each encoded length after the initial
four-byte header. The previous fixed stride could mistake a payload word for
the terminator. For the route 44 setup parameters, the complete 4096-byte
buffer matched the locally emulated original after this correction. A
regression test checks the buffer fingerprint and decoded record count.
Save validation now accepts authenticated scheduled actors on other blocked
wall surfaces as well, subject to the same group, instance, species and
provenance checks.

After the traversal and save fixes, both seed 0 and seed 1 passed all ten
marked routes with save/load and live setup checks. Seed 0 had seven walked
returns and three direct returns. Seed 1 had ten walked returns. The native
menu-to-dungeon flow and fresh-process continuation also passed locally.

### Additional navigation seeds

The setup walk probe replans when a previously occupied cell remains blocked
after the actor moves. The strict audit now requires return and boundary
evidence for each verified setup walk. Seed 2 passed all ten marked routes.
Seed 42 also passed all ten, including three direct returns. Seed 65535
passed eight. Route 59 has an unreachable setup waypoint in the current
movement model and route 113 stops at a pending runtime event. These cases
remain open. The record scanner also rejects malformed lengths or terminators
within its bounded buffer.

Seeds 3, 4 and 5 each passed all ten marked routes with save/load, live setup
and boundary recovery. Seeds 3 and 5 included two and one direct returns
respectively. Seed 4 verified ten walked returns.

### Setup movement comparison

The local DOS ZIP can be supplied for both executable arguments to the
landing-step verifier. Executables are read in memory.

```sh
python3 tools/verify_captive_landing_steps.py LOCAL_DOS_ZIP LOCAL_DOS_ZIP BUILD_DIR/captive_step_fingerprint --all-cells --setup-connectivity AX BX 2 DX
```

With setup connectivity enabled, both implementations use the phase-one
movement rules. This compares static walking before interactions or runtime
updates. It does not establish that the setup waypoint is reachable in live
play. For seed 65535 routes 59 and 113, 8,000 in-bounds directional checks per
route matched CAPPO with identical reachable regions. Both original static
graphs exclude the waypoint. Live behavior remains unverified for these routes.

### Native automap synchronization

Landing, setup and reentry rebuild the automap from the generated level's
visibility bytes. Movement updates it even when the overlay is hidden. The
SDL flow check verifies the visited cells before opening the minimap and
continues through save/load with the overlay enabled.

### Planet Probe inventory selection

In the native droid panel, select a Planet Probe in the inventory and then
select an empty slot to move it. Droid tabs and number keys preserve the
pending selection. Escape cancels it. The item stays in its original slot
until the destination is accepted. On the Holamap, P selects a carried probe
and Tab cycles through available probes before the map click launches it.
Acquisition from an authentic base computer remains unverified.

A probe can also be dragged to an empty inventory slot. Dropping on an
occupied slot leaves the probe in place. The pending selection survives a
droid tab change, so the destination can belong to another droid. The unit
test covers the transfer and rejected drops.

The native launch now removes the carried probe without temporarily setting
the discovery bit. The bit is applied when the flight finishes. The immediate
discovery helper remains available to diagnostic route checks. Unit tests
cover the unchanged mask during launch and rejection of a second launch from
the emptied slot.

### Probe computer clipboards

The GM E61 pass places a guard beside each probe computer. Native generation
now retains the guard's position and resolves it to the final shuffled
computer record. When that guard is defeated, its clipboard retains the
record index through inventory and save/load. Selecting it displays the
password generated by the existing CAPPO password routine. The computer
accepts that password once and places a probe for collection.

The native placement uses the party's current floor cell and preserves any
existing item there. The precise DOS placement and guard drop behavior still
need a live CAPPO comparison. The generated guard-to-record mapping is tested
across 32 mission parameter sets. Full natural campaign progression remains
unverified.

### Password generation

The native B6D2/B6D6 helper derives the text fragments from four tables read
from the authenticated local CAPPO load module. The alternate entry doubles
its index before the word-sized mixing. A local Unicorn comparison checks
1,024 seed/index/entry combinations with zero differences.

This establishes the password generator. The live source of the two computer
positions, the selected password inputs and the probe transfer still need
verification before the generator can be connected to the dungeon interaction.
Run `python3 tools/verify_captive_password.py LOCAL_CAPPO_EXE BUILD_DIR/captive_password_fingerprint`
with Unicorn installed. The verifier keeps the original module in memory.

The landing-event password helper commits the selected record only after an
exact text match. The local verifier also executes CAPPO's B5C3 comparison
for 1,250 exact, altered, truncated and empty inputs across both modes, with
zero differences in the event outcome. It supplies the runtime words explicitly.

The 7811 landing gate passes mode 1 to B444 and the zero-based matching
record index as its password seed. The mission word at DS:5E86 supplies the
other input. `captive_landing_event_confirm` now derives these arguments from
the matching record. A further 400 original gate executions with the dialog
result substituted matched the native record retirement and event output.
The producer of the live record positions remains unverified.

The B444 editor now supports insertion, backspace, submission and cancellation.
The caller supplies the current rendered width before each key. The original
B56C path was compared for 550 length/width/key combinations with zero
differences. Submitting a cancelled or unfinished entry leaves the landing
record unchanged. The live dialog still needs authenticated position records
and the corresponding display/input integration.

A native SDL password dialog now renders and handles keyboard input, suspends
simulation while open and cancels on focus loss. The SDL flow check opens it
with diagnostic records and verifies rejection and acceptance. The displayed
text uses the native fallback font. Live activation and publication to the
running dungeon await authenticated position records from CAPPO.

### Additional live route audits

Seeds 6–17 each passed all ten marked routes with save/load, live setup,
phase-three return or direct edge return, and boundary recovery. This adds
120 verified route cases. The separate seed 65535 failures remain open.
These runs cover Mission 0001 and do not establish full campaign completion.

Seeds 18–33 exposed a landing-audit classification error. Seed 22 route 123
starts beside a locked iris. The audit now opens the panel through the native
click handler and verifies movement on a copy before declaring a landing
isolated. Its save/load and setup checks pass. Pending runtime events remain
open for seed 22 route 23 and seed 30 route 8.

### Navigation work-window redraw

The native compositor clears stale colored pixels on changed views and
restores the fixed cursor overlay. The original drawing sequence clears C442
before the A pass and sets it to FF afterward. At scale 5, D3C7 enters D710
with BX=10 and skips the label during that pass. The native renderer no longer
draws the spurious fixed label. The centered scale-5 map window matches a
same-session VGA capture pixel for pixel in both zoom directions. The style
verifier now requires this comparison to pass. At scale 6, D338 draws a full
2×2 square, including the final fall-through pixel. The renderer also accepts
origins just beyond the visible right edge when their square overlaps it.
The centered scale-6 capture retains underlying opening pixels and now matches
in both zoom directions. Other positions and the full campaign remain separate
verification requirements.

At scale 7, set B's callback draws no symbol, while the independent discovery
overlay still runs. The native map now also draws the complete mission title
and the original eight-pixel cursor after the point passes. The ship outline
uses the local executable's vertices and rotation table. The style sweep
checks scale 7 and reports retained opening artwork at the right edge
separately. Use `--native-frame` for a strict comparison including that artwork.
A separate local scale-8 pan capture
also matched. Scale-8 transitions can retain pixels from preceding frames,
so history-dependent composition remains unverified.

The ship and active target now use the original center and target marker
palette before the outline pass. This resolves the center pixel at scale 2.
The style sweep checks scales 0 through 7 and reports retained opening artwork
separately when it prevents a strict full-frame comparison.

Run `python3 tools/verify_captive_ship_outline.py LOCAL_CAPPO_EXE BUILD_DIR`
with Unicorn to compare the native outline against isolated original drawing
in 105 scale, heading and position combinations. The executable stays local.

### Navigation button graphics

Eight 18×18 navigation button rectangles from the verified ICONS.PL5 atlas
matched all 324 pixels per button in a local CAPPO VGA capture. The native
renderer copies these rectangles to the navigation control bank. The central
button remains part of GAMESCRN.PL5. Input still uses the native action mapping,
whose DOS mouse behavior remains unverified.

### Navigation shell without reference captures

When no navigation capture is available, the native map uses the verified
GAMESCRN.PL5 screen from the texture atlas as its surrounding shell. The
opening credits are cleared from the map viewport before the grid and points
are drawn. The atlas owns the pixels, and the map releases its borrowed pointer
before an atlas reload. A valid reference capture still takes precedence.
The remaining navigation controls and full original-frame parity require
separate verification.

### Flight seed range audit

The local flight sweep accepts an inclusive seed range, for example
`python3 tools/verify_captive_flight_sweep.py GAME LOCAL_DATA --seed-range 0 109`.
It checks route simulation, orbit and save checkpoints for each seed using
isolated temporary saves. Seeds 0–109 passed locally. This exercises navigation
seed variation, with the game initialized in Mission 0001. It does not verify
campaign mission transitions or authenticate later mission state.

### Native flight sweep

Run `opencaptive --data LOCAL_DATA --captive-flight-sweep --captive-audit-seed N`
to check every generated route using the local transit tables. The sweep
validates targets during transit and a complete orbit, then starts the next
route from the resulting ship position. The reserved route is included when
available. Routes are visited in both directions. This checks native flight
consistency and does not verify landing or original-frame parity. Six seeds
passed 1,812 route visits in the local run.

Set `OPEN_CAPTIVE_FLIGHT_SWEEP_SAVE_DIR` to an empty local temporary directory
to also save and reload the first state of each flight phase and two active
orbit positions. Each restored state is compared through 32 further updates.
Temporary files are removed after each checkpoint. Six seeds passed 14,496
checkpoints locally.

The landing audit distinguishes a deferred placement-clock pass from a pending
group placement or other runtime event. A deferred pass remains a failed live
setup check. The report retains the ring offset in the local process output.

The audit also rejects abnormal process exits, contradictory success reports,
and successful exits without the native route completion message. Missing
landing markers are reported separately from failed live walks.

The live setup-walk verifier can wait up to 256 native ticks when its initial
terrain search finds no path. A path discovered during the wait is replayed
from the original state with the same bridge carried into movement. Failed
ticks and unreached waypoints still fail the check. The first-base fixture
compares a two-tick wait replay with individual native ticks on a separate
copy. This verifies the wait replay machinery; a naturally opening path
remains to be demonstrated on a generated route.

For seed 65535 route 59, the local original comparison found 1,822 static
reachable cells in both maps, zero graph differences, and an unreachable
waypoint in both. The audit labels this case separately and still fails the
live setup requirement. Dynamic reachability remains unverified.

With --explain-setup, the audit tries to find a path on a copied runtime
after each successful tick, up to 256 ticks or the first stop. The report
includes elapsed ticks, path availability and the stop result. A path found
by this diagnostic still requires a successful live walk.

Loading an active native dungeon validates its handoff even when all route
identity fields are absent. An unverifiable handoff stays paused so the player
can load an earlier save. The route 1 check exercises both a modified handoff
and a handoff with the route identity removed.

Quick-load notices now report an unverifiable route when loading leaves
the dungeon paused. The isolated save round trip checks that a mismatched
route pauses and retains its identifier for recovery.

Map-dependent placement countdowns now use the unpacked local CAPPO table
when both the table entry and current map cell avoid external handlers.
The full placement pass remains atomic when another record needs an effect.
Build a shared library from src/data/captive_cappo_spawn_data.c with the
project include directory and run tools/verify_captive_placement_map.py with
the local CAPPO executable and library path to compare synthetic records in
Unicorn. The local run compared 1,255 updates without differences.
The three-seed landing audit still reports pending placement passes.

The map-dependent placement adapter also handles plain directional moves
whose destination requires no further handler. The local synthetic oracle
compares record and map state across all four directions. The latest run
matched 3,204 countdowns, including 1,934 moves. The strict landing audit
still stops on other placement cases.

The directional countdown adapter now handles additional plain cell
classifications in dungeon modes 1, 2 and 3. Special classifications remain
deferred. The local synthetic oracle checks all destination byte values in
each direction and mode, alongside randomized cases. The latest run matched
2,318 countdowns, including 885 moves. The strict landing audit remains
under test for other placement cases.

Flagged placement records can now clear the map marker for the verified
index-FE return cases. The pass stages both the ring and map, committing
only after every record succeeds. Tests cover rollback after a later
pending record. The local oracle matched 2,844 updates and map states.

Placement movement now reuses the dungeon step classifier and its saved
position records. The local oracle relocates the lookup segment and tests
synthetic position banks. It matched 4,436 updates, including 2,534 moves.
Build its shared library from both captive_cappo_spawn_data.c and
captive_spawn_dispatch.c. Other placement handlers remain deferred.

The verified 74E4 continuation can allocate a 50h position record and
mark its map cell. The bridge stages position records with the map and
placement ring, and save validation accepts the two verified marker changes.
The local oracle compared 4,514 updates, including both position banks.
Tests cover allocation, rollback and marker save/load. Strict landing
checks still stop at other placement handlers.

Mode-three placement turns now follow the 3Ch/3Dh continuation.
The local oracle includes all flag values for both cells across three
modes and matched 5,214 updates. Strict landing checks still stop at
other placement cases.

The live 50h position bank now advances verified unflagged countdowns
and clears expired map marks. Branches requiring an additional effect
remain deferred. The local idle-countdown oracle compared 299,008
synthetic cases, with sound and redraw calls intercepted at their boundaries.
Save tests cover the reverse marker transition.

Marked destination movement can now advance when the placement record's
sign flag makes the 4E76 continuation return immediately. Other marked
destinations still defer. The local CAPPO oracle matched 6,353 countdowns,
including 4,242 moves, with no differences. The three previously stopped
routes advance further before reaching another pending placement effect.
The strict landing audit remains incomplete.

Focus and minimize events reanchor the native flight and probe clocks.
This also covers a suspended host that delivers loss and gain in one event
batch before the next simulation frame. The local flow check queues both
events during a reveal and rejects advancement beyond the elapsed time.
Native dungeon and movement clocks are also reanchored on focus transitions.
The SDL flow check models a stale clock followed by focus gain and immediate
resume, and checks that suspended time is excluded.

The party selection helper resolves CS:5626's direction-dependent slot
permutation and CS:93D9's selector lists. It accepts the live slot order and
inactive-record mask explicitly. A local Unicorn comparison covered 24,576
combinations without differences. Run
`tools/verify_captive_party_selection.py` with the local CAPPO executable
and a shared library built from `captive_cappo_spawn_data.c` and
`captive_spawn_dispatch.c`. The placement event still needs authenticated
live record state and its remaining effects before this helper can resolve
the paused routes.

The native droid panel now retains the CAPPO DS:8DBD slot-to-record
permutation. Dragging between tabs provides a desktop input for swapping
slots. Selection and inventory remain bound to the droid record. State
extension 18 and portable save version 10 store the permutation, validate
it on load, and default older saves to the initial order. SDL flow checks
exercise swaps in both directions. The original CAPPO interaction uses its
own control bank, so the drag gesture is an input adaptation.

### Native orbit cursor coordinates

The orbit status area now displays the map cursor in west/east and
north/south units. CAPPO's D50B/D521 word shift and clamp and D1DD
three-digit conversion determine the values. The native display uses the
cursor coordinates consistently, including when a landing marker is selected.
The original mouse path can supply a separate screen-position adjustment.

The local verifier compares 5,000 cursor labels with CAPPO's D533 routine,
including the cursor position recorded for point 1. Run
`tools/verify_captive_cursor_label.py CAPPO.EXE LIBRARY`, with a shared library
built from `src/engine/captive_navigation_labels.c` and the project include
directory. This verifies the keyboard cursor path. CAPPO's mouse path can
supply an additional screen-position adjustment and remains unverified.

### Map cursor boundaries

Pan and zoom now store the clamped cursor returned by CAPPO's D533
conversion. Reversing direction at the map edge responds immediately.
Desktop drag and click centering saturate large displacements before the
word conversion to avoid wrapping. The cursor verifier also compares both
stored axes with CAPPO over 5,000 cases.

The local static comparison can summarize the minimum number of blocked
steps along any in-bounds route using `--explain-connectivity`. It minimizes
blocked steps first and path length second. A blocked step is not evidence
that the cell can be opened or that the live waypoint is reachable.
For seed 65535 route 59, both graphs require at least two blocked steps,
and the directional comparison has no differences. The live audit remains
failed until a genuine runtime route is demonstrated.

### Loaded route verification notice

A navigation save can contain a structurally valid flight token that names
the wrong point. Loading falls back to the holomap when route verification
fails and displays a verification warning. The SDL flow check exercises this
fallback. The save format is unchanged.

The Continue menu also prioritizes route verification warnings over the
alternate-save notification when both apply. The SDL fallback check covers
this ordering.

### Linked landing exits

Landing recovery now checks occupancy at both the entered cell and the
destination of a linked passage. This matches the guarded movement check.
The SDL flow check covers an open link with a blocked destination.

### Return preview interaction

Rendering and hit testing share the temporary return-camera origin. While
the preview is displaced, adjacent door, wall and iris clicks are
suppressed to avoid operating a control at the hidden party position.
Turning or moving clears the preview. The viewport and camera tests cover
both displaced and normal origins. Original input behavior during this
temporary preview remains unverified.

### Structured setup-wait diagnostics

With `--explain-setup --json`, the landing audit includes the wait duration,
path availability, length and bridge result for each attempted setup wait.
For seed 65534 route 123, both static graphs agree and require at least two
blocked steps. The native wait stopped at a runtime event after 101 ticks
without finding a path. This remains a failed live setup check.

### Expiration on ordinary floor cells

The placement pass now retires a timed slot when its origin is a low-code
cell for which CAPPO's 71B1 branch returns without a redraw. Other expiration
effects remain deferred. The local `tools/verify_captive_floor_expiry.py`
compares the record and map against CAPPO in Unicorn, including map edges.
It compared 5,888 cases without differences. Supply a local DOS ZIP and a
shared library built from `captive_cappo_spawn_data.c` and
`captive_spawn_dispatch.c`. The four previously failing route checks still
fail, so this change does not establish their reachability.

### Deferred placement diagnostics

The landing audit distinguishes expiration effects, pending redraws and
position effects from invalid records. These labels describe the first
unhandled branch and do not imply that the placement was processed.
The unit test covers each label. The targeted audit still reports a source
marker for seed 22 route 23 and pending redraws for seed 30 route 8 and
seed 36 route 125.

### Expiration on 1Bh cells without a matching position

The 71B1 branch also returns without a redraw on a 1Bh cell when the
2331 lookup finds no matching position in the 1Bh bank. Matching positions
and unavailable banks remain deferred. The floor-expiry comparison covers
the empty-bank case in addition to the ordinary cells, for 6,144 cases total.

### Mode-dependent expiration and placement context

Cells 2Ch and 2Eh also return without a redraw in dungeon mode 3.
The floor-expiry comparison now covers 6,656 cases and four matching-position
redraw boundaries. Other modes remain deferred.

With `--explain-setup --json`, the landing audit includes the position,
source, flags, timer and map byte from the last committed state at a deferred
placement. Earlier changes within the atomic pass are not reflected in this
snapshot. The diagnostic is intended for local investigation and does not
include original media.

### Pending redraws that retire a placement

The placement pass now handles the 4DF3 continuation for sources above 66h
that fall through to 4E1D. It clears the pending flag, appends the two-tick
placement from the CAPPO data at A15E, advances the ring cursor and retires
the current slot. The existing special continuations remain separate.
For sources at or below 66h, the same continuation is supported when the
origin cell has a verified no-redraw return. Other map effects remain deferred.

`tools/verify_captive_pending_redraw.py` compares 2,048 individual updates
and 256 complete ring passes with local CAPPO in Unicorn. Drawing is disabled
in the oracle. The comparison covers slot contents and cursor, including
ring wraparound and full rings. It uses the unpacked module's initial A15E
data. It does not establish that all runtime paths leave that data unchanged.

Seed 30 route 8 and seed 36 route 125 advance past the previous pending
redraw boundary. Their live setup walks still fail at an occupied step.
Seed 22 route 23 remains deferred on a source marker.

The pending-redraw comparison also covers the no-redraw map branches for
low sources. Setup diagnostics report exhausted actor replans with the
blocked cell and goal. In the two routes above, the actor occupied the
setup goal itself after 257 replans.

The audit now classifies occupied goals separately from unreachable terrain.
An attempted native step onto an occupied setup goal displays a notice.
The notice offers landing abandonment only when the orbit can be restored.
The eight-seed landing audit with save checks verified 80 landing save/load
round trips. Six marked routes still failed their setup checks.

### Positioned placement updates

The 70h continuation now handles nonmoving updates on unmarked cells.
The 70h and 72h moving continuations also handle unmarked 22h/23h
destinations, where 4D86 skips the additional map effect. Other positioned
effects remain deferred. The local placement-map comparison covers 7,885
updates, including these branches, without differences. Drawing is disabled
in the CAPPO oracle for this comparison.

The 70h/72h moving continuations now also accept unmarked destinations
when the step has no additional flag continuation. At the outer placement
pass, 929Bh is clear and 985Ch returns without changing the map. The local
comparison covers 12,779 updates without differences. Marked destinations
and moves requiring additional flag effects remain deferred. The expanded
landing audit still reports placement stops and failed return walks.

The 72h source bypasses the flag continuation at 4D18. The 70h source
can advance when the destination does not require the additional 4E54
continuation for low codes 0 or 7. The local comparison now covers 13,248
matching updates. Remaining marked destinations and flag effects defer.

Marked destinations also advance for 70h/72h records with the sign flag
set in byte 3. The 4E76 continuation returns immediately for those records.
The local comparison now covers 15,513 matching updates. Active interactions
and additional flag continuations remain deferred.

Source 70h also handles low-code 7 destinations through the existing
position-bank update. Plain 40h/48h cells reverse direction and update the
position bank. Other low-code 0 destinations remain deferred. The local
comparison covers 15,601 matching updates with drawing disabled.

The reversal continuation also handles 50h/58h and eligible marked cells.
The local comparison exercises position-bank states and covers 16,156
matching updates with drawing disabled. Active interactions remain deferred.

The 4D3F reversal applies to all source classes except 72h, which bypasses
the flag continuation. The local comparison now covers 16,387 matching
updates across source classes, with drawing disabled.

### Expanded native landing audit

The audit's `--check-reentry` option requires walked-edge GM reentry evidence
and reports how many checks used a simulated return clock. Panel passage
checks now advance the live runtime while an opened iris still has a blocking
animation record. Seed 22 route 123 exposed the missing wait.

The return walk check also exercises GM reentry and a save/load from the
walked edge. When the independent return clock is below phase 2, the check
uses a cloned checkpoint with a simulated phase 3 for this dispatch test.
This verifies the reentry transaction and persistence, and leaves the
unmodified walk's pause recovery check in place. It does not establish that
the clock naturally reaches phase 3 on every route.

The 0–31 seed sweep checked 4,800 routes. All 320 marked landings passed
save/load. Of these, 312 passed setup and walked-edge reentry checks, all with
the simulated clock. Eight stopped at pending placement effects. A static
path probe from the first base's phase-three entry found no reachable carve
target among its nine candidates, even when allowing door and iris openings.
This probe does not establish reachability after live map changes.

The player movement gate was also compared with local CAPPO using
`tools/verify_captive_setup_player.py CAPPO_OR_ZIP STEP_HELPER --mode dungeon --all-sources`.
Both setup and dungeon modes matched all 131,072 combinations of origin code,
destination code, direction and marker. The position-record oracle
`tools/verify_captive_step_records.py CAPPO_OR_ZIP STEP_HELPER` additionally
compares 6,528 synthetic record cases per mode against the native player gate.
These checks use synthetic record contents and do not verify their live lifecycle.

The latest local sweep of seeds 0–5 checked 900 routes. Sixty had landing
markers and all 60 passed save/load. Fifty-nine passed live setup and interior
checks. Seed 2 route 30 stopped at a source-marker placement pass. The return
check recorded 52 live returns and 7 direct returns among the 59 successful
routes. The sweep exited with status 1 because the placement remains unresolved.

The strict Mission 0001 audit was also run with navigation seeds 1, 2, 7,
31, 70, 255, 1024 and 32768, using `--check-saves --check-return
--explain-setup`. Of 1,200 route entries, 1,120 had no landing marker.
All 80 marked entries passed landing save/load, and 78 passed the live setup
and return checks. Seed 255 routes 81 and 98 stopped with an occupied setup
goal after 257 replans. These cases remain open. The audit covers Mission 0001
and does not establish later mission progression.

The live setup diagnostic now advances up to 4,096 ticks while the goal
is occupied before exhausting its ordinary replan budget. The reported
`goal_wait` distinguishes this wait from the replan count. Seed 255 routes
81 and 98 remained occupied after the extended wait. This diagnostic result
does not establish whether the occupants eventually move in the original game.

The landing notice now offers recovery only when the current state permits it.
An unavailable adjacent passage can also be reported without promising a
return to orbit.

### Marked origins in nonmoving placement updates

The nonmoving 70h branch now advances on a marked origin when the record's
high bit skips the external effect and the map offset is not FEh. The FEh
continuation and records without the high bit remain deferred. The local
placement-map oracle covers all 256 offsets in each direction and dungeon
mode. It matched 10,945 supported updates overall without differences.

The full slot pass also resolves the 70h marked FEh continuation. It clears
the map marker, retains the current slot for its next expiration and appends
the redraw placement through the ring cursor. The single-record API still
defers this case because it cannot update the ring. The local
`tools/verify_captive_marked_origin.py` compares 768 complete passes against
CAPPO with drawing disabled. Build its shared library from
`captive_cappo_spawn_data.c` and `captive_spawn_dispatch.c` with the project
include directory. The comparison covers slots, cursor and map state.

The current eight-seed audit recorded 80 save/load checks, 76 live setups,
67 live returns and 9 direct returns. Two setups stopped at occupied goals
and two at pending placement effects. Boundary recovery was available in
76 cases. The audit covers Mission 0001 only.

### Rejected directional placement steps

The full ring pass now handles a rejected 69h directional step when the
destination does not enter the separate 19h/1Bh cases. It redraws at the
original position, appends the redraw slot and retires the original slot.
The local placement verifier compares 6,567 blocked destinations and 1,030
random blocked cases with CAPPO, in addition to the marked-origin cases.
The audit now reports the record high byte, party position, destination cell
and step status for deferred placements. These values describe the local
simulation and contain no original media.

### Runtime continuity checks

The route save check compares complete creature state and the map's original
iris and GM translation fields through subsequent runtime ticks. This can
detect differences that affect later transitions even when the visible map
and actor positions initially agree.

### Expanded seed-range landing audit

The landing audit accepts an inclusive `--seed-range FIRST LAST`, combined
with any individually selected seeds. Duplicate seeds are checked once.

With seeds 0 through 31, 4 workers, and save, live setup and return checks
enabled, 320 marked routes passed landing save/load. Of those, 316 passed live
setup and boundary recovery. There were 281 live returns and 35 direct
returns. Four routes stopped at a pending placement pass, on seeds 27 and 30
and 31. The remaining 4,480 entries had no landing marker. These results
cover Mission 0001 and do not establish later mission progression.

Run locally with the native executable and local data directory.

```sh
python3 tools/audit_captive_landings.py "$GAME" "$HOME/.opencaptive" \
  --seed-range 0 31 --jobs 4 --check-saves --check-return --explain-setup --json
```

A nonzero exit indicates a failed or timed-out route. Reports can be large
and the full range runs many separate game processes.

### Walking checkpoints

Live setup audits now save and reload an intermediate walking state before
the map handoff, when the walk has an intermediate step. The audit reports
these routes under `walking_checkpoints`. Seeds 0 through 3 produced 40
verified walking checkpoints. Short walks without an intermediate state
may have no checkpoint.

### Movement after loading

The save audit attempts each adjacent move on separate copies of the original
and restored game states. It compares movement acceptance, position, linked
cell state and the resulting map. This includes the same occupancy guard used
by the live input path.

The audit with seeds 0 through 31 and 255 reported 323 passed routes, five
pending placement passes and two failed setup walks. No movement continuity
mismatch was reported. Entries without a landing marker are excluded from
these counts.

### Focus and saving during setup

The native setup walk now pauses on window focus loss or minimization,
including before the final dungeon runtime starts. Its pause menu exposes
the same save and load rows and slot shortcut as the live dungeon. The SDL
flow check covers focus suspension in the live dungeon and checks the setup
pause menu's disk rows using a synthetic setup state.

### Movement power validation

A connected droid with zero or invalid energy capacity cannot supply movement
power. A valid positive charge must be within its capacity. The native
movement notice points to battery use in the droid panel. Diagnostic starts
now apply the same locally decoded starting energy as the menu, while keeping
the selected audit seed.

Reserved landing and alternate setup phases also use the native pause and
disk controls. The local route check exercises the reserved handoff's pause
rows and verifies the alternate setup is recognized.

### Native startup data validation

New and continued native sessions now check that the navigation, transit and
starting-state tables decoded successfully after validating the local data
inventory. A decoding failure leaves the launcher open with a diagnostic.
New-session state is initialized only after these checks pass.

### Map discovery on floor transitions

The multi-level Captive transition path now applies the same auxiliary map
visibility rule as party relocation on arrival. The test covers neighboring
cells and the cell family that suppresses discovery. Native GM handoffs use
their separate single-level setup path.

### Unsupported navigation return selectors

A dirty return counter with an unknown selector now stops the native runtime
through the existing recovery path. Previously it reported success without
advancing the counter. The local route check verifies that this case leaves
the pending state unchanged and does not report reentry. Support for additional
selectors remains unverified.

### Flight map wheel zoom

The native flight view now accepts mouse-wheel zoom over the map, using the
same fractional wheel handling as the holomap and orbit views. The SDL flow
check zooms in both directions during flight and checks the route is retained.

### Transit save validation

Save and load validation rejects transit checkpoints whose remaining distance
exceeds the initial vector magnitude, and magnitudes outside the signed-word
range. Completed legs retain their underflow sentinel until the next leg.

### Native startup handoff

The new-game menu prepares the holomap before entering the loading state.
Loading preserves that prepared presentation and resumes its explicit target.
The SDL flow check verifies the new-game target and empty dungeon state.

Startup also requires the decoded runtime module and dungeon descriptors.
The flow check verifies that a missing module is rejected before launch.

### MIDI pitch conversion

The shared MIDI player now converts semitone note numbers to OPL frequency
and octave registers. The driver frequency table contains values wider than
the OPL frequency register and cannot be indexed directly as MIDI notes.
Unit tests check the resulting pitches across octaves. Native transitions
now select the locally supplied MIDI tracks through the shared player.
The mixer queues a bounded amount of audio according to device consumption,
so playback timing is independent of the display frame rate. A local render
of GENBASE, HOLOMAP and COMPROOM produced changing, unclipped samples.
Listening verification of the full mix remains open. The optional live DOS
session retains ownership of its own audio.

### Landing audit, seeds 32–63

The local Mission 0001 audit examined 4,800 routes across 32 seeds.
Of these, 4,480 had no landing marker. All 320 marked routes passed
save/load checks. Of those routes, 312 passed live setup and boundary
recovery checks, with 268 live returns and 44 direct returns. No edge
roundtrip mismatches were reported.

Eight routes remain unresolved. Two failed the static setup walk (seeds
36 and 47), three could not reach a setup waypoint (49, 52 and 54), and
three stopped at a pending placement pass (51, 52 and 58). The audit
exited with status 1. These results cover the sampled seeds and Mission
0001 only and do not establish full campaign playability.

Reproduce locally with `tools/audit_captive_landings.py`, the native
executable, the local data directory, and `--seed-range 32 63 --jobs 4
--check-saves --check-return --json`. Keep reports and original data local.

Use `--summary` in place of `--json` for aggregate counts and the seed
and route numbers of unresolved checks. The command retains the audit exit
status.

### Recovery from a damaged save preview

Current checksummed saves can be loaded when only the optional preview
signature is damaged. The preview remains unavailable until replaced. The
thumbnail writer can now replace a damaged signature when the preceding
payload checksum is intact. The loader still requires an intact payload checksum and an exact
trailer size. Legacy saves retain their existing signature checks.

The save tests cover recovery and payload corruption. The native SDL flow
and transit restart checks also pass with the local data.

### Landing audit, seeds 64–95

The local Mission 0001 audit checked 4,800 routes. Of 320 marked routes,
all 320 passed save/load checks and 311 passed live setup and boundary
recovery. There were 279 live returns and 32 direct returns, with no failed
edge roundtrips. Nine routes remain unresolved

- Static setup walk failed for seeds 64, 73, 86 and 91.
- A setup waypoint was unreachable for seed 77.
- Live setup stopped at a pending placement pass for seeds 75, 78, 85 and 95.

The audit exited with status 1. Run `tools/audit_captive_landings.py` with
`--seed-range 64 95 --jobs 4 --check-saves --check-return --summary` to
repeat the check locally. The sample covers Mission 0001 only.

### Pointer motion recovery

The navigation motion accumulator now resets if it contains a nonfinite
value, allowing subsequent valid pointer events to work. Invalid incoming
events leave a valid accumulator unchanged.

### Flight cadence verification

The route checker now runs each selected flight with the local transit tables
at virtual 30 Hz and 144 Hz rendering cadences. It compares arrival ticks,
ship coordinates, heading and target. The unit test also covers 60 Hz and
75 Hz with synthetic tables and routes from both point sets and the reserved
destination.

The local Mission 0001 seed-zero audit passed all ten marked routes with
save/load and return checks. This verifies scheduler consistency for the
sample and does not establish original DOS timing parity.

### Flight checkpoint continuity during route audits

With `--check-saves`, the landing audit now saves and reloads at each flight
phase change and every 127 updates, then compares 32 subsequent updates.
It also checks an active orbit leg. A missing continuity result fails the
route check. The JSON report lists the verified routes under
`flight_checkpoints`.

The local Mission 0001 seed-zero audit passed all ten marked routes with
these checks enabled. The checks exercise saved simulation state and its
continuation, including the transit schedule.

### Live setup failure reporting

A failed setup walk is now reported as a setup walk failure. The landing
audit distinguishes an explicitly reported missing static path from a live
placement interruption. A local check of seed 75, route 143 still stops at
a source-marker placement effect. This effect remains deferred, so the
route is not verified playable.

### Host clock resets during play

When the host clock moves backwards, the native tick and movement clocks
reanchor their timestamps while retaining the partial simulation tick.
Tests cover the next tick and movement cooldown after the reset. Elapsed
time during a clock reset is discarded.

### Held dungeon movement

Held keyboard and mouse movement now becomes eligible again when the native
movement cooldown expires. Blocked attempts retain a short retry delay.
Turning retains its separate repeat timing. The initial mouse hold delay
is unchanged.

### Return-map checkpoint continuation

The save-load integration test now opens a passage through the native
return-map bridge, saves during phase four, and checks the restored frame
and passage state. It also compares a phase-two map step after loading
with the same step from the original in-memory state. The map tables in
this test are synthetic.

### Flight vector validation in saves

Prepared flight legs must retain a normalized signed 16.16 vector.
Save writing and loading reject vectors with an out-of-range component,
no unit major axis, or an invalid zero-distance representation. Phase one
continues to require an unprepared zero vector.

### Restored discovery masks

Applying a discovery mask now clears a selected holomap destination if its
marker is no longer discovered or its route is unavailable. The reserved
destination also requires a valid reserved point. Tests cover both point
sets and the reserved destination.

### Foreground object compositing

The native viewport now masks distant creature pixels behind the opaque
pixels of nearer projected objects. Object drawing and masking share the
existing compatibility projection and source frames. The test checks both
opaque and transparent object pixels. Original object projection geometry
remains to be verified.

### Setup connectivity recheck

The local live setup audit for seeds 36, 47 and 77 checked 450 routes.
Twenty-seven marked routes passed. Two stopped with an occupied setup goal.
For seed 77, route 76, the original and native static movement graphs matched
with zero differences. Both required at least two blocked steps to reach the
waypoint in that static model. This comparison does not establish whether
later runtime changes or other interactions can make the waypoint reachable.
The audit still reports the route as failed.

### Flight word boundaries

Ship coordinates and the offset approach target now use explicit signed
16-bit word conversion. A boundary test covers a target crossing the signed
word limit and verifies the resulting heading and saved-target validation.

### Restoring discovered flight destinations

Navigation and dungeon saves now restore a flight or orbit token only when
its route is still discovered under the restored discovery mask. The shared
route check covers both point sets and the reserved destination. Invalid
tokens fall back to the existing map or dungeon recovery path.

### Dungeon orbit recovery

The pause-menu return to orbit also checks the current discovery mask.
The orbit save round-trip check exercises a removed discovery and verifies
that recovery falls back to the holomap.

### Side ornament compositing

The native creature pass now respects opaque pixels of nearer side-wall
ornaments, including pixels extending beyond the wall descriptor. Rendering
and occlusion share the ornament bounds. A synthetic test covers transparent
and opaque icon pixels. Original ornament projection geometry remains
unverified.

### Placement at the party position

The local CAPPO oracle in `tools/verify_captive_placement_party_marker.py`
checks the isolated 4E76 continuation when the slot matches the party and
the 8D7B busy word is set. Across 512 cases, the redraw gate controls the
flag toggle and the map marker stays unchanged. The slot pass at 5042 sets
the redraw gate while scanning. The busy word is set by a separate routine
and reset during initialization. Its live lifecycle is still unported, so
this result does not resolve ordinary source-marker events.

### Held mouse turns during movement

Held mouse turns use the same 75 ms repeat delay as keyboard turns, even
when a simultaneous movement is cooling down. Held steps still follow the
movement cooldown. Keyboard tests cover both cooldown states.

### Floor control clicks

The native viewport now accepts clicks on a forward button or panel drawn
on the current cell's floor when no wall is directly ahead. The renderer
and hit test share the floor bounds. Side controls still require a wall.
The floor projection follows the existing native presentation and remains
unverified against the original runtime.

Locked irises now use the same frontal control projection and hit area as
walls. The nearest frontal ornament is drawn after the floor pass in both
viewport renderers, preventing that pass from hiding it. Synthetic tests
cover the wall, floor and iris hit areas and the two renderers. The exact
original ornament placement remains unverified.

### Single-press dungeon interactions

The interaction keys F, Enter and keypad Enter now ignore host key repeats
in the dungeon. Repeated host events are discarded before replay recording.
Movement retains its separate simulation-controlled repeat cadence.

The shop sign directly ahead can also be clicked to open the existing shop
interaction. Hit testing shares the native object projection and replay uses
the same interaction path. Tests cover all four facing directions and reject
clicks during displaced camera previews.

### Occupied setup goal diagnostics

The local landing audit with `--check-setup --explain-setup` now reports
the number of occupied-goal samples, changes in the occupying creature-list
slot, and the final runtime group binding when available. Slot stability alone
does not establish that the original runtime would leave the cell occupied.
For seeds 36 and 47, routes 125 and 12 respectively retained the same native
slot through 4,096 waits. These routes still fail the live setup check.
The extended trace also reports timer changes and the map's occupancy bit.
Both routes retained the occupancy bit while the bound group's timer changed
on each sampled wait. This rules out a completely frozen group timer in these
native runs. It leaves original-runtime reachability unresolved.

### Navigation stability checks

The flight turn step now rejects odd target headings before mutating the
heading. Native target headings are even, and a turn clears the low bit,
so an odd target could otherwise prevent alignment indefinitely.

Local flight sweeps for seeds 2, 47, 511 and 65535 each verified 302 route
visits and 2,416 save checkpoints. A separate landing audit for seeds 5–12
checked 1,200 routes. Eighty had landing markers and passed landing save/load.
Seventy-nine passed the live setup and interior walks. Seed 10 route 42
stopped at a destination-marker placement event and remains unresolved.

### Immediate setup handoff and short interiors

The live audit now performs the setup handoff before testing interior
movement when LAND starts directly on the setup trigger. It also exercises
the longest available path up to 64 steps when the generated component is
shorter than eight steps. The reported step count remains visible.
Seed 22, route 123 passes the handoff, interior, return and save checks.
Across seeds 16–31, 154 marked routes passed and six remain unresolved.
All six stopped at placement events, including seed 24, route 74 during
the interior walk. All 160 marked routes passed the landing save check.

### Initial party slot order

The native Captive session now starts with CAPPO's observed DS:8DBD
permutation, 3/2/1/0, and selects the first displayed record. Older saves
without the party-order extension retain the identity mapping used by earlier
OpenCaptive versions. Current saves preserve their explicit permutation.

The landing audit with `--explain-setup --json` also reports the potential
party-selector match mask for deferred placement passes. It uses the live
facing and slot order. The mask does not establish each original record's
runtime status or resolve the deferred effect.

### Landing sweep with the initial party order

With the initial 3/2/1/0 party order, the native landing audit covered
navigation seeds 0–31 and 4,800 routes. All 320 marked routes passed landing
save/load. 312 passed the live setup, interior and return checks. Eight
stopped at pending placement passes at seed/route 2/30, 10/42, 24/57, 24/74,
27/4, 27/19, 30/8 and 31/90. These failures remain open.

The placement pass now handles a marked cell when the party is elsewhere.
The original returns before selector matching in this case. The local
CAPPO check covers 1,024 combinations of source codes, coordinate mismatches
and busy-word states. Selector checks at the party position use the current
facing. A repeat of the 0–31 sweep still found eight unresolved routes,
with the party on the affected cell or destination. Their remaining
continuations require further verification.

The placement trace now reports the selector actually passed to 8933h
and whether the party occupies the target. For routes 10/42 and 24/57
the party is at the target. Both moved and unmoved slots use the updated
table selector before the party check.
The other six routes have the party at the source. Potential matches
are reported without assuming that every record is active.

Reveal saves now verify that the stored interpolation can originate from
an integer map position with the original step calculation. A trajectory
that merely ends near the selected point is insufficient. Tests cover
generated checkpoints and a modified fractional step.

Current-format save regression coverage now exercises all 24 iris indices.
Each panel is saved after two inputs and the restored panel's response to
each possible next input is compared with the original state. This checks
persistence and continuation for those checkpoints using synthetic panels.

### Sanitized native flow verification

The Debug build with address and undefined-behavior sanitizers passed all
88 CTest tests and the local native flow and transit-restart checks on
macOS. The flow uses isolated temporary saves. To repeat it after building
with `OPENCAPTIVE_SANITIZERS=ON`, run
`ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 python3 tools/verify_captive_local_flow.py DATA_DIR BUILD_DIR --timeout 240`.
This does not cover every generated landing route.

### Return counter wrap

A dirty return word is now dispatched even when the special counter has
wrapped to zero. The route check compares the following tick with the native
dispatcher, including the marker count and cleared dirty word. This prevents
a wrapped checkpoint from remaining pending indefinitely.

### Unflagged placement at a marked cell

An unflagged 70h record no longer stops the native placement pass when
the party is elsewhere. CAPPO's 8933h returns before its position effect
in that case. The same-position and unknown-position cases remain deferred.
The optional `--library` mode of
`tools/verify_captive_placement_party_marker.py` compares 8,192 complete
native passes against local CAPPO across map positions and directions.
Several observed campaign stops involve 69h records or occupied passages
and remain unresolved.

### Interior audit failure attribution

The landing audit now distinguishes a placement pass that interrupts the
sustained interior walk from one that interrupts the setup walk. For seed 2,
route 30, setup without the interior check reached the waypoint in 53 steps.
The sustained interior check stopped at tick 60 on a pending placement pass.
The original continuation for this occupied source still needs implementation.

### Expiring passage placements

The native placement pass now handles a timed low-source placement opening
an eligible passage when the party is outside the adjacent cases and the
live group chain contains no group at that position. The map, placement
ring and four passage records commit together. Unknown or occupied group
lookups remain pending for the additional 8933h effects.

`tools/verify_captive_expiring_passage.py` compares 256 isolated openings
against local CAPPO, including the placement ring, map and passage records.
The fixture uses the last placement slot to isolate the opening from later
slot scans. C tests also cover rollback and occupied group lookup. The
adjacent-party and occupied-group continuations remain incomplete.

The pass also resolves 98E8's neighbour lookup when the selected position
has no group and no active party selector match. At the source position it
checks the 9C74 writer selector before opening. The oracle varies party
order, facing and inactive records, and stops if an active party or group
effect is reached. Actual matched-party and occupied-group effects remain
pending. Neighbour lookup follows the original byte arithmetic, with the
horizontal test taking precedence.

The pass also handles a group whose instances cannot match the 93D9
selector. It commits the 29F3 header flags and 5D13 dispatch bit with the
map, ring and passage bank. The source template reuses the selector
restored to four by 98DE; the neighbour receives its selector from 98E8.
Matching instances now also run through the 8A57/8D92 path when every
selected instance returns without damage. The 8D8B stream advances once
per group. The signed low byte of DX can skip 8D92, and 5E91 advances
only when that routine is called. A damage result or a special-mode
continuation still defers the whole pass. Both streams and group flags
commit atomically with the passage. The new 5E91 stream is saved in
runtime version 17 (CDRC). Older saves initialize this previously
unrecorded stream to zero. The local
`tools/verify_captive_empty_group_effect.py` probe checks the original
header and dispatch effects in 256 isolated executions and matching
no-damage effects in 128 further executions. C tests cover commit,
damage deferral, the signed-DL skip and rollback after a later failure.

The eight previously stopped routes were rerun with live setup, interior
and return checks. Seeds/routes 2/30, 10/42, 24/74, 27/4, 27/19 and
31/90 passed. Route 24/57 still reached a sealed interior boundary after
4096 ticks. Route 30/8 remained blocked by a mobile actor at the setup
goal after 4096 ticks. These results cover the selected routes only.

### Native combat and group retirement

When the existing combat path kills a bound instance, the native schedule
records its HP as zero and excludes it from subsequent placement resolution.
A group stops dispatching after its last instance is retired. The map marker
is cleared when no other group or actor occupies the position. The existing
schedule snapshot retains the change across save/load. The compatibility
respawn timer is disabled for retired instances. Original CAPPO combat
effects and group behavior after casualties still require verification.

The regressions check group retirement over 300 ticks, placement filtering,
and save/load after single and partial group kills. This integrates the
existing native combat model and does not establish exact CAPPO damage behavior.

### Save continuity at every setup step

The landing audit accepts `--check-every-step` to save and reload after
each live setup movement, including the final handoff. It uses an isolated
temporary directory and verifies that the number of successful round trips
matches the number of steps. This option also enables the setup and save
checks. For local seed 2, route 30, all 53 setup steps passed. The separate
sustained interior walk can still encounter a pending placement event.

### Rejecting inconsistent dungeon routes on load

The native load wrapper now resolves and validates a dungeon route on the
staged state before replacing the current game. An explicit route index
must remain valid; older saves without an index can still resolve it from
the handoff. The first-base save audit writes a structurally valid save
with an inconsistent route, confirms the file decodes, and checks that
loading it leaves the current game and actor and puzzle lists unchanged.

The per-step landing audit also requires the iris checkpoint count to match
four saved inputs per opening. This catches missing iris checks even when all
walking checkpoints pass. Local seed 2, route 30 passed the combined audit.

### Checking a carve before starting its timer

The native click handler now checks the complete auxiliary-map path before
starting the timed carve. It refreshes the bridge when the dungeon generation
parameters change. An invalid or cyclic path leaves the previous clock,
position and camera state intact and shows a notice. The entry tick repeats
the check before changing the map. The local carving check exercises an
invalid path and verifies that the click preserves the previous state.

### Resuming the interactive transition after a load

The save continuity audit now runs both copies through the same transition
function used during play. It compares carving frames, transition failures,
camera updates, runtime snapshots and map state over up to 64 ticks. The
warm-bridge check remains in place to detect stale transient workspace.
Local flow and transit-restart checks passed.

The recovery audit also constructs synthetic return-clock phases. Some
synthetic positions cannot complete a carve. The resume comparison now
accepts a matching transition failure only when both copies roll back to
the same runtime and map state. It still rejects mismatched outcomes and
invalid bridge scans. This checks recovery consistency, not successful
carving of an invalid path.

### Natural walking after a completed carve

An exploratory first-base check attempted to walk from the actual completed
carve to the return edge, retaining the live return clock. The first tested
origin at (18,10) had four adjacent 26h cells, all rejected by the current
movement gate. This does not establish whether the original permits that
walk. The existing reentry test still uses a relocated checkpoint, and
natural carve-to-edge traversal remains unverified.

The local CAPPO player-continuation oracle now includes 26h and 27h.
All 224 combinations of destination, direction, facing and marker matched
the native movement result. The 26h observation above therefore has direct
support at the player-movement boundary.

The direct movement verifier now uses the dungeon-phase continuation for
live movement checks. The previous comparison used the helper's sign bit
alone and reported false differences for statuses accepted by the caller.
The revised run compared 444 direct cases and 4,096 dungeon cases with zero
differences. Record-dependent cells still require their separate checks.

### Rejecting inconsistent flight checkpoints on load

The interactive loader now validates a saved transit or orbit against the
restored point table, discovery mask and native flight tables before replacing
the current session. A local phase-one checkpoint test changes the destination
while retaining a structurally readable save. The loader rejects it and leaves
the current game unchanged. Valid checkpoints continue to load.

### Landing recovery before droid initialization

The terrain-only exit probe now supplies a positive energy capacity as well
as energy to its temporary roster. This keeps an uninitialized or zero-capacity
droid from making an otherwise usable passage look stranded. The linked-exit
check covers both an empty roster and an active droid with zero capacity,
and confirms the live roster is unchanged.

### Save checksum verification

The current save CRC uses an immutable four-bit lookup table. The on-disk
CRC-32 remains unchanged. Tests compare it with the standard check vector
and an independent bitwise implementation across a buffer boundary. The
save loader is also tested against modified version fields on current saves.

### Additional landing setup sample

For Mission 0001, seeds 61–70 were checked with live setup and save/load.
Of 1,500 routes, 1,400 had no landing marker. 99 of the 100 marked routes
passed. Seed 64, route 142 stopped at a deferred runtime placement pass.
This sample does not verify return walks or campaign completion.

Run `tools/audit_captive_landings.py GAME DATA --seed-range 61 70
--check-setup --check-saves --jobs 4 --summary` locally to repeat the sample.

### Navigation return counter sequences

The local CAPPO comparison now follows 570 route and counter cases through
10,725 dispatcher calls. It covers every numbered route, table boundaries,
reserved selection, marker types, seed and counter wrap, and dirty clearing.
The comparison stops at an external dispatch boundary or when dirty clears.
It checks dispatcher words and marker flags, not a complete live campaign.

### Walked return clock diagnostics

The landing audit now reports the return clock phase observed at the walked
edge before any simulated reentry. For Mission 0001 seeds 61–63, 29 of 30
marked routes passed per-step saves and the interior walk. All 29 reached
the edge with clock phase 0, so strict live reentry was unverified. Seed 62,
route 111 stopped at a deferred runtime placement pass. The audit exited
with status 1.

Reproduce locally with `tools/audit_captive_landings.py GAME DATA
--seed-range 61 63 --check-every-step --check-interior --check-reentry
--jobs 3 --summary`. The phase report describes the tested walk and does
not establish that a natural return can be initiated.

### Marked origins for 6Dh and 6Eh

The placement pass now handles the nonmoving 6Dh/6Eh branch at an
FEh-offset marked origin. CAPPO clears the map marker and returns without
appending a redraw slot. The surrounding pass clears the record's sign bit.
The synthetic pass test checks the ring and map changes. Run
`tools/verify_captive_marked_origin_6d6e.py LOCAL_CAPPO` with Unicorn
installed to compare 162 isolated original continuations. Other source-marker
effects remain deferred.

The marked-origin pass now covers all high record codes at FEh for
nonmoving selections. Codes 6Fh and 71h, and 6Ah with a nonzero
fourth byte, skip selection before reaching the marked-origin branch.
The full-pass oracle in `tools/verify_captive_marked_origin.py` compares
4,131 high-code cases including the resulting slot ring and map.
Drawing is disabled in this comparison. It does not establish parity
for party-position effects or other marked origins.

### Unmatched party at a marked origin

An unflagged 70h record can now advance when the party occupies the origin
but no active slot matches the selected list. The local party-marker oracle
compares 720 such full passes with varying facing, selector and inactive
masks. Matching and unknown party states remain deferred. The synthetic
test also checks that a matching party still stops the pass.

### Save verification across linked cells

The per-step save check compares the actual movement result on the original
and restored states, including facing, link retirement and changed map codes.
A linked step can end outside the adjacent cell. The previous check incorrectly
rejected that result. Seed 2 route 30 now passes the interior and per-step save
checks. Its phase-three return walk remains unreachable from the chosen end
point in the current graph, so the complete return check still fails.

### Turning after a return interaction

A recorded north-edge interaction now resumes when the return clock becomes
dispatchable even if the party has since turned or moved. The original
dispatcher reads the dirty word and clock without rechecking the position.
The walked-edge check turns the party before exercising the pending handoff.
Explicit orbit recovery remains restricted to its validated position.

### Reloading a turned-away return

A saved dirty edge request with no special-group counter restores the pending
return after route validation, even if the party has turned or moved. The
recovery menu remains available only at the validated edge position. The
walked-edge check now saves and reloads a south-facing pending request before
testing its handoff. A dispatchable clock is still required for reentry.

A pending edge request also waits for any active special-group counter.
The normal dispatcher advances that counter. Attempting an immediate edge
handoff during the count could otherwise pause the runtime on a refresh
boundary. The walked-edge check verifies that a pending counter leaves the
request unchanged until the dispatcher can finish it.

The movement recovery update now retains a recorded pending edge request
when the party takes another step. Previously the update cleared the
presentation token while leaving the dirty word set. The walked-edge test
tries a guarded step on the restored checkpoint before completing the
handoff. Explicit recovery remains limited to the recorded edge position.

### Interior waypoint selection for return audits

When checking a round trip, the interior walk prefers a waypoint with a
static path back to the recorded return edge. The probe walks the candidate
path on a copy, including link retirement, before checking the directed
movement graph. If no such waypoint is
available within the walk limit, the interior and return checks still run
separately. Live ticks can change the map after this probe, so only the
subsequent walked return establishes a successful round trip. When the
initial return corridor is closed, the live check advances up to 256 ticks
and replans. Seed 2 route 30 now completes the return after seven ticks of
waiting, with save checks on each walked step.

### Initially isolated interior checkpoints

The live interior audit now advances up to 256 ordinary ticks when no
interior waypoint is initially reachable. It resumes only after a legal,
unoccupied adjacent step is available. The tick may instead stop on an
unsupported placement event. The wait does not create or alter passages.

A full audit of seeds 0, 2, 22 and 73 covered 600 routes. Of the 40 routes
with landing markers, 26 passed the complete walked return check. Six stopped
in the interior, six failed the return walk, and two stopped on a placement
pass during setup or interior walking. These are audit outcomes, and do not
establish full playability for the remaining routes.

### Fresh interior movement comparison

The optional local movement oracle accepts `--all-cells --live-interior`
with GM selector 0. It compares the powered native phase-three gate against
CAPPO's movement helper and the special statuses accepted by the player
continuation. It starts with a fresh map and fresh step records, so it does
not cover changes made by live scans or occupied actors.

Six locally generated maps (48,000 directed steps) matched the original
classification. This comparison supports the static gate and leaves the
live placement and isolated-landing failures unresolved. No original files
are written by the oracle.

### Retrying a marker pause after turning

The pause screen offers a marker retry for source and destination marker
stops. Turn with Left/Right or A/D, then select Retry Marker. The runtime
previews the complete stopped tick on copies of the game, actors and bridge.
It resumes only if that tick can finish. The preview is discarded and the
normal game loop commits the tick. A failed preview leaves the game paused.
Other unsupported events retain the existing save/load or abandon options.

This recovery can help when facing changes the selected party records. It
cannot resolve effects that remain unsupported in every direction. No event
is skipped and the underlying placement implementation remains incomplete.

On touch and mouse devices, the marker pause also shows turn controls on
either side of Retry Marker. Select a side to turn, then select Retry Marker.
The same preview gate applies to both keyboard and pointer input.

With `--explain-setup`, the landing audit can report `marker_retry_directions`
for marker stops reached by the live wait helper. Each bit represents a native
facing for which a complete tick succeeded on a copy after turning. The
current facing is excluded. A zero mask means none of the other directions
resolved that tick. This diagnostic does not change the route outcome.
Seed 73 route 112 produced a zero mask.

The live pause now checks the three alternate facings before offering marker
retry controls. If none can complete the stopped tick, the pause reports that
no turn retry is available. The preview uses copies and leaves the stopped
state unchanged. Allocation failure while building the direction list leaves
the availability check unknown and retains the manual retry option.

### Blocked high-code placement steps

A rejected directional placement step now handles the high-code 4DEE
continuation for 67h through 72h where selection is active. The existing
short-circuit codes and special 19h/1Bh destinations retain their separate
handling. Code 6Ch toggles its redraw flag in place, while the other handled
codes append a redraw and retire the original slot.

The local full-pass oracle compared 3,330 additional high-code cases with
CAPPO. The four-seed, 600-route audit improved from 26 to 28 complete walked
returns. Eight marked routes still failed or stopped, so this does not
establish full campaign playability.

### Special 19h destination during a blocked placement

The 4DA1 selector branch now resumes 4D69 for 19h destinations when the
record is neither 70h nor 72h. Selector 4 preserves the destination row.
The direction-table comparison leaves the direction in the row register for
other matching selectors, as verified in the original full pass. The 1Bh
continuation and position effects remain deferred where required.

The local oracle compared 666 additional 19h cases without differences.
The 600-route audit remains at 28 complete walked returns.

### Special 1Bh destination during a blocked placement

The selected 1Bh continuation now checks the step bank in original search
order. If no position matches and a free entry exists, it clears the first
free entry's position before the placement redraw. The placement itself keeps
its original position for that redraw. The transaction retains bank changes
only when the complete placement pass succeeds.

The local full-pass oracle compared 1,665 additional cases, including bank
contents, without differences. All 89 project tests passed. The 600-route
audit remains at 28 complete walked returns.

### Blocked low-code placement steps

The rejected-step continuation now handles low-code records when the origin
cell can be proven to need no additional redraw effect. Codes 60h and 61h
toggle the flag in place. Other handled records append the redraw and retire
the original slot without clearing byte 3. Selected 19h and 1Bh destinations
use the existing continuation where applicable.

The local full-pass oracle compared 8,343 low-code blocked cases and 216
low-code special-destination cases without differences. All 89 project tests
passed. The 600-route audit remains at 28 complete walked returns, with eight
marked routes failing or stopping.

### Sealed return-edge handoff

When a phase-three handoff places the party on the return edge with no
adjacent passage, the game displays the existing north-facing Enter action.
The hint does not create a passage or bypass the return clock. The pause
menu remains available for an authenticated abandon operation.

The four-seed walk audit found six interior failures starting at the return
edge with no traversable neighbor. These remain unverified interior walks.

### Moving from a paused placement marker

The marker pause accepts W/S/Q/E to attempt an ordinary movement step, and
A/D or the edge controls to turn. A step is first checked against movement
and occupancy rules and a complete preview of the stopped tick. The normal
input handler performs the committed step. Failed previews leave the session
paused. Turning remains available when no facing alone resolves the marker.

The local flow check covers the paused controls, rejected movement while
cooling down, and a successful ordinary step from a simulated marker pause.
Escape from an actual deferred marker still depends on the generated map and
requires additional live-route coverage.

### Transient dungeon workspace on restore

The dungeon bridge workspace is cleared after loading a session and after
successful landing, setup and reentry handoffs. The next scan rebuilds it even
when the generator parameters match the previous session. The saved runtime
schedule remains authoritative.

The runtime test checks reset and regeneration with unchanged parameters.
The local native flow and transit restart checks passed.

### Restoring a placement pause

Loading a dungeon previews the next tick on a copy. If the tick encounters a
placement boundary, the pause controls are restored without advancing the
saved runtime. The pause background is rendered from the loaded dungeon.
Reveal playback retains its own presentation until it finishes.

The local flow check saves and reloads a synthetic pending placement and
checks that the restored pause preserves the runtime. Actual marker escape
still depends on the generated route.

### Pointer controls for marker pauses

The pause screen provides forward, backward and lateral step controls at its
edges. Pointer input uses the same preview and movement handler as W/S/Q/E.
The local flow check verifies all four hit regions and rejects the center
region. Physical touch-device testing remains outstanding.

Interior audit passage planning now includes doors and indexed irises that
can be opened through the native interaction paths. The walk performs the
interaction before stepping and advances iris animation through the live
bridge. Successful walks report the number of openings when any were used.
For example, seed 22 route 94 now completes the interior and return checks
with per-step saves. This does not establish that every generated landing
has a traversable interior. Sealed boundaries and pending placement events
remain audit failures.

The live return audit now also considers native door and indexed-iris
interactions when an open route cannot be found. It first waits for a
temporarily closed open route to become available. Opening an iris advances
the live simulation, so the subsequent movement and save checks remain
part of the verification. This changes audit coverage only.

The four-seed sweep (0, 2, 22 and 73) passed 29 of 40 marked routes through
setup, interior and return, with per-step saves. The remaining routes still
include sealed interior boundaries and pending placement events.

All placement pauses now offer the turn and step controls previously limited
to marker reasons. A retry or step still requires a successful isolated
simulation of the entire stopped tick. This can recover a placement whose
outcome changes with party state. Unsupported effects remain paused when
the simulation cannot advance. The native flow check covers controls for
a non-marker placement reason as well.

During a placement pause, only the movement input cooldown can expire on
the host clock. The dungeon tick and its saved fraction remain frozen.
Focus changes and other modals reanchor the input clock. This lets a step
be attempted after a stop that occurred during movement cooldown, subject
to the existing complete-tick preview.

With `--explain-setup --json`, placement failures include recovery control
masks. Step bits 0–3 correspond to W, S, Q and E. The committed mask
records inputs that also passed the ordinary movement handler and the next
native tick on disposable copies. Turn bits use native direction indices.
These checks do not mark the original uninterrupted walk as passed.

For seed 73, route 112, S passed the input and tick check while no turn
resolved the stop. This verifies one recovery step, not the remainder of
the route after that step.

During placement recovery, F or the OPEN control can open the door directly
ahead. The native door interaction is accepted only when a complete tick or
a guarded step and tick can follow on a copy. If a step is required, the
pause remains open with the door unlocked for that step. The native flow
check exercises a synthetic adjacent door on a disposable session.

Placement-pause views are refreshed after turning or opening a door.
An immediate F5 in the same event batch also refreshes the view before
writing the save thumbnail.

The optional `--check-placement-recovery` landing audit attempts a verified
ordinary step when an interior or return walk encounters a placement stop.
It checks the next tick, replans toward the original goal and may wait up
to 256 ticks for a path. Recovery counts are reported separately. Use
`--check-every-step` to check saves for recovered steps too. Setup stops
are still reported as failures. A recovered walk does not count as an
uninterrupted interior or reentry checkpoint.

With seeds 0, 2, 22 and 73, this mode passed 30 of 40 marked routes through
setup, interior and return with per-step saves. Seed 2 route 46 required
six return recovery steps. The remaining ten routes are unresolved.

The landing audit with `--check-interior --explain-setup --json` also
reports `walk_diagnostics` for routes with an interior start failure,
interrupted walk or failed return edge. It includes position, movement
availability and wait counts, and excludes raw map records. A zero maximum
distance after the initial wait indicates that no suitable interior waypoint
was found. It does not establish that the original game has the same limit.

The optional placement recovery audit also tries the paused turn and party
swap search when a guarded step cannot recover. It commits only a successful
native tick with a path to the original goal. Adjustments are reported
separately and excluded from uninterrupted walk results. On the 19 failing
routes from the eight-seed audit, no adjustment produced a new passing route.

Placement FIND also checks the four facings for an adjacent door when
turns, swaps and ordinary steps cannot recover. It uses the same guarded
door interaction as OPEN and requires a complete tick or a step followed
by that tick. The local flow check exercises finding a door after turning
and opening it on a disposable session.

### Landing-cell password interaction

Facing a 2Eh cell and pressing Enter or F, or attempting a forward step,
opens the native password dialog when the forward position matches an unused generated CAPPO 601Dh
record and the return phase is at most one. A front-cell click invokes the
same interaction. Successful submission consumes the matching record.
Cancellation and rejection leave it available. Runtime snapshots preserve
the two consumed bits, and older snapshots load with neither bit set.

The local GM comparison in `tools/verify_captive_landing_records.py` checks
the eight generated bytes by digest. The flow check exercises input,
cancellation, acceptance and a second attempt on a disposable session. It
also saves and reloads a valid session with the resulting consumed bit.
This covers the CAPPO 7831 record update. The ordinary-cell redraw following
the 5Bh event is covered separately below. Authentic base-computer probe
transfer still requires end-to-end verification.

### Terrain beneath live markers

GM's high bit represents occupancy. Generated terrain and map updates now
classify the low seven bits while retaining the marker in the live flags.
Movement still rejects occupied destinations. When the marker clears, a
floor remains a floor. Loading older saves repairs marked floors only when
the regenerated GM provenance and low bits agree.

The save tests cover generated landing positions, marker removal, movement,
legacy type migration and consumed-record round trips. The local flow
also saves and reloads after accepting a generated landing password.
A four-seed live audit still found unresolved interior and return routes.

### Resuming local landing audits

Use `--checkpoint /path/outside/game-data/audit.json` to save completed seed
results. Repeating the command resumes those seeds. Failed gameplay checks are
retained as results, while execution errors and timeouts are retried. The
checkpoint is bound to the executable, audit script, local data contents and
check options. Changing these inputs requires a new checkpoint. Seed lists and
worker counts may change between runs. Checkpointing rejects symlinked data
entries and supports one writer per checkpoint file. Keep the file local.

### Native computer panel selection

CAPPO copies nine two-byte GM panel positions from work offset 0x3DE2
to its data segment at 0x600B. The native selection path now uses
the generated positions when interacting with a front-facing computer.
The selected one-based panel index is retained in CDR9 saves, with
older runtime saves still supported.

Local verification compares panel records against GM and checks the
CAPPO copy descriptor. Keyboard and front-view click selection are
covered by the local flow test. Computer command handling and authentic
probe retrieval still require implementation and verification.

### Setup placement recovery in the local audit

With `--check-placement-recovery`, the live setup walk also tries the
guarded placement recovery inputs when a tick stops. It replans from
the committed state only after a complete tick and a route to the original
waypoint have been checked. The JSON report records
`setup_placement_recoveries` separately. Routes using recovery are excluded
from `continuous_setup_interior`. A successful recovery does not establish
an uninterrupted walk.

### Landing password redraw

The accepted password sets event 5Bh. CAPPO 71A1 queues an ordinary
cell redraw at the current party position. The 73D1/74A5 continuation
clears bit zero for the supported cell families. The native renderer
refreshes continuously, so the completed ordinary-cell change is applied
before the next simulation tick. The save validator accepts this
specific change when its generated provenance matches.

Run `python3 tools/verify_captive_landing_redraw.py LOCAL_CAPPO_EXE BUILD_DIR/captive_landing_event_fingerprint`
to compare the completed redraw against local CAPPO. The check covers
both marker-bit values and both password phases. The separate 98E8
effect and other special cell continuations remain outside this handler.

### Reveal checkpoint cadence

A saved active probe reveal is captured between updates. Each update
advances 30 interpolation substeps. Checkpoint validation now reconstructs
only starts separated by whole updates. A trajectory that reaches the
correct target can still be invalid if it was captured mid-update.

The local flow check exercises rejection through the staged loader and
checks that the current session remains unchanged. The interpolation
comparison accepts a local DOS archive or CAPPO executable.

### Computer entry selection

Pointer and number-key inputs use the same fourth-tab selection handler,
including in replays. The local computer oracle compares the selection
boundaries and previous selection values against CAPPO's AA43 handler.
Returning to the initial page clears the pending selection. The selected
droid's status view is described below.

### Blocked return-edge guidance

At a sealed return edge the notice now checks the live return clock.
An idle clock offers the available pause recovery, and a pending transition
asks the player to wait. The north-facing return instruction appears when
the clock can dispatch it. The boundary check covers all three states.
The four-seed audit still reports 29 complete walked returns out of 40
marked routes. Sealed starts and pending placement effects remain unresolved.

### Computer suspension

The computer panel closes when the native dungeon loses focus. Its selected
panel is cleared so the pause menu can receive input. Starting or loading a
session also clears the transient computer presentation. The native flow
check opens the panel, sends a focus-loss event and resumes through the pause
menu.

### Iris input during a placement stop

Press F or select OPEN while facing an indexed locked iris to enter its
four corner inputs. Keys 1–4 and the four touch targets use the same
iris handler as the dungeon viewport. Escape closes the panel, preserving
partial input. Opening the iris refreshes the placement retry check.
The native flow compares the paused input with ordinary iris input on
isolated state copies, including the map and step records.

With `--check-placement-recovery`, the audit can also turn toward an
indexed iris and enter its combination through the paused panel. It clears
partial input by repeating a pressed corner. A recovery is accepted only
after a complete tick or guarded step and a new path check. The four-seed
sample still has 29 complete returns out of 40 marked routes.

### Droid panels during a placement stop

F1–F4 or the DROIDS control opens the existing droid panel while the
simulation remains paused. Escape returns to the placement pause. Changes
to droids or party order trigger a fresh recovery preview. Opening and
closing an unchanged panel does not enable a retry. The native flow checks
the paused clock, battery input and return to the pause screen.

## Iris input and movement verification

Route checks now resume a valid partial iris sequence and clear an incorrect
partial sequence through a repeated button. Tests cover all 24 indices and
all encoded locked states. Local exhaustive CAPPO movement comparisons on
setup and dungeon fixtures each checked 131,072 cases with no differences.
The full interior and return audit remains incomplete.

Placement recovery can now try an adjacent indexed iris through the paused
panel controls. It previews the stopped tick or a guarded step before
committing the input. The route audit still reports unresolved paths.

Native landing exit checks use the live movement gate for occupancy.
Actor records without a map marker no longer cause false blocked notices.
The local flow checks an unmarked linked destination and a marked entry.
The save/load test also crosses a generated link and checks its retired
record, destination marker and party position after loading.

An explicit return request at an idle clock now leaves the pending state
unchanged. The boundary check exercises Enter at the idle edge and separately
checks dispatchable requests and save continuity. Map handoffs also refresh
landing recovery state from the new map.

The fourth computer tab also accepts left/right and A/D to cycle the four
entries. These optional keyboard controls use the same selection and replay
commands as clicking an entry. Other computer commands remain incomplete.

Placement updates that mark a 40h or 48h cell now reach the live map.
Previously the bridge committed marks on 47h and 4Fh cells only, leaving
the corresponding position record out of sync for the reversal cases.
The runtime test exercises all four marks and the save test checks their
round trips against generated cell provenance.

When an iris timer clears the open map bit, the native bridge restores the
locked panel state and retains its combination index. If the panel was
manually closed and already has new input, that progress is retained.
Runtime tests cover both iris cell codes and reopening after expiration.
Save validation also accepts a party standing on an indexed iris that closed
underneath it, provided the live party marker and GM provenance agree.

### Interaction position across setup

The runtime retains the interaction position when entering a generated level.
The local CAPPO setup oracle can check this with `--initial-position` in
ordinary setup, landing and reentry modes. The runtime test checks the same
position across a level handoff.

### Return walk diagnostics

The landing audit with `--check-return --explain-setup --json` includes the
last failed step, return goal and any return-path waits in `walk_diagnostics`.
It omits raw cell values. This helps distinguish a blocked final step from
a missing route while retaining the failed outcome.

### Retrying a floor pickup

If the selected droid is inactive or its inventory is full, the item remains
under the party. Select another active droid and press Enter or F to retry
without leaving the cell. The native flow check covers a full inventory,
ignored key repeat and a successful retry on another droid.

### Computer droid status

Selecting an entry on the fourth computer tab now follows CAPPO's AF3C
transition to page three. The native view shows the selected droid's name,
health and energy. Back returns to the initial page. The remaining page
commands and the original presentation are still incomplete.

The local computer verifier compares the transition and selected record
against CAPPO, in addition to the existing pointer boundary checks.

### Persistent blocked-passage guidance

When a verified landing or return recovery is available, the dungeon view
keeps the recovery instruction visible after the temporary notice expires.
The movement power hint takes priority. The instruction disappears outside
the game view or when recovery is no longer available. This is native UI
guidance and does not change generated terrain or return dispatch.

The fourth-tab selector also shows each droid's current and maximum health
and energy. Selecting an entry highlights its readout. The native flow checks
that changes to each value affect the corresponding rendered row.

### Save dialog details

The native disk dialog displays the mission and dungeon position or navigation
view for the selected valid save, including saves without a thumbnail.
The summary uses the same full payload validation as loading. Invalid saves
remain marked as occupied for overwrite confirmation.

### Sealed interior return points

At a sealed interior return point the native view shows the available return
instruction for the current clock phase. An idle clock offers the pause exit.
The boundary check tests sealed and open neighbors and the phase-dependent
instructions on a copy of the session. This guidance does not modify terrain.

### Level-entry return clock verification

The level-entry runtime resets the return clock and retains the interaction
position. To compare the actual runtime transition with local CAPPO execution,
pass `--runtime-helper BUILD/captive_runtime_handoff_fingerprint` to
`tools/verify_captive_setup_execution.py`. Use `--initial-clock PHASE COUNT`
and `--initial-position WORD` to exercise nonzero input state. This comparison
covers setup and landing entry, with the separate reentry continuation excluded.

### Discovery flags when leaving a dungeon

Returning to the holomap through the pause fallback now retains live point
flags when the live map matches the saved coordinates and marker identities.
If the live map belongs to a different layout, the saved snapshot is used.
The boundary check covers both a discovery made after the snapshot and a
mismatched map.

### Expired 1Bh position records

The native tick now clears expired flagged 1Bh records and retains the
shared interaction position. The local countdown comparison checks the
record fields and shared position against CAPPO with DOS drawing and its
private display cache excluded. Marked final cells still require their
separate continuation and are left unchanged.

### Iris position allocation

Pressing an already open panel toggles the animation flag of its existing
50h passage record, including when the panel is closed and reopened before
the timer expires. The local CAPPO press comparison checks the map and both
record banks for each open-panel follow-up.

After a panel closes, movement through its still-open 50h cell follows the
live passage record until the cell returns to 40h. The panel's input state
alone does not block this step. The local step comparison covers this case
in both setup and dungeon modes, including occupied destinations.

Opening an iris now preserves occupied 50h position records and uses the
first available slot in CAPPO search order. A duplicate position or full
bank leaves the map unchanged. The local iris verifier compares allocation
with CAPPO across occupied, duplicate and full banks.

### Return audit path initialization

The phase-three return audit now uses the same path search for its initial
route and subsequent replans. Both restore the party's underlying origin
marker in the search copy. The audit still prefers an open route before
considering interactable passages. This changes diagnostic planning only.

With local DOS media, seed 7 still has two unresolved return walks out of ten
marked routes. Static CAPPO comparisons for those two routes match the native
movement gate. This does not establish a live return path.

### Static return connectivity

`verify_captive_landing_steps.py --all-cells --live-interior
--return-connectivity` compares directed reachability to the GM return edge
on the fresh map. Supply `--return-start X Y` to use a live checkpoint position.
The isolated oracle also accepts `--live-boundary --return-connectivity`.
The comparison excludes subsequent actor movement, records and interactions.
It obtains the starting position from the original landing/setup execution
and verifies the four entry steps before searching the fresh map. The
selector-zero GM image alone has no landing position. When entry already
equals the return edge, reachability is immediate and does not establish an
exit from the cell. The component size is reported separately.

For seed 0, routes 68, 108 and 136 start on the return edge. Original and
native entry steps match, and the fresh movement graphs have no differences.
Their native live interior checks still require pause recovery. These results
do not establish an uninterrupted departure or natural reentry.

For seed 7, route 24, the fresh original and native movement graphs both
reach the edge from the stopped checkpoint. The live checkpoint has no terrain
changes, but its position markers differ from the generated map. Replacing
only newly added markers in a diagnostic copy restores a possible path.
This does not establish that those markers may be removed during play.
Set `OPEN_CAPTIVE_TRACE_RETURN_PATH=1` during the local return audit to report
aggregate marker changes and the result of that diagnostic copy. The live
state remains unchanged.

The trace also counts markers associated with represented native actors and
checks a second copy with newly added markers lacking such actors removed.
With the earlier 64-entry limit, six of the 51 added markers on seed 7, route
24 coincided with represented actors. The second copy admits
a path, but the remaining markers can belong to unrepresented groups. Their
absence from the native actor list does not prove they are safe to remove.

### Native actor selection at landing

When importing the bounded native actor list, groups are selected in order of
Manhattan distance from the party, with GM order retained for equal distances.
The selected actors are then restored to GM order for runtime processing and
save bindings. This favors nearby groups when the list fills. The GM runtime schedule and map
markers are unchanged. The earlier list had a 64-actor limit and was not refreshed
as the party moves, so distant groups may remain unrepresented. The strict
return audit still fails on two routes for seed 7.

### Expanded actor storage

The native list now holds up to 512 actors. On seed 7, route 24, the import
contains 276 actors, and 38 of the 51 added markers coincide with represented
actors. The return walk still fails. The remaining markers cannot be assumed
safe to remove. The strict audit still fails on two routes for seed 7.

`OPEN_CAPTIVE_TRACE_IMPORT_COUNTS=1` reports aggregate import counts by
reason for skipped groups or instances. The counts distinguish invalid species,
invalid hit points, placement checks and capacity. The trace contains no map
or original media bytes. Some generated instances fall outside the native
actor model, and their runtime meaning remains to be established.

Saves with at most 64 actors retain the version 18 layout. Larger lists use
version 19, which appends status, boss flags and group bindings for the extra
actors. Both versions use the integrity checksum and support thumbnails.

### Live return checkpoint comparison

The route audit now checks the live party marker without requiring its
underlay to match the original generated byte. Scheduled movement can change
that byte's marker during play. The synthetic origin-marker check covers a
vacated original marker and a missing live marker. Seed 7 now passes route 138.

`tools/verify_captive_live_return.py GAME DATA GM_EXE CAPPO_EXE STEP_HELPER
--route 24 --seed 7` captures a failed checkpoint locally in memory and compares
its movement graph with CAPPO using the live step records. It prints aggregate
results only. On route 24 all 8,000 in-bounds directions matched, and neither
graph reached the return edge from the captured checkpoint. This comparison
does not cover subsequent ticks or establish that a live return is impossible.

With the same strict audit and 4,096-tick return wait, seeds 1 and 2 each
passed all ten marked routes. Seed 0 passed seven. Routes 68, 108 and 136
verified sealed-edge recovery but did not demonstrate an interior walk.
The live comparison also matched all 8,000 directions on each of those three
routes. Each captured checkpoint had only its starting cell reachable.

The audit now saves after a sealed wait even when no passage opens. It also
checks the confirmed pause exit from the loaded checkpoint. This verifies
recovery and persistence for sealed entries. An interior walk remains a
separate requirement.

### Guidance in small return components

The native dungeon now offers a pause hint when the party can walk within a
small closed component but cannot reach the return edge. The bounded search
considers doors, irises and linked destinations, and leaves larger components
unclassified. It uses a copy of the live state and does not change movement
or guarantee that future world ticks leave the component closed. The hint
opens the existing pause recovery on touch devices when that recovery is
available.

A synthetic flow check covers a closed pair, a reachable edge and a component
larger than the search bound. The strict seed 7 audit checked all 150 routes.
Ten had landing markers and nine passed the return walk. Route 24 remains
unresolved. Its captured movement graph matched CAPPO locally.

### Strict local flow verification

Run `python3 tools/verify_captive_local_flow.py DATA BUILD --strict-landings`
to require continuous setup, interior and return walks, natural reentry and
per-step saves for every marked route in seeds 0, 1, 2 and 7. Repeat
`--strict-seed N` to select other seeds. The default flow check remains a
smoke test and includes verified pause recovery for sealed entries.

The strict check reports missing evidence by route and exits unsuccessfully
when a route only demonstrates recovery. The natural-return audit now advances
the carving animation before testing connectivity. A path checked immediately
after the click cannot include changes made by later ticks. Candidate walks
and animation steps use disposable local state.

The full local smoke flow passed with address and undefined-behavior checks
on macOS. Leak detection was disabled because the platform sanitizer does not
support it. Strict natural reentry remains unverified on the sampled routes.

### Return command dispatch verification

The local Unicorn return-clock verifier also executes CAPPO's command-area
dispatcher from 6F7D through the return start at 711E. It compares all 256
selected cell bytes across phase, command and coordinate boundary cases.
The command is selected for cells 28 and 29 after masking the high bit.
The verifier also executes 6F53 for all four facings and all 256 cell
bytes. It confirms the adjacent cell and packed return position used by the
native adapter in these interior cases. Full mouse and screen interaction
parity remains unverified.

Run the verifier with a local DOS archive or CAPPO executable and a shared
library built from `src/engine/captive_navigation.c`. Keep both the original
executable and any extracted assets outside the repository.

The native adjacent-cell calculation is now shared by the live click handler
and the local oracle. Its unit test covers every map coordinate and facing,
including out-of-bounds inputs. The oracle also checks 32 edge selections
against CAPPO. Rejected selections leave the output position unchanged.

### Guidance at a reachable edge with an idle return clock

The local seed-zero first-route audit can enter a three-cell component
containing the return coordinate. Its live clock is idle and no adjacent
28h/29h command cell is reachable. The dungeon now shows the pause options
hint immediately in such a bounded component. The hint disappears if the
clock becomes active or a command cell becomes adjacent. The search stops
classifying components above eight cells and leaves the terrain unchanged.
The local boundary check covers idle, active and adjacent-command cases.

This guidance offers the existing recovery action. It does not establish a
natural return or make the sealed component traversable.

### Comparing the complete landing setup chain

The local setup verifier accepts `--landing-chain`. It executes the initial
54FD landing, compares its map and waypoint, supplies the waypoint reached by
the player, then executes 4520 and the second 54FD call. It compares the final
map, position, facing, return clock and link tables with the native setup
transition. The waypoint is supplied directly, so the walking inputs are
covered separately by the live flow audit.

The local chain comparison passed 32 varied parameter sets, including a
nonzero initial return clock. This confirms the small return-edge components
also occur after the original setup handoff for the tested parameters.

### Generated probe destination checks

The native flow check also generates navigation tables for seeds 0 through 31
using the locally loaded data. For each successive discovery it verifies that
the selected destination can be focused at landing zoom. It also launches a
probe through the native inventory transaction and validates the resulting
checkpoint before completing the reveal. This covers 320 destinations, including
the reserved destination. Each destination also starts a native flight,
reaches orbit and restores a selectable landing view after the map is panned
away. Ordinary destinations must resolve to a landing handoff. The reserved
destination has a separate campaign gate. It does not establish that
all generated dungeons can be completed or that every 16-bit seed passes.

### Natural return audit

The strict audit now tries a reachable carving command during the interior
walk, and advances its animation through live ticks. It also checks the actual
automatic dispatcher after the clock becomes dispatchable. A pending edge or
an independently simulated clock cannot satisfy natural reentry. A reachable
edge with a dispatchable clock does not require an additional carving detour.
The sampled routes still fail strict natural reentry, including seed 7 route 24.

### Return command after a camera preview

The passage hint now remains available in return-clock phase 4, when a
camera preview may still be active. Starting a new checked passage clears
that preview. The local carving check exercises this state and verifies that
the hint is suppressed during the entry countdown.

The return walk audit prepares a cold generator workspace before checking a
passage command. After an accepted command it advances the animation and
replans from the changed terrain before taking another step. Seed 7 route 24
still has no verified continuous return.

### Saving actors on a closing iris

An actor can remain on an indexed iris after its panel closes. Save validation
accepts the position when the translated cell, scheduled group, instance species
and group position agree. The regression test covers both the animated passage
and the closed cell, including rejection after removing the group binding.

### Return audit with moving groups

The local return audit can plan a candidate path through a scheduled group's
current marker on a disposable map. It waits for the live marker to clear
before sending each movement input. The route-check fixture covers the search
without changing the original marker. This search does not establish that a
group will vacate a cell. Seed 7 still has no verified natural reentries in
the ten marked routes tested.

### Computer readouts after party reordering

The native computer roster and droid detail page resolve numbered slots through
the same party order as the inventory. The SDL flow check compares both pages
after a slot swap with equivalent reordered droid records. This verifies the
native display's consistency with the party controls.

### Collecting an item before entering a landing password

The native password dialog needs an empty floor cell for its current probe
placement. If an item occupies that cell, interaction leaves the password
unused and permits the player to collect the item first. The local flow check
exercises the occupied cell, pickup, password entry and saved result. The
precise original probe placement remains unverified.

### Special 19h placement for high records

The selected 19h destination continuation now also handles 70h and 72h
records. The local full-pass CAPPO comparison covers these records along with
the existing high-record cases. The native regression checks both selector
paths and confirms the destination remains unchanged. The strict return walk
for seed 24, route 74 still fails after the interior walk, so continuous
reentry remains unverified for that route.

### Battery recovery from the dungeon prompt

When movement is blocked by depleted power, the visible prompt can open the
inventory at a usable battery. It chooses the first eligible active droid in
party order. The player confirms battery use through the existing inventory
control. The target-selection test covers reordered and inactive droids and
the absence of a usable battery.

### Interior walk retries

The interior-only audit retries up to eight distinct waypoints from the same
handoff when a moving group blocks the first walk. Each attempt uses live
movement and scheduler ticks. A successful attempt retains its actual state.
The retry does not establish a continuous return to the landing point.

The local seed 24, route 74 check covers a blocked first waypoint and a
successful alternate walk with save/load verification. Run
`python3 tools/audit_captive_landings.py GAME DATA --seed 24 --route 74 --check-setup --check-interior --check-saves`.
Keep original data outside the repository.


### Comparing reached handoffs during route audits

Pass `--compare-handoff-original GM_EXE CAPPO_EXE STEP_HELPER` to
`tools/audit_captive_landings.py` to compare each reached setup handoff
with the local CAPPO/GM landing-chain verifier. A DOS archive may be used
for both executable arguments. The helper is `captive_step_fingerprint`
from the build directory. This option enables the live setup walk. Results
record whether the original comparison matched, including when a later
interior walk fails. A mismatch or verifier failure fails the audit.
Routes that never reach the handoff have no comparison entry.

The comparison supplies the reached waypoint to the original verifier.
It checks the generated maps, position, clock and link tables, and does not
prove that the player can walk through the subsequent dungeon. Original
media stays local and is not included in the report.


### Disk controls while using a computer

The native computer overlay retains the dungeon HUD disk icon. Right-click
opens the save-slot dialog and left-click opens the load-slot dialog.
Cancelling returns to the computer. A saved game resumes in the dungeon,
and a successful load restores the saved view. The native flow test covers
opening both dialogs, cancelling the save dialog and loading the saved game.


### Dungeon probe map controls

The temporary dungeon Holamap accepts the same native pan and zoom buttons
as the ship Holamap. Orbit and LAND remain unavailable while the dungeon is
retained. Tab cycles carried probes in displayed party order, and P toggles
the selection. The flow check clicks the zoom control and compares the view
with a direct native zoom.

Directional buttons in the dungeon probe map repeat while held, using the
same 300 ms initial delay and 75 ms repeat interval as the ship map. Keyboard
panning uses the native key-release gate and repeat cadence. Releasing the
button, leaving its control area or changing modes stops held panning.

### Diagnosing natural return failures

Use `--explain-setup --check-natural-reentry --check-every-step --json` with
`tools/audit_captive_landings.py` to include return-clock observations and
carving-detour counts in `walk_diagnostics`. These counts distinguish an
unreachable command candidate from a failed walk or animation. Repeated
entries correspond to attempts from different interior waypoints.

For local DOS data, seed 7 route 25 reached the return coordinate on the
sampled walks with an idle return clock. The tested carving-detour search
found no reachable candidate. This is diagnostic evidence and does not prove
that all possible live input sequences are exhausted.

### Passage controls at sealed edges

A forward passage command takes priority over the sealed-edge hint when the
clock permits it. The displayed command can also be activated by clicking or
tapping the hint. The native boundary check covers a blocked passage cell and
verifies that the hint opens the command instead of the pause menu.

The local passage audit now permits another command in clock phase 3, as
the live input handler does. The carving fixture checks command starts in
phases 0, 3 and 4.

For scan diagnostics, select a route with
`OPEN_CAPTIVE_RUNTIME_AUDIT_ROUTE` and set
`OPEN_CAPTIVE_RUNTIME_AUDIT_DISPATCH=1` to run the native tick and return
dispatcher on a copy. Optional `OPEN_CAPTIVE_RUNTIME_AUDIT_WALK=1` explores
using the movement gate and `OPEN_CAPTIVE_RUNTIME_AUDIT_CARVE=1` attempts
valid adjacent commands. `OPEN_CAPTIVE_RUNTIME_AUDIT_TICKS` bounds the run.
The diagnostic walk bypasses input timing and energy consumption, so it
cannot establish a complete playable round trip. The strict route audit
remains the verification gate.

### Floor pickups at return edges

A floor item under the party takes priority over the explicit return command.
The floor pickup hint can be clicked or tapped, including after selecting a
different droid. The boundary check covers repeated input and collection at
the return coordinate. Automatic reentry still follows the live return clock.

### Save continuation during passage entry

The local save continuity check extends its tick window for a pending passage
entry so it can compare the first map-changing step after the entry countdown.
It compares the restored and uninterrupted runtime, map and actor state until
the window ends or both reach the same unsupported event.

### Comparing the walked return stop

`tools/verify_captive_live_return.py --return-stop` compares the final failed
walk state with CAPPO's movement helper. The default comparison uses the
initial checkpoint. The tool rejects runs without a failed return walk when
the new option is selected. It passes map bytes between local processes in
memory and reports aggregate counts only.

For seed 7, route 24, the walked stop has two reachable cells in both models.
The original and native movement graphs agree across 8,000 in-bounds steps.
The shortest static return crosses one marked cell. The stop reports three
active actors and one scheduled group at the target, with no generated marker
there. This leaves natural
reentry unresolved and does not establish that the marker can never move.

### Refreshing route guidance after input

Native route guidance and return-component hints invalidate their cached
results on dungeon input and replayed viewport clicks. A door or iris can
change before the next simulation tick, even while the party stays still.
The component regression opens a previously blocked route at the same tick
and verifies that the cached result is refreshed.

### Navigation layout at save time

Navigation and dungeon-reveal saves verify that the live map belongs to the
current navigation seed and that its point layout can be regenerated from
the saved layout seed. Live marker flags are preserved. A mismatched map is
rejected before replacing the existing save. The orbit regression checks
both a changed seed and a changed point coordinate.

Reentry and navigation reset also validate the live layout before publishing
the next state. The local regression corrupts a point and checks that the
pending return remains unchanged when the transition is rejected.

### Selected map destinations

The native dungeon map can show a route to a clicked, discovered cell.
The route uses the same movement, door and iris checks as the existing guide.
Clicking the destination again clears it. Changing maps clears the selection.
Unreachable or undiscovered destinations are rejected. The guide does not
move the party or reveal additional terrain.

An occupied, discovered destination can be selected when a neighboring cell
is reachable. The route ends beside the destination and reports when the party
must wait. Once the marker clears, the guide can route into the destination.

At a placement pause, a green turn control indicates that the resulting
facing passed the isolated next-tick preview. Turn and select Retry Placement
to resume through the normal runtime check.

### Dungeon time in the probe map

The probe map opened from a dungeon retains the active dungeon and advances
its world ticks at the normal rate. Opening a disk dialog pauses those ticks.
Returning to the dungeon preserves the fractional tick. A world transition
closes the probe overlay before displaying the resulting dungeon. The local
flow check waits for a tick while browsing the map, and the clock regression
covers pausing and resuming across views.

If the dungeon changes or pauses during a probe reveal, the overlay completes
the reveal before closing. The consumed probe's discovery is retained. The
local flow check exercises this close path on a copy of the active session.
Publishing the reveal preserves the live navigation seed and route flags,
including changes made by a dungeon transition during the animation. The flow
check changes both before closing the overlay and verifies their retention.

### Discovery after a computer password

The native password handler now applies CAPPO's 90FC event to the discovery
mask instead of placing a planet probe on the floor. The original handler
requires DS:92C5 to be one. Native active dungeon sessions use that enabled
branch. Existing floor items are preserved and do not block password entry.
The native map supports eleven marker types and does not add further bits
after all eleven are discovered.

`tools/verify_captive_landing_discovery.py LOCAL_CAPPO_EXE BUILD/captive_landing_event_fingerprint`
compares the handler for all incomplete eleven-bit masks with the gate both
enabled and disabled. The native flow checks discovery and item preservation
across save/load, then selects the discovered surface, advances flight to orbit,
and builds the next dungeon and its runtime schedule. The original live
transition into the handler still needs
verification across a complete campaign.

### Waiting at a sealed interior start

The interior walk audit now uses the same `--sealed-wait-ticks` budget as
the setup audit. Each wait advances the native runtime on a disposable
checkpoint before checking adjacent movement. The default budget is 4096
ticks. For local seed 0, routes 68, 108 and 136 remained sealed throughout
that window. Their initial positions were on the return edge, with no
movable adjacent cell. This bounded observation does not establish that
the original campaign can never leave those positions.

The local CAPPO/GM landing-chain comparison also matches the native map,
clock, links and all four initial movement attempts for each of these three
routes. This verifies the initial handoff against the original executable.
It does not cover subsequent interactions or establish a natural return.

### View state at dungeon handoff

A successful native dungeon generation clears the previous map overlay and
pause state before entering the first-person view. Rejected generation leaves
the previous view intact. The game-state regression covers both landing and
setup generation paths.

### Flight vectors at save boundaries

The native loader reconstructs the start of each transit leg from the saved
position, vector and remaining step count. It recomputes the vector against
the leg target and rejects inconsistent checkpoints before replacing the
session. Completed legs use the prior target during the turn to the next
leg. The flight sweep also checks that a reversed, structurally valid vector
is rejected without replacing the current session.

### Computer roster hit boundaries

The fourth-tab CAPPO handler accepts the numbered button strip and ignores
the displayed status rows. The native pointer handler follows those
boundaries. Returning to the initial page preserves the selected roster
word, as the original back handler does. The local computer comparison
checks the full canvas width at the selection and back boundary rows.

### Sealed interior facing checks

When the interior audit cannot find a step, it first waits at the current
facing, then retries each other facing from the original checkpoint using
normal turn input and bounded native ticks. An available step can include an
openable door or indexed iris. The subsequent walk must still execute the
interaction and movement. With `--explain-setup`, the report records the
ticks and availability of each attempted facing. These branches do not
establish an uninterrupted walk or prove that a sealed start can always open.

### Automatic edge checks under the probe map

The probe map keeps the dungeon clock running. Automatic north-edge checks
now run on those ticks as well, and a successful handoff closes the overlay.
The boundary recovery check exercises both the dungeon and probe-map views
with a dispatchable clock. An idle clock still cannot establish natural
reentry.

### Retreating from a blocked setup passage

The live setup audit can step back through the last walked cell when a
moving actor blocks a narrow passage and no detour is available. It then
replans against the live map, allowing scheduled groups to move before
committing further input. The retreat uses the normal movement handler.
The local flow regression covers route 108 with navigation seed 2 and
requires the subsequent interior handoff. A separate slow-party fixture
requires the retreat. This exercises the audit walker and does not establish
natural return to orbit.

The native movement adapter no longer counts empty legacy leg slots as
damaged. The local flow checks route 108 with the ordinary party and separately
uses an explicitly synthetic slow-party fixture to retain the blocked-passage
retreat regression. The fixture is confined to the audit copy.

### Clicking passage guide steps

The passage and probe guides now accept clicks on the displayed walking
hint in the dungeon status panel. Each walking click sends one ordinary
movement input in the indicated direction. A door hint turns the party
toward the door and uses the normal interaction input. An iris hint faces
the panel, which still requires its individual clicks. The panel retains
priority for floor items, power recovery, and selected waypoints.

When the return clock is idle, the route guide also shows a verified
passage prerequisite in the first-person view. The status panel can
step toward it, face it, and send the normal interaction input. The
guide is unavailable when no checked passage route is found. The
first-base carving check exercises the approach and interaction hint.

### Exploring for a passage or probe in first person

When the passage or probe guide has no reachable known target, the dungeon
view now follows the same explored frontier shown on the map. The status
panel can step toward it and operate doors or face irises using the normal
controls. Unknown cells remain hidden. The guide switches back to the
checked target when it becomes available. The route and native guide checks
cover the frontier direction for both guide modes.

### Full seed-zero forward audit

The local forward audit of all 150 destinations found 140 without landing
markers, seven continuous setup/interior walks, and three sealed interiors
(routes 68, 108 and 136). The sealed starts did not open within 4096 ticks
or after trying each facing. They remain failed forward walks. The audit
also checks the actual two-selection pause return to orbit on a copy of each
sealed interior and reports it under `sealed_pause_recoveries`. A successful
pause recovery does not count as a playable interior or natural reentry.

### Loaded sealed interiors

Loading or continuing at a sealed interior now shows the available pause
exit immediately. A dispatchable return or passage interaction retains
priority. The save round-trip check exercises the loaded pause exit at any
sealed interior coordinate.

### Setup and return route in the dungeon view

Guide one now carries the map route, occupied-destination approach and
explored frontier into the first-person view. A verified return passage
remains the first choice when the return clock is idle. Steps use the
ordinary input handler, and setup continuation uses the existing Enter action.
The native guide fixture covers a visible destination and an explored frontier.

### Forward audits across seeds

The full per-step save and interior audit found ten landing markers each
for seeds 1, 2 and 7. All ten passed for seeds 1 and 2. Seed 7 passed nine
and reached a sealed interior on route 138 after the bounded wait. The
pause exit and save recovery for that case are now checked by the local
flow verifier. A recovered sealed interior does not count as a successful
interior walk.

### Waypoint hint refresh

The first-person waypoint hint reuses its route for up to eight simulation
ticks. Changing the target, party position, visibility buffer or guide
generation refreshes it immediately. Each displayed step is checked against
the current map before it can be used. The obstacle fixture also switches
targets within one tick to verify immediate refresh.

### Nearest frontier search

Nearest-frontier guidance stops its breadth-first search at the first
reachable frontier. Target-directed exploration still searches the reachable
area for a frontier near the destination.

The dungeon map now displays the next direction for occupied destinations
and exploration frontiers. It uses the same first-step result as the route
search. Translation tests load their catalogs and write temporary fixtures
in the build tree.

### Live passage tick regression

The runtime test exercises a live tick with several passage effects in one
scan. It checks that passages open and the clock advances once. An invalid
module case checks that the tick, runtime, map and actors retain their last
safe values. These fixtures do not establish natural return on a generated
landing route.

Boundary-wait audits advance the camera after each successful native tick,
matching the setup-wait replay and live presentation before examining the
resulting checkpoint.

### Passage placement ordinal

The native passage calculation now models CAPPO 9887 followed by 6EFF's
byte saturation. A local Unicorn comparison covers 10,240 combinations
of depth, random high byte and passage gate, including out-of-range depth.
Run `tools/verify_captive_landing_passage.py` with the local DOS archive
and the built `captive_landing_event_fingerprint` executable.

The live dungeon tick now writes the first placement into the native ring
when a passage opens. CAPPO 6524 copies the selected world word from 5E86
to 8D79. The native GM handoff retains that word as AX through setup and
reentry, including in saves. The passage ordinal uses it with the live random
word. The normal scan follows the nested generator, which clears 929B.
The 9C71/9C72 template bytes still come from the load image. The local
comparison also checks the complete 4FD1 ring record using synthetic template
bytes.

The native 6EA3 iteration now resolves the first matching 93AE record,
applies the 8D73 gate or selected-record counter, retires the record and
performs the 692C cell-bit change. The caller must commit the returned
placement and redraw-pending state. The local
`tools/verify_captive_landing_continuation.py` compares 600 synthetic
record, gate and cell cases against CAPPO. Its oracle intercepts the
placement writer and selected-record address lookup. The live 93AE
allocation and lifetime and the full 6EFF continuation remain unconnected.

Camera-driven passage openings now also queue the 9881/6EFF placement
through the shared live writer. Repeated camera frames leave an already
opened passage and its ring unchanged. The runtime regression checks the
record and rejection of an unavailable module before map mutation. The
6EA3 record continuation and nested 98E8 generation remain outstanding.

Re-landing while retaining an orbit now carries the existing CAPPO spawn
clock, selector and ring cursor into the new level. The level handoff clears
the placement entries. The chained landing check distinguishes the retained
clock from the cold-start values before exercising LAND.

Password acceptance also handles a passage under the party during the
71A1 redraw. At that position 98E8 skips its adjacent-party effect and
sets the passage gate before 985C queues the placement. The local passage
oracle checks this boundary at 128 positions. Other 98E8 paths and the
6EA3 record continuation still require implementation.

The floor-expiry oracle now varies dungeon mode and the four 1Bh position
records. It also classifies all other low-seven-bit cell codes across four
modes and both marker states, stopping before unresolved redraw, passage and
coordinate effects. The native helper must leave unresolved slots and maps
unchanged. The comparison covers 6,656 ordinary expirations, 1,016
classifications and 64 completed matching-position redraws. For a 1Bh
expiration, 71A6 can enter the drawing queue when a position matches.
Neither the queue nor its 74A5 processing changes the 1Bh map cell or step
records. The native renderer draws the live map, so the placement can retire
without retaining the DOS drawing queue. This shortcut is restricted to
expiration and requires valid step records. Other redraw effects remain
unresolved. This checks the expiry boundary only and does not establish a
complete live campaign.

Additional expiry branches for 14h–17h, 1Ch–1Dh, 2Ah–2Fh, 33h,
38h–5Fh and 62h–7Fh now retire after draw-only processing. The local
CAPPO comparison runs 7237 and 73D1 for each supported cell, both
marker states and four dungeon modes. It checks the entire map and
placement record. Passage, coordinate and map-bit-changing branches
remain deferred. The native renderer reads the live map directly.

Expiry on 20h/21h, 24h/25h, 28h/29h, 34h/35h, 36h/37h
and 60h/61h now applies the 74A5 bit-zero clear. The dungeon bridge
commits that change to the live cell and marks the map as carved for save
validation. The CAPPO oracle compares the final map after 73D1 for both
marker states and four modes. The native implementation applies the final
redraw result immediately, so intra-scan timing of the DOS drawing queue
is still a verification gap. The 1Eh and 26h families are supported
for map changes as well. Source 59h on 1Eh and sources 1Ah/5Ah on 26h
also modify 92D8 for CAPPO's drawing state. The native renderer uses
live cells and does not reproduce that DOS animation state.

Pending 4DF3 updates now use the same verified 71A6 redraw families as
expiration after appending the replacement slot. The pending oracle exercises
random raw maps and drains the CAPPO drawing queue before comparing the map.
The oracle checks the special 92D8 source pairs and their final map
effects. The save-pause fixture uses
an out-of-bounds pending slot to exercise recovery independently of map layout.

The four 93AE/93BE passage records now have a runtime lifetime and are
preserved in CDR A saves. Older saves initialize an empty table. Opening a
passage runs the gated 6EA3 continuation and queues each matching record's
placement after the initial 985C placement. The allocation helper models
6E51/69C5 and is compared with local CAPPO in 600 synthetic cases by
`tools/verify_captive_passage_allocation.py`. The bridge regression supplies
matching records to exercise retirement and placement order. The upstream
6D9F/6E3D allocation trigger and the other 8933 effects of the placement
writer remain to be connected and verified.

### Passage command classification

The native 6DCF–6E49 classifier preserves the command latch, byte-sized
horizontal direction adjustment, active-marker checks and allocation-probe
boundary. The local `tools/verify_captive_passage_input.py` comparison runs
5,000 synthetic inputs against CAPPO. It supplies the 2AAD cell and 69AD
comparison result at their call boundaries. This verifies the classifier
alone. The live command state and 69AD result still need to be connected
before the allocator can be called from normal play.

### Live passage allocation boundary

The 69AD comparison now uses the native 6284 status classifier and checks
the returned cell family. `tools/verify_captive_passage_probe.py` compares
10,240 cases with CAPPO, including directional edges and position records.
The live-map command boundary combines that probe with the 6DCF classifier
and 6E51 allocation. Its regression checks the latch, record position,
direction, map bit and a rejected second allocation.

The bridge returns the other command branches to its caller for their
continuations.

The 6F70–6F99 command selection now checks the forward position against
the four stored positions and selects 1Eh only within the command area.
`tools/verify_captive_passage_select.py` compares 5,000 synthetic cases
against CAPPO, intercepting the call that updates the selection display.
The native mouse path retains the selection until the lower command strip
is clicked, then runs the live 6DCF allocation boundary. The selection is
included in version 16 runtime snapshots. Other command branches and their
full input latch lifetime still require integration.

Selection now executes 6E88 on the matching record. It retires the first
match and clears bit 2 of a 24h/25h forward cell. The local
`tools/verify_captive_passage_select_commit.py` comparison exercises all
256 cell bytes at each record index against CAPPO. Saves authenticate
the bit-2 changes made by both selection and allocation.

The 6E37 mark branch now sets bit 1 on the live forward cell. Saves
authenticate the resulting 22h/23h cell against its original 20h/21h
translation while the map is marked as changed. Regression tests cover
both variants, the independent occupancy marker and save/load. Selection
of command 5Eh from ordinary input remains to be connected.

### Shop catalogue and panel identification

The 7855 handler selects one of the nine generated shop positions. Its
destination uses the shop menu, as shown by the 9F01/AD78/B03F drawing path.
The native code retains the older internal computer naming for this view.
The Buy browser now reads the catalogue from the authenticated local CAPPO
module. It applies the B0D6 availability check and B1EF quote calculation.
The B414 text lookup is also read from that module. No catalogue data is
included in the repository.

Run `tools/verify_captive_shop_quote.py LOCAL_CAPPO_EXE BUILD_DIR/captive_computer_fingerprint`
to compare 5,000 quotes, 18,432 availability cases, 95 text lookups and
1,520 held-record conversions against CAPPO. The verifier also checks 68,400
option masks against B363 and the local option table, and selection limits
against B0D9. B363 derives its pattern from the selection, catalogue identity,
shop and mission using the original 16-bit generator.
The Buy pages expose mission-dependent selections and available variants.
Purchases place the converted record in a selected empty droid slot and
deduct the quoted price on confirmation. Placement and payment are atomic
in the native UI. The dungeon audit exercises replay confirmation and rejects
insufficient funds and occupied slots. Sell uses the decoded inventory record
and CAPPO's condition-dependent offer. `tools/verify_captive_shop_sell.py`
compares 54,720 offers against the original. The native Sell view selects a
slot and commits removal and payment together. The original held-item
interaction remains open. Fix inventory uses the CAPPO condition-dependent
quote and record update. The native view charges the quoted amount and
updates the selected record together. Run `tools/verify_captive_shop_sell.py`
with `--repair` to compare 54,720 quotes and condition updates against CAPPO.
Fix Player opens the selected droid and offers the same repair transaction,
initially selecting the inventory position used by AF3C. The native interface
repairs the record in place. CAPPO moves it into the held-item buffer, whose
full interaction and persistence remain to be integrated.
Installing or fixing an energy record also updates the droid's fixed-point
energy and maximum using CAPPO 5DC4. The local
`tools/verify_captive_energy_decoding.py LOCAL_CAPPO_EXE` comparison checks
65,536 combinations against the original routine.

Inventory transfers now prepare each outgoing energy record with CAPPO's
5D88 encoding using the original owner's live energy. The receiving droid's
energy is reconstructed from its last energy slot, as in the 5D46 scan.
Purchases and repairs use the same slot-order rule. The UI regression
covers exchanging two energy records and rejecting a transfer when the
local scale table is unavailable.


A pending 4DF3 redraw can also encounter a passage. The native pass
appends the ordinary redraw first, then applies the 71A6 passage effects
and retires the original slot. The remaining countdown is retained.
The local expiration verifier now compares both pending and expiring
cases, including ring contents, cursor, map and passage records.
Neighbour effects with a live group or matching party selector remain
deferred.

### Persistent damage to materialized groups

Nonlethal native combat damage now updates the bound GM instance's mutable
health. Rematerialization uses that health and the original generated maximum.
Loading an older save also reconciles a damaged actor with its unchanged
schedule. Death continues through the separate retirement path. Tests cover
damage, invalid bindings, rematerialization and save/load reconciliation.
This does not yet implement the remaining CAPPO hit feedback and death effects.

### Ordinary group hit arithmetic

The ordinary 8D92 calculation now resolves the random roll, resistance,
instance state change, health subtraction and 32-bit feedback accumulator.
The placement pass applies ordinary surviving hits to the group records and
materialized actors. It retains the eight-entry damage display queue in runtime
version 18 (CDRD); older saves start with an empty queue. The native viewport
projects queued damage numbers onto visible cells. Lethal, zero-health and
special-mode continuations remain deferred. The calculation is checked against 1,072 local CAPPO
executions with `tools/verify_captive_group_hit.py LOCAL_CAPPO_EXE_OR_ZIP
BUILD_DIR/captive_runtime_handoff_fingerprint`. The verifier stops at the
death continuation before external effects are applied.
`tools/verify_captive_group_pass.py` additionally compares 512 complete
group passes, including 89 surviving damage-queue cases, against local CAPPO.
The saved queue retains the original ordinal and damage alongside the native
cell position used for projection. Failed passes roll back queue and health.

### Death continuation prerequisites

The 8E21–8E88 reward prelude now models the wrapping kill counter,
conditional return result and per-slot XP additions. It preserves the
original 32-bit arithmetic and skips slots whose state word is nonzero.
The 8F9B helper also resolves the placement-writer arguments from the
local state descriptor and retained scratch byte.

The helpers are verified independently against 512 reward and 256
placement executions using `tools/verify_captive_death_rewards.py` and
`tools/verify_captive_death_placement.py`, each taking a local CAPPO
executable or DOS ZIP and the built runtime fingerprint helper. They
remain unconnected to the live death branch until placement, map redraw,
secondary effects and saved reward state can be applied together.

The 8E9E–8F27 continuation now also resolves the conditional redraw calls
and the 8F7F group flag condition. Its 6A0B lookup table is supplied as
live state because the executable's initial table is empty. The local
`tools/verify_captive_death_continuation.py` comparison exercises 768
cases with synthetic live table values. The actual redraw effects and
group removal remain pending.

The 7368/736B group-chain compactor now removes a single instance or
its entire header when it was the last instance. It reports the removed
byte range for binding and cursor relocation. The local
`tools/verify_captive_group_remove.py` comparison checks 512 synthetic
chains against CAPPO.

Native combat kills now compact the schedule and relocate bound actors.
The schedule retains original block identities to recover species and
initial health after loading. Compacted schedules use snapshot version 2
and the CDRE trailer. Older CDRD and earlier trailers remain readable.
Tests cover repeated removals, actor relocation, malformed identity maps
and full save/load. If actor bindings cannot be safely relocated, the
existing retirement path remains available.

The CAPPO placement-damage death branch still requires its redraw,
placement and reward effects to be applied together.

### Placement-induced group deaths

The live placement pass now applies the 8E21 reward and placement continuation
when a group retains at least two members after removal and the continuation
does not require a redraw. It compacts the schedule, rebinds materialized
actors by their original block identity, and persists the wrapping kill count
and party XP. Unsupported continuations still leave the pass uncommitted.
The last-member and two-member redraw paths, surviving zero-health instances,
and special damage modes remain open.

`tools/verify_captive_group_death.py LOCAL_CAPPO_EXE_OR_ZIP
BUILD_DIR/captive_runtime_handoff_fingerprint` compares 512 placement cases
with local CAPPO execution, including 231 deaths. The comparison covers group
bytes, rewards and the placement record. Native tests also exercise actor
rebinding and the schedule counter's save round trip.

Two-member deaths can also proceed when the 8F03 redraw targets an
ordinary floor (00h–13h), where 71A6 returns without a map effect. Redraws
on passages and other special cells remain deferred. The verifier's
`--neighbour` mode checks 512 cases with the group on a neighbouring floor,
including 119 two-member deaths, against local CAPPO execution. It also
compares the dispatch state, random streams and damage feedback queue.

Final-member placement deaths now remove the group header and clear its map
occupancy. The 8F03 redraw supports ordinary, draw-only and bit-clear cell
families. The temporary 8F69 marker on eligible 20h cells is cleared when
the 74A5 redraw is processed. Passage opening and its placement writer now precede the source
group effect, as in 985C/6EFF. The nested pass stages map and placement changes
until the complete effect succeeds. At this stage, special cell continuations such as 1Bh,
22h–23h and 30h–32h remained deferred.

The local group-death verifier accepts `--full` to execute the source passage
from 71A6 and `--last` to exercise final-member removal. `--neighbour --cell
0x20 --last` checks a neighbouring cell and the occupancy/marker result.
The supported cell families were also checked individually with 16 cases
per cell, with and without final-member removal.

### Additional placement redraws

Placement redraws on 1Bh now use the live step records. The 30h–32h
branches use the live GM quadrant and offset tables to resolve the
redirected cell. The drawing marker is retained on that cell, and
final-member removal clears occupancy at the original group position.
The save reader accepts the corresponding drawing marker changes on
authenticated GM cells when the map has been modified.

The local drop verifier compares 4,000 randomized 36-byte table cases
against CAPPO. The group-death verifier also covers 1Bh and each of
30h–32h with both continuing and final-member groups. Passage redraws
on 22h–23h and special damage modes still require implementation and
verification. Exact zero health is covered below.

### Exact zero health

The 8D92 subtraction can leave an instance at zero health without taking
the signed-borrow death branch. The schedule now distinguishes this state
from a retired instance. Materialized actors retain zero health and remain
eligible for the next hit. Snapshot version 4 stores the live-zero flag
in the unused high bit of the origin-block index. Older snapshots remain
readable. The local hit verifier includes exact-subtraction cases, and
the runtime tests cover materialization, removal and snapshot round trips.

The 8D92 arithmetic also supports the 92AD forced-damage branch and the
9315 forced-hit condition. The local hit verifier exercises both flags
against CAPPO. The callers that establish and clear these flags still need
to be connected to the native placement and environmental effects.

The 5277 marked-cell countdown now invokes the 5354 group effect with
its fixed strength and selector rules. The 9306 selector mode survives
level transitions and save/load in runtime version 19. Group effects
are staged with actor, reward, map and placement updates. The local
`verify_captive_group_death.py --special-5354` comparison exercises
512 cases, with `--special-no-match` covering unmatched selectors.
The branch where the party occupies the marked cell and nested passage
redraws remain unresolved.

The marked-cell path also resolves an unmatched party at the same position.
The local `verify_captive_special_party.py` comparison checks 3,072
orientation, selector and inactive-slot combinations against 8933.
The component damage roll and starting-slot scratch table have separate
8D10 and 8C85 comparisons in `verify_captive_component_roll.py`.
The 20,000 cases verify the arithmetic and table mutation. Applying damage
to matching party members still requires the complete 8C3D continuation.

The 8CD3 register preparation is now also implemented and compared with
10,000 local CAPPO executions by the component-roll verifier. It supplies
the BP, CX and DX inputs to 8D10, including the alternate strength branch.
The live matching-party continuation still needs its register inputs,
experience effects and scratch-table state connected before it can commit.

The component-target helper now combines slot profiles, the A4C5 selection
table and the 8CD3 register preparation. The verifier compares 10,000
synthetic droids with CAPPO through the 8D10 entry, including slot identity
and random state. It covers named droids with a nonzero third name byte.
The helper stages its random and scratch inputs on unresolved selections.
Experience updates, component mutation and disabled-droid effects remain
separate from this preparation.

The 5277/5354 marked-cell branch now applies supported
component hits to matching party members, staging their inventory, XP and
random state with the step result. The component verifier also compares
complete supported hits against CAPPO through return. The integration
handles energy-record repacking and sends newly disabled droids through
the existing inventory-drop resolver. Disabled droids are excluded from
subsequent party selection. The verifier compares energy records and
the state at entry to 835A. CAPPO's per-droid damage display feedback
is still unmodeled on this path. Passage redraws now resolve nested nonlethal group effects and preserve the
shared selector, damage accumulator and feedback ordinal. The death placement
is written before the redraw. Nested deaths can remove later instances while
preserving the enclosing record addresses. Removal of an enclosing or earlier
instance remains deferred because the original can invalidate its saved
pointers. The local group-death verifier exercises both passage cell values,
including `--nested-members` cases that compare the placement ring and count
deaths executed inside 8F03.
The verifier's `--audit-deferred` option also executes rejected cases in
CAPPO and checks the instance address against the enclosing redraw's saved
address. With 8,192 generated cases per passage code, all 1,580 rejections
per code involved a protected address. Accepted cases never crossed that
address in this comparison.

Short names now select the A4C5 block using the fourth name byte when
the third is zero. The local component verifier exercises this selection,
including bytes after the terminator. The native name buffer supplies those
bytes and the load image supplies the selected block.

The component continuation now retains the second cached condition for the
immediate 8D69 check before energy packing discards its low two bits. The
local verifier checks low-bit conditions against CAPPO. The lowercase
third-name-byte h branch sets the 92AE forced-disable flag until a damage
roll consumes it. The n branch uses its separate shift count. Runtime
snapshot version 20 retains the pending flag across saves and levels.
The component verifier exercises both names and carries the flag between
calls. The drop
resolver uses the existing native inventory representation and its
full 835A equivalence remains to be verified.

Native movement uses the 5E43 profiles for slots 4/5 and 8/9 of the
ten-slot bank. It preserves fractional energy and awards 7FB2 experience
for each active bank. Energy is repacked on transfer or when the component
condition is recalculated, matching the distinction in CAPPO.
The local verifier compares 6,144 profiles and weights, 10,000 energy and
experience cases, 10,000 scheduling cases, 250 full party delay cases, and
1,000 live component continuations. The latter retain the 8B79 condition path and keep energy
charged to avoid the separate disable and drop continuation.
The 7EED delay uses the native 5E95 capacity and 7F20 overload calculation.
Droid chips, planet probes and the two probe-computer clipboards resolve
to their CAPPO catalogue weights.
Other legacy item IDs still use the previous timing estimate until their
packed representations are established. The local verifier compares 1,808
catalogue weights and 250 party delays with varying carried chips, probes and clipboards
against CAPPO.
The condition display and disable/drop continuation remain unverified.
The flow check restores the complete droid state after its last-unit diagnostic.

The live first-base interior audit starts at the iris and excludes the setup
waypoint from its old-map path. Entering that waypoint performs the separately
checked handoff. The route script checks current landing and save outcomes
for points 60, 128, 136, 140, 68 and 88. Points 140, 68 and 88 can still
report an unreachable setup waypoint, so a successful landing check does
not establish a complete route through those maps.

The droid inventory panel resolves native component names through the local
CAPPO catalogue when available. It retains the component type number as a
fallback when the catalogue cannot be decoded. The rendered panel is covered
by a synthetic catalogue test. The selected inventory header also shows normalized component condition.
The full original panel presentation remains open.

The local flow check additionally requires live setup, interior and return
walks with per-step saves for routes 140 and 88 at seed zero. A static terrain
result alone does not establish their reachability. Sealed interior recovery
checks now fail the route check if the pause exit fails.

When a droid is disabled, represented carried chips, probes and probe
clipboards now enter the floor placement sequence before installed components.
A rejected placement retains the remaining inventory. The same records can
be collected and survive save/load in versions 30/31. Unknown compatibility
IDs remain in the droid inventory. The full 835A placement sequence,
including all 23 carried slots and nested passage effects, remains unverified.

The disable/drop oracle now compares 500 represented sequences against
CAPPO, including a rejected placement at different points. Carried slots
are scanned forward and installed slots backward. The oracle executes
transfer preparation and clearing, with map placement replaced by a
deterministic gate. It does not establish parity for nested passage redraws
or unrepresented carried slots. Run
`python3 tools/verify_captive_disable_drop.py CAPPO_EXE` with the local
executable. No executable bytes are written to the repository.

Packed catalogue records with additional fields now retain all four bytes
when collected into a native inventory slot. They contribute catalogue
weight, are excluded from installed-component damage selection, and are
placed in forward slot order on disable. Floor saves accept these records.
The local disable verifier additionally compares 500 mixed packed catalogue
and installed sequences against CAPPO. The native UI still has ten shared
slots, so this does not establish support for all 23 carried slots or every
item's use action. Nested passage redraw parity remains open.

### Carried inventory bank

The native inventory can now retain up to 23 carried records per droid.
Additional records are browsable on inventory pages and can be swapped with
an anchored first-page row or placed on the floor. Their weight contributes
to movement timing. Saves 32/33 retain the additional bank and older saves
remain readable. The local disable verifier compares 500 further cases with
all 23 carried and 10 installed records against CAPPO, including rejected
placements. The placement callback is still a deterministic gate in that
comparison. Nested passage redraw behavior and complete native item-use
semantics remain open.

### Failed timed step effects

The native tick stages state when a 50h record can invoke a compound
effect. If that effect cannot be resolved, the scan, tick, map and actor
changes are discarded. The runtime reports failure so the UI can pause
at the last safe checkpoint. A regression covers a truncated component
table and verifies that the complete game state remains unchanged.

### Forced group hits

Selector 1 now resolves surviving non-party group hits through the original
forced-hit path. The accuracy threshold is bypassed while damage and feedback
still follow the ordinary calculation. The local group-pass verifier covers
512 cases each for selectors 4 and 1 using `--selector 1` for the latter.
The selector is changed only in the verifier's in-memory executable image.
Lethal continuations retain their existing handling.

### Forced damage group pass

The group pass accepts a scoped forced-damage context for the 92AD branch.
It applies the 8D92 forced amount without adding ordinary damage feedback.
The local verifier's `--forced-damage` mode compares 512 passes, including
surviving exact-zero health and deferred deaths. The 9B06 caller sets and
clears 92AD around its group lookup in CAPPO. Its complete movement-side
selection and native invocation remain to be connected.

### Unsigned creature health

CAPPO stores instance health as an unsigned 16-bit word. Native actors now
retain its high bit during import, rematerialization, damage and save/load.
The creature save fields remain two bytes each. A regression exercises
60,000 health through materialization and a separate save, load and hit.

### Probe guard identity after combat

A killed guard's original GM group identity is retained for the probe
clipboard lookup. The lookup follows the schedule's original block mapping
after earlier kills compact the record chain. A regression kills actual
bound guards after a preceding group removal and checks the clipboard drop.

When a probe guard dies on a cell already holding an item, its clipboard
is retained as a separate floor record and can be collected after the
existing item. The record uses the existing floor-save format. Two floor-record slots are reserved for the mission clipboards when ordinary
drops fill their share of the bank. The original crowded-cell placement
continuation remains to be verified.

### Combat group death rewards

A successfully removed or retired native combat instance now uses the
verified 8E21 reward calculation for shared XP, the wrapping kill count and
the return-result word. The instance state and value are captured before
schedule compaction. Legacy actors retain their existing reward path.
Combat damage selection and the complete 8F03 placement/redraw continuation
remain separate verification work.

Native combat kills now enqueue the 8F9B placement record using the local
CAPPO descriptor image. The normal placement pass processes the ring on
subsequent ticks. The generic random item drop is suppressed when this
record is handled. The full 8F03 redraw continuation and the interaction
between generated guard loot and the clipboard remain unverified.

The 8F4A–8F71 final-group cell rule now clears occupancy and uses the
local state descriptor and depth to mark eligible 20h floors. Combat and
placement share this calculation. The preceding 8F03 redraw dispatch,
including passage effects and random placement, remains incomplete in
the native combat path.

Native combat now applies the 8F7F surviving-group flag threshold and the
map-byte clear operation for the 7237/74A5 redraw families when 8E9E requests
a redraw. Passage opening, redirected cells and the 7489 drawing context
still need the complete combat continuation. Tests cover the selector
boundary and all 256 input bytes for the clear operation.

Combat passage redraw now stages the existing 98E8/985C handler with the
live schedule, passage bank, placement ring, random streams and generated
neighbour tables. It rebinds represented actors after nested group removal
and commits the map and runtime together on success. A synthetic native combat
test covers passage opening and bank retirement. The complete 8F03 drawing
context and redirected 30h–32h cells remain unverified. The passage effect
runs after the combat instance is removed, so nested lookup ordering still
needs comparison against CAPPO.

Combat now resolves 30h–32h redraw destinations through the generated GM
quadrant tables and marks eligible destination cells. The death placement is
queued before passage redraw placements, matching the 8F9B/8F03 order.
Native tests cover redirected marking and the placement-ring ordering.

The surviving-group 8F7F flag update now follows redraw and resolves the
header through its original block identity. Nested passage effects can
change both the selector random word and the header's current offset.
The ordering of physical removal relative to nested redraw still needs
an original-execution comparison.

The landing audit accepts `--route-timeout SECONDS` to allow longer
per-route runs. The local flow verifier forwards its timeout to the audit.
With a 240-second route budget, seed 7 route 25 reached setup and interior
movement but failed natural reentry. The walked return reached the edge with
an idle clock, and the sampled carving detours found no reachable start.
This remains a failed strict check.

### Combat passage redraw ordering

The local CAPPO instructions at 8E21, 8E9B, 8ECB and 8F96 award the
outer death and queue its placement before the passage redraw, then
compact the instance. Native combat now stages the passage with the
enclosing record still present and protects that record against nested
removal. Actor bindings are resolved again before the outer removal.
Nested XP changes use the same level-up handling as direct kills.
Passages that would remove an enclosing or earlier record remain
unsupported. Full original-execution parity for nested combat is still open.

Combat now applies every requested 8F03 redraw in order before removing
the instance. A second redraw sees the map changes made by the first,
including an opened passage. The native passage test covers this two-pass
case and checks that the outer reward is applied once. The local
`verify_captive_death_continuation.py` comparison covers the redraw
decisions and values for 768 cases.

The live walking audit now checks the movement cooldown when a linked
passage returns to its starting cell. An unchanged position alone cannot
prove that the input succeeded. The link regression also checks that the
record is consumed and the landing cell is cleared. This does not establish
natural campaign reentry.

The walking audit now runs the native world dispatcher and combat tick after
each scheduler tick, including waits and movement cooldowns. Previously unbound
actors and timed droid effects could remain frozen during these walks. The audit
stops before dispatch boundaries that replace its checkpoint and checks actual
reentry separately at the return edge.
The strict seed 7, point 25 run reached the edge with an idle return clock
and found no reachable carving command from the sampled interior endpoints.
Natural reentry for that route remains unverified.

### Matching party hits in placement scans

The live placement pass now applies the 8933 matching-party component hit
before committing the 4EA3 redraw continuation. It uses the decremented slot
timer for the 93FC damage input and stages droids and the combat random stream
with the scan. A failed scan leaves the droids unchanged. The slot test covers
the callback arguments and rejection. Full matched-party damage and nested
passage effects still need comparison against CAPPO in a live dungeon.

Passage opening now also applies matching-party hits at the source and the
selected neighbour. The same staged handler is used for step-special
continuations. The slot tests cover accepted and rejected hits at both
positions. Run `tools/verify_captive_passage_party_damage.py LOCAL_CAPPO`
with Unicorn to compare the 9887 damage inputs against both original
passage paths. This comparison checks the input word, not the complete
component mutation or nested death effects.

Placement and step-special rewards now use the same level-up handling as
direct combat. The staged party is committed before level effects are applied,
including when no creature list is materialized. A regression test covers
crossing an XP boundary with and without a creature list.

The return-camera passage opening now runs the same staged passage effects
as placement scans, including party hits, group changes and actor rebinding.
The viewport regression covers rejection without map or slot changes and
repeated frames after a successful opening. Full CAPPO comparison of the
combined camera and nested combat effects remains open.

Combat death redraws now share the staged party-hit handler with placement
and camera openings. Nested redraws also stage the step records and update
materialized actors after group damage. The shared handler has a synthetic
component-hit regression test. A complete original-execution comparison
of nested death and party effects is still pending.

Password acceptance and component-drop redraws beneath the party now use
the actor-aware passage transaction in live play. A failed password redraw
shows a notice. The discovery and accepted password remain recorded.

Level-up notifications from placement and nested redraws are now presented
during live simulation ticks. Weapon and grenade input also consumes pending
notifications before starting another attack.

### Idle return-edge orbit recovery

The live return-walk audit can now verify the explicit retained-orbit recovery
from an actually walked idle edge when `--check-orbit-recovery` is enabled and
the session has an authenticated orbit token. It checks pause confirmation,
retained state and save/load, and resume through the existing recovery path.
The report lists these edges separately as `edge_orbit_recoveries`. This check
does not advance the return clock or satisfy `--check-natural-reentry`.
Seed 7, point 25 passed the explicit recovery check locally. Natural reentry
on that route remains unverified.

The SDL flow check now continues through pause, retained orbit, destination
retargeting and a second LAND. It checks the retained GM parameters and orbit
token after both touch and keyboard resume. The local verifier requires the
final flow marker and forwards its timeout to each route audit. These checks
cover explicit recovery and re-landing, including confirmation prompts.

### Matching-party damage overflow

The placement and passage party-hit handler now preserves the FFFFh strength
when CAPPO's 93FC damage calculation overflows. Ordinary damage is divided
among matching active droids, while the overflow branch bypasses division.
Run `python3 tools/verify_captive_party_strength.py LOCAL_CAPPO` to compare
the distribution against 8933 with component calls intercepted. The check
covers 5,120 cases and verifies strength inputs, including overflow. Component
mutation and nested death effects remain separate verification concerns.

### Source-aware party component hits

CAPPO 8C3D reads its strength shift, forced-hit flag and scratch selection
from the attacking record before 8B13 selects the target droid. Placement
and passage hits now pass those source bytes through to the component
handler. The special 5354 path supplies its own source template as well.

Run `python3 tools/verify_captive_party_components.py LOCAL_CAPPO` with
Unicorn to compare the live party adapter with 8933 and 8C3D. The comparison
checks packed slots, XP, random state, the forced flag, disabled status and
the ordered floor records. It intercepts drawing and uses a placement gate
for 71A6, with varying capacity to exercise rejected transfers.
The generated fixtures use active droids with valid second components.

### Forced component transfers

The 835A forced branch transfers the selected component while the droid
remains active. The native handler stages that transfer and resolves it at
commit. A rejected placement retains the prepared record. Removing the
second component can then trigger the ordinary disable path.

The party comparison now checks ordinary disable transitions and forced
transfers against CAPPO with placement intercepted. It also executes
second-component removal followed by the ordinary disable continuation.
Full nested passage placement remains a separate verification boundary.

## Native route guidance

The map route search tracks consumed passage links along each explored
branch. It tests later steps against the cleared destination and retired
link record without changing the live dungeon. A regression test covers
walking back through a previously used entrance.
Search states include both position and consumed links, allowing a route
to revisit its starting cell after a self-returning link. The search stops
without a route if its 65,536-state memory bound is reached.

### Live guide obstruction refresh

First-person guidance now replans immediately if its cached next step is
blocked by a live map change. The native guide fixture changes a corridor
within the same tick and checks that the obsolete walking action disappears.

### Byte-addressed descriptor sources

Native descriptor copies now decode PL5 groups from the descriptor's exact
byte offset. Some active wall and roof descriptors start inside a five-byte
group, so a coordinate into the globally decoded sheet loses the original
byte alignment. The atlas retains the locally loaded packed bytes for these
copies. A synthetic viewport test covers unaligned sources, row stride,
horizontal mirroring and zero transparency. Full live-frame parity remains
a separate verification requirement.


### Original panel-copy comparison

CAPPO's outer copy wrapper selects horizontal mirroring with bit 0, reverse
row traversal with bit 3 when bit 4 is clear, and transparent copying with bit
2. With bit 4 set, bit 3 instead selects split geometry. Testing the inner
pixel routines alone with manually prepared strides does not establish these
descriptor flag meanings. The viewport and foreground occlusion use the
wrapper's descriptor rules.

Run `python3 tools/verify_captive_panel_copy.py LOCAL_CAPPO BUILD_DIR`
with Unicorn to compare synthetic packed panels against the original copy
routines. The current matrix covers 348 combinations of flags and dimensions. The
comparison calls the same packed-panel compositor used by the live viewport.
Full frame composition and scene selection remain separate checks.

The comparison now enters the outer 2C06 wrapper and exercises 348 combinations
of flags, widths and heights, including split geometry. A zero-height split
wraps the original byte counter to 256 rows. The native copy clips those rows
to the visible work buffer and the comparison checks all visible rows.

### Actor-aware waypoint walking

Ordinary waypoint routes now avoid visible occupied cells, including the
landing cell of a linked passage. When a creature enters the cached next step,
the first-person guide replans immediately. Map and first-person waypoint
views use the same search. An occupied destination can be approached from a
free neighboring cell. Selected passage, probe and computer routes also avoid
occupied walking cells while retaining their interaction checks and facing.
The general passage and probe guides use the same occupancy rules and refresh
when an actor blocks the next step.

### Actor-aware exploration

Setup, return and frontier guidance now avoid visible occupied cells in both
the map overlay and first-person view. The map refreshes when an actor blocks
the next step. Search continues to account for linked passage endpoints.

### Orbit map placement

The native orbit view now copies the navigation work window at its canvas
coordinates. The left control bank and the lower status area remain intact.
The map includes the ship marker and outline. When a local orbit capture is
absent, the surrounding screen uses the loaded game screen if available.
The orbit-specific planet presentation still requires comparison with the
original runtime.
### Navigation reset with an empty context

The native return dispatcher rebuilds the point coordinates and metadata
when the reset reaches CAPPO's D7CC branch with an empty context. An
initialized context retains the existing point layout. A rebuilt layout
invalidates the old orbit checkpoint, so a new flight must establish the
route. The native flow checks both branches.

Run `python3 tools/verify_captive_route_points.py LOCAL_CAPPO` with Unicorn
to compare D7CC coordinates and metadata against local CAPPO execution.
The comparison uses synthetic displacement tables and covers 20 seeds.
It does not verify the other state changes performed by D7CC.

If a dungeon probe is animating during a point-table rebuild, the native
flow commits the consumed probe's discovery and closes the overlay.
The old reveal trajectory and orbit checkpoint are discarded. The SDL
flow check exercises this transition with a local synthetic reset.

### Recovery hints on the dungeon map

When the return or probe-computer guide has no route, explored frontier or
approach, the map now displays the available pause recovery. Active waypoints
and valid routes retain their own hints. The retained-orbit recovery fixture
checks these conditions.

A strict natural-reentry check on seed 1, route 88 reached the return edge
but could not initiate a natural reentry. This remains a failed strict check.
The pause hint does not establish a natural return.

The recovery hint on the dungeon map now opens the pause menu when clicked
or tapped. The click is consumed before the pause menu receives input.
Ordinary guide footer clicks still cycle the guide. The recovery fixture
checks the footer bounds and rejects a stale hint after a guide change.

### Touch controls on the dungeon map

The dungeon movement pad is hidden while the map is open so its buttons
do not cover waypoint targets. Opening the map also releases a held pad
control. The map and pause buttons remain available. The native flow check
covers pad availability across the map toggle.

### Save dialog file identity

The save dialog checks a SHA-256 digest alongside the path, size and
modification time before accepting an existing slot. Replacements with
unchanged metadata require a fresh selection or overwrite confirmation.
An unreadable existing file cannot pass the identity check.
