// netplay.cpp's part: catch-ups, floors, towns, restarts and resyncs. Included by netplay.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

bool NetplayCatchupBuildingDoor(char *name, int name_size, int *entrance, int *jump, int *start_event) {
    if (!TakesState(RootCatch()) || !RootCatch().c.active || !RootCatch().so.left || RootCatch().so.on || g_link.state_due || g_building_started || RootCatch().c.building_door ||
        CheckpointBuilding(RootCatch().so.checkpoint) <= 0) {
        return false;
    }

    ResyncHeader header;

    std::memcpy(&header, RootCatch().so.checkpoint.data(), sizeof header);

    if (MapNo != header.map_no) {
        return false;
    }

    RootCatch().c.building_door = true;
    std::snprintf(name, (std::size_t) name_size, "%s", header.building_name);
    *entrance = header.building_entrance;
    *jump = header.building_jump;
    *start_event = header.building_start_event;
    std::fprintf(stderr, "catchup: in by the host's door to building %s (entrance %d, jump %d, event %d)\n", name, *entrance, *jump, *start_event);
    return true;
}

void NetplayGoToFloor(int map, int floor) {
    // As a floor-start checkpoint's copy goes (NetplayModeEnded): out of this mode mid-frame, wherever it is, into the dungeon's
    // entrance and from there straight onto the floor (GameTakeJumpFloor), not its floor menu.
    selectMapNo = map;
    g_link.restart_map = 200 + map;
    g_link.restart_floor = floor;
    g_link.restart_own = true;
    std::fprintf(stderr, "netplay: this copy goes onto dungeon %d floor %d (from mode %d map %d)\n", map, floor + 1, (int) mode, (int) MapNo);
    std::fflush(stderr);
}

// coop-gateflow: this copy back to a town from a dungeon's floor menu (its Circle there), out of the mode as a resync leaves.
void NetplayGoToTown(int map) {
    g_link.restart_map = map;
    g_link.restart_floor = -1;
    g_link.restart_own = true;
    std::fprintf(stderr, "netplay: this copy goes back to town map %d (from mode %d dungeon %d)\n", map, (int) mode, (int) selectMapNo);
    std::fflush(stderr);
}

bool NetplayRestartWasOwn() {
    return g_link.restart_took_own;
}

bool NetplayRestartDue() {
    return g_link.restart_map >= 0 || g_ending_due;
}

int NetplayTakeRestartFloor() {
    const int floor = g_link.restart_floor;

    g_link.restart_floor = -1;
    if (floor >= 0) {
        // coop-floorsnap: the host's SaveData again, here at the floor's entry, before any of the floor's scripts run. A
        // joiner from the title or a town came into the dungeon through the game's own entry, which starts the dungeon's
        // status afresh (UserStatus->Init: the floors' first-visit flags among it); the floor's system script reads those
        // flags as it starts, so with the host's save put back only at the build (_SET_RANDOM_MAP, an opcode of that
        // script) the floor's opening scene still ran on the joiner alone (n-debug-start-floor: at the replay's tick 0
        // the joiner had a script under way, CScript, the message and event managers live, and RandTbl parted).
        // coop-floorjoin2: when the host's state set follows (a snapshot join: everything this copy plays before tick S goes
        // at the apply), the floor's opening scene is marked seen here too, so the landing goes straight to play and the
        // apply finds no scene under way. (x-floor-join -Case late, 2026-10-25: the host's checkpoint already carried the
        // cave's flag, set as its floor's script began, before its "go dungeon"; this guards a scene whose flag comes
        // later.) DC_NETPLAY_MUTATE=replay_floor_scene (the twin) leaves it.
        // coop-b1lead: only for a state set still to come (NetplaySnapshotAwaited): s.expected outlives its catch-up (cleared only as the
        // next one starts), and a floor-menu call's straight go (CallGoesStraight) after a join marked B1's lesson seen on the called copy,
        // whose state then went to every copy: no lesson at the stairs' end. DC_WORLDS_MUTATE=stale_snapshot_marks (twin): as before.
        if ((CoopWorldsMutated("stale_snapshot_marks") ? RootCatch().s.expected : NetplaySnapshotAwaited()) && selectMapNo >= 0) {
            std::fprintf(stderr, "catchup: entering floor %d for a snapshot join: its opening scene is marked seen (%d flags set; the host's state set follows)\n",
                         floor + 1, MarkFloorScenesSeen(selectMapNo, floor));
        }
        return floor;
    }

    // coop-floorjoin2 (Jep's 2026-10-25 playtest, note 36: "P2 joined B1 after Toan did and had to watch the cutscene again
    // even though P1 had finished it"): player 2's copy, apart, at the entrance of the dungeon the host is in. A pick of his
    // floor merges by his snapshot as soon as both copies see each other there, and throws her build of the floor away, yet
    // the floor's own opening scene (the cave's floor 1: game flag 103, set as script 100 begins; the flags are not shared
    // while apart) played first, from start to end, before the merge could form (x-floor-join -Case late's first runs: the
    // scene ran on her build, the merge came after it). The scenes of his floor and the floors before it (he is past them)
    // are marked seen here, before the floor's system script reads the flags: her build goes straight to play, and the
    // merge forms at once.
    // coop-cutscenejoin: or his floor whose opening scene he plays now (her arrival there waits for it: CoopWorldsHoldFloorStart).
    const int peer_on = selectMapNo >= 0 ? CoopWorldsPeerFloorIn(selectMapNo) : -1;
    const int peer_floor = peer_on >= 0 ? peer_on : CoopWorldsPeerOpeningFloor();

    if (peer_floor >= 0 && NetplayJoins() && CoopWorldsPairApart() && NetplaySnapshotAvailable()) {
        // coop-floorscene2 test hook (DC_NETPLAY_TEST_UNSEE=F, x-floor-join -Case late): her copy has not seen game flag F's
        // scene (cleared here, on her copy alone), so the marks below set it, as in Jep's run (his floor 3's scene she had not
        // seen): whether that mark reaches his copy is the test.
        std::fprintf(stderr, "catchup: at the entrance with the host on floor %d: the opening scenes up to it are marked seen (%d flags set; a pick of his floor merges by his snapshot)\n",
                     peer_floor + 1, MarkFloorScenesSeen(selectMapNo, peer_floor));
    }

    // Test hook (DC_NETPLAY_TEST_PICK_FLOOR=N, 1 up; w-floor-pick): player 2's copy, apart, picks floor N at the entrance
    // window once, as a player's choice would.
    COOP_LOCAL_FN(test) static bool      picked = false;
    COOP_TEST_JOB_RESET(picked, false, "job_hook_kept"); // (coop-warmreset, WS7: once a job on a warm pair)

    return -1;
}

// coop-mergetime: milliseconds since this copy last held a resync's state, -1 before any (the area card's log line).
long long NetplayResyncAgeMs() {
    if (g_link.resynced_clock == std::chrono::steady_clock::time_point{}) {
        return -1;
    }

    return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_link.resynced_clock).count();
}

bool NetplayJoinLoaded() {
    return g_joinload.loaded;
}

