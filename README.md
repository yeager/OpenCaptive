# OpenCaptive

**Current release: v1.1.298**

A modern C/SDL3 reimplementation of **Captive** (1990) and **Liberation: Captive 2** (1993) by Antony Crowther, published by Mindscape.

With the DOS files, **Captive** plays with its original programs. OpenCaptive
contains a small PC (processor, VGA, AdLib, Sound Blaster, mouse, keyboard) that
runs your own copies of `FILEPLAY.EXE`, `CAPPO.EXE` and `GM.EXE`, so the intro,
space flight, bases, droids, shops, music and missions are the original ones. No
DOSBox is needed. Save games go to OpenCaptive's save folder as `CAPTIVE0.SAV`
to `CAPTIVE9.SAV`; your game files are never changed. Use the mouse as in 1990.
W/S/A/D walk and Q/E turn, F11 is full screen, and F10 returns to the menu. A
complete play-through of a mission has not been done yet.

OpenCaptive's own rewrite of Captive is still in the menu as an unfinished
version, and with `--captive-remake`. Its Mission 0001 path supports holomap
navigation, orbit, landing, first-base entry, movement and save/Continue. Some
routes still require pause recovery and natural return remains unverified. The
text about the native game below is about this version.

Native music uses locally supplied MIDI tracks through the shared OPL player.
Audio is paced by device consumption. Full-mix listening verification remains
open. Original game media must be supplied locally and is excluded from releases.

**Liberation** can be played from the first mission to the last with the Amiga
files. Building interiors are menus, not rooms to walk in. The CD32 version has
not been played through.

