// coop_lobby.cpp's part: the messages. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- the messages ----

void CopyName(char out[16], const std::string &name) {
    std::memset(out, 0, 16);
    std::memcpy(out, name.data(), std::min<std::size_t>(name.size(), 15));
}

std::string NameOf(const char in[16]) {
    return std::string(in, strnlen(in, 16));
}

Wire Make(Kind kind) {
    Wire wire{};

    wire.magic = kLobbyMagic;
    wire.player = kind == kTable ? 1 : 2;
    wire.version = kLobbyVersion;
    wire.kind = kind;
    wire.seq = ++g.seq;
    wire.identity = Identity();
    wire.door = NetplayHelloDoorKey();
    wire.pc = Mutated("seat_pc_unsent") ? 0 : ThisPcId(); // (DC_LOBBY_MUTATE=seat_pc_unsent, a twin: its PC not said)
    wire.split_view = SplitView() ? 1 : 0;
    return wire;
}

// The host's table, as this guest (seat for) sees it.
Wire TableFor(int seat) {
    Wire wire = Make(kTable);

    wire.your_seat = seat >= 0 ? (std::uint8_t) seat : kNone;
    wire.party = (std::uint8_t) g.party;
    wire.phase = g.playing ? kTablePlaying : g.phase == Phase::FadeOut ? (g.leaving == Result::Start ? kTableStarted : kTableClosed) : kTableOpen;
    if (seat >= 0) {
        wire.refused = g_remote[seat].refused >= 0 ? (std::uint8_t) g_remote[seat].refused : kNone;
        wire.refuse_seq = (std::uint16_t) g_remote[seat].refuse_seq;
        wire.echo = g_remote[seat].echo;
    }
    for (int s = 0; s < kSeats; s++) {
        const Seat &from = g.seats[s];
        WireSeat   &to = wire.seats[s];

        to.present = from.present ? 1 : 0;
        to.pick = from.pick >= 0 ? (std::uint8_t) from.pick : kNone;
        to.hover = from.hover >= 0 ? (std::uint8_t) from.hover : kNone;
        to.leaving = from.leaving ? 1 : 0;
        to.identity = from.identity;
        CopyName(to.name, SeatName(s));
        to.naming = from.naming ? 1 : 0;
        to.active = from.active ? 1 : 0;
        to.pc = SeatPc(s);
        to.split = SeatSplit(s) ? 1 : 0;
        {
            const bool here = PlayedHere(s);

            to.drive_x = StickByte(from.drive_x);
            to.drive_y = StickByte(from.drive_y);
            to.attack = from.drive_attack ? 1 : 0;
            to.typing = here ? (from.typing ? 1 : 0) : (from.shown_typing ? 1 : 0);
            CopyName(to.shown, here ? CardText(s) : from.shown);
        }
    }
    if (seat >= 0) {
        const std::vector<std::string> names = FreeProfiles(seat);

        for (std::size_t i = 0; i < names.size() && i < 8; i++) {
            CopyName(wire.profiles[i], names[i]);
        }
        wire.name_refused = g_remote[seat].name_refused ? 1 : 0;
    }
    return wire;
}

void Send(Kind kind) {
    if (NetplayTestLobbyLate()) { // (coop-lostwords test hook: this seat's window says nothing in the lobby yet)
        return;
    }
    Wire wire = Make(kind);

    if (kind == kHello) {
        // A multi-screen copy started for a seat (DC_LOBBY_SEAT) asks for that seat.
        static const int seat = TestEnvInt("DC_LOBBY_SEAT", -1);

        wire.your_seat = seat >= 0 && seat < kSeats ? (std::uint8_t) seat : kNone;
    }
    if (kind != kTable) {
        const Seat &mine = g.seats[g.me];

        wire.hover = mine.hover >= 0 ? (std::uint8_t) mine.hover : kNone;
        wire.want = g.want >= 0 ? (std::uint8_t) g.want : kNone;
        wire.leaving = mine.leaving ? 1 : 0;
        wire.named = g.asked_name.empty() ? 0 : 1;
        wire.active = mine.active ? 1 : 0;
        CopyName(wire.name, g.asked_name);
        wire.drive_x = StickByte(mine.drive_x);
        wire.drive_y = StickByte(mine.drive_y);
        wire.attack = mine.drive_attack ? 1 : 0;
        wire.typing = mine.typing ? 1 : 0;
        CopyName(wire.shown, CardText(g.me));
        g.sent_at[wire.seq & 15] = std::chrono::steady_clock::now();
    }
    NetSocketSend(&wire, sizeof wire);
}

// The host's table to the guest at the socket's peer (the link is two copies: one guest, whose address the socket kept).
// Seats past kLinkPlayers need the N-player link's per-guest addresses.
void SendTable(int seat) {
    const Wire wire = TableFor(seat);

    if (seat >= 0 && SeatPeer(seat) != 0) {
        NetSocketSendTo(SeatPeer(seat), &wire, sizeof wire);
    } else {
        NetSocketSend(&wire, sizeof wire);
    }
}

// coop-seataddress: a seat asked for by another copy of its PC (Wire::asker: a joining PC's other controller) has no copy of its own yet, so no address:
// the one it came from is the asker's, who plays from it. Each ask gave that address to the seat (AimSeat), and since an address is one peer's
// (NetSocketTakeSenderAs, coop-newcopy) the asker's own peer had none: in play player 2 was cut off as their PC asked for seat 3. Such a message moves no
// peer's address and its answer goes back to its sender; the seat's peer learns its address from the seat's own copy, once that speaks.
// DC_LOBBY_MUTATE=seat_ask_aims (twin): aimed at the asker, as before.
bool AskedByAnother(const Wire &wire) {
    return wire.asker != 0 && wire.asker != wire.identity && !Mutated("seat_ask_aims");
}

void AnswerTable(const Wire &to, int seat) {
    if (!AskedByAnother(to)) {
        SendTable(seat);
        return;
    }
    const Wire table = TableFor(seat);

    NetSocketSendBack(&table, sizeof table);
}

// coop-sixseats (Y1): the seat a joiner of the host's running game takes: its own (by identity, after a drop too), else the first free one the
// link takes, the seats kept for a dropped player last; -1: none now (coop-seattwo: seat 2 was the answer then, whoever held it: player 2
// apart lost it to any new friend). DC_LOBBY_MUTATE=held_seat_given (twin): as before. join_seat_two (twin): seat 2 always.
int JoinSeat(const Wire &wire) {
    const bool given = Mutated("held_seat_given");

    if (Mutated("join_seat_two")) {
        return 1;
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].identity == wire.identity) {
            return s;
        }
    }
    // (a window of this PC started for its seat: its Hello carries the seat; a dropped player back while its seat is free)
    if (wire.your_seat < kSeats && g.seats[wire.your_seat].present && g.seats[wire.your_seat].awaiting_copy && !given) {
        return wire.your_seat;
    }
    for (int s = 1; s < kSeats && !given; s++) {
        if (!g.seats[s].present && g_gone_seats[s].present && g_gone_seats[s].identity == wire.identity) {
            return s;
        }
    }
    for (const bool kept : {false, true}) {
        for (int s = 1; s < LinkSeats(); s++) {
            // (coop-six wave 4, 4f item 6: in play, nor a seat whose player the host's game already plays: a game not started from the lobby
            // has no seat table for its players)
            // (coop-p3join: the seats the link can take now, NetplayLinkTakesJoiner, the one rule: unlinked, seat 2 alone; twin as before)
            const bool takes = Mutated("play_seats_two") ? true
                             : Mutated("unlinked_seats_past_two") ? !(NetplayLinkUp() && NetplayPlayerTaken(coop::PlayerFromWire(s + 1))) : NetplayLinkTakesJoiner(coop::PlayerFromWire(s + 1));
            if (!g.seats[s].present && (given || g_gone_seats[s].present == kept) && (takes || (!given && NetplayLoneTakesSeat(s)))) {
                return s;
            }
        }
    }
    return given ? 1 : -1;
}

