# Captive holomap reference

OpenCaptive's Captive startup surface uses a real DOSBox-X capture of the
original CAPPO Mission 0001 navigation/map surface while the original
vector/object decoder is being
recovered. It is reference media from the supplied original runtime, not
generated terrain, labels, stars, markers, or replacement text.

Source capture: the supplied `CAPPO.EXE` session in DOSBox-X, after the
original `INTRO.EXE` and `FILEPLAY.EXE` complete, showing `CAPTIVE MISSION
0001` in the navigation/map view. The checked-in runtime asset
`<data-dir>/reference-frames/holamap-initial.png` is that real frame reduced 2× to the
native 320×200 canvas. Its SHA-256 is
`7ba17570145bbdb186330f5a3aeb7152e7966a7c41a279fc49d8f1ec4bf1272b`.
Nearest-neighbour sampling preserves the original pixel values at native
resolution.

Those controls are interactive in the original CAPPO runtime. OpenCaptive's
ordinary native launch displays the captured opening reference frame. Native
input tracks CAPPO's independently verified pan offsets and scale, including
the measured four-unit pan steps and the 0–8 zoom limits. The native renderer
reprojects CAPPO's point callbacks for scales 0, 1, 3, 4, and 6–8 when their
live continuation gates are verified; scales 2 and 5 remain on the reference
frame while their metadata/label paths are unresolved. Symmetric patterns load
from the authenticated local CAPPO.EXE at runtime. These point layers use the
opening frame as their background, so the native map is not yet a full
reconstruction. A read-only live zoom sweep verifies callback-frame parity at
scales 0, 1, 3, and 4; callback rendering at 5–8 still differs from the same
run's VGA work window. Native scale-8 pan output also differs from CAPPO: the
single-pan comparison reports 10,303 mismatched map-window pixels, and the same
result is present at baseline commit `c98ef10`. Sparse zoom captures are not
substituted for intermediate native views. A
caller-supplied live DOSBox-X session accepts original keyboard input
through CAPPO and reloads the VGA surface after runtime changes. The
debugger-backed mouse experiment did not verify CAPPO mouse input. In space,
`NUMPAD 8/2/4/6` move the map cursor, `NUMPAD 7` sets the
ship flying toward that cursor, and `NUMPAD 9` requests landing at the logged
position. These controls are context-sensitive; on land they control party
movement. The zoom ladder states use complete CAPPO frames captured from
DOSBox-X; OpenCaptive does not enlarge the opening bitmap or synthesize map
detail.

The local DOS manual defines Pyramid as “Move cursor to The Swan (your ship)”
and Turn Right as commencing landing at the logged position. Pyramid therefore
recenters the map cursor; it is not documented as the landing-marker reveal
control. The manual does not give a PC key binding for that control. A live
phase-6 test first moved the cursor with scan `0x4B`, then sent keypad-5 scan
`0x4C`; the cursor stayed at `(80,92)`, and discovery, reveal, and landing
fields stayed unchanged. Keypad 5 is not an authenticated Pyramid alias.

The DOSBox-X diagnostic harness can write relative mouse events through its
integration device, but its debugger pauses emulation while those commands are
sent. In that probe, the candidate cursor words stayed at `(160,100)`, and no
`DS:92CE` event write was observed. This does not prove that the original INT
33 path received motion. A separate guest-side integration-I/O sequence during
unpaused CAPPO execution kept the map transform unchanged after relative X/Y
motion, then changed `(8,72,56)` to `(8,32,67)` on button-down. That confirms
the emulator's guest-I/O route can trigger a map action, but it does not prove
physical mouse delivery or identify marker-reveal controls. Verify the normal
captured-window mouse path while emulation runs before treating it as player
input parity.

A read-only breakpoint at `CS:DC42` confirmed the limitation: both an INT 33h
position request for `(234,80)` and relative integration motion `(74,-20)`
still delivered `CX=160`, `DX=0x0164` to CAPPO (pointer `(160,100)` with the
button-down flag). The DOS driver reported the requested pointer location in
the first probe, but CAPPO's dispatcher did not receive it. These guest-I/O
events therefore establish button delivery only; they cannot be used to
identify a screen-coordinate control hitbox.

A read-only disassembly of the live Mission 0001 code at `CS=0x0824` clarified
the reveal gate. `CS:DC42` dispatches to `CS:E2E4` only when the high byte of
`DS:92CE` is `0x5B`. `E2E4` first refuses to overlap an active reveal, clears
the pending component event, then searches the eleven marker-type mask words
at `DS:1456` for the first type not yet present in the discovery mask
`DS:92F2`. It copies that type's point from the original `DS:93F4` table,
initializes the reveal coordinates, sets `DS:98F0=1`, and enters the normal
point-lookup path at `CS:D5C6`. This identifies what the animation routine
does, but not which player control supplies the required `0x5B` event.

The native reveal interpolation now ports `E1A1/E386`. It computes signed
16.16 steps from the wrapped coordinate differences and advances up to 30
substeps per update. Completion occurs on the decrement after the final
substep. The optional local check
`python3 tools/verify_captive_reveal.py LOCAL_CAPPO_EXE BUILD/test_captive_navigation`
compares initialization and updates with the original instructions using
Unicorn. The player-facing reveal drawing and input timing are still pending.

At authentic orbit phase 6, IRQ1 scan probes of Space, Tab, keypad 0, the
four cursor arrows, and zoom in/out left `DS:92CF`, `DS:92CE`, `DS:92F2`, `DS:98F0/98F2`,
and the landing coordinates unchanged. A guest-I/O mouse click aimed at a
candidate component rectangle moved CAPPO's map cursor but also left the
event and reveal fields unchanged. The diagnostic route supports opt-in
`CAPPO_PROBE_ORBIT_SCANS` and `CAPPO_PROBE_ORBIT_MOUSE` sequences; these are
original input events and report the resulting CAPPO state. They do not
authorize a LAND attempt while point data remains `FFFF`.

A fresh Mission 0001 phase-6 run also sent raw scan `0x53`. CAPPO stayed in
phase 6; `DS:92CE/92CF`, discovery, reveal, and landing data did not change.
Ship direction and movement values advanced slightly, so this scan is not
evidence of a Delete/left-click UI action or a landing-marker reveal.

Static input-dispatch analysis identifies scans `0x3B`–`0x3E` (F1–F4) as
component-group selection: CAPPO passes indices 1–4 to its component selector.
A live F1–F4 sweep reported selected component groups 1–4 with record bases
`0x8DC7`, `0x8ED5`, `0x8FE3`, and `0x90F1`. Each group's ten rectangle event
slots had only slot 0 initialized to `0x6300`; the remaining slots were zero.
The corresponding ten-entry component event lists contained no `0x5B` byte
candidate. Every snapshot kept `DS:92CF=0`, discovery mask `1`, reveal
inactive, and landing data `FFFF/FFFF`. The verifier's
`CAPPO_PROBE_ORBIT_COMPONENTS_EACH_SCAN=1` mode captures the list after each
scan in one authentic route run. This rules out these four initialized group
lists as the source observed in this route, but does not identify the separate
input path that supplies the `0x5B` reveal event.

A follow-up dump now checks all 24 four-byte component-state records at each
selected group base, matching the extent initialized by CAPPO's `D7FC` loop.
The four F1–F4 snapshots had no `0x5B` high byte in any of those records; slots
10–23 were all zero. Their separate ten-entry event lists also remained free
of `0x5B`. This closes the unexamined tail of the initialized component-state
table for the Mission 0001 phase-6 route, without identifying another event
source or establishing a landing target.

The initializer itself switches to `DS=0x0E3F` before calling `D7CC`, while
the phase-6 navigation/event state is at `DS=0x1663`. The fixed four-group
range initialized by `D7FC` was therefore also read directly from `0x0E3F` in a
fresh phase-6 route. None of its 96 four-byte state records had `0x5B` in the
event byte checked by `D84E`. This closes the segment gap for those initialized
records; it does not identify a different source for the reveal event.

A separate static path at `CS:7C69` selects `SI=DI+0x86+CX` and jumps to
`CS:9043`, whose `CS:90C8` event dispatch reads the selected record's byte
`[SI+1]`. At the phase-6 checkpoint, the two possible selector bytes at
`DS:group+0x87/0x88` in each of the four `DS=0x0E3F` groups were
`00/0A`, `D3/87`, `33/D6`, and `00/00`; none was `0x5B`. This rules out those
selector bytes in that checkpoint, but does not prove that `CS:7C69` is the
only caller or that its backing records cannot change under another action.

The route verifier can arm an alternate code breakpoint with
`CAPPO_TRACE_MOUSE_DISPATCH_OFFSET=hhhh`; the default remains `DC42`. This is
useful when the guest mouse input is scheduled by the diagnostic TSR during
timer-driven execution. A manually sent `CAPPO_PROBE_ORBIT_MOUSE=MOUSE_DOWN`
is delivered while the debugger is paused and reaches the normal `DC42`
dispatcher before the later `7C69` component path, so selecting `7C69` for
that probe does not test the component hitboxes. The observed `DC42` snapshot
reported `CS:IP=0824:DC42`, `DS=1663`, and registers `AX=0000`, `BX=00A0`,
`CX=0164`, `DX=FA00`, `SI=FA00`; the follow-up phase-6 dump had cursor
`(20,103)`, no point metadata, and no landing request. This is diagnostic
input-path evidence only and does not authenticate a landable location.

A local code cross-reference found seven direct stores to `DS:92D6` in the
authenticated CAPPO image. The only constant `0x5B` store is at `CS:7849`
(the `mov [92D6],ax` at `CS:7849` follows `mov ax,0x5B` at `CS:7846`). Its
`CS:6FB1` caller dispatches dungeon map cell code `0x2E` to `CS:7811`; the
branch additionally checks the interaction counter, current cell against two
records at `DS:601D`, and the result of `CS:B444`. The other direct stores
copy `DS:92CF` or event/component records, derive a value from a runtime call,
or set the separate `0x1E` event. This narrows the literal source but does not
show how the game reaches that dungeon interaction or whether another runtime
record can supply the same event. The path is not a verified orbit control or
landing action.

A local inspection of `B444` confirms that it opens a selection dialog and
returns the selected result. Its caller at `7811` clears a position record and
sets the `0x5B` event. This does not establish a return-to-holomap transition.
Consequently, Enter on the landing cell is not treated as a native departure
command. The full departure path remains to be verified.

The phase-6 mouse dispatcher takes a different path when `DS:92CF` is not
`0x5B`: `CS:DC42` calls `CS:D539`, which transforms the pointer into the
holomap cursor, clears the candidate point/landing words, and calls the map
point lookup at `CS:D5C6`. That path does not enter the dungeon cell dispatcher
at `CS:6F53`. Thus the `CH==0x2E` cell branch is not an orbit click action; an
independent event source is still required before the reveal dispatcher can
run.

The follow-up keypad 8/2 scans moved the cursor from `(76,92)` to `(76,96)`
and back; keypad 1/3 changed map scale `7→8→7` and restored the cursor to
`(76,92)`. Phase 6 and discovery mask `0x0001` remained unchanged; event words
`92CE/92D6/92D8` stayed zero, reveal remained inactive, and landing data stayed
`FFFF/FFFF`. Keypad 9 remained withheld.

