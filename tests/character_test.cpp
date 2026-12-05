// The player character: creation rules, levelling, skills, perks, and the character in a fight.
#include "../src/balance.h"
#include "../src/character.h"
#include "../src/loadout.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #x); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

int main() {
    // Diablo II's balance (balance.h): the to-hit formula, monster levels and the player's life.
    CHECK(diabloHitChance(400, 100, 5, 5) == 80);
    CHECK(diabloHitChance(400, 100, 5, 15) == 40);   // out-levelled
    CHECK(diabloHitChance(10, 1000, 1, 30) == 5 && diabloHitChance(5000, 0, 30, 1) == 95);
    CHECK(monsterLevel(25) == 2 && monsterLevel(80) == 4 && monsterLevel(800) == 13 && monsterLevel(0) == 1);
    {
        Special s;
        s[Stat::Endurance] = 6;
        CHECK(characterLife(s, 1) == 100 && characterLife(s, 4) == 127);
    }
    // The rest of this test checks Fallout 2's own rules, which stay an option.
    balance().rules = Rules::Fallout2;
    Special sp;  // all fives: 35
    sp[Stat::Strength] = 7;
    sp[Stat::Agility] = 8;  // 40
    std::string why;
    Character c;
    // The rules: 40 points, two traits at most, three tags.
    {
        Special few;
        Character x;
        CHECK(!Character::create("x", few, {}, {Skill::SmallGuns, Skill::Sneak, Skill::Speech}, &x, &why));
        CHECK(!Character::create("x", sp, {Trait::Gifted, Trait::Skilled, Trait::Finesse},
                                 {Skill::SmallGuns, Skill::Sneak, Skill::Speech}, &x, &why));
        CHECK(!Character::create("x", sp, {}, {Skill::SmallGuns, Skill::Sneak}, &x, &why));
        CHECK(!Character::create("x", sp, {}, {Skill::SmallGuns, Skill::Sneak, Skill::Sneak}, &x, &why));
    }
    CHECK(Character::create("Chosen One", sp, {Trait::Gifted}, {Skill::SmallGuns, Skill::Sneak, Skill::Speech}, &c, &why));
    // Gifted: every stat one higher, every skill ten lower.
    CHECK(c.special()[Stat::Strength] == 8 && c.special()[Stat::Luck] == 6 && c.baseSpecial()[Stat::Strength] == 7);
    const int smallGuns = c.skill(Skill::SmallGuns);
    CHECK(smallGuns == baseSkill(Skill::SmallGuns, c.special()) + kTagBonus - 10);
    CHECK(c.maxHitPoints() == derive(c.special()).hitPoints && c.hitPoints() == c.maxHitPoints());
    // Levels: hit points (healed by what they add), skill points, a perk at level 3.
    c.setHitPoints(10);
    const int max1 = c.maxHitPoints();
    CHECK(c.addExperience(experienceForLevel(3)) == 2 && c.level() == 3);
    CHECK(c.maxHitPoints() == max1 + 2 * hitPointsPerLevel(c.special()));
    CHECK(c.hitPoints() == 10 + 2 * hitPointsPerLevel(c.special()));
    CHECK(c.skillPoints() == 2 * (skillPointsPerLevel(c.special()) + c.modifiers().skillPointsPerLevel));  // Gifted: fewer
    CHECK(c.progress().perksAvailable == 1);
    // A tagged skill rises two points a step.
    const int pts = c.skillPoints();
    CHECK(c.raiseSkill(Skill::SmallGuns, 3) == 3 && c.skill(Skill::SmallGuns) == smallGuns + 6 && c.skillPoints() == pts - 3);
    CHECK(c.takePerk(Perk::Toughness, &why) && !c.takePerk(Perk::Toughness, &why));
    // In a fight: carried pistol and ammunition, worn leather, stimpaks; the rifle left in the pack isn't in hand.
    ItemProto pistol, rifle, ammo, leather, stim;
    pistol.pid = 1; pistol.name = "10mm Pistol"; pistol.kind = ItemKind::Weapon;
    pistol.weapon.animation = 5; pistol.weapon.minDamage = 5; pistol.weapon.maxDamage = 12; pistol.weapon.range1 = 25;
    pistol.weapon.apCost1 = 5; pistol.weapon.minStrength = 3; pistol.weapon.ammoCapacity = 12; pistol.weapon.caliber = 9;
    rifle = pistol; rifle.pid = 2; rifle.name = "Hunting Rifle"; rifle.weapon.animation = 7; rifle.weapon.maxDamage = 20;
    rifle.weapon.caliber = 1;
    ammo.pid = 3; ammo.name = "10mm JHP"; ammo.kind = ItemKind::Ammo; ammo.ammo.caliber = 9; ammo.ammo.damageMultiplier = 2;
    ammo.ammo.damageDivisor = 1;
    leather.pid = 4; leather.name = "Leather Armor"; leather.kind = ItemKind::Armor; leather.armor.armorClass = 15;
    stim.pid = 5; stim.name = "Stimpak"; stim.kind = ItemKind::Drug; stim.drug.stats = {-2, 35, -1};
    stim.drug.immediate = {10, 20, 0};
    const ItemLibrary items = ItemLibrary::fromList({pistol, rifle, ammo, leather, stim});
    c.give(1); c.give(2); c.give(3, 24); c.give(4); c.give(5, 3);
    CHECK(!c.wield(9) && c.wield(1) && c.wear(4));
    Critter f = c.fighting(items);
    CHECK(f.weapon.name.compare(0, 11, "10mm Pistol") == 0 && f.weaponArt == 5);
    CHECK(f.armorClass == derive(c.special()).armorClass + 15);
    CHECK(f.stimpaks == 3 && f.inventory[2] == 1 && f.inventory[3] == 24);
    CHECK(f.training[size_t(Skill::SmallGuns)] == c.skill(Skill::SmallGuns) + 10 - baseSkill(Skill::SmallGuns, c.special()));
    CHECK(f.maxHitPoints == c.maxHitPoints() && f.mods.allSkills == -10);
    // Back from the fight: hurt, two stimpaks used, experience from the kills.
    f.hitPoints = 7;
    f.inventory[5] = 1;
    f.experienceEarned = experienceForLevel(4) - c.progress().experience;
    c.afterFight(f);
    CHECK(c.level() == 4 && c.inventory().at(5) == 1 && c.wielded() == 1);
    CHECK(c.hitPoints() == 7 + hitPointsPerLevel(c.special()) + 0);
    // Under Diablo II's balance the same character's life follows its level and Endurance, and it fights at its level.
    balance().rules = Rules::Diablo2;
    CHECK(c.maxHitPoints() == characterLife(c.special(), c.level()));
    CHECK(c.fighting(items).level == c.level() && c.fighting(items).maxHitPoints == c.maxHitPoints());
    // A dropped pistol good enough to beat the plain rifle gets wielded, and fights with its affixes.
    {
        LootItem hard;
        hard.pid = 1;
        hard.quality = Quality::Magic;
        hard.name = "Hardened 10mm Pistol of the Wastes";
        hard.base = "10mm Pistol";
        hard.properties = {{Property::EnhancedDamage, 150, 150}, {Property::Life, 10, 10}};  // beats the rifle
        c.take(hard);
        CHECK(c.wieldBest(items) == "Hardened 10mm Pistol of the Wastes" && c.wieldedGear() == 0);
        const Critter f2 = c.fighting(items);
        CHECK(f2.weapon.loot[Property::EnhancedDamage] == 150 && f2.weapon.quality == "Magic" && f2.maxHitPoints == c.maxHitPoints() + 10);
        CHECK(f2.inventory.count(1) == 1);  // the plain pistol stays in the pack
    }
    // Accessories: the best one for each slot goes on, and its life and attack rating count in a fight.
    {
        LootItem tags;
        tags.pid = 9;
        tags.slot = kNeck;
        tags.quality = Quality::Rare;
        tags.name = "Ash Tag";
        tags.properties = {{Property::Life, 30, 30}, {Property::AttackRating, 20, 20}};
        LootItem plain = tags;
        plain.quality = Quality::Magic;
        plain.properties = {{Property::Life, 5, 5}};
        c.take(plain);
        c.take(tags);
        CHECK(c.wearBestAccessories() == 1 && c.accessoryIn(kNeck) == int(c.gear().size()) - 1);
        const Critter f3 = c.fighting(items);
        CHECK(f3.maxHitPoints == c.maxHitPoints() + 10 + 30 && f3.weapon.loot[Property::AttackRating] == 20);
        // Two rings, both worn; a third, worse one stays in the pack.
        LootItem ring;
        ring.pid = 83;
        ring.slot = kRing;
        ring.quality = Quality::Rare;
        ring.properties = {{Property::Life, 10, 10}, {Property::Luck, 1, 1}};
        LootItem weak = ring;
        weak.quality = Quality::Magic;
        weak.properties = {{Property::Life, 1, 1}};
        c.take(weak);
        c.take(ring);
        c.take(ring);
        CHECK(c.wearBestAccessories() == 3 && c.accessoryIn(kRing) >= 0 && c.accessoryIn(kRingSecond) >= 0 &&
              c.accessoryIn(kRing) != c.accessoryIn(kRingSecond));
        const Critter f4 = c.fighting(items);
        CHECK(f4.maxHitPoints == f3.maxHitPoints + 20);
    }
    if (failures) return 1;
    std::printf("character: ok\n");
    return 0;
}