int SeatOf(std::uint64_t identity) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local && g.seats[s].identity == identity) {
            return s;
        }
    }
    return -1;
}

// The host: a guest's message.
void HostReceive(const Wire &wire) {
    int        s = SeatOf(wire.identity);
    const bool asked = AskedByAnother(wire);

    // coop-playseatfree: a player the link called gone, back while its freed seat is still nobody's: its seat as it was (no card).
    if (s < 0 && g.playing && wire.identity != 0 && !Mutated("gone_seat_kept")) {
        for (int k = 1; k < kSeats; k++) {
            if (!g.seats[k].present && g_gone_seats[k].present && g_gone_seats[k].identity == wire.identity) {
                g.seats[k] = g_gone_seats[k];
                g_gone_seats[k] = Seat{};
                g_remote[k] = Remote{};
                s = k;
                std::fprintf(stderr, "lobby: seat %d's player is back (its seat was freed when it went): its seat as it was (%s)\n", k + 1, SeatName(k).c_str());
                break;
            }
        }
    }

    if (!asked) {
        NetSocketKeepSender();
    }
    // (the reply goes to whoever spoke: a known seat's peer now, a new guest's once its seat is chosen below)
    if (asked) {
        // (nobody's address: AskedByAnother)
    } else if (s >= 0 || Mutated("seats_one_peer")) {
        AimSeat(std::max(s, 1));
    } else if (!g.seats[1].present || g.seats[1].local) {
        NetSocketAnswerHello();
    }

    if (wire.kind == kBye) {
        if (s >= 0) {
            std::fprintf(stderr, "lobby: seat %d said bye\n", s + 1);
            Leave(s);
        }
        return;
    }
    // A multi-screen copy started for a seat asks for it (its Hello carries the seat).
    if (s < 0 && g.playing && wire.your_seat < kSeats && g.seats[wire.your_seat].present && g.seats[wire.your_seat].awaiting_copy) {
        // coop-joinlobby: the handed window of a seat locked in the lobby, joining the host's game: its seat as it was locked
        // (its card is done: the table says so and its copy goes on at once).
        s = wire.your_seat;
        g.seats[s].identity = wire.identity;
        g.seats[s].awaiting_copy = false;
        g.seats[s].local = false;
        g_remote[s] = Remote{};
        std::fprintf(stderr, "lobby: the host's game: seat %d's own window joins as locked (%s, %s)\n", s + 1, SeatName(s).c_str(),
                     g.seats[s].pick >= 0 ? kMembers[g.seats[s].pick] : "nobody");
    }
    // coop-joinlobby round 3: the lobby's handed window (its Multi seat on this PC, handed its controller at the start) says
    // Hello with that seat's identity and no seat number: its seat as it was locked, no card (its card was done in the
    // lobby). Before, local seats were never matched here, so the host's game gave it a new card that only her title
    // presses locked. DC_LOBBY_MUTATE=handed_card (l-lobby-handed~card): not matched, a card as before.
    if (s < 0 && g.playing && wire.kind == kHello && !Mutated("handed_card")) {
        for (int h = 1; h < kSeats; h++) {
            Seat &handed = g.seats[h];

            // coop-splitscreen (the developer's playtest 2: her pane showed the card, her seat empty, until she pressed Start again): a
            // Split screen seat's copy is handed too (its pane, not a window): any seat that chose its screen, not Multi alone.
            // DC_LOBBY_MUTATE=split_seat_card (the twin): Multi seats only, as before.
            const bool handed_kind = Mutated("split_seat_card") ? handed.screen_multi : !handed.screen_ask;
            if (handed.present && handed.local && handed_kind && handed.pad >= 0 && handed.identity == wire.identity) {
                s = h;
                handed.local = false;
                g_remote[s] = Remote{};
                // Test hook (DC_LOBBY_TEST_HANDED_CARD=1, l-lobby-handed-card): its member taken as if player 1 had swapped to
                // it before the window's join (PlayingReceive's "player 1's now"): its card opens, its profile kept, and the
                // window's presses go to the card only (its title stays locked until its link).
                if (TestEnvIs("DC_LOBBY_TEST_HANDED_CARD", "1") && handed.pick >= 0) {
                    std::fprintf(stderr, "lobby: test: seat %d's member %s taken as if by player 1: its card\n", s + 1, kMembers[handed.pick]);
                    handed.pick = -1;
                }
                std::fprintf(stderr, "lobby: the host's game: seat %d's handed window joins as locked (%s, %s)\n", s + 1, SeatName(s).c_str(),
                             handed.pick >= 0 ? kMembers[handed.pick] : "its card: its member is taken");
                break;
            }
        }
    }
    if (s < 0 && wire.kind == kHello && wire.your_seat < kSeats && g.seats[wire.your_seat].awaiting_copy) {
        s = wire.your_seat;
        const int pad = g.seats[s].pad;

        g_remote[s] = Remote{};
        TakeSeat(s, false, wire.identity);
        std::fprintf(stderr, "lobby: seat %d's own window joined (controller %d)\n", s + 1, pad + 1);
    }
    if (s < 0) {
        if (wire.kind != kHello && wire.kind != kRequest) {
            return;
        }
        // A new guest: the first open seat within the link's capacity, else "full".
        for (int free = 0; free < LinkSeats(); free++) {
            if (!g.seats[free].present) {
                s = free;
                break;
            }
        }
        // DC_LOBBY_TEST_AUTOSTART=1: the host starts alone, so a joiner comes in after the start as a late joiner.
        if (TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1")) {
            s = -1;
        }
        if (g.playing) {
            s = JoinSeat(wire); // (coop-joinlobby: the host's game takes a joiner in its seat)
        }
        if (s < 0 || (g.phase != Phase::Run && !g.playing)) {
            std::fprintf(stderr, "lobby: a guest asked for a seat: %s\n", s < 0 ? "full" : "not open");
            AnswerTable(wire, -1);
            return;
        }
        g_remote[s] = Remote{};
        if (!asked) {
            AimSeat(s);
        }
        if (s >= 2) {
            std::fprintf(stderr, "lobby: a guest takes seat %d (its own peer %d)\n", s + 1, SeatPeer(s));
        }
        TakeSeat(s, false, wire.identity);
        Note(SeatName(s) + " joined");
        if (!g.playing) {
            SoundPick();
        } else {
            std::fprintf(stderr, "lobby: the host's game: a joiner's card for seat %d (%s)\n", s + 1, g.seats[s].naming ? "asking its profile" : SeatName(s).c_str());
        }
    }
    Seat   &seat = g.seats[s];
    Remote &remote = g_remote[s];

    seat.pc = wire.pc; // (coop-seatkind: as its own copy says)
    seat.split = wire.split_view != 0;
    remote.heard = std::chrono::steady_clock::now();
    remote.echo = wire.seq;
    if (wire.kind == kRequest) {
        TakeLive(s, wire.drive_x, wire.drive_y, wire.attack, wire.typing, wire.shown);
    }
    if (wire.kind == kRequest && wire.named && (seat.naming || NameOf(wire.name) != seat.name)) {
        const std::string asked = NameOf(wire.name);

        remote.name_refused = !Name(s, asked);
        if (!remote.name_refused) {
            Note(asked + " joined");
            const Profile *profile = ProfileNamed(asked);

            if (profile != nullptr && profile->last >= 0 && Free(profile->last, s)) {
                seat.hover = profile->last;
            }
        }
    }
    if (wire.kind == kRequest && !seat.naming) {
        // (any member: its slot may show one taken or not yet in the story; its lock asks Free)
        seat.hover = wire.hover < kSeats ? wire.hover : seat.hover;
        seat.leaving = wire.leaving != 0;
        if (wire.active != 0 && !seat.active) {
            seat.active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", s + 1);
        }

        const int want = wire.want != kNone ? wire.want : -1;

        if (want != seat.pick) {
            if (want < 0) {
                std::fprintf(stderr, "lobby: seat %d unlocked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
                if (!g.playing) {
                    lobbymodels::SetLocked(seat.pick, false);
                }
#endif
                seat.pick = -1;
                remote.refused = -1;
            } else if (Free(want, s)) { // (the twin: a member in use taken)
                seat.pick = want;
                remote.refused = -1;
                std::fprintf(stderr, "lobby: seat %d locked %s\n", s + 1, kMembers[want]);
#if DC_LOBBY_MODELS
                if (!g.playing) {
                    lobbymodels::SetLocked(want, true);
                }
#endif
            } else if (remote.refused != want) {
                remote.refused = want;
                remote.refuse_seq++;
                const int by = LockedBy(want);
                std::fprintf(stderr, "lobby: seat %d refused %s (%s)\n", s + 1, IsUsable(want) ? kMembers[want] : "?",
                             by >= 0 ? ("taken by seat " + std::to_string(by + 1)).c_str() : "joins later");
            }
        }
    }
    AnswerTable(wire, s);
}

// coop-joinlobby (Jep, 2026-11-07): a first join into the host's game in progress gets its card on its own copy, its
// profile preselected (by its player id), and locks profile and member before it loads on. The host's game answers here,
// from the link's receive on its own frame, with nothing on its screen or in its play: the table (kTablePlaying) with
// its free profiles and members. Seat 1 is the host (its member the game's player now); the joiner's is JoinSeat's: another
// player's is never given up to it while they are in the session; one of the same identity (it was in this game) keeps its
// profile and member and needs no card, unless that member is the host's now (then its card, its profile preselected).
// coop-playlobby (Jep's 11-23 playtest: a split-screen pane's MULTIPLAYER opened a lobby of its own): a copy the host's game took from the
// lobby with no card (a pane on the host's PC, a joining PC's copy) kept none of the host's table, so its in-game lobby found no seat of its
// own, made one up as a game not started from the lobby (PlayingSeatHere: itself as seat 1) and drew no other seat: a solo lobby on the
// screen its device shares. Each table the host sends it (every quarter second) is now its view of the game's seats, its own seat this
// copy's. DC_LOBBY_MUTATE=pane_table_own (twin): kept none, as before.
void TableTakeInPlay(const Wire &wire) {
    if (Mutated("pane_table_own") || wire.your_seat >= kSeats || Active()) {
        return; // (and never under its open lobby's own handling)
    }
    if (!g.guest || g.me != wire.your_seat) {
        std::fprintf(stderr, "lobby: this copy keeps the host's game's seats (it plays seat %d)\n", wire.your_seat + 1);
    }
    g.guest = true;
    g.me = wire.your_seat;
    g.party = std::clamp<int>(wire.party, 1, kSeats);
    for (int s = 0; s < kSeats; s++) {
        Seat &seat = g.seats[s];

        seat.present = wire.seats[s].present != 0;
        seat.identity = wire.seats[s].identity;
        seat.name = NameOf(wire.seats[s].name);
        seat.pick = wire.seats[s].pick != kNone ? wire.seats[s].pick : -1;
        seat.naming = wire.seats[s].naming != 0;
        seat.active = seat.present;
        seat.local = s == g.me;
    }
}

int PlayingSeatMember(int s); // (below, by the in-game seats)

std::uint64_t g_told_wait = 0; // coop-seattwo: the joiner last told to wait for a seat (its log line, once)
COOP_LOCAL(g_told_wait, "this copy's lobby screen and its join picks (before the link: each copy's own)");

void PlayingReceive(const Wire &wire) {
    const auto now = std::chrono::steady_clock::now();

    // coop-seatkept: a joining PC's word that a seat it asked for is still wanted (KeepAskedSeats): that seat is not silent. Nothing else of it is
    // read: it takes no seat (one its player left, or given to another, stays so) and is no answer to the seat's own card.
    if (wire.kind == kRequest && wire.asker != 0 && wire.asker != wire.identity) {
        if (const int kept = SeatOf(wire.identity); kept > 0) {
            g_remote[kept].heard = now;
        }
        return;
    }
    // Test hook (DC_LOBBY_TEST_SILENT_MS=N): a seat is given up after N ms of silence here, not kSilence.
    static const std::chrono::milliseconds silent{TestEnvInt("DC_LOBBY_TEST_SILENT_MS", static_cast<int>(std::chrono::milliseconds(kSilence).count()))};

    if (!g.playing) {
        g.playing = true;
        std::fprintf(stderr, "lobby: the host's game answers a joiner's lobby (its own frame, nothing on its screen)\n");
    }
    Seat &host = g.seats[0];

    if (!host.present) {
        host = Seat{};
        host.present = true;
        host.local = true;
        host.active = true;
        host.identity = Identity();
        ReadProfiles();
        if (const Profile *profile = ProfileOf(Identity())) {
            host.name = profile->name;
        }
    }
    host.naming = false;
    if (UserStatus != nullptr) {
        host.pick = PlayingSeatMember(0);
    }
    if (UserStatus != nullptr) {
        g.party = std::clamp<int>(UserStatus->party_size, 1, kSeats);
    }
    // coop-sixseats (Y1): the joiner's seat (its own, else the first free the link takes), not seat 2 alone.
    // coop-seattwo: a seat is its player's while they are in this session, linked or playing apart (one who leaves or drops has its seat freed by
    // the link: SeatFreed). One whose player went silent and never reached the game (a copy that stopped on its way in) is nobody's.
    for (int s = 1; s < kSeats; s++) {
        Seat &held = g.seats[s];

        if (held.present && !held.local && !held.awaiting_copy && held.identity != wire.identity && now - g_remote[s].heard > silent &&
            !NetplayKnowsPlayerId(held.identity)) {
            std::fprintf(stderr, "lobby: the host's game: seat %d (%s, silent, never in the game) given up to a new joiner\n", s + 1, SeatName(s).c_str());
            held = Seat{};
            g_remote[s] = Remote{};
        }
    }
    const int js = JoinSeat(wire);

    // coop-seattwo: no seat now (player 2 plays apart: the others' open once player 1 is linked again): told so, its sender alone, and no
    // peer's address or seat is touched. It keeps asking, and is seated once there is one.
    if (js < 0) {
        const Wire table = TableFor(-1);

        if (g_told_wait != wire.identity) {
            g_told_wait = wire.identity;
            std::fprintf(stderr, "lobby: the host's game: no seat for a new joiner now: told to wait\n");
        }
        NetSocketSendBack(&table, sizeof table);
        return;
    }
    Seat &seat = g.seats[js];

    if (seat.present && seat.identity == wire.identity && seat.pick >= 0 && seat.pick == host.pick) {
        std::fprintf(stderr, "lobby: the host's game: seat 2's member %s is player 1's now: its card\n", kMembers[seat.pick]);
        seat.pick = -1;
    }
    HostReceive(wire);
    // Test hook (DC_LOBBY_TEST_AUTOSTART=1, the rows that host through the title and test what comes after the lobby): the
    // joiner's card is locked for it as it opens: no profile (as before the card), the first free member. Not with
    // DC_LOBBY_TEST_JOIN_CARD=1 (l-join rows: the joiner's own presses lock it).
    static const bool autolock = TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1") && !TestEnvIs("DC_LOBBY_TEST_JOIN_CARD", "1");

    if (autolock && seat.present && seat.identity == wire.identity && (seat.naming || seat.pick < 0)) {
        seat.naming = false;
        for (int m = 0; m < Usable() && seat.pick < 0; m++) {
            seat.pick = Free(m, js) ? m : -1;
        }
        std::fprintf(stderr, "lobby: test autostart: the joiner's card locked for it (seat %d %s, %s)\n", js + 1, SeatName(js).c_str(),
                     seat.pick >= 0 ? kMembers[seat.pick] : "nobody free");
        AnswerTable(wire, js);
    }
}

// A guest: the host's table.
void GuestReceive(const Wire &wire_in) {
    if (wire_in.kind != kTable) {
        return;
    }
    Wire wire = wire_in;

    // coop-sixseats test hook (DC_LOBBY_TEST_FOREIGN_TABLE=<seat>): this copy's first table names that seat, held by another copy's
    // identity, as a table the host sent this copy's address for a seat of this PC's panes did (wave 4's 3+3 loop, 2 runs in 10).
    if (static int foreign = TestEnvInt("DC_LOBBY_TEST_FOREIGN_TABLE", 0); foreign >= 1 && foreign <= kSeats) {
        wire.your_seat = (std::uint8_t) (foreign - 1);
        wire.seats[foreign - 1].identity = Identity() ^ 0x5EA75EA75EA75EA7ull;
        std::fprintf(stderr, "lobby: test: this table names seat %d, another copy's\n", foreign);
        foreign = 0;
    }
    const auto now = std::chrono::steady_clock::now();

    if (!g.guest || !Active()) {
        if (wire.phase == kTableStarted) {
            g_join_go = true; // (a lobby already starting: the join goes on as before)
        }
        // coop-reds1109 (train 55's mp-natwait red: the joiner's card opened twice): once the host's game took this copy's seat
        // and its join went on (its card closed, its Hellos out), no later table opens a card. A table sent before the seat
        // was locked can come after it (the test's autostart locks the card on the host, the card's own first message unlocks
        // it there for a moment): it opened a second card over the link.
        if (g_join_go && g_join_carded) {
            return;
        }
        // coop-joinlobby: the host's game took this copy's seat as it is (its handed window, locked in the lobby): no card.
        if (wire.phase == kTablePlaying && wire.your_seat < kSeats && wire.seats[wire.your_seat].pick != kNone && wire.seats[wire.your_seat].naming == 0 &&
            wire.seats[wire.your_seat].identity == Identity()) {
            if (NetplayTestLobbyLate()) { // (coop-lostwords test hook: this seat's window takes the table late)
                return;
            }
            TableTakeInPlay(wire); // coop-playlobby: the game's seats, as its in-game lobby shows them
            // coop-splitcard (11-25, test_sixsplit's 3+3 with the joining PC's panes sized at once): its seat's player by every such table,
            // not only the first that finds its join not yet gone on. A pane that boots early hears the host's lobby while it is still
            // starting (kTableStarted, above: g_join_go), so the in-play table that names its seat came with its join already going on: it
            // stayed player 2 and never linked (players 5 and 6 never in the lockstep, every run). NetplayLobbyJoinAsPlayer is a no-op once
            // it is that player or linked. DC_LOBBY_MUTATE=seat_player_first_table (twin): only the first, as before.
            if (g_join_go && !Mutated("seat_player_first_table")) {
                NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(wire.your_seat + 1));
            }
            if (!g_join_go) {
                g_join_go = true;
                NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(wire.your_seat + 1)); // (coop-sixseats: its seat's player)
                g_taken_seat_name = NameOf(wire.seats[wire.your_seat].name); // coop-playnames: this copy's own name (OwnName)
                std::fprintf(stderr, "lobby: the host's game takes seat %d as %s (%s), no card: the join goes on\n", wire.your_seat + 1,
                             wire.seats[wire.your_seat].pick < kSeats ? kMembers[wire.seats[wire.your_seat].pick] : "?", NameOf(wire.seats[wire.your_seat].name).c_str());
            }
            return;
        }
        if (wire.phase != kTableOpen && wire.phase != kTablePlaying) {
            return; // (a lobby already starting or closed: the join goes on as today)
        }
        // coop-sixseats (wave 4's 3+3 loop, 2 runs in 10: the joining PC's main copy joined as player 5, its pane's seat, and the host never
        // linked player 2): the main copy asks the host for its panes' seats from its own address, so the host sent seat 5's table there
        // too. A table whose seat another copy's identity holds is not this copy's: it is left for that copy (its pane), said once.
        // DC_LOBBY_MUTATE=foreign_seat_taken (twin): taken, as before.
        if (wire.your_seat < kSeats && wire.seats[wire.your_seat].identity != 0 && wire.seats[wire.your_seat].identity != Identity() &&
            !Mutated("foreign_seat_taken")) {
            COOP_LOCAL_FN(log) static int said = -1;

            if (said != wire.your_seat) {
                said = wire.your_seat;
                std::fprintf(stderr, "lobby: a table for seat %d, another copy's (not this copy's identity): left for it\n", wire.your_seat + 1);
            }
            return;
        }
        // The first table opens this copy's lobby over its title (its join was picked: NetplayLobbyJoining).
        if (wire.your_seat == kNone || wire.your_seat >= kSeats) {
            COOP_LOCAL_FN(log) static bool said = false;

            if (!said) {
                said = true;
                std::fprintf(stderr, "lobby: the host's lobby has no seat for this copy\n");
            }
            if (wire.phase == kTablePlaying) {
                NetplayJoinWaits(); // (coop-seattwo: said on its title)
            }
            return;
        }
        // coop-titleopen51 (Jep, 2026-11-04; train 51: a guest joined while its boot movie still ran, its lobby opened
        // there, and the title's load after the movie crashed: at InitProcI on a frame the lobby's reads had overwritten, or
        // in LoadTextures on a read the title's load had emptied): the lobby opens on the title only; the host's table comes
        // again every quarter second.
        if (mode != GAME_MODE_TITLE) {
            COOP_LOCAL_FN(log) static bool waited = false;

            if (!waited) {
                waited = true;
                std::fprintf(stderr, "lobby: the host's table waits for this copy's title (mode %d)\n", mode);
            }
            return;
        }
        g = State{};
        g.guest = true;
        g.me = wire.your_seat;
        NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(g.me + 1)); // (coop-sixseats: seat 3 joins as player 3)
        g.phase = Phase::FadeIn;
        g.opened = now;
        CFade.value = 0;
        u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>("option.pac"), data) > 0;
        g.party = std::clamp<int>(wire.party, 1, kSeats);
        g.guest_last = NetplayLobbyOwnPad().buttons; // (the press that picked Join is not a Start)
        std::fprintf(stderr, "lobby: joined the host's %s as seat %d%s\n", wire.phase == kTablePlaying ? "game (its card)" : "lobby", g.me + 1,
                     mode == GAME_MODE_TITLE ? "" : " (not on its title)");
        // A window this PC's host started for a controller that pressed Start already: lit at once (Jep's playtest).
        if (TestEnvInt("DC_LOBBY_SEAT", -1) >= 0) {
            g.seats[g.me].active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit (its window was started by that Start)\n", g.me + 1);
        }
        OpenModels();
    }
    // coop-sixseats: a table for one of this PC's local seats (the host sends each seat's to its own peer: here too) names its seat; the
    // rest of the table is the same table.
    if (wire.your_seat < kSeats && wire.your_seat != g.me && GuestLocalsOn()) {
        for (auto &l : g.locals) {
            if (l.pad >= 0 && l.seat < 0 && wire.seats[wire.your_seat].identity == l.identity) {
                l.seat = wire.your_seat;
                std::fprintf(stderr, "lobby: the host gives controller %d on this joining PC seat %d: split screen or multiwindow?\n", l.pad + 1, l.seat + 1);
            }
        }
        if (GuestLocalOfSeat(wire.your_seat) >= 0) {
            for (int s = 0; s < kSeats; s++) {
                const int k = GuestLocalOfSeat(s);
                if (k >= 0) {
                    g.seats[s].present = wire.seats[s].present != 0;
                    g.seats[s].identity = wire.seats[s].identity;
                    g.seats[s].name = NameOf(wire.seats[s].name);
                    const int was_pick = g.seats[s].pick;
                    g.seats[s].pick = wire.seats[s].pick != kNone ? wire.seats[s].pick : -1;
                    if (static const bool said = TestEnv("DC_LOBBY_TEST_PAD_PRESS") != nullptr; said && g.seats[s].pick >= 0 && was_pick != g.seats[s].pick) {
                        std::fprintf(stderr, "lobby: seat %d locked %s (the host's table: another seat)\n", s + 1, kMembers[g.seats[s].pick]); // (coop-sixticks)
                    }
                    g.seats[s].naming = wire.seats[s].naming != 0;
                    g.seats[s].active = true;
                    g.seats[s].local = true;
                    g.seats[s].screen_ask = g.locals[k].screen_ask;
                    g.seats[s].screen_multi = g.locals[k].screen_multi;
                    g.seats[s].hover = g.locals[k].hover;
                    g.seats[s].pad = g.locals[k].pad;
                }
            }
            return;
        }
    }
    g.heard = now;
    if (wire.echo != 0 && wire.echo != g.echo_seen) {
        g.echo_seen = wire.echo;
        g.rtt_ms = (int) std::chrono::duration_cast<std::chrono::milliseconds>(now - g.sent_at[wire.echo & 15]).count();
    }
    g.party = std::clamp<int>(wire.party, 1, kSeats);

    // The table, but this copy's own hand and question stay its own (they answer at once on this screen).
    const Seat mine = g.seats[g.me];

    for (int s = 0; s < kSeats; s++) {
        const WireSeat &from = wire.seats[s];
        Seat           &to = g.seats[s];
        const int       was_pick = to.pick;

        to.present = from.present != 0;
        to.local = s == g.me || GuestLocalOfSeat(s) >= 0;
        if (const int k = GuestLocalOfSeat(s); k >= 0) {
            to.screen_ask = g.locals[k].screen_ask;
            to.screen_multi = g.locals[k].screen_multi;
            to.pad = g.locals[k].pad;
        }
        to.identity = from.identity;
        to.pc = from.pc;
        to.split = from.split != 0;
        to.name = NameOf(from.name);
        to.pick = from.pick != kNone ? from.pick : -1;
        to.hover = from.hover != kNone ? from.hover : -1;
        to.leaving = from.leaving != 0;
        to.naming = from.naming != 0;
        to.active = from.active != 0;
        // coop-sixticks (test only: a test's pad presses given): another seat's lock as this table brings it, a later seat's "@event" anchor
        // (a card on this PC opens its hand on the next free face once the seats before it have locked)
        if (static const bool said = TestEnv("DC_LOBBY_TEST_PAD_PRESS") != nullptr; said && s != g.me && to.pick >= 0 && was_pick != to.pick) {
            std::fprintf(stderr, "lobby: seat %d locked %s (the host's table: another seat)\n", s + 1, kMembers[to.pick]);
        }
#if DC_LOBBY_MODELS
        if (was_pick != to.pick) {
            if (was_pick >= 0) {
                lobbymodels::SetLocked(was_pick, false);
            }
            if (to.pick >= 0) {
                lobbymodels::SetLocked(to.pick, true);
            }
        }
#else
        (void) was_pick;
#endif
    }
    for (int s = 0; s < kSeats; s++) {
        if (s != g.me && g.seats[s].present) {
            TakeLive(s, wire.seats[s].drive_x, wire.seats[s].drive_y, wire.seats[s].attack, wire.seats[s].typing, wire.seats[s].shown);
        }
    }
    Seat &me = g.seats[g.me];

    me.hover = mine.hover >= 0 && !mine.naming ? mine.hover : me.hover;
    me.leaving = mine.leaving;
    me.leave_yes = mine.leave_yes;
    me.active = mine.active || me.active; // (its own Start answers at once on this screen)
    me.typing = mine.typing;
    me.entry = mine.entry;
    me.letter = mine.letter;
    me.profile = mine.profile;
    g.guest_profiles.clear();
    for (const auto &name : wire.profiles) {
        if (name[0] != '\0') {
            g.guest_profiles.push_back(NameOf(name));
        }
    }
    if (me.naming && !g.asked_name.empty() && wire.name_refused) {
        SoundRefuse();
        Note(g.asked_name + " is in use");
        std::fprintf(stderr, "lobby: profile %s refused by the host (in use)\n", g.asked_name.c_str());
        g.asked_name.clear();
    }
    if (!me.naming && mine.naming) {
        std::fprintf(stderr, "lobby: seat %d is %s (the host's table)\n", g.me + 1, me.name.c_str());
    }
    if (me.pick >= 0 && me.pick != mine.pick) {
        g.attack_armed = false; // (the Cross that asked is not also a swing)
        std::fprintf(stderr, "lobby: seat %d locked %s (the host's table)\n", g.me + 1, kMembers[me.pick]);
    }
    // Picking its profile again (Square): its card keeps asking until the host's table carries the new name.
    if (g.renaming) {
        if (!g.asked_name.empty() && me.name == g.asked_name) {
            g.renaming = false;
            g.asked_name.clear();
        } else {
            me.naming = true;
        }
    }
    // Refused: the face was taken first; the hand stays on it, darkened (Jep, 2026-11-03).
    if (wire.refuse_seq != g.refuse_seen) {
        g.refuse_seen = wire.refuse_seq;
        if (wire.refused != kNone && g.want == wire.refused) {
            SoundRefuse();
            std::fprintf(stderr, "lobby: seat %d refused %s (taken)\n", g.me + 1, kMembers[wire.refused]);
            Note(std::string(kMembers[wire.refused]) + " is taken");
            g.want = -1;
            me.hover = wire.refused; // (the hand stays on it, refused)
        }
    }
    // coop-joinlobby: the host's game accepted this card (its profile named, its member locked): the card closes and the
    // join goes on (its link Hellos, JoinHoldsHello). The host's player saw nothing of it.
    if (wire.phase == kTablePlaying && !g.starting && me.pick >= 0 && !me.naming && !g.renaming) {
        g.starting = true;
        g_join_go = true;
        g_join_carded = true;
        std::fprintf(stderr, "lobby: the host's game took seat %d as %s (%s): the card closes, the join goes on\n", g.me + 1, kMembers[me.pick], me.name.c_str());
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        return;
    }
    if (wire.phase == kTableStarted && !g.starting) {
        g.starting = true;
        g_join_go = true;
        std::fprintf(stderr, "lobby: the host started (seat %d plays %s)\n", g.me + 1, me.pick >= 0 ? kMembers[me.pick] : "?");
        HandOffGuestLocals(); // (coop-sixseats: this joining PC's other seats' copies)
        Note("The host is starting the game...");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    } else if (wire.phase == kTableClosed && g.phase != Phase::FadeOut) {
        std::fprintf(stderr, "lobby: the host closed the lobby\n");
        NetplayLobbyLeaveJoin("The host closed the lobby");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    }
}

