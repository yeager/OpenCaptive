# Captive DOSBox-X startup

This is the repeatable startup procedure for testing Captive with the
original game data. It deliberately uses the real `CAPTIVE.BAT 1` chain and
the repository's VGA profile. Do not start `CAPPO.EXE` directly.

## Manual original-runtime launch

From the repository root, run:

```sh
tools/run_captive_dosbox_x.sh /Users/bosse/.opencaptive/captivedebug/captive
```

The helper selects `/opt/homebrew/bin/dosbox-x` on Apple Silicon when it is
available. To use another verified DOSBox-X binary, set `DOSBOX_X_BIN`:

```sh
DOSBOX_X_BIN=/path/to/dosbox-x \
  tools/run_captive_dosbox_x.sh /path/to/authentic/captive-data
```

The Captive DOSBox-X profile assigns shared clipboard selection to the middle
mouse button. Captive uses right-click on its Disk Icon to save, so DOSBox-X's
default right-click clipboard binding would otherwise consume that game input.

The data directory must contain the original Captive files, including
`CAPTIVE.BAT`. OpenCaptive must not create replacement maps, planets,
landings, droids, or dungeon data when these files are missing.

## Verification boundary

This procedure proves the original startup chain, VGA mode, intro handoff, and
Mission 0001 route-selection boundary. It does not turn a reference image, a
memory dump, or a locally generated route into evidence of arrival, orbit,
landing, or dungeon entry.

Use only the original runtime and the player's real files for those states.
No replacement planet, landing marker, terrain, dungeon, scrolling status text,
or procedural fallback may be substituted. If the original session has not
visibly reached destination orbit and produced the original landed view, stop
at that boundary and report it as unverified.

The OpenCaptive start menu includes **PLAY ORIGINAL IN DOSBOX-X**. It starts
the original `CAPTIVE.BAT` chain in a managed DOSBox-X session, waits for the
first complete runtime image, then presents CAPPO's real VGA output in the
OpenCaptive window. Keyboard and holomap mouse input are forwarded to CAPPO;
in the landed game, keypad movement and mouse buttons are forwarded with their
original context. Right-click is sent to CAPPO as the original DOS mouse
button event, so the Disk Icon can receive it. Because the managed data drive
is read-only, CAPPO cannot write `CAPTIVE6.SAV` through this session. Native
save/load uses OpenCaptive's save format; loading from an authenticated
dungeon has not been verified. F12 closes the managed session and
returns to the launcher; Escape is sent to CAPPO. Its timer and memory image
remain authoritative for navigation and transitions. The bridge advances
CAPPO's timer during both flight transit and an active LAND request, stopping
the landing ticks only when the original landed frame is recognized. In the
landed game it continues advancing CAPPO's own timer between player inputs.
The managed bridge mounts the configured game data read-only. CAPPO therefore
cannot overwrite the supplied install; save/load for native play uses
OpenCaptive's own save files. The standalone **PLAY ORIGINAL IN DOSBOX-X**
launcher remains a separate direct DOSBox-X session.

For OpenCaptive's managed session, `--data-dir` may name the `.opencaptive`
root. If that directory has no `CAPTIVE.BAT`, the launcher resolves the known
`captivedebug/captive` subdirectory and mounts it directly. It does not search
other descendants such as `captive-save-work`, which could select a different
copy by accident. The standalone shell helper above still expects the actual
DOS directory as its argument.

Orbit arrival in the managed bridge is accepted from CAPPO's live route index
and phase 6, as well as an exact match to the checked-in orbit frame. This
allows planet-specific original orbit frames to remain visible without
mistaking the generic screenshot for the live destination.

After the live orbit frame is recognized, arrow keys and keypad 2/4/6/8 still
move CAPPO's original map cursor, keypad 1/3 zoom it, mouse motion maps to the
same discrete cursor controls, and keypad 9 or the visible LAND control sends
CAPPO's original landing action. This keeps the authenticated emulator view
interactive while preserving the original runtime as the authority for whether
the destination accepts the action.