At that same phase-6 checkpoint, the global ten-rectangle table at `DS:9B76`
was present, but both the selected-component word `DS:8DB7` and component
record-base pointer `DS:8DC1` were zero. That only describes the sampled
holomap DGROUP and instant; bytes at its null base are unrelated and must not
be interpreted as event IDs. It does not show whether corresponding records
exist in another DGROUP. The route verifier's
`CAPPO_PROBE_ORBIT_COMPONENTS=1` option reports these pointers and decodes
component event words only when the base is nonzero. The unpacked local
CAPPO.EXE has only two direct stores to `DS:8DC1`: the selection path at
`CS:6A59` and the renderer path at `CS:A27A`. The selection path computes the
record base from the selected-component index; the renderer later consumes
that record. Both routines were reached with dungeon DGROUP `0x0E3F` in the
static/runtime analysis, so those writes do not establish how holomap mouse
events are initialized. The global rectangle table alone remains insufficient
to assign hitboxes to orbit controls. Indirect writes have not been
exhaustively ruled out. A
read-only DOSBox-X memory-change watch on `DS:8DC1`, armed after CAPPO handoff,
observed no value change during startup map interaction, point-1 selection,
the 10,000-tick transit, or arrival at phase 6; the final pointer remained
zero. `CAPPO_TRACE_COMPONENT=1` enables this watch in the live route verifier.
This establishes that the sampled navigation-segment word stayed zero during
the tested route. It does not rule out writes that preserve zero, another DS
bank, or another navigation-specific event path. Follow the event source in
the navigation dispatcher instead of treating the dungeon component records
as orbit controls.

A timer-scheduled guest probe tested candidate Pyramid-button coordinates
during normal, unpaused orbit execution. The first request `(454,188)` was
outside the profile's configured 320×200 mouse range and is not hitbox
evidence. A corrected request `(227,94)` was clamped by INT 33h readback to
`(226,94)`. Both clicks left CAPPO's map cursor at `(20,103)` and left
`DS:92CE=0`, `DS:92CF=0`, discovery mask `1`, landing request `(0,0)`, and point
data `FFFF/FFFF`. The in-range click reached CAPPO's map cursor path but did
not establish a Pyramid-button hit or identify the `0x5B` event source. The
read-only `DS:92D6` watch also recorded no event-scratch write during that
click. The probe's TSR clock advanced at a different rate from the harness's
VRT count; its timer threshold was calibrated from the preceding run's
observed final tick count, and the final CAPPO dump confirmed phase 6 when the
click completed.

The disassembled input helper clamps pointer-like values to 0–304 by 0–198 at
`CS:001C/001E`, and `captive_dos_pointer_decode()` exposes those candidate
words from a complete memory dump. The active Mission 0001 CPU uses CS
`0x0824`, but the debugger-backed integration-mouse probe left those words at
`(160,100)` after its dx/dy events even though the VGA dumps changed. That
probe therefore does not establish that these words are the live cursor state
or that injected mouse motion changed CAPPO's selection. Native keyboard
pan/zoom input updates the separately verified view transform, but the native
renderer does not yet project the star map or connect pointer selection to a
destination.

Static analysis identifies the separate holomap transform at the active
navigation state's `DS:92DA/92DC/92DE` (scale and two map offsets). In the
verified Mission 0001 DOSBox-X snapshot, this live state uses `DS=0x1663`;
this is distinct from the dungeon DGROUP segment `0x0E3F`. CAPPO initializes it to
`8,0x48,0x38`. A same-session hardware-input check measured keypad 4 changing
X from `0x48` to `0x4C`, keypad 6 changing it back to `0x48`, keypad 8 changing
Y from `0x38` to `0x3C`, and keypad 2 restoring it to `0x38`. The fixed screen
cursor means the map offset moves opposite to the selected map direction.
CAPPO's compositor also
reads the adjacent word `DS:92E0` as its tracking value while selecting and
composing the scale-dependent symbol/vector streams. `captive_dos_navigation_decode()`
now returns that word with the transform so a captured navigation state keeps
all four adjacent values together. A local live probe confirmed these four
offset transitions while `CS:001C/001E` stayed fixed. Zoom probes also
confirmed keypad 3 scan `0x51` changes scale `8 -> 7`, keypad 1 scan `0x4F`
is unchanged at the scale-8 limit, and scan `0x4E` does not zoom. The native
action mapping now uses the verified keypad-3 scan `0x51`.
The transform decoder is still not a complete map renderer: scale-selected
symbol and marker composition remain to be ported before the native map has
full visible navigation parity. The live-session path is a diagnostic bridge
to CAPPO, not the native player navigation requested for OpenCaptive.

## CAPPO vector-symbol data path

The hash-verified local `CAPPO.EXE` contains CAPPO's vector glyph tables in
its `DS=0x0E3F` data group. `captive_cappo_navigation_glyphs_from_exe()`
unpacks the EXE in memory and decodes each glyph using the live style selector
from `DS:C446`; it writes neither the executable nor extracted vectors to
disk. The independent runtime decoder reads the same data in the live Mission
0001 segment `DS=0x1663`. In the unpacked drawing routine, CAPPO maps an
uppercase letter or digit to an index, reads a word pointer
from `DS:CAD8 + index*2`, then walks that symbol record as 16-bit selector
offsets terminated by `FFFF`. For each selector it adds the current style
offset from `DS:C446`, reads a vector-list pointer through `DS:CD50`, then
consumes a signed count followed by signed `(x,y)` word pairs. The routine
adds each pair to the transformed symbol origin and plots within a 144×112
map work area. A local scan can decode vector entries for 17 even-number
selectors from `0x0000` through `0x0020`; at the observed live styles 2 and 4,
36 letters and digits decode while the colon does not. A live centered-cursor
zoom sweep from scale 8 down to 0 and back kept `DS:C446=4` and
`DS:92E0=0`; all 36 glyphs and 518 vector points matched at each observation.
The point-1 route setup at scale 7 instead produced `DS:C446=2`, and all 36
glyphs and 873 points matched that style too.
Thus zooming alone does not refresh the style selector in this state; rendering
the panned map text selected another original vector style.

A local scan of the active `CS=0x0824` code found the `DS:C446` write at
`CS:D2B6` inside CAPPO's vector-text compositor. The writer stores `CX` after
the compositor chooses a scale-dependent text path. In its high-scale branch,
the code subtracts six from the zoom value before the shared style calculation,
which agrees with the observed style 4 at scale 8 and style 2 at scale 7. The
native port can now decode each selected style from the local EXE without
embedding vectors. `captive_navigation_exe_check --styles CAPPO.EXE` reports
which selectors have decodable records and their aggregate vector counts.
`captive_navigation_exe_check --transit-tables CAPPO.EXE` separately verifies
that the authenticated local image yields all sixteen direction thresholds
and twenty-six movement thresholds in monotonic order; it withholds their
values from output and writes no extracted data.
`tools/verify_captive_navigation_styles.sh` checks static/runtime glyph parity
at every observed zoom value through a centered-cursor sweep; it does not claim
that each zoom value refreshes `DS:C446`. A fresh sweep also matched all 150
generated navigation points, both nine-entry point callbacks, and all eight
pixel masks at every scale from 8 down to 0 and back. The native port still
needs CAPPO's label/origin selection, callback composition, and render ordering
before these glyphs and point layers can form a complete map.

CAPPO's map compositor also iterates two raw point arrays at `DS:93F8` (50
entries) and `DS:94C0` (100 entries). Its `DX=0x31/0x63; dec DX; jns` loops
include the initial value, and the byte extents end exactly at `DS:94C0` and
`DS:9650`. Its scale-specific path arithmetic-shifts
each signed coordinate by the current scale, adds the `92DC/92DE` map offsets,
then dispatches through a scale-selected plot routine. The native analysis API
now decodes both lists without assigning guessed star/planet meanings and
reproduces that signed projection and the visible 144×112 bounds. Identifying
the callback composition and its final VGA parity are still required before
these points can be used in the player-facing map. The unpacked CAPPO listing
distinguishes the `0xD34C` coordinate projection instruction, the scale-8 point
plot callback at `0xD74C`, and the separate marker callback at `0xD38A`.
`0xD38A` first checks bit 0 of `DS:5E8C`, clips to
`x<=0x8f,y<=0x6f`, and writes palette `0x1f` at `y*160+x` when `CS:000A == 0`.
In planar mode it looks up the VGA bit mask at `DS:144E + ((~x)&7)` and ORs
that bit into the four planes at work-buffer offsets `0`, `0x08c0`, `0x1180`,
and `0x1a40`. The native `captive_dos_navigation_marker_plot()` follows that
operation. The separate `0xD74C` plot writes the caller's color in chunky mode;
in planar mode it reads a bit mask from `DS:144E + ((~x)&7)` and the four-plane
color pattern from `CS:10AD+color`, then overwrites that pixel in each plane.
`captive_dos_navigation_pixel_plot()` follows the scale-selected plot routine.
Tests cover the marker enable gate, colors, planar masks, clipping and
neighbor-bit behavior. The diagnostic point-set compositor also tracks pixel
coverage separately from palette values, so a plotted black pixel overwrites
the copied VGA frame correctly; it resolves the four planar work-buffer
planes when `CS:000A` selects planar mode. This corrects an earlier offset and
write-mode interpretation. The scale-selected callbacks still need to be
composed and compared against a live CAPPO frame before claiming rendered
pixel parity.

The callback tables are live words at `DS:C474` (set A) and `DS:C488` (set B),
with nine entries for scales 0 through 8. `captive_dos_navigation_callbacks_decode()`
now reads them without converting offsets into semantic labels. The local
Mission 0001 dump at scale 8 selected runtime offset `D34C` for set A and
`D532` for set B. With the observed `+0x400` mapping from runtime offsets to
the unpacked listing, those are `D74C` (pixel plot) and `D932` (`RET`),
respectively. Thus the two coordinate arrays do not share one drawing callback
at the opening scale: set A plots the base points while set B's callback does
nothing. The separate routine beginning at `D933` is not the callback selected
by that table entry. Other scale entries select different handlers and still
need full composition and framebuffer comparison before native map rendering
can replace the reference image.
The hash-checked local `CAPPO.EXE` also contains both complete nine-entry
callback tables and the eight VGA pixel-mask bytes. The local EXE/runtime
comparison now checks all 18 callback offsets and all eight mask bytes against
a fresh Mission 0001 memory dump; all 26 values matched. CAPPO's point-plot
routine reads the live color byte at `DS:C440`; it remains runtime state rather
than static extracted data.
The two point passes initialize that byte at `CF18` and `CF08` to `0x11`
and `0x14`. The native loader now maps the corresponding color-table
entries to the observed VGA palette bank, yielding indices 17 and 20.
The renderer uses these colors for each pass when the data is available.
The reference image still supplies the background and its removal heuristic.
A same-session pan comparison remains unsuccessful, so full frame parity
is unverified.
`captive_dos_navigation_point_set_plot()` now composes a list only when its
active scale selects the recovered `D74C` pixel callback, or returns unchanged
for the verified no-op callback. At scale 8 this renders set A with the
original color index and applies enabled marker overlays, while set B is a
no-op. It also reproduces set A's scale-6 `D738` wrapper, which invokes `D74C`
for the center, left, and upper-left pixels. These are verified point layers,
not a complete holomap composition.