// Each frame from the link's tick (NetTick): the host's table and timeouts; a guest's Hello or Request, and the host's
// silence.
void HostNet() {
    const auto now = std::chrono::steady_clock::now();
    bool       due = now >= g.send_due || g.phase == Phase::FadeOut;

    // (a card or a model of a seat played here changed: sent now, at most each 33 ms)
    if (const std::uint64_t live = LiveSign(); live != g.live_sent && now - g.live_at >= std::chrono::milliseconds(33)) {
        g.live_sent = live;
        g.live_at = now;
        due = true;
    }
    if (due) {
        g.send_due = now + kSendEvery;
    }
    for (int s = 0; s < kSeats; s++) {
        if (!g.seats[s].present || (g.seats[s].local && !g.seats[s].awaiting_copy)) {
            continue;
        }
        if (now - g_remote[s].heard > (g.seats[s].awaiting_copy ? 3 * kSilence : kSilence) && g.phase == Phase::Run) {
            std::fprintf(stderr, "lobby: seat %d lost connection (%lld s silent)\n", s + 1, (long long) kSilence.count());
            Note(SeatName(s) + " lost connection");
            g.seats[s] = Seat{};
            g_remote[s] = Remote{};
            continue;
        }
        if (due && !g.seats[s].awaiting_copy) {
            SendTable(s);
        }
    }
}

