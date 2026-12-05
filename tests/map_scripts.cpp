// Arrives on maps the way the game does: every scripted object's start and map_enter_p_proc and the map's script run,
// and this reports what they did (objects hidden or shown, moved, destroyed, created, locked; timers; messages) and
// any script that stopped. With "all", runs every map in the install.
// Usage: map_scripts <Fallout folder> [MAP name|all]
#include "../src/scriptworld.h"

#include <cstdio>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::unique_ptr<DatArchive> dat;
    for (const char* f : {"MASTER.DAT", "master.dat"})
        if (!dat) dat = DatArchive::open(std::string(argv[1]) + "/" + f);
    if (!dat) return 1;
    const std::string which = argc > 2 ? argv[2] : "all";
    ProtoKinds kinds(dat.get());
    int maps = 0, scripts = 0, ran = 0, errors = 0;
    std::map<uint16_t, int> unhandled;
    std::vector<uint8_t> b;
    for (const std::string& name : dat->names()) {
        if (name.compare(0, 5, "MAPS\\") != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".MAP") != 0) continue;
        if (which != "all" && name != "MAPS\\" + which) continue;
        FalloutMap m;
        MapContents c;
        if (!dat->read(name, &b) || !parseMapTiles(b, &m) || !parseMapContents(b, m, kinds, &c)) continue;
        ++maps;
        ScriptWorld w(*dat, m, c);
        const int ok = w.enterMap();
        scripts += w.scriptsLoaded();
        ran += ok;
        errors += int(w.errors().size());
        for (auto& u : w.unhandled()) unhandled[u.first]++;
        if (which != "all" || !w.errors().empty()) {
            int hidden = 0, shown = 0, moved = 0, destroyed = 0, created = 0, locked = 0, open = 0;
            for (const WorldObject& o : w.objects()) {
                const bool wasVisible = !(o.object.flags & 0x01);
                hidden += wasVisible && !o.visible && !o.created;
                shown += !wasVisible && o.visible && !o.created;
                moved += !o.created && o.tile != o.object.tile;
                destroyed += o.destroyed;
                created += o.created;
                locked += o.locked;
                open += o.open;
            }
            std::printf("%s: %d scripts, %d ran through; hidden %d, shown %d, moved %d, destroyed %d, created %d, locked %d, "
                        "open %d; %zu timers, %zu messages\n",
                        name.c_str(), w.scriptsLoaded(), ok, hidden, shown, moved, destroyed, created, locked, open,
                        w.timers().size(), w.messages().size());
            for (size_t k = 0; k < w.errors().size() && k < 3; ++k) std::printf("    %s\n", w.errors()[k].c_str());
        }
    }
    std::printf("%s: %d maps, %d scripts loaded, %d ran through arrival, %d errors\n", argv[1], maps, scripts, ran, errors);
    std::printf("game opcodes still left to defaults on arrival: %zu kinds\n", unhandled.size());
    return 0;
}
