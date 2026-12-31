// coop_lobby.cpp's part: the playing mode (the in-game lobby). Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- coop-ingamelobby: the playing mode (coop_lobby.hpp). The pre-game lobby's own screen is not reused: its fade is the game's
// (CFade), its window textures are read into the game's read buffer and its boards load the members' models, none of which a running
// game can give up; this mode draws with fills and text alone and keeps the seat table (g) as the game's start left it.
void PlayingShut();
namespace {
enum class PlayRow { Layout, MyCode, FriendCode, Steam, Close };

struct Playing {
    bool on = false;
    std::uint16_t pad_last[kInputPadCount] = {}; // coop-ingamelobby stage 4: each controller's buttons last frame (a seat's Start)
    std::size_t   test_done = 0;                 // (DC_LOBBY_TEST_INGAME_PAD's presses made)
    std::int64_t  stepped = 0;                   // coop-quitgone: the game frame its menu last stepped it (PlayingStep)
    bool shared = false; // coop-ingamelobby stage 3: the split screen's shared screen (this copy opened it)
    bool        models = false; // coop-ingamelobby stage 2: the members' 3D models in the wells (else their portraits: models_why)
    std::string models_why;
    int  row = 0;
    int  frames = 0;
    std::chrono::steady_clock::time_point pressed{}; // coop-lobbystall: the open's press (its first frames timed from it)
    std::chrono::steady_clock::time_point drawn{};   // (the last frame's draw)
    double longest = 0.0;                            // (the longest frame-to-frame gap of the first frames, ms)
    int    draws = 0;
    double draw_ms = 0.0;
    bool   seats_said = false; // (coop-v03pt2-g1: each present seat's member said once an open)
    int    for_view = -1;      // (coop-pt4lobbyshape: view 0's lobby opened on that pane-mate's ask; -1 its own player's)
    std::int64_t drawn_frame = -1; // (the game frame it was last drawn: PlayingFrame draws it once a frame)
};
Playing g_play;
COOP_LOCAL(g_play, "this copy's lobby screen and its join picks (before the link: each copy's own)");
int g_play_opens = 0; // (tests: DC_LOBBY_TEST_INGAME_PAD's "/k": this copy's in-game lobby opens so far)
COOP_LOCAL(g_play_opens, "a test hook's count of this copy's own lobby opens");

std::vector<PlayRow> PlayRows() {
    std::vector<PlayRow> rows;
    int                  players[kSplitMaxViews] = {};
    const int            split = SplitPanePlayers(players);
    if (split >= 2 && SplitLayoutsFor(split).size() > 1) {
        rows.push_back(PlayRow::Layout); // (a split screen's players alone: never a multi-screen or online player's)
    }
    if (!g.guest && !g.local_only && !coop::LinkPlayer().joiner()) {
        rows.push_back(PlayRow::MyCode);
        rows.push_back(PlayRow::FriendCode);
        rows.push_back(PlayRow::Steam);
    }
    rows.push_back(PlayRow::Close);
    return rows;
}

std::string LayoutName(SplitLayout layout, const int players[kSplitMaxViews]) {
    const auto p = [&](int i) { return "P" + std::to_string(players[i]); };
    switch (layout) {
        // (the developer, 11-21: two players' choices are "Vertical" (the window split by a vertical line: side by side) and "Horizontal"
        // (by a horizontal line: one over the other), wherever they show)
        // (DC_LOBBY_MUTATE=layout_names_old, the twin: "Side by side" and "Stacked", as before)
        case SplitLayout::SideBySide: return Mutated("layout_names_old") ? "Side by side" : "Vertical";
        case SplitLayout::TopBottom: return Mutated("layout_names_old") ? "Stacked" : "Horizontal";
        case SplitLayout::Quadrants: return "Quadrants";
        case SplitLayout::Wide0: return p(0) + " wide";
        case SplitLayout::Wide1: return p(1) + " wide";
        case SplitLayout::Wide2: return p(2) + " wide";
        case SplitLayout::Tall0: return p(0) + " tall";
        case SplitLayout::Tall1: return p(1) + " tall";
        case SplitLayout::Tall2: return p(2) + " tall";
    }
    return "?";
}

// coop-connpanel: the split screen's LAYOUT (in play, under the cards: Down; Left/Right change it).
bool LayoutOffered() {
    if (!PlayingShown()) {
        return false;
    }
    int players[kSplitMaxViews] = {};
    const int split = SplitPanePlayers(players);
    return split >= 2 && SplitLayoutsFor(split).size() > 1;
}

void LayoutStep(int step) {
    int                            players[kSplitMaxViews] = {};
    const int                      split = SplitPanePlayers(players);
    const std::vector<SplitLayout> offered = SplitLayoutsFor(split);
    if (offered.empty()) {
        return;
    }
    const auto at = std::find(offered.begin(), offered.end(), SplitLayoutNow());
    int        i = at == offered.end() ? 0 : static_cast<int>(at - offered.begin());
    i = (i + (step > 0 ? 1 : static_cast<int>(offered.size()) - 1)) % static_cast<int>(offered.size());
    if (SplitSetLayout(offered[static_cast<std::size_t>(i)])) {
        SoundMove();
        std::fprintf(stderr, "lobby: in-game: player %d picks the layout %s (%s)\n", coop::OwnPlayer().or_host().n(),
                     SplitLayoutKey(offered[static_cast<std::size_t>(i)]), LayoutName(offered[static_cast<std::size_t>(i)], players).c_str());
    }
}

Pad PlayPad() {
    Pad pad;
    constexpr int kButtons[] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE, PAD_SELECT}; // (Select: coop-friendrow)
    for (const int b : kButtons) {
        pad.down |= GamePad.Down(b) != 0 ? b : 0;
        pad.on |= GamePad.On(b) != 0 ? b : 0;
    }
    return pad;
}
// coop-ingamelobby stage 4 test hook (DC_LOBBY_TEST_INGAME_PAD="N:what@frame,..."): controller N's presses (start, left, right, up, down,
// cross, circle) at that frame of the in-game screen, in order, as if made on it. Logged "lobby: in-game: test pad press".
std::uint16_t PlayingTestPadPress(int pad) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_INGAME_PAD");
    if (spec == nullptr) {
        return 0;
    }
    const std::string all = spec;
    std::size_t       at = 0, index = 0;
    while (at < all.size()) {
        const std::size_t end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < g_play.test_done) {
            continue;
        }
        // (coop-v03pt2-g1: "N:what@frame/k" is made at the k-th open of this copy's in-game lobby alone (1 up), skipped at the others)
        if (const std::size_t slash = item.find('/'); slash != std::string::npos && std::atoi(item.c_str() + slash + 1) != g_play_opens) {
            g_play.test_done++;
            continue;
        }
        const int         item_pad = std::atoi(item.c_str()) - 1;
        const std::size_t colon = item.find(':'), sign = item.find('@');
        const std::string what = colon != std::string::npos ? item.substr(colon + 1, sign == std::string::npos ? std::string::npos : sign - colon - 1) : "";
        if (item_pad != pad || g_play.frames < (sign != std::string::npos ? std::atoi(item.c_str() + sign + 1) : 0)) {
            return 0;
        }
        g_play.test_done++;
        std::fprintf(stderr, "lobby: in-game: test pad press %s on controller %d\n", what.c_str(), pad + 1);
        return what == "start" ? kInputStart : what == "left" ? kInputLeft : what == "right" ? kInputRight : what == "up" ? kInputUp
             : what == "down" ? kInputDown : what == "cross" ? kInputCross : what == "circle" ? kInputCircle : 0;
    }
    return 0;
}

