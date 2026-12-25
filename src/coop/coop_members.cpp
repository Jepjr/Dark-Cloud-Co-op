// coop-memberowner: the one owner of each player's member (coop_members.hpp).
#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_audio.hpp"
#include "coop/coop_members.hpp"
#include "coop/coop_player.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>

#include "btactstatus.hpp" // R3 S9c: the resident trace says whether the game's player is shown
#include "dun/gameloop.hpp"
#include "main.hpp"
#include "menu_draw.hpp"
#include "snd.hpp"
#include "userstatus.hpp"
#include "savedata.hpp" // v0.3 playtest 2 item 7: SaveData (ShownMember's twin: the game's status)

#include "coop/coop_actor.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_camera.hpp" // coop-onepath S5: BesidePlayer
#include "coop/coop_prompt.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/coop_state.hpp"

namespace coop {

// Each player's member (per player, every copy alike while linked: the state set's by name, build\snapshot-allow.txt; the
// checksum's; a resync's carried part "members"). Written by SetMember alone; a state load puts the whole set back as saved.
int g_member_of[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_SHARED(g_member_of);

namespace {

// This copy's player (apart the link's number is none: the worlds' own).
coop::MaybePlayer Copy() {
    return CoopWorldsPairApart() ? coop::OwnPlayer() : coop::LinkPlayer(); // (coop-foldself: its own player apart)
}

const char *const kMemberNames[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

const char *Name(int chara) {
    return chara >= 0 && chara < 6 ? kMemberNames[chara] : "none";
}

const char *WhyName(MemberWhy why) {
    switch (why) {
        case MemberWhy::kChange:
            return "change";
        case MemberWhy::kPage:
            return "page";
        case MemberWhy::kPick:
            return "pick";
        case MemberWhy::kBump:
            return "bump";
        case MemberWhy::kKeep:
            return "keep";
        case MemberWhy::kTrade:
            return "trade";
        case MemberWhy::kApartTrade:
            return "apart trade";
        case MemberWhy::kZone:
            return "zone";
        case MemberWhy::kLoad:
            return "load";
        case MemberWhy::kNet:
            return "net";
        case MemberWhy::kTest:
            return "test";
    }
    return "?";
}

// A plain pick: the one refusal rule holds for it.
bool Plain(MemberWhy why) {
    return why == MemberWhy::kChange || why == MemberWhy::kPage || why == MemberWhy::kPick || why == MemberWhy::kBump;
}

// The members change hands: whoever held it moves off it (none kept), so the two never hold one member.
bool Displaces(MemberWhy why) {
    return why == MemberWhy::kTrade || why == MemberWhy::kApartTrade || (why == MemberWhy::kZone);
}

// May say none (-1): another copy's word, a load, a test hook.
bool NoneOk(MemberWhy why) {
    return why == MemberWhy::kNet || why == MemberWhy::kLoad || why == MemberWhy::kTest;
}

int Holder(int player, int chara) {
    for (int other = 0; chara >= 0 && other < kMaxPlayers; other++) {
        if (other != player && g_member_of[other] == chara) {
            return other;
        }
    }
    return -1;
}

void Say(int player, int was, int chara, const char *why) {
    std::fprintf(stderr, "coop-member: player %d's member %d (%s) -> %d (%s), why %s, on player %d's copy%s at link tick %lld\n", player + 1, was,
                 Name(was), chara, Name(chara), why, Copy().n(), CoopWorldsPairApart() ? " (apart)" : "", (long long) NetplayLinkTick());
}

} // namespace

int Member(int player) {
    return player >= 0 && player < kMaxPlayers ? g_member_of[player] : -1;
}

namespace {
int GlobalsPlayer() {
    return ResidentPlayer();
}
} // namespace

bool BodyIsGlobals(int player) {
    return player >= 1 && player == GlobalsPlayer();
}

int BodyMember(coop::MaybePlayer player) {
    if (!player.has()) {
        return -1;
    }
    if (player == coop::PlayerFromWire(GlobalsPlayer())) {
        return UserStatus != nullptr ? (int) UserStatus->cur_chara : -1;
    }
    const int chara = g_bodies[player.get().slot()].loaded_chara;

    return chara >= 0 && chara < 6 ? chara : -1;
}

int BodyMember(int player) {
    return BodyMember(coop::PlayerFromWire(player));
}


int ShownMember(int player) {
    if (player < 1 || player > kMaxPlayers) {
        return -1;
    }
    // (the twin: player 1 the game's own current member, as the game's status holds it: Toan in a town whoever plays)
    if (const CUserStatus *game = SaveData != nullptr ? (const CUserStatus *) SaveData->GetDngStatus() : nullptr; player == 1 && game != nullptr && Mutated("shown_member_game")) {
        return game->cur_chara;
    }
    const int word = Member(player - 1);

    if (word >= 0 && word < 6) {
        return word;
    }
    if (mode != GAME_MODE_DUNGEON) {
        return TownMemberOf(player - 1); // (none kept in a town: player 1 Toan, the others their town bodies')
    }
    if (player == ResidentPlayer()) {
        return UserStatus != nullptr ? (int) UserStatus->cur_chara : -1; // (the resident's body is the game's globals)
    }
    BodyScope body(BodySlotOf(player));

    return CurBody().loaded_chara >= 0 && CurBody().loaded_chara < 6 ? CurBody().loaded_chara : -1;
}

bool MemberFree(int player, int chara, MemberWhy why) {
    // DC_COOP_MUTATE=member_unrefused (t-memberowner's twin): no refusal, as before the rule.
    return !Plain(why) || Holder(player, chara) < 0 || Mutated("member_unrefused");
}

bool SetMember(int player, int chara, MemberWhy why) {
    if (player < 0 || player >= kMaxPlayers || chara >= 6 || (NoneOk(why) ? chara < -1 : chara < 0)) {
        return false;
    }
    const int was = g_member_of[player];
    const int holder = Holder(player, chara);

    if (holder >= 0 && !MemberFree(player, chara, why)) {
        std::fprintf(stderr, "coop-member: player %d's %s of member %d (%s) refused: player %d holds it; player %d keeps %d (%s), on player %d's copy%s at link tick %lld\n",
                     player + 1, WhyName(why), chara, Name(chara), holder + 1, player + 1, was, Name(was), Copy().n(),
                     CoopWorldsPairApart() ? " (apart)" : "", (long long) NetplayLinkTick());
        return false;
    }
    if (holder >= 0 && Displaces(why)) {
        g_member_of[holder] = -1;
        Say(holder, chara, -1, "moved off it");
    }
    // pt4-twoosmond (Jep 12-02, playtest 4 #11): a trade's member is its player's pick too, players 2-6 alike (SetPick's record), in the
    // one writer. The host-less group's yes from player 1 apart wrote player 2's member alone (SetMember): her pick stayed Osmond, the
    // member she gave him, and her next state set (her split into the dungeon) put that pick back as her member (TakeState's
    // SetPick(1, partner_choice)): two Osmonds, hers drawn over Toan's motions. DC_COOP_MUTATE=trade_member_only (twin): member alone.
    if (why == MemberWhy::kTrade && player >= 1 && !Mutated("trade_member_only")) {
        g_own[PlayerSlot(player + 1)].choice = chara;
    }
    if (was == chara) {
        return true; // (nothing changes: nothing said)
    }
    g_member_of[player] = chara;
    // DC_COOP_MUTATE=member_unsaid (t-memberowner's twin): a trade's write (together or across zones) with no line, as a writer
    // beside SetMember would leave it.
    if ((why == MemberWhy::kTrade || why == MemberWhy::kApartTrade) && Mutated("member_unsaid")) {
        return true;
    }
    Say(player, was, chara, WhyName(why));
    return true;
}

void MemberSeed(int chara) {
    if (Mutated("member_unseeded")) {
        return;
    }
    SetMember(0, chara, MemberWhy::kLoad);
}

bool SetPick(int player, int chara, MemberWhy why) {
    if (!SetMember(player, chara, why)) {
        return false;
    }
    // R3 S2b (Jep 11-28, same rules for everyone): the player's own pick, whoever it is (0-based player: its own record). It was player 2's
    // alone, so a pair partner 3-6 (one that came to a lone host first) kept its body's pick when its member changed: its step
    // (PickPartner) loaded the member before. DC_COOP_MUTATE=pick_two_only (twin): player 2's alone, as before.
    if (player == 1 || (player > 1 && player < kMaxPlayers && !Mutated("pick_two_only"))) {
        g_own[PlayerSlot(player + 1)].choice = chara;
    }
    return true;
}

// coop-leftover: players 2-6's characters end with the session. The reset cleared player 2's pick alone, a leaver's own Quit Game theirs alone, so
// where player 1 quit first (or a friend's line dropped before he quit) the next game of the same running copy still had player 3 as Goro: nobody
// could pick him ("player 3 holds it"), and a new player 3 loaded in as him whatever they had locked. Player 1's is the save's (MemberSeed at its
// load). DC_COOP_MUTATE=session_members_kept (twin): kept, as before.
void MembersSessionEnded() {
    if (Mutated("session_members_kept")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        SetPick(p.slot(), -1, MemberWhy::kLoad);
    }
}

void SetPartnerBody(int chara) {
    CurOwn().choice = chara;
}

// Player 2's copy apart with its own roles: its game player hers, the partner body player 1's. Not once its merge's state is in
// (her floor merge's roles swapped, coop_worlds' g_merge_state_in: player 1's member the game's player until the merge closes),
// except while her opening scene still plays on before its hand-over (the scene stays hers).
// DC_COOP_MUTATE=merge_roles_apart (t-memberowner's twin): apart is enough, as stage 3 first had it.
static bool HerOwnRoles() {
    if (!CoopWorldsPairApart() || !NetplayJoins()) { // (coop-foldself: any joiner copy apart)
        return false;
    }
    // (R3 S11, Jep 11-29: not while her stay waits under her menu: the globals still play the leaver's member till her close's stay,
    // CoopWorldsStayKeepsBody draws her own body where she stood. Twin resident_body_read: hers already, as before.)
    if (CoopWorldsStayDeferred() && !Mutated("resident_body_read")) {
        return false;
    }
    return !CoopWorldsMergeStateInHere() || g_scene_handover.due.has() || Mutated("merge_roles_apart");
}

int GamePlayer() {
    // R3 S9b (Jep): a group without player 1 on a floor, linked: its leader's (CoopWorldsGroupResident); a joiner's copy apart on a floor: its
    // own player's (the stay makes its own body the game's player). It was player 2's on every joiner copy apart, player 3's copy alone too.
    // DC_COOP_MUTATE=resident_two_apart (twin): player 2's, as before.
    if (const int resident = CoopWorldsGroupResident(); resident >= 2) {
        return resident - 1;
    }
    if (!HerOwnRoles()) {
        return 0;
    }
    if (mode != GAME_MODE_DUNGEON) {
        return -1;
    }
    const coop::MaybePlayer own = coop::OwnPlayer();

    return Mutated("resident_two_apart") || !own.joiner() ? 1 : own.get().slot();
}

// coop-p12sweep2 (the class "the other player is player 2's"): it was player 2's whoever the pair partner was. With player 3 the host's pair
// partner (a lone host linked player 3 first), the members' word heard for player 3 (MembersHeard) never reached its body's pick (SetPick only
// for the partner player), so its body went on playing the pick it had (Xiao, the fixture's) while its member was Goro (the members' SELF-TEST
// FAIL at its join); and its body's own pick (SetPartnerPick's bump) was written as player 2's member, who was not there. Now the pair
// partner's own number (NetplayPairPartner). DC_COOP_MUTATE=partner_player_two (twin): player 2's, as before.
int PartnerPlayer() {
    if (HerOwnRoles()) {
        return 0;
    }
    const int pair = NetplayPairPartner();

    return pair >= 2 && pair <= kMaxPlayers && !Mutated("partner_player_two") ? pair - 1 : 1;
}

// R3 S1a (r3-design.md 0R, Jep 11-27) test hook (DC_COOP_TEST_RESIDENT=1): whom this copy's game globals hold, said each time the answer
// changes (and once at the first tick): the facts R3's ResidentPlayer() replaces, per copy, so a run shows them for a group apart and a
// host-less group. Changes nothing.
void ResidentTrace() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_COOP_TEST_RESIDENT")); // (per job: a warm copy runs many)
    COOP_TEST_SWITCH(const char *, dir, TestEnv("DC_COOP_TEST_RESIDENT_DIR"));
    COOP_LOCAL_FN(log) static char        last[320] = "";
    COOP_LOCAL_FN(log) static std::FILE  *file = nullptr;
    COOP_LOCAL_FN(log) static const char *file_dir = nullptr;

    if (!on || UserStatus == nullptr) {
        return;
    }
    char line[320];
    // (R3 S9c, Jep: and what this copy draws: "shown" the game's player (BtActStatus.player_visible), "drawn" each slot's body by player 1-6,
    // its member where it is drawn, else -1)
    int drawn[kMaxPlayers];

    for (const coop::PlayerNum p : coop::Players()) {
        BodyScope body(PlayerSlot(p));

        drawn[p.slot()] = !ScopeIsResident() && CurBody().chara != nullptr && CurBody().visible ? CurBody().loaded_chara : -1; // (R3 S11, Jep 11-29: the game's player's own slot is no body: -1)
    }
    std::snprintf(line, sizeof line,
                  "resident %d own %d mode %d apart %d joins %d merge_in %d game_player %d partner_player %d cur_chara %d members %d %d %d %d %d %d shown %d "
                  "drawn %d %d %d %d %d %d",
                  ResidentPlayer(), coop::LinkPlayer().n(), (int) mode, (int) CoopWorldsPairApart(), (int) NetplayJoins(), (int) CoopWorldsMergeStateInHere(), GamePlayer(),
                  PartnerPlayer(), (int) UserStatus->cur_chara, g_member_of[0], g_member_of[1], g_member_of[2], g_member_of[3], g_member_of[4],
                  g_member_of[5], (int) BtActStatus.player_visible, drawn[0], drawn[1], drawn[2], drawn[3], drawn[4], drawn[5]);
    if (std::strcmp(line, last) != 0) {
        std::snprintf(last, sizeof last, "%s", line);
        std::fprintf(stderr, "resident: at link tick %lld: %s\n", (long long) NetplayLinkTick(), line);
        // (DC_COOP_TEST_RESIDENT_DIR=<folder>: the same lines appended to <folder>\resident-<own player>-<a clock stamp>.txt, which outlives
        // a green run's folder)
        if (dir != nullptr) {
            if (file == nullptr || file_dir != dir) {
                char path[512];
                std::snprintf(path, sizeof path, "%s\\resident-%d-%lu.txt", dir, coop::OwnPlayer().n(),
                              (unsigned long) (std::chrono::system_clock::now().time_since_epoch().count() % 1000000007));
                file = std::fopen(path, "a");
                file_dir = dir;
            }
            if (file != nullptr) {
                std::fprintf(file, "%lld %s\n", (long long) NetplayLinkTick(), line);
                std::fflush(file);
            }
        }
    }
}

int OwnBodyChara(int game_chara) {
    const int self = Copy().has() ? Copy().get().slot() : -1;
    int       chara = -1;

    if (!Enabled() || self < 0 || self >= kMaxPlayers) {
        return game_chara;
    }
    if (self == GamePlayer() || Mutated("presence_game_player")) {
        chara = game_chara;
    } else if (self == PartnerPlayer()) {
        chara = g_bodies[PlayerSlot(self + 1)].loaded_chara; // (the partner body, its own slot: coop-p12sweep2)
    } else if (GamePlayer() < 0 && (Mutated("presence_town_two_only") ? self == 1 : self >= 1)) {
        // (her copy apart off a floor: the game's Toan stands in, her town body is co-op's. B seat runs, G2: any joiner's copy, players 2-6 (its own
        // town member, TownPlayerMember); it was player 2's alone, so player 3 apart in town told the others its stale actor entry: drawn as the
        // member it had before its pick. DC_COOP_MUTATE=presence_town_two_only (twin): player 2's alone, as before.)
        chara = TownPlayerMember();
    } else {
        chara = ActorChara(self);
    }
    if (chara < 0 || chara > 5) {
        chara = g_member_of[self] >= 0 ? g_member_of[self] : game_chara;
    }
    if (TestEnvOn("DC_COOP_TEST_MEMBERS")) {
        COOP_LOCAL_FN(log) static int said = -2;
        if (said != chara * 8 + (game_chara & 7)) {
            said = chara * 8 + (game_chara & 7);
            std::fprintf(stderr, "coop-member: presence: player %d is drawn as %d (%s), the game's player %d, at link tick %lld\n", self + 1, chara, Name(chara),
                         game_chara, (long long) NetplayLinkTick());
        }
    }
    return chara;
}

bool SetPartnerPick(int chara, MemberWhy why) {
    // coop-onepath S2: the body in scope's own player's pick, any joiner (its step's pick, PickPartner); it was the pair partner's
    // (PartnerPlayer), whichever body picked. Player 1's body (his walker, or the body his roles apart give him) writes its own record alone.
    const int partner = coop::BodyPlayerNo().slot();

    if (partner >= 1) {
        return SetPick(partner >= 1 ? partner : 1, chara, why);
    }
    SetPartnerBody(chara);
    return true;
}

void MembersHeard(int player, int member) {
    const int p = player - 1;
    const int self = Copy().has() ? Copy().get().slot() : -1;

    if (p < 0 || p >= kMaxPlayers || p == self || member < 0 || member > 5 || g_member_of[p] == member) {
        return;
    }
    COOP_LOCAL_FN(log) static int said = -2;
    const bool say = TestEnvOn("DC_COOP_TEST_MEMBERS") && said != p * 8 + member;

    if (say) {
        said = p * 8 + member;
        std::fprintf(stderr, "coop-member: heard player %d's member %d (%s) (recorded %d) on player %d's copy at link tick %lld\n", player, member, Name(member),
                     g_member_of[p], self + 1, (long long) NetplayLinkTick());
    }
    if (self >= 0 && self < kMaxPlayers && g_member_of[self] == member) {
        if (say) {
            std::fprintf(stderr, "coop-member: heard word kept out: this copy's player %d holds %d (%s)\n", self + 1, member, Name(member));
        }
        return;
    }
    // (the player this copy's partner body plays: their pick too, the body's wish, as a trade across zones writes it: the merge's
    // state set then carries a pick that is their member, and the partner body loads it)
    if (p == PartnerPlayer()) {
        SetPick(p, member, MemberWhy::kNet);
    } else {
        SetMember(p, member, MemberWhy::kNet);
    }
    if (say) {
        std::fprintf(stderr, "coop-member: heard word written: player %d's member %d, the partner body's pick %d on player %d's copy\n", player, g_member_of[p],
                     g_own[PlayerSlot(player)].choice, self + 1); // (its own pick, any player 2-6)
    }
}

void MemberRefused(int player, int chara, MemberWhy why) {
    (void) chara;
    if (why == MemberWhy::kBump) {
        return; // (nobody's press)
    }
    SoundOwner sound(player + 1);

    SndSePlay(MENU_SOUND_REFUSE, -1, 0);
}

void MemberBreakForTest(int player, int chara) {
    if (player >= 0 && player < kMaxPlayers) {
        g_member_of[player] = chara;
    }
}

namespace {
int g_said_state[kMaxPlayers + 3] = {-2, -2, -2, -2, -2, -2, -2, -2, -2}; // (the last state said: DC_COOP_TEST_MEMBERS only)
COOP_LOCAL(g_said_state, "a test's hook or line (this copy's)");
}

void MembersStateSetApplied() {
    if (!TestEnvOn("DC_COOP_TEST_MEMBERS")) {
        return;
    }
    g_said_state[0] = -2;
    std::fprintf(stderr, "coop-member: state set applied: members %d %d %d %d %d %d on player %d's copy at link tick %lld\n", g_member_of[0], g_member_of[1],
                 g_member_of[2], g_member_of[3], g_member_of[4], g_member_of[5], Copy().n(), (long long) NetplayLinkTick());
}

void MembersSelfTest() {
    // (R3 lane D, Jep 11-28: the partner body's pick and member below are the other body's: B seat runs, any player 2-6; they were player 2's by
    // number, so with the pair partner at 3 the check and its state line read an empty seat's pick. coop-onepath S5: BesidePlayer's, was the
    // pair partner's)
    const coop::PlayerNum pair = coop::BesidePlayer();
    BodyScope         two(pair.slot());
    COOP_LOCAL_FN(log) static int        said_broken[kMaxPlayers + 1] = {-2, -2, -2, -2, -2, -2, -2};
    int *const        said_state = g_said_state;
    static const bool say_states = TestEnvOn("DC_COOP_TEST_MEMBERS");

    int first = -1, second = -1;

    for (int a = 0; a < kMaxPlayers && first < 0; a++) {
        for (int b = a + 1; b < kMaxPlayers; b++) {
            if (g_member_of[a] >= 0 && g_member_of[a] == g_member_of[b]) {
                first = a;
                second = b;
                break;
            }
        }
    }
    // Player 2's pick is her member: together (apart, her copy's player is the game's own and its pick waits for the merge) and
    // outside a role swap (the partner body is then another's for the scene). coop-menuresident: nor while player 2 is the game's
    // player of a group without player 1 (R3 S9b): her slot then holds the member that was the game's player, hidden, as apart.
    const bool roles = CoopWorldsRolesSwapping() || g_scene_handover.due.has() || (ResidentPlayer() - 1 == pair.slot() && !Mutated("menu_view_player_one"));
    // pt4-twoosmond (same rules): every seated player 2-6's pick is their member, not the pair partner's alone (a trade wrote player 2's
    // member without her pick in the host-less group, and the next state set gave her the traded member back). The game's player of a
    // group without player 1 (its slot the hidden member, as above) is left out.
    // (a player outside this copy's group keeps the pick and body its slot last had here, till it comes in and its body loads afresh: no fault)
    bool apart[kMaxPlayers] = {};

    for (const coop::PlayerNum player : coop::Players()) {
        apart[player.slot()] = CoopWorldsApartFrom(player);
    }
    int pick_player = 0, pick_seen = -1;

    for (const coop::PlayerNum player : coop::Joiners()) {
        if (pick_player != 0 || CoopWorldsPairApart() || roles) {
            break;
        }
        const int  p = player.slot();
        const int  choice = p == pair.slot() ? CurOwn().choice : g_own[PlayerSlot(player)].choice;
        const bool checked = !apart[p] && (p == pair.slot() || coop::Resident() != player);

        if (checked && g_member_of[p] >= 0 && choice != g_member_of[p]) {
            pick_player = coop::PlayerToWire(player); // (the said fault's record: broken[] below)
            pick_seen = choice;
        }
    }
    const bool pick_off = pick_player != 0;

    // Outside a scoped window, the game's player on a floor in play is its member (MemberBodyExpected). Said once a body and member.
    const char *scope = nullptr;
    const int   expected = UserStatus != nullptr ? MemberBodyExpected(&scope) : -1;
    COOP_LOCAL_FN(log) static int  said_body = -2;
    const int   body = UserStatus != nullptr ? (int) UserStatus->cur_chara : -1;

    if (expected >= 0 && scope == nullptr && body != expected) {
        if (said_body != body * 8 + expected) {
            said_body = body * 8 + expected;
            std::fprintf(stderr, "coop-member: SELF-TEST FAIL the game's player is %d (%s), its member %d (%s) (player %d's), outside every window, on player %d's copy%s at link tick %lld\n",
                         body, Name(body), expected, Name(expected), GamePlayer() + 1, Copy().n(), CoopWorldsPairApart() ? " (apart)" : "", (long long) NetplayLinkTick());
        }
    } else {
        said_body = -2;
    }
    // The review's shadows (11-13): retail's nowUnitNow follows the game's player (selectChrUnit, the floor's start, the menu's
    // close compares it); players past 2 keep their body's member in the actor's entry (coop_actor's g_players[i].chara, no
    // loader of its own yet). Outside every window each is its member. Said once a state.
    COOP_LOCAL_FN(log) static int said_shadow = -2;
    int        shadow = -2;

    if (expected >= 0 && scope == nullptr && nowUnitNow != body) {
        shadow = 100 + nowUnitNow;
    }
    // (coop-p12sweep: not through a role swap: a Toan story scene's taker 3-6 holds the old game's player's member in its body for it)
    // (B seat runs: not the pair partner's, any player 2-6: its body is the partner body's, its pick checked above; it skipped player 2's by number)
    for (const coop::PlayerNum player : coop::Joiners()) {
        if (shadow != -2 || roles) {
            break;
        }
        const int p = player.slot();

        if (p != pair.slot() && coop::Resident() != player && !apart[p] && g_member_of[p] >= 0 && ActorChara(p) >= 0 && ActorChara(p) != g_member_of[p]) {
            shadow = p * 10 + ActorChara(p);
        }
    }
    if (shadow != -2 && shadow != said_shadow) {
        if (shadow >= 100) {
            std::fprintf(stderr, "coop-member: SELF-TEST FAIL retail's nowUnitNow %d is not the game's player %d (%s), outside every window, on player %d's copy at link tick %lld\n",
                         shadow - 100, body, Name(body), Copy().n(), (long long) NetplayLinkTick());
        } else {
            std::fprintf(stderr, "coop-member: SELF-TEST FAIL player %d's body plays %d, not their member %d, on player %d's copy at link tick %lld\n", shadow / 10 + 1,
                         shadow % 10, g_member_of[shadow / 10], Copy().n(), (long long) NetplayLinkTick());
        }
    }
    said_shadow = shadow;

    int broken[kMaxPlayers + 1];

    std::memcpy(broken, g_member_of, sizeof g_member_of);
    broken[kMaxPlayers] = pick_player * 8 + pick_seen;
    if ((first >= 0 || pick_off) && std::memcmp(said_broken, broken, sizeof broken) != 0) {
        std::memcpy(said_broken, broken, sizeof broken);
        if (first >= 0) {
            std::fprintf(stderr, "coop-member: SELF-TEST FAIL players %d and %d both hold member %d (%s): members %d %d %d %d %d %d on player %d's copy%s at link tick %lld\n",
                         first + 1, second + 1, g_member_of[first], Name(g_member_of[first]), g_member_of[0], g_member_of[1], g_member_of[2],
                         g_member_of[3], g_member_of[4], g_member_of[5], Copy().n(), CoopWorldsPairApart() ? " (apart)" : "",
                         (long long) NetplayLinkTick());
        }
        if (pick_off) {
            std::fprintf(stderr, "coop-member: SELF-TEST FAIL player %d's pick %d (%s) is not her member %d (%s) on player %d's copy at link tick %lld\n", pick_player,
                         pick_seen, Name(pick_seen), g_member_of[pick_player - 1], Name(g_member_of[pick_player - 1]), Copy().n(), (long long) NetplayLinkTick());
        }
    }
    if (say_states && UserStatus != nullptr) {
        int state[kMaxPlayers + 3];

        std::memcpy(state, g_member_of, sizeof g_member_of);
        state[kMaxPlayers] = UserStatus->cur_chara;
        state[kMaxPlayers + 1] = CurOwn().choice;
        state[kMaxPlayers + 2] = CoopWorldsPairApart() ? 1 : 0;
        if (std::memcmp(said_state, state, sizeof state) != 0) {
            std::memcpy(said_state, state, sizeof state);
            std::fprintf(stderr, "coop-member: state: members %d %d %d %d %d %d, the game's player %d, her pick %d (loaded %d), %s, %s, on player %d's copy at link tick %lld\n",
                         g_member_of[0], g_member_of[1], g_member_of[2], g_member_of[3], g_member_of[4], g_member_of[5], (int) UserStatus->cur_chara,
                         CurOwn().choice, ScopeIsResident() ? (int) UserStatus->cur_chara : CurBody().loaded_chara, CoopWorldsPairApart() ? "apart" : "together", first >= 0 || pick_off ? "BROKEN" : "distinct",
                         Copy().n(), (long long) NetplayLinkTick());
        }
    }
}

} // namespace coop
