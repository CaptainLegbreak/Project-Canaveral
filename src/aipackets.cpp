#include "aipackets.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "protos.h"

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

}  // namespace

bool AiPacketLibrary::parse(const std::string& text) {
    std::istringstream in(text);
    std::string lineText;
    FalloutAiPacket cur;
    bool inSection = false;
    auto flush = [&] {
        if (inSection && cur.number >= 0) packets_[cur.number] = cur;
    };
    while (std::getline(in, lineText)) {
        const size_t semi = lineText.find(';');
        if (semi != std::string::npos) lineText.resize(semi);
        lineText = trim(lineText);
        if (lineText.empty()) continue;
        if (lineText.front() == '[' && lineText.back() == ']') {
            flush();
            cur = FalloutAiPacket{};
            cur.name = lineText.substr(1, lineText.size() - 2);
            inSection = true;
            continue;
        }
        const size_t eq = lineText.find('=');
        if (eq == std::string::npos || !inSection) continue;
        const std::string key = lower(trim(lineText.substr(0, eq))), value = trim(lineText.substr(eq + 1));
        const int n = std::atoi(value.c_str());
        if (key == "packet_num") cur.number = n;
        else if (key == "max_dist") cur.maxDistance = n;
        else if (key == "min_to_hit") cur.minToHit = n;
        else if (key == "min_hp") cur.minHitPoints = n;
        else if (key == "aggression") cur.aggression = n;
        else if (key == "run_away_mode") cur.runAwayMode = lower(value);
        else if (key == "disposition") cur.disposition = lower(value);
        else if (key == "distance") cur.distance = lower(value);
        else if (key == "chem_use") cur.chemUse = lower(value);
        else if (key == "area_attack_mode") cur.areaAttack = lower(value);
        else if (key == "hurt_too_much") cur.hurtTooMuch = lower(value);
        else if (key == "run_start") cur.run.start = n;
        else if (key == "move_start") cur.move.start = n;
        else if (key == "attack_start") cur.attack.start = n;
        else if (key == "miss_start") cur.miss.start = n;
        else if (key == "run_end") cur.run.end = n;
        else if (key == "move_end") cur.move.end = n;
        else if (key == "attack_end") cur.attack.end = n;
        else if (key == "miss_end") cur.miss.end = n;
    }
    flush();
    return !packets_.empty();
}

bool AiPacketLibrary::load(DatArchive& dat) {
    std::vector<uint8_t> b;
    if (!dat.read("DATA\\AI.TXT", &b)) return false;
    if (!parse(std::string(b.begin(), b.end()))) return false;
    if (dat.read("TEXT\\ENGLISH\\GAME\\COMBATAI.MSG", &b)) messages_ = parseMessages(b);
    return true;
}

const FalloutAiPacket* AiPacketLibrary::byNumber(int number) const {
    auto it = packets_.find(number);
    return it == packets_.end() ? nullptr : &it->second;
}

std::string AiPacketLibrary::line(const MessageRange& r, std::mt19937& rng) const {
    if (r.end < r.start) return "";
    std::vector<const std::string*> lines;
    for (auto it = messages_.lower_bound(r.start); it != messages_.end() && it->first <= r.end; ++it)
        if (!it->second.empty()) lines.push_back(&it->second);
    if (lines.empty()) return "";
    std::uniform_int_distribution<size_t> pick(0, lines.size() - 1);
    return *lines[pick(rng)];
}

AiPacket toAiPacket(const FalloutAiPacket& p, int maxHitPoints) {
    AiPacket a;
    // When it runs: Fallout 2's run-away modes, or Fallout 1's hit point floor.
    if (!p.runAwayMode.empty()) {
        static const std::map<std::string, int> left = {
            {"coward", 100},   {"finger_hurts", 90}, {"bleeding", 60}, {"not_feeling_good", 40},
            {"tourniquet", 25}, {"never", 0},        {"none", 0}};
        auto it = left.find(p.runAwayMode);
        a.fleeAtHealthPercent = it != left.end() ? it->second : 25;
        a.fleesWhenOutmatched = a.fleeAtHealthPercent > 25;
    } else if (maxHitPoints > 0) {
        a.fleeAtHealthPercent = std::clamp(100 * p.minHitPoints / maxHitPoints, 0, 100);
        a.fleesWhenOutmatched = a.fleeAtHealthPercent > 25;
    }
    if (p.disposition == "berserk" || p.disposition == "aggressive") a.fleesWhenOutmatched = false;
    if (p.disposition == "berserk") a.fleeAtHealthPercent = 0;
    // Chems.
    if (p.chemUse == "clean") {
        a.stimpakAtHealthPercent = 0;
    } else if (p.chemUse == "stims_when_hurt_little") {
        a.stimpakAtHealthPercent = 75;
    } else if (p.chemUse == "stims_when_hurt_lots") {
        a.stimpakAtHealthPercent = 40;
    } else if (p.chemUse == "sometimes" || p.chemUse == "anytime" || p.chemUse == "always") {
        a.stimpakAtHealthPercent = 60;
        a.usesChems = true;
    }
    // Grenades and bursts: anything but the most careful settings.
    a.usesGrenades = p.areaAttack.empty() || (p.areaAttack != "be_absolutely_sure" && p.areaAttack != "no_pref");
    // Distance.
    if (p.distance == "snipe") a.preferredRange = 10;
    else if (p.distance == "charge") a.preferredRange = 1;
    // Searching: aggressive critters keep looking longer.
    a.searchSeconds = 10.0f + 0.3f * std::clamp(p.aggression, 0, 100);
    return a;
}

}  // namespace canaveral
