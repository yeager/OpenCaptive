# User Guide

> Updated for v1.1.190. The launcher caches unchanged data-scan results and asks which verified version to launch when several versions are present.

> The native Captive path opens the verified holomap, follows Mission 0001 to
> orbit, and lands at the authenticated `LAND-LEV0` first-base point. The
> resulting map uses GM parameters `0/0/2/0`, matched cell-for-cell against the
> original runtime, and starts at CAPPO's captured pre-entrance checkpoint
> `(23,18)` facing south. Native SDL input opens the first-base iris, moves
> through it to `(22,21)`, and F5/F9 save/Continue preserves that open-door
> checkpoint across a process restart. The iris controls implement the
> documented sequence but have not been authenticated against CAPPO's own
> hitboxes. Droid chip/name activation, other mission entry states and CAPPO
> save compatibility remain incomplete.
> The start menu also offers **PLAY ORIGINAL IN DOSBOX-X**, which runs the local
> CAPPO runtime through a managed live session and displays its real VGA
> output in OpenCaptive. A live Mission 0001 test reached CAPPO's phase-6 orbit
> state, resolved a DDEF-projected marker, and changed CAPPO's LAND action and
> generic active-map decoder after keypad 9. GM.EXE did launch and returned
> successfully with its alternate-map parameters, but CAPPO stayed at
> `LANDING SUCCESSFUL` in phase 6/action 3; an Enter scan did not advance it.
> The runtime map output is not yet authenticated as a playable campaign dungeon,
> and the VGA frame did not match the landed reference. F7 opens the game's ten-slot
> save screen, and selecting a slot wrote `CAPTIVE6.SAV` in an isolated local
> copy. Loading that save back did not restore the moved position, so a complete
> save/load round trip remains unverified. F12 returns to the launcher.
> This requires DOSBox-X and Expect on macOS/Linux. The developer/verifier
> option `--captive-dungeon` starts the recovered Mission 0001 GM-generated
> one-level dungeon directly, including its validated supported creatures.

For original-runtime parity, do not treat a static frame, guessed coordinate,
generated route, or debugger register snapshot as a completed Captive
transition. The live route uses original CAPPO state changes, the decoded map
and actual input response as evidence; the current landing VGA comparison is
not an exact match to the checked-in reference.

## System requirements

- **OS**: Linux (x86_64), macOS 14+ (Apple Silicon), Windows 10+, Android 8+, iOS 15+
- **Dependencies**: SDL3, zlib (bundled in release builds)
- **Game data**: original Captive and/or Liberation media files (not included)

## Installation

### From release packages

