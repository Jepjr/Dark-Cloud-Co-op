// coop_lobby.cpp's part: opening, stepping and drawing the lobby. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-pt3models (Jep's v0.3 playtest 3, 12-01: "a lot of visual artifacting in the models", worst on Goro's card and on a lock-in):
// the title ends each frame with retail's feedback (TitlePortFeedback(35): the frame shown last, laid over the whole frame at 35 of
// 128), and the lobby was drawn before it, so every card kept 27% of its model's last frame: a moving model (a pan, a lock's blend, the
// flourish) trailed copies of itself. The feedback is the title backdrop's own; the lobby lays it here, under itself, from the backdrop
// as it stood before last frame's lobby (its first frame: the frame shown last, which had no lobby), and the title's is skipped.
// DC_LOBBY_MUTATE=feedback_over (twin): the feedback laid over the lobby from the frame shown last, as the title's was.
static void Feedback(int alpha, bool under) {
    COOP_LOCAL_FN(own) static bool held = false; // (the backdrop of the frame before, taken by this: the lobby drawn on it)
    constexpr const char *kBackdrop = "lobby backdrop frame";
    gfx::TextureHandle    from = held && under ? gfx::FindNamedRenderTarget(kBackdrop) : gfx::kPreviousFrame;
    if (from == gfx::kNullTexture) {
        from = gfx::kPreviousFrame;
    }
    const auto                       a = static_cast<u_char>(std::clamp(alpha, 0, 0x80));
    const gfx::TextureBinding        binding{.texture = from, .ignore_alpha = true};
    const std::vector<gfx::Vertex2D> quad = {
        dc::render::draw2d::Vertex(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(640.0f, 0.0f, 0.0f, 640.0f, 0.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(640.0f, 480.0f, 0.0f, 640.0f, 480.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(0.0f, 480.0f, 0.0f, 0.0f, 480.0f, 0x80, 0x80, 0x80, a),
    };
    gfx::Draw2D(gfx::Primitive::Quads, quad, binding, dc::render::draw2d::SpriteState());
    dc::render::draw2d::RestoreTestZbuf();
    const gfx::TextureHandle to = under ? gfx::NamedRenderTarget(kBackdrop, 640, 480, false, false, true) : gfx::kNullTexture;
    held = to != gfx::kNullTexture && gfx::SnapshotFrame(to);
}

static void DrawLobby();

void TitleRowDrawn(int row) {
    if (Active() || g_demo_wells) {
        g_title_rows.push_back(row);
    }
}

void TitleHandDrawn(int x, int y) {
    if (g_demo_wells) {
        g_title_hand.emplace_back(x, y, 32, 32);
    }
}

void DemoWellsDrawn() {
    if (g_demo_wells) {
        WellsSaid(true);
    }
    g_demo_wells = true;
}

void Draw() {
    if (!Active()) {
        return;
    }
    const bool over = Mutated("feedback_over");
    if (!over) {
        Feedback(35, true);
    }
    DrawLobby();
    if (over) {
        Feedback(35, false);
    }
}

static void DrawLobby() {
    const int alpha = CFade.Get(128);
    g_ghost.frame += g.phase == Phase::Run ? 1 : 0; // (coop-pt3models test hook DC_LOBBY_TEST_GHOST)
    std::fill(std::begin(g_between.drawn), std::end(g_between.drawn), false); // (coop-pt6roulette's: the wells drawn this frame)

    setbilinear(1);
    // The title's art dimmed behind the lobby, so its boards stand out.
    Fill(-64, 0, 768, 480, kBlack, alpha * 3 / 8);
    DrawHeader(alpha);
    for (int s = 0; s < kSeats; s++) {
        DrawSeat(s, alpha);
    }
    // Each seat's slot; a member shown in two slots steps once (the first).
    bool stepped[kSeats] = {};

    for (int s = 0; s < kSeats; s++) {
        const int member = SlotMember(s);
        const bool step = member >= 0 && !stepped[member];

        if (member >= 0) {
            stepped[member] = true;
        }
        DrawSlot(s, alpha, step);
    }
    DrawHints(alpha);
    DrawNote(alpha);
    DrawHand(alpha);
    DrawCodePopup(alpha);
    WellsSaid(); // (coop-lobbycards2 test hook DC_LOBBY_TEST_WELLS)
    for (int s = 0; s < kSeats; s++) {
        LayoutPart("seat" + std::to_string(s + 1), kLeft + s * kPitch, kSeatY, kColumn, kSeatH);
    }
    LayoutSaid("pre-game");
    if (g_dialog.IsOpen()) {
        g_dialog.Draw(alpha);
    }

    // Test hook (DC_LOBBY_TEST_SHOT=PATH): a frame of the lobby written to PATH (in-process), once: its 90th shown frame, or
    // with DC_LOBBY_TEST_SHOT_WHEN=mixed (Jep, 2026-10-31: show both views) the 60th frame (the lock's ease done) on which
    // seat 1 is locked and seat 2 is present and still choosing.
    static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT");

    if (shot != nullptr && g.phase == Phase::Run && g.shot_frames >= 0) {
        const bool both = g.seats[0].present && g.seats[0].pick >= 0 && g.seats[1].present && g.seats[1].active && g.seats[1].pick < 0 && !g.seats[1].naming;

        g.shot_frames = g.shot_frames + 1;
        if (g.shot_frames == (90)) {
            NetplayTestShot(shot);
            g.shot_frames = -1;
            std::fprintf(stderr, "lobby: test shot written to %s%s\n", shot,
                         (""));
        }
    }
}

int LateJoin(std::uint64_t identity, int player) {
    ReadProfiles();
    // The seat this identity had (the lobby's table lives on after the start), else the first open seat in the link.
    // coop-soak3seat (the 3-copy soak's seeds 20261124001/015, 11-24): a joiner whose player number the link knows takes seat player - 1,
    // as the lobby aims it (AimSeat: seat s at peer s - 1): before, it took the first open seat, so player 3 linked while player 2's seat
    // was open (player 2 linked by no lobby: a test's, or seat 2 left open) sat in seat 2. Its "member it holds" then read player 2's
    // record (coop::Member(seat)), its pick came back as Toan though player 1 held him (SELF-TEST FAIL players 1 and 3 both hold member
    // 0), and the copies parted. DC_LOBBY_MUTATE=late_join_first_seat (twin): the first open seat, as before.
    int seat = -1;
    const int own = player >= 2 && player <= kSeats && player - 1 < LinkSeats() && !Mutated("late_join_first_seat") ? player - 1 : -1;

    if (own >= 0 && (!g.seats[own].present || g.seats[own].identity == identity)) {
        seat = own;
    }
    for (int s = 1; s < kSeats && seat < 0; s++) {
        seat = g.seats[s].present && g.seats[s].identity == identity ? s : -1;
    }
    const bool had = seat >= 0 && g.seats[seat].present && g.seats[seat].identity == identity;

    for (int s = 1; s < LinkSeats() && seat < 0; s++) {
        seat = !g.seats[s].present ? s : -1;
    }
    if (seat < 0) {
        std::fprintf(stderr, "lobby: late join: no seat for %016llx\n", (unsigned long long) identity);
        return -1;
    }
    // In use: another present seat's member, and the host's own (the save's player member when it never had a lobby).
    const int was = had ? g.seats[seat].pick : -1;
    int       member = -1;

    // coop-tram (Jep's 0.1.6 playtest: P2 became Toan when P1 took the back floor's tram): a seat coming back (every merge of the
    // copies links again) plays the member its player holds now, the members' own record (coop_members), not its lobby pick again
    // (Jep's member rules: the lobby is the start only; a trade, a swap or a forced member sticks). Before, the pick came back
    // whenever it was free of the lobby's seats and was not the game's player (in a town always Toan): P1 had traded for her Xiao,
    // the merge gave her Xiao again, both held Xiao, and her copy's change to her member was refused at the tram's split
    // (MemberFree): her copy played on as Toan. DC_LOBBY_MUTATE=back_lobby_pick (twin): the lobby pick again, as before.
    // coop-soak3seat: a joiner in its own player's seat (seat == own) is that player back too: its member record is its own.
    // coop-strangerseat: the person's, not the seat's: a stranger in a dropped player's seat plays what they locked (KeptMemberOf).
    const Profile *known = ProfileOf(identity);
    const std::string name = g.seats[seat].present && !g.seats[seat].name.empty() ? g.seats[seat].name : known != nullptr ? known->name : std::string();

    if (const int holds = (had || (seat == own && !Mutated("late_join_first_seat"))) && !Mutated("back_lobby_pick") ? KeptMemberOf(seat, identity, name) : -1; holds >= 0) {
        bool other = false;

        for (int p = 0; p < coop::kMaxPlayers; p++) {
            other = other || (p != seat && coop::Member(p) == holds);
        }
        if (!other) {
            member = holds;
            std::fprintf(stderr, "lobby: late join: seat %d plays its member %d (%s) again, as its player holds it (its lobby pick %d)\n", seat + 1, holds,
                         kMembers[holds], was);
        }
    }
    // coop-soak3seat: and a member another player holds (the members' own record, every player's: coop::MemberFree, as every plain pick
    // asks it) is not free either, as a lobby seat's lock is not: a host or a player with no lobby seat holds its member all the same.
    const auto held = [&](int m) { return !Mutated("late_join_first_seat") && !coop::MemberFree(seat, m, coop::MemberWhy::kPick); };
    // coop-pickfix: the joiner counts among the players before its member is chosen (Usable(): a third player makes three members usable).
    // Before, its seat was marked present only after: a third joiner in a Toan + Xiao story found both held, "nobody free", and no pick.
    // DC_LOBBY_MUTATE=late_join_uncounted (twin): marked after, as before.
    if (!Mutated("late_join_uncounted")) {
        g.seats[seat].present = true;
    }

    // coop-mainred-trade (test_town's two player-3 apart-trade rows, red since coop-g2toan2): a test's DC_COOP_TOWN_MEMBER (player p plays member
    // n in town) is the joiner's pick, as a lobby card's pick of n is, so the members' word is n on every copy. It set the town body alone
    // (TownWalkerMember): the word stayed the first free member (Xiao), and since g2toan2 a copy apart offers its word in a trade across zones
    // (ApartOwnMember: ShownMember), so player 3 drawn as Goro offered Xiao. DC_LOBBY_MUTATE=join_pick_town_body_only (twin): the body alone, as before.
    if (const int test = Mutated("join_pick_town_body_only") ? -1 : coop::TownMemberHook(seat + 1); member < 0 && test >= 0 && Free(test, seat) && !held(test)) {
        member = test;
        std::fprintf(stderr, "lobby: late join: test: seat %d's pick is its town member %d (%s), DC_COOP_TOWN_MEMBER\n", seat + 1, test, kMembers[test]);
    }
    if (member < 0 && was >= 0 && Free(was, seat) && !held(was) && (UserStatus == nullptr || was != UserStatus->cur_chara)) {
        member = was;
    }
    for (int m = 0; m < Usable() && member < 0; m++) {
        member = Free(m, seat) && !held(m) && (UserStatus == nullptr || m != UserStatus->cur_chara) ? m : -1;
    }
    Seat &taken = g.seats[seat];

    taken.present = true;
    taken.identity = identity;
    taken.pick = member;
    if (const Profile *profile = ProfileOf(identity); profile != nullptr && taken.name.empty()) {
        taken.name = profile->name;
    }
    // coop-strangerseat: the seat's kept character is this person's, or will be once their own is given (SeatMemberGiven)
    {
        const bool theirs = coop::Member(seat) < 0 || KeptFor(seat, identity, taken.name);

        g_kept_next[seat] = SeatPerson{};
        (theirs ? g_kept_for : g_kept_next)[seat] = SeatPerson{identity, taken.name, true};
    }
    std::fprintf(stderr, "lobby: late join: seat %d (%s) %s as %s%s\n", seat + 1, SeatName(seat).c_str(), had ? "is back" : "joined",
                 member >= 0 ? kMembers[member] : "nobody free", was >= 0 && member != was ? " (its member was in use)" : "");
    // coop-joinlobby: the join's member and profile, for the catch-up's last blob (both copies give them at the lockstep:
    // JoinPickTake). DC_LOBBY_MUTATE=join_pick_ignored (twin): not carried, player 2 plays on as the host had her.
    g_join_pick_set = member >= 0 && !Mutated("join_pick_ignored");
    g_join_pick_member = member;
    g_join_pick_name = taken.name;
    if (Mutated("join_pick_ignored")) {
        std::fprintf(stderr, "lobby: late join: the pick is not carried (DC_LOBBY_MUTATE=join_pick_ignored)\n");
    }
    return member;
}

void SeatMemberGiven(int player) {
    if (player >= 1 && player <= kSeats && g_kept_next[player - 1].noted) {
        g_kept_for[player - 1] = g_kept_next[player - 1];
        g_kept_next[player - 1] = SeatPerson{};
    }
}

bool Listening() {
    return Active() && !g.guest;
}

bool JoinedAtStart() {
    return NetplayLobbyJoining() && g_join_go && !g_join_carded;
}

bool JoinHoldsHello() {
    if (!NetplayLobbyJoining() || g_join_go) {
        return false;
    }
    // A joining copy already in a town or a dungeon (a test's straight-into-a-town copy: l-lobby-handed's twin,
    // p2_blank_town) can never open the card (its table waits for the title), so its Hellos go as before the card;
    // holding them there left the pair unlinked for good.
    if (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON || mode == GAME_MODE_LOADER) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "lobby: this copy joins from a world of its own (mode %d): %s\n", (int) mode,
                         "no card, its Hellos go");
        }
        return false;
    }
    return true;
}

