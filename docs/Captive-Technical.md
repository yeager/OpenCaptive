# Captive technical notes

The SDL flow verifier saves at the initial landing before any droid chip is
connected. It turns the party, reloads through F9, and checks the restored
position, facing and movement prerequisite before connecting the droids.

## Native probe discovery

CAPPO's `CS:E2E4` scans the discovery bits at `DS:92F2` in order using
the mask table at `DS:1456`. `CS:E3C8` sets the selected bit after the
reveal animation. The native path retains the ten marker bits in save
state extension version 4, with older saves starting at the first marker.
Landing selection checks the mask as in `CS:D62B`. A carried probe can be
selected with P and dropped by clicking the native map. The native view stays in place during and after the probe animation. The
original drag interaction and base-computer retrieval remain to be implemented. The
route-43 diagnostic supplies two probes explicitly to test the discovery
transaction before entering that route.

> Documentation baseline: v1.1.190. Runtime parity claims remain scoped to the verified boundaries described below.

For the repeatable original-runtime reference procedure, see
[Captive DOSBox-X startup](Captive-DOSBox-X-Startup.md). It records the
separate DOSBox-X launch command, the required VGA/focus step, mouse capture
handling, and the authentic ORBIT-to-LAND rule.

## Runtime model

OpenCaptive starts Captive in its native holomap shell. The ordinary OpenCaptive
path does not start DOSBox-X. Mission 0001 has a native route through the
recovered flight model into orbit; after zooming to scale 0, keypad 9 can pass
CAPPO point-table index 1 through the decoded DDEF eight-unit projection gate.
LAND on that verified route generates the byte-exact GM map with captured
parameters `0/0/2/0`, checks the observed first-base map landmarks, and enters
at `(23,18)` facing south with CAPPO's player marker retained separately from
GM's original cell byte. The native first-base iris sequence, passage into the
dungeon, movement, save, and fresh-process Continue are verified through the
real SDL event loop. This is a source-backed native campaign route, but it does
not reproduce CAPPO's unresolved post-LAND/base-entry transition or its initial
droid chip/name activation. Other mission entry states are not guessed. The
developer/verifier option `--captive-dungeon` remains a direct one-level
generator entry for isolated engine checks.

The standalone `--captive-dungeon` option remains a developer/verifier slice:
it invokes the byte-exact GM port with mission-only parameters and tests a
native level in isolation. It is separate from the verified Mission 0001
menu-to-LAND route above. The native route enters only the captured first-base
state; CAPPO's own callback, droid roster, and chip/name setup are not yet
recreated.

CAPPO movement analysis also found that the old holomap draw threshold was too
broad for party movement. GM output now uses the decoded state-3 `CS:6284` step
outcomes, preserves unmarked `0x10..13` door cells as native doors, and blocks
position-list-dependent codes until their records are available. This remains
a partial cell-step port, not a verified imported-runtime movement match.

For a broader local comparison, run `tools/verify_captive_setup_steps.py` with
the local CAPPO executable, the `captive_step_fingerprint` build target,
`--mode setup` or `--mode dungeon`, and `--all-sources`. Each mode compares
131,072 combinations of origin code, destination code, direction and live
marker against the original step helper. This checks direct terrain outcomes
with fresh position records, and does not establish record-dependent behavior
or a complete playable mission. The executable stays on the local machine.

`tools/verify_captive_character_names.py` compares the native character
initializer with local CAPPO execution for 1,254 names of lengths 1 through 19.
It checks the stored name, the three generated character values and the two
initial skill fields across all four name records. This does not authenticate
the physical chip interaction or the complete initial droid roster.
The name editor accepts the printable characters in CAPPO's input mapping,
including `=`, `.` and `/`. The local comparison also checks that mapping.
Touch controls expose the same characters and a separate delete button.
The landing password dialog also provides a touch keyboard with confirmation,
deletion and cancellation. The native SDL flow check exercises password entry
and cancellation through touch clicks.

A local Mission 0001 runtime snapshot now has a second, explicitly weaker import
path. CAPPO's generic active-map region and player-position bytes were in the
active segment `0x1663`, while the statically documented GM DGROUP
entry/parameter checkpoint at `0x0E3F` was absent from that same post-movement
image. Those `0x1663` bytes alone are not proof of an authentic dungeon map. The
snapshot decoder admits the 64×32 map only when its byte distribution matches
the observed dungeon signature; it rejects the mostly `0x1E` navigation
placeholder. A paired Mission 0001 capture then recovered GM inputs
`0/0/2/0`; all 2,048 runtime cell codes match the authentic native generator
after masking the mutable high bit. The importer retains those inputs and
source/selector/auxiliary provenance only after that complete comparison. The
snapshot bridge now uses the recovered CAPPO
state-3 party-step results rather than the holomap wall threshold: `0x20`,
`0x60` and the nonnegative `0x1E` result are walkable; high-bit markers and
explicit negative statuses remain blocked; position-list-dependent values
stay blocked until their records are imported. Codes `0x40..0x4F` are also
blocked, including the observed `0x44` iris cell; its four-corner opening
sequence remains unimplemented. Unit coverage checks the live `0x20` step, a
blocked high-bit cell and a walkable `0x1E`, while preserving raw bytes. This is
still only a
local snapshot bridge, not a DOSBox-free campaign transition. A frame capture
from that imported state still does not match the landed reference: the native
viewport's map/material path needs further decoding before this can count as a
fully playable dungeon. The import
is opt-in through `--captive-import-runtime-map`; a plain `--captive-dos-dump`
continues to render the original CAPPO frame for parity diagnostics. From the
same local CAPPO snapshot, `captive_runtime_render` and DOS VGA extraction produced
byte-identical full 320×200 PPMs. The optional `--enhanced` renderer exposes
more of the map with authentic PL5 textures, but its projection remains a
compatibility view rather than CAPPO pixel parity.

Native party movement now shares `game_state_move_party()` between the game
loop and save/load verification. The helper accepts only one cardinal step,
checks map bounds and blocks walls and closed doors; the game loop retains
creature occupancy, cooldown, energy, puzzle and teleporter effects. The
parameterized GM save/load test moves to an actually open entry neighbor, saves
and reloads that position, and confirms diagonal, zero-length and out-of-bounds
requests leave the party in place. This verifies the native movement gate and
position persistence, not movement parity with CAPPO's landed runtime.

A second regression uses an actual generated GM door and its preserved
`0x10..13` code. The native F/Enter path leaves it closed when the player faces
the wrong way, opens it when the facing matches the code's low two bits, and
then permits the step. This ports CAPPO's statically recovered door-orientation
gate; it does not establish parity for the rest of the interaction dispatcher
or a live landed-runtime path.

`game_state_new_captive_dos_handoff()` accepts a caller-owned DOS memory
image only when the existing CAPPO decoder structurally validates a dungeon
entry marker, player position and GM parameter set. It imports the original
64×32 cell bytes through the GM-output converter (`0x20` floor, `0xA0` wall,
unmarked door codes `0x10..13` as doors), preserves the GM words and player
facing, and activates the native dungeon mode. A native save/load round trip
preserves the imported raw cell codes, route parameters and moved player
position. Its save header also passes the start menu's Captive Continue check.
Failed validation leaves the current state unchanged. This bridge supports a
validated memory handoff when available; it does not make the native holomap
produce that handoff. Cell rendering and interaction semantics beyond the
recovered step statuses and door codes remain incomplete.
The import function leaves droid records untouched. The current native path has
no active, initialized droids and does not model Captive's initial inactive
droids or their chip/name activation flow yet.

Native Mission 0001 navigation resolves a flight target from the generated
original CAPPO point sets using the verified signed projection and fixed map
cursor `(72,56)`. The route model preserves CAPPO's one-based 151-entry table
indices: set A maps to 1–50 and set B to 51–150. ORBIT starts the native flight
model only when a point projects exactly onto that cursor. The verified point
A[0] resolves to index 1 at scale 7 and offsets `(76,92)`. The holomap uses its
static opening frame, and the transit presentation shows the original
`FLIGHT PATH SET` message without a moving-ship animation or intermediate
CAPPO frames.

Static analysis of the hash-verified CAPPO image now maps the transit position
representation and its main update path. `DS:98C6/98C8` and `DS:98CA/98CC` are
two 32-bit signed fixed-point coordinates: the `C8/CC` words are the low words
and `C6/CA` are the high words, as shown by the original `SUB`/`SBB` updates at
`CS:E08D`–`E0A5`. Initialization at `CS:D7DE`–`D7F0` sets the whole-coordinate
words to zero and the fractional words to `0x8000`. The Pyramid handler at
`CS:DC85` uses the high words and current zoom to recenter the map.
The native view applies the navigation bounds after projection. This keeps
centering on a ship outside the map consistent with restoring that view
from a save.
When the navigation map is rebuilt after a seed change with the same
point layout, the selected flight target is retained if it is still
discovered. An invalid target is cleared.

Route setup at `CS:DB53`–`DB9C` stores the selected point index, derives the
target from `DS:93F4`, and initializes phase 1. `CS:DBA0` computes a table-
based direction from the current and target coordinates. It reads sixteen
16-bit direction-ratio thresholds from `DS:C672`. `CS:DDEF` derives signed
16.16 vector components. The `CS:DFE3`/`E004`/`E036` path schedules and
applies movement steps using the twenty-six-entry step-threshold table at
`DS:C7D4`. Both tables are in the original `0x0E3F` DGROUP, not at the matching
offsets in the code segment. They must be read from the authenticated local
CAPPO image in memory; their values are not embedded in OpenCaptive. The
update loop carries across the fractional and whole words, so replacing it
with constant-speed line interpolation would change CAPPO's movement. Native
code now extracts both threshold tables in memory from the authenticated local
EXE and ports the `DBA0` direction quantizer and `DDEF` normalized signed
16.16 vector calculation as isolated primitives. Unit tests cover quadrant,
threshold-boundary, sign, and wrap behavior. A local extraction check decoded
all 16 direction and 26 movement thresholds and confirmed they are monotonic
without printing or persisting their values. The native game now runs this
model as part of the Mission 0001 route; the isolated primitive checks and the
checkpoint replay provide different levels of evidence.

The E036 movement scheduler is now also represented by the isolated
`captive_navigation_transit_advance()` primitive. It applies the 26 local table
thresholds, the adaptive 10-to-26 step count and countdown, then the original
modulo-32-bit fixed-point position updates. The disassembly at `CS:E075` shows
that each scheduled substep decrements the remaining-distance word, checks
underflow, and only then applies one vector delta. The earlier native primitive
decremented the distance once per call while applying several deltas; that
ordering has been corrected. Its test exercises both sides of the 5000
threshold, table-driven step reduction and the cap of 26 with synthetic
monotonic thresholds, wraparound movement, per-substep arrival, and
incomplete-table rejection. The original threshold values remain decoded from
local CAPPO.EXE at runtime and are not embedded in that test or source.
Reproduce the local route comparison with
`build/captive_navigation_exe_check --flight-route /path/to/CAPPO.EXE`. The
checker authenticates and decodes that executable in memory, generates
Mission 0001 points, and verifies native state against original 240-, 1920-,
and 2160-tick checkpoints, including a phase-6 orbit state.

CAPPO's `DFE3` two-unit direction stepper is now ported as a separate native
primitive. It preserves the original low-byte equality test and full-word
16-bit wrap, including wrapped headings above `0x00FF`. The
`CaptiveNavigationFlight` model wires route selection, initial fixed-point
position/heading, phase 1 alignment, phase 2 transit, the recovered linked-leg
transitions, and phase-6 orbit target updates. CAPPO's `E108` orbit handler
uses the local 64-word sine table; its first orbit leg is included in the
local EXE diagnostic. The native ORBIT action now resolves the selected
Mission 0001 point, starts this model, and advances it on a measured 74 ms host
cadence. A fresh live route advanced 2,160 CAPPO VRT ticks in 31,472 ms and
entered phase 6 at native model update 424, yielding 74.2 ms per update. The
individual intervals varied from 3,445 to 3,572 ms per 240 VRT ticks, so this
average is a calibrated cadence, not continuous timing parity. At phase 6 it enters the original
orbit reference state. During transit the native app keeps the original
holomap surface visible and shows CAPPO's verified `FLIGHT PATH SET` message;
it does not fabricate intermediate VGA frames. The original points and transit
tables are decoded in memory from the local authenticated CAPPO executable and
are neither embedded in the repository nor written to disk. The native route
still has no source-matched moving-ship renderer or continuous timing parity.
The native point-1 DDEF gate is decoded, but ordinary play does not enter a GM
test dungeon through it. CAPPO's original post-LAND state, droid roster and
full runtime parity remain unresolved. The unit test covers
route 1 initialization, transit substeps, linked phase transitions, and
phase-6 entry using synthetic monotonic scheduler thresholds; this is
transition wiring coverage, not proof of original per-tick parity. Against the
local, hash-authenticated CAPPO.EXE tables and Mission 0001 point data, the
route checker matches three original-runtime checkpoints. The 240-tick phase-2 snapshot
matches after native update 49 or 50, depending on when the dump is taken:
remaining 3550 or 3525, step count 25, delay 10, position
`(0xFF8AF4FE,0xFBDE8000)` or `(0xFF882DF5,0xFBC58000)`, heading `0x3C`, target
`(-512,-4608)`, and vector `(0x00001C71,0x00010000)`. At native update 377,
the 1920-tick phase-4 state matches with remaining 4, step count/delay 1/1,
position `(0xFE008E00,0xEDB48000)`, heading `0x40`, and target `(-512,-4688)`.
At update 424, the 2160-tick orbit state matches with angle `0x16`, position
`(0xFDD78E00,0xEDBB7FFB)`, heading `0x56`, target `(-553,-4677)`, vector
`(0x00010000,0xFFFF5556)`, and scheduler `(remaining 0, steps 1, delay 1)`.
These are interval checkpoints, not continuous per-tick parity. The native
model advances once per route-dispatch call; the verifier's `WAIT` value counts
original timer ticks. The app schedules route-dispatch calls every 74 ms from
the measured average; intermediate movement frames and exact state at each
timer tick remain unverified. CAPPO's live
fields are also reported by the phase probe: direction (`98CE/98D0`), route
target (`98D2/98D4`), vector (`98E2`–`98E8`), orbit angle (`98D8`), and E036
scheduler (`98EA`–`98EE`). Native cursor selection and route progression now
reach the verified phase-6 orbit state. Native orbit rendering still uses a
reference frame; source-matched movement visuals, marker reveal feedback, and
the original CAPPO player/roster handoff remain outstanding.

The native model stores ship positions as raw signed 16.16 words and implements
CAPPO's individual modulo-`2^32` subtract-with-borrow update primitive in
`captive_navigation_subtract_fixed_delta()`. The original initialization value
`0x00008000` is retained for each coordinate. These verified arithmetic
primitives are used by the linked-leg and orbit model above. Additional orbit
checkpoints and continuous player-facing timing parity remain outstanding.

### CAPPO keyboard path recovered from disassembly

For an original-runtime reference capture, run the real `CAPTIVE.BAT 1` chain
in DOSBox-X using the local-only helper below, then open its debugger with
`Alt+Pause`. At the debugger prompt, use
`MEMDUMPBIN 0 0 100000` and copy the resulting `MEMDUMP.BIN` without changing
its contents. This is the emulator-memory capture consumed by the OpenCaptive
runtime bridge; it must be captured after the desired real keypad action, not
replaced by a generated map or a hand-written state file.

Use `tools/run_captive_dosbox_x.sh DATA_DIR` for a clean Mission 0001 emulator
profile. It launches the real `CAPTIVE.BAT 1` chain unless a different command
is explicitly supplied. It
forces VGA-only hardware, `surface` output, integer `normal2x` scaling,
disabled aspect correction, and disables DOSBox-X's `[video]` `memory io
optimization 1`. The latter is important for CAPPO's planar VGA writes: with
the optimization enabled DOSBox-X emits the characteristic repeated-glyph and
arrow corruption instead of the real game pixels. The profile also avoids
inheriting unrelated global settings such as `svga_s3`, stretched output or
the debugger terminal as the game surface. On macOS the helper selects
`/opt/homebrew/bin/dosbox-x` when present, or the path in `DOSBOX_X_BIN`, and
prints the selected version. This prevents an older PATH installation from
silently being used. The helper rejects direct `CAPPO.EXE` launches because
they skip the original video-mode initialization and are not valid parity
runs.

The OpenCaptive start menu and `--game captive` run the original programs in the
built-in PC (`src/engine/captive_pc.c`, `src/engine/x86_cpu.c`, and the SDL part
in `src/game/captive_original.c`) when the DOS files are there. The separate menu
entry and `--captive-remake` use the native runtime.
To launch the supplied original game separately, use
`--captive-emulator --data-dir DATA_DIR`; `--captive-authentic` is an alias.
The equivalent helper is `tools/run_captive_dosbox_x.sh DATA_DIR`. Both routes
are local-only and require the directory containing `CAPTIVE.BAT`. The native
runtime reads supported archives through the VFS and does not extract original
game files. `DOSBOX_X_BIN` selects the DOSBox-X executable for either route.

When a player changes the data directory in the menu, a new or resumed Captive
session reloads Mission 0001 navigation seed/displacement data from that
session's VFS. The decoder authenticates the local `CAPPO.EXE` hash and unpacks
it only in memory. A missing or mismatched executable clears the cached
navigation points rather than leaving values from the previous directory.

The startup harness can reproduce the original INTRO selections without
inventing input files:

```sh
tools/captive_dosbox_intro.expect DATA_DIR
```

For the already verified Mission 0001 segment, the live sequence harness sends
raw make/break scan bytes through DOSBox-X's emulated AT keyboard controller.
CAPPO's actual IRQ1 handler reads those bytes from port `60h` and builds the
runtime keyboard matrix; the harness does not write CAPPO's private matrix:

```sh
tools/captive_dosbox_queue.expect DATA_DIR 47
```

This is an emulator/disassembly probe only, and it never synthesizes a map,
save, droid roster or dungeon state. Direct `SM` writes to guessed CAPPO input
slots are not input proof and are not used by the live sequence.

In a diagnostic run, DOSBox-X remains the owner of CAPPO's timer, VGA surface,
keyboard, mouse and audio. OpenCaptive can inspect a caller-supplied memory
dump, but it does not start or control the original runtime during normal play.
No target, planet, landing point or original dungeon state is synthesized from
that diagnostic surface.

The diagnostic FIFO harness consumes the documented `DEL` continuation and
exposes complete original dumps while CAPPO remains the state owner. It is a
debugger-backed observation tool only; it is not the interactive game path and
does not claim mouse, audio, orbit or landing parity by itself.

For a complete DOSBox-X memory dump, the `A000:0000` VGA surface is copied
directly to the native 320×200 framebuffer, including an all-black surface.
The runtime renderer does not fall back to a descriptor draw-list or map
reconstruction when those pixels are present. A malformed dump fails closed;
this keeps a bad emulator handoff visible as a failure instead of presenting
synthetic-looking viewport graphics.

The diagnostic `MOUSE_DX:n`, `MOUSE_DY:n`, `MOUSE_DOWN`, and `MOUSE_UP`
commands are transport messages to the original CAPPO session. The movement
encoding follows DOSBox-X's integration device: the normalized relative value
is stored in the high word of register `0x804200` and decoded as
`(value / 256) - 1`. Negative movement is therefore sent as repeated `-1`
steps; no absolute pointer coordinate or CAPPO state is written. These
commands are useful for debugger experiments, but are not a substitute for
testing the normal DOSBox-X mouse path.

The bundled DOSBox-X profile uses `mouse emulation=locked` and the original
INT 33 range. DOSBox-X's `integration` mode only emulates mouse motion while
the host pointer is not locked; that stops CAPPO's own cursor after the first
click. The locked mode keeps the authentic CAPPO pointer fed while the
DOSBox-X window owns input. The resulting VGA frame remains the parity
authority.

The multi-step probe writes to an explicit output directory and never treats
printable strings as proof of the active state. CAPPO keeps its message table
resident in memory, so `strings` would produce false positives. The harness
proves the original startup handoff and the verifier compares the complete
decoded 320×200 VGA surface:

```sh
tools/captive_dosbox_sequence.expect DATA_DIR 47 480 /tmp/cappo-sequence 8
```

The command can therefore produce a useful negative result: a dump whose
decoded VGA surface is not a complete original frame is rejected by the normal
`tools/verify_captive_dos_dump.sh` byte-exact comparison. Message strings are
diagnostic only and are never used to enter Orbit, landing, or dungeon state.

The real-data-only `tools/verify_captive_target_route.sh` gate begins from the
authentic Mission 0001 holomap, verifies its initial green target image, then
uses the original zoom/pan controls and inspects CAPPO's destination index.
At scale 7, the live point `A[0]=(-512,-4608)` projects to cursor offset
`(-4,-36)`; one keypad-4 pan and nine keypad-8 pans place it under CAPPO's
fixed cursor. Keypad 7 then resolves `DS:1663:98DE=1` in the exact 151-entry
table and starts CAPPO flight state 1. This is the first verified destination
selection. A preserved live dump after 10,080 original timer ticks still has
destination index 1 and has advanced to internal phase 6, the orbital animation
handler at unpacked CAPPO offset `0xE508`. Its original VGA frame visibly
reports `SWAN NOW IN ORBIT`; it is a planet-specific grid and does not
byte-match the separate checked-in generic orbit screenshot. Orbit is therefore
authenticated from the live state and message, while arrival and LAND remain
separate transitions.

For movement analysis, `CAPPO_TRACE_TRANSIT_POSITIONS=1` makes the route
verifier print the four live ship-coordinate words as two raw 16.16 values at
each existing 240-tick checkpoint. The checker reads `DS:98C6/98C8` and
`DS:98CA/98CC` from the local DOSBox-X dump; it does not write or retain those
positions. A 10,000-tick probe with this option observed phase 2 during initial
flight, phase 4 near arrival, and phase 6 by 2,160 ticks. The coordinates
continued to change after phase 6, consistent with the separate orbit motion
path. At 10,000 ticks, the discovery mask was still `1`, the reveal remained
inactive, and landing data remained `FFFF/FFFF`; keypad 9 was withheld.

The older documented sequence (`4D` ten times, `48` ten times, then `47`) was
also replayed, but it ended at scale 8 and left `98DE=0xFFFF`; that result
applies only to that sequence, not to all CAPPO point selection.

The route phase transition has now been narrowed further in the original
`E0AD` scheduler. When the current leg's remaining-distance word underflows,
phases other than 4 and 6 resolve the selected table point and make a corrected
first leg: its Y target is offset by `0x50` for indices 1–50 or `0x20` for
indices 51–150, then phase 3 is scheduled. Phase 4 switches to phase 5 and
sets the direction word to `0x40`. Phase 6 advances its orbit angle by two,
selects the same index-specific Y offset, derives another vector and resumes
the phase-6 timer path. This confirms that orbit movement continues after the
initial arrival and is distinct from selecting a landing point. The landing
request and planet surface lookup are handled by separate code paths; the
current native route still lacks those verified inputs and cannot safely turn
phase completion into a playable landing.

A local disassembly of the same authenticated CAPPO image maps the direct
per-tick route dispatcher at `CS:DF98` and its caller at `CS:CD70`. Unless
landing action state `DS:98BA=4` holds, phase 1 calls the angle stepper at
`CS:DFE3`; phases 2, 4 and 6 call the E036 movement scheduler; phase 3 calls
the angle stepper and advances to phase 4 when it reports alignment; phase 5
similarly advances to phase 6 and emits CAPPO's original orbit message. When
phase 4's remaining-distance word underflows, `CS:E0AD` changes it to phase 5.
The earlier note that phase 4 returned without calling E036 was an
instruction-counting error: `CS:DF98` dispatches phase 4 directly to E036. The
per-frame caller at `CS:CD70` runs `CS:E1ED`, then `CS:DF98`, then the reveal
animation update at `CS:E386`; it does not add a separate E036 call.

A foreground, debugger-free DOSBox-X session was also inspected through the
normal game window. The local DOS manual identifies Turn Left as flying to the
current holomap cursor and Turn Right as starting landing at the logged
position. Clicking the visible Orbit control first changed the status line to
cursor coordinates; sending the actual keypad-7 key then produced CAPPO's
`FLIGHT PATH SET` message. After roughly two minutes with DOSBox-X still
running, the captured screen showed no visible ship movement or orbit/landing
transition. This screenshot observation does not expose CAPPO's internal
phase or prove whether the route was accepted, so it is not used as transit or
arrival parity evidence. It does establish a normal-window input path and
reinforces that the next useful capture must include the live runtime state,
not only the displayed message.

A follow-up used the actual DOSBox-X window rather than guest integration
commands. Clicking the visible Pyramid control at frame coordinate `(226,95)`
changed CAPPO's status line from `FLIGHT PATH SET` to `00-00 160E-160N`,
consistent with the manual's instruction to move the map cursor to The Swan.
Keypad 9 then displayed `SWAN NOT YET IN ORBIT`. Keypad 7 restored
`FLIGHT PATH SET`; after 30 seconds with the emulator running, keypad 9 still
returned `SWAN NOT YET IN ORBIT` and the screen showed no visible transit or
orbit change. This confirms normal-window input reaches CAPPO, but the
screenshots expose neither the internal phase nor whether the Pyramid action
cleared the selected route. They do not authenticate a landing point or a
landing transition.

A later foreground-window check again started from the visible `SWAN NOT YET
IN ORBIT` state and sent keypad 7 through DOSBox-X's normal window input. CAPPO
changed its status line to `FLIGHT PATH SET`. After 30 seconds the visible VGA
surface was unchanged; no arrival or orbit message appeared. Because this
observation contains no memory dump or internal phase, it cannot distinguish a
route accepted without a resolved destination from a transit that did not
advance. The user's existing DOSBox-X session was left open, and no game save
or data file was changed.

A separate GUI probe used a uniquely identified temporary DOSBox-X app wrapper
and a private copy of the user's local game directory, so Computer Use could
target the probe without touching the pre-existing dungeon window. The
authentic `CAPTIVE.BAT 1` chain completed its video, sound, and FILEPLAY stages;
the FILEPLAY space-bar input opened CAPPO's Mission 0001 map. A real keypad-6
press moved the map and changed the status from `FLIGHT PATH SET` to the
original coordinate readout `00-00 016E-000N`; keypad 7 restored
`FLIGHT PATH SET`, and keypad 9 produced `SWAN NOT YET IN ORBIT`. Further
observation (about one minute after the route command) still showed the mission
map, not an orbit frame. This authenticates the normal-window intro and keypad
path, but not arrival, orbit, or landing: unlike the route verifier, the GUI
probe had no paired memory dump or phase counter. Mouse clicks moved the host
pointer visibly, but none produced a proven CAPPO control action. The private
emulator and data copy were closed and removed; the existing DOSBox-X process
was left untouched.
Earlier diagnostic notes treated `CS:IP=0824:CF87` after scan `47` as a
semantic CAPPO dispatch boundary. Exact byte matching against the unpacked
original shows that address corresponds to source offset `0xD387`, a rendering
helper, not a proven Orbit/arrival handler. It is therefore not used as parity
evidence. No debugger address or resident message string is sufficient to
advance native state; only an original-runtime VGA/state transition can do so.

The unpacked DOS executable installs its keyboard IRQ1 handler at relative
offset `0x065c`. In the verified Mission 0001 DOSBox-X memory image the
relocated IRQ/source-bank segment is `0824`, so the handler queue is observable
at `0824:004e..0057`; this is not CAPPO's active code/text segment. CAPPO's
active relocated code/text image is identified independently by its known
strings: `FLIGHT PATH SET`, `ARRIVED AT DESTINATION`, and `LANDING SUCCESSFUL`
all resolve with relocation base `0x7E40` in the current DOSBox-X dump. Thus
the CAPPO dispatcher at file offset `0x6A33` is reached at `07E4:6A33`;
the original game loop explicitly
restores `DS=0x0E3F` at CAPPO.EXE offset `0xC252` before processing dungeon
game state. The live Mission 0001 holomap transform is a separate state area:
a same-session probe confirmed keypad 4 changes `x=0x48` to `0x4C`, keypad 6
restores it, keypad 8 changes `y=0x38` to `0x3C`, and keypad 2 restores it at
`DS=0x1663:92DA..92E0`, while the same offsets at `0x0E3F`
contain unrelated values. Thus segment selection is phase-specific; the
navigation-state decoder must be given `0x1663` for this observed holomap
state, while dungeon map decoding continues to use `0x0E3F`. The source bank is
passed separately to descriptor decoding.
The handler reads raw XT/AT
scan bytes from the emulated AT controller at port `60h`. The relocated IRQ1
handler at CAPPO file offset `0x065c` reads the controller byte, translates it
through the original keyboard table, and updates CAPPO's runtime matrix before
the game loop consumes the action. This is why a generic BIOS-buffer injector,
or a direct write to a guessed CAPPO memory slot, cannot verify keypad
navigation.

The verified keypad mapping is therefore raw scan code `0x47` for keypad 7
(Turn Left / send the ship toward the holomap cursor) and `0x49` for keypad 9
(Turn Right / request LAND), with the original `0x01` escape code. Orbit is a
later CAPPO runtime state; sending keypad 7 again after that state starts
another route command. These findings are a disassembly reference for the live
emulator bridge; no input state is fabricated in the game runtime. A live
post-landing dump is still required before claiming full viewport parity.

The authentic startup handoff has also been verified in DOSBox-X. `INTRO.EXE`
asks the four original choices (`1`, `4`, `3`, `3`) and transfers to
`FILEPLAY.EXE`. FILEPLAY installs its own IRQ1 handler and stores the latest
make scan at `CS:0027`; it does not consume the BIOS keyboard ring. The
space-bar make scan is `0x39`. Supplying that byte at the verified runtime
IRQ1 segment (`CS=0824`) lets FILEPLAY complete its original animation sequence and
load `CAPPO.EXE`. CAPPO's first continuation is its documented DEL/left-mouse
action, represented by raw scan `0x53` in the relocated IRQ1 queue; this must be
consumed before testing keypad navigation. The proof is a caller-supplied 1 MiB
DOSBox-X dump containing CAPPO's own runtime strings; a dump that still contains
only FILEPLAY is rejected by the authenticity gate.

The optional final argument to the sequence harness controls only the number
of original DOSBox-X timer frames advanced after each delivered make/break scan
pair. It does not create a map, marker, landing point, or viewport; it makes
the timing of an authentic CAPPO surface reproducible for comparison.

The harness allows a deliberately long response window for each DOSBox-X
observation. This is needed on slower hosts during real transit frames; it is
only a debugger-response timeout and never advances CAPPO state by itself.

The application bridge has also been exercised end-to-end with:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/opencaptive \
  --data-dir /Users/bosse/.opencaptive/captivedebug/captive \
  --captive-dos-dump capture/original-captive/captive/MEMDUMP.BIN \
  --capture-frame /tmp/cappo-live.ppm
```

The resulting native frame matched the standalone DOS-VGA extraction byte for
byte. This validates the bridge, but it is still a single captured emulator
state rather than full mission playthrough evidence.

For a complete local input/viewport gate, use:

```sh
tools/verify_captive_navigation.sh /path/to/original/captive [BUILD_DIR]
```

This runs the original CAPPO input sequence and checks the authentic VGA and
memory surfaces. The current verified sequence reaches CAPPO's real
`FLIGHT PATH SET` state; it does not claim arrival or landing merely because a
coordinate is displayed. Arrival and landing remain gated on a later live
CAPPO handoff. The gate is intentionally local-only because original game
media is player-supplied and is never committed or synthesized.

The OpenCaptive start menu runs the native runtime. To inspect the original
`CAPTIVE.BAT 1` path, launch it separately with the helper in
`docs/Captive-DOSBox-X-Startup.md`. DOSBox-X remains an analysis/verification
tool and is not part of the native game path.

For a longer local replay that verifies each accepted command, including
repeated commands, use:

```sh
tools/verify_captive_live_replay.sh /path/to/original/captive [BUILD_DIR]
```

This sends the original Orbit, Land, Forward, turn, and Forward scan codes
through the live CAPPO IRQ1 queue. It waits for a complete dump after each
observation, then requires the dump, DOS-VGA frame, and runtime frame
comparison to pass. The gate also requires multiple authentic frame changes.
It is local-only because the original media is supplied by the player; no
map, position, graphics, or text is generated by the helper. A new dump is
not treated as a semantic CAPPO acknowledgement: orbit, arrival, landing,
and dungeon entry still require their own authentic runtime evidence.

For timing diagnostics, the optional live FIFO also accepts `WAIT:<ticks>`.
This advances only the original CAPPO timer (1–2000 ticks) and injects no
keyboard scan. It is useful for separating CAPPO's `FLIGHT PATH SET` phase
from `ARRIVED AT DESTINATION`; a changed coordinate or VGA surface alone is
not an arrival proof.

When `CAPPO_TRACE_DISPATCH=1` is set for the diagnostic harness, DOSBox-X
records a complete `CS IP DS AX BX CX DX SI DI` snapshot after each live scan.
Set it to a scan byte, such as `CAPPO_TRACE_DISPATCH=2E`, to trace only that
scan. The harness verifies that the dispatcher breakpoint was installed; the
snapshot reports the current IP so dispatcher entry is not inferred from a
memory change. This proves input reached the main dispatcher only. It does not
prove that a scan-specific branch or indirect handler ran, that transit
completed, or that the ship is in orbit; those states still require an
authentic original-runtime frame or state transition.

Direct debugger queue injection is not used as parity evidence: it is not
equivalent to a real keyboard event. The verified path stops before proving
`ARRIVED AT DESTINATION`, `NOW IN ORBIT`, or `LANDING SUCCESSFUL`.

The diagnostic harness starts the original `INTRO` → `FILEPLAY` → `CAPPO` chain,
waits for CAPPO's relocated IRQ1 queue, sends the original XT make scan
followed by its break scan for each arrow or numpad action, and reloads the
resulting DOSBox-X VGA dump. If DOSBox-X, `expect`, the FIFO session, or a complete dump is
unavailable, the Captive session fails closed; it does not switch to the old
procedural dungeon or invent a replacement frame.