// DCO-890 (the steps audit's S15, its pane half): a seat taken in play starts a new copy in a new pane. Its player's
// number may carry the split session's "gone" marks of whoever had that seat before (SplitPlayerGone: a player 3-6 who quit or dropped,
// marked as the members command took them out). Only a link's start cleared them, and a player past the second comes back by the star
// join, which has none of its own on this copy: the window's owner read the new pane's player as dropped as soon as its copy said its
// number (PLAYER 3 DISCONNECTED on a pane whose game joined and played). The new pane starts with no marks, whatever the seat.
// DC_LOBBY_MUTATE=play_pane_marks_kept (twin): kept, as before.
static void PlayingPaneFresh(int seat) {
    if (!Mutated("play_pane_marks_kept")) {
        SplitPlayerBack(seat + 1);
    }
}

// coop-pt4joinflow (Jep's playtest 4, report 4: "if P3 joins and hits multiscreen, they can't leave afterwards"): a split screen's shared lobby
// (SplitLobbySpanBegin) shows its opener's view across the window and holds every other view, its presses forwarded to that lobby. A pane added
// for a seat taken in play is no pane-mate in this lobby: its copy runs its own card (profile, member, Leave?). Held, its card was never drawn
// and its Left/Right moved this lobby's Layout row, its Circle closed it, its Leave? never moved. The seat's pane comes in, so the shared screen
// ends: every pane shows again, this lobby stays open in its opener's pane. Players 1-6 alike (any view that opened it).
// DC_SPLIT_MUTATE=span_holds_joiner (the twin, with the split side): the shared screen kept over the new pane, as before.
void PlayingSpanYields(int s) {
    if (!g_play.shared || SplitTwinOn("span_holds_joiner")) {
        return;
    }
    SplitLobbySpanEnd();
    g_play.shared = false;
    // coop-pt4lobbyshape: a lobby view 0 opened on a pane-mate's ask is that window's shared screen alone: no menu of view 0's own player lies
    // under it (he plays on), and its asker's presses reach it only while held. Its shared screen over, it closes (the asker back on its ring,
    // the seat's card on its pane), as the asker's own Circle would. DC_LOBBY_MUTATE=mate_lobby_stays (twin): left up in view 0's pane over
    // his free play, its asker no longer driving it.
    if (g_play.for_view > 0 && !Mutated("mate_lobby_stays")) {
        const int asker = g_play.for_view;
        PlayingShut();
        std::fprintf(stderr, "lobby: in-game lobby closed: seat %d's pane runs its own card, and this lobby was view %d's ask (its shared screen alone)\n",
                     s + 1, asker);
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's pane runs its own card: the shared screen ends, this lobby in its own pane\n", s + 1);
}

// The seat's copy started now: its own window, or a pane (this one window made a split screen first); it joins this game as a load,
// its card asking its profile and member on its own screen.
void HandOffPlaying(int s) {
    Seat       &seat = g.seats[s];
    bool        split = !seat.screen_multi;
    char        why[128] = "";
    int         view = 1;
    if (split && !SplitView()) {
        split = SplitStartSession(2, why, sizeof why);
        if (!split) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: in-game: split screen for seat %d: %s\n", s + 1, split ? "this window is split" : why);
    } else if (split) {
        // coop-six wave 4 (4f, item 6): a window split already (this copy its view 0) lays out one more pane for the seat
        view = SplitAddView(why, sizeof why);
        split = view > 0;
        if (!split) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: in-game: split screen for seat %d: %s\n", s + 1, split ? ("pane " + std::to_string(view) + " added").c_str() : why);
    }
    if (split) {
        PlayingSpanYields(s);
        PlayingPaneFresh(s);
        NetplayLobbyHandOffSplit(s, g.host_pad, seat.pad, seat.identity, SplitSessionName(), view);
    } else {
        NetplayLobbyHandOff(s, g.host_pad, seat.pad, seat.identity);
    }
    if (!NetplayLobbyHandOffsNow(why, sizeof why)) {
        SoundRefuse();
        Note(std::string("No seat now: ") + why);
        std::fprintf(stderr, "lobby: in-game: seat %d's copy not started: %s\n", s + 1, why);
        seat = Seat{};
        NetplayLobbyPinPad(-1);
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's %s started on controller %d: it joins this game as a load\n", s + 1,
                 split ? "pane" : "own window", seat.pad + 1);
}

// coop-ingamelobby part 2, stage 4 (the developer, 11-20: "mid-game seats join from it (a local multi window, or a split seat from a one-window
// game), each as join-as-load, nobody reset"): a controller on this PC other than player 1's takes a seat with Start; its card asks
// Split Screen or Multiwindow (Up/Down/Left/Right, Circle gives it back) and Cross starts its copy. The link holds two players: a seat
// while player 1 plays alone, on the copy that hosts. DC_LOBBY_MUTATE=ingame_seats_off (twin): no seat in play, as before.
// coop-six wave 4 (4f, item 6): a host whose game is linked takes a seat too, for players 3-6, where its lobby serves their joins while
// linked (NetplayLobbyServesSeatJoin): the first seat whose player is neither seated nor in the link; its copy joins by the star join
// beside the lockstep. A window split already (this copy its view 0) adds a pane. DC_LOBBY_MUTATE=play_seats_two (twin): seat 2 alone,
// the host unlinked and unsplit, as before.
int PlayingFreeSeat() {
    if (Mutated("play_seats_two")) {
        return g.seats[1].present ? -1 : 1;
    }
    // coop-p3join: a seat the link can take now (NetplayLinkTakesJoiner, the one rule); before, any seat not "taken", where nobody is taken
    // while unlinked: seat 3 given with seat 2 held, its copy black for good. DC_LOBBY_MUTATE=unlinked_seats_past_two (twin): as before.
    // coop-v04-seats: and while this host plays apart from everyone, a seat a friend from the title could take now (NetplayLoneTakesSeat,
    // coop-seattwo's rule), never one kept for a dropped player: a controller on this PC got no seat while player 2 was apart ("Seats 3-6 open
    // once player 2 is in") and had to press Start again later. DC_LOBBY_MUTATE=lone_local_seat_shut (twin): the link's rule alone, as before.
    for (int s = 1; s < LinkSeats(); s++) {
        const bool lone = NetplayLoneTakesSeat(s) && !g_gone_seats[s].present && !Mutated("lone_local_seat_shut");
        if (!g.seats[s].present && (lone || (Mutated("unlinked_seats_past_two") ? !NetplayPlayerTaken(coop::PlayerFromWire(s + 1)) : NetplayLinkTakesJoiner(coop::PlayerFromWire(s + 1))))) {
            return s;
        }
    }
    return -1;
}

void StepPlayingGuestSeats();

void StepPlayingSeats() {
    if (g.guest) {
        StepPlayingGuestSeats();
        return;
    }
    const bool linked_ok = NetplayLobbyServesSeatJoin() && !Mutated("play_seats_two");
    const bool split_ok = SplitView() && SplitViewIndex() == 0 && !Mutated("play_seats_two");
    if (Mutated("ingame_seats_off") || g.guest || (NetplayLinkUp() && !linked_ok) || coop::LinkPlayer().joiner() || (SplitView() && !split_ok)) {
        return;
    }
    if (g.host_pad < 0) {
        g.host_pad = NetplayActivePad();
    }
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = PlayingTestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        const InputPadState state = PadAlone(pad, tests);
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g_play.pad_last[pad]);
        g_play.pad_last[pad] = static_cast<std::uint16_t>(state.buttons);
        if (pad == g.host_pad || down == 0) {
            continue;
        }
        const int s = SeatOfPad(pad);
        if (s < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            const int free = PlayingFreeSeat();
            if (free < 0) {
                SoundRefuse();
                // (coop-p3join: unlinked, seats 3-6 open once player 2 plays with him again)
                const bool waits_link = !NetplayLinkUp() && !Mutated("unlinked_seats_past_two");
                Note(waits_link ? (Mutated("note_unfitted") ? "No open seat until player 2 plays with you again" : "Seats 3-6 open once player 2 is in")
                               : "No open seat"); // (coop-pt6c-lobbyseat: fits its box; note_unfitted's twin: the old words too)
                std::fprintf(stderr, "lobby: in-game: controller %d gets no seat%s\n", pad + 1,
                             waits_link ? ": this game plays unlinked and seat 2 is held, and seats 3-6 join only a linked game" : "");
                continue;
            }
            SoundPick();
            TakeLocalSeat(free, pad);
            NetplayLobbyPinPad(g.host_pad); // (player 1's rows his controller's alone now)
            std::fprintf(stderr, "lobby: in-game: controller %d took seat %d: split screen or multiwindow?\n", pad + 1, free + 1);
            continue;
        }
        Seat &seat = g.seats[s];
        if (!seat.screen_ask) {
            continue;
        }
        if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
            seat.screen_multi = !seat.screen_multi;
            SoundMove();
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: controller %d gave seat %d back\n", pad + 1, s + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            seat = Seat{};
            NetplayLobbyPinPad(-1);
        } else if (down & kInputCross) {
            PickScreen(s);
            HandOffPlaying(s);
        }
    }
}