bool JoinPickTake(int &member, std::string &name) {
    const bool set = g_join_pick_set;

    member = g_join_pick_member;
    name = g_join_pick_name;
    g_join_pick_set = false;
    return set;
}

// coop-playseatfree: the host's game frees player p's seat (seat p, 0 up p - 1): `gone` (its link called it gone: kept for its owner to take
// back while free) or refused (its copy cannot play here: freed outright). Its player's word in the notices: said once. DC_LOBBY_MUTATE=
// gone_seat_kept (twin): the seat stays as it was, as before.
void SeatFreed(int player, bool gone, const char *why) {
    const int s = player - 1;

    if (!g.playing || s < 1 || s >= kSeats || !g.seats[s].present || g.seats[s].local || Mutated("gone_seat_kept")) {
        return;
    }
    g_gone_seats[s] = gone ? g.seats[s] : Seat{};
    std::fprintf(stderr, "lobby: seat %d (%s) freed: %s%s\n", s + 1, SeatName(s).c_str(), why, gone ? " (its player may take it back while it is free)" : "");
    g.seats[s] = Seat{};
    g_remote[s] = Remote{};
}

bool SeatHeld(int player) {
    return player >= 1 && player <= kSeats && g.seats[player - 1].present;
}

Friend SeatOwner(int player) {
    if (player < 1 || player > kSeats) {
        return Friend{};
    }
    const Seat &seat = g.seats[player - 1].present ? g.seats[player - 1] : g_gone_seats[player - 1];

    return Friend{seat.identity, seat.naming ? std::string() : seat.name};
}

