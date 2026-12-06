#include "sound.h"

#include <algorithm>
#include <cstring>

extern "C" {
#include "acm/libacm.h"
}

namespace canaveral {

namespace {
struct Mem {
    const std::vector<uint8_t>* data;
    size_t pos = 0;
};
int memRead(void* ptr, int size, int n, void* arg) {
    Mem* m = static_cast<Mem*>(arg);
    const size_t want = size_t(size) * size_t(n), left = m->data->size() - m->pos, take = std::min(want, left);
    std::memcpy(ptr, m->data->data() + m->pos, take);
    m->pos += take;
    return size > 0 ? int(take / size_t(size)) : 0;
}
int memSeek(void* arg, int offset, int whence) {
    Mem* m = static_cast<Mem*>(arg);
    long p = whence == 0 ? offset : whence == 1 ? long(m->pos) + offset : long(m->data->size()) + offset;
    if (p < 0 || size_t(p) > m->data->size()) return -1;
    m->pos = size_t(p);
    return 0;
}
int memLength(void* arg) { return int(static_cast<Mem*>(arg)->data->size()); }
int memClose(void*) { return 0; }
}  // namespace

bool decodeAcm(const std::vector<uint8_t>& data, Pcm* out, bool music) {
    Mem m{&data};
    acm_io_callbacks io{memRead, memSeek, memClose, memLength};
    ACMStream* acm = nullptr;
    // Fallout's ACM headers often claim two channels for mono sounds: force mono, as the game plays them.
    if (acm_open_decoder(&acm, &m, io, music ? 2 : 1) != 0 || !acm) return false;
    out->rate = int(acm_rate(acm));
    out->channels = 1;
    const int chans = int(acm_channels(acm));
    out->samples.assign(size_t(acm_pcm_total(acm)) * size_t(std::max(1, chans)), 0);  // frames times channels
    const int got = acm_read_loop(acm, out->samples.data(), unsigned(out->samples.size() * 2), 0, 2, 1);
    acm_close(acm);
    if (got <= 0) return false;
    out->samples.resize(size_t(got) / 2);
    if (chans == 2) {  // music: left and right averaged
        for (size_t k = 0; k + 1 < out->samples.size(); k += 2) out->samples[k / 2] = int16_t((out->samples[k] + out->samples[k + 1]) / 2);
        out->samples.resize(out->samples.size() / 2);
    }
    return true;
}

std::string weaponSoundName(char kind, char code, int attack, int variant) {
    std::string s = "SOUND\\SFX\\W";
    s += kind;
    s += code;
    s += char('0' + attack);
    s += "XXX";
    s += char('0' + variant);
    return s + ".ACM";
}

std::string personSoundName(bool female, const char* animation) {
    return std::string("SOUND\\SFX\\H") + (female ? "F" : "M") + "XXXX" + animation + ".ACM";
}

}  // namespace canaveral