// coop-six wave 4 (4f, item 6): a joining PC's controllers take seats in play too, as before the start (StepGuestLocalPads): Start asks the
// host's game for a seat (this copy's link to it carries the lobby's words), the host's table names it (PlayingGuestReceive), its card asks
// Split Screen or Multiwindow, Cross starts its copy: a pane of this window (split already: one more pane) or a window, joining the host as
// that seat's player by the star join. DC_LOBBY_MUTATE=play_seats_two (twin): no seat on a guest in play, as before.
void PlayingGuestHandOff(int k) {
    auto       &l = g.locals[k];
    bool        split = !l.screen_multi;
    char        why[128] = "";
    int         view = 1;
    if (split && !SplitView()) {
        split = SplitStartSession(2, why, sizeof why);
    } else if (split) {
        view = SplitAddView(why, sizeof why);
        split = view > 0;
    }
    if (!l.screen_multi && !split) {
        Note("Split screen: " + std::string(why) + " - its own window instead");
    }
    if (split) {
        PlayingSpanYields(l.seat);
        PlayingPaneFresh(l.seat);
        NetplayLobbyHandOffSplit(l.seat, NetplayActivePad(), l.pad, l.identity, SplitSessionName(), view);
    } else {
        NetplayLobbyHandOff(l.seat, NetplayActivePad(), l.pad, l.identity);
    }
    if (!NetplayLobbyGuestHandOffsNow(why, sizeof why)) {
        SoundRefuse();
        Note(std::string("No seat now: ") + why);
        std::fprintf(stderr, "lobby: in-game: seat %d's copy (this joining PC) not started: %s\n", l.seat + 1, why);
        SendLocal(kBye, k);
        l = State::GuestLocal{};
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's %s started on controller %d (this joining PC): it joins the host's game\n", l.seat + 1,
                 split ? ("pane (view " + std::to_string(view) + ")").c_str() : "own window", l.pad + 1);
}