bool NetplayTakeRestart(int &next_map) {
    // coop-savelocal test hook (DC_COOP_TEST_ENDING_AT=N): at link tick N, linked and playing (a town or a dungeon), this copy's
    // game reaches the ending as the last scene's jump takes it (NextMapNo 1000), once.
    if (static const int ending_at = TestEnvInt("DC_COOP_TEST_ENDING_AT", -1); ending_at >= 0 && !g_ending_taken && !g_ending_due && g_link.up &&
                                                                              g_link.tick >= ending_at && (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON)) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            done = true;
            g_ending_due = true;
            std::fprintf(stderr, "netplay: test: the ending at link tick %lld (DC_COOP_TEST_ENDING_AT)\n", (long long) g_link.tick);
        }
    }
    // coop-apartending test hook (DC_COOP_TEST_ENDING_ON=regex[>>regex...]): once, on the first tick after this copy's log has said those
    // lines, playing (a town or a dungeon), linked or apart, this copy's game reaches the ending as DC_COOP_TEST_ENDING_AT's does.
    if (static const char *ending_on = TestEnv("DC_COOP_TEST_ENDING_ON"); ending_on != nullptr && ending_on[0] != '\0' && !g_ending_taken && !g_ending_due) {
        COOP_LOCAL_FN(test) static int  event = CoopLogEventAdd(ending_on);
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done && (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON) && CoopLogEventSeen(event)) {
            done = true;
            g_ending_due = true;
            std::fprintf(stderr, "netplay: test: the ending on its lines (DC_COOP_TEST_ENDING_ON), %s\n", g_link.up ? "linked" : "apart");
        }
    }
    if (g_ending_due) { // coop-savelocal: the host's ending heard (Close)
        g_ending_due = false;
        if (!g_ending_taken) {
            next_map = 1000;
            std::fprintf(stderr, "netplay: ending: this copy leaves mode %d for its own ending save screen (map 1000)\n", (int) mode);
            return true;
        }
    }
    if (g_link.restart_map < 0) {
        return false;
    }

    next_map = (int) g_link.restart_map;
    g_link.restart_map = -1;
    g_link.restart_took_own = g_link.restart_own;
    g_link.restart_own = false;
    // coop-joinload: a joiner's load in, as retail's title Load does (GameApplyLoopResult's Load): no map before it (OldMapNo -1),
    // the town's own start event (StartEventNo -1: event 128), the town's menu as a load opens it. The joiner is at its title.
    if (g_joinload.jump_due) {
        g_joinload.jump_due = false;
        MapNo = -1;
        StartEventNo = -1;
        main_select_menu_no = 1;
        std::snprintf(main_select_param, sizeof main_select_param, "%s", "e01");
        std::fprintf(stderr, "joinload: town map %d loads as a save load (its start event 128)\n", next_map);
    }
    // coop-houseblack (Jep's 2026-11-04 pack 8 playtest): a restart from a dungeon to a town (coop-gateflow's Circle at the floor
    // menu, mid the gate's script) left gameTask at GAME_TASK_SCRIPT_RUN in the town for good, and every town check that asks
    // for play (the merge's quiet frame, its landing, the place checkpoint) refused: black for good at the next merge. The
    // dungeon's task is play again as the dungeon is left; its next floor sets its own. DC_NETPLAY_MUTATE=town_task_kept
    // (twin, x-gate-flow-back-p1~town_task_kept): it stays, as before.
    if (mode == GAME_MODE_DUNGEON && next_map >= 0 && next_map < 200 && !CoopPlainPlay() && !NetplayMutated("town_task_kept")) {
        std::fprintf(stderr, "netplay: back to town map %d from a dungeon: its task %#x is play again\n", next_map, (unsigned) gameTask);
        gameTask = GAME_TASK_PLAY;
    }
    return true;
}

// coop-cand58: netplay's own threads stopped and joined, in one order, before the game's teardown (main, as RunGame returns):
// Keepalive, the piece sender, a SnapJob still packing (waited for, up to 10 s), the catch-up receiver, the STUN asker and the
// exe hasher. Once; the atexit calls it again for an exit that skipped main's.
void NetplayStopThreads() {
    COOP_LOCAL_FN(own) static bool done = false;

    if (done) {
        return;
    }
    done = true;
    // coop-leavefirst: this copy's closing words first, answered, while every thread still runs; then the teardown below.
    // DC_NETPLAY_MUTATE=leave_after_teardown (twin): after it (the atexit's), as before.
    if (!NetplayMutated("leave_after_teardown")) {
        NetplayExitSay();
    }
    g_exit_past = true;
    {
        g_exit_stop = true;
        std::string stopped;
        const auto  say = [&stopped](const char *name) { stopped += (stopped.empty() ? "" : ", ") + std::string(name); };

        {
            std::lock_guard<std::mutex> hold(g_keepalive_lock); // (no wake lost between its check and its wait)
        }
        g_keepalive_wake.notify_all();
        if (g_keepalive_thread.joinable()) {
            g_keepalive_thread.join();
            say("keepalive");
        }
        if (PieceSends().Stop()) {
            say("piece sender");
        }
        if (g_snap_threads.load() > 0) {
            for (int i = 0; i < 2000 && g_snap_threads.load() > 0; i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            say(g_snap_threads.load() > 0 ? "state-set packer (STILL RUNNING after 10 s)" : "state-set packer");
        }
        if (CatchReceiverOn()) {
            CatchReceiverStopAtExit();
            say("catch-up receiver");
        }
        if (NetSocketStunStop()) {
            say("STUN asker");
        }
        if (NetSocketReaderStop()) {
            say("socket reader"); // coop-relaythread
        }
        if (NetplayHelloStop()) {
            say("exe hasher");
        }
        if (PartnerLogStop()) {
            say("partner log writer");
        }
        SayRegCost("at exit"); // coop-desyncreg (its cost a check, for the 3+3 bar)
        if (DesyncFilesStop()) {
            say("desync file writer");
        }
        std::fprintf(stderr, "netplay: exit: netplay's threads stopped and joined before the teardown: %s\n", stopped.empty() ? "none ran" : stopped.c_str());
    }
    // coop-exitcrash: the GL driver pinned before the teardown frees the GL library (coop_crashlog.cpp CoopPinGlDriver: its own thread ran on
    // in it once unloaded). DC_NETPLAY_MUTATE=gl_driver_unpinned (twin): not pinned, as before.
    if (NetplayMutated("gl_driver_unpinned")) {
        std::fprintf(stderr, "netplay: exit: the GL driver left unpinned (gl_driver_unpinned)\n");
    } else {
        std::fprintf(stderr, "netplay: exit: the GL driver pinned before the teardown: %s\n", CoopPinGlDriver().c_str());
    }
    std::fflush(stderr);
}

// coop-cand58 (tests, DC_NETPLAY_TEST_EXIT_HOLD_MS): the sends netplay's threads made after NetplayStopThreads.
void NetplayExitSaySends() {
}

bool NetplayOwnsPads() {
    return Settings().netplay != 0 && (!g_link.started || g_link.up || RootCatch().so.on);
}

// coop-nopads (12-06): a copy the test harness starts (dcq gives every copy DC_QA_STOP_FILE; a player's launcher, playtests too,
// never does) reaches none of this PC's controllers, whoever plays on it: every SDL driver of a real device is off, so only the
// copy's own virtual pads (coop_vpad, the test hooks: the tests' feed) exist, and a device no driver sees is never opened,
// initialized, rumbled or lit. Done at load, before main: on Windows the entry is the port's wmain, which never calls
// NetplayPadHints (that runs from main only), so a hint there never reached a Windows copy. Each driver is off twice: in the
// environment (read whenever SDL starts its drivers, even after an SDL_Quit drops the hints) and as an override hint (no later
// hint turns it back on). DC_NETPLAY_MUTATE=real_pads (the twin): the drivers stay as a player's.
static bool TestCopyPadsOff() {
    if (TestEnv("DC_QA_STOP_FILE") == nullptr || NetplayMutated("real_pads")) {
        return false;
    }
    for (const char *driver : {SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_GAMEINPUT,
                               SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_XINPUT_ENABLED}) {
        SDL_setenv_unsafe(driver, "0", 1);
        SDL_SetHintWithPriority(driver, "0", SDL_HINT_OVERRIDE);
    }
    std::fprintf(stderr, "nopads: test copy: every real controller driver off (hidapi, rawinput, wgi, gameinput, directinput, xinput): "
                         "virtual pads only\n");
    return true;
}
static const bool g_test_copy_pads_off = TestCopyPadsOff();
COOP_LOCAL(g_test_copy_pads_off, "a test's hook or line (this copy's)");

// coop-rawhid (12-07): from dc::app::Run, which every entry reaches (main, Windows' wmain, Android's SDL_main, Switch), before SDL
// starts. It ran from main only, and Windows enters through wmain, so a Windows copy started without the launcher's variables
// (the game's exe on its own, a playtest launcher) read Xbox pads over XInput, which Steam's Spacewar hides. main_entry: main's own
// call, which sets nothing now; DC_NETPLAY_MUTATE=pad_hints_main_only (the twin): only main's call sets them, as before.
void NetplayPadHints(bool main_entry) {
    if (main_entry != NetplayMutated("pad_hints_main_only")) {
        return;
    }
    // Every copy, single player too (Jep, 2026-10-21): the one client may go online from its title.
    if (NetplayMutated("xinput_pads")) {
        std::fprintf(stderr, "netplay: pad hints: none (xinput_pads): SDL's own drivers\n");
        return;
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX_ONE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "1");
    const char *hid = SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX), *one = SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX_ONE),
               *raw = SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT);
    std::fprintf(stderr, "netplay: pad hints: Xbox pads over raw HID before SDL starts (hidapi_xbox=%s hidapi_xbox_one=%s rawinput=%s)\n",
                 hid != nullptr ? hid : "default", one != nullptr ? one : "default", raw != nullptr ? raw : "default");
}

