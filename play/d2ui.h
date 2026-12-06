// Diablo II's interface for the prototype (the owner's ruling, Dec 6: Diablo's inventory, menus and panels "for the
// time being"; Fallout is the skin): the control panel with its life and mana globes, skill buttons with Diablo II's
// skill icons, the character and inventory panels, tooltips and its fonts, all read from the player's Diablo II
// install (mpq.h). Positions are Diablo II's own at 800 x 600.
#pragma once

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "abilities.h"
#include "mpq.h"

namespace canaveral {

namespace d2 {

constexpr Rgb kWhite{230, 230, 230}, kRed{255, 77, 77}, kGreen{0, 255, 0}, kBlue{105, 105, 255}, kGold{199, 179, 119},
    kGrey{140, 140, 140}, kTan{208, 194, 125}, kOrange{255, 168, 0}, kYellow{255, 255, 100};

// Diablo II's colour for an item quality (loot.h: Normal, Magic, Rare, Legendary, Unique).
inline Rgb qualityColour(int q) {
    static const Rgb c[] = {kWhite, kBlue, kYellow, kOrange, kGold};
    return c[std::clamp(q, 0, 4)];
}

// Each ability wears the icon of the Diablo II skill it echoes (CANAVERAL_SKILLS.md): which class's icon file and
// which frame (Diablo II lays a class's icons out in its skill order, two frames each).
struct IconRef { int file; int frame; };
enum IconFile { Am, Ba, Ne, Pa, So, As, Dr, Generic, kIconFiles };
inline IconRef iconFor(AbilityId id) {
    switch (id) {
        case AbilityId::AimedShot: return {Am, 32};          // Guided Arrow
        case AbilityId::BurstFire: return {Am, 12};          // Multiple Shot
        case AbilityId::PenetratingRound: return {Am, 54};   // Pierce
        case AbilityId::Kneecap: return {Am, 22};            // Slow Missiles
        case AbilityId::FanTheHammer: return {Am, 40};       // Strafe
        case AbilityId::Ricochet: return {Am, 0};            // Magic Arrow
        case AbilityId::DeadEye: return {Am, 34};            // Penetrate
        case AbilityId::PowerSwing: return {Ba, 0};          // Bash
        case AbilityId::Cleave: return {Ba, 14};             // Double Swing
        case AbilityId::Charge: return {Pa, 22};             // Charge
        case AbilityId::Whirlwind: return {Ba, 50};          // Whirlwind
        case AbilityId::Rend: return {Dr, 34};               // Rabies
        case AbilityId::Execute: return {Ba, 52};            // Berserk
        case AbilityId::Haymaker: return {As, 38};           // Dragon Tail
        case AbilityId::Combo: return {As, 6};               // Tiger Strike
        case AbilityId::ParalyzingPalm: return {As, 18};     // Dragon Claw
        case AbilityId::IronFist: return {As, 16};           // Fists of Fire
        case AbilityId::Counter: return {As, 24};            // Weapon Block
        case AbilityId::GroundPound: return {As, 48};        // Dragon Flight
        case AbilityId::Overcharge: return {So, 22};         // Fire Ball
        case AbilityId::BeamSweep: return {So, 26};          // Lightning
        case AbilityId::Arc: return {So, 34};                // Chain Lightning
        case AbilityId::EmpPulse: return {So, 24};           // Nova
        case AbilityId::PlasmaSplash: return {So, 40};       // Meteor
        case AbilityId::StaticField: return {So, 12};        // Static Field
        case AbilityId::SpinUp: return {Ba, 44};             // Increased Speed
        case AbilityId::SuppressingFire: return {Ba, 22};    // Taunt
        case AbilityId::FlameWall: return {So, 30};          // Fire Wall
        case AbilityId::RocketVolley: return {Am, 20};       // Exploding Arrow
        case AbilityId::Brace: return {Ba, 38};              // Iron Skin
        case AbilityId::MiniNuke: return {Dr, 56};           // Armageddon
        case AbilityId::FragToss: return {As, 0};            // Fire Blast
        case AbilityId::Molotov: return {Dr, 8};             // Firestorm
        case AbilityId::ClusterBomb: return {Ne, 16};        // Corpse Explosion
        case AbilityId::MineField: return {As, 40};          // Lightning Sentry
        case AbilityId::PlasmaMine: return {As, 42};         // Wake of Inferno
        case AbilityId::KnifeFan: return {As, 30};           // Blade Fury
        case AbilityId::RemoteDetonation: return {As, 50};   // Death Sentry
        case AbilityId::FieldDressing: return {Pa, 10};      // Holy Bolt
        case AbilityId::StimBurst: return {Pa, 6};           // Prayer
        case AbilityId::ChemMastery: return {Ba, 10};        // Find Potion
        case AbilityId::Purge: return {Pa, 26};              // Cleansing
        case AbilityId::Revive: return {Ne, 58};             // Revive
        case AbilityId::AdrenalineShot: return {Pa, 52};     // Fanaticism
        case AbilityId::Intimidate: return {Ba, 8};          // Howl
        case AbilityId::Rally: return {Pa, 4};               // Might
        case AbilityId::Inspire: return {Pa, 58};            // Salvation
        case AbilityId::Persuade: return {Pa, 40};           // Conversion
        case AbilityId::Negotiate: return {Ba, 32};          // Find Item
        case AbilityId::CommandersCall: return {Ba, 58};     // Battle Command
        case AbilityId::DeployTurret: return {As, 20};       // Charged Bolt Sentry
        case AbilityId::Eyebot: return {Dr, 0};              // Raven
        case AbilityId::MisterHandy: return {Ne, 8};         // Raise Skeleton
        case AbilityId::Protectron: return {Ne, 18};         // Clay Golem
        case AbilityId::Assaultron: return {Ne, 48};         // Iron Golem
        case AbilityId::SentryBot: return {Ne, 56};          // Fire Golem
        case AbilityId::FieldRepair: return {Ne, 26};        // Golem Mastery
        case AbilityId::Hack: return {Pa, 40};               // Conversion
        case AbilityId::Overload: return {Ne, 16};           // Corpse Explosion
        case AbilityId::Scan: return {Ne, 50};               // Lower Resist
        case AbilityId::RadPulse: return {Ne, 52};           // Poison Nova
        case AbilityId::NeuralDisruptor: return {Ne, 30};    // Confuse
        case AbilityId::Teleport: return {So, 36};           // Teleport
        case AbilityId::SneakAttack: return {As, 28};        // Cobra Strike
        case AbilityId::SmokeBomb: return {As, 26};          // Cloak of Shadows
        case AbilityId::ShadowStep: return {As, 14};         // Burst of Speed
        case AbilityId::Pickpocket: return {Ba, 32};         // Find Item
        case AbilityId::StealthField: return {As, 32};       // Fade
        case AbilityId::MarkForDeath: return {Ne, 0};        // Amplify Damage
        case AbilityId::Tame: return {Dr, 12};               // Summon Spirit Wolf
        case AbilityId::PoisonBlade: return {Ne, 14};        // Poison Dagger
        case AbilityId::Snare: return {As, 10};              // Shock Web
        case AbilityId::Scavenge: return {Ba, 32};           // Find Item
        case AbilityId::PackLeader: return {Dr, 30};         // Heart of Wolverine
        case AbilityId::MysteriousStranger: return {As, 34}; // Shadow Warrior
        default: return {Generic, 2};                        // a plain attack
    }
}

}  // namespace d2

class D2Ui {
public:
    MpqSet mpq;
    Palette256 pal{};
    D2Font font16, font8, exocet, big;  // big: font42, the game menu's
    Dc6 ctrl, globes, overlap, invchar, border, runButton;
    Dc6 icons[d2::kIconFiles];
    bool ok = false;