For a separate DOSBox-X window, use the explicit emulator option with either
the DOS directory or the `.opencaptive` root:

```sh
./build/opencaptive --captive-emulator \
  --data-dir /Users/bosse/.opencaptive
```

The command resolves the known `captivedebug/captive` directory when needed,
opens a normal DOSBox-X window and runs `CAPTIVE.BAT 1`. It uses the specified
local game directory without copying its game data into the repository.

For debugger-backed input verification, use the repository's diagnostic
sequence harness. It injects make/break bytes through DOSBox-X's emulated AT
keyboard controller and the original CAPPO IRQ1 handler; it does not write a
private CAPPO matrix or create a route, planet, landing point, or dungeon.

To automate only the original INTRO prompts in normal, debugger-free DOSBox-X,
use the local probe:

```sh
tools/run_captive_dosbox_intro_normal.sh \
  /Users/bosse/.opencaptive/captivedebug/captive
```

It assembles `captive_dos_intro_probe_tsr.asm` into a temporary directory,
loads that TSR before `CAPTIVE.BAT 1`, and queues the same VGA/intro choices in
the BIOS keyboard ring with timer spacing. It waits 600 guest timer ticks
before the first key so CAPTIVE.BAT has time to reach its video-mode prompt;
override this with `CAPPO_INTRO_DELAY_TICKS` (1–3600) when needed. A fresh
read-only run reached the original CAPPO Mission 0001 screen without manual
input. The TSR writes no CAPPO memory and the probe does not modify the
game-data directory. This confirms unattended startup only; it does not
capture or authenticate navigation, orbit, landing, or dungeon state. Close
the diagnostic DOSBox-X window normally when finished so the temporary TSR
file is removed.

## Exact repeatable startup

Use this order every time:

```sh
cd /Users/bosse/Documents/OpenCaptive
tools/run_captive_dosbox_x.sh /Users/bosse/.opencaptive/captivedebug/captive
```

Then, in the DOSBox-X window:

1. Choose `1` (**VGA**) at the video-mode prompt.
2. Click inside the game viewport once so DOSBox-X owns keyboard and mouse focus.
3. Let the original intro run until Captive accepts the normal input.
4. Use `Ctrl+F10` only to release or recapture the DOSBox-X mouse lock.

Never launch `CAPPO.EXE` directly. The batch file performs the original
startup/unpack chain and selects the real game data. Starting the executable
directly is a different, unsupported state and is a common cause of a black,
stalled, or incorrect viewport.

## Daily reset checklist

Use this short checklist when a previous DOSBox-X session has been left open:

1. Close the old DOSBox-X window. If macOS asks whether to quit a running
   program, choose **No** for the window you still want to use; choose **Yes**
   only when deliberately closing the stale session.
2. If that warning stays on top, do not send game keys yet. Bring the warning
   forward, dismiss it, and click the new DOSBox-X viewport once. A warning
   window left above the viewport captures the keyboard and makes the game
   appear frozen.
3. Start OpenCaptive or run the helper command above.
4. Confirm that the new window title is **DOSBox-X** and that it shows the
   Captive video-mode prompt.
5. Click the game viewport, press `1` for VGA, and wait for the original
   intro.

Do not reuse a window that is already showing a dungeon, a debugger prompt, or
an old planet. A fresh launch is required for each startup verification.

## First screen and keyboard focus

1. Wait until DOSBox-X displays **Please Select your Video Mode**.
2. Click once inside the DOSBox-X game viewport. This gives the SDL window
   keyboard focus; clicking only the title bar is not sufficient.
3. Press `1` for **VGA**.
4. Wait for the original Captive title/intro to finish loading.

If the number is ignored, click inside the viewport again and press `1`.
There is no debugger prompt in a normal launch.

When testing with the helper, the only supported launch command is:

```sh
tools/run_captive_dosbox_x.sh /Users/bosse/.opencaptive/captivedebug/captive
```