// sixlint: its definition
LinkRole NetplayRole() {
    return static_cast<LinkRole>(Settings().netplay); // (one client's 3 before its pick is neither role, as before)
}

int NetplayOwnPlayer() {
    return g_link.player.has() ? g_link.player.n() : Settings().netplay;
}

bool NetplayHosts() {
    return Settings().netplay == 1;
}

bool NetplayJoins() {
    return Settings().netplay == 2;
}

bool NetplayConfigured() {
    return Settings().netplay != 0;
}
namespace netplay_internal {

AddressEntry g_entry;
COOP_LOCAL(g_entry, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
dc::platform::Config g_shared{};               // the shared keys as every copy runs them (the rest of it unused)
COOP_LOCAL(g_shared, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
std::vector<NatLater> g_nat_later;
COOP_LOCAL(g_nat_later, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-six5 U6 (Jep 11-22, his A): a notice about player (a join, a leave, an area's), while it lasts: its words and its fade (its last
// second), for that player's party row. False when none is, or the rows are off (the top left draws it, as before).
bool NetplayRowNotice(coop::MaybePlayer player, std::string *text, float *fade) {
    const auto now = std::chrono::steady_clock::now();

    if (player.none() || coop::PlayerFromWire(g_notice.player) != player || g_notice.text.empty() || now >= g_notice.until || NetplayMutated("no_notice") ||
        NetplayMutated("notice_top_left") || !coop::PartyRowsOn()) {
        return false;
    }
    *text = g_notice.row.empty() ? g_notice.text : g_notice.row; // (twin: the sentence, as before)
    *fade = std::min(1.0f, (float) std::chrono::duration_cast<std::chrono::milliseconds>(g_notice.until - now).count() / 1000.0f);
    return true;
}

coop::MaybePlayer NetplayRowNoticePlayer() {
    std::string text;
    float       fade = 0.0f;

    return NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &text, &fade) ? coop::PlayerFromWire(g_notice.player) : coop::MaybePlayer{};
}

void NetplayDrawNotice() {
    auto now = std::chrono::steady_clock::now();

    // coop-ingamelobby: under the lobby's screen the notice is held, not drawn: its clock stands (until moves on with the time hidden),
    // so it shows its time after the lobby closes, unless a newer one took its place. (coop-noticefix: a party row's notice too, held
    // here before the row's way below: since U6 the hold sat after it, so a row's notice ran out under the screen. And a held notice's
    // time is given back before its end is read: one hidden past its end came back gone. DC_NETPLAY_MUTATE=row_notice_runs_hidden
    // (twin): a row's notice not held, as since U6.)
    // coop-noticepause (coop-partyanchor hid the rows under this player's own game UI, its Triangle menu, a shop, a talk, while the notice's
    // clock ran: a notice held under the lobby's screen ran out under the menu it closed back to, unseen): a row's notice stands whenever its
    // row is hidden, for any reason: under the lobby's screen and under the own game UI alike. DC_NETPLAY_MUTATE=notice_runs_under_ui (twin):
    // it runs under the own UI, as since coop-partyanchor.
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point hidden_at{};
    COOP_LOCAL_FN(own) static bool                                  held_row = false, held_lobby = false;
    const bool held = hidden_at != std::chrono::steady_clock::time_point{};

    if (g_notice.text.empty() || (!held && now >= g_notice.until) || NetplayMutated("no_notice")) {
        return;
    }
    std::string row_text;
    float       row_fade = 0.0f;
    bool        row = held ? held_row : NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &row_text, &row_fade);
    const bool  under_lobby = !(row && NetplayMutated("row_notice_runs_hidden")) && coop::lobby::PlayingHidesHud("the notice");
    const bool  under_ui = !under_lobby && row && coop::PartyRowsOn() && coop::PartyRowsHiddenByUi() && !NetplayMutated("notice_runs_under_ui");

    if (under_lobby || under_ui) {
        if (!held) {
            hidden_at = now;
            held_row = row;
            held_lobby = false;
        }
        if (under_ui && !held_lobby) {
            COOP_LOCAL_FN(log) static std::string said;
            if (said != g_notice.text) {
                said = g_notice.text;
                std::fprintf(stderr, "netplay: notice held: player %d's party row hidden under this player's game UI: %s\n", g_notice.player, g_notice.text.c_str());
            }
        }
        held_lobby = held_lobby || under_lobby;
        return;
    }
    if (coop::lobby::PlayingActive()) { // (only the twin's way here: drawn while the screen is up, said once a notice)
        COOP_LOCAL_FN(log) static std::string said;
        if (said != g_notice.text) {
            said = g_notice.text;
            std::fprintf(stderr, "netplay: notice drawn over the lobby's screen: %s\n", g_notice.text.c_str());
        }
    }
    if (hidden_at != std::chrono::steady_clock::time_point{}) {
        g_notice.until += now - hidden_at;
        hidden_at = {};
        std::fprintf(stderr, held_lobby ? "netplay: notice held under the lobby's screen, shown again: %s\n"
                                        : "netplay: notice held while its party row was hidden under this player's game UI, shown again: %s\n",
                     g_notice.text.c_str());
        row = NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &row_text, &row_fade); // (its end moved on: read again)
    }
    if (now >= g_notice.until) {
        return;
    }
    // coop-six5 U6 (Jep's A): a notice about a player goes in that player's party row (DrawPartyRows), nothing at the top left over the
    // own status. DC_NETPLAY_MUTATE=notice_top_left (twin): the top left, as before.
    if (row) {
        COOP_LOCAL_FN(log) static std::string said;

        if (said != g_notice.text) {
            said = g_notice.text;
            std::fprintf(stderr, "netplay: notice in player %d's party row, none at the top left: %s\n", g_notice.player, g_notice.text.c_str());
        }
        return;
    }

    // The game's own lettering (not the status font), white with its dark edge, fading over the last second.
    float              left_ms = (float) std::chrono::duration_cast<std::chrono::milliseconds>(g_notice.until - now).count();
    float              fade = std::min(1.0f, left_ms / 1000.0f);
    dc::text::caption::LineStyle  style;
    dc::text::caption::LineBounds bounds;

    style.edge_width = 1.5f;
    // Measured off the screen: a fade of 0 draws the lettering black, not unseen (it showed as a black copy in the middle).
    // (DC_NETPLAY_MUTATE=notice_measure_seen: measured at 320, as before: the test's twin.)
    const float measure = NetplayMutated("notice_measure_seen") ? 320.0f : -1000.0f;

    // coop-areanotice: a player's notice with its member's face (the ready box's, quickchara) at the line's left, the size of the
    // lettering's line, and the name after it; the face fades with the line. The words-only line where the face will not draw.
    constexpr int      kFace = 18;
    const bool         face = g_notice.face >= 0 && !g_notice.after_face.empty() &&
                              CoopDrawHudFaceFaded(g_notice.face, 24, 10, kFace, (int) (0x80 * fade));
    const std::string &line = face ? g_notice.after_face : g_notice.text;
    const float        left = face ? 24.0f + kFace + 5.0f : 24.0f;

    dc::text::caption::DrawLine(line, measure, 14.0f, 12.0f, 1.0f, 600.0f, style, 0.0f, 1.0f, &bounds);
    float centre = left + (measure - bounds.left);
    dc::text::caption::DrawLine(line, centre, 14.0f, 12.0f, 1.0f, 600.0f, style, fade, 1.0f, nullptr);

    if (!g_notice.drawn) {
        g_notice.drawn = true;
        if (face) {
            std::fprintf(stderr, "netplay: notice drawn: [face %d] %s\n", g_notice.face, line.c_str());
        } else {
            std::fprintf(stderr, "netplay: notice drawn: %s\n", line.c_str());
        }
    }
    // Test hook (DC_NETPLAY_TEST_NOTICE_SHOT=DIR): a player's notice's 40th drawn frame written to DIR/notice.png (in-process), once.
    COOP_LOCAL_FN(own) static int face_frames = 0;

    if (static const char *const shot = TestEnv("DC_NETPLAY_TEST_NOTICE_SHOT"); shot != nullptr && g_notice.face >= 0 && ++face_frames == 40) {
        COOP_LOCAL_FN(test) static char path[512];

        std::snprintf(path, sizeof path, "%s/notice.png", shot);
        NetplayTestShot(path);
    }
}

const char *NetplayStatus(bool &desync) {
    desync = g_link.desync_tick >= 0;
    return g_link.status;
}

// coop-relayfreeze: player 1 and the one player with him part (either of them going) while he relays a group in another place: his link closed, and
// that group, whose pads all come through him, stood for good. He plays on alone with his link up, as when he leaves a group of two or more
// (NetplayStarHostLeaves); the other's own link ends at its own split. DC_NETPLAY_MUTATE=apart_ends_relay (twin): his link closes, as before.
static bool HostApartRelaying(const CatchRef &cx, PeerIx px, const char *why) {
    const std::uint8_t others = (std::uint8_t) (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost));

    if (!g_link.player.host() || g_link.hostless == 0 || NetplayMutated("apart_ends_relay")) {
        return false;
    }
    StarJoinsRestartForHostLeave("went apart from its lockstep");
    // (his inputs up to the split, which the other may yet lack: given twice, as at a link's end below)
    for (int round = 0; round < 2; round++) {
        for (std::int64_t newest = g_link.newest; newest >= 0 && newest > g_link.tick - g_link.delay - kResend; newest -= kResend) {
            Send(cx, px, newest, nullptr);
        }
    }
    CommandsEnd(false);
    g_link.star_left |= others;
    g_link.hostless_back_at = -1;
    MembersChange(CopyBit(coop::kHost), g_link.tick);
    g_test_split_tick = g_link.tick;
    std::fprintf(stderr, "netplay: star: this copy (player 1) is apart from the copies %02x (%s): it plays on alone from tick %lld, linked, relaying the "
                         "group %02x\n", (unsigned) others, why, (long long) g_link.tick, (unsigned) g_link.hostless);
    return true;
}

// coop-worlds: the copies go apart (the link's Leave first, so the other copy hears at once).
void NetplayGoApart(const char *why, int mover, bool catch_up) {
    // coop-peerargs: the link's own peer, the pair partner (peer 0). It was the peer a PeerScope named: under one only through
    // MergeTogether's test refusal ("test: a merge refused") inside a group state's frame start.
    const PeerIx px = RootPeer();

    if (!g_link.up || HostApartRelaying(RootCatch(), px, why)) {
        return;
    }
    // coop-six6 (C3, the floor rejoin): the host going apart from its lockstep (its own split, or a way out that took the whole group apart)
    // leaves every other player of it apart from the host (star_left, as a split that takes one player out marks it): when the host links
    // again with one of them (a fresh link, a merge on the next floor) the others are still players apart from its group, their presence
    // and progress the host's to hear and its to them, and their Hellos back rejoins (StarBack) once in the group's place. Unmarked, the
    // host read player 3's Hello on the next floor as a new player's join, stopped its presence to it while serving that join, and player
    // 3's copy, never hearing the host, held the link back: the join was given up every 30 s. DC_NETPLAY_MUTATE=star_left_forgotten (twin).
    if (g_link.player.host() && !NetplayMutated("star_left_forgotten")) {
        const std::uint8_t others = (std::uint8_t) (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost));

        if ((others & ~PairCopies()) != 0) { // (a lockstep of the pair alone: as before; G4: the pair partner at any number)
            g_link.star_left |= others;
            std::fprintf(stderr, "netplay: star: this host goes apart from its lockstep (copies %02x): every other player of it is apart from the host's "
                                 "group, taken back when in its place (star_left %02x)\n",
                         (unsigned) CopiesAt(g_link.tick), (unsigned) g_link.star_left);
        }
    }
    // coop-replayown (G11's class, test_groups' pair split row: player 2's door inside player 3's catch-up of the pair): a split that leaves no
    // group of two behind (NetplayStarLeaverOut) takes every copy apart, the host's too, and a star join still catching up had its recording
    // and replay of the pair's lockstep up to here: its replay made the split as the host did and went apart itself (its own player's apart
    // rules, not the host's, and its own link closed), alone for good. Given up here, as the host's leave from a group of joiners gives it up
    // (StarJoinsRestartForHostLeave): its next Hello is a fresh join to this copy where it is. DC_NETPLAY_MUTATE=join_kept_through_host_apart
    // (twin): the join goes on, as before.
    if (g_link.player.host() && !NetplayMutated("join_kept_through_host_apart")) {
        StarJoinsRestartForHostLeave("went apart from its lockstep");
    }
    // (the guard: a joiner's replay never goes apart itself, its sender's split giving its join up first; said if one ever does: once a
    // link, its close below takes the link down)
    // coop-replayguard: a LINT line, as the scope's (coop_core.cpp, R3 S11): under the test harness (DC_QA_STOP_FILE, every dcq copy) it is an
    // assertion's, so dcq's CRASH pattern makes whatever row hits it red; the shipped exe says it plain.
    if (RootCatch().c.active && RootCatch().so.replay) {
        std::fprintf(stderr, "%snetplay: LINT: REPLAY APART: this copy (player %d) goes apart inside its catch-up's replay (%s) at link tick %lld: its own "
                             "player's apart rules would step its sender's world\n",
                     TestEnv("DC_QA_STOP_FILE") != nullptr ? "assertion failed: " : "", g_link.player.n(), why, (long long) g_link.tick);
    }
    g_apart_mover = coop::PlayerFromWire(mover);