The remaining scale callbacks are not simple alternate pixel sizes. A fresh
local DOSBox-X code-memory dump disassembles the set-A/set-B callback family:
runtime offsets `D4BF`, `D4A4`, `D489`, and `D46E` select symmetric
symbol patterns from CAPPO DGROUP tables beginning at `C616`, `C5E8`, `C5D2`,
and `C5C6`. D456 plots twenty coordinate pairs from `C576` through D3DF.
`D3C7` plots an eight-point pattern from `C556`. These
handlers then enter the shared `D710` continuation, which also reads live
point metadata, map scale, and color state. The native port must reproduce
that continuation and the table-driven patterns from the authenticated local
EXE before the other scales can be rendered. The native decoder handles
`D3C7`'s eight-point pattern at scales 3 and 5, and `D46E`'s six-word
symmetric pattern at scale 3. At scale 3, the observed
`C442!=0, C444=0x97` state makes `D710` return before labels for both callback
layers. At scale 5, `C442=0, C444<=0x95` makes the `D3C7` callback return at
its `BX=10` label-stage check. Other `BX`, `C442`, or `C444` values continue
through point-metadata, pattern, or label handling. The native scale-5 path now handles the observed `C442=0xFF,
C444=0x96` continuation. D710 selects the fixed label, and D29B plots
one dot per non-space character at this style. The label, spacing,
offsets and color mapping are read from the authenticated local executable.
At scale 5 the callback table selects D3C7 for set A and D34C for set B.
The set-B layer therefore plots one pixel per point without the eight-point
pattern or label. A regression test checks that the pattern does not spill
into the set-B layer.
The native D456 renderer now reads both words of each coordinate pair.
At scale 4 with C442=FF/C444=96 it also draws the fixed D710 label using
the corresponding spacing and offsets from the local executable. The
snapshot diagnostic rejects this label continuation until it can render it.
At scale 2, the second pass uses D338 for each non-space style-6 character.
D338 falls through to D348 and plots a 2-by-2 square. The same primitive
is used by the scale-4 fixed label. In chunky mode D34C writes palette index
0x18 directly. The local `verify_captive_fixed_label.py` probe compares
both fixed-label styles with the emulated original routine.
The other scale-5 states remain gated. A local instruction-emulation check
matched the label positions at six locations, including clipping boundaries.
This verifies label geometry. The native background and point colors still
lack full VGA parity. A paired live scale-5 comparison remains different.
Synthetic tests validate the scale-3 callback offsets and
clip bounds. A fresh local,
read-only scale-3 DOSBox-X capture also matched exactly across the 144x112 map
work window after the callback layers were composited over that same capture's
VGA frame. This verifies the callback pixels, not a native reconstruction of
the underlying map background. The local code dump was temporary; no
extracted game data is part of the repository.

`holamap_render_cappo_points()` is a diagnostic framebuffer adapter for a
caller-owned, complete DOSBox-X memory image. The diagnostic adapter can
compose recovered Mission 0001 callback pairs over that dump's original VGA
frame. `--callback-frame` in the local pan-check tool compares the result's
map work window against the same dump; the read-only zoom sweep requires exact
parity at scales 0, 1, 3 and 4 and records scales 2, 5–8 as open. The
scale-3-specific `--scale3-frame` option remains an alias with the additional
scale-3 assertion. Unsupported callback pairs, unresolved `D710` branches,
scales, or framebuffer sizes fail closed.
This makes the recovered pixel operations inspectable through the normal
320×200 framebuffer, but it does not provide native mission data, a
reconstructed background, or a full player-facing map renderer; the native
navigation view remains incomplete.

The optional local `tools/verify_captive_navigation_labels.py CAPPO.EXE`
compares the native name generator with D681 in Unicorn. The check covers
fixed labels, word boundaries and 2,000 deterministic random seed/code pairs.
It reads the executable locally and keeps generated tables in memory.

## Seeded point-set generation

The original `0xDC24` initialization calls `0xDD8D` and `0xDD47` to create the
two coordinate lists before projecting them into world coordinates. Native
code now reproduces that PRNG, rejection sampling, coordinate lookup formula,
and the 50 A / 100 B point records. The eight B-set displacement pairs are
inputs to the generator. `captive_cappo_navigation_data_from_exe()` reads the
seed and vectors from the verified local CAPPO.EXE v1.06, unpacking its LZEXE
load module in memory. It checks the original packed executable's SHA-256 and
never writes the executable or extracted data. Only Mission 0001 is currently
loaded into the native holomap state.

`captive_navigation_points_check MEMDUMP.BIN [DS]` compares a generated result
with the point lists in one complete local DOSBox-X dump. A fresh Mission 0001
startup dump matched all 50 A points and all 100 B points. The additional
`captive_navigation_exe_check CAPPO.EXE MEMDUMP.BIN [DS]` gate loads those
inputs from the local executable and also matched all 150 points. The resulting
point sets are now retained in native Mission 0001 holomap state, but are not
yet connected to the renderer. They do not supply CAPPO's map background,
marker discovery state, symbols, or arrival and landing behavior.

A local `CAPTIVE.BAT 1` run with the normal 240-tick intro pacing reached the
opening Mission 0001 holomap at `DS=0x1663`, scale 8, offsets `(0x48,0x38)`.
The live VGA point pixels establish the work-window blit origin `(3,35)` and
the source-color mapping `0x14 -> VGA index 0x10`. Rendering the recovered set-A
points and set-B no-op over that dump's VGA frame produced a byte-identical
320×200 output. This verifies the opening point layer's position and colors;
the copied background still comes from CAPPO, so it does not verify a native
background, cursor, or zoom composition. The dump and extracted files were
temporary and remained local.

Each coordinate list has a parallel four-byte metadata list at `DS:9650` and
`DS:9718`; CAPPO reads the type byte at record offset 3. For nonzero types, it
tests the corresponding word at `DS:1456 + (type-1)*2` against the live mask
at `DS:92F2`. A matching type is drawn as a marker only when bit 0 of
`DS:5E8C` is set. The decoder now exposes the raw type and implements these
mask gates without assigning names to the types. A local start-state check
confirmed 50 and 100 coordinates, all in bounds at scale 8; the marker mask
did not enable any of the tagged points in that captured state.

The native point generator now also ports CAPPO's `D85E` type assignment and
`D892` marker-offset generation from the same random stream. It keeps marker
offsets, flags, and types alongside the generated A/B coordinates. The
read-only local runtime checker now compares both coordinate and metadata
records; a fresh Mission 0001 dump matched all 150 points and all 150 metadata
records. The Mission 0001 LAND predicate uses those generated records with
CAPPO's signed cursor-to-point conversion and exact unsigned `DDEF` residual
checks. It no longer treats screen-space proximity as proof of a landing
marker. Executable data remains loaded from the user's local game files.

The native map now draws discovered markers at the projected point origin for
the simple scale-6 through scale-8 callbacks. A local check confirmed that
the first ten original type masks match the native discovery bits. The native
map uses its discovery mask while the map is open. Full framebuffer parity
with the original marker-enable state remains unverified, as do the other
zoom callbacks.

Black opening pixels are valid colors and no longer disable native panning.
For local diagnostics, set `CAPTIVE_PAN_SAME_SESSION=1` when running
`verify_captive_holamap_pan.sh` to compare against the opening VGA frame from
the same session. The checker reports differences between that frame and the
reference PNG separately. A same-session run still showed map differences
after a single pan, so full visual parity remains open.

`captive_dos_navigation_glyph_decode()` now follows that table chain from a
caller-owned 1 MiB DOSBox-X memory image. It returns signed point coordinates
and marks the first point in each independent selector group. This decoder is
an analysis/rendering primitive only; the native holomap does not yet compose
these glyphs into a navigable map or use them to synthesize a route.
`captive_dos_navigation_glyph_plot()` applies CAPPO's point addition, unsigned
144×112 clipping, and 160-byte work-row stride to a caller-owned byte buffer;
it reproduces the glyph pixel operation without drawing lines between points.
A local DOSBox-X start-state check decoded every letter and digit occurrence
in `CAPTIVE MISSION 0001` from `DS=0x1663`; together they contain 231 points.
The temporary memory image was removed after the check; only the aggregate
point count is recorded here.

A local Mission 0001 dump showed `DS:C920` beginning with `CAPTIVE MISSION
0001`, `DS:CAD8` containing the symbol-record pointers, and `DS:CD50` the
vector-list pointer table. The dump was held in a temporary directory and
removed after inspection; no game data or runtime dump is stored in the
repository.

The recorded Mission 0001 coordinate is only one part of CAPPO's navigation
state. A live DOSBox-X run can display the target coordinate while CAPPO is
still in its `FLIGHT PATH SET` phase; that is not evidence of arrival and must
not be used to enter Orbit. The native bridge therefore requires the complete
authenticated CAPPO Orbit VGA handoff, not merely a coordinate or marker
match. This is an exact source checkpoint, not a generated green marker or a
procedural map update.

The live route verifier now checks the target before input, delivers the real
keypad-7 scan through DOSBox-X's AT keyboard path, and requires a changed full
runtime dump. An extended 2,400 original-timer-tick observation after that
action still matched neither the authenticated orbit nor landing frame. The
route action is therefore distinct from arrival, and more original navigation
input must be recovered before the native flow can advance.

A later local probe selected Mission 0001 point 1 and authenticated CAPPO's
phase-6 orbit message, but it did not identify a holomap cell lookup. In that
holomap segment (`DS=0x1663`), the candidate `DS:5E80/5E82` coordinates and
`DS:601D/601F` position words were zero; reading `DS:7CB3` at `(0,0)` produced
`0x00`. Those offsets are segment-relative, and `DS:7CB3` is separately
established as the dungeon map only in the dungeon DGROUP (`DS=0x0E3F`). The
zero byte therefore does not reveal the holomap cell format or the marker
trigger. The probe was stopped after DOSBox-X stopped acknowledging timer
batches; no game data was changed.

The zoom captures are:

- `<data-dir>/reference-frames/holamap-zoom-out.png` — `NUMPAD 1`
  (`4f2dbe1f997fcbd22c5bb029cf3afd8685f5f8ef1177c9868ec5c4e6b08102bc`);
- `<data-dir>/reference-frames/holamap-zoom-in.png` — `NUMPAD 3`
  (`40330335de7d8daa76e2d634680f1c630be834cfb27f53951812815660c39303`).

The reference set contains real CAPPO frames captured during separate
DOSBox-X sessions. It is not, by itself, proof that one replay completed the
whole route; a replay gate must authenticate each transition from the current
CAPPO VGA surface before OpenCaptive changes phase.

- `<data-dir>/reference-frames/holamap-target.png` — the source-authenticated Butre-route
  navigation frame, where the green point identifies the planet destination
  (`b068a7b898db1b9db78bab52b700a57d4248d7b2038758a5eb73d96dd0697362`);
- `<data-dir>/reference-frames/orbit-reference.png` — the original orbit view after
  `ORBIT` reaches that target (`4f483a01a6cca9f9aafa2e740294ec160c0b42a2d68f27086c4eb4e9a6495caa`);
- `<data-dir>/reference-frames/landing-transition-reference.png` — the original landing
  transition after selecting the white point and pressing `LAND`
  (`2b837877f712ad70b195c0b3c45a0925eb28354e074e4d7a4ffb840e92b78205`);
- `<data-dir>/reference-frames/landed-dungeon-reference.png` — the original land-level
  dungeon frame, with terrain rather than water
  (`df8f1e669072e84edfbc85af26a698c8bb34eb690900ef6083cbf07eca087939`).

