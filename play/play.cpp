// Fallout Canaveral: the playable prototype. A window (SDL2) on the fight simulation (skirmish.h) and the Fallout 2
// map renderer (maprender.h), driven by the mouse and keyboard the Diablo way: left click walks or attacks, right
// click uses the chosen ability, 1-8 (or F1-F8) choose it, Q quaffs a stimpak, I opens the gear, N rolls the next
// encounter. Everything is read from the player's own Fallout 2 install; nothing of the game ships with it.
// Usage: canaveral_play [Fallout 2 folder]   (default: the folder it runs in, then Steam's usual place)
#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <string>

#include "abilities.h"
#include "aipackets.h"
#include "balance.h"
#include "character.h"
#include "dialogue.h"
#include "elites.h"
#include "encounters.h"
#include "font.h"
#include "itemlook.h"
#include "lighting.h"
#include "loot.h"
#include "maprender.h"
#include "monsters.h"
#include "roofs.h"
#include "treasure.h"
#include "worldmap.h"

using namespace canaveral;

namespace {

constexpr int kW = 640, kH = 480, kViewH = 400;

std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

// A build to start with: the weapon, the two skill lines it is strongest in, and its SPECIAL.
struct Build {
    const char* title;
    const char* weapon;
    Skill weaponSkill;
    SkillLine main, second;
    int str, per, end, cha, intl, agi, luck;
};
const Build kBuilds[] = {
    {"Gunslinger (Guns, Medicine)", "Assault Rifle", Skill::SmallGuns, SkillLine::Guns, SkillLine::Medicine, 5, 8, 5, 4, 7, 8, 3},
    {"Bruiser (Melee, Leadership)", "Super Sledge", Skill::Melee, SkillLine::Melee, SkillLine::Leadership, 9, 5, 8, 6, 4, 6, 2},
    {"Brawler (Unarmed, Medicine)", "Power Fist", Skill::Unarmed, SkillLine::Unarmed, SkillLine::Medicine, 8, 5, 8, 3, 5, 8, 3},
    {"Scientist (Energy Weapons, Engineering)", "Laser Rifle", Skill::EnergyWeapons, SkillLine::EnergyWeapons, SkillLine::Engineering, 4, 7, 5, 4, 10, 6, 4},
    {"Heavy (Heavy Weapons, Engineering)", "Minigun", Skill::BigGuns, SkillLine::HeavyWeapons, SkillLine::Engineering, 9, 6, 8, 3, 5, 5, 4},
    {"Demolitionist (Demolitions, Guns)", "Desert Eagle .44", Skill::SmallGuns, SkillLine::Demolitions, SkillLine::Guns, 6, 7, 6, 4, 6, 7, 4},
};

Skill lineSkill(SkillLine l) {
    switch (l) {
        case SkillLine::Guns: return Skill::SmallGuns;
        case SkillLine::HeavyWeapons: return Skill::BigGuns;
        case SkillLine::EnergyWeapons: return Skill::EnergyWeapons;
        case SkillLine::Demolitions: return Skill::Traps;
        case SkillLine::Melee: return Skill::Melee;
        case SkillLine::Unarmed: return Skill::Unarmed;
        case SkillLine::Medicine: return Skill::Doctor;
        case SkillLine::Infiltration: return Skill::Sneak;
        case SkillLine::Science: return Skill::Science;
        case SkillLine::Engineering: return Skill::Repair;
        case SkillLine::Leadership: return Skill::Speech;
        case SkillLine::Survival: return Skill::Outdoorsman;
        default: return Skill::SmallGuns;
    }
}

void fillRect(Image& img, int x, int y, int w, int h, Rgb c) {
    for (int yy = std::max(0, y); yy < std::min(img.height, y + h); ++yy)
        for (int xx = std::max(0, x); xx < std::min(img.width, x + w); ++xx) {
            uint8_t* p = &img.rgb[size_t(yy * img.width + xx) * 3];
            p[0] = c.r, p[1] = c.g, p[2] = c.b;
        }
}
void shadeRect(Image& img, int x, int y, int w, int h, int keep) {  // darkens to keep/256
    for (int yy = std::max(0, y); yy < std::min(img.height, y + h); ++yy)
        for (int xx = std::max(0, x); xx < std::min(img.width, x + w); ++xx) {
            uint8_t* p = &img.rgb[size_t(yy * img.width + xx) * 3];
            for (int k = 0; k < 3; ++k) p[k] = uint8_t(p[k] * keep / 256);
        }
}
void bar(Image& img, int x, int y, int w, int h, float frac, Rgb c) {
    fillRect(img, x - 1, y - 1, w + 2, h + 2, {20, 20, 20});
    fillRect(img, x, y, int(w * std::clamp(frac, 0.0f, 1.0f)), h, c);
}

const Rgb kQualityColour[] = {{210, 210, 210}, {110, 110, 255}, {255, 255, 100}, {255, 160, 40}, {200, 180, 120}};
const Rgb kEliteColour[] = {{230, 230, 230}, {110, 110, 255}, {200, 180, 120}, {255, 160, 40}, {230, 40, 40}};

// One fight's map and everything that must live as long as its Skirmish.
struct Encounter {
    std::string title;
    FalloutMap map;
    MapContents contents, scene;
    size_t sceneBase = 0;
    int elevation = 0;
    Level level;
    std::unique_ptr<LightMap> light;
    std::unique_ptr<Skirmish> fight;
    int areaLevel = 1;
};

struct Game {
    std::string dir;
    std::unique_ptr<DatArchive> master, critterDat;
    std::unique_ptr<ProtoKinds> kinds;
    std::unique_ptr<MapRenderer> renderer;
    ItemLibrary items;
    CritterLibrary crits;
    AiPacketLibrary packets;
    std::map<int32_t, const CritterProto*> byPid;
    EncounterLibrary encounters;
    std::string mapsTxt;
    std::vector<const EncounterTable*> tables;
    LootTable lootTable;
    TreasurePool treasure;
    Font font;
    bool haveFont = false;
    std::vector<std::array<uint8_t, 256>> finishRemaps;
    std::map<std::string, int> critterArt;  // critters.lst name (6 letters, lower case) -> index