void GuestNet() {
    const auto now = std::chrono::steady_clock::now();

    // DC_LOBBY_TEST_NAME=name[,name...] (a test's guest): its card's profile ask answered with that name; after a refusal the
    // next one (l-lobby-join-card-taken: the host's own profile first), the last again when none is left.
    if (static const char *test_name = TestEnv("DC_LOBBY_TEST_NAME"); test_name != nullptr && g.seats[g.me].naming && g.asked_name.empty()) {
        COOP_LOCAL_FN(test) static std::size_t asked = 0;
        const std::string  all = test_name;
        std::size_t        at = 0;

        for (std::size_t i = 0; i < asked && all.find(',', at) != std::string::npos; i++) {
            at = all.find(',', at) + 1;
        }
        const std::size_t end = all.find(',', at);

        g.asked_name = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        asked++;
        std::fprintf(stderr, "lobby: seat %d asks for profile %s (test)\n", g.me + 1, g.asked_name.c_str());
        g.send_due = now;
    }
    if (const std::uint64_t live = LiveSign(); live != g.live_sent && now - g.live_at >= std::chrono::milliseconds(33)) {
        g.live_sent = live;
        g.live_at = now;
        g.send_due = now;
    }
    if (now >= g.send_due) {
        g.send_due = now + kSendEvery;
        Send(kRequest);
        for (int k = 0; k < kSeats && GuestLocalsOn(); k++) {
            if (g.locals[k].pad >= 0) {
                SendLocal(g.locals[k].seat < 0 ? kHello : kRequest, k);
            }
        }
    }
    if (g.phase == Phase::Run && now - g.heard > kSilence) {
        std::fprintf(stderr, "lobby: the host's connection was lost (%lld s silent)\n", (long long) kSilence.count());
        NetplayLobbyLeaveJoin("The host's connection was lost");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    }
}