The native holomap checks the discovered-marker mask and saves it with the
game. F5 and F9 save and load from the holomap as well as the dungeon.
Holomap saves restore the ship, discoveries, and map view.
Use the navigation view's SAVE and LOAD buttons or Shift+F5 and Shift+F9
to choose a slot. Plain F5 and F9 use the current quicksave slot.
Click within the map to center that location on the nearest keyboard
pan step. Use the arrow keys to refine the position and keypad 1/3 to zoom.
Drag with the left mouse button to pan in four-pixel steps. Dragging is a
native convenience whose original-runtime behavior has not been verified.
The mouse wheel also zooms when the pointer is over the native map.
At maximum zoom, the native point hint marks an exact landing target with
LAND TARGET. Orbit and the selected flight route are still required to land.
Press Tab or Shift+Tab to cycle through discovered landing points. This native
convenience zooms to a selectable point. During probe selection, Tab still
cycles the carried probes. On the desktop holomap, click PROBE to select a
carried probe or NEXT to cycle landing points. While a probe is selected,
NEXT cycles carried probes and CANCEL clears the selection.
At maximum zoom, discovery focus skips points hidden by another landing
target. Mouse-reachable positions are considered when keyboard panning cannot
reach the landing window.
Press H in the native holomap or orbit view for controls. Press any key to
return to the same view.
In the dungeon map, click a visible passage entrance to guide the party to
its entry. The waypoint clears after the passage transports the party.
For a usable passage command, guidance leads to the adjacent interaction
position even if the command cell can also be walked onto.
Click a visible probe computer to approach it. When its unused entry record
matches, the guide tells you which way to face and when to press Enter.
Successful use clears the selected waypoint. Cancelling the password dialog
keeps it available for another attempt.
After a dungeon probe reveal, tap the return footer, press Escape, or
right-click to return to the dungeon.
To launch a carried probe with one drag, drag it from the droid inventory
over the Holomap command, then release it over the map. Releasing outside
the map keeps the probe selected and in the inventory.
When a walkable exit is blocked but an adjacent return passage can be opened,
the dungeon hint gives the facing direction. Tap the hint to turn and start
the passage, or face it and press Enter.
When a creature occupies a required waypoint, tap the footer to face it.
Once facing it, tap again to fire, select an armed droid, or open inventory
if no droid has enough energy and a usable weapon. Space also fires with the
selected droid. Use number keys 1–4 to select a droid and F1–F4 for inventory.
If the party runs out of power while the map is open, the footer shows the
recovery hint. Click it to select an available battery in the droid inventory.
The selected waypoint remains active after the battery interaction.
Once power is restored, the dungeon guide recalculates the route immediately,
even if the simulation has not advanced to the next tick.
The disk icon remains available while a dungeon computer is open. Right-click
to choose a save slot or left-click to choose a load slot. Cancelling the
disk dialog keeps the computer open. Loading restores the saved game view.
On the computer's droid roster page, click a numbered button to open its
details. The arrow keys and Enter also select and open it.
Touch controls provide Orbit, Probe, Next and Back on the holomap, and Find,
Land, Next and Back in orbit. The buttons move upward while a dungeon is
retained, leaving the Resume Dungeon button accessible.
On the dungeon probe map, touch controls offer Probe, Next, Drop and Back.
Tap a map position to drop a selected probe there. Drop uses the map center.
The native dungeon pauses when the game window loses focus or is minimized.
This also applies while browsing the dungeon's probe map. An in-progress
probe reveal is completed before pausing, preserving its discovery.
Resume from the pause menu after returning to the window.
Held navigation controls and unfinished map drags are released on focus loss
or minimization. Release held movement keys before resuming navigation.
Queued movement and pan key presses are discarded across view handoffs until
the release gate clears.
Native flight advances at the measured 74 ms cadence. After a long host stall,
it discards excess pending ticks to keep the interface responsive.
Press I or F1–F4 in the native holomap to open a droid inventory.
The native navigation buttons remain visible over the reference map and orbit
views. The disk button opens load with a left click and save with a right click.
During flight, click CANCEL FLIGHT or press Escape to return to the holomap.
From an orbit retaining a dungeon, press R to resume it. Escape requires a
second press within three seconds before discarding the retained dungeon.
The touch Back button uses the same confirmation.
When another route is selected in orbit, the touch LAND button becomes FLY.
Enter activates the displayed LAND or FLY action. Keypad 9 remains the
dedicated LAND command and O requests a new orbit.
Tap FLY again to confirm if the current dungeon will be discarded.
The dungeon waypoint and map visibility are retained when resuming from orbit,
including after saving and loading that orbit. The local flow check exercises
both map visibility states with a selected waypoint across this round trip.
Tap a dungeon message that offers pause recovery to open the pause menu.
Sealed alternate landing maps also show this option when their orbit is verified.
Messages asking you to wait for a transition do not open it.
Selecting another destination with ORBIT likewise requires a second ORBIT
action on the same destination within three seconds.
Alternatively, click CONNECT DROID CHIP to select the next unconnected
droid's chip. This opens the inventory with the chip selected. Press Enter
to continue to the head socket and name entry.
In the dungeon, click the movement message to select the first chip when
no droid is active.
Use Tab to
switch to inventory, select a planet probe with Enter, then press H to return
with the probe selected. Escape cancels the selection.
Within the native inventory, F1–F4 or 1–4 switch droid slots while retaining
a selected probe. In a dungeon, F5 saves the underlying game view and F9
loads the selected save, returning to the loaded game view. This also works
in the droid panel opened during a placement pause. Loading checks whether
the next dungeon tick still requires a placement pause.
Use `[` and `]` or the numbered page button to browse the additional carried
slots. Select a row on the first inventory page before changing pages. Enter
on an additional slot swaps it with that selected row. D places the selected
additional item at the party's feet when dungeon placement is available.
Inside a native dungeon, select a planet probe in inventory and press H to
open the map while retaining the dungeon. Drop the probe with Space or a
map click. The map's pan and zoom buttons also work in this view. Tab cycles
carried probes in party order, and P cancels or selects a probe. Escape or
right-click returns to the dungeon after the reveal.
Save and load are available again in the dungeon.
Probe computer guards can drop a clipboard. Collect it and select it in
either inventory area to read its password, then enter the password at the
computer. Click the clipboard row to select it without moving it.
The accepted password discovers the next base directly on the holomap.
The precise original clipboard drop behavior still needs live verification.
Press P in the native holomap to select a carried planet probe directly, then
use Tab or Shift+Tab to cycle through probes in either direction in displayed
droid-tab order, including after the tabs have been rearranged. Then
drag its highlighted panel onto the map, click the map or press Space to drop
it at the cursor. Releasing a drag outside the map keeps the probe selected.
The view moves toward
the newly discovered marker.
Press Escape during a native reveal to finish its animation immediately.
If a dungeon update advances the navigation seed during the reveal, the map
retains its point layout and live marker flags for subsequent saves.
From a dungeon, press Escape again to return to the dungeon.
Saved reveals retain the locked map view. Loading rejects a checkpoint whose
reveal view differs from its saved starting view.
If a dungeon route fails after the navigation seed advances, holomap recovery
can retain the original point layout when its generator handoff matches.
If the destination cannot be selected for landing at maximum zoom, or all
markers are already discovered, the probe stays in inventory. Escape cancels
the selection.
In native flight, press Escape or right-click to cancel and return to the
holomap at the current ship position.
When retaining a dungeon in orbit, LAND requires a second action to replace
it. Opening another control or losing window focus cancels that confirmation.
In native navigation, use = or + to zoom in and - to zoom out. Press O to
request orbit. In native orbit, press L
to focus the selected route's landing point, then Enter to land. Keypad 9
also lands when the cursor selects a valid landing point.
In the save and load dialog, number keys and keypad digits select slots 1–10
with 0 selecting slot 10. Home selects Quick Save.
On the ground, the control cluster can be clicked for movement, turning and
floor changes. Hold an arrow to keep moving. Iris controls are clicked on
the projected door. Press M to toggle the full-level map overlay. It shows
visited cells only, unless the reveal-map option is enabled. The overlay is
an OpenCaptive convenience.
Click a visited map cell to show a route and the next direction. Click the
same cell again to clear it. Press R to switch to the other map guides.
The map also shows the next direction when approaching an occupied cell
or exploring toward an undiscovered area.
The route guide also shows the next action at the setup or return destination.
Close the map to act on the hint. The route guide also shows clickable
steps in the dungeon, including explored frontiers when the destination is
hidden. The route updates as you move and requires normal movement input.
In the native droid panel, drag one droid tab onto another to swap their
positions. The selected droid keeps its identity. Slot order is preserved
in normal saves and portable cross-saves. Keys 1–4 and F1–F4 select the
corresponding displayed slots.
The native dungeon tracks active play time at 60 ticks per second. Menus and
pauses suspend the clock, and long host stalls are capped on resume. Movement
cooldown advances with committed dungeon ticks, including during replay.
Hold a turn key with a movement key to turn while walking. Turning continues
during the movement cooldown.
Ground control buttons also repeat while held. A mouse movement button can
be combined with keyboard turning, and a mouse turn button with keyboard movement.
Landing and returning to navigation release held controls. Release movement
keys before using them in the new view.
Optional mouse look is active only in the focused dungeon. Opening a dialog,
changing views or losing focus clears accumulated pointer motion.
During a return preview, the dungeon view follows the temporary camera while
the party remains at its saved position. Controls at the party position stay
inactive while the camera is displaced.
Return-preview saves retain the camera facing. Saves with inconsistent
camera and party directions are rejected without replacing the checkpoint.
At an inactive return edge, tap the on-screen notice or open Pause to see
the available return options.