    Build build{};
    Character pc;
    int heroFid = -1;
    int stimpaks = 5;
    int caps = 0;
    std::vector<LootItem> drops;  // every dropped piece of equipment this session (ground items point here)
    std::unique_ptr<Encounter> enc;
    std::mt19937 rng{12345};
    std::deque<std::pair<float, std::string>> messages;  // what happened, newest last
    size_t logSeen = 0;
    int selected = 0;  // ability index into the hero's list
    bool gearOpen = false, paused = false, helpOpen = true;
    int kills = 0, encountersWon = 0;
    ScreenPos cam{};

    void say(const std::string& s) {
        messages.push_back({0.0f, s});
        while (messages.size() > 6) messages.pop_front();
        std::printf("%s\n", s.c_str());
    }

    bool load() {
        master = openEither(dir, "master.dat", "MASTER.DAT");
        critterDat = openEither(dir, "critter.dat", "CRITTER.DAT");
        if (!master || !critterDat) return false;
        kinds = std::make_unique<ProtoKinds>(master.get());
        renderer = std::make_unique<MapRenderer>(master.get(), critterDat.get());
        items.load(*master);
        crits.load(*master);
        packets.load(*master);
        for (const CritterProto& c : crits.critters()) byPid[c.pid] = &c;
        std::vector<uint8_t> b;
        std::string worldmapTxt;
        if (master->read("DATA\\WORLDMAP.TXT", &b)) worldmapTxt.assign(b.begin(), b.end());
        if (master->read("DATA\\MAPS.TXT", &b)) mapsTxt.assign(b.begin(), b.end());
        encounters.parse(worldmapTxt);
        for (const EncounterTable& t : encounters.tables())
            if (!t.maps.empty() && !t.entries.empty()) tables.push_back(&t);
        lootTable.load(items);
        treasure.load(items, &lootTable);
        std::vector<uint8_t> fontBytes;
        haveFont = master->read("FONT1.FON", &fontBytes) && parseFon(fontBytes, &font);
        for (int f = 0; f < int(Finish::Count); ++f) finishRemaps.push_back(finishRemap(Finish(f), renderer->palette()));
        if (critterDat->read("ART\\CRITTERS\\CRITTERS.LST", &b)) {
            const auto names = parseList(b);
            for (size_t i = 0; i < names.size(); ++i) {
                std::string n = names[i].substr(0, std::min<size_t>(6, names[i].size()));
                for (char& ch : n) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                critterArt.emplace(n, int(i));
            }
        }
        return !tables.empty();
    }

    int art(std::initializer_list<const char*> names) const {
        for (const char* n : names) {
            auto it = critterArt.find(n);
            if (it != critterArt.end()) return it->second;
        }
        return -1;
    }

    bool makeHero(int which) {
        build = kBuilds[which];
        Special sp;
        sp[Stat::Strength] = build.str;
        sp[Stat::Perception] = build.per;
        sp[Stat::Endurance] = build.end;
        sp[Stat::Charisma] = build.cha;
        sp[Stat::Intelligence] = build.intl;
        sp[Stat::Agility] = build.agi;
        sp[Stat::Luck] = build.luck;
        std::string why;
        std::vector<Skill> tags{build.weaponSkill, lineSkill(build.main), lineSkill(build.second)};
        std::sort(tags.begin(), tags.end());
        tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
        for (Skill extra : {Skill::Sneak, Skill::Speech, Skill::Lockpick})
            if (tags.size() < 3 && std::find(tags.begin(), tags.end(), extra) == tags.end()) tags.push_back(extra);
        if (!Character::create("Chosen One", sp, {}, tags, &pc, &why)) {
            std::printf("hero: %s\n", why.c_str());
            return false;
        }
        pc.addExperience(experienceForLevel(8));
        pc.raiseSkill(build.weaponSkill, 1000);
        if (const ItemProto* w = items.byName(build.weapon)) {
            pc.give(w->pid);
            pc.wield(w->pid);
            if (w->weapon.ammoPid >= 0) pc.give(w->weapon.ammoPid, 500);
        }
        if (const ItemProto* a = items.byName("Leather Armor")) {
            pc.give(a->pid);
            pc.wear(a->pid);
        }
        heroFid = art({"hmjmps", "hmwarr"});
        return true;
    }

    // The hero as a fighter: the character's own numbers, with the build's two lines raised to show their abilities.
    Critter heroCritter() const {
        Critter c = pc.fighting(items);
        c.name = "Chosen One";
        c.character = true;
        c.controlled = true;
        c.fid = heroFid;
        const int lvl = pc.level();
        c.linePercent[size_t(build.main)] = std::max(c.linePercent[size_t(build.main)], std::min(200, 100 + 10 * lvl));
        c.linePercent[size_t(build.second)] = std::max(c.linePercent[size_t(build.second)], std::min(200, 60 + 10 * lvl));
        c.training[size_t(lineSkill(build.main))] = std::max(c.training[size_t(lineSkill(build.main))], c.linePercent[size_t(build.main)]);
        // The build's two lines are its class: their abilities only (Diablo II's skill trees).
        c.abilities.clear();
        for (const Ability& a : abilityList())
            if ((a.line == build.main || a.line == build.second) && c.linePercent[size_t(a.line)] >= a.unlockPercent)
                c.abilities.push_back(a.id);
        c.maxAp = maxActionPoints(c.special) + 10;
        c.ap = float(c.maxAp);
        c.stimpaks = stimpaks;
        return c;
    }

    std::vector<AbilityId> usable(const Critter& c) const {
        std::vector<AbilityId> out;
        for (AbilityId a : c.abilities)
            if (!ability(a).passive) out.push_back(a);
        return out;
    }

