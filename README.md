# Project Canaveral

The engine code of Fallout Canaveral: a separate game that brings Fallout's world, SPECIAL, perks, combat and content
to a real-time action engine, paced like Diablo I (slow at first, enemies take more to kill), with smart AI, full
stealth and factions that fight each other.

This repository holds Canaveral's own code. It is built and tested on its own; the engine it is headed into is a fork
of the Iblis Engine, which stays in its own repository.

## What is here

- **Fallout's data, read from your own install**: DAT archives (both games), FRM sprites, palettes, maps (tiles,
  scripts, every object), item and critter prototypes with their names, and Fallout Tactics sprites.
- **The world**: Fallout's hex grid and axial coordinates for the engine's grid, maps turned into levels (walking,
  sight and shot blocking, exits, entrances), A* pathing, lighting, roof hiding and the see-through egg.
- **The rules**: SPECIAL, derived statistics, skills, levels and experience, traits and perks, combat rolls,
  equipment from the game's own prototypes, and the Diablo I pacing knobs.
- **The AI**: sight and hearing, awareness that turns suspicious before alerted (telegraphed), alarms, factions,
  target choice, and decisions (investigate, search, fight from cover, grenades, chems, stimpaks, flee).
- **Tools**: checks over every map, sprite and prototype in an install, map previews, walking previews, and
  `fight_preview`, which runs a fight on a real map and draws it with the critters' own animations.

`docs/CANAVERAL.md` has the direction and the state of each module; `docs/CANAVERAL_ENGINE.md` the plan for putting
them into the engine.

## Building

CMake 3.16 and zlib, any platform:

    cmake -S . -B build && cmake --build build && ctest --test-dir build

The tools take the folder of a Fallout, Fallout 2 or Fallout Tactics install, e.g.
`build/fight_preview "C:/Games/Fallout" JUNKENT.MAP out Radscorpion 2 65536 open`.

## No game data

Nothing from the games is in this repository: no art, maps, prototypes, text or sound. Everything is read from the
player's own install at run time.

## Licences

Canaveral's code is MIT (LICENSE), except `src/tactics.*`, adapted from FreeFT under GPL-3.0 (NOTICE-FREEFT.txt,
LICENSE-GPL-3.0.txt), which makes builds that include it GPL-3.0 as a whole. fallout1-re, fallout2-re, devilution and
DevilutionX were read as references only; no code from them is here.
