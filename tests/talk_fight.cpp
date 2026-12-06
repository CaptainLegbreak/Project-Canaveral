// A conversation that turns into a fight, on a living map: finds a character on the map whose own script attacks
// the player for some line of answers (searching the conversation's choices), walks the player over, talks that way,
// and when the script attacks, the speaker's side (the critters on its team) turns hostile and the fight plays out on
// the map with everyone where the world has them. Drawn around the player, checked for missing art.
// Usage: talk_fight <Fallout folder> <MAP> <out dir> [weapon, or none for fists]
#include "../src/aipackets.h"
#include "../src/font.h"
#include "../src/loadout.h"
#include "../src/monsters.h"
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
    std::vector<uint8_t> b;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read(std::string("MAPS\\") + argv[2], &b) || !parseMapTiles(b, &map) || !parseMapContents(b, map, kinds, &contents))
        return 1;
    const int e = map.entranceElevation;
    HexGrid g;
    Special pc;
    pc[Stat::Strength] = 7;
    pc[Stat::Agility] = 7;
    pc[Stat::Endurance] = 6;

    // Search: each scripted character near the entrance, each line of answers up to five deep, in a fresh world, until
    // one ends in an attack.
    int speaker = -1;
    std::vector<int> answers;
    std::vector<std::string> said;
    {
        ScriptWorld scan(*master, map, contents);
        std::vector<int> candidates;
        for (size_t i = 0; i < scan.objects().size(); ++i) {
            const WorldObject& o = scan.objects()[i];
            if (pidType(o.object.pid) == ObjType::Critter && o.scriptIndex >= 0 && o.elevation == e && o.visible)
                candidates.push_back(ScriptWorld::kFirstObject + int(i));
        }
        std::sort(candidates.begin(), candidates.end(), [&](int x, int y) {
            return g.distance(g.posOf(scan.object(x)->tile), g.posOf(map.entranceTile)) <
                   g.distance(g.posOf(scan.object(y)->tile), g.posOf(map.entranceTile));
        });
        for (int who : candidates) {
            std::vector<std::vector<int>> queue{{}};
            for (size_t qi = 0; qi < queue.size() && qi < 400 && speaker < 0; ++qi) {
                const std::vector<int> prefix = queue[qi];
                ScriptWorld w(*master, map, contents);
                w.enterMap();
                w.addPlayer(map.entranceTile, e, -1, pc, Skills(pc));
                size_t turn = 0;
                std::vector<size_t> optionCounts;
                std::vector<WorldEvent> events;
                const auto lines = w.talk(who, [&](const DialogueTurn& t) {
                    optionCounts.push_back(t.options.size());
                    if (turn >= 6) return -1;
                    return turn < prefix.size() ? prefix[turn++] : (turn++, 0);
                }, &events);
                if (lines.empty()) break;
                // Some scripts attack in the conversation, others mark the player an enemy and attack on their next
                // heartbeat: give it a few seconds.
                bool attacked = false;
                for (const WorldEvent& ev : events) attacked |= ev.kind == WorldEvent::Attack;
                if (!attacked) {
                    w.advance(50);
                    for (const auto& at : w.attacks()) attacked |= at.second == ScriptWorld::kPlayer;
                }
                if (attacked) {
                    {
                        speaker = who;
                        answers = prefix;
                        while (answers.size() < turn) answers.push_back(0);
                        said = lines;
                    }
                }
                // Branch on the first turn past the prefix.
                if (prefix.size() < optionCounts.size() && prefix.size() < 5)
                    for (size_t k = 1; k < optionCounts[prefix.size()]; ++k) {
                        std::vector<int> next = prefix;
                        next.push_back(int(k));
                        queue.push_back(next);
                    }
            }
            if (speaker >= 0) break;
        }
    }
    if (speaker < 0) {
        std::printf("%s: nobody here starts a fight from a conversation\n", argv[2]);
        return 1;
    }
    std::printf("%s: a conversation that ends in a fight:\n", argv[2]);
    for (const std::string& s : said) std::printf("  %s\n", s.c_str());

    // The real run: the world, the player, the walk, the talk, then the fight.
    ScriptWorld world(*master, map, contents);
    world.enterMap();
    int32_t heroFid = -1;
    if (critterDat->read("ART\\CRITTERS\\CRITTERS.LST", &b)) {
        const auto names = parseList(b);
        for (const char* want : {"hmwarr", "hmjmps"})
            for (size_t i = 0; i < names.size() && heroFid < 0; ++i)
                if (names[i].compare(0, 6, want) == 0) heroFid = int32_t((1u << 24) | uint32_t(i));
    }
    world.addPlayer(map.entranceTile, e, heroFid, pc, Skills(pc));
    world.walk(ScriptWorld::kPlayer, world.object(speaker)->tile);
    for (int t = 0; t < 600 && g.distance(g.posOf(world.object(ScriptWorld::kPlayer)->tile), g.posOf(world.object(speaker)->tile)) > 1; ++t)
        world.advance(2);
    world.object(ScriptWorld::kPlayer)->walkTo = -1;
    size_t turn = 0;
    std::vector<WorldEvent> events;
    world.talk(speaker, [&](const DialogueTurn&) { return turn < answers.size() ? answers[turn++] : -1; }, &events);

    // Everyone on the speaker's team joins the fight against the player.
    const Level level = buildLevel(map, contents);
    ItemLibrary items;
    items.load(*master);
    CritterLibrary crits;
    crits.load(*master);
    AiPacketLibrary packets;
    packets.load(*master);
    std::map<int32_t, const CritterProto*> byPid;
    for (const CritterProto& c : crits.critters()) byPid[c.pid] = &c;
    Factions f = Factions::canaveralDefaults();
    const int hostile = f.add("Speaker's side");
    const int bystanders = f.add("Bystanders");
    f.setStance(hostile, f.find("Player"), Stance::Hostile);
    Skirmish s(level.elevations[e], f, 3);
    std::mt19937 monsterRng(3);
    s.setBarks(&packets);
    // Fights that start from a conversation are to the knockout, as Fallout's duels are; a fight to the death is the
    // speaker's script's call (not modelled yet).
    s.setNonLethal(true);
    Critter hero;
    hero.name = "Chosen One";
    hero.faction = f.find("Player");
    hero.tile = world.object(ScriptWorld::kPlayer)->tile;
    hero.special = pc;
    hero.maxHitPoints = hero.hitPoints = derive(pc).hitPoints + 3 * hitPointsPerLevel(pc);
    hero.armorClass = pc[Stat::Agility];
    if (const ItemProto* w = items.byName(weaponName)) {
        hero.weapon = weaponFrom(*w);
        hero.weaponArt = w->weapon.animation;
    }
    hero.skillBonus = 40;
    hero.fid = heroFid & 0xFFF;
    hero.packet.fleeAtHealthPercent = 0;
    hero.packet.fleesWhenOutmatched = false;
    hero.packet.callsForHelp = false;
    hero.meter.alarm(world.object(speaker)->tile);
    s.add(hero);
    const int team = world.object(speaker)->object.team;
    int joined = 0;
    for (size_t i = 0; i < world.objects().size(); ++i) {
        const WorldObject& o = world.objects()[i];
        if (pidType(o.object.pid) != ObjType::Critter || o.elevation != e || o.destroyed || !o.visible || o.created) continue;
        auto it = byPid.find(o.object.pid);
        if (it == byPid.end()) continue;
        // A Diablo II monster of its kind (monsters.h): set stats, nothing carried.
        Critter c = makeMonster(*it->second, monsterClassFor(*it->second, carriedWeaponAnimation(o.object, items)), monsterRng);
        c.tile = o.tile;
        const bool isSpeaker = ScriptWorld::kFirstObject + int(i) == speaker;
        // The speaker fights; the rest of its people stay out of it unless the speaker's shouts bring them in (they
        // are only on its side when its script says so: a duel is a duel).
        const bool side = isSpeaker;
        (void)team;
        // Everyone else on the map (people and their animals alike) are bystanders: neutral to all.
        c.faction = side ? hostile : bystanders;
        if (const FalloutAiPacket* fp = packets.byNumber(it->second->aiPacket)) c.packet = toAiPacket(*fp, c.maxHitPoints);
        c.falloutPacket = it->second->aiPacket;
        c.packet.usesGrenades = c.packet.usesChems = false;
        if (isSpeaker) {
            c.meter.alarm(hero.tile);  // the speaker starts it
            c.name += " (the speaker)";
        }
        joined += side;
        s.add(c);
    }
    std::printf("the speaker's side: %d critters\n", joined);
    f.setStance(f.find("Player"), f.find("Settlers"), Stance::Friendly);
    s.factions().setStance(hostile, f.find("Player"), Stance::Hostile);
    s.factions().setStance(f.find("Player"), f.find("Settlers"), Stance::Friendly);

    MapRenderer r(master.get(), critterDat.get());
    RenderOptions opt;
    const int W = 640, H = 380;
    ScreenPos cam = g.centerOnScreen(g.posOf(hero.tile));
    MapContents scene = contents;
    auto& objs = scene.objects[e];
    objs.erase(std::remove_if(objs.begin(), objs.end(), [](const MapObject& o) { return pidType(o.pid) == ObjType::Critter; }),
               objs.end());
    const size_t base = objs.size();
    int frames = 0, missing = 0;
    float quiet = 0;
    for (int tick = 0; tick < 25 * 90; ++tick) {
        s.step();
        bool fighting = false;
        for (const Critter& c : s.critters())
            fighting |= c.fighting() && c.meter.state() == Awareness::Alerted && c.target >= 0 &&
                        s.critters()[size_t(c.target)].fighting();
        if (!fighting || !s.critters()[0].fighting()) quiet += Skirmish::kTick;
        else quiet = 0;
        if (quiet > 3.0f) break;
        if (tick % 5) continue;
        const Critter& me = s.critters()[0];
        const ScreenPos hp = g.centerOnScreen(g.posOf(me.tile));
        cam.x += (hp.x - cam.x) / 3;
        cam.y += (hp.y - cam.y) / 3;
        objs.resize(base);
        for (const Critter& c : s.critters()) {
            if (c.escaped() || c.fid < 0) continue;
            MapObject o;
            o.tile = c.tile;
            o.pid = int32_t(1u << 24);
            o.rotation = int(c.facing);
            int anim = c.animation;
            if (anim == 16 && c.weaponArt > 0 && c.weaponArt < 5) anim = 41;
            const int weapon = (anim <= 1 || (anim >= 38 && anim <= 47)) ? c.weaponArt : 0;
            o.fid = int32_t((1u << 24) | (uint32_t(anim) << 16) | (uint32_t(weapon) << 12) | uint32_t(c.fid & 0xFFF));
            if (const Frm* art = r.objectArt(o.fid)) {
                const int count = int(art->directions[o.rotation].size());
                const int fps = art->fps > 0 ? art->fps : 10;
                int frame = int(c.animationTime * fps);
                frame = (c.animation == 1 || c.animation == 19) ? frame % std::max(1, count) : std::min(frame, count - 1);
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
        Image img = r.render(map, scene, e, opt);
        missing += r.missingArt();
        char name[512];
        std::snprintf(name, sizeof name, "%s/f%04d.ppm", argv[3], frames++);
        writePpm(img, name);
    }
    for (const auto& ev : s.log()) std::printf("  %6.2f %s\n", ev.time, ev.text.c_str());
    std::printf("the Chosen One %s with %d of %d hit points; %d frames, %d objects without art\n",
                s.critters()[0].beaten ? "is beaten" : s.critters()[0].alive() ? "stands" : "falls", std::max(0, s.critters()[0].hitPoints),
                s.critters()[0].maxHitPoints, frames, missing);
    return 0;
}