void StepPlayingGuestSeats() {
    if (Mutated("ingame_seats_off") || Mutated("play_seats_two") || !GuestLocalsOn() || !NetplayLinkUp() || (SplitView() && SplitViewIndex() != 0)) {
        return;
    }
    const int own = NetplayActivePad();
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = PlayingTestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        const InputPadState state = PadAlone(pad, tests);
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g_play.pad_last[pad]);
        g_play.pad_last[pad] = static_cast<std::uint16_t>(state.buttons);
        if (pad == own) {
            continue;
        }
        int k = -1;
        for (int i = 0; i < kSeats; i++) {
            k = g.locals[i].pad == pad ? i : k;
        }
        if (k >= 0 && g.locals[k].seat < 0 && g_play.frames % 15 == 0) {
            SendLocal(kHello, k); // (again till the host's table names its seat: a datagram may be lost)
        }
        if (down == 0) {
            continue;
        }
        if (k < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            for (int i = 0; i < kSeats && k < 0; i++) {
                k = g.locals[i].pad < 0 ? i : -1;
            }
            if (k < 0) {
                continue;
            }
            auto &l = g.locals[k];
            l = State::GuestLocal{};
            l.pad = pad;
            l.screen_multi = CardMultiFirst();
            l.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(pad + 11))) | 1;
            SoundPick();
            std::fprintf(stderr, "lobby: in-game: controller %d on this joining PC asks the host for a seat\n", pad + 1);
            SendLocal(kHello, k);
            continue;
        }
        auto &l = g.locals[k];
        if (l.seat < 0 || !l.screen_ask) {
            continue;
        }
        if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
            l.screen_multi = !l.screen_multi;
            SoundMove();
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: controller %d gave seat %d back (this joining PC)\n", pad + 1, l.seat + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            SendLocal(kBye, k);
            l = State::GuestLocal{};
        } else if (down & kInputCross) {
            SoundPick();
            l.screen_ask = false;
            SeatCopyStarts(l);
            PlayingGuestHandOff(k);
        }
    }
}

// A guest in play: the host's table for one of this PC's seats asked in play names it (the rest of the table is the game's, not this copy's).
bool PlayingGuestWaits() {
    for (const auto &l : g.locals) {
        if (l.pad >= 0 && l.seat < 0) {
            return true;
        }
    }
    return false;
}

void PlayingGuestReceive(const Wire &wire) {
    if (wire.kind != kTable || wire.your_seat >= kSeats) {
        return;
    }
    for (auto &l : g.locals) {
        if (l.pad >= 0 && l.seat < 0 && wire.seats[wire.your_seat].identity == l.identity) {
            l.seat = wire.your_seat;
            l.screen_ask = true;
            std::fprintf(stderr, "lobby: in-game: the host gives controller %d on this joining PC seat %d: split screen or multiwindow?\n", l.pad + 1, l.seat + 1);
        }
    }
}

bool PlayingShown() {
    return g_play.on && !Mutated("ingame_box");
}

// The member seat s's player holds now (coop_members), else -1; this copy's own seat falls back on the game's player (a game with no member
// record yet). DC_LOBBY_MUTATE=play_seat_game_player (twin): this copy's seat the game's player, the others their lobby picks, as before.
int PlayingSeatMember(int s) {
    const bool own = s == (g.guest ? g.me : 0);
    if (const int holds = KeptMemberOf(s, g.seats[s].identity, g.seats[s].name); holds >= 0 && !Mutated("play_seat_game_player")) {
        return holds;
    }
    return own && UserStatus != nullptr ? UserStatus->cur_chara : -1;
}

// coop-v03pt2-g1 (Jep's v0.3 playtest 2, report 19: he played Xiao (a swap), his in-game lobby showed his seat as Toan, so her rejoining card
// locked Xiao; the host's late join gave her Goro while her copy had locked Xiao): a seat in play shows the member its player holds now (the
// members' own record, coop_members: a swap, a trade or a forced member sticks; the lobby is the start only), never its lobby pick nor the
// game's player (cur_chara: Toan for player 1 since R3, whoever he plays). Every present seat, each draw, players 1-6 alike.
void PlayingSeatsHold() {
    for (int s = 0; s < kSeats; s++) {
        Seat &seat = g.seats[s];
        if (!seat.present || seat.naming || seat.leaving) {
            continue;
        }
        if (const int holds = PlayingSeatMember(s); holds >= 0 && holds != seat.pick) {
            std::fprintf(stderr, "lobby: in-game: seat %d shows %s, the member its player holds now (its pick was %d)\n", s + 1, kMembers[holds], seat.pick);
            seat.pick = holds;
        }
    }
}

// A game not started from the lobby has no seat table: this copy's own player takes seat 1 (the host) or its own seat, as
// PlayingReceive seats the host for a joiner's card.
void PlayingSeatHere() {
    Seat &mine = g.seats[g.guest ? g.me : 0];
    if (mine.present) {
        return;
    }
    mine = Seat{};
    mine.present = true;
    mine.local = true;
    mine.active = true;
    mine.identity = Identity();
    ReadProfiles();
    if (const Profile *profile = ProfileOf(Identity())) {
        mine.name = profile->name;
    }
    if (UserStatus != nullptr) {
        mine.pick = PlayingSeatMember(g.guest ? g.me : 0);
    }
    std::fprintf(stderr, "lobby: in-game: seat %d is this copy's own player (a game not started from the lobby)\n", (g.guest ? g.me : 0) + 1);
}
} // namespace

