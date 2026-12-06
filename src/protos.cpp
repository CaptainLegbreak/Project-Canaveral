#include "protos.h"

#include "canaveralitems.h"

#include <cctype>

namespace canaveral {

const char* damageTypeName(DamageType t) {
    static const char* const names[] = {"normal", "laser", "fire", "plasma", "electrical", "EMP", "explosion"};
    return int(t) >= 0 && int(t) < kDamageTypes ? names[int(t)] : "?";
}

namespace {

struct Be {
    const std::vector<uint8_t>& d;
    size_t p = 0;
    bool ok = true;
    int32_t i32() {
        if (p + 4 > d.size()) {
            ok = false;
            return 0;
        }
        const uint32_t v = (uint32_t(d[p]) << 24) | (uint32_t(d[p + 1]) << 16) | (uint32_t(d[p + 2]) << 8) | d[p + 3];
        p += 4;
        return int32_t(v);
    }
    uint8_t u8() {
        if (p >= d.size()) {
            ok = false;
            return 0;
        }
        return d[p++];
    }
};

}  // namespace

bool parseItemProto(const std::vector<uint8_t>& data, ItemProto* out) {
    Be r{data};
    ItemProto it;
    it.pid = r.i32();
    const int message = r.i32();
    (void)message;
    it.fid = r.i32();
    r.i32();  // light radius
    r.i32();  // light intensity
    it.flags = uint32_t(r.i32());
    it.extendedFlags = uint32_t(r.i32());
    r.i32();  // script
    it.kind = static_cast<ItemKind>(r.i32());
    r.i32();  // material
    it.size = r.i32();
    it.weight = r.i32();
    it.cost = r.i32();
    it.inventoryFid = r.i32();
    r.u8();  // sound
    if (!r.ok) return false;
    switch (it.kind) {
        case ItemKind::Weapon: {
            WeaponProto& w = it.weapon;
            w.animation = r.i32();
            w.minDamage = r.i32();
            w.maxDamage = r.i32();
            w.damageType = static_cast<DamageType>(r.i32());
            w.range1 = r.i32();
            w.range2 = r.i32();
            w.projectilePid = r.i32();
            w.minStrength = r.i32();
            w.apCost1 = r.i32();
            w.apCost2 = r.i32();
            w.criticalFailure = r.i32();
            w.perk = r.i32();
            w.burstRounds = r.i32();
            w.caliber = r.i32();
            w.ammoPid = r.i32();
            w.ammoCapacity = r.i32();
            w.sound = char(r.u8());
            break;
        }
        case ItemKind::Ammo: {
            AmmoProto& a = it.ammo;
            a.caliber = r.i32();
            a.quantity = r.i32();
            a.acModifier = r.i32();
            a.drModifier = r.i32();
            a.damageMultiplier = r.i32();
            a.damageDivisor = r.i32();
            break;
        }
        case ItemKind::Armor: {
            ArmorProto& a = it.armor;
            a.armorClass = r.i32();
            for (int& v : a.resistance) v = r.i32();
            for (int& v : a.threshold) v = r.i32();
            a.perk = r.i32();
            break;
        }
        case ItemKind::Drug: {
            DrugProto& d = it.drug;
            for (int& v : d.stats) v = r.i32();
            for (int& v : d.immediate) v = r.i32();
            d.delay1 = r.i32();
            for (int& v : d.after1) v = r.i32();
            d.delay2 = r.i32();
            for (int& v : d.after2) v = r.i32();
            d.addictionChance = r.i32();
            break;
        }
        default: break;
    }
    if (!r.ok) return false;
    *out = it;
    return true;
}

std::map<int, std::string> parseMessages(const std::vector<uint8_t>& data) {
    std::map<int, std::string> out;
    size_t p = 0;
    auto field = [&](std::string* s) {
        while (p < data.size() && data[p] != '{') ++p;
        if (p >= data.size()) return false;
        ++p;
        std::string v;
        while (p < data.size() && data[p] != '}') v += char(data[p++]);
        if (p >= data.size()) return false;
        ++p;
        *s = v;
        return true;
    };
    std::string num, sound, text;
    while (field(&num) && field(&sound) && field(&text)) {
        // Text runs over lines in some files; keep it on one.
        for (char& c : text)
            if (c == '\r' || c == '\n') c = ' ';
        out[std::atoi(num.c_str())] = text;
    }
    return out;
}

bool ItemLibrary::load(DatArchive& dat) {
    std::vector<uint8_t> b;
    if (!dat.read("PROTO\\ITEMS\\ITEMS.LST", &b)) return false;
    const std::vector<std::string> files = parseList(b);
    std::map<int, std::string> msgs;
    if (dat.read("TEXT\\ENGLISH\\GAME\\PRO_ITEM.MSG", &b)) msgs = parseMessages(b);
    items_.clear();
    byPid_.clear();
    for (size_t i = 0; i < files.size(); ++i) {
        if (!dat.read("PROTO\\ITEMS\\" + files[i], &b)) continue;
        ItemProto it;
        if (!parseItemProto(b, &it)) continue;
        const int message = int32_t((uint32_t(b[4]) << 24) | (uint32_t(b[5]) << 16) | (uint32_t(b[6]) << 8) | b[7]);
        auto n = msgs.find(message);
        if (n != msgs.end()) it.name = n->second;
        auto d = msgs.find(message + 1);
        if (d != msgs.end()) it.description = d->second;
        byPid_[it.pid] = items_.size();
        items_.push_back(it);
    }
    // Canaveral's own items join Fallout's (canaveralitems.h).
    if (!items_.empty()) addCanaveralItems(*this);
    return !items_.empty();
}

ItemLibrary ItemLibrary::fromList(std::vector<ItemProto> list) {
    ItemLibrary lib;
    lib.items_ = std::move(list);
    for (size_t i = 0; i < lib.items_.size(); ++i) lib.byPid_[lib.items_[i].pid] = i;
    return lib;
}

bool ItemLibrary::add(const ItemProto& p) {
    if (byPid_.count(p.pid)) return false;
    byPid_[p.pid] = items_.size();
    items_.push_back(p);
    return true;
}

const ItemProto* ItemLibrary::byPid(int32_t pid) const {
    auto it = byPid_.find(pid);
    return it == byPid_.end() ? nullptr : &items_[it->second];
}

const ItemProto* ItemLibrary::byName(const std::string& name) const {
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string want = lower(name);
    for (const ItemProto& it : items_)
        if (lower(it.name) == want) return &it;
    return nullptr;
}

bool parseCritterProto(const std::vector<uint8_t>& data, CritterProto* out) {
    Be r{data};
    CritterProto c;
    c.pid = r.i32();
    r.i32();  // name message
    c.fid = r.i32();
    for (int i = 0; i < 5; ++i) r.i32();  // light radius and intensity, flags, extended flags, script
    r.i32();                              // head art
    c.aiPacket = r.i32();
    c.team = r.i32();
    r.i32();  // critter flags
    // Base statistics, then the prototype's bonuses to them: 35 each, in the same order.
    std::array<int, 35> base{}, bonus{};
    for (int& v : base) v = r.i32();
    for (int& v : bonus) v = r.i32();
    for (int& v : c.skills) v = r.i32();
    c.bodyType = r.i32();
    c.experience = r.i32();
    c.killType = r.i32();
    if (!r.ok) return false;
    const int dt = r.i32();
    if (r.ok) c.damageType = static_cast<DamageType>(dt);  // Fallout 2 only
    auto stat = [&](int i) { return base[i] + bonus[i]; };
    for (int i = 0; i < 7; ++i) c.special[i] = stat(i);
    c.maxHitPoints = stat(7);
    c.actionPoints = stat(8);
    c.armorClass = stat(9);
    c.meleeDamage = stat(11);
    c.sequence = stat(13);
    c.criticalChance = stat(15);
    for (int i = 0; i < kDamageTypes; ++i) {
        c.threshold[i] = stat(17 + i);
        c.resistance[i] = stat(24 + i);
    }
    *out = c;
    return true;
}

bool CritterLibrary::load(DatArchive& dat) {
    std::vector<uint8_t> b;
    if (!dat.read("PROTO\\CRITTERS\\CRITTERS.LST", &b)) return false;
    const std::vector<std::string> files = parseList(b);
    std::map<int, std::string> msgs;
    if (dat.read("TEXT\\ENGLISH\\GAME\\PRO_CRIT.MSG", &b)) msgs = parseMessages(b);
    critters_.clear();
    for (const std::string& f : files) {
        if (!dat.read("PROTO\\CRITTERS\\" + f, &b)) continue;
        CritterProto c;
        if (!parseCritterProto(b, &c)) continue;
        const int message = int32_t((uint32_t(b[4]) << 24) | (uint32_t(b[5]) << 16) | (uint32_t(b[6]) << 8) | b[7]);
        auto n = msgs.find(message);
        if (n != msgs.end()) c.name = n->second;
        critters_.push_back(c);
    }
    return !critters_.empty();
}

const CritterProto* CritterLibrary::byName(const std::string& name) const {
    auto lower = [](std::string s) {
        for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    const std::string want = lower(name);
    for (const CritterProto& c : critters_)
        if (lower(c.name) == want) return &c;
    return nullptr;
}

}  // namespace canaveral
