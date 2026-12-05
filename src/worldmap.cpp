#include "worldmap.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace canaveral {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, sep)) out.push_back(trim(cur));
    return out;
}

// Calls f(section, key, value) for every key=value line, comments (;) removed.
template <class F>
void eachLine(const std::string& text, F f) {
    std::istringstream in(text);
    std::string raw, section;
    while (std::getline(in, raw)) {
        const size_t semi = raw.find(';');
        const std::string line = trim(semi == std::string::npos ? raw : raw.substr(0, semi));
        if (line.empty()) continue;
        if (line[0] == '[') {
            const size_t close = line.find(']');
            section = lower(trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        f(section, lower(trim(line.substr(0, eq))), trim(line.substr(eq + 1)));
    }
}

int terrainOf(const std::string& s) {
    const std::string l = lower(s);
    if (l == "mountain") return int(Terrain::Mountain);
    if (l == "city") return int(Terrain::City);
    if (l == "ocean") return int(Terrain::Ocean);
    return int(Terrain::Desert);
}

}  // namespace

bool WorldMap::parse(const std::string& worldmapTxt, const std::string& cityTxt) {
    std::map<std::string, int> frequency = {{"forced", 100}, {"none", 0}};
    int tilesAcross = 4;
    struct Pending {
        int tile, x, y;
        WorldSquare s;
        std::string chance[3];
    };
    std::vector<Pending> pending;
    int maxTile = -1;
    eachLine(worldmapTxt, [&](const std::string& section, const std::string& key, const std::string& value) {
        if (section == "data") {
            if (key == "terrain_types") {
                for (const std::string& part : split(value, ',')) {
                    const size_t colon = part.find(':');
                    if (colon != std::string::npos)
                        costs_[terrainOf(part.substr(0, colon))] = std::max(1, std::atoi(part.c_str() + colon + 1));
                }
            } else if (!value.empty() && value.back() == '%') frequency[key] = std::atoi(value.c_str());
        } else if (section == "tile data") {
            if (key == "num_horizontal_tiles") tilesAcross = std::max(1, std::atoi(value.c_str()));
        } else if (section.compare(0, 5, "tile ") == 0 && std::isdigit(static_cast<unsigned char>(section[5]))) {
            if (key == "walk_mask_name") {
                const size_t tile = size_t(std::atoi(section.c_str() + 5));
                if (maskNames_.size() <= tile) maskNames_.resize(tile + 1);
                maskNames_[tile] = value;
                return;
            }
            const size_t us = key.find('_');
            if (us == std::string::npos || !std::isdigit(static_cast<unsigned char>(key[0]))) return;
            const auto f = split(value, ',');
            if (f.size() < 5) return;
            Pending p;
            p.tile = std::atoi(section.c_str() + 5);
            p.x = std::atoi(key.c_str());
            p.y = std::atoi(key.c_str() + us + 1);
            p.s.terrain = Terrain(terrainOf(f[0]));
            for (int k = 0; k < 3; ++k) p.chance[k] = lower(f[size_t(2 + k)]);
            if (f.size() > 5 && lower(f[5]) != "none") p.s.table = f[5];
            maxTile = std::max(maxTile, p.tile);
            pending.push_back(p);
        }
    });
    if (maxTile < 0) return false;
    tilesAcross_ = tilesAcross;
    width_ = tilesAcross * kTileSquaresX;
    height_ = (maxTile / tilesAcross + 1) * kTileSquaresY;
    squares_.assign(size_t(width_) * size_t(height_), WorldSquare{});
    for (Pending& p : pending) {
        if (p.x < 0 || p.x >= kTileSquaresX || p.y < 0 || p.y >= kTileSquaresY) continue;
        for (int k = 0; k < 3; ++k) {
            auto it = frequency.find(p.chance[k]);
            p.s.chance[k] = it == frequency.end() ? 0 : it->second;
        }
        const int sx = (p.tile % tilesAcross) * kTileSquaresX + p.x, sy = (p.tile / tilesAcross) * kTileSquaresY + p.y;
        squares_[size_t(sy) * size_t(width_) + size_t(sx)] = p.s;
    }
    WorldArea* current = nullptr;
    std::string currentSection;
    eachLine(cityTxt, [&](const std::string& section, const std::string& key, const std::string& value) {
        if (section.compare(0, 5, "area ") != 0) return;
        if (section != currentSection) {
            currentSection = section;
            areas_.push_back(WorldArea{});
            current = &areas_.back();
        }
        if (key == "area_name") current->name = value;
        else if (key == "world_pos") {
            const auto xy = split(value, ',');
            if (xy.size() >= 2) {
                current->x = std::atoi(xy[0].c_str());
                current->y = std::atoi(xy[1].c_str());
            }
        } else if (key == "start_state") current->startsKnown = lower(value) == "on";
    });
    return true;
}

const WorldSquare* WorldMap::square(int sx, int sy) const {
    if (sx < 0 || sy < 0 || sx >= width_ || sy >= height_) return nullptr;
    return &squares_[size_t(sy) * size_t(width_) + size_t(sx)];
}

const WorldArea* WorldMap::area(const std::string& name) const {
    for (const WorldArea& a : areas_)
        if (lower(a.name) == lower(name)) return &a;
    return nullptr;
}

int WorldMap::loadWalkMasks(const std::function<bool(const std::string&, std::vector<uint8_t>*)>& read) {
    masks_.assign(maskNames_.size(), {});
    int loaded = 0;
    for (size_t t = 0; t < maskNames_.size(); ++t)
        if (!maskNames_[t].empty() && read(maskNames_[t], &masks_[t])) ++loaded;
    return loaded;
}

bool WorldMap::water(int px, int py) const {
    constexpr int tileW = kTileSquaresX * kSquarePixels, tileH = kTileSquaresY * kSquarePixels, rowBytes = 44;
    if (px < 0 || py < 0 || px >= width_ * kSquarePixels || py >= height_ * kSquarePixels) return true;  // off the map
    const size_t tile = size_t((py / tileH) * tilesAcross_ + px / tileW);
    if (tile >= masks_.size() || masks_[tile].empty()) return false;
    const int x = px % tileW, y = py % tileH;
    const size_t at = size_t(y) * rowBytes + size_t(x / 8);
    return at < masks_[tile].size() && ((masks_[tile][at] >> (7 - x % 8)) & 1);
}

bool WorldMap::clearLine(int x0, int y0, int x1, int y1) const {
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    for (int i = 0; i <= n; i += 2) {
        const int x = n ? x0 + (x1 - x0) * i / n : x0, y = n ? y0 + (y1 - y0) * i / n : y0;
        if (water(x, y)) return false;
    }
    return !water(x1, y1);
}

std::vector<std::pair<int, int>> WorldMap::route(int x0, int y0, int x1, int y1) const {
    if (clearLine(x0, y0, x1, y1)) return {{x1, y1}};
    // A* over 10-pixel cells, eight ways, then pulled tight: a waypoint is kept only where a straight line would
    // cross water.
    constexpr int cell = 10;
    const int cw = width_ * kSquarePixels / cell, ch = height_ * kSquarePixels / cell;
    auto id = [&](int cx, int cy) { return cy * cw + cx; };
    auto open = [&](int cx, int cy) {
        return cx >= 0 && cy >= 0 && cx < cw && cy < ch && !water(cx * cell + cell / 2, cy * cell + cell / 2);
    };
    const int sx = std::clamp(x0 / cell, 0, cw - 1), sy = std::clamp(y0 / cell, 0, ch - 1);
    const int gx = std::clamp(x1 / cell, 0, cw - 1), gy = std::clamp(y1 / cell, 0, ch - 1);
    std::vector<float> cost(size_t(cw) * size_t(ch), 1e30f);
    std::vector<int> from(size_t(cw) * size_t(ch), -1);
    using Node = std::pair<float, int>;
    std::vector<Node> heap;
    auto h = [&](int cx, int cy) { return std::hypot(float(cx - gx), float(cy - gy)); };
    cost[size_t(id(sx, sy))] = 0;
    heap.push_back({h(sx, sy), id(sx, sy)});
    bool found = false;
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<Node>());
        const int cur = heap.back().second;
        heap.pop_back();
        const int cx = cur % cw, cy = cur / cw;
        if (cx == gx && cy == gy) {
            found = true;
            break;
        }
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                const int nx = cx + dx, ny = cy + dy;
                // The start and goal cells may sit on the shore's mask edge: let the walk leave and reach them.
                if (!open(nx, ny) && !(nx == gx && ny == gy)) continue;
                const float c = cost[size_t(cur)] + ((dx && dy) ? 1.4142f : 1.0f);
                if (c >= cost[size_t(id(nx, ny))]) continue;
                cost[size_t(id(nx, ny))] = c;
                from[size_t(id(nx, ny))] = cur;
                heap.push_back({c + h(nx, ny), id(nx, ny)});
                std::push_heap(heap.begin(), heap.end(), std::greater<Node>());
            }
    }
    if (!found) return {};
    std::vector<std::pair<int, int>> cells;
    for (int c = id(gx, gy); c >= 0; c = from[size_t(c)]) cells.push_back({(c % cw) * cell + cell / 2, (c / cw) * cell + cell / 2});
    std::reverse(cells.begin(), cells.end());
    cells.back() = {x1, y1};
    std::vector<std::pair<int, int>> out;
    std::pair<int, int> at{x0, y0};
    size_t k = 0;
    while (k < cells.size()) {
        size_t far = k;
        while (far + 1 < cells.size() && clearLine(at.first, at.second, cells[far + 1].first, cells[far + 1].second)) ++far;
        out.push_back(cells[far]);
        at = cells[far];
        k = far + 1;
    }
    return out;
}

