// netplay.cpp's part: commands (netplay_cmd.hpp), routing and the delay. Included by netplay.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// Hands port 1 (the menus) to player 2 or back; see netplay.hpp. Runs on the agreed pads and the
// game's state as the tick starts, the same in both copies.
// ---- coop-localmenu: commands (netplay_cmd.hpp) ----------------------------------------------------------------------------
std::vector<NetCommand> g_command_queue;           // this copy's own player's, not yet on a frame
COOP_LOCAL(g_command_queue, "this copy's own player's, not yet on a frame");
std::vector<NetCommand> g_commands_left; // coop-cmdqueue: a closed link's, to be done here (CommandsLand)
COOP_LOCAL(g_commands_left, "this copy's own player's, left by the link that closed");
} // namespace netplay_internal
namespace {
NetCommandHandler       g_command_handlers[256] = {};
COOP_LOCAL(g_command_handlers, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace
namespace netplay_internal {
std::vector<RecordedCommand> g_recorded_commands;
COOP_LOCAL(g_recorded_commands, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// coop-asktwice test hook (DC_NETPLAY_TEST_QUEUE_HOLD=KIND): this copy's first queued command of that kind, and all behind it, go on no frame of the link they
// were made in, as where the link closes before a long queue (one command a frame) has gone out.
std::uint32_t g_test_queue_session = 0;
COOP_LOCAL(g_test_queue_session, "a test hook's: the link this copy's queue is held in");

bool TestQueueHeld(const NetCommand &front) {
    static const int kind = TestEnvInt("DC_NETPLAY_TEST_QUEUE_HOLD", 0);

    if (kind <= 0 || front.kind != kind || (g_test_queue_session != 0 && g_test_queue_session != (std::uint32_t) g_link.session)) {
        return false;
    }
    if (g_test_queue_session == 0) {
        std::fprintf(stderr, "netplay: test: the queue is held from command %d on [link tick %lld]\n", (int) front.kind, (long long) g_link.tick);
    }
    g_test_queue_session = (std::uint32_t) g_link.session;
    return true;
}

// (R1 step 2: the lockstep source's kCmdMembers first, then its player's own: one a frame either way)
NetCommand TakeQueuedCommand(std::int64_t frame) {
    for (NetCommand members{}; MembersCommandTake(members);) {
        if (StarJoinMembersPlaced(members, frame)) {
            for (const coop::PlayerNum p : coop::Joiners()) { // (R1 step 3: a drop's hold at rest ends where its command puts it out)
                if ((members.b & CopyBit(p)) != 0) {
                    HoldDropPlaced(p, frame + 1);
                }
            }
            return members;
        }
    }
    // coop-bagload2: player 1's own commands go before the words of a joiner's bag that wait (one a tick, a full bag some 2 s, at most 6): a join takes nothing from
    // him. Safe by order: the words keep theirs, give nothing till the last one's tick, and that player is not in the game, so nothing else is about its bag.
    // DC_NETPLAY_MUTATE=bag_words_first (twin): in the order they were made, as before.
    auto next = g_command_queue.begin();

    if (next != g_command_queue.end() && next->kind == kCmdJoinBag && !NetplayMutated("bag_words_first")) {
        const auto own = std::find_if(next, g_command_queue.end(), [](const NetCommand &command) { return command.kind != kCmdJoinBag; });

        next = own != g_command_queue.end() ? own : next;
    }
    if (next == g_command_queue.end() || TestQueueHeld(*next)) {
        return NetCommand{};
    }
    // coop-nightreds: nor while this link still waits for the state it starts from: that state's lockstep starts its frames anew (EnterLockstep,
    // Resync), so a command on a frame from before it is played on no copy. A told item lost its first word so (the rest went on, and was
    // refused as an item the game does not have); a menu's, a swap's or an option's was lost whole. They wait in their order for the first
    // frame that counts, whoever joins. DC_NETPLAY_MUTATE=command_before_state (twin): put on such a frame, as before.
    if (g_link.awaiting_sync) {
        const bool twin = NetplayMutated("command_before_state");

        if (COOP_LOCAL_FN(log) static std::uint64_t said = 0; said != (std::uint64_t) g_link.session) {
            said = (std::uint64_t) g_link.session;
            std::fprintf(stderr, "netplay: command %d (a %d b %d) made before this link's state is in: %s [link tick %lld]\n", (int) next->kind,
                         (int) next->a, (int) next->b, twin ? "on a frame no copy plays (twin)" : "it waits for the lockstep",
                         (long long) g_link.tick);
        }
        if (!twin) {
            return NetCommand{};
        }
    }

    const NetCommand command = *next;

    g_command_queue.erase(next);
    return command;
}
} // namespace
namespace netplay_internal {

// R3 S2b (Jep 11-28, same rules for everyone): any joiner's, player 2 too: with player 3 the pair partner, player 2 joins as a star seat and
// its pick (sent: "player 2's pick 2 goes to every copy") was refused by the 3-6 bound, so it had no member: its town body stood Xiao in
// and on a floor its seat never loaded (no body, no place in the opening). DC_NETPLAY_MUTATE=star_pick_from_three (twin): 3-6, as before.
void JoinPickApply(const CatchRef &cx, coop::PlayerNum from, int player, int member, std::int64_t tick) {
    const int first = NetplayMutated("star_pick_from_three") ? 3 : 2; // (the twin: the old bound)

    if (from != coop::kHost || player < first || player > coop::kMaxPlayers || member < 0 || member >= 6) {
        return;
    }
    const bool set = coop::SetPick(player - 1, member, coop::MemberWhy::kNet);

    coop::lobby::SeatMemberGiven(player); // coop-strangerseat

    std::fprintf(stderr, "netplay: star: player %d plays member %d from tick %lld, the host's word (its lobby pick)%s\n", player, member, (long long) tick,
                 set ? "" : ": refused (held by another player)");
}

void ApplyCommand(const CatchRef &cx, PeerIx px, coop::PlayerNum player, const NetCommand &command, std::int64_t tick) {
    if (command.kind == kCmdNone) {
        return;
    }

    std::fprintf(stderr, "netplay: command %d (a %d b %d c %u) from player %d applied at tick %lld\n", (int) command.kind, (int) command.a,
                 (int) command.b, (unsigned) command.c, player.n(), (long long) tick);

    // coop-six wave 4 (4f): a star joiner's pick, the host's word, on every copy of the group alike (players 3-6: their member; DC_NETPLAY_MUTATE=
    // star_pick_unsaid on the host is its twin: never sent)
    // R1 step 2: the lockstep source's change of its copy set (netplay_members.cpp)
    if (command.kind == kCmdMembers) {
        MembersCommandApply(cx, px, player, command, tick);
        return;
    }

    if (command.kind == kCmdJoinPick) { // (coop-bodyload: the twin's alone, join_pick_late; a join's command carries it, MembersCommandApply)
        JoinPickApply(cx, player, command.a, command.b, tick);
        return;
    }

    // (tests, DC_NETPLAY_TEST_STAR_JOIN_CLOCK on the host: a test command whose b is 0xC1 puts the town's clock to c / 10000 on every copy at
    // its tick, a command of the group's lockstep that a star joiner's replay applies on its tick too)
    if (command.kind == kCmdTest && command.b == 0xC1 && mode == GAME_MODE_EDIT && SaveData != nullptr) {
        NowTime = (float) command.c / 10000.0f;
        SaveData->SetNowTime(NowTime);
        std::fprintf(stderr, "netplay: test: the town's clock to %.4f at tick %lld (player %d's test command)\n", NowTime, (long long) tick, player.n());
        return;
    }
    // (tests, DC_NETPLAY_TEST_JOIN_AFTER_SPLIT on the host: b 0xC4 says that join's state set went (a = its player), a command of the group's lockstep
    // its replay applies too: every copy's gate warp "setof+K" counts from its tick, so the row's split comes past the state set's tick whatever the
    // PC's load made of the joins before it; a fixed link tick raced them: test_sixsplit's split_inside_a_joiners_catch_up, red under load)
    if (command.kind == kCmdTest && command.b == 0xC4) {
        g_test_state_set_from = g_test_state_set_from < 0 ? tick : g_test_state_set_from;
        std::fprintf(stderr, "netplay: test: player %d's state set went (the host's word) at tick %lld\n", (int) command.a, (long long) tick);
        return;
    }
    if (command.kind == kCmdTest && command.b == 0xC5) { // (tests, DC_COOP_TEST_EVENT_HOLD_SAID on the host: NetplayTestEventHold)
        std::fprintf(stderr, "netplay: test: a player waits to come in for an open room event (the host's word) at tick %lld\n", (long long) tick);
        return;
    }
    // (tests, DC_NETPLAY_TEST_STAR_J_COMMAND on the host: b 0xC3 moves the town's clock on by c / 10000, a command that parts a copy applying it
    // twice; the host puts it on a star join's J, StarJoinTestCommandAt)
    if (command.kind == kCmdTest && command.b == 0xC3 && mode == GAME_MODE_EDIT && SaveData != nullptr) {
        NowTime += (float) command.c / 10000.0f;
        SaveData->SetNowTime(NowTime);
        std::fprintf(stderr, "netplay: test: the town's clock on by %.4f to %.4f at tick %lld (player %d's test command)\n", (float) command.c / 10000.0f, NowTime,
                     (long long) tick, player.n());
        return;
    }

    // coop-six wave 4 (4f): a star joiner's profile bag, the host's words (kCmdJoinBag), on every copy of the group on their ticks (the joiner's
    // in its replay); the host's own copy files the bag its seat held (as a pair's join)
    if (command.kind == kCmdJoinBag && player == coop::kHost) {
        const int who = command.b & kJoinBagWho;

        if ((command.b & kJoinBagBegin) != 0) {
            coop::ProfileBagsJoinWordsBegin(who, (int) command.c);
        } else if ((command.b & kJoinBagEnd) != 0) {
            coop::ProfileBagsJoinWordsEnd(who, (int) command.c, g_link.player.host());
        } else {
            coop::ProfileBagsJoinWord(who, (int) command.a | (int) ((command.b & kJoinBagIndexHigh) >> kJoinBagIndexShift) << 8, command.c);
        }
        return;
    }

    if (NetCommandHandler handler = g_command_handlers[command.kind]; handler != nullptr) {
        handler(player.n(), command, tick); // (netplay.hpp's handlers: co-op code's int, A3's next slices)
    }
}
} // namespace netplay_internal
namespace {

// coop-hookpads (test_groups' host-less door call, once a test's answer came as a press): the press that answered a ready question went on
// to the game on the tick the world ran again, the question closed: player 2's Cross at her door took her in and ended her group. A
// person's Cross does the same. The buttons an answer took (NetplayTakeAnswerPress, every copy on one tick: the answer comes from the
// agreed pads) are kept from the game until that player lets them go: the routed ports and the per-player presses, players 3-6's pads
// (NetplayPlayerPad); the agreed pads themselves (the lockstep's, a catch-up's record) are untouched. DC_NETPLAY_MUTATE=
// answer_press_reaches_game (twin): it reaches the game, as before.
std::uint16_t g_answer_taken[coop::kMaxPlayers] = {};
COOP_LOCAL(g_answer_taken, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void StripAnswerTaken() {
    // (coop-onepath S3: the game's pad by its player, whoever it is, and every joiner's lane by its own; it was players 1 and 2's ports alone)
    if (g_game_pad_player >= 1 && g_game_pad_player <= coop::kMaxPlayers) {
        g_link.routed[0].buttons &= (std::uint16_t) ~g_answer_taken[g_game_pad_player - 1];
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (k > 0) {
            g_link.routed[k].buttons &= (std::uint16_t) ~g_answer_taken[k];
        }
        g_player_pressed[k] &= (std::uint16_t) ~g_answer_taken[k];
    }
}
} // namespace
namespace netplay_internal {

void Route(PeerIx px, bool presses_done) {
    if (!presses_done) {
        TestMenuPresses();
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) { // (coop-hookpads: an answer's buttons, let go: the game's again)
        if ((g_link.synced[k].buttons & g_answer_taken[k]) == 0) {
            g_answer_taken[k] = 0;
        }
    }

    // coop-wave2 (localaudit 3.6, design for three): player 2's claim of port 1 (her Start or Triangle took retail's menu, menu_owner
    // 2, a 2-player single field) is retired. Linked play is always co-op, where each player's Triangle opens their own local menu
    // (coop_fullmenu.cpp) and Start their own pause (coop_pause.cpp): the claim's buttons were all masked off there, so port 1 was
    // player 1's every tick; it now is by rule. (Its twins DC_COOP_MUTATE=menuclaim/triangleclaim and DC_NETPLAY_MUTATE=menu_claim/
    // fullmenu_owner go with it.)
    // coop-arrivalfull: the arriver's pad, while its arrival plays again (coop::ArrivalWalkPlayer), is neutral on both copies.
    // (coop-samewalk: any walker's, players 1-6: the pads of the lockstep are every player's)
    if (const coop::MaybePlayer walker = coop::ArrivalWalkPlayer(); walker.has()) {
        g_link.synced[walker.get().slot()] = Neutral();
    }
    // coop-hookpads (b3's host door call: as the call closed, every copy of the host-less group took player 1's body in by the mayor's door
    // and the group ended): a copy of the host-less group takes no ticks of the host's, so player 1's agreed pad kept its last value from
    // before he left the group, the Cross that took him in, held for good; nothing read it while the world held for the call, and the
    // game, running again, read it as a new press at the door. His pad in the group is at rest. DC_NETPLAY_MUTATE=hostless_host_pad_stale
    // (twin): his last pad held, as before.
    if (g_link.hostless != 0 && !g_link.player.host() && !NetplayMutated("hostless_host_pad_stale")) {
        g_link.synced[0] = Neutral();
    }
    PadProbe(); // coop-padswap test hook
    MesPresses(); // coop-closetitem test hook
    DransCheatPads(); // coop-dranscheat
    const InputPadState &one = g_link.synced[0];
    std::uint16_t        pressed[coop::kMaxPlayers] = {};

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        pressed[k] = (std::uint16_t) (g_link.synced[k].buttons & ~g_link.previous[k].buttons);
    }
    g_link.routed[0] = one;
    g_game_pad_player = 1; // coop-scriptmenus
    g_link.routed[0].buttons &= ~coop::PlayerWheelMask(); // coop-wheelcrash: his ring's buttons are the ring's
    if (coop::ElementRingOpen(coop::kHost)) {
        // coop-p2controls3: his element ring is a menu of his: he stands while it is open, as in his own menu
        const InputPadState still = Neutral();

        g_link.routed[0].left_x = still.left_x;
        g_link.routed[0].left_y = still.left_y;
        g_link.routed[0].right_x = still.right_x;
        g_link.routed[0].right_y = still.right_y;
    }
    // coop-onepath S3 (Jep 12-02, one path for every joiner 2-6): each joiner's lane, routed[p - 1] for player p 2-6: its agreed pad, at
    // rest where the routing holds it (below), by one rule for all. Port 1 was player 2's alone (its pad by number, held by its menus and its
    // scenes) and players 3-6 read their agreed pads unheld: a seat walked on in its own menu as player 2 stood. routed[0] stays the
    // game's pad (its player any player: g_game_pad_player). DC_NETPLAY_MUTATE=lanes_two_only (twin): players 3-6's lanes unheld, as before.
    // coop-fullmenu: a joiner's pad reaches the world while it has no menu of its own (the first menu shut while his second
    // stays open gives it back; its second menu beside his first keeps it).
    const bool lanes_two_only = NetplayMutated("lanes_two_only");
    std::uint8_t lanes_held = 0; // (bit k: routed[k] the twin leaves unheld)

    for (int k = 1; k < coop::kMaxPlayers; k++) {
        const bool unheld = lanes_two_only && k >= 2;

        g_link.routed[k] = unheld || !coop::FullMenuRunsFor(k + 1) ? g_link.synced[k] : Neutral();
        lanes_held = (std::uint8_t) (lanes_held | (unheld ? 1u << k : 0u));
    }
    // coop-sceneowner: her floor's opening scene, joined, is hers to the end: the game's pad (port 1, the scene's text and its
    // player) is hers, and his reaches nothing while he watches (there is no partner of his on the floor yet).
    // (The handover is in the state set: the same on both copies, a catch-up's replay included.)
    // (coop-stage4 4e part 2: so too her own talk or event carried through her merge, till its swap)
    // (a Toan story scene another player plays for the game's player: below, for any player)
    // (coop-onepath S3: the scene's or the carried event's player, CoopTownSwapDeferredPlayer: a joiner 2-6; it was player 2's pad whoever's)
    // (coop-lessonowner: the scene's owner by its number; out of the lockstep, catching up or gone, its pad is nobody's: player 1's turns the pages)
    const coop::MaybePlayer scene = CoopWorldsSceneOwner();
    const int owner = scene.joiner() ? (NetplayJoinerPlays(scene) || CoopWorldsMutated("scene_owner_two") ? scene.get().slot() + 1 : 0)
                      : CoopTownSwapDeferred() ? coop::CoopTownSwapDeferredPlayer() : 0;
    if (owner >= 2 && owner <= coop::kMaxPlayers) {
        g_link.routed[0] = g_link.synced[owner - 1];
        g_game_pad_player = owner; // coop-scriptmenus
        g_link.routed[owner - 1] = Neutral();
    }
    // coop-localmenu stage 3a: a player in a menu of their own copy (the bit, the same on every copy) reaches the world with
    // nothing; the menu's engine reads their agreed pad itself.
    // (coop-onepath S3: every player's, 1-6: routed[0] player 1's here, routed[p] player p + 1's lane)
    for (int p = 0; p < coop::kMaxPlayers; p++) {
        // (coop-stage4: twins DC_COOP_MUTATE=townmenu_walks / p1townmenu_walks, both copies: a joiner's / his pad reaches the town under
        // the town menu, as before)
        // (coop-opt7: so too a player in a presentation of their own; its engine reads their agreed pad)
        if ((lanes_held & (1u << p)) == 0 &&
            (coop::PlayerPresenting(coop::PlayerFromWire(p + 1)) || (coop::PlayerInMenu(p + 1, coop::kActorMenuLocal) &&
            !(coop::PlayerInMenu(p + 1, coop::kActorMenuTown) && coop::Mutated(p > 0 ? "townmenu_walks" : "p1townmenu_walks"))))) {
            g_link.routed[p] = Neutral();
            pressed[p] = 0;
        }
    }
    // R3 S9b (Jep): a group without player 1 on a floor plays its leader as the game's player (CoopWorldsGroupResident): the game's pad is its
    // leader's, as a menu or presentation of its own leaves it at rest; player 1's (absent: at rest) reached the game's player, which stood
    // where he left it for good. Its own pad stays its own too (its ready check and menus read it; its body is not stepped). DC_COOP_MUTATE=hostless_no_resident
    // (twin): no swap, his pad the game's, as before.
    // (coop-toanfix3: and in town a story scene the group watches together: CoopTownSceneLeader)
    if (const int r = std::max(CoopWorldsGroupResident(), CoopTownSceneLeader()); r >= 2 && r <= coop::kMaxPlayers) {
        const bool rests = coop::PlayerPresenting(coop::PlayerFromWire(r)) || coop::PlayerInMenu(r, coop::kActorMenuLocal);

        g_link.routed[0] = rests ? Neutral() : g_link.synced[r - 1];
        g_game_pad_player = r; // coop-scriptmenus
    }
    // swapduel: a Toan story scene another player plays for the game's player (CoopWorldsStoryTaker: the roles swapped for it): the game's
    // pad is that player's, its own port (player 2's) at rest; players 3-6's bodies are held by Walk.
    // coop-p12sweep: any player (it was player 2's alone: CoopWorldsStoryOwner() == 2), after a group's leader's routing (the scene's taker
    // plays the game's player in its place), a menu or presentation of its own at rest as the leader's.
    if (const int s = CoopWorldsStoryTaker(); s >= 2 && s <= coop::kMaxPlayers) {
        const bool rests = coop::PlayerPresenting(coop::PlayerFromWire(s)) || coop::PlayerInMenu(s, coop::kActorMenuLocal);

        g_link.routed[0] = rests ? Neutral() : g_link.synced[s - 1];
        g_game_pad_player = s; // coop-scriptmenus
        if ((lanes_held & (1u << (s - 1))) == 0) { // (coop-onepath S3: its own lane at rest, any joiner's; it was player 2's alone)
            g_link.routed[s - 1] = Neutral();
        }
    }
    // swapduel test hook (DC_WORLDS_TEST_STORY_CROSS=1, x-story-role, both copies alike): a Cross every 8 ticks on the game's pad while
    // a dungeon event plays (its text; game.qte_always_win wins its duel), so a row's scene reaches its end.
    static const bool story_cross = TestEnvOn("DC_WORLDS_TEST_STORY_CROSS");
    if (story_cross && mode == GAME_MODE_DUNGEON && BtEventMode != 0 && g_link.tick % 8 < 3) {
        g_link.routed[0].buttons |= kInputCross;
    }
    NetplayTestPad(g_link.tick, g_link.routed[0]);
    // coop-atlacross; coop-six wave 2: every player's presses and last pads alike (at rest, so none, for a player not in the game)
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_player_pressed[k] = pressed[k];
        g_link.previous[k] = g_link.synced[k];
    }

    StripAnswerTaken(); // coop-hookpads
    if (g_link.desync_tick < 0 && g_link.tick >= g_link.resynced_status_until) {
        std::snprintf(g_link.status, sizeof g_link.status, "Linked as %s (player %d)", NetplayShownName(g_link.player).c_str(), g_link.player.n());
    }
}
} // namespace netplay_internal
namespace {

// DC_NETPLAY_LATENCY=1: log each press's way from the pad to the game ("netplay-latency: ...").
bool Latency() {
    static const bool on = TestEnvOn("DC_NETPLAY_LATENCY");

    return on;
}
} // namespace
namespace netplay_internal {

void RttLargestNote(double rtt) {
    COOP_LOCAL_FN(log) static double largest = -1.0;
    COOP_LOCAL_FN(log) static bool   said = false;

    if (!Latency() || said) {
        return;
    }
    if (g_link.tick < 300) {
        largest = std::max(largest, rtt);
        return;
    }
    said = true;
    std::fprintf(stderr, "netplay-latency: the largest round-trip sample to link tick 300: %.0f ms\n", largest);
}
} // namespace netplay_internal
namespace {

// coop-delayrise2: the round trip that counts is that of the players who wait for this copy's pads (-1: not measured yet). The host counted peer 0's
// always, so after a slow player 2 went apart his buttons stayed late until it was back; every other player's counted only while it was in the
// lockstep. Nobody else in it: no trip at all. (An empty set is a pair's catch-up, no lockstep: its one peer's.)
// DC_NETPLAY_MUTATE=delay_counts_gone (twin): peer 0's always, as before.
double PadsRoundTrip(PeerIx px) {
    const double own = PeerRttMs(LinkPeer(px));

    if (!g_link.player.host()) {
        return own < 0.0 ? own : own + g_link.relay_rtt_ms;
    }
    const std::uint8_t copies = CopiesAt(g_link.tick);

    if (copies == 0 || NetplayMutated("delay_counts_gone")) {
        return own < 0.0 ? own : std::max(own, StarSlowestRtt(-1));
    }
    return (copies & ~CopyBit(coop::kHost)) == 0 ? 0.0 : StarSlowestRtt(-1);
}

// The input delay follows the round trip: an input must cross to the other copy (half the round
// trip) before its tick, with one tick to spare (coop-inputdelay: was two; the round trip read on a LAN or one PC, 18 ms, is
// mostly both copies reading the socket once a tick, so one tick to spare covers it). It grows a tick at a time, each tick it wants more:
// a tick that grows gives two frames an input, so each input still goes out in four of the packets'
// last eight (it grew by six, then by three on the next tick, which left the frames of the first
// growth in one packet only: that one lost at link start, both copies waited for each other until the
// link went down, net-lag-300ms-5pct, 2026-10-20). It shrinks a tick after a second of wanting less,
// or after a quarter second while it is more than four ticks over (a shrink only skips reading the pad
// once). The stale_rtt mutation keeps the old five seconds, fast_growth the old six ticks at once.
void AdaptDelay(PeerIx px) {
    // coop-ws5left (train 53's warm red of load-input-drift): a test's RTT spike (DC_NETPLAY_TEST_RTT_SPIKE) lands on its
    // ticks whether or not a round trip was read yet: with none, it is the spike alone (127.0.0.1's own round trip is
    // under a ms). Under load the fixture load's quiet held the first sample past the spike's ticks and the delay never
    // moved. DC_NETPLAY_MUTATE=spike_waits_average (load-input-drift-lateavg~twin): no delay change before a sample, as
    // before. Players set no spike: unchanged for them.
    double own = PadsRoundTrip(px);

    // coop-onesender-open (12-04, a 10% loss link: the arriver's picture stood 50 to 75 ms at a time in its first second): no sample counts while the one who
    // comes says it was slow (QuietSay), so the delay of the one there first stayed at 2 ticks and each late packet of its buttons stood the arriver's picture.
    // It served the join: the pieces' acknowledgements say the trip till a sample does. DC_NETPLAY_MUTATE=served_trip_unknown (twin): none, as before.
    if (own < 0.0 && RootCatch().c.joiner_rests && RootCatch().c.out_pieces.pacer.ack_ms > 0.0 && !NetplayMutated("served_trip_unknown")) {
        own = RootCatch().c.out_pieces.pacer.ack_ms;
    }
    const bool   spike_alone = own < 0.0 && RttSpiked() && !NetplayMutated("spike_waits_average");

    if (!g_link.adaptive || (own < 0.0 && !spike_alone)) {
        return;
    }

    double tick_ms = 1000.0 / dc::platform::ConfigGet().tick_rate;
    // coop-six wave 3 (T11, the star): the host's inputs go to every joiner, so its trip is the slowest joiner's; a joiner's go to the
    // host and on from it, so its trip is its own and the slowest other joiner's (the host's word). Two players: the one peer's.
    double       rtt = (spike_alone ? 0.0 : own) + RttSpikeMs(g_link.tick);
    // coop-inputdelay2: once the others say how early this copy's pads come, the delay is its pads' longest trip of the last one
    // to two seconds (a tick at least: lockstep), never under the round trip's half; the round trip's own margin goes.
    const int    trip = SlackTrip();
    // coop-inputdelay (Jep 11-23): one tick to spare, was two (DC_NETPLAY_MUTATE=delay_floor_three, the twin: two, floor 3)
    int    want = std::clamp((int) std::ceil(rtt / 2.0 / tick_ms) + (Twin3() ? 2 : 1), g_link.least_delay, 30);

    if (trip != kSlackNone && !Twin3()) {
        // coop-paceslack (Jep 11-27): a trip counts up to the round trip's half and one tick to spare, no more. A trip is ticks (the
        // reader's tick less the sender's, one more when the reader waited), so it holds the copies' pace too: while this copy runs
        // behind (a loaded PC), the reader runs ahead on the pads it has and waits at this copy's delay, a trip of the delay and one,
        // and each wait grew the delay a tick with no end (player 2 at 13 ticks on a 3 ms round trip, test_chests under load). A
        // longer delay cannot make up a slower pace, only the network's time. DC_NETPLAY_MUTATE=slack_pace_grows (twin): unbounded.
        const int half = (int) std::ceil(rtt / 2.0 / tick_ms);
        const int counted = NetplayMutated("slack_pace_grows") ? trip : std::min(trip, half + 1);

        // (DC_NETPLAY_MUTATE=slack_no_floor, the floor's twin: 1 tick whatever the trips and the round trip say)
        want = NetplayMutated("slack_no_floor") ? 1 : std::clamp(std::max({counted, half, 1}), 1, 30);
    }

    if (want > g_link.delay) {
        g_link.delay = std::min(want, g_link.delay + 1);
        g_link.shrink_wait = 0;

        static const bool drop = TestEnvOn("DC_NETPLAY_DROP_GROWTH");

        if (drop && g_link.drop_tick < 0) {
            g_link.drop_tick = g_link.tick;
            std::fprintf(stderr, "netplay: test drop of tick %lld's packets (the first delay growth)\n", (long long) g_link.tick);
        }
        std::fprintf(stderr, "netplay: input delay %d ticks at tick %lld (round trip %.0f ms)\n", g_link.delay, (long long) g_link.tick,
                     own); // (coop-six wave 3: the trip it follows; two players: the one peer's, as before)
    } else if (want < g_link.delay && ++g_link.shrink_wait >= ((g_link.delay - want > 4 ? 15 : 60))) {
        g_link.delay--;
        g_link.shrink_wait = 0;
        std::fprintf(stderr, "netplay: input delay %d ticks at tick %lld (round trip %.0f ms)\n", g_link.delay, (long long) g_link.tick,
                     own);
    } else if (want >= g_link.delay) {
        g_link.shrink_wait = 0;
    }
}

// coop-loadcause (2026-11-04): a test's input script reaches the game on the frames a quiet PC gives it. The pad is read
// once a tick, for frame tick + delay, and the delay follows the round trip, which a busy PC sends up (a copy stopped
// 300 ms in a tick reads as a 50 ms round trip on 127.0.0.1). Each growth moved every later press a frame later (the
// frames it passes over keep the last input) and each shrink a frame earlier, its tick reading nothing (a one-frame
// press there was lost). x-p2-lock-cam's floor comes from the Cross at its floor select: delay 3 built the floor its
// check passes on, 4 another, and which one a run got followed the PC's load (train 51 land 8 and 9). So with a script
// installed, frame at gets the script's input from the frame it holds at the link's first delay, read for each frame
// given (two on a growth); on a quiet PC that is the frame the pump applied, as before. Players have no script.
// DC_NETPLAY_MUTATE=script_follows_reads (load-input-drift's twin): the reads as before.
bool ScriptReads() {
    return g_script_frame >= 0 && InputScriptActive() && !NetplayMutated("script_follows_reads");
}
} // namespace
namespace netplay_internal {
GlobalsDump g_globals;
COOP_LOCAL(g_globals, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// coop-fx51a (coordinator 2026-11-05, shortest in ticks: a run's waste is read from its copies' logs, lib\Waste.ps1):
// DC_QA_TICK_MARK=1 stamps every line with the copy's game frame (coop.hpp TestLogFrame) and says each scripted press and
// stick move with the frame it applies on.
bool QaTickMark() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_QA_TICK_MARK"));
    return on;
}

void ScriptPressTrace(const InputPadState &pad, std::int64_t at, std::int64_t tick) {
    static const bool    on = TestEnvOn("DC_NETPLAY_TEST_PRESS_FRAMES");
    COOP_LOCAL_FN(log) static std::uint16_t last = 0;
    COOP_LOCAL_FN(log) static std::uint32_t last_stick = 0x80808080u;

    if (!on && !QaTickMark()) {
        return;
    }
    if ((pad.buttons & ~last) != 0) {
        std::fprintf(stderr, "netplay: test: press %04x on frame %lld (read at tick %lld, delay %d)\n", pad.buttons & ~last,
                     (long long) at, (long long) tick, g_link.delay);
    }
    last = pad.buttons;
    const std::uint32_t stick = (std::uint32_t) pad.left_x << 24 | (std::uint32_t) pad.left_y << 16 | (std::uint32_t) pad.right_x << 8 | pad.right_y;

    if (stick != last_stick && QaTickMark()) {
        std::fprintf(stderr, "netplay: test: stick %08x on frame %lld (read at tick %lld, delay %d)\n", stick, (long long) at,
                     (long long) tick, g_link.delay);
    }
    last_stick = stick;
}

// coop-v03pt2-g9 (Jep 11-30): the script frame a read gives never goes back past one already given. Under an anchor's hold the
// script frame stands still while the link's delay moves, so a shrink below the delay of the last release (script_delay) read
// the frames before the hold again: a press that ended there came back for as long as the shrink lasted (test_daytrans' 17- and
// 23-tick Cross on her pad at a 2 -> 1 shrink in the hold, her talk closed before the day's load; players have no script).
// DC_NETPLAY_MUTATE=script_reads_back (the twin): the frame as the delay puts it, back too.
InputPadState ScriptInputFor(std::int64_t at, std::int64_t tick) {
    // (never past an anchor not yet happened: the lines after it wait for it, coop-anchors)
    std::int64_t read = std::min(g_script_frame + (at - tick) - g_link.script_delay, CoopInputAnchorsLimit());

    if (static const bool back = NetplayMutated("script_reads_back"); !back) {
        read = std::max(read, g_link.script_read);
        g_link.script_read = read;
    }
    InputScriptApply(read);

    InputPadState input = OwnInput(RootCatch(), g_link.player.n());

    input.connected = true;
    return input;
}

// A trace of each copy's inputs and state checksums, with DC_COOP_NETTRACE set, to diff when they part.
void Trace(PeerIx px, const InputPadState &one, const InputPadState &two, std::uint32_t sum) {
    static const bool trace = TestEnv("DC_COOP_NETTRACE") != nullptr;

    if (trace) {
        float angle = NowCamera__3 != nullptr ? NowCamera__3->angle : 0.0f;
        float next = NowCamera__3 != nullptr ? NowCamera__3->next_angle : 0.0f;

        // (coop-fx51a: "here", the floor this copy's worlds take it to be on (CoopWorldsHereFloor), outside the checksum: the
        // fixture fidelity self-test compares it between the copy that saved a state and one that loaded it)
        std::fprintf(stderr, "nettrace %lld p1 %04x %02x%02x p2 %04x %02x%02x state %08x task %d mode %d camera %.4f>%.4f random %08x here %d\n",
                     (long long) g_link.tick, one.buttons, one.left_x, one.left_y, two.buttons, two.left_x, two.left_y, sum, (int) gameTask,
                     (int) mode, angle, next, PortRandState(), CoopWorldsHereFloor());
    }
}
} // namespace
namespace netplay_internal {

// DC_NETPLAY_SAVE_AT=N (the host): on tick N the host writes save 0 as the save screen does. DC_NETPLAY_LOAD_AT=M (the
// host): on tick M the host calls a resync whose state is save 0 read back, so both copies go on from it. Test save
// folders only: these are test variables, which the launchers never set.
// coop-fx51a (Jep, 2026-11-04: no fixed tick waits): DC_NETPLAY_SAVE_AT=loaded: the save on the first link tick after a
// state fixture was put back (StateFileApply), so a test that starts on a fixture saves at its moment, not at a tick count.
std::int64_t g_state_file_applied = -1; // the link tick a state file was last put back on (-1: none)
COOP_LOCAL(g_state_file_applied, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

void SaveLoadHooks(std::int64_t tick) {
    static const char *const  save_spec = TestEnv("DC_NETPLAY_SAVE_AT");
    static const bool         save_on_load = save_spec != nullptr && std::strcmp(save_spec, "loaded") == 0;
    static const std::int64_t save_at = save_on_load ? -1 : TestEnvInt("DC_NETPLAY_SAVE_AT", -1);
    // coop-fx51b (no fixed tick waits): DC_NETPLAY_LOAD_AT=saved: the load once both copies compared in sync after the save
    // and the save data has moved on from it (its checksum no longer the save's), so what the load brings back differs from
    // what both copies have (a joiner that kept its own would show it).
    static const char *const  load_spec = TestEnv("DC_NETPLAY_LOAD_AT");
    static const bool         load_on_save = load_spec != nullptr && std::strcmp(load_spec, "saved") == 0;
    static const std::int64_t load_at = load_on_save ? -1 : TestEnvInt("DC_NETPLAY_LOAD_AT", -1);
    COOP_LOCAL_FN(test) static bool               saved_on_load = false;
    COOP_LOCAL_FN(test) static std::int64_t       checked_at_save = -1; // g_link.checked as the save was written (-1: no save yet)
    COOP_LOCAL_FN(test) static std::uint32_t      saved_sum = 0;        // the save's checksum as written

    if (!g_link.player.host() || SaveData == nullptr) {
        return;
    }

    const bool load_save = save_on_load && !saved_on_load && g_state_file_applied >= 0 && tick > g_state_file_applied;

    if (load_save) {
        saved_on_load = true;
        std::fprintf(stderr, "netplay: test: the fixture was put back at tick %lld: saving on tick %lld\n", (long long) g_state_file_applied,
                     (long long) tick);
    }
    if (tick == save_at || load_save) {
        std::vector<unsigned char> written;
        bool                       saved = SaveSlotWriteNumbered(0, &written);

        // The checksum of the save as written, which a load gives back.
        std::fprintf(stderr, saved ? "netplay: saved at tick %lld to slot 0 (checksum %08x)\n" : "netplay: could not save at tick %lld (checksum %08x)\n",
                     (long long) tick, saved ? SaveSum(written.data()) : SaveSum());
        if (saved) {
            checked_at_save = g_link.checked;
            saved_sum = SaveSum(written.data());
        }
    }

    const bool load_saved = load_on_save && checked_at_save >= 0 && g_link.checked > checked_at_save && SaveSum() != saved_sum;

    // The load itself waits for the resync's state (TakeState), so what both copies take is the save as written.
    if (load_saved) {
        checked_at_save = -1; // (once)
        std::fprintf(stderr, "netplay: test: in sync since the save and its data moved on (checksum %08x, the save's %08x): loading on tick %lld\n",
                     SaveSum(), saved_sum, (long long) tick);
    }
    if (tick == load_at || load_saved) {
        g_link.loaded_tick = tick;
        ResyncCause("test: the host loaded slot 0 (DC_NETPLAY_LOAD_AT)", "SaveLoadTick");
        g_link.resync_tick = tick + g_link.delay + 30;
        std::fprintf(stderr, "netplay: the host loaded slot 0 at tick %lld; both take it at tick %lld\n", (long long) tick,
                     (long long) g_link.resync_tick);
    }
}
} // namespace

void LogPads() {
    FakeSteamPad();

    COOP_LOCAL_FN(log) static int         every = 0;
    COOP_LOCAL_FN(log) static std::string last = "(not yet)"; // so the first look is logged, pads or none

    if (every-- > 0) {
        return;
    }
    every = 120;

    int             count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    std::string     now;

    for (int i = 0; ids != nullptr && i < count; i++) {
        char        one[160];
        const char *name = SDL_GetGamepadNameForID(ids[i]);

        std::snprintf(one, sizeof one, "%s%04x:%04x %s", i ? "; " : "", SDL_GetGamepadVendorForID(ids[i]), SDL_GetGamepadProductForID(ids[i]),
                      name != nullptr ? name : "?");
        now += one;
    }
    SDL_free(ids);

    // coop-nopads: the guard (dcq reds a run whose copy prints it): a joystick no copy made itself, under the test harness.
    if (TestEnv("DC_QA_STOP_FILE") != nullptr) {
        int             sticks = 0;
        SDL_JoystickID *all = SDL_GetJoysticks(&sticks);

        for (int i = 0; all != nullptr && i < sticks; i++) {
            if (!SDL_IsJoystickVirtual(all[i])) {
                const char *name = SDL_GetJoystickNameForID(all[i]);
                std::fprintf(stderr, "nopads: a real controller reached this test copy: %04x:%04x %s\n", SDL_GetJoystickVendorForID(all[i]),
                             SDL_GetJoystickProductForID(all[i]), name != nullptr ? name : "?");
            }
        }
        SDL_free(all);
    }

    if (now != last) {
        last = now;
        std::fprintf(stderr, "netplay: pads: %s (raw HID: hidapi_xbox=%s rawinput=%s)\n", now.empty() ? "none" : now.c_str(),
                     SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX) != nullptr ? SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX) : "default",
                     SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT) != nullptr ? SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT) : "default");
    }
}

