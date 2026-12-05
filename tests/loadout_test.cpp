// Checks equipping from prototypes built here with Fallout 2's values (the real files stay in the install): weapon
// skills and attack times, ammunition, armour per damage type, and drug effects.
#include "../src/loadout.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

static ItemProto weapon(const char* name, int anim, int lo, int hi, DamageType t, int range, int ap, int st, int cap) {
    ItemProto p;
    p.name = name;
    p.kind = ItemKind::Weapon;
    p.weapon.animation = anim;
    p.weapon.minDamage = lo;
    p.weapon.maxDamage = hi;
    p.weapon.damageType = t;
    p.weapon.range1 = range;
    p.weapon.apCost1 = ap;
    p.weapon.minStrength = st;
    p.weapon.ammoCapacity = cap;
    return p;
}

int main() {
    const ItemProto pistol = weapon("10mm Pistol", 5, 5, 12, DamageType::Normal, 25, 5, 3, 12);
    const ItemProto knife = weapon("Knife", 1, 1, 6, DamageType::Normal, 1, 3, 2, 0);
    const ItemProto knuckles = weapon("Brass Knuckles", 0, 2, 5, DamageType::Normal, 1, 3, 1, 0);
    const ItemProto frag = weapon("Grenade (Frag)", 0, 20, 35, DamageType::Explosion, 15, 4, 3, 0);
    const ItemProto laser = weapon("Laser Pistol", 5, 10, 22, DamageType::Laser, 35, 5, 3, 12);
    const ItemProto minigun = weapon("Minigun", 9, 7, 11, DamageType::Normal, 35, 6, 7, 120);
    CHECK(weaponSkill(pistol) == Skill::SmallGuns && weaponSkill(knife) == Skill::Melee);
    CHECK(weaponSkill(knuckles) == Skill::Unarmed && weaponSkill(frag) == Skill::Throwing);
    CHECK(weaponSkill(laser) == Skill::EnergyWeapons && weaponSkill(minigun) == Skill::BigGuns);

    ItemProto jhp;
    jhp.name = "10mm JHP";
    jhp.kind = ItemKind::Ammo;
    jhp.ammo.damageMultiplier = 2;
    jhp.ammo.damageDivisor = 1;
    jhp.ammo.drModifier = 25;
    Weapon w = weaponFrom(pistol, &jhp);
    CHECK(w.ranged && w.range == 25 && w.secondsPerAttack == 1.25f && w.minStrength == 3);
    CHECK(w.ammoMultiplier == 2 && w.ammoResistance == 25 && w.name == "10mm Pistol (10mm JHP)");
    CHECK(!weaponFrom(knife).ranged && weaponFrom(knife).secondsPerAttack == 0.75f);

    ItemProto leather;
    leather.kind = ItemKind::Armor;
    leather.armor.armorClass = 15;
    leather.armor.threshold = {2, 0, 0, 0, 0, 0, 0};
    leather.armor.resistance = {25, 20, 20, 10, 30, 500, 20};
    Critter c;
    c.special[Stat::Agility] = 6;
    wearArmor(c, leather);
    CHECK(c.armorClass == 21 && c.threshold[0] == 2 && c.resistance[int(DamageType::Laser)] == 20);

    std::mt19937 rng(3);
    c.maxHitPoints = 40;
    c.hitPoints = 10;
    const DrugProto stimpak{{-2, 35, -1}, {10, 20, 0}};
    const std::string said = applyDrug(c, stimpak, rng);
    CHECK(c.hitPoints >= 20 && c.hitPoints <= 30);
    std::printf("stimpak: %s\n", said.c_str());
    const DrugProto psycho{{5, 4, 24}, {3, -3, 50}};
    c.special[Stat::Intelligence] = 2;
    applyDrug(c, psycho, rng);
    CHECK(c.special[Stat::Agility] == 9 && c.special[Stat::Intelligence] == 1 && c.resistance[0] == 75);
    c.hitPoints = 39;
    applyDrug(c, stimpak, rng);
    CHECK(c.hitPoints == 40);  // never past the maximum

    // From what a critter carries on the map.
    {
        ItemProto knifeP = knife, pistolP = pistol, jhpP = jhp, leatherP = leather, stimP, fragP = frag;
        knifeP.pid = 1; pistolP.pid = 2; jhpP.pid = 3; leatherP.pid = 4; stimP.pid = 5; fragP.pid = 6;
        pistolP.weapon.caliber = jhpP.ammo.caliber = 9;
        stimP.name = "Stimpak";
        stimP.kind = ItemKind::Drug;
        stimP.drug = stimpak;
        // ItemLibrary is filled from an install; build one by hand here.
        const ItemLibrary lib = ItemLibrary::fromList({knifeP, pistolP, jhpP, leatherP, stimP, fragP});
        MapObject raider;
        for (int pid : {1, 2, 3, 4, 5, 5, 6}) {
            MapObject::Held h;
            h.quantity = 1;
            h.object.pid = pid;
            raider.inventory.push_back(h);
        }
        Critter r;
        r.special[Stat::Strength] = 5;
        const auto took = equipFromInventory(r, raider, lib);
        CHECK(r.weapon.name == "10mm Pistol (10mm JHP)" && r.weapon.ammoMultiplier == 2);
        CHECK(r.stimpaks == 2 && r.grenades == 1 && r.armorClass == r.special[Stat::Agility] + 15);
        CHECK(took.size() == 4);
        CHECK(r.inventory[2] == 1);  // what it carries can be looted
    }
    // A turret's built-in gun (a hidden item) is used, but it is never in the pack, so it can't be looted.
    {
        ItemProto gun = minigun;
        gun.pid = 7;
        gun.extendedFlags = 0x08000000u;
        const ItemLibrary lib = ItemLibrary::fromList({gun});
        MapObject turret;
        MapObject::Held h;
        h.quantity = 1;
        h.object.pid = 7;
        turret.inventory.push_back(h);
        Critter t;
        t.special[Stat::Strength] = 10;
        equipFromInventory(t, turret, lib);
        CHECK(t.weapon.name.compare(0, 7, "Minigun") == 0);
        CHECK(t.inventory.count(7) == 0);
    }

    if (failures) return 1;
    std::printf("loadout: ok\n");
    return 0;
}