Native dungeon movement replay dispatches recorded movement on the active tick
clock. The left and right arrow keys strafe, while A/D and keypad 7/9 turn.
Older recordings made with arrow keys may contain turn actions because of
the earlier encoding. Indexed iris clicks, accepted wall controls and front interactions are recorded
with their viewport coordinates and replayed through the native hit tests.
New recordings distinguish keypad 1/3 from comma/period. Older recordings
retain their original comma/period interpretation.
Other mouse actions remain unverified in native play.
In a droid inventory, drag ordinary items between rows to move or swap them.
While holding an item, hover over a droid tab to switch inventories, then
release on the destination row. Probes can move to an empty row this way.
Release on the original row to activate an item as usual. Dropping outside
the inventory cancels the drag. Probes retain their separate holomap handoff.
Probe transfers respect the receiving droid’s carried-item capacity. A failed
transfer leaves the probe and pending drag in place.
When the passage command is available, clicking its command area selects it.
Click the lower command strip to apply the selected command. A notice confirms
the selection, which is retained when saving and loading.
Recordings hold up to 65,536 inputs. If further inputs are dropped, the
program reports the limit on exit and leaves any existing replay file intact.
The original drag interface, animated reveal, base-computer retrieval and
return-to-ship flow remain unfinished.
Leaving native orbit for the holomap clears the abandoned dungeon state while
preserving live navigation flags. This also applies after stranded-landing
recovery.
If the initial setup landing has no available step, tap the passage notice
to open Pause. A verified orbit can be resumed from there.
The pause menu asks for a second selection before abandoning a dungeon.
During a placement pause, select two numbered party slots with keys 1–4
or the numbered controls to swap their order. Each control shows the slot
and droid record number, for example `1:4`. Retry checks the next runtime
tick before resuming. Swapping can change which active slots match a
placement selector. It does not guarantee that the placement can continue.
Press R or select FIND to retry in place when the next tick is clear.
Otherwise it searches turns and party swaps, then tries a guarded step.
FIND can also combine a party swap with a turn and a guarded step.
If needed, it also searches for a door that can be opened after turning.
Opening must allow a complete tick or a guarded step and tick. A verified
recovery resumes play.
Escape cancels the confirmation.
The original emulator route remains available as a local reference; its
save/load round trip still needs verification.

## Downloads