    bool load(const std::vector<std::string>& dirs) {
        for (const std::string& dir : dirs) {
            MpqSet m;
            for (const char* n : {"Patch_D2.mpq", "patch_d2.mpq", "d2exp.mpq", "D2EXP.MPQ", "d2data.mpq", "D2DATA.MPQ"})
                m.add(MpqArchive::open(dir + "/" + n));
            std::vector<uint8_t> b;
            if (m.empty() || !m.read("data\\global\\palette\\ACT1\\pal.dat", &b) || !parseD2Palette(b, &pal)) continue;
            mpq = std::move(m);
            break;
        }
        if (mpq.empty()) return false;
        auto dc6 = [&](const std::string& path, Dc6* out) {
            std::vector<uint8_t> b;
            return mpq.read(path, &b) && parseDc6(b, out);
        };
        const std::string p = "data\\global\\ui\\PANEL\\";
        ok = dc6(p + "800ctrlpnl7.dc6", &ctrl) && dc6(p + "hlthmana.dc6", &globes) && dc6(p + "overlap.dc6", &overlap) &&
             dc6(p + "invchar6.dc6", &invchar) && dc6(p + "800borderframe.dc6", &border) && dc6(p + "runbutton.dc6", &runButton) &&
             font16.load(mpq, "data\\local\\font\\latin\\font16") && font8.load(mpq, "data\\local\\font\\latin\\font8");
        if (!exocet.load(mpq, "data\\local\\font\\latin\\fontexocet10")) exocet = font16;
        big.load(mpq, "data\\local\\font\\latin\\font42");
        const char* names[] = {"Am", "Ba", "Ne", "Pa", "So", "As", "Dr", ""};
        for (int k = 0; k < d2::kIconFiles; ++k) dc6("data\\global\\ui\\SPELLS\\" + std::string(names[k]) + "Skillicon.dc6", &icons[k]);
        return ok;
    }

    void frame(Image& img, const Dc6& d, int index, int x, int bottom) const {  // Diablo II places cels by their bottom
        if (index < int(d.frames.size())) drawDc6(img, d.frames[size_t(index)], pal, x, bottom - d.frames[size_t(index)].height);
    }

