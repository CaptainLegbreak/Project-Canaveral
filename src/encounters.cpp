#include "encounters.h"

#include "balance.h"
#include "hexgrid.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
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

// Splits on commas outside parentheses.
std::vector<std::string> fields(const std::string& s) {
    std::vector<std::string> out;
    int depth = 0;
    std::string cur;
    for (char c : s) {
        if (c == '(') ++depth;
        if (c == ')') depth = std::max(0, depth - 1);
        if (c == ',' && depth == 0) {
            out.push_back(trim(cur));
            cur.clear();
        } else cur += c;
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

// "(2-5)" or "(3)" at the front of s: the range, and s moved past it.
bool range(std::string& s, int* lo, int* hi) {
    s = trim(s);
    if (s.empty() || s[0] != '(') return false;
    const size_t close = s.find(')');
    if (close == std::string::npos) return false;
    const std::string in = s.substr(1, close - 1);
    const size_t dash = in.find('-');
    *lo = std::atoi(in.c_str());
    *hi = dash == std::string::npos ? *lo : std::atoi(in.c_str() + dash + 1);
    s = trim(s.substr(close + 1));
    return true;
}

// key:value with the key compared in lower case.
bool keyed(const std::string& f, const char* key, std::string* value) {
    const size_t colon = f.find(':');
    if (colon == std::string::npos || lower(trim(f.substr(0, colon))) != key) return false;
    *value = trim(f.substr(colon + 1));
    return true;
}

EncounterItem parseItem(std::string v) {
    EncounterItem it;
    range(v, &it.minCount, &it.maxCount);
    const std::string l = lower(v);
    it.wielded = l.find("wielded") != std::string::npos;
    it.pid = std::atoi(v.c_str());
    return it;
}

EncounterCritter parseCritter(const std::string& line) {
    EncounterCritter c;
    for (const std::string& f : fields(line)) {
        std::string v;
        const std::string l = lower(f);
        if (l == "dead") c.dead = true;
        else if (l.compare(0, 3, "if(") == 0 || l.compare(0, 3, "if ") == 0) c.condition = f;
        else if (keyed(f, "ratio", &v)) c.ratio = std::atoi(v.c_str());
        else if (keyed(f, "pid", &v)) c.pid = std::atoi(v.c_str());
        else if (keyed(f, "item", &v)) c.items.push_back(parseItem(v));
        else if (keyed(f, "script", &v)) c.script = std::atoi(v.c_str());
        else if (keyed(f, "distance", &v)) c.distance = std::atoi(v.c_str());
    }
    return c;
}

EncounterEntry parseEntry(const std::string& line) {
    EncounterEntry e;
    for (const std::string& f : fields(line)) {
        std::string v;
        const std::string l = lower(f);
        if (l == "special") e.special = true;
        else if (l.compare(0, 3, "if(") == 0 || l.compare(0, 3, "if ") == 0) e.condition = f;
        else if (keyed(f, "chance", &v)) e.chance = std::atoi(v.c_str());
        else if (keyed(f, "enc", &v)) {
            // "(2-5) Raiders AMBUSH Player" or "(1-2) A AND (3-4) B" or "(2) A FIGHTING (2) B".
            std::string rest = v;
            std::string lr = lower(rest);
            if (lr.find("ambush") != std::string::npos) e.ambush = true;
            if (lr.find("fighting") != std::string::npos) e.fighting = true;
            std::istringstream words(rest);
            std::string w, pending;
            EncounterPart part;
            bool have = false;
            auto flush = [&] {
                if (have && !part.group.empty()) e.parts.push_back(part);
                part = EncounterPart{};
                have = false;
            };
            while (words >> w) {
                const std::string lw = lower(w);
                if (lw == "and") {
                    flush();
                    continue;
                }
                if (lw == "fighting") {
                    // "A FIGHTING B": the groups fight each other; "FIGHTING Player": they go for the player.
                    flush();
                    std::streampos at = words.tellg();
                    std::string next;
                    if (words >> next && lower(next) == "player") {
                        e.ambush = true;
                        e.fighting = false;
                    } else {
                        words.clear();
                        words.seekg(at);
                    }
                    continue;
                }
                if (lw == "ambush") {
                    flush();
                    words >> w;  // "Player"
                    continue;
                }
                if (!w.empty() && w[0] == '(') {
                    flush();
                    range(w, &part.minCount, &part.maxCount);
                    have = true;
                    if (!w.empty()) part.group = w;
                    continue;
                }
                if (!have) have = true;
                if (part.group.empty()) part.group = w;
            }
            flush();
        }
    }
    return e;
}

}  // namespace

bool EncounterLibrary::parse(const std::string& text) {
    std::istringstream in(text);
    std::string raw;
    EncounterGroup* group = nullptr;
    EncounterTable* table = nullptr;
    while (std::getline(in, raw)) {
        const size_t semi = raw.find(';');
        std::string line = trim(semi == std::string::npos ? raw : raw.substr(0, semi));
        if (line.empty()) continue;
        if (line[0] == '[') {
            group = nullptr;
            table = nullptr;
            const size_t close = line.find(']');
            const std::string head = trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1));
            const std::string lh = lower(head);
            if (lh.compare(0, 10, "encounter:") == 0) {
                groups_.push_back(EncounterGroup{});
                group = &groups_.back();
                group->name = trim(head.substr(10));
                byName_[lower(group->name)] = groups_.size() - 1;
            } else if (lh.compare(0, 15, "encounter table") == 0) {
                tables_.push_back(EncounterTable{});
                table = &tables_.back();
            }
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lower(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
        if (group) {
            if (key.compare(0, 5, "type_") == 0) group->critters.push_back(parseCritter(value));
            else if (key == "team_num") group->team = std::atoi(value.c_str());
            else if (key == "position") {
                const auto fs = fields(value);
                if (!fs.empty()) group->position = lower(fs[0]);
                for (size_t i = 1; i < fs.size(); ++i) {
                    std::string v;
                    if (keyed(fs[i], "spacing", &v)) group->spacing = std::atoi(v.c_str());
                    else if (keyed(fs[i], "distance", &v) && std::isdigit(static_cast<unsigned char>(v[0])))
                        group->distance = std::atoi(v.c_str());
                }
            }
        } else if (table) {
            if (key == "lookup_name") table->name = value;
            else if (key == "maps") {
                for (const std::string& m : fields(value)) table->maps.push_back(m);
            } else if (key.compare(0, 4, "enc_") == 0) table->entries.push_back(parseEntry(value));
        }
    }
    return !groups_.empty();
}

const EncounterGroup* EncounterLibrary::group(const std::string& name) const {
    auto it = byName_.find(lower(name));
    return it == byName_.end() ? nullptr : &groups_[it->second];
}

const EncounterTable* EncounterLibrary::table(const std::string& lookupName) const {
    for (const EncounterTable& t : tables_)
        if (lower(t.name) == lower(lookupName)) return &t;
    return nullptr;
}

bool conditionHolds(const std::string& condition, const EncounterContext& ctx, std::mt19937& rng) {
    std::string l = lower(condition);
    // "If (Rand(10%))" is written with a space too.
    for (size_t sp; (sp = l.find("if (")) != std::string::npos;) l.erase(sp + 2, 1);
    size_t at = 0;
    while ((at = l.find("if(", at)) != std::string::npos) {
        // The inside of this If(...), with its parentheses balanced.
        size_t i = at + 3;
        int depth = 1;
        while (i < l.size() && depth > 0) {
            if (l[i] == '(') ++depth;
            if (l[i] == ')') --depth;
            ++i;
        }
        const std::string in = trim(l.substr(at + 3, i - at - 4));
        at = i;
        const size_t open = in.find('('), close = in.find(')');
        if (open == std::string::npos || close == std::string::npos) continue;
        const std::string name = trim(in.substr(0, open)), arg = trim(in.substr(open + 1, close - open - 1));
        if (name == "rand") {
            if (std::uniform_int_distribution<int>(1, 100)(rng) > std::atoi(arg.c_str())) return false;
            continue;
        }
        int value = 0;
        if (name == "player" && arg == "level") value = ctx.playerLevel;
        else if (name == "global") value = ctx.global ? ctx.global(std::atoi(arg.c_str())) : 0;
        else continue;
        std::string rest = trim(in.substr(close + 1));
        std::string op;
        while (!rest.empty() && std::strchr("<>=!", rest[0])) {
            op += rest[0];
            rest.erase(0, 1);
        }
        const int n = std::atoi(trim(rest).c_str());
        bool ok = true;
        if (op == "<") ok = value < n;
        else if (op == ">") ok = value > n;
        else if (op == "==" || op == "=") ok = value == n;
        else if (op == "!=") ok = value != n;
        else if (op == "<=") ok = value <= n;
        else if (op == ">=") ok = value >= n;
        if (!ok) return false;
    }
    return true;
}

std::string mapFileFor(const std::string& mapsTxt, const std::string& lookupName) {
    std::istringstream in(mapsTxt);
    std::string raw;
    bool match = false;
    while (std::getline(in, raw)) {
        const size_t semi = raw.find(';');
        const std::string line = trim(semi == std::string::npos ? raw : raw.substr(0, semi));
        if (line.empty()) continue;
        if (line[0] == '[') {
            match = false;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lower(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
        if (key == "lookup_name") match = lower(value) == lower(lookupName);
        else if (key == "map_name" && match) return value;
    }
    return "";
}

std::vector<int> placeGroup(const EncounterGroup& grp, int count, int playerTile, int distance,
                            const std::function<bool(int)>& open, std::mt19937& rng) {
    HexGrid g;
    std::vector<int> out;
    if (count <= 0 || !g.validTile(playerTile)) return out;
    const HexPos me = g.posOf(playerTile);
    auto free = [&](int t) {
        return g.validTile(t) && t != playerTile && open(t) && std::find(out.begin(), out.end(), t) == out.end();
    };
    // The nearest free hex to a wanted one (searching outward a few rings).
    auto nearestFree = [&](HexPos want) {
        for (int r = 0; r <= 6; ++r)
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const HexPos p{want.x + dx, want.y + dy};
                    if (g.contains(p) && g.distance(p, want) == r && free(g.tileOf(p))) return g.tileOf(p);
                }
        return -1;
    };
    const int spacing = std::max(1, grp.spacing);
    if (grp.position == "surrounding") {
        // Around the player at the distance, the first at a random direction and the rest turned evenly from it.
        const int start = std::uniform_int_distribution<int>(0, kHexDirCount - 1)(rng);
        for (int k = 0; k < count; ++k) {
            const int turn = start * 60 + k * 360 / count;
            const double a = turn * 3.14159265358979 / 180.0;
            // Screen offsets of a hex step, scaled to the distance, then back to the nearest hex.
            const ScreenPos c = g.centerOnScreen(me);
            const ScreenPos want{c.x + int(std::cos(a) * 32 * distance), c.y + int(std::sin(a) * 16 * distance)};
            const HexPos p = g.fromScreen(want);
            const int t = g.contains(p) ? nearestFree(p) : -1;
            if (t >= 0) out.push_back(t);
        }
        return out;
    }
    // Bunched: a leader `distance` away in a random direction, the rest behind and beside it `spacing` apart.
    const HexDir dir = static_cast<HexDir>(std::uniform_int_distribution<int>(0, kHexDirCount - 1)(rng));
    const HexPos lead = g.step(me, dir, distance);
    if (!g.contains(lead)) return out;
    const HexDir back = static_cast<HexDir>((int(dir)) % kHexDirCount);
    const HexDir left = static_cast<HexDir>((int(dir) + 2) % kHexDirCount);
    const HexDir right = static_cast<HexDir>((int(dir) + 4) % kHexDirCount);
    for (int k = 0; k < count; ++k) {
        HexPos p = lead;
        if (k > 0) {
            const int row = (k + 1) / 2;
            p = g.step(p, back, row * spacing);
            p = g.step(p, k % 2 ? left : right, row * spacing);
        }
        const int t = g.contains(p) ? nearestFree(p) : -1;
        if (t >= 0) out.push_back(t);
    }
    return out;
}

SpawnedCritter EncounterLibrary::spawn(const EncounterCritter& c, std::mt19937& rng) {
    SpawnedCritter s;
    s.pid = c.pid;
    s.dead = c.dead;
    s.script = c.script;
    s.distance = c.distance;
    for (const EncounterItem& it : c.items) {
        const int n = std::uniform_int_distribution<int>(std::min(it.minCount, it.maxCount),
                                                         std::max(it.minCount, it.maxCount))(rng);
        if (n <= 0) continue;
        s.items.push_back({it.pid, n});
        if (it.wielded) s.wieldedPid = it.pid;
    }
    return s;
}

int EncounterLibrary::areaLevel(const EncounterTable& t, const std::function<int(int pid)>& levelOf) const {
    double sum = 0;
    int entries = 0;
    for (const EncounterEntry& e : t.entries) {
        double lv = 0;
        int n = 0;
        for (const EncounterPart& part : e.parts)
            if (const EncounterGroup* g = group(part.group))
                for (const EncounterCritter& c : g->critters)
                    if (!c.dead && (uint32_t(c.pid) >> 24) == 1) lv += levelOf(c.pid), ++n;
        if (n) sum += lv / n, ++entries;
    }
    return entries ? stretchAreaLevel(sum / entries) : 1;
}

}  // namespace canaveral