Pre-built packages for all platforms are available on the [Releases](https://github.com/yeager/OpenCaptive/releases) page. Maintainers can also run the **Release** GitHub Actions workflow manually with a version such as `1.1.125`; tag-based releases remain supported.

| Platform | Package |
|----------|---------|
| Linux x86_64 | `.deb`, `.rpm`, `.AppImage`, `.tar.gz` |
| macOS arm64 | `.dmg` (app bundle) |
| Windows x64 | Inno Setup installer (`.exe`) |
| Android | APK (`.apk`) |
| iOS arm64 | Sideloadable IPA (`.ipa`) |

## About the games

### Captive (1990)

A sci-fi first-person dungeon crawler. You play as a prisoner controlling four battle droids remotely through a briefcase computer. Your droids fight through procedurally generated space bases across 10 planets, battling 25 creature types and solving puzzles to secure your freedom. Originally released for Amiga and Atari ST, later ported to DOS.

### Liberation: Captive 2 (1993)

The sequel expands into a cyberpunk city setting with hundreds of interactive buildings, detective-style gameplay, and on CD32 — voice acting and a CD-quality soundtrack. Developed by Byte Engineers. Features procedural city generation, 3D textured rendering, and a reputation system.

## Credits

- **Game design and programming**: Antony Crowther
- **Published by**: Mindscape International
- **Liberation developed by**: Byte Engineers
- **OpenCaptive**: Daniel Nylander

## Features

### Both games
- Hash-verified original data discovery and format decoding
- Original-resolution presentation paths for verified runtime slices
- OPL2 FM synthesis (AdLib emulation) for music and sound effects
- Optional HQ MIDI output filter (`--hq-midi`)
- 19 languages (English, Swedish, German, French, Spanish, Italian, and 13 more)
- Save/load with multiple slots
- Per-user save storage, independent of the launch working directory
- Optional display enhancements: scanlines, CRT curvature, bilinear filtering, integer scaling
- Optional xBRZ framebuffer upscaling at 2x, 3x or 4x (`--hd-upscale`)
- Optional widescreen presentation (`--widescreen`), using a 16:9 output or
  the configured `widescreen_width`; native game frames remain unchanged
- Gamepad and keyboard controls

### Captive
- 10-mission campaign with procedural dungeon generation
- 25 creature types across 8 categories with documented source references
- 38-item weapon catalog with documented damage tables
- 112-entry viewport descriptor table extracted from CAPPO.EXE
- 63 MIDI music tracks across 14 categories
- 49 AdLib SFX sequences with bytecode interpreter (4 voices, 70 Hz)
- Intro cutscene playback (ANM format)
- Native Mission 0001 navigation and LAND, movement/save and chip/name activation.
  Routes 1 and 43 have local CAPPO landing comparisons. Routes 108, 124 and 136
  also enter native GM maps. The first-base iris is implemented. Other bases
  may contain unsupported map records, and full campaign parity remains unfinished
- Droid configuration, body part damage, energy system

### Liberation
- Procedural city generation (64×64 grid, 9 building types, 8 visual themes)
- 3D textured viewport with perspective projection and z-buffer
- NPC dialogue, shops, bars, police and reputation systems
- CD audio music playback (10 Red Book tracks from CD32 disc)
- Speech/voice sample playback
- Original Amiga/CD32 indexed color palette for city rendering
- Day/night cycle, taxi system and industrial hazards
- Building-interior flow, mission briefings and endgame cutscenes
- Crime system, city destruction, NPC pedestrians and police chase

### Start menu
- Game cards with SHA-256 data verification status (checkmark/cross)
- Continue game from existing saves
- Settings panel (24 options: display, audio, language, data path and gameplay)
- `WINDOW SIZE` provides presets; changing `SCALE` explicitly selects a custom
  native-size window and is preserved when launching from the menu
- Audio output can be set to 22,050, 44,100 or 48,000 Hz; the choice applies
  when the next game session starts and is shared by SFX and MIDI playback
- About/Credits screen
- Controls reference (F1)
- In-game F10 runtime popup: change display effects and toggle cheats in real time (God Mode and Infinite Energy work in both games)
- Data Scanner (D key) — reports verified game files per game
- Scanner results are cached by file identity and metadata, so unchanged files are not hashed again; the initial scan runs incrementally in the background, while D opens the visible progress view
- If multiple verified versions of a game are available, launch opens a localized version-selection popup
- With `cross_save=1` or `--cross-save-export`, Captive F5 saves also create a
  portable `.ocsv` file beside the normal save (`opencaptive.ocsv` or the
  matching quicksave slot). Cross-save version 3 preserves equipped shield
  IDs and durability while still importing versions 1 and 2.

## Building

Requires CMake 3.20+, a C17 compiler, SDL3, SDL3_ttf, and zlib.

```bash
cmake -S . -B build -DCMAKE_C_COMPILER=cc -G Ninja
ninja -C build
```

## Testing

```bash
ctest --test-dir build -j4 --output-on-failure
```

The test suite covers format decoders, game logic, combat, save/load, map generation, audio, rendering, UI, localization catalogs, and release-version consistency.

For an additional memory and undefined-behavior check with Clang:

```bash
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=clang \
  -DOPENCAPTIVE_SANITIZERS=ON
cmake --build build-sanitize -j4
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build-sanitize --output-on-failure
```

For a local native-flow check, pass the game-data directory and build directory
to `tools/verify_captive_local_flow.py`. Use `--timeout 600` for slower builds.
The timeout applies to each process and its failure stage is included in the report.

To run the native flow with address and undefined-behavior sanitizers as
well, provide the local Captive directory:

```bash
sh tools/verify_captive_sanitizers.sh --local-data /path/to/captive
```

This optional check can take substantially longer than the release build.
It uses isolated temporary saves and does not upload game data.

## Running

For the repeatable Captive DOSBox-X startup and troubleshooting procedure, see
[`docs/Captive-DOSBox-X-Startup.md`](docs/Captive-DOSBox-X-Startup.md).

```bash
./build/opencaptive --data ~/.opencaptive
```

To play the original Captive in DOSBox-X instead of the built-in PC, pass the local directory containing `CAPTIVE.BAT`:

```bash
./build/opencaptive --captive-emulator \
  --data-dir ~/.opencaptive/captivedebug/captive
```

After the original landing action has produced a valid dungeon map, press
**F11** to continue that captured map in native play. The emulator stops, and
the native game uses the original runtime position for movement and saving;
undecoded GM parameters and entities are not guessed.

### Default data paths

| Platform | Default path |
|----------|-------------|
| Linux / macOS | `~/.opencaptive` |
| Windows | `<install dir>\data` |

Original game files and reference captures stay local. Optional captures in
`<data-dir>/reference-frames/` provide the reference-based navigation UI.
Without them, native navigation draws the decoded points on a simple map with
keyboard controls. Original screen appearance and landing previews still
depend on the captures. CAPPO descriptors are decoded from the authenticated
local executable at runtime. Captures are excluded from source and builds.

Place your game data files (ZIP archives, loose files, ADF disk images) in the data directory, or pass one ZIP archive directly to `--data`. Files are identified by SHA-256 content hash — filenames don't matter. Nested ZIPs, ADF disk images, and ISO tracks are scanned automatically. The scanner reuses cached results for unchanged files and rescans only files whose size, timestamp, or identity changed.

### Command-line options

| Flag | Description |
|------|-------------|
| `--data <path>` | Path to game data directory or one ZIP archive |
| `--game captive\|liberation` | Start specific game directly |
| `--platform dos` | Captive runtime platform (the current playable renderer) |
| `--captive-route-check` | Headlessly exercise Mission 0001 navigation, CAPPO-table flight, authenticated LAND, and first-base movement |
| `--captive-route-index-check N` | Exercise native navigation, LAND and movement for route N using diagnostic probes |
| `--captive-flow-check` | Drive the start menu through navigation, LAND, native viewport checks, droid connections, iris opening, passage, save/load, orbit resume and retargeting |
| `--captive-continue-check` | Verify Continue after restart at `(22,21)` with the first-base iris open |
| `--captive-dungeon` | Developer/verifier entry using the recovered Mission 0001 GM handoff |
| `--scale <N>` | Window scale factor, 1-5 (default: `3`) |
| `--lang <code>` | Language code (en, sv, de, fr, es, it, ja, ko, zh, ...) |
| `--fullscreen` | Start in fullscreen mode |
| `--verify-data captive\|liberation` | Verify game data and exit |
| `--hd-upscale` | Apply xBRZ upscaling to native game frames |
| `--upscale-factor <N>` | xBRZ factor: 2, 3 or 4 (implies `--hd-upscale`) |
| `--widescreen` | Expand the game presentation horizontally to 16:9 |
| `--hq-midi` | Enable the enhanced MIDI output filter |
| `--replay-record` | Record Captive inputs to `opencaptive.ocrp` on exit |
| `--replay-output <file>` | Select the output file for replay recording |
| `--replay-play <file>` | Play back a recorded Captive replay |
| `--version` | Show version and exit |
| `--help` | Show help and exit |

### Controls

#### Movement
| Key | Action |
|-----|--------|
| W / Up / KP8 | Move forward |
| S / Down / KP2 | Move backward |
| Q / Left / KP4 | Step left in Captive |
| E / Right / KP6 | Step right in Captive |
| A / KP7 | Turn left in Captive |
| D / KP9 | Turn right in Captive |

In Liberation, Left and Right turn the party.

#### Combat and items
| Key | Action |
|-----|--------|
| Space | Fire weapon |
| Enter | Use item / Interact |
| Tab | Cycle droids |
| I | Inventory |

#### System
| Key | Action |
|-----|--------|
| F5 | Save game (also exports `.ocsv` when cross-save export is enabled) |
| F9 | Load game |
| F6 / Shift+F6 | Cycle save slots forward / backward |
| M | Toggle dungeon map overlay |
| R (on dungeon map) | Cycle route, passage, probe computer and hidden guides |
| Z | Toggle native dungeon sleep. The dungeon map also has a Sleep button. |
| Shift+M | City map (Liberation) |
| H | Help screen |
| ESC | Pause menu |

Sleep advances the native dungeon clock at eight times normal speed until
an event or input wakes the party. Its speed follows elapsed time across
render rates, with bounded catch-up after a delayed frame.

On the native dungeon map, click a cell to select a route, or hold Shift
and use the arrow keys to position the outlined cursor. Shift+Enter selects
the cursor cell. Selecting the party's cell clears the waypoint.
Clicking a cell also moves the keyboard cursor there, so you can continue
positioning it with Shift and the arrow keys.
Closing the map keeps the waypoint. The first-person view shows the next
direction, how to open a door or iris, and the interaction needed at a selected passage.
Click a walking hint to take one ordinary step toward the waypoint. Reopen the map
to change or clear the waypoint. Opening help or the probe map preserves it.
Navigation help also preserves the partial flight or orbit tick when closed.
Window focus loss and minimization preserve that tick phase as well.
Loading a save restores its route guide and waypoint. Older saves without a
guide selection start with the guide disabled.
Saving from the pause menu also preserves a waypoint when the map is closed.
If the save folder is full or not writable, the game reports the problem.
An unsuccessful write leaves the previous checkpoint intact.
When an adjacent occupied waypoint offers a return to orbit or holomap, tap
the left half of the status panel for the waypoint action or the right half
to open the pause menu with the recovery option selected.

The dungeon route guide includes indexed irises that can be opened and
crossed after their passage animation. It names the direction when the next
step requires opening an iris. For an openable door, the guide tells you
which direction to face before pressing Enter. Selected map waypoints use
the same hints. The guide leaves the panel state unchanged.
After selecting the passage or probe guide with R on the dungeon map,
close the map to see its next step in first person. Reopen the map and
press R to change or hide the guide.
Click a verified return passage on the dungeon map to guide the party to
an adjacent cell. Face the passage and press Enter to start its transition.
With an idle return clock, the route guide searches the explored frontier
when no verified passage is visible and reachable. It resumes edge guidance
when the transition has completed.
The probe computer guide follows explored cells to a reachable, unused
computer record. Face the indicated direction and press Enter to interact.
While walking toward a passage or probe, the guide shows the next direction
and any required door or iris interaction. Once adjacent, it shows the
direction to face for the interaction.
When no passage or probe computer is known, the corresponding guide highlights
a nearby reachable cell that can reveal more of the map. Follow the trail and
the guide will switch to a verified target when one becomes visible.

When the return clock is idle, the route guide first points to a visible,
reachable passage whose transition passes the native path check. Face it and
press Enter to start the transition. The guide then resumes return guidance.
| F1–F4 | Open the corresponding droid panel in Captive |
| F10 | Runtime options popup: display effects, overlays, and cheats |

Saving with a dungeon waypoint selected retains it and restores the dungeon
map's visibility on load. Closing the probe map preserves the selected waypoint.
Older saves have no selected waypoint.

The native Captive flow opens at the holomap, follows the recovered Mission
0001 flight model to orbit, and accepts keypad-9 landing only when the
authenticated scale-0 point-1 projection is under the cursor. Holomap panning
accepts arrow keys, WASD, and the numeric keypad; keypad 1/3 control zoom. The
native navigation arrows can also be held with the mouse to repeat panning.
Navigation saves retain the map cursor position, including when using the mouse
to select a point. Older saves resume with the default cursor position. The
route enters the GM.EXE-generated Mission 0001 dungeon using the captured `0/0/2/0`
parameters. The native first-person map supports numeric-keypad movement (2/4/6/8 to move,
7/9 to turn), interactions, and F5/F9 save/load. With `--automap` enabled, F8 shows the
minimap using the dungeon’s persistent visited cells. The CAPPO player checkpoint
is authenticated. Initial energy and chip/name activation are implemented. The
native iris route has not been authenticated against CAPPO. This
slice does not yet provide a complete Captive campaign. `--captive-dungeon` remains a
direct generator entry for engine verification. In the native orbit view,
a LAND-LEV0 hint appears when the cursor satisfies the landing gate.

After changing the game-data directory in Settings, starting Captive reloads
the graphics from the selected directory before opening the holomap.
Movement no longer treats unpopulated body slots as damaged legs. The
legacy slowdown for populated slots remains an approximation until the
original Captive body records are fully mapped.

Native dungeon actors can attack during committed world ticks. Their movement
is controlled by the dungeon scheduler. Incoming hits now update the packed
component records of connected native droids using the shared CAPPO component
hit continuation. Target selection, damage amounts, status effects and the
ten-tick combat cadence still use the compatibility combat model. Native defeat handling and inventory transfers remain incomplete.
Connected droids can fire and receive XP before native health fields are mapped.
Player weapons, spray splash and grenades apply CAPPO 8D92 resistance and hit
rolls to bound dungeon instances. Native direct fire follows the party's
cardinal line of fire. Range and grenade strength remain compatibility rules. An exact reduction to zero leaves the instance
alive until a later lethal hit.
The packed slot-condition update at CAPPO 8B93 is now independently
verified against local DOS execution with
`python3 tools/verify_captive_damage_slot.py /path/to/Captive_DOS_EN.zip`.
This verifies the update before slot recalculation.
The bounded slot-selection routine is also checked with
`python3 tools/verify_captive_slot_selection.py /path/to/Captive_DOS_EN.zip`.
It reads the selection steps from the local executable and rejects invalid
or cyclic traversals. The oracle checks every occupancy mask and start slot.
Starting packed component records are now initialized from the authenticated
local CAPPO module and preserved in saves. Versions 18 through 21 remain
readable. Versions 18 and 19 are still written without component records.
The local check
`python3 tools/verify_captive_starting_components.py /path/to/Captive_DOS_EN.zip /path/to/captive_navigation_exe_check`
compares initialization with CAPPO. Inventory transfers still need to keep
these records synchronized.
Native passage, enemy and poison hits use CAPPO's component selection, damage roll,
packed condition update and disable handling. The enemy strength supplied to
that continuation remains a compatibility value. Check the cache with
`python3 tools/verify_captive_slot_cache.py /path/to/Captive_DOS_EN.zip`.
This path currently uses the compatibility attack amount and a randomly
chosen starting slot. CAPPO 8D69's disable decision is now applied after
component damage and energy changes. Disabled droids cannot move or fire.
Grenade input also uses native droid availability, allowing connected droids
without legacy scalar health to throw. Disabled droids cannot throw.
Party defeat checks use native droid availability, including after firing, so
legacy zero health cannot end a session while a connected droid remains active.
The decision is checked with
`python3 tools/verify_captive_disabled.py /path/to/Captive_DOS_EN.zip`.
Saves 24 and 25 preserve the disabled flag. On disable, packed inventory
records are prepared using CAPPO 5D88. The preparation is checked with
`python3 tools/verify_captive_component_transfer.py /path/to/Captive_DOS_EN.zip`.
The disable loop is checked with
`python3 tools/verify_captive_disable_slots.py /path/to/Captive_DOS_EN.zip`.
On statically classified accepting tiles, represented inventory records can be
dropped, collected and transferred between droids. Saves 28 and 29 preserve
these records and the placement decision. The static acceptance and redraw
rules are checked with
`python3 tools/verify_captive_drop_tiles.py /path/to/Captive_DOS_EN.zip`.
Dropping onto a passage invokes CAPPO's passage redraw and consumes the
first record. Subsequent records use the resulting tile. Other dynamic tile
classes retain the equipment until their placement rules are implemented.
The 2C and 2E cells follow CAPPO's phase-dependent rule and reject drops
during phase 3. Their acceptance outside phase 3 is checked by the same oracle.
The 1B cell accepts a drop when its position matches a live 1B record.
The local oracle also checks all four record slots and the missing-record case.
Cells 30–32 route drops to the adjacent quadrant selected by CAPPO's live
direction tables. The destination retains the component until collected there.
The oracle compares 2,000 position and table combinations with original code.
Installed equipment outside the ten
represented records and exact pickup slot selection remain incomplete.
Energy records collected into a component slot or moved from the carried bank
now update the droid’s live energy immediately.
Firing, energy drain, battery use and power-socket recharge encode the
fixed-point energy back into the component record using CAPPO 5DFC.
Saves 22 and 23 retain the fractional
energy byte. The encoding is checked with
`python3 tools/verify_captive_energy_encoding.py /path/to/Captive_DOS_EN.zip`.
Weapon energy cost and recharge amounts still use compatibility rules.

The native computer's buy, sell and repair slot selector also covers the
carried bank. Press ] or click the page indicator to cycle its pages.
Purchases respect the carried-item capacity.