// coop-lobbystatus (Jep 11-21: "I was able to launch Steam from the lobby but it always reads steam dll not detected"): the host's
// Steam invites as they truly are, one word set for the header, the hints, the in-game row and the Select's note. Before, the in-game
// row read the lobby's own flags, which end at the start (Steam carried on into the game read "off"), and a Select with Steam
// unable to start (no steam_api64.dll: the helper retries for good) read "starting..." beside the header's "no Steam DLL".
// DC_LOBBY_MUTATE=status_old (the twin): the old words and flags.
enum class Invites { Off, Opening, Setup, OpenSteam, Waiting, On, Paused, Full };

bool PlayingShown();
bool PlayingGuestWaits();                  // (coop-six wave 4, 4f item 6: below, with the in-game seats)
void PlayingGuestReceive(const Wire &wire);

// DC_LOBBY_MUTATE=steam_linger (the twin of Jep's 11-21 rule): Steam as before: on from the Select until turned off, carried into the
// game at the start, opened again by the game when player 2 drops.
bool SteamLinger() {
    return Mutated("steam_linger") || Mutated("status_old");
}

// A seat a friend could take: one the link can carry (kLinkPlayers: two now; design-for-six), with nobody in it (a local split or
// multiwindow seat is somebody).
bool SeatFree() {
    for (int s = 1; s < LinkSeats(); s++) {
        if (!g.seats[s].present) {
            return true;
        }
    }
    return false;
}

