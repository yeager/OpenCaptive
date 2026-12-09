# OpenCaptive Wiki

**Current version: v1.1.185**

OpenCaptive is a C/SDL3 reimplementation of **Captive** (1990) and **Liberation: Captive 2** (1993) by Tony Crowther, originally published by Mindscape.

OpenCaptive is an actively developed, source-faithful reimplementation.
Captive has a native Mission 0001 route from the holomap through orbit and the
authenticated `LAND-LEV0` entry into the generated first base. Its iris opens
through native SDL controls, movement reaches the base interior, and saving
there survives Continue after an app restart. Droid chip/name activation,
other mission entry states, and CAPPO's original-runtime handoff parity remain
unfinished. The local DOSBox-X route is kept as a separate reference; its
post-LAND state does not pass the strict native GM handoff check.
Liberation's verified slices and
remaining campaign boundary are documented separately. No original game data
is distributed: assets are loaded from the player's own media and verified by
SHA-256 content identity.

## Install by platform

- [[Install Linux]] — deb, rpm, AppImage, tarball, building from source
- [[Install macOS]] — DMG, Gatekeeper bypass, building from source
- [[Install Windows]] — Installer, SmartScreen, portable use
- [[Install iOS]] — Sideloading via AltStore, SideStore, Sideloadly, Xcode
- [[Install Android]] — APK sideloading, ADB, Obtainium auto-updates

## For players

- [[User Guide]] — Building, running, CLI flags, graphics settings, controls
- [[Controls]] — Complete keyboard and mouse reference
- [[CLI Reference]] — All command-line options with examples
- [[Custom Features]] — Optional enhancements: HD upscale, widescreen, minimap, lighting, replay
- [[Start Menu]] — game cards, original DOSBox-X launch, data scanner
- [[Save and Load]] — Save slots, quicksave, quickload
- [[Internationalization]] — 19 supported languages
- [[Mission Flow]] — Game progression, objectives, mission structure
- [[Energy and Body Parts]] — Droid energy system, body part mechanics
- [[Data Identity and Verification]] — How game data files are identified and verified
- [[Game Preservation]] — Platform variants, media formats, and preservation notes

## For developers

- [[Developer Guide]] — Code layout, build/test contract, contribution workflow
- [[File Formats]] — PL5, ANM, RNC, ADF, ISO9660, ArcD, CTV, AmSp, x3g, VGM, Img, FNT, 8SVX, MIDI

## Game reference

- [[Captive Technical]] — DOS engine analysis, viewport, map generation, runtime
- [[Captive DOSBox-X Startup]] — repeatable authentic-data emulator startup and verification
- [[Captive Game Data]] — Items, droid materials, skills, music system, name generation
- [[Liberation Technical]] — CD32 engine analysis, CityGen, sprite banks, ANIM, asset format decoding
- [[Liberation Game Data]] — Procedural cities, shops, bars, NPCs, 3D vectors, sprites, fonts

## Reverse engineering reference

- [[Captive Disassembly]] — Complete CAPPO.EXE v1.06 reverse engineering: PRNG, combat formulas, XP system, item database, map generation, viewport renderer, OPL2 audio, spawn system
- [[Liberation Disassembly]] — Complete CD32 binary reverse engineering: city/plot generation, X3G/VGM/IMG/FNT/ANIM formats, 3D renderer, text expansion engine, NPC/shop/combat systems

## Scope and provenance

Original media remains copyrighted and must be supplied by the player. The
project verifies content hashes before loading assets. Do not add original game
assets to issues, pull requests, release artifacts or this wiki.

## Project links

- **Repository**: [github.com/yeager/OpenCaptive](https://github.com/yeager/OpenCaptive)
- **Releases**: [GitHub Releases](https://github.com/yeager/OpenCaptive/releases) — Linux deb/rpm/AppImage, macOS DMG, Windows installer, Android APK, iOS IPA
- **Author**: Daniel Nylander
- **License**: MIT
- **External reference**: [The Ultimate Captive Guide](https://captive.atari.org/Technical/MapGen/Introduction.php)

## Verification status

The native Captive path opens the verified holomap, reaches Mission 0001 orbit,
and lands at the authenticated point-1 `LAND-LEV0` entry. The byte-exact GM
output starts at `(23,18)`; native SDL iris input opens the first-base door,
movement enters `(22,21)`, and Continue restores that open-door checkpoint
after a process restart. The native iris controls are based on the documented
sequence and have not been authenticated against CAPPO's own hitboxes. Droid
chip/name activation and other campaign entries remain unfinished.

No generated navigation state is accepted as evidence of original-runtime
parity. CAPPO's live route changes its input/map dispatcher after the projected
LAND request, but the resulting `DS:1663` map is not proof of GM execution. The
strict handoff gate rejects it, and the sampled VGA does not match the
authenticated landed reference. This original-runtime gap is separate from the
verified native Mission 0001 route.