bool SeatHas(int player, const Friend &who) {
    const Friend owner = SeatOwner(player);

    return player >= 1 && player <= kSeats && g.seats[player - 1].present && ((who.identity != 0 && owner.identity == who.identity) || (!who.name.empty() && owner.name == who.name));
}

bool SeatNamed(int player) {
    return player >= 1 && player <= kSeats && g.seats[player - 1].present && !SeatOwner(player).name.empty();
}

// coop-hostdead: the seat of a copy the link refused, by its identity (the player number it names may be another's)
void SeatRefused(std::uint64_t identity, const char *why) {
    for (int s = 1; s < kSeats && identity != 0; s++) {
        if (g.seats[s].present && g.seats[s].identity == identity) {
            SeatFreed(s + 1, false, why);
        }
    }
}

// coop-lobbyreset (Jep's 12-03 playtest: host + a split player 2, Quit Game, the title's own CONTINUE: his in-game lobby showed seat 2
// locked in with no window, controller 2's Start refused, "this game plays unlinked and seat 2 is held"): the seat table is the session's,
// and only the next lobby's Open emptied it; Quit Game and the ending closed the session and its seats' windows but left every seat in it, so
// the next game not started from a lobby read the last one's seats as its own (PlayingSeatHere took seat 1 as seated already). Every seat
// now ends with the session, local and remote alike, with what a seat's player may take back, the rejoins, the join's pick and the start's
// players for the bags (a plain load after it gave the last lobby's players their bags again). DC_LOBBY_MUTATE=seats_kept_past_session
// (twin): kept, as before.
void SessionEnded(const char *why) {
    int seated = 0;
    for (const Seat &seat : g.seats) {
        seated += seat.present ? 1 : 0;
    }
    if (Mutated("seats_kept_past_session")) {
        std::fprintf(stderr, "lobby: session ended (%s): %d seat(s) kept (DC_LOBBY_MUTATE=seats_kept_past_session)\n", why, seated);
        return;
    }
    coop::ProfileBagsSeatsClear();
    g = State{};
    for (int s = 0; s < kSeats; s++) {
        g_gone_seats[s] = Seat{};
        g_remote[s] = Remote{};
        g_kept_for[s] = g_kept_next[s] = SeatPerson{};
    }
    g_taken_seat_name.clear();
    g_join_pick_set = false;
    g_join_pick_member = -1;
    g_join_pick_name.clear();
    std::fprintf(stderr, "lobby: session ended (%s): the seat table emptied (%d seat(s) were present)\n", why, seated);
}

