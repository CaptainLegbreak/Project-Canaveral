// Draws a simulated fight on a real map, frame by frame, with the critters' own art and animations: raiders from the
// install's Raider prototype with its 10mm Pistol against a named critter, as in skirmish_map. Writes a game-sized
// window following the fight (frames five times a second) and prints the fight's log; checks every frame for
// missing art and for fighters out of the window.
// Usage: fight_preview <Fallout folder> <MAP> <out dir> <enemy critter name> [seed] [ambient] [open]
// "open": start on the most open ground reachable from the entrance instead of at the entrance.
#include "../src/dat.h"
#include "../src/font.h"
#include "../src/loadout.h"
#include "../src/maprender.h"
#include "../src/roofs.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critterDat = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    if (!master || !critterDat) return 1;
    const std::string outDir = argv[3];
    const unsigned seed = argc > 5 ? unsigned(std::atoi(argv[5])) : 1;
    const int ambient = argc > 6 ? std::atoi(argv[6]) : kLightMax;
    std::vector<uint8_t> bytes;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read(std::string("MAPS\\") + argv[2], &bytes) || !parseMapTiles(bytes, &map) ||
        !parseMapContents(bytes, map, kinds, &contents))
        return 1;
    const Level level = buildLevel(map, contents);
    const int e = level.entranceElevation;
    const LevelElevation& le = level.elevations[e];
    const LightMap light = computeLights(contents, e, &le, ambient);
    ItemLibrary items;
    items.load(*master);
    CritterLibrary crits;
    crits.load(*master);
    AiPacketLibrary packets;
    packets.load(*master);
    const CritterProto* raiderProto = crits.byName("Raider");
    const CritterProto* enemyProto = crits.byName(argv[4]);
    const ItemProto* pistol = items.byName("10mm Pistol");
    if (!raiderProto || !enemyProto || !pistol) {
        std::printf("missing Raider, %s or 10mm Pistol prototypes\n", argv[4]);
        return 1;
    }
    // Places: raiders by the entrance, the pack about 20 hexes' walk away.
    HexGrid g;
    std::vector<int> dist(g.tileCount(), -1);
    std::deque<int> q{level.entranceTile};
    dist[level.entranceTile] = 0;
    while (!q.empty()) {
        const int t = q.front();
        q.pop_front();
        for (int k = 0; k < kHexDirCount; ++k) {
            const HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(k));
            if (!g.contains(p)) continue;
            const int n = g.tileOf(p);
            if (dist[n] >= 0 || (le.block[n] & kBlockMove)) continue;
            dist[n] = dist[t] + 1;
            q.push_back(n);
        }
    }
    int start = level.entranceTile;
    if (argc > 7 && std::string(argv[7]) == "open") {
        // The reachable hex with the most open ground around it (within 7 hexes), nearest the entrance on ties.
        int best = -1;
        std::vector<uint8_t> cluttered(g.tileCount(), 0);
        for (const MapObject& o : contents.objects[e])
            if (g.validTile(o.tile) && pidType(o.pid) != ObjType::Misc && !(o.flags & 0x08)) cluttered[o.tile] = 1;
        // Hexes over an empty floor square (the black beyond the map's ground) aren't open ground either.
        for (int t = 0; t < g.tileCount(); ++t) {
            const HexPos p = g.posOf(t);
            const auto& sq = map.squares[e];
            if (sq.empty() || sq[size_t(p.y / 2) * FalloutMap::kSquareSize + p.x / 2].floor <= 1) cluttered[t] = 1;
        }
        for (int t = 0; t < g.tileCount(); ++t) {
            if (dist[t] < 0) continue;
            int open = 0;
            const HexPos c = g.posOf(t);
            for (int y = c.y - 8; y <= c.y + 8; ++y)
                for (int x = c.x - 8; x <= c.x + 8; ++x) {
                    const HexPos p{x, y};
                    // Open means walkable and nothing standing on it at all.
                    if (g.contains(p) && g.distance(c, p) <= 7 && dist[g.tileOf(p)] >= 0) open += !cluttered[g.tileOf(p)];
                }
            if (open > best) {
                best = open;
                start = t;
            }
        }
        // Distances from there instead.
        std::fill(dist.begin(), dist.end(), -1);
        dist[start] = 0;
        q.assign(1, start);
        while (!q.empty()) {
            const int t = q.front();
            q.pop_front();
            for (int k = 0; k < kHexDirCount; ++k) {
                const HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(k));
                if (!g.contains(p)) continue;
                const int n = g.tileOf(p);
                if (dist[n] >= 0 || (le.block[n] & kBlockMove)) continue;
                dist[n] = dist[t] + 1;
                q.push_back(n);
            }
        }
        std::printf("open ground at hex %d (%d clear hexes around)\n", start, best);
    }
    std::vector<int> near, far;
    for (int t = 0; t < g.tileCount(); ++t) {
        if (dist[t] >= 1 && dist[t] <= 2) near.push_back(t);
        if (dist[t] >= 16 && dist[t] <= 17) far.push_back(t);
    }
    if (near.empty() || far.size() < 3) return 1;
    std::vector<int> pack{far[0]};
    for (int t : far)
        if (pack.size() < 3 && t != pack[0] && g.distance(g.posOf(t), g.posOf(pack[0])) <= 3) pack.push_back(t);
    while (pack.size() < 3) pack.push_back(far[pack.size()]);

    Factions f = Factions::canaveralDefaults();
    Skirmish s(le, f, seed);
    s.setLight(&light);
    s.setBarks(&packets);
    const int raiderTiles[2] = {start, near[0]};
    const char* raiderNames[2] = {"Raider Jo", "Raider Mag"};
    for (int k = 0; k < 2; ++k) {
        Critter c = critterFrom(*raiderProto, CombatTuning{});
        c.name = raiderNames[k];
        c.faction = f.find("Raiders");
        c.tile = raiderTiles[k];
        c.weapon = weaponFrom(*pistol, items.byName("10mm JHP"));
        c.weaponArt = pistol->weapon.animation;
        c.skillBonus = raiderProto->skills[int(Skill::SmallGuns)];
        // How a raider fights, from its own AI packet; it still carries grenades and chems to use.
        if (const FalloutAiPacket* fp = packets.byNumber(raiderProto->aiPacket)) c.packet = toAiPacket(*fp, c.maxHitPoints);
        c.falloutPacket = raiderProto->aiPacket;
        c.packet.usesGrenades = c.packet.usesChems = true;
        c.packet.preferredRange = std::max(c.packet.preferredRange, 6);
        c.stimpaks = c.chems = c.grenades = 1;
        if (const ItemProto* a = items.byName("Leather Armor")) wearArmor(c, *a);
        if (const ItemProto* d = items.byName("Stimpak")) c.stimpak = d->drug;
        s.add(c);
    }
    for (int k = 0; k < 3; ++k) {
        Critter c = critterFrom(*enemyProto, CombatTuning{});
        c.name = enemyProto->name + " " + std::to_string(k + 1);
        c.faction = f.find("Wildlife");
        c.tile = pack[k];
        c.packet.fleeAtHealthPercent = 20;
        c.packet.callsForHelp = c.packet.fleesWhenOutmatched = false;
        if (const FalloutAiPacket* fp = packets.byNumber(enemyProto->aiPacket)) {
            c.packet = toAiPacket(*fp, c.maxHitPoints);
            c.packet.callsForHelp = false;
            c.packet.usesGrenades = c.packet.usesChems = false;
            c.packet.stimpakAtHealthPercent = 0;
        }
        c.falloutPacket = enemyProto->aiPacket;
        c.secondsPerHex = 0.25f;
        s.add(c);
    }

    // The map's own critters stay out of the picture: only the fight's are drawn.
    MapContents scene = contents;
    auto& objs = scene.objects[e];
    objs.erase(std::remove_if(objs.begin(), objs.end(), [](const MapObject& o) { return pidType(o.pid) == ObjType::Critter; }),
               objs.end());
    const size_t sceneSize = objs.size();
    MapRenderer r(master.get(), critterDat.get());
    // Shouted lines float over the speaker for two seconds, in Fallout's font.
    Font font;
    std::vector<uint8_t> fb;
    const bool haveFont = master->read("FONT1.FON", &fb) && parseFon(fb, &font);
    size_t logSeen = 0;
    struct Floating {
        int speaker;
        std::string text;
        float until;
    };
    std::vector<Floating> floating;
    RenderOptions opt;
    opt.light = &light;
    const int W = 640, H = 380;
    int frames = 0, badFrames = 0, outOfView = 0, missing = 0, fallbacks = 0;
    ScreenPos cam = g.centerOnScreen(g.posOf(start));
    bool started = false;
    float quietSince = 0;
    for (int tick = 0; tick < 25 * 120; ++tick) {
        s.step();
        const bool fighting = s.sidesStanding() > 1;
        // Start drawing a little before the first shot or bite, and stop a few seconds after the end.
        bool engaged = false;
        for (const Critter& c : s.critters()) engaged |= c.meter.state() != Awareness::Unaware;
        if (!started && !engaged) continue;
        started = true;
        if (!fighting) quietSince += Skirmish::kTick;
        if (quietSince > 3.0f) break;
        if (tick % 5) continue;
        // The camera eases toward the middle of everyone still standing.
        int sx = 0, sy = 0, n = 0;
        for (const Critter& c : s.critters())
            if (c.alive() && !c.escaped()) {
                const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
                sx += p.x;
                sy += p.y;
                ++n;
            }
        if (n) {
            cam.x += (sx / n - cam.x) / 3;
            cam.y += (sy / n - cam.y) / 3;
        }
        objs.resize(sceneSize);
        for (const Critter& c : s.critters()) {
            if (c.escaped() || c.fid < 0) continue;
            MapObject o;
            o.tile = c.tile;
            o.pid = int32_t(1u << 24);
            o.rotation = int(c.facing);
            const int weapon = (c.animation <= 1 || (c.animation >= 38 && c.animation <= 47)) ? c.weaponArt : 0;
            o.fid = int32_t((1u << 24) | (uint32_t(c.animation) << 16) | (uint32_t(weapon) << 12) | uint32_t(c.fid & 0xFFF));
            if (const Frm* art = r.objectArt(o.fid)) {
                const int count = int(art->directions[o.rotation].size());
                const int fps = art->fps > 0 ? art->fps : 10;
                int frame = int(c.animationTime * fps);
                // Walking loops; everything else plays once and holds its last frame (a body stays down).
                frame = c.animation == 1 ? frame % std::max(1, count) : std::min(frame, count - 1);
                o.frame = frame;
            }
            // Between hexes while a step is being walked.
            if (c.stepLeft > 0 && c.fromTile >= 0 && c.secondsPerHex > 0) {
                const ScreenPos a = g.centerOnScreen(g.posOf(c.fromTile)), b = g.centerOnScreen(g.posOf(c.tile));
                const float k = c.stepLeft / c.secondsPerHex;
                o.x = int((a.x - b.x) * k);
                o.y = int((a.y - b.y) * k);
            }
            objs.push_back(o);
            const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
            if (std::abs(p.x - cam.x) > W / 2 - 16 || std::abs(p.y - cam.y) > H / 2 - 8) ++outOfView;
        }
        // The camera's "player" is the first raider still standing: roofs over him hide, and walls and scenery in
        // front of him turn see-through (Fallout's egg), so the fight isn't lost behind buildings.
        int focus = level.entranceTile;
        for (int k = 0; k < 2; ++k)
            if (s.critters()[k].alive()) {
                focus = s.critters()[k].tile;
                break;
            }
        opt.hiddenRoofs = hiddenRoofs(map, e, focus);
        opt.eggTile = focus;
        opt.protos = &kinds;
        opt.view = {cam.x - W / 2, cam.y - H / 2, W, H};
        Image img = r.render(map, scene, e, opt);
        for (; logSeen < s.log().size(); ++logSeen)
            if (s.log()[logSeen].speaker >= 0)
                floating.push_back({s.log()[logSeen].speaker, s.log()[logSeen].spoken, s.time() + 2.0f});
        floating.erase(std::remove_if(floating.begin(), floating.end(), [&](const Floating& fl) { return fl.until < s.time(); }),
                       floating.end());
        if (haveFont)
            for (const Floating& fl : floating) {
                const Critter& c = s.critters()[fl.speaker];
                if (c.escaped()) continue;
                const ScreenPos p = g.centerOnScreen(g.posOf(c.tile));
                const int w = font.textWidth(fl.text);
                font.draw(img, p.x - img.origin.x - w / 2, p.y - img.origin.y - 80, fl.text, {255, 255, 120});
            }
        missing += r.missingArt();
        fallbacks += r.animationFallbacks();
        if (r.missingArt()) ++badFrames;
        char name[512];
        std::snprintf(name, sizeof name, "%s/f%04d.ppm", outDir.c_str(), frames++);
        writePpm(img, name);
    }
    for (const auto& ev : s.log()) std::printf("  %6.2f %s\n", ev.time, ev.text.c_str());
    std::printf("%d frames; %d with missing art (%d objects), %d animations drawn standing instead, %d fighter-frames "
                "near or past the window's edge\n",
                frames, badFrames, missing, fallbacks, outOfView);
    return 0;
}