namespace {
// The lobby's screen opens on this copy: by its own player's MULTIPLAYER (for_view -1), or, on a split window's view 0, for the pane-mate
// of that view who asked (coop-pt4lobbyshape: player `for_player`).
bool PlayingOpenHere(int for_view, int for_player) {
    const auto pressed = std::chrono::steady_clock::now();
    // coop-lobbycards4 (player 2, joined into a running game, read "Your seat: 1  Toan, locked"): her card closes as the host's game takes
    // it, and the join's Hellos after it start afresh at seat 1 (NetTick). In play a joined copy's seat is its player's own, 2 to 6 alike.
    // DC_LOBBY_MUTATE=play_seat_stale (twin): whatever the join left.
    if (const coop::MaybePlayer own = coop::OwnPlayer(); g.guest && own.has() && !Mutated("play_seat_stale")) {
        g.me = own.get().slot();
    }
    g_play = Playing{};
    g_play.on = true;
    g_play.for_view = for_view;
    g_play_opens++;
    g_play.pressed = pressed;
    g_play.stepped = static_cast<std::int64_t>(dc::app::GameFrameCount());
    g_play.shared = SplitLobbySpanBegin(for_view); // (a split screen's: the shared screen across the window, the pane-mates held)
    if (for_view > 0 && !g_play.shared) {
        g_play.on = false;
        std::fprintf(stderr, "lobby: in-game: player %d's ask for this window's lobby dropped: its shared screen did not begin\n", for_player);
        return false;
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        g_play.pad_last[pad] = static_cast<std::uint16_t>(PadAlone(pad, kNoTests).buttons); // (coop-pt6c-lobbyseat: each as itself)
    }
#if DC_LOBBY_MODELS
    // the members' models, in the lobby's own blocks, where there is room (else portraits); each seated player's model locked in
    lobbymodels::GameTexturesSaid("before the lobby's models");
    {
        // (coop-lobbystall: loaded one a frame after the press, the seated players' members first: their wells fill first)
        int  members[kSeats];
        int  queued = 0;
        bool taken[kSeats] = {};
        for (int pass = 0; pass < 2; pass++) {
            for (int m = 0; m < kSeats; m++) {
                const bool seated = std::any_of(std::begin(g.seats), std::end(g.seats), [m](const Seat &seat) { return seat.present && seat.pick == m; });
                if (!taken[m] && (pass == 1 || seated)) {
                    taken[m] = true;
                    members[queued++] = m;
                }
            }
        }
        for (int m = 0; m < kSeats; m++) {
            g.card_state[m] = -1;
        }
        g_play.models = lobbymodels::OpenInPlay(members, queued, g_play.models_why);
        for (int s = 0; s < kSeats && g_play.models; s++) {
            if (g.seats[s].present && g.seats[s].pick >= 0) {
                lobbymodels::SetLocked(g.seats[s].pick, true);
            }
        }
        std::fprintf(stderr, "lobby: in-game: the wells show %s%s\n", g_play.models ? "the members' models" : "the members' portraits: ",
                     g_play.models ? "" : g_play.models_why.c_str());
    }
#endif
    int       players[kSplitMaxViews] = {};
    const int split = SplitPanePlayers(players);
    std::fprintf(stderr, "lobby: in-game lobby opened by player %d (mode %d, %s, rows %zu)\n", for_view > 0 ? for_player : coop::OwnPlayer().or_host().n(),
                 (int) mode, split > 0 ? ("split screen of " + std::to_string(split)).c_str() : "its own window", PlayRows().size());
    if (for_view > 0) {
        std::fprintf(stderr, "lobby: in-game: the window's lobby is this copy's (view 0, %s): opened on view %d's ask\n",
                     g.guest || coop::LinkPlayer().joiner() ? "a joined PC's guest lobby" : "the host's full lobby", for_view);
    }
    std::fprintf(stderr, "lobby: in-game open took %.1f ms on the game thread\n",
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pressed).count());
    return true;
}
} // namespace

bool PlayingOpen() {
    if (Active() || g_play.on || Mutated("ingame_lobby_off")) { // (DC_LOBBY_MUTATE=ingame_lobby_off, the row's twin: nothing opens)
        return false;
    }
    // coop-pt4lobbyshape (Jep's playtest 4 #3, 12-02: player 2 split with player 1 opened a guest's lobby on her own copy, where player 3
    // could not join and the layout did not change; "the people in the splitscreen session should open up the same lobby since they all
    // control it together"): the lobby is the window's, chosen by the window, never by a player's number: on a split window it is view 0's
    // (the window's lead copy: on the host's PC the host's full lobby, on a joined PC that PC's guest lobby), whichever pane opens it. A view
    // past 0 asks view 0 (PlayingFrame there opens it, this copy held under it as a pane-mate). A Multiwindow window is a PC of its own
    // (its own copy's simplified lobby, as before). DC_LOBBY_MUTATE=lobby_opener_copy (twin): the opener's own copy's lobby, as before.
    if (SplitView() && SplitViewIndex() != 0 && !Mutated("lobby_opener_copy")) {
        const bool asked = SplitLobbyAsk();
        std::fprintf(stderr, "lobby: in-game: view %d's player %s\n", SplitViewIndex(),
                     asked ? "asks this window's lead copy (view 0) for the window's lobby" : "gets no lobby: view 0 cannot take an ask now");
        return asked;
    }
    return PlayingOpenHere(-1, 0);
}

bool PlayingOutlived();

