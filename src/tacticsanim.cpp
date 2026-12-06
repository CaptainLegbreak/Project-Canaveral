#include "tacticsanim.h"

#include <vector>

namespace canaveral {

const char* tacticsWeaponKind(int a) {
    switch (a) {
        case 1: return "Knife";
        case 2:
        case 3: return "Club";
        case 4: return "Spear";
        case 5: return "Pistol";
        case 6: return "SMG";
        case 7: return "Rifle";
        case 8: return "Heavy";
        case 9: return "Minigun";
        case 10: return "Rocket";
        default: return "";
    }
}

std::string tacticsSequence(const TacticsSprite& sprite, TacticsStance stance, TacticsAction action, int weapon,
                            DamageType damage, bool burst) {
    static const char* kStances[] = {"Stand", "Crouch", "Prone"};
    const std::string kind = tacticsWeaponKind(weapon);
    std::vector<std::string> tries;
    auto in = [&](TacticsStance s, const std::string& rest) { tries.push_back(kStances[int(s)] + rest); };
    auto everyStance = [&](const std::string& rest) {
        in(stance, rest);
        if (stance != TacticsStance::Stand) in(TacticsStance::Stand, rest);
    };
    // The melee attack each kind of weapon makes.
    auto meleeOf = [&]() -> std::string {
        if (kind == "Club") return "ClubSwing";
        if (kind == "Knife") return "KnifeSlash";
        if (kind == "Spear") return "SpearThrust";
        return "UnarmedOne";
    };
    switch (action) {
        case TacticsAction::Idle:
            everyStance("Breathe" + kind);
            everyStance(kind);
            everyStance("Breathe");
            everyStance("");
            break;
        case TacticsAction::Walk:
            if (stance == TacticsStance::Stand) in(stance, "Walk" + kind);
            everyStance("Walk");
            break;
        case TacticsAction::Run:
            in(TacticsStance::Stand, "Run");
            in(TacticsStance::Stand, "Walk" + kind);
            in(TacticsStance::Stand, "Walk");
            break;
        case TacticsAction::AttackBurst:
        case TacticsAction::AttackSingle: {
            if (kind.empty() || kind == "Club" || kind == "Knife" || kind == "Spear") {
                everyStance("Attack" + meleeOf());
                everyStance("AttackUnarmedOne");
                break;
            }
            const bool wantBurst = action == TacticsAction::AttackBurst || kind == "Minigun";
            const std::string first = wantBurst ? "Burst" : "Single", second = wantBurst ? "Single" : "Burst";
            // Keep the stance before the mode: a crouching burst the sprite lacks becomes a crouching single shot.
            in(stance, "Attack" + kind + first);
            in(stance, "Attack" + kind + second);
            in(TacticsStance::Stand, "Attack" + kind + first);
            in(TacticsStance::Stand, "Attack" + kind + second);
            // A gun the sprite has no pose for: the nearest that it has.
            for (const char* k : {"Rifle", "SMG", "Pistol", "Heavy"}) everyStance(std::string("Attack") + k + first);
            break;
        }
        case TacticsAction::AttackMelee:
            everyStance("Attack" + meleeOf());
            everyStance("AttackUnarmedOne");
            break;
        case TacticsAction::Throw:
            if (kind == "Spear") everyStance("AttackSpearThrow");
            everyStance("AttackThrow");
            break;
        case TacticsAction::Hit: everyStance("Recoil"); break;
        case TacticsAction::Dodge: everyStance("DodgeOne"); break;
        case TacticsAction::FallBack: everyStance("Fallback"); break;
        case TacticsAction::FallForward: everyStance("Fallforward"); break;
        case TacticsAction::GetUp: everyStance("Getupback"); break;
        case TacticsAction::Pickup: everyStance("Pickup"); break;
        case TacticsAction::Die:
            switch (damage) {
                case DamageType::Fire: tries.push_back("DeathFire"); break;
                case DamageType::Plasma:
                case DamageType::Laser: tries.push_back("DeathMelt"); break;
                case DamageType::Electrical:
                case DamageType::Emp: tries.push_back("DeathElectrify"); break;
                case DamageType::Explosion: tries.push_back("DeathExplode"); break;
                default:
                    if (burst) tries.push_back("DeathRiddled");
                    break;
            }
            tries.push_back("Death");
            everyStance("Fallback");
            break;
    }
    for (const std::string& t : tries)
        if (sprite.findSequence(t) >= 0) return t;
    return "";
}

}  // namespace canaveral