int dayPart(int minuteOfDay) {
    const int m = ((minuteOfDay % 1440) + 1440) % 1440;
    if (m >= 6 * 60 && m < 12 * 60) return 0;
    if (m >= 12 * 60 && m < 18 * 60) return 1;
    return 2;
}

const EncounterEntry* rollTable(const EncounterTable& t, const EncounterContext& ctx, std::mt19937& rng) {
    int roll = std::uniform_int_distribution<int>(1, 100)(rng);
    for (const EncounterEntry& en : t.entries) {
        if (!conditionHolds(en.condition, ctx, rng)) continue;
        if ((roll -= en.chance) > 0) continue;
        return en.parts.empty() ? nullptr : &en;
    }
    return nullptr;
}

JourneyStop travel(const WorldMap& map, const EncounterLibrary& encounters, int x0, int y0, int x1, int y1,
                   const TravelOptions& opt, const EncounterContext& ctx, std::mt19937& rng) {
    JourneyStop stop;
    double x = x0, y = y0, minutes = 0;
    int lastSx = x0 / WorldMap::kSquarePixels, lastSy = y0 / WorldMap::kSquarePixels;
    // Around the sea, then one pixel at a time: the pace (and so the clock) follows the terrain underfoot.
    const auto way = map.route(x0, y0, x1, y1);
    if (way.empty()) {
        stop.x = x0;
        stop.y = y0;
        stop.unreachable = true;
        return stop;
    }
    std::vector<std::pair<double, double>> points;
    double ax = x0, ay = y0;
    for (const auto& [wx, wy] : way) {
        const int n = std::max(1, int(std::ceil(std::hypot(wx - ax, wy - ay))));
        for (int i = 1; i <= n; ++i) points.push_back({ax + (wx - ax) * i / n, ay + (wy - ay) * i / n});
        ax = wx;
        ay = wy;
    }
    const int steps = int(points.size());
    for (int i = 1; i <= steps; ++i) {
        const WorldSquare* here = map.squareAt(int(x), int(y));
        const int cost = here ? map.cost(here->terrain) : 1;
        minutes += 60.0 * cost / std::max(0.1f, opt.pixelsPerHour);
        x = points[size_t(i - 1)].first;
        y = points[size_t(i - 1)].second;
        const int sx = int(x) / WorldMap::kSquarePixels, sy = int(y) / WorldMap::kSquarePixels;
        if (sx == lastSx && sy == lastSy) continue;
        lastSx = sx;
        lastSy = sy;
        const WorldSquare* entered = map.square(sx, sy);
        if (!entered || entered->table.empty() || i == steps) continue;
        const int part = dayPart(opt.startMinuteOfDay + int(minutes));
        if (std::uniform_int_distribution<int>(1, 100)(rng) > entered->chance[part]) continue;
        const EncounterTable* table = encounters.table(entered->table);
        if (!table) continue;
        const EncounterEntry* e = rollTable(*table, ctx, rng);
        if (!e) continue;
        if (opt.avoidChance > 0 && std::uniform_int_distribution<int>(1, 100)(rng) <= opt.avoidChance) continue;
        stop.minutes = int(minutes);
        stop.x = int(x);
        stop.y = int(y);
        stop.table = table->name;
        stop.encounter = e;
        return stop;
    }
    stop.minutes = int(minutes);
    stop.x = x1;
    stop.y = y1;
    return stop;
}

}  // namespace canaveral
