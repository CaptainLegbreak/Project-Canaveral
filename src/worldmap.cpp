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
    const double length = std::hypot(double(x1 - x0), double(y1 - y0));
    int lastSx = x0 / WorldMap::kSquarePixels, lastSy = y0 / WorldMap::kSquarePixels;
    // One pixel at a time: the pace (and so the clock) follows the terrain underfoot.
    const int steps = int(std::ceil(length));
    for (int i = 1; i <= steps; ++i) {
        const WorldSquare* here = map.squareAt(int(x), int(y));
        const int cost = here ? map.cost(here->terrain) : 1;
        minutes += 60.0 * cost / std::max(0.1f, opt.pixelsPerHour);
        x = x0 + (x1 - x0) * double(i) / steps;
        y = y0 + (y1 - y0) * double(i) / steps;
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
