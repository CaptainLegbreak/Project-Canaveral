#include "loadout.h"

#include "balance.h"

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
    out.sound = p.sound;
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
    const float life = balance().rules == Rules::Diablo2 ? balance().monsterLifePercent / 100.0f : tuning.enemyHitPoints;
    c.maxHitPoints = c.hitPoints = std::max(1, int(p.maxHitPoints * life + 0.5f));
    c.armorClass = p.armorClass;
    c.threshold = p.threshold;
    c.resistance = p.resistance;
    c.experience = p.experience;
    c.level = monsterLevel(p.experience);
    c.kind = creatureKindFromKillType(p.killType);
    c.fid = p.fid;
    // Its unarmed attack, with the prototype's melee damage and its unarmed skill on top of SPECIAL's.
    c.weapon = Weapon{};
    c.weapon.name = "unarmed";
    c.weapon.minDamage = 1;
    c.weapon.maxDamage = std::max(2, 1 + p.meleeDamage);
    c.weapon.damageType = p.damageType;
    c.weapon.secondsPerAttack = 3 * kSecondsPerActionPoint;
    // Its training in every skill: a turret's Big Guns counts when it fires its minigun, not its Unarmed.
    for (int k = 0; k < kSkillCount; ++k) c.training[size_t(k)] = p.skills[size_t(k)];
    // Animals and robots don't use stimpaks or call out; people do (their packets refine this).
    c.packet.callsForHelp = p.bodyType == 0;
    return c;
}

std::vector<std::string> equipFromInventory(Critter& c, const MapObject& placed, const ItemLibrary& items) {
    std::vector<std::string> took;
    const ItemProto *bestWeapon = nullptr, *bestArmor = nullptr, *ammo = nullptr;
    int stims = 0, powder = 0, chems = 0, grenades = 0;
    const ItemProto *stim = nullptr, *chem = nullptr, *grenade = nullptr;
    std::vector<std::pair<const ItemProto*, int>> carried;
    for (const MapObject::Held& h : placed.inventory)
        if (const ItemProto* p = items.byPid(h.object.pid)) {
            carried.push_back({p, std::max(1, h.quantity)});
            // All of it goes in the pack, used or not, except built-in weapons, which die with their owner.
            if (!p->hidden()) c.inventory[p->pid] += std::max(1, h.quantity);
        }
    for (auto& [p, n] : carried) {
        switch (p->kind) {
            case ItemKind::Weapon:
                if (p->weapon.ammoCapacity == 0 && p->weapon.range1 > 2 && p->weapon.damageType == DamageType::Explosion) {
                    grenades += n;
                    grenade = p;
                } else if (p->weapon.minStrength <= c.special[Stat::Strength] + 2 &&
                           (!bestWeapon || p->weapon.maxDamage + p->weapon.minDamage >
                                               bestWeapon->weapon.maxDamage + bestWeapon->weapon.minDamage))
                    bestWeapon = p;
                break;
            case ItemKind::Armor:
                if (!bestArmor || p->armor.armorClass > bestArmor->armor.armorClass) bestArmor = p;
                break;
            case ItemKind::Drug:
                if (p->drug.stats[0] == -2 && p->drug.stats[1] == 35) {  // heals hit points: stimpaks, powder
                    (p->name.find("owder") != std::string::npos ? powder : stims) += n;
                    if (!stim || p->drug.immediate[1] > stim->drug.immediate[1]) stim = p;
                } else if (p->drug.stats[0] >= 0 && p->drug.stats[0] < kStatCount && p->drug.immediate[0] > 0) {
                    // Combat chems raise a stat (Buffout, Psycho, Jet, Mentats); beer and booze don't count.
                    chems += n;
                    chem = p;
                }
                break;
            default: break;
        }
    }
    if (bestWeapon) {
        for (auto& [p, n] : carried)
            if (p->kind == ItemKind::Ammo && p->ammo.caliber == bestWeapon->weapon.caliber) ammo = p;
        c.weapon = weaponFrom(*bestWeapon, ammo);
        c.weaponArt = bestWeapon->weapon.animation;
        took.push_back(c.weapon.name);
    }
    if (bestArmor) {
        wearArmor(c, *bestArmor);
        took.push_back(bestArmor->name);
    }
    if (stim) {
        c.stimpak = stim->drug;
        c.stimpakPid = stim->pid;
        c.stimpaks = c.inventory[stim->pid];  // the kind it reaches for
        (void)stims;
        (void)powder;
        took.push_back(std::to_string(c.stimpaks) + " x " + stim->name);
    }
    if (chem) {
        c.chem = chem->drug;
        c.chemName = chem->name;
        c.chemPid = chem->pid;
        c.chems = chems;
        took.push_back(std::to_string(chems) + " x " + chem->name);
    }
    if (grenade) {
        c.grenade = weaponFrom(*grenade);
        c.grenadePid = grenade->pid;
        c.grenades = grenades;
        took.push_back(std::to_string(grenades) + " x " + grenade->name);
    }
    return took;
}

}  // namespace canaveral
