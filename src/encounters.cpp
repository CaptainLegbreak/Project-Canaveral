#include "encounters.h"

#include <algorithm>
#include <cctype>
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

}  // namespace canaveral