A separate debugger-free launch on 2026-12-08 used the normal-mode TSR with its
600-tick initial delay and reached CAPPO's Mission 0001 screen without manual
input. The delay can be set with `CAPPO_INTRO_DELAY_TICKS`. The game directory
was mounted read-only; this verifies unattended startup only and provides no
navigation-state dump or evidence of landing, dungeon handoff, or saving.

The same check is reproducible with
`tools/verify_captive_dos_dump.sh MEMDUMP.BIN DATA_DIR [BUILD_DIR]`. The script
rejects any dump that is not exactly 1 MiB or lacks CAPPO's own runtime-state
strings before it compares decoded frames; this prevents an early boot/debugger
buffer from being mistaken for gameplay evidence. It never creates or modifies
game data.

The CAPPO marker coordinates are frame-specific. The live Mission 0001 route
checkpoint verified by `check_captive_target_frame.py` places the green point
at `(103,110)` through `(104,111)`, beneath CAPPO's magenta cursor. The
separate checked-in `holamap-target.png` Butre-route frame places its green
point at `(63,150)` through `(64,151)`. These are different map compositions;
neither image coordinate is the `(x,y)` pair searched by CAPPO's point-table
lookup. The verified native hardware-input sequence selects table entry 1
from the actual point coordinate `A[0]=(-512,-4608)` at scale 7 and pan
`(76,92)`. The separate `MOUSE_DX/DY` debugger integration probe still left
`CS:001C/001E` at `(160,100)` and the holomap transform unchanged, so it does
not establish a working mouse-selection path.

The live DOSBox-X check uses the valid point-table entry 1 route. A preserved
10,080-tick dump has `DS:1663:98DE=1` and `DS:1663:98E0=6`; disassembly shows
phase 6 runs the orbital animation handler. The full VGA surface matches
neither the checked-in generic orbit screenshot nor the landing checkpoint,
but it visibly displays CAPPO's original `SWAN NOW IN ORBIT` message. In
space, keypad 7 is Turn Left/fly-to-current cursor, while 8/2/4/6 move the map
cursor. A repeated keypad 7 is another route command, not arrival evidence.
A fresh verifier run using the local CAPPO.EXE reached phase 6 after 10,000
original timer ticks, then sampled the live orbit for another 5,000 ticks in
16-tick intervals. The observed 8-bit orbit angle wrapped during that sweep,
and every sample kept `DS:92E6/92E8=0xFFFF`; no landing point was selected and
keypad 9 remained withheld. This confirms that the selected route and passive
orbit animation do not reveal a landable marker by themselves. The reveal input
is still unidentified; the local sweep does not establish that no other route
or control can reveal it.
After phase 6, a live keypad-9 scan changed `DS:1663:98BA` from 0 to 1 while
`98E0` remained 6. The dump immediately before the key had
`DS:92E6/92E8=0xFFFF`, so CAPPO had no selected landing point. The landing
The pre-input point result was `0xFFFF/0xFFFF`, so this does not demonstrate a
valid landing attempt. The earlier attribution of the rejection to unpacked
offset `0xE640` was incorrect: in the local disassembly, `CS:E640` is not a
landing lookup. The original `D933`/`DE31` code converts the live cursor and searches
151 coordinate pairs beginning at `DS:93F4`. A live run enumerated every
reachable cursor/table match at all nine scales: 39 at scale 7, 11 at 8, 8 at
6, 2 at 5, and none at scales 4 through 0. It also checked the four cursor
positions adjacent to the scale-8 center. Every probe left `DS:92E6/92E8=0xFFFF`;
the lookup index changed to each matching table entry, but no point metadata
was selected, so the verifier withheld keypad 9. This scale-7 sweep did not
verify the white landing point or the original LAND/dungeon handoff. A later
paired scale-0 capture resolves the first landable point as point-table index
1 and displays `LAND-LEV0`; only the dungeon handoff remains unresolved.

A pixel comparison of the two checked-in Butre reference frames shows that
screen position alone is not a stable landing coordinate: the white ring's
center is approximately `(56,122)` in `orbit-reference.png` and `(56,133)` in
`landing-transition-reference.png`. The landing frame also contains a green
pixel at `(52,133)` that is black in the orbit frame. These PNGs have no paired
CAPPO memory dumps, so their static image pixels cannot be mapped to
`DS:92E6/92E8` or the 151-entry lookup table. A later live pre-LAND frame and
memory snapshot from the same instant associate point-table index 1 with the
`LAND-LEV0` status, without claiming pixel-coordinate parity with either
reference PNG.

A fresh phase-6 Mission 0001 dump confirms that the hidden reveal target is
present in the original runtime data. With discovery mask `1`, the reveal loop
at `CS:E2E4` selects the first type whose `DS:1456` mask does not intersect
that discovery mask: type 2 (`mask=0x0002`). Its parallel metadata record is
point index 128 with marker type 2. Thus this route has a concrete point for
the reveal routine to expose; the missing piece is the original input event
that starts the reveal. `tools/check_captive_landing_candidates.py
MEMDUMP.BIN --inventory` now lists all eleven marker masks and their typed
point indices, and identifies the next type selected by that routine. It also
prints each typed point's authentic coordinates and marker offset; for point
128 these are `(6144,3936)` and `(20,9)`. The ordinary cursor projection
finds only type-1 point 1 and type-3 point 43 at scales 7 and 8, and no tagged
point at scales 0 through 6. Point 128 is therefore present in reveal data but
not selectable in the pre-reveal map state. Its presence alone does not prove
that it is the white landing target or that CAPPO will accept LAND at its
projected position after reveal.