    void refreshHero() {  // after levelling or a change of gear: same place, same share of life
        if (!enc) return;
        Critter& old = enc->fight->critter(0);
        Critter c = heroCritter();
        const float life = old.maxHitPoints > 0 ? float(old.hitPoints) / old.maxHitPoints : 1.0f;
        c.tile = old.tile;
        c.faction = old.faction;
        c.facing = old.facing;
        c.hitPoints = std::max(1, int(c.maxHitPoints * life));
        c.ap = std::min(old.ap, float(c.maxAp));
        c.experienceEarned = old.experienceEarned;
        c.deadEye = old.deadEye, c.counter = old.counter, c.spinUp = old.spinUp, c.braced = old.braced;
        c.rally = old.rally, c.inspire = old.inspire;
        c.meter = old.meter;
        c.stimpaks = old.stimpaks;
        if (!old.alive()) c.hitPoints = 0;
        old = c;
    }

    void newEncounter() {
        auto e = std::make_unique<Encounter>();
        const int heroLevel = pc.level();
        std::vector<uint8_t> b;
        std::vector<int> globals;
        if (master->read("DATA\\VAULT13.GAM", &b))
            for (const auto& [name, value] : parseGameVariables(std::string(b.begin(), b.end()))) globals.push_back(value);
        EncounterContext ectx;
        ectx.playerLevel = heroLevel;
        ectx.global = [globals](int n) { return n >= 0 && n < int(globals.size()) ? globals[size_t(n)] : 0; };
        const EncounterEntry* rolled = nullptr;
        const EncounterTable* t = nullptr;
        for (int tries = 0; tries < 50 && !rolled; ++tries) {
            t = tables[std::uniform_int_distribution<size_t>(0, tables.size() - 1)(rng)];
            // Fights only: an entry with somebody hostile in it.
            const EncounterEntry* r = rollTable(*t, ectx, rng);
            if (r && (r->ambush || r->fighting)) rolled = r;
        }
        if (!rolled) return;
        std::string mapName = mapFileFor(mapsTxt, t->maps[std::uniform_int_distribution<size_t>(0, t->maps.size() - 1)(rng)]);
        for (char& ch : mapName) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        mapName += ".MAP";
        if (!master->read("MAPS\\" + mapName, &b) || !parseMapTiles(b, &e->map) || !parseMapContents(b, e->map, *kinds, &e->contents)) {
            say("couldn't read " + mapName);
            return;
        }
        e->elevation = e->map.entranceElevation;
        e->level = buildLevel(e->map, e->contents);
        e->areaLevel = encounters.areaLevel(*t, [&](int pid) {
            auto it = byPid.find(pid);
            return it == byPid.end() ? 1 : std::max(1, monsterLevel(it->second->experience));
        });
        // The prototype keeps the fights near the hero's level (Diablo II's areas, one after another).
        e->areaLevel = std::max(1, heroLevel + std::uniform_int_distribution<int>(-1, 2)(rng));
        Factions f = Factions::canaveralDefaults();
        e->fight = std::make_unique<Skirmish>(e->level.elevations[size_t(e->elevation)], f, rng());
        Skirmish& s = *e->fight;
        s.setBarks(&packets);
        s.factions().setStance(f.find("Player"), f.find("Settlers"), Stance::Friendly);
        HexGrid g;
        const LevelElevation& le = e->level.elevations[size_t(e->elevation)];
        auto open = [&](int tile) { return tile >= 0 && !(le.block[size_t(tile)] & kBlockMove); };
        // The hero on the entrance or the nearest open hex.
        Critter hero = heroCritter();
        hero.faction = f.find("Player");
        {
            std::vector<int> q{e->map.entranceTile};
            std::vector<char> seen(size_t(g.tileCount()), 0);
            seen[size_t(e->map.entranceTile)] = 1;
            for (size_t k = 0; k < q.size() && hero.tile < 0; ++k) {
                if (open(q[k])) hero.tile = q[k];
                for (int d = 0; d < kHexDirCount; ++d) {
                    const HexPos p = g.neighbor(g.posOf(q[k]), static_cast<HexDir>(d));
                    if (g.contains(p) && !seen[size_t(g.tileOf(p))]) seen[size_t(g.tileOf(p))] = 1, q.push_back(g.tileOf(p));
                }
            }
        }
        s.add(hero);
        std::mt19937 monsterRng(rng());
        std::vector<int> taken{hero.tile};
        int foes = 0;
        for (size_t partIndex = 0; partIndex < rolled->parts.size(); ++partIndex) {
            const EncounterPart& part = rolled->parts[partIndex];
            const EncounterGroup* grp = encounters.group(part.group);
            if (!grp) continue;
            const int n = std::uniform_int_distribution<int>(part.minCount, std::max(part.minCount, part.maxCount))(rng);
            const auto who = encounters.roll(*grp, n, rng, [&](const std::string& c) { return conditionHolds(c, ectx, rng); });
            std::vector<SpawnedCritter> living;
            for (const SpawnedCritter& sc : who)
                if ((uint32_t(sc.pid) >> 24) == 1 && !sc.dead) living.push_back(sc);
            const int distance = grp->distance > 0 ? grp->distance : 8;
            auto freeHex = [&](int tile) { return open(tile) && std::find(taken.begin(), taken.end(), tile) == taken.end(); };
            const auto tiles = placeGroup(*grp, int(living.size()), hero.tile, distance, freeHex, rng);
            const int eliteRoll = std::uniform_int_distribution<int>(1, 100)(rng);
            const EliteRank packRank = eliteRoll <= 12 ? EliteRank::Unique : eliteRoll <= 30 ? EliteRank::Champion
                                       : eliteRoll <= 36 ? EliteRank::Legendary : EliteRank::Normal;
            const int packSize = packRank == EliteRank::Champion ? std::min<int>(3, int(living.size())) : 1;
            const auto packMods = rollEliteMods(packRank == EliteRank::Unique ? 3 : 1, true, rng);
            int elitesMade = 0;
            std::string bossName;
            for (size_t k = 0; k < tiles.size() && k < living.size(); ++k) {
                auto it = byPid.find(living[k].pid);
                if (it == byPid.end() || it->second->killType == 2) continue;  // children never fight
                MapObject carried;
                for (const auto& [pid, count] : living[k].items) {
                    MapObject::Held h;
                    h.quantity = count;
                    h.object.pid = pid;
                    carried.inventory.push_back(h);
                }
                const int heldArt = carriedWeaponAnimation(carried, items);
                Critter c = makeMonster(*it->second, monsterClassFor(*it->second, heldArt), monsterRng, e->areaLevel);
                if (heldArt >= 5 && c.weaponArt) c.weaponArt = c.weapon.animationCode = heldArt;
                if (!renderer->objectArt(c.fid)) continue;
                c.tile = tiles[k];
                taken.push_back(c.tile);
                c.facing = g.direction(g.posOf(c.tile), g.posOf(hero.tile));
                const bool person = it->second->bodyType == 0;
                // Everyone in a fight comes for the player here (the prototype's arena).
                c.faction = person ? f.find("Raiders") : f.find("Wildlife");
                if (const FalloutAiPacket* fp = packets.byNumber(it->second->aiPacket)) c.packet = toAiPacket(*fp, c.maxHitPoints);
                c.falloutPacket = it->second->aiPacket;
                c.packet.callsForHelp = person;
                c.packet.usesGrenades = c.packet.usesChems = false;
                c.packet.stimpakAtHealthPercent = 0;
                c.packet.preferredRange = c.weapon.ranged ? std::min(c.weapon.range, 8) : 1;
                if (const SuperUnique* su = superUniqueFor(it->second->name)) {
                    makeSuperUnique(c, *su, rng);
                } else if (packRank != EliteRank::Normal && elitesMade < packSize) {
                    std::vector<EliteMod> mods = packMods;
                    if (!c.weapon.ranged) mods.erase(std::remove(mods.begin(), mods.end(), EliteMod::MultipleShots), mods.end());
                    makeElite(c, packRank, mods, rng);
                    ++elitesMade;
                    if (packRank == EliteRank::Unique) bossName = c.name;
                } else if (packRank == EliteRank::Unique && !bossName.empty()) {
                    makeMinion(c, bossName, packMods, rng);
                }
                s.add(c);
                ++foes;
            }
        }
        if (foes == 0) {  // nobody to fight here: roll again
            enc.reset();
            newEncounter();
            return;
        }
        // Everyone already knows the hero is there: it's a fight.
        for (size_t k = 0; k < s.critters().size(); ++k) s.critter(int(k)).meter.alarm(hero.tile);
        e->light = std::make_unique<LightMap>(computeLights(e->contents, e->elevation, &le, kLightMax));
        s.setLight(e->light.get());
        e->scene = e->contents;
        auto& objs = e->scene.objects[size_t(e->elevation)];
        objs.erase(std::remove_if(objs.begin(), objs.end(), [](const MapObject& o) { return pidType(o.pid) == ObjType::Critter; }),
                   objs.end());
        e->sceneBase = objs.size();
        e->title = t->name + ", " + mapName.substr(0, mapName.size() - 4) + ", area level " + std::to_string(e->areaLevel);
        s.setOnDeath([this](Skirmish& sk, const Critter& dead, int killer) {
            if (dead.character || killer < 0) return;
            if (killer == 0 || sk.critters()[size_t(killer)].character) ++kills;
            const int mf = magicFindFromLuck(sk.critters()[0].special[Stat::Luck]);
            for (const TreasureDrop& d : treasure.roll(dead.level, EliteRank(dead.elite), mf, rng,
                                                      negotiateCapsPercent(sk.critters()[0].linePercent[size_t(SkillLine::Leadership)]))) {
                if (d.equipment) {
                    drops.push_back(d.item);
                    sk.ground().push_back({dead.tile, d.pid, 1, int(drops.size()) - 1});
                } else {
                    sk.ground().push_back({dead.tile, d.pid, d.count});
                }
            }
        });
        cam = g.centerOnScreen(g.posOf(hero.tile));
        enc = std::move(e);
        logSeen = 0;
        say("Encounter: " + enc->title + ". " + std::to_string(foes) + " hostile.");
    }

