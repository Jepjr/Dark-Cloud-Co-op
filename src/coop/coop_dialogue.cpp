#include "coop/game_ns.hpp"
#include "coop/coop_dialogue.hpp"
#include "coop/coop_state.hpp"

#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "clsmes.hpp"
#include "dun/gameloop.hpp"
#include "editloop.hpp"
#include "text/gametext.hpp"
#include "main.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp"
#include "coop/netplay.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_worlds.hpp"

namespace dc::game {
extern ClsMes DngMes1; // dun/gameloop: a floor's talk file
extern s32    mode;
} // namespace dc::game

namespace {

const char *const kNames[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

// A member's name in a line: the code ClsMes draws as member N's name from the save (SetAndGetNameRegistTbl), N from
// 0 (Toan, the one the villagers' lines call the player by) to 5.
constexpr short kNameCode = -0x506;

// A line with her name in: the file's text it was made from and her member, so a change of either makes it again.
struct Swapped {
    const short       *from = nullptr;
    int                member = -1;
    bool               changed = false;
    std::vector<short> text;
};

std::map<std::pair<const ClsMes *, int>, Swapped> g_lines;
COOP_LOCAL(g_lines, "a cache: each line made again from the file's text and her member when either changes");

// R3 S2b (Jep 11-29): the member of the player a line is said to (CoopWorldsSpokenTo, 1-6): in a town or building its town body's (apart this
// copy's own player's, a talk's its talker's); on a floor apart its copy's player (it became it), together its body's, the game's player's
// for the resident. It was player 2's whoever was talked to (DC_COOP_MUTATE=spoken_to_two, the twin, says 2 as before).
// v0.3 playtest 1 item 9 (Jep 11-30, "villagers still refer to ungaga as toan"): player 1 too, by the same rule (his members' word; Toan's
// name while a story scene draws Toan for him). Player 1 was left out as "the story's Toan" (-1) from before he kept his own member's body
// in town and in talks (coop-p1body, coop-ownbody). DC_COOP_MUTATE=spoken_to_p1_toan (twin): player 1 Toan, as before.
int SpeakerMember(int to) {
    if (to < 1 || to > coop::kMaxPlayers || (to == 1 && coop::Mutated("spoken_to_p1_toan"))) {
        return -1;
    }
    if (mode == GAME_MODE_EDIT) {
        const int chara = coop::TownMemberOfPlayer(to);

        // (no word nor pick yet: none, the file's own name; player 2 always has one, her Xiao stand-in. It was player 2's member for a 3-6 with
        // no word, class A of the playtest review: DC_COOP_MUTATE=spoken_to_two_none, the twin, player 2's as before.)
        return chara >= 0 || to < 3 || !coop::Mutated("spoken_to_two_none") ? chara : coop::TownMemberTwo();
    }
    if (CoopWorldsPairApart() || to == coop::ResidentPlayer()) {
        // (the game's player: its body is the globals, its slot none; a plain game's alone, with no co-op player, keeps retail's Toan)
        return UserStatus != nullptr && (CoopWorldsPairApart() || NetplayHasPlayer()) ? UserStatus->cur_chara : -1;
    }
    return coop::g_bodies[coop::PlayerSlot(to)].loaded_chara; // (its body's)
}

// text with Toan's name code as member's; whether it had any.
bool Swap(const short *text, int member, std::vector<short> &out) {
    bool changed = false;

    out.clear();
    for (const short *at = text; *at != MES_CODE_END; at++) {
        if (*at == kNameCode) {
            // DC_COOP_MUTATE=no_dlgname (the twin): the player's name stays Toan's, every line still logged as hers.
            out.push_back(static_cast<short>(coop::Mutated("no_dlgname") ? kNameCode : kNameCode + member));
            changed = true;
        } else {
            out.push_back(*at);
        }
    }
    out.push_back(MES_CODE_END);

    return changed;
}

// Test hook (DC_COOP_DLGNAME_SCAN=1, with DC_COOP_DEBUG): the first time her dialogue reads a talk file, every line of
// it that calls the player by name is logged as her copy would show it (the lines the test's room shows may not).
void ScanFile(const short *file, int member) {
    COOP_LOCAL_FN(log) static const short *scanned[2] = {};
    std::vector<short>  out;

    if (file == scanned[0] || file == scanned[1] || !CoopDebug() || !TestEnvOn("DC_COOP_DLGNAME_SCAN")) {
        return;
    }
    scanned[scanned[0] == nullptr ? 0 : 1] = file;

    const int    count = file[0];
    const short *body = &file[1];
    int          found = 0;

    for (int i = 0; i < count; i++) {
        if (Swap(&body[count] + body[i * 2 + 2], member, out)) {
            found++;
            std::fprintf(stderr, "coop-dlgname: scan: line %d said by player 2 (%s): %s\n", body[i * 2 + 1], kNames[member],
                         dc::text::GameTextDecode(out.data()).c_str());
        }
    }
    std::fprintf(stderr, "coop-dlgname: scan: %d of %d lines name the player\n", found, count);
}

} // namespace

short *CoopDialogueLine(const ClsMes *mes, int line, short *text) {
    if (text == nullptr || mes->buff == nullptr || (mes->buff != EditMes1.buff && mes->buff != DngMes1.buff)) {
        return text;
    }

    // Test hook (DC_COOP_TEST_DLG_NAME=1; coop-pt1109b, the villagers' lines that call the player by name): every line of the town's or
    // room's talk file starts with the player's name code (the line otherwise as it is, so a talk runs as long), so a talk shows whose name
    // it uses; each change is logged with whose talk it is.
    static const bool force = TestEnvOn("DC_COOP_TEST_DLG_NAME");
    COOP_LOCAL_FN(cache) static std::map<int, std::vector<short>> forced;
    COOP_LOCAL_FN(log) static std::map<int, std::string>        shown;
    const short                             *forced_text = nullptr;

    if (force && mes->buff == EditMes1.buff && mode == GAME_MODE_EDIT) {
        std::vector<short> &made = forced[line];

        if (made.empty() || made.size() != 1 + [&] { std::size_t n = 0; while (text[n] != MES_CODE_END) n++; return n + 1; }()) {
            made.assign(1, kNameCode);
            for (const short *at = text; *at != MES_CODE_END; at++) {
                made.push_back(*at);
            }
            made.push_back(MES_CODE_END);
        }
        text = made.data();
        forced_text = text;
    }
    const bool second_talks = CoopTownHerTalkOn();
    const auto logged = [&](const short *result) {
        if (!force || forced_text == nullptr) {
            return result;
        }
        const std::string now = dc::text::GameTextDecode(result).substr(0, 7) + (second_talks ? " (her talk)" : " (not hers)");
        if (shown[line] != now) {
            shown[line] = now;
            std::fprintf(stderr, "coop-dlgname: test: line %d reads %s%s", line, now.c_str(), "\n");
        }
        return result;
    };

    const int to = CoopWorldsSpokenTo(); // (R3 S2b: the player talked to, 1-6)

    if (to < 1) {
        return const_cast<short *>(logged(text));
    }

    const int member = SpeakerMember(to);
    if (member <= 0 || member >= 6) {
        return const_cast<short *>(logged(text));
    }
    ScanFile(mes->buff, member);

    Swapped &swapped = g_lines[{mes, line}];
    if (swapped.from != text || swapped.member != member) {
        swapped.from = text;
        swapped.member = member;
        swapped.changed = Swap(text, member, swapped.text);

        if (CoopDebug()) {
            std::fprintf(stderr, "coop-dlgname: line %d said to player %d (%s)%s: %s\n", line, to, kNames[member],
                         swapped.changed ? ", her name for the player's" : "", dc::text::GameTextDecode(swapped.text.data()).c_str());
        }
    }

    return const_cast<short *>(logged(swapped.changed ? swapped.text.data() : text));
}
