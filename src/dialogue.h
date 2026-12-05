// Fallout conversations, run from the game's own scripts: a ScriptHost for the dialogue opcodes. A talk_p_proc starts
// the conversation, sets a reply (the speaker's line) and options (the player's answers, some only for clever or for
// dim characters), and gsay_end shows them and waits for a choice; the chosen option's procedure sets the next reply
// and options, until one leaves none. Lines come from the script's dialogue file (text\english\dialog\<script>.msg).
//
// The rest of the game is minimal here: the player's SPECIAL and skills answer checks, game variables start from
// vault13.gam (others at 0) and are kept, and other game opcodes are left to their defaults. A chooser picks options
// (a UI, or a test's fixed choices).
#pragma once

#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "dat.h"
#include "factions.h"
#include "scriptvm.h"
#include "stats.h"

namespace canaveral {

// Starting values of game variables, read from a vault13.gam-style file ("NAME :=value;" in order).
std::vector<std::pair<std::string, int32_t>> parseGameVariables(const std::string& text);

struct DialogueOption {
    std::string text;
    int procedure = -1;   // what choosing it runs
    int reaction = 0;     // good, neutral, bad (50, 51, 49)
};

struct DialogueTurn {
    std::string reply;
    std::vector<DialogueOption> options;
};

// What a conversation does to the world, for the game to carry out: the speaker attacks, the player gains experience,
// caps or items change hands, the speaker's reaction to the player shifts, someone dies, a global variable changes.
struct WorldEvent {
    enum Kind { Attack, Experience, Caps, ItemGiven, ItemTaken, Reaction, Kill, Global } kind;
    int value = 0;    // amount, item prototype, global's number
    int count = 0;    // items; a global's new value
    int who = 0;      // 1 the player, 2 the speaker
};

// Carries a conversation's events into the game: an attack makes the speaker's faction hostile to the player's (and
// returns true: a fight starts), experience goes to the player's progress, caps and items to the player's purse and
// pack (by prototype), and changed globals are already in the host.
struct ConversationResult {
    bool fight = false;
    int experience = 0, levelsGained = 0;
    int caps = 0;
    std::map<int, int> items;  // prototype -> count gained (negative: given away)
};
ConversationResult applyWorldEvents(const std::vector<WorldEvent>& events, Factions& factions, int playerFaction,
                                    int speakerFaction, Progress& progress, const Special& player);

// Object handles the dialogue host hands to scripts: the player, the speaker, and objects scripts create.
constexpr int kPlayerHandle = 1, kSpeakerHandle = 2;

class DialogueHost : public ScriptHost {
public:
    // `dat` finds dialogue files; `scriptNames` is scripts.lst, which numbers them.
    DialogueHost(DatArchive& dat, std::vector<std::string> scriptNames, Special player, Skills skills);

    // Picks an option index for a turn; -1 ends the conversation. Default: the first option.
    std::function<int(const DialogueTurn&)> chooser;
    // Everything said, in order ("> " marks the player's choices).
    std::vector<std::string> transcript;
    bool started = false;
    // What the conversation did to the world, in order.
    std::vector<WorldEvent> events;
    // Caps each side carries (item_caps_total / item_caps_adjust).
    int playerCaps = 0, speakerCaps = 0;

    // The game's global variables (quests, reputations, town states) with their starting values, from
    // data\vault13.gam; kept between conversations so their outcomes stick.
    bool loadGlobals();
    std::map<int, int32_t>& globals() { return global_; }
    const std::vector<std::string>& globalNames() const { return globalNames_; }

    bool call(ScriptVm& vm, uint16_t opcode, const std::vector<ScriptValue>& args, ScriptValue* result) override;
    std::string message(int list, int number);

private:
    std::string lineOf(ScriptVm& vm, const ScriptValue& list, const ScriptValue& msg);
    void showAndChoose(ScriptVm& vm);

    DatArchive& dat_;
    std::vector<std::string> scriptNames_;
    Special player_;
    Skills skills_;
    std::map<int, std::map<int, std::string>> lists_;
    std::map<int, int32_t> local_, map_, global_;
    std::vector<std::string> globalNames_;
    DialogueTurn turn_;
    std::mt19937 rng_{12345};
    int depth_ = 0;
    std::map<int, int> created_;  // handle -> prototype of objects scripts made
    int nextHandle_ = 1000;
};

}  // namespace canaveral