// The host's lobby screen is up: the pre-game lobby (not fading out to the game), or the in-game MULTIPLAYER screen on player 1's copy.
bool SteamScreenOpen() {
    if (g.guest || g.local_only) {
        return false;
    }
    return (Active() && g.phase != Phase::FadeOut) || (PlayingActive() && !coop::LinkPlayer().joiner());
}

Invites SteamInvitesNow();

Invites SteamInvites() {
    if (!SteamLinger()) {
        return SteamInvitesNow();
    }
    const int  net = NetplaySteamInvites();
    const bool play = PlayingShown(); // (in play the game's NAT > Steam is the truth: the lobby's flags are the pre-game lobby's)
    const bool asked = play ? net != 0 : g.steam_asked || g.steam_waiting;

    if (!asked) {
        return Invites::Off;
    }
    if (net == 3) {
        return Invites::Paused;
    }
    if (NetSteamListening() || (play && net == 2)) {
        return Invites::On;
    }
    if (net == 2 || (!play && g.steam_asked)) {
        return Invites::Opening; // (Steam up, its lobby for friends not open yet)
    }
    const steamcheck::State &steam = steamcheck::Get();

    return !steam.lib ? Invites::Setup : !steam.running ? Invites::OpenSteam : Invites::Waiting;
}

