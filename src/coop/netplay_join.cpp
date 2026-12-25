// netplay_join.cpp: a joiner's way in: the join load and preload, and the star join the host serves.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_items.hpp"
#include "coop/coop_state.hpp"

namespace netplay_internal {

// The host, as its link with a joiner goes down for real (not a split): a drop together on a floor is kept by the joiner's
// player id, for its new copy's rejoin (JoinLoadException). A drop anywhere else is no exception: forgotten.
void JoinLoadNoteDropOf(PeerIx px, std::uint64_t id) {
    if (mode == GAME_MODE_DUNGEON && UserStatus != nullptr && !CoopWorldsPairApart() && CoopWorldsHereFloor() >= 0) {
        g_join_drops[id] = JoinDrop{(int) selectMapNo, (int) UserStatus->cur_floor, g_floor_builds};
        std::fprintf(stderr, "joinload: player %d (id %016llx) dropped on dungeon %d floor %d (build %d): a new copy of it rejoins beside player 1 while he is there\n",
                     // sixlint: the link's other end (a link joins two copies)
                     LinkPeerPlayer(px).n(), (unsigned long long) id, (int) selectMapNo, (int) UserStatus->cur_floor + 1, g_floor_builds);
    } else {
        g_join_drops.erase(id);
    }
}

void JoinLoadNoteDrop(PeerIx px, bool apart_split) {
    if (!g_link.player.host() || apart_split || LinkPeer(px).peer_hello.player_id == 0) {
        return;
    }
    JoinLoadNoteDropOf(px, LinkPeer(px).peer_hello.player_id);
}

// The host: whether this joiner's new copy is the one exception (it dropped from the floor build player 1 is still on).
bool JoinLoadException(PeerIx px, std::uint64_t id) {
    const auto drop = g_join_drops.find(id);

    if (drop == g_join_drops.end()) {
        return false;
    }
    return mode == GAME_MODE_DUNGEON && UserStatus != nullptr && CoopWorldsHereFloor() >= 0 && drop->second.map == (int) selectMapNo &&
           drop->second.floor == (int) UserStatus->cur_floor && drop->second.builds == g_floor_builds;
}
} // namespace netplay_internal
namespace {

// The town a joiner loads in, from where player 1 is: his town (outdoors or in one of its buildings), or the town his
// dungeon's way out leads to; -1 anywhere else (the title, the opening, a load).
int JoinLoadTown() {
    if (mode == GAME_MODE_EDIT && MapNo >= 0 && MapNo < 200) {
        return MapNo;
    }
    if (mode == GAME_MODE_DUNGEON) {
        return dc::game::CoopDungeonTownMap();
    }
    return -1;
}

void PutWord(std::vector<unsigned char> &out, std::uint32_t value) {
    for (int i = 0; i < 4; i++) {
        out.push_back((unsigned char) (value >> (8 * i)));
    }
}

std::uint32_t GetWord(const std::vector<unsigned char> &in, std::size_t &at) {
    std::uint32_t value = 0;

    for (int i = 0; i < 4 && at + i < in.size(); i++) {
        value |= (std::uint32_t) in[at + i] << (8 * i);
    }
    at += 4;
    return value;
}

// candreds2 (design for 3+): the joining player's number, for its profile bag (ProfileBagsJoinBag/Take go by player). The link
// is one pair today: the joiner is the copy that is not the host's, so the host's copy (player 1, or not yet linked) names its
// one peer's seat, 2, and the joiner's copy itself. A join that names its seat (more players) gives it here.
int g_star_join_player = 0; // coop-six wave 4 (4f): the host serving a star join: its joiner's player (StarJoinServe)
COOP_LOCAL(g_star_join_player, "a scope's: the joiner a star join's serve is for");

// A joiner's profile bag as the host's words to every copy of his group (ProfileBagsJoinWords).
std::vector<NetCommand> JoinBagCommands(int player, const std::vector<std::pair<int, std::uint32_t>> &words, int bytes) {
    std::vector<NetCommand> bag;
    NetCommand              command;

    command.kind = kCmdJoinBag;
    command.b = (std::uint16_t) (kJoinBagBegin | player);
    command.c = (std::uint32_t) bytes;
    bag.push_back(command);
    for (const auto &w : words) {
        command.a = (std::uint8_t) (w.first & 0xFF);
        command.b = (std::uint16_t) (player | (w.first >> 8) << kJoinBagIndexShift);
        command.c = w.second;
        bag.push_back(command);
    }
    command.a = 0;
    command.b = (std::uint16_t) (kJoinBagEnd | player);
    command.c = (std::uint32_t) words.size();
    bag.push_back(command);
    return bag;
}
} // namespace
namespace netplay_internal {

// coop-v04-steps (slice 4): a join's load is a return's (ReturnPart::Loads) on both copies: the joiner is in the game, apart from the
// join on. On the host (JoinLoadHostAnswers) the joiner's split pane shows its play again (coop-splitscreen), the session is Apart and
// "has joined" is said; on the joiner (JoinLoadApply, after its take) the session is Apart and it is told whom it joined. Its worlds'
// side is the take's (CoopWorldsJoinAsLoad: TakeWhy::JoinLoad, JoinServed). The steps read the site's facts, set around the transition.
struct LoadReturn {
    bool   on = false;
    PeerIx px = RootPeer();
    bool   host = false;
};
static LoadReturn g_load_return;
COOP_LOCAL(g_load_return, "this copy's link: a join's load's return under way (its steps read it, set around the transition)");

static bool LoadSteps(const coop::Transition &t) {
    return g_load_return.on && t.kind == coop::StepKind::Return && t.back == coop::ReturnPart::Loads;
}

static void LoadMember(const coop::Transition &t) {
    if (!LoadSteps(t)) {
        return;
    }
    if (g_load_return.host) {
        SplitPlayerBack((int) LinkPeer(g_load_return.px).peer_hello.player); // coop-splitscreen
    }
    coop::StepDid(); // (the joiner's own copy: no pane of its own to bring back)
}
COOP_STEP(Return, Member, LoadMember);

static void LoadSession(const coop::Transition &t) {
    if (!LoadSteps(t)) {
        return;
    }
    NetSessionTo(NetSession::Apart, g_load_return.host ? "a join loads in (coop-joinload)" : "loaded in from the host's game (coop-joinload)");
    coop::StepDid();
}
COOP_STEP(Return, Session, LoadSession);

static void LoadNotice(const coop::Transition &t) {
    if (!LoadSteps(t)) {
        return;
    }
    const PeerIx px = g_load_return.px;

    if (g_load_return.host) {
        SetPlayerNotice((int) LinkPeer(px).peer_hello.player, PeerName(px, LinkPeer(px).peer_hello) + " has joined", kRowJoined);
    } else {
        SetPlayerNotice((int) LinkPeer(px).peer_hello.player, "Joined " + PeerName(px, LinkPeer(px).peer_hello) + (g_adopt_note.empty() ? "" : ". The host's settings are used: " + g_adopt_note),
                        kRowJoined);
        g_adopt_note.clear();
    }
    coop::StepDid();
}
COOP_STEP(Return, Notice, LoadNotice);

void LoadReturnRun(PeerIx px, bool host) {
    const int other = (int) LinkPeer(px).peer_hello.player;

    g_load_return = LoadReturn{true, px, host};
    coop::TransitionReturn(coop::ReturnWhy::LateJoin, coop::ReturnPart::Loads, (std::uint8_t) (other >= 1 && other <= coop::kMaxPlayers ? 1u << (other - 1) : 0u),
                           host ? "JoinLoadHostAnswers" : "JoinLoadApply");
    g_load_return = LoadReturn{};
}

int JoinerPlayer() {
    // (R3 S7b, Jep: the host's pair link names its joiner too, the pair partner, 2-6: it named player 2 whoever came, so a pair partner 3's card
    // pick and bag were filed as player 2's on the host's copy alone, OUT OF SYNC at 120. DC_NETPLAY_MUTATE=joiner_pick_two_only (twin): 2.)
    return g_link.player.joiner() ? g_link.player.n() : g_star_join_player > 2 ? g_star_join_player : NetplayMutated("joiner_pick_two_only") ? 2 : NetplayPairPartner();
}

// coop-seattwo: the host apart from every other player: a new friend (a seat past its link's own) loads in at once, as beside a linked game, and
// plays apart till it meets someone. Before, nobody could join until player 1 was with someone again. DC_NETPLAY_MUTATE=lone_joiner_waits (twin)
bool LoneHostLoads() {
    return g_link.player.host() && !g_link.up && NetSessionNow() == NetSession::Apart && !NetplayMutated("lone_joiner_waits");
}

// coop-bagload2: a joiner's profile bag goes into its seat in player 1's world before its load is made, on one tick on every copy he plays with: the bag that lay
// there is filed for its owner first, and the load has the seat's bag, its ids and whose it is as they are here. Before, the friend's copy alone put its bag
// in the place of the seat's (another player's, who left): a thing both had kept that player's id, and what the friend ate or picked up before
// they played together was taken out of, or put into, that player's bag. The words go as commands also while nobody plays with him (his recording has
// them). Whether the seat has it; if not, it is on its way, and the friend's next Hello asks again.
// DC_NETPLAY_MUTATE=load_bag_at_join (twin): the bag beside the load, and into the seat as the join starts, as before.
// A profile back in another seat than the one its bag lies in (it left; nobody plays there): that seat is emptied first, the bag filed as any bag whose seat
// another takes, and goes from there into the new one. (Before, it came with an empty bag, and one of the two was dropped at a later start.)
// loads: for its load; else as its join starts, for one that comes without a load.
static bool SeatBagHere(int player, const std::string &name, bool loads) {
    static const char *const                   test = TestEnv("DC_NETPLAY_TEST_COMMAND");
    std::vector<std::pair<int, std::uint32_t>> words;
    int                                        bytes = 0;

    if (coop::ProfileBagsSeatIs(player, name) || NetplayMutated("star_bag_unsent") || (loads && NetplayMutated("load_bag_at_join"))) {
        return true;
    }
    if (NetplayCommandOnItsWay(kCmdJoinBag)) { // (one bag at a time, whose ever)
        return false;
    }
    const int left = coop::ProfileBagsSeatLeft(player, name);

    if (left != 0 ? !coop::ProfileBagsJoinWords(left, std::string(), words, bytes) : !coop::ProfileBagsJoinWords(player, name, words, bytes)) {
        return true;
    }
    for (const NetCommand &c : JoinBagCommands(left != 0 ? left : player, words, bytes)) {
        NetplayQueueCommand(c);
    }
    if (left != 0) {
        std::fprintf(stderr, "netplay: star: %s comes back as player %d: their bag goes out of player %d's seat first, which nobody plays [link tick %lld]\n", name.c_str(),
                     player, left, (long long) g_link.tick);
        return false;
    }
    std::fprintf(stderr, "netplay: star: player %d's profile bag (%s) goes to every copy as %zu words of %d bytes [link tick %lld]\n", player, name.c_str(), words.size(),
                 bytes, (long long) g_link.tick);
    if (test != nullptr && std::strcmp(test, "bag") == 0) { // (tests: a command of player 1's own, the town's clock on, made as the words go)
        NetplayQueueCommand(NetCommand{kCmdTest, 1, 0xC3, 100});
    }
    return coop::ProfileBagsSeatIs(player, name);
}

// The joiner's profile, by which its bag is found: its lobby seat's, else the one its Hello names, else a test seat's. One rule for its load and its join.
// Not the table of names by seat (NetplayPlayerName): till the new player's own name comes in the lockstep it has the one of the player who left.
// DC_NETPLAY_MUTATE=seat_name_of_the_left (twin): that table, as before.
static std::string JoinerProfile(PeerIx px) {
    const NetplayHello &hello = LinkPeer(px).peer_hello;
    std::string         name = NetplayMutated("seat_name_of_the_left") ? NetplayPlayerName(LinkPeer(px).player) : coop::lobby::NameFor(hello.player_id);

    if (name.empty()) {
        name.assign(hello.profile, strnlen(hello.profile, sizeof hello.profile));
    }
    return !name.empty() ? name : NetplaySeatName(LinkPeer(px).player);
}

// A friend whose copy got this many loads whole and could read none of them is not let in: its copy says so at its title, player 1's frees the seat.
// DC_NETPLAY_MUTATE=unread_load_again (twin): it asks for good, as before.
constexpr int kLoadTries = 3;

// The friend's copy, as it listens: it gives up now. It asks once more first, by which player 1's copy knows (JoinLoadSpent).
bool JoinLoadUnread(PeerIx px) {
    if (g_joinload.unread < kLoadTries || g_link.player.host() || g_link.up || NetplayMutated("unread_load_again")) {
        return false;
    }
    const NetplayHello last_hello = HelloMake(RootCatch(), px, false);

    for (int i = 0; i < 3; i++) {
        LinkSend(px, &last_hello, sizeof last_hello);
    }
    g_joinload.unread = 0;
    return true;
}

// Player 1's copy: the copy at px has had them all and asks again. Its seat is free once; it gets no more loads under this session.
static bool JoinLoadGoesOn(PeerIx px); // (below)

// The load on its way from now is px's (a new one, or one put by).
static void JoinLoadTo(PeerIx px) {
    const NetplayHello &peer = LinkPeer(px).peer_hello;

    g_joinload.sending = true;
    g_joinload.to_session = peer.session;
    g_joinload.to_id = peer.player_id;
    g_joinload.to_peer = px.k();
    g_joinload.began = std::chrono::steady_clock::now();
}

static bool JoinLoadSpent(PeerIx px) {
    Peer &peer = LinkPeer(px);

    if (peer.load_session != peer.peer_hello.session || peer.loads_whole < kLoadTries || NetplayMutated("unread_load_again")) {
        return false;
    }
    if (peer.loads_whole == kLoadTries) {
        peer.loads_whole++;
        std::fprintf(stderr, "joinload: player %d's copy could read none of %d loads: not let in [link tick %lld]\n", (int) peer.peer_hello.player, kLoadTries,
                     (long long) g_link.tick);
        coop::lobby::SeatRefused(peer.peer_hello.player_id, "its copy could not read player 1's game");
    }
    return true;
}

// The host, on a Hello asking to join (kJoinAsks) once it is somewhere (Listen's waits for a place come first): true while
// it answers with its load (the joiner loads in; no link), false to link as before (the exception, a refusal, the twin).
bool JoinLoadHostAnswers(const CatchRef &cx, PeerIx px, const NetplayHello &mine) {
    const NetplayHello &peer = LinkPeer(px).peer_hello;

    if (peer.start_mode != kJoinAsks) {
        return false;
    }
    if (ApartGoing(px)) {
        return false; // (coop-missedstop: a load taken now has the old game's player in it, and ApartWatch leaves one it is sent to alone; its Hellos go on)
    }
    if (g_joinload.sending && g_joinload.to_session == peer.session) {
        return true;
    }
    if (JoinLoadSpent(px)) {
        return true;
    }
    if (!g_joinload.sending && JoinLoadGoesOn(px)) {
        return true;
    }
    // coop-six wave 4 (4f): a joiner past player 2 while this host's game is linked (its own peer): its load goes to it beside the group's
    // lockstep, and nothing of the host's own changes for it (no apart, no pick, no Georama written into the save: those changed the host's
    // copy alone, not the others' of its group); it links by the star join once loaded in (StarJoinWant). One load at a time.
    const bool star = (g_link.up || LoneHostLoads()) && g_link.player.host() && px.k() > 0;

    if (star && g_joinload.sending) {
        return false;
    }
    if (star) {
        const int town = JoinLoadTown();

        if (town < 0) {
            return false;
        }
        const std::string refusal = NetplayHelloCompare(mine, peer);

        if (!refusal.empty() && !NetplayHelloSettingsOnly(mine, peer)) {
            return false;
        }
        const std::string name = JoinerProfile(px);

        // (every bag home: a menu or an event has another player's in the game's pack within its own step alone, or while it loads a place)
        if (coop::MenuP2BagInPack() || !SeatBagHere((int) peer.player, name, true)) {
            return true;
        }
        std::vector<unsigned char> state;
        std::vector<unsigned char> quests;

        if (g_link.up) {
            CoopWorldsJoinerLoad((int) peer.player, [&] { state = TakeState(false); });
        } else {
            if (mode == GAME_MODE_EDIT && SaveData != nullptr) {
                CoopTownGeoramaToSave(); // (the town's live Georama in its save, as the pair's load has it: no other copy here to part from)
            }
            state = TakeState(false);
        }
        QuestsPartTake(quests);

        int zone_mode = -1, zone_map = -1, zone_floor = -1;

        CoopWorldsHereZone(&zone_mode, &zone_map, &zone_floor);

        // coop-joinparts: its profile's bag with the load, as a pair's has it (the seat's own: SeatBagHere), and whose it is, its fishing record with it
        std::vector<unsigned char> bag;

        if (!NetplayMutated("star_bag_unsent")) {
            coop::ProfileBagsJoinBag((int) peer.player, name, bag);
        }
        std::vector<unsigned char> bags; // (coop-bagload: every joiner's, with the ids of what lies in them)

        coop::BagsTake(bags);
        std::vector<unsigned char> &out = g_joinload.out;

        out.clear();
        PutWord(out, kLoadMark);
        PutWord(out, (std::uint32_t) town);
        PutWord(out, (std::uint32_t) zone_mode);
        PutWord(out, (std::uint32_t) zone_map);
        PutWord(out, (std::uint32_t) zone_floor);
        PutWord(out, kNone); // (its pick comes at the star join's J, on every copy)
        {
            char text[16] = {};

            std::memcpy(text, name.data(), std::min<std::size_t>(name.size(), sizeof text - 1));
            out.insert(out.end(), (const unsigned char *) text, (const unsigned char *) text + sizeof text);
        }
        PutWord(out, (std::uint32_t) quests.size());
        PutWord(out, (std::uint32_t) bag.size());
        PutWord(out, (std::uint32_t) state.size());
        PutWord(out, (std::uint32_t) bags.size());
        out.insert(out.end(), quests.begin(), quests.end());
        out.insert(out.end(), bag.begin(), bag.end());
        out.insert(out.end(), state.begin(), state.end());
        out.insert(out.end(), bags.begin(), bags.end());
        const std::vector<unsigned char> items = coop::ItemsBytes((int) peer.player);
        out.insert(out.end(), items.begin(), items.end());
        if (out.size() > (std::size_t) kChunks * kChunkBytes) {
            out.clear();
            return false;
        }
        CoopWorldsLoadMade(LinkPeer(px).player);
        JoinLoadTo(px);
        g_joinload.star = true;
        g_joinload.star_wait = NetplayMutated("midjoin_load_two_only") ? 0 : peer.session; // coop-midjoin
        std::memset(g_joinload.held, 0, sizeof g_joinload.held);
        std::fprintf(stderr, "joinload: player %d (id %016llx, session %08x, peer %d) loads in as a fresh load in town map %d beside the linked game: its load %zu bytes "
                             "(the group plays on; it links by the star join once loaded) [t %lld]\n",
                     (int) peer.player, (unsigned long long) peer.player_id, (unsigned) peer.session, px.k(), town, out.size(), LogMs());
        return true;
    }
    if (g_joinload.sending) { // (another's: it asks again)
        return true;
    }
    // (coop-joinfix's test hook, DC_COOP_TEST_SCENE_AT_JOIN, j-joinload -Case scene: the host's floor scene starts as the join is
    // first heard, and the join is answered once it runs: player 1 in a scene as a joiner comes.)
    TestSceneAtJoin(true);
    if (g_test_scene_state == 1) {
        return true;
    }
    if (g_joinload.beside_session == peer.session) {
        return false;
    }
    const int town = JoinLoadTown();

    if (town < 0) {
        return false;
    }
    // A link this copy would refuse (another build, protocol or region) goes on to Begin, which says why as before.
    const std::string refusal = NetplayHelloCompare(mine, peer);

    if (!refusal.empty() && !NetplayHelloSettingsOnly(mine, peer)) {
        return false;
    }
    if (coop::MenuP2BagInPack()) { // (as above: every bag home)
        return true;
    }
    if (JoinLoadException(px, peer.player_id)) {
        g_joinload.beside_session = peer.session;
        g_join_drops.erase(peer.player_id);
        std::fprintf(stderr, "joinload: player 2 (id %016llx) dropped from this floor (dungeon %d floor %d) and rejoins: it links beside player 1, as before\n",
                     (unsigned long long) peer.player_id, (int) selectMapNo, UserStatus != nullptr ? (int) UserStatus->cur_floor + 1 : 0);
        return false;
    }
    g_join_drops.erase(peer.player_id);

    // The joiner's card pick (the lobby's seat for its player id), as a catch-up's last blob carries it (CatchBlob).
    coop::lobby::LateJoin(peer.player_id, (int) peer.player); // coop-soak3seat: its seat is its player number's
    int         member = -1;
    std::string name;
    std::vector<unsigned char> bag;
    const bool  pick = coop::lobby::JoinPickTake(member, name);

    if (pick) {
        if (const int left = coop::ProfileBagsSeatLeft(JoinerPlayer(), name); left != 0) { // (as SeatBagHere; nobody plays in his world but him)
            coop::ItemsBagGiven(left, [&] { coop::ProfileBagsSeatEmptied(left); });
        }
        coop::ProfileBagsJoinBag(JoinerPlayer(), name, bag);
    }
    if (pick && !bag.empty()) { // (coop-bagload2: before the load is made, as a later player's: SeatBagHere)
        coop::ItemsBagGiven(JoinerPlayer(), [&] { coop::ProfileBagsJoinTake(JoinerPlayer(), name, bag, true); });
    }
    if (mode == GAME_MODE_EDIT && SaveData != nullptr) {
        CoopTownGeoramaToSave(); // the town's live Georama in the save first, as a catch-up's last blob does
    }
    std::vector<unsigned char> state = TakeState(false);
    std::vector<unsigned char> quests;

    QuestsPartTake(quests);

    int zone_mode = -1, zone_map = -1, zone_floor = -1;

    CoopWorldsHereZone(&zone_mode, &zone_map, &zone_floor);

    std::vector<unsigned char> bags; // (coop-bagload: every joiner's, with the ids of what lies in them)

    coop::BagsTake(bags);
    std::vector<unsigned char> &out = g_joinload.out;

    out.clear();
    PutWord(out, kLoadMark);
    PutWord(out, (std::uint32_t) town);
    PutWord(out, (std::uint32_t) zone_mode);
    PutWord(out, (std::uint32_t) zone_map);
    PutWord(out, (std::uint32_t) zone_floor);
    PutWord(out, pick && member >= 0 ? (std::uint32_t) member : kNone);
    {
        char text[16] = {};

        std::snprintf(text, sizeof text, "%s", pick ? name.c_str() : "");
        out.insert(out.end(), (const unsigned char *) text, (const unsigned char *) text + sizeof text);
    }
    PutWord(out, (std::uint32_t) quests.size());
    PutWord(out, (std::uint32_t) bag.size());
    PutWord(out, (std::uint32_t) state.size());
    PutWord(out, (std::uint32_t) bags.size());
    out.insert(out.end(), quests.begin(), quests.end());
    out.insert(out.end(), bag.begin(), bag.end());
    out.insert(out.end(), state.begin(), state.end());
    out.insert(out.end(), bags.begin(), bags.end());
    const std::vector<unsigned char> items = coop::ItemsBytes(JoinerPlayer());
    out.insert(out.end(), items.begin(), items.end());

    if (out.size() > (std::size_t) kChunks * kChunkBytes) {
        std::fprintf(stderr, "joinload: the load is %zu bytes, past the pieces' %d: player 2 links as before\n", out.size(), kChunks * kChunkBytes);
        g_joinload.beside_session = peer.session;
        out.clear();
        return false;
    }
    CoopWorldsLoadMade(LinkPeer(px).player);

    // This copy's side of the pick now (she is apart: nothing of hers steps here until a merge, whose state set carries it).
    if (pick && member >= 0 && member < 6) {
        coop::SetPick((NetplayMutated("joiner_pick_two_only") ? 2 : JoinerPlayer()) - 1, member, coop::MemberWhy::kNet); // (R3 S7b: the joiner's own member, whoever joins)
        coop::lobby::SeatMemberGiven((int) peer.player); // coop-strangerseat
    }
    // Where the joiner is, as Begin learns it: a host told no address answers whoever said Hello (its load and Hellos go there).
    if (NetSocketLearnsPeer()) {
        std::fprintf(stderr, "joinload: player 2 is at %s\n", NetplayMutated("link_answers_last") ? NetSocketAnswerHello() : NetSocketAnswerLinkHello());
    }
    if (const char *lan = NetSocketTakeLanSender()) {
        g_punch.lan = true;
        std::fprintf(stderr, "netplay: nat: player 2 joins over the LAN: it is at %s\n", lan);
    }
    g_joinload.sending = true;
    g_joinload.to_session = peer.session;
    g_joinload.to_id = peer.player_id;
    g_joinload.to_peer = 0;
    g_joinload.star = false;
    g_joinload.began = std::chrono::steady_clock::now();
    std::memset(g_joinload.held, 0, sizeof g_joinload.held);
    g_last_close_apart = true; // (its next link is a merge: the area's notice, not "has joined")
    LoadReturnRun(px, true); // coop-v04-steps (slice 4): the load's return: its pane, the session Apart, "has joined"
    CoopWorldsJoinAsLoad(true, GAME_MODE_EDIT, town, -1);
    std::fprintf(stderr, "joinload: player 2 (id %016llx, session %08x) loads in as a fresh load in town map %d, apart; player 1 plays on in mode %d map %d floor %d "
                         "(no state set, no wait): its load %zu bytes (save, bags %zu, quests %zu, pick %d '%s') [t %lld]\n",
                 (unsigned long long) peer.player_id, (unsigned) peer.session, town, zone_mode, zone_map, zone_floor, out.size(), bag.size(), quests.size(),
                 pick ? member : -1, pick ? name.c_str() : "", LogMs());
    return true;
}

// The host: one load goes at a time, so one whose copy has stopped does not keep everyone after it waiting: with nothing heard of it for as long as a wait gives
// a silent copy, its load is put by and the next one may go. Heard again (its Hello still asks), its own goes on where it was: one load, never the halves
// of two. A copy that comes anew has a new session and gets a new one. DC_NETPLAY_MUTATE=dead_load_kept (twin): it goes on for good, as before.
static bool JoinLoadPutBy(PeerIx px) {
    const bool gone = LinkPeer(px).peer_hello.session != g_joinload.to_session;

    if (NetplayMutated("dead_load_kept") ||
        (!gone && std::chrono::steady_clock::now() - std::max(LinkPeer(px).any_at, g_joinload.began) <= std::chrono::milliseconds(kSilentLoadMs))) {
        return false;
    }
    std::fprintf(stderr, "joinload: %s of session %08x (peer %d): its load %s, the next one may go\n",
                 gone ? "the copy is there no more" : "nothing heard from the copy", (unsigned) g_joinload.to_session, px.k(), gone ? "ends" : "waits");
    std::erase_if(g_joinload.put_by, [](const LoadPutBy &load) { // (those whose copy went meanwhile)
        return std::none_of(std::begin(g_link.peers), std::end(g_link.peers), [&](const Peer &peer) { return peer.peer_hello.session == load.session; });
    });
    if (!gone) {
        LoadPutBy &load = g_joinload.put_by.emplace_back();

        load.session = g_joinload.to_session;
        load.star = g_joinload.star;
        load.out = std::move(g_joinload.out);
        std::memcpy(load.held, g_joinload.held, sizeof load.held);
    }
    g_joinload.sending = false;
    g_joinload.out.clear();
    return true;
}

static bool JoinLoadGoesOn(PeerIx px) {
    const NetplayHello &peer = LinkPeer(px).peer_hello;
    const auto          load = std::find_if(g_joinload.put_by.begin(), g_joinload.put_by.end(), [&](const LoadPutBy &by) { return by.session == peer.session; });

    if (load == g_joinload.put_by.end()) {
        return false;
    }
    JoinLoadTo(px);
    g_joinload.star = load->star || px.k() > 0;
    g_joinload.star_wait = g_joinload.star && !NetplayMutated("midjoin_load_two_only") ? peer.session : 0;
    g_joinload.out = std::move(load->out);
    std::memcpy(g_joinload.held, load->held, sizeof g_joinload.held);
    g_joinload.put_by.erase(load);
    std::fprintf(stderr, "joinload: player %d's copy is heard again (session %08x, peer %d): its load goes on\n", (int) peer.player, (unsigned) peer.session, px.k());
    return true;
}

// The host, every frame while it listens: its load's pieces go until the joiner holds all of them (or says it has loaded).
void JoinLoadHostTick(PeerIx px) {
    COOP_LOCAL_FN(own) static PieceSender pieces; // (large: not on the stack)
    COOP_LOCAL_FN(own) static std::uint32_t for_session = 0;
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point for_load{};

    if (!g_joinload.sending || !g_link.player.host()) {
        return;
    }
    if (for_session != g_joinload.to_session || for_load != g_joinload.began) { // (a copy that could not read its load asks for another)
        for_session = g_joinload.to_session;
        for_load = g_joinload.began;
        pieces = PieceSender{};
    }
    if (JoinLoadPutBy(px)) {
        return;
    }
    const std::uint32_t count = (std::uint32_t) ((g_joinload.out.size() + kChunkBytes - 1) / kChunkBytes);
    std::uint32_t       held = 0;

    for (std::uint32_t i = 0; i < count; i++) {
        held += (g_joinload.held[i / 32] >> (i % 32)) & 1u;
    }
    const bool said_loaded = LinkPeer(px).peer_hello.session == g_joinload.to_session && LinkPeer(px).peer_hello.start_mode == kJoinLoaded;

    if (held >= count || said_loaded) {
        Peer &peer = LinkPeer(px);

        g_joinload.sending = false;
        peer.loads_whole = peer.load_session == g_joinload.to_session ? peer.loads_whole + 1 : 1;
        peer.load_session = g_joinload.to_session;
        std::fprintf(stderr, "joinload: player 2 holds the load: %zu bytes in %u pieces, %u sent (%u again) in %lld ms\n", g_joinload.out.size(), count,
                     pieces.sends, pieces.again,
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_joinload.began).count());
        g_joinload.out.clear();
        return;
    }
    SendPieces(px, pieces, g_joinload.out, g_joinload.held, kLoadBlobTick, kLoadPieceMagic);
}
} // namespace netplay_internal
namespace {

// The joiner, all of the host's load in: it takes it as a save load takes a slot, and its town loads at the frame's end.
void JoinLoadApply(const CatchRef &cx, PeerIx px) {
    const std::vector<unsigned char> &in = g_joinload.in;
    std::size_t                       at = 0;

    if (GetWord(in, at) != kLoadMark) {
        std::fprintf(stderr, "joinload: the host's load does not read (no mark): this copy stays at its title\n");
        return;
    }
    const int           town = (int) GetWord(in, at);
    const int           host_mode = (int) GetWord(in, at);
    const int           host_map = (int) GetWord(in, at);
    const int           host_floor = (int) GetWord(in, at);
    const std::uint32_t member = GetWord(in, at);
    char                name[17] = {};

    if (at + 16 <= in.size()) {
        std::memcpy(name, in.data() + at, 16);
    }
    at += 16;
    const std::uint32_t quests = GetWord(in, at);
    const std::uint32_t bag = GetWord(in, at);
    const std::uint32_t state_size = GetWord(in, at);
    const std::uint32_t bags = GetWord(in, at);

    if (at + quests + bag + state_size + bags > in.size() || state_size < sizeof(ResyncHeader) + sizeof(CSaveData) || town < 0 || town >= 200) {
        std::fprintf(stderr, "joinload: the host's load does not read (%zu bytes, town %d): this copy stays at its title\n", in.size(), town);
        return;
    }
    const unsigned char *quest_bytes = in.data() + at;
    const std::vector<unsigned char> pick_bag(in.begin() + (std::ptrdiff_t) (at + quests), in.begin() + (std::ptrdiff_t) (at + quests + bag));
    const std::vector<unsigned char> state(in.begin() + (std::ptrdiff_t) (at + quests + bag), in.begin() + (std::ptrdiff_t) (at + quests + bag + state_size));
    ResyncHeader header;

    const std::size_t bags_at = at + quests + bag + state_size;
    const std::size_t items_at = bags_at + bags; // (the ids of what the party carries: coop_items.cpp)

    // coop-bagload2: ids and the bags they lie in are taken together or not at all (one told of things it has not got as gone, and they were gone for
    // everyone). DC_NETPLAY_MUTATE=load_bags_unread_played (twin): the ids without them.
    if (!StateReads(state) || !coop::ItemsFit(in.size() - items_at) || (!coop::BagsLoaded(in.data() + bags_at, bags, false) && !NetplayMutated("load_bags_unread_played"))) {
        std::fprintf(stderr, "joinload: the host's load does not read whole: nothing of it is taken, this copy asks again\n");
        return;
    }
    std::memcpy(&header, state.data(), sizeof header);
    coop::TransitionTakeState(coop::TakeWhy::JoinLoad, coop::TakePart::Puts, "a join's load"); // coop-v04-tellpending, a step now (a copy at its title has nothing untold)

    // The host's settings, as a link takes them (Begin): the Hellos differ in settings alone, or the host would not have answered.
    NetplayHello mine = NetplayHelloMake(g_link.player.n(), g_link.delay, g_link.session, false);

    if (!NetplayHelloCompare(mine, LinkPeer(px).peer_hello).empty() && NetplayHelloSettingsOnly(mine, LinkPeer(px).peer_hello)) {
        NetplayHelloAdopt(LinkPeer(px).peer_hello);
        g_adopt_note = NetplayHelloAdoptNote(mine, LinkPeer(px).peer_hello);
        std::fprintf(stderr, "joinload: took the host's settings\n");
    }

    // A save load's part of the state alone: the save, the bags, the party's member, the flags a load keeps. Not the host's
    // random state, cameras, event, place or map numbers: this copy's world is its own from here. (coop-savelocal: no save files:
    // this copy's save screens list its own PC's saves.)
    std::memcpy((void *) SaveData, state.data() + sizeof header, sizeof(CSaveData));
    coop::TransitionTakeState(coop::TakeWhy::JoinLoad, coop::TakePart::Saved, "JoinLoadApply"); // (coop-settings: its own options kept)
    coop::BagsLoaded(in.data() + bags_at, bags, true); // coop-bagload: every joiner's bag, then the ids of what lies in them
    coop::ItemsTake(in.data() + items_at, in.size() - items_at);
    GameClearFlag = header.game_clear;
    DebugMode = header.debug_mode;
    coop::SetPick(1, header.partner_choice, coop::MemberWhy::kNet);
    QuestsPartPut(quest_bytes, quests);
    if (member != kNone && member < 6) {
        coop::SetPick((NetplayMutated("joiner_pick_two_only") ? 2 : JoinerPlayer()) - 1, (int) member, coop::MemberWhy::kNet); // (R3 S7b: the joiner's own member)
    }
    if (!pick_bag.empty()) {
        coop::ProfileBagsJoinTake(JoinerPlayer(), name, pick_bag, false); // (the bag just loaded for that seat: SeatBagHere)
    }
    SaveData->SetMapNo(town); // (the save names the town it loads in, as one made there does)
    coop::SpawnClearStandFor(coop::PlayerFromWire(JoinerPlayer())); // (the joiner's own: coop-playerno-a3)
    coop::SpawnClearToan();

    g_joinload.loaded = true;
    g_joinload.jump_due = true;
    g_joinload.town = town;
    g_link.restart_map = town;
    g_link.restart_own = false;
    g_last_close_apart = true;
    CoopWorldsJoinAsLoad(false, host_mode, host_map, host_floor);
    LoadReturnRun(px, false); // coop-v04-steps (slice 4): the load's return, after its take: the session Apart, the players told
    std::fprintf(stderr, "joinload: loaded in from player 1's game: town map %d as a save load (its start event), apart; player 1 in mode %d map %d floor %d; "
                         "save %08x, player 2 plays %d (%s), bag %s, %u quest bytes [t %lld]\n",
                 town, host_mode, host_map, host_floor, SaveSum(nullptr), coop::g_own[coop::PlayerSlot(2)].choice, name[0] != '\0' ? name : "no profile",
                 pick_bag.empty() ? "the host's" : "its profile's", quests, LogMs());
}
} // namespace
namespace netplay_internal {

// The joiner: one of the host's load pieces (from its Receive, before the link's own filter).
void JoinLoadPiece(const CatchRef &cx, PeerIx px, const Chunk &chunk) {
    // coop-midjoin (the in-game lobby, Jep's v0.3: a copy from another PC seated as player 3-6 in a game under way): any joiner's, not player
    // 2's alone (its copy stayed at its title, the host's load dropped). DC_NETPLAY_MUTATE=midjoin_load_two_only (twin): player 2's alone.
    const bool joiner = g_link.player.joiner() && (g_link.player == coop::PlayerNum{2} || !NetplayMutated("midjoin_load_two_only")); // (the twin: player 2 alone)

    if (!joiner || g_joinload.loaded || g_link.up || chunk.session != LinkPeer(px).peer_hello.session || LinkPeer(px).peer_hello.start_mode != kJoinLoads ||
        !PieceFits(chunk, "a piece of the host's load")) {
        return;
    }
    if (g_joinload.from_session != chunk.session || g_joinload.in.size() != chunk.total || g_joinload.in_count != chunk.count) {
        g_joinload.from_session = chunk.session;
        g_joinload.in.assign(chunk.total, 0);
        g_joinload.in_count = chunk.count;
        g_joinload.in_got = 0;
        std::memset(g_joinload.in_held, 0, sizeof g_joinload.in_held);
        std::fprintf(stderr, "joinload: the host's load comes: %u bytes in %u pieces [t %lld]\n", chunk.total, (unsigned) chunk.count, LogMs());
    }
    const std::uint32_t bit = 1u << (chunk.index % 32);

    if ((g_joinload.in_held[chunk.index / 32] & bit) == 0) {
        const std::size_t from = (std::size_t) chunk.index * kChunkBytes;
        const std::size_t size = std::min<std::size_t>(kChunkBytes, chunk.total - from);

        std::memcpy(g_joinload.in.data() + from, chunk.data, size);
        g_joinload.in_held[chunk.index / 32] |= bit;
        g_joinload.in_got++;
    }

    Ack ack{};

    ack.magic = kLoadAckMagic;
    ack.player = (std::uint32_t) g_link.player.n();
    ack.session = g_link.session;
    ack.tick = kLoadBlobTick;
    std::memcpy(ack.held, g_joinload.in_held, sizeof ack.held);
    LinkSend(px, &ack, sizeof ack);

    if (g_joinload.in_got == g_joinload.in_count) {
        JoinLoadApply(cx, px);
        if (!g_joinload.loaded) { // (it did not read: the next one is a new one, whatever its size; after a few it gives up, JoinLoadUnread)
            g_joinload.unread++;
            g_joinload.in.clear();
            g_joinload.in_count = g_joinload.in_got = 0;
        }
    }
}

// The host: the joiner's acknowledgement of the load's pieces.
void JoinLoadAck(const Ack &ack) {
    if (!g_link.player.host() || !g_joinload.sending || ack.session != g_joinload.to_session || ack.tick != kLoadBlobTick) {
        return;
    }
    for (int i = 0; i < kChunks / 32; i++) {
        g_joinload.held[i] |= ack.held[i];
    }
}
} // namespace netplay_internal
namespace {

// coop-p2boot part 2 (Jep's rc3 playtest 11-13: "P2 waits until P1 is done with the splash to start syncing instead of doing it
// before, so it's done by the time the splash finishes"): the host's load of its first place (ModeInit, then retail's area card,
// 6.6 s: gameloop.cpp's check_now_loading loop) ran no netplay at all, so a window's Hellos and its lobby answer waited for his
// first tick there; and a host whose checkpoint's place is still loading links only at its tick 0 (Listen, coop-housemerge), so
// she linked then and only then loaded his place (her load and short card, ~0.8 s past his card). A window that starts with
// him (JoinLoadStartsWithHost: the lobby's handed window, Local's player 2; every such window alike, one per seat) asks for his
// checkpoint before the link (kJoinBeside); the host, under its card too (NetplayUnderCard), sends it as pieces
// (kPreloadBlobTick, the join's load channel) and never waits on her; with all of it she leaves her title for his place by it
// (her own short load, under his card) and stands there black (ArrivalHoldNow) till the link at his tick 0 lands his state set
// over her where she stands (CatchJoinTick's land_here, coop-snapjoin). Not there by his tick 0, the join goes as before.
constexpr std::uint8_t  kJoinBeside = 4;      // the window's Hello: at its title, starts with the host: its checkpoint, please
constexpr std::uint8_t  kJoinPreloads = 5;    // the host's Hello: take my checkpoint's pieces (no link yet)
} // namespace
namespace netplay_internal {
std::int64_t g_mode_frames = 0; // coop-splitcard: this mode's frames begun (NetplayFrameStart), 0 again as a mode ends
COOP_LOCAL(g_mode_frames, "this copy's frames in its mode (the link's machinery)");

// A window that holds the host's checkpoint and its host, before their first link: Hellos every 50 ms, not 500, so the host's
// first pass at its tick 0 hears one and links there (Listen hears only what came since its last pass: with 500 ms the link
// came at his tick 18 to 24, its snapshot after).
bool PreloadWaitsLink(PeerIx px) {
    if (g_link.up || g_links_up > 0) {
        return false;
    }
    return !g_link.player.host() ? g_preload.left : g_preload.done_session != 0 && g_preload.done_session == LinkPeer(px).peer_hello.session;
}

// coop-p2tick: this link joins a host and a window it started on this PC (the lobby's Multi screen seat): the window's
// side (HandedWindow), or the host's, its peer the window that took its preload. Both send straight to 127.0.0.1.
bool OwnWindowLink(PeerIx px) {
    if (HandedWindow()) {
        return true;
    }
    return g_preload.done_session != 0 && g_preload.done_session == LinkPeer(px).peer_hello.session;
}

// The window, left by the preload: black till the link has landed the host's state and its lockstep is on (20 s at most).
bool PreloadBlack() {
    if (!g_preload.left || g_preload.shown) {
        return false;
    }
    const bool locked = g_links_up > 0 && g_link.up && !RootCatch().c.active && !g_link.awaiting_sync;

    if (locked || NowMs() - g_preload.left_at > 20000) {
        g_preload.shown = true;
        std::fprintf(stderr, "netplay: preload: this window shows its place (%s) [t %lld]\n", locked ? "linked, in lockstep" : "no link in 20 s",
                     LogMs());
        return false;
    }
    return true;
}

// coop-splitcard: the alike start's digest: the state's (NetplayStateDigest: the save, rand, the place) and the carried parts' (members...)
std::uint64_t StillDigest() {
    const std::uint32_t carried = CarriedHash(nullptr);

    return NetplayStateDigest() ^ ((std::uint64_t) carried << 32 | carried);
}

// The host (Listen, under its card too): a window's ask while its checkpoint's place still loads. True while it sends.
bool PreloadHostAnswers(PeerIx px) {
    const NetplayHello &peer = LinkPeer(px).peer_hello;

    if (!g_link.player.host() || !LinkPeer(px).peer_hello_got || peer.start_mode != kJoinBeside || !(RootCatch().so.due && !RootCatch().so.on) ||
        RootCatch().so.checkpoint.empty() || RootCatch().so.replay) {
        return false;
    }
    // (sending to another seat's window: this one waits its turn, never taking the first's pieces away from it)
    if (g_preload.sending) {
        return true;
    }
    if (g_preload.done_session == peer.session) {
        return false;
    }
    if (RootCatch().so.checkpoint.size() > (std::size_t) kChunks * kChunkBytes) {
        g_preload.done_session = peer.session;
        std::fprintf(stderr, "netplay: preload: the checkpoint is %zu bytes, past the pieces' %d: the window links at this copy's tick 0 as before\n",
                     RootCatch().so.checkpoint.size(), kChunks * kChunkBytes);
        return false;
    }
    g_preload.out = RootCatch().so.checkpoint;
    // coop-splitcard (the alike start): with this copy's carried parts (what a resync carries beside the save: the players' members as its
    // load set them, the fishing records...), put on the window as it stands still, so the two are alike there. DC_NETPLAY_MUTATE=still_uncarried (twin).
    if (!NetplayMutated("still_uncarried")) {
        CarriedTake(g_preload.out);
    }
    g_preload.sending = true;
    g_preload.to_session = peer.session;
    g_preload.began = std::chrono::steady_clock::now();
    std::memset(g_preload.held, 0, sizeof g_preload.held);
    g_link.hello_due = {}; // (its answer, kJoinPreloads, on the next pass)
    std::fprintf(stderr, "netplay: preload: the window that starts with this copy (session %08x) takes its checkpoint now, %zu bytes, while this "
                         "copy's place loads (mode %d map %d) [t %lld]\n",
                 (unsigned) peer.session, g_preload.out.size(), (int) mode, (int) MapNo, LogMs());
    return true;
}

// The host, every pass while it listens: the pieces go until the window holds them all, or this copy's tick 0 comes.
void PreloadHostTick(PeerIx px) {
    COOP_LOCAL_FN(own) static PieceSender   pieces; // (large: not on the stack)
    COOP_LOCAL_FN(own) static std::uint32_t for_session = 0;

    if (!g_preload.sending || !g_link.player.host()) {
        return;
    }
    if (for_session != g_preload.to_session) {
        for_session = g_preload.to_session;
        pieces = PieceSender{};
    }
    const std::uint32_t count = (std::uint32_t) ((g_preload.out.size() + kChunkBytes - 1) / kChunkBytes);
    std::uint32_t       held = 0;

    for (std::uint32_t i = 0; i < count; i++) {
        held += (g_preload.held[i / 32] >> (i % 32)) & 1u;
    }
    if (held >= count || RootCatch().so.on || g_link.up) {
        g_preload.sending = false;
        g_preload.done_session = g_preload.to_session;
        std::fprintf(stderr, "netplay: preload: %s: %u of %u pieces held, %u sent (%u again) in %lld ms [t %lld]\n",
                     held >= count ? "the window holds the checkpoint" : "this copy's tick 0 came first (the join goes as before)", held, count,
                     pieces.sends, pieces.again,
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_preload.began).count(), LogMs());
        g_preload.out.clear();
        // coop-p2tick: the window links at this copy's tick 0 and its join's state set waits for its preparation (the arenas'
        // write watch reset and zero test, 60-70 ms on threads of their own after the load): made now, under the card, it is
        // done before tick 0 (a write after the watch's reset, the rest of the load's among them, is named at the take, so the
        // set is the same bytes).
        if (held >= count) {
            SnapshotTakePrepare();
            std::fprintf(stderr, "catchup: the state set's preparation starts under the card: the window holding this checkpoint links at tick 0 [t %lld]\n",
                         LogMs());
        }
        return;
    }
    SendPieces(px, pieces, g_preload.out, g_preload.held, kPreloadBlobTick, kLoadPieceMagic);
}

