#include "tacticsanim.h"

#include <algorithm>
#include <cstdint>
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

std::string tacticsOverlay(const TacticsSprite& sprite, const std::string& sequence) {
    if (sequence.empty()) return "";
    const std::string o = sequence + "Overlay";
    return sprite.findSequence(o) >= 0 ? o : "";
}

TacticsLook tacticsLook(unsigned seed) {
    // A small, fixed random generator so a seed always gives the same look everywhere.
    uint32_t x = seed * 2654435761u + 12345u;
    auto next = [&]() {
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        return x;
    };
    static const Rgba kSkin[] = {{255, 220, 190, 255}, {240, 195, 160, 255}, {225, 175, 135, 255}, {195, 140, 100, 255},
                                 {160, 110, 75, 255},  {125, 85, 55, 255},   {95, 62, 40, 255}};
    static const Rgba kHair[] = {{30, 25, 20, 255},   {70, 45, 25, 255},  {120, 80, 40, 255}, {200, 170, 100, 255},
                                 {150, 60, 30, 255},  {150, 150, 150, 255}, {230, 230, 225, 255}, {120, 30, 140, 255},
                                 {40, 120, 60, 255}};
    static const Rgba kCloth[] = {{120, 110, 80, 255}, {90, 100, 70, 255}, {110, 70, 50, 255}, {70, 80, 95, 255},
                                  {130, 120, 110, 255}, {60, 60, 60, 255}, {140, 100, 60, 255}};
    TacticsLook l;
    l.skin = kSkin[next() % (sizeof(kSkin) / sizeof(kSkin[0]))];
    l.hair = kHair[next() % 7 == 0 ? 7 + next() % 2 : next() % 7];  // a dyed one now and then
    l.clothing = kCloth[next() % (sizeof(kCloth) / sizeof(kCloth[0]))];
    l.clothingStrength = next() % 2 ? 0.6f : 0.0f;
    return l;
}

std::vector<Rgba> tintPalette(const std::vector<Rgba>& palette, Rgba colour, float strength) {
    std::vector<Rgba> out = palette;
    if (strength <= 0) return out;
    const float cl = (0.30f * colour.r + 0.59f * colour.g + 0.11f * colour.b) / 255.0f;
    for (Rgba& p : out) {
        // The colour at the pixel's brightness: scaled so the colour's own brightness lands on the pixel's.
        const float l = (0.30f * p.r + 0.59f * p.g + 0.11f * p.b) / 255.0f;
        const float k = cl > 0.01f ? l / cl : 0.0f;
        auto mix = [&](uint8_t a, uint8_t c) {
            const float v = std::min(255.0f, c * k);
            return uint8_t(a + (v - a) * strength + 0.5f);
        };
        p = {mix(p.r, colour.r), mix(p.g, colour.g), mix(p.b, colour.b), p.a};
    }
    return out;
}

TacticsLookPalettes lookPalettes(const TacticsCollection& c, const TacticsLook& look) {
    TacticsLookPalettes p;
    p.skin = tintPalette(c.palettes[1], look.skin, 0.8f);
    p.hair = tintPalette(c.palettes[2], look.hair, 0.9f);
    p.clothing = tintPalette(c.palettes[3], look.clothing, look.clothingStrength);
    return p;
}

}  // namespace canaveral