std::string OwnName() {
    // Test hook (coop-areanotice; DC_LOBBY_TEST_OWN_NAME=Name): a copy started from a saved moment, with no lobby or profile file,
    // plays as profile Name (its Hello carries it, so the other copy names it so too).
    if (static const char *const test_name = TestEnv("DC_LOBBY_TEST_OWN_NAME"); test_name != nullptr && test_name[0] != '\0') {
        return test_name;
    }
    const Seat &mine = g.seats[g.me];
    // (coop-playnames2: a taken seat's copy has its seats from the host's table since coop-playlobby, TableTakeInPlay, so its own seat's
    // name is read here too: the twin below leaves that out as well for a taken seat, the profile file's alone, as at the bug)
    const bool profile_only = Mutated("own_name_profile_only") && !g_taken_seat_name.empty();

    if (mine.present && mine.identity == Identity() && !mine.naming && !mine.name.empty() && !profile_only) {
        return mine.name;
    }
    ReadProfiles();
    const Profile *profile = ProfileOf(Identity());

    // coop-playnames (Jep's 11-23 playtest: the party rows said "Player N" for everyone but player 1): a seat's copy the host's game took from
    // its lobby (a pane on the host's PC, a joining PC's copy: no card) has no profile file of its own; its own name is its seat's name in the
    // host's table. Read empty before, it matched its empty entry in the players' names and was never sent (kCmdProfileName): no other copy
    // ever learned it. DC_LOBBY_MUTATE=own_name_profile_only (twin): the profile file's alone, as before.
    if (profile == nullptr && !g_taken_seat_name.empty() && !Mutated("own_name_profile_only")) {
        return g_taken_seat_name;
    }
    return profile != nullptr ? profile->name : std::string();
}