    void shade(Image& img, int x, int y, int w, int h, int keep = 70) const {
        for (int yy = std::max(0, y); yy < std::min(img.height, y + h); ++yy)
            for (int xx = std::max(0, x); xx < std::min(img.width, x + w); ++xx) {
                uint8_t* o = &img.rgb[size_t(yy * img.width + xx) * 3];
                for (int k = 0; k < 3; ++k) o[k] = uint8_t(o[k] * keep / 256);
            }
    }
    void fill(Image& img, int x, int y, int w, int h, Rgb c) const {
        for (int yy = std::max(0, y); yy < std::min(img.height, y + h); ++yy)
            for (int xx = std::max(0, x); xx < std::min(img.width, x + w); ++xx) {
                uint8_t* o = &img.rgb[size_t(yy * img.width + xx) * 3];
                o[0] = c.r, o[1] = c.g, o[2] = c.b;
            }
    }

    void text(Image& img, int x, int y, const std::string& s, Rgb c, bool small = false) const {
        (small ? font8 : font16).draw(img, x, y, s, c, pal);
    }
    void centred(Image& img, int cx, int y, const std::string& s, Rgb c, bool small = false) const {
        text(img, cx - (small ? font8 : font16).width(s) / 2, y, s, c, small);
    }
    int width(const std::string& s, bool small = false) const { return (small ? font8 : font16).width(s); }

    void icon(Image& img, AbilityId id, int x, int y, bool pressed = false) const {
        const d2::IconRef r = d2::iconFor(id);
        const Dc6& d = icons[r.file];
        const int f = r.frame + (pressed ? 1 : 0);
        if (f < int(d.frames.size())) drawDc6(img, d.frames[size_t(f)], pal, x, y);
    }
    void attackIcon(Image& img, int x, int y) const {
        if (icons[d2::Generic].frames.size() > 2) drawDc6(img, icons[d2::Generic].frames[2], pal, x, y);  // Diablo II's Throw: a plain shot
    }

    // A tooltip as Diablo II draws an item's: lines centred in a dark box above the point (moved to stay on screen).
    void tooltip(Image& img, int x, int y, const std::vector<std::pair<std::string, Rgb>>& lines) const {
        if (lines.empty()) return;
        int w = 0;
        for (const auto& l : lines) w = std::max(w, width(l.first));
        const int lh = 16, h = int(lines.size()) * lh + 6;
        int bx = std::clamp(x - w / 2 - 6, 0, std::max(0, img.width - w - 12)), by = y - h - 4;
        if (by < 0) by = std::min(img.height - h, y + 24);
        shade(img, bx, by, w + 12, h, 40);
        for (size_t k = 0; k < lines.size(); ++k) centred(img, bx + 6 + w / 2, by + 3 + int(k) * lh, lines[k].first, lines[k].second);
    }

    // The control panel at the bottom: its stone frames, the life and mana globes filled to their share, and the
    // skill buttons (left: attack; right: the chosen ability).
    void controlPanel(Image& img, float life, float mana, AbilityId right, bool rightOn, bool running = true) const {
        const int W = img.width, H = img.height;
        // A globe's fill, from its bottom up.
        auto globe = [&](int f, int x, float share) {
            if (f >= int(globes.frames.size())) return;
            const Dc6Frame& g = globes.frames[size_t(f)];
            const int rows = int(80 * std::clamp(share, 0.0f, 1.0f) + 0.5f);
            if (rows > 0) drawDc6(img, g, pal, x, H - 13 - g.height, rows);
        };
        frame(img, ctrl, 0, 0, H);
        frame(img, ctrl, 1, W / 2 - 0xEB, H);
        frame(img, ctrl, 2, W / 2 - 0x6B, H);
        frame(img, ctrl, 3, W / 2 + 0x15, H);
        frame(img, ctrl, 4, W / 2 + 0x95, H);
        frame(img, ctrl, 5, W - 0x75, H);
        // The globes' fill over the frame's dark sockets, then their glass.
        globe(0, 0x1D, life);
        globe(1, W - 0x6F, mana);
        frame(img, overlap, 0, 0x1C, H - 5);
        frame(img, overlap, 1, W - 0x6E, H - 9);
        attackIcon(img, 117, H - 48);
        // The run / walk button (Diablo II's: walking shows the walker, running the runner).
        if (runButton.frames.size() >= 4) drawDc6(img, runButton.frames[running ? 2 : 0], pal, W / 2 - 0x91, H - 0x1C);
        if (right != AbilityId::Count) icon(img, right, W - 165, H - 48, rightOn);
    }

    // A panel (InvChar6: frames 0-3 the character, 4-7 the inventory), 320 x 432 from (x, y).
    void panel(Image& img, int first, int x, int y) const {
        frame(img, invchar, first, x, y + 256);
        frame(img, invchar, first + 1, x + 256, y + 256);
        frame(img, invchar, first + 2, x, y + 432);
        frame(img, invchar, first + 3, x + 256, y + 432);
    }
};

}  // namespace canaveral
