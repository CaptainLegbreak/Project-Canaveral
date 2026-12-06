// The skill lines' abilities (abilities.h): what unlocks when, Action Points as mana, and the Guns line in fights.
#include "../src/abilities.h"
#include "../src/skirmish.h"

#include <cstdio>
#include <string>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #c); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

static LevelElevation openLevel() {
    HexGrid g;
    LevelElevation le;
    le.present = true;
    le.block.assign(size_t(g.tileCount()), 0);
    return le;
}

// A gunman with Small Guns at `percent`, all its Guns abilities, full AP.
static Critter gunman(int tile, int percent, bool abilities) {
    Critter c;
    c.name = "Gunman";
    c.character = true;
    c.tile = tile;
    c.level = 10;
    c.maxHitPoints = c.hitPoints = 400;
    c.weapon = {"Assault Rifle", 8, 16, 12, true, 1.0f, Skill::SmallGuns};
    c.training[size_t(Skill::SmallGuns)] = percent;
    std::array<int, kSkillCount> skills{};
    skills[size_t(Skill::SmallGuns)] = percent;
    c.linePercent[size_t(SkillLine::Guns)] = percent;
    if (abilities) c.abilities = abilitiesFor(skills);
    c.maxAp = maxActionPoints(c.special);
    c.ap = float(c.maxAp);
    c.packet.fleeAtHealthPercent = 0;
    c.packet.fleesWhenOutmatched = false;
    c.packet.preferredRange = 6;
    return c;
}

static Critter dummy(const std::string& name, int tile) {
    Critter c;
    c.name = name;
    c.tile = tile;
    c.level = 5;
    c.maxHitPoints = c.hitPoints = 60;
    c.armorClass = 5;
    c.weapon = {"claws", 1, 2, 1, false, 1.0f, Skill::Unarmed};
    c.packet.fleeAtHealthPercent = 0;
    c.packet.fleesWhenOutmatched = false;
    c.secondsPerHex = 99;  // stays put
    return c;
}

static bool logHas(const Skirmish& s, const std::string& t) {
    for (const auto& e : s.log())
        if (e.text.find(t) != std::string::npos) return true;
    return false;
}

int main() {
    // Unlocks and lines.
    std::array<int, kSkillCount> skills{};
    skills[size_t(Skill::SmallGuns)] = 60;
    auto have = abilitiesFor(skills);
    CHECK(have.size() == 2 && have[0] == AbilityId::AimedShot && have[1] == AbilityId::BurstFire);
    skills[size_t(Skill::SmallGuns)] = 200;
    CHECK(abilitiesFor(skills).size() == 7);
    skills[size_t(Skill::Throwing)] = 30;
    skills[size_t(Skill::Traps)] = 80;
    CHECK(skillLinePercent(SkillLine::Demolitions, skills) == 80);
    CHECK(abilityBonusPercent(ability(AbilityId::BurstFire), 100) == 10);
    Special sp;
    sp[Stat::Agility] = 8;
    sp[Stat::Intelligence] = 9;
    CHECK(maxActionPoints(sp) == 26 && apPerSecond(sp) == 4.0f);

    HexGrid g;
    const LevelElevation le = openLevel();
    auto at = [&](int x, int y) { return g.tileOf({x, y}); };
    // Burst Fire kills a target faster than plain shots, spending AP.
    auto duel = [&](bool abilities) {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 3);
        Critter me = gunman(at(100, 100), 80, abilities);
        me.faction = f.find("Player");
        Critter d = dummy("Target", at(104, 100));
        d.faction = f.find("Raiders");
        s.add(me);
        s.add(d);
        float t = 0;
        while (s.critters()[1].alive() && t < 60) t += s.run(0.5f);
        return std::make_pair(t, s);
    };
    const auto [plain, sp1] = duel(false);
    const auto [skilled, sp2] = duel(true);
    std::printf("abilities: target down in %.1f s with plain shots, %.1f s with Aimed Shot and Burst Fire\n", plain, skilled);
    CHECK(logHas(sp2, "uses Burst Fire") && !logHas(sp1, "uses"));
    CHECK(skilled < plain);

    // Penetrating Round hits a foe standing behind the target; Fan the Hammer hits several; Kneecap slows.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 5);
        Critter me = gunman(at(100, 100), 200, true);
        me.faction = f.find("Player");
        s.add(me);
        for (int k = 0; k < 4; ++k) {
            Critter d = dummy("Raider " + std::to_string(k), at(103 + k % 2, 99 + k));
            d.faction = f.find("Raiders");
            s.add(d);
        }
        s.critter(0).target = 1;
        CHECK(s.useAbility(0, AbilityId::FanTheHammer, 1));
        int hit = 0;
        for (int k = 1; k <= 4; ++k) hit += s.critters()[size_t(k)].hitPoints < 60;
        CHECK(hit >= 2);
        const float before = s.critters()[0].ap;
        CHECK(s.useAbility(0, AbilityId::Kneecap, 2) && s.critters()[2].slowSeconds > 0);
        CHECK(s.critters()[0].ap == before - ability(AbilityId::Kneecap).apCost);
        // Out of AP: nothing.
        s.critter(0).ap = 0;
        CHECK(!s.useAbility(0, AbilityId::AimedShot, 1));
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 7);
        Critter me = gunman(at(100, 100), 200, true);
        me.faction = f.find("Player");
        s.add(me);
        const HexPos p1 = g.step(g.posOf(at(100, 100)), HexDir::E, 3), p2 = g.step(g.posOf(at(100, 100)), HexDir::E, 5);
        Critter a = dummy("Front", g.tileOf(p1)), b = dummy("Behind", g.tileOf(p2));
        a.faction = b.faction = f.find("Raiders");
        a.armorClass = b.armorClass = 0;
        s.add(a);
        s.add(b);
        for (int k = 0; k < 6; ++k) {
            s.critter(0).ap = 50;
            s.useAbility(0, AbilityId::PenetratingRound, 1);
        }
        CHECK(s.critters()[2].hitPoints < 60);  // the one behind was hit through the first
    }
    // A plain fighter with no gun can't use a gun's ability.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 9);
        Critter me = gunman(at(100, 100), 200, true);
        me.weapon = {"Knife", 1, 6, 1, false, 1.0f, Skill::Melee};
        s.add(me);
        Critter d = dummy("Target", at(101, 100));
        d.faction = f.find("Raiders");
        s.add(d);
        CHECK(!s.useAbility(0, AbilityId::BurstFire, 1));
    }
    if (failures) return 1;
    std::printf("abilities: ok\n");
    return 0;
}
