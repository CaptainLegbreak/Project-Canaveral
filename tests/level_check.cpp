// Turns every map in a Fallout install into level data and checks it: the entrance hex is walkable, and the area the
// player can walk to from the entrance is the same whether it is found with Fallout's own hex neighbours or with the
// engine's axial grid (square-grid steps with the two diagonals turned off). Counts exits and where they lead.
// Usage: level_check <Fallout folder>
#include "../src/dat.h"
#include "../src/falloutmap.h"
#include "../src/level.h"
#include "../src/mapobjects.h"

#include <cstdio>
#include <deque>
#include <memory>
#include <string>

using namespace canaveral;

static std::unique_ptr<DatArchive> openMaster(const std::string& dir) {
    for (const char* f : {"MASTER.DAT", "master.dat"}) {
        auto dat = DatArchive::open(dir + "/" + f);
        if (dat) return dat;
    }
    return nullptr;
}

// Walkable hexes reached from `start` with Fallout's neighbours; returns how many, marks `seen` per tile.
static size_t floodHex(const LevelElevation& le, int start, std::vector<uint8_t>* seen) {
    HexGrid g;
    seen->assign(g.tileCount(), 0);
    std::deque<int> q{start};
    (*seen)[start] = 1;
    size_t n = 0;
    while (!q.empty()) {
        int t = q.front();
        q.pop_front();
        ++n;
        for (int d = 0; d < kHexDirCount; ++d) {
            HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(d));
            if (!g.contains(p)) continue;
            int nt = g.tileOf(p);
            if ((*seen)[nt] || (le.block[nt] & kBlockMove)) continue;
            (*seen)[nt] = 1;
            q.push_back(nt);
        }
    }
    return n;
}

// The same flood on the engine's axial grid, with the square grid's eight steps minus (+1,+1) and (-1,-1).
static size_t floodAxial(const std::vector<uint8_t>& coll, int start, std::vector<uint8_t>* seen) {
    const int w = Level::kHexWidth, h = Level::kAxialHeight;
    HexGrid g;
    AxialHex a = toAxial(g.posOf(start));
    seen->assign(size_t(w) * h, 0);
    std::deque<std::pair<int, int>> q{{a.q, a.r + Level::kAxialROffset}};
    (*seen)[size_t(q.front().second) * w + q.front().first] = 1;
    static const int steps[6][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, -1}, {-1, 1}};
    size_t n = 0;
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop_front();
        ++n;
        for (auto& s : steps) {
            int nx = x + s[0], ny = y + s[1];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            size_t i = size_t(ny) * w + nx;
            if ((*seen)[i] || coll[i]) continue;
            (*seen)[i] = 1;
            q.push_back({nx, ny});
        }
    }
    return n;
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    auto dat = openMaster(argv[1]);
    if (!dat) {
        std::printf("no master.dat in %s\n", argv[1]);
        return 1;
    }
    ProtoKinds kinds(dat.get());
    std::vector<uint8_t> bytes;
    int maps = 0, levels = 0, blockedEntrance = 0, mismatched = 0;
    size_t exits = 0, worldExits = 0, blockedHexes = 0, reached = 0;
    for (const std::string& name : dat->names()) {
        if (name.compare(0, 5, "MAPS\\") != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".MAP") != 0)
            continue;
        ++maps;
        FalloutMap m;
        MapContents c;
        if (!dat->read(name, &bytes) || !parseMapTiles(bytes, &m) || !parseMapContents(bytes, m, kinds, &c)) continue;
        Level level = buildLevel(m, c);
        ++levels;
        for (int e = 0; e < FalloutMap::kElevations; ++e) {
            const LevelElevation& le = level.elevations[e];
            if (!le.present) continue;
            for (uint8_t b : le.block) blockedHexes += (b & kBlockMove) != 0;
            for (const LevelExit& x : le.exits) {
                ++exits;
                worldExits += x.destMap < 0;
            }
        }
        const int e = level.entranceElevation;
        if (e < 0 || e >= FalloutMap::kElevations || !level.elevations[e].present ||
            !HexGrid().validTile(level.entranceTile))
            continue;
        const LevelElevation& le = level.elevations[e];
        if (le.block[level.entranceTile] & kBlockMove) {
            if (++blockedEntrance <= 5) std::printf("  %s: entrance hex %d is blocked\n", name.c_str(), level.entranceTile);
            continue;
        }
        std::vector<uint8_t> hexSeen, axSeen;
        size_t a = floodHex(le, level.entranceTile, &hexSeen);
        size_t b = floodAxial(level.axialCollision(e), level.entranceTile, &axSeen);
        bool same = a == b;
        HexGrid g;
        for (int t = 0; same && t < g.tileCount(); ++t) {
            AxialHex ax = toAxial(g.posOf(t));
            if (hexSeen[t] != axSeen[size_t(ax.r + Level::kAxialROffset) * Level::kHexWidth + ax.q]) same = false;
        }
        if (!same && ++mismatched <= 5) std::printf("  %s: walkable area differs (%zu hex, %zu axial)\n", name.c_str(), a, b);
        reached += a;
    }
    std::printf("%s: %d maps, %d levels; %zu blocked hexes, %zu exits (%zu to the world map); %zu hexes walkable from "
                "the entrances; %d blocked entrances, %d maps where the axial grid walks differently\n",
                argv[1], maps, levels, blockedHexes, exits, worldExits, reached, blockedEntrance, mismatched);
    return mismatched ? 1 : 0;
}
