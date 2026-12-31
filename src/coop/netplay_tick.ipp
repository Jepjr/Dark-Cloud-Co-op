// netplay.cpp's part: the frame and NetplayTick. Included by netplay.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

bool g_state_load_pending = TestEnv("DC_STATE_LOAD_AT") != nullptr; // coop-fixtures: a state file still to be put back
COOP_LOCAL(g_state_load_pending, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal

void NetplayFrameStart(PeerIx px) {
    // (the copy's own frames on its lines, linked or apart: the link tick stands still while apart, fx51d 2026-11-05)
    TestLogFrame((long long) dc::app::GameFrameCount());
    g_mode_frames++; // coop-splitcard (PreloadStandStill: after the mode's first frame)
    CoopViewTickStart(); // coop-camflash2: this tick's floor draw not yet made
    GlobalsDumpFrame(); // coop-fx51a: DC_QA_GLOBALS_DUMP
    SplitNoteFront();   // coop-pt3-focusstart: which of the PC's game windows is in front (a controller's Start seats there)
    QaStopSeen();          // coop-qastop (DC_QA_STOP_FILE)
    StateFileFrameStart(px); // coop-stateload
    ServeFrameStart(px);     // coop-serve
    coop::WhereIsFrame();  // coop-whereis: its test lines (DC_COOP_TEST_WHEREIS)
    coop::OwnSoundFrame(); // coop-soundset: its test hooks (DC_COOP_TEST_SOUND_LOAD, DC_COOP_TEST_SOUND_TRACE)
    coop::OwnLookFrame();  // coop-wave4: its test hooks (DC_COOP_TEST_LOOK_SCRAMBLE, DC_COOP_TEST_LOOK_TRACE)
    if (COOP_LOCAL_FN(own) static bool checked = false; !checked) {
        checked = true;
        if (TestEnvInt("DC_NETPLAY_NAT_CHECK", 0) != 0) {
            NatCodecCheck();
        }
    }
    // The hold ends at the first frame in the resync's place itself (a joiner from the title passes a mode on the way, whose
    // one frame let tick 34 run before her town: one tick behind the host for good, 2026-10-26), or after kLoadWaitMs.
    if (g_link.load_hold) {
        COOP_LOCAL_FN(test) static auto held_since = std::chrono::steady_clock::time_point{};

        if (held_since == std::chrono::steady_clock::time_point{}) {
            held_since = std::chrono::steady_clock::now();
        }
        const bool there = RestartTarget(mode, MapNo, selectMapNo) == g_link.resync_target;
        const bool late = std::chrono::steady_clock::now() - held_since > std::chrono::milliseconds(kLoadWaitMs);

        if (there || late) {
            g_link.load_hold = false;
            held_since = {};
            NetplayResyncLoadDone(); // coop-resyncspread
            std::fprintf(stderr, "netplay: resync load done: the lockstep goes on from tick %lld (player %d, %s)\n", (long long) g_link.tick, g_link.player.n(),
                         there ? "in the resync's place" : "the wait ran out");
        }
    }
    TripFrameStart(); // coop-snapshot
    SnapFrameStart(RootCatch(), NetplayHostTakesGroupState() ? PeerIx::Of(PeerOfPlayer(g_link.source)) : px); // coop-snapshot stage 4
    StarJoinFrameStart(); // coop-six wave 4 (4f): a star join's state set, in its own scope

    // coop-floorjoin2 (tests): the frame after the join (NetplayTestShotAfterFrame writes it, outside the frame).
    if (g_shot_walk_after >= 0 && coop::ArrivalWalkPlayer().none()) {
        g_shot_due = g_link.tick + g_shot_walk_after;
        std::fprintf(stderr, "netplay: test: the arrival walk played out by tick %lld: the frame after the join is due at tick %lld\n",
                     (long long) g_link.tick, (long long) g_shot_due);
        g_shot_walk_after = -1;
    }
    if (g_shot_due >= 0 && g_link.up && !RootCatch().c.active && g_link.tick >= g_shot_due) {
        // coop-onher: "%d" in the path is the shot's number (1 the join's, 2 the next catch-up's ...): a later merge's frame
        // no longer writes over the join's.
        COOP_LOCAL_FN(test) static int shot_no = 0;

        g_test_shot = TestEnv("DC_COOP_SHOT_PATH");
        if (const std::size_t at = g_test_shot.find("%d"); at != std::string::npos) {
            g_test_shot.replace(at, 2, std::to_string(++shot_no));
        }
        std::fprintf(stderr, "netplay: test: the frame at tick %lld, after the join, goes to %s\n", (long long) g_link.tick, g_test_shot.c_str());
        // coop-toanvis: model blocks whose meshes were not this copy's own models any more (a state set over a copy that had
        // changed its player), and how many were built again (w-town-apart -P2Follows -HerShotAt).
        std::fprintf(stderr, "draw3d: by the frame after the join: %d draws of a stale model block, %d blocks built again\n", dc::render::Draw3DStaleVisuals(),
                     dc::render::Draw3DRebuiltVisuals());
        // coop-joinvisuals: where the frame before it put the two (the tests' frame checks: her body, his).
        int spots[8];

        CoopScreenSpots(spots);
        std::fprintf(stderr, "coop-debug: screen spots at the shot: player feet (%d %d) head (%d %d), partner feet (%d %d) head (%d %d)\n", spots[0],
                     spots[1], spots[2], spots[3], spots[4], spots[5], spots[6], spots[7]);
        g_shot_due = -1;
    }
}

// coop-natsplit (Jep, 2026-10-28: "if you hit NAT Join you have no way of cancelling that"): a join from the title not yet
// answered (an address, a NAT code or NAT > Steam, punching or on Steam's way) is given up with Circle or Triangle, as the
// entry's back: no more Hellos, Steam shut down (its lobby left), and the title's menu as before the join.
// The join from the title given up (Circle, or a NAT > Steam punch that never got through): back to the title's menu,
// with a note under its line for a while when one is given.
std::string                           g_seat_refused; // coop-refusedpane: why the host refused this seat's window ("": it did not)
COOP_LOCAL(g_seat_refused, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::string                           g_title_note;
COOP_LOCAL(g_title_note, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::chrono::steady_clock::time_point g_title_note_until{};
COOP_LOCAL(g_title_note_until, "this copy's wall-clock timing");
std::deque<PlayedTick>  g_played;                   // the host: the lockstep as played (kHoldBackTicks, all of it while held)
COOP_LOCAL(g_played, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
LinkHeld g_held;
COOP_LOCAL(g_held, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// The lobby's seats on this PC: each one's copy started now, its controller handed over (a window of its own, or a split screen's
// pane: SplitChildEnv). At the game's start (NetplayTick, as it begins hosting) and, mid-game, from the in-game lobby
// (NetplayLobbyHandOffsNow).
std::string g_spawn_join; // coop-sixseats: the address a joining PC's seat copies join (NetplayLocalJoinAddress)
COOP_LOCAL(g_spawn_join, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

const char *NetplayLocalJoinAddress() {
    return g_spawn_join.empty() ? "127.0.0.1" : g_spawn_join.c_str();
}

void SpawnHandOffs() {
    if (!g_handoffs.empty()) {
        for (const HandOff &handoff : g_handoffs) {
            char          why[96];
            // coop-splitscreen: a Split screen seat's copy is a view of this copy's session (its pane, no window)
            if (!handoff.split_session.empty()) {
                SplitChildEnv(handoff.split_session.c_str(), handoff.split_view);
            }
            unsigned long pid = NetplayMutated("local_no_spawn") ? 0
                                                                  : NetplayLocalSpawnHanded(handoff.host_pad, handoff.seat, handoff.pad, handoff.identity, why, sizeof why);
            if (!handoff.split_session.empty()) {
                SplitChildEnv(nullptr, -1);
                std::fprintf(stderr, "netplay: local: seat %d's copy is view %d of split session %s\n", handoff.seat + 1,
                             handoff.split_view, handoff.split_session.c_str());
            }

            if (pid != 0) {
                std::fprintf(stderr, "netplay: local: seat %d's copy started on controller %d (pid %lu)\n", handoff.seat + 1, handoff.pad + 1, pid);
            } else {
                std::fprintf(stderr, "netplay: local: seat %d's copy did not start: %s\n", handoff.seat + 1, NetplayMutated("local_no_spawn") ? "(twin)" : why);
            }
        }
        NetplayLobbyStartedWindow(g_handoffs.front().host_pad);
        g_handoffs.clear();
    }
}

namespace {
// The load profile's pad (DC_COOP_TEST_LOAD_PROFILE): this copy's player's, linked the lockstep's for the tick, else its controller.
unsigned LoadProfilePad() {
    const int player = g_link.up ? g_link.player.n() : 1;
    const int pad = OwnPad(player);
    return g_link.up ? g_link.synced[player - 1].buttons : pad >= 0 ? InputGetPad(pad).buttons : 0u;
}
} // namespace

void NetplayTick() {
    CostScope      cost{g_costs.tick_ms}; // coop-ws5left
    CoopLoadTickBegins(); // coop-dunload: a new tick, no zone load in it yet
    // coop-dunload (a test's: DC_COOP_TEST_LOAD_PROFILE): this copy's control, as the perf log's rule has it
    // (coop-splitcard: none while a split screen's first load holds its card, OwnInput's pad at rest)
    CoopLoadControlTick(SplitFirstLoadCardHeld() ? false
                        : mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? CoopTownRoomModeNow() == 0 : ::GameMode == ED_MODE_WALK)
                        : mode == GAME_MODE_DUNGEON ? gameTask == GAME_TASK_PLAY && BtEventMode == 0
                                                    : false,
                        mode, mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 1000 + CoopTownRoomModeNow() : (int) ::GameMode) : gameTask, LoadProfilePad(),
                        (int) mode * 100000 + (int) MapNo * 100 + (mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? UserStatus->cur_floor + 1 : 0) +
                            (mode == GAME_MODE_EDIT && EdInteriorFlag != 0 ? 50 : 0)); // (+50 inside a house)
    // coop-loadmark: the press marks at the tick's end, every return: a link's lockstep gives this tick's pad in the tick
    struct PressMarks {
        ~PressMarks() { CoopLoadPressTick(LoadProfilePad()); }
    } press_marks;
    // v04 itemsbyid: every bag home through the link's tick, the game step's lent in again at its end, every return
    struct BagsHome {
        BagsHome() { CoopWorldsLendHome(); }
        ~BagsHome() { CoopWorldsLendIn(); }
    } bags_home;
    TickPartsScope parts; // coop-small1b
    if (g_log_hold_tick >= 0 && (g_link.tick >= g_log_hold_tick || NowMs() >= g_log_hold_by)) {
        LogHoldEnd();
    }
    ThereWatch(); // coop-zonegroups
    TickPart("the receiver's start");
    CatchReceiverTick(RootCatch(), RootPeer()); // coop-joinbudget: the joiner's catch-up receiver on or off
    coop::WriteGuardTick(g_link.tick, g_link.player.n(), g_link.up && !RootCatch().c.active); // coop-review1109 (a test's: DC_QA_WRITE_GUARD)
    TickPart("the hooks");
    // coop-joinbudget (a test's): whether this copy's clock keeps the game's pace, once, under DC_COOP_DEBUG (x-floor-join
    // -Seamless's timings: its copies ran unbounded, 200-480 ticks a second, so a catch-up chased a host no player has).
    if (COOP_LOCAL_FN(log) static bool said = false; !said && CoopDebug()) {
        said = true;
        std::fprintf(stderr, "netplay: test: this copy's clock %s\n", ClockUnbounded() ? "runs unbounded" : "keeps the game's pace");
    }
    TestSceneAtJoin(false); // coop-joinfix (a test hook)
    NetplayHelloLogSha();   // coop-buildid
    if (g_link.up) {
        coop::MathStart(g_link.player.joiner()); // coop-detmath
    }
    coop::ActorMenuSync();     // coop-localmenu: this copy's players' menu opens and closes, as commands
    if (COOP_LOCAL_FN(own) static bool quit_handler = false; !quit_handler) { // coop-quittitle (every copy, before any command can come)
        quit_handler = true;
        NetplaySetCommandHandler(kCmdQuit, [](int player, const NetCommand &command, std::int64_t tick) { // (netplay.hpp's int handler)
            if (const coop::MaybePlayer p = coop::PlayerFromWire(player); p.has()) {
                ApplyQuit(p.get(), command, tick);
            }
        });
    }
    QuitAtTitleTick(); // coop-quittitle: the line once this copy, its session over, stands at the title
    // coop-rehost test hook (DC_NETPLAY_TEST_QUIT_ON=regex[>>regex...], l-rehost): once, on the first tick after this copy's
    // log has said those lines (input_anchors.hpp CoopLogEventAdd), its player's Quit Game is sent as the in-game menu's Yes
    // sends it (coop_fullmenu.hpp FullMenuQuitSent): no menu walk, no tick count.
    if (static const char *quit_on = TestEnv("DC_NETPLAY_TEST_QUIT_ON"); quit_on != nullptr && quit_on[0] != '\0') {
        COOP_LOCAL_FN(test) static int  event = CoopLogEventAdd(quit_on);
        COOP_LOCAL_FN(test) static bool sent = false;

        // (DC_NETPLAY_TEST_QUIT_COPIES=<set>, bit player - 1: these copies alone, where every copy's lines are in one log)
        static const int copies = TestEnvInt("DC_NETPLAY_TEST_QUIT_COPIES", 0);

        if (!sent && mode != GAME_MODE_TITLE && (copies == 0 || (copies & CopyBit(g_link.player)) != 0) && CoopLogEventSeen(event)) {
            sent = true;
            std::fprintf(stderr, "netplay: test: Quit Game on its lines (DC_NETPLAY_TEST_QUIT_ON)\n");
            coop::FullMenuQuitSent();
        }
    }
    // coop-testspeed2 (Jep, 2026-10-30): DC_HEADLESS_PACED=alone (headless tests): the game's own pace while this copy plays
    // without its partner (a catch-up join needs the host in real time), as fast as the pair can once both play in lockstep
    // (the lockstep keeps them together). 15 of a day's 22 hours of game rows were paced from start to end.
    // DC_NETPLAY_MUTATE=paced_always is the twin.
    static const char *pace = std::getenv("DC_HEADLESS_PACED");
    static const bool   pace_alone = pace != nullptr && std::strcmp(pace, "alone") == 0;
    COOP_LOCAL_FN(test) static int          paced_now = -1;

    if (pace_alone) {
        // (coop-dropfreeze: a host holding a silent player plays at the game's pace, as alone: the held copy's time is real time)
        // (onepath H6 part 2: alone is alone in its own lockstep, not unlinked: a host apart relaying its host-less group keeps the link,
        // so it ran unbounded alone, hundreds of ticks a second, and a member it served back replayed in sync but never gained on it: her
        // catch-up gave up as he quit. A copy with no other copy in its lockstep plays at the game's pace, a linked group's as fast as it can)
        const bool alone_here = g_link.up && (CopiesAt(g_link.tick) & ~CopyBit(g_link.player)) == 0;
        // (one who comes in is waited for by nobody till it is heard playing: a copy there first that ran flat out ran on ahead of it, and its buttons
        // counted at the latest tick alone, 474 ticks on, which at the game's pace takes a moment)
        bool arriving = false;

        for (const coop::PlayerNum p : coop::Players()) {
            arriving = arriving || (g_link.player != p && NetplayArriverRests(p));
        }
        // (v04 catchupspeed: a group that serves a catch-up plays at the game's pace too: a copy taken back beside the lockstep (a star join, the
        // catchupone answer to its desync) replays the group's ticks as fast as it can, and the group running flat out beside it, ~500 ticks a
        // second, kept it 400 ticks behind at a 100 ms link where a real group's 60 a second is caught in a fraction of a second.
        // DC_NETPLAY_MUTATE=serving_unbounded (twin): flat out while it serves, as before)
        // (coop-hostsilent: a player out as apart through a silence is on the game's pace, its merge back on the wall clock (a 3 s wait for a word
        // of its play apart): its group flat out meanwhile ran thousands of ticks on ahead of it, past any row's ticks, as no real game runs)
        const bool serving = (StarJoinAny() || (RootCatch().c.active && SendsState(RootCatch()))) && !NetplayMutated("serving_unbounded");
        const int  unbounded = NetplayPartnerLinked() && !alone_here && !arriving && !serving && !HoldsAny() && !NetplayTestLaterAwaited() && !ApartSilentOut() && !NetplayMutated("paced_always") ? 1 : 0;

        if (unbounded != paced_now) {
            ClockSetUnbounded(unbounded == 1);
            std::fprintf(stderr, "netplay: test: headless clock %s at tick %lld\n", unbounded ? "unbounded (partner linked)" : "paced (alone)",
                         (long long) g_link.tick);
            paced_now = unbounded;
        }
        // coop-owed1112: the twin's own line, once, when the partner is linked and the clock stays paced (its stop: line, so
        // the twin ends on its mutation instead of running a real-time row to the twin deadline).
        COOP_LOCAL_FN(log) static bool kept_said = false;

        if (!kept_said && unbounded == 0 && NetplayPartnerLinked()) {
            kept_said = true;
            std::fprintf(stderr, "netplay: test: headless clock kept paced with the partner linked (paced_always) at tick %lld\n", (long long) g_link.tick);
        }
    }
    // Test hook (DC_NETPLAY_TEST_ALONE_LOG=1, net-quit): after the link went down, a line each 600 ticks this copy plays
    // on alone, so a test sees it still ticking. coop-quittitle: a value over 1 is the line's interval in ticks (net-quit: 60).
    static const int  alone_every = 600;
    COOP_LOCAL_FN(log) static std::int64_t alone = 0;

    // Local's player 2: asks for a button until it has a controller.
    COOP_LOCAL_FN(own) static bool asked = false;

    if (asked && OwnPad(2) >= 0) {
        asked = false;
        g_notice.text.clear(); // claimed: the prompt goes at once
        std::fprintf(stderr, "netplay: local: player 2's prompt cleared\n");
    }
    if (TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0 && OwnPad(2) < 0) {
        asked = true;
        COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::now();

        if (std::chrono::steady_clock::now() >= next) {
            next = std::chrono::steady_clock::now() + std::chrono::seconds(4);
            SetNotice("Player 2: press any button on your controller");
        }
    }
    // NAT code, hosting at the title: the socket is open but the link is not reading it yet; read it here, so STUN's
    // answer (the code to show) comes in. (A Hello read here is lost; the joiner sends them again.)
    // coop-lobby: so too the host's lobby, whose guests' messages are read here (coop_lobby.hpp).
    if ((g_nat == 1 || coop::lobby::Listening()) && !g_link.started) {
        alignas(8) unsigned char scratch[2048];
        int                      got;

        while ((got = NetSocketReceive(scratch, sizeof scratch)) > 0) {
            std::uint32_t magic = 0;

            if (got >= 8) {
                std::memcpy(&magic, scratch, 4);
                coop::lobby::Receive(magic, scratch, got);
            }
        }
    }
    coop::lobby::NetTick();

    // NAT code, hosting: towards the friend's mapped address until the link is up, so this router lets their Hello in.
    NatSteamTick(RootPeer());
    NatCodeWaitTick();
    if ((g_nat == 1 || g_nat == 3) && !g_nat_friend.empty() && !g_link.up) {
        COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::now();
        COOP_LOCAL_FN(log) static bool said = false;
        auto        now = std::chrono::steady_clock::now();

        if (now >= next) {
            const std::size_t colon = g_nat_friend.rfind(':');

            next = now + std::chrono::milliseconds(250);
            NetSocketPunch(g_nat_friend.substr(0, colon).c_str(), std::atoi(g_nat_friend.c_str() + colon + 1));
            if (!said) {
                said = true;
                std::fprintf(stderr, "netplay: nat: punching towards %s\n", g_nat_friend.c_str());
            }
        }
    }
    PunchLogTick(RootPeer());
    PartnerLogTick(); // coop-partnerlog: this copy's log to the other PC

    NetSteamPump();
    SteamPadOverride();
    LogPads();

    if (!g_link.started) {
        // The link starts on the first tick the game is in a town or a dungeon (a jump, or a save
        // loaded), never at the title or its menus.
        if (Settings().netplay == 0) {
            g_link.started = true;
            return;
        }
        if (!g_seat_refused.empty()) { // coop-refusedpane: it joins no more, and hosts nothing
            return;
        }

        // One client: Join picked (with an address) makes this copy player 2; a town or a dungeon first, player 1.
        if (Settings().one_client && g_role == 0) {
            // Test hook (DC_NETPLAY_TEST_JOIN=address): join at once, as Join with that address typed would (a test
            // that must not drive pad 1 with an input script, whose override hides the live keyboard).
            static const char *test_join = TestEnv("DC_NETPLAY_TEST_JOIN");

            if (test_join != nullptr && !g_join_picked && (NetplayTestTurn() == '\0' || NetplayTestTurn() == 'j')) {
                g_join_peer = test_join;
                g_join_picked = true;
                std::fprintf(stderr, "netplay: test: joining at %s without the menu\n", test_join);
            }

            if (g_join_picked) {
                g_role = 2;
                std::fprintf(stderr, "netplay: one client: joining player 1 at %s\n", g_join_peer.c_str());
            } else if (mode == GAME_MODE_DUNGEON || mode == GAME_MODE_EDIT) {
                g_role = 1;
                // Test hook DC_NETPLAY_TEST_NOTICE=text: that notice now (a frame of the notice's drawing).
                if (const char *notice = TestEnv("DC_NETPLAY_TEST_NOTICE")) {
                    SetNotice(notice);
                }
                std::fprintf(stderr, "netplay: one client: hosting as player 1; this PC's address %s\n",
                             NetSocketLocalAddress()[0] != '\0' ? NetSocketLocalAddress() : "unknown");
                // Over Steam too, when steam_api64.dll and Steam are there: a friends-only lobby a friend joins.
                // Over Steam only when Host > Steam picked it (g_host_via 2); otherwise Steam is never touched. Test hook
                // DC_NETPLAY_TEST_HOST=steam: as if Host > Steam was picked (a host that --jumps past the title).
                if (!NetplayMutated("no_steam_lobby") && (g_host_via == 2 || g_host_via == 5 || NetplayMutated("steam_always"))) {
                    NetSteamHost(kSteamTag);
                } else {
                    std::fprintf(stderr, "netplay: one client: hosting by IP only (no Steam lobby)\n");
                }

                // The lobby's Multi screen seats: each one's window now, its controller handed over (Jep, 2026-11-01: no
                // second window until the lobby is settled and calls for it).
                SpawnHandOffs();
                // Local without a lobby (a host that --jumps past the title): player 2's copy, joining this one on
                // 127.0.0.1. Never after a lobby: only its start opens a window, for the seats that asked.
                if (g_host_via == 3 && !g_lobby_spawned && !g_lobby_hosts) {
                    char          why[96];
                    unsigned long pid = NetplayMutated("local_no_spawn") ? 0 : NetplayLocalSpawn(g_local_pad, why, sizeof why);

                    if (pid != 0) {
                        std::fprintf(stderr, "netplay: local: player 2's copy started (pid %lu)\n", pid);
                    } else {
                        std::fprintf(stderr, "netplay: local: player 2's copy did not start: %s\n", NetplayMutated("local_no_spawn") ? "(twin)" : why);
                    }
                }
            } else {
                return;
            }
        }

        // Player 2 with the main menu's Join (DC_NETPLAY_JOIN_MENU): the link starts when Join is
        // picked, and nowhere else.
        const bool join_menu = JoinMenu();

        if (join_menu ? !g_join_picked : mode != GAME_MODE_DUNGEON && mode != GAME_MODE_EDIT) {
            return;
        }

        g_link.started = true;
        g_link.dead = false; // coop-hostdead: a join refused by one host says nothing of the next (its Listen did nothing for good)

        if (!Open(RootPeer())) {
            g_link.dead = true;
            std::snprintf(g_link.status, sizeof g_link.status, "Link failed");
            return;
        }
        // coop-session: player 1 hosts, player 2 joins (from its title's Join, or told the host's address).
        NetSessionTo(g_link.player.host() ? NetSession::Hosting : NetSession::Joining, join_menu ? "Join picked" : "the link opened");

        // Joined from the menu: it listens at once, the menu still up, until the host answers; the host's
        // state then brings this copy to the host's place. Two copies told each other's address wait a
        // minute for each other here, so copies launched together start on the same tick; a host told no
        // address plays on and listens at once.
        if (join_menu) {
            g_link.listening = true;
            g_link.hello_due = std::chrono::steady_clock::now();
            std::snprintf(g_link.status, sizeof g_link.status, "Joining player 1 at %s...", Settings().peer.c_str());
            std::fprintf(stderr, "netplay: joining player 1 from the main menu (mode %d)\n", (int) mode);
        } else if ((NetSocketLearnsPeer() || !Handshake(RootPeer())) && !g_link.dead) {
            g_link.listening = true;
            g_link.hello_due = std::chrono::steady_clock::now();

            if (std::strncmp(g_link.status, "Link refused", 12) != 0) {
                SetWaiting(RootPeer(), g_link.status, sizeof g_link.status, g_link.player.n());
            }
        }
    }

    TickPart("the link's set-up");
    JoinCancelTick(RootPeer()); // coop-natsplit
    NatLostTick();    // coop-natonly
    TickPart("CoopWorldsTick");

    // coop-worlds (apart from a catch-up, as the host recorded it). coop-floorsnap: nor while this copy still awaits the host's
    // state: a joiner knows its join is a catch-up only from the first chunk, and took the ticks before it as the merge held,
    // then "did not hold" as the catch-up began and went apart again mid-catch-up (w-floor-pick, 2026-10-24).
    // coop-six wave 4 (4f, item 6): but a star join's replay is of a game that ran linked on the host (its group plays on beside the
    // catch-up, its worlds up): from the host's state set's apply the joiner's worlds are up through it too (its link still awaits
    // the sync till J), as NetplayPartnerLinked keeps player 2 present. Down, a town left "not together" on the joiner alone (its time
    // of day's scene in retail's event mode, 14, where the group's ran in its world slot in the walk: OUT OF SYNC at J's first
    // compares, the town modes 0e against 01). DC_NETPLAY_MUTATE=star_replay_apart (twin): down through it, as for two players.
    const bool star_replay = g_link.up && RootCatch().c.active && RootCatch().c.star_join && RootCatch().s.applied && !NetplayMutated("star_replay_apart");

    NetplayOwnOptionsApart(); // coop-fishjoin
    CoopWorldsTick(g_link.up && (star_replay || (!RootCatch().c.active && !g_link.awaiting_sync)), g_link.tick);
    CommandsLand(RootPeer()); // coop-cmdqueue
    NetplayTestSwapInCatchup(g_link.tick); // coop-mergeload (a test's: DC_COOP_TEST_P1_SWAP_IN_CATCHUP)

    PreloadStandStill(RootPeer()); // coop-splitcard: a pane's window, its load of the host's checkpoint done: still till linked
    if (!g_link.up && g_link.listening) {
        TickPart("Listen");
        Listen(RootPeer());
    }
    SilentApartTick(); // coop-hostsilent
    ApartWatch(); // coop-missedstop
    StallNoticeTick(); // coop-hostsilent (R5)

    TickPart("HoldBudgetForJoin");
    HoldBudgetForJoin();
    TickPart("apart");

    if (!g_link.up) {
        if (Catchup(RootCatch()) && g_link.listening && !g_link.dead) {
            TestExit();
            SoloTick(RootPeer());
        }

        return;
    }

    // (coop-shotthread: the joiner's replay time outside this tick, from the end of the last one)
    if (RootCatch().c.active && !SendsState(RootCatch()) && RootCatch().so.on && RootCatch().c.replay_left != std::chrono::steady_clock::time_point{}) {
        RootCatch().c.replay_rest_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - RootCatch().c.replay_left).count();
    }
    TickPart("the catch-up");
    {
        // (coop-zonegroups: the host taking a group's state: its leader's peer, whichever it is. He answered peer 0's player, and was never in)
        [[maybe_unused]] const PeerIx px = PeerIx::Of(NetplayHostTakesGroupState() ? PeerOfPlayer(g_link.source) : RootPeer().k());

        if (RootCatch().c.active && !(SendsState(RootCatch()) ? CatchHostTick(px) : CatchJoinTick(px))) {
            return;
        }
    }
    TickPart("the lockstep tick");

    // coop-stable1: the resync's load (see Link::load_hold): no tick until this copy's new mode runs its first frame.
    if (g_link.load_hold) {
        Receive(RootCatch(), RootPeer());
        return;
    }

    std::int64_t tick = g_link.tick;

    // R1 step 3: a joiner linked at the start plays no tick 0 before the host's start set (StartSetWait, netplay_wire.cpp).
    if (tick == 0 && !StartSetWait(RootPeer())) {
        return;
    }

    // The host holds a resync back while it is somewhere a resync cannot send both copies (the title,
    // the opening, a loading screen), deciding it early enough that the joiner hears before the tick.
    if (Leads() && g_link.resync_tick >= 0 && tick >= g_link.resync_tick - g_link.delay - 10 && tick < g_link.resync_tick &&
        RestartTarget(mode, MapNo, selectMapNo) < 0) {
        std::fprintf(stderr, "netplay: resync postponed at tick %lld: the host is in mode %d, map %d\n", (long long) tick, (int) mode,
                     (int) MapNo);
        g_link.resync_tick = tick + g_link.delay + 60;
        ResyncCause("postponed: the host had no town or dungeon", "NetplayTick");
    }

    // coop-resyncspread: once a frame till every copy holds the host's state; meanwhile no tick, and the mode holds (NetplayResyncHoldsFrame)
    if (tick == g_link.resync_tick) {
        const int went = Resync(RootPeer());

        // (a test's unbounded clock: a held frame at the game's pace, not thousands a second; a frame's own pace does it in play)
        if (went == 0 && ClockUnbounded()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if (went <= 0) {
            return;
        }
    }

    // The state as this tick starts, before either copy's input for it (not on a resync tick, which
    // is taken before both copies leave for the same map).
    // coop-p2absent: test hook (DC_NETPLAY_TICK_TRACE=N): the first N ticks after a resync.
    static const int tick_trace = TestEnvInt("DC_NETPLAY_TICK_TRACE", 0);
    // coop-p1follows: DC_NETPLAY_TICK_TRACE_LINK=N: the first N ticks of every link too (a catch-up merge is no resync).
    static const int link_trace = TestEnvInt("DC_NETPLAY_TICK_TRACE_LINK", 0);

    if ((tick_trace > 0 && g_link.resynced_at >= 0 && tick > g_link.resynced_at && tick <= g_link.resynced_at + tick_trace) ||
        (link_trace > 0 && tick > 0 && tick <= link_trace)) {
        TickTrace(tick, "");
    }

    ApplyRecordedCommands(RootPeer(), "as a lockstep tick starts"); // coop-stabfix1 (none left by now: a fallback)
    // coop-joinnextproof test hook (DC_NETPLAY_TEST_STALL_BEFORE_NEXT=ms): a joiner's copy, 5 ticks before the first copy set change it
    // will apply, stops ms once: the host plays on past it (up to the held delay) and names the next join, whose change this copy then holds
    // with its own still to come (coop-joinnext's case: a copy a few ticks behind the host as two joins close). (R1 step 2: the change is the
    // host's command on a frame of its already here, a transport read; a test's alone.)
    if (static const int stall = TestEnvInt("DC_NETPLAY_TEST_STALL_BEFORE_NEXT", 0); stall > 0 && !g_link.player.host()) {
        COOP_LOCAL_FN(test) static bool stalled = false;
        const Slot &ahead = PadSlot(coop::PlayerNum{1}, tick + 5);

        if (!stalled && ahead.frame == tick + 5 && ahead.command.kind == kCmdMembers) {
            stalled = true;
            std::fprintf(stderr, "netplay: test: this copy stops %d ms at tick %lld, 5 before the host's change of the copies on tick %lld\n", stall,
                         (long long) tick, (long long) (tick + 5));
            std::this_thread::sleep_for(std::chrono::milliseconds(stall));
        }
    }
    TestTickDump(tick, "lockstep"); // coop-houseexit (tests)

    // coop-replaysums: while a star join records, every tick's sum goes into its recording (a join's window is a few dozen ticks, often
    // with no checksum tick in it: the six-player start's joins at 37 and 51 parted at 60 unnamed)
    // Test hook (DC_NETPLAY_TEST_PARTS_TICKS=<from>-<to>; coop-replaygap): every copy in the lockstep says, at each tick of the range, its sum's
    // stage parts, its copy set and players 3-6's agreed pads, so the first tick a copy parts on can be named (a checksum tick's dump is 60 late).
    if (COOP_LOCAL_FN(test) static long long parts_from = -2, parts_to = -1; parts_from != -1) {
        if (parts_from == -2) {
            parts_from = -1;
            if (const char *range = TestEnv("DC_NETPLAY_TEST_PARTS_TICKS"); range != nullptr) {
                std::sscanf(range, "%lld-%lld", &parts_from, &parts_to);
            }
        }
        if (parts_from >= 0 && tick >= parts_from && tick <= parts_to) {
            const std::uint32_t sum = Checksum();

            TestPartnerTick(tick, "lockstep");
            std::fprintf(stderr, "netplay: test: tick parts %lld (player %d): sum %08x stages %08x %08x %08x; copies %02x (next %02x from %lld) seats %08x bag2 %08x "
                                 "members %08x; pads 3-6 %04x/%d/%d %04x/%d/%d %04x/%d/%d %04x/%d/%d\n",
                         (long long) tick, g_link.player.n(), sum, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], (unsigned) CopiesAt(tick),
                         (unsigned) MembersNext(), (long long) MembersNextFrom(), g_parts.seats, g_parts.p2_bag, g_parts.menus,
                         (unsigned) g_link.synced[2].buttons, (int) g_link.synced[2].left_x, (int) g_link.synced[2].left_y, (unsigned) g_link.synced[3].buttons,
                         (int) g_link.synced[3].left_x, (int) g_link.synced[3].left_y, (unsigned) g_link.synced[4].buttons, (int) g_link.synced[4].left_x,
                         (int) g_link.synced[4].left_y, (unsigned) g_link.synced[5].buttons, (int) g_link.synced[5].left_x, (int) g_link.synced[5].left_y);
            // (coop-p2body: and stage 1's carried parts and every part of stage 2, so the line names the field a copy parts on)
            std::string carried;

            for (int c = 0; c < CarriedCount() && c < 16; c++) {
                char one[48];

                std::snprintf(one, sizeof one, "%s%s %08x", c == 0 ? "" : ", ", CarriedName(c), g_parts.carried[c]);
                carried += one;
            }
            std::fprintf(stderr, "netplay: test: tick parts %lld (player %d): rand %08x task %d; carried: %s\n", (long long) tick, g_link.player.n(), g_parts.rand,
                         g_parts.task, carried.c_str());
            ReplayStageTwoSay(tick, "lockstep");
        }
    }
    if (tick > 0 && tick % kChecksumTicks != 0 && StarJoinRecording()) {
        StarJoinRecordSum(tick, Checksum());
        TestPartnerTick(tick, "host");
    }
    if (tick > 0 && tick % kChecksumTicks == 0 && tick != g_link.resynced_at) {
        std::uint32_t sum = Checksum();
        int           slot = (int) ((tick / kChecksumTicks) % 8);

        StarJoinRecordSum(tick, sum); // coop-replaysums
        // Test hook (DC_NETPLAY_TEST_PARTS_EVERY=1; coop-replayseats): every copy says its sum's parts at every checksum tick, so the copies'
        // lines can be diffed whichever one finds the desync (only the finder dumps its own)
        if (static const bool parts_every = TestEnvOn("DC_NETPLAY_TEST_PARTS_EVERY"); parts_every) {
            std::fprintf(stderr, "netplay: test: parts at tick %lld (player %d): sum %08x stages %08x %08x %08x; seats %08x town modes %08x menus %08x present %08x; "
                                 "town (%a %a %a) partner out (%a %a %a) save %08x bag2 %08x members %08x pond %08x fish %08x\n",
                         (long long) tick, g_link.player.n(), sum, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], g_parts.seats, g_parts.town_modes,
                         g_parts.in_menu, g_parts.present, g_parts.town[0], g_parts.town[1], g_parts.town[2], g_parts.partner_out[0], g_parts.partner_out[1],
                         g_parts.partner_out[2], g_parts.save, g_parts.p2_bag, g_parts.menus, g_parts.pond, g_parts.fish_pools);
        }

        g_link.sums_frame[slot] = tick;
        g_link.sums[slot] = sum;
        g_parts_at[slot] = g_parts;
        g_parts_tick[slot] = tick;
        g_status_at[slot] = g_status;
        g_floor_at[slot] = g_floor_text;
        g_save_at[slot] = g_save_bytes;
        HoldRegAt(slot, tick); // coop-desyncreg
        g_link.last_checksum_frame = tick;
        g_link.last_checksum = sum;
        SumLog(tick, sum); // coop-six (tests)
        // coop-six6 test hook (DC_NETPLAY_TEST_PARTS_ALL=1): every copy's parts at each checksum as it is taken (the out-of-sync line's, which
        // only the copy that finds a difference says), so a star joiner's can be set beside the group's at the same tick
        if (static const bool parts_all = TestEnvOn("DC_NETPLAY_TEST_PARTS_ALL"); parts_all) {
            std::fprintf(stderr, "netplay: test: all parts at tick %lld: sum %08x random %08x player (%a %a %a) partner (%a %a %a) monsters %08x status %08x save %08x "
                                 "stages %08x %08x %08x floor %08x hits %08x shots %08x menus %08x\n",
                         (long long) tick, sum, g_parts.rand, g_parts.player[0], g_parts.player[1], g_parts.player[2], g_parts.partner[0], g_parts.partner[1],
                         g_parts.partner[2], g_parts.monsters, g_parts.status, g_parts.save, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], g_parts.floor,
                         g_parts.hits, g_parts.shots, g_parts.menus);
        }
    }

    NetplayTestTick(RootPeer(), tick);
    SaveLoadHooks(tick);

    AdaptDelay(RootPeer());

    // The input read now is for frame tick + delay. Each frame gets one input, from the copy that owns
    // it, so the delay can change on one copy alone: when it grows, the frames it passes over keep the
    // last input; when it shrinks, nothing is read until the frames already given are passed.
    std::int64_t frame = tick + g_link.delay;

    if (frame > g_link.newest && !HeldSkipsInput(frame)) { // (coop-dropfreeze: a held copy reads none till the host's release)
        // (coop-bots: a bot's copy plays its bot past any input script: the script brought it to the link, its pads are the bot's)
        const bool    scripted = ScriptReads() && !coop::BotPlays();
        InputPadState input = scripted ? ScriptInputFor(frame, tick) : OwnInput(RootCatch(), g_link.player.n());

        // coop-hookpads: a test's ready answer as this player's own press, in the frame the lockstep takes (once: OwnInput's other readers
        // took it for nothing and the press was lost, or gave it twice)
        input.buttons |= CoopWorldsTestAnswerPress(g_link.player.n());

        // coop-inputdelay2: a press begun on the tick a shrink skipped (no frame to give it) comes now, one frame at least, so a
        // tap that short is not lost. DC_COOP_MUTATE=shrink_drops_press (the twin): lost, as before.
        input.buttons |= g_link.carry;
        g_link.carry = 0;
        CoopWorldsAlongPadMade(g_link.player, input.buttons); // (coop-sixback: a go-along answer in flight)
        // coop-wave3: the steer row, read once for every frame this read fills (the camera as this copy's player sees it now)
        const std::int32_t steer = OwnSteer(g_link.player == coop::PlayerFromWire(g_game_pad_player) ? 0 : 1);

        input.connected = true;
        input.steer = steer;
        // coop-wave3 test hook (DC_COOP_TEST_CAMERA_TURN=1): the tick this copy's right stick first leaves the centre, as read
        static const bool turn_trace = TestEnvOn("DC_COOP_TEST_CAMERA_TURN");
        COOP_LOCAL_FN(log) static bool       turn_said = false;

        if (turn_trace && !turn_said && input.right_x != kInputAxisCentre) {
            turn_said = true;
            std::fprintf(stderr, "coop-wave3: test: player %d's right stick read at link tick %lld (for tick %lld, input delay %d)\n",
                         g_link.player.n(), (long long) tick, (long long) frame, (int) g_link.delay);
        }

        if (Latency() && (input.buttons & ~g_link.last_input.buttons) != 0) {
            g_link.presses[frame % 16] = Link::Press{tick, frame, std::chrono::steady_clock::now()};
        }

        for (std::int64_t at = g_link.newest + 1; at <= frame; at++) {
            Slot &slot = g_link.local[at % kRing];

            slot.frame = at;
            slot.pad = at == frame ? input : scripted ? ScriptInputFor(at, tick) : g_link.last_input;
            slot.pad.steer = steer; // coop-wave3
            // coop-localmenu: one a frame, in the order queued (coop-joinresend: none on a frame that does not count yet, a joiner's at rest)
            slot.command = at >= g_link.live_from[g_link.player.get().slot()] ? TakeQueuedCommand(at) : NetCommand{};
            StarJoinTestCommandAt(at, slot.command); // (tests: DC_NETPLAY_TEST_STAR_J_COMMAND)
            if (slot.command.kind != kCmdNone && g_test_command_placed_tick < 0 && NetplayStateFileChecked()) {
                g_test_command_placed_tick = tick; // (coop-dropfreeze2: DC_NETPLAY_TEST_FREEZE=command's tick)
            }
            ScriptPressTrace(slot.pad, at, tick);
            SeatsFill(at); // coop-six wave 2b (tests)
        }

        if (scripted) {
            InputScriptApply(g_script_frame); // (the pad as the pump left it, for the rest of the frame)
        }

        g_link.newest = frame;
        g_link.last_input = input;

        // Once a second while linked: how many ticks this copy's own pad held a button or a stick off centre,
        // and where the partner stands, so a log shows whether this PC's controller (or keyboard) plays.
        COOP_LOCAL_FN(log) static int held = 0, ticks = 0;
        COOP_LOCAL_FN(log) static std::uint16_t last_held = 0;
        bool       stick = std::abs((int) input.left_x - 128) > 40 || std::abs((int) input.left_y - 128) > 40;

        if (input.buttons != 0 || stick) {
            held++;
            last_held = input.buttons;
        }

        if (++ticks >= 60) {
            float town[4] = {};
            int   member = -1;
            bool  in_town = mode == GAME_MODE_EDIT && coop::TownPartnerShown(town, &member);

            std::fprintf(stderr, "netplay: input: player %d's own pad held %d/60 ticks (buttons %04x); partner %d at (%.1f, %.1f)\n",
                         g_link.player.n(), held, last_held, in_town ? member : g_parts.partner_chara, in_town ? town[0] : g_parts.partner[0],
                         in_town ? town[2] : g_parts.partner[2]);
            // coop-localfix (DC_COOP_DEBUG): on a floor, whether the game draws its player (Toan on P2's screen after a join).
            if (mode == GAME_MODE_DUNGEON && CoopDebug()) {
                std::fprintf(stderr, "netplay: floor player draw: visible %d, event draw %d, chara %d\n", (int) BtActStatus.player_visible,
                             (int) EdEventInfo.player_draw, UserStatus != nullptr ? (int) UserStatus->cur_chara : -1);
            }
            held = ticks = 0;
        }
    } else if (frame <= g_link.newest && !ScriptReads() && !HeldSkipsInput(frame) && !coop::Mutated("shrink_drops_press")) {
        // coop-inputdelay2: a shrink's tick: no frame to give, but the pad is read, and what it first presses is kept for the next
        const InputPadState skipped = OwnInput(RootCatch(), g_link.player.n());

        g_link.carry |= (std::uint16_t) (skipped.buttons & ~g_link.last_input.buttons);
        if (g_link.carry != 0) {
            std::fprintf(stderr, "netplay: test: a shrink's tick %lld read %04x newly pressed: kept for the next frame\n", (long long) tick,
                         (unsigned) g_link.carry);
        }
    }

    // coop-apartsync test hook DC_NETPLAY_TEST_BLACKOUT=synced:MS: the network cuts out for MS (as a router dropping out does) on the tick the
    // link's first checksum after a state file's load is taken (NetplayStateFileChecked: a row's fixture, alike on every copy): longer than
    // the wait's timeout, the link goes down with the copies playing on. (Item 10 took its reading away with its rows; main's coop-netrejoin
    // row test_three_players_all_link_again uses it again: its synced form alone, as main has it.)
    static const char *const blackout = TestEnv("DC_NETPLAY_TEST_BLACKOUT");
    COOP_LOCAL_FN(test) static bool blackout_done = false;

    if (blackout != nullptr && !blackout_done && std::strncmp(blackout, "synced:", 7) == 0 && NetplayStateFileChecked()) {
        blackout_done = true;
        std::fprintf(stderr, "netplay: test: the network cuts out at link tick %lld (the fixture's first compare)\n", (long long) tick);
        NetSocketBlackout(std::atoi(blackout + 7));
    }
    // (coop-silencehold's rows, main bab538d3: its T:MS form again, item 10 having kept synced alone: at link tick T, for MS, on the copy that sets it)
    long long blackout_at = -1;
    int       blackout_ms = 0;

    if (blackout != nullptr && !blackout_done && std::strncmp(blackout, "synced:", 7) != 0 &&
        std::sscanf(blackout, "%lld:%d", &blackout_at, &blackout_ms) == 2 && tick >= blackout_at) {
        blackout_done = true;
        std::fprintf(stderr, "netplay: test: the network cuts out at link tick %lld\n", (long long) tick);
        NetSocketBlackout(blackout_ms);
    }
    // coop-silencehold test hook DC_NETPLAY_TEST_PAUSES=T:MS:EVERY:N: from link tick T this copy's network pauses MS (both ways), N times, EVERY ticks
    // apart: a link that pauses (a Wi-Fi scan), which its silence time learns.
    static const char *const pauses = TestEnv("DC_NETPLAY_TEST_PAUSES");
    COOP_LOCAL_FN(test) static int pauses_done = 0;
    long long                      pause_at = -1;
    int                            pause_ms = 0, pause_every = 0, pause_n = 0;

    if (pauses != nullptr && std::sscanf(pauses, "%lld:%d:%d:%d", &pause_at, &pause_ms, &pause_every, &pause_n) == 4 && pauses_done < pause_n &&
        tick >= pause_at + (long long) pauses_done * pause_every) {
        pauses_done++;
        std::fprintf(stderr, "netplay: test: the network pauses %d ms at link tick %lld (%d of %d)\n", pause_ms, (long long) tick, pauses_done, pause_n);
        NetSocketBlackout(pause_ms);
    }

    FreezeTest(tick);
    CopiesCommit(RootPeer(), tick); // coop-six wave 3 (T5): a set of copies due from this tick on

    {
        CostScope sent{g_costs.send_ms}; // coop-ws5left
        CatchSend(RootCatch(), RootPeer()); // the last blob, until the joiner holds it
        // (coop-redsB test hook DC_NETPLAY_TEST_START_SET_LOST=1: the host's first packet of tick 0 never sent, as one dropped by a copy still linking)
        if (static const bool lost = TestEnvOn("DC_NETPLAY_TEST_START_SET_LOST"); lost && tick == 0 && g_link.start_hold_ms > 0) {
            std::fprintf(stderr, "netplay: test: the start set's first packet is lost\n");
        } else {
            Send(RootCatch(), RootPeer());
        }
        StartHold(RootCatch(), RootPeer(), tick); // coop-v04-firsttick
        // coop-joinpads (12-03): a joiner plays the group's pads from its J on, some as old as the input delay and older than a packet's newest
        // kResend on a slow link: they went only once someone waited, so it stood 1.2 s at J and the group then stood for it. While its own pads
        // don't count yet the older ones go too, a packet a tick. DC_NETPLAY_MUTATE=join_pads_newest (twin): the newest alone, as before.
        for (const coop::PlayerNum p : coop::Players()) {
            if (g_link.player != p && (MembersNowAndNext() & CopyBit(p)) != 0 && g_link.live_from[p.slot()] > tick && !NetplayMutated("join_pads_newest")) {
                const std::int64_t back = 1 + tick % (g_link.delay / kResend + 2);

                Send(RootCatch(), RootPeer(), std::max<std::int64_t>(0, g_link.newest - back * kResend));
                // (coop-neverwait: one that starts seconds late needs them all, a lost one too: a second packet a tick goes through them from its J on)
                if (const std::int64_t since = tick - (g_link.live_from[p.slot()] - JoinRoom()); since > 60) {
                    Send(RootCatch(), RootPeer(), std::max<std::int64_t>(0, g_link.newest - (1 + tick % ((since + g_link.delay) / kResend + 1)) * kResend));
                }
                break;
            }
        }
    }

    InputPadState theirs = Neutral();
    InputPadState ours = Neutral();
    NetCommand    their_command;
    NetCommand    our_command;

    // coop-dropfreeze: the host's holds go on (each held player's check-in, record, rest relayed, release); a held copy plays the
    // host's hold instead of the wait: hold_play 2 (or 3, heard in this tick's wait).
    int hold_play = 0;

    if (tick >= g_link.first_delay) {
        bool down = false;

        if (!HoldsTick(RootPeer(), tick)) {
            return;
        }
        if (HeldTick(RootPeer(), tick, down)) {
            hold_play = 2;
        } else if (down) {
            return;
        }
    }

    const auto wait_start = std::chrono::steady_clock::now();
    g_wait_began = wait_start; // (coop-dropfreeze2: StarWaitStep's Busy bound)
    LinkCheck  wait_check; // coop-falsedrop: this wait's check-in on the other's silence

    if (tick >= g_link.first_delay && hold_play == 0) {
        auto start = wait_start;
        auto resent = start;
        auto pumped = start;
        LinkWaitScope waiting; // (coop-talkhold: while it waits here its Busy says so, kBusyWaitingLink)
        int  limit = tick == g_link.first_delay ? FirstWaitMs() : kWaitMs;
        LinkCheck &check = wait_check;
        LinkCheck star_checks[coop::kMaxPlayers]; // coop-six wave 3 (T9): each star joiner's, by player (peers trade places)
        bool      first_pass = true;              // coop-inputdelay2: a pad read after the first pass stalled this tick
        // v03pt2 G9e: this copy's own pauses in this wait (a look at the socket more than 20 ms after the last: its thread not run, a loaded
        // PC), for the talking hold's line, so a reader tells its own stall from the other's silence.
        auto      looked = start;
        long long own_paused_ms = 0;

        for (;;) {
            g_slack.waiting = !first_pass;
            first_pass = false;
            if (const auto at = std::chrono::steady_clock::now(); at - looked > std::chrono::milliseconds(20)) {
                own_paused_ms += std::chrono::duration_cast<std::chrono::milliseconds>(at - looked).count();
                looked = at;
            } else {
                looked = at;
            }
            Receive(RootCatch(), RootPeer());
            g_slack.waiting = false;
            HostlessDropsDue(RootCatch(), RootPeer(), tick); // (before PadsHave: a member gone is waited for no more)

            HoldsServe(); // coop-stall015: a held copy gets the record it lacks while this copy waits (its release tick's pads)
            if (NetplayHeldReplaying() || g_held.cannot) { // coop-dropfreeze: the host held this copy while it waited
                hold_play = 3;
                break;
            }
            const bool ask = HoldWordDue(RootPeer(), tick); // coop-holdwake: a copy that stood hears first whether it was held

            if (!ask && PadsHave(tick) && SeatsHave(tick)) { // coop-six wave 2b: and the test seats'; wave 3: every copy's (the star's)
                if (TestStallOnPress(tick)) {
                    Receive(RootCatch(), RootPeer()); // (what the other copies said while this one stalled)
                }
                break;
            }
            // (coop-stayer36c: a wait past half a second says whose pad of the tick is missing here, once a tick, with that ring's newest frame)
            if (COOP_LOCAL_FN(log) static std::int64_t said_missing = -1; said_missing != tick && std::chrono::steady_clock::now() - wait_start > std::chrono::milliseconds(500)) {
                said_missing = tick;
                const std::uint8_t copies = CopiesAt(tick);

                for (const coop::PlayerNum p : coop::Players()) {
                    if (g_link.player != p && (copies & CopyBit(p)) != 0 && tick >= g_link.live_from[p.slot()] && PadSlot(p, tick).frame != tick && !HostHolds(p, tick)) {
                        std::int64_t newest = -1;

                        for (int i = 0; i < kRing; i++) {
                            newest = std::max(newest, PadSlot(p, (std::int64_t) i).frame);
                        }
                        std::fprintf(stderr, "netplay: the wait for tick %lld: player %d's pad not here after 500 ms (its ring's newest frame %lld, its own from %lld)\n",
                                     (long long) tick, p.n(), (long long) newest, (long long) g_link.live_from[p.slot()]);
                    }
                }
            }
            if (StarWaitStep(tick, star_checks)) { // coop-six wave 3 (T9): a star joiner gone: the set changed
                if (!g_link.up) {
                    return; // (star_drop_ends_link, the twin: the link closed)
                }
                continue;
            }
            if (COOP_LOCAL_FN(log) static std::int64_t said = -1; PadsHave(tick) && said != tick &&
                std::chrono::steady_clock::now() - start > std::chrono::seconds(1)) {
                said = tick;
                std::fprintf(stderr, "seats: tick %lld waits on a test seat's pad over a second\n", (long long) tick);
            }

            // The joiner, waiting for a host that sends a catch-up instead of its ticks.
            if (RootCatch().c.active) {
                return;
            }

            // The other copy quit and said so: no need to wait out the timeout (a split on a tick still ahead: its
            // last inputs may yet come, PlaysOnToSplit).
            if (LinkPeer(RootPeer()).peer_left && !PlaysOnToSplit(RootPeer()) && !StarHostWaits()) { // (coop-six wave 3: a star's joiners: StarWaitStep)
                char why[48];

                // coop-giveupword (l-local-play-houseout-giveup-p2): the taker's catch-up starts on the sender's first piece
                // (CatchReceiveChunk), so a sender that gave up before any piece finds this copy here, not in CatchLost: its
                // word is still a give-up.
                if (LinkPeer(RootPeer()).peer_gave_up) {
                    Close(RootCatch(), RootPeer(), "the other copy gave up the catch-up");
                    return;
                }
                // sixlint: the link's other end (a link joins two copies)
                std::snprintf(why, sizeof why, LinkPeer(RootPeer()).peer_left_done ? "player %d left at the end of its run" : "player %d left", LinkPeerPlayer(RootPeer()).n());
                Close(RootCatch(), RootPeer(), why);
                return;
            }

            auto now = std::chrono::steady_clock::now();
            auto ms = [&](auto since) { return std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count(); };
            auto heard_ms = [&](auto since) { return HeardQuietMs(since, now); }; // coop-r3-holdrace: as far as this copy listened

            // coop-falsedrop: a link the other copy has spoken in is never given up on silence alone (Jep's rule, 2026-11-17): a
            // check-in first (LinkedCheckIn), any word of its link ending it. One it never spoke in (coop-linkrace's lone link)
            // and a wait past kLoadWaitMs in all (its keepalive's Busy all along, its ticks never) give up as before.
            // DC_NETPLAY_MUTATE=linked_drop_on_silence (twin): gone once nothing but a Busy came for limit, as before.
            const bool old_rule = !LinkPeer(RootPeer()).link_heard || NetplayMutated("linked_drop_on_silence");
            const auto word = std::max({start, LinkPeer(RootPeer()).peer_busy_at, old_rule ? start : LinkPeer(RootPeer()).word_at});
            const int  after = tick == g_link.first_delay ? limit : kCheckInAfterMs;
            const bool too_long = ms(start) > std::max(limit, kLoadWaitMs);
            const bool gone = old_rule ? ms(word) > limit || too_long : LinkedCheckIn(RootPeer(), check, tick, heard_ms(word), after) || (too_long && ms(word) <= after);

            // Gone once nothing came for limit, a Busy (the other copy loading) counting as word from it, up
            // to kLoadWaitMs in all. (coop-six wave 3: in a star, each joiner by itself: StarWaitStep)
            if (gone && !StarHostWaits()) { // (coop-starfirstlink: a star's joiner too, its host gone)
                // coop-linkrace (natsplitflake's open bug 2): nothing of the other copy's came under its session all this
                // link: it never linked with this one (it was not ready, or it linked a moment after this copy gave up).
                // Its session is no last link's then, so its Hellos and its own link, which still carry it, start the next
                // one. Kept, the other copy's link a moment after this one gave up went unanswered, it gave up in turn, and
                // the pair linked out of phase for good.
                const bool lone = !LinkPeer(RootPeer()).link_heard;
                const std::uint32_t was = LinkPeer(RootPeer()).peer_hello.session;

                // (Once per session of its: a second lone link under the same one keeps it, so a copy that hears that
                // session's Hellos but never links, whatever holds it, costs this one wait more at most.)
                COOP_LOCAL_FN(own) static std::uint32_t forgot = 0;

                std::fprintf(stderr, "netplay: the wait for player %d's tick %lld gave up after %lld ms (its last Busy %lld ms ago, %lld datagrams heard)\n",
                             // sixlint: the link's other end (a link joins two copies)
                             LinkPeerPlayer(RootPeer()).n(), (long long) tick, (long long) ms(start),
                             LinkPeer(RootPeer()).peer_busy_at == std::chrono::steady_clock::time_point{} ? -1LL : (long long) ms(LinkPeer(RootPeer()).peer_busy_at),
                             (long long) LinkPeer(RootPeer()).heard_datagrams);
                CloseHow how;

                how.forget = lone && was != forgot; // (the close's Session step forgets it)
                Close(RootCatch(), RootPeer(), "the other copy stopped answering", how);
                if (lone && was != forgot) {
                    forgot = was;
                    std::fprintf(stderr, "netplay: nothing of player %d's came under its session %08x in that link: a link of this copy's alone; "
                                         // sixlint: the link's other end (a link joins two copies)
                                         "its session may start the next\n", LinkPeerPlayer(RootPeer()).n(), (unsigned) was);
                }
                return;
            }

            // coop-hostsilent (netfail R1, same rules: a joiner plays on past a silent host as the host does past a silent joiner): quiet for
            // kHoldAfterMs, this joiner's copy goes apart in place and plays on, listening on for the host (SilentApartBegin); heard again,
            // the merge brings them together, and the host's hold of it ends as apart (HoldsTick). Before, it stood up to the UDP drop.
            if (!old_rule && heard_ms(word) > SilenceHoldMs(RootPeer()) && SilentApartAllowed(RootPeer(), tick)) { // (coop-silencehold: the link's own silence time)
                SilentApartBegin(RootCatch(), RootPeer(), tick, heard_ms(word));
                return;
            }
            // coop-dropfreeze: quiet for kHoldAfterMs, this host plays on, the other player held (the check-in goes on beside its
            // play; a star's joiners: StarWaitStep). Its pad of this tick is then the hold's: the wait ends on the next pass.
            if (!old_rule && !StarCopies() && HoldAllowed(RootPeer(), LinkPeer(RootPeer()).player.get(), tick) && heard_ms(word) > SilenceHoldMs(RootPeer())) {
                HoldBegin(LinkPeer(RootPeer()).player.get(), tick, heard_ms(word), check);
                check = LinkCheck{};
                continue;
            }
            // coop-talkhold (wave 4's 3+3 rejoin under load: player 3 resent its old pads and said Busy from its own lockstep wait for
            // the host's next tick, its pad for the host's tick 354 never came, and the host stood 49 s): a copy heard but whose pad for
            // this tick has not come within kHoldAfterMs, and which is not loading, is held the same way; its replay of the hold brings
            // it the host's pads it lacked. DC_NETPLAY_MUTATE=talking_wait (twin): held on silence alone, as before.
            if (!old_rule && !StarCopies() && heard_ms(start) > kHoldAfterMs && !PeerLoading(RootPeer()) && !NetplayMutated("talking_wait") &&
                HoldAllowed(RootPeer(), LinkPeer(RootPeer()).player.get(), tick)) {
                HoldBegin(LinkPeer(RootPeer()).player.get(), tick, heard_ms(word), check, -1, heard_ms(start), own_paused_ms);
                check = LinkCheck{};
                continue;
            }
            // coop-dropfreeze2: a copy saying Busy all through a wait past the longest real load (kBusyHoldMs) is held the same way.
            if (!old_rule && !StarCopies() && heard_ms(start) > BusyHoldMs() && !NetplayMutated("busy_wait_long") && HoldAllowed(RootPeer(), LinkPeer(RootPeer()).player.get(), tick)) {
                HoldBegin(LinkPeer(RootPeer()).player.get(), tick, heard_ms(word), check, heard_ms(start));
                check = LinkCheck{};
                continue;
            }

            // A long wait keeps the window answering, and closing it ends the wait.
            if (ms(start) > 250 && ms(pumped) > 100) {
                SDL_PumpEvents();
                pumped = now;
                // coop-netfail (DC_TICK_STATS_WALL=1, a measure): a stalled wait says so each second, on the steady clock
                COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point walled{};
                if (now - walled > std::chrono::seconds(1) && TestEnvOn("DC_TICK_STATS_WALL")) {
                    walled = now;
                    std::fprintf(stderr, "tick-stats: wall %lld ms waiting at link tick %lld for %lld ms\n",
                                 (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count(), (long long) tick, (long long) ms(start));
                }

                // (coop-splitscreen: the split window closed while the link stalls: view 0's own window is hidden)
                if (SDL_HasEvent(SDL_EVENT_QUIT) || SplitQuitAsked()) {
                    SayLeaving(RootPeer()); // coop-fx51b: a quit while waiting for the other's pads tells it too (it waited out its 5 s)
                    Close(RootCatch(), RootPeer(), "this copy is closing");
                    return;
                }
            }
            if (QaStopInWait()) {
                SayLeaving(RootPeer()); // coop-fx51b (p-p2-absent-town on a fixture: her stop came in this wait, unsaid)
                Close(RootCatch(), RootPeer(), "this copy is stopping (the test's stop file)");
                return;
            }

            // coop-joinresend: standing at a joiner's latest first own tick (StarJoinWaitServe brings it in): one that never
            // started, or is far behind still, is given up there, this copy playing on apart (coop-neverwait: it stood 10 s first; the twin lone_waits_late).
            // With player 1 there his copy holds it (StarWaitStep), and the group stays.
            bool joining = false, over = ms(start) > 10000;

            for (const coop::PlayerNum p : coop::Players()) {
                joining = joining || (g_link.player != p && (CopiesAt(tick) & CopyBit(p)) != 0 && tick > 0 && tick == g_link.live_from[p.slot()] &&
                                      PadSlot(p, tick).frame != tick && !HostHolds(p, tick));
                over = over || (joining && ms(start) > kJoinerHoldMs && (p == coop::kHost || (CopiesAt(tick) & CopyBit(coop::kHost)) == 0) &&
                                 JoinRoomOver(p) && JoinNotLevel(p, tick) && !NetplayMutated("lone_waits_late"));
            }
            if (joining && !g_link.player.host() && over && !NetplayMutated("star_join_second")) {
                Close(RootCatch(), RootPeer(), "a player's join never finished");
                return;
            }

            if (now - resent > std::chrono::milliseconds(20)) {
                CatchSend(RootCatch(), RootPeer());
                StarJoinWaitServe(tick);
                // (and the pads another copy may lack, older than a packet's: an outage longer than kResend frames. coop-oldpads (Jep 12-03, 10% loss): any
                // wait's, not a joiner's first own tick's alone: at a long input delay the copy that waits is up to two delays past the frame the other
                // one lacks, so its newest kResend never had it and both stood for good. DC_NETPLAY_MUTATE=old_pads_joiner_only (twin): as before.)
                if (ms(start) > 100 && (joining ? !NetplayMutated("star_join_second") : !NetplayMutated("old_pads_joiner_only"))) {
                    COOP_LOCAL_FN(test) static int back = 0;
                    const int  packets = joining ? kOldPadPackets : std::clamp(2 * g_link.delay / kResend + 1, 1, kOldPadPackets);

                    back = back % packets + 1;
                    Send(RootCatch(), RootPeer(), std::max<std::int64_t>(0, g_link.newest - (std::int64_t) back * kResend));
                }
                Send(RootCatch(), RootPeer());
                LinkPeer(RootPeer()).resends++;
                resent = now;
            }

            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }

        if (hold_play == 3) {
            bool down = false;

            if (!HeldTick(RootPeer(), tick, down)) {
                if (!down) {
                    Close(RootCatch(), RootPeer(), "this copy's hold ended before it played any of it");
                }
                return;
            }
        }
    }
    if (tick >= g_link.first_delay && hold_play == 0) {
        const auto start = wait_start;
        LinkCheck &check = wait_check;
        double waited = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (check.probes > 0 || check.rounds > 0) { // coop-falsedrop
            // sixlint: the link's other end (a link joins two copies)
            std::fprintf(stderr, "netplay: player %d answered the check-in (its tick %lld came) after %d probes, %.0f ms: still here\n", LinkPeerPlayer(RootPeer()).n(),
                         (long long) tick, check.rounds * kCheckProbes + check.probes, waited);
        }

        g_costs.wait_ms += waited; // coop-ws5left
        if (g_close_watch.left > 0) { // coop-reds2
            g_close_watch.longest = std::max(g_close_watch.longest, waited);
            g_close_watch.total += waited;
            if (--g_close_watch.left == 0) {
                std::fprintf(stderr, "catchup: this copy's waits on the other's pads in the 120 ticks after its close (%s): longest %.0f ms, %.0f ms in all\n",
                             g_close_watch.fallback ? "the fallback's" : "the usual close", g_close_watch.longest, g_close_watch.total);
            }
        }
        if (waited > 2.0) {
            g_link.stalls++;
            g_link.stall_ms += waited;
            g_link.stall_max_ms = std::max(g_link.stall_max_ms, waited);
        }

        theirs = LinkPeer(RootPeer()).remote[tick % kRing].pad;
        ours = g_link.local[tick % kRing].pad;
        their_command = LinkPeer(RootPeer()).remote[tick % kRing].command;
        our_command = g_link.local[tick % kRing].command;

        if (Link::Press &press = g_link.presses[tick % 16]; Latency() && press.frame == tick) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - press.at).count();

            std::fprintf(stderr, "netplay-latency: press read at tick %lld for tick %lld, applied at tick %lld: %lld ticks, %.1f ms\n",
                         (long long) press.read_tick, (long long) press.frame, (long long) tick, (long long) (tick - press.read_tick), ms);
            press.frame = -1;
        }
    } else if (tick < g_link.first_delay) {
        Receive(RootCatch(), RootPeer());
    }

    // coop-six wave 3 (T5): every copy's agreed pad and command (two players: this copy's and the one peer's, as before; a star's
    // other joiners from their relayed rings). A copy not in the set is at rest. Before the first delay, every other's at rest.
    const std::uint8_t copies = CopiesAt(tick);
    NetCommand         commands[coop::kMaxPlayers];

    // (theirs and their_command: the one peer's, as PadSlot gives it for that player; a copy that left was put at rest, CopiesSet)
    const bool waited = tick >= g_link.first_delay;

    if (waited) {
        g_link.stayer = coop::MaybePlayer{};
    }

    (void) theirs;
    (void) their_command;
    // coop-dropfreeze: a held copy plays the host's record of the tick (every copy's pad, its own at rest from the hold's from)
    const PlayedTick *held_played = hold_play != 0 ? HeldPlayed(tick) : nullptr;

    for (const coop::PlayerNum p : coop::Players()) {
        commands[p.slot()] = NetCommand{};
        // (coop-six wave 4, 4f: a player that joined a running group is at rest by agreement until its first own tick, on every copy)
        const bool live = tick >= g_link.live_from[p.slot()];

        // (coop-dropfreeze: a held copy plays the host's record of the tick: the pads the host played, its live gating already in them)
        if (held_played != nullptr && (copies & CopyBit(p)) != 0) {
            const bool in = (held_played->mask & CopyBit(p)) != 0;

            g_link.synced[p.slot()] = in ? HoldPadOf(held_played->pads[p.slot()]) : Neutral();
            commands[p.slot()] = in ? held_played->pads[p.slot()].command : NetCommand{};
        } else if (!waited && p == g_link.stayer && (copies & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = g_link.stayer_pad; // coop-mergepads: it was there first: its pad goes on (EnterLockstep)
        } else if (p == g_link.player) {
            g_link.synced[p.slot()] = live ? ours : Neutral();
            commands[p.slot()] = live ? our_command : NetCommand{};
        } else if ((copies & CopyBit(p)) != 0 && g_link.leaver_rest[p.slot()] > 0 && tick == g_link.leaver_rest[p.slot()]) {
            g_link.synced[p.slot()] = Neutral(); // (coop-gatedesync: a split's leaver, on its last tick in the set: at rest, no command, on every copy)
        } else if ((copies & CopyBit(p)) != 0 && waited && HostHolds(p, tick)) {
            g_link.synced[p.slot()] = Neutral(); // (coop-dropfreeze: held: at rest, no command, on every copy)
        } else if ((copies & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = waited && live ? PadSlot(p, tick).pad : Neutral();
            commands[p.slot()] = waited && live ? PadSlot(p, tick).command : NetCommand{};
        } else if ((MembersNow() & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = Neutral(); // (coop-six wave 3, T9: out of the set from this tick: at rest, on every copy)
        }
    }
    SeatsTake(tick); // coop-six wave 2b (tests)
    // coop-join120b (tests): the test's presses (DC_COOP_MENUPRESS: its presses, and player 1's script Cross taken off) are the agreed
    // pads' own, so they go in before the recordings: a star joiner's replay routes the recorded pads with no presses of its own (its
    // clock does not count through a catch-up), and the host's game had played them. Recorded before them, a joiner's replay got the
    // script's Cross taps the host's game never saw: test_seed6 906, player 6 joined at 74 on a host clock from 45, its replay of 45..73
    // pressed player 1's Cross, and its copy alone parted at 120 (player 1's parked slot, player 2's body). DC_NETPLAY_MUTATE=
    // press_after_record (twin): after the recordings, in Route, as before.
    const bool presses_first = !NetplayMutated("press_after_record");

    if (presses_first) {
        TestMenuPresses();
    }
    StarJoinRecord(tick); // coop-six wave 4 (4f): a star join's recording of the group's pads, as a replay routes them (before Route, as SoloTick's)
    if (waited) {
        HoldRecordPlayed(tick, copies, commands); // coop-dropfreeze: the host keeps the lockstep as played (the pads after live gating)
    }
    Route(RootPeer(), presses_first);
    coop::CameraScrambleTick(tick); // coop-wave3 test hook
    // coop-localmenu: the tick's commands, player 1's first, on every copy alike.
    for (const coop::PlayerNum p : coop::Players()) {
        if ((copies & CopyBit(p)) != 0) {
            ApplyCommand(RootCatch(), RootPeer(), p, commands[p.slot()], tick);
            StarJoinRecordCommand(p, commands[p.slot()], tick); // coop-six wave 4 (4f): and into a star join's recording
        }
    }
    NetplayOwnOptionsTick(RootPeer(), tick); // coop-settings
    NetplayProfileNameTick(RootPeer(), tick); // coop-six5 U6: every copy names every player
    coop::SeatMembersTick();      // coop-six5: a seat's test member on its tick, every copy alike (never in a body step)
    Diagnose(RootPeer());
    Trace(RootPeer(), g_link.synced[0], g_link.synced[1], tick % kChecksumTicks == 0 ? g_link.last_checksum : 0);
    g_link.tick++;
    g_last_tick_ms = NowMs();
    KeepalivePeersTick(); // coop-v04-busykeep
    // coop-replayseats: the set the game's step of this tick reads (CopiesAt(g_link.tick), the tick just counted on), into a star join's
    // recording on this netplay tick (the joiner takes it at its replay of the same tick, before its step)
    StarJoinRecordCopies(g_link.tick);
    HostLeftSend();
    // coop-friendjoin (OUT OF SYNC where J is a checksum tick): player 1 apart with his link up to relay a group gets company at this tick (J):
    // the step that comes now reads that set, so his worlds are together from it, as the joiner's replay plays it. They came together a frame
    // later, so the joiner's body stood there a step later on his copy. DC_NETPLAY_MUTATE=host_company_late (twin): a frame later, as before.
    if (g_link.up && g_link.player.host() && g_link.hostless != 0 && !RootCatch().c.active && !g_link.awaiting_sync &&
        CopiesAt(g_link.tick - 1) == CopyBit(coop::kHost) && !NetplayHostRelaysOnly() && !NetplayMutated("host_company_late")) {
        CoopWorldsHostCompany(g_link.tick);
    }
    StarJoinServe(RootPeer()); // coop-six wave 4 (4f): and its serving, beside the lockstep
}
