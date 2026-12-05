# Fallout Canaveral

Fallout Canaveral is a separate game built on a fork of Iblis Engine: a real-time Fallout road trip from Nevada to
Cape Canaveral and Key West. The design and story live in the "Fallout Canaveral - Iblis mod work" folder (README.md)
and in the "Fallout" folder on Google Drive. This file is the engine plan.

## Direction

- The engine is ours to change however the game needs; it is no longer bound to play like 1.14d.
- Fallout's systems and content are converted mostly as they are: SPECIAL, skills, perks, traits, combat rules,
  items and creatures.
- Pace like Diablo I, not Diablo II: fights are fast and can be explosive, but there are no screen-filling projectile
  storms. The start is slow, enemies take more to kill, and the player takes their time.
- Real-time combat keeps Fallout's numbers: an attack's AP cost becomes its time cost, Agility sets how fast that
  time refills, and hit chance, damage, armour (threshold and resistance), criticals and called shots keep Fallout's
  math.
- Smart AI: cover and stances for the creatures whose models have the animations (Tactics models); detection by
  Perception and Sneak (sight, noise, light), with searching when they lose you; fleeing, calling for help and
  alarms; enemies using their own stimpaks, chems and grenades; dangerous moves telegraphed; factions fighting each
  other. Followers use Fallout 2's combat settings.

## Where each part comes from

| Part | Source |
|---|---|
| Real-time game loop, combat, monster AI, items and inventory, levels, saves, multiplayer | Iblis Engine (this fork) |
| Fallout 1 and 2 map and sprite placement (hex grid, six directions), file formats, SPECIAL, perks, combat formulas, AI packets, dialogue, scripts, world map | fallout1-re / fallout2-re, read as a reference only (Sustainable Use License: behaviour is reproduced in our own code, nothing is copied) |
| Tactics sprites (`.spr`/`<zar>`), Tactics tile maps, height and the roof/wall cutaway (occluders) | FreeFT (GPL-3.0): code may be reused, with its notice |
| Diablo I pacing: hit recovery, blocking, monster speed, light radius, density | devilution / DevilutionX, read as a reference only (Sustainable Use License) |

No game data is ever committed: players bring their own Fallout installs.

## The `canaveral/` module