The helper mounts that directory as `C:`, changes to `C:`, and runs
`CAPTIVE.BAT 1`. This is the original startup path. Do not add a second
`CAPPO.EXE` command, do not copy generated files into the data directory, and
do not use a debugger launch for an interactive test.

When the DOSBox-X game window has captured the system pointer, the repository
profile's `mouse emulation=locked` setting feeds motion to CAPPO through the
original INT 33 path. Click the game viewport to capture it when needed; press
`Ctrl+F10` to release or recapture the pointer. This is a DOSBox-X shortcut,
not a Captive command. The debugger-backed integration-device probe is not a
mouse-parity test because it pauses emulation while sending events.

On a MacBook keyboard, the number row is not the Captive keypad. Use the
original on-screen arrow buttons, or a real/emulated numeric keypad, for
navigation. In particular, `7` and `9` mean ORBIT and LAND only when CAPPO
receives the keypad scan codes; ordinary number-row `7`/`9` input is not a
substitute. This avoids mistaking a key that was never delivered to CAPPO for
a broken flight or landing state.

## Space navigation sequence

CAPPO owns the original navigation controls. In space, keypad `7` (Turn Left)
sets the Swan's destination to the current map-cursor position; keypad `8/2/4/6`
move that cursor. Keypad `9` (Turn Right) starts landing after arrival. The
on-screen buttons perform these same context-sensitive actions.

The blinking green marker identifies the destination planet. After reaching
that planet, the white circle identifies the landing point. Move the map cursor
to the intended planet, press **ORBIT** once, and wait for the ship to enter
the destination planet's orbit before pressing **LAND**. Landing early is
rejected by the original game. If the selected
point is surrounded by water, it is the wrong landing point; return to orbit
and find the white landing circle.

