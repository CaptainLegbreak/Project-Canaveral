// Reads every FRM in your own Fallout 1 and 2 installs and reports what doesn't decode.
// Usage: data_check <Fallout 1 folder> [<Fallout 2 folder>]
#include "../src/dat.h"
#include "../src/frm.h"

#include <cstdio>
#include <string>

using namespace canaveral;

static int checkArchive(const std::string& path) {
    std::string err;
    auto dat = DatArchive::open(path, &err);
    if (!dat) {
        std::printf("%s: %s\n", path.c_str(), err.c_str());
        return 1;
    }
    int frms = 0, bad = 0, unread = 0;
    for (const std::string& name : dat->names()) {
        const bool isFrm = name.size() > 4 && name.compare(name.size() - 4, 3, ".FR") == 0;
        std::vector<uint8_t> bytes;
        if (!dat->read(name, &bytes)) {
            if (++unread <= 5) std::printf("  cannot read %s\n", name.c_str());
            continue;
        }
        if (!isFrm) continue;
        ++frms;
        Frm frm;
        if (!parseFrm(bytes, &frm) && ++bad <= 5) std::printf("  bad FRM %s\n", name.c_str());
    }
    std::printf("%s: %s, %zu entries, %d unreadable, %d FRMs, %d that don't parse\n", path.c_str(),
                dat->format() == DatArchive::Format::Fallout1 ? "Fallout 1" : "Fallout 2", dat->names().size(), unread,
                frms, bad);
    std::vector<uint8_t> pal;
    if (dat->read("COLOR.PAL", &pal) || dat->read("ART\\COLOR.PAL", &pal)) {
        std::array<Rgb, 256> p;
        std::printf("  palette: %s\n", parsePalette(pal, &p) ? "ok" : "bad");
    }
    return (unread || bad) ? 1 : 0;
}

int main(int argc, char** argv) {
    int rc = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string dir = argv[i];
        // Fallout 1 names its archives in capitals, Fallout 2 in lower case; Windows matches either, so take the
        // first spelling that opens.
        const char* names[2][2] = {{"MASTER.DAT", "master.dat"}, {"CRITTER.DAT", "critter.dat"}};
        for (auto& spellings : names) {
            for (const char* f : spellings) {
                std::FILE* probe = std::fopen((dir + "/" + f).c_str(), "rb");
                if (!probe) continue;
                std::fclose(probe);
                rc |= checkArchive(dir + "/" + f);
                break;
            }
        }
    }
    return rc;
}