    // Picks up what lies next to the hero: caps and stimpaks counted, equipment into the pack.
    void gather() {
        Skirmish& s = *enc->fight;
        if (!s.critters()[0].fighting()) return;
        for (const GroundItem& gi : s.pickUp(0)) {
            if (gi.loot >= 0) {
                const LootItem& it = drops[size_t(gi.loot)];
                pc.take(it);
                say(std::string("Picked up ") + it.name + " (" + qualityName(it.quality) + ")");
                continue;
            }
            const ItemProto* p = items.byPid(gi.pid);
            const std::string name = p ? p->name : "?";
            if (gi.pid == treasure.capsPid()) caps += gi.count;
            else if (name == "Stimpak" || name == "Super Stimpak" || name == "Healing Powder") s.critter(0).stimpaks += gi.count;
            say("Picked up " + std::to_string(gi.count) + " " + name);
        }
        stimpaks = s.critters()[0].stimpaks;
    }

    // The critter drawn under the mouse (screen pixel in the view), -1 none.
    int critterAt(int mx, int my) const {
        if (!enc) return -1;
        HexGrid g;
        const int wx = cam.x - kW / 2 + mx, wy = cam.y - kViewH / 2 + my;
        int best = -1, bestD = 1 << 30;
        const auto& cs = enc->fight->critters();
        for (size_t k = 1; k < cs.size(); ++k) {
            const Critter& c = cs[k];
            if (c.escaped() || !c.alive() || c.fid < 0) continue;
            const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
            const int dx = wx - p.x, dy = wy - (p.y - 25);
            if (std::abs(dx) > 22 || dy < -40 || dy > 30) continue;
            const int d = dx * dx + dy * dy;
            if (d < bestD) bestD = d, best = int(k);
        }
        return best;
    }
    int hexAt(int mx, int my) const {
        HexGrid g;
        const HexPos p = g.fromScreen({cam.x - kW / 2 + mx, cam.y - kViewH / 2 + my});
        return g.contains(p) ? g.tileOf(p) : -1;
    }