Inventory pages can be changed with [ and ]. Drag a component between
primary slots and carried-bank slots, or between droids using their numbered
tabs. The destination page can be selected while holding the item. Swaps
preserve packed component records and reject transfers that exceed capacity.

Weapons held as packed catalogue records can now be fired directly from either
carried inventory bank. The original record stays intact, including its condition
and variant bytes. Combat currently uses the base catalogue weapon's stats;
grade-specific damage and ammunition handling remain unverified. A packed
battery can be consumed from the inventory when the droid needs energy.
The existing 50-unit compatibility recharge is used and the battery is
retained if charging is rejected. Select a packed battery in either inventory
bank and press U to use it. Enter on the additional bank retains its swap action.

At first-base entry, each droid carries its DROID CHIP. Open a droid panel with F1–F4 or inventory with I,
select the chip and then the head socket, and enter a name to commit it.
You can also drag the chip directly from its inventory row onto HEAD to
open name entry, including from the additional inventory pages. The
numbered buttons at the bottom of the panel select a droid. Escape
cancels name entry without consuming the chip. The native panel currently uses
the existing configuration layout. CAPPO's exact hit regions and presentation
remain unverified. The name-derived values and initial Robotics and Brawling
grades are applied and the connection is saved in native save version 13.
Starting energy is decoded from the verified local CAPPO executable. Body,
health and other component values still require mapping to the original records.
The native flow check also exercises flight and generated landing entry for all
11 discovery types, including the reserved destination with its required
marked count. These checks use synthetic discovery masks and do not establish
a continuous campaign playthrough.

