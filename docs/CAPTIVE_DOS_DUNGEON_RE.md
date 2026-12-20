# Captive-1 native dungeon engine — reverse-engineering notes

Goal: render Captive-1's first-person dungeon natively, reading data directly
from the archive (no DOSBox, no unpacking at runtime). DOSBox previously supplied
the live dungeon state; the native engine must generate/hold it itself.

## Current status (2026-12-09)

`src/data/captive_gm_generator.c` reproduces the authenticated GM output for
Mission 0001 parameters `0/0/2/0`; all 2,048 cells were matched against original
runtime output. Native Captive follows the recovered holomap route through
orbit, accepts the projected `LAND-LEV0` point, and enters the first-base
pre-entrance checkpoint `(23,18)` facing south. The end-to-end native check
also verifies movement to `(23,19)` and F5/F9 save/load across process restart.
The native flow check now enters the base through its iris: it clicks the four
native corners, walks through `(22,21)`, and verifies an open-door save after a
fresh-process Continue. Droid chip/name initialization must still be reproduced
before the first encounter.

The SDL flow and fresh-process Continue checks also verify that previously
visited cells are restored in the automap after loading the native save.

The official first-mission walkthrough gives the iris code as top-left,
bottom-left, top-right, bottom-right. The native renderer now draws the iris
from local `DOORS1.PL5`, exposes four corner hit regions, and accepts that
sequence. This is a native implementation based on the documented code, not a
recovered port of CAPPO's hitboxes or transition: local DOSBox-X probes delivered
candidate corner clicks but did not observe the original door opening. The
native SDL flow verifier now proves the native route through the entrance, not
original-runtime parity. The original emulator path separately reaches CAPPO's
post-LAND active map callback `CS:44CE`; it still does not pass the strict
`DS=0x0E3F` GM handoff decoder. Keep that live DOSBox transition separate from
the verified native GM-generated entry. Other mission entry states and CAPPO
save-file compatibility also remain open.

The native GM map loader still classifies raw `0x44` as blocked; the verified
Mission 0001 LAND path promotes only the landmark-authenticated first-base cell
to a distinct iris state. Both native render paths draw the local iris art and
the SDL mouse path tests corner regions against that rendered cell. The state
stores partial sequence progress and survives native save/load. These controls
are native geometry: the component-dispatch trace and original DOSBox-X
attempts did not authenticate CAPPO's hitboxes or opening transition. The
end-to-end native flow check now covers the four clicks, opening, movement
through the cell, and save/load after a process restart. A successful original
runtime transition is still needed before claiming CAPPO parity. Do not equate
the native state-machine behavior with the original interaction.

The native dungeon input throttle advances on a 60 Hz host clock; the retired
compatibility world tick remains disabled for Captive. See [the GM port plan](CAPTIVE_GM_PORT_PLAN.md)
for generator coverage and runtime handoff details.

The historical investigation below records how the generator and map format
were recovered. Older “NEXT” and “still missing” statements are contemporaneous
notes and are superseded by the dated corrections and current status above.

## Runtime collision audit (2026-12-08)

`CS:6284` is a shared cell-step helper, not an entity-only routine. Its six
direct near callers in the locally unpacked CAPPO code are `CS:456F`, `69AE`,
`749F`, `7DB5`, `9617` and `9B3E`. The player path is now identified: the
`CS:7DB5` call is inside `CS:7D96`, which reads the party coordinates from
`DS:5E80/5E82` and the facing/direction at `DS:5E84`; `CS:7DB9` rejects a
negative helper result, and the success path writes the new party coordinates
back at `CS:7E26`/`7E2A`. Other callers include the record movement loops at
`CS:454A` and `CS:696E`.

The helper looks up a direction-adjusted neighboring map cell and returns
state codes, rather than a single blocked bit. In the `DS:8CFD==3` dungeon
branch, masked values `0x20` and `0x60` return clear; `0x1E` returns status 1;
`0x2E`, `0x2A` and `0x2C` return `0xFF`; `0x26` returns `0xFE`; and `0x30`,
`0x1C` and `0x3C` return `0xFB`, `0xFD` and `0xFA`. Codes in `0x40..0x4F` return
`0xFC`; `0x50..0x5F` and `0x1B` consult position/object records. Unhandled
values at or below `0x1A` fall through to a blocked result, while many values
above that threshold are admitted unless an explicit special case applies.
The helper first rejects exact `0x3A` and compares `0x38` or `0x39`
against the low bit of the step direction. Native party movement now applies
that axis-dependent check to unmarked GM cells. Other marked and
record-dependent cells retain the conservative handling described above.
These are helper return statuses, not a complete cell-type table:
`CS:7DB9` uses the sign bit to reject steps, then the success path still checks
marker bits and other movement state. Native GM-output classification now also
blocks `0x40..0x4F` (including the observed runtime iris cell `0x44`) instead of
letting these above-threshold bytes through as floor. The direct state-3 results
are covered in `test_captive_dos_map_load`; this does not implement the four
corner iris combination or authenticate the post-LAND viewport as a GM map.

The decoded GM-output predicate therefore cannot be claimed as equivalent to
this richer runtime rule. The original player path is now statically traced,
but runtime movement parity still requires an authentic GM handoff and a
mapping of the relevant feature/object state. The generic `DS=0x1663`
active-map snapshot does not provide that evidence.

The optional local Unicorn comparison now exercises `CS:6284` for 444 direct
cell and direction combinations against the native predicate. All matched.
It excludes record-dependent cells and the separate player marker-bit gate.

The position-dependent lookup is modeled separately by
`captive_step_record_blocks`. CAPPO searches four records by destination
position, in descending address order. For `0x1B`, a missing record or a
matching state of 0 or 1 blocks the step. For `0x50..0x5F`, only a matching
state of 0 or 1 blocks it. The caller must supply the appropriate list and
handle the high-bit gate independently.

```sh
python3 tools/verify_captive_step_records.py LOCAL_CAPPO_EXE BUILD_DIR/captive_step_fingerprint
```

The local comparison checks 1,632 synthetic cases across both lists and all
directions. The harness relocates the lookup segment to the caller's segment.
Live snapshot imports now copy both lists from the snapshot's DGROUP and
preserve them across native saves. Movement uses them when available.
The fourth byte of each record is also retained by the current state extension.
Older saves lack that byte and restore it as `0xFF` until a source-backed
effect handler is available. The native tick now advances the idle branch of
the `0x1B` updater. Records requiring an effect remain pending for future work.
`verify_captive_idle_records.py LOCAL_CAPPO_EXE BUILD_DIR/captive_step_fingerprint`
compares that branch with CAPPO using synthetic records and skips drawing.
The native tick also advances the record-only animation and expiration
branches of the `0x50–0x5F` updater. Branches with map or event effects
remain pending. Compare the supported branches locally with
`verify_captive_idle_records_50.py LOCAL_CAPPO_EXE BUILD_DIR/captive_step_fingerprint`.
The lookup comparison verifies the position and state bytes used for collision.
Fresh native levels initialize both lists to the FFFF state written by
CAPPO at CS:4B8A. Unlisted 0x50 cells are therefore clear, while unlisted
0x1B cells remain blocked. The local Unicorn verifier also compares this
initialization against CAPPO. Runtime effects and creation of new records
remain incomplete.
Use the following with a local CAPPO executable and the built helper.

```sh
python3 tools/verify_captive_steps.py LOCAL_CAPPO_EXE BUILD_DIR/captive_step_fingerprint
```

`verify_captive_landing_steps.py` additionally generates a local GM map and
compares the four neighboring directions at its landing coordinate using
CAPPO's helper. Supply local GM and CAPPO executables, the same native helper,
and the four handoff words. The comparison uses the translated GM map before
any CAPPO runtime modifications. It does not authenticate the handoff itself.
The tested Mission 0001 routes with no immediate passage also had no passage
under this comparison. Record-dependent cells are reported as unresolved.

## Door interaction orientation (2026-12-08)

The CAPPO cell-interaction dispatcher at `CS:6F53` sends unmarked GM door
codes `0x10..0x13` through the direction-sensitive branch at `CS:6FD1` /
`CS:7024`. It compares the low two bits of the door code with the player's
facing; a mismatch leaves the door unchanged. The native `combat_interact()`
path applies that condition only to Captive cells that preserve one of those
four raw GM codes. `test_game_state` now checks a generated, reachable door
from both a wrong facing and its matching facing, then verifies movement after
opening. This ports the recovered door gate, not the rest of CAPPO's cell
interaction dispatcher or a live landed-runtime trace.

The setup and first-base walk diagnostics now resolve each iris corner
through the same canvas hit test and press handler used by mouse input.
They turn to face the iris before resolving the controls. The route
diagnostic supplies canvas coordinates directly, while the menu flow check
also exercises SDL window-to-canvas conversion.

The post-LAND CAPPO viewport at active-map position `(22,20)` visually shows
an iris door with four corner buttons, and the adjacent cell in the inspected
view was `0x44`. Earlier scans appeared to leave the player at that position,
but a later per-scan-acknowledged route continued moving; see the corrected
position sequence below. Do not treat the earlier apparent stop as proof that
the iris blocked all movement or as evidence that the native GM dungeon had
started.