// coop-pt4lobbyshape: each frame on a split window's view 0 (the game loop, after the mode's frame): a pane-mate's ask opens the window's
// lobby here, in play; one opened so is stepped and drawn here each frame its own menu (if open) did not already.
void PlayingFrame() {
    if (!SplitView() || SplitViewIndex() != 0) {
        return;
    }
    int player = 0;
    if (const int view = SplitLobbyTakeAsk(&player); view > 0) {
        const bool in_play = mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON;
        if (!in_play || Active() || g_play.on) {
            std::fprintf(stderr, "lobby: in-game: player %d's ask for this window's lobby dropped (%s)\n", player,
                         !in_play ? "this copy is not in play" : g_play.on ? "its lobby is open already" : "the pre-game lobby is up");
        } else {
            PlayingOpenHere(view, player);
        }
    }
    if (!g_play.on || g_play.for_view <= 0 || PlayingOutlived()) {
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(dc::app::GameFrameCount());
    if (g_play.stepped != now) {
        PlayingStep();
    }
    if (g_play.on && g_play.drawn_frame != now) {
        PlayingDraw();
    }
}

bool PlayingOutlived();

bool PlayingHidesHud(const char *what) {
    if (PlayingOutlived() || !g_play.on || Mutated("hud_over_lobby")) {
        return false;
    }
    COOP_LOCAL_FN(log) static std::string said;
    if (said.find(std::string(what) + ";") == std::string::npos) {
        said += std::string(what) + ";";
        std::fprintf(stderr, "lobby: in-game: %s hidden under the lobby's screen\n", what);
    }
    return true;
}

bool PlayingActive() {
    PlayingOutlived();
    return g_play.on;
}

// The in-game screen ends: its models given back, the split screen's shared screen ended.
void PlayingShut() {
    g_play.on = false;
    g.conn = -1;
    g.on_layout = false;
    g.code_open = false;
    if (g_play.shared) {
        SplitLobbySpanEnd();
    }
#if DC_LOBBY_MODELS
    if (g_play.models) {
        lobbymodels::Close();
        g_play.models = false;
        lobbymodels::GameTexturesSaid("after the lobby's models closed");
    }
#endif
}

// The in-game screen closes (Circle).
void PlayingClose(coop::MaybePlayer by) {
    SoundMove();
    PlayingShut();
    std::fprintf(stderr, "lobby: in-game lobby closed by player %d\n", by.n());
}

// coop-quitgone (the sweep of Jep's playtest 1): the screen lives only while the menu it lies over steps it (the ring's step, PlayingStep).
// A menu closed under it (player 2 left his linked town: his town menu's local engine ends, coop_townmenu HisEnd "the town changed") left it
// on: it hid the party rows and notices for good and kept its models' texture blocks, and his next ring showed it again instead of his menu.
// Ended here once its menu has not stepped it for more than 2 frames. DC_LOBBY_MUTATE=lobby_outlives_menu (twin): kept on, as before.
bool PlayingOutlived() {
    const std::int64_t now = static_cast<std::int64_t>(dc::app::GameFrameCount());

    if (!g_play.on || now - g_play.stepped <= 2 || Mutated("lobby_outlives_menu")) {
        return false;
    }
    std::fprintf(stderr, "lobby: in-game lobby closed: the menu under it closed (%lld frames unstepped)\n", static_cast<long long>(now - g_play.stepped));
    PlayingShut();
    return true;
}

void PlayingStep() {
    if (!g_play.on) {
        return;
    }
    g_play.stepped = static_cast<std::int64_t>(dc::app::GameFrameCount());
    g_play.frames++;
#if DC_LOBBY_MODELS
    // coop-lobbystall: the next member's model, one a frame; a seated player's member locked in as it comes
    if (g_play.models) {
        if (const int m = lobbymodels::LoadNext(); m >= 0) {
            for (const Seat &seat : g.seats) {
                if (seat.present && seat.pick == m) {
                    lobbymodels::SetLocked(m, true);
                    break;
                }
            }
        }
    }
#endif
    if (g_play.frames == 1) {
        g.note.clear();
        g.note_frames = 0;
    } else if (g.note_frames > 0 && --g.note_frames == 0) {
        g.note.clear();
    }
    StepPlayingSeats();
    Pad pad = PlayPad();
    // a pane-mate's presses are the lobby's own (any split player moves its rows, changes the layout, closes it)
    int                 from = 0;
    const std::uint32_t mates = g_play.shared ? SplitLobbyTakeForwarded(&from) : 0u;
    if (mates != 0) {
        const int map[][2] = {{kLobbyUp, PAD_UP}, {kLobbyDown, PAD_DOWN}, {kLobbyLeft, PAD_LEFT}, {kLobbyRight, PAD_RIGHT}, {kLobbyCross, PAD_CROSS},
                              {kLobbyCircle, PAD_CIRCLE}};
        for (const auto &m : map) {
            pad.down |= (mates & static_cast<std::uint32_t>(m[0])) != 0 ? m[1] : 0;
        }
        std::fprintf(stderr, "lobby: in-game: player %d's presses (pane-mate) taken by the shared lobby: %u\n", from, mates);
    }
    // (DC_SPLIT_TEST_TYPE=CODE, view 0 of a split screen: once the code entry opens, CODE's keys and Return come as the owner forwards
    // them, a key every 6 frames: held 3, let go 3)
    if (static const char *const typed = TestEnv("DC_SPLIT_TEST_TYPE"); typed != nullptr && g.code_open) {
        COOP_LOCAL_FN(test) static int  frame = 0;
        const int   i = frame / 6;
        const int   n = static_cast<int>(std::strlen(typed));
        const auto  scan = [&](int k) {
            const char c = k < n ? typed[k] : '>';
            return c == '>' ? SDL_SCANCODE_RETURN : c >= 'A' && c <= 'Z' ? static_cast<SDL_Scancode>(SDL_SCANCODE_A + (c - 'A')) : c == '0' ? SDL_SCANCODE_0
                                                                                                  : static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (c - '1'));
        };
        if (i <= n) {
            SplitTestForwardKey(scan(i), frame % 6 < 3);
            if (frame % 6 == 0) {
                std::fprintf(stderr, "lobby: in-game: test: the owner forwards key %c\n", i < n ? typed[i] : '>');
            }
        }
        frame++;
    }
    if (!ConnOld()) {
        // coop-connpanel: the pre-game lobby's own keys (the Connection panel, its code window, the layout under the cards), Circle closes
        if (StepConnection(pad, false)) {
            return;
        }
        if (pad.Down(PAD_CIRCLE)) {
            PlayingClose(mates != 0 && (mates & kLobbyCircle) != 0 ? coop::PlayerFromWire(from) : coop::MaybePlayer(coop::OwnPlayer().or_host())); // (from: a pane-mate's, off the split board)
        }
        return;
    }
    if (g.code_open) {
        StepCodeEntry(pad);
        return;
    }
    const std::vector<PlayRow> rows = PlayRows();
    g_play.row = std::clamp(g_play.row, 0, static_cast<int>(rows.size()) - 1);
    const PlayRow row = rows[static_cast<std::size_t>(g_play.row)];
    int           players[kSplitMaxViews] = {};
    const int     split = SplitPanePlayers(players);

    if (pad.Down(PAD_CIRCLE) || (pad.Down(PAD_CROSS) && row == PlayRow::Close)) {
        PlayingClose(mates != 0 && (mates & kLobbyCircle) != 0 ? coop::PlayerFromWire(from) : coop::MaybePlayer(coop::OwnPlayer().or_host()));
        return;
    }
    if (pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) {
        g_play.row = (g_play.row + (pad.Down(PAD_DOWN) ? 1 : static_cast<int>(rows.size()) - 1)) % static_cast<int>(rows.size());
        SoundMove();
        return;
    }
    if (row == PlayRow::Layout && (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT))) {
        const std::vector<SplitLayout> offered = SplitLayoutsFor(split);
        const auto                     at = std::find(offered.begin(), offered.end(), SplitLayoutNow());
        int                            i = at == offered.end() ? 0 : static_cast<int>(at - offered.begin());
        i = (i + (pad.Down(PAD_RIGHT) ? 1 : static_cast<int>(offered.size()) - 1)) % static_cast<int>(offered.size());
        if (SplitSetLayout(offered[static_cast<std::size_t>(i)])) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: player %d picks the layout %s (%s)\n", coop::OwnPlayer().or_host().n(),
                         SplitLayoutKey(offered[static_cast<std::size_t>(i)]), LayoutName(offered[static_cast<std::size_t>(i)], players).c_str());
        }
        return;
    }
    if (pad.Down(PAD_CROSS)) {
        if (row == PlayRow::FriendCode) {
            SoundPick();
            g.code_open = true;
            g.code_text = g.friend_code;
            g.code_letter = 0;
            std::fprintf(stderr, "lobby: in-game: friend's code entry opened\n");
        } else if (row == PlayRow::Steam) {
            SteamSelect();
        }
    }
}