The campaign remains incomplete.

To verify save discovery and Continue across two separate processes using an
isolated temporary home directory, run:

```bash
tools/verify_captive_continue.sh /Users/bosse/.opencaptive build
```

The script writes its test save only under the temporary home directory and
removes that directory when it exits.

## Supported game data

### Captive

25 required files identified by SHA-256 content hash, including the two boot
resources and the complete first-person atlas. Supported sources:
- DOS version (CAPPO.EXE, PL5 graphics, CAP_A.BIN sound driver)
- Amiga ADF disk images (880KB) — verified by `--verify-data`; native Captive
  runtime loading is not yet exposed as a playable source
- Atari ST disk images — format support is available for analysis; no separate
  Atari runtime source is currently exposed
- ZIP archives (nested scanning supported)

### Liberation: Captive 2

7 required files identified by SHA-256 content hash. Supported sources:
- CD32 ISO 9660 data track (MODE1/2352)
- Amiga OCS/AGA floppy ADF images
- ZIP archives containing the above

## Project structure

```
src/
  engine/     Game engine (start menu, combat, save/load, inventory,
              shop, puzzle, map generation, droid UI, terminal, spawner)
  game/       Liberation runtime (city navigation, dialogue, shops,
              building interaction, combat, NPC dialogue, save)
  render/     SDL3 renderer, 3D viewport, HUD, holamap, compositor
  audio/      OPL2 emulator, AdLib SFX, MIDI player, music, CDDA, speech
  data/       Format decoders (PL5, ANM, RNC, ArcD, CTV, AmSp, VGM,
              x3g, Img, FNT), VFS, SHA-256, i18n, ISO9660, ADF
  custom/     Optional features (replay, cross-save)
include/      Public headers
tests/        test sources, one CTest target each
docs/         Format documentation, disassembly notes
po/           Translation files (19 languages)
data/         Bundled fonts (DejaVu Sans Mono Bold)
assets/       Icons (SVG, ICO, ICNS)
tools/        Standalone utilities (hash_find, hash_extract)
```