    void drawWorld(Image& frame, int hover) {
        Skirmish& s = *enc->fight;
        HexGrid g;
        const Critter& me = s.critters()[0];
        const ScreenPos hp = g.centerOnScreen(g.posOf(me.tile));
        cam.x += (hp.x - cam.x) / 4;
        cam.y += (hp.y - cam.y) / 4;
        auto& objs = enc->scene.objects[size_t(enc->elevation)];
        objs.resize(enc->sceneBase);
        for (const GroundItem& gi : s.ground()) {
            const ItemProto* p = items.byPid(gi.pid);
            if (!p || p->fid < 0) continue;
            MapObject o;
            o.tile = gi.tile;
            o.pid = gi.pid;
            o.fid = p->fid;
            if (gi.loot >= 0 && size_t(gi.loot) < drops.size()) {
                Finish f = finishFor(drops[size_t(gi.loot)]);
                if (const Frm* a = renderer->objectArt(p->fid); a && !a->directions[0].empty())
                    f = visibleFinish(f, a->directions[0][0], renderer->palette());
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
            if (anim == 16 && c.weaponArt > 0 && c.weaponArt < 5) anim = 41;
            const int fid = c.fid & 0xFFF;
            o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | (uint32_t(anim == 41 ? c.weaponArt : weapon) << 12) | uint32_t(fid));
            if (!renderer->objectArt(o.fid)) o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | uint32_t(fid));
            if (const Frm* a = renderer->objectArt(o.fid)) {
                const int count = int(a->directions[size_t(o.rotation)].size());
                const int fps = a->fps > 0 ? a->fps : 10;
                int fr = int(c.animationTime * fps);
                fr = c.animation == 1 ? fr % std::max(1, count) : std::min(fr, count - 1);
                o.frame = fr;
            }
            if (c.stepLeft > 0 && c.fromTile >= 0 && c.secondsPerHex > 0) {
                const ScreenPos a = g.centerOnScreen(g.posOf(c.fromTile)), bb = g.centerOnScreen(g.posOf(c.tile));
                const float k = c.stepLeft / c.secondsPerHex;
                o.x = int((a.x - bb.x) * k);
                o.y = int((a.y - bb.y) * k);
            }
            objs.push_back(o);
        }
        RenderOptions opt;
        opt.hiddenRoofs = hiddenRoofs(enc->map, enc->elevation, me.tile);
        opt.eggTile = me.tile;
        opt.seeThroughRadius = 60;
        opt.protos = kinds.get();
        opt.view = {cam.x - kW / 2, cam.y - kViewH / 2, kW, kViewH};
        opt.light = enc->light.get();
        const Image img = renderer->render(enc->map, enc->scene, enc->elevation, opt);
        for (int y = 0; y < std::min(kViewH, img.height); ++y)
            std::copy_n(&img.rgb[size_t(y * img.width) * 3], size_t(std::min(kW, img.width)) * 3, &frame.rgb[size_t(y * kW) * 3]);
        if (!haveFont) return;
        frame.origin = img.origin;
        // Names over elites and the critter under the mouse, with a life bar; drops' names in their quality's colour.
        struct Box { int x, y, w, h; };
        std::vector<Box> placed;
        auto stack = [&](int x, int& y, int w, int h) {
            for (bool moved = true; moved;) {
                moved = false;
                for (const Box& b : placed)
                    if (x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h) y = b.y - h, moved = true;
            }
            placed.push_back({x, y, w, h});
        };
        for (size_t k = 1; k < s.critters().size(); ++k) {
            const Critter& c = s.critters()[k];
            if (!c.alive() || c.escaped() || (!c.elite && int(k) != hover && c.summoner < 0)) continue;
            const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
            std::string label = c.elite == 3 ? "* " + c.name + " *" : c.name;
            if (c.persuadedSeconds > 0) label += " (persuaded)";
            const int x = p.x - img.origin.x;
            int y = p.y - img.origin.y - 78;
            const int w = font.textWidth(label);
            stack(x - w / 2, y, w, font.height + 8);
            const Rgb col = c.summoner >= 0 || c.persuadedSeconds > 0 ? Rgb{120, 230, 120} : kEliteColour[std::clamp(c.elite, 0, 4)];
            if (y < 0 || y > kViewH - 20) continue;
            font.draw(frame, x - w / 2, y, label, col);
            if (int(k) == hover || c.elite) bar(frame, x - 20, y + font.height + 3, 40, 3, float(c.hitPoints) / std::max(1, c.maxHitPoints), {200, 30, 30});
        }
        for (const GroundItem& gi : s.ground()) {
            std::string name;
            Rgb col{210, 210, 210};
            if (gi.loot >= 0) {
                name = drops[size_t(gi.loot)].name;
                col = kQualityColour[int(drops[size_t(gi.loot)].quality)];
            } else if (const ItemProto* p = items.byPid(gi.pid)) {
                name = (gi.count > 1 ? std::to_string(gi.count) + " " : "") + p->name;
                if (gi.pid == treasure.capsPid()) col = {230, 200, 60};
            }
            if (name.empty()) continue;
            const ScreenPos c = g.centerOnScreen(g.posOf(gi.tile));
            const int w = font.textWidth(name), h = font.height + 3;
            const int x = c.x - img.origin.x - w / 2;
            int y = c.y - img.origin.y - 20;
            stack(x, y, w, h);
            if (x >= 0 && y >= 0 && x + w < kW && y < kViewH) font.draw(frame, x, y, name, col);
        }
    }

