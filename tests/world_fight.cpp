// The slice's fights: the player arrives on a living map and its critters join the fight simulation where they stand,
// with their own prototypes' stats and AI packets. Animals, insects and robots are wildlife (hostile); people keep to
// themselves unless a fight finds them. The player carries a weapon from the install and fights with the same rules.
// Drawn five times a second around the player with the critters' own animations; frames checked for missing art.
// Usage: world_fight <Fallout folder> <MAP> <out dir> [weapon name, default Spear] [seconds] [sneak|walk] [ambient light]
//        [hostile: the map's people are raiders too] [radius: only the critters within this many hexes of the player]
//        [encounter seed] [companion: a tribal warrior with a spear follows the player, set to stay close and to go
//        for whoever attacks him, as Fallout 2's party settings put it] [elites: every encounter group brings its elites
//        (a unique boss, a champion pack or a legendary enemy) instead of now and then] [uniques: every drop a unique]
// <MAP> may be "enc:<encounter table>" (Fallout 2, e.g. enc:DstN): the world map's table is rolled for a level-4
// player, one of its maps is loaded and the encounter's groups stand around the player instead of the map's critters.
// Or "trip:<from>><to>" (e.g. "trip:Den>Vault City"): the party walks the world map and the first encounter on
// the way is fought, at the hour it happens (by night the map is dark).
// "sneak": the player sneaks (Sneak 80) to the far end of the map's walkable ground and fights only if found and hurt.
#include "../src/aipackets.h"
#include "../src/balance.h"
#include "../src/character.h"
#include "../src/dialogue.h"
#include "../src/encounters.h"
#include "../src/worldmap.h"
#include "../src/font.h"
#include "../src/elites.h"
#include "../src/itemlook.h"
#include "../src/loot.h"
#include "../src/monsters.h"
#include "../src/treasure.h"
#include "../src/loadout.h"
#include "../src/maprender.h"
#include "../src/roofs.h"
#include "../src/scriptworld.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critterDat = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    if (!master || !critterDat) return 1;
    const std::string weaponName = argc > 4 ? argv[4] : "Spear";
    const int seconds = argc > 5 ? std::atoi(argv[5]) : 60;
    const bool sneak = argc > 6 && std::string(argv[6]) == "sneak";
    int ambient = argc > 7 ? std::atoi(argv[7]) : kLightMax;
    const bool peopleHostile = argc > 8 && std::string(argv[8]) == "hostile";
    const int radius = argc > 9 ? std::atoi(argv[9]) : 0;
    std::vector<uint8_t> b;
    // A random encounter: roll the table, pick its map.
    std::string mapName = argv[2];
    // [out dir] "-": no frames drawn (balance sweeps); [hero level] after [uniques] (default 4), then [armour].
    const bool draw = std::string(argv[3]) != "-";
    const int heroLevel = argc > 14 ? std::max(1, std::atoi(argv[14])) : 4;
    EncounterLibrary encounters;
    const EncounterEntry* rolled = nullptr;
    const EncounterTable* areaTable = nullptr;  // the table the encounter came from: its area level
    EncounterContext ectx;
    ectx.playerLevel = heroLevel;
    std::vector<int> globals;
    std::mt19937 erng(argc > 10 ? unsigned(std::atoi(argv[10])) : 11u);  // [encounter seed] after the radius
    const bool trip = mapName.compare(0, 5, "trip:") == 0;
    if (trip || mapName.compare(0, 4, "enc:") == 0) {
        if (master->read("DATA\\VAULT13.GAM", &b))
            for (const auto& [name, value] : parseGameVariables(std::string(b.begin(), b.end()))) globals.push_back(value);
        ectx.global = [&globals](int n) { return n >= 0 && n < int(globals.size()) ? globals[size_t(n)] : 0; };
        std::string mapsTxt;
        if (master->read("DATA\\MAPS.TXT", &b)) mapsTxt.assign(b.begin(), b.end());
        const EncounterTable* t = nullptr;
        std::string worldmapTxt;
        if (master->read("DATA\\WORLDMAP.TXT", &b)) worldmapTxt.assign(b.begin(), b.end());
        encounters.parse(worldmapTxt);
        if (trip) {
            // Walk the world map until something stops the party.
            std::string cityTxt;
            if (master->read("DATA\\CITY.TXT", &b)) cityTxt.assign(b.begin(), b.end());
            WorldMap wm;
            wm.parse(worldmapTxt, cityTxt);
            wm.loadWalkMasks([&](const std::string& name, std::vector<uint8_t>* out) {
                std::string up = name;
                for (char& ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                return master->read("DATA\\" + up + ".MSK", out);
            });
            const std::string route = mapName.substr(5);
            const size_t gt = route.find('>');
            const WorldArea* from = gt == std::string::npos ? nullptr : wm.area(route.substr(0, gt));
            const WorldArea* to = gt == std::string::npos ? nullptr : wm.area(route.substr(gt + 1));
            if (!from || !to) {
                std::printf("no such places: %s\n", route.c_str());
                return 1;
            }
            TravelOptions topt;
            const JourneyStop stop = travel(wm, encounters, from->x, from->y, to->x, to->y, topt, ectx, erng);
            const int clock = topt.startMinuteOfDay + stop.minutes;
            if (stop.unreachable || !stop.encounter) {
                std::printf("%s to %s: %s\n", from->name.c_str(), to->name.c_str(),
                            stop.unreachable ? "no way there on foot" : "arrived without an encounter");
                return 0;
            }
            std::printf("%s to %s: stopped on day %d at %02d:%02d, world map (%d,%d)\n", from->name.c_str(),
                        to->name.c_str(), clock / 1440 + 1, (clock % 1440) / 60, clock % 60, stop.x, stop.y);
            t = encounters.table(stop.table);
            rolled = stop.encounter;
            // The hour sets the light: full day, dusk and dawn, night.
            const int hour = (clock % 1440) / 60;
            if (argc <= 7) ambient = (hour >= 7 && hour < 18) ? kLightMax : (hour >= 5 && hour < 20) ? kLightMax * 3 / 5 : 16384;
        } else t = encounters.table(mapName.substr(4));
        if (!t || t->maps.empty()) {
            std::printf("no encounter table %s\n", mapName.c_str() + 4);
            return 1;
        }
        // Fallout rolls d100 against the entries' chances in order, skipping those whose conditions fail.
        for (int tries = 0; tries < 20 && !rolled; ++tries) rolled = rollTable(*t, ectx, erng);
        areaTable = t;
        const std::string lookup = t->maps[std::uniform_int_distribution<size_t>(0, t->maps.size() - 1)(erng)];
        mapName = mapFileFor(mapsTxt, lookup);
        for (char& ch : mapName) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        mapName += ".MAP";
        std::printf("%s: %s (%s)", t->name.c_str(), lookup.c_str(), mapName.c_str());
        if (rolled)
            for (const EncounterPart& part : rolled->parts)
                std::printf(", %d-%d %s", part.minCount, part.maxCount, part.group.c_str());
        std::printf("%s\n", rolled && rolled->ambush ? ", an ambush" : "");
    }
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read("MAPS\\" + mapName, &b) || !parseMapTiles(b, &map) || !parseMapContents(b, map, kinds, &contents))
        return 1;
    const int e = map.entranceElevation;
    HexGrid g;
    ScriptWorld world(*master, map, contents);
    world.enterMap();
    const Level level = buildLevel(map, contents);
    ItemLibrary items;
    items.load(*master);
    CritterLibrary crits;
    crits.load(*master);
    AiPacketLibrary packets;
    packets.load(*master);
    std::map<int32_t, const CritterProto*> byPid;
    for (const CritterProto& c : crits.critters()) byPid[c.pid] = &c;
    // Diablo II's area level: an encounter's monsters all fight at its table's level (monsters.h).
    int areaLevel = 0;
    if (areaTable) {
        areaLevel = encounters.areaLevel(*areaTable, [&](int pid) {
            auto it = byPid.find(pid);
            return it == byPid.end() ? 1 : std::max(1, monsterLevel(it->second->experience));
        });
        std::printf("area level %d\n", areaLevel);
    }

    // The hero.
    int32_t heroFid = -1, companionFid = -1;
    if (critterDat->read("ART\\CRITTERS\\CRITTERS.LST", &b)) {
        const auto names = parseList(b);
        for (size_t i = 0; i < names.size() && companionFid < 0; ++i)
            if (names[i].compare(0, 6, "nmwarr") == 0) companionFid = int32_t(i);  // a tribal warrior
        for (const char* want : {"hmwarr", "hmjmps"})
            for (size_t i = 0; i < names.size() && heroFid < 0; ++i)
                if (names[i].compare(0, 6, want) == 0) heroFid = int32_t((1u << 24) | uint32_t(i));
    }
    Factions f = Factions::canaveralDefaults();
    Skirmish s(level.elevations[e], f, 7);
    std::mt19937 monsterRng(97);  // monsters' rolled life
    s.setBarks(&packets);
    // Treasure: a monster the player's side kills may drop a weapon of its level with Diablo II style quality and
    // affixes (loot.h); the hero's Luck is magic find.
    Font font;
    std::vector<uint8_t> fontBytes;
    const bool haveFont = master->read("FONT1.FON", &fontBytes) && parseFon(fontBytes, &font);
    LootTable lootTable;
    lootTable.load(items);
    TreasurePool treasure;
    treasure.load(items, &lootTable);
    std::vector<LootItem> drops;
    std::mt19937 lootRng(argc > 10 ? unsigned(std::atoi(argv[10])) * 7919u : 5u);
    s.setOnDeath([&](Skirmish& sk, const Critter& dead, int killer) {
        if (dead.character || killer < 0 || !sk.critters()[size_t(killer)].character) return;
        // Its treasure class (treasure.h): nothing, caps, chems, ammunition or equipment, more and better from
        // elites; never what it carried.
        const bool allUniques = argc > 13 && std::string(argv[13]) == "uniques";
        if (allUniques) {
            // [uniques] after [elites]: every death drops a unique (to see their finishes on the ground).
            const LootItem it = lootTable.unique(uniqueList()[std::uniform_int_distribution<size_t>(
                0, uniqueList().size() - 1)(lootRng)].name);
            if (it.pid < 0) return;
            drops.push_back(it);
            sk.ground().push_back({dead.tile, it.pid, 1, int(drops.size()) - 1});
            std::printf("  %s drops [%s] %s\n", dead.name.c_str(), qualityName(it.quality), it.name.c_str());
            return;
        }
        const int mf = magicFindFromLuck(sk.critters()[0].special[Stat::Luck]);
        for (const TreasureDrop& d : treasure.roll(dead.level, EliteRank(dead.elite), mf, lootRng,
                                                         negotiateCapsPercent(sk.critters()[0].linePercent[size_t(SkillLine::Leadership)]))) {
            if (d.equipment) {
                drops.push_back(d.item);
                sk.ground().push_back({dead.tile, d.pid, 1, int(drops.size()) - 1});
                std::printf("  %s drops [%s] %s\n", dead.name.c_str(), qualityName(d.item.quality), d.item.name.c_str());
            } else {
                sk.ground().push_back({dead.tile, d.pid, d.count});
                const ItemProto* p = items.byPid(d.pid);
                std::printf("  %s drops %d %s\n", dead.name.c_str(), d.count, p ? p->name.c_str() : "?");
            }
        }
    });
    Critter hero;
    hero.name = "Chosen One";
    hero.faction = f.find("Player");
    // Start on the entrance, or the nearest open hex to it with nothing standing there (a table, a crate).
    {
        std::vector<char> taken(size_t(g.tileCount()), 0);
        for (const MapObject& o : contents.objects[e])
            if (g.validTile(o.tile) && pidType(o.pid) != ObjType::Misc && !(o.flags & 0x08)) taken[size_t(o.tile)] = 1;
        std::vector<int> q{map.entranceTile};
        std::vector<char> seen(size_t(g.tileCount()), 0);
        seen[size_t(map.entranceTile)] = 1;
        hero.tile = map.entranceTile;
        for (size_t k = 0; k < q.size(); ++k) {
            if (!taken[size_t(q[k])] && !(level.elevations[e].block[q[k]] & kBlockMove)) {
                hero.tile = q[k];
                break;
            }
            for (int dd = 0; dd < kHexDirCount; ++dd) {
                const HexPos p = g.neighbor(g.posOf(q[k]), static_cast<HexDir>(dd));
                if (g.contains(p) && !seen[size_t(g.tileOf(p))]) {
                    seen[size_t(g.tileOf(p))] = 1;
                    q.push_back(g.tileOf(p));
                }
            }
        }
    }
    // The hero: a level-4 character made by Fallout 2's rules (40 SPECIAL points, three tags, his skill points in
    // the weapon he carries), with three stimpaks, and metal armour when the people here are hostile.
    {
        Special sp;
        sp[Stat::Strength] = 7;
        sp[Stat::Agility] = 7;
        sp[Stat::Endurance] = 6;
        sp[Stat::Charisma] = 4;
        sp[Stat::Intelligence] = 6;  // 40
        Character pc;
        std::string why;
        const ItemProto* w = items.byName(weaponName);
        const Skill weaponSkill = w ? weaponFrom(*w).skill : Skill::Unarmed;
        std::vector<Skill> tags{weaponSkill, Skill::Sneak, Skill::Speech};
        if (weaponSkill == Skill::Sneak || weaponSkill == Skill::Speech) tags[0] = Skill::SmallGuns;
        if (!Character::create("Chosen One", sp, {}, tags, &pc, &why)) {
            std::printf("hero: %s\n", why.c_str());
            return 1;
        }
        pc.addExperience(experienceForLevel(heroLevel));
        pc.raiseSkill(weaponSkill, 1000);
        if (w) {
            pc.give(w->pid);
            pc.wield(w->pid);
            if (w->weapon.ammoPid >= 0) pc.give(w->weapon.ammoPid, 60);
        }
        const ItemProto* st = items.byName("Stimpak");
        if (!st) st = items.byName("Healing Powder");
        if (st) pc.give(st->pid, 3);
        // [armour] after [hero level] (default Metal Armor when the people are hostile).
        const std::string armourName = argc > 15 ? argv[15] : "Metal Armor";
        if (peopleHostile || argc > 15)
            if (const ItemProto* a = items.byName(armourName)) {
                pc.give(a->pid);
                pc.wear(a->pid);
            }
        const int tile = hero.tile, faction = hero.faction;
        hero = pc.fighting(items);
        hero.tile = tile;
        hero.faction = faction;
        hero.name = "Chosen One";
        hero.fid = heroFid & 0xFFF;
        std::printf("the Chosen One: level %d, %d hit points, %s %d%%, %s\n", pc.level(), pc.maxHitPoints(),
                    skillName(weaponSkill), pc.skill(weaponSkill), hero.weapon.name.c_str());
    }
    int goal = -1;
    if (sneak) {
        hero.sneaking = true;
        hero.sneakBonus = 80 - baseSkill(Skill::Sneak, hero.special);
        // The far end: the walkable hex farthest from the entrance by walking, within 70 steps.
        std::vector<int> dist(g.tileCount(), -1);
        std::vector<int> q{map.entranceTile};
        dist[map.entranceTile] = 0;
        for (size_t k = 0; k < q.size(); ++k)
            for (int dd = 0; dd < kHexDirCount; ++dd) {
                const HexPos p = g.neighbor(g.posOf(q[k]), static_cast<HexDir>(dd));
                if (!g.contains(p)) continue;
                const int n = g.tileOf(p);
                if (dist[n] >= 0 || (level.elevations[e].block[n] & kBlockMove) || dist[q[k]] >= 70) continue;
                dist[n] = dist[q[k]] + 1;
                q.push_back(n);
                if (goal < 0 || dist[n] > dist[goal]) goal = n;
            }
        hero.goal = goal;
    }
    s.add(hero);
    if (argc > 11 && std::string(argv[11]) == "companion") {
        Special sp;
        sp[Stat::Strength] = 8;
        sp[Stat::Endurance] = 7;
        sp[Stat::Intelligence] = 3;
        sp[Stat::Agility] = 7;  // 40
        Character pal;
        std::string why;
        if (Character::create("Sulik", sp, {}, {Skill::Melee, Skill::Unarmed, Skill::Throwing}, &pal, &why)) {
            pal.addExperience(experienceForLevel(3));
            pal.raiseSkill(Skill::Melee, 1000);
            if (const ItemProto* spear = items.byName("Spear")) {
                pal.give(spear->pid);
                pal.wield(spear->pid);
            }
            if (const ItemProto* st = items.byName("Healing Powder")) pal.give(st->pid, 2);
            Critter c = pal.fighting(items);
            c.faction = hero.faction;
            c.fid = companionFid >= 0 ? companionFid : hero.fid;
            c.packet.leader = 0;
            c.packet.distance = CompanionDistance::StayClose;
            c.packet.attackWho = AttackWho::AttackingLeader;
            c.packet.preferredRange = 1;
            // Beside the player, on the first open hex.
            for (int d = 0; d < kHexDirCount && c.tile < 0; ++d) {
                const HexPos p = g.neighbor(g.posOf(hero.tile), static_cast<HexDir>(d));
                if (g.contains(p) && !(level.elevations[e].block[g.tileOf(p)] & kBlockMove)) c.tile = g.tileOf(p);
            }
            if (c.tile >= 0) {
                s.add(c);
                std::printf("Sulik follows: level %d, %d hit points, Melee %d%%, %s\n", pal.level(), pal.maxHitPoints(),
                            pal.skill(Skill::Melee), c.weapon.name.c_str());
            }
        }
    }
    const LightMap light = computeLights(contents, e, &level.elevations[e], ambient);
    s.setLight(&light);
    // The map's critters on this elevation, where the world has them.
    MapRenderer r(master.get(), critterDat.get());
    // Uniques' finishes (itemlook.h), one remap each.
    std::vector<std::array<uint8_t, 256>> finishRemaps;
    for (int f = 0; f < int(Finish::Count); ++f) finishRemaps.push_back(finishRemap(Finish(f), r.palette()));
    // The hero with a weapon his own art can't hold wears his alias's art for everything, as Fallout dresses the
    // player (the tribal Chosen One with a rifle is the jumpsuit art from head to toe, hit, falling or firing).
    if (hero.weaponArt > 0) {
        const int before = r.animationFallbacks();
        r.objectArt(int32_t((1u << 24) | (uint32_t(hero.weaponArt) << 12) | uint32_t(hero.fid & 0xFFF)));
        const int alias = r.aliasOf(hero.fid & 0xFFF);
        if (r.animationFallbacks() > before && alias >= 0) s.critter(0).fid = alias;
    }
    int added = 0, artless = 0;
    for (const WorldObject& o : world.objects()) {
        if (rolled || pidType(o.object.pid) != ObjType::Critter || o.elevation != e || o.destroyed || !o.visible || o.created)
            continue;
        auto it = byPid.find(o.object.pid);
        if (it == byPid.end()) continue;
        // Critters this copy of the game has no art for (the international releases cut Fallout's children) are left
        // out, as the game leaves them: nothing that can't be seen takes part.
        if (radius > 0 && g.distance(g.posOf(o.tile), g.posOf(hero.tile)) > radius) continue;
        // A Diablo II monster of its kind (monsters.h): set stats for its level, nothing it carries worn or dropped;
        // what it was placed holding only says whether it is a gunner.
        const int heldArt = carriedWeaponAnimation(o.object, items);
        Critter c = makeMonster(*it->second, monsterClassFor(*it->second, heldArt), monsterRng);
        if (heldArt >= 5 && c.weaponArt) c.weaponArt = c.weapon.animationCode = heldArt;  // drawn with the gun it held
        if (!r.objectArt(c.fid)) {
            ++artless;
            continue;
        }
        // Fallout 2's named fights are super uniques (elites.h).
        if (const SuperUnique* su = superUniqueFor(it->second->name)) {
            makeSuperUnique(c, *su, monsterRng);
            std::printf("  super unique %s:", c.name.c_str());
            for (EliteMod m : su->mods) std::printf(" %s;", eliteModName(m));
            std::printf(" level %d, %d life\n", c.level, c.maxHitPoints);
        }
        c.tile = o.tile;
        c.facing = static_cast<HexDir>(std::clamp(o.object.rotation, 0, 5));
        // Children never fight (Fallout's kill type 2): bystanders whatever else is going on.
        const bool child = it->second->killType == 2;
        c.faction = child ? f.find("Settlers")
                    : it->second->bodyType == 0 ? (peopleHostile ? f.find("Raiders") : f.find("Settlers"))
                                                : f.find("Wildlife");
        if (const FalloutAiPacket* fp = packets.byNumber(it->second->aiPacket)) c.packet = toAiPacket(*fp, c.maxHitPoints);
        c.falloutPacket = it->second->aiPacket;
        c.packet.callsForHelp = it->second->bodyType == 0;  // ants don't shout
        c.packet.usesGrenades = c.packet.usesChems = false;
        c.packet.stimpakAtHealthPercent = 0;
        c.packet.preferredRange = c.weapon.ranged ? std::min(c.weapon.range, 8) : 1;
        c.wanderRadius = 3;
        s.add(c);
        ++added;
    }
    // The encounter's groups, standing around the player as the group says.
    if (rolled) {
        auto open = [&](int t) { return !(level.elevations[e].block[t] & kBlockMove); };
        std::vector<int> taken;
        for (size_t partIndex = 0; partIndex < rolled->parts.size(); ++partIndex) {
            const EncounterPart& part = rolled->parts[partIndex];
            const EncounterGroup* grp = encounters.group(part.group);
            if (!grp) continue;
            const int n = std::uniform_int_distribution<int>(part.minCount, std::max(part.minCount, part.maxCount))(erng);
            const auto who = encounters.roll(*grp, n, erng, [&](const std::string& c) { return conditionHolds(c, ectx, erng); });
            std::vector<SpawnedCritter> living, dead;
            for (const SpawnedCritter& sc : who)
                if ((uint32_t(sc.pid) >> 24) == 1) (sc.dead ? dead : living).push_back(sc);
            // Perception sets how far off they are first seen (Fallout's default distance).
            const int distance = grp->distance > 0 ? grp->distance : std::max(4, hero.special[Stat::Perception] + 2);
            auto freeHex = [&](int t) { return open(t) && std::find(taken.begin(), taken.end(), t) == taken.end(); };
            const auto tiles = placeGroup(*grp, int(living.size()), hero.tile, distance, freeHex, erng);
            // Elites (elites.h): a unique boss leading the group, a champion pack, or one legendary enemy.
            const bool forceElites = argc > 12 && std::string(argv[12]) == "elites";
            const int eliteRoll = std::uniform_int_distribution<int>(1, 100)(erng);
            EliteRank packRank = EliteRank::Normal;
            if (rolled->ambush) packRank = eliteRoll <= 6    ? EliteRank::Unique
                                                : eliteRoll <= 16 ? EliteRank::Champion
                                                : eliteRoll <= 20 ? EliteRank::Legendary
                                                                  : EliteRank::Normal;
            if (forceElites) packRank = partIndex % 3 == 0 ? EliteRank::Unique : partIndex % 3 == 1 ? EliteRank::Champion : EliteRank::Legendary;
            const int packSize = packRank == EliteRank::Champion ? std::min<int>(3, int(living.size())) : 1;
            const auto packMods = rollEliteMods(packRank == EliteRank::Unique ? 3 : 1, true, erng);
            int elitesMade = 0;
            std::string bossName;  // a unique boss's, for its minions
            // The dead the group left behind lie where the line says (or a little further out); what they carried
            // isn't loot (only the item pool drops: monsters.h).
            for (const SpawnedCritter& sc : dead) {
                auto it = byPid.find(sc.pid);
                if (it == byPid.end()) continue;
                EncounterGroup one;
                const int away = sc.distance > 0 ? sc.distance : distance + 3;
                const auto at = placeGroup(one, 1, hero.tile, away, freeHex, erng);
                if (at.empty()) continue;
                Critter c = makeMonster(*it->second, monsterClassFor(*it->second), monsterRng, areaLevel);
                if (!r.objectArt(c.fid)) continue;
                c.tile = at[0];
                taken.push_back(c.tile);
                c.hitPoints = 0;
                c.faction = f.find("Settlers");
                c.animation = 20;  // lying where it fell
                c.animationTime = 100;
                s.add(c);
                std::printf("  a dead %s (%s)\n", c.name.c_str(), grp->name.c_str());
            }
            for (size_t k = 0; k < tiles.size() && k < living.size(); ++k) {
                taken.push_back(tiles[k]);
                auto it = byPid.find(living[k].pid);
                if (it == byPid.end()) continue;
                MapObject carried;
                for (const auto& [pid, count] : living[k].items) {
                    MapObject::Held h;
                    h.quantity = count;
                    h.object.pid = pid;
                    carried.inventory.push_back(h);
                }
                const int heldArt = carriedWeaponAnimation(carried, items);
                Critter c = makeMonster(*it->second, monsterClassFor(*it->second, heldArt), monsterRng, areaLevel);
                if (heldArt >= 5 && c.weaponArt) c.weaponArt = c.weapon.animationCode = heldArt;
                if (!r.objectArt(c.fid)) continue;
                c.tile = tiles[k];
                c.facing = g.direction(g.posOf(c.tile), g.posOf(hero.tile));
                const bool person = it->second->bodyType == 0;
                // An ambush comes for the player; groups fighting each other take sides by group.
                // Children never fight (kill type 2), even in an ambush.
                c.faction = it->second->killType == 2 ? f.find("Settlers")
                            : rolled->ambush ? (person ? f.find("Raiders") : f.find("Wildlife"))
                            : rolled->fighting ? (partIndex == 0 ? f.find("Raiders") : f.find("Wildlife"))
                                               : f.find("Settlers");
                if (const FalloutAiPacket* fp = packets.byNumber(it->second->aiPacket)) c.packet = toAiPacket(*fp, c.maxHitPoints);
                c.falloutPacket = it->second->aiPacket;
                c.packet.callsForHelp = person;
                // Captives and the meek (an AI packet with no aggression, nothing in hand: the slavers' slaves) stay out
                // of the group's ambush.
                const FalloutAiPacket* own = packets.byNumber(it->second->aiPacket);
                // (the slavers' slaves fight like peasants: an unarmed peasant doesn't join an ambush either).
                const bool meek = own && (own->aggression == 0 || own->name.find("Peasant") != std::string::npos ||
                                          own->name.find("Slave") != std::string::npos) &&
                                  own->name.find("Slaver") == std::string::npos;
                if (rolled->ambush && person && meek && heldArt == 0) {
                    // Captives: nobody's side, so neither their captors nor the player shoot them.
                    int captives = s.factions().find("Captives");
                    if (captives < 0) captives = s.factions().add("Captives");
                    c.faction = captives;
                }
                c.packet.usesGrenades = c.packet.usesChems = false;
                c.packet.stimpakAtHealthPercent = 0;
                c.packet.preferredRange = c.weapon.ranged ? std::min(c.weapon.range, 8) : 1;
                if (const SuperUnique* su = superUniqueFor(it->second->name)) {
                    makeSuperUnique(c, *su, erng);
                    std::printf("  super unique %s\n", c.name.c_str());
                } else if (packRank != EliteRank::Normal && elitesMade < packSize && c.faction != s.factions().find("Captives") &&
                    it->second->killType != 2) {
                    std::vector<EliteMod> mods = packMods;
                    if (!c.weapon.ranged) mods.erase(std::remove(mods.begin(), mods.end(), EliteMod::MultipleShots), mods.end());
                    makeElite(c, packRank, mods, erng);
                    ++elitesMade;
                    std::printf("  %s %s:", eliteRankName(packRank), c.name.c_str());
                    for (EliteMod m : mods) std::printf(" %s;", eliteModName(m));
                    if (c.immunity >= 0) std::printf(" immune to %s;", damageTypeName(DamageType(c.immunity)));
                    std::printf("\n");
                    if (packRank == EliteRank::Unique) bossName = c.name;
                } else if (packRank == EliteRank::Unique && !bossName.empty() && c.faction != s.factions().find("Captives") &&
                           it->second->killType != 2) {
                    // The boss's followers share its enchantment or aura (Diablo II's minions).
                    const EliteMod shared = makeMinion(c, bossName, packMods, erng);
                    if (shared != EliteMod::Count) std::printf("  %s shares %s\n", c.name.c_str(), eliteModName(shared));
                }
                std::printf("  %s (%s, %s, level %d %s, %d life%s)\n", c.name.c_str(), grp->name.c_str(),
                            own ? own->name.c_str() : "?", c.level, c.weapon.name.c_str(), c.maxHitPoints,
                            c.faction == s.factions().find("Captives") ? ", a captive"
                            : c.faction == f.find("Settlers")          ? ", stays out of it"
                                                                       : "");
                s.add(c);
                ++added;
            }
        }
    }
    // People and the player get along here.
    s.factions().setStance(f.find("Player"), f.find("Settlers"), Stance::Friendly);
    if (artless) std::printf("  %d critters left out: this copy of the game has no art for them\n", artless);

    RenderOptions opt;
    const int W = 640, H = 380;
    ScreenPos cam = g.centerOnScreen(g.posOf(map.entranceTile));
    MapContents scene = contents;
    auto& objs = scene.objects[e];
    objs.erase(std::remove_if(objs.begin(), objs.end(), [](const MapObject& o) { return pidType(o.pid) == ObjType::Critter; }),
               objs.end());
    const size_t base = objs.size();
    int frames = 0, missing = 0;
    float quiet = 0, lootTime = 0;
    std::vector<std::pair<std::string, int>> looted;  // in the order first picked up, like kinds together
    for (int tick = 0; tick < 25 * seconds; ++tick) {
        s.step();
        // Ends three seconds after the last side falls, the hero does, or nobody is fighting any more.
        bool fighting = false;
        for (const Critter& c : s.critters())
            fighting |= c.fighting() && c.meter.state() == Awareness::Alerted && c.target >= 0 &&
                        s.critters()[size_t(c.target)].fighting();
        const bool arrived = sneak && s.critters()[0].tile == goal;
        if (s.sidesStanding() <= 1 || !s.critters()[0].alive() || arrived || (!fighting && !sneak && tick > 25 * 5))
            quiet += Skirmish::kTick;
        else quiet = 0;
        if (quiet > 3.0f) {
            // The fight is over: the hero (if standing) gathers what the fallen dropped, nearest pile first.
            Critter& me = s.critter(0);
            if (!me.fighting() || s.ground().empty() || lootTime > 40.0f) break;
            lootTime += Skirmish::kTick;
            for (const GroundItem& gi : s.pickUp(0)) {
                if (gi.loot >= 0) {
                    const LootItem& it = drops[size_t(gi.loot)];
                    std::printf("the Chosen One picks up [%s] %s (%s, item level %d):", qualityName(it.quality),
                                it.name.c_str(), it.base.c_str(), it.itemLevel);
                    for (const std::string& line : it.describe()) std::printf(" %s;", line.c_str());
                    std::printf("\n");
                    continue;
                }
                const ItemProto* p = items.byPid(gi.pid);
                const std::string name = p ? p->name : std::to_string(gi.pid);
                auto same = std::find_if(looted.begin(), looted.end(), [&](const auto& l) { return l.first == name; });
                if (same != looted.end()) same->second += gi.count;
                else looted.push_back({name, gi.count});
            }
            int best = -1, bestD = 1 << 30;
            for (const GroundItem& gi : s.ground()) {
                const int d = g.distance(g.posOf(gi.tile), g.posOf(me.tile));
                if (d < bestD) {
                    bestD = d;
                    best = gi.tile;
                }
            }
            me.goal = best;
            me.damageTaken = 0;  // walking, not fighting
        }
        if (tick % 5 || !draw) continue;
        const Critter& me = s.critters()[0];
        const ScreenPos hp = g.centerOnScreen(g.posOf(me.tile));
        cam.x += (hp.x - cam.x) / 3;
        cam.y += (hp.y - cam.y) / 3;
        objs.resize(base);
        // What lies on the ground, drawn with its own art under the critters (one of a kind per hex is enough).
        for (const GroundItem& gi : s.ground()) {
            const ItemProto* p = items.byPid(gi.pid);
            if (!p || p->fid < 0) continue;
            MapObject o;
            o.tile = gi.tile;
            o.pid = gi.pid;
            o.fid = p->fid;
            // A unique lies there in its finish.
            if (gi.loot >= 0 && size_t(gi.loot) < drops.size()) {
                Finish f = finishFor(drops[size_t(gi.loot)]);
                if (const Frm* art = r.objectArt(p->fid); art && !art->directions[0].empty())
                    f = visibleFinish(f, art->directions[0][0], r.palette());
                if (f != Finish::None) o.remap = finishRemaps[size_t(f)].data();
            }
            objs.push_back(o);
        }
        for (const Critter& c : s.critters()) {
            if (c.escaped() || c.fid < 0) continue;
            MapObject o;
            o.tile = c.tile;
            o.pid = int32_t(1u << 24);
            o.rotation = int(c.facing);
            const int weapon = (c.animation <= 1 || (c.animation >= 38 && c.animation <= 47)) ? c.weaponArt : 0;
            int anim = c.animation;
            // The hero's spear thrusts instead of punching.
            if (anim == 16 && c.weaponArt > 0 && c.weaponArt < 5) anim = 41;
            o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | (uint32_t(anim == 41 ? c.weaponArt : weapon) << 12) |
                            uint32_t(c.fid & 0xFFF));
            if (const Frm* art = r.objectArt(o.fid)) {
                const int count = int(art->directions[o.rotation].size());
                const int fps = art->fps > 0 ? art->fps : 10;
                int frame = int(c.animationTime * fps);
                frame = c.animation == 0 ? 0 : (c.animation == 1 || c.animation == 19) ? frame % std::max(1, count) : std::min(frame, count - 1);
                o.frame = frame;
            }
            if (c.stepLeft > 0 && c.fromTile >= 0 && c.stepTime > 0) {
                const ScreenPos a = g.centerOnScreen(g.posOf(c.fromTile)), bb = g.centerOnScreen(g.posOf(c.tile));
                const float k = c.stepLeft / c.stepTime;
                o.x = int((a.x - bb.x) * k);
                o.y = int((a.y - bb.y) * k);
            }
            objs.push_back(o);
        }
        opt.hiddenRoofs = hiddenRoofs(map, e, me.tile);
        opt.eggTile = me.tile;
        opt.protos = &kinds;
        opt.view = {cam.x - W / 2, cam.y - H / 2, W, H};
        opt.light = &light;
        Image img = r.render(map, scene, e, opt);
        missing = std::max(missing, r.missingArt());
        // Elites' names above them: champions blue, unique bosses gold, legendary enemies orange (Diablo II's colours).
        if (haveFont)
            for (const Critter& c : s.critters()) {
                if (!c.elite || !c.alive() || c.escaped()) continue;
                static const Rgb kElite[] = {{0, 0, 0}, {110, 110, 255}, {200, 180, 120}, {255, 160, 40}, {230, 40, 40}};
                const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
                const std::string label = c.elite == 3 ? "* " + c.name + " *" : c.name;
                const int x = p.x - img.origin.x - font.textWidth(label) / 2, y = p.y - img.origin.y - 80;
                if (x >= 0 && y >= 0 && x < img.width && y < img.height) font.draw(img, x, y, label, kElite[c.elite]);
            }
        // Dropped weapons and armour show their names in their quality's colour, as Diablo II's do on the ground.
        if (haveFont) {
            // Labels that would overlap stack upwards, as Diablo II's do.
            struct Box { int x, y, w, h; };
            std::vector<Box> placed;
            for (const GroundItem& gi : s.ground()) {
                if (gi.loot < 0) continue;
                const LootItem& it = drops[size_t(gi.loot)];
                static const Rgb kColour[] = {{210, 210, 210}, {110, 110, 255}, {255, 255, 100}, {255, 160, 40}, {200, 180, 120}};
                const ScreenPos c = g.centerOnScreen(g.posOf(gi.tile));
                const int w = font.textWidth(it.name), h = font.height + 3;
                const int x = c.x - img.origin.x - w / 2;
                int y = c.y - img.origin.y - 24;
                for (bool moved = true; moved;) {
                    moved = false;
                    for (const Box& b : placed)
                        if (x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h) {
                            y = b.y - h;
                            moved = true;
                        }
                }
                placed.push_back({x, y, w, h});
                if (x >= 0 && y >= 0 && x + w < img.width && y < img.height) font.draw(img, x, y, it.name, kColour[int(it.quality)]);
            }
        }
        char name[512];
        std::snprintf(name, sizeof name, "%s/w%04d.ppm", argv[3], frames++);
        writePpm(img, name);
    }
    for (const auto& ev : s.log()) std::printf("  %6.2f %s\n", ev.time, ev.text.c_str());
    if (!looted.empty()) {
        std::printf("the Chosen One picks up:");
        for (const auto& [name, count] : looted) std::printf(" %d x %s;", count, name.c_str());
        std::printf("\n");
    }
    int suspicious = 0, alerted = 0;
    for (size_t k = 1; k < s.critters().size(); ++k) {
        suspicious += s.critters()[k].meter.state() == Awareness::Suspicious;
        alerted += s.critters()[k].meter.state() == Awareness::Alerted;
    }
    std::printf("%s: %d of the %s critters in the fight; the Chosen One %s with %d of %d hit points%s; at the end %d "
                "critters suspicious, %d alerted; %d frames, at most %d objects without art in a frame\n",
                mapName.c_str(), added, rolled ? "encounter's" : "map's", s.critters()[0].alive() ? "stands" : "falls", std::max(0, s.critters()[0].hitPoints),
                s.critters()[0].maxHitPoints, sneak ? (s.critters()[0].tile == goal ? ", at the far end" : ", short of the far end") : "",
                suspicious, alerted, frames, missing);
    return 0;
}
