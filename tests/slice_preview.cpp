// A first playable slice, played by a script: the player arrives at a map's entrance while the map lives on its own
// scripts, walks (around walls) to the nearest character with something to say, and talks: the conversation runs from
// the game's own script, its lines floating over the speakers in Fallout's font. Drawn five times a second, following
// the player, with every frame checked for missing art.
// Usage: slice_preview <Fallout folder> <MAP> <out dir> [Intelligence] [seconds after the talk]
#include "../src/font.h"
#include "../src/maprender.h"
#include "../src/roofs.h"
#include "../src/scriptworld.h"

#include <cstdio>
#include <cstdlib>
#include <set>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critters = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    if (!master || !critters) return 1;
    const int intelligence = argc > 4 ? std::atoi(argv[4]) : 6;
    const int after = argc > 5 ? std::atoi(argv[5]) : 4;
    std::vector<uint8_t> b;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read(std::string("MAPS\\") + argv[2], &b) || !parseMapTiles(b, &map) || !parseMapContents(b, map, kinds, &contents))
        return 1;
    const int e = map.entranceElevation;
    HexGrid g;

    // The hero's art: the tribal of Fallout 2 if there is one, else the vault jumpsuit.
    int32_t heroFid = -1;
    if (critters->read("ART\\CRITTERS\\CRITTERS.LST", &b)) {
        const auto names = parseList(b);
        for (const char* want : {"hmwarr", "hmjmps"})
            for (size_t i = 0; i < names.size() && heroFid < 0; ++i)
                if (names[i].compare(0, 6, want) == 0) heroFid = int32_t((1u << 24) | uint32_t(i));
    }
    Special pc;
    pc[Stat::Intelligence] = intelligence;
    ScriptWorld world(*master, map, contents);
    world.enterMap();
    world.addPlayer(map.entranceTile, e, heroFid, pc, Skills(pc));

    // The nearest character with a conversation, by walking distance.
    const Level level = buildLevel(map, contents);
    int target = -1, best = 1 << 30;
    for (size_t i = 0; i < world.objects().size(); ++i) {
        const WorldObject& o = world.objects()[i];
        if (pidType(o.object.pid) != ObjType::Critter || o.scriptIndex < 0 || o.elevation != e || !o.visible) continue;
        const int d = g.distance(g.posOf(o.tile), g.posOf(map.entranceTile));
        if (d >= best || d > 60) continue;
        // Has a talk_p_proc? Talking to a throwaway world answers it without touching this one.
        ScriptWorld probe(*master, map, contents);
        probe.addPlayer(map.entranceTile, e, heroFid, pc, Skills(pc));
        if (probe.talk(ScriptWorld::kFirstObject + int(i), [](const DialogueTurn&) { return 0; }).empty()) continue;
        best = d;
        target = ScriptWorld::kFirstObject + int(i);
    }
    if (target < 0) {
        std::printf("nobody to talk to near the entrance\n");
        return 1;
    }

    MapRenderer r(master.get(), critters.get());
    Font font;
    const bool haveFont = master->read("FONT1.FON", &b) && parseFon(b, &font);
    RenderOptions opt;
    const int W = 640, H = 380;
    ScreenPos cam = g.centerOnScreen(g.posOf(map.entranceTile));
    struct Line {
        int who;
        std::string text;
    };
    std::vector<Line> lines;
    size_t lineAt = 0;
    float lineTime = 0;
    bool talked = false;
    std::vector<std::string> transcript;
    int frames = 0, missing = 0, afterFrames = 0;
    world.walk(ScriptWorld::kPlayer, world.objects()[size_t(target - ScriptWorld::kFirstObject)].tile);
    for (int f = 0; f < 5 * 120; ++f) {
        WorldObject* hero = world.object(ScriptWorld::kPlayer);
        WorldObject& npc = *world.object(target);
        // Arrived next to the speaker: stop and talk (once).
        if (!talked && g.distance(g.posOf(hero->tile), g.posOf(npc.tile)) <= 1) {
            hero->walkTo = -1;
            hero->object.rotation = int(g.direction(g.posOf(hero->tile), g.posOf(npc.tile)));
            npc.object.rotation = int(g.direction(g.posOf(npc.tile), g.posOf(hero->tile)));
            // Like a curious player: an answer not chosen before, else the last one (usually goodbye), and done after
            // a dozen turns.
            std::set<std::string> asked;
            int turns = 0;
            transcript = world.talk(target, [&](const DialogueTurn& t) {
                if (++turns > 12) return -1;
                for (size_t k = 0; k < t.options.size(); ++k)
                    if (asked.insert(t.options[k].text).second) return int(k);
                return int(t.options.size()) - 1;
            });
            for (const std::string& s : transcript)
                lines.push_back({s.rfind("> ", 0) == 0 ? ScriptWorld::kPlayer : target, s.rfind("> ", 0) == 0 ? s.substr(2) : s});
            talked = true;
        }
        if (talked && lineAt >= lines.size() && ++afterFrames > after * 5) break;
        if (f) world.advance(2);
        hero = world.object(ScriptWorld::kPlayer);
        // Draw: everything where the world has it; walkers walking.
        MapContents scene;
        for (const WorldObject& o : world.objects()) {
            if (o.destroyed || !o.visible || o.elevation != e || o.object.fid <= 0) continue;
            MapObject m = o.object;
            m.tile = o.tile;
            m.flags &= ~0x01;
            if (pidType(m.pid) == ObjType::Critter && o.walkTo >= 0) {
                m.fid = int32_t((uint32_t(m.fid) & ~0x00FF0000u) | (1u << 16));
                const int next = o.pathAt < o.path.size() ? o.path[o.pathAt] : o.walkTo;
                if (g.validTile(next) && next != o.tile) m.rotation = int(g.direction(g.posOf(o.tile), g.posOf(next)));
                m.frame = (f * 2) % 8;
            }
            scene.objects[e].push_back(m);
        }
        const ScreenPos hp = g.centerOnScreen(g.posOf(hero->tile));
        cam.x += (hp.x - cam.x) / 4;
        cam.y += (hp.y - cam.y) / 4;
        opt.hiddenRoofs = hiddenRoofs(map, e, hero->tile);
        opt.eggTile = hero->tile;
        opt.protos = &kinds;
        opt.view = {cam.x - W / 2, cam.y - H / 2, W, H};
        Image img = r.render(map, scene, e, opt);
        missing += r.missingArt();
        // The current line of the conversation, over whoever says it.
        if (talked && lineAt < lines.size() && haveFont) {
            const Line& l = lines[lineAt];
            const WorldObject* who = l.who == ScriptWorld::kPlayer ? hero : world.object(target);
            const ScreenPos p = g.centerOnScreen(g.posOf(who->tile));
            // Long lines wrap at about 40 characters.
            std::vector<std::string> wrapped;
            std::string cur, word;
            for (size_t k = 0; k <= l.text.size(); ++k) {
                const char c = k < l.text.size() ? l.text[k] : ' ';
                if (c != ' ') {
                    word += c;
                    continue;
                }
                if (word.empty()) continue;
                if (cur.size() + word.size() + 1 > 40 && !cur.empty()) {
                    wrapped.push_back(cur);
                    cur.clear();
                }
                cur += (cur.empty() ? "" : " ") + word;
                word.clear();
            }
            if (!cur.empty()) wrapped.push_back(cur);
            const Rgb colour = l.who == ScriptWorld::kPlayer ? Rgb{120, 255, 120} : Rgb{255, 255, 120};
            for (size_t k = 0; k < wrapped.size(); ++k) {
                const int w = font.textWidth(wrapped[k]);
                font.draw(img, p.x - img.origin.x - w / 2,
                          p.y - img.origin.y - 80 - int(wrapped.size() - k) * (font.height + 2), wrapped[k], colour);
            }
            lineTime += 0.2f;
            if (lineTime >= 1.0f + 0.06f * float(l.text.size())) {
                ++lineAt;
                lineTime = 0;
            }
        }
        char name[512];
        std::snprintf(name, sizeof name, "%s/s%04d.ppm", argv[3], frames++);
        writePpm(img, name);
    }
    std::printf("%s: walked to %s, talked:\n", argv[2], world.objects()[size_t(target - ScriptWorld::kFirstObject)].scriptIndex >= 0 ? "a character" : "?");
    for (const std::string& s : transcript) std::printf("  %s\n", s.c_str());
    std::printf("%d frames, %d objects without art, %zu script errors\n", frames, missing, world.errors().size());
    return 0;
}
