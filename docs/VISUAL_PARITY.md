# Visual parity

> Updated for v1.1.126. This document separates reproducible original frames from prototype graphics.

Parity checks may use only decoded original resources or captures produced by
that decoding path. The former CI snapshot of a hand-built Captive corridor
has been removed: a stable hash of synthetic pixels is not a parity check.
Because original media is not stored in the source tree, the complete visual
check runs locally against the user's verified media.

Liberation also has two directly verified original regions. The first planar
image from the hash-identified CD32 resource is decoded separately and then
compared pixel by pixel with the corresponding rectangle in OpenCaptive's
native capture:

| Presentation | FORM/ANIM SHA-256 | Region | Differing pixels |
| --- | --- | --- | --- |
| Intro | `e7e35f1b491fafd95da260abcb1c1c402140601840c5f98ae7282069fd30b269` | 320×162 at `(0,47)` | 0 of 51,840 |
| City | `b94a450c12428af9a22b8bb8c31fca74cdc2b2bd3be3dc9c7a1eadd7e6576101` | 320×167 at `(0,44)` | 0 of 53,440 |

The directly decoded PPM images have SHA-256 values
`c65df735ccd785dee5cbe118c3f51153f270f6260411d3e04c6ca278b2d6fab3` and
`b7c326d1cdd36bb3574b33add3d68cff9739e7a5e339d800f44af3c79f510bb1`.
This proves only those first presentation frames, not the complete Liberation
view, its animated layers, or gameplay state.

The original mission menu is also decoded directly from the hash-verified AMOS
bank `d6bb0dd9c578beb8e84ddf9f458f0be43ec158b2b261491d023e972d2812c2d2`.
The bank's only sprite is a five-plane composition measuring 320×109 pixels.
OpenCaptive displays it between the intro and the current city reference, and
the original `Game on...` rectangle is clickable. This verifies the menu
image, not the later city simulation or UI state.

Run the check locally with:

```sh
./build/opencaptive --verify-data all --data /path/to/media
```

For Liberation, verification also includes the PPM hashes for the two decoded
first frames above. It confirms that the original pixels are decoded without
modification; it says nothing about later animation, gameplay state, or
interaction.

When making an intentional visual change, inspect the new image first. Update
only the affected reference hash and document the visible change in the same
change.

## Reproducible game captures

`--capture-frame <ppm>` starts the selected game, writes the first complete
internal framebuffer at the game's original resolution, and exits. Capture
happens before window scaling, system colour management, and external overlays.

Captive headless capture also starts in the verified holomap/navigation view,
the same state as normal interactive startup. It does not jump directly to a
landed dungeon checkpoint or fill the viewport with a generated mission.

```sh
./build/opencaptive --game captive --data /path/to/media \
  --capture-frame /tmp/captive.ppm
./build/opencaptive --game liberation --data /path/to/media \
  --capture-frame /tmp/liberation.ppm
./build/opencaptive --game liberation --skip-intro --data /path/to/media \
  --capture-frame /tmp/liberation-city.ppm
```

The Captive capture can be compared with the hash-identified HUD resource
outside the game view, but this is not a complete live-game comparison. A real
game frame also changes parts of the monitors, controls, and status area. The
complete DOS panel compositor and live cell-based dungeon rendering are not
restored yet; the verified landing image is therefore an explicitly
authenticated checkpoint, not a claim of full pixel parity.

A DOSBox dump from an owned original can be turned into a reproducible
reference without adding game media to the source tree. The tool accepts
exactly the 1 MiB output created by `MEMDUMPBIN 0 0 100000`, writes the dump's
SHA-256, and extracts VGA memory `0xA0000..0xAFA00` as a 320×200 PPM image:

```sh
./build/opencaptive --extract-dos-vga /path/to/MEMDUMP.BIN /tmp/captive-original.ppm
./build/opencaptive --compare-frames /tmp/captive-original.ppm /tmp/captive.ppm
```

`captive_descriptor_match` is a narrower analysis gate for the documented DOS
renderer. It accepts only the known hash-verified 1 MiB dump and an image
exactly extracted from that dump. It therefore does not identify game data by
filename and cannot accidentally compare a frame from another game moment:

```sh
./build/opencaptive --extract-dos-vga /path/to/MEMDUMP.BIN /tmp/captive-original.ppm
./build/captive_descriptor_match /path/to/MEMDUMP.BIN /tmp/captive-original.ppm
```

The check currently confirms two static panels in the Captive view. It does
not prove that dynamic dungeon rendering has been restored.

For areas with their own parity gate, the same exact comparison can be made on
a rectangle. It returns zero only when every pixel in the rectangle is
identical and two for an invalid rectangle:

```sh
./build/opencaptive --compare-frames-rect \
  /tmp/captive-original.ppm /tmp/captive.ppm 32 55 144 112
```

