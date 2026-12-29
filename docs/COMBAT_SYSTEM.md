# Combat System

> Updated for v1.1.126. Combat documentation reflects the current tested prototype boundary.

## Overview

OpenCaptive's combat system implements Captive's real-time creature encounters with AI behavior, damage calculation, and experience progression.

## Creatures

25 creature types grouped into 8 categories (0-7). Per-type HP/category/speed tables recovered from CAPPO.EXE (DS:0xA1BF, DS:0x9A43, DS:0xA1A4).

### Current creature damage boundary

The active runtime computes bounded creature damage at spawn time from the
recovered creature category and dungeon level:
```
base = min(20, 2 + category + dungeon_level)
dmg_lo = (base >> 1) | 1
dmg_hi = base
damage_min = dmg_lo * dmg_hi
damage_max = dmg_lo * dmg_hi + dmg_hi
```

This is a compatibility approximation, not a source-verified creature
formula. CAPPO.EXE offset `0x5380` is the weapon/attack bytecode path that
constructs the low/high damage word; it must not be cited as proof of this
creature-stat calculation. The enemy attack record and its caller still need
to be recovered before claiming exact parity.

The runtime uses the same bounded lo*hi representation for compatibility with
the weapon damage path.

The player weapon scaling helper follows CAPPO 93F4/93FC. It preserves zero
and checks the sign before each shift, including the final shift's possible
signed result. The overflow path returns FFFDh. Run
`tools/verify_captive_combat_math.py LOCAL_CAPPO_OR_DOS_ARCHIVE` with
Unicorn to compare all 65,536 encoded words. This verifies the arithmetic
routine alone. Target selection and enemy attack behavior remain separate.

Native dungeon combat now owns its random stream. It is retained across
level handoffs and saved in CDRB, so reloading resumes the same sequence of
compatibility combat rolls. Older saves initialize this stream from the
saved dungeon clock. Enemy attack selection and damage still use the
approximation described above. Connected droids receive enemy hits through
the same packed-component continuation as passage effects, including native
component selection, damage rolls, XP and disable resolution. Poison ticks
use this continuation as well, with a compatibility strength of 2. The enemy
strength supplied to that continuation remains approximate.
Player weapons, spray splash and grenades now apply the verified 8D92 hit
calculation to bound instances, including resistance, misses and the live-zero
health boundary. Native direct fire follows the party's cardinal line of fire,
so off-axis actors cannot intercept a shot. Range, splash strength and grenade
strength remain compatibility rules. Unbound actors retain the legacy damage
path.

When the native schedule moves a group or accepts a placement-ring write,
the actor list reconciles missing instances from the group's recorded species
and HP. Retired, unbound actor entries without a respawn timer
are reused for later materializations. Live actors and actors waiting for a
legacy respawn retain their entries. Existing actors retain their damage and retired instances are not
recreated. Groups without a move or accepted write can still be absent from
the initial bounded import. Ring acceptance precedes the deferred drawing
effect, so actor visibility at that boundary remains approximate.

Defense scales with category and level: `category * 2 + level`.
Range: categories 0-3 are melee (1-2), categories 4-7 are ranged (4-7).
The spawn API uses the zero-based dungeon level as its difficulty input, so
level 0 uses the minimum HP difficulty and each later level advances the
formula by one step (capped at the recovered eight-step scale).

## AI Behavior

1. **Idle**: creature waits at spawn position
2. **Alert**: player enters detection range (varies by type)
3. **Chase**: creature moves toward player each AI tick
4. **Attack**: creature is adjacent to player and cooldown expired

The main loop calls `combat_tick` every 10 game-loop ticks. Movement uses
Manhattan distance pathfinding toward the player's position.

## Droid Attacks

- Attack key (Space) fires selected droid's equipped weapon
- Damage uses the cache shared by the equipped weapons. The low/high bytes
  are multiplied and then doubled three times, capped at `0xFFFD`.
- Defense reduces damage by half: `effective = max(1, damage - target.defense / 2)`
- Range check: the equipped weapon's original class range versus Manhattan
  distance to the nearest creature: melee 1, handguns 6, rifles 15,
  automatics 12, lasers 30, cannons 50 and sprayguns 45
- Each successful droid attack costs 3 energy. Creature cooldowns use the
  recovered creature speed; droid attacks currently have no separate weapon
  cooldown.
- Spray splash damage uses the same kill bookkeeping as a direct hit: every
  killed creature is marked for respawn and contributes score, gold, possible
  item drops, and shared XP for living droids.
- Grenades use the same shared kill bookkeeping through the alternate-weapon
  path, so explosive kills also trigger respawn, score, gold, possible item
  drops, shared XP, and the per-attack kill event.

## Incoming damage and shields

- An equipped shield absorbs incoming damage before body-part condition is
  reduced. Only damage that remains after the shield is depleted can damage
  the selected body part or reduce droid HP.
- Shield durability is saved by both the normal Captive save and the portable
  cross-save format.

## Experience and Leveling

- XP per kill follows the recovered CAPPO formula:
  `skill_level * (creature_xp + 3 + difficulty) * 12`
- Captive uses the creature's recovered speed/XP value and the droid's
  `Experience` skill for this calculation.
- Display level is `xp >> 10`; crossing a display level restores HP and
  energy and increases their maximums.

## Spawning

Creatures spawn based on level difficulty:
- Number: `3 + level * 2` creatures per dungeon level
- The recovered runtime selects from the category table; the current
  implementation preserves that table selection at every level. CAPPO also
  performs a difficulty-dependent candidate check around `0x97B3` before
  building the spawn record, but the complete candidate-generation caller
  has not yet been recovered, so no harder-type weighting is claimed here.
- Placed in rooms during map generation, avoiding party spawn area