// (Jep's rule) Steam runs only while wanted, a lobby screen is open and a seat is free: what it is doing then, else why not.
Invites SteamInvitesNow() {
    if (!g.steam_wanted) {
        return Invites::Off;
    }
    if (!SeatFree()) {
        return Invites::Full;
    }
    if (!g.steam_running) {
        return Invites::Off; // (the screen just closed, or the helper never came up: its note said so)
    }
    const int net = NetplaySteamInvites();
    if (net == 3) {
        return Invites::Paused;
    }
    if (NetSteamListening() || (PlayingShown() && net == 2)) {
        return Invites::On;
    }
    if (net == 2 || g.steam_asked) {
        return Invites::Opening;
    }
    const steamcheck::State &steam = steamcheck::Get();
    return !steam.lib ? Invites::Setup : !steam.running ? Invites::OpenSteam : Invites::Waiting;
}

// The in-game STEAM INVITES row's value.
const char *InvitesWord(Invites i) {
    switch (i) {
        case Invites::Off: return "off";
        case Invites::Opening: return "opening...";
        case Invites::Setup: return "needs setup";
        case Invites::OpenSteam: return "open Steam";
        case Invites::Waiting: return "waiting for Steam";
        case Invites::On: return "on";
        case Invites::Paused: return "paused (full)";
        case Invites::Full: return "off (game full)";
    }
    return "off";
}

// The header's Steam line: invites asked for, what they are; else what Steam needs (steamcheck::Line).
std::string SteamHeaderLine() {
    switch (SteamInvites()) {
        case Invites::On: return "Steam: on - friends can join from Steam";
        case Invites::Opening: return "Steam: opening for friends...";
        case Invites::Paused: return "Steam: paused - game full (reopens if a player leaves)";
        case Invites::Full: return "Steam: off - game full (opens when a seat is free)";
        case Invites::Setup: return "Steam: can't start - run Set up Steam.bat";
        case Invites::OpenSteam: return "Steam: waiting - open Steam";
        case Invites::Waiting: return "Steam: waiting for Steam to answer";
        case Invites::Off: break;
    }
    return steamcheck::Line();
}

// (each status row's words as drawn, once a change, with where they end against their room: "lobby: row <name>: '<words>' x..x2
// (room ..R)"; the address itself is never written: the IP row logs its kind)
int WordWidth(const std::string &text, float scale);

void RowSaid(const char *name, const std::string &text, int x, float scale, int room) {
    COOP_LOCAL_FN(log) static std::map<std::string, std::string> said;
    const int                                 x2 = x + WordWidth(text, scale);
    char                                      line[320];

    std::snprintf(line, sizeof line, "'%s' %d..%d (room ..%d%s)", text.c_str(), x, x2, room, x2 > room ? ", PAST IT" : "");
    if (said[name] != line) {
        said[name] = line;
        std::fprintf(stderr, "lobby: row %s: %s\n", name, line);
    }
}

// The host's Select (plan 4.3): Steam listens for friends' Join Game, or stops; never on a guest's copy.
void SteamGate();

void SteamSelect() {
    if (g.guest || g.local_only) {
        return;
    }
    if (!SteamLinger()) {
        SoundPick();
        g.steam_wanted = !g.steam_wanted;
        g.steam_failed = false;
        std::fprintf(stderr, "lobby: select: Steam invites %s\n", g.steam_wanted ? "wanted" : "not wanted");
        SteamGate();
        if (g.steam_wanted && !SeatFree()) {
            Note("Game full: Steam opens when a seat is free");
        }
        return;
    }
    // (asked, not yet open: Select again still turns it off; NetSteamListening is true only once Steam's lobby is open)
    const bool on = Mutated("status_old") ? !g.steam_asked && !g.steam_waiting : SteamInvites() == Invites::Off;

    SoundPick();
    std::fprintf(stderr, "lobby: select: Steam %s\n", on ? "listen" : "off");
    g.steam_asked = NetplayLobbySteam(on) && on;
    g.steam_waiting = on && !g.steam_asked && NetSteamListenWaits();
    if (!g.steam_asked && on) {
        // (Steam's own words start "Steam: "; the note shows one short line, the log the whole of it)
        std::string why = NetSteamStatus();

        if (why.rfind("Steam: ", 0) == 0) {
            why = why.substr(7);
        }
        if (Mutated("status_old")) {
            Note(why.find("helper") != std::string::npos ? "Steam helper missing" : "Steam is not available");
        } else if (!g.steam_waiting) {
            // (the helper never came up: nothing waits on it, so nothing is left asked for: NAT > Steam's hosting goes too)
            NetplayLobbySteam(false);
            Note(why.find("helper") != std::string::npos ? "Steam helper missing: reinstall the mod" : "Steam couldn't start");
        } else {
            const Invites now = SteamInvites();
            Note(now == Invites::Setup ? "Run Set up Steam.bat first" : now == Invites::OpenSteam ? "Open Steam: invites start then" : "Waiting for Steam...");
        }
        std::fprintf(stderr, "lobby: select: Steam not up: %s (invites %s)\n", why.c_str(), InvitesWord(SteamInvites()));
    }
}

