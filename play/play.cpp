// Fallout Canaveral: the playable prototype. A window (SDL2) on the fight simulation (skirmish.h) and the Fallout 2
// map renderer (maprender.h), driven by the mouse and keyboard the Diablo way: left click walks or attacks, right
// click uses the chosen ability, 1-8 (or F1-F8) choose it, Q quaffs a stimpak, I opens the gear, N rolls the next
// encounter. Everything is read from the player's own Fallout 2 install; nothing of the game ships with it.
// Usage: canaveral_play [Fallout 2 folder]   (default: the folder it runs in, then Steam's usual place)
#include <SDL.h>

#include <algorithm>
#include <cmath>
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
#include "d2ui.h"
#include "sound.h"

using namespace canaveral;

namespace {

constexpr int kW = 800, kH = 600, kViewH = 600;  // Diablo II's 800 x 600; the world fills it, the panels lie over it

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
    {"Scientist (Energy Weapons, Science)", "Laser Rifle", Skill::EnergyWeapons, SkillLine::EnergyWeapons, SkillLine::Science, 4, 7, 5, 4, 10, 6, 4},
    {"Heavy (Heavy Weapons, Engineering)", "Minigun", Skill::BigGuns, SkillLine::HeavyWeapons, SkillLine::Engineering, 9, 6, 8, 3, 5, 5, 4},
    {"Demolitionist (Demolitions, Guns)", "Desert Eagle .44", Skill::SmallGuns, SkillLine::Demolitions, SkillLine::Guns, 6, 7, 6, 4, 6, 7, 4},
    {"Infiltrator (Infiltration, Melee)", "Combat Knife", Skill::Melee, SkillLine::Infiltration, SkillLine::Melee, 6, 7, 5, 4, 5, 9, 4},
    {"Ranger (Survival, Guns)", "Hunting Rifle", Skill::SmallGuns, SkillLine::Survival, SkillLine::Guns, 6, 8, 6, 3, 5, 7, 5},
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
    std::vector<char> explored;  // hexes the hero has come near (Diablo II's automap shows only those)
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
    std::vector<std::string> critterNames;  // by index, upper case
    std::map<int, bool> runArt;             // whether a critter's art has Fallout's run (AT)
    bool hasRun(int fid) {
        const int index = fid & 0xFFF;
        auto it = runArt.find(index);
        if (it != runArt.end()) return it->second;
        std::vector<uint8_t> b;
        const bool yes = index < int(critterNames.size()) && critterDat->read("ART\\CRITTERS\\" + critterNames[size_t(index)] + "AT.FRM", &b);
        runArt[index] = yes;
        return yes;
    }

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
    bool gearOpen = false, paused = false, helpOpen = true, charOpen = false, skillsOpen = false;
    bool menuOpen = false, logOpen = false, automap = false;  // Tab: Diablo II's automap overlay  // Diablo II's Esc game menu, and its message log (M)
    bool showItems = false;                  // Alt held: every drop's name, as Diablo II
    std::array<AbilityId, 8> hotkeys{};      // F1-F8, assigned by hovering an ability in the skill choice
    std::vector<std::pair<float, std::string>> history;  // every message, for the message log
    D2Ui ui;
    bool runToggle = true;
    std::vector<std::string> invenList;          // ART\INVEN\INVEN.LST
    std::map<int, std::unique_ptr<Frm>> invArt;  // inventory art by its list index
    struct Label { int x, y, w, h, tile; int32_t pid; int loot; };
    std::vector<Label> labels;                   // drops' names on screen, clickable
    Uint32 now = 0;
    int kills = 0, encountersWon = 0;
    ScreenPos cam{};
    int mouseX = 0, mouseY = 0, skillHover = -1;
    float subTick = 0;  // seconds since the last simulation tick, to draw walkers smoothly between ticks

