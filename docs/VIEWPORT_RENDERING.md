# Captive Viewport Rendering

> Updated for v1.1.126. Rendering changes and test coverage are reflected in the release build.

Reference: captive.atari.org Technical/ViewRendering

## Status

The 19-cell traversal, ordered visibility cleanup, and the relocated DOS
descriptor table are implemented and tested as recovery/compositor components.
The complete table contains 959 records decoded in memory from the user's
authenticated CAPPO.EXE load module. The module offset is `0x212b0`.
DOSBox-X memory dumps confirm that the first decoded record is runtime
`DS:00c0` record 0. No descriptor records are bundled. The active original-mode
path now executes the recovered descriptor bands, but the per-cell selector
operands and complete mission/runtime state are not yet recovered, so playable
pixel parity is not claimed.

## Visible area

- 19 cells total
- Player at canonical cell 18
- Extends 4 cells forward, 2 cells left to 2 right
- All 4 facing directions normalized to "facing north" before rendering

The recovered DOS compositor builds a 160×112 work buffer. Its descriptor
destination fields are byte offsets in that buffer; the final screen copy
shows the first 144 pixels of every row. The descriptor decoder is declared in
`include/captive_cappo_descriptors.h` and implemented in
`src/data/captive_cappo_descriptors.c`. Tests use synthetic records. The viewport bands
are organized by depth:
d4 farthest at y=45 h=35, d3 at y=37 h=49, d2 at y=25 h=70, d1 at y=9 h=98,
full-height at y=0 h=112). Floor/ceiling strips use source bank 4 (roof
sheet); wall panels use source bank 0.

The `descriptor_blit()` function maps packed PL5 source coordinates to decoded
pixel coordinates, handling mirror (CAPTIVE_DESC_FLAG_MIRROR_H) and mask-zero
(CAPTIVE_DESC_FLAG_MASK_ZERO) flags. The original-mode live viewport uses this
path for the recovered bands. Enhanced mode additionally draws the modern HUD
and effects. Neither mode is presented as pixel-identical original Captive
output.

PL5 panel and sprite transparency is likewise index-based: palette index 0
is transparent, while black indices 16 and 18 remain visible. The renderer
uses the retained PL5 index plane instead of inferring transparency from RGB.
The descriptor helper applies the recovered DOS flags for horizontal mirroring
and index-zero masking in the 160-byte work buffer. The live renderer does not
yet route every frame through this helper.

The original-mode band selection now follows forward distance from the party.
Synthetic tests cover wall and floor selection at all four depths and the
upper background panel. The former ceiling-band selection was incorrect.
Those descriptors target the lower work buffer. Their alternate floor usage
remains to be verified.
The farthest row also selects distinct front and floor panels for its five
horizontal positions. The selection follows the decoded panel destinations.
The original-mode renderer now draws corridor side panels at ranges 0–3,
using the adjacent wall's inward-facing texture. The same panels participate
in sprite occlusion. Synthetic tests cover both sides and all orientations.
This verifies band ordering, while full CAPPO draw-order and pixel parity
remain unverified.

## Draw order

Back-to-front:
1. Front panels of the farthest wall row
2. Farthest drawable cells
3. For each nearer cell: its interior, then its wall panels and decorations

## Wall composition

- Each wall = 4 separate panels
- Each panel separates 2 individual cells (not a monolithic block)

## Performance characteristics (original)

- Pixel-by-pixel software rendering
- 1.5–12 fps depending on scene complexity

## Wall types

| Type | Behavior |
|------|----------|
| Raiser | 4× door damage, max 4 open, destroys items when closing |
| Pushable Ball | Right-click forward push |
| Hole | Toggleable, works with Anti-Grav Dev-Scape |
| Fake | Visually solid but passable; disabled by Vision Correction Optic |
| Panel | Single trigger, variable outcomes |
| Bars Puzzle | Number-matching, needs clipboard |
| Button Puzzle | Blue-square combo, needs clipboard |
| Lever | Single/triple, binary state |
| Hidden Button | Grate-trap unlock |
| Power Socket | Charges droids; kills non-droids |
| Shootable Blockage | Invisible, dissipates on any hit |

## Internal graphics

The in-game F10 popup can toggle scanlines, CRT curvature, bilinear scaling,
texture filtering and dynamic lighting without restarting the game. These are
presentation options; they do not change the verified source assets.

- Sprites: monochrome bit patterns (black=colored, white=transparent)
- Composited via bitplane overlay
- Explosion/death: 2 bitmaps, pixel-level combination
- Font: 40 chars, bold = draw twice offset 1px right
- Radar: 28 distance-banded tiles (brown/white/red)

## Foreground sprite occlusion

The original-descriptor creature pass masks pixels covered by nearer door
and iris artwork using the same projected bounds and transparent palette
index as the artwork renderer. Open irises retain their opaque border.
The viewport test covers opaque and transparent synthetic artwork. Creature
subcell projection and original pixel parity remain unverified.

### Hidden cell lookups

Viewport lookups now respect the view window's hidden flags when locating
ornament source cells. A framebuffer regression test checks that an ornament
on an occluded cell cannot appear on a visible wall.

### Captive map visibility

The dungeon map and minimap use bit 7 of the CAPPO auxiliary cell byte for
visibility. CAPPO's reveal operation also marks cardinal neighbors, subject
to the cell-code and map-boundary checks. The host's party-visited flag is
kept separately for movement history. Loading restores visibility from the
saved auxiliary bytes.

DOS dungeon imports copy the live auxiliary map from the same data segment
as the terrain. Reconstructing GM provenance leaves these live bytes intact.
Movement updates visibility from the live cell code even when GM provenance
is unavailable.
A successful DOS import clears native runtime and navigation checkpoints from
the previous dungeon. A rejected import leaves the active state unchanged.

Viewport sheet sampling and descriptor blits tolerate missing pixel or index
planes. Incomplete sheets are skipped by the descriptor pass. A synthetic
regression test exercises both missing-plane cases under the viewport renderer.
This resilience check does not establish original-frame pixel parity.

The descriptor view now also draws objects on the party's current cell,
including floor items and pressure plates. It uses the same native object
projection as the enhanced view. Synthetic tests cover visibility and
transparent source indices. Exact CAPPO placement for these objects remains
unverified.

Objects on the party's cell also participate in the descriptor view's
foreground mask. Distant sprites are clipped only where the projected object
has nonzero source indices. Synthetic tests cover opaque and transparent
objects.

Position feedback uses the displayed camera origin during a return preview.
The viewport test checks the projection in all four facing directions.

### Iris keyboard hit testing

Keyboard iris controls search only the selected corner's inclusive canvas
bounds. The same bounds identify mouse clicks. The viewport hit test still
checks the target cell and corner before applying an input. Coordinate tests
cover all four bounds and the surrounding canvas.
