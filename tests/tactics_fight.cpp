// Canaveral's real-time combat on a Fallout Tactics map with Tactics' own characters: the fight runs on hexes laid
// over the map (tacticsworld.h), each fighter is drawn with a Tactics sprite playing the animation for what it does
// (tacticsanim.h) in its own colours, in Tactics' drawing order, with the cutaway round the squad's leader: the
// Chosen One, a level-6 character with the squad's weapon and metal armour. His kills drop from the item pool
// (treasure.h), their names shown on the ground in their quality's colour. Fighters
// are Fallout 2's critter prototypes with Fallout 2's weapons; frames go to the out folder, five a second.
// Usage: tactics_fight <Fallout 2 folder> <Tactics core folder> <mission .mis path> <out dir> [seconds, default 30]
//        [squad's weapon, default Assault Rifle] [raiders' weapons, comma separated, default Hunting Rifle,10mm SMG,Spear]
#include "../src/dat.h"
#include "../src/character.h"
#include "../src/font.h"
#include "../src/loadout.h"
#include "../src/maprender.h"
#include "../src/monsters.h"
#include "../src/treasure.h"
#include "../src/protos.h"
#include "../src/skirmish.h"
#include "../src/tactics.h"
#include "../src/tacticsanim.h"
#include "../src/tacticsworld.h"
#include "../src/ziparchive.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>
#include <string>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

