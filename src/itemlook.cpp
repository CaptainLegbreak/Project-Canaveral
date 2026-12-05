#include "itemlook.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace canaveral {

const char* finishName(Finish f) {
    static const char* kNames[] = {"None", "Gold", "Chrome", "Gunmetal", "Ember", "Toxic", "Arc", "Black",
                                   "Rust", "Copper", "Ivory"};
    return f < Finish::Count ? kNames[int(f)] : "?";
}

namespace {

bool contains(const std::string& s, const char* k) {
    std::string a = s, b = k;
    for (char& c : a) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : b) c = char(std::tolower(static_cast<unsigned char>(c)));
    return a.find(b) != std::string::npos;
}

// FNV-1a: the same on every platform, so a unique always gets the same finish.
uint32_t fnv(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return h;
}

struct Tint {
    float r, g, b;   // the finish's colour at full light
    float keep;      // how much of the art's own colour stays (0..1)
    float contrast;  // >1 deepens shadows and brightens highlights (polished metal)
    float lift = 0;  // raises the darkest tones so a dark finish keeps its shape against the inventory's black
};

Tint tintOf(Finish f) {
    switch (f) {
    case Finish::Gold: return {1.00f, 0.80f, 0.30f, 0.15f, 1.25f};
    case Finish::Chrome: return {0.92f, 0.95f, 1.00f, 0.10f, 1.40f};
    case Finish::Gunmetal: return {0.60f, 0.68f, 0.82f, 0.25f, 1.10f, 0.08f};
    case Finish::Ember: return {1.00f, 0.38f, 0.15f, 0.20f, 1.15f};
    case Finish::Toxic: return {0.55f, 1.00f, 0.25f, 0.20f, 1.10f};
    case Finish::Arc: return {0.40f, 0.70f, 1.00f, 0.20f, 1.15f};
    case Finish::Black: return {0.50f, 0.52f, 0.58f, 0.15f, 1.20f, 0.18f};
    case Finish::Rust: return {0.80f, 0.45f, 0.25f, 0.30f, 1.00f};
    case Finish::Copper: return {0.95f, 0.55f, 0.35f, 0.20f, 1.15f};
    case Finish::Ivory: return {1.00f, 0.96f, 0.85f, 0.20f, 0.90f};
    default: return {1, 1, 1, 1, 1};
    }
}

}  // namespace

Finish finishFor(const LootItem& item) {
    if (item.quality != Quality::Unique) return Finish::None;
    const std::string& n = item.name;
    // A unique on its own named piece (Blondie's Dog Tags, Anna's Gold Locket, the Mega Power Fist...) already has
    // its own picture.
    if (item.base == n || item.base.find("'s ") != std::string::npos || item.base.find("' ") != std::string::npos)
        return Finish::None;
    // Its name first: "Golden Gloves", "Chrome", "Black Widow"...
    if (contains(n, "gold")) return Finish::Gold;
    if (contains(n, "silver") || contains(n, "chrome") || contains(n, "platinum")) return Finish::Chrome;
    if (contains(n, "black") || contains(n, "shadow") || contains(n, "night") || contains(n, "dark")) return Finish::Black;
    if (contains(n, "rust") || contains(n, "junk") || contains(n, "scrap")) return Finish::Rust;
    if (contains(n, "copper") || contains(n, "bronze") || contains(n, "brass")) return Finish::Copper;
    if (contains(n, "ivory") || contains(n, "bone") || contains(n, "white") || contains(n, "pearl")) return Finish::Ivory;
    // Then its powers: the strongest added element.
    int fire = 0, rad = 0, arc = 0;
    for (const ItemProperty& p : item.properties) {
        const int v = std::max(p.min, p.max);
        if (p.property == Property::FireDamage) fire += v;
        if (p.property == Property::PoisonDamage || p.property == Property::PlasmaDamage) rad += v;
        if (p.property == Property::ElectricalDamage || p.property == Property::EmpDamage ||
            p.property == Property::LaserDamage)
            arc += v;
    }
    if (fire > 0 && fire >= rad && fire >= arc) return Finish::Ember;
    if (rad > 0 && rad >= arc) return Finish::Toxic;
    if (arc > 0) return Finish::Arc;
    // Otherwise one of the metals, fixed by its name.
    static const Finish kMetals[] = {Finish::Gold, Finish::Gunmetal, Finish::Chrome, Finish::Copper, Finish::Gold,
                                     Finish::Black};
    return kMetals[fnv(n) % (sizeof(kMetals) / sizeof(kMetals[0]))];
}

std::array<uint8_t, 256> finishRemap(Finish f, const std::array<Rgb, 256>& palette) {
    std::array<uint8_t, 256> remap{};
    for (int i = 0; i < 256; ++i) remap[size_t(i)] = uint8_t(i);
    if (f == Finish::None || f >= Finish::Count) return remap;
    const Tint t = tintOf(f);
    auto animated = [](int i) { return i >= 229 && i <= 254; };
    for (int i = 1; i < 256; ++i) {
        if (animated(i)) continue;
        const Rgb& c = palette[size_t(i)];
        // Light level of the art's pixel, with the finish's contrast around the middle.
        float l = (0.30f * c.r + 0.59f * c.g + 0.11f * c.b) / 255.0f;
        l = std::clamp(0.5f + (l - 0.5f) * t.contrast, 0.0f, 1.0f);
        l = t.lift + (1 - t.lift) * l;
        const float r = (1 - t.keep) * t.r * l * 255 + t.keep * c.r;
        const float g = (1 - t.keep) * t.g * l * 255 + t.keep * c.g;
        const float b = (1 - t.keep) * t.b * l * 255 + t.keep * c.b;
        // The closest colour in Fallout's palette (weighted for the eye), never transparent nor an animated one.
        int best = i;
        float bestD = 1e30f;
        for (int j = 1; j < 256; ++j) {
            if (animated(j)) continue;
            const Rgb& p = palette[size_t(j)];
            const float dr = p.r - r, dg = p.g - g, db = p.b - b;
            const float d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
            if (d < bestD) bestD = d, best = j;
        }
        remap[size_t(i)] = uint8_t(best);
    }
    return remap;
}

Finish visibleFinish(Finish f, const FrmFrame& art, const std::array<Rgb, 256>& palette) {
    if (f == Finish::None || art.pixels.empty()) return f;
    // How far the finish moves the art's colours, on average over its visible pixels.
    auto change = [&](Finish g) {
        const auto remap = finishRemap(g, palette);
        double sum = 0;
        int n = 0;
        for (uint8_t i : art.pixels) {
            if (!i) continue;
            const Rgb &a = palette[i], &b = palette[remap[i]];
            sum += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
            ++n;
        }
        return n ? sum / n : 0.0;
    };
    const double kEnough = 60;  // summed over the three channels
    if (change(f) >= kEnough) return f;
    Finish best = f;
    double bestChange = change(f);
    for (Finish g : {Finish::Chrome, Finish::Black, Finish::Copper, Finish::Gunmetal, Finish::Gold}) {
        if (g == f) continue;
        const double c = change(g);
        if (c >= kEnough) return g;
        if (c > bestChange) bestChange = c, best = g;
    }
    return best;
}

}  // namespace canaveral