    char text[128];

    // coop-leaverace: this copy's inputs the other copy may lack for the ticks up to the split (it plays on to it, and
    // this copy sends nothing more): every one given, twice, a packet's kResend at a time.
    g_linger = Linger{};
    if (!RootCatch().c.active) {
        const bool keep = !NetplayMutated("leave_blind");

        for (int round = 0; round < 2; round++) {
            for (std::int64_t newest = g_link.newest; newest >= 0 && newest > g_link.tick - g_link.delay - kResend && g_link.newest - newest < kRing;
                 newest -= kResend) {
                Packet kept{};

                Send(RootCatch(), px, newest, &kept);
                if (keep && round == 0 && kept.magic == kMagic) {
                    g_linger.packets.push_back(kept);
                }
            }
        }
        if (keep && !g_linger.packets.empty()) {
            g_linger.peer_session = LinkPeer(px).peer_hello.session;
            g_linger.split = g_link.tick;
            g_linger.until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2 * kWaitMs);
        }

        // The host just after a catch-up join: the last blob (J, the joiner's way to the split) held first, for up to
        // kLeaveBlobWaitMs; on a link that lost none of it this returns at once.
        constexpr int kLeaveBlobWaitMs = 1000;
        const auto    began = std::chrono::steady_clock::now();

