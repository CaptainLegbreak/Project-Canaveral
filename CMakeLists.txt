# Project Canaveral: Fallout Canaveral's own engine code (Fallout's hex grid and file
# formats, Tactics sprites, occluders). Builds on its own on any platform, with its tests.
cmake_minimum_required(VERSION 3.16)
project(canaveral_core C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(canaveral_core STATIC
    src/hexgrid.cpp
    src/dat.cpp
    src/frm.cpp
    src/falloutmap.cpp
    src/mapobjects.cpp
    src/maprender.cpp
    src/walker.cpp
    src/ziparchive.cpp
    src/tactics.cpp
    src/tacticsanim.cpp
    src/tacticsworld.cpp
    src/roofs.cpp
    src/level.cpp
    src/lighting.cpp
    src/perception.cpp
    src/noise.cpp
    src/stats.cpp
    src/abilities.cpp
    src/combat.cpp
    src/ai.cpp
    src/factions.cpp
    src/pathing.cpp
    src/skirmish.cpp
    src/protos.cpp
    src/loadout.cpp
    src/perks.cpp
    src/aipackets.cpp
    src/encounters.cpp
    src/worldmap.cpp
    src/character.cpp
    src/balance.cpp
    src/canaveralitems.cpp
    src/itemart.cpp
    src/itemlook.cpp
    src/loot.cpp
    src/lootdata.cpp
    src/elites.cpp
    src/monsters.cpp
    src/treasure.cpp
    src/font.cpp
    src/script.cpp
    src/scriptvm.cpp
    src/dialogue.cpp
    src/scriptworld.cpp
    src/mpq.cpp
    src/blast.c
    src/sound.cpp
    src/acm/decode.c
    src/acm/util.c
)
find_package(ZLIB REQUIRED)
target_link_libraries(canaveral_core PUBLIC ZLIB::ZLIB)
target_include_directories(canaveral_core PUBLIC src)

enable_testing()
add_executable(hexgrid_test tests/hexgrid_test.cpp)
target_link_libraries(hexgrid_test canaveral_core)
add_test(NAME hexgrid COMMAND hexgrid_test)

add_executable(data_test tests/data_test.cpp)
target_link_libraries(data_test canaveral_core)
add_test(NAME data COMMAND data_test)
# Reads your own Fallout installs: data_check <Fallout folder> [<Fallout 2 folder>]
add_executable(data_check tests/data_check.cpp)
target_link_libraries(data_check canaveral_core)
# Reads every map in your installs and renders one map's floors and roofs: map_check <Fallout folder> [map] [out.ppm]
add_executable(map_check tests/map_check.cpp)
target_link_libraries(map_check canaveral_core)
# Draws a map elevation with its objects: map_preview <Fallout folder> <MAP name> <out.ppm> [elevation]
add_executable(map_preview tests/map_preview.cpp)
target_link_libraries(map_preview canaveral_core)
# Walks a critter around a hexagon on a map and writes every frame: walk_preview <Fallout folder> <MAP> <out dir> <critter> <tile>
add_executable(walk_preview tests/walk_preview.cpp)
target_link_libraries(walk_preview canaveral_core)
# Reads every Tactics sprite in a .bos archive and draws one: tactics_check <file.bos> [sprite path] [out.ppm]
add_executable(tactics_check tests/tactics_check.cpp)
target_link_libraries(tactics_check canaveral_core)
# Reads every Tactics map tile: tactics_tiles <tiles_0.bos> [word out.ppm count]
add_executable(tactics_tiles tests/tactics_tiles.cpp)
target_link_libraries(tactics_tiles canaveral_core)
# Draws a Tactics mission map: tactics_map <core> <mission .mis path> <out.ppm> [shrink]
add_executable(tactics_map tests/tactics_map.cpp)
target_link_libraries(tactics_map canaveral_core)
# A Tactics character doing each action: tactics_anims <spr-character_0.bos> <sprite> <out.ppm> [weapon] [stance]
add_executable(tactics_anims tests/tactics_anims.cpp)
target_link_libraries(tactics_anims canaveral_core)
# Combat on a Tactics map with Tactics characters: tactics_fight <Fallout 2> <Tactics core> <mission> <out dir> [s]
add_executable(tactics_fight tests/tactics_fight.cpp)
target_link_libraries(tactics_fight canaveral_core)
add_executable(abilities_test tests/abilities_test.cpp)
target_link_libraries(abilities_test canaveral_core)
add_test(NAME abilities COMMAND abilities_test)
add_executable(monsters_test tests/monsters_test.cpp)
target_link_libraries(monsters_test canaveral_core)
add_test(NAME monsters COMMAND monsters_test)
add_executable(tactics_test tests/tactics_test.cpp)
target_link_libraries(tactics_test canaveral_core)
add_test(NAME tactics COMMAND tactics_test)
add_executable(roofs_test tests/roofs_test.cpp)
target_link_libraries(roofs_test canaveral_core)
add_test(NAME roofs COMMAND roofs_test)
add_executable(lighting_test tests/lighting_test.cpp)
target_link_libraries(lighting_test canaveral_core)
add_test(NAME lighting COMMAND lighting_test)
add_executable(perception_test tests/perception_test.cpp)
target_link_libraries(perception_test canaveral_core)
add_test(NAME perception COMMAND perception_test)
add_executable(noise_test tests/noise_test.cpp)
target_link_libraries(noise_test canaveral_core)
add_test(NAME noise COMMAND noise_test)
add_executable(stats_test tests/stats_test.cpp)
target_link_libraries(stats_test canaveral_core)
add_test(NAME stats COMMAND stats_test)
add_executable(combat_test tests/combat_test.cpp)
target_link_libraries(combat_test canaveral_core)
add_test(NAME combat COMMAND combat_test)
add_executable(ai_test tests/ai_test.cpp)
target_link_libraries(ai_test canaveral_core)
add_test(NAME ai COMMAND ai_test)
add_executable(factions_test tests/factions_test.cpp)
target_link_libraries(factions_test canaveral_core)
add_test(NAME factions COMMAND factions_test)
add_executable(skirmish_test tests/skirmish_test.cpp)
target_link_libraries(skirmish_test canaveral_core)
add_test(NAME skirmish COMMAND skirmish_test)
add_executable(loadout_test tests/loadout_test.cpp)
target_link_libraries(loadout_test canaveral_core)
add_test(NAME loadout COMMAND loadout_test)
add_executable(perks_test tests/perks_test.cpp)
target_link_libraries(perks_test canaveral_core)
add_test(NAME perks COMMAND perks_test)
add_executable(aipackets_test tests/aipackets_test.cpp)
target_link_libraries(aipackets_test canaveral_core)
add_test(NAME aipackets COMMAND aipackets_test)

add_executable(encounters_test tests/encounters_test.cpp)
target_link_libraries(encounters_test canaveral_core)
add_test(NAME encounters COMMAND encounters_test)

add_executable(worldmap_test tests/worldmap_test.cpp)
target_link_libraries(worldmap_test canaveral_core)
add_test(NAME worldmap COMMAND worldmap_test)

add_executable(character_test tests/character_test.cpp)
target_link_libraries(character_test canaveral_core)
add_test(NAME character COMMAND character_test)

add_executable(loot_test tests/loot_test.cpp)
target_link_libraries(loot_test canaveral_core)
add_test(NAME loot COMMAND loot_test)

add_executable(elites_test tests/elites_test.cpp)
target_link_libraries(elites_test canaveral_core)
add_test(NAME elites COMMAND elites_test)
add_executable(scriptvm_test tests/scriptvm_test.cpp)
target_link_libraries(scriptvm_test canaveral_core)
add_test(NAME scriptvm COMMAND scriptvm_test)
# Turns every map into level data and checks the axial grid walks like Fallout's hexes: level_check <Fallout folder>
add_executable(level_check tests/level_check.cpp)
target_link_libraries(level_check canaveral_core)
# Raiders against geckos on a real map, at an ambient light: skirmish_map <Fallout folder> <MAP> [ambient] [seeds]
add_executable(skirmish_map tests/skirmish_map.cpp)
target_link_libraries(skirmish_map canaveral_core)
# Lists every item prototype in an install: item_check <Fallout folder> [weapon|ammo|armor|drug]
add_executable(item_check tests/item_check.cpp)
target_link_libraries(item_check canaveral_core)
# Draws a simulated fight on a map with the critters' art: fight_preview <Fallout folder> <MAP> <out dir> <enemy> [seed] [ambient]
add_executable(fight_preview tests/fight_preview.cpp)
target_link_libraries(fight_preview canaveral_core)
# Reads every compiled script in an install: script_check <Fallout folder> [SCRIPT name]
add_executable(script_check tests/script_check.cpp)
target_link_libraries(script_check canaveral_core)
# Plays a conversation from the game's own script: dialogue_play <Fallout folder> <SCRIPT|all> [choices] [Intelligence]
add_executable(dialogue_play tests/dialogue_play.cpp)
target_link_libraries(dialogue_play canaveral_core)
# Runs every map's scripts on arrival and reports what they do: map_scripts <Fallout folder> [MAP|all]
add_executable(map_scripts tests/map_scripts.cpp)
target_link_libraries(map_scripts canaveral_core)
# Fallout 2's random encounter tables from your install: encounter_check <Fallout 2 folder> [table]
add_executable(encounter_check tests/encounter_check.cpp)
target_link_libraries(encounter_check canaveral_core)
# Item cards for rolled drops with their inventory icons: loot_cards <Fallout 2 folder> <out.ppm> [level] [seed] [count] [kind]
add_executable(loot_cards tests/loot_cards.cpp)
target_link_libraries(loot_cards canaveral_core)
add_executable(tactics_items tests/tactics_items.cpp)
target_link_libraries(tactics_items canaveral_core)
# The loot catalogue: loot_catalog > docs/CANAVERAL_LOOT.md
add_executable(loot_catalog tests/loot_catalog.cpp)
target_link_libraries(loot_catalog canaveral_core)
# Travel the world map from your install: world_travel <Fallout 2 folder> <from> <to> [level] [seed] [avoid %]
add_executable(world_travel tests/world_travel.cpp)
target_link_libraries(world_travel canaveral_core)
# A map living on its own, drawn frame by frame: town_preview <Fallout folder> <MAP> <out dir> [seconds] [WxH]
add_executable(town_preview tests/town_preview.cpp)
target_link_libraries(town_preview canaveral_core)
# A first playable slice played by a script: slice_preview <Fallout folder> <MAP> <out dir> [Intelligence] [seconds after]
add_executable(slice_preview tests/slice_preview.cpp)
target_link_libraries(slice_preview canaveral_core)
# The player fights a living map's own critters: world_fight <Fallout folder> <MAP> <out dir> [weapon] [seconds]
add_executable(world_fight tests/world_fight.cpp)
target_link_libraries(world_fight canaveral_core)
# A conversation that turns into a fight on a living map: talk_fight <Fallout folder> <MAP> <out dir> [weapon]
add_executable(talk_fight tests/talk_fight.cpp)
target_link_libraries(talk_fight canaveral_core)

add_executable(d2ui_dump tests/d2ui_dump.cpp)
target_link_libraries(d2ui_dump canaveral_core)

# The playable prototype (play/play.cpp): built when SDL2 is found.
find_package(SDL2 QUIET)
if(SDL2_FOUND)
    add_executable(canaveral_play play/play.cpp)
    if(TARGET SDL2::SDL2main)
        target_link_libraries(canaveral_play SDL2::SDL2main)
    endif()
    target_link_libraries(canaveral_play canaveral_core SDL2::SDL2)
    if(MINGW)
        target_link_options(canaveral_play PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
    endif()
endif()