// Jep 11-21: Steam's helper runs only while a lobby screen is open AND a seat is free AND invites are wanted, and stops as soon as one
// is no longer so (the friend's link made fills the seat: two players now). Each tick (NetTick) and on each Select. Logged
// "lobby: Steam invites start (...)" / "lobby: Steam invites stop (...)".
void SteamGate() {
    if (SteamLinger() || g.guest || g.local_only) {
        return;
    }
    const bool open = SteamScreenOpen();
    const bool free = SeatFree();
    const bool should = g.steam_wanted && open && free && !g.steam_failed;

    if (!open) {
        g.steam_failed = false; // (the next screen tries again)
    }
    if (should == g.steam_running) {
        return;
    }
    if (should) {
        std::fprintf(stderr, "lobby: Steam invites start (%s open, a seat free)\n", PlayingActive() ? "the MULTIPLAYER screen" : "the lobby");
        g.steam_asked = NetplayLobbySteam(true);
        g.steam_waiting = !g.steam_asked && NetSteamListenWaits();
        if (!g.steam_asked && !g.steam_waiting) {
            // (the helper never came up: nothing waits on it)
            const std::string why = NetSteamStatus();
            NetplaySteamInvitesStop("the Steam helper did not come up");
            g.steam_failed = true;
            Note(why.find("helper") != std::string::npos ? "Steam helper missing: reinstall the mod" : "Steam couldn't start");
            std::fprintf(stderr, "lobby: select: Steam not up: %s (invites off)\n", why.c_str());
            return;
        }
        g.steam_running = true;
        if (!g.steam_asked) {
            const std::string why = NetSteamStatus();
            const Invites     now = SteamInvites();
            Note(now == Invites::Setup ? "Run Set up Steam.bat first" : now == Invites::OpenSteam ? "Open Steam: invites start then" : "Waiting for Steam...");
            std::fprintf(stderr, "lobby: select: Steam not up: %s (invites %s)\n", why.c_str(), InvitesWord(now));
        }
        return;
    }
    const char *why = !g.steam_wanted ? "turned off" : !open ? "the lobby screen closed" : !free ? "every seat is taken" : "it did not come up";
    std::fprintf(stderr, "lobby: Steam invites stop (%s)\n", why);
    NetplaySteamInvitesStop(why);
    g.steam_running = false;
    g.steam_asked = false;
    g.steam_waiting = false;
}

// coop-consent (Jep, 2026-11-02): R1 shows or hides the host's outside IP in the header, kept for the next lobby
// (game.lobby_show_ip). DC_CONSENT_MUTATE=ip_forget (a twin): this lobby only, as if never kept.
void ToggleIp() {
    SoundPick();
    g.ip_shown = !g.ip_shown;
    std::fprintf(stderr, "lobby: R1: outside IP %s\n", g.ip_shown ? "shown" : "hidden");
    if (!TestEnvIs("DC_CONSENT_MUTATE", "ip_forget")) {
        dc::platform::Config config = dc::platform::ConfigGet();

        config.lobby_show_ip = g.ip_shown;
        ConfigChange(config);
    }
}

void TryStart() {
    if (!EveryoneLocked()) {
        SoundRefuse();
        for (int s = 0; s < kSeats; s++) {
            if (g.seats[s].present && g.seats[s].pick < 0) {
                std::fprintf(stderr, "lobby: start refused (seat %d not locked)\n", s + 1);
                Note("Waiting for " + SeatName(s) + " to lock in");
                break;
            }
        }
        return;
    }
    SoundPick();
    std::string picks;
    for (int s = 0; s < kSeats; s++) {
        // DC_LOBBY_MUTATE=start_unlocked lets an unlocked seat start: it plays the face it shows (its hover), never
        // member -1 (kMembers[-1] crashed l-lobby-host-alone's twin instead of letting it fail on its check).
        if (g.seats[s].present && g.seats[s].pick < 0) {
            g.seats[s].pick = g.seats[s].hover >= 0 ? g.seats[s].hover : 0;
            std::fprintf(stderr, "lobby: seat %d started unlocked: plays %s (mutation start_unlocked)\n", s + 1, kMembers[g.seats[s].pick]);
        }
        if (g.seats[s].present) {
            picks += " seat" + std::to_string(s + 1) + "=" + kMembers[g.seats[s].pick];
            // coop-strangerseat: the character is this person's from the start on. A split pane past player 2 links with the game's own start and
            // has no late join, which alone noted it: a stranger in its seat after a drop played its character.
            // DC_LOBBY_MUTATE=start_seats_unnoted (twin): noted at a late join alone.
            if (s > 0 && !Mutated("start_seats_unnoted")) {
                g_kept_for[s] = SeatPerson{g.seats[s].identity, g.seats[s].name, true};
            }
        }
    }
    std::fprintf(stderr, "lobby: start (%d players, picks%s)\n", Present(), picks.c_str());
    CoopLoadMark("lobby: start pressed"); // coop-splitcard (a test's load guard: from here to the first press taken)
    g.leaving = Result::Start;
    g.phase = Phase::FadeOut;
}

// The game's own menu parts, read one pack at a time in the background: option.pac's picture (the dark message window)
// into kBlock, as the Options screen loads it; then the Items menu's pack (dungeon/dunmenu4.pak's btlmenu.img: its stone
// boards, "status") into kBoardBlock, as the in-game menu loads it (Jep, 2026-10-31: the lobby looked unpolished on
// Chronicle's generic plates).
void LoadTextures() {
    if (!g.tex_loading) {
        return;
    }
    ReadBG();
    if (ReadBGSync() != 0) {
        return;
    }
    const bool        boards = g.tex_ready; // (the second pack)
    const int         block = boards ? kBoardBlock : kBlock;
    LOADTEXTURE_INFO2 textures[2] = {
        {nullptr, block, 0},
        {nullptr, block, 0},
    };
    BG_READ_INFO *file = GetReadBGFile(0);
    // coop-lobbytex51 (train 51: l-lobby-guest-pad's guest crashed here, file null): the background reader is shared, and
    // anything that starts its own read (StartReadBG) between the read and this take empties the slot; the guest's lobby
    // opens over its title, whose own map change does (and drops textures loaded before it, so the take stays where it
    // was, a frame after the read). The pack is read again and taken at once (twice at most), else the lobby goes on with
    // Chronicle's plates. (coop-titleopen51 found the cause, the guest's lobby opened in its boot movie; this stays as a guard.)
    if (file == nullptr || file->buffer == nullptr) {
        const char *pack = boards ? "dungeon/dunmenu4.pak" : "option.pac";

        if (++g.tex_rereads > 2) {
            std::fprintf(stderr, "lobby: the background read of %s was taken by another reader, not read again\n", pack);
            g.tex_loading = false;
            return;
        }
        std::fprintf(stderr, "lobby: the background read of %s was taken by another reader, read again (frame %d)\n", pack, g.frames);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>(pack), MenuCalcBufAlignment((u_long128 *) read_buffer)) > 0;
        if (g.tex_loading) {
            LoadTextures();
        }
        return;
    }
    textures[0].name = (char *) GetPackFile((u_int *) file->buffer, const_cast<char *>(boards ? "btlmenu.img" : "option.img"), nullptr);
    TexManager.DeleteTextureBlock(block);
    TexManager.CleanUpTextureList();
    if (textures[0].name != nullptr) {
        TexManager.LoadTextureBlockEX(-1, textures);
    }
    if (!boards) {
        g.tex_ready = true;
        std::fprintf(stderr, "lobby: window parts loaded (frame %d)\n", g.frames);
        u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>("dungeon/dunmenu4.pak"), data) > 0;
        if (!g.tex_loading) {
            std::fprintf(stderr, "lobby: dunmenu4.pak not read: Chronicle's plates instead of the game's boards\n");
        }
        return;
    }
    g.tex_loading = false;
    g.board_tex = TexManager.GetTexture(const_cast<char *>("status"), kBoardBlock);
    std::fprintf(stderr, "lobby: the Items menu's boards %s (frame %d)\n", g.board_tex != nullptr ? "loaded" : "not found", g.frames);
}
