#include "loadout.h"

#include <algorithm>

namespace canaveral {

Skill weaponSkill(const ItemProto& w) {
    const WeaponProto& p = w.weapon;
    const bool energy = p.damageType == DamageType::Laser || p.damageType == DamageType::Plasma ||
                        p.damageType == DamageType::Electrical;
    if (p.ammoCapacity == 0) {
        if (p.range1 > 2) return Skill::Throwing;  // rocks, knives and grenades
        if (p.animation == 0) return Skill::Unarmed;  // knuckles, gloves
        return Skill::Melee;
    }
    if (energy) return Skill::EnergyWeapons;
    if (p.animation >= 8) return Skill::BigGuns;  // big guns, miniguns, rocket launchers
    return Skill::SmallGuns;
}

Weapon weaponFrom(const ItemProto& w, const ItemProto* ammo) {
    Weapon out;
    const WeaponProto& p = w.weapon;
    out.name = w.name;
    out.minDamage = p.minDamage;
    out.maxDamage = p.maxDamage;
    out.range = std::max(1, p.range1);
    out.skill = weaponSkill(w);
    out.ranged = out.skill != Skill::Melee && out.skill != Skill::Unarmed;
    out.secondsPerAttack = std::max(1, p.apCost1) * kSecondsPerActionPoint;
    out.damageType = p.damageType;
    out.minStrength = p.minStrength;
    out.animationCode = p.animation;
    if (ammo && ammo->kind == ItemKind::Ammo) {
        out.ammoMultiplier = std::max(1, ammo->ammo.damageMultiplier);
        out.ammoDivisor = std::max(1, ammo->ammo.damageDivisor);
        out.ammoResistance = ammo->ammo.drModifier;
        out.name += " (" + ammo->name + ")";
    }
    return out;
}

void wearArmor(Critter& c, const ItemProto& armor) {
    c.armorClass = c.special[Stat::Agility] + armor.armor.armorClass;
    c.threshold = armor.armor.threshold;
    c.resistance = armor.armor.resistance;
}

std::string applyDrug(Critter& c, const DrugProto& d, std::mt19937& rng) {
    std::string said;
    auto note = [&](const std::string& s) {
        if (!said.empty()) said += ", ";
        said += s;
    };
    auto apply = [&](int stat, int amount) {
        if (stat < 0 || amount == 0) return;
        const std::string sign = amount > 0 ? "+" : "";
        if (stat < kStatCount) {
            const Stat s = static_cast<Stat>(stat);
            c.special[s] = std::clamp(c.special[s] + amount, kStatMin, kStatMax);
            note(std::string(statName(s)) + " " + sign + std::to_string(amount));
        } else if (stat == 9) {
            c.armorClass += amount;
            note("armour class " + sign + std::to_string(amount));
        } else if (stat >= 17 && stat < 17 + kDamageTypes) {
            c.threshold[stat - 17] += amount;
            note(std::string(damageTypeName(DamageType(stat - 17))) + " threshold " + sign + std::to_string(amount));
        } else if (stat >= 24 && stat < 24 + kDamageTypes) {
            c.resistance[stat - 24] += amount;
            note(std::string(damageTypeName(DamageType(stat - 24))) + " resistance " + sign + std::to_string(amount) + "%");
        } else if (stat == 35) {
            const int before = c.hitPoints;
            c.hitPoints = std::clamp(c.hitPoints + amount, 0, c.maxHitPoints);
            note(sign + std::to_string(c.hitPoints - before) + " hit points");
        } else if (stat == 8) {
            // More action points: quicker attacks.
            c.weapon.secondsPerAttack = std::max(0.25f, c.weapon.secondsPerAttack - amount * kSecondsPerActionPoint);
            note("action points " + sign + std::to_string(amount));
        }
        // Radiation, poison and the rest wait for those systems.
    };
    int first = 0;
    if (d.stats[0] == -2) {
        // A random amount between the first two values, to the second stat.
        std::uniform_int_distribution<int> r(std::min(d.immediate[0], d.immediate[1]),
                                             std::max(d.immediate[0], d.immediate[1]));
        apply(d.stats[1], r(rng));
        first = 2;
    }
    for (int i = first; i < 3; ++i) apply(d.stats[i], d.immediate[i]);
    return said.empty() ? "no effect" : said;
}

Critter critterFrom(const CritterProto& p, const CombatTuning& tuning) {
    Critter c;
    c.name = p.name;
    for (int i = 0; i < kStatCount; ++i) c.special.values[i] = std::clamp(p.special[i], kStatMin, kStatMax);
    c.maxHitPoints = c.hitPoints = std::max(1, int(p.maxHitPoints * tuning.enemyHitPoints + 0.5f));
    c.armorClass = p.armorClass;
    c.threshold = p.threshold;
    c.resistance = p.resistance;
    c.experience = p.experience;
    c.fid = p.fid;
    // Its unarmed attack, with the prototype's melee damage and its unarmed skill on top of SPECIAL's.
    c.weapon = Weapon{};
    c.weapon.name = "unarmed";
    c.weapon.minDamage = 1;
    c.weapon.maxDamage = std::max(2, 1 + p.meleeDamage);
    c.weapon.damageType = p.damageType;
    c.weapon.secondsPerAttack = 3 * kSecondsPerActionPoint;
    c.skillBonus = p.skills[int(Skill::Unarmed)];
    // Animals and robots don't use stimpaks or call out; people do (their packets refine this).
    c.packet.callsForHelp = p.bodyType == 0;
    return c;
}

}  // namespace canaveral