    void drawHud(Image& frame) {
        fillRect(frame, 0, kViewH, kW, kH - kViewH, {28, 26, 20});
        fillRect(frame, 0, kViewH, kW, 1, {90, 80, 50});
        if (!haveFont) return;
        const Critter& me = enc->fight->critters()[0];
        // Life and Action Points, Diablo's globes as bars.
        font.draw(frame, 8, kViewH + 6, "HP " + std::to_string(std::max(0, me.hitPoints)) + "/" + std::to_string(me.maxHitPoints), {230, 90, 90});
        bar(frame, 8, kViewH + 20, 110, 8, float(me.hitPoints) / std::max(1, me.maxHitPoints), {190, 30, 30});
        font.draw(frame, 8, kViewH + 34, "AP " + std::to_string(int(me.ap)) + "/" + std::to_string(me.maxAp), {100, 150, 255});
        bar(frame, 8, kViewH + 48, 110, 8, me.ap / std::max(1, me.maxAp), {40, 80, 220});
        font.draw(frame, 8, kViewH + 62, "Lv" + std::to_string(pc.level()) + " Stim " + std::to_string(me.stimpaks) + " $" + std::to_string(caps),
                  {220, 220, 180});
        // The abilities, the chosen one lit.
        const auto list = usable(me);
        const size_t first = size_t(selected / 8) * 8;
        for (size_t k = first; k < list.size() && k < first + 8; ++k) {
            const Ability& a = ability(list[k]);
            const bool on = (list[k] == AbilityId::DeadEye && me.deadEye) || (list[k] == AbilityId::Counter && me.counter) ||
                            (list[k] == AbilityId::SpinUp && me.spinUp) || (list[k] == AbilityId::Brace && me.braced) ||
                            (list[k] == AbilityId::Rally && me.rally) || (list[k] == AbilityId::Inspire && me.inspire);
            const Rgb col = int(k) == selected % std::max<int>(1, int(list.size())) ? Rgb{255, 230, 120}
                            : me.ap < a.apCost ? Rgb{110, 110, 110} : on ? Rgb{120, 230, 120} : Rgb{200, 200, 200};
            const int slot = int(k - first), row = slot % 4, colx = 150 + (slot / 4) * 245;
            if (int(k) == selected) fillRect(frame, colx - 3, kViewH + 5 + row * 18, 240, 16, {70, 60, 30});
            std::string label = std::to_string(slot + 1) + " " + a.name + "  " + std::to_string(a.apCost) + " AP";
            if (a.toggle) label += on ? " [on]" : " [off]";
            font.draw(frame, colx, kViewH + 8 + row * 18, label, col);
        }
        if (list.size() > 8) font.draw(frame, 560, kViewH + 66, first ? "Tab: back" : "Tab: more", {150, 150, 150});
        // The last few things that happened, over the bottom of the view.
        int y = kViewH - 4 - 13 * int(std::min<size_t>(4, messages.size()));
        for (size_t k = messages.size() > 4 ? messages.size() - 4 : 0; k < messages.size(); ++k, y += 13)
            font.draw(frame, 8, y, messages[k].second.substr(0, 100), {220, 220, 170});
    }

    void drawGear(Image& frame, int mx, int my, int* clicked, bool click) {
        shadeRect(frame, 40, 30, kW - 80, kViewH - 60, 60);
        if (!haveFont) return;
        font.draw(frame, 56, 40, "Gear (click to wield or wear; I closes)", {255, 230, 120});
        const auto& gear = pc.gear();
        int y = 60;
        for (size_t k = 0; k < gear.size() && y < kViewH - 50; ++k) {
            const LootItem& it = gear[k];
            const bool worn = int(k) == pc.wieldedGear() || it.armor;
            std::string line = it.name + " (" + it.base + ")";
            const bool over = my >= y && my < y + 13 && mx >= 56 && mx < kW - 56;
            if (over) fillRect(frame, 52, y - 1, kW - 104, 13, {60, 50, 30});
            font.draw(frame, 56, y, line.substr(0, 70), kQualityColour[int(it.quality)]);
            (void)worn;
            if (over && click) *clicked = int(k);
            y += 13;
            if (over) {
                for (const std::string& d : it.describe()) {
                    font.draw(frame, 76, y, d.substr(0, 70), {110, 110, 255});
                    y += 12;
                }
            }
        }
        if (gear.empty()) font.draw(frame, 56, 60, "Nothing yet: kill things.", {200, 200, 200});
    }

    void drawHelp(Image& frame) {
        shadeRect(frame, 60, 50, kW - 120, 290, 50);
        if (!haveFont) return;
        const char* lines[] = {
            "FALLOUT CANAVERAL - playable prototype",
            "",
            "Left click: walk, or attack the one under the cursor",
            "Right click: use the chosen ability (on the one under the cursor)",
            "1-8 / F1-F8 / mouse wheel: choose an ability   Tab: next page",
            "Q: stimpak   I: gear   Space: pause   N: next encounter",
            "H: this help   Esc: quit",
            "",
            "Walk over drops to pick them up. Elites: blue champions,",
            "gold unique bosses, orange legendary. Kill everything,",
            "then N for the next fight. Dead? N starts again.",
            "",
            "Click or press H to start."};
        int y = 62;
        for (const char* l : lines) {
            font.draw(frame, 76, y, l, y == 62 ? Rgb{255, 230, 120} : Rgb{220, 220, 200});
            y += 19;
        }
    }
};

}  // namespace

