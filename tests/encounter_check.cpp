// Reads Fallout 2's data\worldmap.txt from your install and checks every encounter table entry names groups that
// exist, and every group has critters. Usage: encounter_check <Fallout 2 folder> [table lookup name: roll it 5 times]
#include "../src/dat.h"
#include "../src/encounters.h"

#include <cstdio>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    auto master = DatArchive::open(std::string(argv[1]) + "/master.dat");
    if (!master) master = DatArchive::open(std::string(argv[1]) + "/MASTER.DAT");
    std::vector<uint8_t> b;
    if (!master || !master->read("DATA\\WORLDMAP.TXT", &b)) {
        std::printf("no data\\worldmap.txt\n");
        return 1;
    }
    EncounterLibrary lib;
    lib.parse(std::string(b.begin(), b.end()));
    int entries = 0, missing = 0, empty = 0;
    for (const EncounterTable& t : lib.tables())
        for (const EncounterEntry& e : t.entries) {
            ++entries;
            for (const EncounterPart& p : e.parts) {
                const EncounterGroup* g = lib.group(p.group);
                if (!g) {
                    ++missing;
                    std::printf("  %s: no group \"%s\"\n", t.name.c_str(), p.group.c_str());
                } else if (g->critters.empty()) ++empty;
            }
            if (e.parts.empty() && !e.special) std::printf("  %s: an entry with no groups\n", t.name.c_str());
        }
    std::printf("%zu groups, %zu tables, %d entries; %d parts name no group, %d name a group with no critters\n",
                lib.groupCount(), lib.tables().size(), entries, missing, empty);
    if (argc > 2)
        if (const EncounterTable* t = lib.table(argv[2])) {
            std::mt19937 rng(1);
            for (int k = 0; k < 5; ++k) {
                int roll = std::uniform_int_distribution<int>(1, 100)(rng);
                for (const EncounterEntry& e : t->entries) {
                    if ((roll -= e.chance) > 0 || e.parts.empty()) continue;
                    std::printf("%s:", t->name.c_str());
                    for (const EncounterPart& p : e.parts)
                        if (const EncounterGroup* g = lib.group(p.group)) {
                            const int n = std::uniform_int_distribution<int>(p.minCount, p.maxCount)(rng);
                            const auto who = lib.roll(*g, n, rng, [](const std::string&) { return true; });
                            std::printf(" %s x%d (%zu critters%s)", g->name.c_str(), n, who.size(),
                                        e.ambush ? ", ambush" : "");
                        }
                    std::printf("\n");
                    break;
                }
            }
        }
    return 0;
}
