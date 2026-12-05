// Runs fights between raiders and geckos on an open level with a wall and checks they play out: the critters notice
// each other, fight to a finish, the log tells the story, and the same seed gives the same fight.
#include "../src/pathing.h"
#include "../src/skirmish.h"

#include <cstdio>
#include <cstring>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

static LevelElevation openLevel() {
    HexGrid g;
    LevelElevation le;
    le.present = true;
    le.block.assign(g.tileCount(), 0);
    // A wall of 9 hexes across the middle.
    for (int y = 96; y <= 104; ++y) le.block[g.tileOf({100, y})] = kBlockMove | kBlockSight;
    return le;
}

static Critter raider(const char* name, int tile) {
    Critter c;
    c.name = name;
    c.tile = tile;
    c.facing = HexDir::W;
    c.special[Stat::Agility] = 6;
    c.special[Stat::Perception] = 6;
    c.maxHitPoints = c.hitPoints = int(30 * 1.5f);
    c.armorClass = 10;
    c.threshold[0] = 2;
    c.resistance[0] = 20;
    c.weapon = {"10mm pistol", 5, 12, 12, true, 1.2f, Skill::SmallGuns};
    c.skillBonus = 40;  // a raider prototype's Small Guns is about 70
    c.packet.usesGrenades = true;
    c.packet.usesChems = true;
    c.packet.preferredRange = 6;
    c.stimpaks = 1;
    c.grenades = 1;
    c.chems = 1;
    return c;
}

static Critter gecko(const char* name, int tile) {
    Critter c;
    c.name = name;
    c.tile = tile;
    c.facing = HexDir::E;
    c.special[Stat::Agility] = 7;
    c.special[Stat::Perception] = 5;
    c.special[Stat::Strength] = 3;
    c.maxHitPoints = c.hitPoints = int(14 * 1.5f);
    c.armorClass = 12;
    c.weapon = {"bite", 2, 5, 1, false, 0.8f, Skill::Unarmed};
    c.packet.fleeAtHealthPercent = 20;
    c.packet.callsForHelp = false;
    c.packet.fleesWhenOutmatched = false;
    c.secondsPerHex = 0.25f;
    return c;
}

static Skirmish fight(const LevelElevation& le, unsigned seed) {
    HexGrid g;
    Factions f = Factions::canaveralDefaults();
    Skirmish s(le, f, seed);
    auto at = [&](int x, int y) { return g.tileOf({x, y}); };
    Critter r1 = raider("Raider Jo", at(90, 100)), r2 = raider("Raider Mag", at(90, 103));
    r1.faction = r2.faction = f.find("Raiders");
    s.add(r1);
    s.add(r2);
    const char* names[] = {"Gecko 1", "Gecko 2", "Gecko 3"};
    for (int k = 0; k < 3; ++k) {
        Critter c = gecko(names[k], at(112, 106 + 2 * k));
        c.faction = f.find("Wildlife");
        s.add(c);
    }
    s.run(180.0f);
    return s;
}