A follow-up sent raw extended-keyboard make/break bytes through DOSBox-X's AT
controller after the same accepted LAND action. `E0 4D E0 CD` moved the active
CAPPO position from `(23,18)` to `(22,18)`; keypad-8 make/break bytes advanced
to `(22,20)`, and further forward input stayed blocked by cell `0x44`. This
confirms the blocker using the original hardware-input path. It still reads
CAPPO's map at `DS:1663` and does not establish a GM `DS:0E3F` handoff.

A later CAPPO route probe used fresh per-scan acknowledgements, decoded the
active coordinates from `DS:5E80/5E82`, and printed the raw map window after
each scan. With the point-1 LAND action at state 3, `4D,48,48` moved from
`(23,18)` to `(22,18)`, `(22,19)`, and `(22,20)`. At `(22,20)`, the 5×5 window
shows raw `0x44` at `(22,21)` and raw `0x20` at `(22,22)`; another `0x48` left
the player at `(22,20)`. A subsequent `4D` moved to `(21,20)`, while `48`
remained there. `position_5E95` also changes during these steps, but is not the
coordinate source used by the frame setup or map decoder and must not be read
as x/y. This confirms a real blocker in CAPPO's active post-LAND map; it does
not authenticate that map as GM output or prove a dungeon handoff. The strict
`DS=0E3F` GM map/player check still fails.

A DOS-resident mouse probe then set the original INT 33h pointer to `(49,76)`,
`(49,150)`, `(161,76)`, and `(161,150)` in sequence and delivered four button
down/up pairs through the DOSBox-X integration device. Its final dump
authenticated all four scheduled steps (`iris_sequence_steps=6`) and the final
pointer `(160,150)`. The active CAPPO map still contained its single `0x44`
cell, action state remained 3, and the view still showed the closed wall. Thus
the absolute input path ran, but this candidate sequence did not open the door
or produce a GM handoff. The exact door hitboxes or sequence context remain
unresolved.

A later screen inspection placed the four visible iris corner panels at
approximately `(70,80)`, `(70,145)`, `(136,80)`, and `(136,145)` in the
320×200 DOS viewport. A fresh run used the DDEF-projected point-1 landing,
waited until CAPPO's active map reached `(22,20)` with raw `0x44` ahead, then
delivered all four clicks through INT 33h and the DOSBox-X mouse integration
device. The TSR recorded all six edges after the first click, final pointer
`(136,145)`, and `buttons=0`; the release check passed. CAPPO remained in its
active `CS:44CE` post-LAND callback with action state 3, and the strict
`DS=0x0E3F` GM handoff check still failed. This verifies complete delivery and
button release for the candidate sequence, but does not prove that the visual
panel centers match CAPPO's hitboxes or that this sequence is the correct code
for this screen. The iris-to-dungeon transition remains unresolved.