// Steam Input: while Steam owns the controllers (this copy runs as Spacewar), the pad Steam reads for us plays as the
// first pad whenever something on it is pressed; otherwise SDL's pads and the keyboard do, as always.
void SteamPadOverride() {
    COOP_LOCAL_FN(own) static bool          set = false;
    COOP_LOCAL_FN(log) static bool          said = false;
    COOP_LOCAL_FN(own) static InputPadState state;
    NetSteamPadState     pad;

    if (NetSteamPad(pad) && pad.input) {
        state = InputPadState{};
        state.connected = true;
        state.buttons = pad.buttons;
        state.left_x = pad.left_x;
        state.left_y = pad.left_y;
        state.right_x = pad.right_x;
        state.right_y = pad.right_y;
        InputSetOverride(0, &state);
        set = true;

        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: steam input plays the first pad (buttons %04x)\n", pad.buttons);
        }
    } else if (set) {
        InputSetOverride(0, nullptr);
        set = false;
    }
}
namespace netplay_internal {
// coop-six wave 4 (4f, item 3): one join per joiner's peer, served at once (a lobby start of six sends five joins within a second: each its own
// catch-up beside the lockstep; only the naming of J goes one at a time, a copy set due at a time).
StarJoin g_sjs[kNetSocketPeers];
COOP_LOCAL(g_sjs, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