int main() {
    HexGrid g;
    const LevelElevation le = openLevel();
    // Pathing goes around the wall.
    const auto path = findPath(le, g.tileOf({95, 100}), g.tileOf({105, 100}));
    CHECK(!path.empty() && path.size() > 10);
    for (int t : path) CHECK(!(le.block[t] & kBlockMove));

    int finished = 0, raiderWins = 0, geckoWins = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Skirmish s = fight(le, seed);
        if (s.sidesStanding() <= 1) ++finished;
        int raiders = 0, geckos = 0;
        for (const Critter& c : s.critters())
            if (c.alive() && !c.escaped()) (c.name[0] == 'R' ? raiders : geckos)++;
        raiderWins += raiders > 0 && geckos == 0;
        geckoWins += geckos > 0 && raiders == 0;
        if (seed == 1) {
            std::printf("fight 1 (%.1f s):\n", s.time());
            for (const auto& e : s.log()) std::printf("  %6.2f %s\n", e.time, e.text.c_str());
        }
    }
    std::printf("20 fights: %d finished, raiders won %d, geckos won %d\n", finished, raiderWins, geckoWins);
    CHECK(finished >= 18);
    CHECK(raiderWins + geckoWins == finished);
    // Same seed, same fight.
    Skirmish a = fight(le, 7), b = fight(le, 7);
    CHECK(a.log().size() == b.log().size() && a.time() == b.time());
    if (a.log().size() != b.log().size() || a.time() != b.time()) {
        std::printf("seed 7: %zu lines %.2f s vs %zu lines %.2f s\n", a.log().size(), a.time(), b.log().size(), b.time());
        for (size_t k = 0; k < std::min(a.log().size(), b.log().size()); ++k)
            if (a.log()[k].text != b.log()[k].text || a.log()[k].time != b.log()[k].time) {
                std::printf("  first difference at %zu: %.2f %s | %.2f %s\n", k, a.log()[k].time, a.log()[k].text.c_str(),
                            b.log()[k].time, b.log()[k].text.c_str());
                break;
            }
    }

    // Bonus Rate of Fire: more shots in the same time at a target that can't die or fight back.
    auto shots = [&](bool perk) {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 5);
        Critter r = raider("Raider Jo", g.tileOf({90, 110}));
        r.faction = f.find("Raiders");
        r.packet.usesGrenades = r.packet.usesChems = false;
        r.grenades = r.chems = 0;
        if (perk) {
            PerkRanks pr;
            pr.add(Perk::BonusRateOfFire);
            r.mods = modifiersFor({}, pr);
        }
        Critter dummy = gecko("Dummy", g.tileOf({94, 110}));
        dummy.faction = f.find("Wildlife");
        dummy.maxHitPoints = dummy.hitPoints = 100000;
        dummy.weapon.range = 0;
        dummy.packet.fleeAtHealthPercent = 0;
        s.add(r);
        s.add(dummy);
        s.run(30.0f);
        int n = 0;
        for (const auto& e : s.log()) n += e.text.compare(0, 10, "Raider Jo ") == 0 &&
                                         (e.text.find(" hits ") != std::string::npos || e.text.find(" misses ") != std::string::npos);
        return n;
    };
    const int plain = shots(false), fast = shots(true);
    std::printf("shots in 30 s: %d, with Bonus Rate of Fire %d\n", plain, fast);
    CHECK(plain > 10 && fast > plain * 1.15);

    // The fallen drop what they carried; the winner picks it up, minus what the loser used.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 4);
        Critter a = raider("Raider Jo", g.tileOf({90, 110}));
        a.faction = f.find("Raiders");
        Critter v = gecko("Gecko", g.tileOf({93, 110}));
        v.faction = f.find("Wildlife");
        v.inventory = {{77, 2}, {88, 1}};
        v.stimpaks = 1;
        v.stimpakPid = 88;
        v.packet.stimpakAtHealthPercent = 90;
        v.packet.fleeAtHealthPercent = 0;
        s.add(a);
        s.add(v);
        s.run(60.0f);
        CHECK(!s.critters()[1].alive());
        CHECK(s.ground().size() >= 1 && s.ground()[0].pid == 77 && s.ground()[0].count == 2);
        bool usedStimpak = false;
        for (const auto& e : s.log()) usedStimpak |= e.text.find("uses a stimpak") != std::string::npos;
        CHECK(usedStimpak == (s.ground().size() == 1));  // a used stimpak isn't dropped
    }

    // A fight to the knockout: nobody dies, the loser is beaten and the fight ends.
    {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 9);
        s.setNonLethal(true);
        Critter a = gecko("Brawler A", g.tileOf({90, 110})), bb = gecko("Brawler B", g.tileOf({91, 110}));
        a.faction = f.find("Raiders");
        bb.faction = f.find("Player");
        a.packet.fleeAtHealthPercent = bb.packet.fleeAtHealthPercent = 0;
        s.add(a);
        s.add(bb);
        s.run(60.0f);
        int beaten = 0, dead = 0;
        for (const Critter& c : s.critters()) {
            beaten += c.beaten;
            dead += !c.alive();
        }
        CHECK(beaten == 1 && dead == 0 && s.sidesStanding() <= 1);
    }

    // Companions: one set to stay close keeps within three hexes of the player while he walks off; one set to stay
    // never moves; one set to go for whoever attacks the player picks that raider over a nearer one.
    {
        HexGrid g;
        const LevelElevation le = openLevel();
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, 3);
        Critter player = raider("Chosen One", g.tileOf({60, 140}));
        player.faction = f.find("Player");
        player.goal = g.tileOf({60, 170});
        const int p = s.add(player);
        Critter dog = gecko("Dogmeat", g.tileOf({62, 140}));
        dog.faction = f.find("Player");
        dog.packet.leader = p;
        dog.packet.distance = CompanionDistance::StayClose;
        const int d = s.add(dog);
        Critter guard = raider("Sulik", g.tileOf({58, 140}));
        guard.faction = f.find("Player");
        guard.packet.leader = p;
        guard.packet.distance = CompanionDistance::Stay;
        const int k = s.add(guard);
        int worst = 0;
        for (int t = 0; t < 25 * 12; ++t) {
            s.step();
            worst = std::max(worst, g.distance(g.posOf(s.critters()[size_t(d)].tile), g.posOf(s.critters()[size_t(p)].tile)));
        }
        CHECK(s.critters()[size_t(p)].tile == player.goal);
        CHECK(worst <= kStayCloseHexes + 2);  // a step behind at most while he walks
        CHECK(g.distance(g.posOf(s.critters()[size_t(d)].tile), g.posOf(player.goal)) <= kStayCloseHexes);
        CHECK(s.critters()[size_t(k)].tile == guard.tile);
    }
    {
        Factions f = Factions::canaveralDefaults();
        std::vector<TargetCandidate> c(3);
        for (auto& x : c) {
            x.faction = f.find("Raiders");
            x.visible = true;
            x.hitPoints = x.maxHitPoints = 30;
        }
        c[0].distance = 2;  // close, minding its own business
        c[1].distance = 9;  // shooting at the player
        c[1].attackingLeader = true;
        c[2].distance = 5;
        c[2].strength = 90;
        CHECK(chooseTarget(f, f.find("Player"), c, int(AttackWho::Any)) == 0);
        CHECK(chooseTarget(f, f.find("Player"), c, int(AttackWho::AttackingLeader)) == 1);
        CHECK(chooseTarget(f, f.find("Player"), c, int(AttackWho::Strongest)) == 2);
        CHECK(chooseTarget(f, f.find("Player"), c, int(AttackWho::Closest)) == 0);
    }

    if (failures) return 1;
    std::printf("skirmish: ok\n");
    return 0;
}