## Reverse engineering

The following components have been cross-referenced against the original binaries:

| Component | Source | Method |
|-----------|--------|--------|
| Weapon damage encoding | CAPPO.EXE attack bytecode around 0x5380 | Disassembly |
| Creature attack damage | Bounded category/level compatibility formula | Runtime approximation; source recovery pending |
| Creature stats (25 types) | CAPPO.EXE DS:0xA1BF | Disassembly |
| Weapon damage (38 weapons) | CAPPO.EXE DS:0x9A42, 0x1A006 | Disassembly |
| SFX mappings (10 events) | CAPPO.EXE INT 61h sites | Disassembly |
| Combat PRNG | CAPPO.EXE at 0x9815 | Disassembly |
| MapGen cellular automaton | CAPPO.EXE at 0x39CC-0x3C21 | Disassembly |
| Generator placement | CAPPO.EXE at 0x1C3C | Disassembly |
| Weapon variant price records | CAPPO.EXE at 0x1A220+ | Disassembly; procedural item pricing remains open |
| CityGen grid (64x64) | Amiga CityGen 1.12 (10,824 bytes) | Disassembly |
| BuildingGen | Amiga BuildingGen (23,252 bytes) | Disassembly |
| PlotGen / ArcD | Amiga PlotGen at 0x302-0x520 | Disassembly |
| Game data assets | All platforms | SHA-256 content hash |