When the original reference is a standalone FORM image while the game capture
has a larger internal surface, use separate source coordinates without making
a padding image. The city FORM above is checked as follows:

```sh
./build/opencaptive --compare-frames-regions \
  /tmp/liberation-city-form.ppm /tmp/liberation-city.ppm \
  0 0 0 44 320 167
```

The command requires equal-sized regions and returns zero only when all RGB
pixels are identical. This allows HUD, viewport, and later Liberation layers
to be measured independently without hiding an unresolved area behind another.

The known reference with SHA-256
`9003c4a8818cb97f8299ac90cfe51e90e535ab9a725545526fe75f14ddb8dd7e` shows a
genuine Captive outdoor view. OpenCaptive's current Captive capture differs in
10,558 of 16,128 viewport pixels and 8,376 of 47,872 pixels outside it. These
are active error measurements, not an accepted parity result.
`--compare-frames` returns zero only when all pixels are identical and one when
any pixel differs, making it suitable for a local or future CI check after the
original images have been reviewed.

`captive_panel_match` uses all hash-identified Captive PL5 source surfaces,
including walls, exterior and interior variants, animations, doors, ceilings,
objects, and UI workspaces, together with a 320×200 reference image. It scans
for exact 8×8 regions from viewport `(32,55,144,112)` without relying on
filenames and reports target/source coordinates with their SHA-256 values.
Against reference
`9003c4a8818cb97f8299ac90cfe51e90e535ab9a725545526fe75f14ddb8dd7e`, 108 of
252 tiles are found directly. The remaining tiles are overlapped or
composited, as expected for the original panel blits, and identify where
renderer recovery must continue.

```sh
./build/captive_panel_match /path/to/media /tmp/captive-original.ppm
```

## Captive panel sheet

Fed7-E from the verified Amiga ADF is decoded through RNC1-old into five
bitplanes and converted to 64,000 palette indices. The index buffer has SHA-256
`d2efa8a9cbbbaa45e49c82465765836ba173676645e810fda5cd23ef85bd3431` and is
identical to the corresponding hash-identified DOS panel sheet: 64,000 of
64,000 pixels match. This proves that both panel sources are original data. It
does not yet prove the dynamic cell and panel composition in the game view.

## Iris depth ordering

Both native viewport renderers draw iris sprites during the back-to-front
cell pass. A nearer wall therefore covers a distant iris. The viewport test
checks visible and occluded sprites with synthetic textures and descriptors.
The iris projection and animation still require comparison with CAPPO.

The directly facing iris now uses a 64-by-64 square centered between the
recovered corner hit regions. Both renderers and the foreground occlusion
mask share these bounds. This projection is inferred from the source sheet
dimensions and hit regions. Its exact placement still needs a live CAPPO
comparison. Distant iris projection remains unchanged.

## Creature occlusion in the descriptor view

The original-mode viewport now clips creature pixels against nearer wall
panels using the same descriptor bounds, mirroring and zero-index mask as
the panel compositor. A synthetic test covers a visible cell whose sprite
projects behind a foreground panel. The creature projection itself remains
a native approximation pending runtime comparison.

## Controls in descriptor mode

The descriptor viewport draws front and side wall controls from the adjacent
floor cell during the corresponding depth pass. It also shows a control on
an open floor when no front wall is present. The controls use the existing
native icon projection. Their placement and artwork still require comparison
with CAPPO. Synthetic viewport tests cover all three placements.

Adjacent front and side button or panel ornaments can be clicked to dispatch
an existing puzzle interaction on the corresponding wall face. The hit test
uses the native projection geometry. GM-derived puzzle records and their
original interaction behavior still need verification.

The native iris view highlights pressed corners in green, including transparent
pixels at the edge of the source sprite. Both viewport renderers use the same
feedback and the descriptor foreground pass accounts for it. This highlight
is a native accessibility aid whose pixel appearance has not been compared
with CAPPO.

The dungeon control bank copies the movement and turn buttons, center button
and save/load disk from the verified ICONS.PL5 sheet. The rectangles were
compared with the local landed reference. The native center button invokes
the same interaction as Enter on desktop and touch. Its action remains a
native mapping pending verification against CAPPO. Other control-bank
graphics remain incomplete. To inspect
the first landed frame locally, set `OPEN_CAPTIVE_FLOW_FRAME` to a temporary
PPM path when running `--captive-flow-check`. Keep captures outside the
repository and use an isolated `OPEN_CAPTIVE_SAVE_DIR`.

### Dungeon party controls

The coloured dungeon controls are copied from ICONS.PL5 and the selected
control uses the crown strip from the same sheet. Their positions and the
two recessed bars were checked against the local landed reference. Clicking
a control selects the corresponding party slot. The bars currently display
native health and energy values. Uninitialized health is shown as intact
until the original initialization is decoded. The original bar semantics
and depletion rounding still require a live CAPPO comparison.
