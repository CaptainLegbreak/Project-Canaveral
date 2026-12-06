// Fallout's sounds: ACM files decoded to 16-bit PCM (libacm, ISC licence, in src/acm), and the names Fallout gives
// its sound effects, so the engine can play what the game plays from the player's own install.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace canaveral {

struct Pcm {
    int rate = 22050, channels = 1;
    std::vector<int16_t> samples;  // interleaved
};
// Effects are mono (their headers often claim two channels); music is stereo and comes back mixed down to mono when
// `mixDown` (the prototype's mixer is mono).
bool decodeAcm(const std::vector<uint8_t>& data, Pcm* out, bool music = false);

// A weapon's sound: kind 'A' attack, 'R' ready, 'O' out of ammunition, 'F' flying, 'H' hit; `code` the weapon's sound
// code (protos.h), `attack` 1 or 2, `variant` 1 or 2 ("SOUND\SFX\WAA1XXX1.ACM").
std::string weaponSoundName(char kind, char code, int attack, int variant);
// A person's falling sound: "HMXXXXBA" (a man, "HF" a woman) with the fall's two animation letters.
std::string personSoundName(bool female, const char* animation);

}  // namespace canaveral