std::string NameFor(std::uint64_t identity) {
    for (int s = 0; s < kSeats && identity != 0; s++) {
        if (g.seats[s].present && g.seats[s].identity == identity && !g.seats[s].naming && !g.seats[s].name.empty()) {
            return g.seats[s].name;
        }
    }
    return std::string();
}

bool WasGuest() {
    return g.guest;
}

bool GuestIn() {
    return g.guest && Active();
}

// coop-seattwo: a linked host's game serves this seat's join (none: told to wait): the pair partner's too while its player is out of the link
// (dropped: back by the star join; before, never answered). DC_LOBBY_MUTATE=linked_seat_two_shut (twin): seats 3-6 alone, as before.
static bool ServesSeatLinked(int s) {
    if (s >= 2 || Mutated("linked_seat_two_shut")) {
        return s >= 2;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (p.slot() == s) {
            return NetplayLinkTakesJoiner(p);
        }
    }
    return true; // (no seat: told so)
}

// coop-hostdead: a guest whose game this host's can't play with (another build, release, disc or language) gets no seat: told why at once
// (NetplayAnswerRefusal). Seated first, its card took seat 2 and the address of whoever plays there apart, and it was refused only once it had
// chosen. A seat's own copy here already (a window this PC started) is refused at its Hello, which frees the seat.
static bool RefusedAtTheDoor(const Wire &wire, bool same_lobby) {
    const bool hosts = Listening() || (!Active() && (NetplayLobbyServesJoin() || NetplayLobbyServesSeatJoin()));

    // (the wire's role byte: 1 the host's own message, else a guest's)
    if (wire.player == 1 || !hosts || NetplayMutated("refused_ends_joining")) {
        return false;
    }
    if (same_lobby) {
        bool seated = wire.identity == Identity() || (wire.your_seat < kSeats && g.seats[wire.your_seat].awaiting_copy);

        for (const Seat &seat : g.seats) {
            seated = seated || (seat.present && seat.identity == wire.identity);
        }
        if (seated || wire.door == NetplayHelloDoorKey()) {
            return false;
        }
    }
    NetplayAnswerRefusal("lobby: a guest has another build, release, disc or language: no seat, told why");
    return true;
}

