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

class DialogueHost : public ScriptHost {
public:
    // `dat` finds dialogue files; `scriptNames` is scripts.lst, which numbers them.
    DialogueHost(DatArchive& dat, std::vector<std::string> scriptNames, Special player, Skills skills);

    // Picks an option index for a turn; -1 ends the conversation. Default: the first option.
    std::function<int(const DialogueTurn&)> chooser;
    // Everything said, in order ("> " marks the player's choices).
    std::vector<std::string> transcript;
    bool started = false;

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
};

}  // namespace canaveral