// coop-ingamelobby part 2, stage 1 (the developer, 11-20: "MULTIPLAYER opens the REAL pre-game lobby screen ... in a playing mode that
// replaces the view while open"): the lobby's own screen, not a box over the ring (the own-UI rule: the box drew over the game's menu).
// An opaque backdrop takes the view (the menu still draws beneath it: its draw steps state the copies share); on it the lobby's header,
// its six seat cards (in play: each player's name and how they are connected) and six slot boards, and the in-game rows (LAYOUT for a
// split screen's players, the host's network rows, CLOSE) where the hints stand, each value measured to its panel.
// DC_LOBBY_MUTATE=ingame_box (twin): the box over the menu, as before.
static void PlayingDrawBox(const std::vector<PlayRow> &rows, const int players[kSplitMaxViews]);

void PlayingDraw() {
    if (PlayingOutlived() || !g_play.on) {
        return;
    }
    g_play.drawn_frame = static_cast<std::int64_t>(dc::app::GameFrameCount());
    // coop-lobbystall: the open's stall, by numbers: the press to the screen's first frame, and the longest gap between its first 30 frames
    // (the press's own frame and the faces built at the first draws included)
    if (const auto now = std::chrono::steady_clock::now(); g_play.draws < 30) {
        const double since = std::chrono::duration<double, std::milli>(now - (g_play.draws == 0 ? g_play.pressed : g_play.drawn)).count();
        g_play.longest = std::max(g_play.longest, since);
        if (since > 34.0) { // (past a 30 Hz frame: which frame, and how much of it the lobby's own draw before it took)
            std::fprintf(stderr, "lobby: in-game open: frame %d after the press took %.1f ms (the lobby's draw before it %.1f ms)\n", g_play.draws, since,
                         g_play.draw_ms);
        }
        if (g_play.draws == 0) {
            std::fprintf(stderr, "lobby: in-game first frame %.1f ms after the press\n", since);
        }
        g_play.drawn = now;
        if (++g_play.draws == 30) {
            std::fprintf(stderr, "lobby: in-game open: longest frame %.1f ms from the press through its first 30 frames\n", g_play.longest);
        }
    }
    struct DrawTimer { // (this draw's own time, for the next frame's line)
        std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
        ~DrawTimer() { g_play.draw_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } draw_timer;
    const std::vector<PlayRow> rows = PlayRows();
    int                        players[kSplitMaxViews] = {};
    SplitPanePlayers(players);
    if (Mutated("ingame_box")) {
        PlayingDrawBox(rows, players);
        return;
    }
    PlayingSeatHere();
    PlayingSeatsHold();
    if (!g_play.seats_said) {
        g_play.seats_said = true;
        for (int s = 0; s < kSeats; s++) {
            if (g.seats[s].present && g.seats[s].pick >= 0 && g.seats[s].pick < 6) {
                std::fprintf(stderr, "lobby: in-game: seat %d shows %s\n", s + 1, kMembers[g.seats[s].pick]);
            }
        }
    }
    const int alpha = 128;

    const auto part_at = [] { return std::chrono::steady_clock::now(); };
    const auto part_ms = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    const auto t0 = part_at();
    setbilinear(1);
    Fill(-400, -40, 1440, 560, kBlack, 128); // (the view replaced, the widest window's too: the game and its menu are under it)
    if ((g.guest || g.local_only) && ConnOld()) {
        Plate(kLeft, kHeaderY, kSeats * kPitch - 4, kHeaderH, alpha);
        DrawVersion(alpha);
        TextColour("MULTIPLAYER", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        Text(g.guest ? SeatName(0) + "'s game, playing" : "Everyone plays on this PC", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
    } else {
        DrawHeader(alpha);
    }
    const auto t1 = part_at();
    for (int s = 0; s < kSeats; s++) {
        DrawSeat(s, alpha);
    }
    const auto t2 = part_at();
    bool stepped[kSeats] = {};
    for (int s = 0; s < kSeats; s++) {
        const int  member = SlotMember(s);
        const bool step = member >= 0 && !stepped[member];
        if (member >= 0) {
            stepped[member] = true;
        }
        DrawSlot(s, alpha, step);
    }
    const auto t3 = part_at();
    if (!ConnOld()) {
        // coop-connpanel (Jep 11-21: "mimics the pre-game lobby almost exactly"): its hints and note windows, the code window
        DrawHints(alpha);
        DrawNote(alpha);
        DrawCodePopup(alpha);
        if (const auto t4 = part_at(); part_ms(t0, t4) > 10.0 && g_play.draws <= 30) {
            std::fprintf(stderr, "lobby: in-game draw %.1f ms: header %.1f, seats %.1f, slots %.1f, hints %.1f\n", part_ms(t0, t4), part_ms(t0, t1),
                         part_ms(t1, t2), part_ms(t2, t3), part_ms(t3, t4));
        }
        for (int s = 0; s < kSeats; s++) {
            LayoutPart("seat" + std::to_string(s + 1), kLeft + s * kPitch, kSeatY, kColumn, kSeatH);
        }
        LayoutSaid("in-game");
        if (COOP_LOCAL_FN(log) static int said = -1; said != g.conn || g_play.frames % 120 == 1) {
            said = g.conn;
            // (on row 0: the seat cards have the cursor; 1.. the panel's cells)
            std::fprintf(stderr, "lobby: in-game lobby drawn: %d rows, on row %d, layout %s (the lobby's screen, the view replaced)\n", ConnPanel() ? ConnCellCount() : 0,
                         g.conn + 1, SplitLayoutKey(SplitLayoutNow()));
        }
        if (static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT"); shot != nullptr && g_play.frames == 60) {
            NetplayTestShot(shot);
            std::fprintf(stderr, "lobby: test shot written to %s (the in-game screen)\n", shot);
        }
        return;
    }
    // the rows, in the hints' panel
    Plate(kHintX, kHintY, kHintW, kHintH, alpha);
    constexpr int kRowH = 20;
    const int     right = kHintX + kHintW - 10;
    int           y = kHintY + 8;
    std::string   extents;
    for (std::size_t i = 0; i < rows.size(); i++, y += kRowH) {
        const bool  on = static_cast<int>(i) == g_play.row;
        std::string label, value;
        switch (rows[i]) {
            case PlayRow::Layout:
                label = "LAYOUT";
                value = "< " + LayoutName(SplitLayoutNow(), players) + " >";
                break;
            case PlayRow::MyCode:
                label = "NAT CODE";
                value = CodeWord();
                break;
            case PlayRow::FriendCode:
                label = "FRIEND'S CODE";
                value = FriendLine();
                break;
            case PlayRow::Steam:
                label = "STEAM INVITES";
                value = Mutated("status_old") ? (g.steam_asked ? "on" : g.steam_waiting ? "starting..." : "off") : InvitesWord(SteamInvites());
                break;
            case PlayRow::Close:
                label = "CLOSE";
                break;
        }
        if (on) {
            Fill(kHintX + 6, y - 2, kHintW - 12, kRowH - 2, kDim, 0x30);
        }
        TextColour(label, kHintX + 14, y, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, kBodySize);
        // the value right-aligned to the panel, at the largest size that fits beside its label
        const int room = right - (kHintX + 14 + WordWidth(label, kBodySize) + 10);
        float     size = kBodySize;
        for (const float tried : {kBodySize, kSmallSize, 0.46f, 0.40f}) {
            size = tried;
            if (WordWidth(value, tried) <= room) {
                break;
            }
        }
        if (!value.empty()) {
            Text(value, right, y + (size < kBodySize ? 2 : 0), alpha, size, dc::ui::Alignment::Right);
            RowSaid(("in-game " + label).c_str(), value, right - WordWidth(value, size), size, right);
        }
        char part[160];
        std::snprintf(part, sizeof part, "%s'%s' %d..%d (size %.2f); ", extents.empty() ? "" : "", label.c_str(), right - WordWidth(value, size), right, size);
        extents += part;
    }
    // the note panel: the in-game screen's own words (the pre-game lobby's note says "Start when ready" and draws its START pill)
    MessageWindow(kNoteX, kNoteY, kNoteW, kNoteH, alpha);
    // (two lines, each at the largest size that fits the panel: the buttons' icons draw wider than their words)
    const std::string hint_lines[2] = {g.code_open ? (Mutated("status_old") ? "{dpad-updown} Letter   {cross} Punch" : "{dpad-updown} Letter   {cross} Connect") : "{dpad-updown} Row   {cross} Choose",
                                       g.code_open ? "{circle} Cancel" : "{circle} Back"};
    std::string       hint_extents;
    for (int line = 0; line < 2; line++) {
        float size = kSmallSize;
        for (const float tried : {kSmallSize, 0.46f, 0.40f, 0.34f}) {
            size = tried;
            if (WordWidth(hint_lines[line], tried) <= kNoteW - 32) {
                break;
            }
        }
        Text(hint_lines[line], kNoteX + 16, kNoteY + 8 + line * 24, alpha, size);
        hint_extents += "'" + hint_lines[line] + "' " + std::to_string(kNoteX + 16) + ".." + std::to_string(kNoteX + 16 + WordWidth(hint_lines[line], size)) + "; ";
    }
    if (static const bool words = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1"); words) {
        COOP_LOCAL_FN(log) static std::string said_hints;
        const std::string  line = hint_extents + "panel " + std::to_string(kNoteX) + ".." + std::to_string(kNoteX + kNoteW);
        if (line != said_hints) {
            said_hints = line;
            std::fprintf(stderr, "lobby: in-game hints: %s\n", line.c_str());
        }
    }
    if (COOP_LOCAL_FN(log) static int said = -1; said != g_play.row || g_play.frames % 120 == 1) {
        said = g_play.row;
        std::fprintf(stderr, "lobby: in-game lobby drawn: %zu rows, on row %d, layout %s (the lobby's screen, the view replaced)\n", rows.size(), g_play.row,
                     SplitLayoutKey(SplitLayoutNow()));
    }
    // (DC_LOBBY_TEST_SHOT=PATH: the in-game screen's 60th frame written to PATH, once, as the pre-game lobby's own hook)
    if (static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT"); shot != nullptr && g_play.frames == 60) {
        NetplayTestShot(shot);
        std::fprintf(stderr, "lobby: test shot written to %s (the in-game screen)\n", shot);
    }
    // (DC_LOBBY_TEST_CARD_WORDS=1: the rows' values against their panel, once a change)
    if (static const bool words = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1"); words) {
        COOP_LOCAL_FN(log) static std::string said_rows;
        const std::string line = extents + "panel " + std::to_string(kHintX) + ".." + std::to_string(kHintX + kHintW);
        if (line != said_rows) {
            said_rows = line;
            std::fprintf(stderr, "lobby: in-game rows: %s\n", line.c_str());
        }
    }
}

// The old box (the twin's, ingame_box).
static void PlayingDrawBox(const std::vector<PlayRow> &rows, const int players[kSplitMaxViews]) {
    constexpr int kX = 90, kY = 70, kW = 460, kRowH = 26;
    const int     alpha = 0x80;
    int           seats = 0;
    for (int s = 0; s < kSeats; s++) {
        seats += g.seats[s].present ? 1 : 0;
    }
    const int h = 80 + (seats + (g.seats[0].present ? 0 : 1)) * 18 + static_cast<int>(rows.size()) * kRowH;
    Fill(0, 0, 640, 448, kBlack, 0x50);
    Fill(kX, kY, kW, h, kBlack, 0x70);
    Frame(kX, kY, kW, h, 2, kDim, alpha);
    TextColour("MULTIPLAYER", kX + 16, kY + 10, dc::ui::ColorGold, alpha, 1.0f);
    int y = kY + 40;
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present) {
            SeatKindSaid(s);
            Text(SeatLine(s), kX + 20, y, alpha, 0.8f);
            y += 18;
        }
    }
    y += 10;
    for (std::size_t i = 0; i < rows.size(); i++, y += kRowH) {
        const bool on = static_cast<int>(i) == g_play.row;
        if (on) {
            Fill(kX + 8, y - 3, kW - 16, kRowH - 2, kDim, 0x30);
        }
        const char *label = rows[i] == PlayRow::Layout ? "LAYOUT" : rows[i] == PlayRow::MyCode ? "NAT CODE" : rows[i] == PlayRow::FriendCode ? "FRIEND'S CODE"
                          : rows[i] == PlayRow::Steam ? "STEAM INVITES" : "CLOSE";
        const std::string value = rows[i] == PlayRow::Layout ? "< " + LayoutName(SplitLayoutNow(), players) + " >" : rows[i] == PlayRow::MyCode ? std::string(NetplayLobbyCode())
                                : rows[i] == PlayRow::FriendCode ? FriendLine() : std::string();
        TextColour(label, kX + 20, y, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, 0.9f);
        Text(value, kX + 170, y, alpha, rows[i] == PlayRow::FriendCode ? 0.75f : 0.9f);
    }
}

} // namespace lobby
} // namespace coop

std::uint16_t CoopLobbyTestGuestDown() {
    return coop::lobby::g.guest ? coop::lobby::g.test_down : 0;