bool Receive(std::uint32_t magic, const void *data, int size) {
    if (magic != kLobbyMagic) {
        return false;
    }
    Wire wire{};

    std::memcpy(&wire, data, std::min<std::size_t>(std::max(size, 0), sizeof wire));
    const bool same_lobby = size == (int) sizeof(Wire) && wire.version == kLobbyVersion;

    if (RefusedAtTheDoor(wire, same_lobby) || !same_lobby) {
        return true; // (another version's: dropped)
    }
    // coop-badpackets: its members and seats are the game's six, or none
    coop::WireReader read("a lobby message", data, (std::size_t) size);
    const auto       six = [&](std::uint8_t value, const char *name) { read.fits(value < kSeats || value == kNone, name, value); };

    six(wire.your_seat, "seat");
    six(wire.refused, "member refused");
    six(wire.hover, "member shown");
    six(wire.want, "member wanted");
    for (const WireSeat &seat : wire.seats) {
        six(seat.pick, "seat's member");
        six(seat.hover, "seat's member shown");
    }
    if (!read.ok()) {
        return true;
    }
    // coop-lobbyleave (LAN pack 8, 2026-11-04: the friend's pack carried Jep's save\config.json, so his copy had Jep's
    // game.netplay_player_id and Jep's lobby took his Hellos for its own and dropped them, unsaid): a message of the other
    // side (a guest's at a listening host, a host's at a guest or a joiner) is never this copy's own, so the same identity
    // there is another copy sharing this one's. Still dropped (seats and profiles go by identity), but said in the log and
    // on the screen.
    constexpr std::uint32_t kWireHostRole = 1;  // the lobby wire's role byte: the host's message
    constexpr std::uint32_t kWireGuestRole = 2; // (a guest's: every joiner's)
    if (wire.identity == Identity()) {
        const bool other_side = (Listening() && wire.player == kWireGuestRole) || (wire.player == kWireHostRole && ((g.guest && Active()) || NetplayLobbyJoining()));

        if (other_side) {
            COOP_LOCAL_FN(log) static auto said = std::chrono::steady_clock::time_point{};
            const auto  now = std::chrono::steady_clock::now();

            if (now - said > std::chrono::seconds(10)) {
                said = now;
                std::fprintf(stderr, "lobby: a %s's message carries this copy's own player id (%016llx): two copies share one "
                                     "game.netplay_player_id (a config.json copied from another PC); not seated\n",
                             wire.player == kWireGuestRole ? "guest" : "host", (unsigned long long) wire.identity);
            Note(wire.player == kWireGuestRole ? "A player with this PC's player ID can't join: delete save\\config.json on their PC"
                                      : "The host has this PC's player ID: delete save\\config.json here and start again");
            }
        }
        return true;
    }
    if (Listening() && wire.player == kWireGuestRole) {
        HostReceive(wire);
    } else if (wire.player == kWireGuestRole && !Active() && (NetplayLobbyServesJoin() || (NetplayLobbyServesSeatJoin() && ServesSeatLinked(JoinSeat(wire))))) {
        // (coop-six wave 4, 4f: a linked host's game takes a joiner of seats 3-6 too: its load beside the lockstep, then the star join)
        PlayingReceive(wire);
    } else if (wire.player == kWireHostRole && ((g.guest && Active()) || (!Active() && NetplayLobbyJoining()))) {
        GuestReceive(wire);
    } else if (wire.player == kWireHostRole && g.guest && !Active() && NetplayLinkUp() && PlayingGuestWaits()) {
        PlayingGuestReceive(wire); // (coop-six wave 4, 4f item 6: a seat asked in play on this joining PC)
    }
    return true;
}