Do not treat this probe-reveal branch as a prerequisite for the first Butre
landing. The [official start guide](https://captive.atari.org/Main/StartGame/StartGame.php)
describes choosing the planet's white landing point and landing at level 0,
then entering the base. The [item reference](https://captive.atari.org/Tools/Items/Items.php)
describes the Planet Probe as indicating the *next* base when dropped on the
Holamap. The type-2 reveal routine is therefore a later campaign step unless a
paired runtime capture proves a separate first-landing dependency. A live
scale-0 pre-LAND capture now identifies the first landing: after seven
original keypad-3 scans and the recorded pan sequence, CAPPO resolves point 1
with marker `(1,0)` at cursor `(596,4684)`, and its panel reads `008W-072N`,
`PLANET BUTRE`, `LAND-LEV0`. The probe event is not needed for this first
landing. The unresolved step begins after that accepted LAND request, before
CAPPO initializes its GM.EXE dungeon handoff.

Static analysis of the unpacked local CAPPO image explains why a coordinate
table hit is insufficient. The cursor handler at `0xD533` clears
`DS:92E4/92E6/92E8`, resolves a point through `0xDA31`, then enters the
metadata path at `0xD5E2`. Before writing the point type to `DS:92E6`, that
path uses `0xD9EF` to choose the metadata table for point indices 1–50 versus
51–150, then calls `0xDDEF` to check the marker's projected position. It also
requires a nonzero marker type at `[SI+0x25B]`. It writes that type to
`DS:92E6` before the later flag and type-mask checks, so those later checks
must not be treated as proof of landability. The reference for the parallel
metadata records says the `DS:1456` type mask controls marker/name display
when the marker-enable bit is set. Thus the exhaustive cursor/table scan proves
lookup coverage only; it does not prove that the white marker passed the
projected-position check. In a preserved orbit dump at scale 7, point 1 had
marker bytes `0A 04 00 01` and point 43 had `08 13 00 03` at their parallel
metadata records, with `[SI+0x25A]=0` for both. In that dump `DS:92F2=1`; the
type-1 mask word at `DS:1456` was `1`, while the type-3 mask word at `DS:145A`
was `4`. This means type 1 is enabled by the observed display mask and type 3
is not; it does not establish whether either point is landable in this scale-7
state. Later, an original zoom-and-pan sequence at scale 0 selected point 1,
and the paired pre-LAND status panel identified it as `LAND-LEV0`. The scale-7
metadata alone still does not identify that landing cursor.

The landing continuation also reads metadata byte `+2` after it has resolved a
typed point: CAPPO tests bit `0x02` there and sets `DS:92EA` to 2 when present,
otherwise 1. This is separate from the marker-type write to `DS:92E6` and the
earlier projected-position gate. The type-2 candidate at point 128 has raw
metadata bytes `14 09 00 02` in the preserved Mission 0001 dump, so its flag
byte is zero. The inventory diagnostic now prints this raw byte for every
typed point; no surface meaning is assigned until a live accepted LAND record
correlates it. This still does not determine whether point 128 is the white
landing target.

The new `--projection [SCALE]` mode in
`tools/check_captive_landing_candidates.py` mirrors `0xDDEF`'s 16-bit
arithmetic for every screen cell that resolves to a tagged point. Scanning all
144×112 cursor cells at each scale 0 through 8 in the preserved orbit dump
found no tagged lookup at scales 0 through 6. At scales 7 and 8, point 1
produces unsigned residuals `(65530,65518)` and point 43 `(65526,12)`. The
routine accepts only values at most 8 on both axes, so both fail before CAPPO
writes their type to `DS:92E6`. This rules out a missed pixel-level cursor
position in that scale-7 state. It is not a global result: the later live
scale-0 route resolves point 1 at `(596,4684)` with residual `(6,2)`, and the
same pre-LAND frame reports `LAND-LEV0`. Zooming and panning select the first
landable point; a separate probe reveal is not its prerequisite.

The native navigation generator now ports the runtime marker construction as
well as the point coordinates. After reproducing the `D98D`/`D947` point
stream, it follows `D85E`'s zero-seed first-marker branch and `D892`'s A/B
offset generation. `captive_navigation_points_check` compares the generated
metadata bytes with both live metadata tables; the fresh local Mission 0001
runtime dump matched 150/150 coordinates in each set and 150/150 metadata
records. `holamap_landing_point_under_cursor()` now converts the current
logical cursor through CAPPO's `DE58` coordinate path, resolves the exact
point-table index, and applies `DDEF`'s unsigned residual test using that
entry's generated marker offsets and nonzero type. Native unit cases accept
the captured point-1 cursor cells and reject the adjacent cell whose residual
exceeds the original gate.

A second live route ruled out a point-1-only issue. Starting from the original
Mission 0001 map, keypad pans placed the cursor at `(48,24)` and CAPPO selected
the authentic table entry 43 (`DS:98DE=43`). A repeatable route-43 verifier now
uses six keypad-6 scans and eight keypad-2 scans at scale 7. A fresh DOSBox-X
run reached phase 6 after 2,400 original timer ticks with the point index still
43, discovery mask `1`, reveal inactive, and `DS:92E6/92E8=0xFFFF`. The
read-only projection checker then evaluated every cursor cell at all nine map
scales from that same local memory image: no tagged lookup exists at scales
0–6; the only candidates at scales 7–8 are points 1 and 43, and both fail
CAPPO's unsigned per-axis `<=8` test. Point 43's residual is `(65526,12)` at
scale 7 and `(65526,12)` at scale 8; point 1's is `(65530,65518)` at scale 7
and `(65530,65518)` at scale 8. This route also has no selectable tagged
landing marker in its captured orbit state. LAND was not sent, and the
temporary runtime dump was deleted after analysis.

A fresh run of `tools/verify_captive_target_route.sh` repeated the original
Mission 0001 startup and selected point 1 through CAPPO's live IRQ1 path. The
initial framebuffer matched the DOS VGA dump and the native runtime frame
byte-for-byte. After 10,000 original transit timer ticks, neither the checked
orbit nor landing frame matched. CAPPO nevertheless reached orbit phase 6.
Sampling another 5,000 timer ticks (reported every 256 ticks) left
`DS:92E6/92E8=0xFFFF`, `DS:98B6/98B8=(0,0)`, `DS:92F2=1`, and
`DS:98F0=0` throughout the observed checkpoints; the verifier withheld keypad
9. This reproduces the passive-orbit gap for point 1. It does not rule out a
separate control or mission event that reveals the landing marker. The original
game data and temporary runtime dumps remained local.

The local original English manual describes the space control cluster as
sending the ship toward the current holomap cursor with Turn Left, and starting
landing at the logged position with Turn Right. This supports keeping route
selection and landing as separate actions. It does not specify how the valid
landing position is exposed in orbit, so CAPPO's live point metadata remains
the authority for whether LAND can proceed.

The original DOS manual defines Pyramid as moving the cursor to The Swan and
Turn Right as starting landing at the logged position. Pyramid is a recenter
action, not the marker-reveal action. The manual gives no PC key binding for
Pyramid. A live phase-6 run delivered Enter scan `0x1C`; CAPPO moved the cursor
from `(76,92)` to `(76,91)` and cleared the lookup index, without changing
`DS:92E6/92E8`, `DS:98B6/98B8`, or the discovery mask. A separate test moved the
cursor to `(80,92)` with scan `0x4B`, then delivered keypad-5 scan `0x4C`; the
cursor remained `(80,92)` and reveal/landing state stayed unchanged. Neither
scan is an authenticated Pyramid alias. The native Pyramid button centers the
local holomap cursor, while the live CAPPO path does not send an unverified
substitute. The point-table cursor sweep is restricted to an explicit
diagnostic run.

A fresh private DOSBox-X route to Mission 0001 point 1 reached phase 6 after
2,160 original CAPPO timer ticks. Keypad-5 scan `0x4C` at the unmodified orbit
cursor `(76,92)` left the runtime in phase 6, with marker metadata still
`FFFF/FFFF` and no reveal state. The verifier withheld keypad 9. This confirms
that the center-key probe does not expose Butre's landing point from the
authenticated opening orbit state.

Static follow-up of the actual `CS:DC42` bytes confirms that keypad 3 first
clears the cursor result, then tests `DS:92CF == 0x5B`; only that branch calls
the marker reveal routine at `CS:E2E4`. The reveal routine searches the
currently enabled type-mask words at `DS:1456` against the discovery mask
`DS:92F2`, selects a matching typed point record, centers the map, and sets its
discovery bit. Its start path loads `SI=DS:C90E` and displays CAPPO's original
`PROBE LAUNCHED` message; completion loads `SI=DS:C8F6` and displays
`PROBE REVEALS A BASE`. Both strings and their addresses are present in the
preserved Mission 0001 orbit dump. That same dump contains the original
instruction `PUT PLANET-PROBE IN HOLAMAP.` at `DS:AE1D`. Together these establish
that the `0x5B` reveal gate belongs to CAPPO's planet-probe/base-discovery flow,
not ordinary cursor movement or passive orbit. For this Mission 0001 state,
the next undiscovered type is 2 and its point is index 128; this makes index 128
a concrete base-reveal candidate, but it does not yet identify the white LAND
target or its accepted cursor position. The input/action that installs or
launches the probe and supplies `0x5B` to `DS:92CE` remains unidentified; no
reveal or landing transition has been synthesized.

Static inspection of the authenticated unpacked CAPPO module adds a second
`0x5B` event path. At `CS:90C8`, CAPPO reads the event byte at `[SI+1]`; for
`0x5B`, it proceeds only while `DS:92C5 == 1`, clears the selected record's
coordinates, points `DS:AE5E` at `DS:AD9D`, then ORs the first enabled,
undiscovered type mask from `DS:1456` into `DS:92F2`. This is distinct from the
orbit click dispatcher at `CS:DC42`, which tests `DS:92CF` and calls the
animated reveal routine at `CS:E2E4`. The new path explains how a selected
`0x5B` record can update discovery, but does not identify which input creates
that record or prove that it is the dropped planet probe. A fresh point-1 run
reached phase 6 with `DS:92C4/92C5=1/1`, while `DS:92CE=0`, `DS:92CF=0`,
discovery mask `1`, and no landing metadata. Thus the `92C5` gate was enabled,
but no matching event had been selected; the missing input is still upstream
of this handler. Neither path may be emulated as a native landing until its
live producer and resulting base/landing records are observed. The live phase
report now includes raw `DS:92C4/92C5` bytes so future captures can correlate
these gates without assigning them a meaning prematurely.

A fresh private phase-6 run also inspected CAPPO's component dispatch data
after the authentic point-1 route. The live UI reported
`selected_component=0` and `component_base=0`, so no component event records
were allocated. All four fixed component-group templates contained 24 state
records each, but none contained a `0x5B` event; their selector event bytes
were both zero. The visible rectangle table was initialized, but this
checkpoint did not associate any rectangle with a selected event or landing
marker. This rules out an already-populated fixed component event list as the
source of the missing orbit reveal at this checkpoint; it does not rule out a
later component setup or another input path.

This remains a CAPPO-only observation. The native item database assigns
`PLANET PROBE` inventory id 48 (`ITEM_PROBE`), but a source search finds no
native interaction that consumes or installs that item in the holomap. The
original probe is recovered from a base computer, selected in the droid
inventory, then dropped onto the space Holamap; it reveals the next base.
OpenCaptive currently has neither a held-item cursor nor a cross-screen drop
operation in its native dungeon inventory, and its normal native flow cannot
reach a base computer from the space map. The phase-6 Mission 0001 dump used
above is therefore too early in the campaign to verify the probe action. The
missing evidence needs a coherent landing/dungeon path, retrieval of the
original item, and a paired CAPPO memory observation during the drop. The
existing user DOSBox-X session was left untouched.

The live route verifier accepts an optional fourth argument for an orbit
sweep (`tools/verify_captive_target_route.sh DATA_DIR BUILD_DIR TRANSIT_TICKS
ORBIT_SWEEP_TICKS`). A local run observed 10,000 original transit ticks and
reached phase 6 with `DS:92CF=0` and `DS:92E6/92E8=0xFFFF`. It then sampled
5,000 orbit ticks every 16 ticks; `DS:98D8` advanced through multiple wraps
while the route cursor stayed at `(76,92)`. A separate Enter input moved that
cursor to `(76,91)`, cleared the lookup index, and produced no landing metadata.
The original Pyramid control-bank input has not been tested. Before the later
verifier correction, it swept the original IRQ1 cursor through 39 reachable
point-table matches at scale 7, 11 at scale
8, 8 at scale 6, and 2 at scale 5; none resolved `DS:92E6/92E8`, and scales 4
through 0 had no reachable table matches. The verifier now leaves that sweep
disabled unless explicitly requested, and withholds keypad 9 without selected
landing metadata. These observations rule out passive orbit time and the
tested table coordinates as the missing trigger; the white marker, its trigger,
and the LAND/dungeon handoff remain unresolved. All original game data and
runtime dumps stayed local and were removed with the temporary run directory.

The resident CAPPO code in that same local dump narrows the handoff dependency.
The phase-6 action-start routine at `CS:DAF1` checks `DS:98E0=6` and
`DS:98BA=0`, then copies the selected point from `DS:92E6/92E8` into the saved
landing request at `DS:98B6/98B8` before advancing the land-action state. This
routine's keypad caller is indirect: the scan dispatcher compares `AL=0x49`
(keypad 9) at `CS:66D9`, then jumps through the handler pointer at `DS:8D4F`.
The phase probe reports that pointer as `land_dispatch`. A fresh 10,000-tick
run on an automatically removed local copy of the user's CAPPO data reached
phase 6 and reported `DS:8D4F=0xDAF1`, confirming the runtime target. The
In that earlier run the verifier withheld keypad 9 because
`DS:92E6/92E8` remained `FFFF/FFFF`; no landing command or dungeon handoff
occurred. This identifies the action dispatch but not the landing-point
selection available to the later projected probe or the full landing-to-dungeon
path. The earlier claim that
`CS:E640` reads the saved words was incorrect: the corresponding bytes in the
local unpacked image are not that handler. In the final captured orbit state
the point result remained `(0xFFFF,0xFFFF)` and the saved request remained
`(0,0)`. `DS:5E8C` was
`0x123D` in that snapshot, and point 1's type-1 mask was enabled. The raw
`DS:5E8C` value changed during subsequent cursor probes (including values with
bit 0 clear), so only its bit test in the marker draw routine is established;
its broader navigation meaning remains unknown. The phase probe reports this
word as `state_5e8c` and also reports `landing_request`.

A later read-only probe used CAPPO's original zoom and cursor inputs to reach
the scale-0 projection for point 1. CAPPO resolved marker `(1,0)`, and keypad 9
entered LAND action state 1 before advancing to state 3. After 2,400 additional
original timer ticks, the action was still active and the memory image still
failed the documented GM `DS=0x0E3F` handoff gate. The configured GM-start
breakpoint was not reached. A separate map decoder could interpret unrelated
`DS=0x1663` memory as a small map, but the raw component table showed that it
was not an initialized dungeon state; it must not be used as evidence of a
handoff. The verifier now reports this pending state without referencing an
unset mouse-command variable. The landing point is identified, but the
landing-to-dungeon transition and the player roster are still unresolved.

A fresh bounded run now stops its transit observation as soon as the original
runtime reaches phase 6, then starts any requested orbit sweep from that same
checkpoint. On the local Mission 0001 copy, point 1 remained in phase 2 at
1,200 ticks and first reached phase 6 at 2,160 ticks. A subsequent 5,000-tick
orbit sweep kept `DS:92E6/92E8=0xFFFF`, `DS:98BA=0`, and the saved landing
request `(0,0)` throughout; the verifier withheld keypad 9. This confirms the
valid route and orbit transition while leaving marker reveal, landing, and the
GM.EXE dungeon handoff unresolved. The temporary data copy and runtime dumps
were removed after the run.

Static control flow further narrows the landing sequence, without proving a
successful landing. `CS:DAF1` starts action state 1 and saves the selected
point. In the per-frame routine at `CS:CD70`, completion of that leg changes
state 1 to 2; state 2 advances to 3 and calls `CS:E240`, which restores the
saved point into `DS:92E6/92E8` and derives the surface coordinate. A later
state-3 branch advances to 4, computes a final vector, and restarts the motion
interpolator. The route dispatcher at `CS:DF98` returns early while the
action state is 4. This makes state 4 a concrete landing-handoff checkpoint to
capture, but the only live keypad-9 attempt so far began with no selected point
and did not verify that checkpoint or any dungeon entry.

An opt-in `CAPPO_PROBE_ORBIT_LAND_TICKS` diagnostic now sends keypad 9 despite
missing marker metadata, then observes CAPPO's original timer and VGA state.
On a fresh point-1 orbit, it recorded `DS:98BA=0→1→3`; at state 3 the phase
still read 6, the saved request and selected marker remained `FFFF/FFFF`, and
the point candidates were `FFFF/FFFF`. CAPPO's entry, zoom, and LAND dispatch
words had changed to the dungeon screen handlers, but the full VGA frame
matched neither the authenticated landing-transition frame nor the landed-
dungeon frame. A longer run left the action at state 3 through 10,000 additional
original timer ticks. This shows that an unselected Turn Right can enter a
partial action path and switch dispatch tables; it is not evidence of a valid
landing or playable dungeon. The probe runs only in the temporary data copy
and does not relax the normal gate that requires CAPPO-resolved marker
metadata before keypad 9.

An opt-in `CAPPO_PROBE_ORBIT_LAND_SCANS` extension tests original make scans
after that unselected action. In a separate run, keypad 8/2 and 4/6 changed the
`DS:1663` map decoder's position between `(32,16)`, `(32,17)`, and `(33,16)`;
the corresponding raw cell changed between `0xAE` and `0x9E`. However, the
entire 64×32 region at `DS:1663:7CB3` contained 2,047 bytes of `0x1E` and only
the current-position byte `0xAE`. That is an open default map, not a generated
Captive dungeon. `captive_map_dump --dungeon-handoff` still rejected the dump
because the required map/GM parameters were absent from dungeon DGROUP
`DS=0x0E3F`. Thus the screen accepts direction input and updates coordinates,
but it does not establish a playable or authentic landed state; the ordinary
renderer also showed an empty void instead of the landed reference. The probe
prints both segment decodes so these placeholder coordinates cannot be
mistaken for the missing GM handoff.

Disassembly also narrows what “selected point” means in these fields. Before
the saved request is created, `CS:D5E2` writes the resolved marker type from
`[SI+0x25B]` to `DS:92E6` and checks its discovery mask; it is not writing the
screen cursor coordinates there. `DS:92E8` is a separate marker flag. `CS:E240`
restores that type/flag pair, then combines the route index and marker type to
derive a surface coordinate. Thus a cursor cell that resolves to a coordinate
table entry is not enough: CAPPO must resolve an enabled marker record first.

For a targeted local trace, prefix the route verifier with
`CAPPO_TRACE_92CF=1`. After the original startup continuation, the harness
reads the active `CS:DS:IP` and installs DOSBox-X's memory-change breakpoint at
that run's `DS:92CF`; this avoids assuming a relocated data segment from a
different runtime layout. A normal-timing local run reported
`CS:0824 DS:1663 IP:05C2` and installed the watch at `1663:92CF`. It logs the
byte transition and stopped `CS:IP` if it changes. This is a read-only watch;
it does not set the game byte. A run with 10,000 original transit ticks
reached phase 6 without a changed-byte event. A separate local start-and-route
run selected original point 1 and also produced no changed-byte event during
keypad 3, the verified pan sequence, or keypad 7.

Static analysis places `0xDC42` in CAPPO's zoom-in handler (the manual's
Climb Down / keypad 3 action; the earlier `0xE042` reference was an offset
error). When the handler's low event flag is set and `DS:92CF` equals `0x5B`,
it jumps to the conditional marker-reveal routine `0xE2E4`; otherwise it
recomputes the cursor and zooms normally. Direct
address references in the unpacked image contain reads of `DS:92CF` but no
byte-sized store to that address. This is not a complete write audit:
`DS:92CF` is the high byte of the word at `DS:92CE`, and the image also contains
word operations at `DS:92CE` (including stores, exchanges, and a stack restore)
that can change it. The only direct byte-sized store found in the unpacked
image is at `0x85E1`: its routine first switches `DS` to the dungeon DGROUP
`0x0E3F`, then writes `0x73`. That dungeon-local byte store does not explain the
navigation value. The navigation segment's `0x5B` condition and its
relationship to marker reveal remain unknown. Routine `0xE2E4` selects the
first marker type whose discovery bit is absent from `DS:92F2` and enabled in
the type-mask table at `DS:1456`; it finds a matching typed entry in the point
records beginning
at `DS:93F4`, centers it by animating map offsets through `0xE768`/`0xE786`,
and finally sets the discovery bit. The animation draws the marker at
`0xE0D6`. The live phase probe reports the full `DS:92CE` event word,
`DS:92CF`, raw `DS:92D6/92D8`,
`DS:92F2`, and the `DS:98F0/98F2` reveal-animation state alongside the
landing-point lookup. Cross-references show that `92D6/92D8` are shared event
scratch, not a stable pair of map coordinates. `0x4E36` copies fields from a
selected record at `[SI+2]`/`[SI+4]`; `0x7410` copies a matched event record;
`0x8419` reads event fields after a dungeon map-cell lookup; and `0x6D62`
copies the active event word at `92CF` and `92D1` into those slots. The helper
at `0x8F03` also constructs the same scratch pair from its caller's event
arguments. `0x6DBC` consumes the low byte of `92D6` as the high byte of event
word `92CE`, and the dispatcher at `0x84C1` exchanges that word with a
selected event record. The literal `0x005B` is stored into `92D6` by the
`0x7840` branch of the dungeon cell-interaction path. This narrows the known
producers to event/component machinery, but it does not identify which player
control supplies the reveal event in the holomap. A fresh read-only scan of
the authenticated 143,532-byte unpacked module finds `0x7846` as its only
immediate `mov ax,0x005B` assignment and no immediate byte store of `0x5B` to
`DS:92CF`. This is a static immediate search, not proof against an indirect or
data-driven event write, because word copies and exchanges can still populate
`92CF` through `92CE`.

In a new 10,000-tick live route through point 1,
CAPPO reached orbit and the verifier searched every matching cursor position
at scales 7, 8, 6, and 5, then checked scales 4 through 0. Normal zoom-in and
cursor movement left `DS:92CF=0`, `DS:92D6/92D8=0`, `DS:92F2=1`, and
`DS:98F0=0`; no landing metadata appeared and keypad 9 was withheld. Thus the
`0x5B` branch was not reached by keypad 3 during this ordinary orbit/zoom path,
and the revealed marker type is still unknown. The live route verifier
continues to require CAPPO-resolved landing metadata before sending keypad 9.

The holomap probe above uses only keyboard scan codes, so it did not exercise
CAPPO's separate mouse dispatcher. Static analysis of `CS:81DC`–`CS:84C1`
shows that this dispatcher checks clicks against ten rectangles in the original
UI table, but the sampled holomap DGROUP has a zero component base at orbit
phase 6. The unpacked
local EXE's two direct writes to `DS:8DC1` occur at `CS:6A59` and `CS:A27A`,
after those routines switch to dungeon DGROUP `0x0E3F`; the watched navigation
segment did not acquire a component base during the tested route. Therefore
the rectangle table alone does not identify a holomap control. A nonzero
component base is derived from the selected-component index in the sampled
dungeon paths; its zero value in the holomap DGROUP does not establish whether
another segment has corresponding records. When a live component base exists,
a matching entry selects one of its event slots, and the dispatcher exchanges
that slot's two-byte event value with `DS:92CE`.
The call graph narrows this further: `CS:6A05` explicitly loads `DS=0x0E3F`
before `CS:6A59` derives the component base, then reaches the shared handler at
`CS:808E`. The `CS:6D38` route jumps to that handler only when the selected
component word `DS:8DB7` is nonzero; otherwise it checks `DS:8D03` and can
continue through the screen's indirect action target at `DS:8D57`. Orbit phase
6 reports that target as `CS:DC42` and keeps `DS:8DB7/8DC1` zero. So the
idle orbit snapshot starts with no selected component or component base. The
keyboard dispatcher at `CS:67EF` maps scans `0x3B`–`0x3E` (F1–F4) to component
indices 1–4 and calls the selector at `CS:564B`. A focused live F1 probe then
reported `DS:8DB7=1` and `DS:8DC1=0x8DC7`. Its active record contained the
initialized event word `0x6300` in slot 0 and zero in the remaining nine
slots; `DS:92CF` stayed zero, discovery stayed `1`, reveal stayed inactive,
and landing data stayed `FFFF/FFFF`. Thus F1 makes the component path reachable
from orbit, but the observed default event does not satisfy the `0x5B` reveal
gate.
That F1 result is now compared with live F2–F4 probes in the same point-1
orbit. Scans `0x3B`–`0x3E` selected component groups 1–4 at record bases
`0x8DC7`, `0x8ED5`, `0x8FE3`, and `0x90F1`. Each group had the same initialized
event word `0x6300` in slot 0, zeros in the other nine clickable slots, and
zeros in state slots 10–23; none of the ten event lists contained `0x5B`.
After every selection, the event word and upstream event scratch remained
zero, discovery stayed at `1`, reveal stayed inactive, and landing data stayed
`FFFF/FFFF`. This rules out the four default orbit component groups as the
source of the missing `0x5B` event in this Mission 0001 route. The control or
mission event that reveals the landing marker remains unidentified.
The rectangles' final bytes select event-slot indices, not direct navigation
marker types. No live click has yet been shown to put `0x5B` in `DS:92CF`.
An additional timer-scheduled guest click placed the DOS mouse-driver pointer
at the nominal Pyramid control center `(226,94)` during phase 6. The diagnostic
armed breaks at both the indirect zoom target `CS:DC42` and the component event
exchange `CS:84C1`, but neither handler was reached before the probe timed out.
This does not authenticate that the requested position became CAPPO's physical
mouse position, so it is inconclusive about Pyramid behavior and marker reveal;
it shows only that this guest-mouse probe cannot currently establish that click
path. No keypad-9 command was sent.
The phase-6 `DS:9B76` rectangle table itself contains ten coordinate ranges:
`(63,65)..(79,81)`, `(63,83)..(79,107)`, `(81,83)..(95,100)`,
`(79,103)..(95,114)`, `(71,113)..(87,133)`, `(71,136)..(87,148)`,
`(47,83)..(61,100)`, `(47,103)..(63,114)`, `(56,113)..(72,133)`, and
`(56,136)..(72,148)`; their final-byte types are `1,2,3,6,4,5,3,6,4,5`.
Because the sampled component base is zero, these rectangle bytes do not
provide the corresponding event words until a component group is selected.
The `--components` dump mode still prints the rectangle geometry when the
event-record pointer is absent.
The route verifier supports `CAPPO_TRACE_COMPONENT_DS=0E3F` to watch the
component pointer in the DGROUP used by the static writers, rather than only
at the live holomap `DS`. A fresh point-1 run through 10,000 original timer
ticks installed memory-change watches on both bytes `0E3F:8DC1` and
`0E3F:8DC2`. Neither byte changed from CAPPO handoff through phase 6. This
rules out a nonzero component-pointer transition at those two bytes during
that tested route; it does not identify a holomap event source or prove what
other component records contain.
The remaining probe must identify the navigation-specific event source and
correlate it with a resulting change in `DS:92F2`/landing metadata before
assigning any control marker-reveal meaning. The local expect harness supports
relative mouse motion and button events, but prior guest-I/O clicks changed
the map action without revealing a marker.

A fresh 2,400-original-tick point-1 run reached authentic orbit phase 6 and
preserved a local memory dump for static record inspection. The initializer at
`CS:D7CC` walks 24 four-byte event slots in each of the three records beginning
at `DS:8DC7`, `DS:8ED5`, `DS:8FE3`, and `DS:90F1`; its helper at `CS:D84E` clears a slot only
when its event word's high byte is `0x5B`. In the live `DS=0x1663` orbit dump,
only slot 0 of each record was nonzero (`0x6300`); none contained `0x5Bxx`, and
the selected-component and component-record pointers remained zero. Thus this
resettable object-event array is not the reveal source in the observed orbit
checkpoint. The global rectangle table still has no live component base, and
the input that delivers `0x5B` to the zoom-in reveal branch remains unknown.
The probe used only the user's local CAPPO.EXE; the dump stayed in a temporary
local directory and was not added to the repository.

The initializer also checks the held event at `DS:92CE`. A local Unicorn
comparison exercises all 97 slots through the original initializer. Native
layout regeneration clears carried planet probes in the corresponding UI
inventory representation while preserving other records. The native UI
does not model the held event as a separate packed record.
If the dungeon's holomap is open when the layout changes, the native UI also
releases its selected probe and drag state. This prevents a selection pointing
at a cleared inventory slot.

A separate orbit-stage DOS mouse probe distinguishes pointer delivery from
CAPPO's hit test. Its first INT 33h request `(454,188)` was outside the
profile's configured 320×200 range and is not hitbox evidence. A corrected
request `(227,94)` read back as `(226,94)` with button mask `1`. Both
timer-scheduled clicks ran during phase 6 and left CAPPO's map cursor at
`(20,103)`; `DS:92E6/92E8` remained `FFFF/FFFF`, `DS:92CE` had no observed
write, and the landing request remained `(0,0)`. The corrected click reached
the map cursor path but did not identify a Pyramid hitbox or reveal a landing
point. It does not authorize keypad 9. The TSR and runtime dumps stayed in
temporary local directories. A read-only watch on the upstream event scratch
`DS:92D6` also observed no write during the corrected click.

The earlier debugger-only `MOUSE_DX/DY` run left candidate `CS:001C/001E` at
`(160,100)` and produced no `DS:92CE` write; those paused writes were not
interactive mouse evidence. The revised `tools/verify_captive_live_mouse.sh`
uses a temporary guest TSR to emit the same integration-device events during
unpaused CAPPO execution. Four checkpoint dumps show the navigation transform
unchanged after relative X/Y motion, then changed from `(8,72,56)` to
`(8,32,67)` on button-down and unchanged on button-up. The candidate
`CS:001C/001E` words remained `(160,100)`, and `DS:92CE` stayed zero. This
proves that the guest integration-device sequence reaches a CAPPO map action,
but it does not establish physical host-mouse parity or identify a `0x5B`
marker-reveal click. The active holomap click rectangles still need to be
correlated with discovery and landing state.

A local scan of the active CAPPO code segment (`CS=0x0824`) refined the
word-level `DS:92CE` writers. Runtime instructions at `CS:6D9F`, `7157`,
`7751`, and `8600` clear the word; `CS:6DBC` constructs it from the low byte
of `DS:92D6` in `AH`, so that source byte becomes `DS:92CF`; `CS:84C1`
exchanges the whole word with `BX`; and `CS:B48B` restores a word previously
saved on the stack by the surrounding routine. This explains why a byte-only
store search misses possible changes to `92CF`, but does not yet identify which
path supplies `0x5B`. The local expect harness supports read-only memory-change
watches on `DS:92CF`, the whole `DS:92CE` word (`CAPPO_TRACE_92CE=1`), and the
upstream event scratch word `DS:92D6` (`CAPPO_TRACE_92D6=1`) so writer IPs can be
correlated with original inputs. `92D6` is useful when a handler updates the
event source before a later dispatcher copies it into `92CE`. The word-level
watch still
was active during a 10,000-tick point-1 transit to phase 6 and the exhaustive
reachable cursor/table sweep at scales 7, 8, 6, 5, and 4 through 0. The phase
probe recorded `92CF=0`, `92D6/92D8=0`, discovery mask `1`, reveal inactive,
and point data `FFFF/FFFF` at the tested candidates. No changed word or
writer-IP event occurred. This rules out the tested route,
orbit wait, zoom, and reachable table positions as triggers for the `0x5B`
condition, but not other in-game controls or mission events.

A fresh point-1 transit enabled `CAPPO_TRACE_92D6=1`; the expect log confirmed
the watch was installed on the active `DS=0x1663`. It reported no value change
during 10,000 original timer ticks, orbit scans `0x39` (Space), `0x0F` (Tab),
or `0x52` (keypad 0), and relative mouse X/Y plus button down/up. At the final
checkpoint `DS:92D6/92D8` remained zero, `DS:92CF` remained zero, the reveal
stayed inactive, and landing data remained `FFFF/FFFF`. The tested mouse
button still moved the map cursor to `(20,103)`. Follow-up relative moves aimed
at the gold center control (`dx=3, dy=-46` and `dx=131, dy=-96`, split into
supported deltas) left the live map cursor at `(76,92)`; button down then
selected `(20,103)` in both runs. These route probes send the integration writes
while the DOSBox-X debugger has paused guest execution, a mode in which its
mouse-motion handler ignores movement. They do not establish where a normal
unpaused CAPPO pointer would land and cannot count as Pyramid-click tests. The
separate guest-timer probe does run unpaused: its candidate pointer words stayed
at `(160,100)` after `dx=40, dy=20`, while button-down changed CAPPO's map
transform from `(8,72,56)` to `(8,32,67)`. This confirms that the guest-I/O
button reaches CAPPO, but does not identify a physical mouse position or the
Pyramid event. Landing metadata remained absent in both probe types.

The guest TSR can request a mouse position through INT 33h function 4 and read
it back with function 3. An earlier probe requested `(454,188)`, which exceeds
the configured 320×200 range. A later in-range request `(227,94)` read back
as `(226,94)`.
CAPPO's candidate `CS:001C/001E` words nevertheless remained `(160,100)`. The
button-down checkpoint changed the navigation transform to `(8,32,67)`, while
`DS:92CE` stayed zero, discovery stayed `1`, and landing data became
`FFFF/FFFF`. This proves that DOS accepted the requested pointer position, but
does not prove CAPPO used it for the Pyramid hit test; the marker-reveal event
is still unidentified. The probe is opt-in via
`CAPPO_MOUSE_POINTER_X`/`CAPPO_MOUSE_POINTER_Y` on
`tools/verify_captive_live_mouse.sh` and is not part of gameplay.

A read-only rerun requested `(70,73)` and INT 33h returned `(70,73)` while the
left button was held, then reported no button after release. The click again
changed the navigation transform to `(8,32,67)`, while CAPPO's candidate
`CS:001C/001E` words stayed `(160,100)` and `DS:92CE` stayed zero. The live
mouse verifier now checks the held state only at its button-down checkpoint;
its previous check also required the button to remain held after button-up.
This verifies the DOS mouse probe's release edge, but still does not map that
DOS pointer to CAPPO's droid-panel hit test.

The sequence harness accepts `CAPPO_DOSBOX_PROFILE` as a diagnostic-only
override for controlled input experiments; the repository profile remains the
default. Repeating the guest-timer probe with DOSBox-X's documented
`mouse emulation=always` setting produced the same result: all four TSR events
were sent, candidate pointer words stayed at `(160,100)`, and the map
transform changed only on button-down. That configuration change therefore
does not authenticate a Pyramid click or supply physical host-mouse input.

The phase report includes CAPPO's indirect Enter target at `DS:8D55`, the
keypad-3 dispatch target at `DS:8D57`, and the active component pointers. At
orbit phase 6, `DS:8D55=0xDC85` and `DS:8D57=0xDC42`, confirming the active
keypad-3 branch is CAPPO's zoom-in handler. Sending scan `0x51` at the selected
Mission 0001 orbit target reduced map scale from 7 to 6 and moved the cursor
from `(76,92)` to `(80,128)`, while `DS:92CE`, `DS:92D6/92D8`, discovery,
landing request, and point data remained unchanged. This confirms the handler
was dispatched but does not explain the missing `DS:92CF=0x5B` marker trigger.

A fresh private-copy run continued that same authentic Mission 0001 route and
sent eight consecutive keypad-3 scans through the normal live keyboard FIFO.
CAPPO stepped through map scales 7, 6, 5, 4, 3, 2, 1, and 0; the map cursor
expanded from `(76,92)` to `(584,4664)`. At every step, marker data remained
`FFFF/FFFF`, `DS:92CF` stayed zero, and no landing request or reveal state was
set. At scale 0, the route verifier again withheld keypad 9. This rules out
ordinary zooming through the complete scale range as the missing marker-reveal
event; it does not identify the Pyramid input or complete landing.

A second valid Mission 0001 point-table route (entry 43) also reached authentic
phase 6 after 2,400 original timer ticks. Its cursor and target differed from
entry 1, but `DS:92E6/92E8` still read `FFFF/FFFF`, `DS:92CF` stayed zero, and
the verifier withheld keypad 9. Extending the observation to 10,000 requested
ticks did not change this: CAPPO had already reached phase 6 at tick 2,400 and
remained without a selected landing point. Thus the missing marker is not
specific to the point-1 route. Both probes used fresh private copies and the
user's local CAPPO.EXE; no game data or dumps were added to the repository.

The route verifier now accepts CAPPO point-table indices 1 through 150. It
searches the live point table at map scales 7 through 0, derives a reachable
cursor cell from that same dump, and sends the corresponding original keypad
pan scans. Re-running point 1 resolved index 1 and reached authentic phase 6
after 2,160 ticks. Candidate index 128, the statically identified next base
reveal point, had no reachable cursor cell at any tested scale and was rejected
before ORBIT. This does not identify a landing marker or replace the separate
marker-discovery action.

The adjacent Enter target was
`DS:8D55=0xDC85`, while
`DS:8DB7=DS:8DC1=0`. Scan `0x1C` left that target unchanged and moved the map
cursor from `(76,92)` to `(76,91)`; it did not center on the Swan. A separate
debugger-backed mouse sequence (`dx=67, dy=-6`, button down/up) moved the cursor
to `(20,103)`, without changing `92D6`, discovery, component state, or landing
data. DOSBox-X ignores the relative movement while this debugger is paused, so
the input does not establish a pointer position at the Pyramid button. The
actual PC Pyramid control event remains unidentified.

A later unpaused guest-timer probe aimed at the visible LAND label in the
checked-in authentic orbit frame. It requested INT 33h position `(245,73)` and
the DOS mouse driver reported `(244,73)` immediately before the integration
button-down/up event. CAPPO remained in phase 6 with `DS:92CF=0`, `DS:92CE=0`,
no reveal, no landing request, and point data `FFFF/FFFF`; its map cursor moved
to `(20,103)`. Thus that visible label coordinate is accepted by DOS but does
not trigger CAPPO's landing action. The prior paused breakpoint captured
`CX=160`, `DX=0x0164` at `CS:DC42`; disassembly shows `CX`/`DL` are pointer X/Y
and `DH&1` is the button state, so that event was a center-screen click
`(160,100)`, not an out-of-range Y coordinate. In both paths, with
`DS:92CF=0`, the dispatcher takes `CS:D539` rather than the landing handler at
`CS:E2E4`. The required reveal event or exact active LAND hitbox remains
unresolved. A second unpaused probe clicked `(245,80)`, in the center of the
green control immediately below the label; DOS reported `(244,80)`, and CAPPO
ended with the same phase, event, discovery, reveal, and landing state. Neither
the label nor the apparent button center alone supplies the required event.
However, a code breakpoint at `CS:DC42` during an unpaused guest-timer click
requested at `(234,80)` captured `CX=160`, `DX=0x0164` (pointer `(160,100)` and
button-down). Repeating with relative integration motion `(74,-20)` before the
click produced the same registers. DOS INT 33h readback had accepted `(234,80)`
in the positioned probe, but CAPPO's dispatcher still saw the center. Thus
these guest I/O probes verify button delivery only; their screen-coordinate
requests are not valid control hitbox tests. Use actual DOSBox window mouse
events or another coordinate-bearing path before drawing conclusions about the
LAND hit target.

The installed DOSBox-X is v2026.07.02. Its matching source confirms that the
integration-device X/Y commands call `Mouse_CursorMoved`, while button input is
injected separately. `Mouse_CursorMoved` returns immediately when the
DOSBox-X debugger is active, so relative movement injected at a debugger prompt
cannot position CAPPO's pointer. This explains why paused `MOUSE_DX/DY` probes
must not be treated as hit tests. It does not explain the separate observation
that an INT 33h function-4 position read back correctly but the subsequent
CAPPO callback still received center coordinates; that remains unaccounted for.
See the [matching integration-device implementation](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.07.02/src/ints/bios.cpp#L1144-L1149)
and [mouse-motion debugger guard](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.07.02/src/ints/mouse.cpp#L872-L876).

**Clarification:** the guest-timer TSR probes described above and below were
driven by `captive_dosbox_sequence.expect`, which starts DOSBox-X with
`-break-start -set debuggerrun=debugger` and advances frames using debugger
`VRT` commands. The guest CPU executes between stops, but the debugger remains
active during that execution. Those probes therefore do not demonstrate
relative mouse movement in normal, debugger-disabled runtime. Their observed
button-down map-transform change remains valid evidence that the guest-injected
button reached a CAPPO map action. INT 33h position readback is still not
evidence that CAPPO's hit-test callback received that position.

A follow-up run of `verify_captive_target_route.sh` against the user's local
`/Users/bosse/.opencaptive/captivedebug/captive` installation requested 10,000
transit ticks and a 5,000-tick orbit sweep. A normal CAPPO DOSBox-X window was
already running, so the harness opened a second debugger-controlled instance.
That instance did not emit its first `CAPPO live timer advanced` acknowledgement;
its session log continued showing debugger IRQ activity without a completed
checkpoint. The diagnostic was stopped before it could report a phase or
landing state. This is a harness/startup-or-runtime issue, not evidence about
CAPPO's route or landing behavior. No game files were changed, and no dump from
this attempt was retained in the repository. Retry this harness only after
resolving the competing DOSBox-X session or improving its startup/checkpoint
handshake.

A follow-up orbit probe requested the original reference ring center `(56,122)`
through INT 33h; the TSR read back `(56,122)` with button 1. The armed
`CS:DC42` breakpoint nevertheless captured `CX=160`, `DX=0x0164` (CAPPO's
center pointer `(160,100)`, button-down). The click therefore did not reach
the white ring in CAPPO's dispatcher. It left `DS:92CF=0`, `DS:92CE=0`,
discovery mask `1`, reveal inactive, and landing data invalid. This confirms
that positioning the DOS mouse-driver cursor is insufficient for a hitbox
probe in the current DOSBox-X integration path; it says nothing about whether
the visible ring is landable.

For reproducible capture, `CAPPO_TRACE_MOUSE_DISPATCH=1` now arms the active
`CS:DC42` breakpoint before transit when a local `CAPPO_MOUSE_PROBE_TSR` is
supplied. A phase-6 run with the TSR positioned at `(234,80)` and a separate
run using relative integration motion `(74,-20)` both reached the breakpoint
on button-down with `CX=160`, `DX=0x0164`. The DOS pointer-position API and
relative integration events therefore do not carry pointer coordinates into
this CAPPO dispatcher. The script prints only when the armed breakpoint is
actually reached, plus the register snapshot. This instrumentation is
diagnostic-only and writes no CAPPO memory.

The read-only `captive_cappo_unpack` analysis helper authenticates the local
CAPPO.EXE against its known digest and writes the expanded image only to an
explicit caller-selected path. It is intended for local reverse engineering;
normal gameplay still expands the image in memory. Running it against
`/Users/bosse/.opencaptive/captivedebug/captive/CAPPO.EXE` produced 143,532
bytes. Disassembly of that image confirms that dungeon routine `CS:6F53`
dispatches on the cell code returned in `CH`; it is not the keyboard scan
dispatcher. The earlier label “main dispatcher” and scan-specific breakpoint
at runtime `0824:6BB1` were based on that mistaken interpretation and have
been removed from the live harness.

A local LZEXE disassembly identified one path that loads `0x005B`: dungeon
cell dispatch at `CS:6FB1` compares returned map-cell code `CH` with `0x2E`
and branches to `CS:7811`; `CS:7840` then stores `0x005B` in `DS:92D6` and
continues through `CS:71A1`. Before storing the value, the dungeon interaction
requires `DS:931E<=1`, the position at `DS:5E95` must match one of two entries
at `DS:601D`, and `CS:B444` must return zero. `CS:2AAD` supplies the cell code
from the map at `DS:7CB3` using `DS:5E80/5E82`. These are dungeon-DGROUP fields
(`DS=0x0E3F`), not the identically numbered offsets in the measured holomap
segment (`DS=0x1663`). The previous live probes sent keyboard scan `0x2E` and
therefore did not exercise this cell-code branch. Those probes only establish
that the key itself left orbit event and landing state unchanged. This static
dungeon path does not explain the holomap's `DS:92CF=0x5B` marker trigger; that
trigger remains unresolved, and the cell-code match must not be used to
fabricate a landing marker or transition.

An earlier `CAPPO_TRACE_DISPATCH=2E` run confirmed only that the live scan
reached the IRQ/input dispatcher at `CS:0824 IP:6633`; its `CX=0` snapshot was
not evidence of entry into `CS:6F53`. The attempted breakpoint at `0824:6BB1`
did not fire. Since the cell-code branch at `CS:6FB1` is part of dungeon
interaction, that non-hit in orbit is expected and says nothing about
`CS:B444`. The orbit scan left event and landing fields unchanged, but the
holomap marker event source remains unidentified.

Static follow-up on the nearby dispatcher clarified one potentially misleading
cross-reference. `CS:2AAD` loads `CL/BL` from `DS:5E80/5E82`, calls the
coordinate helper at `CS:2A8B`, then reads `CH` from `DS:7CB3 + y*64 + x`.
This is a map-cell lookup. Although `CS:6F53` compares that returned `CH`
against event-like values, this path is not a keyboard scan decoder. The
addresses are relative to the active data segment. `DS:7CB3` is established
as the dungeon map in the dungeon DGROUP (`DS=0x0E3F`); the measured holomap
uses `DS=0x1663`, so the same offset cannot be assumed to name the same map.
One phase-6 dump had `DS:5E80/5E82=0/0` and zeroed candidate position words;
the byte at `DS:1663:7CB3` was `0x00`. That observation does not identify the
holomap's map base or prove that this lookup ran on those operands. Recover
the live code/data segment and lookup operands before assigning semantics to
the holomap cell value. This earlier phase-6 probe did not resolve landing;
the later live DDEF-projection route and dungeon-map movement check are recorded
in [Fresh live Mission 0001 point selection and active-map response](#fresh-live-mission-0001-point-selection-and-active-map-response).
The separate orbit marker-reveal event source remains unidentified.

Timer-driven route polling now waits for the harness's explicit
`CAPPO live timer advanced: N` acknowledgement and a complete 1 MiB dump. It
does not require an unrelated byte elsewhere in the whole memory image to
change during every timer interval. Input probes still require a changed dump
before their state is interpreted.

The native compatibility path does not convert the landing transition into
`STATE_GAME` after a fixed delay. The production live path changes mode only
after a real DOSBox-X/CAPPO VGA handoff; a captured dungeon frame is accepted
as runtime evidence only when the original dump passes the authenticity gate.

Native holomap input does not yet have an authenticated map projection or
route model. OpenCaptive therefore no longer changes to the separate Butre
checkpoint based on proximity between a local cursor and a marker's image
coordinates. A local keypad-7 action now records a route only when the cursor
projects exactly onto a decoded Mission 0001 point and advances the recovered
native flight model to its verified phase-6 orbit checkpoint. This does not
authenticate any landing marker or GM dungeon handoff. A live CAPPO checkpoint
remains useful for diagnostics, but it does not supply those missing native
landing and dungeon transitions.


## PL5 graphics

A PL5 image is 40,000 bytes: 320×200 pixels at five bits per pixel. Every five
input bytes encode eight output pixels using a bespoke bit layout, not a normal
linear bitstream. `pl5_decode()` expands it to indexed pixels; palette values
are converted to ARGB for renderer textures.

The decoder has a dedicated regression test. Bounds checks reject a truncated
payload instead of reading beyond it.

## DOS renderer observation log

The verified DOS executable has SHA-256
`71bcf404103f1ac2920800a8bc166939bb49a1204cf51bebce8aca7dd5faafde` before
LZEXE unpacking. Static analysis of its unpacked 16-bit code shows a 320×200
VGA presentation path and two distinct PL5 blitters. One copies decoded pixels
unconditionally; the other preserves destination pixels for transparent source
values. Both write four VGA planes when planar output is active. The executable
also contains the original game-screen, roof, wall and door asset references.

These observations validate the resource-to-framebuffer path and are useful
for checking the PL5 decoder. The descriptor decoder reads 959 records from
the authenticated local CAPPO load module at offset 0x212b0. DOSBox-X memory
dumps confirm that its first record is runtime `DS:00c0` record 0.
The repository contains no descriptor records. The eight-byte format is
source offset (u16), destination offset (u16), width (u8), height (u8),
flags (u8) and source bank (u8). The native compositor uses the decoded
records, and unit tests use synthetic records.

### Recovered DOS dispatch boundary

The LZEXE-expanded program has SHA-256
`fa7d5ca76d26f614476ed41f27cf737084942e9216b20b4605734df9ede9aee4`.
Offsets in this subsection are relative to that expanded load module, not a
DOS segment address. The view path dispatches a sampled cell at `0x1fd1`.
Its handlers select a graphic ID, then enter the range-aware helpers at
`0x1ee4` and `0x1ef3`; those apply the original cell-depth adjustment before
calling the projection helper at `0x2bd7`. That helper is distinct from the
static graphic-descriptor entry.

The static entry at `0x2f55` computes `0x00c0 + graphic_id × 8` in the
original runtime's descriptor table. The descriptor supplies a source pointer,
destination position, dimensions and blitter flags. The common path selects
one of the planar copy routines at `0x37dd`, `0x393f`, `0x3c5f`, `0x3c62` or
`0x3c65`.
This is direct evidence that the projection is a table-driven sequence of
masked panel copies, rather than texture mapping. The complete descriptor table
has been recovered and verified — all 112 entries are extracted from the
expanded CAPPO.EXE binary at file offset 0x21698, with source coordinates,
destination positions, dimensions, mirror/mask flags, and source bank indices
matching the original DOS runtime.

### Original runtime descriptor fixture

The original one-megabyte DOS memory fixture has SHA-256
`9003c4a8818cb97f8299ac90cfe51e90e535ab9a725545526fe75f14ddb8dd7e`.
It captures a running DOS renderer, not an archive extraction. In that state
the source-bank selector table is present at segment `0x0824`; this is a
relocated data-area selector, not the CPU's active code segment. This older
descriptor fixture uses offline selector segment `0x2942`, not the live
post-handoff DS. MZ relocation changes the unexpanded table selector in the
code to segment `0x2942`. The descriptor
array begins at `0x2942:0x00c0` and has eight bytes per graphic ID. The common
draw entry reads, in order, a little-endian source offset, a little-endian
destination offset, width, height, flags and source-bank index.

For example, graphic IDs `0x004`–`0x009` occupy source offsets near `0x6660`,
have heights of 49 bytes and route through bank zero. The original code then
resolves that bank through its relocated segment selector table before choosing
the planar copy routine. This fixture makes the record layout, runtime
relocation and source-bank indirection reproducible. It is an analysis oracle
only: no dump bytes are embedded in OpenCaptive or used as a game-data
substitute.

The static entry also proves a missing operand in a table-only reconstruction.
It loads the descriptor destination word, then adds the caller-provided `DI`
base before entering the blitter. Thus the destination word is a relative
panel position, not a complete screen coordinate. One view-dispatch path at
`0x1e7f` sets `DI` to `0x5000` before jumping to the entry; another recovered
path uses `0x53a0`. The selected base depends on the cell, range and
orientation. A single completed VGA frame can confirm source coverage, but
cannot reveal every per-call base or the draw order.

### CAPPO map state recovered from disassembly

The expanded CAPPO executable also establishes the original dungeon-map
addressing without requiring generated data. At `0x4936`, CAPPO accesses its
map byte array at `DS:0x7CB3`; the helper at `0x4949` computes the byte index as
`(y << 6) + x` and rejects coordinates above `x=63` or `y=31`. The active
coordinates are read from `DS:0x5E80` and `DS:0x5E82`. This proves the original
64×32 map layout and the live coordinate fields. The byte values are CAPPO's
cell/object codes, not OpenCaptive's native `CellType` enum, so no partial
interpretation is used until each code and its render path is source-verified.

### Panel matches against the captured frame

The fixture and the 320×200 VGA frame with SHA-256
`9003c4a8818cb97f8299ac90cfe51e90e535ab9a725545526fe75f14ddb8dd7e`
also make individual panel commands testable without treating the dump as
runtime input.  Source pixels are expanded with the original PL5 packing,
the transparent-write and horizontal-flip flag bits are applied, then the
opaque pixels are compared with the captured viewport.

| Graphic ID | Source | Flags | Captured viewport position | Evidence |
| ---: | --- | ---: | --- | --- |
| `0x010` | bank 0, offset `0x1a04`, 16×98 pixels | `0x02` | `(32,64)` | 1 511 of 1 568 source pixels agree; the rest are covered by later panels. |
| `0x01a` | bank 0, offset `0x1a0e`, 16×98 pixels | `0x07` | `(48,64)` | 1 356 of 1 356 opaque pixels agree exactly. |

These two commands establish the left-side 32-pixel panel pair for this
specific captured view.  They do not yet identify the original cell-to-graphic
selection table, the full draw order, or a general dynamic renderer; those
remain necessary before claiming viewport parity.

The captured selector table resolves the first seven source-bank slots to
these DOS PL5 content hashes:

| Bank | Hash |
| ---: | --- |
| 0 | `7edb8ee856a91e835ea86dda00af49fda3dae730d694bd7234b7fa96d711e296` |
| 1 | `dec7143f063c98459ab2f267ed135204cdee1b521eda9810b219e8c10e05c7e8` |
| 2 | `70e0b9bfbaa5dfd12643b50cbe10d0b664de2fb1106d8ff0f2fde1ce6f443bbe` |
| 3 | `ce00ba2bc78f160b934486fe101a90264163356e02e7acbea2a41cf5d125b017` |
| 4 | `fed16e510697e17123d474c08687de548076b26a55f08f1d00fd17e3fcdf9410` |
| 5 | `21db7daf64cff3b0cae19c3e7eb2057762df9110055e7253175024ecb146fb6b` |
| 6 | `63ffa6901b59d463b050088065503d386ca2f3813ed91d8e0833320f9df2fe11` |

This relation was proven by comparing each relocated source segment to the
corresponding full 40,000-byte hash-identified payload. It is a fixture for
this verified renderer state, not a substitute for the original loader's
asset-set selection.

### Destination-buffer correction

The descriptor's destination word is **not** an offset into a 200-byte-wide
PL5 source sheet, nor a complete displayed coordinate. The static entry at
`0x2f55` first adds the caller's `DI` base. In the native `0x3d42` copy path,
one five-byte source group is expanded to eight indexed output bytes and the
destination row advance is `0x140` (320 bytes). The alternative paths preserve
destination pixels for transparent source values. The low flag bit selects the
mirrored variant.

Consequently, a descriptor cannot be reproduced by decoding a source crop and
placing it at `destination / 200`. That tempting shortcut yields plausible
wall fragments but at incorrect positions and is not used by OpenCaptive. The
caller base and per-cell descriptor order must be recovered before native view
rendering can claim visual parity.

The renderer samples a 19-cell trapezoid rather than a full 5×5 view: five
cells at ranges four and three, three cells at ranges two and one, then the
left/current/right cells at range zero. It rotates that sample from the party
orientation into a fixed forward-facing order, removes cells hidden behind
walls, and draws back to front. `captive_view_window_build()` now reproduces
the verified 19-cell sampling order and the ordered original wall-occlusion
pass while retaining the earlier 5×5 work area for analysis. A cleared cell
does not take part in later wall tests, matching the original copied-map
behaviour. Panel projection and resource selection are still separate recovery
work, not inferred rendering.

The sampling footprint, ordered cleanup conditions and back-to-front boundary
are documented independently in [The Ultimate Captive Guide: View Rendering](https://captive.atari.org/Technical/ViewRendering/ViewRendering.php).
The implementation intentionally limits itself to those published rules until
the DOS panel tables are also recovered from verified executable/media bytes.

### Verified panel sheets

The five relevant DOS PL5 resources are selected only by SHA-256:

```text
47ad15b4a593c37880d0306b6a0f51b7a9f20615cf6a188f23716d5b48315524
43833e4a8df622f84d53698a76c6d18f910c1cca79c6b89cbfacc563f695356c
8b7301fc6c302fd673a81d23e7a99d715aa02d5b404c1e1edea19ceccccc9681
519d3ef4494f0e868479a90c8a47249b840598e382c7ba3272f417ce3daf5936
7edb8ee856a91e835ea86dda00af49fda3dae730d694bd7234b7fa96d711e296
```

The first digest decodes to the published `fed7-A` interior reference image.
This establishes that the source data is authentic, but also rules out the old
64×64 tile interpretation: each 320×200 sheet contains irregular, overlapping
preprojected panels. A parity renderer must recover the original panel source
rectangles, destinations, transparency convention and per-cell state table;
sampling fixed-size tiles cannot reproduce the reference viewport.

### Live descriptor compositor

#### Fail-closed runtime boundary

The Captive presentation path is source-backed only. If an original ANM,
holomap, landing, or dungeon frame is missing or invalid, the renderer clears
the frame or returns to an authenticated frame; it does not paint replacement
status text, procedural planets, generated rosters, or a compatibility map.
The native fallback holds the verified CAPPO flight and landing transitions
and never advances them on a timer. A complete live handoff still requires a
DOSBox-X dump recorded after the real orbit or landing action, with the
original CAPPO VGA surface populated at `A000:0000`. The current native
reference adapter compares the complete 320×200 VGA surface against checked-in
fixtures. This rejects a planet-specific orbit frame even when the live dump's
`DS:98E0=6` and original `SWAN NOW IN ORBIT` message authenticate orbit. The
adapter still needs semantic decoding for dynamic orbit frames; only the
landed view remains gated on a real landed checkpoint.

The original-mode runtime now executes the recovered descriptor bands through
the same 160-byte work-row layout used by CAPPO. The compositor is wired after
the verified GAME SCRN shell and before any optional enhancement layer. It
copies source pixels from the content-addressed PL5 sheets, preserves index
zero transparency, and exposes the first 144 pixels of each row at the
disassembly-verified viewport origin. The runtime table alignment was checked
against a real DOSBox-X memory dump; the first three records in the unpacked
file image are not runtime descriptor records.

This is a real-data rendering path, not a generated replacement scene. It is
deliberately not described as complete parity yet: the original runtime still
selects graphic IDs and destination bases from per-cell operands that are not
fully recovered. Until those operands and the original map/runtime records are
decoded, the compositor is a verified panel-draw boundary and the remaining
compatibility renderer stays available for isolated tests.

## ANM animation

ANM starts with a 768-byte VGA palette of 6-bit RGB triples. A little-endian
word at offset 768 marks the command end. Frame records are read backwards from
end of file; each ends in a little-endian total-size word. Frame deltas use:

```text
non-zero byte  => XOR that byte into the current output position
zero byte      => next byte is a skip count
zero + zero    => end of frame
```

The target is a 64,000-byte 320×200 chunky frame buffer. Reconstructing each
frame from XOR deltas preserves the original incremental animation behaviour.

## RNC Method 1

Atari ST and Amiga resources may begin with `RNC\x01`. The header contains
big-endian unpacked and packed lengths plus CRC16 fields. Method 1 uses three
Huffman tables per sub-block. The decoder validates lengths before allocating
or copying and is kept separate from container readers.

## Media containers

- **Atari ST:** FAT12 disk image; the BIOS parameter block begins at offset 11.
- **Amiga:** 80 tracks × 2 sides × 11 sectors × 512 bytes (880 KiB), with OFS
  or FFS filesystem structures.
- **DOS-style asset sets:** may be extracted or ZIP-packed; the VFS identifies
  required content by SHA-256.

## Architect map generation

The original map model is a single 2,048-byte, 64×32 allocation divided into
sixteen 16×8 physical sections. Logical floors are assigned across those
sections; changing level changes the logical floor offset, not the allocation
shape. The modern engine exposes those regions as `levels[]`, which is an API
adaptation rather than proof of byte-for-byte MapGen parity.

The documented mission/base seed is:

```text
seed = ((mission - 1) × 11) + base
```

The first base is seed zero. Architect uses the sparse physical sections 2, 6
and 10 (one-based numbering) and starts the player at `(30,0)`. OpenCaptive
implements and tests that special case. For maps 1–4, the documented usable
section sets progressively expand: row one plus 6–7; rows one/two plus 10–11;
the first three rows; then the first three rows plus 14–15.

The original generator has 30 ordered stages. The documented order includes
floor layout, offsets, root position, unconditional walls, elevators,
no-touch zones, digging/rooms, root directions, dead-end smoothing, fire,
generators, doors, puzzles, traps, encounters, decorations and exterior
generation. Current `map_generate_base()` preserves the allocation dimensions,
early masks, root special case and deterministic API, but it is **not yet a
byte-identical implementation** of those 30 stages. In particular, the
current PRNG arithmetic and feature placement must not be treated as recovered
original code until they are validated against original MapGen output.

### DOS MapGen disassembly (partial)

The DOS generator entry at 0x1C3C in the unpacked CAPPO.EXE operates on a
bitmask buffer (20 bytes per row, stride 0xA0 in viewport mode). Key stages:

1. **Random rectangle carving** (0x1C4B): Decrements iteration counter
   `[0x8D7F]`, generates random position (AND 0x7F, max 0x6F) and size
   (AND 0x7, INC → 1-8), writes wall data via bitmask OR/AND.
2. **Boundary cleanup** (0x1D1C): Scans 3×3 neighborhoods around each cell
   comparing against threshold 0x18. Fills border cells with 0x20 (floor).
3. **Cell type assignment** (0x1E50): Converts bitmask to cell records (8 bytes
   each). Values: 0x00=wall, 0x20=floor, 0x44=door. Checks grid boundaries
   at CX=0x40 (width 64) and BX=0x20 (height 32).

The map-generation PRNG at `0x8878` is the DOS variant: it computes
`state = state * 0x5E5 + 0x29`, performs three `ROR AX,1` operations, then
executes `XOR AH,0x08`; the low word is stored at `[0x92F8]`. CAPPO also has a
second unrotated helper at `0x889A`; it is not the map-generation entry.

The technical reference used for this boundary is the documented
[MapGen introduction](https://captive.atari.org/Technical/MapGen/Introduction.php)
and its linked stage pages. New MapGen work must add an original-output fixture
or an independently reproducible reference before claiming parity.

## DOS executable analysis

The verified unpacked executable (144,556 bytes) contains the complete game data tables. See [[Captive Game Data]] for the full extraction:

- **10 droid material grades** (SHIT through TITANIUX)
- **10 combat skills** (Brawling through Energy Weapon)
- **~40 items** with hex classification bytes
- **48 name-generation syllables** (8 consonants x 6 vowels)
- **14 music categories x 11 variations** (154 track slots)
- **4 sound drivers** (AdLib, Roland, PC Speaker, Sound Blaster)
- **16 ANM animation files** and **multiple PL5 graphics sheets**

The executable structure, dispatch tables and descriptor format are documented above. The disassembly data provides ground truth for reimplementing item tables, shop pricing, combat formulas, and name generation without guessing.

## Viewport renderer

`src/render/viewport.c` contains an experimental compatibility renderer based
on the 19-cell trapezoid from `captive_view_window_build()` and hash-verified
PL5 source sheets. It remains active so the game is playable, but its placement
and scaling rules are an approximation, not the original descriptor sequence.
Displaying it must not be described as pixel-identical DOS parity.

The active Captive path draws the verified original `GAME SCRN` shell and, when
available, an authenticated landed checkpoint. It does not draw the
compatibility viewport: the original DOS renderer is a back-to-front sequence
of descriptor-driven planar copies with caller-specific destination bases,
mask behaviour and per-cell ordering. Re-enabling a live viewport therefore
requires those commands to be recovered from the original runtime, then
compared against DOS-VGA captures. Until then, generated perspective, floor,
ceiling, door, creature and object pixels are not shown as Captive content.

### Raw DOSBox-X map inspection

`captive_map_dump MEMDUMP.BIN [DS-segment-hex] [source-bank-segment-hex]` is an
analysis-only tool. It
reads a caller-supplied, complete 1 MiB DOSBox-X memory dump and prints the
original 64×32 byte map at `DS:7CB3`, the active coordinates at `DS:5E80` and
`DS:5E82`, and the orientation field at `DS:5E84`. It deliberately preserves
CAPPO's raw cell bytes and performs no conversion to OpenCaptive cell types.
The default segment is `0x0E3F`, matching CAPPO's original game-loop DS reset.
No dump bytes are bundled and the tool is never used as runtime
game data.

For live routes where CAPPO's active segment differs from GM's fixed DGROUP,
`captive_map_dump --raw-window MEMDUMP.BIN DS-segment-hex` prints the player's
coordinates and the surrounding 5×5 raw cells without requiring the stricter
GM handoff signature. This is diagnostic only: a valid CAPPO map in another
segment does not become an authenticated dungeon handoff by being decoded.

The same boundary now reproduces CAPPO's 5×5 copied neighbourhood from
`DS:7CB3` using the four orientation branches at `0x1818`. Outside-map cells
are reported separately instead of being replaced with a guessed wall or
floor. This makes the raw viewport input testable without claiming that the
later cell-code-to-descriptor dispatch is complete.

CAPPO's draw-order input is also exposed as 38 raw eight-byte records at
`DS:5B82..5CB2`, the list iterated by `0x2D09`. Each record is linked to its
`DS:12F1` window index and routed through the correct normal or overlay
handler. `captive_map_dump` prints this sequence from a supplied DOSBox-X
dump; the fields remain raw offsets until the handler operands are verified.

The first raw dispatch gate is also recorded without semantic renaming. CAPPO
has two branches: the normal branch at `0x1AC0` and the overlay/object branch
entered when `DL & 0x08` is nonzero at `0x1ABB`:
`raw & 0x7F` routes recognized values to CAPPO handlers at `0x1D72`, `0x1DFC`,
`0x1E13`, `0x1E35`, `0x201C`, `0x2065`, `0x206A`, `0x20C7`, `0x2103`,
`0x212F`, `0x2171`, `0x218C`, `0x21A0`, `0x21A9`, `0x26F8`, `0x2701`,
`0x272E` or `0x445A`. The route API exposes these as handler identifiers;
descriptor IDs and visual meanings are deliberately left unresolved until
the corresponding original table operands are verified. The normal branch is
exposed separately for raw `0x00..0x1B` and `0x3E`, including its `0x1C90`,
`0x1D17` and `0x1DF2` entry points; a raw byte is not assigned one universal
visual meaning across both branches.
The dump tool also prints a 5×5 matrix of these handler addresses, so an
emulator dump can be compared directly with the disassembly before any
viewport pixels are composed.
When a recovered handler operand exists, it additionally decodes the real
eight-byte descriptor record and reports its source offset, destination,
dimensions, flags, source bank and whether the record is drawable or a zero
dimension sentinel. The default source-bank segment `0x0824` is the segment
observed in the supplied runtime fixture and can be overridden for another
real dump.

The next analysis boundary recovers descriptor operands for handlers whose
immediate formulas are now complete. For `0x1D17`, the operand is the
orientation-selected word at `DS:5CC2` plus record byte 6. For `0x1E35`,
record byte 6 indexes the real `DS:1276` table; CAPPO adds `0x17E`/`0x18B`
when flag bit 2 is set, or `0x192`/`0x199` on the ordinary path. `0x1DFC`
and `0x1E13` expose their corresponding `+0x1ED` and `+0x157` operands.
The API and dump tool emit these only after the recovered handler-local table,
orientation and state checks pass, and label them `handler-preconditions-pass`.
The IDs are the actual operands from the supplied dump; descriptor-table
sentinel validation and the remaining overlay bands are still separate work.
For the captured navigation frame this produces real operand sequences such
as `01DC 01E3` (the `DS:1276[3]` path) and `0406`/`0405` (the `DS:5CC2`
path). No descriptor ID is synthesized when a source table marks a route as
inactive.

Overlay handler `0x2103` is also decoded. CAPPO selects base `0x2E6` or
`0x2EF` from the relocated `0x8CFD` mode and the real planet-coordinate
parity, then applies `0x20E4`'s BP range rule (`0`, `>10` and `4` reject;
`5..10` decrement). The resulting descriptor operand is reported only when
those exact conditions are satisfied. This remains an analysis path; it does
not substitute generated object or sprite data for an unresolved overlay
band.

Overlay handlers `0x2171` and `0x218C` now expose their two real descriptor
operands each. `0x2171` calls `0x20E4` for bases `0x349` and `0x352`; `0x218C`
calls `0x20F3` for bases `0x35B` and `0x367`. The BP acceptance and decrement
rules are applied exactly as in CAPPO, and rejected values produce no operand.
These are still source-locked operand paths only: no pixels or replacement
object data are invented while the remaining overlay handlers are unresolved.

The same `0x20E4` path is now decoded for `0x206A` (`0x6B` / `0x74`) and
`0x20C7` (`0x86` / `0x7D`). Their preceding `0x2768` calls are renderer-side
effects and do not supply descriptor IDs, so the analysis exposes only the two
actual operands from each handler and keeps the original rejection rule.

The shared `0x2089` state-table path is decoded for `0x2065` and `0x21A0`.
`0x26F8` and `0x2701` additionally expose their `0x2715` operand before the
same two `0x2089` operands. `0x212F` exposes its `0x2715` operand plus the two
or four `0x20E4` operands selected by `DS:5EF4` bit 0. The state table remains
caller-owned (`DS:0E3F:93AE`); an absent state match yields no fabricated ID.

For `0x21A9`, the fixed odd-direction `0x21D1` branch is also exposed when
its exact `BP=0x0C` precondition holds. CAPPO selects `0x0D0`, `0x119/0x11A`
or `0x2AD/0x2AE` from `AX & 7`, then always calls the shared `0x2089` path.
The other `0x21D1` branches depend on additional runtime state and remain
unresolved rather than being filled with guessed descriptors.

The compatibility viewport no longer fills missing object/lock sprites with
procedural colored rectangles. It draws only decoded pixels from the verified
`OBJECTS.PL5`/door sheets; absent real source data leaves the corresponding
area untouched. This prevents synthetic content from being mistaken for
Captive artwork while the raw CAPPO compositor is still being completed.

### Raw runtime compositor

`captive_dos_runtime_render()` is now the first executable bridge for a
complete DOSBox-X memory image. It consumes CAPPO's live DS map, copied 5×5
window, 38 draw-order records, descriptor table and packed source banks, then
executes those original descriptor copies into the 160-byte work buffer. It
does not convert cells to `GameState`, use `map_gen`, or add a replacement
background. Unknown handler paths simply draw nothing, matching the current
evidence boundary.

The `captive_runtime_render` tool exercises this bridge against a caller-owned
`MEMDUMP.BIN`. The dump is deliberately not shipped or scanned as game data;
it is only an emulator observation. The next parity gate is a fresh DOSBox-X
dump taken after each real movement input, followed by an exact 144×112
viewport comparison. Until that gate passes, the production Captive path does
not claim live-dungeon parity.

The dump tool now also evaluates the shared `0x1C90` helper. It preserves
CAPPO's three-byte row padding: a neighbour read landing in that padding, or
outside the 5×5 copied window, is reported as `unknown`, never as a fake cell.
For direction values 1, 3 and 2 it reproduces the original `[di+9]`,
`[di+1]`, `[di+7]` and `[di-1]` comparisons against `0x1A`, including the
special raw-code bypasses (`0x1A`, `0x1C`, `0x22`, `0x24`). The result is a
helper outcome, not a universal handler gate: `0x1D17` and `0x1E35` continue
after calling `0x1C90`. This separates its possible special-case descriptor
from the handler's own descriptor operands and is the next input needed before
enabling the active compositor.

The native OpenCaptive compatibility tick is disabled for Captive. It must not
invent droid names, hit points, energy regeneration, combat events, messages or
sound effects while the original CAPPO runtime is not driving the state. A
Captive game frame is therefore accepted only from a real DOSBox-X memory dump
or from a hash-verified original reference frame. Missing runtime bytes leave
the unsupported portion empty; they are never replaced by a generated map,
landing point, dungeon, roster or story sequence.

## Original droid character setup

The hash-verified local CAPPO image contains the prompts `NAME YOUR CHARACTER:`,
`DEXTERITY`, `VITALITY`, and `WISDOM` (unpacked image offsets `0x1A24D`,
`0x1A492`, `0x1A4A4`, and `0x1A4B6`; the latter two offsets point at the
preceding encoded display marker). Part Three of the local English manual
explicitly scopes this flow to new droids connected through BodyLink: naming
one initializes its Vitality, Dexterity, and Wisdom, and it starts with
Robotics and Brawling at grade 1. This is evidence for adding a connected
droid, not for the initial Mission 0001 roster or for the four runtime records'
field layout. Nearby strings mention assigning and initiating a DROID CHIP,
but those strings alone do not identify the Mission 0001 flow. The statically
traced object/name handler below is a candidate chip path; its first-base
invocation and runtime-record effects remain open.

The initial Mission 0001 onboarding is now separately documented by the
Captive Atari start guide and its linked game screenshots: the player reaches
Butre, lands, enters the first base, and initializes the initially inactive
droids by placing each droid's chip on the brain socket on the left side of its
head, then entering a name. The guide specifies names of up to 19 characters;
the screenshots describe all four droids being named. The game's item
reference says a droid chip holds that droid's name and skills. These sources
establish the user-visible onboarding sequence, but do not identify which
CAPPO routine activates the four initial droids or map each inactive droid's
saved body parts, inventory and health. OpenCaptive must model the
inactive droids and this chip/name transition before the native dungeon is a
playable Captive campaign; it must not activate them with generated names or
invented starting statistics.

Static disassembly of the hash-verified PC CAPPO image confirms the name
calculation in the routine at `CS:B60B`. The selected record address is
`DS:91FF + (word[DS:AE54] - 1) * 0x22`; the routine copies the NUL-terminated
name to offset `+0x0C` in this record and writes `0x0101` at its start. It folds
each name byte and the terminating NUL into a 16-bit state using
`state = state * 0x5E5 + 0x29` with 16-bit wrap, then advances the state once
for each of three consecutive result bytes. For each result it multiplies the
low 16-bit state by 13 and stores bits 16–23 of that 32-bit product plus 3,
with byte wrap. The routine writes the three values at record offsets
`+9..+0B`; the surrounding name/stat text identifies these as the name-derived
character values. The third value at `+0B` is Wisdom: the documented
characteristic order ends with Wisdom, and the XP-award routine uses this byte
as its multiplier. The first two values remain in raw record order in the
native model. The linked MaxSkills utility uses a 32-bit accumulator, but its
low 16 bits follow the same recurrence and are what this CAPPO routine uses.

This `0x22`-byte name record table starts at `DS:91FF`, exactly after the four
`0x10E`-byte runtime records ending at that address. The helpers at `CS:842D`
and `CS:8451` copy the first 17 words between this table and the currently
selected runtime record at `DS:[8DC1]`. This authenticates name-record
serialization and a selected-droid read/write path, but not which table slot
corresponds to each inactive droid, how the records are activated, or whether
first-base chip placement uses this routine.

A nearby input handler provides a possible droid-name edit path. At `CS:81F9`
it calls `CS:842D`; the helper checks byte `+0x93` of the selected runtime
record for `0x63` and copies 17 words between that record and its `0x22`-byte
name record. In the adjacent event dispatcher at `CS:880C`, global event
`DS:92CF == 0x63` selects the name-record rendering path and uses
`DS:92D1` as its slot. This identifies `0x63` as a name-event value in these
paths, not as the DROID CHIP's item ID. If the selected record has no
registered slot, the handler calls the text-entry helper at `CS:B444` with
the next one-based slot. On success it increments `DS:9287`, records the slot
in `DS:92D1`, then calls `CS:8451` to copy the name record back to the selected
runtime record. The name commit at `CS:B60B`
writes `0x0101` in the record's first word; this matches the manual's starting
Robotics and Brawling grades of 1. This is a plausible droid-name editor, but
no evidence yet connects it to placing a physical droid chip in an inactive
droid's brain socket or identifies the slot-to-four-record activation path.

OpenCaptive exposes this bounded calculation as `captive_name_stats()` and
`captive_droid_initialize_character()`. A direct 16-bit Unicorn run of the
authenticated local CAPPO routine found that its loop hashes the terminating
NUL as one final input byte; the native port now does the same. CAPPO and
native results match for one-, five-, and 19-byte inputs. The character helper
copies the name-record values and sets Robotics/Brawling to grade 1, but leaves
HP, equipment, body state, and active status untouched. It is not yet called
from the untraced first-base chip path.

A fresh read-only `tools/verify_captive_target_route.sh` capture preserved the
initial CAPPO target frame before any navigation input. In its active
`DS=0x1663`, the four `0x10E`-byte records at `8DC7`, `8ED5`, `8FE3`, and `90F1`
are initialized as two byte-identical pairs. The ten four-byte entries at each
record's `+0x96` match the two ten-entry, zero-terminated source lists consumed
by `CS:4C42`; this confirms that the lists are roster component data in the
initial runtime state, rather than bytes inferred from the later post-LAND
segment. The four name records beginning at `DS:91FF` are zero, as is each
runtime record's registration byte at `+0x93`. This snapshot does not assign
the component fields to body parts or inventory, establish an active-state
flag, or show the post-LAND handoff. The local game directory was mounted
read-only, and the memory dump remained outside the repository.

The static call chain into the selected-droid name editor is now traced, but
the first-base invocation has not been observed in a live CAPPO session. Do not
equate this result with full droid activation: the four initial records' names,
active/inactive state, body parts, inventory, health and mapping still need
source-backed recovery. A controlled CAPPO chip/name interaction and memory
comparison would confirm the first-base relationship and runtime writes.

A read-only post-LAND probe on 2026-12-09 sent raw scan `0x3B` (F1) after
CAPPO's active map reached `(22,20)` facing the first-base iris. In the live
navigation segment `DS=0x1663`, this selected component 1 and set the component
record pointer to `0x8DC7`; the player position and action state stayed
unchanged. Rendering that same 1 MiB snapshot showed the original droid-body
and inventory panel. Its selected component exposes the first rectangle
`(63,65)..(79,81)` with event word `0x6300`; the other nine event slots were
zero. This links F1 and the visible panel to the component/name-event system,
but it does not prove that the rectangle is the brain socket, that `0x63`
activates a droid, or that the selected CAPPO record maps to the initial
roster. Earlier relative-motion probes did not establish an absolute pointer,
and a debugger-driven `INT 33h` call returned the wrong coordinates; both are
discarded as hit-test evidence. A guest-timer TSR called DOS INT 33h function 4
with `(71,73)`; function 3 then reported `(70,73)` while the left button was
held. This proves the DOS mouse driver accepted that position. It does not
prove CAPPO received it: the route harness runs DOSBox-X with the debugger
active and advances the guest with `VRT`, and the matching DOSBox-X source
shows that mouse cursor motion is ignored while its debugger is active. The
earlier debugger caveat above applies here too. CAPPO reached `CS:0897:84C1`
with `AX=BX=CX=DX=0`, `SI=5EA7`, and `DI=8E29`; the event word and selected
slot were zero, but the snapshot contains no coordinates proving this was a
hit on the registered rectangle.

A follow-up waited 64 DOSBox-X VRT frames so the TSR could emit the scheduled
button-up after five guest `INT 1Ch` ticks. The final DOS mouse report was
`(70,73)` with buttons `0`, and `sent_mask=0x0C` confirms both button edges.
`DS:92CE` and the selected event word remained zero in the observed snapshots.
This verifies delivery to the DOS mouse API only; it does not authenticate a
CAPPO hit, delivery of event `0x6300`, the rectangle's identity as the brain
socket, or droid activation. The original executable was mounted read-only and
the runtime snapshot stayed under `/tmp`.

Static instruction decoding clarifies that `CS:8196`, not `CS:84C1`, is the
entry to the coordinate comparisons. `CS:84C1` only exchanges the already
selected event word with `DS:92CE`. A corrected post-LAND probe arms `8196`
after scans `4D,48,48,3B`, so the F1 selection itself cannot consume the
one-shot breakpoint. The earlier capture at `8196` occurred before the
positioned click and showed `CX=0x8881`, `DX=0x0164`; it is not evidence that
the requested mouse position reached the hit test. The next corrected run
recorded all five configured TSR wait predicates (map X/Y, callback, front
cell, selected component), then sent both button edges. DOS INT 33h reported
`(70,73)` with the button released. The post-scan breakpoint at `CS:8196` was
reached, but its captured registers still showed `CX=0x8881`, `DX=0x0164`,
not the requested coordinates; `DS:92CE` and the selected event word remained
zero. This confirms the TSR and DOS mouse API ran at the intended panel state,
but it does not demonstrate that CAPPO's hit-test received the click. A normal
mode coordinate-bearing click is still required before claiming CAPPO hit-test
or chip/name activation parity.

A later read-only point-1 run used CAPPO's DDEF projection to resolve Butre's
original `(1,0)` marker, sent keypad 9, and reached LAND action state 3. After
post-LAND scans `4D,48,48,3B`, CAPPO was at `(22,20)` with callback `44CE`;
F1 selected component 1 at `DS:8DC7`, and its first rectangle still carried
event word `0x6300`. A temporary guest TSR waited for that map position,
callback, front cell, and component before requesting INT 33h position
`(70,73)` and sending one button-down. DOS reported `(70,73)` with the button
held, but the armed mouse-dispatch breakpoint at `CS:0897:8196` did not fire
and the event word remained `0x6300`. The active map still failed OpenCaptive's
DGROUP handoff gate. This authentic run confirms the panel and route state, but
does not establish that the positioned click reached CAPPO's component
handler, that `0x6300` is the brain socket, or that droid activation occurred.
Only the local game directory was mounted, read-only; transient emulator files
were kept outside the repository and removed.

A read-only Mission 0001 point-1 run on 2026-12-09 reached the active CAPPO map
at `DS=0x1663`, player `(23,18)`, callback `CS:44CE`, with LAND action state 3.
The paired 1 MiB dump was also inspected at both this active segment and the
candidate dungeon DGROUP `0x0E3F`. At `0x1663`, all four name records were zero;
runtime regions at the proposed droid-record offsets did not reproduce the
constructor's known 1/3 and 2/4 byte-identical pairs. At `0x0E3F`, the four
name records contained nonzero bytes but none matched the known `CS:B60B`
signature (`0x0101` plus a 1–19 character NUL-terminated ASCII name); its
four proposed runtime records also did not match either constructor pair, and
the selected-record pointer did not point to one of them. These two segment
views therefore provide no authenticated droid roster or activation state.
The original data drive was mounted read-only. The memory image stayed in
`/tmp` and its contents were not added to the repository.

References: [Captive start guide](https://captive.atari.org/Main/StartGame/StartGame.php),
[Captive droid inventory](https://captive.atari.org/Droids/Inventory.php),
[Captive item reference](https://captive.atari.org/Tools/Items/Items.php),
[Captive Tools / MaxSkills](https://captive.atari.org/Miscellaneous/Tools/Tools.php), and
[MobyGames Captive screenshots](https://www.mobygames.com/game/5330/captive/screenshots/).

Static call-site tracing gives a separate, source-backed view of CAPPO's
runtime records. The setup at `CS:4260` switches to `DS=0x0E3F`, calls the
save-buffer/droid-record constructor `CS:49C8` at `CS:4284`, then calls
`CS:4B83` at `CS:42A4`. The constructor clears `0x3AF2` bytes from `DS:5E6A`
and initializes records at `DS:8DC7`, `8ED5`, `8FE3`, and `90F1` from two
alternating templates addressed through `DS:9AF6` and `DS:9B0C`. These are
DGROUP-relative pointers passed in `SI` to `CS:4B42`; they are not `CS` offsets.
The earlier DGROUP-to-module file offset was wrong by `0x400`. The correct
expanded-module data mapping is `0xE3F0 + DS_offset`: the ten-word zero-terminated
templates at `DS:9AF6` and `DS:9B0C` match byte-for-byte against a fresh,
read-only CAPPO start dump at live `DS=0x1663`, as do independent tables at
`DS:0x9A43`, `0xA1A4`, `0xA16E`, and `0x7DE`. The `CS:4B42` copy loop is
zero-terminated and has no separate fixed count. For each nonzero source word,
it writes a four-byte record at `+0x96`: a leading zero byte, the source word's
two bytes in reversed order, and a trailing `0xFF`. The authenticated lists
therefore produce ten four-byte entries each. The helper then calls `CS:5D46`
for those ten entries. `CS:5D46` calls `CS:6239` to decode component data and
writes derived values at offsets including `+0x28`, `+0x2A`, `+0x2B`, `+0x50`,
`+0x52`, and `+0x53`; those fields still lack verified user-facing labels.
The decoder reads the slot's first encoded byte into `AL`. Values 1–10 become
`AL=1` with `CL=0–9`; values 11–20 become `AL=2` with `CL=0–9`. For higher
values it subtracts `0x12`; three resulting codes are treated as empty and
return zeroed registers. Other higher values take `CL` from the low nibble of
the following byte and `CH` from that byte rotated left three bits and masked
to three bits. When the decoded `AL` is at most 6 and `CL` is zero, `CH` is
also cleared. These are decoder outputs only; they do not yet identify a
body part, inventory slot, material name, or active-state field.
`CS:4B42` also writes fixed bytes at `+0x36..+0x38`. The later `CS:4B83`
initializer calls `CS:4C1F`, which visits 24 four-byte entries beginning at
`+0x36` in each record. Correctly mapped Unicorn execution
reproduces two exact `0x10E`-byte record pairs (1/3 and 2/4), matching the
constructor's alternating templates. This authenticates deterministic record
construction, but not a named/active droid, the meaning of every field, or a
complete player-on-entry checkpoint. The native Mission 0001 route still has
no active, initialized Captive droids and is not a finished campaign. The
initial chip/name interaction and the conversion of the constructed records
to native droid state still need source-backed recovery.

An additional local 16-bit Unicorn run of `CS:49C8` returned normally and
inspected the four resulting records without retaining their bytes. It confirms
that the constructor has populated template-derived component and energy state
while the name-registration slot, XP accumulator, leading record words, and
the word at `+0x32` remain zero. This rules out treating CAPPO's initial
records as entirely empty native droids. It does not identify those raw words
as an active flag or HP, and does not prove that the name-registration step is
the chip-install transition. The authenticated module and runtime values
stayed local; no template or record bytes were added to the repository.

Further tracing of `CS:63D7` shows that `+0x32` is not an individual active
flag: the routine initializes one running `BX` value, visits all four records,
adjusts that value using each record's energy words (`+0x2A/+0x2C`), score
caches (`+0x26/+0x28`) and byte `+0xC4`, then writes the running value to each
record's `+0x32`. A controlled local Unicorn run that varied which records had
nonzero energy changed the resulting field sequence after `CS:A408` recalculated
the selected record's score caches. This proves an aggregate dependency, but
not the counter's user-facing meaning or the first-base activation rule. The
native active/inactive state must not be inferred from `+0x32`.

One runtime statistic is now identified without applying the proposed save-file
layout: current energy is the unsigned 32-bit value at `+0x2A/+0x2C`, and
maximum energy is at `+0x2E/+0x30`. These values use 8.8 fixed point. The
evidence is independent of their names: `CS:4F2C` reads and subtracts an energy
cost from the current value; `CS:8325` adds energy and clamps it to the maximum;
`CS:C96F` applies a recharge amount and clamps to the same limit. The energy
bar calculation at `CS:A302` uses the high 24 bits of both values to calculate
its fraction, confirming the 8.8 scale. Running the local constructor followed
by `CS:4B83` reproduces two exact current/max-energy record pairs across the
four initialized records. The original template values are intentionally not
copied into this repository. This field mapping alone does not establish HP,
name, skill or equipment semantics and is not enough to activate the native
party.

The native startup now reads the two source templates and their scale table
from the hash-verified local executable. It decodes the second component
family using the `CS:6239`, `CS:5E43` and `CS:5DC4` arithmetic. The four
resulting 8.8 pairs were compared with a local Unicorn execution of
`CS:49C8` and `CS:4B83` and matched. Initial values have no fractional bits
that the native integer energy fields would lose. The original table values
are neither stored in source nor included in the repository.

Do not treat `+0x26` or `+0x28` as native HP based only on their adjacency to
the energy fields. CAPPO's `CS:A4DC` and `CS:A526` populate these words through
separate item/component calculations, and `CS:A529`/`CS:A534` display them as
two distinct scores. In controlled local Unicorn runs, removing one
template-derived entry from each of the two decoded component families and from
the other-entry category left the first cache unchanged and changed the second
in all three cases. This shows that the second calculation aggregates across
these component entries, while the first does not depend on them; it still does
not establish either value's user-facing label or scale. Keep both separate
from native HP until the label/render path or a controlled runtime change
identifies their exact semantics.

The two caches also read distinct record regions. `CS:A408` obtains `+0x28`
from its scan of the ten template-derived entries at `+0x96`; the `+0x26`
calculation separately walks 23 four-byte entries starting at `+0x36`. After
`CS:49C8` and `CS:4B83`, only one of those 23 entries is nonzero in the local
constructed record. Clearing that entry changes `+0x26` while leaving `+0x28`
unchanged. Since this entry's purpose is not identified and `CS:4B42` writes a
fixed value in this region, the result does not identify `+0x26` as chest HP.
It does confirm that the apparent chest-health value comes from a distinct
record path whose initialization and meaning still need tracing.
`CS:4B42` writes the event value `0x63` at `+0x37`, and `CS:4C1F` leaves this
entry intact. The separate name-event handler also uses event value `0x63`,
but it checks `+0x93` and dispatches through `DS:92CF`; those are different
record locations. The record layout narrows the second location further:
`CS:4B83` calls `CS:4C1F`, which visits 24 four-byte entries beginning at
`+0x36` (indices 0 through 23), so `+0x93` is byte 1 of entry 23, not a
standalone status byte. `CS:842D` compares that event byte with `0x63` before
copying a name record. Static dataflow identifies an indirect writer for this
word: the droid-panel input path at `CS:81B1` calls the coordinate mapper at
`CS:8483/84A4`, which computes a pointer into the selected record's `+0x36`
component block. The continuation at `CS:84B1` exchanges that entry's first
word with `DS:92CE`. Therefore, if the mapper selects entry 23 while
`DS:92CE=0x6300`, the exchange writes byte `0x63` to `+0x93` and makes the
`CS:842D` name-record check succeed. This traces a possible code path for the
marker, but no normal-mode interaction has yet shown that the brain socket
selects entry 23 or that `0x6300` represents chip installation rather than a
panel event. A generic component-removal path iterates only entries 0 through
22 from this block (`CS:8356`/`CS:83C4`) and leaves entry 23 outside that loop.
This makes entry 23 a special record in the component model, but still does
not identify its UI meaning. There is also a separate component-removal path:
`CS:83C4/83EE` calls `CS:8419` for a nonempty `+0x36`-region slot; `CS:8419`
copies that slot's word at `+1` into `DS:92D6` and dispatches through
`CS:71A6`. That gives `0x63` a component/object event path as well as the
separate name-event use. The underlying item meaning and its effect on the
displayed cache remain unexplained.

The Captive Atari skills reference identifies the final two values on the
droid skills screen as **Health** (the chest's health) and **Total health**
(the sum of all part hit points). CAPPO computes `+0x28` and `+0x26` separately
and renders `+0x26` before `+0x28`, matching that documented order. This makes
`+0x26` = chest health and `+0x28` = total health the leading field mapping,
but it is not yet a direct code-to-label proof for PC CAPPO. Keep the mapping
provisional until the corresponding label/render path or a controlled damage
change is traced. The native `Droid.hp` and `body_part_hp[]` fields must not be
initialized from these values until their scales and relationship are verified.
The same reference confirms that the first-base sequence starts with each
droid's chip in that droid's own inventory, then places it on the brain socket
and enters a name; this is onboarding behavior, not a byte-level PC roster map.
See the [Captive starting guide](https://captive.atari.org/Main/StartGame/StartGame.php),
[skills reference](https://captive.atari.org/Droids/Skills.php), and
[inventory reference](https://captive.atari.org/Droids/Inventory.php).

`game_state_init(..., GAME_CAPTIVE, ...)` now gives each of the four inactive
droids its own DROID CHIP in inventory slot 1, as specified by the Captive
starting guide. The chip uses the recovered item-table ID 55. The native
panel now connects the chip and assigns the name, and starting energy is
decoded from the local executable. Health and body component mappings remain
unresolved. The SDL flow check connects and names all four droids and verifies
their saved state after a process restart.
While a chip is selected, the native panel accepts only the head socket as
the next action. It checks that the selected inventory entry still contains
the chip before opening the name editor. Cancelling leaves the chip intact.
The primary inventory also accepts a canonical packed chip record. Keyboard
selection, head drops and the recovery shortcut use the same availability
check. Confirmation clears the record, while cancellation preserves it.
Records with additional bytes remain untouched until their semantics are known.
Primary inventory probes and clipboards also accept canonical packed records.
Probe consumption preserves any underlying component when a UI item ID is
present. Save/load validation uses the same probe lookup as selection.
Moving a utility item out of a primary slot into an empty slot or carried
bank also preserves the underlying component. Transfers still enforce the
carried capacity and retain native records when a transfer is rejected.
Utility items can also be swapped between occupied slots without moving the
components underneath. Packed records with additional data are not converted
to utility IDs during such a swap.
The waypoint hint replans immediately when its cached next step becomes
blocked. Retries are limited to once per simulation tick for a blocked step.
The native flow check exercises a newly occupied corridor and an alternate
route without advancing the simulation clock.
Unit tests that exercise droid combat or saves install an explicit test-only
party fixture; Liberation's existing compatibility initialization is
unchanged.

## SFX system

10 game-level SFX types mapped to CAP_A.BIN AdLib sequences via INT 61h disassembly:

| Game SFX | Index | Sequence offset | Description |
|----------|-------|----------------|-------------|
| SFX_GENERATOR | 8 | 0x56B6 | Generator hum |
| SFX_HIT | 13 | 0x5763 | Melee hit |
| SFX_LEVEL_UP | 15 | 0x56AC | Level up fanfare |
| SFX_DEATH | 17 | 0x578E | Droid death |
| SFX_BUTTON | 18 | 0xA48C | Button press |
| SFX_PICKUP | 20 | 0x50B5 | Item pickup |
| SFX_SHOOT | 22 | 0x92FE | Ranged weapon fire |
| SFX_DOOR_LOCKED | 23 | 0x82CC | Locked door rattle |
| SFX_DOOR_OPEN | 24 | 0x8285 | Door opening |
| SFX_STEP | 26 | 0x67D0 | Footstep |

Driver remapping formula: game index < 4 = silent, 4-14 = direct pass-through,
15+ = index - 11. This maps the 10 game-level SFX indices into the 49-entry
sequence table in CAP_A.BIN.

## Creature damage

Creature HP, category, speed and sprite routing are recovered from the DOS
tables documented below. Creature attack damage is not yet source-verified.
The code around unpacked CAPPO offset `0x5380`/the corresponding attack
bytecode constructs a weapon damage word; it is not proof of the enemy attack
record or of a category/level creature formula.

OpenCaptive therefore keeps a bounded category/level compatibility formula in
the runtime, clearly separated from the recovered data. It must not be
described as original-game parity until the enemy attack record and caller are
identified.

## Item system

9 type code prefixes classify all items in the CAPPO.EXE item database:

| Code | Class | Examples |
|------|-------|----------|
| 0x00 | Melee weapon | DEV-SCAPE, KNUCLE-DUSTER, MINE, DIE, BALL, MAP |
| 0x08 | Ranged weapon | BATTERY |
| 0x10 | Ammo | CARTRIDGES, SHELLS, LASER PACK, SONIC PACK |
| 0x20 | Armor (chip) | DROID CHIP |
| 0x21 | Shield (equipment) | OPTIC, CAMERA, BATTLE-GLOVE, WAR-BLADE, PISTOL |
| 0x27 | Battery (body part) | HEAD, CHEST, LEG, FOOT, HAND, GOLD |
| 0x30 | Key (ranged weapon) | COLT, MAGNUM, RIFLE, automatics, energy, heavy |
| 0x60 | Body part (explosive) | EXPLOSIVES |
| 0x65 | Special (body variant) | ARM |

### Body armor defense values

Defense values per body part slot, applied when computing damage reduction:

| Slot | Defense |
|------|---------|
| HEAD | 10 |
| CHEST | 15 |
| ARM | 8 |
| LEG | 8 |
| FOOT | 5 |
| HAND | 5 |

These are base values scaled by the droid's material grade.

## Sound system

### MIDI music

The DOS release includes 63 standard MIDI files (format 1) organized into 14
categories matching the music_categories table from the executable:

| Category | Variants | Use |
|----------|----------|-----|
| MAIN2 | 1 | Title screen |
| GENBASE | 1 | Generator base exploration |
| BATT | 11 | Combat encounters |
| SHOPKEEP | 1 | Shop interaction |
| HOLOMAP | 1 | Holamap screen |
| ESCAPED | 1 | Escape sequence |
| FINAL2 | 1 | Final mission |
| TRAPPED | 1 | Trapped state |
| FCBASE | 11 | FC base exploration |
| VCBASE | 11 | VC base exploration |
| LONGNT | 11 | Long night ambient |
| W | 11 | Walking/exploration |
| COMPROOM | 1 | Computer room |
| RUNNING | 1 | Running/chase |

Categories with multiple variants are selected randomly using the game PRNG.
All 63 files are identified by SHA-256 content hash. The MIDI player renders
through a software synthesizer at the start menu's selected output rate
(22,050, 44,100 or 48,000 Hz; 22,050 Hz remains the compatibility fallback).
The optional `--hq-midi` path applies a short output filter after synthesis;
it does not replace the verified Captive instrument patches.

### AdLib sound effects

Sound effects are generated via AdLib OPL2 FM synthesis, not stored as PCM
samples. The `CAP_A.BIN` file (5,426 bytes) is a loadable x86 driver containing:

1. **x86 driver code** (0x000–0x3BF): AdLib I/O port programming and SFX
   interpreter loop
2. **9 channel descriptors** (0x3C0–0x46F): OPL2 channel-to-register mapping
3. **Amplitude decay table** (0x470–0x4FF): 128 descending values for envelope
4. **OPL2 F-number table** (0x530–0x5CF): 128 frequency values for note pitch
5. **49 SFX sequences** (0x0A6A–0x138F): bytecode programs that write OPL2
   registers to produce sound effects, each terminated by `0xFF` + `pend`
6. **26 instrument patches** (0x1390–0x1532): 16 bytes each containing the
   11 OPL2 register values per voice (AM/VIB/EG/KSR/MULT, KSL/TL, AR/DR,
   SL/RR, waveform, feedback/connection)

The SFX sequences, instrument patches, and frequency table have been extracted
to `adlib_data.c` with a verification test suite.

#### SFX bytecode interpreter (13 opcodes)

The interpreter loop at offset 0x734 in CAP_A.BIN runs 4 voices simultaneously
at ~70 Hz (DOS timer tick). Voice state is a 0x1C-byte struct with PC, delay
counter, note offset, loop table pointer, subroutine return address, and PRNG.

| Opcode | Size | Action |
|--------|------|--------|
| 0x80 | 3 | Key on: note = operand1 + note_offset, delay = operand2 |
| 0x81 | 2 | Set delay counter |
| 0x82 | 2 | Set OPL2 volume register |
| 0x83 | 2 | Set note offset (added to all subsequent notes) |
| 0x84 | 2 | Load instrument patch by index |
| 0x85 | 2 | Set delay (variant, jumps to delay path) |
| 0x86 | 3 | Call subroutine (saves return address) |
| 0x87 | 1 | Return from subroutine |
| 0x88 | 2 | Key on with PRNG-generated note, delay = operand |
| 0x89 | 2 | Set delay to (PRNG & operand) + 1 |
| 0x8A | 3 | Jump to absolute address |
| 0xC8 | 1 | Key off |
| 0xFF | - | End/loop: decrement loop counter, advance loop table pointer |

Opcodes 0x88 and 0x89 use a per-voice xorshift PRNG for randomized pitch and
timing effects (explosion rumble, ambient noise). Opcode 0x86/0x87 implement
single-level subroutine calls for sequence reuse within SFX programs.

The CTV files (`SB15.CTV`, `SB20.CTV`, `SBPRO.CTV`) are CT-VOICE driver files
for Sound Blaster DSP, not Creative Voice (VOC) audio samples. They contain
executable code for DMA-based PCM playback but no sound data.

## Item database

Item records are stored in the unpacked CAPPO.EXE at offset 0x1a090. The first
item (HEAD) has a unique 16-byte prefix containing body part armor values for
all six material grades. Subsequent records follow the format:

    00 type_code [grade_byte] NAME 0x20

Type codes recovered from the binary:

| Code | Meaning | Examples |
|------|---------|----------|
| 0x00 | Misc / no class | DEV-SCAPE, KNUCLE-DUSTER, MINE, DIE, BALL, MAP |
| 0x08 | Consumable | BATTERY |
| 0x10 | Ammo | CARTRIDGES, SHELLS, LASER PACK, SONIC PACK |
| 0x20 | Chip | DROID CHIP |
| 0x21 | Equipment | OPTIC, CAMERA, BATTLE-GLOVE, WAR-BLADE, PISTOL |
| 0x27 | Body part (standard) | HEAD, CHEST, LEG, FOOT, HAND, GOLD |
| 0x30 | Ranged weapon | COLT, MAGNUM, RIFLE, all automatics/energy/heavy |
| 0x60 | Explosive | EXPLOSIVES |
| 0x65 | Body part (variant) | ARM |

Body parts carry a grade byte (always 0x05 in the base table). POISON, ACID,
and FLAMBOS use `04 27` as a terminator instead of 0x20, marking them as
special ammo sub-types (grenade-like items that deal body-part damage).

Ammo items (type 0x10) include caliber price entries: CARTRIDGES with prices
20/45/50 (using `%` and `&` delimiters for two price tiers), A51 MISSILES,
SHELLS, LASER PACK, SONIC PACK, and the three grenade types.

The weapon variant section at 0x1a220 contains 23 upgrade tier records in the
format `00 type_code 04 2c PRICE_STRING 2d` where the price string is ASCII
decimal. Suffix letters (A/B/C) distinguish same-price items. Gold cap is 200
(`[0x8D81]` capped at 0xC8 in bar renderer at 0x1AE7).

| Tier | Type | Price | Notes |
|------|------|-------|-------|
| 0 | 0x30 ranged | 1.9 | Base ranged |
| 1-5 | 0x21 melee | 2, 3, 5, 7, 14 | Melee progression |
| 6-19 | 0x30 ranged | 14, 27, 23, 33, 56, 78, 99, 111, 141, 165, 180, 200, 211, 231 | Ranged progression |
| 20-22 | 0x30 ranged | A12, L22, X42 | Named variant prefixes |

Item stats (damage, range, ammo capacity, price, weight) are **not** stored as
lookup tables. The original game computes them procedurally from the type code
and material grade. The stat computation formulas remain to be recovered from
the code section of the executable.

## PRNG

Captive uses multiple PRNG variants, all based on the same linear congruential
core (`state = state * 0x5E5 + 0x29`) but with different post-processing:

| Location | Rotation | XOR | Usage |
|----------|----------|-----|-------|
| 0x8A8E | ror 3 | xor ah,0x08 | Main game PRNG |
| 0x9815 | ror 2 | none | Combat randomness |
| 0x9FBA | ror 3 | and 0x0F (mask) | Name/map generation |
| 0xDAB6 | none | xchg al,ah | Map seed chaining (3 iterations) |

The main PRNG state is stored at `[0x9308]` (combat) and `[0x92F8]` (general).
All operate on 16-bit values.

## Combat system

Combat is processed at 0x8D66 in the unpacked CAPPO.EXE. The recovered path
uses four selectable component groups and a four-byte slot mapping at
`DS:5E38`; `CS:5626` fills that mapping from the orientation-selected row at
`DS:5E28` and the four values at `DS:8DBD..8DC0`. These bytes are indices, not
record pointers. The XP award path at `CS:8E5D` iterates four runtime records
starting at `DS:8DC7`, advancing by `0x10E` each time. This directly identifies
those records as the four droids: for each record it reads the byte at `+0x0B`,
checks the word at `+0x32`, and, when that word is zero, adds awarded XP to the
32-bit value at `+0x22/+0x24`. Elsewhere, routines at `CS:80B5` and `CS:80C8`
also consume `+0x0B` in XP adjustments; the disassembly establishes its use in
skill-based calculations, but not a display label. The zero-word guard is
preserved without assigning it an unverified status meaning. A fresh check of
the hash-verified module corrects the earlier `CS:64E0` initialization claim:
that offset is inside the `CS:643B` per-frame route routine. The confirmed
component-operation state transition is `CS:83A2` (reached from the handler at
`CS:8356`); it writes `2` at `+0x32` and clears `+0x26/+0x28` and
`+0x2A/+0x2C`. The meaning of those fields remains unresolved. The XP loop's
check of `+0x32` establishes that it is runtime state,
but not a user-facing status, active flag, or hit-point field. The regions are
part of CAPPO's raw save buffer described below. This verified runtime layout
is distinct from the proposed 68-byte save record in [Captive Game Data](Captive-Game-Data.md),
whose listed fields span 76 bytes. Names, HP, body state, and the exact mapping
of equipment/inventory fields to these records remain unresolved. Do not use
`DS:5E38` as a roster pointer table or apply the proposed 68-byte layout to
these runtime droid records.

1. **Hit check** (0x97D9): Looks up attacker's target list in a creature table
   indexed by CH. Walks the list comparing each entry to AL (target ID).
   Increments hit counter (DL) on match.

2. **Damage calculation** (0x9BF4): `damage = lo_byte([di+6]) * hi_byte([di+6])`.
   The two bytes at offset 6 in the combat struct encode base damage and
   multiplier.

3. **Damage scaling** (0x9BFC): Shifts damage left up to 3 times (×2, ×4, ×8),
   checking for signed overflow at each step. Returns 0xFFFD (-3) as an
   overflow sentinel.

4. **Damage application** (0x8DAE): `[di+6]` damage value is added to the
   relevant accumulator for the attack record. This section describes the
   recovered attack-bytecode path; it does not identify the enemy creature
   record or prove that every creature uses the same fields.

### XP and level-up system

XP is a 32-bit accumulator at droid struct offset 0x22 (low word) and 0x24
(high word), capped at 0xF8FFFFFF.

**XP award** (`CS:8E5D`): the post-kill path computes
`creature_xp_value + 3 + min(difficulty, 100)`, then walks the four
`0x10E`-byte droid records. For each record with a zero word at `+0x32`, it
multiplies that base by the Wisdom byte at `+0x0B`, scales the product by 12,
and adds it to the 32-bit XP value at `+0x22/+0x24`:
```
xp_base = creature_xp_value + 3 + min(difficulty, 100)
xp_gain = droid_wisdom * xp_base * 12
```
where `droid_wisdom` is `[di+0x0B]`, populated by the name-record commit. The raw zero-word
guard is preserved here without assigning it an unverified status label.
The native combat award path leaves XP unchanged when the Wisdom product is
zero, matching the direct addition at `CS:8E73`. The general-purpose XP
addition helper retains its minimum-one convention for other callers.

**Display level** (0xB142): `level = xp >> 10`. So 1024 XP = level 1.

**XP threshold per skill** (0xAB92): each of 10 skills has a base XP value
from a table at DS:0xB708 (file 0x19EF8):

| Skill | Base | Growth | Max level |
|-------|------|--------|-----------|
| ROBOTICS | 10 | +12.5% + 8 per level | 66 |
| BRAWLING | 8 | +6.25% (rounded) | 24 |
| SWORDS | 30 | +6.25% (rounded) | 24 |
| HANDGUNS | 72 | +6.25% (rounded) | 24 |
| RIFLES | 216 | +6.25% (rounded) | 24 |
| AUTOMATICS | 648 | +6.25% (rounded) | 24 |
| LASERS | 1944 | +6.25% (rounded) | 24 |
| CANNONS | 3888 | +6.25% (rounded) | 24 |
| SPAYGUNS | 7776 | +6.25% (rounded) | 24 |
| EXPERIENCE | 7960 | +6.25% (rounded) | 24 |

All skills cap at threshold 0x8A47 (35,399) at their respective max level.

**XP overflow protection** (0x87EC): if high word ≥ 0xF8FF, no more XP is
added. The `or cl, 0x01` ensures at least 1 XP per award.

### Weapon damage tables

Weapon damage encoding recovered from file offset 0x1A006.

**Melee weapons** (18 entries, 2 bytes each: lo, hi):

| # | lo | hi | Damage (lo×hi) | Notes |
|---|----|----|----------------|-------|
| 0-3 | 0x04 | 0x21-0x3C | 132-240 | Starter weapon, 4 grades |
| 4-7 | 0x4C | 0x21-0x3C | 2508-4560 | Heavy melee, 4 grades |
| 8-12 | varies | 0x21-0x45 | 693-1311 | Medium melee, 5 grades |
| 13-17 | varies | 0x21-0x45 | 2970-6141 | Elite melee, 5 grades |

Grade progression uses hi bytes: 0x21(33), 0x2A(42), 0x33(51), 0x3C(60), 0x45(69)
— increments of 9.

**Ranged weapons** (20 entries, 4 bytes each: base, modifier, flag, 0x00):

5 tiers × 4 levels. Base values: 72, 88, 104, 120 (increment 16).
Modifier values: 45, 35, 25, 15, 5 (decrement 10 per tier).
Flag: 1 for upgradeable, 0 for max-tier or base tier.

The combat PRNG at 0x9812 uses the weaker ror-2 variant without XOR, making
combat sequences more predictable than general game randomness.

## Creature stat tables

Creature stats recovered from CAPPO.EXE DS:0xA1BF (expanded-module data offset
`0x185AF`).
Each creature type has a 4-byte entry: `min_hp` (word), `max_hp` (word).
25 creature types total, grouped into 8 categories (3 types each, plus 1 extra).

**HP formula** (0x9B12):

```
base = min + ((max - min) * difficulty) / 8
hp = ((base * 2 * creature_modifier) >> 8) + 6
```

Where `difficulty` = dungeon level capped at 0-8, `creature_modifier` = byte
from creature spawn data at [di+9].

| Type | HP min | HP max | Cat | Speed | Sprite |
|------|--------|--------|-----|-------|--------|
| 1 | 10 | 150 | 0 | 0 | 0x67 |
| 2 | 200 | 400 | 0 | 5 | 0x67 |
| 3 | 400 | 600 | 0 | 7 | 0x67 |
| 4 | 600 | 800 | 1 | 10 | 0x67 |
| 5 | 800 | 1000 | 1 | 16 | 0x67 |
| 6 | 1000 | 1500 | 1 | 20 | 0x67 |
| 7 | 1000 | 1700 | 2 | 30 | 0x6A |
| 8 | 1700 | 2400 | 2 | 20 | 0x6A |
| 9 | 2400 | 3000 | 2 | 22 | 0x6A |
| 10 | 3000 | 3700 | 3 | 24 | 0x6A |
| 11 | 3700 | 4400 | 3 | 24 | 0x6A |
| 12 | 4000 | 4900 | 3 | 40 | 0x6A |
| 13 | 3000 | 3700 | 4 | 32 | 0x6A |
| 14 | 3700 | 4400 | 4 | 36 | 0x6A |
| 15 | 4400 | 5700 | 4 | 46 | 0x6A |
| 16 | 9000 | 10000 | 5 | 56 | 0x6B |
| 17 | 10000 | 12000 | 5 | 20 | 0x6B |
| 18 | 12000 | 15000 | 5 | 24 | 0x6B |
| 19 | 15000 | 17000 | 6 | 26 | 0x6C |
| 20 | 17000 | 19000 | 6 | 25 | 0x6B |
| 21 | 19000 | 22000 | 6 | 30 | 0x6C |
| 22 | 1000 | 3000 | 7 | 40 | 0x6D |
| 23 | 3000 | 5000 | 7 | 25 | 0x6D |
| 24 | 5000 | 7000 | 7 | 30 | 0x6E |
| 25 | 1000 | 1100 | 0 | 30 | 0x60 |

Category table at DS:0x9A43 (expanded-module data offset `0x17E33`; the
preceding byte at `0x17E32` is not a creature entry): groups creature types into 8 categories (0-7), 3 types
per category. Speed values at DS:0xA1A4 (file
`0x18594`). Sprite assignments at DS:0xA16E (file `0x1855E`): graphic_id maps
to ALIEN PL5 sheets, and frame_index selects the animation variant in the
10x5 32x40 frame grid. The active viewport uses both fields.

DGROUP data segment `0x0E3F` begins at expanded-module data offset `0xE3F0`;
file/module lookups use `0xE3F0 + DS_offset`.

## VGA palette

The 32-color VGA palette is set via INT handler at 0x9F2, loading from
DS=0x0E3F:0x7DE (expanded-module data offset `0xEBCE`). Each entry is 3 bytes of 6-bit VGA
values (0-63). The palette has been verified to match the existing
`pl5_default_palette` in the codebase. Notable entries:

- Colors 0-5: black to gray ramp (monochrome shading)
- Colors 6-7: green tones (vegetation, status)
- Colors 8-9: red tones (damage, alerts)
- Colors 10-15: yellow, pink, magenta, orange (effects, UI)
- Color 16: black (duplicate of 0, used as separate layer)
- Color 17: white
- Colors 19-23: brown ramp (wood, earth textures)
- Color 24: bright red
- Colors 27-29: blue ramp (sky, water, energy)
- Colors 30-31: green tones (different from 6-7)

## HUD panel layout

The following blit rectangles were recovered from the VGA copy routines in
CAPPO.EXE. Each is defined by a linear VGA offset (`mov di`), line count
(`mov bp`), and bytes-per-line (`mov cx` or `rep movsw` count):

| File offset | Screen (x,y) | Height | Description |
|-------------|--------------|--------|-------------|
| 0x485F | (32, 55) | 112 | 3D viewport (144×112, confirmed) |
| 0x4839 | (32, 170) | 28 | Message/text area below viewport |
| 0x0615 | (28, 3) | 32 | Top-left panel (droid status) |
| 0x0DCA | (220, 4) | 37 | Top-right panel |
| 0x3AD8 | (190, 15) | 30 | Right status panel |
| 0xD41D | (210, 157) | 56 | Bottom-right panel |
| 0xDC92 | (80, 120) | 49 | Center-bottom panel |
| 0xDD47 | (0, 119) | 99 | Left panel (inventory) |
| 0x1F48 | (293, 76) | 99 | Right edge panel |

The viewport blit at 0x485F copies 72 words (144 bytes) per line with a source
skip of 16 bytes and destination stride of 176 (320−144), confirming the
viewport fills exactly 144×112 pixels.

## Current runtime boundary

The managed Captive route starts the user's local CAPTIVE.BAT under DOSBox-X,
shows CAPPO's live VGA frame, and forwards keyboard, mouse, and guest-timer
input to that original runtime. It does not mirror those inputs into native
`GameState`. After a structurally valid runtime map appears following a LAND
request, F11 stops DOSBox-X and imports the map from the runtime segment already
authenticated by CAPPO's navigation and callback tables. This avoids scanning
overlapping DOS memory windows as if they were independent maps. The same
segment validation is used by `--captive-import-runtime-map`; a read-only
post-LAND snapshot from `/Users/bosse/.opencaptive` imported from `DS:1663`, and
the app reported verified GM map provenance. It still imported zero GM
creatures and lacks an authenticated player-on-entry checkpoint and live
entity roster, so this does not establish combat parity with an original
campaign. The imported frame is also not yet CAPPO pixel-parity. CAPPO's
save/load controls are forwarded while the emulator session is active, but an
original ten-slot restore round trip remains unverified. Native saves apply
after the explicit import.

The F10 menu is not evidence of original-game parity. Its compatibility cheats
remain available only to isolated non-Captive/test paths; the source-backed
Captive path never applies them to generated state.

## Spawn placement algorithm

Recovered from CAPPO.EXE at 0x9987–0x9AA7. The spawn system places creatures
into dungeon cells based on creature type, party direction, and cell position.

### Entry point (0x9987)

1. Difficulty is read from the spawn record `[di+1]`, capped at 8
2. Category index selects creature type via `spawn_select_type()`
3. The recovered selector validates the candidate type against the difficulty
   offset and category data; the complete caller/selection contract is still
   under review. OpenCaptive's uniform three-entry category selection is
   therefore a compatibility behavior, not a claimed source-parity result.
4. HP is computed: `base = min + (range * difficulty / 8); hp = (base * 2 * modifier >> 8) + 6; cap 255`

### Type routing

| Type range | Placement | Count |
|-----------|-----------|-------|
| < 0x0A | Single `place()` | 1 |
| 0x0A–0x0B | Single `place_flagged()` (subcell OR 0x20) | 1 |
| 0x0C | Two `place_flagged()` with increment | 2 |
| 0x0D–0x0E | Three `place()` with increments | 3 |
| 0x0F | One `place()`; following calls derive its direction/subcell | 1 |
| 0x15 | `place()` + `place_flagged()` | 2 |
| other | Single `place()` | 1 |

### Subcell positioning (0x9A04)

Direction-based subcell lookup uses two 16-byte tables at DS:0x9BD8 and DS:0x9BE8:

- Direction 0–1: `table1[(direction << 2) + (position & 3)]`
- Direction 2–3: `table2[position]`

Table 1 (DS:0x9BD8): `00 06 08 02 02 00 06 08 06 08 02 00 08 02 00 06`
Table 2 (DS:0x9BE8): `01 03 07 05 00 01 03 04 01 02 04 05 03 04 06 07`

The placement writer at `0x53D1` does not convert this value into a second
map-cell coordinate. It packs the low direction bits and the selected
subcell into the creature record's byte at offset `+5`; the record is eight
bytes wide (`+0` cell pointer/index, `+2` source type, `+4` count/flags,
`+5` packed placement, `+6` HP/state word). The current compatibility runtime
stores only cell coordinates, so applying `subcell` as an `x/y` offset would
be incorrect. A future parity implementation must decode this packed record
at the viewport/compositor boundary.

### Direction modifiers (0x99E9, 0x99F2)

- Opposite: `direction XOR 2`
- Perpendicular: `NOT direction AND 1`

### Creature-category mapping (DS:0x9A42)

The verified CAPPO image contains a 25-byte mapping indexed by the runtime
creature candidate. It starts at expanded-module data offset `0x17E32`
(`DS:0x9A42`) and is
not an 8×3 category-to-creature table:

`0D 00 00 00 01 01 01 02 02 02 03 03 03 04 04 04 05 05 05 06 06 06 07 07`

The preceding `0D` is part of the same indexed table. The later runtime
selection/retry path around `0x97B3` consumes this mapping together with the
spawn record and the difficulty-offset table. OpenCaptive's reverse grouped
`spawn_categories` array remains a compatibility representation until that
caller contract is recovered; it must not be described as the original table.

### Modifier table (DS:0x9AB7)

The verified v1.06 CAPPO image contains 25 contiguous modifier bytes, indexed
by the 1-based creature type used by the runtime (entry 0 is reserved):
`2, 4, 12, 30, 23, 60, 110, 90, 16, 18, 16, 12, 10, 12, 4, 0,
4, 8, 20, 8, 4, 2, 12, 4, 6`.
The first 16 values are the original table commonly transcribed in older
notes; the remaining nine values are part of the same source data region and
are required for creature types 16–24. The OpenCaptive table is hash-checked
against the unpacked CAPPO image (`fa7d5ca7…`).

### Difficulty offset table (DS:0x9A5A)

16 entries: `7, 0, 8, 16, 0, 8, 16, 0, 8, 16, 0, 8, 16, 0, 8, 16`

## Map generation (Architect)

Recovered from CAPPO.EXE at 0x3933–0x3FB3 and related functions.

### Architecture

The map buffer lives at segment 0x1BAA. Each cell is 5 bytes of wall/floor
bitmask flags. The map is 10 cells wide × 56 rows tall, with a row stride of
10×5 + 150 = 200 bytes. The buffer is initialized (zeroed) at 0x3EB4.

### PRNG

MapGen uses the DOS variant PRNG at 0x3D54: `state = state * 0x5E5 + 0x29`
(no ROR, no XOR). State stored at `[0x12DE]`. This is distinct from the main
game PRNG at 0x8E78 (which uses ROR 3 + XOR 0x800).

### Pattern generation (0x3F10)

Generates 32-bit bitmask patterns from PRNG output, rotated by varying amounts
(low nibble, high nibble of PRNG output). Creates 8 pattern rows stored at
segment 0x1BAA:0x4600+.

### Cell rendering (0x3D54)

Reads two pattern bytes per cell and applies wall connectivity via 8-bit
bitmask tests. Each of 8 bit positions controls a wall segment direction.

### Map types (0x399E dispatch)

4 cellular automaton rule sets selected by `cl`:

| cl | Address | Description |
|----|---------|-------------|
| 0 | 0x3AAA | Maze — wall connectivity propagation |
| 1 | 0x3B67 | Rooms — open area generation |
| 2 | 0x3C21 | Open — wide corridor layout |
| 3+ | 0x39CC | Mixed — combined wall/room rules |

### Templates

4 rectangular sub-region templates at DS:0x5CD6, 0x5CE4, 0x5CF2, 0x5D00
(14 bytes each). Applied after pattern generation via 0x3981. Each template
has a random style byte `(PRNG & 0xC0) + 0x0C`.

### Generator placement (0x1C3C–0x1D0F)

After map generation loop, generators are placed:
1. Count = `(PRNG & 7) + 1` (1–8 generators per level)
2. Position: random x (0–111, capped at 63), random width (1–8)
3. Marker byte `0x1A` written to map buffer cells
4. Level counter `[0x8D7F]` decremented per level

### Cell bit-to-wall mapping (viewport renderer at 0x4560)

Each 5-byte cell maps to an 8-pixel-wide column in the viewport. The renderer
writes to VGA offsets [di+3] through [di+7], with row stride 0xA0 (160 bytes).

| Byte | Bit | Wall segment |
|------|-----|-------------|
| 0 | 0x10 | Right wall (N/S) |
| 1 | 0x10 | Right-center |
| 2 | 0x08 | Center (door position) |
| 3 | 0x80 | Left-center (ornament) |
| 4 | 0x10 | Left wall |

CA rule output values control wall thickness:
- `0x10`: standard 1-pixel wall
- `0x18`: wide 2-pixel wall
- `0x80`: perpendicular cross wall
- `0xC0`: thick 3-pixel wall

### Feature pipeline (0x3309)

Post-mapgen feature placement calls:
1. 0x1D1C — position calculation
2. 0x2025 — processing stage
3. 0x33D7 — feature placement (called 2+ times with different parameters)
4. Loop over 8-byte structures at DS:0x5B82–0x5CB2 (6 entries)

## Liberation: BuildingGen (city generation)

### Executable format

BuildingGen is an Amiga HUNK executable on Liberation Disk 3:
- HUNK_CODE: 23,252 bytes (one hunk)
- HUNK_BSS: 3,956 bytes
- HUNK_RELOC32 for code→BSS fixups

### PRNG

Same formula as Captive MapGen:
```
state = (state * 0x5E5 + 0x29) & 0xFFFF
```
State stored at a5+0x20.

### Grid parameters (0x548–0x68A)

Computed from seed and level number:

| Parameter | Formula | Range |
|-----------|---------|-------|
| density | level × 5 + 15 + (PRNG_roll & 7) | 15–100 |
| num_columns | (level >> 4) + 6 + (seed_roll & 3) − 2 | 4–15 |
| num_roads | 2 + (seed_ror & 3) − (level >> 3); min 1; if level=0 then 5 | 1–5 |
| num_cross_roads | (seed_ror & 1) + (level >> 3) + 1 | 1–5 |

Derived: road_buildings = cross_roads/2, side_buildings = min(roads×2, 5),
buildings_per_segment = columns/2.

### Building record (36 bytes)

| Offset | Size | Field |
|--------|------|-------|
| 0 | 1 | Building type (0–8, PRNG % 9) |
| 1 | 1 | Sequential ID |
| 2 | 1 | Name seed |
| 3 | 1 | Flags: bits 0–1 = connection count, bits 2–5 = category<<2, bit 6 = dead end, bit 7 = disabled |
| 4–5 | 2 | Link word |
| 6–7 | 2 | Connection 0 marker (0xAAAA=forward, 0xBBBB=backward) |
| 10–11 | 2 | Connection 0 target building index |
| 12–19 | 8 | Connection 1 (same layout) |
| 20–27 | 8 | Connection 2 (same layout) |

### Building types

| Index | Type | Name source |
|-------|------|-------------|
| 0 | Shop | last_name + shop_type (9 types) |
| 1 | Bar | bar_type (12 types) |
| 2 | Business | last_name + business_type (11 types) |
| 3 | Industrial | industrial_type (12 types) |
| 4 | Residence | "Private Residence" |
| 5 | Library | "Library" |
| 6 | Police | "Police Station" |
| 7 | Records | "City Records Office" |
| 8 | Special | first_name + last_name |

### City names

German syllable pairs (32 syllables: gold, grun, braun, wein, eisen, …, platz)
concatenated, capitalized, followed by Greek letter suffix based on level
(Alpha, Beta, Gamma, Delta, Epsilon, Zeta, Eta, Theta, Kappa).

### String tables in BuildingGen binary

| Offset | Content |
|--------|---------|
| 0x2EE8 | Newspaper names ($-delimited, 16 entries) |
| 0x2F6F | TV station names ($-delimited, 9 entries) |
| 0x2FD7 | NPC titles ($-delimited, 8 entries) |
| 0x302F | Greek letter suffixes (null-terminated, 9 entries) |
| 0x1A09 | Character set (62 chars + $) |
| 0x288A | Building type names (Library, Police Station, Private Residence, City Records Office) |

## Liberation: CityGen (64×64 grid generation)

CityGen is a separate Amiga HUNK executable on Liberation Disk 3:

- **File**: CityGen (10,896 bytes file, 10,824 bytes code, 4,888 bytes BSS)
- **Version**: "CityGen 1.12 (CaptiveII : Monday 03-Jan-94 02:17:04)"
- **PRNG**: `state = state * 0x5E5 + 0x29` (identical to BuildingGen and Captive MapGen)

### Grid structure

The city is a 64×64 grid with 3 planes (12,288 bytes total):

| Plane | Purpose |
|-------|---------|
| 0 | Cell type (wall=0x00, road=0x0D, border=0xFF, building types) |
| 1 | Road/feature ID |
| 2 | Building ID (bit 7 = origin marker) |

### Meta-grid (8×8)

Before the 64×64 grid is generated, an 8×8 meta-grid is constructed. Each meta-cell stores a 4-bit direction bitmask:

| Bit | Direction | dx | dy | Grid offset |
|-----|-----------|----|----|-------------|
| 0 | North | 0 | -1 | -64 |
| 1 | East | +1 | 0 | +1 |
| 2 | South | 0 | +1 | +64 |
| 3 | West | -1 | 0 | -1 |

### Road corners

Four entry points connect roads from the grid edges:

| Direction | Corner (x,y) |
|-----------|-------------|
| North | (3, 0) |
| East | (6, 3) |
| South | (3, 6) |
| West | (0, 3) |

Road availability is determined by `seed_lo` via a 36-byte lookup table at 0x2694.

### Generation phases

The generation is gated by difficulty level (0x2C8 initializes to 127):

| Phase | Difficulty | Subroutine | Description |
|-------|-----------|------------|-------------|
| Count roads | always | 0x1B40 | Count available road directions from seed |
| Generate roads | always | 0x1CE8 | Walk roads on meta-grid with PRNG-biased turns |
| Extra connections | always | 0x1B6C | Connect isolated road segments |
| Expand to grid | always | 0x1DE4 | 8×8 meta → 64×64 using 4×4 tile templates |
| Set borders | ≥ 0 | 0x1BE8 | Mark edges as walls (0xFF), save to plane1 |
| Place features | ≥ 1 | 0x1F1A | Feature placement with retry |
| Place feature blocks | ≥ 2 | 0x2E4 | Template B blocks (7 cells) near roads |
| Place road blocks | ≥ 3 | 0x330 | Template A blocks (6 cells) near roads |
| Building shapes | ≥ 3 | 0x7D2+ | Various building/structure subroutines |
| Advanced features | ≥ 4 | 0xA80+ | Higher-difficulty features |
| Finalize | always | 0x24B8 | Grid post-processing |

### Block templates

Two template sets are used for building placement:

**Template A** (0x28B4): 4 rotations × 6 cells + 2 adjacency checks = 16 bytes per entry.
Represents a 2×3 building footprint.

**Template B** (0x28F8): 4 rotations × 7 cells + 2 adjacency checks = 20 bytes per entry.
Represents a 3×3 building footprint.

Placement requires all template cells to be empty (0x00) and at least one adjacency cell
to contain a road-type value (types 18-21 after masking with 0x3F).

### Tile templates (0x2958)

13 tile templates of 4×4 bytes each control how meta-grid cells expand to the 64×64 grid.
The template index is derived from the meta-cell's direction bitmask value.

### Data tables

| Offset | Size | Description |
|--------|------|-------------|
| 0x2694 | 36 bytes | Road availability per seed (4 bytes × 9 entries) |
| 0x26B8 | 8 bytes | Road corner positions (x,y pairs × 4) |
| 0x26C0 | 16 bytes | Road direction deltas (dx,dy words × 4) |
| 0x2830 | 16 bytes | Grid direction table (dx,dy,offset × 4) |
| 0x2890 | 9 bytes | Road count per seed level |
| 0x2899 | 9 bytes | Block count per seed level |
| 0x28B4 | 68 bytes | Block template A (4 × 16 bytes + header) |
| 0x28F8 | 84 bytes | Block template B (4 × 20 bytes + header) |
| 0x294C | 238 bytes | BLOC structure (tile/building data) |
| 0x2958 | 208 bytes | 13 tile templates (4×4 bytes each) |
| 0x2478 | 18 bytes | PRNG subroutine |

## Fresh live Mission 0001 point selection and active-map response

On 2026-12-07, a live DOSBox-X session started from the local
`/Users/bosse/.opencaptive` data root through the original `CAPTIVE.BAT 1`
chain. CAPPO selected point-table entry 1 and reached navigation phase 6 at
2160 original timer ticks. The opt-in `CAPPO_PROBE_ORBIT_PROJECTED=1` verifier
then sent seven original keypad-3 scans to move from scale 7 to 0 and inverted
the existing point data and DDEF equations. It selected logical cursor
`(592,4684)`, whose point-table coordinates are `(-512,-4608)`, marker offsets
are `(10,4)`, and DDEF residuals are `(2,2)`. The paired live memory dump showed
`marker_type=1`, `marker_flags=0`; no game memory was synthesized.

Keypad 9 changed the original LAND request from inactive to active. After
original timer advancement, CAPPO's dispatch fields changed from its holomap
handlers (`DC85/DC42/DAF1`) to another set of active-map handlers
(`7D34/6D4A/7D04`). The generic map decoder reported
`DS:1663 player=(23,18) facing=2`, and keypad 8/2 changed that position to
`(23,19)` and back. This establishes an active CAPPO map/input response only.
A later strict audit found that the same point-1 route does not pass
`captive_map_dump --dungeon-handoff`: the documented GM DGROUP `DS:0E3F` has no
valid GM map/player checkpoint, and its candidate handoff words remain stale.
The active map at `DS:1663` is not proof of GM execution, an authentic landing,
or dungeon movement. The campaign dungeon handoff remains pending.

A follow-up checked whether the point-1 result was an artifact of choosing that
route. A fresh route to point-table index 2 reached phase 6, but the DDEF
inversion found no valid logical cursor cell for that point after zooming to
scale 0, so LAND was withheld. A separate scale-7 sweep sent ordinary CAPPO
cursor scans to 39 reachable point-table entries; each left marker metadata at
`FFFF/FFFF`. Neither probe found an alternate landable marker or reached GM.
The type-2 record at point 128 described below remains a reveal candidate, not
an authenticated landing target.

A read-only `--inventory` pass over a fresh phase-6 Mission 0001 dump at map
scale 7 found one static marker record for each of types 1–10: indices
`1,128,43,124,60,136,68,140,108,88`; type 11 has no record. Only type 1's
discovery mask (`0x0001`) matched the live discovery mask. The map's reachable
tagged cursor cells at this scale were points 1 and 43, with DDEF residuals
`(65530,65518)` and `(65526,12)` respectively, so neither passed the original
landing projection. This separates marker records stored in the mission data
from markers CAPPO currently exposes as landable. It does not show that the
other typed records are reachable before the original probe/discovery event.
A later global logical-coordinate inversion found mathematical DDEF positions
for stored points 68 and 88 at scales 2 and 3, but fresh route checks could not
select either point from the Mission 0001 start map at any scale. Those
inversions therefore do not identify a usable destination or bypass the normal
point-table lookup. The next useful evidence remains the original probe reveal
input and its resulting live marker state.

To distinguish a missed CAPPO code address from a real EXEC, the verifier now
can arm DOSBox-X's `BPINT 21 4B` interrupt breakpoint immediately before the
projected LAND request (`CAPPO_TRACE_EXEC_INT=1`). At the interrupt boundary it
records the registers and a memory snapshot; the snapshot is preserved only
when the breakpoint actually fires. A fresh point-1 run accepted marker
`(1,0)`, advanced the LAND action through states 1 and 3, then spent 1,920
additional original timer ticks without a reported hit from the `BPINT`
diagnostic. The generic `DS:1663` map appeared, while the strict `DS:0E3F`
handoff gate still failed. The debugger's negative result did not establish
whether the instruction ran; a later direct code breakpoint at the EXEC
wrapper confirmed that it did.

A longer repeat with `CAPPO_POST_LAND_TICKS=10000` kept the same authenticated
point-1 projection and original keypad-9 input. CAPPO entered action state 3,
then remained there for all 10,000 additional original timer ticks. The
`BPINT 21 4B` diagnostic reported no hit, and the final memory image still
failed the GM `DS:0E3F` handoff gate while the active map remained at `DS:1663`. The
route's post-LAND observation window is now configurable from 0 to 30,000 ticks
with `CAPPO_POST_LAND_TICKS` (default 1,920). This rules out a merely slow
transition for this point-1 request; it does not rule out a different marker
or event path.

Static disassembly of CAPPO's per-frame routine `0x643B` shows it switches to
GM DGROUP `DS=0x0E3F`, checks `DS:9320`, and only enters the `0x6500` map setup
when that word is zero. When `DS:9320` is nonzero, it instead checks and
advances the separate `DS:92F4` path. The phase diagnostic now reports these
DGROUP words alongside the active navigation segment. In a fresh point-1
orbit-to-LAND run, DGROUP `DS:9320` remained `0x0002` and `DS:92F4` remained
`0x7FD0` from orbit through all 1,920 post-LAND ticks; active `DS:1663` entered
action state 3, but the DGROUP setup gate did not change. At the time this was
interpreted as no DOS EXEC, based on the `BPINT` diagnostic; the later direct
code breakpoint disproved that inference. The meaning and legitimate
producer of `DS:9320` are still unresolved.

A read-only static pass over the locally authenticated CAPPO image found that
`CS:CA27` is the writer of `DS:9320`; it is reached from level setup at
`CS:C9D9`. That setup chooses `DS:9320=0` only when `DS:8CFD=3` and
`DS:92E4!=0`. The other per-frame entry at `CS:6500` calls the same setup only
after `DS:9320` is already zero, so it cannot produce the first transition
from the observed value 2. The post-LAND continuation `CS:E240` sets event
type 1 or 2 for an enabled selected marker, while its fallback `CS:E2D1`
sets event type 3; `CS:6524` maps those event types to the setup modes. To test
that fallback, a fresh read-only point-1 run armed the original code breakpoint
at `CS:E2D1` immediately after keypad 9. It was not reached during 960
original timer ticks. The action remained 3, `DS:9320` remained 2, and the
strict GM handoff gate failed. This rejects the `E2D1` fallback as the missing
transition for this point-1 route; the event that legitimately selects setup
mode 3 remains unknown. No game files were changed, and the temporary unpacked
analysis image was removed.

To check whether CAPPO expects a physical confirmation after the LAND request,
the route verifier now accepts opt-in `CAPPO_PROBE_POST_LAND_SCANS` scan bytes.
A fresh projected point-1 run sent Enter (`1C`), Space (`39`), keypad 9 (`49`),
then Enter and Space again after the 1,920-tick observation window. The active
phase remained 6 and action state remained 3; no authenticated handoff followed,
and the `BPINT` diagnostic did not report an EXEC hit. This rules out those
tested confirmations for this point-1 request,
not other controls or a different revealed landing marker. The probe sends
only original keyboard scans and still requires the strict GM handoff decoder
before it reports a dungeon.

Set `CAPPO_COMPACT_POST_LAND=1` with ordered steps to report player position,
facing, phase and event fields without printing raw map windows. The same
summary is available through `check_captive_navigation_phase.py --compact`.
In a local authenticated handoff, scan 48 moved the player from (23,18) to
(23,19), and two scan 47 inputs turned north. Scan 1C then left the event
word unchanged. This does not establish a landing-cell interaction.

For reproducible controls that need keyboard/mouse interleaving, the route
verifier also accepts `CAPPO_PROBE_POST_LAND_STEPS`, a semicolon-separated
sequence of `SCAN:HH` and `MOUSE:COMMAND` actions. It runs only after the strict
GM dungeon-handoff decoder accepts the current runtime map. A private-copy
probe reached orbit and began a projected LAND action, but stayed at
phase 6/action 1 with no valid handoff; the save/restore sequence was therefore
not a valid gameplay test and produced no save file. The ordered probe is now
gated so an orbit or incomplete LAND state cannot be mistaken for a dungeon
save/load result.

A follow-up instrumented the metadata transition fields `92EA/92EC/92E0`,
`931E`, and the mode/GM gate fields `8CFD/9320/92F4` with DOSBox-X memory
write breakpoints. Separate fresh Mission 0001 point-1 runs watched both the
documented GM DGROUP (`DS=0x0E3F`) and CAPPO's active navigation segment
(`DS=0x1663`). Neither segment reported a write to those fields from orbit
through the projected LAND action and 1,920 further original timer ticks. This
confirms that the tested point-1 request does not enter the metadata-to-GM
transition in either observed segment; it does not identify the missing
reveal/arrival event or rule out another CAPPO segment or destination.
`tools/check_captive_navigation_phase.py` now reports these metadata fields
from both the selected navigation segment and GM DGROUP in each checkpoint.

The official starting instructions describe arriving at a mission planet and
then explicitly entering orbit before selecting a `Land-*` marker. A diagnostic
initially treated another keypad-7 scan after phase 6 as that orbit action. That
interpretation was incorrect: the verified control mapping identifies keypad 7
as Turn Left/fly to cursor, and a repeated command is another route command.
The opt-in verifier switch is therefore named
`CAPPO_PROBE_REPEAT_ROUTE_AFTER_PHASE6=1`. In a fresh local Mission 0001
point-1 run, the repeated scan changed the navigation state from phase 6/action
3 to phase 1/action 0. Zooming to the same DDEF-projected point then entered
phase 2 and resolved metadata `(1,0)`, but keypad-9 LAND did not enter the GM
handoff; the `BPINT` diagnostic did not report an EXEC hit in this run. This
experiment is not evidence of entering orbit or of a valid landing. An Enter
scan after the repeated route command
changed direction from `0x005C` to `0x0062` while phase/action remained 1/0;
the subsequent DDEF-projected LAND attempt also failed the GM handoff gate.
The original zoom-and-pan path now selects a valid `LAND-LEV0` marker at
Butre; see the paired pre-LAND checkpoint below. The unresolved transition is
after keypad-9 LAND, where CAPPO has not yet initialized the GM.EXE handoff.

Limits: the action word remained 3 during the sampled active-map view, and the
exact full-frame comparator did not match the checked-in landed screenshot.

Static analysis of the hash-verified CAPPO image resolves the outer save
container: the save handler creates `CAPTIVE<n>.SAV` and writes exactly
`0x3AF2` (15,090) bytes from `DS:5E6A`; the restore handler reads the same
length back to that address. Four initialized `0x10E`-byte regions at
`DS:8DC7`, `8ED5`, `8FE3`, and `90F1` therefore fall within the saved buffer at
file offsets `0x2F5D`, `0x306B`, `0x3179`, and `0x3287`. These are authenticated
buffer and stride facts, not a droid-roster mapping: the fields, name storage,
and link from these runtime regions to CAPPO's droid slots remain unresolved.
The proposed 68-byte droid layout in [Captive Game Data](Captive-Game-Data.md)
must not be applied to these regions.

The constructor at `CS:49C8` clears that same save buffer, then initializes
four records at `DS:8DC7`, `8ED5`, `8FE3`, and `90F1`. Its helper at `CS:4B42`
alternates between two DGROUP-relative template pointers (`DS:9AF6` and
`DS:9B0C`) and initializes ten four-byte
entries beginning at record offset `+0x96`; each entry is passed through the
same slot helper. It also writes fixed values at `+0x36..+0x38`. This confirms
that the records contain initialized per-droid state before a save exists, but
does not identify the ten entries as a particular equipment format or assign
meaning to the nearby fields. The template contents remain local and are not
copied into this repository. A native roster adapter still needs a verified
mapping for names, HP, energy, skills, body state, and inventory.

The component-operation handler beginning at `CS:8356` reaches a successful
state transition at `CS:83A2`, which writes `2` to `+0x32` and clears both word
pairs `+0x26/+0x28` and `+0x2A/+0x2C`. `CS:8356` itself is not the write site.
Separate routines update the `+0x2A/+0x2C` pair, but the available trace does
not connect either pair to a user-facing stat label. Keep these as raw field
relationships until a live status display or a matched runtime change
identifies their meaning.

F7 opened the original ten-slot save screen. After moving the guest pointer to
a slot and clicking, a second isolated local copy of the game directory gained
`CAPTIVE6.SAV` (15,090 bytes). A follow-up moved the droid to `(23,19)` and
sent F6 plus the slot click, but the live map stayed at `(23,19)`; restore was
not verified. The game files in the user's data directory were not modified or
sent elsewhere. The native DOSBox-free campaign path remains incomplete.

A fresh private-copy probe used the original CAPTIVE.BAT startup and delivered
F7 (`XT scan 0x41`) through CAPPO's IRQ1 path. The ten-slot save menu appeared
in the resulting VGA dump. Relative DOSBox integration motion left the live
pointer words at `CS:001C/001E=(160,100)`; a host click at slot-1 coordinates
`(70,74)` followed by eight guest timer ticks and an Enter scan did not select
a slot or create a save file. This reproduces the menu-open step, but the
private-copy input path still does not verify slot writing. The temporary copy,
dump, and rendered screenshot were removed; the supplied game directory was
not mounted or changed in this probe.

The route verifier has an opt-in `CAPPO_TRACE_GM_EXEC=1` diagnostic. It arms
a breakpoint at the verified EXEC caller, defaulting to relocated
`CS:0824:CA36`. Set `CAPPO_GM_EXEC_OFFSET` to change the offset and
`CAPPO_GM_EXEC_CS` to set the segment; the latter accepts comma-separated
segments for one multi-address probe. The diagnostic also supports the earlier
candidate wrapper entry `CS:0824:09BC`. The older candidate caller
`CS:0824:C636` and wrapper entry
did not fire in earlier point-1 runs, including runs where `DS:1663` decoded
as a populated map. Those negative results initially led to
the incorrect conclusion that GM.EXE was not executed. A separate direct
breakpoint at `CS:0824:0E16` subsequently proved the DOS `INT 21h/AH=4B00`
instruction at `CS:0824:0E14` did run and returned with CF clear. Static
disassembly identifies the active setup as `CS:C9D9` and the wrapper call as
`CS:CA36`; these reached the DOS EXEC wrapper with `DS:DX=1663:0008` naming
`GM.EXE`. The `DS:1663` runtime map still does not pass the strict
`DS:0E3F` handoff gate. Earlier candidate routines at `0x6507` and `0x656C`,
through helper `0x54FD`, remain separate paths whose relation to this EXEC
route is unknown. The child generation parameters and resulting mission state
have not yet been authenticated. The default `CA36` breakpoint was exercised
in a fresh read-only route after this correction. It fired with
`CS:IP=0824:CA36`, `DS=1663`, and caller values `AX=0000`, `BX=0002`,
`CX=0000`, `DX=0000`; the route then completed its observation window and
still failed the strict dungeon handoff check. Treat those register values as
the observed wrapper inputs, not as decoded GM generation parameters.
The local GM.EXE MZ header has entry `CS:IP=027B:000E` and requires at
least `0x773` extra paragraphs. Based on the free MCBs visible at `CA36`, a
read-only follow-up armed entry breakpoints for all candidate starts
`44C0,4E85,584A,620F,6BD4,7599,7F5E,8923:000E`. None fired, despite the
successful EXEC return. The predicted allocation segments therefore do not
identify the child's actual entry address; DOS's child-load placement and
startup path remain unresolved.
To retain a hit snapshot for local analysis, set
`CAPPO_PRESERVE_GM_EXEC_SNAPSHOT` to an absolute path outside the repository.

For paired segment checks, `CAPPO_PRESERVE_ORBIT_DUMP` preserves the first
phase-6 checkpoint, `CAPPO_PRESERVE_SELECTED_MARKER_DUMP` preserves the live
pre-LAND marker/status frame, and `CAPPO_PRESERVE_RUNTIME_DUMP` preserves the
final dump; all require absolute destinations outside the repository. A fresh pair showed
that `DS:1663:7CB3` changed from all zeroes at orbit to a populated 64×32 map
after the projected point-1 LAND action, with player `(23,18)`. The documented
GM DGROUP `DS:0E3F` failed the structural map check in both snapshots. Its
candidate words `8CFD/9320/5E86/92EC/92E0` were unchanged (`0/2/B10A/0400/FFC0`),
so this apparent map-screen transition still does not authenticate GM.EXE or
its parameters. The paired dumps were kept under `/tmp` for this comparison
and removed afterward.

A fresh local route to point-table entry 43 also reached original navigation
phase 6, after 2,400 timer ticks. Its final state kept marker metadata
`FFFF/FFFF`, discovery mask `1`, and no landing request, so this alternate
route does not currently provide a landing or GM handoff. During that run the
verifier's first 10,000-tick attempt exceeded its own 60-second `WAIT`
acknowledgement deadline even though the DOSBox-X Expect session was still
advancing VRT frames. The shell deadline now exceeds Expect's 120-second
per-observation timeout and reports if the harness exits first. A retry
completed and authenticated phase 6 at tick 2,400; it still withheld keypad 9
because CAPPO had not selected a landing marker. All local original data and
runtime dumps remained outside the repository.

A fresh Mission 0001 point-1 run zoomed the original orbit view through seven
CAPPO keypad-3 scans to map scale 0. The captured framebuffer visibly contains
the white point inside the orbit ring, while CAPPO's status panel still reads
`SWAN NOW IN ORBIT`. Its live state remains phase 6 with action 0,
`point_metadata=(0xFFFF,0xFFFF)`, `landing_request=(0,0)`, and no reveal. At
that earlier checkpoint CAPPO had not yet selected the visible point, so the
verifier correctly withheld keypad 9. A follow-up mouse-movement probe stopped
after the fourth zoom scan without a changed complete runtime dump, so it
provides no evidence about mouse selection. A subsequent original pan sequence
selects point 1 and confirms `LAND-LEV0` below. The private memory capture and
rendered image were kept under `/tmp`; the original game data remained local.

A later live probe used `CAPPO_PROBE_ORBIT_SCANS_BATCH=1` to batch original
keyboard input and avoid waiting on an unchanged dump after each zoom key.
After seven keypad-3 scans reached scale 0,
four `(0x4B,0x48)` pan pairs and a final `(0x4D,0x48)` pair put CAPPO's map
cursor at `(596,4684)`. The runtime resolved point 1 with
`point_metadata=(1,0)` and `landing_request=(0,0)`. Its point-table record is
`(-512,-4608)` with marker offset `(10,4)`; the local DDEF projection checker
reports residual `(6,2)` at that cursor. Neighboring coordinates
`(592,4684)`, `(592,4688)`, and `(596,4688)` also pass DDEF. This confirms a
selectable Mission 0001 marker through CAPPO's original input path; the earlier
unzoomed-orbit sweep only described its starting cursor.

The verifier then sent the original keypad-9 LAND input. CAPPO saved request
`(1,0)`, entered action state 3, and switched its active handlers to
`7D34/6D4A/7D04`. Its framebuffer showed a first-person interior view, but did
not exactly match the captured landed reference. The active `DS:1663` map had
player `(23,18)` facing 2; `captive_map_dump --dungeon-handoff` still rejected
the checkpoint because `DGROUP:0E3F` lacked an initialized GM map/player
handoff. After 1,920 original timer ticks and four direction scans, action
state remained 3 and the strict GM gate still failed. The capture therefore
proves marker selection and a visible CAPPO LAND response, not a finished
dungeon handoff or playable native level. All memory snapshots, rendered
frames, and the temporary unpacked module stayed under `/tmp` and were removed;
the original game data remained local.

A fresh repeat used a private copy of `/Users/bosse/.opencaptive/captivedebug/captive`
and the new `CAPPO_PRESERVE_SELECTED_MARKER_DUMP` checkpoint. At the same live
pre-LAND state, CAPPO reported `point_metadata=(1,0)` and the rendered VGA panel
read `008W-072N`, `PLANET BUTRE`, `LAND-LEV0`. This is direct evidence that the
scale-0 point-1 selection is the original level-0 landing target. The original
keypad-9 input then changed `landing_request` from `(0,0)` to `(1,0)` and action
state from 0 to 1; this run deliberately sampled immediately, with no extra
timer ticks, so it does not claim that the landing completed. Earlier 1,920- and
10,000-tick captures still ended at action state 3 without a valid `DS:0E3F`
handoff. A later direct breakpoint established a successful GM.EXE execution
return; see the corrected EXEC trace below. The source copy, memory dumps and rendered frames were
removed after analysis.

The first attempt at this repeat exited at a stale 30-second per-scan dump
deadline while its DOSBox-X Expect session was still processing original input.
`wait_for_changed_dump` now allows 150 seconds, exceeding Expect's 120-second
VRT observation timeout. The repeat then completed the original route, phase-6
orbit, scale-0 zoom/pan, and pre-LAND checkpoint; its result was verified from
the captured CAPPO state rather than from the timeout attempt.

A follow-up on a fresh private copy traced the accepted LAND action at the
original `CS:0824:E240` continuation. With CAPPO point-table index 1 selected
at scale 0, the live state resolved marker `(1,0)` at cursor `(592,4684)` with
DDEF residual `(2,2)`; the pre-LAND status remained `PLANET BUTRE`,
`LAND-LEV0`. Keypad 9 changed the saved request to `(1,0)` and action state
`0→1→3`. The `E240` breakpoint was reached with `DS=1663`, confirming the
landing routine restores the active navigation segment and selected point.
After 1,920 original timer ticks, action state was still 3, its dispatch words
had moved to the first-person handlers, and the active `DS:1663` map was
present, but GM's `DS:0E3F` map/player handoff gate still failed. This narrows
the gap to the continuation after `E240`; it does not prove a completed
landing, a GM.EXE launch, or native dungeon parity. The opt-in
`CAPPO_TRACE_LANDING_TRANSITION` / `CAPPO_LANDING_TRANSITION_OFFSET` probe can
preserve the breakpoint snapshot outside the repository. The trace used only
the temporary local game-data copy; no original media or data was added to git
or sent externally.

A repeat on 2026-12-08 captured the paused register set immediately at
`CS:0824:E240`: `DS=1663`, `SS:SP=2B2F:01FC`, `BP=2`, `AX=2`, `BX=0`,
`CX=FFFF`, `DX=00B0`, `SI=C7D6`, `DI=91FF`, and `EFLAGS=7246`. The word at
the stack top was `0x42E8`, matching the previously mapped return path through
`CS:42E5`.
The route still ended in action state 3 with no authenticated `DS:0E3F`
handoff. This records the live call context at the E240 breakpoint, without
establishing that CAPPO completed its later state-4 transition.

A targeted repeat moved the breakpoint to `CS:0824:E2A7`, the `RET` on
E240's valid-marker branch. After the same live scale-0 point-1 selection,
CAPPO reached E2A7 with `DS=1663`; the register log at the return site was
`BP=0, AX=0, BX=0, CX=0, DX=0, SI=C7D6, DI=91FF`. The marker request remained
`(1,0)`, and action state was still 3 after 480 further original timer ticks;
the GM handoff gate still failed. This proves E240's valid branch returns, so
the remaining transition lies in the caller's continuation or later event
handling, rather than a failure to execute E240's return path.

A repeat on 2026-12-08 preserved the exact 1 MiB E2A7 breakpoint memory image
outside the repository. Although the code breakpoint was reached, inspecting
that image with the normal DOS linear-memory decoder produced an empty
`DS=1663` map and zero player coordinates; the low-memory GM words were also
`0080,0000,0000,0000`, not a validated EXEC record. The saved breakpoint image
is therefore not a usable post-LAND dungeon checkpoint. The verifier resumed
the guest after recording the hit, so its later ordinary runtime dump and the
paused breakpoint image must be treated as different observations. This
repeat confirms only that E2A7 was reached; it does not add evidence for a GM
handoff or for the state after E240 returns. The dump remains local at
`/tmp/opencaptive-land-hit.bin` and was never added to the repository.

A paired control-flow probe initially armed `CD70` before keypad 9. Its
preserved snapshot shows action state 0 and `landing_request=(0,0)`, so it
captured an ordinary callback before the landing input; that breakpoint was
consumed before the action began. Its stack return word is `0x42E8`, matching
the call from `CS:42E5` into `CS:44C4`. The unpacked module's static immediate
at `44C4` names `DS=0E3F`, but a fresh post-LAND breakpoint at `CS:0824:44CC`
showed `DS=1663` and `AX=CD70` after the dispatcher loaded the live indirect
target. The paired 1 MiB runtime snapshot contains the patched instruction
`mov ax,0x1663` at `CS:44C4`, and `DS:1663:8D5B=CD70`; the `DS:0E3F:8D5B=7FFE`
word is not the active target. A breakpoint at `CS:0824:7FFE` was armed during
the same route and was not reached. This corrects the earlier inference that
the dispatcher used the GM DGROUP callback. The `CD70` breakpoint captured
before keypad 9 still cannot be used to claim that the post-LAND action runs
through that callback.
The route verifier now arms the selected continuation only after keypad 9 is
confirmed in CAPPO's live state. In a fresh post-acceptance run, a breakpoint
at `CD70` was reached during the LAND observation; in a separate matched run,
a breakpoint at `CD90` was not reached during 480 original timer ticks. Both
runs ended with action state 3, first-person handler words installed, and no
valid GM map at `DS:0E3F`. Static `CD70` code still shows its state-2 branch
entering `E240` and its later state-3 branch at `CD90` setting state 4. The
live evidence narrows the path to the interval after the post-LAND `CD70`
callback but does not authenticate the next landing step or GM handoff.

A read-only follow-up on 2026-12-09 stopped at `CS:0824:42E8` after the outer
callback dispatch returned, with action state 3, `AX=1`, and carry set. The next
caller instruction is a call to `CS:53C9`; no conditional branch in the caller
uses the callback's return flags at that point. This confirms return to the
outer update loop but does not explain the missing transition to state 4. In
later post-LAND checkpoints, the live callback word at `DS:1663:8D5B` is
`44CE`, while action state remains 3. The next runtime trace must locate the
write that changes the active callback from `CD70` to `44CE` and determine why
state 4 is skipped. All snapshots were kept outside the repository and removed
after local analysis.

A follow-up installed DOSBox-X's `BPM` memory watch on `DS:1663:8D5B` before the
read-only orbit/LAND route. The watch setup was acknowledged, and periodic
observations showed the callback as `CD70` before LAND and `44CE` after the
action advanced to 3, but the verifier emitted no memory-breakpoint or writer
register record. Therefore this probe confirms the callback transition but
does not identify the instruction that wrote it; either the watch did not
observe that write or the transition occurred outside its observed interval.
The writer and the reason state 4 is skipped remain unresolved.

A read-only repeat with the DDEF projection enabled now reproduced the watched
transition on the actual point-1 route: the original CAPPO run selected
point-table index 1 at scale 0, accepted keypad 9, and changed the action
`0→1→3` while the sampled callback changed `CD70→44CE`. DOSBox-X acknowledged
the `1663:8D5B` watch, but the complete 1,920-tick post-LAND observation still
contained no memory-breakpoint or writer-register record. The original data
directory was mounted read-only. This confirms the transition under the
intended route and leaves the writer unknown; the prior sweep without DDEF
projection did not reach LAND and is not writer evidence.

Static disassembly of authenticated `CAPPO.EXE` clarifies the control-flow
boundary: the indirect dispatcher at `CS:44C4` jumps straight to the live word
at `DS:8D5B`, and the unpacked entry at `CS:44CE` begins a separate handler
(`CALL 478C`, then first-person status/render updates). `CS:CD70` is a distinct
per-frame route callback; it calls `E1ED`, `DF98`, and `E386` before checking
LAND states 2 and 3. Thus, once the live callback is `44CE`, `CD70` and its
`CD90` state-4 branch are not on the active indirect-dispatch path. The probes
establish that this handler switch coincides with action state 3, but do not
establish what performs the switch or how the original game returns from this
first-person view into a valid GM dungeon handoff.

The authenticated body of `CS:478C` shows that `44CE` is an active map/gameplay
handler, not just a renderer: it clears `DS:92C2`, reads the current coordinates
from `DS:5E80/5E82`, resolves the current cell through `CS:2ABA` against
`DS:7CB3`, and dispatches on the cell's low seven bits. The branches include
cell codes `0x30`, `0x2E`, `0x2F`, `0x32`, `0x33`, and `0x35`, with associated
interaction and animation routines. The later per-frame calls from `44CE`
advance local timers and redraw/status work. This means CAPPO has populated an
active playable map state in its relocated `DS=1663` image after LAND, even
though that image does not satisfy the separate GM.EXE `DS=0E3F` handoff
signature. The map is still not proven byte-equivalent to a GM-generated level,
and the correct route from this CAPPO first-person state into the native
campaign, including roster and save data, remains open.

The inspected `478C` dispatch has no dedicated `0x44` iris branch; the raw
`0x44` code is instead known from the separate state-3 movement helper to be a
blocked step. Therefore the four corner controls shown in the first-person
frame are not yet mapped to this cell dispatcher. Their input handling must be
traced elsewhere before native clicks can be assigned hitboxes.

On 2026-12-08, a fresh read-only run repeated the authentic point-1 route. The
native CAPPO image and original VGA frame compared byte-identically; the route
reached phase 6 after 2,160 ticks, matched 42 DDEF marker projections at scale
0, and CAPPO accepted point-table index 1 at cursor `(592,4684)` with marker
`(1,0)`. Keypad 9 changed the original runtime dump and action state from 0 to
1, then 3. The post-LAND scans `4D,48,48` moved the active `DS=1663` map
position from `(23,18)` to `(22,18)`, `(22,19)`, then `(22,20)`; this confirms
only active-map input. The strict `DS=0E3F` GM handoff decoder still rejected
the dump. No dungeon movement was attempted under this gate. Every DOSBox run
mounted `/Users/bosse/.opencaptive/captivedebug/captive` read-only, and no game
data or media was added to git or sent externally.

A follow-up used the local DOS mouse TSR to test the official candidate iris
sequence after moving to the wall. Because the resident TSR changes DOS memory
allocation, CAPPO relocated to `CS=0x089D`, `DS=0x16DC` (the latter still
equals `CS+0x0E3F`); the active map was decoded with that runtime DS. The TSR
waited until the player reached `(23,20)` and a further forward scan remained
blocked, then delivered absolute INT 33h positions `(49,76)`, `(49,150)`,
`(161,76)`, `(161,150)` with a down/up pair at each. The final dump records
`timer_ticks=1802`, `sent_mask=0x0F`, `iris_sequence_steps=6`, and pointer
`(160,150)`. After the clicks, the active map still had one raw `0x44` cell,
the player remained `(23,20)`, and active `DS:9320` remained 2. The screenshot
still showed the closed wall. This proves the coordinate-bearing input
sequence ran after reaching the blocked view; it does not prove the button
hitboxes or sequence context were correct, and it did not open the door or
produce a GM handoff. The fixed `DS=0x0E3F` GM decoder is not applicable to this
TSR-relocated run; no conclusion here relies on that fixed-segment check. The
temporary dump, render and TSR binary were removed after local inspection.

The keyboard scan values in the earlier probes map to Captive's numeric keypad:
`4` and `6` sidestep, `8` moves forward, `2` moves backward, and `7`/`9` turn.
The post-LAND verifier now allows a separate `CAPPO_POST_LAND_SCAN_TICKS`
interval, so the 8-tick pacing needed by the orbit route is retained while
movement scans can be given longer to finish. A fresh route with 240 ticks per
post-LAND key edge reached the same callback state and confirmed `4D` moved
`(23,18)` to `(22,18)`, forward scans advanced to `(22,20)`, and further forward
movement was blocked. A second `4D` sidestepped to `(21,20)`, but the tested
forward scans did not reach `(21,22)`; `4B` returned to `(22,20)`. No scan
reached the target `(22,22)`, and the GM DGROUP handoff remained invalid. This
supports an obstacle or additional interaction in the path despite the longer
key cadence. The verifier's temporary output filesystem ran out of space
during this run, so no complete final memory snapshot was preserved. The
temporary data and dumps were local and were not committed or transmitted.

A corrected repeat on 2026-12-08 used the documented 2,400-tick transit and
the DDEF projection probe. CAPPO reached phase 6 after 2,160 ticks, selected
original point-table index 1 at logical cursor `(592,4684)`, and resolved
marker `(1,0)`. After keypad 9 and 960 additional original ticks, the action
remained at state 3. The active CAPPO map decoded at `DS:1663` with player
`(23,18)`, facing 2; its forward window included raw cell `0x44`. The strict
GM decoder still rejected `DS:0E3F`, whose handoff fields remained
uninitialized. Relative post-LAND mouse events were delivered at the live
dispatcher checkpoints but did not change the decoded position or handoff;
the test did not authenticate the absolute pointer position or a door hitbox.
An uninstrumented click aimed at approximately `(45,85)` in the captured
320×200 view also left action state 3 and the handoff unchanged. CAPPO had not
entered GM, so this is not a dungeon-door hitbox test.

An absolute-pointer TSR experiment is unsuitable as a parity confirmation in
its current form. Its scheduled click changed the holomap cursor during phase
6 before the projected point was selected, and loading the TSR relocated
CAPPO from the uninstrumented `DS:1663` / source bank `0824` layout to
`DS:16D0` / source bank `0891`. Do not interpret that altered route as normal
post-LAND behavior. The verifier's direct post-LAND mouse mode therefore
reports only delivered input and authenticated state changes; it does not arm
a breakpoint that would pause CAPPO before the state dump. The dungeon
handoff, movement through the door, and save/load path remain unresolved.

A read-only repeat on 2026-12-08 confirmed the selected-point route through
CAPPO orbit: the verifier mounted `/Users/bosse/.opencaptive/captivedebug/captive`
with DOSBox-X `mount -ro`, reached phase 6 after 2,160 original timer ticks,
and accepted the DDEF-projected marker `(1,0)` for point-table index 1 at
cursor `(592,4684)`. A host click at DOS mouse `(160,100)` was delivered to the
640x432 DOSBox-X window, but CAPPO's map cursor remained `(76,92)`; this center
click does not establish a working holomap hit target. Keypad 9 changed the
original action state `0→1→3`. After 1,920 additional original timer ticks,
state 3 persisted. The active `DS=0x1663` frame callback had changed to `44CE`
and its map setup held player `(23,18)` versus target `(22,22)`, while the
strict GM `DS=0x0E3F` handoff check still failed. This reproduces the blocked
post-LAND continuation with the original data drive mounted read-only; it does
not authenticate a completed landing or dungeon entry. A separate read-only
startup probe confirmed that DOSBox-X accepts the route harness's `BPM`
memory-watch command, so the earlier cursor-watch startup failure was not a
general lack of debugger support.

A follow-up input-path probe scheduled four absolute INT 33h pointer clicks at
the four visible iris-door corner controls after the LAND action reached state
3. The TSR recorded all four down/up pairs (`iris_sequence_steps=6`, final
pointer `(160,150)`, buttons released), but the rendered 320×200 frame remained
at the same wall and the runtime layout was changed by the diagnostic TSR, so
the strict GM handoff decoder could not be used in that run. This confirms
delivery to the DOS mouse API, not a successful game door interaction. The
walkthrough's first-door code is top-left, bottom-left, top-right, bottom-right;
the official door reference describes iris doors as four-corner combinations.
Neither the documented code nor this diagnostic sequence has yet produced an
authenticated door opening.

A read-only repeat after the managed emulator bridge began forcing
`CAPPO_DOSBOX_READ_ONLY=1` reached phase 6, projected the authentic
point-table[1] marker `(1,0)` through DDEF, and sent the original keypad-9 LAND
input. CAPPO entered action state 1 then 3; after 1,920 original timer ticks
the active map remained at player `(23,18)` versus target `(22,22)`, callback
`44CE`, with the strict `DS=0x0E3F` handoff fields still uninitialized. This
confirms the managed session's read-only route reproduces the unresolved
landing boundary without writing to the local game install; it does not
authenticate a dungeon entry.

A fresh read-only trace on 2026-12-08 repeated the same route and armed the
relocated CAPPO GM-call breakpoint at `CS:0824:C636` plus the DOS
`BPINT 21 4B` diagnostic before LAND. The DDEF-projected point-table entry 1
at cursor `(592,4684)` resolved to `(1,0)`, and keypad 9 changed the active
navigation action from 0 to 1 to 3. After the action settled, CAPPO's active
`DS=0x1663` frame callback was `0x44CE`, and its runtime position fields
changed as dungeon ticks ran. The strict GM decoder still rejected
`DS=0x0E3F`: `DS:9320` remained 2, the documented `0x20` entry/player
checkpoint was absent, and the post-LAND keypad-9 scan did not change those
fields. Neither `CS:C636` nor the interrupt-breakpoint diagnostic reported a
hit. At that point this was incorrectly taken to mean that GM had not been
executed.

A direct code-breakpoint repeat corrected that conclusion. At
`CS:0824:0E14`, CAPPO executes `INT 21h` with `AX=4B00`, `DS=1663`, `DX=0008`
(the NUL-terminated string `GM.EXE`), and `ES:BX=1663:0000`. The breakpoint at
`CS:0824:0E16` is the instruction immediately after the interrupt. At that
return point DOSBox-X reported `EFLAGS=7202`, whose carry bit is clear, so DOS
reported a successful load-and-execute call. The `BPINT 21 4B` diagnostic did
not report the interrupt even though the direct code breakpoint proves it
ran; do not use that diagnostic's negative result as evidence that EXEC did
not occur. The `DS:1663:0000` DOS EXEC parameter block was zeroed in the captured
state. Separately, CAPPO wrote a custom record at physical `0000:04F0`; GM.EXE's
unpacked entry code directly reads the four words at `0000:04F4..04FA` into
AX/BX/CX/DX, independently of DOS parameter passing. The captured words were
`0000,0000,0002,0000`. GM masks CX into its mode word and tests bit 1, so this
input selects GM's alternate map generator at offset `0x684`; it seeds and places
special cells before returning to the output translator. A read-only DOSBox-X
post-EXEC capture confirmed the child returned successfully and copied the
translated map to runtime segment `0x1663:0x7CB3`. Its cell counts were 1,736
`0x1E`, 109 `0x26`, 41 `0x2C`, 40 `0x28`, 27 `0x20`, and 95 other/nonzero or
empty cells. CAPPO remained at phase 6/action 3 with `LANDING SUCCESSFUL`; a
post-LAND Enter scan did not leave that state. This proves map output, not a
playable campaign handoff. Native `captive_gm_generate()` now dispatches the
alternate path. For the captured `0/0/2/0` input its work buffers and translated
map have been compared byte-for-byte with authentic GM.EXE at the alternate-path
checkpoints and after translation. The runtime DGROUP was `0x1663`, so the
separately verified fixed `0x0E3F` analysis segment cannot be assumed for DOSBox-X
captures. The
DOS success return establishes that GM.EXE was accepted and executed, but
the captured parent state still does not pass the strict
`DS=0x0E3F` handoff gate or authenticate playable dungeon entry. The EXEC call
uses the zeroed parameter block at `ES:BX=1663:0000`; GM independently reads
the custom values at physical `0000:04F4..04FA`. All emulator runs mounted
`/Users/bosse/.opencaptive/captivedebug/captive` read-only.
Diagnostic memory dumps were kept under `/tmp` for this analysis and then
removed; no game data was added to the repository or transmitted.

A separate read-only repeat armed a breakpoint at the statically identified
`CS:CD90` continuation, which changes CAPPO's LAND action from 3 to 4 and
computes the next vector. After a valid DDEF-projected marker `(1,0)`, keypad 9
again advanced the action `0→1→3`; the original timer then ran for 10,000
additional ticks. The `CD90` breakpoint was armed but never reached, action 3
and callback `44CE` persisted, and `DS:9320` remained 2. This rules out a
merely slow transition through that branch for the tested Mission 0001 route.
It narrows the missing dungeon handoff state to an earlier post-LAND path or
one of its required events; it does not authenticate a playable GM dungeon.

An additional read-only guest-timer probe scheduled the four absolute INT 33h
corner clicks at timer ticks 1990, 1995, 2000 and 2005, with releases five
ticks later. The final dump reported `timer_ticks=2051`, `sent_mask=0x0F` and
pointer `(136,145)`. After the acknowledged post-LAND scans, the active map
still showed player `(22,20)` with raw `0x44` directly ahead, action state 3,
and no authenticated GM handoff. This confirms the TSR emitted its scheduled
events, not that CAPPO accepted them as clicks on the door controls. A separate
desktop-click attempt is inconclusive: a subsequent normal-mode capture showed
the macOS login screen in front of the DOSBox-X window, so the helper's
successful return does not prove that the window received the clicks.


A read-only repeat on 2026-12-08 exercised the post-LAND keypad probe after
point-table[1] was selected through its DDEF projection. This exposed that the
probe had sent post-LAND hex values through the debugger FIFO as text rather
than through the AT keyboard controller. It now uses the same raw scan
make/break command as the verified movement route, waits for the harness's
explicit scan-batch acknowledgement, and only then compares complete memory
dumps. The earlier post-LAND scan results are not evidence of keypad input.
The corrected read-only repeat reached phase 6 and accepted LAND (action
`0→1→3`, callback `44CE`, player `(23,18)`). After 960 original timer ticks,
the action remained at 3. The probe then delivered each post-LAND make/break
through the AT keyboard controller, required a fresh per-scan batch
acknowledgement, and compared the resulting complete memory dump. Scans
`4D,48,48` moved CAPPO's active `DS=1663` player, decoded from `DS:5E80/5E82`,
through `(23,18)→(22,18)→(22,19)→(22,20)`. A fresh per-scan raw-map window
showed `0x44` at `(22,21)` directly ahead and `0x20` at `(22,22)` beyond it;
the next `0x48` left the player at `(22,20)`. A `4D` sidestep moved to
`(21,20)`, and another `48` left that position unchanged. The concurrently
reported `position_5E95` word changes, but is not the player x/y field and
cannot support the previously recorded `(23,20)`/`(21,21)` coordinates; those
claims are withdrawn. This confirms a blocker in CAPPO's active post-LAND map,
but it does not authenticate the map as GM output or prove a dungeon handoff.
The target `(22,22)` was not reached, and the GM handoff gate at `DS=0E3F`
still failed. The local Captive data drive was mounted read-only and the
verifier removed its temporary artifacts.

A separate read-only point-1 capture after 960 original post-LAND timer ticks
again reached action state 3 with player `(23,18)` in active `DS=0x1663` and GM
inputs `0/0/2/0`. The eight six-byte records at `DS:0x5EB7..0x5EE6` each
contained `0xFFFF` words; the following six-byte slot was zeroed. The active
map contained sixteen `0x9E` markers, but no authenticated runtime structure
connected those cells to GM's spawn instances. The native code therefore does
not attach the spawn instances' distinct HP values to those coordinates. This
capture still failed the strict `DS=0x0E3F` handoff gate; it does not prove that
no other CAPPO actor table exists.

A read-only follow-up rendered the original CAPPO frame after acknowledged
scans `4D,48,48`, which moved the active-map player to `(22,20)` facing the
first-base iris door. The screenshot shows four corner controls on the door;
the official start guide gives the combination as top-left, bottom-left,
top-right, bottom-right. Host clicks at the visually estimated button centers
were sent in that order, but the final frame and active map did not change.
With `CAPPO_TRACE_MOUSE_DISPATCH=1`, the verifier armed the `CS:DC42`
breakpoint but recorded no guest-dispatch hit. The displayed coordinates are
therefore only candidates, and this run does not establish that CAPPO received
the clicks or that the combination was rejected. The host-click diagnostic now
distinguishes issuing a desktop click from observing it in CAPPO's dispatcher.

A follow-up corrected the host-click helper: it now activates DOSBox-X through
AppKit and checks that its process is the foreground application before
clicking. On the first repeat, macOS did not make DOSBox-X frontmost, so the
helper stopped before issuing even the first corner click. The run is not
evidence about CAPPO's iris controls; repeat it only when the game window can
own the desktop input. This avoids treating coordinates sent to an unrelated
front window as game input.
The saved runtime dump and rendered frame stayed under `/private/tmp`; neither
was added to the repository.


A corrected read-only F1-panel probe selected component 1 at `DS:8DC7`. A guest-timer TSR requested DOS INT 33h position `(71,73)`; function 3 read back `(70,73)` with button 1 held. This is DOS mouse-driver state only. The probe runs with DOSBox-X's debugger active and advances frames through `VRT`; the matching DOSBox-X source says mouse cursor motion is ignored in that mode, so these coordinates do not prove CAPPO's hit test received the position. A breakpoint at `CS:0897:84C1` captured `AX=BX=CX=DX=0`, `SI=5EA7`, `DI=8E29`, with `DS:92CE` and `DS:8E29` zero. A follow-up advanced 64 VRT frames and confirmed both TSR button edges (`sent_mask=0x0C`, buttons `0`); the event words remained zero in the observed snapshots. This confirms delivery to the DOS mouse API, not a hit on the component rectangle, the brain socket, or droid activation. The earlier debugger-driven pointer attempt, which returned the wrong coordinates, is discarded. The source data remained mounted read-only and the diagnostic dump stayed under `/tmp`.

A fresh read-only point-1 run moved to `(22,20)` before sending F1, selected
component 1, then ran a delayed INT 33h click at `(71,73)`. Function 3 read
back `(70,73)` and the TSR recorded both button edges (`sent_mask=0x0C`), but
the breakpoint at `CS:0897:81F9` was not reached and `DS:92CE/92CF` remained
zero. This establishes that the probe placed and clicked the DOS mouse after
the panel was selected; because the route still used debugger-mode `VRT`, it
does not establish that CAPPO received a physical mouse event. The original
data was mounted read-only and the memory dump stayed under `/tmp`.

A temporary DOSBox-X profile with `mouse emulation=unlocked` also failed to
authenticate the click path. After the post-scan breakpoint at `CS:8196` was
armed, both attempted button-downs reached it with `CX=0x8881`, `DX=0x0164`;
the selected event remained zero. Relative mouse deltas in this debugger
session therefore did not deliver the requested panel coordinates to the
observed CAPPO hit test. This remains a tooling limitation, not evidence that
the component or activation path is absent. The temporary profile and runtime
dump stayed under `/tmp`; original game data remained read-only.

### Native dungeon cursor keys

The live CAPPO input bridge maps Left and Right to the same original
scans as keypad 4 and 6. Native dungeon input now follows that mapping,
so these keys strafe while keypad 7 and 9 turn. The SDL flow check
verifies the rightward step without changing the facing direction,
then saves and reloads the position.

### Returning to the landing cell

The native LAND handoff starts the party on GM's source-`0x13` marker,
translated to `0x2E`. Ordinary movement blocks entry to this raw code,
including the initial landing marker, as in CAPPO's step classifier. The
LAND handoff can still place the party there. The original departure
interaction and runtime changes to the marker still need verification.

When leaving a GM cell, native movement restores the cell's original high
bit from its raw code. This preserves an existing cell marker while the
party moves through a marked, traversable cell. The party position remains
the authoritative location for saving and loading.

Iris corner clicks are restricted to the projected door rectangle. Clicks
elsewhere in the viewport cannot advance the door sequence.
Locked iris stages occlude the first-person view like closed doors. Opening
the iris exposes the cells behind it.

### Additional native landing routes

The E240/C9D9 handoff calculation now applies to every accepted Mission 0001
surface. LAND stages the generated map and validates its landing marker and
entity records before changing the game state. The first-base iris remains
strictly checked. Other maps need not contain that iris to be entered.

`--captive-route-index-check N` drives the native cursor, flight, LAND and a
movement step using diagnostic probes. Local runs passed for points 43, 108,
124 and 136. Their runtime behavior has not been compared with CAPPO.
Point 108 contains a marked GM wall surface with an entity. The importer now
preserves that surface as a wall while retaining the entity and its position
through save/load. Rendering of such placements remains unverified.

The current route audit loads and saves routes 60 and 128 with multiple-instance
groups represented through the native runtime schedule. Route 140 lands and
saves without an immediate passage. Routes 68 and 88 also land and save
without an immediate passage. Route 136 permits a first step into a dead end
and supports explicit recovery to orbit. These results establish native
landing and save behavior, not original-runtime parity or onward campaign
progression for those routes.

Run `CAPTIVE_EXHAUSTIVE_ROUTES=1 tools/verify_captive_routes.sh DATA_DIR BUILD_DIR`
to audit all 150 Mission 0001 point-table entries. The script checks marked
routes separately and verifies that unmarked routes cannot be selected.

The native probe animation leaves the holomap view unchanged and publishes
the discovery bit on completion. Route browsing can separately focus a
discovered marker using offsets reachable by the four-pixel pan controls.
The route diagnostic checks that focus path against local Mission 0001 markers.

Press P on the holomap to select a carried probe. Tab cycles through probes
by droid and inventory slot, and the hint identifies the current selection.
In the native inventory, select a carried probe and press H, click the
Holomap command, or drag the probe onto that command. Dropping elsewhere
leaves the probe in inventory. The command uses the native panel layout.
Click the map to deploy the selected probe, or press Space to deploy at the
fixed cursor. The SDL flow check exercises keyboard deployment after a failed
mouse attempt. Selection can be cancelled with
Escape, P, or a right click.
Cancellation leaves the inventory and discovery mask unchanged. Escape returns
to the menu after selection has been cancelled.

### Pause display

Opening the native pause menu captures the last presented game frame. The
menu draws over that fixed background until resumed. The SDL flow check
compares consecutive paused frames and verifies that resuming retains the
dungeon position.

### Quick-save error handling

F5 exports an optional cross-save only after the native save succeeds.
F5, F6 and F9 ignore key repeats. A thumbnail failure leaves the native save
available, and a failed load preserves the current game state.

Native dungeon quick-save and quick-load show a brief on-screen confirmation
or error. The SDL flow check verifies the successful save and load notices.

The navigation unit test sweeps all 65,536 seed words with synthetic
displacements and checks that each of the ten marker types occurs once.
This verifies generator termination and inventory invariants across the seed
domain. Original-runtime parity for other seeds remains unverified.

Native saves create their temporary files exclusively beside the destination.
Occupied temporary names are skipped, so a concurrent writer's temporary
file is never truncated. The final replacement remains atomic where supported
by the filesystem. Concurrent completed saves still use last-writer-wins behavior.

### Setup-target save verification

The first-base route check saves at the setup waypoint before advancing.
It compares the restored route identity, setup and return coordinates, and
navigation snapshot, then checks that the saved state produces the same
next generated map and party position as the original state. The remaining
movement checks reload the original checkpoint. This verifies the native
handoff across serialization and does not establish original campaign
dispatch parity.

### Isolated landing movement oracle

Run `tools/verify_captive_isolated_oracle.py GAME DATA GM_EXE CAPPO_EXE STEP_HELPER`
with local paths and the Python Unicorn package installed. The checker obtains
the handoff parameters from the native route diagnostic and compares the
static movement graph against local GM and CAPPO execution. It writes no
game files or memory dumps.

For the four isolated or dead-end routes, the local comparison matched
8,000 in-bounds steps per route and the reachable sets agreed. The setup
waypoint was outside each static reachable set. Runtime events, dialog
choices and subsequent campaign transitions remain outside this comparison.

The forward landing audit distinguishes a live interior that remains sealed
after a successful bounded wait from a failed walking or placement check.
It still exits unsuccessfully when no interior walk was verified. For
example, seed 0 routes 68, 108 and 136 remain sealed during the 4,096-tick
probe. Their saved pause exits were verified locally. This recovery does not
establish that those generated interiors are traversable.

Run `python3 tools/verify_captive_local_flow.py LOCAL_DATA BUILD --forward-landings`
to require live setup, continuous interior movement and per-step saves on
every marked route for seeds 0, 1, 2 and 7. The separate
`--strict-landings` option additionally requires natural reentry and return
walks. Use repeated `--forward-seed N` options with `--forward-landings` to
select other seeds. Both checks fail when evidence is missing. When a live interior path
remains blocked after waiting, subsequent waypoint attempts now avoid that
cell. Seed 1 route 44 can complete its live interior walk and step saves
through a different approach.

A local forward audit of seeds 1, 2 and 7 checked all 450 Mission 0001
routes. All 30 routes with landing markers passed live setup, continuous
interior movement and per-step save/load checks. Two interiors opened after
a bounded wait. The other 420 routes had no landing marker. This audit did
not establish natural reentry or cover other missions.

A further forward sweep of seeds 8 through 15 found eight sealed starts and
two interrupted approaches. The interior audit now remembers the cell that
became marked during a movement cooldown, so subsequent waypoint attempts
avoid that approach. Seed 9 routes 17 and 136 passed live interior movement
and per-step save/load after this change. The sealed starts remain unresolved.

The audit now searches for alternate paths around interrupted cells instead
of rejecting a destination when its shortest path crosses one. A small
native fixture checks the detour. The repeated seeds 8 through 15 sweep
verified 72 continuous interiors with per-step saves. Eight starts remained
sealed and 1,120 routes had no landing marker. Natural reentry is still a
separate unverified requirement.

### Native dungeon controls

W/S and Up/Down move forward and backward. Left/Right and Q/E
sidestep. A/D and keypad 7/9 turn. Keypad 8/2 move forward and backward,
and keypad 4/6 sidestep. Use F or Enter to interact, H for the controls
screen, and F5/F9 for save/load. The Captive help screen now lists the
native movement bindings.

### Input after loading

A successful load clears native mouse repeat state, keyboard repeat timers and
the previous runtime pause notice. A direction held across the load must be
released before automatic keyboard repetition resumes. The SDL flow check
seeds stale repeat and pause state before loading and checks that it is cleared.

### Iris and landing recovery

The immediate-passage check now considers an indexed locked iris when its
verified sequence opens a cell that the normal movement gate permits.
The check restores the original cell after probing. An unindexed iris or
a cell that remains blocked does not qualify as a passage.

### Passage changes during a runtime tick

The native tick applies the CAPPO 9853 passage change to the staged map.
Later groups in the same scan see the changed cell. A failed scan leaves
the live map unchanged. Saves preserve the GM inputs and accept the
corresponding passage change on reload. The redraw and sound effects
associated with this event remain unverified.

### Flight cadence in saves

Flight checkpoints with a prepared transit schedule now require a delay
between 1 and 10. Native transit initialization sets it to 1 and the
adaptive update resets it to 10 or decrements it. Invalid delays can hold
the adaptive cadence for thousands of updates. Save/load tests cover
rejection on write and on reading a damaged checkpoint.

### Movement on cells without GM provenance

An active native dungeon now applies the CAPPO cell-code movement gate even
when a cell has no GM provenance. This includes directional codes and live
markers. Legacy maps without an active runtime retain their previous behavior.
The movement tests cover both modes.

### Loading at the setup target

When a native dungeon checkpoint is loaded on the phase-one setup target,
presentation restoration attempts the same staged handoff used on movement.
A failed handoff retains the loaded state and can be retried with Enter.
The save/load test checks the target and resulting generated map on both
sides of a round trip.

The route verifier also exercises the actual presentation restoration at
the first-base setup target. It compares the resulting map, actor bindings
and encoded dungeon runtime against a directly staged handoff. The
diagnostic preserves the live navigation session while testing the copy.

Loaded setup handoffs validate the route against regenerated navigation
points before advancing. A mismatched route is cleared during presentation
restoration. The local first-base route check also supplies a mismatched
route and confirms that the dungeon phase remains unchanged.

### Save replacement durability

Save and thumbnail updates flush and sync their temporary file before
replacing the previous checkpoint. A flush or sync failure leaves the
previous file in place. Directory metadata durability across sudden power
loss remains dependent on the filesystem.

### Probe reveal projection

If the pending probe destination no longer matches the current navigation
layout, completion rebuilds the current map and retains the discovery without
applying the stale view. The native flow check exercises this recovery.

The native reveal clock now has a projection helper for CAPPO DCF7. It
uses the signed high words of the 16.16 coordinates, arithmetic shifts,
and wrapping map and style offsets. The local instruction comparison covers
1,400 cases, including signed boundaries and all supported shift counts.
Run `python3 tools/verify_captive_reveal_projection.py /path/to/CAPPO.EXE /path/to/test_captive_navigation`
with Unicorn installed. Supply the original executable locally.

The native map now draws the probe polyline using the local CAPPO style
table, DCF7 projection and DDC6 line plotting.
`tools/verify_captive_reveal_line.py` compares 505 line cases against CAPPO.
The animation uses the existing 74 ms navigation cadence. Its exact timing
against the original probe flow remains unverified. A save during flight
records the committed destination and resumes after the animation.

### Probe target selection

The native probe path now checks the CAPPO E2E4 target scan before consuming
an inventory item. The scan selects the first missing mask bit and searches
all 150 typed records. The final mask entry uses the reserved point. The
current native game supports ten marker types, so it leaves the probe in
inventory when only that final entry remains.

`tools/verify_captive_reveal_target.py` compares the scan against local CAPPO
instructions with synthetic marker records at every index. The test covers
3,171 cases, including missing targets and the reserved point. The native UI
retains the current view and sets the discovery bit when the animation ends.
The SDL flow check verifies launch, completion and a save/load during flight.

The discovery bit update is shared by the inventory and map paths. It accepts
only the next undiscovered marker and preserves unrelated mask bits. Run
`python3 tools/verify_captive_discovery.py LOCAL_CAPPO_EXE BUILD/test_captive_navigation`
to compare the update with local CAPPO E3C8 across all eleven-bit masks, with
and without an unrelated high bit. The check reads the original table in memory
and writes no game data. It does not establish how the player obtains a probe.

### Pending return interaction

When a valid north-edge interaction is recorded during a map transition, the
native tick now resumes the verified reentry handoff when the transition
reaches phase three. The party must remain at the recorded edge. Failed
handoffs retain the recovery option and pause the game. The route diagnostic
checks the phase-two rejection and phase-three handoff.

### Cell sprites in the descriptor compositor

Visible stair, teleporter, generator, shop, terminal, pit, pressure plate
and floor-item cells now use the existing OBJECTS.PL5 sprite mapping in the
native descriptor pass. Hidden cells are skipped. The pass shares the
compatibility projection and draws into the same depth-ordered work buffer
as the walls. The sprite indices and projected placement still require
comparison against the original object drawing routines. The party's own
cell is not included in this sprite pass.

The viewport test checks visible and hidden sprites with a synthetic sheet.

Front wall controls now mask distant creature pixels using the same projected
rectangle and transparency as their viewport drawing. The viewport test covers
a left-hand control overlapping a distant sprite and a transparent control.

### Camera preview and turning

Turning the party clears a return-camera preview immediately in the
game state. Movement already clears it. Rendering reads the preview
state without modifying it, so a save taken before the next rendered
frame has the same facing and preview state as one taken afterward.

### Native memory checks

Run `sh tools/verify_captive_sanitizers.sh` to build and run the holomap,
viewport, save/load and dungeon runtime tests with AddressSanitizer and
UndefinedBehaviorSanitizer. The script removes its temporary build directory
on exit. Leak detection is disabled for compatibility with Apple platforms.
These tests use synthetic fixtures and do not require original game media.

### Paused native time

The native tick clock reanchors its host timestamp on the first frame
after leaving gameplay. It retains the fractional tick across pauses and
inventory screens, and clears it when no Captive dungeon is active. The
clock test covers a long pause with no intervening host updates and a
backward timestamp.

### Reserved-world map comparison

`tools/verify_captive_return_target.py GM.EXE CAPPO.EXE native-helper --reserved-sweep`
compares 64 deterministic reserved-world inputs against locally supplied original
executables. It checks the return target and the completed map digest. The
inputs include synthetic world identifiers and seeds, so they do not establish
coverage of every campaign state. On the current implementation 21 map digests
differ, while the return targets match. Basic wall geometry matched in the
sample investigated. The completed-map differences remain unresolved. The
command exits nonzero when differences occur. The sweep separately compares
cell values, marker bits and wall geometry, and reports differing wall rows.
Of the 21 differing maps in the current 64-case sweep, all differ in cell
values, 10 in marker bits and 9 in wall geometry. Keep all original executables
and game data outside the repository.
Add `--cross-check-copy` to independently execute GM and compare its output
with the CAPPO copy. All 64 copies matched the independent execution in the
local sweep.

The differences above describe the earlier implementation. Checking the full
type word after a zero selector, following the original byte sign flag, and
entering the type-0x26 loop before its sign test resolved all 64 differences.
The reserved sweep now matches the original map, markers, walls and return
words in every sampled case. Regression fingerprints cover both ordinary and
high-word inputs. This sample does not establish parity for every seed.
Use `--reserved-sweep --reserved-extra 300 --cross-check-copy` with
`tools/verify_captive_return_target.py` to add 300 reproducible randomized
reserved-world cases. The seed sequence is fixed for repeatable comparisons.

With the corrected generator, a local setup, interior, return and save audit
of navigation seeds 0 through 10 checked 1,650 route indices. Of 110 marked
routes, 108 passed the live interior walk. Seed 2 route 30 and seed 10 route 42
stopped at a pending placement pass. The return checks include boundary
recovery; these results do not prove natural reentry from the walked edge or
completion of a campaign.
Seeds 11 through 20 added 100 marked routes, all of which passed the live
interior walk and save/load checks. Of these, 88 used boundary recovery in
the return check.
Seeds 21 through 40 passed 192 of 200 marked routes. Eight stopped at pending
placement passes. Seeds 41 through 60 passed 189 of 200, with eight pending
placement passes and three statically unreachable setup waypoints. For those
three waypoints, comparison with the original showed identical reachable
regions and two blocked steps on the shortest such path. The
`--compare-static-original` option takes `captive_step_fingerprint` as its
third argument. Static connectivity does not account for every runtime change.

### Native orbit map panel

The native orbit view composites the current holomap panel into the orbit
reference frame when the point renderer supports the current view. Pan and
zoom therefore refresh the selectable map area. The surrounding frame remains
reference-based. Unsupported point views retain the reference panel. This
composition has not been verified against a complete original orbit frame
sequence. The native flow check compares the panel and surrounding pixels
against their respective inputs.

When the optional orbit frame is absent, a native border and information
panel surround the independently rendered map. The status and route controls
remain available. This fallback is a functional interface and has not been
verified as a pixel match to the original orbit frame.

### Native flight sweep

Run `captive_navigation_exe_check --flight-sweep CAPPO.EXE` from the build
directory with the local executable path. The check uses authenticated transit
tables and tests every route in both orders across the executable's mission
seed and 12 additional seeds. Each subsequent flight starts from the previous
orbit's position and heading. It checks arrival at phase six within a bounded
number of updates. This is a native state-machine reachability check. Original
per-frame parity and landing handoffs require their separate verifiers.

### Flow without reference captures

`python3 tools/verify_captive_no_references.py DATA_DIR BUILD_DIR` runs the
native SDL menu-to-dungeon flow and a fresh-process Continue with the
`reference-frames` directory absent. The script links local inputs into a
temporary directory and uses the existing isolated save-profile verifier.
It checks gameplay and saving with the native navigation fallback. Pixel
parity with the original navigation and landing screens is outside this check.

The flight sweep also captures and restores each sampled point table with
alternating visited flags. It compares all coordinates, marker metadata and
the reserved point, then runs the flights using the restored table. This
exercises the original map seed independently of the current navigation seed.

When optional symbol patterns for a zoom level are unavailable, the standalone
map draws projected navigation points with simple symbols. The fixed cursor
and discovered-point highlighting remain available. This fallback uses the
same coordinate projection as the detailed view.

A click within five canvas pixels of a discovered, selectable route marker
focuses that route at landing zoom. Other clicks retain the normal centering
behavior. Dragging continues to pan. Focusing a marker does not start a flight
or land the party. Overlapping markers use the nearest selectable origin and
table order breaks ties.
The SDL flow check clicks a projected route marker and verifies the resulting
landing cursor through the normal event handler.
It also checks marker picking for every focused mission route whose projected
origin is visible. Routes without a visible origin are excluded from this
click-specific check.

The native save and load dialog accepts keypad 8/2, Home/End and the mouse
wheel over the slot list. The SDL flow check exercises keypad and wheel
selection through the normal dialog handler.

New v18 saves include a CRC-32 of the serialized game payload. Loading rejects
payloads with an invalid checksum before replacing the active state. The
optional thumbnail follows the checksum and can be replaced independently.
Older save versions remain readable without a checksum.
Native save version 26 also records the sub-update phase of flight, orbit
and probe reveal. Loading reanchors it to the current host clock. Version 25
and earlier start the next navigation update with a fresh interval.

### Landing return audit

The strict `audit_captive_landings.py --check-saves --check-setup --check-return`
run against the local installation verified saves, setup walks and explicit
boundary recovery for all ten marked routes. Seven routes also passed the live
return walk. Routes 68, 108 and 136 started the final map at the return edge
without a reversible step. Their return clock was still in phase zero. The
audit reports these failed edge round trips separately and retains a failing
exit status. The pause recovery does not establish a normal return handoff.

The live walk probe restores the runtime bridge and actor state before trying
another direction after a failed edge round trip. This prevents a failed probe
from changing the conditions of the next attempt.

### Return dispatch and animation phases

CAPPO's `CS:6440` checks the map mode at `DS:8CFD` separately from the
animation phase at `DS:931E`. In map mode three it proceeds past the
animation gate when the phase exceeds one. Native edge reentry therefore
accepts animation phase two as well as phase three. The edge interaction
still rejects a new request during phase four. The local route diagnostic
exercises the deferred phase-one and accepted phase-two paths.
An active special counter continues through the dispatcher while an edge
interaction is pending. Its completion can initiate reentry with an idle
animation clock. The local diagnostic exercises that combination through
the counter boundary.

The route save audit also serializes pending edge interactions in animation
phases zero through three. For phases two and three it reloads and executes
the pending handoff, then reloads again to verify explicit orbit recovery.

### Keypad floor transitions in replays

Keypad 1 and 3 record the same floor-transition actions as comma and period.
Playback uses the existing actions, so keypad input survives recording across
keyboard layouts.

The pause menu also accepts keypad 8/2 and W/S for selection. The SDL flow
check selects a row with keypad 2 and resumes with keypad 8 and Enter.

### Selecting another orbit destination

From a native orbit with no active dungeon, move the cursor to another route
and press O or keypad 7 to start a new flight from the current ship position.
The orbit control also accepts a click. A dungeon must be left through its
existing return or abandon controls before starting another flight. The SDL
flow check supplies additional discoveries temporarily and exercises flights
to another route and back through the normal update path. It also saves and
loads the retargeted flight and compares its complete state and ship position.
Tab and Shift+Tab browse discovered destinations in orbit using the same
selection rules as the holomap. The SDL flow check selects the next route
through the Tab input before starting the retargeted flight.

### Placement clock updates and route coverage

The slot pass now handles three non-expiring paths which return without
external calls. The timer wraps at zero and the caller clears the high bit of
byte three. The original-code comparison covered 1,530 updates, 618 expirations
and 64 complete passes with zero differences.

The strict landing audit passed all ten marked routes for the default seed.
For seeds 22, 30 and 65535, setup walks still stopped on pending placement
events at routes 23, 8 and 113 respectively. Seed 65535 route 59 also lacked a
static setup path. These results leave full campaign reachability unverified.

The SDL check also simulates an unsupported-event pause, confirms resume is
blocked, and saves and reloads through a separate quick slot. It verifies
that the pause flag clears and the party position is restored.
The isolated flow check then damages that temporary checkpoint and confirms
that a failed load preserves the active party position and gameplay state.

After a linked movement, floor puzzles now resolve at the committed party
position. A regression test covers distinct events at the link source and
destination.

Runtime transition failures now block resume in the pause menu, including
failed reentry. The SDL flow check verifies that Escape and Enter cannot
resume a stopped runtime and that loading a checkpoint still recovers it.

Idle return-clock ticks now preserve only bridge scratch space for rollback.
The full game checkpoint is retained for ticks that can change the map.
The local carving check also verifies rollback on an idle-clock scan failure.

Losing window focus while dungeon settings are open closes the settings
popup before pausing. The SDL flow check verifies that the pause menu
remains usable when focus returns.

The native game-over screen supports F9 to load, F6 to cycle numbered
quick slots when enabled, and Home to select the default slot. The SDL flow
check verifies slot selection and loading after defeat.

Dungeon interactions that relocate the party now refresh automap memory
immediately. The SDL flow check exercises a floor relocation while the map
is hidden and checks the destination discovery flag.

Wall-control relocations now refresh automap memory for both live clicks
and replay. The local carving check covers a replayed relocation.

Route selection and focus now require the destination discovery flag,
including the reserved final destination. Raw CAPPO point lookup remains
unchanged. Tests cover clearing a selected destination after discovery is lost.

Native flight can be cancelled with Escape or a right click. Both clear the
route and retain the current ship position. The SDL flow check exercises
right-click cancellation after restoring an in-flight save.

If a setup handoff fails, movement remains on the waypoint so Enter can
retry the transition. The first-base diagnostic verifies a rejected handoff
followed by an otherwise traversable movement input.

Use repeated `--route` options to rerun selected routes without scanning all
150. Combine with `--seed` and `--explain-setup` to report the stopped
position, tick and pending ring offset. A selected-route pass covers only the
specified routes and seeds. Run the full audit before claiming campaign coverage.

The native return dispatcher commits the WAIT result after a counter wraps.
A regression check verifies that the map markers and counters are retained
without advancing the seed or entering a new map.

Failed scans now restore bridge scratch space in every idle return-clock
phase. The local carving check injects a changed scratch byte and an
invalid schedule across all five phases.

Loading a native dungeon with an unverifiable route now pauses runtime
processing and allows an earlier save to be loaded. The local route check
exercises a corrupted handoff.

During setup, an opened ordinary door now remains traversable with its
original GM code intact. The opening preview and movement both respect
directional barriers and live markers. Tests cover opening, blocked entry
and entry after the marker clears.

The local route-43 check also abandons the dungeon, flies from its actual
ship position to route 1, lands there and checks the roster and checkpoint.
This verifies chained native visits in Mission 0001. It does not establish
campaign progression or original endgame behavior.

Before a native map transition changes the map, the auxiliary path is checked
for a finishing branch. Repeated cells and out-of-bounds steps reject the
transition without applying its entry changes. The path uses the auxiliary
direction bits and fixed tables, so revisiting a cell cannot finish later.
Tests cover cycles, a finishing branch and a step beyond the map boundary.

Setup and reentry handoffs now release held native controls when the new map
is committed. Failed handoffs retain the previous input state. Local checks
cover both outcomes and verify the reset generation on reentry.

The strict live setup audit now also requires evidence of the generated
interior handoff and a save/load round trip after arrival. Local runs for
navigation seeds 0, 1 and 2 verified ten landing routes each, including
setup and return checks. Other seeds still have unresolved cases. These
checks cover Mission 0001 and do not establish full campaign completion.

The local CAPPO iris input comparison also checks the first click after a
successful sequence. With the open flag supplied in CH, each corner clears
the completed record and requests the redraw continuation. All 96 cases
match the native input transition. The comparison stops at the redraw entry
and does not verify its rendering or the live caller's flag propagation.

The landing audit records the proposed destination byte and the slot's
fourth byte in live placement snapshots. It also recognizes placement events
reported by the live bridge. These fields distinguish source and destination
markers without establishing the original event outcome.

The live placement pass can now resolve a party marker when the CAPPO
selector matches no orientation indices. The original pass gates redraws,
and the isolated continuation leaves the slot unchanged before countdown.
The local oracle checks 24 unmatched cases across orientations and busy
states. Matching selectors still require their external effects. The audit
of seeds 0–15 continues to stop on seed 2 route 30 and seed 10 route 42.

Flight checkpoint validation now recomputes the target heading during
stationary turns and checks low-byte alignment during transit. This rejects
corrupted turn targets before resuming a saved flight. Native sweeps for
seeds 0 and 10 each verified 302 visits and 2,416 save checkpoints.

Probe-reveal saves now validate the projected endpoint against the next
local navigation target. The remaining interpolation is checked with DOS
word wrapping and minor-axis rounding. A failed check leaves the current
session intact. The SDL flow check also exercises a checksummed save with a
displaced reveal trajectory.

Native dungeon movement guidance and transient notices are now drawn inside
the message panel. Long text wraps to two lines using the native font's
character advance. The SDL flow check verifies that the guidance occupies
only the panel and that both lines contain visible text.

Native navigation status now uses the left message panel for the selected
planet and orbit coordinates and action. The action line remains clickable
within that panel. The SDL flow check covers the panel bounds and both
status-click transitions.

A rejected native ORBIT request now explains how to select a discovered
destination with Tab. Missing navigation data is reported separately. The
SDL flow check exercises an invalid request at the initial map zoom.

For a route expected to contain a landing, pass `--require-landing` to
`tools/audit_captive_landings.py`. An absent marker then fails the audit.

Landing audit workers use separate temporary save directories and share one
temporary asset cache for the duration of the audit. The cache is removed
after all workers finish. Set `OPEN_CAPTIVE_CACHE_HOME` to an existing local
directory to override the normal cache home when running the game directly.
Without this flag, unmarked routes remain normal results in a map-wide sweep.

A local strict run with setup, interior, return and save checks covered all
ten marked routes for navigation seed 1. All ten passed. For seed 2, nine of
ten passed and route 30 stopped at a pending placement pass during setup.
The flight and initial save checks passed for all ten seed-2 routes. These
results cover the generated Mission 0001 routes for those seeds only.

The start menu now uses the same staged checkpoint validation as quickload.
If a readable save fails runtime validation, Continue tries the remaining
saves without replacing the current session with the rejected checkpoint.
The menu regression covers rejection and fallback.

The strict landing audit counts walked reentry only when the return clock
reaches a dispatchable phase naturally. A separate simulated-clock check
still tests the handoff, but reports its result as simulated and fails the
strict reentry requirement. Reaching the edge before opening a passage can
leave the return clock at zero. The game now explains the available recovery
options at that edge.

The local first-base diagnostic also exercises ten successive dispatcher
resets with synthetic special-counter inputs. Each reset checks the advancing
navigation seed, retained point-table seed and a real save/load round trip.
This covers reset continuity and does not establish a naturally played campaign.

Plain navigation saves now require a restorable CAPPO point table and a
16-bit navigation seed before replacing the current session. The flight sweep
checks valid map loads and rejection of an out-of-range seed without changing
the current game. Its flight-model sweep includes unselectable generated
points, so interactive load validation is exercised on selectable points.

Navigation saves also validate the captured point table and any flight or
orbit token before replacing the destination file. The orbit round-trip
diagnostic checks that a mismatched live destination is rejected and the
previous valid save remains loadable.

A local strict audit of navigation seeds 71–80 checked 1,500 route indices.
Of 100 marked routes, 93 passed the setup, per-step save and return checks.
Three setup checks and three interior checks stopped at pending placement
passes. One setup waypoint, seed 77 route 76, had no static path. The original
and native static graphs matched, and both required at least two blocked
steps on a path to the waypoint. Static comparison cannot establish whether
later runtime changes make that waypoint reachable.

All 93 walked reentries in this sample required a simulated clock. The audit
recorded live return-clock phase zero at each walked edge. These checks cover
the handoff with a simulated clock and leave natural reentry unverified.

The landing audit now reports `continuous_setup_interior` only for routes
with a verified live setup walk, interior handoff and interior walk. The
separate `live_interior` count can include independently checked interiors.
With reentry checks enabled, `continuous_reentry` additionally requires a
verified return, boundary recovery and live-clock reentry. Simulated clocks
never count toward it. Placement traces report the active selector matches
for the current facing separately from the mask of matching directions.

A local strict sample of seeds 73, 74 and 77 found 22 continuous setup and
interior walks out of 30 marked routes, and no continuous live-clock reentries.
The interior walk now starts from the actual setup handoff and its final
state is used for the return walk. The boundary recovery check remains a
separate check at the initial landing boundary. Earlier interior counts could
include walks started independently of the setup path.

The live return-walk audit replans when a runtime change invalidates a planned
step and waits up to 256 ticks when no path is immediately available. In seed
74 route 34, the return cell became marked during the walk. The wait stopped
at an unsupported placement event after 20 ticks, so the return remains
unverified. A separate seed-74 route 123 boundary comparison matched the
original's four static movement checks and found the generated entry sealed.
These observations do not establish that the original runtime cannot clear
either boundary later.

Native phase-three movement can enter certain directional cells whose display
classification is a wall. Save validation accepts the party on those cells
when the original GM provenance matches and there is no underlying marker.
Round-trip tests cover the three directional cell families used by the movement
classifier and reject a marked underlay.

The local flow verifier shares a temporary asset cache across its native,
transit and navigation-reset profiles. Each profile still has separate saves.
The temporary directory is removed when the verifier exits.

### Return-path waits and placement recovery

When a placement pause occurs during a live return-path wait, the audit now
tries the existing guarded movement and pause-adjustment inputs before
declaring the path unavailable. A recovered state must still replan to the
original return goal. The local flow verifier checks seed 3, route 17, with
save/load at each interior and return step. Other routes can still fail when
the available inputs do not resolve a placement or a sealed boundary.

### Retrying a failed runtime scan

An invalid scan can offer a runtime retry in the pause menu. The retry checks
the route and runs a complete tick on a copy before resuming. Pending setup,
return transitions and unsupported events remain paused. The normal game loop
commits the next tick after a successful preview. The SDL flow check exercises
the retry with a simulated scan failure and rejects an altered route.

If a failed dungeon route cannot authorize an orbit, the pause menu can
offer a confirmed return to the holomap from an independently saved
navigation snapshot for the current seed. A mismatched seed or missing
snapshot cannot authorize this recovery. The dungeon is discarded only
after the player confirms the existing abandon action.

The load dialog also offers explicit map recovery for a structurally valid
save with an unverified dungeon route and a matching navigation snapshot.
Confirmation reopens and validates the file, then loads the saved map and
discards its dungeon state. Normal loading continues to reject invalid routes
without changing the current session. Saves without a matching snapshot cannot
use this recovery.

With `--check-every-step --check-interior`, the landing audit also saves
and reloads after each successful interior movement. The reported count must
match the interior walk length. With `--check-return`, the audit also saves
and reloads after each return step and checks the reported count against the
return walk length. A direct edge return can have zero steps.

Route save checks also compare the selected droid, party order, connection,
health, energy and status fields before and after loading, including during
the sustained runtime comparison.

The native orbit status line consumes a LAND click even if staging fails.
The transit-restart flow check forces a staging failure and verifies that the
orbit remains active before retrying the click normally.

### Pending return recovery

Once the north-edge interaction has been recorded, the pause recovery
option remains available after turning or moving. Recovery still requires
the same mission seed, a valid route and the pending navigation flag.
The isolated-landing recovery continues to require the original position.
The route audit checks recovery after loading and changing position or facing.

Native map-transition clicks are recorded as viewport input. Playback runs
the same checked transition handler as a live click. The local carving
diagnostic compares the resulting clock and position with direct input.

Password dialog text and edit keys are recorded as local replay actions.
Playback applies them while the world clock is suspended. Local recordings
contain the entered text. The landing diagnostic exercises cancellation and
confirmation through the replay handler.

F and front-cell clicks can activate native map transitions in setup phase
zero through the same checked command used by the command-area interaction.
The carving diagnostic verifies keyboard reentry after the return clock
reaches phase four.

The carving diagnostic also replays a front-cell click and compares its
return clock and position with the direct command.

### Natural return-clock audit

Use `tools/audit_captive_landings.py GAME DATA --check-natural-reentry`
to require a real checked map transition during the return walk. The audit
tries reachable adjacent transition cells, walks to a candidate on a
disposable state, and uses the normal interaction input. It then replans
the return and advances the simulation without assigning a clock phase.
The search is based on the current map and does not prove that every
possible gameplay sequence has been explored. A route with no reachable
checked transition is reported as a failure. The ordinary audit remains
available for separately testing recovery with a simulated clock.

### Recovery confirmation

When landing recovery can only return to the holomap, the pause menu asks
for a second selection before discarding the dungeon. Escape or selecting
another row cancels the confirmation. Recovery to a verified orbit remains
available immediately.

### Flight save consistency

A navigation save with a flight or orbit token must also contain the same
ship position and heading in the map state. The loader rejects mismatches
before replacing the current session. The flight checkpoint audit checks
that a mismatched ship position leaves the current game and its entities
unchanged.

### Automatic north-edge check

CAPPO's viewport branch at 6F5F checks the player's position and facing
before the 700E map-mode check. It sets the return flag without a key press.
The native world tick now runs the same check before dispatching the return.
The boundary diagnostic checks both an idle clock and a dispatchable clock
on disposable states. A naturally reached dispatchable clock remains
unverified on the sampled landing routes.

The landing route checker also exercises the automatic dispatcher on a
copy of the walked checkpoint, facing north through normal input. It checks
the idle result or verifies a save round trip after reentry. Use
`--check-automatic-edge` to require this observation in the audit.
The natural reentry audit includes this check. A dispatchable clock is
still required to demonstrate natural reentry on a real route.

### Combined placement recovery

FIND checks party swaps together with facing changes and a guarded step
when the simpler recovery attempts fail. Each candidate is previewed on
a copy and must pass the complete next-tick check. The normal paused-step
input commits the accepted movement. Some audited routes still stop at
placement boundaries and require further investigation.

### Marked placement oracle coverage

The optional native-library mode of
`tools/verify_captive_placement_party_marker.py` compares marked records
across facing, nonmoving selectors, record classes and five inactive masks.
The local run checks 60,048 resolved cases and 61,479 cases that reach an
external call. The oracle stops at that boundary. The matched 67h–6Eh/70h party
continuation is checked separately by `tools/verify_captive_placement_matched_party.py`
with a local CAPPO archive and the same shared library. Its 1,944 cases compare
the complete placement pass, including slot and cursor changes, with
rendering calls intercepted. Other unresolved effects remain deferred. Install Unicorn
locally and supply a shared build of the placement and spawn-dispatch
sources with `--library` to repeat the comparison.

### Reveal launch bounds

The native save loader reconstructs candidate reveal launches at whole
30-substep boundaries. A candidate must also map to a pixel inside the
144 by 112 navigation window at the saved scale and offsets. The inverse
projection uses the same 16-bit wrapping arithmetic as the drop handler.
The tests cover all scales, window corners, wrapped offsets and an
otherwise reachable trajectory with an impossible launch coordinate.

### Player movement and live markers

The native player step follows the live map's high bit. An actor record
without that bit does not independently block the party. This also applies
to setup path planning and placement recovery previews. The first-base
input check exercises both marked and unmarked cells with an actor
record present. The local CAPPO player-gate oracle compares 4,096 cases
per phase, including both marker values.

Native puzzle interactions and floor teleporters also consult the live
marker at the destination. Legacy maps retain the actor occupancy guard.
The first-base check exercises both interaction and floor events with
marked and unmarked destinations.
The return-path audit uses the same live-marker rule when planning its
initial path and checking a reversible edge step.

`verify_captive_party_origin_marker.py` compares the marker left on the
vacated cell after an isolated CAPPO player step in all four directions,
with both initial marker values. The native underlay matches these eight
cases. This comparison stops at the player-step return and does not establish
what later frame processing does to the destination marker. It therefore does
not establish why the remaining generated return paths are blocked.

For generated setup maps, `verify_captive_setup_execution.py` also accepts
`--check-party-roundtrip`. It compares isolated forward and reverse steps
between plain floor cells, including the vacated marker. The local 40-case
sample covered 48 eligible directions, 46 successful moves and 46 returns.
Special cells and full-frame updates are outside this comparison. The check
provides evidence for those steps and leaves the blocked landing routes open.

Native saves also permit a scheduled actor to share the party's cell
when the party marker replaced an unmarked cell. The actor must resolve
to its authenticated group and instance. Legacy saves and overlaps
with a marked underlay remain rejected. The save/load test exercises
the round trip and rejects a missing group binding.

### Selected navigation target labels

CAPPO D5E8/D5EC chooses the station for the reserved point, the planet
prefix for points 1–50, and the moon prefix for points 51–150. The
native target hint now follows that classification and retains the
generated name and optional landing level. Its placement and typography
remain native interface hints.

### Computer panel navigation

Selecting a generated computer panel opens a native modal view. Its initial
page offers four tabs and a close control. Back returns to the parent page,
and clicking below the panel closes it. Escape and keys 1–4 provide keyboard
access. On the fourth tab, number keys and left/right select an entry.
Enter opens the selected entry. Pointer clicks open entries directly. The
simulation clock is held while the panel is open and navigation is recorded
in input replays, including separate selection and activation actions.
Returning from a detail page clears its temporary droid selection.

For initial chip connection, select the chip in inventory, then select the
head socket and enter a name. Escape cancels the pending connection and
returns to the original inventory slot without consuming the chip. The SDL
flow check cancels name entry, then reconnects using mouse clicks.

The common controls follow the CAPPO A9D3 and AA1E boundaries. Run
`python3 tools/verify_captive_computer.py LOCAL_CAPPO_EXE BUILD_DIR/captive_computer_fingerprint`
to compare those boundaries with local execution. The comparison covers the
back strip and initial tabs. Page-specific commands and authentic probe
acquisition remain unimplemented. The panel artwork and labels use native
placeholders.

The first six subpages also accept the bottom return strip. Pages 1–4 return
to the initial page, while pages 5–6 return to page 1. Closing the panel clears
the selected panel index in the dungeon runtime.

### Placement steps at map boundaries

The blocked-step continuation now handles a destination outside the 64 by 32
map when the CAPPO dummy byte is zero. It applies the normal blocked
continuation and retains the existing checks for redraw and record effects.
Modified dummy bytes remain deferred.

Run `python3 tools/verify_captive_placement_boundaries.py LOCAL_CAPPO_EXE PLACEMENT_LIBRARY`
with a shared build of `captive_cappo_spawn_data.c` and
`captive_spawn_dispatch.c` to compare complete slot passes. The local comparison
checks the slot ring, cursor and map. Unsupported cases remain deferred.

### Destination marker placement

A marked destination is checked using the selector written into the slot
before the party check. A matching party member leaves the effect deferred.
The local comparison in `tools/verify_captive_placement_destination.py`
checks complete slot passes through the first external effect using CAPPO.

### Blocked interior handoffs

When a generated interior has no adjacent passage, the notice identifies
the available return action. A valid saved orbit permits returning to orbit;
otherwise the pause menu can offer a return to the holomap. The route audit
checks the fallback notice and pause label when an isolated handoff occurs.
This recovery discards the dungeon when returning to the holomap.

### Holomap marker overlay gate

The simple navigation callbacks apply the CAPPO marker-enable bit before
drawing a discovered-type overlay. The native map initializes this bit on
and synchronizes its type mask with discovery. The original conditions that
change the bit are still unknown. The local frame probe can supply the
decoded bit and mask and compare point metadata against the runtime dump.

### Passage feedback and return audit applicability

Attempting to step into an indexed locked iris displays a prompt to click
its corners. The native flow check exercises this prompt alongside door
feedback without modifying the live dungeon.

The initial boundary recovery check applies only when the setup walk ends
at the return edge before phase three. Other starts are reported as not
applicable. The subsequent live return walk still verifies the actual edge
and reentry independently.

### Landing recovery during live updates

While the party remains near a landing, the native runtime refreshes its
recovery state every eight ticks. A newly sealed passage offers the existing
pause recovery, and a reopened passage clears that offer. Pending return
requests are preserved. The flow check exercises both changes on a copy.

### Landing header scope

The interior selector zero has no surface landing header. Landing recovery
therefore excludes it even if a similar marker appears at the zero-filled
header position. The flow check uses the generated landing marker and tests
recovery with and without an orbit token.

### Sealed interior passages

The dungeon view checks for an available adjacent passage after live map
updates. When the party is sealed away from the return edge, the persistent
hint identifies the available pause recovery. The hint clears when a passage
opens. The flow check exercises both states on an isolated copy.

### Live return waypoint retries

The strict walk audit can try up to eight distinct interior waypoints when
live updates block the return from the first one. Each attempt starts from
the same handoff and uses normal movement and runtime ticks. The per-step
save check pairs the final attempt's walk with its own save count. A failed
set of attempts still reports a return failure.

When a selected waypoint becomes unreachable after at least eight live
steps, the audit can retain the current checkpoint if a return path exists.
The live return walk and its save checks must still succeed. Seed 1, route 44
exercises this case with a blocked passage after 18 steps.

Seeds 0–3 passed 35 of 40 marked routes through interior and return checks.
Five routes still begin at a sealed boundary. The optional
`verify_captive_isolated_oracle.py --live-boundary` compares phase-three
map movement and the entry boundary with local original executables.
For seeds 0 and 3, routes 68, 108, 136 and 120, 130 respectively,
the comparison matched 40,000 in-bounds directions and 20 boundary steps.
All five initial boundaries were sealed in the static comparison. This
does not establish that later live updates cannot open a passage.

### Placement scan clock ordering

The main loop calls the placement scan at 42C6h before the 63D7h
increment of DS:5E8C. The native tick advances its corresponding
word after a successful scan. This matters when the low two bits cross
from three to zero, because the scan uses them to update the random latch.
The dungeon runtime test covers that boundary. The local scheduler oracle
executes the original call sequence with intervening routines skipped.
The separate path at 84FFh calls the increment before the scan and
remains a distinct continuation.

The setup execution oracle accepts `--initial-placement-gate 0|1` with
`--runtime-helper` to compare the gate after a level handoff.

### Active position-record countdowns

The live tick processes the 50h bank before the 1Bh bank, following
CAPPO 50A2h and 50BCh. Effect-free countdowns update the shared position
word at 5E95h in that order. The 1Bh countdown handles states 1 through
80h, with an unmarked cell required at state 1. Expiration and marked final cells
remain pending further effect handling.

The optional local `verify_captive_countdown_1b.py CAPPO HELPER` comparison
checks the supported cases against CAPPO with drawing skipped. The runtime
test also checks the ordering of writes from both banks. The 50h map oracle
checks the shared position word as well.

## Sealed entry recovery audit

The landing audit now separately verifies the pause-to-orbit transaction
when a generated interior begins at a sealed return edge. The native
checkpoint is copied before invoking the same abandonment function used by
the pause menu. This records a sealed-edge recovery, and the strict interior
walk requirement still fails for that route. No movement or return-clock
phase is synthesized to make the interior check pass.
The audit exercises both selections of the pause confirmation before
checking the orbit state. The menu and audit share the confirmation handler.

The interior audit now advances sealed return-edge entries for up to 4096
native ticks before classifying them as sealed. It retains the waited state
only after testing an actual adjacent move on a copy. Seed 2, route 100
opens after eight ticks and passes the interior, return and per-step save
checks. Five other entries in seeds 0–3 remained sealed for the tested
interval. The JSON report records each wait, and the strict walk requirement
continues to fail for entries without a verified step.

Use `--sealed-wait-ticks 65536` to extend the audit's wait budget. The
default is 4096 and the accepted range is 1–65536. The budget is included
in the checkpoint fingerprint. In the extended check, all five remaining
entries stayed sealed for 65536 ticks. This observation does not establish
that they can never open.

The return walk has a separate `--return-wait-ticks` budget, defaulting to
256 and accepting 1–65536. It is also included in checkpoint fingerprints.
With a 4096-tick budget, four return failures in seeds 7, 9 and 10 remained
unresolved. Across seeds 4–10, 63 of 70 marked routes passed the strict
interior and return audit, three lacked a verified interior walk and four
failed the return walk.

The diagnostic path planner restores the starting cell's underlying marker
before searching. This allows a linked passage on the vacated cell to be
considered, while preserving an underlying occupied marker. The native route
check includes a synthetic regression that compares this path with two real
movement steps. The correction did not resolve the outstanding landing routes.

### Return passage connectivity hints

The dungeon hint checks the full reachable component of the current map,
including openable doors and linked passage endpoints. A disconnected return
edge can therefore be reported even in a long corridor. The rendering path
reuses the result within a simulation tick. The check describes the current
map and does not predict future map changes or establish campaign completion.
The native flow regression covers a long sealed corridor, a connected edge
and a reachable passage command.

### Optional dungeon map route guide

The native map overlay can show a route through currently visible cells.
The planner uses the same movement and door checks as the game, follows
linked passage endpoints and leaves the live state unchanged. It does not
predict future map changes or operate doors. Tests cover visible and hidden
corridors, blocked routes and the map trail renderer.
For linked passages, outgoing edges are checked from a temporary cleared
floor cell matching the live arrival behavior. The original cell is restored
in the planner’s scratch state after each expansion.
The return-guide connectivity check and diagnostic walker use the same
temporary landing behavior. The planner regression check covers a linked
destination whose original edge blocks the next step until arrival clears it.

The route guide also finds a reachable cell adjacent to a visible passage
command. It checks the current auxiliary path with the same validator used
for live interaction, marks the command separately and reports the facing
direction when adjacent. The live interaction checks again because the map
can change. This does not establish that reentry will succeed.

For a visible occupied setup or return destination, the guide searches for the
shortest reachable adjacent cell. It never marks the occupied destination as
walkable and reports when the party is already adjacent.

### Movement cooldown checkpoints

State extension 19 retains the fractional part of the host-clock movement
cooldown in the upper word of the existing cooldown field. Version 18 and
earlier load with a zero fraction. The native dungeon continues to use its
separately saved world-tick fraction. Pausing discards elapsed host time and
preserves the partial cooldown when the host-clock adapter resumes.

The save tests cover a round trip, an invalid fraction with a valid checksum
and a version-18 checkpoint.

### Door recovery retry controls

Opening a door during a placement pause refreshes the available facing previews
when a movement step is still required. This lets the player turn and retry the
stopped tick using the updated door state. The door control still resumes
immediately when the current facing passes the complete-tick preview.

### Reveal checkpoint interpolation

The save reader and writer check that an active reveal can be reconstructed
from an integer launch after whole animation updates. The generic check
infers a possible destination from the projected endpoint. The native map
also verifies that the endpoint belongs to the next discovered marker and
that the launch was inside the saved view. A rejected write leaves the
previous checkpoint in place.

At a dispatchable return edge, a party facing away from north can tap the
return message to turn north and request reentry. The turns and interaction
use the normal input path and are recorded for replay. A passage command,
floor pickup or movement recovery retains priority over this shortcut.

### Original entry-step comparison

The optional `--check-entry-steps` mode of
`tools/verify_captive_setup_execution.py` requires `--landing-chain`. It executes
the original landing and setup handoff, then compares each of the four initial
player steps with the native movement engine. It checks the resulting position
and the vacated cell's occupancy marker after a move. The native probe supplies
power and initializes the generated passage links. The original drawing and
sound paths are skipped. This check covers immediate movement only, and does
not establish that a sealed entry opens during subsequent simulation ticks.

Run the comparison locally with the DOS archive, the built
`captive_step_fingerprint` helper and groups of three GM parameters. Keep the
archive and any diagnostic output outside the repository.

### Automatic return tick verification

The walked-edge audit advances a copy with the normal world scan and
return dispatcher for up to 256 ticks. The live game and the audit share the
world-tick completion routine, including camera updates and pending returns. A scheduled special can complete a
return with the animation clock at zero. The audit requires the actual
handoff and a save/load round trip before reporting natural reentry. A
separate diagnostic exercises this path with a seeded counter and real world
ticks. That synthetic check does not establish a naturally occurring event
on a generated route. A timeout or failed scan remains a failed audit.

The walked-edge probe checks the viewport dispatch on arrival before advancing
another world tick. This preserves the order used during play when the edge
is already dispatchable.

Live setup audits now use the same path planner as subsequent replans. The
planner restores the party's underlying marker and models linked arrivals.
It can also propose a path through a scheduled group's current marker.
The audit must still wait for the real simulation to clear that marker before
moving. A proposed path alone never establishes a successful setup handoff.

### Reserved destination after password discovery

The native landing-password flow also starts with the first ten destinations
discovered. It confirms the password, saves and reloads the result, follows
the reserved point's flight, and initializes the selector-one dungeon.
This fixture supplies the required marked count of ten. It does not establish
that a full campaign naturally reaches that count.

### Return guidance and transition validation

The idle-return hint counts a reachable passage command only when its
transition path passes the same validation used by the input handler.
A command without available transition tables leaves the pause recovery
hint active. The native component check covers both cases.

### Landing motion

The native navigation module models CAPPO E1C7/E1ED's fixed-point landing
motion for states 1 and 4. Each update advances one substep. The completion
boundary changes state 1 to 2 or state 4 to 0 without advancing the position.
Window focus loss and minimization preserve the fractional landing and orbit
ticks. Restoring focus resumes both clocks without advancing them for the
time spent away.
The local Unicorn comparison exercises both states, zero distance, partial
steps and word wrapping. Run it with

```sh
python3 tools/verify_captive_landing_motion.py LOCAL_CAPPO_EXE BUILD/test_captive_navigation
```

Native LAND validates and prepares the dungeon before presenting the two
motion legs. The presentation advances through states 1, 2, 3 and 4 and
renders the local C760 outline over the orbit view. Input is suspended during
the transition and the clock stops when the window is unfocused or minimized.
The native route check exercises the clock, suspension and arrival.

The presentation uses a fixed 14 ms update interval. The native orbit advances
on its 74 ms clock through states 1–3, and the final leg targets the current
ship position. The retained orbit and ship coordinates are updated together.
The route check compares an orbit step with the normal flight update.
Original frame timing and full VGA composition still need comparison with a
successful original landing. The dungeon is committed before the
presentation begins so a failed generation cannot replace the retained dungeon.

### Restoring a probe view

A saved probe animation must use the same normalized map offsets that the
navigation view restores. The native loader rejects a checkpoint with aliased
or out-of-bounds offsets before replacing the current session. Tests cover
the view bounds at every scale and rejection through the native save loader.

### Save destinations

Save replacement rejects directories, special files and symbolic links on
POSIX systems. Windows also rejects directories and reparse points. Existing
checkpoints remain in place when replacement is rejected. Legacy reads without
a profile directory reject nonregular paths. The save tests exercise a pipe
and a symbolic link on POSIX.

### Exploration through linked passages

The exploration guide can direct the party onto a visible linked entrance
whose destination is unexplored. The planned trail ends at the entrance and
does not display the hidden destination. The live movement consumes the link;
the next guide search uses the newly revealed map. Route tests check both
frontier modes and confirm that planning leaves the link intact.

### Route-specific original comparisons

The local landing audit tags each diagnostic handoff with its selected route.
Original comparisons use only the requested route, excluding additional
landings made by the native flow checks in the same process. Older untagged
output still requires a unique handoff. The comparison checks the original
setup and four initial movement directions. It does not establish subsequent
world-tick parity or natural reentry.

The touch dungeon USE button is inactive while the map overlay hides the
dungeon pad. The SDL flow check covers the visible button bounds and the
hidden state so a map tap cannot trigger a dungeon interaction.

The native descriptor view draws the party cell's forward floor ornament
after the depth passes when the front cell is open. The sprite depth check
uses the same bounds and sheet indices to preserve its opaque pixels.
Viewport tests cover both transparent and opaque ornament pixels.

The map and first-person route guides now share the state used to invalidate
cached routes. Power, return-clock state and destination changes refresh the
guide within the current tick. The local flow check exercises each field.

### Sealed interior save checks

The landing audit now saves and reloads the actual sealed interior before
checking its pause exit. The report lists these checkpoints separately from
sealed-entry waits. A missing save check is reported as a failure when
save verification is requested.

For navigation seed 0, routes 68, 108 and 136 matched the original setup
handoff and its four initial movement checks. All three sealed interior
checkpoints survived loading and exposed the pause exit. Their sustained
interior walks still failed after the bounded wait. The original comparison
does not establish later world-tick behavior or a natural return.

### Waypoint occupancy hints

The waypoint hint requires both an active actor record and the cell's
occupancy marker. A retained actor record in an unmarked cell must not
advertise a blocking interaction. The local flow check exercises both
states.

The SDL flow check also turns left and right and takes both sidesteps
from the first-base approach. It verifies position and facing after each
input, then resumes the existing save and navigation checks.

### Shared viewport descriptor helper

The raw CAPPO dispatcher analysis now follows the fallthrough from DL=1
to the DL=3 neighbour test in 1C90. The helper resolves its own descriptor
operand using the parity words at DS:5E88 and DS:5E8A. The 1DC9 handler
also resolves its subsequent descriptor from the signed record-byte
comparison. The 1DF2 handler checks DS:12DC before entering the helper.
The 1D17 handler selects its descriptor band from the cached index at
DS:5FF9 or the matching state record at DS:6025.
The dump tool reports the helper operand separately from the handler
operands. These results remain analysis inputs until the full live
dispatch sequence and its pixel output have been compared with DOS.

The 1818 copy routine was also checked in a local CPU emulator for all
four facings. Its raw 5×5 buffer has a different traversal for east and
west than for north and south. The native view now samples one canonical
5×5 window with the party at row 4, column 2 and derives the 19 visible
cells from that same sample. Tests cover each facing and every sample
position. Out-of-map cells remain explicit in the raw analysis.

The ordinary 2DDD descriptor copy was compared with the original CPU
routine in a local emulator using synthetic packed rows for all 16 low
flag combinations. Bit 0 reverses horizontal pixels, bit 3 reverses rows,
and bit 2 preserves the destination for palette index zero. With bit 2
clear, zero overwrites the destination. The native compositor and
foreground occlusion now use these rules. Runtime flag adjustments and
the scaled copy paths still require separate verification.

The 2E50 copy planner now implements the original row splits, source stride
and destination adjustment, including the 5E8E/5E8F state carried between
descriptors. The native descriptor pass retains this state for the frame.
Local CPU-emulator checks covered the 18/38/58/78/98 and higher flag
branches with synthetic rows. The descriptor pass still uses an approximate
draw sequence, so these checks do not establish full viewport parity.

The native viewport now reads the 38 CAPPO draw records from the local
load module and uses the first occurrence of each visible cell to order
its cell passes. The records are read from the DGROUP at module offset
0xE3F0 and are never bundled. A complete set of visible cells is required
before the ordering is used. Individual panels within each cell and side
panels still follow the native approximation.
The SDL check saves and reloads at the sidestep checkpoint while facing
east, and verifies both position and facing before the next step.

Foreground wall occlusion now follows the same split-copy plan and
descriptor state as the native viewport pass. Synthetic tests check that
a foreground panel hides only the covered part of a distant creature.
Full pixel parity still requires comparison with the live DOS dispatch.

The 2089 operand resolver now reads facing from the DGROUP it switches to,
rather than from the dispatch record's direction. The 201C handler's
overlapping branches for raw 0x32 are also resolved. The local
`verify_captive_descriptor_dispatch.py` compares isolated synthetic states
against CAPPO in Unicorn. It intercepts descriptor-copy calls and skips
drawing side effects, so it does not verify the complete frame or live
dispatch state.

The 1D72 resolver now searches the four DGROUP state records in the
original order and distinguishes the three helper paths from the direct
descriptor path. The 1DFC and 1E13 direct selectors use the original
signed byte comparison. The isolated verifier covers these paths and 201C
with 2,072 synthetic cases. It skips 1C90 rendering, 42E2 and the 432D
continuation, so their additional drawing and state effects remain open.

The 1E35 static descriptor prefix now selects its branch from bit 2 of
the raw cell, and emits the second descriptor only at the original
threshold. The 17E branch subtracts six before selecting its second
descriptor. The isolated verifier now covers 2,360 cases, including
both branches and their boundaries. It stops before the 1F22 continuation
and does not verify the additional state-dependent drawing there.
