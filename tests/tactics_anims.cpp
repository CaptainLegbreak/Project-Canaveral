// A Fallout Tactics character doing each of Canaveral's actions with a weapon (tacticsanim.h): one row per action,
// frames across, facing south-east; prints which sequence each action picked.
// Usage: tactics_anims <spr-character_0.bos> <sprite path, e.g. sprites/characters/LeatherMale.spr> <out.ppm>
//        [Fallout 2 weapon animation code, default 7 (rifle)] [stance: stand | crouch | prone]
#include "../src/tactics.h"
#include "../src/tacticsanim.h"
#include "../src/ziparchive.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    std::string err;
    auto zip = ZipArchive::open(argv[1], &err);
    if (!zip) return 1;
    std::string path = argv[2];
    for (char& c : path) c = char(std::tolower(static_cast<unsigned char>(c)));
    std::vector<uint8_t> b;
    TacticsSprite s;
    if (!zip->read(path, &b) || !parseTacticsSprite(b, &s, &err)) {
        std::printf("%s: %s\n", path.c_str(), err.c_str());
        return 1;
    }
    const int weapon = argc > 4 ? std::atoi(argv[4]) : 7;
    const std::string st = argc > 5 ? argv[5] : "stand";
    const TacticsStance stance = st == "crouch" ? TacticsStance::Crouch : st == "prone" ? TacticsStance::Prone
                                                                                      : TacticsStance::Stand;
    struct Row {
        const char* name;
        TacticsAction action;
        DamageType damage;
        bool burst;
    };
    const Row rows[] = {{"idle", TacticsAction::Idle, DamageType::Normal, false},
                        {"walk", TacticsAction::Walk, DamageType::Normal, false},
                        {"run", TacticsAction::Run, DamageType::Normal, false},
                        {"shoot", TacticsAction::AttackSingle, DamageType::Normal, false},
                        {"burst", TacticsAction::AttackBurst, DamageType::Normal, false},
                        {"hit", TacticsAction::Hit, DamageType::Normal, false},
                        {"die (bullets)", TacticsAction::Die, DamageType::Normal, true},
                        {"die (plasma)", TacticsAction::Die, DamageType::Plasma, false},
                        {"die (fire)", TacticsAction::Die, DamageType::Fire, false}};
    // Where the feet are: the bottom middle of the first standing frame (rectangles are in the sprite's own frame).
    int footX = 0, footY = 0;
    {
        const std::string stand = tacticsSequence(s, TacticsStance::Stand, TacticsAction::Idle, 0);
        const int si = s.findSequence(stand);
        if (si >= 0 && s.sequences[size_t(si)].collection >= 0) {
            const TacticsCollection& c = s.collections[size_t(s.sequences[size_t(si)].collection)];
            const RgbaImage img = composeTacticsFrame(c, 0, 0);
            footX = img.left + img.width / 2, footY = img.top + img.height;
        }
    }
    const int cols = 8, cell = 110;
    const int W = cols * cell, H = int(sizeof(rows) / sizeof(rows[0])) * cell;
    std::vector<uint8_t> rgb(size_t(W) * H * 3, 70);
    int missing = 0;
    for (size_t r = 0; r < sizeof(rows) / sizeof(rows[0]); ++r) {
        const std::string name = tacticsSequence(s, stance, rows[r].action, weapon, rows[r].damage, rows[r].burst);
        std::printf("%-14s %s\n", rows[r].name, name.empty() ? "(none)" : name.c_str());
        if (name.empty()) {
            ++missing;
            continue;
        }
        const TacticsSequence& q = s.sequences[size_t(s.findSequence(name))];
        if (q.collection < 0) continue;
        const TacticsCollection& c = s.collections[size_t(q.collection)];
        std::vector<int> frames;
        for (int f : q.frames)
            if (f >= 0 && f < c.frameCount) frames.push_back(f);
        for (int k = 0; k < cols && !frames.empty(); ++k) {
            const int f = frames[size_t(k) * frames.size() / cols];
            const RgbaImage img = composeTacticsFrame(c, f, std::min(c.dirCount - 1, c.dirCount / 4));
            // Centre each frame on its rectangle's origin (the character's feet) in the cell.
            const int ox = k * cell + cell / 2 + img.left - footX, oy = int(r) * cell + cell - 12 + img.top - footY;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    const int X = ox + x, Y = oy + y;
                    if (X < k * cell || X >= (k + 1) * cell || Y < int(r) * cell || Y >= int(r + 1) * cell) continue;
                    const Rgba p = img.pixels[size_t(y) * img.width + x];
                    uint8_t* o = &rgb[(size_t(Y) * W + X) * 3];
                    o[0] = uint8_t((p.r * p.a + o[0] * (255 - p.a)) / 255);
                    o[1] = uint8_t((p.g * p.a + o[1] * (255 - p.a)) / 255);
                    o[2] = uint8_t((p.b * p.a + o[2] * (255 - p.a)) / 255);
                }
        }
    }
    std::FILE* f = std::fopen(argv[3], "wb");
    if (!f) return 1;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return missing ? 1 : 0;
}