        while (SendsState(RootCatch()) && !RootCatch().c.out.empty() && RootCatch().c.join_tick >= 0 && !CatchOutHeld(RootCatch(), px) &&
               std::chrono::steady_clock::now() - began < std::chrono::milliseconds(kLeaveBlobWaitMs)) {
            CatchSend(RootCatch(), px);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Receive(RootCatch(), px);
        }
    }

    SayLeaving(px, g_link.tick);
    std::snprintf(text, sizeof text, "went apart (%s)", why);
    // coop-session: its session Apart, by the split's own why, is the close's Session step (CloseSession); a catch-up's leaver forgets the
    // link's session with it (NetplayCatchUpApart)
    CloseHow how;

    how.apart_why = why;
    how.catch_up = how.forget = catch_up;
    Close(RootCatch(), px, text, how);
}

bool NetplayPeerQuit() {
    return LinkPeer(RootPeer()).peer_left;
}

bool NetplayPeerClosed() {
    return LinkPeer(RootPeer()).peer_left && !LinkPeer(RootPeer()).peer_ended && !LinkPeer(RootPeer()).peer_ending;
}

// coop-quittitle: netplay.hpp.
bool NetplaySessionOpen() {
    return g_link.started && Settings().netplay != 0;
}

static void EndSessionHere(PeerIx px, bool ending);

bool NetplayTakeQuitToTitle(PeerIx px) {
    if (!g_quit_title) {
        return false;
    }
    g_quit_title = false;
    EndSessionHere(px, false);
    return true;
}

// coop-savelocal (Jep 11-20, rule 3): retail's ending (NextMapNo 1000: the ending save screen, SAVE_MENU_MODE_ENDING, then the
// main menu by GAME_MODE_MENU, which a game without debug mode turns into the attract movie and the title). A session ends
// there, on every copy that reaches it: a seat window on the host's PC (Local's player 2, a Multi or Split screen seat) closes,
// and the host's window is his alone again (the host's teardown also closes the seat windows it started, NetplayLocalCloseWindows);
// the host saves the clear on his own screen; an online player's copy (its own PC) ends its link and shows its own ending save
// screen, of its own saves (coop-savelocal), then its own title. The host's Leave says so (kLeaveEnding), so a copy that has not
// reached the ending on the same tick goes to its own (Close, NetplayTakeRestart). Alone (no session): retail's, untouched.
// DC_NETPLAY_MUTATE=ending_kept_linked (twin): nothing ends, as before.
void NetplayEndingReached(PeerIx px) {
    if (g_ending_taken) {
        return;
    }
    g_ending_due = false;
    const bool session = g_link.up || NetplaySessionOpen() || NetSessionNow() == NetSession::Apart || NetSessionNow() == NetSession::Dropped;

    if (!session || NetplayMutated("ending_kept_linked")) {
        std::fprintf(stderr, "netplay: ending: this copy reached the ending save screen (map 1000) %s\n", session ? "with its session kept (twin)" : "alone (no session)");
        std::fflush(stderr);
        return;
    }
    g_ending_taken = true;
    const int player = g_link.player.has() ? g_link.player.n() : 1;
    {
        std::error_code error;
        g_ending_state_was = std::filesystem::last_write_time(dc::save::SaveStatePath(), error);
    }

    if (NetplaySeatWindow()) {
        std::fprintf(stderr, "netplay: ending: this copy (player %d) is a seat window on the host's PC: it closes, the host saves the clear on his screen\n",
                     player);
        std::fflush(stderr);
        std::fflush(stdout);
        SayLeaving(px);
        // coop-splitending (the developer, 11-20: the split window falls back to one view at the ending): a split screen pane's copy
        // closes as a quit closes it (SplitViewQuits: its pane leaves the window first, so the window lays out again without it and
        // never shows it dropped; then the main loop's own end, never an exit from inside the frame); the host's own teardown gives
        // him the whole window (EndSessionHere: SplitHostQuits). DC_NETPLAY_MUTATE=ending_pane_dropped (twin): it exits as a drop.
        if (SplitView() && !NetplayMutated("ending_pane_dropped")) {
            SplitViewQuits();
            return;
        }
        std::exit(0);
    }
    g_quit_ends = player == 1;
    g_quit_note = player == 1 ? "The game is cleared: the session has ended" : "The host's game is cleared: the session has ended";
    std::fprintf(stderr, "netplay: ending: this copy (player %d, %s) ends the session and shows its own ending save screen (its saves in '%s')\n", player,
                 player == 1 ? "the host" : "an online player", dc::save::SaveSlotsRoot().string().c_str());
    EndSessionHere(px, true);
}

