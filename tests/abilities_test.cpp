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
    // Melee: Charge closes the gap and knocks back; Whirlwind hits everyone close; Execute finishes the wounded.
    auto brawler = [&](int tile, Skill skill, const char* weapon) {
        Critter c = gunman(tile, 200, false);
        c.weapon = {weapon, 10, 20, 1, false, 1.0f, skill};
        std::array<int, kSkillCount> sk{};
        sk[size_t(skill)] = 200;
        c.abilities = abilitiesFor(sk);
        c.linePercent[size_t(skill == Skill::Melee ? SkillLine::Melee : SkillLine::Unarmed)] = 200;
        c.training[size_t(skill)] = 200;
        return c;
    };
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 11);
        Critter me = brawler(at(100, 100), Skill::Melee, "Super Sledge");
        me.faction = f.find("Player");
        s.add(me);
        Critter far = dummy("Far", g.tileOf(g.step(g.posOf(at(100, 100)), HexDir::E, 4)));
        far.faction = f.find("Raiders");
        s.add(far);
        CHECK(s.useAbility(0, AbilityId::Charge, 1));
        CHECK(g.distance(g.posOf(s.critters()[0].tile), g.posOf(s.critters()[1].tile)) <= 2);
        Critter weak = dummy("Weak", g.tileOf(g.neighbor(g.posOf(s.critters()[0].tile), HexDir::NW)));
        weak.faction = f.find("Raiders");
        weak.hitPoints = 5;
        s.add(weak);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Execute, 2) && !s.critters()[2].alive() && logHas(s, "executes"));
        s.critter(0).ap = 50;
        const int before = s.critters()[1].hitPoints;
        s.critter(0).ap = 50;
        for (int k = 0; k < 4; ++k) { s.critter(0).ap = 50; s.useAbility(0, AbilityId::Whirlwind, 1); }
        CHECK(s.critters()[1].hitPoints < before || !s.critters()[1].alive());
        // A gun can't Cleave.
        s.critter(0).weapon = {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns};
        CHECK(!s.useAbility(0, AbilityId::Cleave, 1));
    }
    // Unarmed: Paralyzing Palm holds a foe; Counter answers melee blows.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 13);
        Critter me = brawler(at(100, 100), Skill::Unarmed, "Power Fist");
        me.faction = f.find("Player");
        s.add(me);
        Critter foe = dummy("Brute", at(101, 100));
        foe.faction = f.find("Raiders");
        foe.maxHitPoints = foe.hitPoints = 500;
        foe.weapon = {"club", 3, 6, 1, false, 0.6f, Skill::Melee};
        s.add(foe);
        bool held = false;
        for (int k = 0; k < 6 && !held; ++k) {
            s.critter(0).ap = 50;
            s.useAbility(0, AbilityId::ParalyzingPalm, 1);
            held = s.critters()[1].stagger >= 2.0f;
        }
        CHECK(held);
        CHECK(s.useAbility(0, AbilityId::Counter, 1) && s.critters()[0].counter);
        s.critter(1).stagger = 0;
        s.run(6.0f);
        CHECK(logHas(s, "counters"));
    }
    // Energy, Heavy Weapons and Demolitions.
    auto specialist = [&](int tile, Skill skill, SkillLine line, Weapon w) {
        Critter c = gunman(tile, 200, false);
        c.weapon = w;
        std::array<int, kSkillCount> sk{};
        sk[size_t(skill)] = 200;
        c.abilities = abilitiesFor(sk);
        c.linePercent[size_t(line)] = 200;
        c.training[size_t(skill)] = 200;
        return c;
    };
    auto crowd = [&](Skirmish& s, Factions& f, int n, int hp) {
        for (int k = 0; k < n; ++k) {
            Critter d = dummy("Raider " + std::to_string(k), at(103, 98 + k));
            d.faction = f.find("Raiders");
            d.maxHitPoints = d.hitPoints = hp;
            d.armorClass = 0;
            s.add(d);
        }
    };
    auto hurtCount = [&](const Skirmish& s, int hp) {
        int n = 0;
        for (size_t k = 1; k < s.critters().size(); ++k) n += s.critters()[k].hitPoints < hp;
        return n;
    };
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 15);
        Critter me = specialist(at(100, 100), Skill::EnergyWeapons, SkillLine::EnergyWeapons,
                                {"Laser Rifle", 9, 19, 14, true, 1.0f, Skill::EnergyWeapons, DamageType::Laser});
        me.faction = f.find("Player");
        s.add(me);
        crowd(s, f, 4, 400);
        // Static Field takes a quarter of each nearby foe's life.
        CHECK(s.useAbility(0, AbilityId::StaticField, 1) && logHas(s, "static field"));
        CHECK(s.critters()[1].hitPoints == 300 && hurtCount(s, 400) == 4);
        bool chained = false;
        for (int k = 0; k < 6 && !chained; ++k) {
            s.critter(0).ap = 50;
            const auto before = s.critters();
            s.useAbility(0, AbilityId::Arc, 1);
            int hit = 0;
            for (size_t j = 2; j <= 4; ++j) hit += s.critters()[j].hitPoints < before[j].hitPoints;
            chained = hit >= 2;
        }
        CHECK(chained);
        // Not with a gun.
        s.critter(0).weapon = {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns};
        CHECK(!s.useAbility(0, AbilityId::Overcharge, 1));
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 17);
        Critter me = specialist(at(100, 100), Skill::BigGuns, SkillLine::HeavyWeapons,
                                {"Minigun", 7, 11, 12, true, 1.2f, Skill::BigGuns});
        me.faction = f.find("Player");
        s.add(me);
        crowd(s, f, 4, 400);
        CHECK(s.useAbility(0, AbilityId::Brace, 1) && s.critters()[0].braced);
        CHECK(s.useAbility(0, AbilityId::SpinUp, 1) && s.critters()[0].spinUp);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::SuppressingFire, 1));
        CHECK(s.critters()[2].slowSeconds > 0 && s.critters()[3].fearSeconds > 0);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::MiniNuke, 1) && hurtCount(s, 400) == 4);
        // Toggles drain AP until they drop.
        s.critter(0).ap = 3;
        s.critter(0).target = -1;
        for (auto& c : s.critters()) (void)c;
        s.run(3.0f);
        CHECK(!s.critters()[0].spinUp || s.critters()[0].ap > 0);
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 19);
        Critter me = specialist(at(100, 100), Skill::Traps, SkillLine::Demolitions,
                                {"Knife", 1, 6, 1, false, 1.0f, Skill::Melee});
        me.faction = f.find("Player");
        s.add(me);
        crowd(s, f, 4, 400);
        CHECK(s.useAbility(0, AbilityId::ClusterBomb, 2) && hurtCount(s, 400) >= 2);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::KnifeFan, 1));
        // Mines go down in front of the target; Remote Detonation sets them off.
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::MineField, 1));
        const auto before = s.critters();
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::RemoteDetonation, 1));
        int hit = 0;
        for (size_t j = 1; j < before.size(); ++j) hit += s.critters()[j].hitPoints < before[j].hitPoints;
        CHECK(hit >= 1);
    }
    // Medicine and Leadership.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 21);
        Critter medic = specialist(at(100, 100), Skill::Doctor, SkillLine::Medicine,
                                   {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns});
        medic.faction = f.find("Player");
        Critter buddy = gunman(at(101, 100), 0, false);
        buddy.name = "Buddy";
        buddy.faction = medic.faction;
        s.add(medic);
        s.add(buddy);
        crowd(s, f, 2, 100);
        s.critter(1).hitPoints = 100;
        s.critter(1).poisonPerSecond = 5, s.critter(1).poisonSeconds = 10;
        CHECK(s.useAbility(0, AbilityId::FieldDressing, 1) && s.critters()[1].hitPoints > 100);
        CHECK(s.useAbility(0, AbilityId::Purge, 0) && s.critters()[1].poisonSeconds == 0);
        const int before = s.critters()[1].hitPoints;
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::StimBurst, 0) && s.critters()[1].healSeconds > 0);
        s.critter(2).secondsPerHex = s.critter(3).secondsPerHex = 99;
        s.critter(2).weapon.range = s.critter(3).weapon.range = 0;
        // Revive: the companion falls and gets back up.
        s.critter(1).hitPoints = 0;
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Revive, 1) && s.critters()[1].alive() && logHas(s, "gets back up"));
        CHECK(!s.useAbility(0, AbilityId::ChemMastery, 0));  // a passive
        (void)before;
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::AdrenalineShot, 0) && s.critters()[0].hasteSeconds > 0);
        // The AI heals a hurt companion by itself.
        s.critter(1).hitPoints = 50;
        s.critter(0).ap = 50;
        s.critter(0).cooldown = 0;
        s.run(2.0f);
        CHECK(logHas(s, "patched up") || logHas(s, "uses Stim Burst"));
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 23);
        Critter boss = specialist(at(100, 100), Skill::Speech, SkillLine::Leadership,
                                  {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns});
        boss.faction = f.find("Player");
        s.add(boss);
        crowd(s, f, 3, 100);
        CHECK(s.useAbility(0, AbilityId::Intimidate, 0) && s.critters()[1].fearSeconds > 0);  // level 5 against 10
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Persuade, 2) && s.critters()[2].faction == s.critters()[0].faction);
        CHECK(!s.useAbility(0, AbilityId::Persuade, 2));  // already on our side
        CHECK(s.useAbility(0, AbilityId::Rally, 0) && s.critters()[0].rally);
        CHECK(s.useAbility(0, AbilityId::Inspire, 0) && s.critters()[0].inspire);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::CommandersCall, 0) && s.critters()[2].hasteSeconds > 0);
        // The persuaded raider goes back to its side when the time is up.
        s.critter(1).hitPoints = s.critter(3).hitPoints = 0;
        s.critter(2).persuadedSeconds = 0.01f;
        s.run(0.5f);
        CHECK(s.critters()[2].faction != s.critters()[0].faction && logHas(s, "turns back"));
        CHECK(negotiateCapsPercent(100) == 100 && negotiateCapsPercent(200) == 175);
    }
    // Engineering: robots built beside you, one of each (two turrets), fighting for you; the AI builds them.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 25);
        Critter eng = specialist(at(100, 100), Skill::Repair, SkillLine::Engineering,
                                 {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns});
        eng.faction = f.find("Player");
        s.add(eng);
        crowd(s, f, 3, 200);
        CHECK(s.useAbility(0, AbilityId::DeployTurret, 0) && s.critters().size() == 5);
        CHECK(s.critters()[4].name == "Turret" && s.critters()[4].summoner == 0 &&
              s.critters()[4].faction == s.critters()[0].faction);
        s.critter(0).ap = 50;
        s.useAbility(0, AbilityId::DeployTurret, 0);
        s.critter(0).ap = 50;
        s.useAbility(0, AbilityId::DeployTurret, 0);  // a third: the first breaks down
        CHECK(s.critters()[4].escaped() && logHas(s, "breaks down"));
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::SentryBot, 0) && s.critters().back().name == "Sentry Bot");
        s.critter(0).ap = 50;
        s.critter(size_t(s.critters().size() - 1)).hitPoints = 10;
        CHECK(s.useAbility(0, AbilityId::FieldRepair, 0) && s.critters().back().hitPoints > 10);
        // They fight: the raiders go down without the builder firing (it hides behind its robots).
        s.critter(0).weapon.range = 0;
        s.run(30.0f);
        int down = 0;
        for (size_t k = 1; k <= 3; ++k) down += !s.critters()[k].alive();
        std::printf("abilities: robots bring down %d of 3 raiders in 30 s\n", down);
        CHECK(down >= 2);
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 27);
        Critter eng = specialist(at(100, 100), Skill::Repair, SkillLine::Engineering,
                                 {"Pistol", 5, 10, 8, true, 1.0f, Skill::SmallGuns});
        eng.faction = f.find("Player");
        s.add(eng);
        crowd(s, f, 2, 200);
        s.run(3.0f);
        CHECK(logHas(s, "builds a"));
    }
    // Science: a robot hacked to our side, Overload, Scan lowering resistances, Rad Pulse, Neural Disruptor, Teleport.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 29);
        Critter sci = specialist(at(100, 100), Skill::Science, SkillLine::Science,
                                 {"Laser Pistol", 5, 10, 8, true, 1.0f, Skill::EnergyWeapons, DamageType::Laser});
        sci.faction = f.find("Player");
        s.add(sci);
        crowd(s, f, 3, 200);
        Critter bot = dummy("Robot", at(103, 102));
        bot.kind = CreatureKind::Robot;
        bot.faction = f.find("Raiders");
        bot.maxHitPoints = bot.hitPoints = 300;
        s.add(bot);  // index 4
        CHECK(!s.useAbility(0, AbilityId::Hack, 1));  // not a robot
        CHECK(s.useAbility(0, AbilityId::Hack, 4) && s.critters()[4].faction == s.critters()[0].faction);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Scan, 1) && s.critters()[1].scannedSeconds > 0);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::RadPulse, 0) && (s.critters()[1].dotSeconds > 0 || s.critters()[2].dotSeconds > 0 || s.critters()[3].dotSeconds > 0));
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::NeuralDisruptor, 2) && s.critters()[2].faction == s.factions().find("Confused"));
        s.critter(0).ap = 50;
        const int before = s.critters()[0].tile;
        CHECK(s.useAbility(0, AbilityId::Teleport, 1) && s.critters()[0].tile != before);
        // A hostile robot bursts.
        Critter bot2 = dummy("Robot 2", at(110, 100));
        bot2.kind = CreatureKind::Robot;
        bot2.faction = f.find("Raiders");
        bot2.maxHitPoints = bot2.hitPoints = 90;
        const int b2 = s.add(bot2);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Overload, b2) && s.critters()[size_t(b2)].hitPoints < 90);
    }
    // Infiltration and Survival.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 31);
        Critter sneak = specialist(at(100, 100), Skill::Sneak, SkillLine::Infiltration, {"Combat Knife", 6, 14, 1, false, 1.0f, Skill::Melee});
        sneak.faction = f.find("Player");
        s.add(sneak);
        Critter foe = dummy("Raider", at(101, 100));
        foe.faction = f.find("Raiders");
        foe.maxHitPoints = foe.hitPoints = 400;
        foe.armorClass = 0;
        s.add(foe);
        Critter far = dummy("Far Raider", at(104, 100));
        far.faction = f.find("Raiders");
        s.add(far);
        // Smoke: the far one loses us; only the adjacent one could still find us.
        s.critter(2).target = 0;
        CHECK(s.useAbility(0, AbilityId::SmokeBomb, 0) && s.critters()[0].hiddenSeconds > 0 && s.critters()[2].target == -1);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::MarkForDeath, 1) && s.critters()[1].doomedSeconds > 0);
        bool hit = false;
        for (int k = 0; k < 6 && !hit; ++k) {
            s.critter(0).ap = 50;
            s.useAbility(0, AbilityId::SneakAttack, 1);
            hit = s.critters()[1].hitPoints < 400;
        }
        CHECK(hit);
        s.critter(0).ap = 50;
        const int stims = s.critters()[0].stimpaks;
        CHECK(s.useAbility(0, AbilityId::Pickpocket, 1) && s.critters()[0].stimpaks == stims + 1);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::ShadowStep, 2));
        CHECK(s.useAbility(0, AbilityId::StealthField, 0) && s.critters()[0].stealthField);
    }
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 33);
        Critter ranger = specialist(at(100, 100), Skill::Outdoorsman, SkillLine::Survival, {"Hunting Rifle", 8, 20, 10, true, 1.0f, Skill::SmallGuns});
        ranger.faction = f.find("Player");
        s.add(ranger);
        Critter dog = dummy("Wild Dog", at(103, 100));
        dog.kind = CreatureKind::Animal;
        dog.faction = f.find("Wildlife");
        s.add(dog);
        Critter raider = dummy("Raider", at(104, 102));
        raider.faction = f.find("Raiders");
        raider.maxHitPoints = 100, raider.hitPoints = 40;
        s.add(raider);
        CHECK(s.useAbility(0, AbilityId::Tame, 1) && s.critters()[1].faction == s.critters()[0].faction && s.critters()[1].summoner == 0);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::Snare, 2) && s.critters()[2].stagger >= 3.0f);
        s.critter(0).ap = 50;
        CHECK(s.useAbility(0, AbilityId::MysteriousStranger, 2) && !s.critters()[2].alive());
        CHECK(s.useAbility(0, AbilityId::PoisonBlade, 0) && s.critters()[0].poisonBlade);
        CHECK(!s.useAbility(0, AbilityId::Scavenge, 0) && scavengePercent(200) == 50);
    }
    // Diablo II's Shift-click: firing from where one stands, at a foe or into nothing.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 35);
        Critter me = gunman(at(100, 100), 100, false);
        me.faction = f.find("Player");
        s.add(me);
        Critter far = dummy("Far", g.tileOf(g.step(g.posOf(at(100, 100)), HexDir::E, 18)));  // beyond the rifle's 12
        far.faction = f.find("Raiders");
        s.add(far);
        bool struck = false;
        const int before = s.critters()[0].tile;
        CHECK(s.fireInPlace(0, 1, -1, &struck) && struck && s.critters()[0].tile == before);
        CHECK(!s.fireInPlace(0, 1, -1, &struck));  // still recovering from that shot
        s.critter(0).cooldown = 0;
        CHECK(s.fireInPlace(0, -1, at(90, 100), &struck) && !struck && s.critters()[0].cooldown > 0);
    }
    if (failures) return 1;
    std::printf("abilities: ok\n");
    return 0;
}
