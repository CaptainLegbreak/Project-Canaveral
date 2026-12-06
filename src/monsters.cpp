#include "monsters.h"

#include <algorithm>

#include "balance.h"

namespace canaveral {

const char* monsterClassName(MonsterClass c) {
    static const char* kNames[] = {"Brawler", "Gunner", "Beast", "Insect", "Mutant", "Ghoul", "Robot", "Deathclaw",
                                   "Plant"};
    return c < MonsterClass::Count ? kNames[int(c)] : "?";
}

namespace {

using D = DamageType;
// Resistances in Fallout's damage order: normal, laser, fire, plasma, electrical, EMP, explosion. Life at level 1 is
// set so a level-matched character's weapon kills a common monster in two or three hits, as in Diablo II's Normal.
const MonsterStats kStats[] = {
    // Brawler: raiders, thugs and tribals with fists, knives and clubs.
    {MonsterClass::Brawler, 14, 20, 3, 8, false, 1, 1.0f, D::Normal, Skill::Melee, 50, 10, {0, 0, 0, 0, 0, 0, 0}, 0,
     0.33f, 2},
    // Gunner: anyone who shoots.
    {MonsterClass::Gunner, 12, 18, 5, 11, true, 8, 1.5f, D::Normal, Skill::SmallGuns, 55, 8, {0, 0, 0, 0, 0, 0, 0}, 0,
     0.35f, 7},
    // Beast: dogs, rats, geckos, brahmin; quick and many.
    {MonsterClass::Beast, 8, 12, 2, 6, false, 1, 0.8f, D::Normal, Skill::Unarmed, 50, 14, {0, 0, -10, 0, 0, 0, 0}, 0,
     0.25f, 0},
    // Insect: radscorpions, ants, mantises; hard shells, stings that poison.
    {MonsterClass::Insect, 12, 18, 4, 9, false, 1, 1.0f, D::Normal, Skill::Unarmed, 50, 18, {20, 0, -25, 0, 0, 0, 0},
     50, 0.35f, 0},
    // Mutant: super mutants, big and armoured by their skin, with heavy guns.
    {MonsterClass::Mutant, 40, 50, 8, 16, true, 7, 1.8f, D::Normal, Skill::BigGuns, 55, 15, {20, 20, 20, 10, 0, 0, 10},
     30, 0.4f, 8},
    // Ghoul: hard to kill, can't be poisoned, burn easily.
    {MonsterClass::Ghoul, 16, 22, 4, 9, false, 1, 1.0f, D::Normal, Skill::Melee, 50, 10, {0, 0, -25, 0, 0, 0, 0}, 100,
     0.35f, 0},
    // Robot: lasers; shrug off bullets, fire and lasers, short out to electricity and EMP, never poisoned.
    {MonsterClass::Robot, 30, 40, 7, 14, true, 8, 1.5f, D::Laser, Skill::EnergyWeapons, 60, 20,
     {30, 40, 50, 20, -50, -100, 10}, 100, 0.4f, 0},
    // Deathclaw: the worst thing in the wasteland.
    {MonsterClass::Deathclaw, 70, 90, 15, 30, false, 1, 1.0f, D::Normal, Skill::Unarmed, 70, 25,
     {40, 30, 30, 30, 20, 0, 20}, 40, 0.25f, 0},
    // Plant: spore plants; rooted, spit at range, burn.
    {MonsterClass::Plant, 10, 14, 3, 7, true, 4, 1.4f, D::Normal, Skill::Throwing, 50, 5, {0, 0, -50, 0, 0, 0, 0}, 100,
     99.0f, 0},
};

}  // namespace

const MonsterStats& monsterStats(MonsterClass c) {
    return kStats[std::clamp(int(c), 0, int(MonsterClass::Count) - 1)];
}

MonsterClass monsterClassFor(const CritterProto& p, int carried) {
    switch (p.killType) {
        case 3:
        case 18: return MonsterClass::Mutant;
        case 4: return MonsterClass::Ghoul;
        case 5:
        case 7:
        case 8:
        case 9:
        case 11:
        case 15: return MonsterClass::Beast;
        case 6:
        case 12:
        case 16:
        case 17: return MonsterClass::Insect;
        case 10: return MonsterClass::Robot;
        case 13: return MonsterClass::Deathclaw;
        case 14: return MonsterClass::Plant;
        default: break;
    }
    if (p.bodyType == 2) return MonsterClass::Robot;
    if (p.bodyType == 1) return MonsterClass::Beast;
    // People: a gunner if it was placed with a gun (Fallout's pistol, SMG, rifle, big gun, minigun, rocket codes).
    return carried >= 5 ? MonsterClass::Gunner : MonsterClass::Brawler;
}

Critter makeMonster(const CritterProto& p, MonsterClass cls, std::mt19937& rng, int areaLevel) {
    const MonsterStats& m = monsterStats(cls);
    Critter c;
    c.name = p.name;
    for (int i = 0; i < kStatCount; ++i) c.special.values[i] = std::clamp(p.special[i], kStatMin, kStatMax);
    c.experience = p.experience;
    c.level = areaLevel > 0 ? areaLevel : std::max(1, monsterLevel(p.experience));
    // Experience follows the level it fights at (Diablo II pays by monster level).
    if (areaLevel > 0) c.experience = std::max(1, p.experience * areaLevel / std::max(1, monsterLevel(p.experience)));
    c.kind = creatureKindFromKillType(p.killType);
    c.fid = p.fid;
    const int l = c.level;
    // Diablo II's monster levels: life grows fastest, then damage; attack rating and defense a little each level.
    const float lifeMul = float(l + 5) / 6.0f, damageMul = float(l + 9) / 10.0f;
    const int life = std::uniform_int_distribution<int>(m.lifeMin, m.lifeMax)(rng);
    c.maxHitPoints = c.hitPoints = std::max(1, int(life * lifeMul + 0.5f));
    c.armorClass = m.armorClass + 2 * (l - 1);
    c.resistance = m.resistance;
    c.threshold = {};
    c.gear.add(Property::PoisonResist, m.poisonResist, m.poisonResist);
    c.weapon = Weapon{};
    c.weapon.name = monsterClassName(cls);
    c.weapon.minDamage = std::max(1, int(m.damageMin * damageMul + 0.5f));
    c.weapon.maxDamage = std::max(c.weapon.minDamage, int(m.damageMax * damageMul + 0.5f));
    c.weapon.ranged = m.ranged;
    c.weapon.range = m.range;
    c.weapon.secondsPerAttack = m.secondsPerAttack;
    c.weapon.damageType = m.damageType;
    c.weapon.skill = m.skill;
    c.weapon.animationCode = m.weaponArt;
    c.weaponArt = m.weaponArt;
    // Each kind's own trick (Diablo II's monsters each have theirs): beasts tear (bleeding), mutants and robots fire
    // bursts (a second shot at half), deathclaws knock their prey down and back, ghouls feed on the wounded.
    switch (cls) {
        case MonsterClass::Beast: c.weapon.loot.add(Property::OpenWounds, 15, 15); break;
        case MonsterClass::Mutant:
        case MonsterClass::Robot: c.weapon.loot.add(Property::TwoShot, 50, 50); break;
        case MonsterClass::Deathclaw:
            c.weapon.loot.add(Property::Knockback, 25, 25);
            c.weapon.loot.add(Property::CrushingBlow, 5, 5);
            break;
        case MonsterClass::Ghoul: c.weapon.loot.add(Property::LifeLeech, 10, 10); break;
        default: break;
    }
    // Stings and spores poison (over 4 seconds, as the poison affix does).
    if (cls == MonsterClass::Insect || cls == MonsterClass::Plant) {
        // Light at first (a pack of eight stings a lot): 1-3 over the four seconds, growing with damage.
        const int lo = std::max(1, int(1 * damageMul + 0.5f)), hi = std::max(lo, int(3 * damageMul + 0.5f));
        c.weapon.loot.add(Property::PoisonDamage, lo, hi);
    }
    c.training = {};
    c.training[size_t(m.skill)] = m.skillLevel + 3 * (l - 1);
    c.secondsPerHex = m.secondsPerHex;
    c.packet.callsForHelp = p.bodyType == 0;
    if (m.ranged) c.packet.preferredRange = std::min(m.range, 8);
    c.packet.stimpakAtHealthPercent = 0;  // no stimpaks: monsters don't carry
    c.inventory.clear();
    return c;
}

int carriedWeaponAnimation(const MapObject& placed, const ItemLibrary& items) {
    int best = 0, bestDamage = -1;
    for (const MapObject::Held& h : placed.inventory)
        if (const ItemProto* p = items.byPid(h.object.pid))
            if (p->kind == ItemKind::Weapon && !p->hidden() && p->weapon.maxDamage > bestDamage &&
                !(p->weapon.ammoCapacity == 0 && p->weapon.damageType == DamageType::Explosion)) {
                bestDamage = p->weapon.maxDamage;
                best = p->weapon.animation;
            }
    return best;
}

}  // namespace canaveral