static void EndSessionHere(PeerIx px, bool ending) {
    const bool         was_up = g_link.up;
    const std::int64_t tick = g_quit_tick >= 0 ? g_quit_tick : g_link.tick;
    const int          player = g_link.player.n();
    const bool         hosted = g_role == 1; // (JoinGiveUp below forgets the role)
    const bool         own = g_quit_tick >= 0; // coop-hostquit: this copy's player's quit (ApplyQuit), not one heard (a Leave's, apart)

    g_quit_tick = -1;
    // coop-hostquit: apart (the link down), no Leave can go (SayLeaving: linked only, and the other copy reads no link traffic
    // apart): the quit goes on the worlds channel, the one that crosses apart, so the others hear it as a linked copy would,
    // resent till acknowledged (at most 1 s). (Linked, the quit's command reached every copy on its tick.)
    if (!was_up && (own || ending)) {
        // (coop-apartending: the host's ending says so, 2, not his Quit Game's 1: the others go to their own ending save screens)
        CoopWorldsSayLeft(!(g_quit_ends && player == 1) ? 0 : ending && !NetplayMutated("ending_apart_as_quit") ? 2 : 1, 1, 1000);
    }
    // The Leave first, as a closed game's (atexit) says it: the others close on it at once, "player N left" (the host's
    // carries kLeaveEnded, so a copy that missed the quit's tick still goes to the title).
    SayLeaving(px, -1, g_quit_ends && player == 1 && !ending, ending && player == 1);
    SayGaveUp(RootCatch(), px);
    CtlFlush(1000); // coop-v04-answered: answered before the session ends here (no Receive runs after it), at most 1 s
    // The link closed and the session over on this copy: nothing listens, no Hello, no recording or catch-up, the role
    // forgotten, as a copy that has just booted to its title. Its socket is kept (NetSocketOpen keeps it on the same port).
    g_link.up = false;
    g_keepalive_on = false;
    g_link.listening = false;
    g_link.dead = false;
    g_link.awaiting_sync = false;
    g_link.load_hold = false;
    g_link.state_due = false;
    g_link.resync_tick = -1;
    g_link.session = NewSession();
    CatchTakeFresh(RootCatch());
    RootCatch().so = Solo{};
    g_command_queue.clear();
    g_commands_left.clear();
    coop::ItemsForget(); // coop-seatwaits: nor what waited for room in this session's game
    g_went_down = false;
    if (!NetSessionTo(NetSession::Title, ending ? "the ending" : "Quit Game")) {
        std::fprintf(stderr, "netplay: quit: the session table refused the title (now %s)\n", NetSessionName(NetSessionNow()));
    }
    JoinReset(ending ? "ended by the ending" : "ended by Quit Game", g_quit_note.c_str()); // (the title menu's reset: started, the join, the role, Steam, NAT)
    g_host_via = 0;
    g_handoffs.clear();
    // coop-rehost (Jep's rc3 playtest, 2026-11-13): the host's session over, the seats its lobby handed to windows on this PC
    // go with it: each window closed (netplay_local.hpp), this copy's controllers its own again (no seat pinned, no window
    // holding one), so the next Host's lobby starts as the first did. A guest's quit leaves the windows it never started.
    // coop-splitquit: player 1's own quit that ended the session (linked by the lobby or directly): his window his alone again, before
    // the seats' copies end
    if (g_quit_ends && player == 1) {
        SplitHostQuits();
    }
    if (hosted) {
        NetplayLocalCloseWindows(ending ? "the host's session ended (the ending)" : "the host's session ended (Quit Game)");
        if (g_lobby_spawned || g_lobby_pad >= 0) {
            std::fprintf(stderr, "netplay: quit: the lobby's controllers released (window %d, pinned controller %d)\n", g_lobby_spawned ? 1 : 0,
                         g_lobby_pad + 1);
        }
        g_lobby_spawned = false;
        g_lobby_pad = -1;
    }
    MenuOnline(false); // (a plain copy that went online at its title goes back to single player, as it booted)
    NetplayAdoptSession(false); // coop-pt1111p: and its own of the rest the host's had been
    NetplaySharedSettingsEnded(); // coop-soakjoin
    coop::KeyPickEndRunsForQuit(); // coop-xiaogap2: player 1's run too (the reset below keeps it through a drop or a join)
    CoopResetForSession();   // every co-op module's own state as a fresh session starts it
    coop::MembersSessionEnded(); // coop-leftover: who played which character (not in the reset above: a resync and a join's take run that too)
    CoopMenuHandsForget();   // coop-forcedclose: not in that reset: a state taken runs it right after it kept what a menu held
    coop::lobby::SessionEnded(ending ? "the ending" : "Quit Game"); // coop-lobbyreset: the session's seats with it (its windows closed above)
    // coop-soloxiao (Jep's 11-18 playtest: a host who started the next game alone saw Xiao stand in town for a few seconds): whether
    // player 2 counts as there (coop_party.cpp's presence latch, held 5 s past her last sign) is the session's own, and went
    // on into the next session; with a Quit Game it ends with the session. DC_COOP_MUTATE=presence_kept (twin): kept, as before.
    if (!NetplayMutated("presence_kept")) {
        coop::PresenceResetForSession();
    }
    CoopWorldsSessionEnded(); // the pair's apart and merge state gone
    NetplayCopyRenewed();     // coop-newcopy: and with it the counts the others know this copy's words by
    if (ending) {
        std::fprintf(stderr, "netplay: ending: this copy (player %d) left the session at link tick %lld (link was %s): link closed, its own ending save screen\n",
                     player, (long long) tick, was_up ? "up" : "down");
    } else {
        std::fprintf(stderr, "netplay: quit: this copy (player %d) left the session at link tick %lld (%s, link was %s): link closed, back to the title\n",
                     player, (long long) tick, g_quit_ends ? "the host's quit: the session over for every player" : "its own player's quit: the others play on",
                     was_up ? "up" : "down");
    }
    std::fflush(stderr);
    g_quit_ends = false;
    g_quit_at_title_due = !ending;
    // coop-splitquit (the developer, 11-20): a split-screen player's own quit (not player 1's) closes their copy, its pane leaving the
    // window; so does the host's quit (own here too: his command reached this copy on its tick): every split copy of his PC ends with it.
    if (own && !hosted && SplitView() && !NetplayMutated("split_quit_to_title")) {
        SplitViewQuits();
    }
    SessionForget(px); // coop-joinagain (last: what is above still reads the session)
}

// coop-localmenu: netplay_cmd.hpp. Linked, the command waits for this copy's next input frame (TakeQueuedCommand) and is
// applied on that frame's tick on both copies. Alone, it is applied at once as this copy's player and, while a catch-up
// records, kept for the joiner's replay.
// coop-menustick (Jep's 2026-11-04 pack 8 playtest: his long load back into her town, her Triangle menu open, and her stick
// moved the menu and walked her too): linked, but the sender of a catch-up still records its ticks (the lockstep has not
// started, its last blob not made), so no input frame takes a queued command till the lockstep: her menu's bit
// (coop_actor's kCmdMenu, what stands her walk) waited on it, and for his whole load. Those ticks are recorded, so the
// command goes as it does alone: applied at once and kept for his replay, which applies it on the same tick.
static bool SenderRecordsCatchup(const CatchRef &cx) {
    return g_link.up && cx.c.active && cx.c.join_tick < 0 && SendsState(cx) && Catchup(cx) && cx.so.on && !cx.so.replay &&
           !cx.so.checkpoint.empty();
}