// The window: a piece of the host's checkpoint (its Receive, before the link's own filter).
void PreloadPiece(const CatchRef &cx, PeerIx px, const Chunk &chunk) {
    // (coop-splitcard: every window past player 2 too, PreloadStarTick; DC_NETPLAY_MUTATE=preload_star_off (twin): player 2's alone, as before)
    if (g_link.player.host() || (g_link.player != coop::PlayerNum{2} && NetplayMutated("preload_star_off")) || g_preload.left || g_link.up || g_links_up > 0 || mode != GAME_MODE_TITLE || chunk.session != LinkPeer(px).peer_hello.session ||
        LinkPeer(px).peer_hello.start_mode != kJoinPreloads || !PieceFits(chunk, "a piece of the host's checkpoint")) {
        return;
    }
    if (g_preload.from_session != chunk.session || g_preload.in.size() != chunk.total || g_preload.in_count != chunk.count) {
        g_preload.from_session = chunk.session;
        g_preload.in.assign(chunk.total, 0);
        g_preload.in_count = chunk.count;
        g_preload.in_got = 0;
        std::memset(g_preload.in_held, 0, sizeof g_preload.in_held);
        std::fprintf(stderr, "netplay: preload: the host's checkpoint comes before the link: %u bytes in %u pieces [t %lld]\n", chunk.total,
                     (unsigned) chunk.count, LogMs());
    }
    const std::uint32_t bit = 1u << (chunk.index % 32);

    if ((g_preload.in_held[chunk.index / 32] & bit) == 0) {
        const std::size_t from = (std::size_t) chunk.index * kChunkBytes;
        const std::size_t size = std::min<std::size_t>(kChunkBytes, chunk.total - from);

        std::memcpy(g_preload.in.data() + from, chunk.data, size);
        g_preload.in_held[chunk.index / 32] |= bit;
        g_preload.in_got++;
    }

    Ack ack{};

    ack.magic = kLoadAckMagic;
    ack.player = (std::uint32_t) g_link.player.n();
    ack.session = g_link.session;
    ack.tick = kPreloadBlobTick;
    std::memcpy(ack.held, g_preload.in_held, sizeof ack.held);
    LinkSend(px, &ack, sizeof ack);

    if (g_preload.in_got == g_preload.in_count && StateReads(g_preload.in)) {
        g_preload.left = true;
        g_preload.left_at = NowMs();
        g_link.resync_state = g_preload.in; // (taken as its title ends: NetplayModeEnded, as a catch-up's checkpoint is)
        LeaveForState(cx, g_preload.in, "preload: the window leaves its title for the host's place by its checkpoint, under the host's card", "PreloadPiece", coop::TakeWhy::Preload);
        std::fprintf(stderr, "netplay: preload: this window leaves for the checkpoint's map %lld before the link; black till the link lands [t %lld]\n",
                     (long long) g_link.resync_target, LogMs());
    }
}
} // namespace netplay_internal
namespace {

// The host: the window's acknowledgement of the checkpoint's pieces.
struct PreloadStar; // coop-splitcard (below)
void PreloadStarAck(PeerIx px, const Ack &ack);
} // namespace
namespace netplay_internal {

void PreloadAck(PeerIx px, const Ack &ack) {
    PreloadStarAck(px, ack); // coop-splitcard: a window past player 2's (its peer's scope)
    if (!g_link.player.host() || !g_preload.sending || ack.session != g_preload.to_session || ack.tick != kPreloadBlobTick) {
        return;
    }
    for (int i = 0; i < kChunks / 32; i++) {
        g_preload.held[i] |= ack.held[i];
    }
}
} // namespace netplay_internal
namespace {

// coop-splitcard (the alike start, three panes and more): player 2's window took the host's checkpoint under his card (the preload), and every
// other window of the split screen (players 3-6, star peers) joined by a state set after player 2's catch-up, the card held past the host's load
// for it (741 ms). Each window past player 2 now takes the same checkpoint the same way, all at once, its own pieces to its own peer, so each
// stands still at its load's end alike and the host links them all at its tick 0 (BeginStar's alike start).
struct PreloadStar {
    bool                                  sending = false;
    std::uint32_t                         to_session = 0;
    std::uint32_t                         done_session = 0;
    std::uint32_t                         held[kChunks / 32] = {};
    std::chrono::steady_clock::time_point began{};
    std::chrono::steady_clock::time_point hello_at{};
    PieceSender                           pieces;
};
PreloadStar                g_preload_star[kNetSocketPeers];
COOP_LOCAL(g_preload_star, "the join's machinery: the host's preload sends to each joiner");

void PreloadStarAck(PeerIx px, const Ack &ack) {
    const int k = px.k();

    if (!g_link.player.host() || k <= 0 || k >= kNetSocketPeers || !g_preload_star[k].sending || ack.session != g_preload_star[k].to_session ||
        ack.tick != kPreloadBlobTick) {
        return;
    }
    for (int i = 0; i < kChunks / 32; i++) {
        g_preload_star[k].held[i] |= ack.held[i];
    }
}
} // namespace
namespace netplay_internal {

// The host, every pass while it listens: a window past player 2 at its title asking for the checkpoint gets it, as player 2's does.
void PreloadStarTick() {
    if (!g_link.player.host() || g_link.up || g_links_up > 0 || NetplayMutated("preload_star_off")) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();

    for (int k = 1; k < kNetSocketPeers; k++) {
        PreloadStar &ps = g_preload_star[k];

        if (g_link.peers[k].player.none()) { // (peer 0 is player 2's: PreloadHostTick)
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);
        const NetplayHello &peer = LinkPeer(px).peer_hello;

        if (!ps.sending) {
            if (peer.start_mode != kJoinBeside || peer.session == 0 || peer.session == ps.done_session || !RootCatch().so.due || RootCatch().so.on || RootCatch().so.replay ||
                RootCatch().so.checkpoint.empty()) {
                continue;
            }
            if (g_preload_star_out.empty()) {
                g_preload_star_out = RootCatch().so.checkpoint;
                if (!NetplayMutated("still_uncarried")) {
                    CarriedTake(g_preload_star_out);
                }
            }
            if (g_preload_star_out.size() > (std::size_t) kChunks * kChunkBytes) {
                ps.done_session = peer.session;
                continue;
            }
            ps = PreloadStar{};
            ps.sending = true;
            ps.to_session = peer.session;
            ps.began = now;
            std::fprintf(stderr, "netplay: preload: player %d's window (session %08x) takes this copy's checkpoint now too, %zu bytes, while this copy's "
                                 "place loads [t %lld]\n",
                         g_link.peers[k].player.n(), (unsigned) peer.session, g_preload_star_out.size(), LogMs());
        }
        const std::uint32_t count = (std::uint32_t) ((g_preload_star_out.size() + kChunkBytes - 1) / kChunkBytes);
        std::uint32_t       held = 0;

        for (std::uint32_t i = 0; i < count; i++) {
            held += (ps.held[i / 32] >> (i % 32)) & 1u;
        }
        if (held >= count || RootCatch().so.on) {
            std::fprintf(stderr, "netplay: preload: %s (player %d): %u of %u pieces held, %u sent in %lld ms [t %lld]\n",
                         held >= count ? "the window holds the checkpoint" : "this copy's tick 0 came first (the join goes as before)", g_link.peers[k].player.n(),
                         held, count, ps.pieces.sends, (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - ps.began).count(), LogMs());
            ps.sending = false;
            ps.done_session = ps.to_session;
            continue;
        }
        if (now - ps.hello_at >= std::chrono::milliseconds(50)) { // (its word: take my pieces, kJoinPreloads, as player 2's Hellos say it)
            NetplayHello hello = HelloMake(RootCatch(), px, false);

            hello.start_mode = kJoinPreloads;
            LinkSend(px, &hello, sizeof hello);
            ps.hello_at = now;
        }
        SendPieces(px, ps.pieces, g_preload_star_out, ps.held, kPreloadBlobTick, kLoadPieceMagic);
    }
}
} // namespace netplay_internal
namespace {

// candfix1112 (Jep 11-12: "Local mode can't late join; player 1 and player 2 always load in at the same time and the same
// way, so they always land next to each other"): a copy player 1's own copy started on this PC (Local's player 2, a lobby's
// handed window or Multi seat: NetplayLocalSpawn gives each DC_NETPLAY_LOCAL_CLAIM, player 1's controller) is not a player
// joining a game already running. It starts with him, from his save, and links by his state beside him, as before
// coop-joinload: it never asks to load in, though it waits at its title. Every such window alike (one per seat).
bool JoinLoadStartsWithHost() {
    static const bool spawned = TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0;

    return spawned;
}
// coop-parkedjoin test hook (DC_COOP_TEST_EVENT_HOLD_SAID=1 on the host): each time a state set due begins to wait for a room event of one
// player's own to close (SnapshotQuietTick), every copy of the group says so on one tick (a test command, b 0xC5), so the reader's script
// closes it then.
bool g_test_event_hold = false;
COOP_LOCAL(g_test_event_hold, "a test's hook (the host's)");
} // namespace
void NetplayTestEventHold(bool held) {
    static const bool on = TestEnvOn("DC_COOP_TEST_EVENT_HOLD_SAID");
    COOP_LOCAL_FN(test) static bool was = false;

    if (!on || !g_link.player.host()) {
        return;
    }
    g_test_event_hold = g_test_event_hold || (held && !was);
    was = held;
}
namespace netplay_internal {

// The joiner's Hello word (HelloMake): asking from its title, loaded in, or nothing.
std::uint8_t JoinLoadHelloWord(const CatchRef &cx, PeerIx px) {
    if (g_link.player.host()) {
        return g_joinload.sending ? kJoinLoads : g_preload.sending ? kJoinPreloads : 0; // (coop-p2boot: the preload's)
    }
    if (g_joinload.loaded) {
        // coop-midjoin: a joiner past player 2 says it has loaded in once its town plays (its load done, a walking tick): the host's star join,
        // its checkpoint and blobs, comes after it, never into its town's load (the earlier fold's lost blob 1)
        if (g_link.player.joiner() && g_link.player != FirstJoinerSeat() && (g_joinload.jump_due || mode == GAME_MODE_TITLE || !SnapshotQuietTick(cx, px, true))) {
            return 0;
        }
        return kJoinLoaded;
    }
    if (g_preload.still) {
        return kJoinStill; // coop-splitcard
    }
    if (JoinLoadStartsWithHost()) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said && g_links_up == 0 && mode == GAME_MODE_TITLE) {
            said = true;
            std::fprintf(stderr, "joinload: this copy is player 1's window on this PC (started with him): it links by his state beside him, no load-in\n");
        }
        // coop-p2boot: at its title before any link, it asks for his checkpoint (Preload*): his place loaded under his card.
        return g_links_up == 0 && mode == GAME_MODE_TITLE && !g_preload.left ? kJoinBeside : 0;
    }
    // coop-seat3 (Jep, 11-23: the cross-PC 3+3's floor runs, PC-02's main copy given seat 3 because a controller on the host's PC took seat 2
    // first, never linked): a copy the host's lobby seated past seat 2 as it started is one of the starting group, not a join into a game
    // under way. Its Hello asked a load all the same (kJoinAsks), and the host, linked by then with its seat-2 player, sent it a fresh load
    // (JoinLoadHostAnswers' star branch) that this copy's JoinLoadPiece drops (a load is player 2's alone): it waited for good. It asks
    // nothing now, so the host takes it as it takes the panes' copies of that PC: by its star join, a catch-up beside the lockstep.
    // DC_NETPLAY_MUTATE=lobby_seat_asks_load (twin): it asks a load, as before.
    if (g_link.player.has() && StarJoinerAllowed(g_link.player.get()) && g_links_up == 0 && mode == GAME_MODE_TITLE && coop::lobby::JoinedAtStart() && !NetplayMutated("lobby_seat_asks_load")) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "joinload: this copy has seat %d from the host's lobby start: it joins by the star join's catch-up, no load-in\n", g_link.player.n());
        }
        return 0;
    }
    return g_links_up == 0 && mode == GAME_MODE_TITLE ? kJoinAsks : 0;
}
} // namespace netplay_internal
namespace {

// coop-six wave 4 (4f, T10 moved here; six-players.md section 9): a joiner past player 2 joins a RUNNING group by a catch-up served
// beside the group's lockstep, which never waits for it. The catch-up's state (Catch, Snap, Solo) is the joiner's own, swapped into
// the globals only around the code that serves it (CatchScope): the lockstep's own stays inactive everywhere else, so the host plays
// on with its group as before. From the join's first tick the host records its group's agreed pads (both lanes: players 1 and 2) beside
// a place checkpoint; the joiner lands there, takes the host's live state set (the snapshot, at a quiet frame), and replays the pads
// from its tick. Once it is within kJoinGapTicks the host names J ahead (its delay and 2 ticks on, so every copy of the group hears the
// copy set before it plays J) and the joiner's latest first own tick (J + kStarJoinLatest: at rest by agreement till then on every copy); the
// last blob carries the pads to J. One join at a time per group: the others wait in T10's queue (StarQueue), each taken as the last
// closes. DC_NETPLAY_MUTATE=star_join_waits (twin): the joiner waits, as before.
// coop-joinresend (12-03, a 10% loss link: a piece of the last pads lost, the group stood still for good): a joiner's first own tick was named
// with J, 60 ticks on, before its copy was known to be in; past it the group waited for pads of a copy that could not start. Now the group waits for
// no pad of a copy it has not heard play: once its pads come (first lockstep ticks, at rest still), the copy that serves the join says they count from
// the next tick on (MembersLiveCommand). The latest tick is the ring's (kRing frames, the longest input delay to spare: past it the joiner would lack
// the group's pads): some 8 s (coop-neverwait; at 1.5 s a slow PC was given up twice and then waited for). DC_NETPLAY_MUTATE=star_join_second (twin): the 60 ticks named beforehand.
constexpr int kStarJoinSlack = 60;

std::int64_t PadsNewest(coop::PlayerNum player) {
    std::int64_t newest = -1;

    for (int i = 0; i < kRing; i++) {
        newest = std::max(newest, PadSlot(player, (std::int64_t) i).frame);
    }
    return newest;
}

// The first own frame heard of a joiner in the lockstep (the first of the run up to its newest), -1 none or its pads still come late for this copy.
std::int64_t StarJoinHeardFrom(coop::PlayerNum player, std::int64_t join, std::int64_t tick, bool late_too) {
    std::int64_t newest = PadsNewest(player);

    if (newest < join || (newest + 1 < tick && !late_too)) { // (a tick late costs the group that tick once)
        return -1;
    }
    while (newest > join && PadSlot(player, newest - 1).frame == newest - 1) {
        newest--;
    }
    return newest;
}

// Heard playing: its own pads count from the next tick on, on every copy (the command; the first tick heard, else -1). Till then at rest, waited for by nobody.
// (its pads always some ticks late: taken so once they come no nearer for 40 ticks, the group late once by as much, 0.2 s at most. coop-neverwait: one that started late
// comes nearer all the time, and was waited for as it caught up. DC_NETPLAY_MUTATE=join_taken_behind (twin): taken 40 ticks after its first pad.)
std::int64_t JoinHeard(coop::PlayerNum joiner, std::int64_t join, std::int64_t tick, JoinLate &late) {
    const std::int64_t first = StarJoinHeardFrom(joiner, join, tick, late.at >= 0 && tick - late.at > 40 && (tick - PadsNewest(joiner) <= 12 || NetplayMutated("join_taken_behind")));

    if (first >= 0) {
        MembersCommandQueue(MembersLiveCommand(joiner, first));
    } else if (StarJoinHeardFrom(joiner, join, tick, true) >= 0) {
        const std::int64_t behind = tick - PadsNewest(joiner);

        if (late.at < 0 || (behind + 4 <= late.behind && !NetplayMutated("join_taken_behind"))) {
            late = JoinLate{tick, behind};
        }
    }
    return first;
}

// The input delay a joiner starts with: its pads' way here and the group's way there (a piece's acknowledgement says both), so they are in time on a
// slow link too; it comes down by itself (AdaptDelay). In the join's scope.
int StarJoinDelay(const CatchRef &cx) {
    const double ms = cx.c.out_pieces.pacer.ack_ms;

    return ms <= 0.0 ? 0 : std::clamp((int) std::ceil(ms * dc::platform::ConfigGet().tick_rate / 1000.0) - 1, 0, 30);
}

// coop-onesender: the same at the J of two players of whom one was alone there: the joiner at rest from J on both copies, till the one that was there
// first hears it play. It waited for the joiner's first pads (0.3 to 1.0 s on a bad link).
struct LoneJoin {
    coop::MaybePlayer joiner;
    std::int64_t      join = -1;
    JoinLate          late;
};
LoneJoin g_lone_join;
bool     g_lone_rests = false; // (the joiner's own copy)
COOP_LOCAL(g_lone_rests, "this copy's link: its own join (transport)");
COOP_LOCAL(g_lone_join, "this copy's link: the joiner it hears for (transport)");

} // namespace
namespace netplay_internal {

// This join is given up: its joiner is told, in its link.
void JoinGaveUpSay(PeerIx px) {
    Busy       leave{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, kLeaveGaveUp};

    CtlSend(px, &leave, sizeof leave); // (coop-v04-answered: answered, not said 3 times: a burst lost whole left him in the join)
}
} // namespace netplay_internal
namespace {

void LoneJoinServe(PeerIx px) {
    if (g_lone_join.joiner.none()) {
        return;
    }
    const coop::PlayerNum joiner = g_lone_join.joiner.get();

    if ((MembersNow() & CopyBit(joiner)) == 0 || g_link.tick < g_lone_join.join || g_link.tick >= g_link.live_from[joiner.slot()]) { // (out again, another link's, or live)
        g_lone_join = LoneJoin{};
        return;
    }
    if (LoneRestTestTicks() > 0 && g_link.tick < g_lone_join.join + LoneRestTestTicks()) {
        return; // (tests: DC_NETPLAY_TEST_LONE_REST)
    }
    const std::int64_t first = JoinHeard(joiner, g_lone_join.join, g_link.tick, g_lone_join.late);

    if (first >= 0) {
        std::fprintf(stderr, "netplay: one sender: %02x is heard playing from tick %lld [link tick %lld]\n", (unsigned) CopyBit(joiner), (long long) first, (long long) g_link.tick);
        g_lone_join = LoneJoin{};
    } else if (g_link.tick >= g_link.live_from[joiner.slot()] - 4 && JoinRoomOver(joiner) && !NetplayMutated("lone_waits_late")) {
        // (a joiner that never started: told so, it comes again; the player there first plays on alone, no tick of it waited for)
        JoinGaveUpSay(px);
        std::fprintf(stderr, "netplay: one sender: %02x never started: its join is given up [link tick %lld]\n", (unsigned) CopyBit(joiner), (long long) g_link.tick);
        g_lone_join = LoneJoin{};
        CloseGroupOver(RootCatch(), px, "the other copy never started", true); // (its session forgotten: its next link is taken)
    }
}

bool StarJoinServing(int from) {
    return from >= 0 && from < kNetSocketPeers && g_sjs[from].on; // (peer 0: player 2 back in its group's zone, 4g)
}

// coop-six wave 4 (4g, the rejoin): the host: player p left its group by a split (4e), is apart from it, and its copy says it is back in the
// group's zone and ready (CoopWorldsStarBackReady: its presence). Its Hello is then a join into the running lockstep, peer 0 (player 2) too.
bool StarBack(const CatchRef &cx, PeerIx px, int p) {
    return g_link.player.host() && g_link.up && p >= 2 && p <= coop::kMaxPlayers && (g_link.star_left & CopyBit(coop::PlayerFromWire(p))) != 0 && CoopWorldsStarBackReady(p) &&
           !NetplayMutated("star_rejoin_off");
}

// coop-netrejoin (12-08 netfail audit, R2): the host: peer 0's player (the link's own) was dropped from the running lockstep (its check-in
// found it gone, StarDrop) and no other joiner took peer 0, as when every joiner went in one outage of the host's: out of the lockstep, apart
// by no split and in no host-less group. Its Hellos are then a join as any other dropped player's on peer 1-5: by snapshot. Refused (peer 0
// joins only when back in its group's zone), it stayed apart for good. DC_NETPLAY_MUTATE=dropped_peer0_waits (twin): refused, as before.
bool StarPeerZeroDropped() {
    const coop::MaybePlayer p = g_link.peers[0].player;

    return g_link.player.host() && g_link.up && p.joiner() && !RosterNowOrNext().has(p.get()) &&
           (g_link.star_left & CopyBit(p.get())) == 0 && !RosterHostless().has(p) && !NetplayMutated("dropped_peer0_waits");
}
} // namespace
namespace netplay_internal {

bool LoneJoinRests(const CatchRef &cx) {
    const bool rests = g_lone_rests && g_link.up && !cx.c.active && g_link.tick < g_link.live_from[g_link.player.get().slot()];

    if (g_lone_rests && !rests) {
        std::fprintf(stderr, "netplay: one sender: this copy's player plays from link tick %lld\n", (long long) g_link.tick);
    }
    g_lone_rests = rests;
    return rests;
}

// DC_NETPLAY_MUTATE=join_room_short (twin): the 1.5 s it was.
int JoinRoom() {
    return NetplayMutated("join_room_short") ? 90 : kRing - 38;
}

// (by the clock too: a copy running flat out, tests', plays the room's ticks in a moment)
bool JoinRoomOver(coop::PlayerNum player) {
    return std::chrono::steady_clock::now() - g_link.joined_ms[player.slot()] >= std::chrono::milliseconds(JoinRoom() * 12);
}

bool JoinNotLevel(coop::PlayerNum player, std::int64_t tick) {
    for (std::int64_t frame = std::max<std::int64_t>(0, tick - 6); frame <= tick; frame++) {
        if (PadSlot(player, frame).frame == frame) {
            return false;
        }
    }
    return true;
}

int JoinFirstDelay(const CatchRef &cx) {
    return StarJoinDelay(cx);
}

void LoneJoinLive(coop::PlayerNum joiner, std::int64_t join, bool sends) {
    g_link.live_from[joiner.slot()] = join + JoinRoom();
    g_link.joined_ms[joiner.slot()] = std::chrono::steady_clock::now();
    if (sends) {
        for (Slot &slot : g_link.relayed[joiner.slot()]) { // (frames of a group before this one are none of this one's)
            slot.frame = -1;
        }
        g_lone_join = LoneJoin{joiner, join, JoinLate{}};
    }
    g_lone_rests = !sends;
    if (!sends && g_link.adaptive) { // (its first pads in time on a slow link: no tick of them counts before it is heard, so its delay is its own)
        g_link.delay = std::max(g_link.delay, g_link.join_delay);
    }
    std::fprintf(stderr, "netplay: one sender: %02x is at rest from J %lld till it is heard playing, tick %lld at the latest\n", (unsigned) CopyBit(joiner), (long long) join,
                 (long long) g_link.live_from[joiner.slot()]);
}

void PeerLinkFresh(PeerIx px) {
    for (Slot &slot : LinkPeer(px).remote) {
        slot.frame = -1;
    }
    LinkPeer(px).peer_ticking = false;
    LinkPeer(px).peer_send_got = false;
    LinkPeer(px).sent_ms = LinkPeer(px).slow_ms = 0; // coop-delayrise
    LinkPeer(px).link_heard = false;
    LinkPeer(px).last_peer_session = LinkPeer(px).peer_hello.session;
    LinkPeer(px).peer_busy_at = {};
    LinkPeer(px).word_at = std::chrono::steady_clock::now();
    LinkPeer(px).peer_left = LinkPeer(px).peer_left_done = LinkPeer(px).peer_gave_up = LinkPeer(px).peer_ended = LinkPeer(px).peer_ending = false;
    LinkPeer(px).peer_apart_at = -1;
    LinkPeer(px).apart_heard = false;
}

bool StarJoinAny() {
    for (const StarJoin &sj : g_sjs) {
        if (sj.on || sj.want) {
            return true;
        }
    }
    return false;
}

// The Hello handler's: a joiner past player 2 (peer from) whose Hello came while this host's game runs. True when its join is taken
// (begun at this tick's end), false to queue it (one already served, or the twin).
bool StarJoinWant(const CatchRef &cx, PeerIx px, int from) {
    if (!g_link.player.host() || !g_link.up || from < 0 || from >= kNetSocketPeers) {
        return false;
    }
    const int  p = g_link.peers[from].player.n();
    const bool back = StarBack(cx, px, p);

    if (from == 0 && !back && !StarPeerZeroDropped()) {
        return false; // (peer 0: the link's own player 2, a join only when it comes back to its group, or once dropped)
    }
    // (a player a split took out of the group (4e) joins again only as one coming back (in the group's zone, ready): its Hellos apart were
    // taken as a new join at once, the catch-up begun while it played inside a building, never taken there, the join hung for good.
    // DC_NETPLAY_MUTATE=star_left_joins (twin): as before. A new game of that player's: ApartWatch takes the old one out first, coop-missedstop)
    if ((g_link.star_left & CopyBit(coop::PlayerFromWire(p))) != 0 && !back && !NetplayMutated("star_left_joins")) {
        return false;
    }

    if (StarJoinServing(from) || g_sjs[from].want) {
        return true;
    }
    // coop-joinstagger test hook (DC_NETPLAY_TEST_STAR_JOIN_AFTER="N+K"): a player past N joins only K link ticks after players 3 to N all
    // play in the lockstep (queued until then, as any join the host cannot take yet), so its join's replay has them moving (sixsplit's
    // star_lanes_two twin): on a loaded PC the panes' joins came in any order, often on one tick, and the twin's case did not happen.
    if (static const char *after = TestEnv("DC_NETPLAY_TEST_STAR_JOIN_AFTER"); after != nullptr && p > std::atoi(after)) {
        COOP_LOCAL_FN(test) static std::int64_t in_from = -1;
        bool                all_in = true;

        for (int q = 3; q <= std::atoi(after); q++) {
            all_in = all_in && ((MembersNow() | g_link.hostless) & CopyBit(coop::PlayerFromWire(q))) != 0; // (coop-joinreroute: or in the host-less group he relays)
        }
        in_from = !all_in ? -1 : in_from >= 0 ? in_from : g_link.tick;
        COOP_LOCAL_FN(log) static int said = 0;

        if (!all_in || g_link.tick < in_from + (std::strchr(after, '+') != nullptr ? std::atoll(std::strchr(after, '+') + 1) : 0)) {
            if ((said & (1 << p)) == 0) {
                said |= 1 << p;
                std::fprintf(stderr, "netplay: test: player %d's star join held (DC_NETPLAY_TEST_STAR_JOIN_AFTER %s) at link tick %lld\n", p, after, (long long) g_link.tick);
            }
            return false;
        }
    }
    if (g_joinload.sending && g_joinload.to_peer == from) {
        return true; // (its load still going: its link after)
    }
    // coop-midjoin: a joiner this host loaded in links by the star join once it says it has (its town playing), not as the last piece goes
    if (g_joinload.star_wait != 0 && g_link.peers[from].peer_hello.session == g_joinload.star_wait) {
        if (g_link.peers[from].peer_hello.start_mode != kJoinLoaded) {
            return false;
        }
        g_joinload.star_wait = 0;
        std::fprintf(stderr, "netplay: star: player %d has loaded in: its star join goes on [link tick %lld]\n", p, (long long) g_link.tick);
    }
    if (!(StarJoinerAllowed(coop::PlayerFromWire(p)) || back) || RosterNowOrNext().has(coop::PlayerFromWire(p)) || cx.c.active || g_link.resync_tick >= 0 || !NetplayCatchupSetting() || !SnapshotJoinHere() || NetplayMutated("star_join_waits")) {
        // (coop-joinreroute: which of these holds a join back, said once each time it changes)
        COOP_LOCAL_FN(log) static int said[coop::kMaxPlayers + 1] = {};
        const int  why = (!(StarJoinerAllowed(coop::PlayerFromWire(p)) || back) ? 1 : 0) | (RosterNowOrNext().has(coop::PlayerFromWire(p)) ? 2 : 0) | (cx.c.active ? 4 : 0) |
                        (g_link.resync_tick >= 0 ? 8 : 0) | (!NetplayCatchupSetting() ? 16 : 0) | (!SnapshotJoinHere() ? 32 : 0);

        if (p >= 1 && p <= coop::kMaxPlayers && said[p] != why + 1) {
            said[p] = why + 1;
            std::fprintf(stderr, "netplay: star: player %d's join not taken now (not allowed %d, in the set %d, a catch-up here %d, a resync %d, catch-up off %d, "
                                 "no snapshot here %d) [link tick %lld]\n", p, why & 1, (why >> 1) & 1, (why >> 2) & 1, (why >> 3) & 1, (why >> 4) & 1,
                         (why >> 5) & 1, (long long) g_link.tick);
        }
        return false;
    }
    g_sjs[from].want = true;
    g_sjs[from].back = back;
    return true;
}

// coop-lesson3: peers a and b trade places (another joiner takes peer 0, the link's own: a pairing, a drop, a meeting, a lone pair's partner back),
// and everything this copy keeps by a peer's number goes with its copy. The one place that does it (sixlint's peer_trade): there were four, one took
// the joins along, one the last Hellos, none the rest, so a word, a load, a turn in the queue or a join was then read as the other copy's.
// A new table by peer, or a peer's number kept past its call (sixlint's peer_table, peer_kept), is moved here and marked in PeersTradeTest; one that
// can name a player keeps the player instead. DC_NETPLAY_MUTATE=trade_tables_left (twin): the peers and their addresses alone.
void PeersTradePlaces(int a, int b) {
    std::swap(g_link.peers[a], g_link.peers[b]);
    PieceSends().Trade(a, b, !NetplayMutated("trade_tables_left"));
    if (NetplayMutated("trade_tables_left")) {
        return;
    }
    const auto now = [&](int k) { return k == a ? b : k == b ? a : k; };

    std::swap(g_link.partner_heard[a], g_link.partner_heard[b]);
    std::swap(g_sjs[a], g_sjs[b]);
    for (const int at : {a, b}) {
        if (g_sjs[at].on) {
            g_sjs[at].peer = at;
        }
    }
    std::swap(g_preload_star[a], g_preload_star[b]);
    // (g_resync_pieces stays: when each piece goes again, no more; what a copy holds is its peer's own row, and each resync begins it anew)
    if (g_joinload.sending) {
        g_joinload.to_peer = now(g_joinload.to_peer);
        g_joinload.star = g_joinload.star || g_joinload.to_peer > 0;
    }
    for (int &k : g_star_queue) {
        k = now(k);
    }
    g_rx_from_peer = now(g_rx_from_peer);
    {
        std::lock_guard<std::mutex> hold(g_rx.lock);

        for (RxItem &item : g_rx.queue) {
            item.peer = now(item.peer);
        }
        g_rx.peer = PeerIx::Of(now(g_rx.peer.k()));
    }
    const std::uint32_t hello = g_reader_hello[a].load(); // (the reader's own word of each: a Hello it reads meanwhile is said again within half a second)

    g_reader_hello[a] = g_reader_hello[b].load();
    g_reader_hello[b] = hello;
    CtlPeersTraded(a, b);
    CoopWorldsPeersTraded();
}

// DC_NETPLAY_TEST_PEERS_TRADE=1 (the host, once, before any link): every table kept by peer marked at peer 1, peers 1 and 3 trade places, and each mark is
// looked for at peer 3; one line says which stayed behind.
void PeersTradeTest() {
    static const bool on = TestEnvOn("DC_NETPLAY_TEST_PEERS_TRADE");
    COOP_LOCAL_FN(test) static bool done = false;
    constexpr int a = 1, b = 3;

    if (!on || done || !g_link.player.host() || g_link.up || g_links_up > 0) {
        return;
    }
    done = true;
    const auto mark = std::chrono::steady_clock::time_point{} + std::chrono::seconds(7);

    g_link.partner_heard[a] = mark;
    g_sjs[a].on = true;
    g_sjs[a].peer = a;
    g_preload_star[a].to_session = 7;
    g_joinload.sending = g_joinload.star = true;
    g_joinload.to_peer = a;
    g_star_queue = {a};
    g_reader_hello[a] = 7;
    {
        std::lock_guard<std::mutex> hold(g_rx.lock);

        g_rx.queue.push_back(RxItem{});
        g_rx.queue.back().peer = a;
        g_rx.peer = PeerIx::Of(a);
    }
    g_ctl_ready.push_back(CtlReady{a, std::vector<unsigned char>(12, 0)});
    PieceSends().Push(std::vector<Chunk>(1), a); // (waiting or in hand: nobody is at peer 1 yet, so it reaches no one)
    PeersTradePlaces(a, b);

    std::string left;
    const auto  look = [&](bool moved, const char *what) { left += moved ? "" : std::string(left.empty() ? "" : ", ") + what; };

    look(g_link.partner_heard[b] == mark, "the last Hellos");
    look(g_sjs[b].on && g_sjs[b].peer == b, "the joins");
    look(g_preload_star[b].to_session == 7, "the preloads");
    look(g_joinload.to_peer == b, "the load");
    look(g_star_queue.front() == b, "the join queue");
    look(g_reader_hello[b].load() == 7, "the reader's Hellos");
    look(g_rx.queue.back().peer == b && g_rx.peer == PeerIx::Of(b), "the datagrams read");
    look(g_ctl_ready.back().peer == b, "the control words");
    look(PieceSends().LastPeer() == b, "the pieces being sent");
    std::fprintf(stderr, "netplay: test: peers %d and %d traded places: left behind: %s\n", a, b, left.empty() ? "nothing" : left.c_str());
    for (const int k : {a, b}) {
        g_link.partner_heard[k] = {};
        g_sjs[k] = StarJoin{};
        g_preload_star[k] = PreloadStar{};
        g_reader_hello[k] = 0;
    }
    g_joinload = JoinLoad{};
    g_star_queue.clear();
    {
        std::lock_guard<std::mutex> hold(g_rx.lock);

        g_rx.queue.pop_back();
        g_rx.peer = PeerIx::Zero();
    }
    g_ctl_ready.pop_back();
    PeersTradePlaces(a, b); // (the peers' own rows back)
}
} // namespace netplay_internal
namespace {

// Peer k's copy takes peer 0, the link's own.
void StarTakesPeerZero(int k, const char *whose) {
    PeersTradePlaces(0, k);
    std::fprintf(stderr, "netplay: star: player %d's copy takes peer 0, the link's own (%s goes to peer %d) [link tick %lld]\n", (int) g_link.peers[0].peer_hello.player, whose, k,
                 (long long) g_link.tick);
}

coop::MaybePlayer StarJoiner(const StarJoin &sj) {
    return coop::PlayerFromWire(sj.player);
}

void StarJoinEnd(PeerIx px, StarJoin &sj, const char *why, bool joined) {
    const int player = sj.player;
    const int at = sj.peer;

    if (const coop::MaybePlayer p = StarJoiner(sj); !joined && sj.join >= 0 && p.has()) {
        StarDrop(px, p.get(), std::max(sj.join, g_link.tick), why);
    }
    std::fprintf(stderr, "netplay: star: player %d's join %s (%s) [link tick %lld]\n", player, joined ? "is done" : "is given up", why, (long long) g_link.tick);
    g_star_join_player = 0;
    CoopWorldsJoinerLinks(player, false, joined); // coop-joinparts
    int k = at;

    // (its drop gave peer 0 to another joiner, their joins with them: its own row is where its player's join is now)
    for (int q = 0; q < kNetSocketPeers; q++) {
        k = g_sjs[q].on && g_sjs[q].player == player ? q : k;
    }
    g_sjs[k] = StarJoin{};
    // coop-netrejoin (R2): peer 0's player dropped (StarPeerZeroDropped) and this one back in the lockstep: it takes peer 0, the link's own, as a
    // joiner still here does at a drop (StarDrop). Left on the dropped player, the link's own wait held it from the next tick and closed the whole
    // link on its new session's Hellos (player 3 dropped at the host's outage, player 2 back first).
    if (joined && k > 0 && k < kNetSocketPeers && StarPeerZeroDropped()) {
        StarTakesPeerZero(k, "the dropped player's");
    }
}

} // namespace
namespace netplay_internal {

// The host, at each tick's start: a lockstep of the pair alone is served by peer 0 (Send's packets, the wait, who a drop names), so the pair's
// partner sits there whenever no star's copy plays. A drop or a silence gives peer 0 to another joiner (StarDrop), who may leave the lockstep in
// turn (into a house, or its own silence) before the partner is back: the host then sent the partner none of its ticks, waited 5 s, closed the
// link and named the other joiner gone. DC_NETPLAY_MUTATE=pair_partner_any_peer (twin): left where it was, as before.
// A partner held is silent too and may be on its way out (the host's own outage: both joiners dropped, a tick or more apart): moved then, the
// joiner just out lost peer 0 and with it the link's own Hello, and came back a second later by a meeting. It is moved once its hold ends.
void PairPartnerPeerZero(std::int64_t tick) {
    if (!g_link.player.host() || !g_link.up || StarCopies() || NetplayMutated("pair_partner_any_peer")) {
        return;
    }
    for (int k = 1; k < kNetSocketPeers; k++) { // (no star's copy plays: a joiner in the lockstep is the partner)
        if (g_link.peers[k].player.joiner() && RosterNowOrNext().has(g_link.peers[k].player) && !HostHolds(g_link.peers[k].player.get(), tick)) {
            StarTakesPeerZero(k, "the player's out of the lockstep");
            return;
        }
    }
}
} // namespace netplay_internal
namespace {

void StarJoinStart(int k) {
    StarJoin &sj = g_sjs[k];

    const bool back = sj.back;

    if (k < 0 || k >= kNetSocketPeers || !g_link.up || (k == 0 && !back && !StarPeerZeroDropped())) {
        sj.want = false;
        return;
    }
    [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

    // (a new player's own bag is in its seat before its join starts, given once whichever way it comes: with its load, else here. It wants its join till then)
    if (!back && g_link.player.host() && LinkPeer(px).player.joiner() && !SeatBagHere(LinkPeer(px).player.get().slot() + 1, JoinerProfile(px), false)) {
        return;
    }
    sj.want = false;
    const int         p = !g_link.player.host() && k == 0 ? 1 : g_link.peers[k].player.n(); // (H5: the host-less group's leader serving the host)
    const std::string refusal = NetplayHelloCompare(g_link.my_hello, LinkPeer(px).peer_hello);

    if (!refusal.empty() && coop::PlayerFromWire(p).has() && !StarRefusalSettingsOnly(px, g_link.my_hello, coop::PlayerFromWire(p).get(), refusal)) {
        StarRefuse(px, coop::PlayerFromWire(p).get(), refusal);
        return;
    }
    PeerLinkFresh(px);
    // coop-v04-steps (slice 4): its link's return: its session, and for a new player its seat and member (taken now: StarJoinPick sends it
    // once it is in the lockstep; coop-soak3seat: seat p - 1). The quit mark goes at its members command, on every copy (MembersInMember); the pane is not touched here.
    LinkReturnStar(px, p, back ? 0 : p, false, false, "StarJoinStart");

    sj.on = true;
    sj.peer = k;
    sj.player = p;
    sj.back = back;
    // (a player back in its group's zone keeps its seat, member and bag: nothing of the lobby's again)
    if (back) {
        sj.pick = -1;
    } else {
        if (!coop::lobby::JoinPickTake(sj.pick, sj.pick_name)) {
            sj.pick = -1;
        }
    }
    sj.from = g_link.tick;
    sj.began = std::chrono::steady_clock::now();
    sj.ctx = std::make_unique<CatchCtx>();
    // coop-six6 (wave 4's 4h, N8): a player 3-6 coming back into the group in a town: where its own copy has its body (its presence's stand), as
    // the group's word on one tick (every copy of the group and the join's recording), so it goes on from there and not from where the group
    // last saw it. DC_COOP_MUTATE=seat_stand_own (twin): none, as before.
    float at[3] = {}, yaw = 0.0f;
    bool  indoor = false;

    // (coop-six6 C3: on a floor too: a = the player | 16, its body there on every copy where its own copy has it)
    // coop-stayer36 (v0.3 same rules): player 2 too, in a town (its body where its own copy has it, as the seats'); it went on from where the
    // group last saw it. DC_COOP_MUTATE=stand_seats_only (twin): players 3-6 alone, as before.
    // coop-backcut (same rules): and on a floor, its stand and its cut arrival (below) alike: player 2 coming back to a group whose link went to
    // another player was stood at its walker spot with its own arrival still playing, the rest of it never shown; players 3-6 walked on.
    // DC_NETPLAY_MUTATE=star_back_past_two (twin): players 3-6 alone on a floor, as before.
    const int first_back = (mode == GAME_MODE_DUNGEON ? NetplayMutated("star_back_past_two") : coop::Mutated("stand_seats_only")) ? 3 : 2;
    bool       stands = back && p >= first_back && (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON) &&
                  CoopWorldsStarStand(p, at, &yaw, &indoor);

    // (coop-six6 C3, N8 on a floor: a player that came in by the floor's entrance apart stands, on its own copy, where the entrance ends, on
    // the lead: its walker spot beside it instead, as the together opening's seats; one that walked on from there, where it is)
    // (R3 S2b slice A: a walker of rank 3 up, player 2 as a seat too, not the pair partner: OpeningRank)
    if (float spot[4] = {}, spot_yaw = 0.0f; back && coop::OpeningRank(coop::PlayerFromWire(p)) >= 3 && mode == GAME_MODE_DUNGEON && coop::EntranceArrivalSpot(coop::PlayerFromWire(p), spot, &spot_yaw) &&
                                             !coop::Mutated("seat_floor_spot_off")) {
        const float *end = coop::ArrivalRecordEnd();

        if (!stands || std::hypot(at[0] - end[0], at[2] - end[2]) < 40.0f) {
            std::copy(spot, spot + 3, at);
            yaw = spot_yaw;
            stands = true;
            std::fprintf(stderr, "netplay: star: player %d came in by the floor's entrance: it stands at its walker spot beside the entrance's end\n", p);
        }
    }
    // coop-gatewalk (test_six6's gate-down test, red on main since coop-samewalk): a join that cuts its arrival (sj.cut below) stands or walks on
    // by its word at J, never both. The stand was queued at the join's start for it too, so the group stood it at its own copy's place then (its
    // arrival some 15 ticks short of J's record tick) and the walk went on at J from J's record tick: on the others' screens it stood still, then
    // jumped some 23 units at J. Its stand is held now and queued at J only when its word says its arrival was over by the state set (0: no
    // walk), as samewalk says: over, the stand; under way, the walk alone. DC_NETPLAY_MUTATE=star_cut_stands_too (twin): the stand at once, as before.
    // coop-six6reds (test_six6's Moon Sea take-back, red since coop-gatewalk): on a map with its own opening rules (coop::SpecialOpening: the
    // cave's stairs, the forest's niche, the temple's door, Moon Sea's pad) players 3-6 take no part in the walk-in (wave 6, Jep 11-23): one back
    // while its own arrival plays appears at its formation spot behind the lead's walk-in's end (its stand, above), as every 3-6 of that opening
    // does; it walked on its own lead's walk-in at J, its stand dropped, and ended on the lead. DC_NETPLAY_MUTATE=special_opening_walks (twin):
    // walks on there too, as before.
    const bool special = mode == GAME_MODE_DUNGEON && coop::SpecialOpening() && !NetplayMutated("special_opening_walks");
    const bool cut = back && p >= first_back && mode == GAME_MODE_DUNGEON && !special && LinkPeer(px).peer_hello.arrival_cut != 0 &&
                     !NetplayMutated("star_back_cut_stands");

    if (stands && !coop::Mutated("seat_stand_own")) {
        NetCommand stand;
        const int  facing = (int) std::lround(yaw / (2.0f * 3.14159265f) * 256.0f) & 0xFF;

        stand.kind = kCmdSeatStand;
        stand.a = (std::uint8_t) (p | (indoor ? kSeatStandIndoor : 0) | (mode == GAME_MODE_DUNGEON ? kSeatStandFloor : 0));
        stand.b = (std::uint16_t) (std::int16_t) std::lround(at[0]);
        stand.c = (std::uint32_t) (std::uint16_t) (std::int16_t) std::lround(at[2]) | (std::uint32_t) ((std::uint8_t) (std::int8_t) std::clamp<long>(std::lround(at[1]), -128, 127)) << 16 |
                  (std::uint32_t) facing << 24;
        if (cut && !NetplayMutated("star_cut_stands_too")) {
            sj.stand = stand; // (coop-gatewalk: held till J, queued there only when its arrival was over by the state set)
            sj.stand_held = true;
            std::fprintf(stderr, "netplay: star: player %d's arrival is under way: its stand at (%.0f %.0f %.0f) is held till J\n", p, at[0], at[1], at[2]);
        } else {
            NetplayQueueCommand(stand);
            std::fprintf(stderr, "netplay: star: player %d comes back standing at (%.0f %.0f %.0f), its own copy's place (the group's word)\n", p, at[0], at[1],
                         at[2]);
        }
    }
    g_star_join_player = p;
    {
        [[maybe_unused]] const CatchRef cx{sj.ctx->c, sj.ctx->s, sj.ctx->so, true}; // (the join's own catch-up)

        cx.c.active = true;
        cx.c.heard = cx.c.began = std::chrono::steady_clock::now();
        cx.s.want = true;
        Checkpoint(cx, px, mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? UserStatus->cur_floor : -1, false, true);
        if (!cx.so.due || cx.so.checkpoint.empty()) {
            std::fprintf(stderr, "netplay: star: player %d's join: no place checkpoint here (mode %d): it waits\n", p, (int) mode);
        } else {
            cx.so.on = true;
            cx.so.pads.assign((std::size_t) g_link.tick * 2, Neutral());
            cx.so.more.assign((std::size_t) g_link.tick * 4, Neutral()); // coop-six wave 4 (4g): players 3 to 6 too
        }
    }
    g_star_join_player = 0;
    if (!sj.ctx->so.on) {
        sj = StarJoin{};
        return;
    }
    // (the Hello the host links this joiner with: its state as at any link, no entrance or cut walk)
    // coop-stayer36 (v0.3 same rules): a player back in its group's zone is the arriver at a stayer's merge, as player 2 coming back to
    // the host alone is: the group was there first (its state, the source 1), the player comes in behind its own door's fade. Its copy's
    // Begin then runs the pair's arriver side: its town menu or Georama parks and opens again once landed (CoopTownMenuPark), its screen
    // held black to the lockstep (g_link.arriving), the merge's notice naming it. It said no stayer (a plain link), and the player's open
    // menu went under the group's state set. DC_NETPLAY_MUTATE=star_back_no_stayer (twin): no stayer, as before.
    g_link.star_hello = g_link.my_hello;
    g_link.star_hello.link_source = 1;
    // coop-firstlink: my_hello is as this copy said it before its link began, its first one's "never linked" kept for the whole game. A player coming
    // back read this copy as a new one: no longer apart from its link's start, so a join given up on the way (a connection that stalled) left it
    // alone for good (its presence, all the group takes it back by, goes only apart). DC_NETPLAY_MUTATE=star_back_first_link (twin): as before.
    if (back && !NetplayMutated("star_back_first_link")) {
        g_link.star_hello.first_link = 0;
    }
    // coop-seattwo: and to a new player it is a first link, whenever this copy's own link began. A link begun later (players 1 and 2 parted and met
    // again) said it was none: a third who loaded in stayed apart for good, waiting for a merge. DC_NETPLAY_MUTATE=new_joiner_link_word (twin)
    if (!back && !NetplayMutated("new_joiner_link_word")) {
        g_link.star_hello.first_link = 1;
    }
    // (Not when the player was there first, the group arriving where it stays: that merge goes by the stayer's state, the group catching up;
    // until it does, a plain link, its screen not held black: the stayer is never the one that waits. CoopWorldsStarThereFirst.)
    const bool there_first = back && CoopWorldsStarThereFirst(p);

    g_link.star_hello.link_stayer = back && !there_first && !NetplayMutated("star_back_no_stayer") ? 1 : 0;
    if (back) {
        std::fprintf(stderr, "netplay: star: player %d comes back %s\n", p,
                     there_first ? "where it was first (the group arrived): a plain link" : "where its group was first: the arriver at a stayer's merge");
    }
    g_link.star_hello.entrance_walk = 0;
    // coop-samewalk (same rules, group 6): a player 3-6 back into its group on a floor while its own arrival plays (its Hello's arrival_cut) is
    // player 2's pick join: the host names it the cut arriver (the pair's link Hello's cut_walk), so its copy says how far its own screen
    // showed (SayCaught's word, as hers), and at J every copy plays the rest of its walk from there (kCmdArrivalWalk). Its arrival over before
    // the join: the stand, as today (kCmdSeatStand). DC_NETPLAY_MUTATE=star_back_cut_stands (twin): the stand always, as before.
    sj.cut = cut;
    g_link.star_hello.cut_walk = sj.cut ? (std::uint8_t) p : 0;
    g_link.star_hello.floor_scene = LinkPeer(px).peer_hello.floor_scene; // coop-soakf7: (its own, as it said it: not the word this copy's link began with)
    if (sj.cut) {
        std::fprintf(stderr, "netplay: star: player %d comes back on the floor while its own arrival plays: it walks on from where its screen was, at J\n", p);
    }
    if (back && p >= first_back && special && LinkPeer(px).peer_hello.arrival_cut != 0) {
        std::fprintf(stderr, "netplay: star: player %d comes back on a floor with its own opening while its own arrival plays: it stands at its formation spot\n", p);
    }
    g_link.star_hello.start_mode = back ? kStarBack : g_link.my_hello.start_mode; // coop-six wave 4 (4g)
    for (int i = 0; i < 5; i++) {
        LinkSend(px, &g_link.star_hello, sizeof g_link.star_hello);
    }
    sj.ctx->c.hello_at = std::chrono::steady_clock::now();
    // coop-six wave 4 (4g): a player back in its group's zone: its characters as it played them apart, the host's commands from here (out of the
    // join's scope: every copy of the group gives them on one tick, and the join's recording has them)
    if (back) {
        CoopWorldsStarBackNow(p); // (the host-less group's leader for the host too, H3)
    }
    if (!back) {
        CoopWorldsJoinerLinks(p, true); // coop-joinparts: what it changed since its load (its bag is here)
    }
    std::fprintf(stderr, "netplay: star: player %d %s by catching up beside the lockstep (peer %d, session %08x, from tick %lld; the copies %02x play on)\n",
                 p, back ? "comes back to its group" : "joins the game under way", k, (unsigned) LinkPeer(px).peer_hello.session, (long long) g_link.tick,
                 (unsigned) MembersNow());
}

// The lockstep's tick (the host, its group's agreed pads for tick routed): into the join's recording.
void StarJoinRecordOne(StarJoin &sj, std::int64_t tick);
} // namespace
namespace netplay_internal {

void StarJoinRecord(std::int64_t tick) {
    for (StarJoin &sj : g_sjs) {
        StarJoinRecordOne(sj, tick);
    }
}
} // namespace netplay_internal
namespace {

void StarJoinRecordOne(StarJoin &sj, std::int64_t tick) {
    if (!sj.on || sj.ctx == nullptr || !sj.ctx->so.on || sj.last_sent) {
        return;
    }
    std::vector<InputPadState> &pads = sj.ctx->so.pads;

    // (tests, DC_NETPLAY_TEST_SOLO_SUMS=1: the recorded tick's checksum and parts, as the joiner's replay says its own: SoloTick)
    if (pads.size() < (std::size_t) tick * 2) {
        pads.resize((std::size_t) tick * 2, Neutral());
    }
    pads.resize((std::size_t) tick * 2);
    pads.push_back(g_link.synced[0]);
    pads.push_back(g_link.synced[1]);
    // coop-six wave 4 (4g): and players 3 to 6 (a group's player past 2 that moves through the join moves in its replay: with two lanes it stood
    // still there and the joiner parted at J). DC_NETPLAY_MUTATE=star_lanes_two (twin): two lanes, as before.
    std::vector<InputPadState> &more = sj.ctx->so.more;

    more.resize((std::size_t) tick * 4, Neutral());
    for (int lane = 2; lane < coop::kMaxPlayers; lane++) {
        more.push_back(g_link.synced[lane]);
    }
}

// The joiner's pick (its lobby seat's member, LateJoin at the join's start). coop-bodyload: in the join's own command (kCmdMembers), so every
// copy of the group, the joiner too, has it a tick before J. DC_NETPLAY_MUTATE=join_pick_late (twin), as before: the host's command (kCmdJoinPick)
// past J, after its body had loaded as a stand-in and as the next free member: three loads on neighbouring ticks of every copy. Once.
void StarJoinPick(const CatchRef &cx, PeerIx px, StarJoin &sj) {
    if (sj.pick_sent || sj.join < 0 || g_link.tick + g_link.delay <= sj.join || !NetplayMutated("join_pick_late")) {
        return;
    }
    sj.pick_sent = true;
    const int          member = sj.pick;
    const std::string &name = sj.pick_name;

    if (member < 0 || member >= 6 || NetplayMutated("star_pick_unsaid")) {
        std::fprintf(stderr, "netplay: star: player %d's join carries no pick%s\n", sj.player, NetplayMutated("star_pick_unsaid") ? " (star_pick_unsaid)" : "");
        return;
    }
    NetCommand command;

    command.kind = kCmdJoinPick;
    command.a = (std::uint8_t) sj.player;
    command.b = (std::uint16_t) member;
    NetplayQueueCommand(command);
    std::fprintf(stderr, "netplay: star: player %d's pick %d (%s) goes to every copy as the host's command [link tick %lld]\n", sj.player, member,
                 name.empty() ? "no profile" : name.c_str(), (long long) g_link.tick);
}
} // namespace
namespace netplay_internal {

// The lockstep's commands while a star join records (the host): into its recording, as a catch-up's sender keeps its own (a progress delta
// of kWhatCommandDelta on its tick), so the joiner's replay applies each on the same tick. DC_NETPLAY_MUTATE=star_commands_unrecorded (twin).
// coop-replaysums (rca-1125.md, step 1: make a join's replay observable): the host, at each of its lockstep's checksums while a star join
// records, puts its checksum and its stage parts into the join's recording (a delta on that tick); the joiner's replay compares its own sum
// of the tick with it (ReplaySumCompare) and names the first stage that differs. A replay that parts from the group shows at the tick it
// parts, not 60+ ticks after J. DC_NETPLAY_MUTATE=replay_sums_off (twin): none recorded, as before.
bool StarJoinRecording() {
    if (!g_link.player.host() || NetplayMutated("replay_sums_off")) {
        return false;
    }
    for (const StarJoin &sj : g_sjs) {
        if (sj.on && sj.ctx != nullptr && sj.ctx->so.on && !sj.last_sent) {
            return true;
        }
    }
    return false;
}

// (R1 step 3: a player's first own tick into a join's recording, [3] = 2: [1] the player, [2] the tick; no tick packet says it. Its own joiner
// takes its own at J, MembersRecorded)
static void StarJoinRecordLiveOf(StarJoin &sj, coop::PlayerNum p, std::int64_t tick) {
    Solo::Delta delta;

    sj.rec_live[p.slot()] = g_link.live_from[p.slot()];
    delta.tick = tick - 1; // (taken at the replay of the netplay tick that counted on to it)
    delta.value[0] = kWhatHostCopies;
    delta.value[1] = p.n(); // (the recording's word)
    delta.value[2] = (std::int32_t) g_link.live_from[p.slot()];
    delta.value[3] = 2;
    delta.value[4] = 0;
    sj.ctx->so.deltas.push_back(delta);
}

// coop-sixdesync (six back to Norune, 1 in 3 under load: OUT OF SYNC at 120, players 2, 5 and 6 "absent" on the copies of 2, 3 and 6): a
// player's first own tick, as it changes on the host after a join's recording began ([3] = 2, the recording's first entries' word). The
// recording began while player 1 was at rest by a lone join (his first own tick 528 at the latest); "heard playing from 60", a command of
// tick 59, came before the joiner's state set, which skips the commands it holds; the first own tick is the link's, in no state set, so
// the joiner kept 528 and dropped every one of player 1's commands from its J: the copy set's changes too (its set stayed 0d, the host's
// went to 3f). Recorded so, the joiner takes it at the state set as it takes the copy set's changes (SnapDeltasSkip: MembersRecorded).
// DC_NETPLAY_MUTATE=star_live_unrecorded (twin): only at the recording's start, as before.
static void StarJoinRecordLive(StarJoin &sj, std::int64_t tick) {
    if (NetplayMutated("star_live_unrecorded")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Players()) {
        if (sj.rec_live[p.slot()] != g_link.live_from[p.slot()]) {
            StarJoinRecordLiveOf(sj, p, tick);
            std::fprintf(stderr, "netplay: star: player %d's recording: %02x's own pads from tick %lld\n", sj.player, (unsigned) CopyBit(p),
                         (long long) g_link.live_from[p.slot()]);
        }
    }
}

// coop-replayseats: the host, each lockstep tick: a star join's recording gets the group's set whenever it differs from the last it got.
void StarJoinRecordCopies(std::int64_t tick) {
    // (R1 step 2: on whichever copy serves the join, the host-less group's leader too: g_sjs are the server's alone)
    if (NetplayMutated("replay_copies_own")) {
        return;
    }
    for (StarJoin &sj : g_sjs) {
        if (sj.on && sj.ctx != nullptr && sj.ctx->so.on && !sj.last_sent && sj.rec_copies >= 0) {
            StarJoinRecordLive(sj, tick);
        }
        if (!sj.on || sj.ctx == nullptr || !sj.ctx->so.on || sj.last_sent || (sj.rec_copies == (int) CopiesAt(tick) && sj.rec_quits == g_quit_out)) {
            continue;
        }
        Solo::Delta delta;
        // (R1 step 2: the recording's first: the whole schedule, the set in force and every change due, [3] = 1, the joiner's in place of
        // its link's own; then each change as the group plays it, [3] = 0)
        const bool first = sj.rec_copies < 0;

        sj.rec_copies = (int) CopiesAt(tick);
        sj.rec_quits = g_quit_out;
        delta.tick = tick - 1; // (taken at the replay of the netplay tick that counted on to it)
        delta.value[0] = kWhatHostCopies;
        delta.value[1] = sj.rec_copies | (MembersHowAt(tick) << 8);
        delta.value[2] = (std::int32_t) tick; // (from this tick on)
        delta.value[3] = 0;
        delta.value[4] = g_quit_out; // coop-rejointwin3: and who quit, as the group has it (the joiner's: MembersRecorded)
        if (first && !NetplayMutated("members_schedule_unrecorded")) {
            for (const auto &entry : MembersEntries()) {
                delta.value[1] = entry.second | (entry.how << 8); // (R1 11-27: its how too)
                delta.value[2] = (std::int32_t) entry.first;
                delta.value[3] = 1;
                sj.ctx->so.deltas.push_back(delta);
            }
            // (R1 step 3: and each player's first own tick still to come)
            for (const coop::PlayerNum p : coop::Players()) {
                sj.rec_live[p.slot()] = g_link.live_from[p.slot()];
                if (g_link.live_from[p.slot()] > tick) {
                    StarJoinRecordLiveOf(sj, p, tick);
                }
            }
            continue;
        }
        sj.ctx->so.deltas.push_back(delta);
        std::fprintf(stderr, "netplay: star: player %d's recording: the group's copies %02x from tick %lld\n", sj.player, (unsigned) sj.rec_copies, (long long) tick);
    }
}

void StarJoinRecordSum(std::int64_t tick, std::uint32_t sum) {
    if (!g_link.player.host() || NetplayMutated("replay_sums_off")) {
        return;
    }
    // coop-joinsums (onepath sweep 30816, test_groups' door inside player 3's catch-up: 'replay sum at tick 23 PARTS', stage 2): the host's
    // own catch-up into its group ended in a worlds merge at J 22 while player 3's join waited, so the join's state set was taken at the
    // first quiet frame, J+1. The sums of J and J+1 are of a copy still apart by design (the merge places in J+1; CompareChecksum's
    // LOOSENED CHECK leaves both out of the lockstep's compare), so the replay read the host's unmerged J+1 against its own: parted
    // there, alike from the next checksum on. Not recorded, as the lockstep does not compare them. DC_NETPLAY_MUTATE=join_tick_sums_recorded
    // (twin): recorded, as before.
    if (g_link.joined_at >= 0 && (tick == g_link.joined_at || tick == g_link.joined_at + 1) && !NetplayMutated("join_tick_sums_recorded")) {
        return;
    }
    for (StarJoin &sj : g_sjs) {
        if (!sj.on || sj.ctx == nullptr || !sj.ctx->so.on || sj.last_sent) {
            continue;
        }
        Solo::Delta delta;

        delta.tick = tick;
        delta.value[0] = kWhatHostSum;
        delta.value[1] = (std::int32_t) sum;
        delta.value[2] = (std::int32_t) g_parts.stages[0];
        delta.value[3] = (std::int32_t) g_parts.stages[1];
        delta.value[4] = (std::int32_t) g_parts.stages[2];
        sj.ctx->so.deltas.push_back(delta);
        delta.value[0] = kWhatHostSumParts;
        delta.value[1] = (std::int32_t) g_parts.seats;
        delta.value[2] = (std::int32_t) g_parts.town_modes;
        delta.value[3] = (std::int32_t) g_parts.in_menu;
        delta.value[4] = (std::int32_t) g_parts.present;
        sj.ctx->so.deltas.push_back(delta);
        // (coop-replayseats: stage 1's parts: rand and the modes, then the carried parts three by three)
        delta.value[0] = kWhatHostStage1;
        delta.value[1] = -1;
        delta.value[2] = (std::int32_t) g_parts.rand;
        delta.value[3] = (std::int32_t) (((std::uint32_t) g_parts.task & 0xFF) | (std::uint32_t) (viewMode__2 & 0xFF) << 8 | (std::uint32_t) (BtEventMode & 0xFF) << 16);
        delta.value[4] = 0;
        sj.ctx->so.deltas.push_back(delta);
        for (int i = 0; i < CarriedCount(); i += 3) {
            delta.value[1] = i;
            for (int k = 0; k < 3; k++) {
                delta.value[2 + k] = i + k < CarriedCount() ? (std::int32_t) g_parts.carried[i + k] : 0;
            }
            sj.ctx->so.deltas.push_back(delta);
        }
    }
}

void StarJoinRecordCommand(coop::PlayerNum player, const NetCommand &command, std::int64_t tick) {
    for (StarJoin &sj : g_sjs) {
    if (command.kind == kCmdNone || !sj.on || sj.ctx == nullptr || !sj.ctx->so.on || sj.last_sent || NetplayMutated("star_commands_unrecorded")) {
        continue;
    }
    // R1 step 2: the recording is the ticks before J; tick J's commands are the lockstep's, the joiner in it from J (coop-soak6desync, seed
    // 20261126703: recorded too, the joiner applied them twice when the last blob went late). DC_NETPLAY_MUTATE=star_join_tick_command_twice
    // (twin): tick J's recorded too, applied as the lockstep starts, as before.
    if (sj.join >= 0 && tick >= sj.join && !NetplayMutated("star_join_tick_command_twice")) {
        continue;
    }
    Solo::Delta delta;

    delta.tick = tick;
    delta.value[0] = kWhatCommandDelta;
    delta.value[1] = player.n() | command.kind << 8 | command.a << 16; // (the recording's word)
    delta.value[2] = (std::int32_t) command.b;
    delta.value[3] = (std::int32_t) command.c;
    delta.value[4] = 0;
    sj.ctx->so.deltas.push_back(delta);
    std::fprintf(stderr, "netplay: star: player %d's command %d at tick %lld goes into player %d's join recording\n", player.n(), (int) command.kind, (long long) tick,
                 sj.player);
    }
}

// R1 step 2: the host's frame took a join's kCmdMembers: every copy applies it on that tick, the joiner in from the next, J.
// A join that ended before its command went (its serve given up) has none: the command is dropped, not sent (false). A change with no join
// behind it (the tests' DC_NETPLAY_TEST_STAR_PENDING) goes.
bool StarJoinMembersPlaced(const NetCommand &command, std::int64_t frame) {
    const int own = (command.b & kMembersOwn) >> kMembersOwnShift;
    bool      asked = false;

    if (MembersLiveOnly(command)) { // coop-joinresend: its join is done
        return true;
    }

    for (const StarJoin &sj : g_sjs) {
        asked = asked || (sj.on && sj.members_asked && sj.player == own);
    }
    if (!asked && own >= 1 && own < coop::kMaxPlayers) {
        std::fprintf(stderr, "netplay: star: player %d's join ended before its command went: dropped [link tick %lld]\n", own, (long long) g_link.tick);
        return false;
    }
    for (StarJoin &sj : g_sjs) {
        if (sj.on && sj.members_asked && sj.join < 0 && sj.player == own) {
            sj.join = frame + 1;
            if (sj.peer >= 0 && sj.peer < kNetSocketPeers && g_link.player.host() && g_link.peers[sj.peer].player.has()) {
                g_link.sums_from[g_link.peers[sj.peer].player.get().slot()] = sj.join; // (onepath H6: its sums before J were another lockstep's)
            }
            std::fprintf(stderr, "netplay: star: player %d linked (peer %d, session %08x): it joins the lockstep at tick %lld by catch-up, the host's command on "
                                 "its frame %lld, its own pads from tick %lld [link tick %lld]\n",
                         sj.player, sj.peer, sj.peer >= 0 ? (unsigned) g_link.peers[sj.peer].peer_hello.session : 0u, (long long) sj.join, (long long) frame,
                         (long long) (sj.join + MembersOwnAfter(command)), (long long) g_link.tick);
        }
    }
    return true;
}
} // namespace netplay_internal
namespace {

void StarQueueNext() {
    while (!g_star_queue.empty() && !g_joinload.sending && g_link.up) {
        const int k = g_star_queue.front();

        g_star_queue.pop_front();
        if (k <= 0 || k >= kNetSocketPeers || g_link.peers[k].player.none() || !g_link.peers[k].peer_hello_got ||
            RosterNowOrNext().has(g_link.peers[k].player)) {
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

        std::fprintf(stderr, "netplay: star: player %d's turn in the queue [link tick %lld]\n", g_link.peers[k].player.n(), (long long) g_link.tick);
        if (LinkPeer(px).peer_hello.start_mode == kJoinAsks ? JoinLoadHostAnswers(RootCatch(), px, HelloMake(RootCatch(), px, false)) : StarJoinWant(RootCatch(), px, k)) {
            if (g_joinload.sending) {
                return;
            }
        }
    }
}

void StarJoinServeOne(StarJoin &sj);
} // namespace
namespace netplay_internal {

// This join's catch-up is given up here: its joiner's copy is told (its copy closes the catch-up, as any given up).
static void StarJoinSayGaveUp(const StarJoin &sj) {
    [[maybe_unused]] const PeerIx px = PeerIx::Of(sj.peer);
    [[maybe_unused]] const CatchRef cx{sj.ctx->c, sj.ctx->s, sj.ctx->so, true}; // (the join's own catch-up)
    JoinGaveUpSay(px);
}

// coop-joingiveup (Jep 12-03): this copy's link goes down while it serves a join: the joiner, its pieces ended for good, is told. Untold, player 1 coming
// back to players 2 and 3 stood in its catch-up, whose quiet clock their Busy kept fresh, and they were told to wait: never together again.
// DC_NETPLAY_MUTATE=star_join_drop_untold (twin): untold, as before.
void StarJoinsSayGaveUp() {
    if (!g_link.up || NetplayMutated("star_join_drop_untold")) {
        return;
    }
    for (const StarJoin &sj : g_sjs) {
        if (sj.on && sj.ctx != nullptr) {
            StarJoinSayGaveUp(sj);
            std::fprintf(stderr, "netplay: star: told player %d its join is given up: this copy's link went down [link tick %lld]\n", sj.player, (long long) g_link.tick);
        }
    }
}

// coop-joingiveup: a new link begins: the joins this copy served on its last one are over. Kept, the record took every datagram of that joiner's as its own:
// player 2's copy, linking again with player 1 after it gave his join up, never heard him hold its first piece, and both stayed in that catch-up for good.
// DC_NETPLAY_MUTATE=star_join_past_link (twin): kept, as before.
void StarJoinsForget() {
    for (StarJoin &sj : g_sjs) {
        if (sj.on && !NetplayMutated("star_join_past_link")) {
            std::fprintf(stderr, "netplay: star: player %d's join of the last link is over\n", sj.player);
            CoopWorldsJoinerLinks(sj.player, false); // coop-joinparts
            sj = StarJoin{};
        }
    }
}

// After each lockstep tick (the host): each join begun, served, closed.
// coop-joinreroute (Jep 12-01; test_sixsplit's split-in-join reds 20:22/20:53): the host leaving its group (his door, a floor's gate: NetplayStarHostLeaves)
// while a star join is still catching up gives that join up and has it start again at once. Its recording and replay were of the group's lockstep
// he was in; from his leave they are his lone lockstep's, which the joiner's replay cannot step alike (its copy apart with its own player, every
// apart rule that reads it parting from his: the joinreroute notes), and he named its J into that lone lockstep while its replay took the
// host-less group's leader as the source: the joiner stood alone for good. Now it is told the catch-up was given up (the Leave's kLeaveGaveUp:
// its copy closes the catch-up, as any given up), and its next Hello is a fresh join, served from his lone lockstep where he is, as a join
// begun a moment later is. Only the joiner waits (its join again, a few seconds); nobody already playing does. DC_NETPLAY_MUTATE=
// join_kept_through_host_leave (twin): the join goes on into his lone lockstep, as before.
void StarJoinsRestartForHostLeave(const char *how) {
    if (!g_link.player.host() || NetplayMutated("join_kept_through_host_leave")) {
        return;
    }
    for (StarJoin &sj : g_sjs) {
        if (!sj.on || sj.ctx == nullptr || sj.last_sent || sj.back) {
            continue;
        }
        const int player = sj.player;

        StarJoinSayGaveUp(sj);
        std::fprintf(stderr, "netplay: star: player %d's join was still catching up as this copy (player 1) %s: given up, it joins again "
                             "from this copy's lockstep [link tick %lld]\n", player, how, (long long) g_link.tick);
        StarJoinEnd(RootPeer(), sj, "the host left its group in its catch-up: it joins again", false);
    }
}

void StarJoinServe(PeerIx px) {
    if (g_test_event_hold) { // (queued here, out of a join's scope: the group's word, on every copy's tick)
        g_test_event_hold = false;
        NetplayQueueCommand(NetCommand{kCmdTest, 1, 0xC5, 0});
    }
    MeetServe(px); // coop-zonegroups
    LoneJoinServe(px);
    if (g_link.player.host() && g_link.hostless != 0) {
        HostlessWatch(px); // coop-six wave 4 (the host-less group, H4)
    }
    // coop-six wave 4 (the host-less group, H5): its leader: player 1 back in the group's zone and ready (its presence, CoopWorldsHostBackReady)
    // joins the group's lockstep by the leader's state, a catch-up served beside the lockstep as the host serves a player back (4g): the group
    // plays on (merge-no-wait), the copy already there sends the state (the stayer merge). DC_NETPLAY_MUTATE=hostless_host_stays_out (twin).
    if (!g_link.player.host() && g_link.hostless != 0 && Leads() && !g_sjs[0].on && !g_sjs[0].want && MembersNextFrom() < 0 &&
        CoopWorldsHostBackReady() && !NetplayMutated("hostless_host_stays_out")) {
        g_sjs[0].want = true;
        g_sjs[0].back = true;
        g_link.source = g_link.player.get(); // (this copy sends the state, SendsState: the group's, the copy already there; player 1's again as the group ends)
        std::fprintf(stderr, "netplay: star: player 1 is back in the host-less group's zone: this copy (player %d, its leader) serves its join [link tick %lld]\n",
                     g_link.player.n(), (long long) g_link.tick);
    }
    // onepath H6 (Jep 12-03): the host: its host-less group arrived where this copy was first (CoopWorldsGroupBackReady). The group is the
    // arriver (s11), so the host serves each of its players back into its own lockstep by its state, as a player back into its group (4g):
    // the link stays up (no Close, no relink), each player's copy leaves the group as its catch-up begins, the host plays on.
    if (g_link.player.host() && g_link.hostless != 0 && !StarJoinAny() && !RootCatch().c.active && MembersNextFrom() < 0 && CoopWorldsGroupBackReady()) {
        const std::uint8_t group = HostlessPairGroup(); // (coop-zonegroups: this one; the others go on)

        std::fprintf(stderr, "netplay: star: the host-less group (%02x) arrived where this copy (player 1) was first: it serves each of its players back "
                             "into its own lockstep [link tick %lld]\n", (unsigned) group, (long long) g_link.tick);
        g_link.star_left |= g_link.hostless; // (the others: apart from his lockstep, as it has company now)
        g_link.hostless &= (std::uint8_t) ~group;
        for (int k = 0; k < kNetSocketPeers; k++) {
            if (g_link.peers[k].player.has() && (group & CopyBit(g_link.peers[k].player)) != 0) {
                MeetOver(g_link.peers[k].player.get()); // (its answers to his join are his from here, not the other one's a tick more)
                g_sjs[k].want = true;
                g_sjs[k].back = true;
                g_link.sums_from[g_link.peers[k].player.get().slot()] = INT64_MAX; // (its sums are its group's till its J)
            }
        }
        CoopWorldsGroupBackServed(g_link.tick);
    }
    // coop-pairstar3: player 1 alone, relaying a group that met without him, and another player comes to him: the group's relay ends first, and his
    // copy is together from here (as H6): the players in his place make one lockstep with him, the rest come back to it one by one (4g).
    if (NetplayPairStar() && NetplayHostRelaysOnly()) {
        bool back = false;
        coop::MaybePlayer there_first;

        for (int k = 0; k < kNetSocketPeers; k++) {
            if (g_sjs[k].want && g_sjs[k].back && g_link.peers[k].player.has() && !RosterHostless().has(g_link.peers[k].player)) {
                back = true;
                there_first = there_first.none() && CoopWorldsStarPeerFirst(g_link.peers[k].player.get()) ? g_link.peers[k].player : there_first;
            }
        }
        // (there before him: alone, he takes that player's state: his lone lockstep served it back by his own, its place's monsters and chests his.
        if (back && there_first.has()) {
            for (int k = 0; k < kNetSocketPeers; k++) {
                g_sjs[k].want = g_sjs[k].want && g_link.peers[k].player != there_first;
            }
            MeetByHost(there_first.get());
            return;
        }
        if (back && there_first.has()) {
            HostlessGroupEnd();
            CloseGroupOver(RootCatch(), px, "player 1 came where another player was first: every player apart");
            return;
        }
        if (back) { // (coop-zonegroups: the groups he relays go on, their links kept: apart from his lockstep, as it has company now)
            g_link.star_left |= g_link.hostless;
            CoopWorldsGroupBackServed(g_link.tick);
        }
    }
    StarQueueNext();
    JoinLoadStarTick();
    for (int k = 0; k < kNetSocketPeers; k++) { // (peer 0: player 2 back, 4g)
        if (g_sjs[k].want && !g_sjs[k].on) {
            StarJoinStart(k);
        }
        if (g_sjs[k].on && g_sjs[k].ctx != nullptr) {
            StarJoinServeOne(g_sjs[k]);
        }
    }
}

void JoinLoadStarTick() {
    if (g_joinload.sending && g_joinload.star) { // (a join-as-load to a joiner past player 2, beside the lockstep)
        [[maybe_unused]] const PeerIx px = PeerIx::Of(g_joinload.to_peer);

        JoinLoadHostTick(px);
        // coop-midjoin: and the host's Hello to it, kJoinLoads under the pieces' session (a linked host said none: its JoinLoadPiece took no piece)
        COOP_LOCAL_FN(own) static auto hello_at = std::chrono::steady_clock::now() - std::chrono::seconds(1);

        if (g_joinload.sending && std::chrono::steady_clock::now() - hello_at > std::chrono::milliseconds(100) && !NetplayMutated("midjoin_load_two_only")) {
            const NetplayHello hello = HelloMake(RootCatch(), px, false);

            LinkSend(px, &hello, sizeof hello);
            hello_at = std::chrono::steady_clock::now();
        }
    }
}
} // namespace netplay_internal
namespace {

// J reached: its last blob goes (in the join's scope). False before J.
bool StarJoinLast(const CatchRef &cx, PeerIx px, StarJoin &sj, std::int64_t tick) {
    static const int last_late_env = TestEnvInt("DC_NETPLAY_TEST_STAR_LAST_LATE", 0);
    COOP_LOCAL_FN(test) static std::int64_t late_join = -1; // (this copy's first join only: the joiner's next try is a plain one)

    if (sj.join < 0 || tick < sj.join) {
        return false;
    }
    late_join = late_join < 0 ? sj.join : late_join;
    const int last_late = sj.join == late_join ? last_late_env : 0;

    if (tick >= sj.join + last_late) {
        CatchBlob(cx, px, cx.c.sent_to, sj.join, false, sj.join);
        sj.last_sent = true;
        for (Slot &slot : LinkPeer(px).remote) { // (frames of the lockstep it left are none of this one's: StarJoinHeardFrom)
            slot.frame = -1;
        }
    }
    return true;
}

void StarJoinServeOne(StarJoin &sj) {
    [[maybe_unused]] const PeerIx px = PeerIx::Of(sj.peer);
    const auto         now = std::chrono::steady_clock::now();
    const std::int64_t tick = g_link.tick;

    if (LinkPeer(px).peer_left || LinkPeer(px).peer_gave_up) {
        StarJoinEnd(px, sj, "it left", false);
        return;
    }
    if (now - std::max(LinkPeer(px).word_at, sj.began) > std::chrono::seconds(30)) {
        StarJoinEnd(px, sj, "no word from it for 30 s", false);
        return;
    }
    const char *end = nullptr; // (an end decided inside the join's scope: StarJoinEnd frees that scope's state, so after it)
    bool        joined = false;
    const char *test_clock = nullptr;
    bool        test_state_set = false;
    int         walk_from = -1; // (coop-samewalk: the cut arrival's record tick, its word queued once out of the join's scope)
    bool        stand_now = false; // (coop-gatewalk: a held stand due at J, queued with it, out of the join's scope)
    {
    [[maybe_unused]] const CatchRef cx{sj.ctx->c, sj.ctx->s, sj.ctx->so, true}; // (the join's own catch-up)

    g_star_join_player = sj.player; // (JoinerPlayer, inside this join's scope)
    // (tests, DC_NETPLAY_TEST_JOIN_ON_SUM=1 on the host: J on a checksum tick, which it is in one join of 60; =N over 1: on link tick N, or after it
    // when the joiner is caught up later, so what a test does at N - 40 is the replay's to make)
    static const int   on_tick = TestEnvInt("DC_NETPLAY_TEST_JOIN_ON_SUM", 0);
    static const bool  on_sum = on_tick > 0;
    const std::int64_t next = tick + g_link.delay + 1;
    const std::int64_t to_sum = on_tick > 1 ? std::max<std::int64_t>(0, on_tick - next) : (kChecksumTicks - next % kChecksumTicks) % kChecksumTicks;
    const Served served = ServeArriver(cx, px, g_link.star_hello, tick);

    if (served == Served::kNoSet) {
        end = "no snapshot here";
    } else if (served == Served::kOnTheWay || served == Served::kBegan || served == Served::kPadsBegan) {
        // (what the tests do there: below)
    } else if (served == Served::kRefused) {
        end = "it could not take the state set";
    } else if (sj.last_sent) {
        // (its pads say it is in, whatever became of the acknowledgement: a copy catching up sends none)
        if (const coop::MaybePlayer p = StarJoiner(sj); NetplayMutated("star_join_second") || p.none()) {
            joined = CatchOutHeld(cx, px);
        } else {
            joined = JoinHeard(p.get(), sj.join, tick, sj.late) >= 0;
        }
        if (joined) {
            end = "it holds the last blob";
        }
        StarJoinPick(cx, px, sj);
    } else if (on_sum && sj.join < 0 && !sj.members_asked && to_sum >= 1 && to_sum <= 5) {
        // (tests: nothing sent in the last ticks before it, so the join can be asked on it)
    } else if (ServePadsDue(cx, px, tick)) {
        // (tests, DC_NETPLAY_TEST_JOIN_AFTER_SPLIT=P on the host: player P's J waits for the group's first split, so a split made in its join's
        // window, past its state set's tick (the test's presses start there), falls inside its S..J, its replay's to make; at most 30 s of ticks)
        COOP_LOCAL_FN(test) static std::int64_t split_wait_from = -1;
        static const int    split_wait = TestEnvInt("DC_NETPLAY_TEST_JOIN_AFTER_SPLIT", 0);
        bool                split_held = false;

        if (split_wait == sj.player && sj.join < 0 && !sj.members_asked) {
            split_wait_from = split_wait_from < 0 ? tick : split_wait_from;
            split_held = g_test_split_tick < 0 && tick - split_wait_from < 1800;
            if (!split_held) {
                if (COOP_LOCAL_FN(log) static bool said = false; !said) {
                    said = true;
                    std::fprintf(stderr, "netplay: test: player %d's J named after the split of tick %lld (held from tick %lld) [link tick %lld]\n", sj.player,
                                 (long long) g_test_split_tick, (long long) split_wait_from, (long long) tick);
                }
            }
        }
        split_held = split_held || (on_sum && to_sum != 0);
        if (sj.join < 0 && !sj.members_asked && !split_held && JoinNear(cx, tick) && MembersNextFrom() < 0 &&
            !MembersCommandQueued()) {
            // R1 step 2: the join is the host's command, kCmdMembers, on its next own frame f: every copy of the group applies it on tick f,
            // and so does the joiner's replay (its recording has it), the joiner in from J = f + 1, its own pads from J + the slack
            // (StarJoinMembersPlaced names J as the frame takes the command). It was the host's word in its tick packets, taken as they came.
            sj.members_asked = true;
            if (const coop::MaybePlayer p = StarJoiner(sj); p.has()) {
                const int pick = NetplayMutated("star_pick_unsaid") || NetplayMutated("join_pick_late") ? -1 : sj.pick;

                MembersCommandQueue(NetplayMutated("star_join_second") ? MembersJoinCommand(p.get(), kStarJoinSlack, 0, pick)
                                                                       : MembersJoinCommand(p.get(), JoinRoom(), StarJoinDelay(cx), pick));
                std::fprintf(stderr, "netplay: star: player %d's join carries %s %d [link tick %lld]\n", sj.player, pick < 0 ? "no pick" : "its pick", pick,
                             (long long) tick);
            }
            // (tests, DC_NETPLAY_TEST_STAR_PENDING=1 on the host: a second change on the frame after the join's, so on the joiner's own J, the
            // lockstep's tick (its recording ends at J - 1): player 6 into the set, its pads never its own, no copy of it, as another join's
            // change on the tick the first joiner enters (a lobby start's five joins). Once.)
            if (COOP_LOCAL_FN(test) static bool pending_done = false; !pending_done && TestEnvInt("DC_NETPLAY_TEST_STAR_PENDING", 0) > 0) {
                pending_done = true;
                MembersCommandQueue(MembersJoinCommand(coop::PlayerNum{coop::kMaxPlayers}, 0x0FFFFFFF));
                std::fprintf(stderr, "netplay: test: a copy set change named beside player %d's join: player %d in by the host's command on J\n", sj.player,
                             coop::kMaxPlayers);
            }
            // (its word, said with each of its catch-up's: SayCaught; 0, its arrival over by the state set: the stand, as before)
            walk_from = sj.cut && cx.c.entrance_shown > 0 ? cx.c.entrance_shown : -1;
            // (coop-gatewalk: a held stand goes now when its arrival was over by the state set (its word 0); walking on from its word, none)
            if (sj.stand_held) {
                sj.stand_held = false;
                if (walk_from < 0) {
                    stand_now = true; // (queued below, out of the join's scope: inside it a command went to the joiner's catch-up and the host alone)
                } else {
                    std::fprintf(stderr, "netplay: star: player %d walks on from record tick %d at J: its held stand is dropped\n", sj.player, walk_from);
                }
            }
            std::fprintf(stderr, "netplay: star: player %d is caught up (its word %lld): its join goes as the host's command on its next frame [link tick %lld]\n",
                         sj.player, (long long) cx.c.caught, (long long) tick);
        }
        if (StarJoinLast(cx, px, sj, tick)) {
            // (the last blob, or the test's: later)
        } else {
            CatchBlob(cx, px, cx.c.sent_to, sj.join >= 0 ? std::min(tick, sj.join) : tick, false, -1);
        }
    }
    if (served == Served::kBegan) {
        std::fprintf(stderr, "netplay: star: player %d's join goes by snapshot: the checkpoint first, the state set once a quiet frame comes\n", sj.player);
        // coop-groupjoin twin (DC_NETPLAY_MUTATE=hostless_serve_holds): the host-less group's leader holds its game thread 1.5 s as it
        // begins serving player 1's join (its frame given to the serve, not the group's lockstep), so its group waits on his join.
        if (sj.back && !g_link.player.host() && NetplayMutated("hostless_serve_holds")) {
            std::fprintf(stderr, "netplay: test: hostless_serve_holds: the leader holds its game thread 1500 ms for the serve [link tick %lld]\n",
                         (long long) g_link.tick);
            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        }
    }
    if (served == Served::kPadsBegan) {
        // (tests, DC_NETPLAY_TEST_STAR_JOIN_FLIP=1 on the host: player 1's own options change now, in the join's window: a command
        // of the group's lockstep the joiner's replay must apply on its tick, StarJoinRecordCommand)
        if (static const bool flip = TestEnvOn("DC_NETPLAY_TEST_STAR_JOIN_FLIP"); flip) {
            NetplayTestSettingFlipNow(tick);
        }
        // (tests, DC_NETPLAY_TEST_STAR_JOIN_CLOCK=T on the host: the town's clock to T in the join's window, a test command every copy of
        // the group applies on one tick and the joiner's replay too: T just short of a period's change puts the time of day's scene inside it)
        // (queued once out of the join's scope: inside it the command is the join's alone, the group never got it)
        if (static const char *clock = TestEnv("DC_NETPLAY_TEST_STAR_JOIN_CLOCK"); clock != nullptr && mode == GAME_MODE_EDIT) {
            test_clock = clock;
        }
        // (tests, DC_NETPLAY_TEST_JOIN_AFTER_SPLIT=P on the host: P's state set went: the group's word of it, 0xC4, out of the join's scope too)
        test_state_set = TestEnvInt("DC_NETPLAY_TEST_JOIN_AFTER_SPLIT", 0) == sj.player;
    }
    if (end == nullptr) {
        CatchSend(cx, px);
    }
    g_star_join_player = 0;
    }
    if (stand_now) {
        NetplayQueueCommand(sj.stand);
        std::fprintf(stderr, "netplay: star: player %d's arrival was over by the state set: it stands as its own copy had it (its held stand) [link tick %lld]\n",
                     sj.player, (long long) tick);
    }
    if (walk_from >= 0) {
        NetCommand command;

        command.kind = kCmdArrivalWalk;
        command.a = (std::uint8_t) sj.player;
        command.c = (std::uint32_t) walk_from;
        NetplayQueueCommand(command);
        std::fprintf(stderr, "netplay: star: player %d's arrival walks on from record tick %d on every copy (the join's J %lld) [link tick %lld]\n", sj.player,
                     walk_from, (long long) sj.join, (long long) tick);
    }
    if (test_state_set) {
        NetCommand command;

        command.kind = kCmdTest;
        command.a = (std::uint8_t) sj.player;
        command.b = 0xC4;
        std::fprintf(stderr, "netplay: test: player %d's state set went: the group's word of it (tick %lld)\n", sj.player, (long long) tick);
        NetplayQueueCommand(command);
    }
    if (test_clock != nullptr) {
        NetCommand command;

        command.kind = kCmdTest;
        command.a = 1;
        command.b = 0xC1;
        command.c = (std::uint32_t) (std::atof(test_clock) * 10000.0 + 0.5);
        std::fprintf(stderr, "netplay: test: the town's clock to %s in player %d's join window (tick %lld)\n", test_clock, sj.player, (long long) tick);
        NetplayQueueCommand(command);
    }
    if (end != nullptr) {
        StarJoinEnd(px, sj, end, joined);
    }
}

} // namespace
namespace netplay_internal {

CatchRef StarJoinCatch(int from, const CatchRef &own) {
    if (!StarJoinServing(from) || g_sjs[from].ctx == nullptr || (!g_link.up && !NetplayMutated("star_join_past_link"))) {
        return own;
    }
    CatchCtx &ctx = *g_sjs[from].ctx;

    return CatchRef{ctx.c, ctx.s, ctx.so, true};
}

// coop-joinresend: while this copy waits for a tick's pads no tick ends, so StarJoinServe does not run: each join's lost pieces go again from here, and
// its last blob once due (a wait for the joiner itself ends only by them).
void StarJoinWaitServe(std::int64_t tick) {
    if (NetplayMutated("star_join_second")) {
        return;
    }
    for (StarJoin &sj : g_sjs) {
        if (!sj.on || sj.ctx == nullptr) {
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(sj.peer);
        [[maybe_unused]] const CatchRef cx{sj.ctx->c, sj.ctx->s, sj.ctx->so, true}; // (the join's own catch-up)

        g_star_join_player = sj.player;
        if (!sj.last_sent && cx.s.pads_begun && CatchOutRoom(cx, px)) { // (coop-resendrtt: room for it)
            StarJoinLast(cx, px, sj, tick);
        }
        CatchSend(cx, px);
        g_star_join_player = 0;
    }
}

// The host's frame start: the join's state set taken at a quiet frame (SnapFrameStart in the join's own scope).
void StarJoinFrameStart() {
    for (StarJoin &sj : g_sjs) {
        if (!sj.on || sj.ctx == nullptr || !sj.ctx->s.on) {
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(sj.peer);
        [[maybe_unused]] const CatchRef cx{sj.ctx->c, sj.ctx->s, sj.ctx->so, true}; // (the join's own catch-up)

        SnapFrameStart(cx, px);
    }
}

// coop-joinagain: the session is over: its joins, served or this copy's own (SessionForget).
void JoinsForget() {
    for (StarJoin &sj : g_sjs) {
        sj = StarJoin{};
    }
    for (PreloadStar &ps : g_preload_star) {
        ps = PreloadStar{};
    }
    g_preload_star_out.clear();
    g_preload = Preload{};
    g_joinload = JoinLoad{};
    g_join_drops.clear();
    g_star_queue.clear();
    g_lone_join = LoneJoin{};
    g_lone_rests = false;
}
} // namespace netplay_internal