static std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    if (!master) return 1;
    const std::string core = argv[2], outDir = argv[4];
    const float seconds = argc > 5 ? float(std::atof(argv[5])) : 30.0f;
    const std::string squadWeapon = argc > 6 ? argv[6] : "Assault Rifle";
    std::vector<std::string> raiderWeapons{"Hunting Rifle", "10mm SMG", "Spear"};
    if (argc > 7) {
        raiderWeapons.clear();
        std::stringstream ss(argv[7]);
        for (std::string w; std::getline(ss, w, ',');) raiderWeapons.push_back(w);
    }
    ItemLibrary items;
    items.load(*master);
    CritterLibrary crits;
    crits.load(*master);
    // The map.
    std::string err;
    std::vector<uint8_t> b;
    const std::string mission = lower(argv[3]);
    bool found = false;
    for (const char* bos : {"mis-core_A.bos", "mis-core_B.bos", "mis-core_C.bos", "mis-core_D.bos", "mis-core_E.bos",
                            "Mis-Main_0.bos", "mis-tutor_A.bos"}) {
        auto z = ZipArchive::open(core + "/" + bos, &err);
        if (z && z->read(mission, &b)) {
            found = true;
            break;
        }
    }
    TacticsMap map;
    if (!found || !parseTacticsMap(b, &map, &err)) {
        std::printf("%s: %s\n", mission.c_str(), found ? err.c_str() : "not found");
        return 1;
    }
    auto tiles = ZipArchive::open(core + "/tiles_0.bos", &err);
    auto chars = ZipArchive::open(core + "/spr-character_0.bos", &err);
    if (!tiles || !chars) return 1;
    std::vector<std::unique_ptr<RgbaImage>> art(map.tiles.size());
    std::vector<TacticsTileType> types(map.tiles.size(), TacticsTileType::Unknown);
    std::vector<bool> see(map.tiles.size(), false), invisible(map.tiles.size(), false);
    for (size_t i = 0; i < map.tiles.size(); ++i) {
        std::string name = lower(map.tiles[i]);
        for (char& c : name)
            if (c == '\\') c = '/';
        TacticsTile t;
        if (!tiles->read(name, &b) || !parseTacticsTile(b, name, &t, &err)) continue;
        types[i] = t.type;
        see[i] = t.seeThrough;
        invisible[i] = t.invisible;
        if (!t.invisible) art[i] = std::make_unique<RgbaImage>(drawTacticsTile(t));
    }
    const TacticsWorld world = buildTacticsWorld(map, types, see, invisible);
    const TacticsOccluders occluders = buildTacticsOccluders(map, types);
    HexGrid g;
    int open = 0;
    for (uint8_t bl : world.level.block) open += !(bl & kBlockMove);
    std::printf("%s: %d hexes to walk on\n", mission.c_str(), open);

    // Two open places for the sides: the open hex nearest the map's middle, and one about 14 hexes east of it.
    auto nearestOpen = [&](int from) {
        std::vector<char> seen(size_t(g.tileCount()), 0);
        std::vector<int> q{from};
        seen[size_t(from)] = 1;
        for (size_t k = 0; k < q.size(); ++k) {
            if (!(world.level.block[size_t(q[k])] & kBlockMove)) return q[k];
            for (int d = 0; d < kHexDirCount; ++d) {
                const HexPos p = g.neighbor(g.posOf(q[k]), static_cast<HexDir>(d));
                if (g.contains(p) && !seen[size_t(g.tileOf(p))]) seen[size_t(g.tileOf(p))] = 1, q.push_back(g.tileOf(p));
            }
        }
        return -1;
    };
    const int squadAt = nearestOpen(g.tileOf({g.width() / 2, g.height() / 2}));
    if (squadAt < 0) return 1;
    const int raidersAt = nearestOpen(g.tileOf(g.step(g.posOf(squadAt), HexDir::E, 14)));
    // Fighters: Fallout 2's human prototypes, armed; the squad is the player's side, the raiders their enemies.
    const CritterProto* human = nullptr;
    for (const CritterProto& p : crits.critters())
        if (p.bodyType == 0 && p.maxHitPoints >= 25 && lower(p.name).find("raider") != std::string::npos) {
            human = &p;
            break;
        }
    if (!human)
        for (const CritterProto& p : crits.critters())
            if (p.bodyType == 0 && p.maxHitPoints >= 25) {
                human = &p;
                break;
            }
    if (!human) return 1;
    Factions f = Factions::canaveralDefaults();
    Skirmish s(world.level, f, 11);
    std::mt19937 monsterRng(5);
    // The Chosen One: level 6, the squad's weapon and metal armour, three stimpaks (character.h).
    Critter hero;
    {
        Special sp;
        sp[Stat::Strength] = 7;
        sp[Stat::Agility] = 7;
        sp[Stat::Endurance] = 6;
        sp[Stat::Charisma] = 4;
        sp[Stat::Intelligence] = 6;
        Character pc;
        std::string why;
        const ItemProto* w = items.byName(squadWeapon);
        const Skill skill = w ? weaponFrom(*w).skill : Skill::SmallGuns;
        if (!Character::create("Chosen One", sp, {}, {skill, Skill::Sneak, Skill::Speech}, &pc, &why)) {
            std::printf("hero: %s\n", why.c_str());
            return 1;
        }
        pc.addExperience(experienceForLevel(6));
        pc.raiseSkill(skill, 1000);
        if (w) {
            pc.give(w->pid);
            pc.wield(w->pid);
            if (w->weapon.ammoPid >= 0) pc.give(w->weapon.ammoPid, 120);
        }
        if (const ItemProto* st = items.byName("Stimpak")) pc.give(st->pid, 3);
        if (const ItemProto* a = items.byName("Metal Armor")) {
            pc.give(a->pid);
            pc.wear(a->pid);
        }
        hero = pc.fighting(items);
        hero.name = "Chosen One";
    }
    // His kills' treasure, and the names lying on the ground.
    LootTable lootTable;
    lootTable.load(items);
    TreasurePool treasure;
    treasure.load(items, &lootTable);
    std::mt19937 lootRng(17);
    struct Label {
        int tile;
        std::string text;
        Rgb colour;
    };
    std::vector<Label> labels;
    s.setOnDeath([&](Skirmish& sk, const Critter& dead, int killer) {
        if (dead.character || killer < 0 || !sk.critters()[size_t(killer)].character) return;
        static const Rgb kQ[] = {{210, 210, 210}, {110, 110, 255}, {255, 255, 100}, {255, 160, 40}, {200, 180, 120}};
        for (const TreasureDrop& d : treasure.roll(dead.level, EliteRank(dead.elite), 0, lootRng)) {
            const ItemProto* p = items.byPid(d.pid);
            const std::string text = d.equipment ? d.item.name : std::to_string(d.count) + " " + (p ? p->name : "?");
            labels.push_back({dead.tile, text, d.equipment ? kQ[int(d.item.quality)] : Rgb{200, 200, 200}});
            std::printf("  %s drops %s\n", dead.name.c_str(), text.c_str());
        }
    });
    Font font;
    bool haveFont = false;
    if (master->read("FONT1.FON", &b)) haveFont = parseFon(b, &font);
    struct Look {
        std::string sprite;
        unsigned seed;
    };
    std::vector<Look> looks;
    auto place = [&](int around, int n, int faction, bool squad) {
        std::vector<char> seen(size_t(g.tileCount()), 0);
        std::vector<int> q{around};
        seen[size_t(around)] = 1;
        int added = 0;
        for (size_t k = 0; k < q.size() && added < n; ++k) {
            const int t = q[k];
            bool taken = false;
            for (const Critter& c : s.critters()) taken |= c.tile == t;
            if (!(world.level.block[size_t(t)] & kBlockMove) && !taken && (k % 2 == 0)) {
                // A Diablo II monster (monsters.h): the weapon named only says gunner or brawler and what it is
                // drawn holding; nothing is worn or carried.
                const std::string wname = squad ? squadWeapon : raiderWeapons[size_t(added) % raiderWeapons.size()];
                const ItemProto* w = items.byName(wname);
                const int held = w ? w->weapon.animation : 0;
                Critter c = makeMonster(*human, monsterClassFor(*human, held), monsterRng);
                if (squad && added == 0) c = hero;  // the squad's leader: the player's character
                if (held && c.weaponArt) c.weaponArt = c.weapon.animationCode = held;
                if (!c.weapon.ranged && held && held < 5) c.weapon.animationCode = held;  // a spear, a club
                c.tile = t;
                c.faction = faction;
                c.facing = squad ? HexDir::E : HexDir::W;
                if (!(squad && added == 0)) c.name = std::string(squad ? "Squad " : "Raider ") + std::to_string(added + 1);
                s.add(c);
                looks.push_back({squad ? "sprites/characters/metalmale.spr"
                                       : (added % 3 == 0 ? "sprites/characters/leathermale.spr"
                                                         : added % 3 == 1 ? "sprites/characters/leatherfemale.spr"
                                                                          : "sprites/characters/tribalmale.spr"),
                                 unsigned(s.critters().size()) * 7u});
                ++added;
            }
            for (int d = 0; d < kHexDirCount; ++d) {
                const HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(d));
                if (g.contains(p) && !seen[size_t(g.tileOf(p))]) seen[size_t(g.tileOf(p))] = 1, q.push_back(g.tileOf(p));
            }
        }
    };
    place(squadAt, 4, f.find("Player"), true);
    place(raidersAt, 5, f.find("Raiders"), false);
    std::printf("%zu fighters (%s as monsters), squad drawn with the %s\n", s.critters().size(), human->name.c_str(), squadWeapon.c_str());

    // Sprites.
    std::map<std::string, TacticsSprite> sprites;
    for (const Look& l : looks)
        if (!sprites.count(l.sprite)) {
            TacticsSprite sp;
            if (!chars->read(l.sprite, &b) || !parseTacticsSprite(b, &sp, &err)) {
                std::printf("%s: %s\n", l.sprite.c_str(), err.c_str());
                return 1;
            }
            sprites[l.sprite] = std::move(sp);
        }
    // Where a sprite's feet are in its own frame (the bottom middle of its first standing frame).
    std::map<std::string, std::pair<int, int>> feet;
    for (auto& [name, sp] : sprites) {
        const int si = sp.findSequence(tacticsSequence(sp, TacticsStance::Stand, TacticsAction::Idle, 0));
        const RgbaImage img = si >= 0 ? composeTacticsFrame(sp.collections[size_t(sp.sequences[size_t(si)].collection)], 0, 0)
                                      : RgbaImage{};
        feet[name] = {img.left + img.width / 2, img.top + img.height};
    }
    // The map's pictures, once.
    std::vector<TacticsSceneItem> mapItems;
    std::vector<size_t> mapIndex;
    for (size_t i = 0; i < map.placed.size(); ++i) {
        const RgbaImage* img = art[size_t(map.placed[i].tile)].get();
        if (!img) continue;
        int sx = 0, sy = 0;
        tacticsWorldToScreen(map.placed[i].box.x, map.placed[i].box.y, map.placed[i].box.z, &sx, &sy);
        mapItems.push_back({map.placed[i].box, img, sx + img->left, sy + img->top});
        mapIndex.push_back(i);
    }
    TacticsFader fader;
    const int W = 640, H = 440;
    int frames = 0;
    float camX = 0, camY = 0;
    bool camSet = false;
    const int ticksPerFrame = int(0.2f / Skirmish::kTick + 0.5f);
    for (int tick = 0; float(tick) * Skirmish::kTick < seconds; ++tick) {
        s.step();
        if (tick % ticksPerFrame) continue;
        // Each fighter's place on the map (between hexes while walking) and picture.
        std::vector<RgbaImage> pictures(s.critters().size());
        std::vector<TacticsSceneItem> items2 = mapItems;
        float fx = 0, fy = 0;
        int fighting = 0;
        TacticsBox leaderBox{};
        bool haveLeader = false;
        for (size_t i = 0; i < s.critters().size(); ++i) {
            const Critter& c = s.critters()[i];
            if (c.escaped()) continue;
            ScreenPos at = g.centerOnScreen(g.posOf(c.tile));
            if (c.stepLeft > 0 && c.fromTile >= 0 && c.secondsPerHex > 0) {
                const ScreenPos from = g.centerOnScreen(g.posOf(c.fromTile));
                const float k = c.stepLeft / c.secondsPerHex;
                at.x += int((from.x - at.x) * k);
                at.y += int((from.y - at.y) * k);
            }
            float x, z;
            world.groundAt(float(at.x), float(at.y), &x, &z);
            const int ground = std::max(0, world.groundOf(c.tile));
            const TacticsBox box{int(x) - 2, ground, int(z) - 2, int(x) + 2, ground + 9, int(z) + 2};
            if (c.fighting() && !haveLeader && c.faction == f.find("Player")) leaderBox = box, haveLeader = true;
            // The animation for what it is doing.
            const TacticsSprite& sp = sprites[looks[i].sprite];
            TacticsAction act = TacticsAction::Idle;
            switch (c.animation) {
                case 1: act = TacticsAction::Walk; break;
                case 14: act = TacticsAction::Hit; break;
                case 16: act = TacticsAction::AttackMelee; break;
                case 18: act = TacticsAction::Throw; break;
                case 20: act = c.alive() ? TacticsAction::FallBack : TacticsAction::Die; break;
                case 45: act = TacticsAction::AttackSingle; break;
                default: break;
            }
            if (!c.alive()) act = TacticsAction::Die;
            const std::string seqName = tacticsSequence(sp, TacticsStance::Stand, act, c.weapon.animationCode,
                                                        c.weapon.damageType, false);
            const int si = sp.findSequence(seqName);
            if (si < 0) continue;
            const TacticsSequence& q = sp.sequences[size_t(si)];
            const TacticsCollection& col = sp.collections[size_t(q.collection)];
            std::vector<int> fr;
            for (int v : q.frames)
                if (v >= 0 && v < col.frameCount) fr.push_back(v);
            if (fr.empty()) continue;
            const int n = int(c.animationTime * 15.0f);
            const bool loops = act == TacticsAction::Walk || act == TacticsAction::Idle;
            const int frame = fr[size_t(loops ? n % int(fr.size()) : std::min(n, int(fr.size()) - 1))];
            const int dir = std::min(col.dirCount - 1, tacticsDirFor(c.facing) * col.dirCount / 8);
            const TacticsLookPalettes lp = lookPalettes(col, tacticsLook(looks[i].seed));
            pictures[i] = composeTacticsFrame(col, frame, dir, lp.forCompose());
            int sx = 0, sy = 0;
            tacticsWorldToScreen(int(x), ground, int(z), &sx, &sy);
            const auto ft = feet[looks[i].sprite];
            items2.push_back({box, &pictures[i], sx + pictures[i].left - ft.first, sy + pictures[i].top - ft.second});
            if (c.fighting()) fx += float(sx), fy += float(sy), ++fighting;
        }
        // The cutaway round the squad's first fighter still standing.
        if (haveLeader) {
            fader.step(tacticsCutaway(map, types, occluders, leaderBox), 0.2f);
            for (size_t k = 0; k < mapItems.size(); ++k) {
                items2[k].alpha = fader.at(mapIndex[k]);
                items2[k].inHole = fader.inHole[mapIndex[k]];
            }
        }
        // The camera follows the fight.
        if (fighting) {
            fx /= float(fighting), fy /= float(fighting);
            if (!camSet) camX = fx, camY = fy, camSet = true;
            camX += (fx - camX) / 3, camY += (fy - camY) / 3;
        }
        RgbaImage view;
        view.left = int(camX) - W / 2, view.top = int(camY) - H / 2 - 30;
        view.width = W, view.height = H;
        view.pixels.assign(size_t(W) * H, Rgba{0, 0, 0, 255});
        TacticsSeeThrough hole{};
        if (haveLeader) {
            int sx, sy;
            tacticsWorldToScreen((leaderBox.x + leaderBox.ex) / 2, leaderBox.y + 4, (leaderBox.z + leaderBox.ez) / 2, &sx, &sy);
            hole = {sx, sy, 70};
        }
        drawTacticsScene(view, items2, haveLeader ? &hole : nullptr);
        // What lies on the ground, Diablo II's way: names in their quality's colour, stacked where they fell.
        Image frame;
        frame.width = W, frame.height = H;
        frame.rgb.resize(size_t(W) * H * 3);
        for (size_t k = 0; k < view.pixels.size(); ++k)
            frame.rgb[k * 3] = view.pixels[k].r, frame.rgb[k * 3 + 1] = view.pixels[k].g, frame.rgb[k * 3 + 2] = view.pixels[k].b;
        if (haveFont) {
            std::map<int, int> stack;
            for (const Label& l : labels) {
                float x, z;
                world.hexToWorld(l.tile, &x, &z);
                int sx, sy;
                tacticsWorldToScreen(int(x), std::max(0, world.groundOf(l.tile)), int(z), &sx, &sy);
                const int row = stack[l.tile]++;
                const int px = sx - view.left - font.textWidth(l.text) / 2, py = sy - view.top - 14 - row * (font.height + 2);
                if (px >= 0 && py >= 0 && px + font.textWidth(l.text) < W && py + font.height < H) font.draw(frame, px, py, l.text, l.colour);
            }
        }
        char name[512];
        std::snprintf(name, sizeof name, "%s/t%04d.ppm", outDir.c_str(), frames++);
        std::FILE* out = std::fopen(name, "wb");
        if (!out) return 1;
        std::fprintf(out, "P6\n%d %d\n255\n", W, H);
        std::fwrite(frame.rgb.data(), 1, frame.rgb.size(), out);
        std::fclose(out);
    }
    int squadUp = 0, raidersUp = 0;
    for (const Critter& c : s.critters())
        if (c.fighting()) (c.faction == f.find("Player") ? squadUp : raidersUp)++;
    // What the squad's first fighter did, from the fight's log.
    int shown = 0;
    for (const SkirmishEvent& e : s.log())
        if (e.text.find("Squad 1") != std::string::npos && shown++ < 12) std::printf("  %5.1f %s\n", e.time, e.text.c_str());
    for (const Critter& c : s.critters())
        std::printf("  %s: %d/%d hp, tile %d, animation %d (%.1f s)%s\n", c.name.c_str(), c.hitPoints, c.maxHitPoints, c.tile,
                    c.animation, c.animationTime, c.escaped() ? ", fled" : "");
    std::printf("after %.0f s: squad %d standing, raiders %d standing; %d frames\n", seconds, squadUp, raidersUp, frames);
    return 0;
}