namespace netplay_internal {
// coop-cmdqueue: this copy's commands no tick has played yet, on its coming frames and in its queue, as its link closes (Close): each by its kind's rule
// (CommandEndOf). closed false: player 1 leaves a group with his link up (he relays it): his frames go on and play them on his copy alone, but for
// those their module takes itself. DC_NETPLAY_MUTATE=closed_queue_kept, closed_slots_kept (twins: every kind, slot records alone): the next link's, as before.
void CommandsEnd(bool closed) {
    std::vector<NetCommand> queue;
    const std::size_t       had = g_commands_left.size();
    int                     over = 0;
    const auto              stays = [&](const NetCommand &command) {
        const CommandEnd end = CommandEndOf((NetCommandKind) command.kind);

        if ((!closed && end != CommandEnd::kBack) || (command.kind == kCmdFanSlot && NetplayMutated("closed_slots_kept"))) {
            return true;
        }
        if (end == CommandEnd::kOwn || end == CommandEnd::kHeard) {
            g_commands_left.push_back(command);
        } else {
            over++;
        }
        return false;
    };

    if (NetplayMutated("closed_queue_kept")) {
        return;
    }
    for (std::int64_t frame = g_link.tick; frame <= g_link.newest; frame++) {
        Slot &slot = g_link.local[frame % kRing];

        if (slot.frame == frame && slot.command.kind != kCmdNone && !stays(slot.command)) {
            slot.command = NetCommand{};
        }
    }
    for (const NetCommand &command : g_command_queue) {
        if (stays(command)) {
            queue.push_back(command);
        }
    }
    g_command_queue = std::move(queue);
    if (over > 0 || g_commands_left.size() > had) {
        std::fprintf(stderr, "netplay: the link's end at tick %lld: %zu commands of this copy were on no tick yet and are done here, %d end with it\n",
                     (long long) g_link.tick, g_commands_left.size() - had, over);
    }
}

// This copy's own commands on its frames from that tick on, which no copy will play: back to the front of its queue, in their order, for its first frames
// that count, as if made then. The queue behind them goes out by itself: without them a thing told in several words went out short of its first
// (coop-lostword). How many.
std::size_t CommandsBack(std::int64_t from) {
    std::vector<NetCommand> back;

    for (std::int64_t frame = from; frame <= g_link.newest; frame++) {
        Slot &slot = g_link.local[frame % kRing];

        if (slot.frame == frame && slot.command.kind != kCmdNone) {
            if (slot.command.kind != kCmdMembers) { // (a change of the copies is that lockstep's alone, and has a queue of its own: MembersCommandTake)
                back.push_back(slot.command);
            }
            slot.command = NetCommand{};
        }
    }
    g_command_queue.insert(g_command_queue.begin(), back.begin(), back.end());
    return back.size();
}

// The lockstep this copy played of its own ends here, and it goes into another's by that one's state (CatchJoinTick). By each kind's rule (CommandEndOf):
// what means something only to the lockstep that ends (kOver) goes, on its frames and in its queue, the rest goes first into the one it joins. A thing
// going into this copy's own world (kCmdItem, several words) is of the first sort: its first words may have been played alone (the rest was refused
// on every copy), or the group has it (a purse's change it got long ago was added again). This copy still knows it, and puts in what is lacking there.
// Last, the frames it has played: a return given up from here on plays from tick 0, and did his last commands again.
// (The tests' kinds stand for a player's own.) DC_NETPLAY_MUTATE=taken_items_kept (twin): all of it goes in, as before.
void CommandsRejoin() {
    const std::size_t back = NetplayMutated("taken_commands_dropped") ? 0 : CommandsBack(g_link.tick);
    const std::size_t over = NetplayMutated("taken_items_kept") ? 0 : std::erase_if(g_command_queue, [](const NetCommand &command) {
        return command.kind != kCmdTest && command.kind != kCmdServe && CommandEndOf((NetCommandKind) command.kind) == CommandEnd::kOver;
    });

    for (Slot &slot : g_link.local) {
        slot.command = NetCommand{};
    }
    if (back > 0 || over > 0) {
        std::fprintf(stderr, "catchup: %zu of this copy's commands were on its own lockstep's frames (from tick %lld): the %zu waiting go out in the lockstep it joins, "
                             "%zu ended with its own\n", back, (long long) g_link.tick, g_command_queue.size(), over);
    }
}

// Once this copy's worlds know it is apart (what changes here from now on is told to the others), in the order they were made.
void CommandsLand(PeerIx px) {
    const std::vector<NetCommand> left = std::exchange(g_commands_left, {});

    for (const NetCommand &command : left) {
        if (CommandEndOf((NetCommandKind) command.kind) == CommandEnd::kHeard) {
            ApplyCommand(RootCatch(), px, g_link.player.or_host(), command, g_link.tick); // (taken as one heard apart, which records itself)
        } else {
            NetplayQueueCommand(command);
        }
    }
}
} // namespace netplay_internal

void NetplayQueueCommand(const NetCommand &command) {
    if (command.kind == kCmdNone) {
        return;
    }

    if (!g_link.up && !g_commands_left.empty()) { // (coop-cmdqueue: behind those made before it, this tick)
        g_commands_left.push_back(command);
        return;
    }

    const int  player = g_link.player.has() ? g_link.player.n() : 1;
    // coop-stayer36: a command made while a star join is served (a datagram of the joiner's: a slot record of its from apart) is the group's, queued
    // for the lockstep, and the join's recording takes it as every lockstep command (StarJoinRecordCommand). It was taken as the join's alone
    // (recorded, applied on the serving copy only), OUT OF SYNC at J + 4. coop-peerargs: the game's commands are always the own lockstep's
    // (RootCatch): no join's catch-up is swapped in around them any more (the twin star_scope_command_alone, which restored the swap's way, is gone).
    const bool recorded = SenderRecordsCatchup(RootCatch());

    if (g_link.up && !recorded) {
        if (LoneJoinRests(RootCatch())) { // coop-onesender
            std::fprintf(stderr, "netplay: one sender: command %d waits for this copy's first tick (%zu wait) [link tick %lld]\n", (int) command.kind, g_command_queue.size() + 1,
                         (long long) g_link.tick);
        }
        g_command_queue.push_back(command);
        return;
    }

    const std::int32_t delta[5] = {kWhatCommandDelta, player | command.kind << 8 | command.a << 16, (std::int32_t) command.b,
                                   (std::int32_t) command.c, 0};

    const std::size_t had = RootCatch().so.deltas.size();

    if (!g_link.up || recorded) {
        NetplayCatchupDelta(delta);
    }
    // coop-stabfix1: recorded (alone or as a catch-up's sender), it waits for the start of its recorded tick, as the replay has it.
    if (RootCatch().so.deltas.size() > had && !RootCatch().so.replay && !NetplayMutated("recorded_command_at_once")) {
        g_recorded_commands.push_back({player, command, RootCatch().so.deltas.back().tick});
        if (recorded) {
            std::fprintf(stderr, "catchup: command %d for player %d recorded at tick %lld, applied as that tick starts\n", (int) command.kind, player,
                         (long long) RootCatch().so.deltas.back().tick);
        }
        return;
    }
    if (recorded) {
        std::fprintf(stderr, "catchup: command %d for player %d applied on the catch-up's recorded tick %lld\n", (int) command.kind, player,
                     (long long) g_link.tick);
    }
    // (coop-peerargs: the link's own peer, as the own lockstep's commands: it read a PeerScope's, a star join's under StarJoinStart)
    ApplyCommand(RootCatch(), RootPeer(), g_link.player.or_host(), command, g_link.tick); // (as player above: no link, the game's own player 1)
}

std::size_t NetplayCommandsWaiting() {
    return g_command_queue.size();
}

// Whether one of this copy's own commands of that kind is queued or on a tick not played yet.
bool NetplayCommandOnItsWay(std::uint8_t kind) {
    const auto is = [kind](const NetCommand &command) { return command.kind == kind; };
    bool       found = std::any_of(g_command_queue.begin(), g_command_queue.end(), is) || std::any_of(g_commands_left.begin(), g_commands_left.end(), is) ||
                 std::any_of(g_recorded_commands.begin(), g_recorded_commands.end(), [&is](const RecordedCommand &recorded) { return is(recorded.command); });

    for (std::int64_t frame = g_link.tick; g_link.up && !found && frame <= g_link.newest; frame++) {
        const Slot &slot = g_link.local[frame % kRing];

        found = slot.frame == frame && is(slot.command);
    }
    return found;
}

void NetplaySetCommandHandler(std::uint8_t kind, NetCommandHandler handler) {
    g_command_handlers[kind] = handler;
}

