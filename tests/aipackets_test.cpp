// Checks reading AI packets (an ai.txt written here in the file's format) and turning them into Canaveral's packets.
#include "../src/aipackets.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

int main() {
    const char* text =
        "; comments are ignored\n"
        "[Raider - Aggressive]\n"
        "aggression=80\n"
        "packet_num=26\n"
        "run_away_mode=not_feeling_good\n"
        "disposition=aggressive\n"
        "chem_use=sometimes\n"
        "area_attack_mode=be_careful\n"
        "distance=snipe\n"
        "attack_start=100\nattack_end=102\n"
        "miss_start=110\nmiss_end=109\n"
        "\n"
        "[Old Packet]   ; Fallout 1 style\n"
        "packet_num=7\n"
        "min_hp=10\n"
        "aggression=20\n";
    AiPacketLibrary lib;
    CHECK(lib.parse(text) && lib.size() == 2);
    const FalloutAiPacket* r = lib.byNumber(26);
    CHECK(r && r->name == "Raider - Aggressive" && r->aggression == 80 && r->distance == "snipe");
    AiPacket a = toAiPacket(*r, 33);
    CHECK(a.fleeAtHealthPercent == 40 && !a.fleesWhenOutmatched && a.usesChems && a.usesGrenades);
    CHECK(a.preferredRange == 10 && a.searchSeconds > 30);
    const FalloutAiPacket* o = lib.byNumber(7);
    AiPacket b = toAiPacket(*o, 40);
    CHECK(b.fleeAtHealthPercent == 25 && !b.usesChems);
    CHECK(!lib.byNumber(99));

    lib.setMessages({{100, "Die, vault boy!"}, {101, "You're mine!"}, {102, "Eat lead!"}});
    std::mt19937 rng(1);
    const std::string said = lib.line(r->attack, rng);
    CHECK(said == "Die, vault boy!" || said == "You're mine!" || said == "Eat lead!");
    CHECK(lib.line(r->miss, rng).empty());

    if (failures) return 1;
    std::printf("aipackets: ok\n");
    return 0;
}
