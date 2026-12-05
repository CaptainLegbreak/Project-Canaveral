# Canaveral in the engine: the plan

How the pieces in `canaveral/` go into the Iblis Engine base. Written before any engine code changes, so the
approach can be checked first.

## Keep the base updatable

Iblis Engine keeps the game source (`Source/`) as a copy synced from Iblis Codex and never edits it by hand; its
own changes are patches (`engine/patches/`) applied after the 64-bit port's. Canaveral does the same: its engine
changes are patches in `canaveral/patches/` plus the `canaveral/` module, applied on top of Iblis Engine's. Then
Iblis Engine's later work (the SDL 3 layer, settings, mod loading, Crossroads, bug fixes) can still be merged in.
Iblis Engine's own rule against forks is about mods for Diablo II; Canaveral is a separate game, so a fork is right
here, but a fork that keeps merging.

## The key idea: hexes as Diablo II's world grid

Diablo II's world is a square grid of subtiles. Units move in 8 directions on it, and collision, pathing (A*, the
wall-following finders), line of sight, missiles and AI all work in those grid coordinates. Only the renderer and
the mouse turn grid coordinates into screen positions.

Fallout's hexes fit that grid if they're counted in **axial coordinates** instead of Fallout's numbering (which
shifts every other column):

- a hex's axial coordinates are its column, and its row plus half the columns before it;
- its six neighbours are then (+1, 0), (−1, 0), (0, +1), (0, −1), (+1, −1) and (−1, +1): six of the square grid's
  eight directions, with no shifting;
- the two diagonals left over, (+1, +1) and (−1, −1), are simply not walkable directions.

So Diablo II's grid, collision and pathing work on hexes as they are, with two of their eight directions turned
off; and the screen position is one fixed linear map (each column step moves 24 pixels right and 6 up on average,
each row step 16 right and 12 down), in place of Diablo II's diamond projection. That is the "route C" from the
README: keep Diablo II's level, collision and AI logic, swap in Fallout's projection.

| Diablo II part | Change for Canaveral |
|---|---|
| World coordinates (subtiles) | Axial hex coordinates; positions inside a hex keep D2's fixed-point fractions, which the walker's frame offsets fill |
| Unit directions (8, 16 or 32 per sprite) | 6 for Fallout 1/2 art, 8 for Tactics art; mapped by angle, through the engine's direction-count registry |
| Pathing (D2Common/PATH) | Unchanged, with the two non-hex diagonals blocked in the neighbour tables |
| Levels (D2Common/DRLG: rooms of tiles from DS1 presets) | A new level type built from a converted Fallout map: its hexes, walls, scenery, exits and spawns become a room's collision and objects |
| Drawing tiles (D2Client/DRAW, DT1 floor/wall tiles) | Fallout floor and roof squares (`falloutmap`), roof hiding (`roofs`), the egg (`maprender`) |
| Drawing units (DCC/DC6 through COF layers) | FRM sprites with shift and frame offsets (`frm`, `walker`), Tactics sprites with layer palettes (`tactics`) |
| Walking speed | From each walk animation's own frame offsets, as Fallout does (`walker`) |

## What stays Diablo II

The tick (25 Hz), the client/server split, items and inventory, monster AI's frame (states, targets, timers), hit
recovery and blocking (tuned to Diablo I's pace), saves, multiplayer, and the rest of the simulation. The Fallout
rules (SPECIAL, skills, perks, AP as time cost, hit chance, damage and armour) replace D2's stat and combat formulas
as a later step.

## Building

The engine builds for x64 with CMake and Visual Studio 2022 (Windows, or under Wine with the MSVC toolchain).
The `canaveral/` module builds anywhere and is tested on its own; engine-side changes need that Windows build.

## Order

1. **Coordinates** (done): `AxialHex` and its conversions (Fallout tile number ↔ axial ↔ screen) in `canaveral/`,
   tested against `HexGrid`.
2. **A Fallout map as a level** (converter done): `buildLevel` turns `FalloutMap` + `MapContents` into blocking per
   hex (walk, sight, shots, with Fallout's no-block, multi-hex, light-through and shoot-through rules), exits, the
   entrance and the object lists, plus the axial collision grid. `level_check` builds every Fallout 1 and 2 map (227)
   and walks each from its entrance on both grids: the walkable areas are identical on every map. 16 maps have their
   header entrance on a blocked hex (most at the default 20100); those are entered through exits and scripts. Still to
   do: feeding the level into the engine's room data, which needs the Windows build.
3. **The renderer switch:** Fallout's projection and drawing for Canaveral levels.
4. **Movement:** the six hex directions in pathing, the walker's speed for player and critters.
5. Then Fallout's rules, AI and dialogue.
