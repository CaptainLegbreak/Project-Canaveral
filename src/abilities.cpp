#include "abilities.h"

#include <algorithm>

namespace canaveral {

const char* skillLineName(SkillLine l) {
    static const char* kNames[] = {"Guns",     "Heavy Weapons", "Energy Weapons", "Demolitions",
                                   "Melee",    "Unarmed",       "Medicine",       "Infiltration",
                                   "Science",  "Engineering",   "Leadership",     "Survival"};
    return l < SkillLine::Count ? kNames[int(l)] : "?";
}

int skillLinePercent(SkillLine l, const std::array<int, kSkillCount>& s) {
    auto at = [&](Skill k) { return s[size_t(k)]; };
    switch (l) {
        case SkillLine::Guns: return at(Skill::SmallGuns);
        case SkillLine::HeavyWeapons: return at(Skill::BigGuns);
        case SkillLine::EnergyWeapons: return at(Skill::EnergyWeapons);
        case SkillLine::Demolitions: return std::max(at(Skill::Throwing), at(Skill::Traps));
        case SkillLine::Melee: return at(Skill::Melee);
        case SkillLine::Unarmed: return at(Skill::Unarmed);
        case SkillLine::Medicine: return std::max(at(Skill::FirstAid), at(Skill::Doctor));
        case SkillLine::Infiltration: return std::max({at(Skill::Sneak), at(Skill::Lockpick), at(Skill::Steal)});
        case SkillLine::Science: return at(Skill::Science);
        case SkillLine::Engineering: return at(Skill::Repair);
        case SkillLine::Leadership: return std::max(at(Skill::Speech), at(Skill::Barter));
        case SkillLine::Survival: return std::max(at(Skill::Outdoorsman), at(Skill::Gambling));
        default: return 0;
    }
}

const std::vector<Ability>& abilityList() {
    static const std::vector<Ability> kList = {
        {AbilityId::AimedShot, "Aimed Shot", SkillLine::Guns, 25, 4, false,
         "One slow, sure shot: +50% attack rating, +100% damage, half again as long to fire."},
        {AbilityId::BurstFire, "Burst Fire", SkillLine::Guns, 50, 6, false,
         "Three rounds in one pull, each at 60% damage (Diablo II's Multiple Shot)."},
        {AbilityId::PenetratingRound, "Penetrating Round", SkillLine::Guns, 75, 7, false,
         "Passes through the target to everyone behind it in a line (Pierce)."},
        {AbilityId::Kneecap, "Kneecap", SkillLine::Guns, 100, 5, false,
         "The target is slowed for four seconds and can't run (Slow Missiles)."},
        {AbilityId::FanTheHammer, "Fan the Hammer", SkillLine::Guns, 150, 10, false,
         "A shot at every foe within reach in front, up to five, at 75% damage (Strafe)."},
        {AbilityId::Ricochet, "Ricochet", SkillLine::Guns, 175, 8, false,
         "Bounces from the target to up to two more foes near it at 70% (Guided Arrow's homing)."},
        {AbilityId::DeadEye, "Dead Eye", SkillLine::Guns, 200, 2, true,
         "While on: +40% attack rating and +15% critical chance (Penetrate), 2 AP a second."},
        {AbilityId::PowerSwing, "Power Swing", SkillLine::Melee, 25, 4, false,
         "A heavy, slow blow: +150% damage, +30% attack rating, half again as long (Bash)."},
        {AbilityId::Cleave, "Cleave", SkillLine::Melee, 50, 6, false,
         "Strikes every foe next to you (Fury)."},
        {AbilityId::Charge, "Charge", SkillLine::Melee, 75, 7, false,
         "Closes up to five hexes at once and strikes, knocking the foe back (Leap Attack)."},
        {AbilityId::Whirlwind, "Whirlwind", SkillLine::Melee, 100, 12, false,
         "Spins through a crowd: every foe within two hexes, at 80% (Whirlwind)."},
        {AbilityId::Rend, "Rend", SkillLine::Melee, 150, 6, false,
         "A deep wound: the foe bleeds for 40% of the hit over four seconds (Open Wounds)."},
        {AbilityId::Execute, "Execute", SkillLine::Melee, 200, 10, false,
         "Kills a foe below a fifth of its life outright; else a +100% blow (Berserk)."},
        {AbilityId::Haymaker, "Haymaker", SkillLine::Unarmed, 25, 4, false,
         "+100% damage, the foe staggered and knocked back (Dragon Tail)."},
        {AbilityId::Combo, "Combo", SkillLine::Unarmed, 50, 6, false,
         "Three quick strikes at 60%, 80% and 140% (Tiger Strike)."},
        {AbilityId::ParalyzingPalm, "Paralyzing Palm", SkillLine::Unarmed, 75, 8, false,
         "Fallout's own: the foe can't move or act for three seconds (Dragon Claw's stun)."},
        {AbilityId::IronFist, "Iron Fist", SkillLine::Unarmed, 100, 6, false,
         "Fire and electricity in the fists: the blow adds both (the charge-up skills)."},
        {AbilityId::Counter, "Counter", SkillLine::Unarmed, 150, 1, true,
         "While on: every melee blow taken is answered at half (Weapon Block), 1 AP a second."},
        {AbilityId::GroundPound, "Ground Pound", SkillLine::Unarmed, 200, 14, false,
         "A quake: every foe within two hexes is hit and knocked back (War Stomp)."},
        {AbilityId::Overcharge, "Overcharge", SkillLine::EnergyWeapons, 25, 5, false,
         "A heavy shot that sets the target burning: +100% damage (Fire Bolt)."},
        {AbilityId::BeamSweep, "Beam Sweep", SkillLine::EnergyWeapons, 50, 7, false,
         "The beam drawn through every foe in a line (Lightning)."},
        {AbilityId::Arc, "Arc", SkillLine::EnergyWeapons, 75, 8, false,
         "Electricity jumping from the target to three more foes at 70% (Chain Lightning)."},
        {AbilityId::EmpPulse, "EMP Pulse", SkillLine::EnergyWeapons, 100, 10, false,
         "A burst round the target: robots within three hexes take EMP and stop (Nova)."},
        {AbilityId::PlasmaSplash, "Plasma Splash", SkillLine::EnergyWeapons, 150, 9, false,
         "Plasma bursting over the target and every foe next to it (Meteor's splash)."},
        {AbilityId::StaticField, "Static Field", SkillLine::EnergyWeapons, 200, 12, false,
         "Every foe within four hexes loses a quarter of its life (half that for bosses) (Static Field)."},
        {AbilityId::SpinUp, "Spin-Up", SkillLine::HeavyWeapons, 25, 2, true,
         "While on: the barrels keep spinning, 30% faster fire, 2 AP a second (Fanaticism's speed)."},
        {AbilityId::SuppressingFire, "Suppressing Fire", SkillLine::HeavyWeapons, 50, 8, false,
         "Fire across every foe in reach at half damage: slowed, and monsters run (Howl / Taunt)."},
        {AbilityId::FlameWall, "Flame Wall", SkillLine::HeavyWeapons, 75, 9, false,
         "Burning ground round the target: it and every foe beside it burn (Firewall)."},
        {AbilityId::RocketVolley, "Rocket Volley", SkillLine::HeavyWeapons, 100, 10, false,
         "Three blasts: the target and the two foes nearest it, each bursting round (Multiple Shot's rockets)."},
        {AbilityId::Brace, "Brace", SkillLine::HeavyWeapons, 150, 2, true,
         "While on: 30% less damage taken and no knockback, 2 AP a second (Iron Skin)."},
        {AbilityId::MiniNuke, "Mini-Nuke", SkillLine::HeavyWeapons, 200, 20, false,
         "A huge blast three hexes round at triple damage, leaving radiation (Meteor)."},
        {AbilityId::FragToss, "Frag Toss", SkillLine::Demolitions, 25, 5, false,
         "A grenade at the target, bursting on everyone next to it."},
        {AbilityId::Molotov, "Molotov", SkillLine::Demolitions, 50, 6, false,
         "A firebomb: everyone next to the target burns (Fire Blast)."},
        {AbilityId::ClusterBomb, "Cluster Bomb", SkillLine::Demolitions, 75, 10, false,
         "One grenade becoming five bursts round the target."},
        {AbilityId::MineField, "Mine Field", SkillLine::Demolitions, 100, 8, false,
         "Three mines on the way to the target; each bursts when a foe steps next to it (Lightning Sentry)."},
        {AbilityId::PlasmaMine, "Plasma Mine", SkillLine::Demolitions, 150, 9, false,
         "A mine that melts and slows what sets it off."},
        {AbilityId::KnifeFan, "Knife Fan", SkillLine::Demolitions, 175, 7, false,
         "Throwing knives at every foe within four hexes (Blade Fury)."},
        {AbilityId::RemoteDetonation, "Remote Detonation", SkillLine::Demolitions, 200, 6, false,
         "Every mine you laid goes off at once, half again as hard (Death Sentry)."},
        {AbilityId::FieldDressing, "Field Dressing", SkillLine::Medicine, 25, 5, false,
         "Heals you or a hurt companion next to you and stops bleeding and burning."},
        {AbilityId::StimBurst, "Stim Burst", SkillLine::Medicine, 50, 9, false,
         "Healing over five seconds for you and every companion within three hexes (Prayer)."},
        {AbilityId::ChemMastery, "Chem Mastery", SkillLine::Medicine, 75, 0, false,
         "Stimpaks and chems keep working: ten seconds of healing after each one.", true},
        {AbilityId::Purge, "Purge", SkillLine::Medicine, 100, 7, false,
         "Poison, bleeding, burning and radiation gone from you and companions within three hexes (Cleansing)."},
        {AbilityId::Revive, "Revive", SkillLine::Medicine, 150, 15, false,
         "A fallen companion within three hexes gets back up with a third of its life."},
        {AbilityId::AdrenalineShot, "Adrenaline Shot", SkillLine::Medicine, 200, 10, false,
         "Ten seconds faster and half again as hard, then five seconds weakened (Fanaticism)."},
        {AbilityId::Intimidate, "Intimidate", SkillLine::Leadership, 25, 6, false,
         "Foes within five hexes of a lower level, or badly hurt, flee for a while (Howl)."},
        {AbilityId::Rally, "Rally", SkillLine::Leadership, 50, 2, true,
         "An aura: you and companions within four hexes hit harder (Might)."},
        {AbilityId::Inspire, "Inspire", SkillLine::Leadership, 75, 2, true,
         "An aura: you and companions within four hexes take less damage (Resist All)."},
        {AbilityId::Persuade, "Persuade", SkillLine::Leadership, 100, 12, false,
         "A monster no higher in level than you fights on your side for fifteen seconds; not elites (Conversion)."},
        {AbilityId::Negotiate, "Negotiate", SkillLine::Leadership, 150, 0, false,
         "Foes drop more caps, and merchants pay better (Find Gold).", true},
        {AbilityId::CommandersCall, "Commander's Call", SkillLine::Leadership, 200, 14, false,
         "Every companion within six hexes acts at once and moves and strikes faster for eight seconds (Battle Command)."},
        {AbilityId::DeployTurret, "Deploy Turret", SkillLine::Engineering, 25, 8, false,
         "A machine-gun turret beside you for thirty seconds; two at most (the Assassin's sentries)."},
        {AbilityId::Eyebot, "Eyebot", SkillLine::Engineering, 50, 8, false,
         "A floating scout whose laser marks foes: a marked foe takes a quarter more from everyone (Raven)."},
        {AbilityId::MisterHandy, "Mister Handy", SkillLine::Engineering, 75, 12, false,
         "A companion robot with a flamer that mends you while it is near (Raise Skeleton)."},
        {AbilityId::Protectron, "Protectron", SkillLine::Engineering, 100, 15, false,
         "A slow, heavily armoured robot with a laser that draws foes (Clay Golem)."},
        {AbilityId::Assaultron, "Assaultron", SkillLine::Engineering, 150, 18, false,
         "A fast robot that tears into foes with its claws (Iron Golem)."},
        {AbilityId::SentryBot, "Sentry Bot", SkillLine::Engineering, 175, 22, false,
         "A war machine with a minigun (Fire Golem)."},
        {AbilityId::FieldRepair, "Field Repair", SkillLine::Engineering, 200, 10, false,
         "Your robots within six hexes mended by half their life, and you by a tenth (Golem Mastery)."},
        {AbilityId::Hack, "Hack", SkillLine::Science, 25, 10, false,
         "A robot or turret (not a boss) fights for you for twenty seconds (Conversion)."},
        {AbilityId::Overload, "Overload", SkillLine::Science, 50, 9, false,
         "A robot or turret's core bursts: a third of its life to it and to everyone next to it (Corpse Explosion)."},
        {AbilityId::Scan, "Scan", SkillLine::Science, 75, 6, false,
         "The target's weak spots found: its resistances a quarter lower for ten seconds (Lower Resist)."},
        {AbilityId::RadPulse, "Rad Pulse", SkillLine::Science, 100, 11, false,
         "Radiation through every living foe within three hexes, burning over five seconds (Poison Nova)."},
        {AbilityId::NeuralDisruptor, "Neural Disruptor", SkillLine::Science, 150, 12, false,
         "The target and the foes next to it turn on whoever is near for six seconds; not bosses (Confuse)."},
        {AbilityId::Teleport, "Teleport", SkillLine::Science, 200, 8, false,
         "A prototype jump: away from a foe when you shoot, beside it when you fight up close (Teleport)."},
        {AbilityId::SneakAttack, "Sneak Attack", SkillLine::Infiltration, 25, 5, false,
         "A strike at double damage, triple on a foe that hasn't seen you (Fallout's sneak criticals)."},
        {AbilityId::SmokeBomb, "Smoke Bomb", SkillLine::Infiltration, 50, 8, false,
         "Foes within four hexes lose you; for four seconds only those right beside you can find you (Cloak of Shadows)."},
        {AbilityId::ShadowStep, "Shadow Step", SkillLine::Infiltration, 75, 7, false,
         "A hop to the far side of a foe and a strike at 150% (Burst of Speed)."},
        {AbilityId::Pickpocket, "Pickpocket", SkillLine::Infiltration, 100, 6, false,
         "Lifts a stimpak off a foe next to you and leaves it reeling a moment."},
        {AbilityId::StealthField, "Stealth Field", SkillLine::Infiltration, 150, 3, true,
         "A Stealth Boy without the Stealth Boy: while on, only foes beside you can find you (Fade)."},
        {AbilityId::MarkForDeath, "Mark for Death", SkillLine::Infiltration, 200, 8, false,
         "The target takes 50% more from everyone for ten seconds (Amplify Damage)."},
        {AbilityId::Tame, "Tame", SkillLine::Survival, 25, 12, false,
         "A wasteland animal no higher in level than you joins you for good; one at a time (Summon Spirit Wolf)."},
        {AbilityId::PoisonBlade, "Poison Blade", SkillLine::Survival, 50, 2, true,
         "While on, every hit poisons (Poison Dagger)."},
        {AbilityId::Snare, "Snare", SkillLine::Survival, 75, 6, false,
         "A trap that holds a foe for three seconds and slows it after (Bear Trap)."},
        {AbilityId::Scavenge, "Scavenge", SkillLine::Survival, 100, 0, false,
         "The fallen sometimes give one more pick of treasure (Find Item).", true},
        {AbilityId::PackLeader, "Pack Leader", SkillLine::Survival, 150, 2, true,
         "An aura: your beasts and robots within six hexes hit 30% harder and heal (Heart of Wolverine)."},
        {AbilityId::MysteriousStranger, "Mysterious Stranger", SkillLine::Survival, 200, 20, false,
         "He appears and finishes a foe below half its life; not bosses (Fallout's own)."},
    };
    return kList;
}

const Ability& ability(AbilityId id) {
    for (const Ability& a : abilityList())
        if (a.id == id) return a;
    return abilityList().front();
}

std::vector<AbilityId> abilitiesFor(const std::array<int, kSkillCount>& skills) {
    std::vector<AbilityId> out;
    for (const Ability& a : abilityList())
        if (skillLinePercent(a.line, skills) >= a.unlockPercent) out.push_back(a.id);
    return out;
}

int abilityBonusPercent(const Ability& a, int linePercent) { return std::max(0, linePercent - a.unlockPercent) / 5; }

int scavengePercent(int survivalPercent) { return survivalPercent >= 100 ? 25 + (survivalPercent - 100) / 4 : 0; }

int negotiateCapsPercent(int leadershipPercent) {
    return leadershipPercent >= 150 ? 150 + (leadershipPercent - 150) / 2 : 100;
}

int maxActionPoints(const Special& s) { return 10 + 2 * s[Stat::Agility]; }
float apPerSecond(const Special& s) { return 1.0f + s[Stat::Intelligence] / 3.0f; }

}  // namespace canaveral