    void say(const std::string& s) {
        messages.push_back({float(SDL_GetTicks()) / 1000.0f, s});
        history.push_back(messages.back());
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
                std::string up = n;
                for (char& ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                critterNames.push_back(up);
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

    int buildIndex = 0;
    bool makeHero(int which) {
        buildIndex = which;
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
        c.running = runToggle;  // Diablo II's run (R toggles)
        c.maxStamina = c.stamina = 40.0f + 8.0f * c.special[Stat::Endurance];  // Diablo II's stamina, from Endurance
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
        c.stamina = std::min(c.maxStamina, old.stamina), c.exhausted = old.exhausted, c.travelled = old.travelled;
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
        s.setOnAttack([this](const Critter& a, const Critter& t, bool hit) { attackSound(a, t, hit); });
        s.setOnDeath([this](Skirmish& sk, const Critter& dead, int killer) {
            deathSound(dead);
            if (dead.character || killer < 0) return;
            if (killer == 0 || sk.critters()[size_t(killer)].character) ++kills;
            const int mf = magicFindFromLuck(sk.critters()[0].special[Stat::Luck]);
            auto picks = treasure.roll(dead.level, EliteRank(dead.elite), mf, rng,
                                       negotiateCapsPercent(sk.critters()[0].linePercent[size_t(SkillLine::Leadership)]));
            // Scavenge (Survival): sometimes one more roll.
            const Critter& hero = sk.critters()[0];
            if (std::find(hero.abilities.begin(), hero.abilities.end(), AbilityId::Scavenge) != hero.abilities.end() &&
                std::uniform_int_distribution<int>(1, 100)(rng) <= scavengePercent(hero.linePercent[size_t(SkillLine::Survival)])) {
                const auto more = treasure.roll(dead.level, EliteRank(dead.elite), mf, rng);
                picks.insert(picks.end(), more.begin(), more.end());
            }
            for (const TreasureDrop& d : picks) {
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
        startMusic(mapName);
    }

    // Picks up what lies next to the hero: caps and stimpaks counted, equipment into the pack.
    // Diablo II's picking up: one click on a drop (or its name) walks there and takes that one piece.
    int pickTile = -1, pickIndex = -1;  // the clicked drop: its hex, and its place in the ground list when clicked
    int32_t pickPid = -1;
    int pickLoot = -1;
    void pickUpClicked() {
        if (pickTile < 0) return;
        Skirmish& s = *enc->fight;
        Critter& me = s.critter(0);
        if (!me.fighting()) return;
        HexGrid g;
        auto& ground = s.ground();
        int found = -1;
        for (size_t k = 0; k < ground.size() && found < 0; ++k)
            if (ground[k].tile == pickTile && ground[k].pid == pickPid && ground[k].loot == pickLoot) found = int(k);
        if (found < 0) { pickTile = -1; return; }  // gone
        if (g.distance(g.posOf(me.tile), g.posOf(pickTile)) > 1) {
            if (me.orderMove < 0 && me.orderAttack < 0) me.orderMove = pickTile;
            return;
        }
        const GroundItem gi = ground[size_t(found)];
        ground.erase(ground.begin() + found);
        me.orderMove = -1;
        pickTile = -1;
        animate0();
        takeGround(gi);
    }
    void animate0() {}  // (the pickup animation: Fallout's own is to come)
    void takeGround(const GroundItem& gi) {
        Skirmish& s = *enc->fight;
        {
            if (gi.loot >= 0) {
                const LootItem& it = drops[size_t(gi.loot)];
                pc.take(it);
                say(std::string("Picked up ") + it.name + " (" + qualityName(it.quality) + ")");
                stimpaks = s.critters()[0].stimpaks;
                return;
            }
            const ItemProto* p = items.byPid(gi.pid);
            const std::string name = p ? p->name : "?";
            if (gi.pid == treasure.capsPid()) caps += gi.count;
            else if (name == "Stimpak" || name == "Super Stimpak" || name == "Healing Powder") s.critter(0).stimpaks += gi.count;
            say("Picked up " + std::to_string(gi.count) + " " + name);
        }
        stimpaks = s.critters()[0].stimpaks;
    }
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
        // The camera is locked on the hero where he is drawn, between hexes as he walks (Diablo's camera).
        ScreenPos hp = g.centerOnScreen(g.posOf(me.tile));
        if (me.stepLeft - subTick > 0 && me.fromTile >= 0 && me.stepTime > 0) {
            const ScreenPos a = g.centerOnScreen(g.posOf(me.fromTile));
            const float k = (me.stepLeft - subTick) / me.stepTime;
            hp.x += int((a.x - hp.x) * k);
            hp.y += int((a.y - hp.y) * k);
        }
        cam = hp;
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
            const int weapon = ((c.animation <= 1 && c.animation >= 0) || (c.animation == 19 && !hasRun(c.fid)) || (c.animation >= 38 && c.animation <= 47)) ? c.weaponArt : 0;
            int anim = c.animation;
            if (anim == 16 && c.weaponArt > 0 && c.weaponArt < 5) anim = 41;
            if (anim == 19 && !hasRun(c.fid)) anim = 1;  // no run art (creatures, robots): walking, faster
            const int fid = c.fid & 0xFFF;
            o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | (uint32_t(anim == 41 ? c.weaponArt : weapon) << 12) | uint32_t(fid));
            if (!renderer->objectArt(o.fid)) o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | uint32_t(fid));
            if (const Frm* a = renderer->objectArt(o.fid)) {
                const int count = int(a->directions[size_t(o.rotation)].size());
                const int fps = a->fps > 0 ? a->fps : 10;
                int fr = int(c.animationTime * fps);
                // Walking and running: the frame follows the ground covered, so the feet keep pace with the body
                // (Fallout's frames each carry how far they move: their offsets add up to one stride).
                if ((anim == 1 || anim == 19) && count > 0) {
                    float stride = 0;
                    for (const FrmFrame& f : a->directions[size_t(o.rotation)]) stride += std::sqrt(float(f.offsetX * f.offsetX + f.offsetY * f.offsetY));
                    if (stride > 1.0f) {
                        float covered = c.travelled;
                        if (c.stepLeft - subTick > 0 && c.stepTime > 0 && c.fromTile >= 0) {
                            const ScreenPos pa = g.centerOnScreen(g.posOf(c.fromTile)), pb = g.centerOnScreen(g.posOf(c.tile));
                            const float step = std::sqrt(float((pa.x - pb.x) * (pa.x - pb.x) + (pa.y - pb.y) * (pa.y - pb.y)));
                            covered -= step * (c.stepLeft - subTick) / c.stepTime;
                        }
                        fr = int(covered / stride * count);
                    }
                }
                // Standing holds its first frame (the rest of a weapon's stand art is Fallout's idle fidget, which
                // reads as reloading); walking loops; everything else plays once.
                fr = c.animation == 0 ? 0 : (c.animation == 1 || c.animation == 19) ? fr % std::max(1, count) : std::min(fr, count - 1);
                o.frame = fr;
            }
            if (c.stepLeft - subTick > 0 && c.fromTile >= 0 && c.stepTime > 0) {
                const ScreenPos a = g.centerOnScreen(g.posOf(c.fromTile)), bb = g.centerOnScreen(g.posOf(c.tile));
                const float k = (c.stepLeft - subTick) / c.stepTime;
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
        frame.origin = img.origin;
        // Drops' names as Diablo II shows them: in their quality's colour on a dark box, stacked when they overlap,
        // and clickable (walks there to pick up).
        labels.clear();
        for (const GroundItem& gi : s.ground()) {
            std::string name;
            Rgb col = d2::kWhite;
            if (gi.loot >= 0) {
                name = drops[size_t(gi.loot)].name;
                col = d2::qualityColour(int(drops[size_t(gi.loot)].quality));
            } else if (const ItemProto* p = items.byPid(gi.pid)) {
                name = (gi.count > 1 ? std::to_string(gi.count) + " " : "") + p->name;
                if (gi.pid == treasure.capsPid()) col = d2::kGold;
            }
            if (name.empty()) continue;
            const ScreenPos c = g.centerOnScreen(g.posOf(gi.tile));
            const int w = ui.width(name) + 8, h = 17;
            const int x = c.x - img.origin.x - w / 2;
            int y = c.y - img.origin.y - 26;
            for (bool moved = true; moved;) {
                moved = false;
                for (const Label& b : labels)
                    if (x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h) y = b.y - h - 1, moved = true;
            }
            labels.push_back({x, y, w, h, gi.tile, gi.pid, gi.loot});
            const bool under = mouseX >= x && mouseX < x + w && mouseY >= y - 10 && mouseY < y + h + 30;
            if (!showItems && !under) continue;
            if (x < 0 || y < 0 || x + w >= kW || y + h >= kH - 100) continue;
            ui.shade(frame, x, y, w, h, 60);
            ui.text(frame, x + 4, y, name, col);
        }
        // Robots and persuaded monsters: a green name over them, as Diablo II marks a summon.
        for (size_t k = 1; k < s.critters().size(); ++k) {
            const Critter& c = s.critters()[k];
            if (!c.alive() || c.escaped() || (c.summoner < 0 && c.persuadedSeconds <= 0)) continue;
            const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
            ui.centred(frame, p.x - img.origin.x, p.y - img.origin.y - 90, c.name, d2::kGreen, true);
        }
        // The monster under the cursor: its name and life at the top of the screen.
        if (hover >= 0) {
            const Critter& c = s.critters()[size_t(hover)];
            static const Rgb kElite[] = {d2::kWhite, d2::kBlue, d2::kGold, d2::kOrange, d2::kRed};
            const Rgb col = c.summoner >= 0 ? d2::kGreen : kElite[std::clamp(c.elite, 0, 4)];
            const int w = std::max(140, ui.width(c.name) + 20), x = kW / 2 - w / 2, y = 6;
            ui.shade(frame, x, y, w, 20, 60);
            ui.fill(frame, x, y, int(w * std::clamp(float(c.hitPoints) / std::max(1, c.maxHitPoints), 0.0f, 1.0f)), 20, {110, 0, 0});
            ui.centred(frame, kW / 2, y + 2, c.name, col);
            std::string sub;
            if (c.elite == 1) sub = "Champion";
            if (c.elite == 2) sub = "Unique";
            if (c.elite == 3) sub = "Legendary";
            if (c.elite == 4) sub = "Uber";
            if (c.immunity >= 0) sub += std::string(sub.empty() ? "" : ", ") + "Immune to " + damageTypeName(DamageType(c.immunity));
            if (!sub.empty()) ui.centred(frame, kW / 2, y + 22, sub, d2::kWhite, true);
        }
    }

    // ---- Sound: Fallout's own effects from the install (sound.h), mixed by SDL; quieter the farther from the hero.
    SDL_AudioDeviceID audio = 0;
    struct Voice { std::shared_ptr<Pcm> pcm; size_t pos; int volume; };  // volume out of 256
    std::vector<Voice> voices;
    std::shared_ptr<Pcm> music;  // the encounter's track from the install's sound\\music folder, looping
    size_t musicPos = 0;
    std::map<std::string, std::shared_ptr<Pcm>> sounds;  // decoded, by name (null: not in the install)
    static void mix(void* user, Uint8* stream, int len) {
        Game* g = static_cast<Game*>(user);
        int16_t* out = reinterpret_cast<int16_t*>(stream);
        const int n = len / 2;
        std::vector<int> acc(size_t(n), 0);
        if (g->music && !g->music->samples.empty())
            for (int k = 0; k < n; ++k, ++g->musicPos) {
                if (g->musicPos >= g->music->samples.size()) g->musicPos = 0;
                acc[size_t(k)] += g->music->samples[g->musicPos] * 110 / 256;  // under the effects
            }
        for (Voice& v : g->voices)
            for (int k = 0; k < n && v.pos < v.pcm->samples.size(); ++k, ++v.pos) acc[size_t(k)] += v.pcm->samples[v.pos] * v.volume / 256;
        g->voices.erase(std::remove_if(g->voices.begin(), g->voices.end(), [](const Voice& v) { return v.pos >= v.pcm->samples.size(); }),
                        g->voices.end());
        for (int k = 0; k < n; ++k) out[k] = int16_t(std::clamp(acc[size_t(k)] * 3 / 4, -32768, 32767));  // headroom for crowds
    }
    void openAudio() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
        SDL_AudioSpec want{}, have{};
        want.freq = 22050;  // Fallout's sounds' rate
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = 512;
        want.callback = &Game::mix;
        want.userdata = this;
        audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (audio) SDL_PauseAudioDevice(audio, 0);
    }
    std::shared_ptr<Pcm> sound(const std::string& name) {
        auto it = sounds.find(name);
        if (it != sounds.end()) return it->second;
        std::vector<uint8_t> b;
        std::shared_ptr<Pcm> p;
        if (master->read(name, &b)) {
            auto pcm = std::make_shared<Pcm>();
            if (decodeAcm(b, pcm.get())) p = pcm;
        }
        sounds[name] = p;
        return p;
    }
    // Plays the first of these that the install has, at the volume a sound at `tile` has for the hero.
    void play(std::initializer_list<std::string> names, int tile) {
        if (!audio || !enc) return;
        HexGrid g;
        const int d = g.distance(g.posOf(tile), g.posOf(enc->fight->critters()[0].tile));
        const int volume = std::clamp(256 - d * 12, 40, 256);
        for (const std::string& n : names)
            if (auto p = sound(n)) {
                SDL_LockAudioDevice(audio);
                if (voices.size() < 16) voices.push_back({p, 0, volume});
                SDL_UnlockAudioDevice(audio);
                return;
            }
    }
    // Music, Fallout 2's tracks by the kind of map: desert, caves, mountains, cities, the coast (on disk, not in a DAT).
    void startMusic(const std::string& mapName) {
        if (!audio) return;
        const char* track = "07desert";
        if (mapName.compare(0, 4, "CAVE") == 0) track = "13carvrn";
        else if (mapName.compare(0, 6, "MOUNTN") == 0) track = "16follow";
        else if (mapName.compare(0, 4, "CITY") == 0) track = "21sf";
        else if (mapName.compare(0, 5, "COAST") == 0 || mapName.compare(0, 5, "BEACH") == 0) track = "24redd";
        std::shared_ptr<Pcm> p;
        for (const char* folder : {"/sound/music/", "/SOUND/MUSIC/", "/data/sound/music/"}) {
            std::ifstream f(dir + folder + track + ".acm", std::ios::binary);
            if (!f) f.open(dir + folder + track + ".ACM", std::ios::binary);
            if (!f) continue;
            std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
            auto pcm = std::make_shared<Pcm>();
            if (decodeAcm(b, pcm.get(), true)) p = pcm;
            break;
        }
        SDL_LockAudioDevice(audio);
        music = p;
        musicPos = 0;
        SDL_UnlockAudioDevice(audio);
    }
    // A critter's sound base: monsters by their art's name ("MAMRAT"), people by sex ("HMXXXX", "HFXXXX").
    std::string soundBase(const Critter& c) const {
        const int index = c.fid & 0xFFF;
        if (c.fid < 0 || index >= int(critterNames.size())) return "";
        const std::string& n = critterNames[size_t(index)];
        if (n.empty()) return "";
        if (n[0] == 'M') return n;
        return std::string("H") + (n.size() > 1 && n[1] == 'F' ? "F" : "M") + "XXXX";
    }
    void attackSound(const Critter& a, const Critter& t, bool hit) {
        const std::string sfx = "SOUND\\SFX\\";
        if (a.weapon.sound) {
            const int v = std::uniform_int_distribution<int>(1, 2)(rng);
            play({weaponSoundName('A', a.weapon.sound, 1, v), weaponSoundName('A', a.weapon.sound, 1, 3 - v)}, a.tile);
        } else if (const std::string b = soundBase(a); !b.empty()) {
            play({sfx + b + "AQ.ACM", sfx + b + "AR.ACM"}, a.tile);  // a punch or a kick
        }
        if (hit)
            if (const std::string b = soundBase(t); !b.empty()) play({sfx + b + "AO.ACM", sfx + b + "AP.ACM"}, t.tile);  // being hit
    }
    void deathSound(const Critter& c) {
        if (const std::string b = soundBase(c); !b.empty())
            play({"SOUND\\SFX\\" + b + "BA.ACM", "SOUND\\SFX\\" + b + "BB.ACM", "SOUND\\SFX\\" + b + "BD.ACM"}, c.tile);
    }

    // ---- Saving, Diablo II's way: the character is kept when the game is left (Save and Exit, or closing it) and
    // offered again at the start. One text file in the user's settings folder: the build, experience, caps,
    // stimpaks, every carried piece with its affixes, what is worn where, the weapon sets, the hotkeys and the pack.
    static std::string savePath() {
        std::string dir = ".";
        if (char* p = SDL_GetPrefPath("Canaveral", "Prototype")) dir = p, SDL_free(p);
        return dir + "/canaveral.sav";
    }
    void save() const {
        std::ofstream f(savePath());
        if (!f) return;
        f << "canaveral-save 1\n" << buildIndex << ' ' << pc.progress().experience << ' ' << caps << ' '
          << (enc ? enc->fight->critters()[0].stimpaks : stimpaks) << ' ' << activeSet << ' ' << weaponSets[0] << ' ' << weaponSets[1]
          << ' ' << pc.wieldedGear() << ' ' << pc.wornGear() << '\n';
        for (AbilityId h : hotkeys) f << int(h) << ' ';
        f << '\n' << pc.gear().size() << '\n';
        for (size_t k = 0; k < pc.gear().size(); ++k) {
            const LootItem& it = pc.gear()[k];
            f << it.pid << ' ' << it.armor << ' ' << it.slot << ' ' << int(it.quality) << ' ' << it.itemLevel << ' ' << it.properties.size();
            for (const ItemProperty& p : it.properties) f << ' ' << int(p.property) << ' ' << p.min << ' ' << p.max;
            auto pos = gridPos.find(int(k));
            f << ' ' << (pos == gridPos.end() ? -1 : pos->second.first) << ' ' << (pos == gridPos.end() ? -1 : pos->second.second) << '\n'
              << it.name << '\n' << it.base << '\n';
        }
        for (int slot : {int(kHead), int(kNeck), int(kHand), int(kFeet), int(kCharm), int(kRing), int(kRingSecond)})
            f << slot << ' ' << pc.accessoryIn(slot) << ' ';
        f << '\n';
    }
    // The saved character's summary for the start screen ("" when there is none).
    static std::string savedSummary() {
        std::ifstream f(savePath());
        std::string magic;
        int version = 0, b = 0, xp = 0;
        if (!(f >> magic >> version >> b >> xp) || magic != "canaveral-save" || b < 0 || b >= int(std::size(kBuilds))) return "";
        int level = 1;
        while (experienceForLevel(level + 1) <= xp) ++level;
        return std::string(kBuilds[b].title) + ", level " + std::to_string(level);
    }
    bool loadSaved() {
        std::ifstream f(savePath());
        std::string magic;
        int version = 0, b = 0, xp = 0, st = 0, wg = -1, ag = -1;
        if (!(f >> magic >> version >> b >> xp >> caps >> st >> activeSet >> weaponSets[0] >> weaponSets[1] >> wg >> ag) ||
            magic != "canaveral-save" || b < 0 || b >= int(std::size(kBuilds)))
            return false;
        if (!makeHero(b)) return false;
        pc.addExperience(std::max(0, xp - pc.progress().experience));
        stimpaks = st;
        for (AbilityId& h : hotkeys) {
            int v = 0;
            f >> v;
            h = AbilityId(std::clamp(v, 0, int(AbilityId::Count)));
        }
        size_t n = 0;
        f >> n;
        for (size_t k = 0; k < n && f; ++k) {
            LootItem it;
            int armor = 0, quality = 0, gx = -1, gy = -1;
            size_t props = 0;
            f >> it.pid >> armor >> it.slot >> quality >> it.itemLevel >> props;
            it.armor = armor != 0;
            it.quality = Quality(std::clamp(quality, 0, 4));
            for (size_t q = 0; q < props && f; ++q) {
                ItemProperty p;
                int prop = 0;
                f >> prop >> p.min >> p.max;
                p.property = Property(prop);
                it.properties.push_back(p);
            }
            f >> gx >> gy;
            f.ignore(1, '\n');
            std::getline(f, it.name);
            std::getline(f, it.base);
            pc.take(it);
            if (gx >= 0 && gy >= 0) gridPos[int(k)] = {gx, gy};
        }
        if (wg >= 0) pc.wieldGear(wg);
        if (ag >= 0) pc.wearGear(ag);
        int slot = 0, g = -1;
        while (f >> slot >> g)
            if (g >= 0) pc.wearAccessoryIn(g, slot);
        return true;
    }

    // ---- Diablo II's interface ----

    // The automap (Tab), Diablo II's overlay: what the hero has come near, at half scale round him, walls in its pale
    // lines and the edges of the walkable ground in grey; the hero a white cross, his robots and beasts green; the
    // area's name at the top right.
    void exploreAround() {
        HexGrid g;
        auto& ex = enc->explored;
        if (ex.empty()) ex.assign(size_t(g.tileCount()), 0);
        const HexPos c = g.posOf(enc->fight->critters()[0].tile);
        for (int dy = -14; dy <= 14; ++dy)
            for (int dx = -14; dx <= 14; ++dx) {
                const HexPos p{c.x + dx, c.y + dy};
                if (g.contains(p) && g.distance(p, c) <= 12) ex[size_t(g.tileOf(p))] = 1;
            }
    }
    void drawAutomap(Image& frame) {
        HexGrid g;
        const LevelElevation& le = enc->level.elevations[size_t(enc->elevation)];
        const ScreenPos hero = g.centerOnScreen(g.posOf(enc->fight->critters()[0].tile));
        auto plot = [&](int tile, Rgb c, int alpha) {
            const ScreenPos p = g.centerOnScreen(g.posOf(tile));
            const int x = kW / 2 + (p.x - hero.x) / 2, y = kH / 2 + (p.y - hero.y) / 2;
            // A hex at half scale is 16 x 6 pixels: a mark 8 x 3 in its middle reads as Diablo II's lines when they join.
            for (int yy = y - 1; yy <= y + 1; ++yy)
                for (int xx = x - 4; xx <= x + 3; ++xx) {
                    if (xx < 0 || xx >= kW || yy < 0 || yy >= kHudY) continue;
                    uint8_t* o = &frame.rgb[size_t(yy * kW + xx) * 3];
                    o[0] = uint8_t((o[0] * (256 - alpha) + c.r * alpha) >> 8);
                    o[1] = uint8_t((o[1] * (256 - alpha) + c.g * alpha) >> 8);
                    o[2] = uint8_t((o[2] * (256 - alpha) + c.b * alpha) >> 8);
                }
        };
        for (int t = 0; t < g.tileCount(); ++t) {
            if (!enc->explored[size_t(t)]) continue;
            const uint8_t b = le.block[size_t(t)];
            if (b & kBlockVoid) continue;
            if (b & kBlockSight) {
                plot(t, {250, 230, 170}, 230);  // a wall
                continue;
            }
            if (b & kBlockMove) continue;
            // Walkable: an edge when a neighbour can't be walked.
            for (int d = 0; d < kHexDirCount; ++d) {
                const HexPos n = g.neighbor(g.posOf(t), static_cast<HexDir>(d));
                if (!g.contains(n) || (le.block[size_t(g.tileOf(n))] & kBlockMove)) {
                    plot(t, {190, 190, 190}, 200);
                    break;
                }
            }
        }
        if (std::getenv("CANAVERAL_AUTOMAP_DEBUG")) {
            int ex = 0, walls = 0, blocked = 0;
            for (int t = 0; t < g.tileCount(); ++t) ex += enc->explored[size_t(t)], walls += (le.block[size_t(t)] & kBlockSight) != 0,
                                                       blocked += (le.block[size_t(t)] & kBlockMove) != 0;
            std::fprintf(stderr, "automap: %d explored, %d walls, %d blocked, block size %zu\n", ex, walls, blocked, le.block.size());
        }
        for (size_t k = 1; k < enc->fight->critters().size(); ++k) {
            const Critter& c = enc->fight->critters()[k];
            if (c.summoner == 0 && c.fighting()) plot(c.tile, d2::kGreen, 256);
        }
        // The hero: a small white cross.
        const int cx = kW / 2, cy = kH / 2;
        ui.fill(frame, cx - 3, cy, 7, 1, {255, 255, 255});
        ui.fill(frame, cx, cy - 3, 1, 7, {255, 255, 255});
        const std::string area = enc->title.substr(0, enc->title.find(','));
        ui.text(frame, kW - 16 - ui.width(area), 8, area, d2::kGold);
        ui.text(frame, kW - 16 - ui.width("Area level " + std::to_string(enc->areaLevel), true), 28,
                "Area level " + std::to_string(enc->areaLevel), d2::kWhite, true);
    }

    const Frm* inventoryArt(int32_t pid) {
        const ItemProto* p = items.byPid(pid);
        // Canaveral's own items (canaveralitems.h) wear their Fallout donor's picture here until the Tactics art is read.
        const int fidUsed = p ? (p->inventoryFid >= 0 ? p->inventoryFid : p->donorInventoryFid) : -1;
        if (fidUsed < 0) return nullptr;
        const int index = fidUsed & 0xFFF;
        auto it = invArt.find(index);
        if (it != invArt.end()) return it->second.get();
        std::vector<uint8_t> b;
        if (invenList.empty() && master->read("ART\\INVEN\\INVEN.LST", &b)) invenList = parseList(b);
        std::unique_ptr<Frm> f;
        if (index < int(invenList.size())) {
            std::string name = invenList[size_t(index)];
            for (char& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            auto fr = std::make_unique<Frm>();
            if (master->read("ART\\INVEN\\" + name, &b) && parseFrm(b, fr.get()) && !fr->directions[0].empty()) f = std::move(fr);
        }
        const Frm* out = f.get();
        invArt[index] = std::move(f);
        return out;
    }

    // An item's Fallout picture fitted into a box (turned upright when the box is tall and the picture wide, as Diablo
    // II stands its weapons), in its unique's finish when it has one.
    void drawItem(Image& img, int32_t pid, const LootItem* loot, int bx, int by, int bw, int bh, bool upright = true) {
        const Frm* f = inventoryArt(pid);
        if (!f) return;
        const FrmFrame& fr = f->directions[0][0];
        const bool turn = upright && bh > bw && fr.width > fr.height;  // Fallout's own menu keeps pictures as drawn
        const int sw = turn ? fr.height : fr.width, sh = turn ? fr.width : fr.height;
        const float scale = std::min({1.0f, float(bw - 4) / sw, float(bh - 4) / sh});
        const int dw = std::max(1, int(sw * scale)), dh = std::max(1, int(sh * scale));
        const int ox = bx + (bw - dw) / 2, oy = by + (bh - dh) / 2;
        const uint8_t* remap = nullptr;
        if (loot) {
            Finish fin = visibleFinish(finishFor(*loot), fr, renderer->palette());
            if (fin != Finish::None) remap = finishRemaps[size_t(fin)].data();
        }
        const auto& pal = renderer->palette();
        for (int y = 0; y < dh; ++y)
            for (int x = 0; x < dw; ++x) {
                const int tx = ox + x, ty = oy + y;
                if (tx < 0 || ty < 0 || tx >= img.width || ty >= img.height) continue;
                // Nearest source pixel (turned: the picture's x runs down the box).
                int sx = int(x / scale), sy = int(y / scale);
                int px, py;
                if (turn) px = fr.width - 1 - std::min(fr.width - 1, sy), py = std::min(fr.height - 1, sx);
                else px = std::min(fr.width - 1, sx), py = std::min(fr.height - 1, sy);
                uint8_t c = fr.pixels[size_t(py * fr.width + px)];
                if (!c) continue;
                if (remap) c = remap[c];
                const Rgb& rgb = pal[c];
                uint8_t* o = &img.rgb[size_t(ty * img.width + tx) * 3];
                o[0] = rgb.r, o[1] = rgb.g, o[2] = rgb.b;
            }
    }

    std::vector<std::pair<std::string, Rgb>> describe(const LootItem* loot, int32_t pid) const {
        std::vector<std::pair<std::string, Rgb>> lines;
        const ItemProto* p = items.byPid(loot ? loot->pid : pid);
        if (loot) {
            lines.push_back({loot->name, d2::qualityColour(int(loot->quality))});
            if (loot->name != loot->base) lines.push_back({loot->base, d2::qualityColour(int(loot->quality))});
        } else if (p) {
            lines.push_back({p->name, d2::kWhite});
        }
        if (p && p->kind == ItemKind::Weapon)
            lines.push_back({"Damage: " + std::to_string(p->weapon.minDamage) + " to " + std::to_string(p->weapon.maxDamage), d2::kWhite});
        if (p && p->kind == ItemKind::Armor) lines.push_back({"Armor Class: " + std::to_string(p->armor.armorClass), d2::kWhite});
        if (loot) {
            for (const std::string& d : loot->describe()) lines.push_back({d, d2::kBlue});
            lines.push_back({"Item Level " + std::to_string(loot->itemLevel), d2::kGrey});
        }
        return lines;
    }

    // The control panel, globes and skill buttons; the belt with stimpaks; the last messages above it.
    void drawPanel(Image& frame, int mx, int my) {
        const Critter& me = enc->fight->critters()[0];
        const auto list = usable(me);
        const AbilityId right = list.empty() ? AbilityId::Count : list[size_t(selected)];
        bool on = false;
        if (!list.empty()) {
            const AbilityId a = right;
            on = (a == AbilityId::DeadEye && me.deadEye) || (a == AbilityId::Counter && me.counter) || (a == AbilityId::SpinUp && me.spinUp) ||
                 (a == AbilityId::Brace && me.braced) || (a == AbilityId::Rally && me.rally) || (a == AbilityId::Inspire && me.inspire);
        }
        ui.controlPanel(frame, float(me.hitPoints) / std::max(1, me.maxHitPoints), me.ap / std::max(1, me.maxAp), right, on, runToggle);
        // The belt's first slot: stimpaks.
        if (const ItemProto* st = items.byName("Stimpak"))
            if (me.stimpaks > 0) {
                drawItem(frame, st->pid, nullptr, 422, 565, 29, 29);
                ui.text(frame, 424, 576, std::to_string(me.stimpaks), d2::kWhite, true);
            }
        // Hover texts on the globes and buttons, as Diablo II's.
        if (mx < 110 && my > kH - 100)
            ui.tooltip(frame, 60, kH - 110, {{"Life: " + std::to_string(std::max(0, me.hitPoints)) + " / " + std::to_string(me.maxHitPoints), d2::kWhite}});
        if (mx > kW - 110 && my > kH - 100)
            ui.tooltip(frame, kW - 60, kH - 110, {{"Action Points: " + std::to_string(int(me.ap)) + " / " + std::to_string(me.maxAp), d2::kWhite}});
        if (mx >= 117 && mx < 165 && my >= kH - 48) ui.tooltip(frame, 141, kH - 52, {{"Attack (left click)", d2::kWhite}});
        if (mx >= kW - 165 && mx < kW - 117 && my >= kH - 48 && right != AbilityId::Count)
            ui.tooltip(frame, kW - 141, kH - 52, {{ability(right).name, d2::kWhite}, {"Right click; click here to choose", d2::kGrey}});
        // The experience line under the panel's middle, as a thin bar.
        {
            const Progress& pr = pc.progress();
            const int from = experienceForLevel(pr.level), to = experienceForLevel(pr.level + 1);
            const float share = to > from ? float(pr.experience - from) / float(to - from) : 0.0f;
            ui.fill(frame, kW / 2 - 116, kH - 10, int(232 * std::clamp(share, 0.0f, 1.0f)), 2, {200, 180, 60});
        }
        // Messages fade after eight seconds.
        const float t = float(SDL_GetTicks()) / 1000.0f;
        // Beside whichever panel is open (Diablo II keeps its messages clear of them).
        if ((charOpen && gearOpen) || foOpen) return;  // the Fallout menu covers the middle of the screen
        const int mxText = charOpen ? 410 : 16;
        int y = kH - 120;
        for (auto it = messages.rbegin(); it != messages.rend() && y > kH - 220; ++it) {
            if (t - it->first > 8.0f) continue;
            ui.text(frame, mxText, y, it->second.substr(0, gearOpen || charOpen ? 44 : 90), d2::kWhite);
            y -= 16;
        }
    }

    // ---- The Fallout HUD (the owner's request, Dec 6): Fallout 2's interface bar (IFACE.FRM) along the bottom, holding
    // what Diablo II's control panel tells: life and Action Points as gauges at its ends (Diablo II's globes), Action
    // Points also on its row of lights, stamina under them, the messages in its screen, the weapon (left click) and the
    // chosen ability (right click) in its item box, hit points and armour class on its counters, the stimpaks (the
    // belt) in its end box, experience under the screen. Its buttons open what Fallout's did: INV and CHA the character
    // menu, the dial the game menu, the left red button swaps weapons, Skilldex the skills, MAP the automap, PIP the log.
    static constexpr int kHudX = (kW - 640) / 2, kHudY = kH - 99;
    void numbers(Image& img, int x, int y, int value, int digits) {  // Fallout's small counter digits (NUMBERS.FRM)
        const Frm* f = intrface("NUMBERS.FRM");
        if (!f) return;
        value = std::clamp(value, 0, digits >= 3 ? 999 : 99);
        for (int k = digits - 1; k >= 0; --k, value /= 10) blitFrm(img, f->directions[0][0], x + k * 10, y, (value % 10) * 9, 0, 9, 17);
    }
    void gauge(Image& img, int x, int y, int w, int h, float share, Rgb fill, const std::string& label, const std::string& value) {
        // A gauge in Fallout's colours: an olive-edged well, filled from the bottom.
        for (int yy = 0; yy < h; ++yy)
            for (int xx = 0; xx < w; ++xx) {
                const bool edge = xx < 2 || yy < 2 || xx >= w - 2 || yy >= h - 2;
                const bool lit = !edge && yy >= h - 2 - int((h - 4) * std::clamp(share, 0.0f, 1.0f));
                Rgb c = edge ? Rgb{110, 100, 60} : lit ? fill : Rgb{12, 18, 10};
                if (lit && xx < w / 3) c = {uint8_t(std::min(255, fill.r + 40)), uint8_t(std::min(255, fill.g + 40)), uint8_t(std::min(255, fill.b + 40))};
                uint8_t* o = &img.rgb[size_t((y + yy) * img.width + x + xx) * 3];
                o[0] = c.r, o[1] = c.g, o[2] = c.b;
            }
        if (haveFont) {
            font.draw(img, x + w / 2 - font.textWidth(label) / 2, y + 4, label, {0, 220, 0});
            font.draw(img, x + w / 2 - font.textWidth(value) / 2, y + h - 14, value, {255, 255, 255});
        }
    }
    void drawFalloutHud(Image& frame, int mx, int my) {
        const Frm* iface = intrface("IFACE.FRM");
        if (!iface) return;
        const Critter& me = enc->fight->critters()[0];
        const int X = kHudX, Y = kHudY;
        const FrmFrame& bar = iface->directions[0][0];
        // The ends past Fallout's 640: its plain metal, repeated.
        for (int x = 0; x < X; x += 12) blitFrm(frame, bar, x, Y, 200, 0, std::min(12, X - x), 99);
        for (int x = X + 640; x < kW; x += 12) blitFrm(frame, bar, x, Y, 200, 0, std::min(12, kW - x), 99);
        blitFrm(frame, bar, X, Y);
        // Life and Action Points: Diablo II's globes as Fallout gauges at the two ends.
        gauge(frame, 8, Y + 6, 64, 88, float(me.hitPoints) / std::max(1, me.maxHitPoints), {170, 20, 20}, "LIFE",
              std::to_string(std::max(0, me.hitPoints)));
        gauge(frame, kW - 72, Y + 6, 64, 88, me.ap / std::max(1, me.maxAp), {30, 60, 200}, "AP", std::to_string(int(me.ap)));
        // Action Points on Fallout's ten lights too.
        if (const Frm* lit = intrface("HLGRN.FRM"))
            for (int k = 0; k < 10; ++k)
                if (me.ap >= me.maxAp * (k + 1) / 10.0f - 0.01f) blitFrm(frame, lit->directions[0][0], X + 316 + k * 9, Y + 14);
        // Stamina under the lights (yellow), red when spent.
        {
            const float share = me.maxStamina > 0 ? me.stamina / me.maxStamina : 1.0f;
            const int w = 92, x = X + 312, y = Y + 22;
            for (int xx = 0; xx < w; ++xx) {
                const bool lit = xx < int(w * share);
                const Rgb c = lit ? (me.exhausted ? Rgb{200, 40, 30} : Rgb{220, 190, 40}) : Rgb{40, 35, 20};
                for (int yy = 0; yy < 3; ++yy) {
                    uint8_t* o = &frame.rgb[size_t((y + yy) * kW + x + xx) * 3];
                    o[0] = c.r, o[1] = c.g, o[2] = c.b;
                }
            }
        }
        // The item box: the weapon in hand (left click) and the chosen ability (right click).
        if (const Frm* plain = intrface("SATTKBUP.FRM")) blitFrm(frame, plain->directions[0][0], X + 266, Y + 27);
        {
            const int g = pc.wieldedGear();
            const int32_t pid = g >= 0 ? pc.gear()[size_t(g)].pid : pc.wielded();
            if (pid >= 0) drawItem(frame, pid, g >= 0 ? &pc.gear()[size_t(g)] : nullptr, X + 272, Y + 32, 118, 58, false);
            const auto list = usable(me);
            if (!list.empty()) {
                const AbilityId a = list[size_t(selected)];
                ui.icon(frame, a, X + 398, Y + 36);
                if (haveFont) {
                    const std::string cost = std::to_string(ability(a).apCost);
                    font.draw(frame, X + 446 - font.textWidth(cost), Y + 82, cost, {0, 220, 0});
                }
            }
        }
        // Hit points and armour class on Fallout's counters.
        numbers(frame, X + 477, Y + 39, std::max(0, me.hitPoints), 3);
        numbers(frame, X + 467, Y + 75, std::max(0, me.armorClass), 4);  // over the art's sign too
        // The belt: stimpaks in the end box.
        if (const ItemProto* st = items.byName("Stimpak")) {
            drawItem(frame, st->pid, nullptr, X + 582, Y + 38, 50, 40, false);
            if (haveFont) font.draw(frame, X + 584, Y + 80, std::to_string(me.stimpaks) + " (1)", {0, 220, 0});
        }
        // The screen: the last messages in Fallout's green, newest at the bottom; experience under it.
        if (haveFont) {
            std::vector<std::string> lines;
            for (auto it = messages.rbegin(); it != messages.rend() && lines.size() < 4; ++it) {
                std::string t = it->second;
                while (!t.empty() && font.textWidth(t) > 166) t.pop_back();
                lines.push_back(t);
            }
            for (size_t k = 0; k < lines.size(); ++k) font.draw(frame, X + 26, Y + 78 - int(k) * 11, lines[k], {0, 220, 0});
            font.draw(frame, X + 150, Y + 27, "Lv " + std::to_string(pc.level()), {255, 200, 80});
        }
        {
            const Progress& pr = pc.progress();
            const int from = experienceForLevel(pr.level), to = experienceForLevel(pr.level + 1);
            const float share = to > from ? float(pr.experience - from) / float(to - from) : 0.0f;
            for (int xx = 0; xx < int(166 * std::clamp(share, 0.0f, 1.0f)); ++xx)
                for (int yy = 0; yy < 2; ++yy) {
                    uint8_t* o = &frame.rgb[size_t((Y + 91 + yy) * kW + X + 26 + xx) * 3];
                    o[0] = 230, o[1] = 200, o[2] = 60;
                }
        }
        // Running or walking, under the right red button.
        if (haveFont) font.draw(frame, X + 410, Y + 19, runToggle ? "RUN" : "WALK", runToggle ? Rgb{0, 220, 0} : Rgb{180, 180, 180});
        // Tooltips for the buttons and gauges.
        const std::pair<std::string, SDL_Rect> tips[] = {
            {"Life " + std::to_string(std::max(0, me.hitPoints)) + " / " + std::to_string(me.maxHitPoints), {8, Y + 6, 64, 88}},
            {"Action Points " + std::to_string(int(me.ap)) + " / " + std::to_string(me.maxAp), {kW - 72, Y + 6, 64, 88}},
            {"Stamina " + std::to_string(int(me.stamina)) + " / " + std::to_string(int(me.maxStamina)), {X + 310, Y + 10, 96, 16}},
            {"Inventory (I)", {X + 211, Y + 40, 32, 21}}, {"Game menu (Esc)", {X + 211, Y + 62, 32, 30}},
            {"Swap weapons (W)", {X + 211, Y + 6, 32, 32}}, {"Run / walk (R)", {X + 518, Y + 6, 32, 32}},
            {"Skills (S)", {X + 552, Y + 6, 84, 24}},       {"Automap (Tab)", {X + 528, Y + 39, 40, 17}},
            {"Character (C)", {X + 528, Y + 58, 40, 17}},   {"Message log (M)", {X + 528, Y + 77, 40, 17}},
            {"Stimpak (1)", {X + 578, Y + 33, 56, 62}},      {"Left: attack   Right: the chosen ability (click to choose)", {X + 266, Y + 27, 188, 67}}};
        for (const auto& [text, r] : tips)
            if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) ui.tooltip(frame, r.x + r.w / 2, r.y, {{text, d2::kWhite}});
    }
    // A click on the HUD; true when it was on it.
    bool hudClick(int mx, int my) {
        if (my < kHudY) return false;
        const int X = kHudX, Y = kHudY;
        auto in = [&](int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; };
        if (in(X + 211, Y + 40, 32, 21) || in(X + 528, Y + 58, 40, 17)) foOpen = !foOpen;
        else if (in(X + 211, Y + 62, 32, 30)) menuOpen = true;
        else if (in(X + 211, Y + 6, 32, 32)) swapWeapons();
        else if (in(X + 518, Y + 6, 32, 32)) runToggle = !runToggle;
        else if (in(X + 552, Y + 6, 84, 24) || in(X + 390, Y + 27, 64, 67)) skillsOpen = !skillsOpen;
        else if (in(X + 528, Y + 39, 40, 17)) automap = !automap;
        else if (in(X + 528, Y + 77, 40, 17)) logOpen = !logOpen;
        else if (in(X + 578, Y + 33, 56, 62) && !enc->fight->quaff(0)) say("No stimpaks left.");
        return true;
    }

    // The skill choice: the abilities' icons in rows above the right skill button, as Diablo II's.
    int drawSkillChoice(Image& frame, int mx, int my) {
        const Critter& me = enc->fight->critters()[0];
        const auto list = usable(me);
        int over = -1;
        for (size_t k = 0; k < list.size(); ++k) {
            const int x = kHudX + 398 - int(k % 8) * 48, y = kHudY - 48 * (1 + int(k / 8));
            ui.icon(frame, list[k], x, y, int(k) == selected);
            for (int h = 0; h < 8; ++h)
                if (hotkeys[size_t(h)] == list[k]) ui.text(frame, x + 2, y + 34, "F" + std::to_string(h + 1), d2::kWhite, true);
            if (mx >= x && mx < x + 48 && my >= y && my < y + 48) over = int(k);
        }
        if (over >= 0) {
            const Ability& a = ability(list[size_t(over)]);
            std::vector<std::pair<std::string, Rgb>> tip{{a.name, d2::kGreen}, {skillLineName(a.line), d2::kWhite}};
            std::string text = a.text, line;
            for (std::string word; !text.empty();) {  // wrapped at about 46 characters
                const size_t sp = text.find(' ');
                word = text.substr(0, sp);
                text = sp == std::string::npos ? "" : text.substr(sp + 1);
                if (line.size() + word.size() > 46) tip.push_back({line, d2::kWhite}), line.clear();
                line += (line.empty() ? "" : " ") + word;
            }
            if (!line.empty()) tip.push_back({line, d2::kWhite});
            tip.push_back({std::string(a.toggle ? "Action Points a second: " : "Action Point cost: ") + std::to_string(a.apCost), d2::kBlue});
            const int x = kHudX + 398 - (over % 8) * 48 + 24, y = kHudY - 48 * (1 + over / 8);
            ui.tooltip(frame, x, y, tip);
        }
        return over;
    }

    // The inventory (right, Diablo II's InvChar6): the worn pieces in their boxes and the pack in its grid, handled as
    // Diablo II's: click a piece to take it on the cursor, click a box or the grid to put it down (swapping with what
    // was there), click the world to drop it.
    struct InvSpot { int x, y, w, h, gear; int32_t pid; };
    std::vector<InvSpot> invSpots;
    std::map<int, std::pair<int, int>> gridPos;  // gear index -> its top-left cell in the pack
    int held = -1;                               // the gear index on the cursor, -1 none
    // Diablo II's two weapon sets (W swaps): each a gear index, or -2 for the plain weapon the character started with.
    std::array<int, 2> weaponSets{-2, -2};
    int activeSet = 0;
    void swapWeapons() {
        weaponSets[size_t(activeSet)] = pc.wieldedGear() >= 0 ? pc.wieldedGear() : -2;
        activeSet ^= 1;
        const int g = weaponSets[size_t(activeSet)];
        pc.wieldGear(g >= 0 && g < int(pc.gear().size()) ? g : -1);
        refreshHero();
    }
    struct Box { int slot, x, y, w, h; };
    static const std::vector<Box>& boxes() {
        static const std::vector<Box> b = {{kWeapon, 17, 45, 60, 116}, {kArmor, 132, 73, 60, 89}, {kHead, 132, 2, 60, 60},
                                           {kNeck, 205, 30, 30, 31},    {kHand, 17, 175, 60, 61}, {kRing, 91, 175, 30, 31},
                                           {kRingSecond, 205, 175, 30, 31}, {kFeet, 248, 175, 60, 61}, {kCharm, 248, 45, 60, 117}};
        return b;
    }
    static std::pair<int, int> cells(const LootItem& it) {  // a piece's size in the pack, by its kind
        if (it.slot & kRanged) return {2, 3};
        if (it.slot & kMelee) return {1, 3};
        if (it.armor) return {2, 3};
        if (it.slot & (kHead | kHand | kFeet)) return {2, 2};
        return {1, 1};
    }
    int wornIn(int slot) const {
        if (slot == kWeapon) return pc.wieldedGear();
        if (slot == kArmor) return pc.wornGear();
        return pc.accessoryIn(slot);
    }
    bool isWorn(int g) const {
        if (g >= 0 && weaponSets[size_t(activeSet ^ 1)] == g) return true;  // the other weapon set's
        for (const Box& b : boxes())
            if (wornIn(b.slot) == g) return true;
        return false;
    }
    // The pack's cells taken, leaving out one piece (the one being moved).
    std::array<std::array<int, 10>, 4> packCells(int except = -1) {
        std::array<std::array<int, 10>, 4> used;
        for (auto& row : used) row.fill(-1);
        // Pieces without a place yet get the first that fits (new pickups).
        for (size_t k = 0; k < pc.gear().size(); ++k) {
            const int g = int(k);
            if (g == held || isWorn(g)) {
                gridPos.erase(g);
                continue;
            }
            if (gridPos.count(g)) continue;
            const auto [cw, ch] = cells(pc.gear()[k]);
            const auto taken = placedCells();  // what is placed so far
            for (int gx = 0; gx + cw <= 10 && !gridPos.count(g); ++gx)
                for (int gy = 0; gy + ch <= 4 && !gridPos.count(g); ++gy) {
                    bool free = true;
                    for (int a = 0; a < cw; ++a)
                        for (int b = 0; b < ch; ++b) free &= taken[size_t(gy + b)][size_t(gx + a)] < 0;
                    if (free) gridPos[g] = {gx, gy};
                }
        }
        for (const auto& [g, pos] : gridPos) {
            if (g == except || g >= int(pc.gear().size())) continue;
            const auto [cw, ch] = cells(pc.gear()[size_t(g)]);
            for (int a = 0; a < cw; ++a)
                for (int b = 0; b < ch; ++b)
                    if (pos.second + b < 4 && pos.first + a < 10) used[size_t(pos.second + b)][size_t(pos.first + a)] = g;
        }
        return used;
    }
    std::array<std::array<int, 10>, 4> placedCells() {  // without placing anything new
        std::array<std::array<int, 10>, 4> used;
        for (auto& row : used) row.fill(-1);
        for (const auto& [g, pos] : gridPos) {
            if (g >= int(pc.gear().size())) continue;
            const auto [cw, ch] = cells(pc.gear()[size_t(g)]);
            for (int a = 0; a < cw; ++a)
                for (int b = 0; b < ch; ++b)
                    if (pos.second + b < 4 && pos.first + a < 10) used[size_t(pos.second + b)][size_t(pos.first + a)] = g;
        }
        return used;
    }

    void drawInventory(Image& frame, int mx, int my) {
        const int px = kW - 80 - 320, py = 60;
        ui.panel(frame, 4, px, py);
        invSpots.clear();
        const auto& gear = pc.gear();
        auto put = [&](int bx, int by, int bw, int bh, int gearIndex, int32_t pid) {
            const LootItem* loot = gearIndex >= 0 ? &gear[size_t(gearIndex)] : nullptr;
            if (loot && loot->quality != Quality::Normal) ui.fill(frame, px + bx, py + by, bw, bh, {0, 0, 50});  // magic's blue
            drawItem(frame, pid, loot, px + bx, py + by, bw, bh);
            invSpots.push_back({px + bx, py + by, bw, bh, gearIndex, pid});
        };
        // Worn: gear in Diablo II's boxes (the weapon in the left hand's, a charm in the shield's); the plain weapon and
        // armour the character started with where no dropped piece is worn.
        for (const Box& b : boxes()) {
            const int g = wornIn(b.slot);
            if (g >= 0) put(b.x, b.y, b.w, b.h, g, gear[size_t(g)].pid);
            else if (b.slot == kWeapon && pc.wielded() >= 0) put(b.x, b.y, b.w, b.h, -2, pc.wielded());
            else if (b.slot == kArmor && pc.worn() >= 0) put(b.x, b.y, b.w, b.h, -3, pc.worn());
        }
        // The weapon set tabs (I and II over the weapon box): the inactive one dimmed.
        ui.shade(frame, px + (activeSet == 0 ? 47 : 17), py + 24, 29, 19, 110);
        packCells();  // gives new pickups a place
        int overflow = 0;
        for (size_t k = 0; k < gear.size(); ++k) {
            const int g = int(k);
            if (g == held || isWorn(g)) continue;
            auto it = gridPos.find(g);
            if (it == gridPos.end()) {
                ++overflow;
                continue;
            }
            const auto [cw, ch] = cells(gear[k]);
            put(18 + it->second.first * 29, 255 + it->second.second * 29, cw * 29 - 2, ch * 29 - 2, g, gear[k].pid);
        }
        // Where a held piece would go: Diablo II's green (fits) or red (doesn't) cells.
        if (held >= 0) {
            const auto [cw, ch] = cells(gear[size_t(held)]);
            const int gx = (mx - px - 18) / 29 - (cw - 1) / 2, gy = (my - py - 255) / 29 - (ch - 1) / 2;
            if (mx >= px + 18 && mx < px + 18 + 290 && my >= py + 255 && my < py + 255 + 116 && gx >= 0 && gy >= 0 && gx + cw <= 10 &&
                gy + ch <= 4)
                ui.shade(frame, px + 18 + gx * 29, py + 255 + gy * 29, cw * 29 - 2, ch * 29 - 2, 180);
        }
        ui.text(frame, px + 112, py + 391, std::to_string(caps), d2::kWhite, true);
        if (overflow) ui.text(frame, px + 210, py + 391, "+" + std::to_string(overflow) + " more", d2::kGrey, true);
        if (held < 0)
            for (const InvSpot& sp : invSpots)
                if (mx >= sp.x && mx < sp.x + sp.w && my >= sp.y && my < sp.y + sp.h)
                    ui.tooltip(frame, sp.x + sp.w / 2, sp.y, describe(sp.gear >= 0 ? &gear[size_t(sp.gear)] : nullptr, sp.pid));
    }

    // ---- The Fallout character menu (the owner's request, Dec 6): Fallout 2's character screen art (EDTRCRTE.FRM)
    // holding SPECIAL with Fallout's counters (BIGNUM.FRM) and words, the worn weapon and armour in its two middle
    // screens, the hero and his accessories in the big screen, the pack in the bottom-left box and the hovered piece
    // described on the paper card, as Fallout describes things. Items keep the orientation Fallout draws them in.
    bool foOpen = false;
    int foScroll = 0;
    const Frm* intrface(const char* name) {
        auto it = foArt.find(name);
        if (it != foArt.end()) return it->second.get();
        std::vector<uint8_t> b;
        auto f = std::make_unique<Frm>();
        if (!master->read(std::string("ART\\INTRFACE\\") + name, &b) || !parseFrm(b, f.get()) || f->directions[0].empty()) f.reset();
        const Frm* out = f.get();
        foArt[name] = std::move(f);
        return out;
    }
    std::map<std::string, std::unique_ptr<Frm>> foArt;
    void blitFrm(Image& img, const FrmFrame& fr, int x, int y, int sx = 0, int sy = 0, int w = -1, int h = -1) {
        const auto& pal = renderer->palette();
        if (w < 0) w = fr.width;
        if (h < 0) h = fr.height;
        for (int yy = 0; yy < h; ++yy)
            for (int xx = 0; xx < w; ++xx) {
                const int tx = x + xx, ty = y + yy;
                if (tx < 0 || ty < 0 || tx >= img.width || ty >= img.height) continue;
                const uint8_t c = fr.pixels[size_t((sy + yy) * fr.width + sx + xx)];
                if (!c) continue;
                uint8_t* o = &img.rgb[size_t(ty * img.width + tx) * 3];
                o[0] = pal[c].r, o[1] = pal[c].g, o[2] = pal[c].b;
            }
    }
    void bigNumber(Image& img, int x, int y, int value, int digits) {  // Fallout's counter digits, 14 x 24 each
        const Frm* f = intrface("BIGNUM.FRM");
        if (!f) return;
        value = std::clamp(value, 0, digits == 2 ? 99 : 999);
        for (int k = digits - 1; k >= 0; --k, value /= 10) blitFrm(img, f->directions[0][0], x + k * 14, y, (value % 10) * 14, 0, 14, 24);
    }
    struct FoSlot { int slot, x, y, w, h; const char* name; };
    static const std::vector<FoSlot>& foSlots() {  // positions on EDTRCRTE (640 x 480)
        static const std::vector<FoSlot> v = {
            {kWeapon, 188, 42, 132, 108, "Weapon"}, {kArmor, 188, 176, 132, 130, "Armor"},
            {kHead, 372, 186, 33, 33, "Head"},      {kNeck, 407, 186, 33, 33, "Neck"},   {kHand, 442, 186, 33, 33, "Hand"},
            {kRing, 477, 186, 33, 33, "Ring"},      {kRingSecond, 512, 186, 33, 33, "Ring"},
            {kFeet, 547, 186, 33, 33, "Feet"},      {kCharm, 582, 186, 33, 33, "Charm"}};
        return v;
    }
    static constexpr int kFoX = 80, kFoY = 18;  // above the Fallout HUD
    std::vector<int> foPack() const {  // the carried pieces not worn, in the order picked up
        std::vector<int> out;
        for (size_t k = 0; k < pc.gear().size(); ++k)
            if (int(k) != held && !isWorn(int(k))) out.push_back(int(k));
        return out;
    }
    void drawFalloutMenu(Image& frame, int mx, int my) {
        const Frm* bg = intrface("EDTRCRTE.FRM");
        if (!bg) return;
        const int X = kFoX, Y = kFoY;
        blitFrm(frame, bg->directions[0][0], X, Y);
        const Rgb green{0, 220, 0}, dark{60, 40, 20}, amber{255, 200, 80};
        const Critter& me = enc->fight->critters()[0];
        const Special sp = pc.special();
        // SPECIAL: Fallout's counters over the art's own, and its words beside them.
        static const char* words[] = {"", "V.Bad", "Bad", "Poor", "Fair", "Average", "Good", "V.Good", "Great", "Excellent", "Heroic"};
        const Stat order[] = {Stat::Strength, Stat::Perception, Stat::Endurance, Stat::Charisma, Stat::Intelligence, Stat::Agility, Stat::Luck};
        for (int k = 0; k < 7; ++k) {
            const int v = std::clamp(sp[order[k]], 1, 10);
            bigNumber(frame, X + 59, Y + 38 + k * 33, v, 2);
            if (haveFont) font.draw(frame, X + 100, Y + 43 + k * 33, words[v], green);
        }
        // The bottom-left counter: stimpaks; the big screen's: the level.
        bigNumber(frame, X + 126, Y + 282, me.stimpaks, 2);
        if (haveFont) font.draw(frame, X + 22, Y + 288, "Stimpaks", green);
        bigNumber(frame, X + 522, Y + 228, pc.level(), 2);
        // The top tabs: the weapon sets and closing.
        if (haveFont) {
            font.draw(frame, X + 84 - font.textWidth("WEAPONS I") / 2, Y + 10, "WEAPONS I", activeSet == 0 ? amber : green);
            font.draw(frame, X + 194 - font.textWidth("WEAPONS II") / 2, Y + 10, "WEAPONS II", activeSet == 1 ? amber : green);
            font.draw(frame, X + 277 - font.textWidth("CLOSE") / 2, Y + 10, "CLOSE", green);
        }
        // The hero in the big screen, turning slowly as Fallout's own character screen shows him.
        {
            const int fid = me.fid & 0xFFF;
            const int dir = int(SDL_GetTicks() / 900) % 6;
            const int32_t art = int32_t((1u << 24) | (uint32_t(me.weaponArt) << 12) | uint32_t(fid));
            const Frm* f = renderer->objectArt(art);
            if (!f) f = renderer->objectArt(int32_t((1u << 24) | uint32_t(fid)));
            if (f && !f->directions[size_t(dir)].empty()) {
                const FrmFrame& fr = f->directions[size_t(dir)][0];
                blitFrm(frame, fr, X + 493 - fr.width / 2, Y + 168 - fr.height);
            }
            if (haveFont) {
                font.draw(frame, X + 376, Y + 30, "Chosen One", green);
                const std::string b = std::string(build.title).substr(0, std::string(build.title).find(' '));
                font.draw(frame, X + 612 - font.textWidth(b), Y + 30, b, green);
                font.draw(frame, X + 376, Y + 44, "HP " + std::to_string(std::max(0, me.hitPoints)) + "/" + std::to_string(me.maxHitPoints), green);
                font.draw(frame, X + 376, Y + 58, "AC " + std::to_string(me.armorClass), green);
                font.draw(frame, X + 376, Y + 72, "Caps " + std::to_string(caps), green);
                const std::string xp = "XP " + std::to_string(pc.progress().experience);
                font.draw(frame, X + 612 - font.textWidth(xp), Y + 44, xp, green);
                const std::string nx = "Next " + std::to_string(experienceForLevel(pc.level() + 1));
                font.draw(frame, X + 612 - font.textWidth(nx), Y + 58, nx, green);
            }
        }
        // Worn pieces in their places, as Fallout draws them (no turning).
        invSpots.clear();
        const auto& gear = pc.gear();
        int hoverGear = -10;
        int32_t hoverPid = -1;
        for (const FoSlot& sl : foSlots()) {
            const int bx = X + sl.x, by = Y + sl.y;
            if (sl.w < 60) {  // the small accessory sockets: a dark well with a thin olive edge
                for (int yy = 0; yy < sl.h; ++yy)
                    for (int xx = 0; xx < sl.w; ++xx) {
                        const bool edge = xx == 0 || yy == 0 || xx == sl.w - 1 || yy == sl.h - 1;
                        uint8_t* o = &frame.rgb[size_t((by + yy) * kW + bx + xx) * 3];
                        const Rgb c = edge ? Rgb{110, 100, 60} : Rgb{12, 18, 10};
                        o[0] = c.r, o[1] = c.g, o[2] = c.b;
                    }
            }
            int g = wornIn(sl.slot);
            int32_t pid = g >= 0 ? gear[size_t(g)].pid : -1;
            if (g < 0 && sl.slot == kWeapon && pc.wielded() >= 0) g = -2, pid = pc.wielded();
            if (g < 0 && sl.slot == kArmor && pc.worn() >= 0) g = -3, pid = pc.worn();
            if (std::getenv("CANAVERAL_FO_DEBUG") && sl.slot == kWeapon)
                std::fprintf(stderr, "weapon slot: gear %d pid %d art %d held %d\n", g, pid, inventoryArt(pid) != nullptr, held);
            if (pid >= 0) drawItem(frame, pid, g >= 0 ? &gear[size_t(g)] : nullptr, bx, by, sl.w, sl.h, false);
            else if (haveFont && sl.w >= 60) font.draw(frame, bx + sl.w / 2 - font.textWidth(sl.name) / 2, by + sl.h / 2 - 4, sl.name, {0, 120, 0});
            if (mx >= bx && mx < bx + sl.w && my >= by && my < by + sl.h) hoverGear = g, hoverPid = pid;
            invSpots.push_back({bx, by, sl.w, sl.h, g, pid});
        }
        // The pack: five across, two down in the bottom-left box; the wheel scrolls it.
        const auto pack = foPack();
        const int rows = int(pack.size() + 4) / 5;
        foScroll = std::clamp(foScroll, 0, std::max(0, rows - 2));
        for (int k = 0; k < 10; ++k) {
            const size_t idx = size_t(foScroll * 5 + k);
            if (idx >= pack.size()) break;
            const int g = pack[idx];
            const int bx = X + 46 + (k % 5) * 50, by = Y + 346 + (k / 5) * 55;
            drawItem(frame, gear[size_t(g)].pid, &gear[size_t(g)], bx, by, 48, 53, false);
            if (gear[size_t(g)].quality != Quality::Normal && haveFont) font.draw(frame, bx + 2, by + 2, "*", d2::qualityColour(int(gear[size_t(g)].quality)));
            if (mx >= bx && mx < bx + 48 && my >= by && my < by + 53) hoverGear = g, hoverPid = gear[size_t(g)].pid;
            invSpots.push_back({bx, by, 48, 53, g, gear[size_t(g)].pid});
        }
        if (haveFont && rows > 2) font.draw(frame, X + 300, Y + 440, std::to_string(foScroll + 1) + "/" + std::to_string(rows - 1), green);
        // The card: what is under the cursor (or held), described in Fallout's dark ink.
        int show = held >= 0 ? held : hoverGear;
        if (haveFont && (show >= 0 || hoverPid >= 0)) {
            const auto lines = describe(show >= 0 ? &gear[size_t(show)] : nullptr, show >= 0 ? gear[size_t(show)].pid : hoverPid);
            int y = Y + 276;
            for (size_t k = 0; k < lines.size() && y < Y + 432; ++k, y += 13) {
                std::string t = lines[k].first;
                if (t.size() > 44) t = t.substr(0, 44);
                font.draw(frame, X + 356, y, t, k == 0 ? Rgb{120, 20, 10} : dark, {220, 190, 130});
            }
            if (const ItemProto* p = items.byPid(show >= 0 ? gear[size_t(show)].pid : hoverPid); p && y < Y + 420) {
                // Fallout's own description of the base item, wrapped.
                std::string text = p->description, line;
                y += 6;
                for (std::string word; !text.empty() && y < Y + 432;) {
                    const size_t sp2 = text.find(' ');
                    word = text.substr(0, sp2);
                    text = sp2 == std::string::npos ? "" : text.substr(sp2 + 1);
                    if (font.textWidth(line + " " + word) > 270) font.draw(frame, X + 356, y, line, dark, {220, 190, 130}), y += 12, line.clear();
                    line += (line.empty() ? "" : " ") + word;
                }
                if (!line.empty() && y < Y + 432) font.draw(frame, X + 356, y, line, dark, {220, 190, 130});
            }
        }
    }
    // A click on the Fallout menu: the tabs, a worn piece or the pack taken up, a held piece put into its place.
    void falloutMenuClick(int mx, int my) {
        const int X = kFoX, Y = kFoY;
        if (my >= Y && my < Y + 28) {
            if (mx >= X + 18 && mx < X + 150 && activeSet != 0) swapWeapons();
            if (mx >= X + 155 && mx < X + 232 && activeSet != 1) swapWeapons();
            if (mx >= X + 236 && mx < X + 318) foOpen = false;
            return;
        }
        const auto& gear = pc.gear();
        if (held < 0) {
            for (const InvSpot& sp : invSpots)
                if (mx >= sp.x && mx < sp.x + sp.w && my >= sp.y && my < sp.y + sp.h && sp.gear >= 0) {
                    const bool wasWorn = isWorn(sp.gear);
                    pc.unequip(sp.gear);
                    held = sp.gear;
                    if (wasWorn) refreshHero();
                    return;
                }
            return;
        }
        const LootItem& it = gear[size_t(held)];
        for (const FoSlot& sl : foSlots()) {
            if (mx < X + sl.x || mx >= X + sl.x + sl.w || my < Y + sl.y || my >= Y + sl.y + sl.h) continue;
            const bool fits = sl.slot == kWeapon ? (it.slot & kWeapon) != 0
                              : sl.slot == kArmor ? it.armor
                              : sl.slot == kRingSecond ? it.slot == kRing
                                                       : it.slot == sl.slot;
            if (!fits) return;
            const int before = wornIn(sl.slot);
            const bool ok = sl.slot == kWeapon ? pc.wieldGear(held) : sl.slot == kArmor ? pc.wearGear(held) : pc.wearAccessoryIn(held, sl.slot);
            if (!ok) return;
            held = before >= 0 && before != held ? before : -1;
            refreshHero();
            return;
        }
        // Anywhere in the pack box puts it back in the pack.
        if (mx >= X + 40 && mx < X + 300 && my >= Y + 340 && my < Y + 460) held = -1;
    }

    // A click in the inventory, Diablo II's way.
    void inventoryClick(int mx, int my) {
        const int px = kW - 80 - 320, py = 60;
        auto& gear = pc.gear();
        if (held < 0) {  // take a piece up
            for (const InvSpot& sp : invSpots)
                if (mx >= sp.x && mx < sp.x + sp.w && my >= sp.y && my < sp.y + sp.h && sp.gear >= 0) {
                    const bool wasWorn = isWorn(sp.gear);
                    pc.unequip(sp.gear);
                    gridPos.erase(sp.gear);
                    held = sp.gear;
                    if (wasWorn) refreshHero();
                    return;
                }
            return;
        }
        const LootItem& it = gear[size_t(held)];
        // Into a box: it must belong there; what was there comes up on the cursor.
        for (const Box& b : boxes()) {
            if (mx < px + b.x || mx >= px + b.x + b.w || my < py + b.y || my >= py + b.y + b.h) continue;
            const bool fits = b.slot == kWeapon ? (it.slot & kWeapon) != 0
                              : b.slot == kArmor ? it.armor
                              : b.slot == kRingSecond ? it.slot == kRing
                                                      : it.slot == b.slot;
            if (!fits) return;
            const int before = wornIn(b.slot);
            bool ok = b.slot == kWeapon ? pc.wieldGear(held) : b.slot == kArmor ? pc.wearGear(held) : pc.wearAccessoryIn(held, b.slot);
            if (!ok) return;
            held = before >= 0 && before != held ? before : -1;
            refreshHero();
            return;
        }
        // Into the pack: at the cells under the cursor, swapping with a single piece already there.
        const auto [cw, ch] = cells(it);
        const int gx = (mx - px - 18) / 29 - (cw - 1) / 2, gy = (my - py - 255) / 29 - (ch - 1) / 2;
        if (mx < px + 18 || my < py + 255 || gx < 0 || gy < 0 || gx + cw > 10 || gy + ch > 4) return;
        const auto used = placedCells();
        int under = -1;
        for (int a = 0; a < cw; ++a)
            for (int b = 0; b < ch; ++b) {
                const int g = used[size_t(gy + b)][size_t(gx + a)];
                if (g >= 0 && under >= 0 && g != under) return;  // two pieces in the way
                if (g >= 0) under = g;
            }
        gridPos[held] = {gx, gy};
        if (under >= 0) gridPos.erase(under);
        held = under;
    }
    // Dropping the held piece on the ground at the hero's feet.
    void dropHeld() {
        if (held < 0 || !enc) return;
        const LootItem it = pc.drop(held);
        std::map<int, std::pair<int, int>> moved;
        for (const auto& [g, pos] : gridPos) moved[g > held ? g - 1 : g] = pos;
        gridPos = moved;
        for (int& w : weaponSets) w = w == held ? -2 : w > held ? w - 1 : w;
        held = -1;
        drops.push_back(it);
        enc->fight->ground().push_back({enc->fight->critters()[0].tile, it.pid, 1, int(drops.size()) - 1});
    }
    void drawHeld(Image& frame, int mx, int my) {
        if (held < 0) return;
        const auto [cw, ch] = cells(pc.gear()[size_t(held)]);
        drawItem(frame, pc.gear()[size_t(held)].pid, &pc.gear()[size_t(held)], mx - cw * 29 / 2, my - ch * 29 / 2, cw * 29, ch * 29);
    }

    // The character (left, Diablo II's InvChar6 frames 0-3), with SPECIAL in Diablo II's attribute boxes.
    void drawCharacter(Image& frame) {
        const int px = 80, py = 60;
        ui.panel(frame, 0, px, py);
        const Critter& me = enc->fight->critters()[0];
        const Special sp = pc.special();
        auto at = [&](int x, int y, const std::string& t, Rgb c = d2::kWhite, bool small = true) { ui.text(frame, px + x, py + y, t, c, small); };
        auto centred = [&](int x0, int x1, int y, const std::string& t, Rgb c = d2::kWhite) {
            ui.centred(frame, px + (x0 + x1) / 2, py + y, t, c, true);
        };
        centred(12, 181, 13, "Chosen One");
        centred(193, 309, 13, std::string(build.title).substr(0, std::string(build.title).find(' ')));
        centred(10, 53, 36, "Level", d2::kGold);
        centred(10, 53, 50, std::to_string(pc.level()));
        centred(66, 181, 36, "Experience", d2::kGold);
        centred(66, 181, 50, std::to_string(pc.progress().experience));
        centred(192, 309, 36, "Next Level", d2::kGold);
        centred(192, 309, 50, std::to_string(experienceForLevel(pc.level() + 1)));
        const struct { const char* name; Stat s; int y; } stats[] = {
            {"Strength", Stat::Strength, 86}, {"Agility", Stat::Agility, 148}, {"Endurance", Stat::Endurance, 234}, {"Intelligence", Stat::Intelligence, 296}};
        for (const auto& st : stats) {
            centred(10, 74, st.y, st.name, d2::kGold);
            centred(76, 114, st.y, std::to_string(sp[st.s]));
        }
        // The rest of SPECIAL where Diablo II has no boxes.
        at(12, 330, "Perception " + std::to_string(sp[Stat::Perception]), d2::kGold);
        at(12, 348, "Charisma " + std::to_string(sp[Stat::Charisma]), d2::kGold);
        at(12, 366, "Luck " + std::to_string(sp[Stat::Luck]), d2::kGold);
        at(12, 384, "Kills " + std::to_string(kills), d2::kGold);
        auto row = [&](int y, const char* label, const std::string& v, int x1 = 258) {
            at(166, y, label, d2::kGold);
            centred(x1 + 2, 309, y, v);
        };
        {
            std::string w = me.weapon.name;
            const size_t paren = w.find(" (");
            if (paren != std::string::npos) w = w.substr(0, paren);
            ui.centred(frame, px + 235, py + 86, w.substr(0, 22), d2::kGold, true);
        }
        row(110, "Damage", std::to_string(me.weapon.minDamage) + "-" + std::to_string(me.weapon.maxDamage));
        row(148, "Skill", std::to_string(pc.skill(me.weapon.skill)) + "%", 269);
        row(172, "Armor Class", std::to_string(me.armorClass), 269);
        row(196, "Magic Find", std::to_string(magicFindFromLuck(sp[Stat::Luck])) + "%", 269);
        row(234, "Action Pts", std::to_string(int(me.ap)) + "/" + std::to_string(me.maxAp), 229);
        row(258, "Life", std::to_string(std::max(0, me.hitPoints)) + "/" + std::to_string(me.maxHitPoints), 229);
        row(296, "AP a second", std::to_string(int(apPerSecond(me.special) * 10) / 10.0f).substr(0, 3), 229);
        const struct { const char* name; DamageType t; int y; } res[] = {
            {"Fire Resist", DamageType::Fire, 335}, {"Laser Resist", DamageType::Laser, 359}, {"Electric Resist", DamageType::Electrical, 383},
            {"Plasma Resist", DamageType::Plasma, 407}};
        for (const auto& r : res) {
            at(178, r.y, r.name, d2::kGold);
            centred(271, 309, r.y, std::to_string(me.resistance[size_t(r.t)] + me.mods.resistance[size_t(r.t)]) + "%");
        }
    }

    void drawHelp(Image& frame) {
        // Diablo II's own keys.
        const char* lines[] = {"Fallout Canaveral - prototype (Diablo II's keys)",
                               "",
                               "Left click: move / attack (hold to keep going)    Right click: right skill",
                               "Shift: stand still    Ctrl: run    Alt: show items    R: toggle run / walk",
                               "S: skill speed bar (hover a skill and press F1-F8 to bind it)",
                               "F1-F8: skill hotkeys    Mouse wheel: previous / next skill",
                               "1-4: use belt (1: stimpak)",
                               "I or B: inventory    C or A: character    T: skill tree (speed bar for now)",
                               "M: message log  N: clear messages  Space: clear screen  Tab: automap  W: swap weapons",
                               "H: help    Esc: game menu (next encounter, exit)",
                               "",
                               "Elites: blue champions, gold uniques, orange legendary.",
                               "Click to start."};
        const int w = 700, h = 16 * 13 + 30, x = (kW - w) / 2, y = 120;
        ui.shade(frame, x, y, w, h, 40);
        for (int k = 0; k < 13; ++k) ui.centred(frame, kW / 2, y + 14 + k * 16, lines[k], k == 0 ? d2::kGold : d2::kWhite);
    }

    // Diablo II's Esc menu: its entries in its big font, centred; returns the one under the mouse.
    int drawMenu(Image& frame, int mx, int my) {
        const char* entries[] = {"NEXT ENCOUNTER", "SAVE AND EXIT GAME", "RETURN TO GAME"};
        ui.shade(frame, 0, 0, kW, kH, 140);
        int over = -1;
        for (int k = 0; k < 3; ++k) {
            const int y = 200 + k * 60, w = menuFont().width(entries[k]);
            const bool on = my >= y - 6 && my < y + 44 && mx >= kW / 2 - w / 2 - 20 && mx < kW / 2 + w / 2 + 20;
            if (on) over = k;
            menuFont().draw(frame, kW / 2 - w / 2, y, entries[k], on ? d2::kWhite : d2::kGold, ui.pal);
        }
        return over;
    }
    const D2Font& menuFont() const { return ui.big.glyphs.frames.empty() ? ui.exocet : ui.big; }

    // The message log (M): the last thirty lines.
    void drawLog(Image& frame) {
        ui.shade(frame, 20, 20, kW - 40, 470, 50);
        int y = 30;
        for (size_t k = history.size() > 28 ? history.size() - 28 : 0; k < history.size(); ++k, y += 16)
            ui.text(frame, 30, y, history[k].second.substr(0, 95), d2::kWhite);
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
    // Diablo II for the interface: the second argument, the environment, then the usual places.
    std::vector<std::string> d2dirs;
    if (argc > 2) d2dirs.push_back(argv[2]);
    if (const char* e = std::getenv("CANAVERAL_DIABLO2")) d2dirs.push_back(e);
    for (const char* d : {"D:/Diablo II", "C:/Program Files (x86)/Diablo II", "C:/Program Files/Diablo II", "C:/Diablo II",
                          "E:/Diablo II", "../Diablo II"})
        d2dirs.push_back(d);
    if (!game.ui.load(d2dirs)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Fallout Canaveral",
                                 "Diablo II wasn't found (its interface is used for now). Run it with the Fallout 2 folder and "
                                 "the Diablo II folder as its two arguments.", nullptr);
        return 1;
    }
    if (!std::getenv("CANAVERAL_MUTE")) game.openAudio();
    SDL_Window* win = SDL_CreateWindow("Fallout Canaveral (prototype)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kW, kH,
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
    // CANAVERAL_PANELS=1 opens the inventory, character and skill panels in turn for the frames.
    const char* autoEnv = std::getenv("CANAVERAL_AUTO");
    const char* shots = std::getenv("CANAVERAL_SHOTS");
    const bool showPanels = std::getenv("CANAVERAL_PANELS") != nullptr;
    int chosen = autoEnv ? std::clamp(std::atoi(autoEnv) - 1, 0, 7) : -1;
    float autoClock = 0, nextShot = 1.0f;
    int shotCount = 0, mx = 0, my = 0;
    const std::string saved = autoEnv ? "" : Game::savedSummary();
    bool resume = autoEnv && std::getenv("CANAVERAL_RESUME");  // testing: continue the saved character
    while (chosen < 0 && !resume) {
        SDL_Event ev;
        int click = -1;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) return 0;
            if (ev.type == SDL_MOUSEMOTION) mx = ev.motion.x, my = ev.motion.y;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym >= SDLK_1 && ev.key.keysym.sym <= SDLK_8) chosen = ev.key.keysym.sym - SDLK_1;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return 0;
            if (ev.type == SDL_KEYDOWN && (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_c) && !saved.empty()) resume = true;
            if (ev.type == SDL_MOUSEBUTTONDOWN) {
                click = ev.button.y >= 200 ? (ev.button.y - 200) / 40 : -1;
                if (!saved.empty() && ev.button.y >= 160 && ev.button.y < 190) resume = true;
            }
        }
        if (click >= 0 && click < 8) chosen = click;
        std::fill(frame.rgb.begin(), frame.rgb.end(), uint8_t(0));
        game.ui.exocet.draw(frame, kW / 2 - game.ui.exocet.width("FALLOUT CANAVERAL") / 2, 90, "FALLOUT CANAVERAL", d2::kGold, game.ui.pal);
        game.ui.centred(frame, kW / 2, 140, saved.empty() ? "Choose your character" : "Choose your character, or continue:", d2::kWhite);
        if (!saved.empty())
            game.ui.centred(frame, kW / 2, 166, "Continue: " + saved + "  (Enter)", my >= 160 && my < 190 ? d2::kWhite : d2::kGreen);
        const int over = (my - 200) / 40;
        for (int k = 0; k < 8; ++k) {
            const Rgb c = k == over && my >= 200 ? d2::kWhite : d2::kGrey;
            game.ui.centred(frame, kW / 2, 210 + k * 40, std::to_string(k + 1) + ".  " + kBuilds[k].title, c);
            game.ui.centred(frame, kW / 2, 228 + k * 40, kBuilds[k].weapon, d2::kGold, true);
        }
        present();
        SDL_Delay(16);
    }
    if (const char* seed = std::getenv("CANAVERAL_SEED")) game.rng.seed(unsigned(std::atoi(seed)));  // testing
    if (resume ? !game.loadSaved() : !game.makeHero(chosen)) return 1;
    if (!resume) {
        const auto l = game.usable(game.heroCritter());
        for (size_t k = 0; k < l.size() && k < 8; ++k) game.hotkeys[k] = l[k];  // bound in order to start with
        for (size_t k = l.size(); k < 8; ++k) game.hotkeys[k] = AbilityId::Count;
    }
    auto nextEncounter = [&]() {
        if (!game.enc->fight->critters()[0].alive()) {
            game.say("You get back up, patched together. -" + std::to_string(game.caps / 4) + " caps.");
            game.caps -= game.caps / 4;
        }
        game.stimpaks = std::max(game.stimpaks, game.enc->fight->critters()[0].stimpaks);
        game.newEncounter();
    };
    game.newEncounter();
    if (!game.enc) return 1;
    Uint64 last = SDL_GetPerformanceCounter();
    float acc = 0;
    bool running = true;
    while (running) {
        bool leftClick = false, rightClick = false;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT: game.save(); running = false; break;  // Diablo II keeps the character when the game closes
                case SDL_MOUSEMOTION: mx = ev.motion.x, my = ev.motion.y; break;
                case SDL_MOUSEBUTTONDOWN:
                    mx = ev.button.x, my = ev.button.y;
                    if (ev.button.button == SDL_BUTTON_LEFT) leftClick = true;
                    if (ev.button.button == SDL_BUTTON_RIGHT) rightClick = true;
                    break;
                case SDL_MOUSEWHEEL:
                    if (game.foOpen && mx >= Game::kFoX && mx < Game::kFoX + 640 && my >= Game::kFoY && my < Game::kFoY + 480)
                        game.foScroll += ev.wheel.y > 0 ? -1 : 1;  // the Fallout menu's pack
                    else
                        game.selected += ev.wheel.y > 0 ? -1 : 1;
                    break;
                case SDL_KEYDOWN: {
                    // Diablo II's default keys.
                    const SDL_Keycode k = ev.key.keysym.sym;
                    const bool anyPanel = game.gearOpen || game.helpOpen || game.charOpen || game.skillsOpen || game.logOpen || game.foOpen;
                    if (k == SDLK_ESCAPE) {
                        if (game.menuOpen) game.menuOpen = false;
                        else if (anyPanel) game.gearOpen = game.helpOpen = game.charOpen = game.skillsOpen = game.logOpen = game.foOpen = false;
                        else if (!game.enc->fight->critters()[0].alive()) nextEncounter();  // "Press ESC to continue"
                        else game.menuOpen = true;
                        break;
                    }
                    if (game.menuOpen) break;
                    if (k >= SDLK_F1 && k <= SDLK_F8) {
                        const int h = int(k - SDLK_F1);
                        const auto l = game.usable(game.enc->fight->critters()[0]);
                        if (game.skillsOpen && game.skillHover >= 0 && game.skillHover < int(l.size())) {
                            // Binding: the hovered skill takes this key (and leaves any other it had).
                            for (AbilityId& hk : game.hotkeys)
                                if (hk == l[size_t(game.skillHover)]) hk = AbilityId::Count;
                            game.hotkeys[size_t(h)] = l[size_t(game.skillHover)];
                        } else if (game.hotkeys[size_t(h)] != AbilityId::Count) {
                            for (size_t j = 0; j < l.size(); ++j)
                                if (l[j] == game.hotkeys[size_t(h)]) game.selected = int(j);
                        }
                    }
                    if (k == SDLK_1 && !game.enc->fight->quaff(0)) game.say("No stimpaks left.");
                    if (k == SDLK_i || k == SDLK_b) game.foOpen = !game.foOpen;  // the Fallout character menu
                    if (k == SDLK_c || k == SDLK_a) game.foOpen = !game.foOpen;
                    if (k == SDLK_s || k == SDLK_t) game.skillsOpen = !game.skillsOpen;
                    if (k == SDLK_h) game.helpOpen = !game.helpOpen;
                    if (k == SDLK_m) game.logOpen = !game.logOpen;
                    if (k == SDLK_TAB) game.automap = !game.automap;
                    if (k == SDLK_w) game.swapWeapons();
                    if (k == SDLK_n) game.messages.clear();
                    if (k == SDLK_SPACE) game.gearOpen = game.helpOpen = game.charOpen = game.skillsOpen = game.logOpen = game.foOpen = false;
                    if (k == SDLK_r) {
                        game.runToggle = !game.runToggle;
                        game.enc->fight->critter(0).running = game.runToggle;
                    }
                    break;
                }
                default: break;
            }
        }
        if (game.menuOpen && leftClick) {
            Image scratch = frame;
            const int pick = game.drawMenu(scratch, mx, my);
            if (pick == 0) game.menuOpen = false, nextEncounter();
            if (pick == 1) game.save(), running = false;
            if (pick == 2) game.menuOpen = false;
            leftClick = rightClick = false;
        }
        if (game.menuOpen) leftClick = rightClick = false;
        const SDL_Keymod mods = SDL_GetModState();
        const bool shift = mods & KMOD_SHIFT, ctrl = mods & KMOD_CTRL;
        game.showItems = mods & KMOD_ALT;
        game.mouseX = mx, game.mouseY = my;
        const bool leftHeld = !game.menuOpen && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT));
        Skirmish& s = *game.enc->fight;
        Critter& me = s.critter(0);
        me.running = game.runToggle || ctrl;  // Ctrl runs while held, as Diablo II's Run key
        const auto list = game.usable(me);
        if (!list.empty()) game.selected = (game.selected % int(list.size()) + int(list.size())) % int(list.size());
        if (game.helpOpen && (leftClick || rightClick)) {
            game.helpOpen = false;
            leftClick = rightClick = false;
        }
        // Clicks on the interface come first: the panels, the skill choice, the right skill button.
        const bool overFallout = game.foOpen && mx >= Game::kFoX && mx < Game::kFoX + 640 && my >= Game::kFoY && my < Game::kFoY + 480;
        if (overFallout && leftClick) game.falloutMenuClick(mx, my), leftClick = false;
        if (overFallout) rightClick = false;
        const bool overInventory = (game.gearOpen && mx >= kW - 400 && mx < kW - 80 && my >= 60 && my < 492) || overFallout;
        const bool overCharacter = game.charOpen && mx >= 80 && mx < 400 && my >= 60 && my < 492;
        const bool overPanel = my >= Game::kHudY;
        if (leftClick && overPanel) game.hudClick(mx, my), leftClick = false;
        if (leftClick && overInventory) game.inventoryClick(mx, my), leftClick = false;
        // A piece on the cursor clicked onto the world falls at the hero's feet (Diablo II).
        if (leftClick && game.held >= 0 && !overInventory && !(game.charOpen && mx < 400) && my < Game::kHudY) {
            game.dropHeld();
            leftClick = false;
        }
        if ((leftClick || rightClick) && overCharacter) leftClick = rightClick = false;
        if (overPanel) leftClick = rightClick = false;
        const int hover = !overInventory && !overCharacter && !overPanel ? game.critterAt(mx, my) : -1;
        if (autoEnv) {
            if (!showPanels) game.helpOpen = false;
            autoClock += 0.016f;
            if (showPanels) {
                const int phase = int(SDL_GetTicks() / 6000) % 7;
                game.gearOpen = false, game.charOpen = false, game.foOpen = phase == 1 || phase == 2, game.skillsOpen = phase == 3;
                game.menuOpen = phase == 4, game.logOpen = phase == 5, game.helpOpen = phase == 6, game.showItems = true;
                game.automap = phase == 0;
                mx = phase == 1 ? Game::kFoX + 70 : phase == 2 ? Game::kFoX + 250 : phase == 3 ? kW - 165 - 30 : 400, my = phase == 1 ? Game::kFoY + 370 : phase == 2 ? Game::kFoY + 90 : phase == 3 ? kH - 80 : 300;
            }
            // The inventory phase also moves a piece: up from the pack, into the weapon box, back to the pack.
            if (showPanels && game.foOpen && !game.pc.gear().empty()) {
                // The Fallout menu phase: a pack piece taken up, worn if it is a weapon, else put back.
                static int step = 0;
                const int X = Game::kFoX, Y = Game::kFoY;
                if (step == 0 && game.held < 0 && !game.invSpots.empty()) {
                    for (const auto& sp : game.invSpots)
                        if (sp.gear >= 0 && !game.isWorn(sp.gear)) { game.falloutMenuClick(sp.x + 2, sp.y + 2); break; }
                    step = 1;
                } else if (step == 1 && SDL_GetTicks() % 6000 > 3000) {
                    if (game.held >= 0) {
                        if (game.pc.gear()[size_t(game.held)].slot & kWeapon) game.falloutMenuClick(X + 200, Y + 60);
                        else game.falloutMenuClick(X + 100, Y + 400);
                    }
                    step = 2;
                }
            }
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
                    const GroundItem& gi = s.ground().front();
                    me.orderMove = game.pickTile = gi.tile, game.pickPid = gi.pid, game.pickLoot = gi.loot;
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
        if (game.skillsOpen && leftClick) {
            Image scratch = frame;  // the choice's layout, to see which icon was clicked
            const int over = game.drawSkillChoice(scratch, mx, my);
            if (over >= 0) game.selected = over, game.skillsOpen = false, leftClick = false;
        }
        // Holding the left button keeps walking toward the cursor (Diablo II), unless attacking.
        if (leftHeld && !leftClick && !shift && me.fighting() && me.orderAttack < 0 && !game.menuOpen &&
            !(game.gearOpen && mx >= kW - 400) && !(game.charOpen && mx < 400) && !(game.foOpen && mx >= Game::kFoX && mx < Game::kFoX + 640 && my < Game::kFoY + 480) && my < Game::kHudY) {
            const int h = game.hexAt(mx, my);
            if (h >= 0) me.orderMove = h;
        }
        if (me.fighting()) {
            if ((leftClick || leftHeld) && shift && !game.menuOpen && my < kH - 99) {
                // Shift: fire from where you stand (Diablo II), held for as long as the button is: at the foe under the
                // cursor, else the first foe on the line toward it, else into nothing.
                HexGrid g;
                int target = hover >= 0 && s.factions().hostile(me.faction, s.critters()[size_t(hover)].faction) ? hover : -1;
                const int aim = game.hexAt(mx, my);
                if (target < 0 && aim >= 0) {
                    HexPos p = g.posOf(me.tile);
                    for (int k = 0; k < std::max(1, me.weapon.range) && target < 0; ++k) {
                        if (p == g.posOf(aim)) break;
                        p = g.neighbor(p, g.direction(p, g.posOf(aim)));
                        for (size_t j = 1; j < s.critters().size(); ++j)
                            if (s.critters()[j].fighting() && s.critters()[j].tile == g.tileOf(p) &&
                                s.factions().hostile(me.faction, s.critters()[j].faction))
                                target = int(j);
                        if (!me.weapon.ranged) break;  // a blow reaches the next hex only
                    }
                }
                bool struck = false;
                if (s.fireInPlace(0, target, aim, &struck) && !struck && me.weapon.sound)
                    game.play({weaponSoundName('A', me.weapon.sound, 1, 1)}, me.tile);  // a shot into nothing
                leftClick = false;
            }
            if (leftClick) {
                int labelTile = -1;
                for (const auto& l : game.labels)
                    if (mx >= l.x && mx < l.x + l.w && my >= l.y && my < l.y + l.h)
                        labelTile = l.tile, game.pickPid = l.pid, game.pickLoot = l.loot;
                // Or the drop itself under the cursor (its hex).
                if (labelTile < 0 && hover < 0) {
                    const int h = game.hexAt(mx, my);
                    for (const GroundItem& gi : s.ground())
                        if (gi.tile == h) { labelTile = h, game.pickPid = gi.pid, game.pickLoot = gi.loot; break; }
                }
                if (labelTile >= 0) {
                    me.orderAttack = -1, me.orderMove = labelTile;
                    game.pickTile = labelTile;
                } else if (hover >= 0 && s.factions().hostile(me.faction, s.critters()[size_t(hover)].faction)) {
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
        // The simulation in real time, 25 ticks a second (Diablo II keeps running behind its panels).
        const Uint64 now = SDL_GetPerformanceCounter();
        const float dt = std::min(0.25f, float(now - last) / float(SDL_GetPerformanceFrequency()));
        last = now;
        if (!game.menuOpen && !game.helpOpen) acc += dt;  // the game menu pauses, as in single player
        while (acc >= Skirmish::kTick) {
            acc -= Skirmish::kTick;
            s.step();
            game.pickUpClicked();  // only what was clicked (Diablo II: walking over a drop doesn't take it)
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
            game.messages.push_back({float(SDL_GetTicks()) / 1000.0f, t[0] == ' ' ? t.substr(2) : t});
            game.history.push_back(game.messages.back());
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
        if (s.sidesStanding() <= 1 && s.critters()[0].alive()) {
            static const Encounter* announced = nullptr;
            if (announced != game.enc.get()) {
                announced = game.enc.get();
                ++game.encountersWon;
                game.say("The area is clear. Gather the drops, then Esc for the next encounter.");
            }
        }
        // Drawing: the world, then Diablo II's interface over it.
        game.subTick = acc;
        game.drawWorld(frame, hover);
        game.exploreAround();
        if (game.automap) game.drawAutomap(frame);
        if (game.charOpen) game.drawCharacter(frame);
        if (game.gearOpen) game.drawInventory(frame, mx, my);
        if (game.foOpen) game.drawFalloutMenu(frame, mx, my);
        game.drawFalloutHud(frame, mx, my);  // Fallout's bar in place of Diablo II's control panel
        game.skillHover = game.skillsOpen ? game.drawSkillChoice(frame, mx, my) : -1;
        game.drawHeld(frame, mx, my);
        if (game.helpOpen) game.drawHelp(frame);
        if (!s.critters()[0].alive()) {
            game.ui.exocet.draw(frame, kW / 2 - game.ui.exocet.width("YOU HAVE DIED") / 2, 230, "YOU HAVE DIED", d2::kRed, game.ui.pal);
            game.ui.centred(frame, kW / 2, 270, "Press ESC to continue", d2::kWhite);
        }
        if (game.logOpen) game.drawLog(frame);
        if (game.menuOpen) game.drawMenu(frame, mx, my);
        present();
        if (shots) {
            static Uint64 start = SDL_GetTicks64();
            const float t = (SDL_GetTicks64() - start) / 1000.0f;
            if (t >= nextShot) {
                static const float every = std::getenv("CANAVERAL_SHOT_EVERY") ? float(std::atof(std::getenv("CANAVERAL_SHOT_EVERY"))) : 2.0f;
                nextShot += every;
                char name[512];
                std::snprintf(name, sizeof name, "%s/shot%03d.ppm", shots, shotCount++);
                writePpm(frame, name);
            }
            if (t > (std::getenv("CANAVERAL_SECONDS") ? std::atof(std::getenv("CANAVERAL_SECONDS")) : 60.0)) running = false;
        }
    }
    if (std::getenv("CANAVERAL_TEST_SAVE")) game.save();
    SDL_Quit();
    return 0;
}
