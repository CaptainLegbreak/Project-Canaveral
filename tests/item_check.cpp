// Reads every item prototype in an install and lists the weapons, ammunition, armour and drugs.
// Usage: item_check <Fallout folder> [kind: weapon|ammo|armor|drug|critter]
#include "../src/protos.h"

#include <cstdio>
#include <cstring>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::unique_ptr<DatArchive> dat;
    for (const char* f : {"MASTER.DAT", "master.dat"})
        if (!dat) dat = DatArchive::open(std::string(argv[1]) + "/" + f);
    if (!dat) return 1;
    ItemLibrary lib;
    if (!lib.load(*dat)) {
        std::printf("no item prototypes\n");
        return 1;
    }
    int counts[8] = {}, unnamed = 0, odd = 0;
    for (const ItemProto& it : lib.items()) {
        if (int(it.kind) >= 0 && int(it.kind) < 8) ++counts[int(it.kind)];
        if (it.name.empty()) ++unnamed;
        if (it.kind == ItemKind::Weapon && (it.weapon.minDamage > it.weapon.maxDamage || it.weapon.maxDamage > 500)) ++odd;
    }
    std::printf("%zu items: %d armour, %d containers, %d drugs, %d weapons, %d ammo, %d misc, %d keys; %d unnamed, %d "
                "weapons with odd damage\n",
                lib.items().size(), counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], unnamed,
                odd);
    const char* kind = argc > 2 ? argv[2] : "weapon";
    if (!std::strcmp(kind, "critter")) {
        CritterLibrary crit;
        crit.load(*dat);
        int named = 0;
        for (const CritterProto& c : crit.critters()) named += !c.name.empty();
        std::printf("%zu critters, %d named\n", crit.critters().size(), named);
        for (const CritterProto& c : crit.critters())
            std::printf("  %-28s HP %3d  AC %2d  S%d P%d E%d A%d  unarmed+%d  XP %4d  team %d  packet %d\n", c.name.c_str(),
                        c.maxHitPoints, c.armorClass, c.special[0], c.special[1], c.special[2], c.special[5],
                        c.skills[3], c.experience, c.team, c.aiPacket);
        return 0;
    }
    for (const ItemProto& it : lib.items()) {
        if (!std::strcmp(kind, "weapon") && it.kind == ItemKind::Weapon)
            std::printf("  %-28s %3d-%-3d %-10s range %2d  AP %d  ST %d  ammo %d\n", it.name.c_str(), it.weapon.minDamage,
                        it.weapon.maxDamage, damageTypeName(it.weapon.damageType), it.weapon.range1, it.weapon.apCost1,
                        it.weapon.minStrength, it.weapon.ammoCapacity);
        else if (!std::strcmp(kind, "ammo") && it.kind == ItemKind::Ammo)
            std::printf("  %-28s x%d/%d  DR %+d  AC %+d\n", it.name.c_str(), it.ammo.damageMultiplier,
                        it.ammo.damageDivisor, it.ammo.drModifier, it.ammo.acModifier);
        else if (!std::strcmp(kind, "armor") && it.kind == ItemKind::Armor)
            std::printf("  %-28s AC %2d  normal %d/%d%%  laser %d/%d%%  fire %d/%d%%\n", it.name.c_str(), it.armor.armorClass,
                        it.armor.threshold[0], it.armor.resistance[0], it.armor.threshold[1], it.armor.resistance[1],
                        it.armor.threshold[2], it.armor.resistance[2]);
        else if (!std::strcmp(kind, "drug") && it.kind == ItemKind::Drug)
            std::printf("  %-28s stats %d %d %d  by %d %d %d\n", it.name.c_str(), it.drug.stats[0], it.drug.stats[1],
                        it.drug.stats[2], it.drug.immediate[0], it.drug.immediate[1], it.drug.immediate[2]);
    }
    return 0;
}