For Mission 0001, the destination planet is Butre. The landing sequence is to
select its white landing point after entering orbit. The Planet Probe has a
separate later-game role: when dropped on the space Holomap, it indicates the
next base to destroy. It is found through a computer in the first base, so it
cannot be a prerequisite for the first landing. Do not treat the unresolved
probe-reveal event as an explanation for the missing Mission 0001 landing
selection without matching it to a live CAPPO state. See the [Captive start
guide](https://captive.atari.org/Main/StartGame/StartGame.php) and the [item
reference](https://captive.atari.org/Tools/Items/Items.php). A [first-mission
walkthrough](https://www.lemonamiga.com/doc/captive/285) describes obtaining
the probe from a computer inside the first base.

The official start guide gives two distinct status checks: before ORBIT the
map panel must identify `Planet-Butre`; after arrival in orbit, move the cursor
to the white dot until the panel identifies `Land-Lev1`, then activate LAND.
The opt-in live verifier can now search CAPPO's logical, zoomed cursor
coordinates against the original point table and DDEF landing projection:

```sh
CAPPO_PROBE_ORBIT_PROJECTED=1 \
  tools/verify_captive_target_route.sh /Users/bosse/.opencaptive build 2400 0
```

On the tested Mission 0001 point-1 route it zooms to scale 0, selects point
table entry 1 at logical cursor `(592,4684)`, and CAPPO sets marker type 1/flags
0. The original keypad-9 scan changes CAPPO's LAND action state and an
unrelated active-map decoder at `DS=0x1663` can report a player position that
responds to movement scans. A strict check of the documented GM DGROUP
(`DS=0x0E3F`) finds no authentic GM map/player handoff, however, and no DOS
EXEC occurs during the observed window. The VGA frame also does not match the
checked-in landed reference. Therefore this point-1 request is not verified as
a successful landing or dungeon entry; the marker/handoff path remains
unresolved. A complete save/load round trip and the native, DOSBox-free
campaign path are also unverified.

The zoom keys change the original navigation state. They must not be treated
as a post-process pixel enlargement of the rendered frame.

The original controls are context-sensitive. In space:

| Key | Original action |
|---|---|
| keypad `7` / Turn Left | Ask CAPPO to fly the Swan to the current map-cursor position; a valid destination must resolve to an entry in CAPPO's point table |
| keypad `8` / Forward | Move the map cursor up |
| keypad `2` / Move Back | Move the map cursor down |
| keypad `4` / Move Left | Move the map cursor left |
| keypad `6` / Move Right | Move the map cursor right |
| Pyramid control | Expected to center the map cursor on the Swan; the CAPPO PC event that activates it is not yet verified |
| keypad `9` / Turn Right | Commence landing at the logged position; valid only in orbit |

On land, the same movement cluster changes meaning: 8/2 move forward/back,
4/6 strafe, 7/9 turn, and 1/3 use ladders. This dual mapping is described in
the [original Captive controls reference](https://www.lemonamiga.com/doc/captive/286)
and the [movement overview](https://captive.atari.org/Interface/Movements.php).
The on-screen navigation buttons must call the action for the current context.
A button that only enlarges the last image is not navigation and is a failure.

The tested route has four separate states:

```text
planet marker selected -> FLIGHT PATH SET -> ARRIVED AT DESTINATION / NOW IN ORBIT -> LAND
```

The first Turn Left/ORBIT action sets the flight target to the current map
cursor. The `FLIGHT PATH SET` message alone does not prove CAPPO resolved a
destination: its handler can set that phase word while the internal point index
remains `0xFFFF`. A valid route must resolve a point-table index first. Even
then the message does not mean that the ship has arrived. Repeating keypad 7 is another Turn Left/fly-to-cursor
command, not proof of orbit. Wait until the original runtime reports or visibly
enters the destination orbit; only then use `LAND`. `LAND` is not a shortcut
into a dungeon. A successful
landing must produce the original landed view and its real local terrain; a
water-only view is evidence that the destination point was wrong.

The live DOSBox-X gate has been observed to produce CAPPO's original
`FLIGHT PATH SET` message after ORBIT. Pressing LAND before the ship arrives
then produces the original `SWAN NOT YET IN ORBIT` message. Both messages are
useful diagnostics: they prove that the real input reached CAPPO, but neither
message proves that the destination was reached. Continue only when the
runtime itself shows arrival/orbit.

During a normal-window check on 2026-12-07, keypad 4 and 6 visibly moved the
holomap cursor and changed its coordinate readout. Keypad 3 changed the map
view, and keypad 7 displayed `FLIGHT PATH SET`. Clicking the visible ORBIT
control moved the cursor but did not show an orbit transition. This confirms
live input and the route-selection message only; it does not authenticate a
destination index, arrival, orbit, or landing. The current native campaign
still has no playable first-baseline/probe path, and the original probe flow
requires finding PLANET PROBE at a base and dropping it onto the space
Holomap. Do not send LAND from this unverified window state.

On macOS, a repeatable manual sequence is:

1. Bring the DOSBox-X window to the front and click once inside the viewport.
2. Choose VGA with the number-row `1` at the startup prompt.
3. Let the original intro finish; press Space only when the intro asks for a
   key.
4. Move the map cursor onto the blinking green planet with the original
   8/2/4/6 controls. Do not use Enter as a Pyramid substitute: in the verified
   CAPPO PC orbit probe, scan `0x1C` moved the map cursor by one step. The
   Pyramid control's PC event is still being identified.
5. Press keypad 7 / Turn Left once to send the Swan to that cursor position;
   wait for the original transit state to finish.
6. Activate LAND only after the original runtime confirms orbit.

Do not use a number-row `7`/`9` as a substitute for the keypad commands on a
MacBook. Use the on-screen controls or a real/emulated numeric keypad so the
DOS keypad scan codes reach CAPPO.

The valid evidence sequence is:

```text
green planet marker -> ORBIT -> original transit state -> destination orbit
-> white landing circle -> LAND -> original dungeon view
```

Do not continue by selecting a hard-coded coordinate or fabricating a dungeon
when one of these transitions is missing.

## Separate original-runtime reference versus native play

The helper command above and `--captive-emulator` start the original game in a
standalone DOSBox-X window. The start menu's **PLAY ORIGINAL IN DOSBOX-X**
option uses the managed live-session bridge, while **PLAY CAPTIVE** continues
to use the native path. The developer/verifier option
`--captive-dungeon` can start its native dungeon directly. The normal native
player flow now reaches Mission 0001's authenticated LAND entry, opens the
first-base iris, and verifies interior movement and save/Continue. Droid
activation, other mission entries, and CAPPO-original landing/handoff parity
remain unfinished. `--captive-authentic` is an alias for `--captive-emulator`.
Do not add
these debugger options to the normal helper launch:

- `-break-start`
- `-set debuggerrun=debugger`
- the FIFO/`expect` diagnostic harnesses

Those options intentionally pause CAPPO in the DOSBox-X debugger and are for
memory dumps, disassembly, and exact VGA comparisons. They are not evidence
of working mouse input, orbit, landing, or dungeon navigation in OpenCaptive.

After selecting the original destination and pressing keypad 9, wait for
CAPPO's landing action to produce its dungeon map. Press **F11** to hand a
uniquely identified, structurally validated live map to native play. OpenCaptive
then stops DOSBox-X and uses the captured player position and direction for
native movement and saving. The live map is authentic runtime output, but the
GM parameter record and entity roster are still unresolved; this handoff does
not claim byte-exact GM entry-state parity. If F11 reports that no snapshot is
ready, wait for CAPPO to finish its landing action and try again.

For a reproducible startup-only diagnostic, use:

```sh
tools/captive_dosbox_intro.expect \
  /Users/bosse/.opencaptive/captivedebug/captive
```

For the current real-data Mission 0001 route gate, use:

```sh
tools/verify_captive_target_route.sh \
  /Users/bosse/.opencaptive
```

The route gate accepts either the `.opencaptive` root or the DOS directory.
It resolves only the documented `captivedebug/captive` child. The gate
authenticates the initial green target/cursor image, then uses
CAPPO's original zoom and pan controls to select point-table entry 1. At scale
7, original point `A[0]=(-512,-4608)` projects to `(-4,-36)` from the fixed
cursor, so one keypad-4 pan and nine keypad-8 pans place it beneath the cursor.
The gate requires `DS:1663:98DE=1` after keypad 7; it does not accept a
`FLIGHT PATH SET` message with an unresolved index. A preserved live dump after
10,080 original timer ticks retains destination index 1 and reaches internal
phase 6. Disassembly shows phase 6 runs the orbital animation handler; its VGA
surface visibly reports `SWAN NOW IN ORBIT`, although its planet-specific grid
does not match the separate generic orbit screenshot. Orbit is authenticated
from the live original frame and state; arrival and `LANDING SUCCESSFUL` remain
unverified.

The older suggested sequence of keypad 6 ten times, keypad 8 ten times, then
keypad 7 ended at scale 8, `DS:92DC/92DE=0x20/0x60`, with `DS:98DE=0xFFFF`.
That particular sequence did not select a destination. The debugger
integration mouse probe also left `CS:001C/001E` at `(160,100)` and the
holomap transform unchanged; it does not establish a working mouse-selection
path.

Longer transit observation is supported by the diagnostic harness. Its
extended response timeout only gives DOSBox-X time to return a complete
original dump; it does not create an arrival or advance the game locally.
The harness's mouse-motion commands use DOSBox-X's integration-register
encoding and never write CAPPO's pointer coordinates directly. However, the
debugger-backed probe leaves the candidate pointer words unchanged; actual
mouse motion and clicks still need verification in a running DOSBox-X window.

The automated ORBIT-dispatch probe is not part of the verified release path:
direct debugger queue injection is not equivalent to a real keyboard event and
must not be used as parity evidence.

`tools/verify_captive_target_route.sh DATA_DIR BUILD_DIR [TRANSIT_TICKS]
[ORBIT_SWEEP_TICKS]` checks the
initial target frame before input, sends the original keypad-7 make/break scan
through the CAPPO live FIFO, requires a changed complete runtime dump, and
checks CAPPO's internal destination point index. By default it selects point
1; `CAPPO_ROUTE_POINT_INDEX=43` selects the separately verified Mission 0001
point at map cursor `(48,24)`. The verifier also accepts any index from 1
through 150: it searches the current CAPPO point table at original map scales
7 through 0, calculates a reachable cursor cell, then pans through CAPPO's
normal keypad input path. It rejects a point if no cell is reachable. These
are live emulator inputs and retain CAPPO's point lookup. A `0xFFFF` index is
an unresolved route even if the UI says `FLIGHT PATH SET`. If
`TRANSIT_TICKS` is supplied, the harness advances only CAPPO's original timer and
compares each resulting full VGA surface byte-for-byte with the checked-in
orbit and landing PNG checkpoints. If the valid route reaches internal phase
6, it reads CAPPO's selected point metadata and enumerates every reachable
cursor cell matching the original 151-entry lookup at all map scales 0 through
8. A live run checked 39 matches at scale 7, 11 at 8, 8 at 6, 2 at 5, and no
matches at scales 4 through 0; all retained `DS:92E6/92E8=0xFFFF`. It also
checked the four cursor positions adjacent to the scale-8 center. The harness
sends keypad 9 only if CAPPO resolves point metadata; an unresolved `0xFFFF`
pair is not treated as a landing attempt. The probe never writes CAPPO's
private state. `ORBIT_SWEEP_TICKS` optionally samples the selected cursor's
landing metadata every 16 original timer ticks while CAPPO remains in phase 6,
then performs the same scale/candidate search. The 4,000-tick result is
recorded in [Captive-Technical.md](Captive-Technical.md).

The verifier removes its temporary DOSBox memory dumps and logs on both success
and failure. To retain a failed run for local diagnosis, set
`CAPPO_KEEP_FAILED_TEMP=1`; those files can contain original game state and
should stay outside the repository.

A local raw-state comparison after keypad 7 showed that unresolved index
`0xFFFF` routes can reset `98E0` without proving arrival. The valid point-1
route behaves differently: the preserved 10,080-tick dump retains
`98DE=1` and reaches `98E0=6`. At unpacked offset `0xE508`, phase 6 updates the
orbital animation and recomputes the projected destination point. The live VGA
frame displays CAPPO's original `SWAN NOW IN ORBIT` message even though its
planet-specific grid does not match the generic orbit screenshot. After
an earlier keypad-9 probe changed raw action state `DS:1663:98BA` from 0 to 1,
then to 3, while `98E0` remained 6. The pre-input dump had
`DS:92E6/92E8=0xFFFF`, so this did not demonstrate a valid landing attempt.
The phase-6 action-start routine copies a selected point into the saved landing
request, but the key dispatcher and complete action path remain unmapped. Four
adjacent original keypad cursor positions also left
the point at `0xFFFF`, so no valid LAND command or dungeon handoff has yet been
demonstrated.

The diagnostic sequence harness currently uses DOSBox-X's debugger and its
precise timer stepping after the original INTRO/FILEPLAY handoff. A separate
normal launch through `tools/run_captive_dosbox_x.sh` was observed to reach
CAPPO's live Holomap. A real keypad-6 input visibly moved the map cursor, and
keypad 7 displayed `FLIGHT PATH SET`. After ten seconds the screen still showed
that message, with no verified arrival or orbit state. This confirms that the
normal session accepts keypad input, but the selected point was not
authenticated, so the message alone does not establish a valid route. An
earlier normal-startup probe that injected INTRO keys did not pass the intro's
physical-input wait; it remains an unverified unattended launch method. Do not
interpret either result as proof of arrival or landing.

**Correction (2026-12-08):** a fresh normal-mode run with the local TSR's
initial wait increased to 600 guest timer ticks passed the video-mode prompt
and reached CAPPO Mission 0001 without manual input. See the run instructions
above. This fixes the unattended startup gap only; the route described here
still does not authenticate arrival or landing.

The full-sequence diagnostic may log CAPPO's live `CS:IP`, `DS`, `AX`, `SI`,
and `DI` after scan `47`. Those registers are observation evidence only. In
particular, the previously recorded `0824:CF87` address byte-matches source
offset `0xD387`, a rendering helper, and is not an Orbit/arrival proof. The
probe never writes a guessed orbit or landing state into memory; only a changed
original VGA frame and matching original runtime state can advance the parity
boundary.

When a real landed checkpoint is available, validate its dungeon map and
GM.EXE handoff before interpreting it:

```sh
build/captive_map_dump --dungeon-handoff /path/to/local/MEMDUMP.BIN
```

This mode reads the documented dungeon DGROUP (`0x0E3F`) and fails closed
unless the player is on GM's entry marker. It prints only the checkpoint
coordinates and four generator words before the existing raw map diagnostics.
Keep the dump in local temporary storage; it is not a repository fixture.

## Troubleshooting

### DOSBox-X debugger stepping

`VRT` and `TIMERIRQ` are DOSBox-X debugger observation commands, not Captive
commands. `VRT` resumes execution to the next vertical retrace, while
`TIMERIRQ` runs one emulated system-timer interrupt. Neither command may create
a planet, route, orbit, landing point, dungeon, or status message. A debugger
session that reaches `FLIGHT PATH SET` is still only a route-selection result;
arrival must be observed in the original CAPPO state and VGA output before
`LAND` can be tested.

Do not use debugger stepping during normal play. It can pause the original
game, alter input timing, or leave DOSBox-X at a debugger prompt. The
repeatable interactive procedure remains the authentic `CAPTIVE.BAT 1` launch
described above.

| Symptom | Correct action |
|---|---|
| VGA choice does nothing | Click inside the game viewport, then press `1`. |
| Debugger window appears | Quit and restart with the normal helper; remove debugger flags. |
| System pointer moves but Captive pointer does not | In a normal running DOSBox-X session, click the game viewport to capture the pointer; the supplied profile must say `mouse emulation=locked`. Press `Ctrl+F10` once if the pointer was released, then click the viewport again. |
| Keypad controls do nothing in the holomap | Turn Num Lock off. On the tested macOS keyboard, `Num Clear` toggled it off and keypad-3 then visibly zoomed the original holomap once. This confirms keypad-3 only; it does not verify Orbit or LAND. |
| The ship is still in transit | Wait for the original orbit/arrival state before pressing `9` for LAND. |
| A landed view contains only water | Restart from orbit and fly to the white landing circle. |
| The viewport looks stretched or corrupted | Use the repository profile; it forces VGA, surface output, integer scaling, and the CAPPO-compatible VGA memory setting. |
| An old or unexpected game state appears | Close every old DOSBox-X window and follow the Daily reset checklist. |

### Strict landing verification

Set `CAPPO_REQUIRE_LANDING=1` when running
`tools/verify_captive_target_route.sh` to require an authenticated dungeon
handoff. Strict verification enables projected orbit probing by default so
the original DDEF marker can be selected. An explicit
`CAPPO_PROBE_ORBIT_PROJECTED` value overrides this default for diagnostics.
The default diagnostic can finish successfully after selecting a
route or reaching orbit. Use `CAPPO_DOSBOX_READ_ONLY=1` to mount the original
directory read-only.

Cursor panning now sends short keyboard batches and checks the resulting
cursor position after each batch. The harness acknowledges each completed
batch even if the resulting memory is unchanged. This avoids treating an
in-progress batch as a failed input.

The target-route verifier resolves the reference-frame data root before
selecting the nested DOS mount directory. This keeps frame verification tied
to the local reference files when the original executable is under
`captivedebug/captive`.