void NetTick() {
    SteamGate();
    if (!NetplayLobbyJoining()) {
        g_join_go = false; // (coop-joinlobby: the next join's Hellos wait for its card again)
        g_join_carded = false;
    }
    if (Listening() && g.phase != Phase::Closed) {
        HostNet();
        // coop-pt1108s (Jep's 11-08 playtest: Steam started after the helper never took): the helper tries Steam again by itself;
        // the lobby is listening as soon as it opens.
        if (g.steam_waiting && NetSteamListening()) {
            g.steam_waiting = false;
            g.steam_asked = true;
            std::fprintf(stderr, "lobby: Steam came up after the Select: listening\n");
            Note("Steam is up: friends can join");
        }
        if (NetSteamListening()) {
            const Wire table = TableFor(-1);

            NetplayLobbySteamTick(&table, (int) sizeof table);
        }
        // Closed by itself as the lobby closes (plan 4.3); at the start carried into the game instead, so a friend can
        // still join after it and a dropped player 2 can come back (no feature lost: NAT > Steam's host did both). Keyed on
        // the Select's ask, not on Steam's lobby being open yet: a start right after the Select carries it too (the
        // Steam thread's find, 2026-11-01).
        const bool asked = g.steam_asked || g.steam_waiting;

        if (g.phase == Phase::FadeOut && asked && SteamLinger()) {
            g.steam_asked = false;
            g.steam_waiting = false;
            if (g.leaving == Result::Start) {
                NetplayLobbySteamToGame();
            } else {
                NetplayLobbySteam(false);
            }
        }
        return;
    }
    if (g.guest && Active()) {
        if (NetplayLinkUp() || NetplayJoinLoaded()) { // (coop-joinload: or loaded in from the host's game, no link)
            // Linked (the host's game is up and the catch-up began): the lobby is done on this copy.
            std::fprintf(stderr, "lobby: %s: the guest's lobby closes\n", NetplayLinkUp() ? "linked" : "loaded in");
#if DC_LOBBY_MODELS
            lobbymodels::Close();
#endif
            g.phase = Phase::Closed;
            return;
        }
        GuestNet();
        return;
    }
    KeepAskedSeats(); // (a guest in play)
    // A join picked and not yet in a lobby: a Hello each 250 ms (a host already playing ignores it: the join goes in
    // as today, plan 4.5).
    if (NetplayLobbyJoining()) {
        const auto now = std::chrono::steady_clock::now();

        if (now >= g.send_due) {
            g.send_due = now + kSendEvery;
            // coop-seatline (Jep's 12-03 playtest: "keeps the host's game's seats" 3,882 times): a copy the host's game has seated keeps that seat while
            // its join waits. It went back to seat 1 for each Hello and took its own again from the host's answer, 4 times a second.
            // DC_LOBBY_MUTATE=hello_seat_one (twin): seat 1 for each Hello, as before.
            if (!g.guest || Mutated("hello_seat_one")) {
                g.me = 0;
            }
            Send(kHello);
        }
    }
}

int PickOf(int seat) {
    return seat >= 0 && seat < kSeats && g.seats[seat].present ? g.seats[seat].pick : -1;
}

bool NewGame() {
    return g.new_game;
}

int SeatOfPad(int pad) {
    if (!Active()) {
        return -1;
    }

    for (int k = 0; k < kSeats; k++) {
        const Seat &seat = g.seats[k];

        if (seat.present && seat.local && (seat.pad >= 0 ? seat.pad : 0) == pad) {
            return k;
        }
    }

    return -1;
}