Download from [GitHub Releases](https://github.com/yeager/OpenCaptive/releases):

| Platform | Package |
| --- | --- |
| Linux (Debian/Ubuntu) | `opencaptive_X.Y.Z_amd64.deb` |
| Linux (Fedora/RHEL) | `opencaptive-X.Y.Z.x86_64.rpm` |
| Linux (universal) | `opencaptive-x86_64.AppImage` |
| Linux (tar archive) | `opencaptive-linux-x86_64.tar.gz` |
| macOS (Apple Silicon) | `OpenCaptive-macos-arm64.dmg` |
| Windows | `OpenCaptive-X.Y.Z-setup-x64.exe` |
| Android | `OpenCaptive-android.apk` |
| iOS | `OpenCaptive-ios-arm64.ipa` |

The iOS archive is ad-hoc signed. Installation requires an appropriate
sideloading and signing method for the device.

When a native Captive dungeon is backgrounded, OpenCaptive pauses the game.
Return to the app and resume from the pause menu. Time spent in the background
is excluded from native navigation and dungeon clocks.

### Building from source

Requires CMake 3.20+, a C17 compiler (clang or MSVC), SDL3, zlib and Ninja.

```sh
cmake -S . -B build -DCMAKE_C_COMPILER=cc -G Ninja
ninja -C build
```

Release build:

```sh
cmake -S . -B build -DCMAKE_C_COMPILER=cc -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
```

Run tests:

```sh
ctest --test-dir build -j4 --output-on-failure
```

## Running

### Basic usage

```sh
opencaptive --data /path/to/your/media
opencaptive --data /path/to/your/media --game captive
opencaptive --data /path/to/your/media --game liberation
opencaptive --data /path/to/your/media --lang sv
```

### Default data paths

- **Linux / macOS**: `~/.opencaptive`
- **Windows**: `installdir\data` (relative to the installation directory)
- **Android**: `/sdcard/OpenCaptive`
- **iOS**: `Documents/OpenCaptive`

### Command-line flags

#### Game selection

| Flag | Description |
| --- | --- |
| `--data <path>` | Path to game data directory |
| `--game <name>` | Select game: `captive` or `liberation` |
| `--lang <code>` | Language code (see Internationalization below) |
| `--verify-data <scope>` | Verify data integrity: `captive`, `liberation`, or `all` |

#### Display settings

| Flag | Description |
| --- | --- |
| `--fullscreen` | Start in fullscreen mode |
| `--scale <N>` | Window scale factor (1-8, default: 3) |
| `--scanlines` | Enable scanline effect |
| `--crt` | Enable CRT curvature effect |
| `--bilinear` | Enable bilinear texture filtering |
| `--integer-scaling` | Force integer scaling (default: on) |
| `--no-integer-scaling` | Allow non-integer scaling |
| `--vsync` | Enable vertical sync (default: on) |
| `--no-vsync` | Disable vertical sync |
| `--fps <N>` | FPS limit: 0 (unlimited), 30, 60, 120 (default: 60) |
| `--brightness <N>` | Brightness level 0-100 (default: 50) |
| `--contrast <N>` | Contrast level 0-100 (default: 50) |
| `--renderer <mode>` | Render mode: `original` or `enhanced` |
| `--platform <name>` | Platform variant: `dos`, `amiga`, or `atarist` |

#### Information

| Flag | Description |
| --- | --- |
| `--help`, `-h` | Show all available options |
| `--version`, `-v` | Show version and author |

## Start Menu

The start menu uses a 9-item card layout:

### Top row: game cards

- **Captive card** — click or press Enter to start a new Captive game
- **Liberation card** — click or press Enter to start a new Liberation game
- Each card displays a checkmark (green) if game data passes SHA-256 verification, or a cross (red) if data is missing or fails verification

### Continue row

Appears when a valid save exists. Captive Continue selects the newest valid
numbered or unnumbered Captive save. The selection uses the filesystem
modification time, including subsecond precision where available. F5 and F9
then use the selected save target. With multiple quicksave slots enabled, F6 cycles to the next slot.

New saves are stored in the operating system's per-user OpenCaptive data
directory. Existing saves in the launch working directory remain available and
are used when no per-user save with the same name exists.

When cross-save export is enabled, F5 also writes a portable `.ocsv`
file after the native save succeeds. An export failure is reported in the
game. The native save remains available.

### Lower rows

- **Settings** — opens the 24-item settings panel
- **About** — version, credits, and license information
- **Controls** — input reference
- **Quit** — exit the application
- **Play Original in DOSBox-X** — launch `CAPTIVE.BAT 1` from the configured
  local data directory in the bundled DOSBox-X profile. For this action, set
  the data path to the specific folder that contains `CAPTIVE.BAT`; a parent
  data folder with several game copies is ambiguous. DOSBox-X must be
  installed; the game files are read in place and are not copied. DOSBox-X
  runs independently, so it remains open if OpenCaptive's launcher exits.

### Keyboard shortcuts in the start menu

- **D** — opens the Data Scanner (scans the data path, reports ZIP count, per-game SHA-256 verification status)
- **F1** — opens the Controls reference overlay
- **F10** — opens the in-game Runtime Options popup; display changes and
  optional cheats apply immediately. Use arrow keys and Enter, then F10 or
  Escape to close.

## Settings

The settings panel contains 24 configurable items with vertical scrolling:

| Setting | Values |
| --- | --- |
| Renderer | Auto / GPU / Software |
| Window Size | Preset dimensions |
| Scale | 1x through 5x |
| Fullscreen | On / Off |
| Integer Scale | On / Off |
| VSync | On / Off |
| FPS Limit | Unlimited / 30 / 60 / 120 |
| Filtering | Nearest / Bilinear |
| Scanlines | On / Off |
| CRT Curve | On / Off |
| Brightness | 0-100% |
| Contrast | 0-100% |
| Gamma | 0-100% |
| Volume | 0-100% |
| Music | On / Off |
| SFX | On / Off |
| Reverb | On / Off |
| Sample Rate | 22050 / 44100 / 48000 |
| Game Speed | 50-200% |
| Mouse Sensitivity | 1-10 |
| Data Path | Editable text field |
| Language | 19 languages (see below) |
| Enhanced | On / Off |
| Back | Return to start menu |

## Controls

When a verified orbit is available, the pause menu labels the action
**RETURN TO ORBIT**. If only the holomap can be restored, it shows
**ABANDON TO HOLOMAP**. Select the action twice to confirm.

Saving while viewing the orbit retains the current dungeon and its position.
Loading restores that orbit. Press R or click **RESUME DUNGEON** to return to the saved
position without regenerating the map. To replace the retained dungeon, select
LAND again within three seconds after the first LAND request. Select another
destination to travel elsewhere.
The resume button also works with touch. Escape resumes the dungeon if the
orbit departure cannot be verified.

On Android and iOS, tap **PAUSE** in the upper-right corner of the native
dungeon view to open the pause menu. Tap its save, load or resume rows to use
them. Tap **DROIDS** to open the droid panel and **BACK** to return.
Tap **MAP** to toggle the dungeon map. Tap **USE** in the center of the
direction pad to interact, including picking up an item under the party.
The numbered dungeon buttons
use the numeric keypad directions. Hold
a direction to repeat movement. On the Holomap, tap **PROBE** to select a
planet probe, **NEXT** to select the next destination or cycle probes, or
**BACK** to leave the view. Tap the map to drop a selected probe. In orbit, **FIND** centers
the selected landing point, **LAND** starts landing when the route is ready, and
**NEXT** browses available points. **BACK** returns to the previous view or asks
for confirmation before leaving a retained dungeon.
When browsing reaches the final base, zooming keeps that destination in
focus until you pan manually or select a flight.
Returning to orbit from the dungeon centers the retained landing point,
even if you browsed elsewhere on the dungeon map.
The buttons are also available on desktop by setting
`OPEN_CAPTIVE_TOUCH_CONTROLS=1`. The character name dialog also provides
a touch keyboard with letters, digits, space, hyphen and delete. Use
**CONFIRM** to accept the name or **CANCEL** to return without saving it.
In the save and load dialog, tap a slot to select it, then tap **SAVE**
or **LOAD**. Overwriting a save requires a separate confirmation.

### Movement

| Key | Action |
| --- | --- |
| W / Up | Move forward |
| S / Down | Move backward |
| A / Left | Turn left |
| D / Right | Turn right |
| Keypad 2 / 8 | Move backward / forward |
| Keypad 4 / 6 | Strafe left / right |
| Keypad 7 / 9 | Turn left / right |

### Combat

| Key | Action |
| --- | --- |
| Space | Fire weapon |
| Enter | Use item / interact |

### User interface

| Key | Action |
| --- | --- |
| Tab | Cycle droids |
| I | Inventory |
| M | Minimap |
| Shift+M | City map (Liberation only) |

### System

| Key | Action |
| --- | --- |
| F5 | Save game |
| F9 | Load game |
| F6 | Cycle save slots |
| F7 | Debug HUD |
| F8 | Minimap toggle |
| F10 | Runtime Options: live display effects, overlays, and cheats |

With `--mouse-look`, horizontal mouse movement turns the native dungeon view.
Relative mouse capture is released in menus and while the window is unfocused.
Mouse turns are included in native input replays.

On the native holomap, in orbit or in the dungeon, right-click the disk icon
to open the save dialog.
Without a reference frame, the native navigation view draws its own numbered
control buttons and disk icon. Click the buttons or use the corresponding
keypad keys. Dimmed buttons are unavailable in the current view.
In native navigation, keypad 5 centers the view on the ship. The live
CAPPO session retains the original keypad behavior.
When a native dungeon door blocks a step, face it and press Enter or click
the door in the viewport. A door can remain unavailable during a transition.
Left-click it to open the load dialog. Use the arrow keys, mouse wheel, number
keys 1–9 or 0 for slot 10, or click a slot. Home selects Quick Save.
Press Enter or click OK. Escape or right-click cancels. Available save
previews appear in the dialog. F5 and F9 still operate on the selected slot
directly. Shift+F5 and Shift+F9 open the slot dialog from the native dungeon,
droid panel, computer or navigation views, including a droid panel opened
from placement pause. Saving keeps the panel open and preserves the pause.
An X marks an existing file, including an invalid save.
Valid saves also show their local modification date and time when the
filesystem provides it.
Saving to an occupied slot asks for confirmation in the dialog.
If saving or loading from the dialog fails, the previous quick slot remains
selected.
If saving fails repeatedly, check free disk space and write permissions in the
save directory. Stale `.tmp.N` files may also prevent saving. Inspect them before
removing any files, especially if another OpenCaptive process is running.
The dialog uses OpenCaptive's save format and layout. The original
CAPPO dialog and exact mouse bounds remain unverified.

### Menu and help

On the start menu, click NEXT or press F6 to cycle through valid Captive saves. Continue
loads the displayed slot. The newest valid save is selected on entering the
menu.

| Key | Action |
| --- | --- |
| H | Help screen |
| ESC | Pause menu |
| F1 | Controls reference |

### Speed

| Key | Action |
| --- | --- |
| Numpad + | Increase game speed (if enabled) |
| Numpad - | Decrease game speed (if enabled) |

## Internationalization

OpenCaptive supports 19 languages, selectable via `--lang <code>` or in the Settings menu:

| Code | Language |
| --- | --- |
| en | English |
| sv | Swedish |
| cs | Czech |
| da | Danish |
| de | German |
| es | Spanish |
| fi | Finnish |
| fr | French |
| hu | Hungarian |
| it | Italian |
| ja | Japanese |
| ko | Korean |
| nl | Dutch |
| no | Norwegian |
| pl | Polish |
| pt | Portuguese |
| ro | Romanian |
| ru | Russian |
| zh | Chinese |

## Game Data

### Content identity

OpenCaptive identifies all game files by SHA-256 content hash, never by filename. This means files can have any name and be placed in any directory structure.

### Supplying data

Place ZIP archives containing your original game media in the data directory. OpenCaptive transparently scans:

- ZIP archives (including nested ZIPs)
- ADF disk images
- ISO tracks (BIN/CUE)

### Verification requirements

| Game | Verified files needed |
| --- | --- |
| Captive | 12 |
| Liberation | 7 |

### Data Scanner

Press **D** in the start menu to open the Data Scanner. It scans the configured data path and reports:

- Number of ZIP archives found
- Per-game SHA-256 verification status for each required file

### CLI verification

```sh
opencaptive --data /path/to/media --verify-data all
opencaptive --data /path/to/media --verify-data captive
opencaptive --data /path/to/media --verify-data liberation
```

## Diagnostics

Run the native Mission 0001 route check with local game data:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \\
  ./build/opencaptive --data ~/.opencaptive --captive-route-check
```

This replays the recovered map zoom/pan actions, resolves route point 1 from
local `CAPPO.EXE` tables, advances the native flight model, checks the
`LAND-LEV0` DDEF gate, then loads the authenticated GM map and CAPPO first-base
checkpoint. It connects a test droid before checking the first native movement
step. Native movement requires at least one active droid with power. Connect a
starting chip in the droid panel to begin moving. Exact health initialization,
other mission entry states, CAPPO save compatibility and DOS pixel parity
remain open.

The native dungeon displays a movement hint while the party has no power.
Press F1–F4 to open a droid panel and connect a starting chip. If an active
droid has run out of energy, use a battery in the panel. The hint disappears
when at least one active droid has power.

Select the chip and then the head socket to enter a name. Use **CONFIRM**
or **CANCEL** in the name dialog, or press Enter or Escape.
The landing password dialog also offers **CONFIRM** and **CANCEL** when
prompted.

Floor items go to the selected active droid when the party steps onto them.
If its inventory is full or the droid is inactive, the item stays on the
floor. Select another active droid and step back onto the item to collect it.

To place a native component at the party position, select its inventory row
and press **D** or click **PLACE AT FEET** in the panel footer. The component
remains in inventory if the current tile cannot accept it. Step away and
back to collect a placed component. Removing essential components can disable
the droid.

Inside the panel, F1–F4 or 1–4 switch party slots. A selected planet probe
remains selected when switching. Press H with a probe selected to open the
map, then click the map or press Space to launch it. Escape returns to the
dungeon and leaves an unlaunched probe in inventory.
F5 saves the underlying dungeon, including a reveal in progress. F9 loads the
selected quicksave into its saved view. An unlaunched probe remains in inventory.

In a native dungeon, click the Z button to sleep. Click anywhere or press a key to wake.
Click a coloured control on the right to select a droid. Click one of the four coloured monitors to open its droid panel on desktop. F1–F4 also open the corresponding panel. The droid panel overlays the current dungeon view. The
panel layout itself still differs from the original CAPPO layout.

To verify both the native flow and saving during flight across a process
restart with local media, run the following command from the project root.

```sh
python3 tools/verify_captive_local_flow.py ~/.opencaptive build
```

The check uses temporary save directories and reads the supplied media in
place. The temporary saves are removed when the check exits.

To check flight checkpoints across all destinations in both visit orders, run

```sh
python3 tools/verify_captive_flight_sweep.py build/opencaptive ~/.opencaptive
```

This checks the current mission seed and compares resumed flight updates with
uninterrupted flight. It uses an isolated temporary save directory.
Repeat `--seed` to check multiple mission seeds, for example
`--seed 0 --seed 42 --seed 65535`.

`OPEN_CAPTIVE_SAVE_DIR` selects a save directory. Missing directories are
created automatically. If the requested directory cannot be created, startup
stops with an error so saves cannot be written to the working directory.

Opening help suspends native orbit animation. Returning to the orbit view
resumes the animation without advancing through the time spent in help.

If the native dungeon encounters an unsupported event, play pauses at the
last committed tick. Resume is unavailable at that point. Use F9 to load an
earlier save or select the available return option to leave the dungeon.

For a full headless integration check, including the start menu and the
native dungeon's movement and F5/F9 save round-trip, set `OPEN_CAPTIVE_SAVE_DIR`
so SDL's platform preference path cannot select a real user save. The route
takes about half a minute:

```sh
game_data="$HOME/.opencaptive"
test_home="$(mktemp -d)"
trap 'rm -rf "$test_home"' EXIT
HOME="$test_home" OPEN_CAPTIVE_SAVE_DIR="$test_home" OPEN_CAPTIVE_ISOLATED_FLOW_CHECK=1 \
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  ./build/opencaptive --data "$game_data" --captive-flow-check
```

The isolated check creates a quick-save fixture when the selected slot is empty.
Use a fresh temporary directory as shown because the check exercises save writes.

Headless smoke test (Unix):

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  timeout 5 ./build/opencaptive --data /path/to/media --game captive
```

The expected result is a timeout exit after the game loop starts, with log lines for texture loading and verified startup.

### Captive DOSBox-X verification

This procedure launches the original DOS runtime. It is separate from the
native OpenCaptive path. The start menu's **Play Original in DOSBox-X** entry
and the command-line option below both use the configured local data folder.

Use the original data directory and the repository helper:

    tools/run_captive_dosbox_x.sh /path/to/original/captive

Select VGA, click the game viewport, wait for the intro, and use the original
keypad controls. In space, 8/2/4/6 move the map cursor and keypad 7 sends the
Swan to that cursor position. Wait for the original in-orbit state before
keypad 9. `FLIGHT PATH SET` confirms the target was accepted, not that the
Swan arrived. See Captive DOSBox-X Startup for the complete checklist.

The helper starts the original `CAPTIVE.BAT 1` chain in a normal DOSBox-X
window. DOSBox-X owns the original intro, timer, audio, keyboard and mouse.
Debugger/FIFO sessions are for diagnostics only.

OpenCaptive also has an explicit emulator launch mode for the original game:

```sh
./build/opencaptive --captive-emulator \
  --data-dir /path/to/original/captive-data
```

The menu entry and command-line mode use the same local game directory and
original batch file. They do not copy game data into the repository or send it
elsewhere. The native start menu remains available as the reimplementation
path.

In **Play Original in DOSBox-X**, press keypad 9 to start the original landing
action. When CAPPO has produced its dungeon map, press **F11** to continue in
the native game. OpenCaptive accepts only one uniquely identified live map
whose position and map contents pass its structural checks, then stops DOSBox-X
and enables native movement and saving. The exact GM parameter record and
entity roster are not yet decoded, so they are not imported as if verified.

If a selected save changes while the disk dialog is open, review the refreshed slot before confirming a load or overwrite.

Dungeon save previews are rendered from the current view at the moment of saving, including when paused. Orbit, flight and holomap saves also use their current views.

Captive Continue selects the newest valid save. If that file disappears while the launcher is open, it checks the remaining slots again. A fallback notice identifies the loaded slot, which becomes the quick-save destination. If no save can be loaded, the launcher stays open and reports the error.

In a new Captive game, the first quick save asks for confirmation if its
destination already contains a file. Choose an empty slot or confirm replacement
in the disk dialog. Cancelling leaves the previous save intact.

The native iris reports the number of distinct controls entered in the message
log. The count includes incorrect orders and does not reveal the solution.
Repeating a control or completing an incorrect sequence resets the panel.
Opening and resetting also appear in the log.
When facing an indexed iris, use Alt+1 through Alt+4 for its four corners
in top-left, top-right, bottom-left, bottom-right order. Plain 1–4 still
select droids. The mouse controls remain available.
Pressed corners receive a green native highlight. The highlight shows
the selected corners without revealing the combination order.
The placement-pause iris dialog also highlights its pressed buttons.

When a persistent passage recovery hint is visible at the bottom of the
dungeon view, click or tap the hint to open the pause menu at the recovery
option. Escape also opens the menu.

The computer's droid detail page shows health and energy meters, activity
status and whether the droid's chip is connected.
F5 saves the underlying dungeon while the computer is open. F6 changes the
quicksave slot. F9 loads the selected save and restores its game view.

When facing a return passage with an idle clock or camera preview, press
Enter to try opening it. The on-screen hint appears for a validated passage
and can also be tapped. If the hint points to another facing, tapping turns
the party toward that passage before activating it. Holding Enter
does not restart the passage countdown. An unavailable path leaves the dungeon
unchanged.

### Native Captive route guide

Open the dungeon map with **M**. Press **R** or tap **Route guide** to cycle
through the route to the setup waypoint or return edge, the nearest visible
passage command, and hidden guidance. Cyan marks a trail through visible
cells. The guide names the next compass direction when a route is available.
When the destination is unexplored, the route guide can point to a
reachable explored cell near unexplored terrain. The yellow mark then shows
that cell. This is a direction for exploration, and may lead to a dead end.
When a visible destination is occupied, the guide can lead to a reachable
adjacent cell and ask you to wait for the path to clear.
The guide skips cells that suppress map discovery, since stepping onto them
cannot reveal the surrounding cells.
A yellow mark in passage mode identifies the passage to face and try with Enter.
The guide checks the current passage path. A changing map may still reject
the command when you try it. A missing
trail means no route was found through currently visible traversable cells.
The guide can include an ordinary door that needs opening.
Click a visible shop on the map to guide the party to a position
where it can be opened. Follow the facing hint and press Enter, or tap
the hint in the dungeon view. Opening the shop clears the waypoint.
The Buy list uses the local game's catalogue. Use the up and down keys to
browse it and Enter to inspect a listing. For listings with options, use the
arrow keys to choose a selection and any available option, pressing Enter to
advance each page. Press Enter to choose a droid and an empty slot. Left and right change
the droid, and up and down change the slot. Enter confirms the purchase and
Escape cancels placement. The placement controls also support clicking.
Starting droids have full inventories. Free a slot in the droid panel first.
The Sell tab lets you choose a droid and inventory slot to see the shop's
offer. Press Enter to sell the selected item. A zero offer means the shop
cannot buy that slot. Escape cancels the selection.
The Fix tab lets you select a droid and inventory slot to see the repair
cost. Press Enter to pay and restore the selected item's condition. A zero
cost means no repair is offered. Escape cancels the selection.
Fix Player opens the selected droid's status. Press Enter to choose an
inventory position for repair, then confirm the cost with Enter.
When no passage or exploration frontier is known, the guide shows the
available pause recovery destination. Pause and select the return option
to leave the dungeon.

The map's **Z: Sleep** button starts sleep on touch or with the mouse.
Alternatively press **Z** in the dungeon. Sleep advances the live dungeon
clock until input or a runtime event wakes the party. Click or press a key
to wake. Sleep is unavailable during replay recording and playback.

The native shop's initial page also supports arrow keys or WASD to
highlight a tab. Press Enter to open it. Number keys 1–4 open tabs directly.

The droid numbers on the panel follow the current party slots. After dragging
a tab to reorder the party, F1–F4 and 1–4 select the numbered slots shown.

While a return passage is opening, additional clicks on its command area leave
the running animation intact. The passage hint returns when the animation
allows another command.