Engine code that Iblis Engine doesn't have, kept in one module that builds and tests on its own (`cmake -S canaveral
-B build/canaveral && cmake --build build/canaveral && ctest --test-dir build/canaveral`).

| File | What it does | State |
|---|---|---|
| `src/hexgrid.*` | Fallout's hex grid: tile numbers, screen placement, six directions, steps, distances, screen-to-hex | Done; tested, and checked against Fallout 2's own placement and neighbour tables |
| `src/dat.*` | Fallout 1 and 2 DAT archives (format told apart automatically; LZSS and zlib) | Done; reads every entry of both games' MASTER and CRITTER archives |
| `src/frm.*` | FRM sprites (six directions, shared directions, frame offsets, action frame) and COLOR.PAL | Done; all 25,576 FRMs in both games parse |
| `src/falloutmap.*` | MAP files: header, variables, each elevation's floor and roof tiles (100 x 100 squares), where floors and roofs go on screen, and .LST files | Done for tiles: all 72 Fallout 1 and 155 Fallout 2 maps read; Arroyo and Junktown draw seamlessly. Scripts and objects next |
| `src/mapobjects.*` | The rest of a map: script lists, and every object on each elevation (walls, scenery, items, critters, exit grids) with nested inventories; item and scenery kinds looked up from the .PRO files | Done: all 227 maps of both games read to their last byte (430,680 objects, 6,465 scripts) |
| `src/maprender.*` | Draws a map elevation: floors, objects (flat ones first, then by hex; critters standing, unarmed; editor markers hidden), roofs. The reference for the engine's renderer | Done: Junktown and Arroyo draw with every object in place (0 missing art) |
| `tests/map_preview` | Draws one elevation of a map to an image | Developer tool |
| `src/walker.*` | Walking hex to hex the way Fallout does it: each walk frame's offset moves the critter, and reaching the next hex's distance steps it onto that hex, so the feet stay planted; turns keep the frame and the leftover offset | Done: the Vault Dweller walks a full hexagon (all six directions) around Arroyo and ends on the hex he started on |
| `tests/walk_preview` | Walks a critter around a hexagon on a map, checks every frame (sprite present, within a hex, no jumps), writes the frames | Developer tool |
| `src/ziparchive.*` | Reads Tactics' .bos archives (zip: stored and deflated entries) | Done |
| `src/tactics.*` | Tactics sprites, adapted from FreeFT (NOTICE-FREEFT.txt): sequences, collections, the four layered palettes (base, skin, hair, clothing) and <zar> images, composed per frame and direction with swappable layer palettes for recolouring | Done: all 826 sprites in Tactics' sprite archives read and every frame (over 230,000) composes |
| `tests/tactics_check` | Reads every sprite in a .bos and draws one sequence in all directions | Developer tool |
| `src/level.*` | A map as level data: blocking per hex (walk, sight, shots), exits, entrance, object lists, and the axial collision grid | Done: all 227 maps convert, and the walkable area from each entrance is identical on Fallout's hexes and the axial grid (`tests/level_check`) |
| `src/lighting.*` | Fallout's light levels: ambient, plus lamps and fires fading per hex out to their radius, stopped by walls; used by the renderer (objects, floors per pixel, roofs at ambient) | Done; tested; Junktown at night draws with its 18 lights |
| `src/perception.*` | Canaveral's stealth: sight range from Perception, facing, Sneak and darkness, blocked by walls; an awareness meter per watcher (unaware, suspicious, alerted) with the last place it saw the target, for the AI to telegraph and search | Done; tested |
| `src/noise.*` | Hearing and alarms: noises by kind (sneaking steps to sirens) spread around corners and are muffled by walls; heard noises make watchers suspicious and turn them toward the sound (never alerted by hearing alone); an alerted critter's shout or an alarm siren alerts its team within earshot | Done; tested |
| `src/stats.*` | SPECIAL, derived statistics (hit points, action points, armour class, carry weight, melee damage, resistances, sequence, healing, criticals), the eighteen skills with tags and Fallout's rising cost per point, levels and experience, all with Fallout 2's formulas. Action points become a real-time action budget in combat | Done; tested against Fallout 2's numbers |
| `src/combat.*` | Combat rolls: chance to hit (skill, range against Perception, armour class, called shots, Strength, darkness, blockers; 5-95), damage (ammunition, threshold then resistance, criticals, armour-bypassing hits), critical chance, and the Diablo I pacing knobs (tougher enemies, hit stagger) | Done; tested |
| `src/ai.*` | The AI's decisions: idle, investigate (turn first, then look), search (call for help, go to the last-seen hex, give up), fight (cover for critters with the animations, grenades at groups, chems, stimpaks, keeping its range) and flee (badly hurt or outmatched; no surrender), with a visible wind-up for grenades, shouts and healing; Fallout 2's follower combat settings map onto the same knobs | Done; tested |
| `src/factions.*` | Who fights whom: factions with friendly, neutral or hostile stances (raiders against settlers, the player and wildlife; wildlife against everyone), provocation turning a faction hostile, and target choice (whoever is hurting it, close, nearly dead; sticks with its target unless another is clearly better) | Done; tested |
| `src/pathing.*` | A* over the hexes, around walls and standing critters | Done; tested |
| `src/skirmish.*` | A headless fight at 25 ticks a second running all of the above together (sight, hearing, AI, targets, walking, attacks, stimpaks, chems, grenades with wind-ups, shouts, fleeing and escaping), with a log; the test bed and balancing tool until the engine build | Working: 2 raiders against 3 geckos, 20 seeds, every fight finishes (raiders win all 20). Found so far: two raiders throw grenades at the same group in the same moment (fixed: one grenade at a time per group). On Junktown (`tests/skirmish_map`): 50 fights by day all finish in about 41 s, by night in about 53 s |
| `src/protos.*` | Item prototypes from the install's PRO files with their names (pro_item.msg): weapons, ammunition, armour, drugs | Done: all 531 Fallout 2 and 242 Fallout 1 items read, named, with sane values (10mm Pistol 5-12, Leather Armor AC 15, 2/25%) (`tests/item_check`) |
| `src/loadout.*` | Equipping from those prototypes: a weapon's skill, range, Strength need and attack time (a quarter second per action point), its ammunition's multiplier and armour effect; armour per damage type; drugs' real effects (Stimpak's 10-20 hit points, Buffout, Psycho, Jet, ...) | Done; tested. The map skirmish equips raiders with the install's own 10mm Pistol (JHP), Leather Armor, Stimpak, Buffout and Frag Grenade |
| Critter prototypes (`src/protos.*`), `critterFrom` (`src/loadout.*`), `Progress` (`src/stats.*`) | Critters from the install: SPECIAL, hit points (times the tougher-enemy scale), armour class, threshold and resistance per damage type, skills, team, AI packet, experience; kills award experience; levels give hit points, skill points and a perk every third level | Done: all 483 Fallout 2 and 312 Fallout 1 critters read and named (Deathclaw 225 HP, 1000 XP) |
| `tests/fight_preview` | Draws a simulated fight on a map frame by frame with the critters' own animations (Fallout's art names, including deaths kept one direction per file), the camera following the fight, roofs hidden and scenery see-through around it; checks every frame for missing art | Working: raiders against Radscorpions at Junktown, 0 frames with missing art. It found a raider's grenade killing his partner (fixed: no grenades with a friend in the blast) and critters walking out into the black past the ground (fixed: hexes with no floor are blocked). `open` starts the fight on open ground; critters are drawn walking between hexes |
| `src/aipackets.*` | Fallout's AI packets from the install's ai.txt (run-away mode or hit point floor, disposition, distance, chem use, area attacks, aggression) turned into Canaveral's packets, and their combat lines from combatai.msg, which critters shout as they attack, miss and run (telegraphing) | Done; tested. Used by fight_preview |
| `src/font.*` | Fallout's bitmap fonts (FONT0-5.FON): shouted lines float over critters in `fight_preview`, outlined as in the game | Done: Arroyo fight with the raiders' lines overhead |
| `src/script.*` | Fallout's compiled scripts (.int): procedure table, identifiers, strings, instruction decoding; the map an interpreter (dialogue, object behaviour) will run on | Reads all 1,443 Fallout 2 and 952 Fallout 1 scripts (51,000 procedures, 4.2 million instructions; a few procedures in four scripts are declared without code) (`tests/script_check`) |
| `src/scriptvm.*`, `src/scriptops.h` | A VM for Fallout's compiled scripts: the stack machine's own operations (values, arithmetic, comparisons, jumps, calls, frames, globals, shared variables) and the game operations' argument counts, so any script runs with a host taking the game operations it needs | Done: every talk_p_proc in both games runs through (661 Fallout 2, 336 Fallout 1, none stopped); its own test runs a hand-built script (globals, frames, arithmetic, branches, strings, host and default game opcodes) |
| `src/dialogue.*` | A host for conversations: replies, options (Intelligence-gated as in the game), lines from the dialogue files, message_str, variables, skill and stat checks, random | Done: the games' own conversations play (`tests/dialogue_play`), e.g. Arroyo's Mynoc and Klint; game variables start from vault13.gam. What a conversation does (attacks, experience, caps, items, reaction, kills, globals) is recorded as world events and `applyWorldEvents` carries them into factions (an attack turns the speaker's faction hostile) and the player's progress, purse and pack |
| `src/scriptworld.*` | Maps brought to life by their own scripts: every scripted object and the map's script get a VM and run start and map_enter_p_proc on arrival, acting on a model of the map's objects (position, visible, open, locked, destroyed, created), local, map and global variables (starting from the map file and vault13.gam), timers and messages; tile geometry operations answered from the hex grid | Every Fallout 2 map's scripts run through arrival (155 maps, 4,168 scripts, no errors); Fallout 1 the same except 23 references to three scripts the game never shipped (BAKA, SKIPPY, JUNKDEMO) (`tests/map_scripts`). Game time passes: timers fire timed_event_p_proc with their parameter, critters' critter_p_proc runs as a once-a-second heartbeat, game_time and the hour follow; objects can be used (use_p_proc; doors open and close unless locked or the script takes over). Two game minutes on every Fallout 2 map: about 305,000 procedures and 30,000 timers run; scripted walks take time (a hex every 0.4 s, running twice as fast) and critters are busy until they arrive. Ten game minutes on every map of both games: 2 million procedures and 195,000 timers, no errors (besides Fallout 1's never-shipped scripts), in two seconds. Walks go around walls (A* on the map's level) and never through them: with no way around, the critter stays put (the owner caught Arroyo's brahmin walking through their pen's fence when walks fell back to a straight line). `tests/town_preview` draws a map living on its own scripts, following whoever walks: Arroyo's villagers and brahmin, Klamath's rats, 0 frames with missing art |
| `tests/slice_preview` | A first slice played by a script: the player (Fallout 2's tribal) arrives at the entrance of a living map, walks around walls to the nearest character with a conversation and talks; the world's scripts run the conversation (the player is dude_obj), lines float over the speakers | Arroyo: a villager's greeting, two questions about healing powder and herbs, goodbye; 0 frames with missing art, no script errors |
| `tests/world_fight` | The slice's fights: a living map's own critters join the fight simulation where the world has them, with their prototypes' stats and AI packets (animals, insects and robots as wildlife), against the player with a weapon from the install | The Temple of Trials: the Chosen One with a spear against its giant ants, 0 frames with missing art. Sneaking (Sneak 80) to the far end: in daylight two ants find and bite him; at night he reaches it with two ants suspicious and none alerted. The fallen drop what they carried (less what they used) and the player gathers it after the fight; the player starts on an open hex. Critters the install has no art for (the international Fallout releases cut the children; LA Boneyard's seven) are left out as the game leaves them |
| `tests/talk_fight` | A conversation that turns into a fight on a living map: searches the map's characters' conversations for a line of answers that ends in an attack (attack, attack_setup, or a heartbeat attack after it), plays it, and fights it out where everyone stands (the speaker fights, the rest are bystanders) | Arroyo: the final trial's challenger proposes unarmed combat and the duel is fought outside the temple; the Chosen One, level 4 and unarmed, loses it. Conversation fights are to the knockout, as Fallout's duels are: a killing blow leaves the loser beaten on 1 hit point and down |
| `equipFromInventory` (`src/loadout.*`) | Critters arm themselves from what they carry in the map file: the best weapon they can wield with matching ammunition, the best armour, stimpaks and healing powder, combat chems (not beer), grenades. Beating someone in a knockout earns their experience. Children never fight | Klamath: guards with spears and pipe rifles, healing powder and stimpaks, merchants with knives, as the map has them. The Khans' camp (Fallout 1): raiders with spears, leather armour and Molotovs, Garl with a Desert Eagle and metal armour; the Vault Dweller holds the entrance with a hunting rifle and wins after 90 s on 44 of 49 hit points |
| `src/perks.*` | Fallout 2's sixteen traits and the first eighteen perks (rate of fire, damage, criticals, Night Vision, Toughness, Silent Running, Sharpshooter, Ghost, ...) with their level, SPECIAL and skill requirements and ranks, gathered into one set of modifiers the other modules read | Done; tested. Wired into the skirmish: attack speed, damage bonuses, criticals, Finesse, resistance, armour class, Sharpshooter, Night Vision in sight, sneaking with Ghost and Silent Running (tested: Bonus Rate of Fire gives 31 shots in 30 s against 24) |
| `src/roofs.*` | Fallout's roof hiding: standing on a roofed square hides that roof and every roof square joined to it (stopping at edge-marked squares) | Done; tested, and shown on Junktown |
| `src/maprender.*` (egg) | Fallout's see-through "egg": walls and scenery standing between the camera and the player fade inside an egg-shaped mask around him, by the same rules as Fallout (each wall's facing, from its prototype's extended flags) | Done: inside a Junktown shack, the front wall fades and the room shows |
| `tests/map_check` | Reads every map in your install and draws one elevation's floors and roofs | Developer tool |
| `tests/data_check` | Reads every FRM in your own installs and reports any that fail | Developer tool |

## Steps

1. **Fallout hex grid** (done).
2. **Fallout data readers:** DAT archives and FRM sprites and the palette (done); MAP tiles, scripts and
   objects (done); the rest of the PRO prototypes as the systems need them.
3. **FreeFT pieces:** the Tactics sprite reader (done) and the occluder (cutaway) system (next).
4. **Technical test** (done): the Vault Dweller walks a hexagon in all six directions on Arroyo and Junktown, every
   frame checked.
5. **Into the engine:** the hex grid and Fallout's projection replace Diablo II's in the renderer and pathing; the
   level loader takes converted maps.
6. Systems: SPECIAL and stats, combat timing, AI, dialogue, the world map.