The [official first-mission walkthrough](https://captive.atari.org/Main/StartGame/StartGame.php)
gives the entrance sequence as top-left, bottom-left, top-right, bottom-right;
the [door reference](https://captive.atari.org/Environment/Doors/Doors.php)
confirms that iris doors require one of 24 corner sequences. The candidate
sequence and absolute DOS coordinates above were tested through the original
mouse driver, but the map cell did not change. This does not authenticate the
rendered button hitboxes or prove the candidate sequence applies to this
unverified CAPPO screen. The observed map remains active CAPPO state, not a
native GM dungeon handoff.

A read-only host-window follow-up invoked four desktop clicks at the same
nominal 320×200 coordinates. The helper found the DOSBox-X window geometry
and reported its click attempts, but the post-LAND event word, map cursor and
landing fields did not change. A fresh breakpoint at the orbit mouse
dispatcher `CS:DC42` was armed before a one-click repeat and was not hit.
Since the active post-LAND callback is `CS:44CE`, this does not establish that
the clicks reached an iris control or that the tested coordinates match the
rendered buttons. A later normal-mode startup capture showed the macOS login
screen in the foreground, so the helper's success message is not proof that
its desktop events reached DOSBox-X; treat this host-window result as
inconclusive until a normal runtime input is observed.

A separate read-only guest-timer rerun placed the four absolute INT 33h
clicks at timer ticks 1990, 1995, 2000 and 2005, with corresponding releases
five ticks later. The final dump recorded `timer_ticks=2051`, `sent_mask=0x0F`
and pointer `(136,145)`. After the post-LAND scan sequence, the active map
still showed player `(22,20)`, the forward iris cell `0x44`, and action state
3; `DS=0x0E3F` still failed the GM handoff check. The click events were sent
through the local DOSBox-X integration device, but no per-click game hitbox
or door-state transition was captured. This remains diagnostic evidence only.
dispatcher remains unresolved.

A follow-up instrumented the post-LAND component dispatcher `CS:84C1` and
captured CAPPO's live component table after the same four guest clicks. The
table contains ten rectangles (types 1–6, with two repeated groups), but its
selected component and event-record base remain zero; no event exchange at
`CS:84C1` was observed. The active 5×5 map window still has raw `0x44` directly
ahead of the player at `(22,20)`, and the GM handoff gate still fails. The
coordinates therefore remain unverified as actionable iris hitboxes, and no
iris opening or dungeon handoff has been demonstrated. The verifier now emits
the raw map window and component state for future comparisons.

## CAPPO analysis setup
- Use only the user's local installation under
  `/Users/bosse/.opencaptive/captivedebug/captive` for original Captive data.
  The analysis helper `tools/captive_cappo_unpack` accepts the verified local
  CAPPO.EXE and writes any unpacked analysis image only to a caller-selected
  temporary path; never commit or distribute that image or any original media.
- CAPPO is a 16-bit real-mode DOS executable. Any Ghidra project or temporary
  disassembly is analysis output, not a game-data source or runtime dependency.

## Map (DS:7CB3) findings
The 64x32 dungeon map lives at offset 0x7cb3 in CAPPO's data segment. Ghidra
resolved its access sites:
- `FUN_1000_2aba`: map index calculator — given CL=x(<0x40) BL=y(<0x20) it forms
  `(y<<6)+x` (= y*64+x), confirming a 64-wide row stride.
- `FUN_1000_1618`: copies the 5x5 neighbourhood around the player
  (DAT_5e80=x, DAT_5e82=y, facing DAT_5e84&3) from the map into the render
  buffer at 0x12f1 — the source the first-person projection consumes.
- Other refs at 0x6624, 0xbaf5, 0xbdea read cells.
The map format is documented here; the subsequent investigation found that
GM.EXE, rather than CAPPO's own loop, generates the dungeon. See the resolved
GM.EXE analysis below and the current status above.

## Milestones (multi-session)
1. [x] Locate and reimplement the GM.EXE map generator; see the byte-exact
   generator status below and `CAPTIVE_GM_PORT_PLAN.md`.
2. [x] Connect generated levels to native Captive state and preserve them in
   save/load.
3. [ ] Complete authentic CAPPO landing/GM parameter handoff, then verify the
   whole navigation-to-dungeon flow and refine feature interactions.
This is a from-scratch dungeon-engine reimplementation comparable in scope to
the Liberation engine; it is genuinely multi-session work.

## More map findings (2026-08-14, milestone 1 cont.)
- `FUN_1000_baca` is a MAP RENDERER (overhead/automap): it iterates the full
  64x32 map at 0x7cb3, and for each cell `> 0x1a` calls `FUN_1000_bb33` (wall
  graphic lookup) and plots it into a 160-wide screen buffer across three rows
  (offsets +0, +0xa0, +0x140 = 160-px stride). So cell value `> 0x1a` = a
  solid/wall cell; `<= 0x1a` = open/other. This gives the cell-value semantics
  and the plot layout for the native renderer.
- `FUN_1000_65ff` is just a bounds check (x<0x40, y<0x20).
- The GENERATOR that fills 0x7cb3 is still to be located: it writes via ES:DI
  with no immediate 0x7cb3, so trace fns that set DI=0x7cb3 then STOSB/loop, or
  the level-load caller chain above FUN_152f (the per-frame render).

## Map pipeline further RE'd (2026-08-14)
- `FUN_1000_4661` = map POST-PROCESSOR: iterates exactly 0x800 (2048) bytes of
  the map at 0x7cb3 and transforms cells — `(cell & 0x7f) == 0x1b` -> `cell += 5`;
  cell in {0x40,0x43,0x48,0x4b} -> `cell |= 0x10`. Runs after generation.
- `FUN_1000_491c` = a small state/flag reset (not map).
Cell-value semantics gathered so far: `> 0x1a` = solid/wall (rendered);
`0x1b`, `0x40`, `0x43`, `0x48`, `0x4b` are distinct cell types transformed by
the post-processor; high bit (0x80) is a per-cell flag masked off on read.
- The generator + the post-processor's caller are reached via computed/indirect
  calls (no static callers — same jump-table wall as the Liberation m68k binary),
  so the level-setup chain needs data-flow or dynamic tracing to pin down.

## Realistic path
The map STRUCTURE and cell semantics are now substantially recovered. Remaining
for a native map source: pin the generator (dynamic trace, or emulate the
level-init), reimplement it in C, then state/movement/monsters/combat and wire to
captive_view_window + compositor. This is a genuine multi-session engine build;
milestone 1 (map format + access + render + post-process) is largely mapped.

## Confirmed: dungeon is procedurally generated (no level data files)
The Captive DOS archive contains ONLY graphics (CAPICS/*.PL5: WALLA-E, DOORS1/2,
OBJECTS, ROOFS, ALIEN1-6, SHOP1/2, ICONS, GAMESCRN), animations (ANIMS/*.ANM),
sound (SOUND/*.MID), and the executables — NO level/map data files. So Captive's
dungeon (its famous ~65000 levels) is PROCEDURALLY GENERATED from a seed, not
stored. Consequence for the native engine:
- The wall/door/object GRAPHICS are in the archive and read directly (good).
- The MAP LAYOUT must come from reimplementing CAPPO's procedural generator,
  which is behind computed dispatch (no static caller) -> requires DYNAMIC
  tracing (run CAPPO under a debugger AS AN RE TOOL — never inside OpenCaptive —
  breakpoint the map post-processor FUN_4661 / the map fill, and backtrace the
  level-init to recover the generation algorithm), then reimplement in C.
This is the concrete multi-session path; milestone 1's static analysis is done
(map format, cells, access, render, post-process, and generation-is-procedural).

## Dynamic-tracing environment ready (historical note)
DOSBox-X is an optional local reverse-engineering tool only; it is never shipped
inside OpenCaptive. Original Captive data for any such local probe must come
from `/Users/bosse/.opencaptive` and must remain there or in temporary local
analysis storage.
The breakpoint procedure described in the original notes was superseded when
the later investigation identified GM.EXE as the level generator and ported it
to C. It is retained below only as historical context, not as the next task.

## Dynamic-trace attempt blocked (2026-08-14)
Attempted the generator trace: launched CAPPO under DOSBox-X (RE tool, via a
.app wrapper so computer-use can observe it) and tried to run it. Obstacle:
synthetic keyboard input to DOSBox-X does not register reliably via computer-use
(typed characters do not reach the emulator; only bare Return gets through), so
CAPPO cannot be driven to a level, and the interactive debugger cannot be
commanded (BPM etc.). So BOTH paths to the generator are currently blocked for
autonomous execution: static = computed-dispatch wall (no caller); dynamic =
can't drive the emulator's keyboard. Options to unblock next pass: (a) DOSBox-X
with a scripted/mapper input file or a debugger command script (-c / a debugger
startup script) instead of live keystrokes; (b) the user drives CAPPO to a level
and I read the memory/backtrace; (c) heavier static analysis of the level-init
dispatch table. Milestone-1 static analysis stands complete regardless.

## BREAKTHROUGH: generator IS statically recoverable (2026-08-14, supersedes "blocked")
The earlier "computed-dispatch wall / needs dynamic tracing" conclusion was
WRONG. A byte-search of the unpacked image (CAPPO_UNP.EX) for real 16-bit loads
of the map address 0x7cb3 (patterns `bf b3 7c` mov di, `be b3 7c` mov si,
`81 c3 b3 7c` add bx, `8d bf b3 7c` lea di) — as opposed to the false-positive
`b3 7c` = `mov bl,0x7c` — pinpoints every map-access site directly. No dynamic
trace, no emulator, no debugger needed. Key facts recovered statically:

- Memory model = SMALL. Code seg loads at CS=0 (file 1024). DGROUP (data seg) is
  at paragraph 0x0e3f: startup does `mov ax,0x0e3f; mov ds,ax` at many sites.
  So a DS-relative datum at offset O lives at CAPPO_CODE.bin[0x0e3f0 + O]
  (CAPPO_CODE.bin = CAPPO_UNP.EX[1024:]). This is how to read all data tables.
- Map: DS:0x7cb3, 64x32 = 2048 bytes (matches cx=0x800 loop below).
- Direction delta tables (read from DGROUP, REAL values):
    DX @DS:0x5e18 (8 signed words) = [0,-1, 0, 1, -1, 0, 1, 0]
    DY @DS:0x5e20 (8 signed words) = [-1, 0, 1, 0, 512, 2054, 6, 520]
  Directions 0..3 are the cardinal steps: 0=N(0,-1) 1=W(-1,0) 2=S(0,1) 3=E(1,0).
- Generator/walker function tree (code offsets in CAPPO_CODE.bin, CS=0):
    0x4749  index calc: cx=word[0x931a] (packed pos: low=x, high=y);
            bx = (y<<6)+x  -> current map cell index.
    0x4764  step: bl=byte[bx-0x7b2d] (a direction/step table), dir = bl&7;
            dir==5 -> call 0x4972 (special); dir==4 -> jump 0x4786 (special);
            else cx += DX[dir], dx += DY[dir]  (walk one cell).
    0x46cc  top loop: increments word[0x931c]; runs 13 iterations (cmp 0x0d),
            each calling 0x4749 then 0x4764 (build a corridor/segment), with a
            sign check that sets word[0x931e]=3 and word[0x92f6]=3 on wrap.
    0x4661  post-processor (already documented): cx=0x800 cells, `and al,0x7f`,
            0x1b -> +5, {0x40,0x43,0x48,0x4b} -> or 0x10.
    0x4707  applies 0x4736 to a plus/neighbourhood pattern (cx/bx +/-1, +/-0x40).
- Runtime-computed seed vars (0 in static image): word[0x931a] (pos),
  word[0x931c] (iter counter), word[0x8d79], byte[0x8cf5]/[0x8cf7]. The seed
  SOURCE (fixed constant vs level number vs timer) is the one remaining unknown
  for exact reproduction; the generation ALGORITHM itself is now recoverable
  purely statically by continuing to disassemble 0x4749/0x4764/0x46cc/0x4972 and
  the step table at DS:(bx-0x7b2d).

REMAINING static-RE steps (tractable, no emulator): (1) disassemble 0x4972 and
0x4786 (the dir 4/5 special cases); (2) read the step/shape table the walker
indexes at DS:(bx-0x7b2d); (3) find the caller of 0x46cc = the "generate level"
entry and where the seed vars are initialised; (4) transcribe to C as a
deterministic generator, then wire map -> captive_view_window + compositor.

## Generator algorithm recovered: throttled drunkard's walk (2026-08-14 cont.)
Full mechanics of the map-fill are now recovered statically:
- 0x46cc = one generation STEP, throttled: inc word[0x931c]; while <= 0x0d just
  return (acts once per 14 calls, so the maze grows incrementally over frames).
  On the acting call: call 0x4749 (index of current pos word[0x931a]), call
  0x4764 (walker: pick a direction from the step table, advance). If the walk
  went out of range (dx sign) it sets the mode flags word[0x931e]=3 /
  word[0x92f6]=3; otherwise it commits the new packed pos to word[0x931a] and
  stamps a plus-brush around it.
- 0x4736 = the cell writer: bounds x<=0x3f, y<=0x1f; then
  map[i] = (map[i] & 0x80) | 0x26  (force low7 = 0x26, keep marker bit).
- 0x4706..0x472a = the plus-brush: stamps centre, W(x-1), E(x+1), N(y-1),
  S(y+1) via 0x4736 (index deltas -1, +1, -0x40, +0x40).
- 0x26 is a DRAWN cell (0x26 > 0x1a), confirmed against the holomap renderer
  0xBAF4 which scans all 64x32 cells and draws every cell with value > 0x1a
  (triple-row video write, stride 0xA0). So the walk lays down structure.
- On-enter cell dispatch (0x478c, NOT generation) reads the cell under the
  player (0x2aba index from DS:5E80/5E82, mask 0x7f) and branches on codes
  0x30/0x2e/0x32/0x33/0x35/0x1e/0x60/0x22/0x36; code 0x36 looks the player pos
  up in a 16-entry x 6-byte teleporter table at DS:0x7C2F and warps.

Transcribed to C (real data, tested): src/data/captive_dos_generator.c now has
captive_gen_carve_cell (0x4736) and captive_gen_carve_plus (0x4706..472a) plus
the earlier deltas/index/bounds/post-processor. test_captive_dos_generator
covers all of them.

STILL NEEDED for exact reproduction: the direction the walker reads at each
step comes from the step table byte[bx-0x7b2d] (DS:0x84D3, runtime-filled) and
the initial pos word[0x931a] — i.e. the RNG/seed feeding the walk. Next: find
where DS:0x84D3 and word[0x931a] are initialised (the "new level" entry), and
what seeds the RNG (level number vs timer). Then the C generator can reproduce
CAPPO's exact per-level maze.

## Data layout + the parallel direction field (2026-08-14 cont.)
The dungeon state is three parallel per-cell/lookup arrays in DGROUP (para 0x0e3f):
- DS:0x7CB3  the 64x32 map (2048 bytes) — cell values, walk stamps 0x26.
- DS:0x84D3  a 64x32 DIRECTION FIELD (2048 bytes, 0x20 past the map end). The
  walker (0x4764) reads byte[index + 0x84D3] (encoded as [bx-0x7b2d]) to choose
  its next step direction. This is the maze "flow field": whoever fills it IS
  the seed-bearing generator.
- DS:0x7C2F  16-entry x 6-byte teleporter/link table (on-enter code 0x36).
Walk start: 0x7148 sets word[0x931a] (walk pos) = word[0x5e95] (current pos),
word[0x931c]=0x64 (throttle primed to act at once), word[0x931e]=1 — i.e. a
"begin carving from here" trigger gated by dx in [0x5c,0x76] and byte[0x92cf]
== 0x1b.

Nothing in code segment 0 writes DS:0x84D3 by immediate (searched bf/bb/be d3
84 -> none), so the direction-field fill lives in another code segment (image is
>64KB / multi-segment) or uses computed addressing. THAT fill + its RNG seed is
the single remaining unknown for byte-exact per-level reproduction. Two ways to
close it next: (a) disassemble the later code segments (file offset >0x10000)
for the routine that stosb-fills a 2048-byte region at DS:0x84D3; (b) one memory
snapshot of DS:0x84D3 + word[0x931a] right after a level is entered, to validate
a reconstructed fill. Everything else in the map subsystem is recovered and, for
the carve/render/layout parts, transcribed to tested C in captive_dos_generator.c.

## New-level entry + state clear (2026-08-14 cont.)
Found the "new level" driver: 0x4284.
- 0x4284 -> call 0x49c8 (state clear): sets DS=ES=DGROUP(0xe3f), preserves
  words[0x9348/0x934a/0x934c], then `mov cx,0x3af2; xor al,al; mov di,0x5e6a;
  rep stosb` — ZEROS the whole dungeon-state block DS:0x5E6A..0x995C, which
  contains the map (0x7CB3), the direction field (0x84D3), the teleporter table
  (0x7C2F) and the position vars (0x5E80/0x5E95). Then seeds a few bytes
  (DS:0x8DBD..0x8DC0 = 3,2,1,0; word[0x8DC3]=1) and copies ROM tables via 0x4B42
  (di=0x8DC7<-si=0x9AF6, di=0x8ED5<-si=0x9B0C, ...).
- After the clear, 0x4284 runs a long init fan-out: 0xE44, 0xE99, 0x435D
  (overlay/gfx load), 0xED7, 0x5500, 0x59F8, 0x4B83 (var clear), 0x5035, 0x69FD,
  0x643B, 0x63D7, 0xBC26, 0x851E, 0x44C4, 0x53C9, 0xA220, 0x432E, ... The maze
  builder (the routine that populates the direction field 0x84D3 with the
  seeded walk directions, then the map) is one of these calls.
NEXT: walk the 0x4284 fan-out to find the routine that writes DS:0x84D3 (the
seeded maze), OR snapshot DS:0x5E6A..0x995C once after a level is entered to
capture the real map+field for validation. captive_dos_generator.c already
reproduces the carve/render/layout faithfully; only the seeded direction-field
fill remains for byte-exact per-level dungeons.

## CORRECTION: role of 0x46cc is unconfirmed (2026-08-14) — honesty note
Do NOT over-read the earlier "drunkard's-walk GENERATOR" framing. New evidence:
- The map (0x7CB3) and field (0x84D3) are filled by NO stosb and NO absolute
  write in code segment 0 (a full opcode scan for mov [imm16] and rep stos into
  [0x7CB3..0x8CD3] finds only 4 single-cell pokes at 0x83C3/0x83FA/0x88B8).
  So the map is only ever written cell-by-cell by the stamp writer 0x4736.
- 0x46CC and 0x4749 are entries in FUNCTION-POINTER DISPATCH TABLES in DGROUP
  (0x46CC at DS:0xCAFD; 0x4749 in six table slots at DS:~0xAE09.. etc). They are
  dispatched by type/index, not called linearly from the new-level driver.
Therefore 0x46CC is a table-dispatched handler whose ROLE (level generator vs.
per-entity/creature walk that reveals-or-carves as it moves vs. a cell-type
handler) is NOT yet confirmed. What IS confirmed and faithfully transcribed:
the map-mutation PRIMITIVES — stamp writer 0x4736 (map[i]=(map[i]&0x80)|0x26,
bounds 64x32), plus-brush 0x4706..472A, post-processor 0x4661, cardinal deltas
DS:0x5E18/0x5E20, index (y<<6)+x, and the holomap wall test (>0x1A at 0xBAF4).
src/data/captive_dos_generator.c transcribes those primitives correctly; it does
NOT assert they constitute the whole level generator. Confirming 0x46CC's role
needs either resolving the DGROUP dispatch table at DS:0xCAFD (what indexes it)
or one runtime observation. This correction supersedes the "generator algorithm
recovered" heading's implication that 0x46CC is definitively the level builder.

## RIGOR NOTE: dispatch-table claim retracted; limits of flat seg-0 analysis
Retract the "0x46CC is a DGROUP dispatch handler at DS:0xCAFD" claim from the
previous section: 0x46CC occurs at file 0x1AEED = DS:0xCAFD, an ODD offset that
straddles two entries of a word-aligned table whose real entries are cbXX/ccXX
addresses — i.e. a coincidental byte match, not a pointer. Likewise several of
the 0x4749 "table" hits are at odd offsets and are unreliable.
Rigorous conclusion: in code segment 0, 0x46CC has NO confirmed caller (no near
CALL, no clean word-aligned pointer entry). It is therefore reached from the
SECOND code segment (the image is >64KB: DGROUP occupies para 0x0E3F..~0x1E3F,
and there is code after it at file >0x1E3F0 that a flat CS=0 disassembly does
NOT decode correctly), or by computed/far dispatch. The same segment-2 code is
the most likely home of the direction-field (0x84D3) seed fill, which is absent
from segment 0.
WHAT REMAINS SOLID (unaffected by the above): the transcribed map-mutation
primitives in captive_dos_generator.c (stamp 0x4736, brush 0x4706, post-proc
0x4661, deltas 0x5E18/0x5E20, index (y<<6)+x, bounds, wall test >0x1A at 0xBAF4)
— each verified against the original bytes and unit-tested. Confirming the
driver/role and the seed requires correctly disassembling the second code
segment (relocate to its real load segment, then analyse) or one runtime
snapshot of DS:0x5E6A..0x995C after a level is entered. Next concrete static
step: carve segment 2 out of the image and disassemble it as its own segment.

## GENERATOR CORE RECOVERED: RNG + phase machine + lifecycle (2026-08-14)
The driver DOES exist in segment 0 — the earlier "no caller" was a search gap.
Full generator now recovered statically:
- RNG (0x44EF..0x44FA), an LCG on word[0x9322]:
    state = state * 0x05E5 + 0x0029   (mod 2^16)
- Direction (0x4605): al=state&0xff; rol al,1; rol al,1; dir = al & 3  (0..3).
- Per-tick driver: the main mode handler at 0x44CE runs the RNG each tick, then
  at 0x4514: `if word[0x931E]!=0 call 0x4610` (the generator dispatcher).
- Dispatcher 0x4610 keyed on word[0x931E] (phase):
    phase 1 (0x4622): decrement word[0x931C]; when it hits 0, carve a 5x5 ROOM
      around word[0x931A] (cx-=0x202 to top-left, 5x5 loop via 0x2ABA index,
      cells with ch&0x7e==0x28 get byte[di]-=2), then set phase 2.
    phase 2 (0x46CC): throttled drunkard walk (acts 1-in-14), step via 0x4764
      using the direction, then stamp the plus-brush of 0x26; on out-of-range it
      sets phase 3 (word[0x931E]=3, word[0x92F6]=3).
    phase 4 (0x468A): finalize.
- START (0x7148): word[0x931A]=word[0x5E95] (start pos), word[0x931C]=0x64,
  word[0x931E]=1.
- COMPLETE (0x64xx handlers): set word[0x931E]=0, place the party at the entry
  coords word[0x8CF5]/word[0x8CF7] into word[0x5E80]/word[0x5E82].
- SEED: word[0x9322] is zeroed by the level-init clear (0x49C8) and only ever
  advanced by the LCG (no explicit per-level reseed found), so the maze follows
  from the RNG state at generation time. A faithful C reimplementation of this
  exact RNG + phase machine reproduces the game's own generator output (real
  Captive data); a single runtime snapshot can pin the exact seed for a numbered
  level if byte-exact level-N matching is later required.

Transcribed to tested C (captive_dos_generator.c): captive_gen_rng_next
(0x05E5/0x0029) and captive_gen_rng_dir (rol-rol-&3), alongside the carve/brush/
post-proc/deltas/index/bounds primitives. NEXT (task #7): assemble the full
phase machine (room carve + throttled walk) into a deterministic C generator and
wire its map into captive_view_window + the compositor.

## Multiple map systems; the RNG feeds entity "diggers" (2026-08-14)
Clarification after tracing where the RNG direction (0x4605) is consumed: it is
called from 0x4561/0x45CC/0x45D5, all inside the ENTITY update 0x454A — NOT the
maze walk. So randomness drives 8 entities (records at DS:0x5EB7, stride 6:
word=pos, byte+4=dir, byte+5=state), updated in the 8x loop at 0x4503. Each
entity: takes/refreshes an RNG direction, moves (0x6284), and where it lands on
a cell of type 0x20/0x60 it rewrites it to 0x1E (byte[di]=(byte[di]&0x81)|0x1E);
blocked terrains 0xFF/0xFE/0xFA/0x28/0x36 make it repick a direction. These are
random-walking "diggers".
So at least THREE systems mutate the 64x32 map: (1) the phase machine
(0x4610: 5x5 room carve + drunkard walk stamping 0x26, driven by word[0x931E]);
(2) the 8 RNG diggers (0x454A stamping 0x1E); (3) the on-enter cell handlers
(0x478C). Disentangling which of these is "initial level generation" vs. runtime
creature/gameplay behaviour is the remaining RE work, together with the still-
unlocated fill of the walk's direction field DS:0x84D3.
SOLID + TESTED so far: the RNG (LCG 0x5E5/0x29) and its direction extraction,
the carve/brush/post-proc primitives, deltas, index, bounds, wall test, and the
full data layout + generator lifecycle map. These are real, verified building
blocks; a byte-exact whole-dungeon generator additionally needs the three
systems disentangled (or one runtime snapshot of DS:0x5E6A..0x995C to anchor it).

## CORRECTION: DS:0x84D3 is a per-cell FLAGS/visibility array, not a direction field
Tracing writes to map+0x820 (= DS:0x84D3) shows it is accessed with BIT ops, not
as 0..7 directions:
- 0x6580/0x659F: the auto-map REVEAL. For a cell whose map value (&0x7E)!=0x60 it
  sets field bit 0x80 on the cell (or byte[di+0x820],0x80) AND on its 4 bounds-
  checked neighbours (di+0x821 E, di+0x81F W, di+0x860 S, di+0x7E0 N). bit 0x80
  = "explored/visible" (drives the holomap).
- 0xC3F9/0xC404: test/or bit 0x40 of the same field byte (another per-cell flag).
So DS:0x84D3 is a per-cell FLAGS byte (bit7=revealed, bit6=another flag, ...),
NOT the maze "direction field" the earlier notes assumed. Consequently the
0x46CC walk's `byte[index+0x84D3] & 7` reads the LOW bits of that flags byte
(normally 0), so 0x46CC is NOT confirmed to be the maze generator either.
NET (honest): the map's INITIAL structure builder is still not cleanly isolated.
The strongest remaining candidate for procedural carving is the 8 RNG "diggers"
(0x454A), but they may equally be creature behaviour. Captive's dungeon is a web
of subsystems (carve phase machine, diggers, visibility reveal, on-enter, teleport)
all sharing the 64x32 map + this flags array; cleanly separating "level generation"
from runtime behaviour needs deeper multi-pass RE or one runtime snapshot. What is
solid and tested stays solid: the RNG (LCG 0x5E5/0x29), the carve/brush/post-proc
primitives, the deltas/index/bounds, the wall test, and the data layout — none of
which depend on this correction.

## STRUCTURAL CONCLUSION: no monolithic generator; map built by command/tick subsystems
Exhaustive search settles where generation lives:
- The whole-image scan for map-address immediates (DS:0x7CB3 loads) finds hits
  ONLY in code segment 0 (file <0x10000). CAPPO is small-model (DS=DGROUP
  everywhere), so any map-writing code MUST use those DS-relative addresses.
  Therefore the code after DGROUP (file >0x1E3F0) does NOT touch the map, and the
  map generator is entirely in segment 0.
- In segment 0 the ONLY code that writes map cells is: the phase machine
  (0x4610: 5x5 room carve + drunkard walk, stamps 0x26), the entity update
  (0x454A: stamps 0x20/0x60 -> 0x1E), the 4 single-cell pokes, and the on-enter
  handlers. The entity array (0x5EB7, 9 slots) is populated by SPAWN routines
  (0x70ED) driven by command codes (dx 0x6C..0x7F), and the phase machine is
  kicked by 0x7148 (also command-gated: dx range + byte[0x92CF]==0x1B). The main
  tick dispatches through jmp word[0x8D5B] (0x44C9); no immediate write to
  0x8D5B exists, so the mode pointer is set indirectly.
CONCLUSION: Captive does not build the dungeon in one monolithic "generate level"
call. The 64x32 map is produced by these command/tick-driven subsystems (the
carve phase machine + the RNG entities), i.e. generation is interleaved with the
game loop and the level-entry command sequence. A native reimplementation must
therefore drive the SAME subsystems from the level-entry sequence, not port a
single function. The verified pieces (RNG LCG 0x5E5/0x29, carve primitives,
deltas, index, bounds, wall test, flags/visibility semantics) are the real
building blocks for that; the remaining work is to recover the exact level-entry
trigger sequence + parameters (which commands, in what order, with what start
positions) — best pinned by one runtime trace, since it is control-flow through
the command dispatch rather than a single routine.

## Runtime capture pipeline PROVEN WORKING (2026-08-14) — one step left
Built and verified a non-debugger way to read Captive's live dungeon state:
- DOSBox-X `autosave=N` writes periodic savestates (no heavy debugger needed).
  Config at opencaptive-re/capsnap/cap.conf mounts the game dir and runs CAPPO.
- A savestate is a ZIP whose `Memory` entry is the full guest RAM (16MB).
- opencaptive-re/capsnap/extract_map.py locates CAPPO in that RAM by its RNG
  code signature (a1 22 93 ba e5 05 f7 e2 = CODE 0x44EF), derives code_base and
  DGROUP, and reads the map at DGROUP:0x7CB3 and flags at DGROUP:0x84D3, dumping
  <state>.map.bin / <state>.flags.bin — REAL level data for the C engine.
- Verified end-to-end: CAPPO's code was found (code_base=0x82C8) and the map
  region read correctly. In a fresh CAPPO boot the map is all-zero (confirming
  the level is generated only after the game is driven past its title/FILEPLAY
  into play; CAPTIVE.BAT is INTRO -> FILEPLAY -> CAPPO <arg>).
THE ONLY REMAINING STEP is to drive CAPPO into a dungeon so a level exists in
RAM, then run extract_map.py on the autosave. Driving needs live keystrokes:
DOSBox-X AUTOTYPE can't fire while CAPPO holds the shell, and interactive GUI
control here was declined. So this final step needs the user to either (a) run
CAPPO to its first dungeon once with capsnap/cap.conf's autosave on (the state
is captured automatically), or (b) grant emulator GUI control. With the captured
<state>.map.bin, the native engine can render the REAL level immediately, and
comparing several captures pins down the generator parameters for full native
generation.

## AUTONOMOUS EXECUTION of the real generator via Unicorn (2026-08-14) — no emulator GUI
Breakthrough: CAPPO's actual generation code can be executed directly in a
Unicorn (x86-16) harness — no DOSBox GUI, no user input, no keystroke driving.
opencaptive-re/emu_gen.py:
- loads CAPPO_UNP.EX's load image at seg 0x1000, applies the MZ relocations,
  sets CS=0x1000, DS=ES=DGROUP(0x1E3F), stack, and stubs INT 10/16/21/33.
- Validated end-to-end: running CAPPO's RNG bytes (0x44EF) reproduces the LCG
  exactly (seed 0->0x29, 0x3039->0x4026, 0xABCD->0xAF8A) — the harness executes
  the real code correctly.
- Calling the new-level driver 0x4284 runs the whole init fan-out cleanly and
  returns; it sets up state but does NOT itself build the maze (word[0x931E]=0),
  confirming generation is a separate, triggered step.
- Triggering generation (word[0x931A]=start, word[0x931C], word[0x931E]=1) and
  driving the phase dispatcher 0x4610 executes the real carve code and STAMPS
  0x26 cells into the map at DS:0x7CB3 (verified: 49 cells written, a walk
  column). So the real generator runs autonomously and writes real map bytes.
REMAINING to get a COMPLETE level: the single phase-machine walk is degenerate
because the walk direction comes from the per-cell flags low bits (0x84D3), which
are populated during play; the fuller maze is built by the 8 RNG "diggers"
(0x454A) over many ticks. Next: drive the full tick handler 0x44CE (RNG +
diggers + phase machine) across simulated ticks, with diggers spawned as the
game does (0x70ED), so the real code fills the whole 64x32 map. Then read
DS:0x7CB3 and feed it through captive_dos_map_to_level() -> renderer. This path
needs NO user input and NO GUI — it runs the game's own code. (extract_map.py's
savestate route remains a valid cross-check.)

## KEY INSIGHT from autonomous runs: generation REFINES a template (2026-08-14)
Driving the real code in Unicorn revealed the true generation model:
- The phase-machine WALK (0x46CC) reads its step direction from the per-cell
  flags low bits (0x84D3). With an empty map those are 0, so the walk goes
  straight -> it stamps a single degenerate column (observed: 49 cells at x=32).
- The phase-1 ROOM carve (0x4622) only alters cells where (val&0x7E)==0x28, and
  the diggers (0x454A) only convert cells of type 0x20/0x60 -> 0x1E. On an empty
  (all-zero) map NONE of these fire.
=> These subsystems do NOT build the dungeon from nothing; they REFINE an initial
   map TEMPLATE made of cells 0x20/0x28/0x60 etc. The template must be produced
   earlier by a routine not yet identified, OR loaded — note 0x435D loads a file
   via INT 21 (stubbed to empty in the harness), and the BIOS comm area 0040:00F0
   (set by FILEPLAY/GM before CAPPO) carries parameters CAPPO reads at startup.
NEXT to get a COMPLETE real level autonomously: find the template source — either
(a) the routine that stamps the initial 0x20/0x28/0x60 layout, or (b) let 0x435D's
file load succeed in the harness (feed the real CAPICS/overlay bytes) and re-run,
or (c) provide the 0040:00F0 params FILEPLAY passes. Then drive 0x4284 + ticks and
read DS:0x7CB3. The Unicorn harness (opencaptive-re/emu_common.py + emu_tick.py)
already executes the real code headlessly and correctly (RNG + phase machine
verified), so this is now pure RE of the template stage — no user input, no GUI.

## EXHAUSTIVE autonomous sweep (2026-08-14): generator is parameterized, not a bare call
Ran emu_sweep.py: after 0x4284 init, snapshot memory, then call EACH of the 853
near-call targets in code segment 0 (memory restored between calls) and check
whether the map at DS:0x7CB3 gains a template (>50 cells in 0x1A..0x6F). Result:
ZERO hits. So no single function, invoked from the initialized state with no
arguments, generates a dungeon. Combined with the trace result (only 0x49E3
clears the map during normal ticks), this exhaustively establishes that Captive's
maze generator is PARAMETERIZED and STATE-DRIVEN: it fires only from the
probe-entry flow with the right inputs (the level/probe params GM/FILEPLAY pass
via BIOS comm area 0040:00F0, plus the base/probe game state and mode transition
through word[0x8D5B]). It is not reachable by a bare call.
CONSEQUENCE: producing a real generated level autonomously now requires supplying
those inputs — i.e. reconstructing the probe-entry parameter setup (which level
number, the 0040:00F0 bytes, the mode handler value, entry coords 0x8CF5/0x8CF7)
and then running the tick loop. That is a bounded but genuinely multi-session RE
task. Tools are all in place (emu_common.py harness executes real code + traces
map writes; captive_dos_map_to_level renders the result). The fast alternative
remains one user-driven capture (capsnap/ pipeline) of a real level.

## Full-boot emulation (2026-08-14): game runs headless but waits for UI navigation
Ran CAPPO's real game entry 0x4260 in the Unicorn harness with INT stubs, port-I/O
stubs (VGA status 0x3DA toggles for vsync waits), and an emulated timer tick
(periodic decrement of the CS-relative frame counter cs:[0x1A]). Results:
- Without the timer, the boot hangs in a frame-delay spin at 0x439E
  (cmp cs:[0x1A],0; jne) — cs:[0x1A] is a countdown decremented by the timer ISR.
- WITH the emulated timer, the game advances past that delay into its main
  presentation loop (settles around 0x4404, the screen-buffer rep movsw), running
  frames — but the map at DS:0x7CB3 stays empty across 60x4M instructions.
CONCLUSION (execution-proven, not assumed): CAPPO boots and runs headless, but it
does NOT auto-generate a dungeon; it sits in the base/menu UI waiting for the
player to NAVIGATE into a dungeon (probe select + land). That navigation is
mouse/icon + render dependent, so a headless harness cannot drive it blind.
Combined with the exhaustive 853-function sweep (no bare call generates a level),
this is the definitive characterization: the maze generator is reachable only
through interactive UI navigation. Autonomous completion therefore requires
reconstructing that base/probe navigation flow (large, multi-session) OR one
user-driven level capture (capsnap/ pipeline, built + proven). All other pieces
(RNG, carve primitives, data layout, render converter, execution harness) are
done and tested.

## Rendering + input injection (2026-08-14): game seen at probe UI; multi-step gate
Extended the Unicorn harness to render CAPPO's framebuffer and inject input:
- CAPPO renders to an off-screen buffer at seg 0xB000 (~26k nonzero bytes). A
  linear 4bpp decode shows a status/panel row + the text "CAPTIVE" and a GRID at
  the bottom — i.e. the game is sitting at its pre-dungeon probe/mission selection
  screen (evidence: opencaptive-re/cappo_b000_linear.png). The dungeon map at
  DS:0x7CB3 is empty, confirming no dungeon is entered.
- Implemented INT 33 mouse (reset/get-pos/get-press) and swept button-1 clicks
  across the whole grid region (x 110..300, y 120..195, press+release each). The
  map stayed empty at every position: blind clicks do NOT launch a probe.
CONCLUSION (now proven with the game running, rendering, AND receiving injected
input): reaching a dungeon requires the specific MULTI-STEP probe-launch UI
sequence (select probe/target/confirm), which cannot be reproduced blind. The
harness can now run + render + drive CAPPO, so the remaining autonomous path is
to decode the 0xB000 framebuffer format precisely, read the UI state, and script
the exact probe-launch interaction — a bounded but multi-session task. The fast
alternative is unchanged: one user-driven capture via capsnap/. All non-interactive
pieces (RNG, primitives, layout, render converter, harness) are done and tested.

## ROOT CAUSE of input gate (2026-08-14): CAPPO is driven by hardware ISRs, not INT polling
Instrumented every software interrupt during the main loop: CAPPO makes ZERO
INT 33/INT 16/INT 21 calls while running at 0x4404. It does not poll input via
BIOS/DOS interrupts. Instead it installs its OWN hardware ISRs at boot (INT 9
keyboard reading port 0x60 directly; the timer INT 8/1C; the mouse IRQ) and the
main loop waits on flags those ISRs set. A headless Unicorn run never raises
hardware interrupts, so no key/mouse input ever reaches the game — which is the
true reason blind INT 16/INT 33 injection and mouse sweeps did nothing.
PRECISE REMAINING MECHANISM to drive CAPPO autonomously: (1) read the installed
INT 9 vector at 0000:0024 and periodically INVOKE that handler with a scancode
staged for its `in al,0x60` (delivering real keypresses); (2) likewise drive the
mouse handler; (3) then reverse the exact navigation sequence (title -> new game
-> probe select -> land) that reaches a dungeon, using the framebuffer render to
read UI state. Each is bounded but together they are genuinely multi-session
(it is effectively building the input/interrupt layer of an emulator plus
reversing Captive's front-end flow). The harness already runs + renders CAPPO, so
this is the concrete continuation. Fast alternative unchanged: one user-driven
capsnap capture. All non-interactive engine pieces remain done and tested.

## Precise continuation roadmap (2026-08-14): install ISRs + reverse front-end nav
Diagnostic: firing INT 9 failed because the vector at 0000:0024 reads 0000:0000 —
the harness starts at the game entry 0x4260 and SKIPS the C-runtime startup at
0x0084 that installs the game's interrupt handlers (INT 9 at 0x0155..0x018B, etc).
So no ISRs exist to fire. The correct continuation is:
1. Start emulation at the true entry (CS:IP 0:0 -> jmp 0x84) with ES=PSP set up
   (PSP seg just below the load seg, command tail length 0 at PSP:0x80), stubbing
   the startup's INT 21 (alloc 0x48/0x4A) and INT 33 (mouse init). This runs the
   full init, INSTALLS the ISRs, then falls into the game loop (called at 0x019B).
2. Fire the now-valid INT 9 handler with staged port-0x60 scancodes to deliver
   real keypresses; drive the mouse handler similarly.
3. Reverse Captive's FRONT-END navigation using the framebuffer render (already
   working, 0xB000): the exact key/click sequence title -> new game -> probe
   select -> land that reaches a dungeon. THIS sequence is the genuine unknown;
   it needs UI-state decoding + interaction RE (or knowledge of how the game is
   played), and is the multi-session core of the remaining work.
Everything up to step 3 is mechanical and tool-supported; step 3 is the real
research. Fast alternative remains one user-driven capsnap capture. All
non-interactive engine pieces (RNG, primitives, layout, render converter,
run+render+drive harness) are complete and committed.

## Full-boot needs a DOS environment (2026-08-14): the multi-session wall, concretely
Running CAPPO from the true entry (to install ISRs) with a PSP + INT 21 get/set-
vector + alloc stubs FAULTS at 5000:FF96: the startup allocates memory and then
jumps into OVERLAY code it loads from disk via INT 21 file reads (which the
harness stubbed empty). So faithful headless execution of the full boot requires
serving CAPPO's real overlay/graphics files through a working DOS file layer AND
emulating memory management/overlays — i.e. reimplementing enough of DOS that it
is effectively a mini DOS emulator (which DOSBox already is). This is the concrete
reason the autonomous full-boot path is genuinely multi-session.
NET, definitive: two ways to a real Captive-1 level remain, both real:
 (A) run CAPPO in an actual DOS environment (DOSBox) and reach a dungeon, then
     capture via capsnap/ — the interactive step (needs the game driven; GUI
     control was declined here, so it is a one-action user handoff); or
 (B) build the missing DOS layer in the Unicorn harness (file I/O serving the real
     files + overlays + memory mgmt), then fire the ISRs and reverse the front-end
     navigation. Bounded but multi-session.
The direct-call harness (start at 0x4260) already runs the game's non-overlay code
and stamps real map bytes, and captive_dos_map_to_level renders a captured/generated
map. Everything not requiring the interactive DOS front-end is complete + tested.

## RESOLVED (2026-08-20): the level generator is GM.EXE, run headless

The open question above ("find the routine that FILLS 0x7CB3") is answered, and the
"multi-session DOS-overlay wall" is no longer the blocker for level generation.
CAPPO.EXE is only the front-end/menu; the actual dungeon LEVEL is generated by a
**separate child program, GM.EXE**, which CAPPO launches via **INT 21h AH=4Bh
(EXEC)** from its level-setup path. This is why CAPPO alone never produced a level:
with EXEC stubbed in the harness, GM.EXE never ran, so every state-1->3 transition
bounced straight back to the menu.

Chain (CAPPO_CODE.bin offsets, CS=0; DGROUP para 0x0E3F):
- mode init `0x4284` (dispatched with the per-tick handler `0x44CE` from ~0x0E88)
  sets game state = 1 and runs the setup chain;
- per-state setup `0xC9D9` -> `call 0x10DBC` (near-wrap = `0x0DBC`) = LEVEL SETUP;
- `0x0DBC` writes a custom low-memory argument record at `0000:04F0` (four GM
  input words at +4/+6/+8/+A, DGROUP at +2), then calls INT 21 AH=4Bh on the
  program name at `DGROUP:0x08` = **"GM.EXE"** (bytes 47 4D 2E 45 58 45 00).
  The DOS `ES:BX` EXEC parameter block is separate; in the captured route it is
  zeroed. GM.EXE's entry code itself reads its four AX/BX/CX/DX inputs from
  physical `0000:04F4..04FA`;
- the state-1->3 transition `0x4520` (fires when party==cursor and phase!=4) is
  verified reached; it only "sticks" once GM.EXE has laid down a real level.

GM.EXE (LZEXE-packed 10541b -> `unlzexe` -> GM_UNP.EXE 40408b). It makes NO file/
DOS calls except exit (AH=4Ch): it is a pure-computation generator that reads the
mission params from fixed low memory (`0000:04F4..04FA`) and writes the generated
map directly into memory via absolute segments (DOS has no memory protection).
Generation pipeline (GM_UNP.EXE offsets, verified by emulation):
- `0x2F2`  seed/init from the mission parameter (word[0x3078]);
- core placement state machine at `0x1F00`+ (writers 0x1F2B/0x05E7/0x26B5) FILLS the
  input map (words at 0x2CF:0x38) — dispatches on cell type + counters to room/
  corridor/feature placers (0x1F95/0x1F8D/0x24A9/0x2055/...);
- `0xEE`   the 2048-cell generate+translate loop: for each cell it calls the code
  translator `0x129` and writes the result to the output map at `0x2CF:0x5A68`
  (di=word[0x3578]); a bounded loop that returns cleanly;
- copy loop `0xCD..0xE7` distributes the finished tables back into CAPPO's DGROUP
  via the `0000:04F0` far pointer (incl. the 64x32 map at DG:0x7CB3), then GM exits.

Verified end-to-end in the Unicorn harness (opencaptive-re/, real game files only):
- `emu_drive2.py` now implements INT 21 AH=4Bh: on EXEC it loads GM_UNP.EXE above
  CAPPO in shared memory and runs it; GM's writes correctly target CAPPO's map.
- `gmbuf.py`/`gmclean.py` run GM standalone with a mission param, stop at gen_ret
  (0x128) and read the clean 64x32 map at 0x2CF:0x5A68 — producing DISTINCT real
  base layouts per mission (ax=1/2/3 differ), with clear rooms and corridors.

Output cell codes (GM display format, from the `0x129` translator): 0x00 = empty/
outside, 0x20 = floor/default, 0xA0 = wall (translation of source 0x20), plus door/
feature tiles. CAPPO's holomap renderer uses `(code & 0x7F) > 0x1A` to decide
which map cells to draw; that threshold is not a dungeon movement classifier.
OpenCaptive keeps the generic captured-map converter separate and uses
`captive_gm_output_map_to_level` for GM output and validated dungeon handoffs.
Its movement gate follows the directly decoded CAPPO state-3 step outcomes:
`0x20`, `0x60`, and the nonnegative `0x1E` status are admitted; marked cells and
explicit negative-status values are blocked; position-list-dependent codes stay
blocked until their records are decoded. Native party movement applies this
conservative predicate to known GM cells and then preserves two interaction
states represented separately in the native map: an ordinary GM door whose
source type is `0x22` and raw code is `0x10..0x13` becomes traversable only
after its `CellType` changes to floor, and marked `0x1E`/`0x20`/`0x60` floor
cells remain traversable after their native cell state is updated. The gameplay
loop checks live creature occupancy independently, so a marked enemy cell
cannot be entered while its creature is alive; a test kills a creature and
confirms its now-empty floor cell can be entered. A generated-door test also
confirms unrelated blocked raw code `0x44` remains impassable. The
generator-selected `0xA0` entry is opened separately. These narrow native
state exceptions do not establish parity for CAPPO's remaining cell events or
position-list-dependent records. Missions 1–3 contain 1,469, 1,433 and
1,473 output-0x00 cells respectively; their generator source-type word is 0
throughout, confirming these are empty cells rather than default floor.

The translated byte is not a one-to-one feature identifier. The byte-exact
`captive_gm_translate_cell()` compare chain maps several source codes to the
same output, and some branches also depend on the parallel auxiliary byte or
the `ax` parameter. For example, output `0x20` is returned for source
codes `0x1F`, `0x11`, `0x7F`, `0x0F`, `0x10`, `0x0C`, and for the default branch;
output `0x36` is returned for source `0x25` and for `0x1A..0x1D`. Source
`0x22` derives output `0x10..0x13` from auxiliary bits, while `0x2C` copies
the auxiliary byte and `0x15` adds `0x40` to it. Native GM generation now keeps
each source-type word and selector beside the translated byte. A copied-back
CAPPO checkpoint reconstructs those inputs only when its authenticated GM
parameters reproduce the entire captured output map; otherwise the fields stay
explicitly unknown. A texture or gameplay classifier must not treat a
translated output as a unique feature ID.

### Transcribed to the codebase
`0x129` (the per-cell code translator) is transcribed byte-for-byte into
`src/data/captive_gm_translate.c` (`captive_gm_translate_cell`) and verified in
`tests/test_captive_gm_translate.c` against the 256-entry ground-truth table
captured from the real GM.EXE (opencaptive-re/xlate_ref.py), plus the dh/ax/marker
special cases.  Remaining for a fully-native generator: transcribe the `0x1F00`
placement state machine and the `0x2F2` seed model (the RNG/counter model), which
feed the already-transcribed translator.  Until then, real levels are obtainable by
running GM.EXE headless (gmbuf.py) and converting via `captive_dos_map_to_level`.

### GM.EXE generation is DETERMINISTIC per mission param (2026-08-20)
Verified in the harness: running GM.EXE with the same mission parameter yields a
byte-identical 64x32 map every time (no time/entropy seeding — the seeds at 0x2F2
are the fixed constants 0x8882/0x8881); different params yield different maps.
Consequences:
 - A level extracted from GM.EXE for a given mission is byte-identical to what the
   game produces at runtime, so it is faithful REAL data (not a one-off snapshot).
 - A native C transcription of the generator can be verified byte-for-byte against
   the GM.EXE oracle (opencaptive-re/gmbuf.py) for every mission parameter — the
   safe, drift-free way to port the ~dozen stateful generation passes incrementally.
Two real completion paths, both non-synthetic: (A) full native transcription of the
generator (large but oracle-verifiable, deterministic target); (B) extract the real
deterministic levels via GM.EXE and load them through captive_dos_map_to_level.

### Teleportation and rollback

Movement and teleportation update the live party marker while preserving the original GM bytes. Locked irises are rejected as teleport destinations. When a destination is occupied, the party position and marker are restored together.

Native dungeon clicks on an adjacent door directly ahead now invoke the same interaction as Enter. The viewport hit test follows the native projected door rectangle and preserves the existing facing and lock checks. The viewport test covers all four directions.

The original-descriptor renderer now draws ordinary door artwork from the local door sheet in its back-to-front pass. The sprite uses the existing native projection shared with door hit testing. Its scaling remains a native approximation of CAPPO’s door animation. A synthetic viewport test checks the door differs from a wall.

The SDL flow check also renders the first native dungeon view with locally loaded panels. It checks repeatability, viewport bounds, pixel variation and a change of view on rotation. It keeps frames in memory. These checks do not establish pixel parity with DOS.

## Native landing movement comparison

The landing comparison now calls the native game's movement gate on a
freshly generated landing, including its cell-type and landing-marker checks.
Local comparisons for handoffs 0/0/2/0, 6/67/2/0, 9/87/2/0, 8/107/2/0,
3/123/2/0 and 5/135/2/0 matched all 24 direction checks. The two isolated
landings had no open direction in the original helper either. These results
cover translated GM maps at entry, before runtime changes and occupancy.

With `--all-cells`, the comparison checks all in-bounds cardinal steps of
one generated map before CAPPO runtime changes. Native movement now rejects
entry to the raw `0x2E` landing marker, including the initial landing cell.
Six local handoffs matched 48,000 steps with zero differences. LAND can still
place the party on the marker. The departure interaction and any runtime
marker changes remain unverified.

### Door direction conversion

CAPPO 2AAD steps toward decreasing map X for raw direction 1 and increasing
X for raw direction 3. Native east and west use increasing and decreasing X
respectively. The door gate at 7024 compares the raw cell direction with
the raw facing. Native door interaction and terrain reachability now convert
the native heading before comparing it with the preserved GM cell code.

Run `python3 tools/verify_captive_door_direction.py LOCAL_CAPPO_EXE BUILD_DIR/captive_landing_event_fingerprint`
to check all 16 door/facing combinations and the four forward vectors against
local CAPPO code. This check covers the direction gate, leaving the other
runtime conditions to their existing tests.

Both native DOS handoff and live-snapshot import now convert the raw CAPPO
facing to native coordinates. The raw decoder retains the original code for
CAPPO-specific analysis. The import test exercises all four raw headings.

### Panel selection gate

CAPPO 7855 checks the setup phase and scans nine position words in order.
The native gate returns the first matching one-based selection. The local
`verify_captive_panel_selection.py LOCAL_CAPPO_EXE BUILD_DIR/captive_landing_event_fingerprint`
comparison checks this boundary against CAPPO. The native runtime now generates
the nine positions from GM and retains the selected index in saves. Computer
command handling and authentic probe retrieval remain unimplemented.

The local landing audit with `--check-setup --check-saves` found ten marked
Mission 0001 routes. Five had no static path to the setup waypoint, three had
no immediate passage, and two led to a dead end after the first step. The
audit returned failure. Only the first route's live setup walk was verified.
Recovery checks do not establish campaign completion.

### Persistent return-map changes

The runtime snapshot retains whether a return-map operation changed cell codes.
This permits validated GM-derived changes to survive saving after the animation
clock has returned to idle. Older snapshots restore this marker from their
active return phase. A regression test covers the idle save/load case.

### Carving animation and saves

Starting a new carving animation clears the previous camera preview.
This keeps the runtime snapshot valid during phase one. The native route
check exercises a new animation with an existing preview and verifies a
save/load round trip immediately after starting it.

### Runtime markers in saves

CAPPO can change bit 7 of a map byte after GM generation. Live imports retain
GM provenance when the low seven bits match. Save validation now applies the
same rule, preserving the runtime byte across save/load while still rejecting
changes to the translated cell code. The regression test covers both outcomes.

Ordinary door codes retain their door type when the runtime marker bit is
set. CAPPO masks the marker during cell dispatch. Opening the door preserves
the raw byte, and movement still checks active occupants separately. Tests
cover both marker states and all four directions.

### Relocated landing handoff

CAPPO's DGROUP is relocated with the DOS executable. The handoff decoder
now accepts the observed data segment and checks the interior LAND marker
as well as the older north-boundary entry. The importer regenerates the
map from the low-memory GM arguments, checks the selected entry coordinate,
and compares the low seven bits of all map bytes. Runtime marker bits may
differ across the map. The diagnostic uses the same coordinate and map
checks with `captive_map_dump --dungeon-handoff-at DUMP DS`.

The synthetic regression covers a relocated interior landing and rejects
a changed map without modifying the current game. A live DOSBox run reached
the interior coordinate, which the previous north-only gate rejected.

### Normal-selector comparison

GM 0x14B7 now implements the first-world encounter placement pass. The walk
also preserves GM's junction counter reset and wraps room-record probes at
256 bytes. Regression tests cover the first-world cell and junction counter.
Local CPU comparison matches all 1,500 map and landing-coordinate cases for
selector 0 (AX 0..9, BX 0..149, DX 0). Run the map verifier with
`--landing-sweep --sweep-cx 0` to reproduce the comparison. The return-target
verifier with `--landing-sweep --sweep-cx 0 --all-iris` also matches the
copied iris table and return word for the 150 first-world cases. Other input
domains and the runtime phase transition still require verification.

### Setup phase transition

The native setup handoff now models CAPPO's 4520 arrival gate and CA03
selector choice. The local `verify_captive_setup_handoff.py` comparison checks
1,000 cases against the original instructions up to the GM execution boundary.
The engine can generate the phase-3 map with the resulting selector and retain
the selected route across a native save/load. The game loop stages the map and
entity import before committing either to the active game.

The native runtime retains the complete generated schedule, including
multi-instance groups, and advances it during dungeon ticks. Individually
representable groups are also imported for presentation. Unsupported runtime
events pause the game while retaining the last safe state. The setup handoff
and save/load checks cover the transition, but continuous play through the
original campaign remains unverified.

For a stricter local check, run `tools/audit_captive_landings.py` with
`--check-return` in addition to the game and local data paths. This includes
the live setup walk, phase-three movement, return-edge interaction and save
round trips. A party starting on the return edge is also required to leave
and re-enter it. Some generated routes currently fail that extra requirement.
The failure alone does not establish that immediate return is impossible.

CAPPO's post-EXEC code at `0DBC` resets facing to south after each GM
execution. Native setup handoffs now apply that reset. The local
`verify_captive_boundary_steps.py` oracle checks the reset with four initial
directions and compares boundary movement against CAPPO for supplied GM
parameters. For the three failing return-walk routes, all four initial steps
also fail in the original movement helper with fresh records. This comparison
does not cover later runtime events or establish that the routes are playable.

The strict audit also turns north using normal input, requests the return
interaction, recovers to orbit and lands again on a copy of each session.
All ten marked routes pass this recovery check. This recovery discards the
current dungeon and does not establish a playable passage. When a setup
handoff has no available adjacent passage and its orbit token is valid, the
game now displays the pause-menu recovery hint.

`verify_captive_setup_execution.py` executes the local CAPPO setup transition
and runs local GM at the DOS EXEC boundary. It compares the final position,
facing, return clock and map digest with the native generator. Run it with `--reentry` to
exercise the return continuation at `6500` as well. The native continuation
also resets facing south after GM, as the original does. Graphics allocation
and display initialization are skipped by the oracle. Both paths matched for
the ten marked routes in the local Mission 0001 audit.

The first-base route check now dispatches the native right and up keys for
the five locally observed DOS scan codes. It advances the movement cooldown
between inputs and checks position and facing after each attempt, including
the two blocked attempts at the closed iris.

### Generated dungeon links

CAPPO's copy descriptor at DS:1204 maps GM's fourteenth output buffer to
DS:7C2F. GM's source pointer at 3592 identifies the 96-byte buffer. The native
runtime copies these sixteen six-byte records at each level handoff.
Entering raw tile 36 now runs the first-match handler at CS:47F0, retires the
source record and clears the destination cell before relocating the party.
Invalid destinations leave the native party on the source cell.

Runtime snapshot version 8 and save extension CDR6 retain the mutable link
records. Older snapshots rebuild the initial records from the generated level.
The local `verify_captive_landing_links.py` comparison exercises the handler
against CAPPO, including duplicate sources and out-of-map destinations.
Native movement and save/load have separate regression tests. Continuous
campaign traversal remains unverified.

The terrain and setup diagnostics now include link destinations in their
search. They retain the cell entered for each step so replay can issue the
original cardinal input. Searches use the current link records without
retiring them. The replay applies retirement to the actual game state.
Routes requiring a previously cleared destination to be revisited still need
live verification.

### Setup-phase movement

The setup selector uses CAPPO's non-dungeon movement classification. The
native movement gate now applies it during selector 2, retaining the live
marker and directional checks. The local `verify_captive_setup_steps.py`
comparison checks 4,096 cases against CAPPO.
The movement fingerprint supplies a powered test droid so the power gate
cannot mask terrain results. A data-free regression checks that both open
and blocked steps occur in the generated setup graph. This test fixture
does not change the campaign's droid state.

Generated iris records can reference both 0x44 and 0x4C cells. Import now
retains the combination for both codes when the source and table agree.
Older saves with an indexed 0x4C panel stored as a wall recover its index
from the regenerated map after checking provenance.

The Mission 0001 landing audit verified live setup walks and save/load for
all ten marked routes. Its static terrain report excludes temporary actor
vacancies and unopened panels, so some waypoints can still appear unreachable
there. The live walk is the authoritative check for those cases.

A further audit of navigation seeds 1–4 checked 600 routes. Forty had a
landing marker and all forty passed the landing save/load check. Thirty-nine
passed the live interior and setup walks. Seed 2 route 30 stopped at a
placement source-marker event with the party on the same cell. The reason
for this event remains unresolved. The walk diagnostic reports the failing
slot and map cell from the staged pass, along with the party position.
`--explain-setup --json` retains these values under `live_placement_snapshots`.
The pass still rolls back on failure. The captured slot can differ from the
last safe state when earlier slots in the pass changed the map or ring.

## Native scheduled actor occupancy

The live map marker controls scheduled movement. When a group leaves a cell,
the marker can clear even if another scheduled group remains there. The native
bridge permits entry into such a cell when the resident actor's group and
instance match the current schedule. Saves retain both bindings and validate
their positions against the schedule. Unbound actors and duplicate instance
bindings remain invalid. Regression tests cover the movement and save/load
paths with a cleared marker.

The diagnostic return planner also considers scheduled groups absent from the
rendered actor list. It clears their markers only in a search copy and waits
for the live map to permit each step. During a blocked step the audit can
switch to an open alternative after world ticks. The planner regression checks
that the live marker is unchanged. Seed 24, route 74 still lacks a verified
continuous natural return.