void NetplayApplyRecordedCommand(const std::int32_t delta[5]) {
    NetCommand command;

    command.kind = (std::uint8_t) ((delta[1] >> 8) & 0xFF);
    command.a = (std::uint8_t) ((delta[1] >> 16) & 0xFF);
    command.b = (std::uint16_t) delta[2];
    command.c = (std::uint32_t) delta[3];
    if (const coop::MaybePlayer p = coop::PlayerFromWire(delta[1] & 0xFF); p.has()) { // (a recording's word: a player or none)
        ApplyCommand(RootCatch(), RootPeer(), p.get(), command, g_link.tick); // (a catch-up's recording: the link's own peer)
    }
}

bool NetplayCatchupDelta(const std::int32_t delta[5], std::int64_t tick) {
    // The no_catchup_deltas twin: the recording leaves the change out (the old order), so the joiner's replay lacks it.
    if (!SendsState(RootCatch()) || RootCatch().so.replay || RootCatch().so.checkpoint.empty() || !Catchup(RootCatch())) {
        return false;
    }

    Solo::Delta entry{!RootCatch().so.on ? 0 : tick >= 0 ? tick : g_link.tick, {}};

    std::memcpy(entry.value, delta, sizeof entry.value);
    RootCatch().so.deltas.push_back(entry);
    std::fprintf(stderr, "catchup: player 2's change from apart recorded at tick %lld\n", (long long) entry.tick);
    // coop-catchuprace test hook (DC_NETPLAY_TEST_CLOSE_ON_DELTA=1, the host): a change recorded after the first blob closes the
    // catch-up on its own tick, so it is recorded at J every run (train 53's in-sync red: her replay ended before J).
    return true;
}

// coop-lobbyslots: a controller's device as SDL names it, the same in every copy on this PC (pad numbers are each copy's
// own order). The pads' slots are numbered by their player index (input.cpp sets it to the slot), so pad's gamepad is the
// one with that index; its HID path, else its serial, else "" (the number is then all there is).
std::string NetplayPadDevice(int pad) {
    SDL_Gamepad *gamepad = pad >= 0 ? SDL_GetGamepadFromPlayerIndex(pad) : nullptr;
    const char  *path = gamepad != nullptr ? SDL_GetGamepadPath(gamepad) : nullptr;
    const char  *serial = gamepad != nullptr ? SDL_GetGamepadSerial(gamepad) : nullptr;

    return path != nullptr && path[0] != '\0' ? std::string(path) : serial != nullptr && serial[0] != '\0' ? std::string("serial:") + serial : std::string();
}

int NetplayPadOfDevice(const std::string &device) {
    for (int pad = 0; pad < kInputPadCount && !device.empty(); pad++) {
        if (NetplayPadDevice(pad) == device) {
            return pad;
        }
    }
    return -1;
}

// coop-ingamelobby stage 4: a seat taken in the in-game lobby, its copy started now. The link holds two players: only on the copy
// that hosts (player 1) while it plays alone (no link up), listening for its joiner.
// coop-sixseats (step 4): a joining PC's local seats' copies: started as the host's are, each joining the host this copy joins (not
// 127.0.0.1). Refused on the host (its own NetplayLobbyHandOffsNow) and on a copy not joining.
// coop-v03pt2-g13e (same rules on every PC): a joining PC's Multiwindow pick opens its window now, joining the host this copy joined
// (NetplayLocalSpawnWindowPc, as the host's PC's pick does).
unsigned long NetplayLobbyGuestOpenWindowPc(int pad, std::uint64_t identity, char *why, unsigned long why_size) {
    if (g_role != 2 || g_join_peer.empty()) {
        std::snprintf(why, why_size, "%s", g_role != 2 ? "this copy is not a joiner" : "no host address to join");
        return 0;
    }
    g_spawn_join = g_join_peer;
    const unsigned long pid = NetplayLocalSpawnWindowPc(NetplayActivePad(), pad, identity, why, why_size);
    g_spawn_join.clear();
    return pid;
}

bool NetplayLobbyGuestHandOffsNow(char *why, unsigned long why_size) {
    if (g_role != 2 || g_join_peer.empty()) {
        std::snprintf(why, why_size, "%s", g_role != 2 ? "this copy is not a joiner" : "no host address to join");
        g_handoffs.clear();
        return false;
    }
    g_spawn_join = g_join_peer;
    SpawnHandOffs();
    g_spawn_join.clear();
    return true;
}

// coop-six wave 4 (4f, item 6): a linked host's in-game seat for players 3-6 too (its copy joins by the star join beside the lockstep),
// where the lobby serves a seat's join while linked (NetplayLobbyServesSeatJoin). DC_NETPLAY_MUTATE=star_play_seats_off (twin): a linked
// game takes no seat, as before.
bool NetplayLobbyHandOffsNow(char *why, unsigned long why_size) {
    const bool  star = g_link.up && NetplayLobbyServesSeatJoin() && !NetplayMutated("star_play_seats_off");
    const char *refused = g_role != 1 ? "this game is not hosting (host it from the title's MULTIPLAYER)" : g_link.up && !star ? "a player is in already"
                        : !g_link.up && !g_link.listening ? "this game is not listening for players" : nullptr;
    if (refused != nullptr) {
        std::snprintf(why, why_size, "%s", refused);
        g_handoffs.clear();
        return false;
    }
    SpawnHandOffs();
    return true;
}

// (the tick of this step's pads: live_from is the schedule's, alike on every copy and in a replay of it)
bool NetplayArriverRests(coop::PlayerNum player) {
    const std::int64_t tick = g_link.tick - 1;

    return g_link.up && (CopiesAt(tick) & CopyBit(player)) != 0 && tick < g_link.live_from[player.slot()];
}

// coop-six wave 4 (the measurement step): coop_perf.hpp's CoopPerfLogTick, fed from here (the game's mode and this copy's pad).
void NetplayPerfLogTick() {
    static const bool on = TestEnv("DC_PERF_LOG") != nullptr;

    if (!on) {
        return;
    }
    const int  player = g_link.up ? g_link.player.n() : 1;
    const int  zone = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 2 : 1) : mode == GAME_MODE_DUNGEON ? 3 : 0;
    // (a house runs its own loop, its own mode: the town's stays a map jump inside, CoopTownRoomModeNow is the room's, 0 its walk)
    const bool control = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? CoopTownRoomModeNow() == 0 : ::GameMode == ED_MODE_WALK) : mode == GAME_MODE_DUNGEON ? gameTask == GAME_TASK_PLAY && BtEventMode == 0 : false;
    const int  pad = OwnPad(player);
    const unsigned buttons = g_link.up ? g_link.synced[player - 1].buttons : pad >= 0 ? InputGetPad(pad).buttons : 0u;

    const int where = (int) mode * 100000 + (int) MapNo * 100 + (mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? UserStatus->cur_floor + 1 : 0);
    const int state = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 1000 + CoopTownRoomModeNow() : (int) ::GameMode) : mode == GAME_MODE_DUNGEON ? (int) gameTask : -1;

    CoopPerfLogTick((long long) (g_link.up ? g_link.tick : -1), player, zone, buttons, control, where, state);
    // coop-entrancewait: its entrance plays (a floor's scene, or its own walk), and its presses taken: control, no walk of its own (its
    // pad neutral) and its own pads live (at rest by agreement from its join's J, live_from)
    const bool walks = g_link.up && coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer();
    const bool live = !g_link.up || g_link.tick >= g_link.live_from[g_link.player.get().slot()];
    CoopPerfLogEntrance(mode == GAME_MODE_DUNGEON && (BtEventMode != 0 || walks), g_arrival_black, control && !walks && live);