These are complete source checkpoints for comparison and reverse-engineering;
their presence does not make them transitions in the native game. OpenCaptive
does not select the Butre-route frame based on a local cursor coordinate. A
second Orbit button press or keypad-7 command is not treated as arrival: the
DOSBox-X reference run can remain on the holomap with CAPPO's `FLIGHT PATH SET`
status even after the displayed coordinate reaches the recorded target. The
native player flow still needs the CAPPO navigation-state and map-projection
decoder before these checkpoint frames can be connected to flight, orbit or
landing. The landed surface remains a real checkpoint, not a substitute for
the native dungeon state.

The native diagnostic path keeps the landing transition open until a live
CAPPO/DOSBox-X handoff proves the landed state. It does not use a wall-clock
delay to turn captured frames into false runtime events. A reloaded dump is
accepted only when its complete VGA surface exactly matches the tracked orbit
or landed checkpoint; partial frames and guessed memory fields are rejected.

The DOSBox-X verification sequence used for the current reference is:

1. Run `CAPTIVE.BAT 1` from the directory containing the supplied `CAPPO.EXE`;
   the batch file passes the mission argument through to CAPPO.
2. Select VGA, then the original sound and music devices.
3. Allow `INTRO.EXE` and `FILEPLAY.EXE` to finish; FILEPLAY uses its own IRQ1
   scan-byte field at `CS:0027`, so the original space-bar make code is
   `0x39`, not a BIOS-buffer character. CAPPO then opens on its original
   continuation surface. Send the documented DEL/left-mouse action (`0x53` in
   CAPPO's relocated IRQ1 queue) once to enter `CAPTIVE MISSION 0001` in the
   real navigation view. Sending a keypad scan before this continuation is
   consumed tests the wrong CAPPO phase. The first live frame after this
   handoff is the original Mission 0001 navigation/map surface, not a
   generated dungeon or a locally fabricated planet view.
4. Fly using CAPPO's real flight controls until CAPPO itself reports arrival;
   the displayed coordinate and the green/red map markers are useful evidence
   but are not sufficient on their own. Only then press `ORBIT`. In the Orbit
   view the white circle is the valid landing point. Press `LAND` and wait for
   the land-level frame. If a landing shows only water, it is the wrong point
   and must not be accepted as Captive mission data. OpenCaptive must not
   invent either marker; both must come from original media/data.

   The live bridge sends each original XT make scan together with its matching
   break scan. CAPPO keeps a pressed-state bit for these controls, so sending
   repeated make bytes alone is not equivalent to a physical keypad and can
   silently ignore later route steps.

All four checked-in frames were captured from the supplied CAPPO runtime in
DOSBox-X and reduced with nearest-neighbour sampling. Do not replace them
with generated art, generated terrain, a mockup, or a guessed landing point.

## Verified Mission 0001 landing selection

The diagnostic's earlier 144×112-pixel search missed valid logical cursor
coordinates after zoom. `check_captive_landing_candidates.py --projected
SCALE` now inverts DDEF's marker projection for CAPPO's original point-table
entries and reports reachable cursor positions. With
`CAPPO_PROBE_ORBIT_PROJECTED=1`, the live verifier uses seven original zoom-in
scans, then the original pan scans; it does not write point or landing fields.

A fresh `CAPTIVE.BAT` run reached phase 6 after 2,160 original ticks. At scale
0, CAPPO resolved the selected point and its keypad-9 LAND action wrote a map
and player state into its relocated runtime data segment. The strict fixed
DGROUP (`DS=0x0E3F`) handoff decoder still rejects this state, and the full VGA
comparator does not match the checked-in landed reference. These are distinct
facts: CAPPO produced a live dungeon map, but the complete GM parameter and
player-entry checkpoint has not been authenticated.

OpenCaptive's managed emulator now scans for a unique runtime segment by
matching both original point tables and both CAPPO callback tables against the
local executable. After LAND, F11 imports the map only if its structure and
player cell pass the existing snapshot checks. The native renderer displayed
that snapshot; an actual snapshot save/load round trip preserved its map and
position, and at least one adjacent move succeeded. The import keeps GM
parameters and entity data unresolved, so this does not establish combat or
full campaign parity. The normal native path still uses its separate GM
generator handoff.


## Native renderer comparison

The local diagnostic below compares the application's point renderer against
a paired CAPPO VGA capture. The opening dump must be from the same Mission
0001 session at scale 8. The target dump may be a subsequent pan or zoom.

```sh
build/captive_holamap_pan_check --native-frame LOCAL_CAPPO.EXE OPENING_DUMP TARGET_DUMP
```

The check uses the project's indexed VGA palette for both frames and reports
differences in the 144×112 map window. It reports missed and extra changes
relative to the opening frame. It exits unsuccessfully when pixels differ.
This is a diagnostic of the native point renderer using the opening VGA frame
as its background. It does not verify the application's PNG reference or
the rest of the screen.

With `CAPTIVE_PAN_SAME_SESSION=1`, the pan verifier also reports the best
small translation of nonblack map pixels, the bounds of changed pixels and
the four most frequent indexed palette transitions. These measurements help
distinguish a translated image from changes in the rendered layer. They do
not establish point parity or relax the pixel comparison. A local scale-8
right pan showed 1,492 changed map pixels and a best translation of `(0,0)`.

A local zoom sweep found zero differences at the unchanged opening scale
and differences at scales 7, 6 and 5. In particular, indexed black pixels
at projected opening positions cannot provide a reliable source of point
colors. The native renderer still needs source-backed color handling and
the scale-5 metadata continuation before these zooms can be considered
pixel-verified. Keep captures local and remove them after checking.

### Local reference integrity

The four navigation checkpoints are read from `reference-frames` under the
configured local data directory. The loader verifies their SHA-256 digests
before decoding. Missing or modified checkpoints are rejected and reported on
stderr. The digests identify the previously verified captures and do not
contain image data. Original captures must remain outside the repository.

When Little CMS 2 is available through pkg-config, verified reference PNGs
with an embedded RGB ICC profile are converted to sRGB for display. The
original bytes are verified before conversion. Ordinary PNG assets retain
their decoded values. Builds without Little CMS, or with
`-DOPENCAPTIVE_COLOR_MANAGEMENT=OFF`, display the decoded reference values
without profile conversion. Pixel comparisons should account for this setting.

### Marker assignment collisions

CAPPO D85E retries when a randomly selected marker record is already occupied.
The native generator now does the same, preserving the random stream for
D892's marker offsets. A local instruction-emulation comparison matched all
150 coordinates and 150 metadata records for 57 seeds, including zero and
seeds that exercise collisions. The unit test covers a collision seed.
This verifies point generation for supplied seeds. The campaign transition
still needs to supply the correct runtime seed for subsequent destinations.

### Native zoom diagnostics

Set `CAPTIVE_NATIVE_STYLE_DIAGNOSTICS=1` when running
`tools/verify_captive_navigation_styles.sh` to compare native output with
each open zoom level. The diagnostic reports whether point composition was
active, live coordinate matches, visible point counts and VGA differences.
It also reports palette indices for changed pixels. The sweep keeps its
captures in a temporary local directory and removes them on exit.

In the centered sweep, both generated point sets matched the live coordinates
at all sampled levels. At scale 2 no point origins were inside the visible
window, yet 1,375 pixels differed from the opening frame. Most changes used
palette index 16, which is black. This evidence narrows the next investigation
to the redraw and erasure of the work window. The full composition remains
unverified. The optional diagnostic reports differences without failing the
glyph sweep.

The diagnostic also bins changed pixels by their distance from the nearest
projected origin, using both the opening and target views. At scale 2, 955
changed pixels lie within 16 pixels of an opening origin and 420 lie farther
away. All 1,375 lie farther than 16 pixels from a target origin. These counts
describe the sampled frame pair and do not establish which drawing operation
caused each change.

### Restoring navigation from a seed

Native Captive stores the raw navigation seed in the existing save seed
field. Reset regenerates the point sets from that word and the authenticated
local displacement table. Flight uses the same point set as selection.
The opening reference's point coordinates are retained separately so that
the renderer can remove the correct source pixels when the seed changes.

New native maps initialize the symbol mode and limit to the observed opening
values `FF/96`. Zoom levels 6–8 retain that state until a zoom style writes
new values. Restoring a view without saved symbol fields uses the same
defaults; explicitly saved, valid older values are retained.
The static reference background and incomplete zoom rendering remain
limitations. The campaign transition still needs to update the seed from
CAPPO's verified transition conditions and authenticate each landing handoff.

### Surface selection and campaign handoff

The normal CAPPO E240 selection path computes a world ID as the 16-bit
sum of seed × 11 and marker type minus one. Its route word uses the low
nine seed bits × 150 plus the zero-based point index. The point flags
select action 1 or 2. A negative surface ordinal or a missing marker takes
a different path, which this helper rejects.

The native first-base landing now obtains its world ID and seed through this
calculation. A local instruction-emulation comparison matched the three
derived words for 100 synthetic inputs. The later GM handoff can transform
these values, so the first-base GM parameters remain independently verified.
The general surface-selection UI and subsequent base handoffs remain open.

## Native landing target resolution

The native landing resolver searches the original A and B point sets in
CAPPO order, applies the typed marker projection gate, and derives the surface
selection and GM handoff words for the resolved point. Duplicate coordinates
retain the first entry's precedence. Tests cover both sets and rejected
duplicates. Native dungeon entry remains restricted to the verified first-base
checkpoint while other entry positions and runtime states are investigated.

The local route verifier checks the selected point's staged GM words at the
CAPPO EXEC breakpoint when `CAPPO_TRACE_GM_EXEC=1` is enabled. The same check
can be run with `captive_navigation_exe_check --gm-handoff CAPPO.EXE DUMP [DS]`.
It compares the point metadata, action and four handoff words against the
native calculation. A local point-43 run matched the staged handoff. This
check does not establish that the resulting dungeon entry has been verified.

### Campaign-aware landing

The native landing transaction accepts campaign missions 1–10 when the
navigation seed matches the active game state. It preserves the campaign
mission separately from the four derived GM words, including a nonzero seed.
The first-base iris sequence remains limited to its verified GM parameters.
This does not establish how CAPPO advances the seed or mission after completing
a base. That transition and later campaign routes still require verification.

The local `captive_navigation_exe_check --landing-sweep CAPPO.EXE` exercises
native GM entry construction for each marked route and both action flags over
ten consecutive hypothetical navigation seeds. It also checks the interior
handoff for entries that have a setup waypoint. The sweep reports counts only.
These seeds and flags are test inputs, not verified campaign transitions.

The reserved destination has no ordinary CAPPO marker record. Once its
discovery bit is set, the native map draws a small diamond at its projected
position and allows mouse selection. Ordinary markers take precedence on
equal-distance picks. The diamond is a native interface aid.

Automatic discovery focus clamps its coarse-zoom fallback to the navigable
map bounds after rounding to the pan lattice. The holomap test checks that
an edge-focused view survives restoration without shifting.

An observed app-background transition retains the navigation tick fraction
for an active flight, orbit or map reveal. Foreground restoration reanchors
the clock without advancing it through the suspended interval. If the
window is still unfocused, the fraction is handed to the focus-resume path.
The SDL flow check exercises background and foreground events during flight.
The lifecycle watcher also retains the first suspension timestamp when both
events arrive between frames. The flow check covers this coalesced case.

### Return-state marker and seed update

CAPPO's return dispatcher at 64A2..64D2 marks the selected point with flag
bit 1 when it has a nonzero marker type and increments the marker counter.
The navigation seed advances modulo 65536 when both the raw 9320 selector
and 92F4 counter are nonzero. The native helper models this portion of the
dispatcher after its preceding state checks. It does not infer those words
from the mission number or establish when the full return path is entered.

`tools/verify_captive_navigation_return.py` compares the helper with 500
local Unicorn instruction runs. Supply the authenticated local CAPPO executable,
the built unpacker, and a shared library compiled from
`src/engine/captive_navigation.c` with the project include directory and math
library. Temporary unpacked data is removed after the comparison.

For a captured local state, add `--live-dump /absolute/path/to/dump` and
`--live-ds HEX` to the same command. Supply the navigation DS observed for
that checkpoint. The verifier compares the next dispatcher boundary, state
words and selected marker flags against CAPPO instructions. It stops before
external routines. A matching idle checkpoint does not prove that the live
campaign return was reached. Dumps must remain outside the repository.

The dispatcher at 6440 now also models the preceding dirty flag, counter,
phase and context checks. It returns the next original code boundary so
external calls can be handled explicitly. The local oracle compares all
modeled words and marker flags across 1,000 additional states, covering
every boundary. The counter exceeding 40 bypasses the phase checks.
The native dungeon still needs an authenticated return event and the
external routines before this dispatcher can drive campaign progression.

Native flight cancellation and returning from orbit clear the route and
arrival state. The SDL flow check cancels a flight, verifies that its route
state was cleared, and requests orbit again before continuing to LAND.

The native flight position is now published to the holomap after each
transit update. Phase 6 continues advancing the orbit legs while the orbit
view is open. The pyramid control also works in orbit and centers the view
using the same position words read by CAPPO at `DC85`. The SDL flow check
compares the orbit map position with the flight state on arrival and after
an orbit update.

The orbit view reports whether a landing point must be selected, belongs to
another route, or needs an unsupported surface mode. The same status check
controls LAND eligibility. The native route check covers mismatched routes
and surface modes before entering the first base.

The local 150-point audit covers ten marked routes. Routes 1, 43, 60,
108, 124 and 128 pass the native landing, movement and save/load checks.
Routes 68, 88 and 140 land and save without an immediate passage. Route
136 permits a first step into a dead end and supports explicit recovery
to orbit. The remaining 140 entries have no landing marker. These checks
do not establish full campaign progression or original-runtime parity.

GM iris records with source type 0415 and selector 1 are now marked as
locked individually, including when a level contains several such records.
Each cell retains its own input progress. The first-base sequence still
requires the verified GM parameters, and other sequences remain unavailable.
The SDL flow check also moves one cell beyond the opened first-base iris
and returns to the saved checkpoint using ordinary movement input.

Runtime save extension 12 can retain the point-generation seed and the
current point flags separately from the navigation seed. The verified return
marker/seed operation can record this state, and holomap reconstruction uses
it on load. Earlier extensions still load with no point snapshot. The native
dungeon does not yet invoke this operation because the original return event
has not been established.

A new native orbit request now starts from the holomap’s current ship coordinates and heading. CAPPO initializes these words at navigation initialization and updates them during transit. Cancelling a route clears its flight state while retaining the last published position. The navigation unit test covers a subsequent route from a nonzero position and heading.

Runtime save extension 13 also retains the native probe-focus marker.
After loading, zooming continues to follow that marker until the player pans
manually. The saved viewport is restored without recentering it. Version 12
saves have no focus marker and load with ordinary manual navigation.

The local route verifier searches the full clamped world range for keyboard-reachable pan offsets. The drawing window is smaller than the logical pan space. `--reachable-unbounded` preserves the current four-pixel keyboard lattice and orders matches by distance. The synthetic Python test covers all zoom scales. Point 108 resolved in CAPPO at logical offset (128,652). Resolving a route does not establish a successful LAND handoff.

A DOSBox-X run resolved point 108 and reached phase 6 after 2,160 ticks. The original run retained no landing marker, so the verifier withheld LAND. This remains an open discovery-state gap.

The latest ship position and heading are also stored in the native save extension. Reinitializing the holomap uses the restored values. Older extensions use CAPPO’s initial position and heading.

## Landing-cell event gate

The native `captive_landing_event_prepare` and `captive_landing_event_commit`
model the CAPPO 7811 branch for cell 0x2E. They check the interaction counter
and the two position records, then clear the first matching record and set
event 0x5B after a confirmed selection. The selection dialog and the subsequent
71A1 dispatch remain external. The native game does not yet initialize these
runtime position records or treat this event as a campaign departure.

The local Unicorn comparison can be run with
`python3 tools/verify_captive_landing_event.py LOCAL_CAPPO_EXE BUILD_DIR/captive_landing_event_fingerprint`.
It checks 1,000 synthetic states with the dialog result supplied by the test.

The forward-position helper reproduces the byte arithmetic of CAPPO 2AAD
with BH=FF and CH=0, including wraparound. The raw direction codes have
X offsets 0, -1, 0, +1 and Y offsets -1, 0, +1, 0. Callers must validate
map bounds before accessing a cell. This helper does not establish how the
runtime landing records are initialized.

Run `python3 tools/verify_captive_landing_forward.py LOCAL_CAPPO_EXE BUILD_DIR/captive_landing_event_fingerprint`
to compare all 8,192 in-map positions and 256 byte-boundary cases with local
CAPPO code. The verifier retains no executable or memory image.

### Landing record initialization

CAPPO's fourth GM copy descriptor maps eight bytes to `DS:601D`.
GM's corresponding source pointer resolves to `3DF6`. The first two
words are the positions tested by the password gate at `7811`. The
local `verify_captive_landing_records.py --cappo` check now validates
both descriptors and compares the generated bytes in memory across its
parameter matrix. The native runtime preserves consumption of these
records separately in saves.

### Route cursor lookup

Route selection and landing share CAPPO's quantized world-coordinate lookup.
The lookup searches the generated table in order, including index zero, which
CAPPO treats as no selection. A projected screen pixel alone is insufficient
at coarse zoom. Landing additionally checks marker discovery and the DDEF
residual. Generated index zero is retained in native state.

The optional local `tools/verify_captive_route_points.py CAPPO.EXE` check
executes the original point generation and conversion routines in Unicorn
and compares all 51 A coordinates across 260 seeds, including index zero.
The executable stays local and the temporary native library is removed.

The cursor conversion shifts a 16-bit word before clamping to the world
bounds. The optional local check
`tools/verify_captive_route_lookup.py CAPPO.EXE BUILD/test_holamap` compares
3,600 synthetic table lookups across all nine zoom levels with CAPPO's
cursor conversion and lookup instructions in Unicorn. The test executable's
`--lookup` adapter accepts synthetic rows on standard input.

### Holomap saves

Native save version 15 permits a level-free holomap save with no dungeon
actors or puzzles. It retains the navigation seed, discovery mask, ship
position and heading. Runtime extension version 8 also retains the map
viewport scale and offsets. Older saves reopen the initial view. The transient
cursor and orbit selection are not saved. Version 14 dungeon saves remain
readable. The SDL flow check exercises panning, zooming, F5 and F9 before flight.

### Restoring map symbols

Runtime save extension version 10 preserves the symbol mode and limit with
the holomap viewport. The limit can differ at scale 2 depending on the zoom
direction. Restoring it keeps the rendered symbols consistent with the saved
view. Older saves use the observed default gate for their zoom scale.
The SDL flow check saves and reloads at scale 2 after changing zoom.

### North-edge return flag

The native `captive_landing_check_return_edge` models the branch at
6F5F..6F6D and 700E..7023. At player Y=0 with raw facing 0, CAPPO sets
the dirty byte to FF when player X equals the runtime word at DS:5E7E
and the phase is 3. Other cases leave the byte unchanged.

Run `python3 tools/verify_captive_landing_return_edge.py LOCAL_CAPPO_EXE
BUILD_DIR/captive_landing_event_fingerprint` to compare 1,000 synthetic
states with local instruction emulation.

CAPPO initializes the target at 0DF2 from DS:7CAF. GM's second copy
descriptor copies work offsets 0000..0021 to CAPPO DS:7C8F..7CB0, so
the target is the raw word at GM work offset 0020. It is independent of
the landing marker at GM offsets 306C/306E. The native level builder
retains this word in the game state. Save loading reconstructs it from
the stored GM parameters.

`tools/verify_captive_return_target.py LOCAL_GM_EXE LOCAL_CAPPO_EXE
BUILD_DIR/captive_gm_map_fingerprint` runs the original GM copy routine
against the CAPPO descriptors and compares the copied word for five
parameter sets. The native return dispatcher and the runtime conditions
for leaving the dungeon still require integration.

Save extension version 11 retains the selected route index. On loading a
native dungeon, the UI checks it against the saved GM words and regenerated
point metadata. Older saves reconstruct the index where the words identify
one point uniquely. If FFFF was reduced to FFFE and both candidates have
the same marker type, the older save remains without an assigned index.
The SDL flow check verifies the first route's index after saving and loading.

### Selection dispatch and GM mode

The native surface selection now retains the point index. CAPPO's 6524
selection dispatcher clears the pending action and return phase, records the
world word, and selects the next phase. The CA03 helper then derives the GM
selector, including the zero-point case. The native landing handoff uses these
helpers for its accepted surface selections.

The optional local verifier
`tools/verify_captive_selection_dispatch.py LOCAL_CAPPO_EXE NATIVE_LIBRARY`
compares 1,000 selection states and 1,000 GM mode states with CAPPO
instructions. It stops before external setup calls. Build the library from
`src/engine/captive_navigation.c` with the project include directory and
the system math library.

### Route audit and dead ends

The route audit now checks whether a first step leaves any traversable
neighbor, including an openable door. It prefers a step with an onward exit
and reports a dead end when none exists. Save/load is checked independently
of isolated-landing recovery. Point 136 can be saved after its first step,
but that step leaves no traversable exit under the current native rules.
Its return interaction remains unverified. A passing first-step test alone
does not establish that a base can be completed.

If the party steps from the landing marker into a cell with no usable exit,
the native pause menu now offers the same explicit recovery as an isolated
landing. New dungeon saves preserve the orbit checkpoint, allowing recovery
to the same orbit after loading. Older saves without a matching checkpoint
fall back to the holomap. The route check verifies live and loaded orbit
recovery at point 136. This is a native recovery aid and
does not establish the original campaign departure interaction.

### North-edge recovery

At the GM return coordinate on row zero, facing north, the native
interaction now offers an explicit pause-menu recovery to the saved orbit
or holomap. CAPPO's corresponding interaction sets a dirty flag at this
boundary. The subsequent original campaign dispatch is still unverified.
The native interaction now records that flag in the active dungeon runtime,
so it is retained by runtime snapshots. It does not yet execute the campaign
dispatcher. Paused and invalid interactions leave the flag unchanged.
This recovery does not advance the mission, change the navigation seed or
claim that the base has been completed. Moving away or turning away disables
the option. Loading a dungeon save at the matching position and facing restores the recovery option.
The native viewport also accepts a click directly ahead at this return point.
It uses the same interaction and eligibility checks as Enter.

The first-base route check walks to the return coordinate, checks the facing
gate and verifies recovery to the same orbit. It also checks the interior
walk and save round trip independently.

The first-base route check now saves at the north edge, invokes the normal
interaction key handler and recovers to orbit. It then saves and reloads the
orbit and verifies that the same route can land again. This checks the
explicit recovery path, which starts a fresh generated base. It does not
preserve dungeon changes across re-landing or complete the campaign.

Native orbit also offers an L key shortcut to focus the selected route.
It uses the ordinary zoom transform and four-pixel pan lattice, and commits
the view only if CAPPO's point lookup and landing residual gate accept the
requested index. It does not initiate LAND or bypass discovery. Duplicate
points hidden by an earlier table entry remain unselectable. The route
check exercises this focus operation before its independent manual pan.

### Flight markers

CAPPO's CFDE path plots the current ship position and, during flight phases
1 and 2, the destination marker. The renderer projects these positions through
the current Holomap scale and offset. Marker shapes and palette selection are
read from the authenticated local module at runtime. Synthetic tests cover
projection and phase visibility. Full framebuffer parity remains unverified.

### Selected landing label

The native orbit status now displays the planet name generated by D681
from the current seed and the selected one-based point index. D64D
supplies the label code as 0x96 minus that index. D60F suppresses
LAND-LEV for points with flag bit 1 and otherwise uses the discovered
marker type minus one for the level digit. The native status uses the
same discovery and cursor gate as LAND. Its text placement is a native
status overlay and has not been compared pixel-for-pixel with CAPPO.

Native navigation and landing checkpoints now capture the live route flag bytes.
The orbit round-trip diagnostic changes a flag, saves and reloads, then
compares every route flag. This preserves navigation state without establishing
the original campaign departure conditions.

### Orbit surface isolation

The native orbit screen renders the verified orbit reference directly.
The holomap navigation compositor is reserved for the navigation surface,
so changing the holomap viewport cannot paint navigation points over the
orbit image. The local menu-to-dungeon flow check compares every pixel of
the orbit base surface with the loaded reference before UI labels are drawn.
This checks the static surface, while continuous orbit image parity remains
unverified.

### Restarting a carve after reentry

CAPPO 711E checks the setup phase and command before starting the timed
operation. The native input path now permits starting it while the previous
return animation is in phase 4. The route diagnostic exercises that state
before checking the complete carve sequence.

### Route validation after a seed advance

Dungeon loads validate the saved GM handoff against the captured point table
even when the current navigation seed has advanced. The handoff retains its
own seed and the snapshot retains the table seed. A mismatched route is
cleared before further setup or recovery. The route diagnostic checks both
a matching and a mismatched index after a seed reset.

### Saving during probe reveal

Save-state extension version 15 retains the reveal's fixed-point position,
step vector, remaining updates and destination view and discovery mask.
Loading resumes the animation with a fresh host clock. The discovery becomes
visible when the animation finishes. Versions 13 and 14 remain readable.

The local flow check saves during reveal, rebuilds the holomap, advances the
restored animation and verifies the final discovery mask.
Navigation input is held until the reveal completes. Save and load shortcuts
remain available. The SDL flow check also sends a mouse-wheel event during
the reveal and checks that the view stays unchanged.

Dungeon saves made over the probe map render the underlying dungeon for
the preview, both before and during a reveal. The native flow checks the
preview against the dungeon view.

### Saving during transit

F5 and F9 now work during native flight. Save-state extension version 14
uses the existing flight checkpoint to retain phases 1–5, including the
heading, fixed-point position, vector and transit schedule. Loading validates
the selected point against the regenerated navigation table and resumes
with a fresh host clock. A route mismatch returns to the holomap. Version 13
remains readable with its original orbit-only checkpoint rules.

The save tests cover each transit phase. The local menu-to-dungeon flow also
saves and reloads an active flight before continuing to orbit and landing.
Live DOSBox sessions remain outside this native save path.

Run `tools/verify_captive_transit_continue.sh DATA_DIR BUILD_DIR` to verify
the restart path with local data. The check saves during transit, launches
a fresh process, selects Continue, focuses the destination with L and lands
with keypad 9. It uses an isolated temporary save directory.

The native orbit status line at the bottom of the screen is clickable.
When the route needs focusing, click the line to focus the selected landing
point. When it shows KP9: LAND, click again to land. The L and keypad 9
shortcuts remain available. The transit restart check exercises both clicks.

Landing focus first tries the current keyboard pan lattice. If that lattice
misses the valid landing window, it can use a finer position available
through mouse centering. The selected position must still pass the same
CAPPO landing lookup and residual checks. A synthetic regression covers a
window between keyboard lattice positions. Desktop clicks center individual
map pixels, so the position can also be reached through repeated clicks.
Keyboard and drag panning retain four-pixel steps.

When a zoom's symbol tables are unavailable, the fallback renderer clears the
map work window for changed views before drawing the current grid and points.
The surrounding console remains visible. Scales 6 and 7 retain the opening
pixels used by the existing reference comparison.

### Return reentry continuation

CAPPO 6500 sets phase 1 before calling 54FD. After that external setup
returns, it sets return phase 4, clears the countdown and copies the
setup position from 8CF5/8CF7 to the party position. The native
`captive_navigation_finish_reentry` models the completed continuation.
The caller must supply the actual setup position. This helper does not
execute 54FD or establish which live dungeon events enter this branch.

`tools/verify_captive_navigation_reentry.py LOCAL_CAPPO_EXE NATIVE_LIBRARY`
compares 1,000 states with local CAPPO instructions, intercepting 54FD
and supplying its output. Build the library from
`src/engine/captive_navigation.c` with the project include directory and
the system math library.

### Return animation clock

The native `captive_navigation_return_tick` models the countdown and
animation boundaries of CAPPO 4610. Phase 1 counts down to entry, phase 2
requests a map step every 14 ticks, and phase 4 requests a frame at the
original intervals. The caller must implement the map operations at the
returned boundaries. The entry operation is implemented by
`captive_navigation_return_entry_map`, including the local 5 by 5 update and
the full-map byte transformation. The native dungeon does not yet start this
clock from an authenticated campaign return event. The map-step operation at
46DD..4733 is implemented by `captive_navigation_return_map_step`. It uses
the live direction, quadrant and auxiliary tables supplied by the caller.
Rendering and integration with the dungeon remain outstanding. The helper
rejects writes outside its supplied map and invalid table indices.
The dungeon bridge can apply entry and step changes to a native game state,
preserving cell provenance and the party position. It requires the caller to
provide the live auxiliary tail and direction tables. The return event and
clock still need to be connected to the interactive dungeon.

Run `python3 tools/verify_captive_navigation_return_clock.py LOCAL_CAPPO_EXE
NATIVE_LIBRARY` with the same library as the reentry check. The comparison
checks clock words and frame values against local CAPPO instructions and
compares 100 entry-map transformations and 1,000 map steps with rendering
intercepted. The map-step comparison uses synthetic tables and map bytes.

### Setup arrival and return eligibility

CAPPO 4520 compares setup phase 8CFD with 1, return phase 931E with 4,
and the party position with the setup target at 8CF5/8CF7. When the
first two checks and both coordinates match, it writes phase 3 before
entering setup at 54FD. The local point-1 run reported phase 1, return
phase 0, selector 2 and target (22,22) after landing. The compact probe
now reports the return context, selector, counter, point and seed.

The native setup handoff builds the phase-three map when selector 2 reaches
the target. Return eligibility requires the resulting selector 0. A visited
target alone cannot authorize return, including after a failed handoff or
save/load. Other setup modes can have different transition events and remain
unverified. Full campaign dispatch is still pending.

The local `--return-chain` mode of
`tools/verify_captive_setup_execution.py` executes landing setup, the
target handoff and dirty return dispatch in the same CAPPO CPU instance.
It runs GM at each DOS execution boundary and compares the resulting
position, facing, selector, map, clock and link tables with the native
sequence. The return clock, dirty flag and typed marker are supplied as
controlled inputs after setup. This verifies the chained handoff for those
inputs. It does not establish that normal play reaches the return event.

`tools/verify_captive_setup_player.py LOCAL_CAPPO BUILD/captive_step_fingerprint`
compares 4,096 synthetic phase-one player steps with the actual CAPPO movement
continuation. It covers all raw destination codes, four source edge cases,
four directions and both marker states. Redraw and sound calls are skipped.
The native cells use their initial GM-derived types. This comparison excludes
the native open-iris and opened-door interaction states, which require
separate live verification.

The `--landing` mode of `tools/verify_captive_setup_execution.py` executes
CAPPO's phase-one 54FD setup directly and runs local GM at its DOS EXEC
boundary. It compares the copied 8CF5/8CF7 target, GM selector, map digest
and return clock with the native landing state. Ten representative parameter
sets and the locally blocked seed-47 route 12 matched. This confirms the
generated target and initial map for those cases. It does not establish a
valid walk to the target or the live campaign transition.

`tools/verify_captive_navigation_arrival.py LOCAL_CAPPO_EXE NATIVE_LIBRARY`
compares the gate and phase write against 1,000 local CPU cases. Build the
library as described for the reentry verifier above.

The phase-1 setup target was observed in live local CAPPO handoffs for
routes 1, 43, 108 and 124. Each matched the native GM waypoint for the
corresponding four input words. This sample covers several marker types
and does not establish parity for every route or later mission.

Set `CAPPO_REQUIRE_LANDING=1 CAPPO_VERIFY_SETUP_TARGET=1` when running
`tools/verify_captive_target_route.sh` with a transit tick budget of
3000 to compare the active phase-1 setup target after an authenticated
handoff. The check also compares the live map's low seven bits with the
native GM output using the observed handoff parameters. It fails for
unsupported phases and selectors or a map mismatch.
Set `CAPPO_PRESERVE_LANDED_DUMP` to an absolute path outside the repository
to retain the authenticated checkpoint locally. The script refuses to retain
it when the handoff gate has not passed. `CAPPO_TRACE_LANDING_TRANSITION=1`
arms the configured breakpoint before sending LAND, since input pacing can
otherwise pass the breakpoint before it is installed.

A local point-1 run matched all 2,048 low-seven-bit cells, 2,019 full bytes,
the landing position (23,18), and the setup target (22,22). The landing
action still reported active, so this checkpoint does not verify campaign
return or subsequent dungeon events.
`tools/verify_captive_setup_target.py` can also inspect a local dump
with its data segment and the built GM fingerprint helper. Supply
`--map-helper` with the built `captive_map_dump` to compare map cells too.

### Chained return checks

The local return oracle also runs the north-edge dirty check immediately
before the dispatcher across 96 return-phase, counter, context and selector
combinations. It compares 40 successive dispatcher calls for a synthetic
special-counter sequence, including seed wraparound and the marker update.
External drawing and setup calls are intercepted at their boundaries.
These checks establish dispatcher behavior for supplied state words. They
still require a live capture to establish the words and call cadence during
an actual campaign departure.

The local `tools/verify_captive_navigation_reset.py LOCAL_CAPPO_EXE` probe
continues through the reset jump to `5500`. It distinguishes the dungeon
data segment from the caller's navigation segment. Six synthetic cases
check the two reset branches, cleared words, selection state and copied
record. External calls are intercepted, so the probe does not establish
their effects or a playable campaign departure. In particular, the active
dungeon reset clears its own pending counter and selection. Its integration
with the native runtime still needs verification against a live departure.
The native dungeon dispatcher now applies the gate write at 64F1 before
the 5500 continuation. With a shared dungeon segment this clears the pending
counter and initializes the auxiliary context to FFFF. The local probe checks
this combined path for two seeds. The native route check exercises the reset
and verifies a save/load round trip.

The shared-segment dispatch is a native modeling assumption. A live capture
at 6440 during a campaign departure is still needed to establish the caller's
segment and the later gate release. The inactive branch's external
initialization calls remain unmodeled here.

### Local return-state capture

`tools/check_captive_navigation_phase.py --return-state MEMDUMP.BIN` reports
return words from the navigation segment and dungeon DGROUP separately. Set
`CAPPO_NAVIGATION_DS` and `CAPPO_DGROUP_DS` to the observed segment values.
The output contains state fields only and stays local.

Set `CAPPO_REPORT_RETURN_STATE=1` with `tools/verify_captive_target_route.sh`
to report the same fields at the initial navigation checkpoint, before LAND,
after the landing observation and at each authorized post-LAND step. The
configured navigation segment may not be live at the earlier checkpoints.
Those reports alone cannot establish when the landing records change.
Ordered steps still require the authenticated GM handoff.
The observed point-1 run did not pass that gate, so no movement steps ran.
Its navigation segment and candidate DGROUP contained different state words.
The candidate DGROUP must be authenticated before treating its words as a
live dungeon return state.

The report also includes the interaction position, both landing records, event
words and the `7811` pre-dialog gate. A later authenticated point-1 handoff
and scans `4D,48,48` showed both records as `FFFF` at all four checkpoints.
The gate therefore remained closed throughout that movement. This does not
establish how a record is populated during later dungeon events.

### Native timed map carving

The native dungeon command area starts the CAPPO map operation when the
forward cell and command gate match. The countdown and map position are
saved in CDR5. Older runtime blocks remain readable. The clock applies the
entry change and subsequent map steps using the local CAPPO direction table
and generated map header.

The left-click translation to command 1B is an input mapping assumption.
Boundary auxiliary reads use the 32 bytes following the original map in the
authenticated local module. One live landing checkpoint matched all 32 initial
bytes. Changes to this adjacent region later in a session remain unverified.
The runtime currently retains the module values for these reads.

Run `python3 tools/check_captive_aux_tail.py CAPPO.EXE DUMP --navigation-ds HEX`
to compare a local live checkpoint with the initial module. The check reports
only the match count. Completion of carving leaves the return clock in
phase 3. The subsequent campaign departure and its live input cadence remain
unverified.

Save validation now accepts the specific low-bit transformations made by
the carving entry and brush while the saved clock is in phase 2 or 3.
The original GM provenance is retained. Loading validates the cells after
reading the clock, and rejects unrelated mutations. The brush value 26
is permitted wherever the live brush has stamped a cell. Its exact footprint
is not authenticated by this validation.

The phase-three route diagnostic exercises the native click gate, entry
countdown and first brush step on a copied generated map. With an isolated
save directory it round-trips both checkpoints. Save validation permits an
already occupied cell to become blocked by a verified carving change when
the original GM cell was traversable. The movement gate remains unchanged.
The diagnostic positions the party beside a real map marker directly and
does not establish that the marker is reachable through ordinary play.

The route-1 diagnostic also runs the copied map's complete carving walk
until phase 3, checking for repeated positions and save/load at completion.
The route verification script requires the completion report. This checks the
native sequence from a directly positioned party and does not establish a
live campaign departure.

### Special-counter dispatch in the native loop

When a group sets the navigation dirty flag and special counter in the
selector-zero dungeon, the native loop now advances the return dispatcher.
The counter and dirty flag persist while the dispatcher selects input.
At the dispatcher reentry boundary, the next map is staged before publishing
the transition. The route diagnostic checks the counter through 40 and
the reentry at 41 using a synthetic dirty state.

For selectors 2 and 6, the counter boundary advances the navigation seed and
clears the return phase. The native loop retains the existing point table and
captures its updated flags with the original table seed. A synthetic route
check verifies the seed change and save/load. Intermediate refresh boundaries
are represented by the native redraw.

The dispatcher now retains the context, result and route auxiliary words
across ticks and saves. Runtime snapshot version 9 stores these words.
Older snapshots initialize them to zero because they did not record them.
The dispatch cadence and the special event in a live original session remain
unverified. The intermediate refresh presentation remains approximate.

### Native reentry after carving

For a completed carve and a dirty return edge with selector zero and no
active special counter, Enter stages the 6500 reentry branch. The native
dispatcher updates the selected marker, the phase-1 generator handoff
builds the next map, and the party moves to the setup waypoint with return
phase 4. The clock survives saving and loading.

The route-1 diagnostic checks this handoff and its save checkpoint after
a complete carve. It positions the party at the edge directly. The
phase-4 frame timing now selects a temporary viewport at the setup position.
The camera and creature projection leave the party position unchanged.
The original 8933 scrolling effect, exact frame composition and live timing
of the edge interaction remain unverified. The temporary camera selection
survives save/load and is cleared by movement or rotation. Other dispatcher branches and campaign
progression still need integration.

The phase-4 redraw also runs the 985C camera-cell mutation. Raw codes 22
and 23 become 20 and 21 respectively, preserving the marker bit. The
local return-clock verifier compares all 256 byte values with CAPPO while
intercepting drawing and interaction callbacks. The subsequent 6EA3
interaction and the original scrolling composition remain unverified.

The 4520 setup-waypoint check rejects return-clock phase 4. The separate
6F5F/700E north-edge interaction checks position, facing and phase 3 without
testing the return clock. Native return readiness therefore follows the
published phase-three map selector. A regression test covers both gates.
The live return-walk audit also saves and restores pending edge interactions
in phases 0–4. Dispatchable checkpoints resume the staged handoff after load.

The 98E3 camera selection now chooses a neighboring position using the
original byte differences. It skips drawing when neither difference selects
a neighbor. `tools/verify_captive_camera_step.py` compares 5,117 cases with
local CAPPO instructions using Unicorn. The 8933 pixel composition and
8D79 interpolation still require verification.

Runtime snapshot version 5 stores the preview flag and facing in previously
unused bits of the marker byte. Versions 1–4 remain readable. A preview is
valid only in return phase 4.

Runtime snapshot version 6 also stores the fractional 60 Hz tick accumulated
before saving. Loading reanchors the host clock while retaining this fraction.
Versions 1–5 remain readable and start with a zero fraction. The existing
snapshot size is unchanged.

### Restoring return interaction

Loading at the north edge restores the recovery UI only when the runtime
snapshot already contains the dirty flag. Position and facing alone do not
activate the interaction. The phase-three route diagnostic checks both
unactivated and activated checkpoints before exercising recovery.

### Restoring map input state

Keyboard and button panning clear the cached map target just as mouse
panning does. Restoring a saved transform also clears any previous focus
and target before the caller restores the saved discovery focus. The
holomap tests cover all four pan directions and view replacement.

### Return projection rows

The native projection-row calculation now reproduces CAPPO 9972 using tables
supplied from the local runtime image. The optional
`tools/verify_captive_projection_rows.py` compares all 65,536 depth values
against the original instructions using Unicorn. Supply a local CAPPO
executable and a shared library built from the navigation sources. Use
`--unpacked` for an already unpacked local image.

The row calculation is available for the viewport compositor. Integration
with the original raster operations and pixel-level scrolling verification
remain outstanding. Original images and tables stay local.
### Navigation when a symbol style is unavailable

If the native compositor lacks a zoom style's required tables, the map area
now projects the current points over a black background while retaining the
surrounding controls from the local reference frame. The opening frame stays
unchanged at its original view. The fallback uses single-pixel points and
does not reproduce the missing symbol shapes or labels.
When symbol patterns are available, scales 2, 4 and 5 retain their decoded
symbols even if the corresponding label data is unavailable. The missing
labels are omitted until their tables are loaded.
At scale 3 the two point sets use separate pattern tables. Each available
pattern is drawn independently, with a single projected pixel for a set whose
pattern is missing.
The single-pixel fallback uses the decoded point palette when available.
Discovered markers are drawn last so overlapping points cannot hide them.

### Selected planet information

The native map and orbit views show the discovered planet name and its land
level when available. Selection information remains visible when the current
flight route points elsewhere. Landing still requires a matching route.
The map hides this information during probe placement and reveal animation.
The native overlay placement is not yet verified against every original frame.

### Native navigation grid

The renderer removes the opening grid from the reference and draws the
current grid before the point passes, preserving surrounding artwork. CAPPO's
CDDB clear fills a 160-byte-stride buffer, and D036 draws the four edges and
seven interior lines in each direction. The visible VGA origin is (32,55),
confirmed against a local opening frame. The native grid reproduces the VGA branch's signed shifts,
16-bit offsets, inclusive endpoints and D0BB boundary flags. The surrounding
controls continue to use the optional local reference frame.

To compare the grid independently, build a local shared library and run
the instruction comparison with the local executable.

```sh
cc -std=c99 -O2 -shared -fPIC -Iinclude src/engine/captive_navigation_grid.c -o /tmp/opencaptive-grid.dylib
python3 tools/verify_captive_navigation_grid.py /path/to/local/CAPPO.EXE /tmp/opencaptive-grid.dylib
```

This checks the visible 144×112 pixels at all nine scales and at additional
offsets. The grid comparison does not establish full frame parity. Cursor,
labels, other overlays and the surrounding controls still require separate
verification. Original executable data and captures remain local.

The visible origin is verified by comparing D036's grid with the local VGA
opening frame. The old (3,35) assumption displaced point rendering and
pointer input. The renderer and input now share (32,55). The grid is drawn
over the static screen while preserving overlapping overlays. At scales
0–5 the opening coordinate label is removed. At scales 6–8 D21E's label
uses the local glyph tables and the current navigation seed and transform.

A local centered-cursor sweep verified the grid against 469 emulated D036
cases. One scale-4 frame matched the native composition across the visible
map window. Other sampled frames still differed, including differences
associated with the live pointer and overlays. Full parity across arbitrary
views and seeds remains unverified.

### Sustained native dungeon walking

The landing audit accepts `--check-interior` to run a sustained walk on the
generated landing map before the setup handoff. It uses native movement input,
the live tick bridge and actor occupancy, and replans after a blocked step.
It also runs the setup checks. The walk avoids the setup waypoint so the
normal handoff check can run separately. A missing reachable waypoint or
an interrupted simulation fails the check. This diagnostic covers one chosen
walk per landing and does not establish full campaign completion.

```sh
python3 tools/audit_captive_landings.py BUILD/opencaptive LOCAL_DATA \
  --route 1 --route 43 --check-interior --check-return --check-saves --summary
```

The walk retains its planned path until an obstruction requires replanning.
It advances up to 256 additional live ticks when no path is available.
For seed 47, route 32 required six waiting ticks in the local check. Route 12
remained blocked at the setup waypoint after 4,096 ticks in the separate setup
check. That route remains unresolved. Native movement now displays a notice
when an actor occupies the requested passage.

For seed 47, route 12, the setup occupant has its mobile flag set and faces
the party. The party is standing on an opened iris. The native step classifier
returns `0xFC` for that underlying cell even with the occupancy marker removed.
`--explain-setup --json` records the direction, flags and classifier result.
This identifies a native obstruction to the direct approach. The original
iris transition and a playable route around this occupant remain unverified.
`--explain-setup --json` also reports `terrain_exit_mask` for an occupied
goal. Bits 0 through 3 correspond to CAPPO north, west, south and east.
This tests adjacent terrain using the active step classifier and excludes
marked cells. It does not account for candidate-specific movement rules.
For this route the mask is zero, so waiting for ordinary terrain movement
alone cannot clear the goal under the current classifier.
The placement scan now uses the live droid order and excludes inactive slots
when matching a party selector. The selector oracle covers all 24 orders and
16 inactive masks. A matching live party can still require an unresolved
position effect, which stops the audit until that effect is implemented.
The local CAPPO instruction comparison also checks 384 iris step-classifier
cases across directions, modes and marker states. This comparison covers the
classifier alone and does not establish how opening an iris changes CAPPO's map.

### Iris interaction and movement evidence

The press oracle relocates CAPPO's data-segment switch at 2316 and runs the
74E4 continuation to its return. The earlier probe stopped before this
continuation and missed its map changes. On a new activation, CAPPO sets bit
4 of the panel cell and creates a 50h position record. The native interaction
now applies both changes. Movement waits until the record permits entry.
The oracle compares the map and both position banks across 24,576 synthetic
presses, including 44h and 4Ch cells and both marker states.

`tools/verify_captive_iris_passage.py LOCAL_CAPPO_EXE` checks the player
movement continuation with unmodified synthetic iris cells in three dungeon
modes, four directions and both marker states. All 384 cases return zero
through the blocked interaction branch. Activated cells have a different raw
code and are governed by the position record. The first-base live walk
advances two ticks after activation before entering.

### Directional edges during dungeon movement

The active native dungeon now checks the origin edge for north/east steps
and the destination edge for west/south steps, matching CAPPO 6284.
Directional edge codes can be entered from their permitted side even when
the general map classification calls them walls. Live occupancy still blocks
entry. The legacy path without GM provenance retains its prior behavior.

Run `tools/verify_captive_setup_steps.py LOCAL_CAPPO BUILD/captive_step_fingerprint
--mode dungeon` to compare 4,096 synthetic active-dungeon cases against CAPPO.
The default mode checks the 4,096 setup cases separately. These comparisons
cover movement classification, including markers, and do not establish full
campaign parity.

### Iris collision in the active dungeon

The active phase-three dungeon rejects unmodified 40h–4Fh cells. Panel
activation changes 44h to 54h or 4Ch to 5Ch and installs a timed record.
The phase-one movement gate checks this record as well.

### Special steps in the active dungeon

The phase-three player continuation at 7E5B permits statuses FAh, FBh
and FDh through the movement gate. The native player now permits the
corresponding 3Ch–3Dh, 30h and 1Ch–1Dh cells after the directional-edge
and occupancy checks. FAh also turns the party according to the low bit
of the entered cell. Other dungeon modes retain their existing handling.

`tools/verify_captive_player_special_steps.py LOCAL_CAPPO BUILD/captive_step_fingerprint`
compares 160 synthetic combinations of cell, movement direction, facing
and marker with the original continuation. Sound and redraw are skipped.
The comparison ends before the energy check and position commit.

### Saves during iris traversal

With `--check-setup --check-saves`, the live setup walk checks a save
round trip during iris animation and while standing on an open iris when
those states occur. The audit reports these checkpoints separately. Save
verification also compares both banks of position records, including flags.
The subsequent runtime continuity check compares these records on every
completed tick, up to 64 ticks or the first unsupported boundary.

### Placement diagnostics

With `--explain-setup`, placement selection reports the inactive droid mask,
the union of active matching slots and the matching direction mask from the
current facing through the remaining directions. These values describe the
native selection at the stopped checkpoint. They do not resolve the pending
position effect. For seed 47, route 12, the active mask is 7 and directions
2 and 3 match.

### Setup return-clock reset

The local setup oracle accepts `--initial-clock PHASE COUNT` to seed
DS:931E and DS:931C before execution. With count 99 and each phase 0–3,
the ordinary 4520 setup and 54FD landing both finish with a zero clock.
The 6500 reentry finishes at phase 4, count 0. All twelve comparisons
matched the native helper. Phase 4 is excluded from this setup experiment
because it can prevent the ordinary handoff.

### Door exit planning

The landing recovery probe now applies the same directional-edge check
before considering an opened door in both setup and active dungeon modes.
A regression test compares the probe with opening and stepping through the
door for every origin byte and all four directions in both modes.

When a door link clears the party's current cell, the native runtime
retains the live party marker and clears its underlay. The movement test
checks that leaving the cell does not restore the cleared marker.

### Setup after puzzle relocation

Keyboard and viewport puzzle interactions now check the setup waypoint after
a relocation. They stage the same handoff used by ordinary movement and
retain the waypoint for an Enter retry if staging fails. The route diagnostic
uses a synthetic teleporter to check the handoff against the generated
waypoint.

### Iris-aware terrain reachability

The terrain audit now probes each indexed iris with the same temporary
opening and step-record transition used by the live passage check. The
previous probe changed the panel's visual type without updating its raw
cell and step records, so setup-mode movement still rejected it.
For seed 0, point 1, the setup waypoint at (22,22) is reachable through
the iris. The route check now requires that result. A live walk also
reached the waypoint and completed the handoff in five steps with one
opening. The return walk still used a simulated return clock.

### Refreshing navigation after a dungeon event

The refresh and context-clear branches enter the gated reset continuation.
The native dispatcher now consumes the dirty flag and special counter on
both branches and preserves the result word when the context is already clear.
The native route check covers both contexts with and without a pending counter.
The local CAPPO continuation verifier also exercises both dungeon phases.


### Retained dungeon recovery

Add `--check-orbit-recovery` to the landing audit to exercise the explicit
pause confirmation, return to orbit and resume on a copy of each landed
dungeon. The check compares position, direction, tick, generated levels and
runtime state after resuming. With the audit's isolated save directory it also
saves and loads the retained orbit before resuming. With `--check-interior`
the same checks run again after the live walk. The diagnostic leaves the
subsequent walk unchanged. This verifies the explicit recovery path and does not establish that a natural
edge transition can return to orbit.

```sh
python3 tools/audit_captive_landings.py BUILD/opencaptive LOCAL_DATA \
  --seed 7 --check-orbit-recovery --check-interior --check-saves --summary
```

### Strict static return connectivity

The local `verify_captive_landing_steps.py` comparison can report identical
movement graphs even when both graphs seal the return edge. Add
`--require-return-reachable` to `--all-cells --live-interior --return-connectivity` to make that case fail. Supply `--return-start X Y`
when testing a particular checkpoint. This is a static graph check. Live
occupancy, timed transitions and a completed campaign still require the
separate native flow audit.

The same flag is available on `verify_captive_live_return.py` for captured
checkpoints. A reachable edge alone does not establish a dispatchable return
clock. Use `audit_captive_landings.py --check-natural-reentry` for the live
transition requirement.

### Return walk diagnostic, seed 7 route 25

The strict natural-reentry check still fails on this route. A local search
with occupancy markers removed reached 114 cells and found no adjacent
carving marker in that component. This static observation does not rule out
a later dynamic transition. The audit must retain the failure until a live
transition or another authenticated route is verified.

### Waypoint approach distance

When choosing a side of a passage, the map compares movement steps.
A linked passage can mark both its entrance and its exit on the trail
while consuming one movement step. Counting highlighted cells can
therefore select a longer approach. The route search now reports the
number of parent transitions, including a terminal entrance step.

### Navigation shell without a reference capture

The native map clears only its 144×112 work window on GAMESCRN. This
preserves the lower rows of the console frames above the map. A synthetic
shell test checks that every pixel outside the work window remains unchanged.

### Landing audit and empty surfaces

The audit recognizes the native check's successful rejection of an empty
surface. Such a route has no dungeon walk or save checkpoint to verify.
An exit failure or a conflicting route failure still fails the audit.

The full forward audit with per-step saves covered all 150 points for seeds
0, 1, 2 and 7. Each seed had 140 points without a landing marker. Seeds 1
and 2 passed all ten marked routes. Seed 0 passed seven and reached a sealed
interior after the bounded wait on routes 68, 108 and 136. Seed 7 passed nine
and reached that boundary on route 138. These four routes remain forward
walk gaps. Pause recovery does not establish a successful interior walk.

For all four blocked routes, the setup handoff and four entry steps match
the local original execution. The static map comparison also found zero
movement differences across 8,000 directions per route. Each entry is fully
blocked, and its static return edge is the entry itself. These checks do
not establish a walk into the interior.

Setup and interior results are recorded independently. A verified setup
handoff remains visible in `live_setup` even when the subsequent interior
walk fails. The overall route still fails in that case. Point 68 with seed 0
also matched the original handoff and the four checked entry steps. Its
bounded wait did not expose a passage from the generated entry position.

### Occupied setup goals, seed 65535

Routes 59 and 113 reach a live setup goal occupied by a moving group.
The marker remained in place for 4,096 ticks in each checked run. The
original landing/setup comparison matched for both routes, including four
entry steps per route. This does not establish a successful setup handoff
or interior walk.

With `--compare-handoff-original`, the audit records these comparisons in
`occupied_entry_comparisons` separately from completed handoffs. An occupied
goal remains a failed walk even when its entry comparison matches.

### Linked steps at setup destinations

The destination guide now follows a linked step to its actual arrival cell.
A setup or return target on the entrance is reached only if the search can
subsequently stand there. Explicit map waypoints can still identify a
passage entrance. The route test covers a link consumed before stepping
back onto its entrance.

Native route guidance now follows the live marker rather than a retained
actor position. A linked step can clear its arrival marker, while a marked
entrance still blocks entry. The route test compares the linked arrival with
the live movement handler.

Successful native map generation clears the previous map's movement
cooldown and fractional repeat time. This also applies to the setup
handoff. Rejected generation leaves the previous state intact.

### Observing movement after landing

`captive_map_dump --dungeon-snapshot-at DUMP DS` reports the player and
facing from a live dungeon signature. It does not authenticate a fresh GM
handoff. Use `--dungeon-handoff-at` for the initial generated map and
coordinate checks.

The local read-only CAPPO probe with scans 48, 48, 50 reached (23,20)
after the second scan, from the verified entry (23,18). Some intermediate
captures did not pass the conservative snapshot signature. Those captures
remain unverified, and this probe does not establish a complete dungeon
walk or return route. The landed scan and mouse probes now use the live
snapshot decoder for reporting.

The local DOSBox-X route verifier can compare a forward/backward walk with
the native movement engine. Set `CAPPO_COMPARE_LANDED_WALK=1`,
`CAPPO_REQUIRE_LANDING=1` and `CAPPO_PROBE_LANDED_SCANS=48,48`.
The comparison requires a valid snapshot after every scan and checks
position and facing at each step. The native probe uses a powered test
party and does not compare the full runtime. The snapshot decoder accepts
the occupied forms of the known floor cells as well as their unoccupied
forms.

For the locally checked first landing, both implementations reached
(23,20) after two forward scans and (23,19) after a backward scan, starting
at (23,18). This verifies that sequence only.

The walk probe also accepts the original turn scans 47 and 49 and the
sidestep scans 4B and 4D. A local comparison of
47,49,4B,4D,48,50 matched each position and facing. The sidestep exposed
an occupied 26h cell (A6h) that the snapshot decoder now accepts.

### Retaining routes at the search limit

When a map contains many one-use links, the route search can reach its
65,536-state limit. It now processes already queued states and retains a
frontier found before the limit. The resulting frontier may be the best
among explored states only. A regression uses ten self-returning links and
a setup target beyond the visible map.

For target-directed exploration, the search also computes a lower bound from
the visible cells bordering unknown space. It stops when a reachable frontier
meets that bound, preserving breadth-first tie ordering. The bound ignores
terrain and reveal suppression because a passage or door can change them.
A regression covers a reachable closest frontier and a blocked closest
frontier with many one-use links.
