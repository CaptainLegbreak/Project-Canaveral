// Writes the loot catalogue (docs/CANAVERAL_LOOT.md) from the tables in lootdata.cpp: every affix family and tier,
// every legendary effect, every unique with its base, level, powers and the game it comes from.
// Usage: loot_catalog > docs/CANAVERAL_LOOT.md
#include "../src/loot.h"

#include <cstdio>
#include <map>
#include <set>

using namespace canaveral;

static std::string props(const std::vector<ItemProperty>& ps) {
    LootItem it;
    it.properties = ps;
    std::string out;
    for (const std::string& l : it.describe()) out += (out.empty() ? "" : "; ") + l;
    return out;
}

static std::string slots(int s) {
    if (s == kAnySlot) return "any";
    std::vector<std::string> parts;
    if ((s & kWeapon) == kWeapon) parts.push_back("weapons");
    else if (s & kMelee) parts.push_back("melee");
    else if (s & kRanged) parts.push_back("ranged");
    if (s & kArmor) parts.push_back("armour");
    if ((s & kAccessory) == kAccessory) parts.push_back("accessories");
    else
        for (int b : {kHead, kNeck, kHand, kFeet, kCharm, kRing})
            if (s & b) parts.push_back(slotName(b));
    std::string out;
    for (const std::string& p : parts) out += (out.empty() ? "" : ", ") + p;
    return out;
}

// What a unique is worn as, from its base's name (the catalogue has no install to look the prototype up in).
static std::string kindOf(const std::string& base) {
    auto has = [&](const char* k) { return base.find(k) != std::string::npos; };
    if (has("Shades")) return "Head";
    if (has("Tags") || has("Locket") || has("Necklace")) return "Neck";
    if (has("Watch") || has("Pip Boy") || has("Gloves")) return "Hand";
    if (has("Key Ring")) return "Ring";
    if (has("Talisman") || has("Pin")) return "Charm";
    if (has("Spectacles")) return "Head";
    if (has("Boots")) return "Feet";
    if (has("Badge")) return "Charm";
    if (has("Armor") || has("Robe") || has("Jacket")) return "Armour";
    return "Weapon";
}

int main() {
    std::printf("# Canaveral loot catalogue\n\n");
    std::printf("Generated from `canaveral/src/lootdata.cpp` by `loot_catalog`; the rules are in `canaveral/src/loot.h`.\n\n");
    std::printf("Qualities, as Diablo II's: **Normal** (white), **Magic** (blue: a prefix and/or a suffix), **Rare** (yellow: 3-6 "
                "affixes and a made-up name), **Legendary** (orange: one Fallout 4 / 76 starred effect and 1-3 affixes), "
                "**Unique** (gold: a named piece from the series with fixed powers). Weapons, armour and five accessory slots drop: "
                "Head (hats and glasses), Neck, Hand (gloves, Pip-Boys, watches), Feet, Charm and two Rings, on Fallout 2's own items "
                "(the Key Ring's icon stands in for rings); accessories are Magic, Rare or "
                "Unique, as Diablo II's jewellery is. An affix appears only on drops from monsters "
                "of its level or deeper; each item takes one affix per family.\n\n");
    // Affixes by family.
    std::map<int, std::vector<const Affix*>> families;
    for (const Affix& a : affixList()) families[a.family].push_back(&a);
    std::printf("## Affixes (%zu)\n\n", affixList().size());
    for (int pass = 0; pass < 2; ++pass) {
        std::printf("### %s\n\n| Name | Level | Gives | Appears on |\n|---|---|---|---|\n", pass == 0 ? "Prefixes" : "Suffixes");
        for (auto& [fam, list] : families)
            for (const Affix* a : list) {
                if (a->prefix != (pass == 0)) continue;
                std::vector<ItemProperty> ps;
                ItemProperty lo{a->property, a->lo, a->dhi > 0 ? a->dlo : a->lo}, hi{a->property, a->hi, a->dhi > 0 ? a->dhi : a->hi};
                std::string gives = props({lo});
                if (a->hi != a->lo || a->dhi != a->dlo) gives += " to " + props({hi});
                if (a->second != Property::Count) {
                    gives += "; " + props({{a->second, a->lo2, a->lo2}});
                    if (a->hi2 != a->lo2) gives += " to " + props({{a->second, a->hi2, a->hi2}});
                }
                std::printf("| %s | %d | %s | %s |\n", a->name, a->level, gives.c_str(), slots(a->slots).c_str());
            }
        std::printf("\n");
    }
    std::printf("## Legendary effects (%zu)\n\n| Star | From | Gives | Appears on |\n|---|---|---|---|\n", legendaryList().size());
    for (const LegendaryEffect& e : legendaryList())
        std::printf("| %s | %s | %s | %s |\n", e.name, e.source, props(e.properties).c_str(), slots(e.slots).c_str());
    std::printf("\n");
    // Uniques by game.
    const char* order[] = {"Fallout", "Fallout 2", "Fallout 3", "New Vegas", "Fallout 4", "Fallout 76"};
    std::printf("## Uniques (%zu)\n\n", uniqueList().size());
    for (const char* game : order) {
        std::printf("### From %s\n\n| Unique | Slot | Built on | Level | Powers | What it is |\n|---|---|---|---|---|---|\n", game);
        for (const UniqueItem& u : uniqueList())
            if (u.source == game)
                std::printf("| %s | %s | %s | %d | %s | %s |\n", u.name.c_str(), kindOf(u.base).c_str(), u.base.c_str(), u.level,
                            props(u.properties).c_str(), u.lore.c_str());
        std::printf("\n");
    }
    return 0;
}