## Wiki

Full documentation is available on the [wiki](https://github.com/yeager/OpenCaptive/wiki):

- [User Guide](https://github.com/yeager/OpenCaptive/wiki/User-Guide) — Building, running, controls, settings
- [Controls](https://github.com/yeager/OpenCaptive/wiki/Controls) — Complete keyboard and mouse reference
- [CLI Reference](https://github.com/yeager/OpenCaptive/wiki/CLI-Reference) — All command-line options with examples
- [Custom Features](https://github.com/yeager/OpenCaptive/wiki/Custom-Features) — Optional enhancements beyond original parity
- [Developer Guide](https://github.com/yeager/OpenCaptive/wiki/Developer-Guide) — Code layout, architecture, contribution
- [Captive Technical](https://github.com/yeager/OpenCaptive/wiki/Captive-Technical) — DOS engine analysis, viewport, combat, MapGen
- [Liberation Technical](https://github.com/yeager/OpenCaptive/wiki/Liberation-Technical) — CD32 engine, CityGen, 3D rendering
- [File Formats](https://github.com/yeager/OpenCaptive/wiki/File-Formats) — PL5, ANM, RNC, ArcD, VGM, x3g, and more
- [Data Identity](https://github.com/yeager/OpenCaptive/wiki/Data-Identity-and-Verification) — SHA-256 verification system
- [Start Menu](https://github.com/yeager/OpenCaptive/wiki/Start-Menu) — localized version selection and launcher behavior
- [Internationalization](https://github.com/yeager/OpenCaptive/wiki/Internationalization) — 19-language translation workflow

## References

- [The Ultimate Captive Guide](https://captive.atari.org/) — comprehensive fan site
- [Captive on Wikipedia](https://en.wikipedia.org/wiki/Captive_(video_game))
- [Liberation: Captive 2 on Wikipedia](https://en.wikipedia.org/wiki/Liberation:_Captive_II)

## License

MIT License — see [LICENSE](LICENSE).

The native route check also exercises the complete landing transaction with a
synthetic visited flag and verifies the generated map and runtime. With the
route verifier’s isolated save directory it also checks save/load and resumed
runtime continuity. This probe
does not establish the full original revisit sequence.

Starting a new Captive game protects existing save slots from an accidental
first quicksave in each slot. Confirm replacement in the save dialog when
prompted. Subsequent quicksaves to that slot use the normal shortcut.
If a slot operation fails, the chooser reopens on that slot for another
attempt. Cancelling leaves the previous quicksave slot selected.