int main(int argc, char** argv) {
    Game game;
    std::vector<std::string> tries;
    if (argc > 1) tries.push_back(argv[1]);
    if (char* base = SDL_GetBasePath()) {
        tries.push_back(base);
        SDL_free(base);
    }
    tries.push_back(".");
    tries.push_back("C:/Program Files (x86)/Steam/steamapps/common/Fallout 2");
    tries.push_back("C:/GOG Games/Fallout 2");
    for (const std::string& d : tries) {
        game.dir = d;
        if (game.load()) break;
        game.master.reset();
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return 1;
    if (!game.master) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Fallout Canaveral",
                                 "Fallout 2 wasn't found. Run it with the Fallout 2 folder as its argument, or put it in the "
                                 "Fallout 2 folder (the one with master.dat and critter.dat).", nullptr);
        return 1;
    }
    // The build: a small chooser in the window before the first fight.
    SDL_Window* win = SDL_CreateWindow("Fallout Canaveral (prototype)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kW * 2, kH * 2,
                                       SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_RenderSetLogicalSize(ren, kW, kH);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, kW, kH);
    Image frame;
    frame.width = kW, frame.height = kH;
    frame.rgb.assign(size_t(kW * kH * 3), 0);
    auto present = [&]() {
        SDL_UpdateTexture(tex, nullptr, frame.rgb.data(), kW * 3);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
    };
    // Testing: CANAVERAL_AUTO=<build 1-6> picks the build, plays itself (attacks the nearest foe, uses abilities, rolls
    // the next encounter when clear) and, with CANAVERAL_SHOTS=<folder>, saves a frame every two seconds for a minute.
    const char* autoEnv = std::getenv("CANAVERAL_AUTO");
    const char* shots = std::getenv("CANAVERAL_SHOTS");
    int chosen = autoEnv ? std::clamp(std::atoi(autoEnv) - 1, 0, 5) : -1;
    float autoClock = 0, nextShot = 1.0f;
    int shotCount = 0;
    while (chosen < 0) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) return 0;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym >= SDLK_1 && ev.key.keysym.sym <= SDLK_6) chosen = ev.key.keysym.sym - SDLK_1;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return 0;
            if (ev.type == SDL_MOUSEBUTTONDOWN) {
                const int row = (ev.button.y - 120) / 30;
                if (row >= 0 && row < 6) chosen = row;
            }
        }
        fillRect(frame, 0, 0, kW, kH, {16, 14, 10});
        if (game.haveFont) {
            game.font.draw(frame, 200, 50, "FALLOUT CANAVERAL", {255, 230, 120});
            game.font.draw(frame, 200, 70, "Choose who you are (1-6):", {220, 220, 200});
            for (int k = 0; k < 6; ++k)
                game.font.draw(frame, 140, 124 + k * 30, std::to_string(k + 1) + ". " + kBuilds[k].title + " - " + kBuilds[k].weapon,
                               {200, 200, 200});
        }
        present();
        SDL_Delay(16);
    }
    if (!game.makeHero(chosen)) return 1;
    game.newEncounter();
    if (!game.enc) return 1;
    Uint64 last = SDL_GetPerformanceCounter();
    float acc = 0;
    int mx = 0, my = 0, page = 0;
    bool running = true;
    while (running) {
        bool leftClick = false, rightClick = false, leftHeld = false;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT: running = false; break;
                case SDL_MOUSEMOTION: mx = ev.motion.x, my = ev.motion.y; break;
                case SDL_MOUSEBUTTONDOWN:
                    mx = ev.button.x, my = ev.button.y;
                    if (ev.button.button == SDL_BUTTON_LEFT) leftClick = true;
                    if (ev.button.button == SDL_BUTTON_RIGHT) rightClick = true;
                    break;
                case SDL_MOUSEWHEEL: game.selected += ev.wheel.y > 0 ? -1 : 1; break;
                case SDL_KEYDOWN: {
                    const SDL_Keycode k = ev.key.keysym.sym;
                    if (k == SDLK_ESCAPE) {
                        if (game.gearOpen || game.helpOpen) game.gearOpen = game.helpOpen = false;
                        else running = false;
                    }
                    if (k >= SDLK_1 && k <= SDLK_8) game.selected = page * 8 + int(k - SDLK_1);
                    if (k >= SDLK_F1 && k <= SDLK_F8) game.selected = page * 8 + int(k - SDLK_F1);
                    if (k == SDLK_TAB) page ^= 1, game.selected = page * 8;
                    if (k == SDLK_q && !game.enc->fight->quaff(0)) game.say("No stimpaks left.");
                    if (k == SDLK_i) game.gearOpen = !game.gearOpen;
                    if (k == SDLK_h) game.helpOpen = !game.helpOpen;
                    if (k == SDLK_SPACE) game.paused = !game.paused;
                    if (k == SDLK_n) {
                        if (!game.enc->fight->critters()[0].alive()) {
                            game.say("You get back up, patched together. -" + std::to_string(game.caps / 4) + " caps.");
                            game.caps -= game.caps / 4;
                        }
                        game.stimpaks = std::max(game.stimpaks, game.enc->fight->critters()[0].stimpaks);
                        game.newEncounter();
                    }
                    break;
                }
                default: break;
            }
        }
        leftHeld = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        (void)leftHeld;
        Skirmish& s = *game.enc->fight;
        Critter& me = s.critter(0);
        const auto list = game.usable(me);
        if (!list.empty()) {
            game.selected = (game.selected % int(list.size()) + int(list.size())) % int(list.size());
            page = game.selected / 8;
        }
        const int hover = my < kViewH && !game.gearOpen ? game.critterAt(mx, my) : -1;
        if (game.helpOpen && (leftClick || rightClick)) {
            game.helpOpen = false;
            leftClick = rightClick = false;
        }
        if (autoEnv) {
            game.helpOpen = false;
            autoClock += 0.016f;
            if (me.fighting() && me.hitPoints * 5 < me.maxHitPoints * 2) s.quaff(0);
            if (me.fighting() && me.orderAttack < 0 && me.orderAbility == AbilityId::Count) {
                HexGrid g;
                int best = -1, bestD = 1 << 30;
                for (size_t k = 1; k < s.critters().size(); ++k) {
                    const Critter& c = s.critters()[k];
                    if (!c.fighting() || !s.factions().hostile(me.faction, c.faction)) continue;
                    const int d = g.distance(g.posOf(c.tile), g.posOf(me.tile));
                    if (d < bestD) bestD = d, best = int(k);
                }
                if (best >= 0) {
                    me.orderAttack = best;
                    if (!list.empty() && std::uniform_int_distribution<int>(0, 2)(game.rng) == 0) {
                        me.orderAbility = list[std::uniform_int_distribution<size_t>(0, list.size() - 1)(game.rng)];
                        me.orderTarget = best;
                    }
                } else if (!s.ground().empty()) {
                    me.orderMove = s.ground().front().tile;
                } else if (autoClock > 3) {
                    autoClock = 0;
                    game.newEncounter();
                    continue;
                }
            }
            if (!me.alive() && autoClock > 3) {
                autoClock = 0;
                game.newEncounter();
                continue;
            }
        }
        int gearClick = -1;
        if (!game.gearOpen && my < kViewH && me.fighting()) {
            if (leftClick) {
                if (hover >= 0 && s.factions().hostile(me.faction, s.critters()[size_t(hover)].faction)) {
                    me.orderAttack = hover, me.orderMove = -1;
                } else {
                    me.orderAttack = -1;
                    me.orderMove = game.hexAt(mx, my);
                }
            }
            if (rightClick && !list.empty()) {
                const AbilityId id = list[size_t(game.selected)];
                me.orderAbility = id;
                me.orderTarget = hover >= 0 ? hover : (me.orderAttack >= 0 ? me.orderAttack : me.target);
                if (me.orderTarget >= 0 && !s.critters()[size_t(me.orderTarget)].alive() && id != AbilityId::Revive) me.orderTarget = -1;
                // Nobody under the cursor for a strike: the nearest foe.
                if (me.orderTarget < 0 && s.abilityReach(0, id) > 0) {
                    HexGrid g;
                    int bestD = 1 << 30;
                    for (size_t k = 1; k < s.critters().size(); ++k) {
                        const Critter& c = s.critters()[k];
                        if (!c.fighting() || !s.factions().hostile(me.faction, c.faction)) continue;
                        const int d = g.distance(g.posOf(c.tile), g.posOf(me.tile));
                        if (d < bestD) bestD = d, me.orderTarget = int(k);
                    }
                }
                if (me.orderTarget < 0 && s.abilityReach(0, id) > 0) me.orderAbility = AbilityId::Count;
            }
        }
        // The simulation in real time, 25 ticks a second.
        const Uint64 now = SDL_GetPerformanceCounter();
        const float dt = std::min(0.25f, float(now - last) / float(SDL_GetPerformanceFrequency()));
        last = now;
        if (!game.paused && !game.helpOpen && !game.gearOpen) acc += dt;
        while (acc >= Skirmish::kTick) {
            acc -= Skirmish::kTick;
            s.step();
            if (s.critters()[0].fighting() && s.critters()[0].stepLeft <= 0) game.gather();
        }
        // Engineering's robots get Fallout 2's robot art.
        for (size_t k = 1; k < s.critters().size(); ++k) {
            Critter& c = s.critter(int(k));
            if (c.summoner < 0 || c.fid >= 0) continue;
            switch (c.summonKind) {
                case AbilityId::DeployTurret: c.fid = game.art({"magunn", "magun2", "mafeye"}); break;
                case AbilityId::Eyebot: c.fid = game.art({"mafeye"}); break;
                case AbilityId::MisterHandy: c.fid = game.art({"mahand"}); break;
                case AbilityId::Protectron: c.fid = game.art({"marobo", "mahand"}); break;
                case AbilityId::Assaultron: c.fid = game.art({"marobe", "marobt", "mahand"}); break;
                default: c.fid = game.art({"marobt", "marobe", "mahand"}); break;
            }
        }
        // News from the fight: what the hero does and what happens to him and his foes.
        const auto& log = s.log();
        for (; game.logSeen < log.size(); ++game.logSeen) {
            const std::string& t = log[game.logSeen].text;
            if (t.find(" misses ") != std::string::npos || t.find(" hits ") != std::string::npos) continue;
            if (t.compare(0, 2, "  ") == 0 && t.find("Chosen One") == std::string::npos && t.find("drops") == std::string::npos &&
                t.find("builds") == std::string::npos && t.find("gets back up") == std::string::npos && t.find("can't") == std::string::npos)
                continue;
            game.messages.push_back({0, t[0] == ' ' ? t.substr(2) : t});
            while (game.messages.size() > 6) game.messages.pop_front();
        }
        // Experience: the hero's kills feed the character; a new level makes him stronger at once.
        {
            Critter& h = s.critter(0);
            if (h.experienceEarned > 0) {
                const int before = game.pc.level();
                game.pc.addExperience(h.experienceEarned);
                h.experienceEarned = 0;
                if (game.pc.level() > before) {
                    game.say("Level " + std::to_string(game.pc.level()) + "!");
                    game.refreshHero();
                    s.critter(0).hitPoints = s.critter(0).maxHitPoints;
                }
            }
        }
        if (s.sidesStanding() <= 1 && s.critters()[0].alive() && game.encountersWon >= 0) {
            static const Encounter* announced = nullptr;
            if (announced != game.enc.get()) {
                announced = game.enc.get();
                ++game.encountersWon;
                game.say("The area is clear. Gather the drops, then N for the next encounter.");
            }
        }
        // Drawing.
        game.drawWorld(frame, hover);
        game.drawHud(frame);
        if (game.gearOpen) {
            game.drawGear(frame, mx, my, &gearClick, leftClick);
            if (gearClick >= 0) {
                const LootItem& it = game.pc.gear()[size_t(gearClick)];
                const bool ok = (it.slot & kWeapon) ? game.pc.wieldGear(gearClick) : game.pc.wearGear(gearClick);
                game.say(std::string(ok ? "Now using " : "Can't use ") + it.name);
                if (ok) game.refreshHero();
            }
        }
        if (game.helpOpen) game.drawHelp(frame);
        if (!s.critters()[0].alive() && game.haveFont) {
            shadeRect(frame, 0, 0, kW, kViewH, 110);
            game.font.draw(frame, 230, 180, "You have died. N to get back up.", {230, 60, 60});
        }
        if (game.paused && game.haveFont) game.font.draw(frame, 290, 10, "PAUSED", {255, 230, 120});
        present();
        if (shots) {
            static Uint64 start = SDL_GetTicks64();
            const float t = (SDL_GetTicks64() - start) / 1000.0f;
            if (t >= nextShot) {
                nextShot += 2.0f;
                char name[512];
                std::snprintf(name, sizeof name, "%s/shot%03d.ppm", shots, shotCount++);
                writePpm(frame, name);
            }
            if (t > 60) running = false;
        }
    }
    SDL_Quit();
    return 0;
}
