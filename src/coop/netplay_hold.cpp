// netplay_hold.cpp: drops and holds: a quit, the link's check-ins, a dropped seat and the host's hold of a silent copy.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/coop_steps.hpp" // coop-v04-steps
#include "coop/coop_logq.hpp" // coop-loghitch: the log's own writer
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_opener.hpp" // coop-v03pt2-chests2: PresentPlayerGone

int g_sessions_over = 0; // coop-joinagain: the sessions this copy was linked in that are over (it is back at its title)
COOP_LOCAL(g_sessions_over, "this copy's link: how many of its sessions are over");

// coop-joinagain (the whole test list of 12-04: a friend whose host quit joined his next game, and its lobby closed and opened again about 250
// times): what belongs to one session ends with it, all of it here, so the next one starts as at this copy's boot. The friend's copy still said
// it had loaded in from the host's game (g_joinload) and had linked before (g_links_up), so its next join asked for nothing. The link's record
// (g_link) holds whatever else a session knows: a new field needs no line here. DC_NETPLAY_MUTATE=session_kept (twin): kept, as before.
void SessionForget(PeerIx px) {
    if (g_links_up > 0) {
        g_sessions_over++;
    }
    if (NetplayMutated("session_kept")) {
        return;
    }
    MeetForget(); // (first: it reads the link's peers)
    CoopWorldsPlaceForget({}); // coop-staleperson
    JoinsForget();
    HoldReset();
    MembersBegin(0);
    LeadOutForget();
    MembersForgetDue();

    const auto fresh = std::make_unique<Link>(); // (too large for the stack)
    fresh->epoch = g_link.epoch; // (the log's clock)
    fresh->diag = g_link.diag;
    fresh->dead = g_link.dead;   // (a refused join's, till the next one: NetplayTick)
    fresh->session = NewSession();
    g_link = std::move(*fresh);

    g_links_up = 0;
    g_went_down = g_last_close_apart = false;
    g_apart_mover = g_merge_mover = coop::MaybePlayer{};
    g_quit_out = 0;
    CountedOutForget();
    g_link_floor_seed_set = false;
    g_prelink_pieces.clear();
    g_prelink_session = 0;
    g_adopt_note.clear();
    std::fill(std::begin(g_known_names), std::end(g_known_names), std::string());
    std::memset(g_player_names, 0, sizeof g_player_names);
    std::memset(g_player_options, 0, sizeof g_player_options);
    g_own_name_sent = g_own_options_sent = -1;
    std::fprintf(stderr, "netplay: the session is forgotten: the next one starts as at this copy's boot (%d over)\n", g_sessions_over);
}

void JoinReset(const char *how, const char *note) {
    std::fprintf(stderr, "netplay: join %s (%s) after %.0f s: no more Hellos, back to the title's menu%s%s\n", how,
                 g_nat == 4 ? "NAT > Steam" : g_nat == 2 ? "NAT > Code" : "by address",
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - g_link.epoch).count(), note != nullptr ? ": " : "",
                 note != nullptr ? note : "");
    if (note != nullptr) {
        g_title_note = note;
        g_title_note_until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    }
    g_link.listening = false;
    g_link.started = false;
    g_join_picked = false;
    g_lobby_seat_named = false;
    g_role = 0;
    NetSessionTo(NetSession::Title, how); // coop-session
    g_link.status[0] = '\0';
    if (g_link.diag != nullptr) {
        CoopLogFileClose(g_link.diag);
        g_link.diag = nullptr;
    }
    NetSteamStop("the join given up");
    g_nat = 0;
    g_nat_friend.clear();
    g_nat_steam_host = 0;
    g_nat_times = NatSteamTimes{};
    g_punch = PunchLog{};
    g_join_peer.clear();
}

void JoinGiveUp(PeerIx px, const char *how, const char *note) {
    JoinReset(how, note);
    SessionForget(px);
}

// coop-quittitle (Jep's rule, 2026-11-10): Quit Game from the in-game menu is a command (kCmdQuit) every linked copy applies on
// one link tick, the sender being the player who quit. The host's (player 1's) ends the session for every player: each copy
// leaves for the title at that frame's end, its link closed (NetplayTakeQuitToTitle). Any other player's takes that player
// alone to the title: its copy says its Leave and closes; every other copy plays on and hears that Leave as it hears a copy
// whose game was closed ("link down ...: player N left", Close), the same path. Alone (not linked: a host waiting, apart,
// dropped) the command applies at once on this copy, which leaves its session for the title. Per player, for any number.
// DC_NETPLAY_MUTATE=quit_host_alone (net-quit-host's twin): the host's quit is any player's (only the host's copy leaves, the
// others are left hanging); quit_ends_all (net-quit-p2's twin): anyone's ends the session for all.
std::uint8_t g_quit_out = 0; // coop-quitgone: the players whose Quit Game this copy applied, or whose Leave closed its link (bit player - 1), till they link again
COOP_LOCAL(g_quit_out, "the link's machinery: the players who quit (a command every copy applies on one tick), till they link again");

void ApplyQuit(coop::PlayerNum player, const NetCommand &, std::int64_t tick) {
    const coop::PlayerNum local = g_link.player.or_host(); // (no link: the game's own player 1, as before)
    const bool ends = (player == coop::kHost && !NetplayMutated("quit_host_alone"));

    if (ends) {
        std::fprintf(stderr, "netplay: quit: %s (player %d) quit at link tick %lld: the session ends for every player; this copy (player %d) goes to the title\n",
                     player == coop::kHost ? "the host" : "a guest (quit_ends_all)", player.n(), (long long) tick, local.n());
        g_quit_title = true;
        g_quit_ends = true;
        g_quit_tick = tick;
        g_quit_note = player == local ? "You quit: the session has ended for every player" : "The host quit: the session has ended";
    } else if (player == local) {
        std::fprintf(stderr, "netplay: quit: player %d quit at link tick %lld: this copy leaves the session for the title; the others play on\n", player.n(),
                     (long long) tick);
        g_quit_title = true;
        g_quit_ends = false;
        g_quit_tick = tick;
        g_quit_note = "You left the session";
    } else {
        std::fprintf(stderr, "netplay: quit: player %d quit at link tick %lld: their copy leaves the session; this copy (player %d) plays on\n", player.n(),
                     (long long) tick, local.n());
        // coop-quitgone (Jep's v0.3 playtest 1, reports 12/14/15: "P2 sticks around for 5 seconds after they quit", then the lobby still
        // showed P2's seat taken and P2's controller got seat 3): a Quit Game is that player's word that they are gone, not a drop. Every
        // copy applies it on this tick, so each marks the player out here (NetplayPlayerQuit: no presence latch keeps their body, coop_party
        // StepPresence) and the host's lobby frees their seat outright (the next controller's Start takes the first free seat: theirs again).
        // Before, the quit was heard only as its Leave, a link down like a drop's: the host's floor checkpoint gave the partner body back its
        // member, the 5 s presence latch (kAbsentTicks) loaded it again beside him, and nothing freed a pair partner's seat (Close: a star
        // drop keeps it for its owner to take back). DC_NETPLAY_MUTATE=quit_as_drop (twin): not marked, the seat kept, as before.
        if (player.joiner() && !NetplayMutated("quit_as_drop")) {
            g_quit_out |= CopyBit(player);
            if (local == coop::kHost) {
                coop::lobby::SeatFreed(player.n(), false, "its player quit (Quit Game)");
            }
        }
    }
    std::fflush(stderr);
}

bool NetplayPlayerQuit(coop::MaybePlayer player) {
    return player.joiner() && (g_quit_out & CopyBit(player.get())) != 0;
}

bool NetplayLinkGone(coop::MaybePlayer player) {
    // coop-quitgone: player said they are gone (NetplayPlayerQuit), or this copy's link went down for real (not a split: every other player is
    // gone from this copy): a link down is never a link flag that blinks for a tick, the presence latch's case (coop_party StepPresence).
    // coop-onepath S7c: by the player asked, any joiner alike (was the pair partner's quit, read for every player's latch).
    // DC_NETPLAY_MUTATE=gone_latched (twin): latched, as before.
    if (NetplayMutated("gone_latched")) {
        return false;
    }
    return NetplayPlayerQuit(player) || (!g_link.up && g_went_down && !g_last_close_apart);
}

// coop-quitgone: player p (2-6) said they are gone (their Quit Game, or their Leave): their member is free for the others to pick (Jep: "Ruby is
// taken" otherwise), their pick none. Called where every copy left does it alike: a pair's host alone (Close), the lockstep's own change of the
// copies (MembersCommandApply), a copy alone apart (NetplayPeerGoneApart). DC_NETPLAY_MUTATE=quit_member_kept (twin): kept, as before.
void ReleaseGoneMember(const CatchRef &cx, coop::PlayerNum player, const char *how) {
    coop::PresentPlayerGone(player.n(), how); // coop-v03pt2-chests2: their opening ends with them (before their member goes)
    if (player.host() || NetplayMutated("quit_member_kept")) {
        return;
    }
    // (their member record, or only their body's pick: a town body plays its pick with no member recorded)
    const int was = coop::Member(player.slot());
    const int pick = coop::g_own[player.slot()].choice;

    if (was < 0 && pick < 0) {
        return;
    }
    coop::SetPick(player.slot(), -1, coop::MemberWhy::kNet);
    coop::g_own[player.slot()].choice = -1; // (SetPick's own write, also where no member changed)
    std::fprintf(stderr, "netplay: player %d is gone (%s): their member %d is free (pick %d) (link tick %lld)\n", player.n(), how, was >= 0 ? was : pick, pick,
                 (long long) g_link.tick);
}

// coop-hostquit: netplay.hpp. The host's quit as Close takes a Leave that says it ended the session (kLeaveEnded); another
// player's as Close takes a Leave or a drop: the notice, and this copy plays on alone, the pair as a dropped link leaves it.
void NetplayPeerLeftWord(PeerIx px, coop::MaybePlayer player, int ended) {
    // sixlint: the link's other end (a link joins two copies)
    if (!g_link.up || player != LinkPeerPlayer(px) || LinkPeer(px).peer_left) {
        return;
    }
    LinkPeer(px).peer_left = true;
    LinkPeer(px).peer_ended = ended == 1 && player == coop::kHost;
    LinkPeer(px).peer_ending = ended == 2 && player == coop::kHost; // coop-apartending: as its Leave's kLeaveEnding
    std::fprintf(stderr, "netplay: player %d's leaving heard on the worlds channel at tick %lld: taken as its Leave\n", player.n(), (long long) g_link.tick);
    std::fflush(stderr);
}

void NetplayPeerQuitApart(PeerIx px, coop::MaybePlayer player, int ended, const char *why) {
    // coop-apartending (the handoff of 11-21, from coop-savelocal): the host's game reached the ending while this copy was apart (another
    // zone). Apart, only the worlds channel crosses, and his leaving's word said a Quit Game (ended 1): this copy went to its title with
    // "The host quit", no ending save screen of its own. Now his ending says so (2) and this copy goes to its own ending save screen
    // (NetplayTakeRestart: map 1000; its clear save its own, then its own main menu), as a linked copy that did not reach the ending on
    // his tick does on his Leave's kLeaveEnding (Close). DC_NETPLAY_MUTATE=ending_apart_as_quit (twin, the sender's): his word says a
    // Quit Game, as before.
    if (ended == 2 && player == coop::kHost) {
        if (g_ending_taken || g_ending_due) {
            return;
        }
        g_ending_due = true;
        std::fprintf(stderr, "netplay: ending: the host's game reached the ending while this copy was apart (heard %lld ticks after the split, this copy "
                             "in mode %d): this copy (player %d) goes to its own ending save screen\n",
                     CoopWorldsApartTicks(), (int) mode, g_link.player.n());
        std::fflush(stderr);
        return;
    }
    if (ended != 0 && player == coop::kHost) {
        if (g_quit_title) {
            return;
        }
        g_quit_title = true;
        g_quit_ends = true;
        g_quit_tick = -1;
        g_quit_note = "The host quit: the session has ended";
        std::fprintf(stderr, "netplay: quit: the host (player 1) quit while apart, the session over (heard %lld ticks after the split, the link's last tick %lld): this copy (player %d) goes to the title\n",
                     CoopWorldsApartTicks(), (long long) g_link.tick, g_link.player.n());
        std::fflush(stderr);
        return;
    }
    NetplayPeerGoneApart(px, player, why);
}

void NetplayPeerGoneApart(PeerIx px, coop::MaybePlayer player, const char *why) {
    if (g_link.up) {
        return;
    }
    // coop-quitgone (the same rules as beside him, Close and ApplyQuit): their seat freed on the host (outright for a Quit Game, else kept for
    // them to take back), and a player who said they left (quit or closed) is gone: member free. This copy plays alone here (no link).
    // DC_NETPLAY_MUTATE=apart_gone_kept (twin): neither, as before.
    // coop-v04-steps (slice 1): one leave on this copy alone (LeaveAlone: its member, seat, forget and notice steps).
    // (slice 5: its session Dropped is that leave's Session step, AloneSession; a word that names no player: the session alone)
    {
        const bool kept = NetplayMutated("apart_gone_kept");
        const bool quit = std::strcmp(why, "quit their game") == 0;
        const CatchRef root = RootCatch();
        AloneLeave a;

        a.cx = &root;
        a.px = px;
        a.why = why;
        a.release_how = why;
        a.forget = true; // (coop-rejoin: a joiner's)
        a.seat = !kept;
        a.seat_keep = !quit;
        a.apart_dropped = true;
        LeaveAlone(a, player.has() && !kept && (quit || std::strcmp(why, "closed their game") == 0), player.has() ? CopyBit(player.get()) : (std::uint8_t) 0,
                   "NetplayPeerGoneApart");
    }
    std::fprintf(stderr, "netplay: apart: player %d left (%s) %lld ticks after the split, the link's last tick %lld; this copy plays on alone and waits for player %d\n",
                 player.n(), why, CoopWorldsApartTicks(), (long long) g_link.tick, player.n());
    std::fflush(stderr);
    CoopWorldsPeerGone();
}

// coop-quittitle: set as this copy's session ended (NetplayTakeQuitToTitle); its first tick at the title says so, once.
bool g_quit_at_title_due = false;
COOP_LOCAL(g_quit_at_title_due, "this copy's link: the host's seat holds and their trips (lockstep machinery)");

void QuitAtTitleTick() {
    // coop-savelocal: after the ending's save screen, retail's main menu (the attract movie, then the title), on this copy's own.
    if (COOP_LOCAL_FN(log) static bool said = false; g_ending_taken && !said && (mode == GAME_MODE_RUSH_MOVIE || mode == GAME_MODE_TITLE)) {
        said = true;
        std::fprintf(stderr, "netplay: ending: this copy is back at its own main menu (mode %d), its session %s, link %s\n", (int) mode,
                     NetSessionName(NetSessionNow()), g_link.up ? "up" : "closed");
        // (retail's ending save writes the clear flag alone, into the save folder's state file: this copy's own)
        std::error_code          error;
        const auto               path = dc::save::SaveStatePath();
        const auto               now = std::filesystem::last_write_time(path, error);
        dc::save::SaveState      state;
        const bool               read = dc::save::SaveStateRead(path, state);

        std::fprintf(stderr, "netplay: ending: its clear save %s, game_clear %d, in '%s'\n", !error && now != g_ending_state_was ? "written" : "not written",
                     read && state.game_clear ? 1 : 0, path.string().c_str());
        std::fflush(stderr);
    }
    if (!g_quit_at_title_due || mode != GAME_MODE_TITLE) {
        return;
    }
    g_quit_at_title_due = false;
    std::fprintf(stderr, "netplay: quit: this copy is at the title, its link closed (session %s, link %s); its line: \"%s\"\n", NetSessionName(NetSessionNow()),
                 g_link.up ? "up" : g_link.listening ? "listening" : "closed", NetplayTitleNote());
    std::fflush(stderr);
}

// coop-joinfix (LAN playtest 2026-10-30, item 9): only a join that never linked. Apart (the link down after a split) her copy is
// still a listening player 2 that picked Join, and her Circle or Triangle in her own town menu gave the join up: her copy then
// hosted alone as player 1 and never merged again. coop-session: the session says so (Joining, never linked).
// Her apart presses in tests (DC_WORLDS_TEST_APART_PRESS_P2) come in as her controller's (CoopWorldsTestPadButtons, 0 otherwise).
// coop-lobbyleave (LAN pack 8, 2026-11-04): nor in a host's lobby (coop_lobby.hpp GuestIn), whose link comes up only at the
// host's start: his Circle there is the lobby's (its Leave? question), and only a Yes there leaves (NetplayLobbyLeaveJoin).
// The friend's Circle gave the join up unseen and the host dropped his seat 10 s later.
void JoinCancelTick(PeerIx px) {
    COOP_LOCAL_FN(own) static std::uint16_t last = 0;
    const std::uint16_t  buttons = (std::uint16_t) (OwnInput(RootCatch(), 2).buttons | CoopWorldsTestPadButtons());
    const std::uint16_t  down = buttons & ~last;

    last = buttons;
    if (!JoinMenu() || !g_join_picked || !g_link.started || g_link.up || !g_link.listening || g_role != 2 || RootCatch().c.active ||
        (NetSessionNow() != NetSession::Joining) || (down & (kInputCircle | kInputTriangle)) == 0 ||
        coop::lobby::GuestIn()) {
        return;
    }
    // coop-p2boot (Jep's rc3 playtest 11-13): the lobby's handed window is the seat itself, not a join its player picked: her
    // Circle there gave the join up and left her window on a title that takes none of her presses (the lobby's Quit or P1's
    // Quit Game ends the seat).
    if (HandedWindow()) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: local: the handed window's join is the lobby's seat: her Circle or Triangle does not give it up\n");
        }
        return;
    }
    JoinGiveUp(px, "cancelled", nullptr);
}

// coop-natonly: a NAT join's guest (code or Steam) whose direct link dropped and which has heard nothing at all from the
// host for 30 s: the host is gone or the way is shut (a network change). It keeps saying Hello (the host may come back), and
// says so on screen, again each minute, rather than linking by Steam (Jep, 2026-10-29: Steam is the NAT handoff only).
// Test hook DC_NETPLAY_TEST_NAT_CUT=T: every datagram dropped from link tick T on (NetSocketTestCut).
void NatLostTick() {
    COOP_LOCAL_FN(test) static bool      cut = false;

    COOP_LOCAL_FN(own) static long long                             heard_was = -1;
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point heard_at{}, next_note{};
    long long                                    sent = 0, heard = 0;
    const char                                  *from = "";
    const auto                                   now = std::chrono::steady_clock::now();

    if ((g_nat != 2 && g_nat != 4) || g_role != 2 || g_links_up == 0 || g_link.up) {
        heard_was = -1;
        return;
    }
    NetSocketUdpCounts(sent, heard, from);
    if (heard != heard_was) {
        heard_was = heard;
        heard_at = now;
        next_note = now + std::chrono::seconds(30);
        return;
    }
    if (now < next_note) {
        return;
    }
    next_note = now + std::chrono::seconds(60);

    static const char *const kNote = "Lost the direct link to the host: nothing heard for a while. Still trying; if they're gone, quit and join again";

    SetNotice(kNote);
    std::fprintf(stderr, "netplay: nat: nothing heard from the host for %.0f s since the link went down: shown \"%s\"; still saying Hello\n",
                 std::chrono::duration<double>(now - heard_at).count(), kNote);
}
constexpr int kCheckGapMs[kCheckProbes] = {500, 1000, 2000, 4000, 2000}; // after each probe; the last: the wait for its answer
constexpr int kCheckUnknownSilentMs = 30000;

// True: the other copy is gone (said why). quiet: ms since its last word (a datagram of the link's, or its Busy).
bool LinkedCheckIn(PeerIx px, LinkCheck &c, std::int64_t tick, long long quiet, int after, bool probes) {
    // sixlint: the link's other end (a link joins two copies)
    const int  other = LinkPeerPlayer(px).n();
    const auto now = std::chrono::steady_clock::now();
    const auto since = [&](std::chrono::steady_clock::time_point at) {
        return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - at).count();
    };

    if (quiet <= after) {
        if (c.probes > 0 || c.rounds > 0) {
            std::fprintf(stderr, "netplay: player %d answered the check-in (a word of its link's) after %d probes, %lld ms: still here\n", other,
                         c.rounds * kCheckProbes + c.probes, since(c.began));
        }
        c = LinkCheck{};
        return false;
    }
    if (c.probes == 0 && c.rounds == 0) {
        NetSocketPeerTransportOf(px.k(), c.resets, c.heard);
        c.began = now;
        c.heard_at = now - std::chrono::milliseconds(quiet);
        c.next = now;
        std::fprintf(stderr, "netplay: player %d not heard for %lld ms in the wait for its tick %lld: checking in\n", other, quiet, (long long) tick);
    }
    // (coop-missedstop: not one ApartWatch asks after, on player 1's copy without this link's probes: its side of the link is closed, and it plays)
    if (LinkPeer(px).peer_hello.session != 0 && LinkPeer(px).peer_hello.session != LinkPeer(px).last_peer_session && (probes || !g_link.player.host())) {
        std::fprintf(stderr, "netplay: player %d's Hellos say a new session (%08x, the link's %08x): its side of the link closed: gone\n", other,
                     (unsigned) LinkPeer(px).peer_hello.session, (unsigned) LinkPeer(px).last_peer_session);
        return true;
    }
    if (now < c.next) {
        return false;
    }
    if (c.probes < kCheckProbes) {
        if (probes) {
            CatchSend(RootCatch(), px);
            Send(RootCatch(), px);
        }
        c.next = now + std::chrono::milliseconds(kCheckGapMs[c.probes]);
        c.probes++;
        return false;
    }

    // Every probe unanswered: what the transport says.
    long long  resets = 0, heard = 0;
    const int  steam = NetSocketPeerTransportOf(px.k(), resets, heard);
    const bool reset = resets > c.resets;

    if (heard != c.heard) {
        c.heard = heard;
        c.heard_at = now;
    }

    const long long silent = since(c.heard_at);
    // coop-netrejoin test hook DC_NETPLAY_TEST_SILENT_GONE_MS=N: UDP's "nothing at all heard" rule after N ms, not 30 s (a row's outage past
    // the drop, then the network back, inside its tick budget)
    static const int silent_gone_ms = TestEnv("DC_NETPLAY_TEST_SILENT_GONE_MS") != nullptr ? std::atoi(TestEnv("DC_NETPLAY_TEST_SILENT_GONE_MS")) : kCheckUnknownSilentMs;
    const std::string who = NetplayShownName(coop::PlayerFromWire(other)); // (coop-samevote, Jep 11-23 same rules: by name, not "the other")
    std::string       said;
    const char     *closed = steam == 4   ? (said = "Steam says " + who + " closed the session").c_str()
                             : steam == 5 ? "Steam says the session failed"
                             : steam == 0 ? (said = "Steam has no session with " + who).c_str()
                             : steam == -2 && reset ? (said = "the system says no one is at " + who + "'s port").c_str()
                             : steam == -2 && silent >= silent_gone_ms ? "nothing at all heard over UDP for 30 s"
                                                                              : nullptr;

    if (closed != nullptr) {
        std::fprintf(stderr, "netplay: player %d answered none of %d probes (%lld ms quiet) and %s: gone\n", other, c.rounds * kCheckProbes + c.probes, quiet,
                     closed);
        return true;
    }
    std::fprintf(stderr, "netplay: player %d answered none of %d probes (%lld ms quiet) but the connection does not say closed (%s): checking again\n", other,
                 c.rounds * kCheckProbes + c.probes, quiet, steam == -2 ? "UDP" : steam == 3 ? "Steam: connected" : steam < 0 ? "Steam: unknown" : "Steam: connecting");
    c.rounds++;
    c.probes = 1; // (that round's first probe counts as sent now: the gaps go on from the longest)
    c.next = now + std::chrono::milliseconds(kCheckGapMs[kCheckProbes - 2]);
    if (probes) {
        CatchSend(RootCatch(), px);
        Send(RootCatch(), px);
    }
    return false;
}

// coop-six wave 3 (T9, the star: "a joiner's drop must not end the others' link"): the host, player p's copy gone (it left, or
// answered none of the check-in's probes and the transport says closed: drop-detect-probe, never silence alone). It leaves the
// lockstep's set from tick on (the tick the host waits on: no copy took it, since every joiner's pads for it come through the
// host, which lacks this one's), its peer slot is forgotten (and its Steam session closed), and the players still here are told.
// Player 2's copy gone with another joiner still here: that joiner takes peer slot 0, the link's own, and the link goes on.
// DC_NETPLAY_MUTATE=star_drop_ends_link (the drop test's twin): the link closes for everyone, as a two-player link's does.
// R1 step 3 (r1-design.md section 2, "the drop's lane"): the drop is the host's command kCmdMembers on its next own frame f, out from f + 1
// on every copy and in a joiner's replay; from tick to f its pads are at rest on every copy, as a held player's: the host holds it (its rest
// relayed to the others, the hub every joiner's pads of it come through) till the command's tick (HoldDropPlaced). It was the host's word
// in its tick packets, out from tick, taken as they came (coop-six4, seed 20261124001: a copy that played on before the word).
static void HoldDropBegin(coop::PlayerNum player, std::int64_t tick); // (below, beside the holds)
// coop-hostsilent: the players StarDrop took out as apart (their copy went on alone through a silence), while they stay out (star_left).
static std::uint8_t g_apart_silent = 0;
COOP_LOCAL(g_apart_silent, "this copy's link: the host: the players out of its lockstep as apart through a silence (test pacing)");


// coop-hostsilent (netfail R1): apart, the player's own copy plays on apart (it went on alone through a silence of the host's: its Hellos came
// under a session of its own): out of the lockstep as a drop is, but nobody is named gone (no notice, its seat and peer kept), and it is a
// player apart from the host's group (star_left), taken back by the star's way back (StarBack) once it is in the group's place.
void StarDrop(PeerIx px, coop::PlayerNum player, std::int64_t tick, const char *why, bool apart) { // (px: the peer its caller serves; the twin's Close)
    if (NetplayMutated("star_drop_ends_link")) {
        Close(RootCatch(), px, "a joiner of the star is gone (star_drop_ends_link)");
        return;
    }
    int                k = PeerOfPlayer(player);
    const std::uint8_t left = (std::uint8_t) (CopiesAt(tick) & ~CopyBit(player));
    const bool         said_leave = k >= 0 && g_link.peers[k].peer_left; // (coop-v04-quitack: its own word, not a drop found by the check-in)

    HoldDropBegin(player, tick);
    // coop-stardropnotice: not apart, the player is gone: the command says so, and every copy that stays (this one too) names it on the
    // command's tick (MembersCommandApply). It was this copy's own notice here, "<name> left", the host's alone.
    MembersCommandQueue(MembersOutCommand(player, apart, !apart, k >= 0 && g_link.peers[k].peer_left));
    std::fprintf(stderr, "netplay: star: player %d is %s (%s): at rest from tick %lld, out of the lockstep by the host's command on its next frame, "
                         "the copies %02x [link tick %lld]\n", player.n(), apart ? "apart" : "gone", why, (long long) tick, (unsigned) left,
                 (long long) g_link.tick);
    if (apart) {
        g_link.star_left |= CopyBit(player);
        g_apart_silent |= CopyBit(player);
    }
    if (k == 0) {
        for (int to = 1; to < kNetSocketPeers; to++) {
            if (g_link.peers[to].player.has() && (left & CopyBit(g_link.peers[to].player)) != 0) {
                PeersTradePlaces(0, to);
                std::fprintf(stderr, "netplay: star: player %d's copy takes peer 0, the link's own\n", g_link.peers[0].player.n());
                k = to;
                break;
            }
        }
    }
    if (apart) {
        return;
    }
    if (k > 0) {
        NetSocketForgetPeer(k, said_leave);
        g_link.peers[k] = Peer{};
        g_sjs[k].want = false; // (coop-lesson3: a join it asked for goes with it, not to who comes at this peer next)
    }
    coop::lobby::SeatFreed(player.n(), true, why); // coop-playseatfree: its seat free again (its owner may take it back while free)
}
// coop-talkhold: the copy in scope (LinkPeer) is loading: its Busy is fresh and does not say its game waits on the link.
bool PeerLoading(PeerIx px) {
    return std::chrono::steady_clock::now() - LinkPeer(px).peer_busy_at < std::chrono::milliseconds(500) && !LinkPeer(px).busy_waiting;
}
// coop-r3-holdrace: how long since this copy has heard nothing, as far as it knows: up to its last receive pass that emptied the socket
// (heard_all_at), never past it. The host's own stall (a slow datagram's handling, then the pass cut at kReceivePassMs with the rest
// unread) counted as the joiner's silence: test_town's talk row, player 3 held from tick 153 after 1212 ms "not heard" while its pads
// sat in the host's socket (heard again 515 ms into the hold, 0 ms quiet), and its copy, already at 156, gave the link up.
// DC_NETPLAY_MUTATE=hold_counts_own_stall (twin): up to now, as before.
long long HeardQuietMs(std::chrono::steady_clock::time_point since, std::chrono::steady_clock::time_point now) {
    // (A socket not emptied for kHeardAllCapMs, a flood of the others' datagrams, goes by now again: the check-in still asks first.)
    constexpr int kHeardAllCapMs = 3000;
    const bool    stale = now - g_link.heard_all_at > std::chrono::milliseconds(kHeardAllCapMs);
    const auto    known = NetplayMutated("hold_counts_own_stall") || stale ? now : std::min(now, g_link.heard_all_at);

    return std::max(0LL, (long long) std::chrono::duration_cast<std::chrono::milliseconds>(known - since).count());
}
// coop-silencehold (netfail R6, 12-08): every outage or blip stood the players still playing 750 ms, the one time (kHoldAfterMs) that two rules
// shared: the TALKING hold (a copy heard, its pad for this tick not come: a slow or lossy link, where all 16 false holds of the measure at 250 and
// 150 ms fired) and the SILENCE hold (nothing of the copy heard at all: an outage, never false there even at 150 ms). The silence rule has its own
// time now, each link's own: kSilenceTimes x the longest gap between two datagrams heard from that copy in the last 5-10 s (two blocks of 5 s),
// kSilenceFloorMs at least, kHoldAfterMs at most; a link that pauses earns a longer one. One rule for the host's hold of a joiner (pair and star,
// players 2-6) and a joiner's apart from a silent host. A link's first kSilenceLearnMs keep kHoldAfterMs (no gaps known yet), and the time is never
// under the link's round trip with room (below): a good link holds after 150 ms, a 250 ms one after 750 as before.
// A joiner's stale-word bound follows the host's time for it (Packet::silence_ms, HostHasHeard): a silence the host holds it for is one the joiner
// sees too, in the host's word of its pads not growing, shorter by no more than the link's own unevenness (SilenceAllowMs).
// DC_NETPLAY_MUTATE=silence_hold_750 (twin): kHoldAfterMs for both rules, as before; =silence_gaps_unlearned (twin): the floor whatever the gaps.
constexpr int kSilenceLearnMs = 3000, kSilenceBlockMs = 5000, kStaleFloorMs = 60, kGapUnheardMs = 20;

// What a silence seen on one copy may be shorter by than the same one seen on the other: the link's longest ordinary gap, with room
// (350 at most: kHoldAfterMs less kHaveStaleMs, the allowance at the top as before).
static int SilenceAllowMs(PeerIx px) {
    return std::clamp(std::max(LinkPeer(px).gap_now_ms, LinkPeer(px).gap_before_ms) + 30, 50, 350);
}

void SilenceGapReset(PeerIx px) {
    Peer &p = LinkPeer(px);

    p.gap_now_ms = p.gap_before_ms = p.silence_said_ms = 0;
    p.gap_block_at = p.gap_since = {};
}

void SilenceGapNote(PeerIx px, std::chrono::steady_clock::time_point now) {
    Peer &p = LinkPeer(px);

    if (!g_link.up || p.word_at == std::chrono::steady_clock::time_point{}) {
        p.gap_block_at = p.gap_since = now; // (the link's first word: gaps count from here)
        p.gap_now_ms = p.gap_before_ms = p.silence_said_ms = 0;
        return;
    }
    const bool turned = now - p.gap_block_at > std::chrono::milliseconds(kSilenceBlockMs);

    if (turned) {
        p.gap_before_ms = p.gap_now_ms;
        p.gap_now_ms = 0;
        p.gap_block_at = now;
    }
    // (The log names each link's time once it is learned and, at a block's turn, whenever it has moved 20 ms: a playtest's log shows a link's
    // time without a hold, and the rows read it.)
    if ((turned || p.silence_said_ms == 0) && now - p.gap_since >= std::chrono::milliseconds(kSilenceLearnMs) && p.rtt_avg_ms >= 0.0) {
        const int time = SilenceHoldMs(px);

        if (time - p.silence_said_ms >= 20 || p.silence_said_ms - time >= 20) {
            p.silence_said_ms = time;
            std::fprintf(stderr, "netplay: silence: that copy's silence time is now %d ms (its link's longest gap %d ms, round trip %.0f ms)\n", time,
                         std::max(p.gap_now_ms, p.gap_before_ms), p.rtt_avg_ms);
        }
    }
    // (As far as this copy listened, as HeardQuietMs: its own stall, the socket unread, is no gap of the other copy's.)
    const auto heard_to = std::min(now, std::max(p.word_at, g_link.heard_all_at) + std::chrono::milliseconds(kGapUnheardMs));
    const int  gap = (int) std::clamp<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(heard_to - p.word_at).count(), 0, 60000);

    p.gap_now_ms = std::max(p.gap_now_ms, gap);
}

int SilenceHoldMs(PeerIx px) {
    const Peer &p = LinkPeer(px);
    const auto  now = std::chrono::steady_clock::now();

    if (NetplayMutated("silence_hold_750") || p.gap_since == std::chrono::steady_clock::time_point{} || p.rtt_avg_ms < 0.0 ||
        now - p.gap_since < std::chrono::milliseconds(kSilenceLearnMs)) {
        return kHoldAfterMs;
    }
    const int worst = NetplayMutated("silence_gaps_unlearned") ? 0 : std::max(p.gap_now_ms, p.gap_before_ms);
    // (The stale-word bound that follows this time, HostHasHeard, must stay over the link's round trip: a joiner stopped by it makes the host wait,
    // the host's word then stands still a round trip later and stops the joiner again. The first cut, 150 ms on every link: a 250 ms link stood
    // 0.2 s every half second, 75 waits in 25 s against 17. So a slow link keeps kHoldAfterMs, as before; DC_NETPLAY_MUTATE=silence_under_trip (twin).)
    const int trip = NetplayMutated("silence_under_trip") ? 0 : (int) p.rtt_avg_ms + kStaleFloorMs + SilenceAllowMs(px);

    return std::clamp(std::max(kSilenceTimes * worst, trip), kSilenceFloorMs, kHoldAfterMs);
}

// A silence's hold or apart began: the time it waited and what set it (a playtest's log: a false one names its link's gaps).
void SilenceSay(PeerIx px) {
    const Peer &p = LinkPeer(px);

    std::fprintf(stderr, "netplay: silence: that copy's silence time is %d ms (its link's longest gap %d ms, round trip %.0f ms)\n", SilenceHoldMs(px),
                 std::max(p.gap_now_ms, p.gap_before_ms), p.rtt_avg_ms);
}

bool StarWaitStep(std::int64_t tick, LinkCheck *checks) {
    if (!g_link.player.host() || !StarHostWaits()) {
        return false;
    }
    const auto         now = std::chrono::steady_clock::now();
    const std::uint8_t copies = CopiesAt(tick);

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if ((copies & CopyBit(p)) == 0 || k < 0) {
            continue;
        }
        // (4f: a joiner's slack: at rest by agreement; coop-dropfreeze: a held one's check-in is HoldsTick's)
        if (PadSlot(p, tick).frame == tick || tick < g_link.live_from[p.slot()] || HostHolds(p, tick)) {
            checks[p.slot()] = LinkCheck{};
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

        if (LinkPeer(px).peer_left) {
            StarDrop(px, p, tick, LinkPeer(px).peer_left_done ? "it left at the end of its run" : "it left");
            return true;
        }
        const auto      word = std::max(LinkPeer(px).peer_busy_at, LinkPeer(px).word_at);
        const long long quiet = HeardQuietMs(word, now);

        // coop-dropfreeze: quiet for kHoldAfterMs, it is held (the host and every other joiner play on; its check-in goes on in
        // HoldsTick): its pad of this tick is the hold's, so the wait looks again. DC_NETPLAY_MUTATE=star_hold_off (twin): as before.
        if (quiet > SilenceHoldMs(px) && !NetplayMutated("star_hold_off") && HoldAllowed(px, p, tick)) { // (coop-silencehold: its link's own silence time)
            HoldBegin(p, tick, quiet, checks[p.slot()]);
            checks[p.slot()] = LinkCheck{};
            return true;
        }
        // coop-joingiveup (Jep 12-03): a joiner at its first own tick that has not started since its join, or is far behind still: nobody waits for it,
        // its Busy there is its join's, not a load's. Held, it plays the ticks it lacks once it starts. The host stood 15 s for it (kBusyHoldMs), and
        // player 2, whose own wait for it ends at 10 s, left the group. DC_NETPLAY_MUTATE=joiner_busy_wait (twin).
        const bool  starting = tick > 0 && tick == g_link.live_from[p.slot()] && !NetplayMutated("joiner_busy_wait") && JoinNotLevel(p, tick);

        if (const long long waited = HeardQuietMs(g_wait_began, now); starting && waited > kJoinerHoldMs && !NetplayMutated("star_hold_off") && HoldAllowed(px, p, tick)) {
            HoldBegin(p, tick, quiet, checks[p.slot()], -1, waited);
            checks[p.slot()] = LinkCheck{};
            return true;
        }
        // coop-talkhold: or heard with no pad for this tick through kHoldAfterMs of the wait, not loading (twin talking_wait)
        if (const long long waited = HeardQuietMs(g_wait_began, now); // (coop-r3-holdrace: the wait as far as this copy listened)
            waited > kHoldAfterMs && !PeerLoading(px) && !NetplayMutated("talking_wait") && !NetplayMutated("star_hold_off") && HoldAllowed(px, p, tick)) {
            HoldBegin(p, tick, quiet, checks[p.slot()], -1, waited);
            checks[p.slot()] = LinkCheck{};
            return true;
        }
        // coop-dropfreeze2: or saying Busy through a wait past the longest real load (kBusyHoldMs)
        if (const long long waited = HeardQuietMs(g_wait_began, now);
            waited > BusyHoldMs() && !NetplayMutated("busy_wait_long") && !NetplayMutated("star_hold_off") && HoldAllowed(px, p, tick)) {
            HoldBegin(p, tick, quiet, checks[p.slot()], waited);
            checks[p.slot()] = LinkCheck{};
            return true;
        }
        if (LinkedCheckIn(px, checks[p.slot()], tick, quiet, kCheckInAfterMs)) {
            StarDrop(px, p, tick, "it answered none of the check-in's probes");
            return true;
        }
    }
    return false;
}

int HostlessPlayerCount(std::uint8_t set) {
    int n = 0;

    for (const coop::PlayerNum p : coop::Players()) {
        n += (set & CopyBit(p)) != 0 ? 1 : 0;
    }
    return n;
}

// coop-six wave 4 (the host-less group, H4): a member out of it, the host's word (kHostlessOutMagic): it leaves the group on this copy; two
// or more left, their leader names the set without it from the tick it plays (the others take its word, relayed); this copy alone, its link
// ends (it plays on apart, as a pair's copy whose other stopped answering).
std::int64_t g_hostless_out_at[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // (an orderly leave heard ahead of its tick: applied after it)
COOP_LOCAL(g_hostless_out_at, "this copy's link: the host's seat holds and their trips (lockstep machinery)");

// The host-less group's lowest player of members (its leader, the lockstep's source), 0 none.
int HostlessLowest(std::uint8_t members) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((members & CopyBit(p)) != 0) {
            return p.n(); // (0 none: an int for the wire's group word)
        }
    }
    return 0;
}

// coop-zonegroups: the group without player 1 that player is in, as this copy knows it (a joiner knows its own alone), 0 none.
std::uint8_t HostlessGroupOf(coop::MaybePlayer player) {
    if (player.none() || (g_link.hostless & CopyBit(player)) == 0) {
        return 0;
    }
    return g_link.player.host() ? (std::uint8_t) (g_link.hostless & (g_link.zone_group[player.get().slot()] | CopyBit(player))) : g_link.hostless;
}

// Whether player is its group's lowest, its leader.
bool HostlessLeads(coop::MaybePlayer player) {
    return player.joiner() && HostlessGroupOf(player) != 0 && (HostlessGroupOf(player) & (CopyBit(player) - 1)) == 0;
}

// The lowest joiner of members.
coop::MaybePlayer LowestOf(std::uint8_t members) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((members & CopyBit(p)) != 0) {
            return p;
        }
    }
    return {};
}

// The lowest player that plays in a group without player 1 (coop-zonegroups: one on its way into the group of two others led nobody, and was told
// player 1's place as their leader); none playing yet: the lowest of those meeting.
coop::MaybePlayer HostlessFirst() {
    const std::uint8_t playing = (std::uint8_t) (g_link.hostless & ~NetplayMeeting());

    return LowestOf(playing != 0 ? playing : g_link.hostless);
}

// coop-groupleave: the host: who plays in a group he relays, one still on its way into a group not (NetplayMeeting): it stands nowhere for that group.
// DC_NETPLAY_MUTATE=joiner_leads_group (twin): it too, as before: player 2 out of the house again, its join to players 3 and 4 still held, was
// their leader by its number, so the group had "arrived" where player 1 stood, and both were taken out of the house they played in.
std::uint8_t NetplayGroupsPlaying() {
    return (std::uint8_t) (NetplayZoneGroups() & ~(NetplayMutated("joiner_leads_group") ? 0 : NetplayMeeting()));
}

// The host: the group his pair layer talks with (NetplayPairLead), else the first one's.
std::uint8_t HostlessPairGroup() {
    const bool         plays = g_link.pair_lead.has() && ((NetplayGroupsPlaying() & CopyBit(g_link.pair_lead)) != 0 || NetplayGroupsPlaying() == 0);
    const std::uint8_t group = plays ? HostlessGroupOf(g_link.pair_lead) : 0;

    return group != 0 ? group : HostlessGroupOf(HostlessFirst());
}

std::uint8_t NetplayZoneGroups() {
    return g_link.player.host() ? g_link.hostless : 0;
}

std::uint8_t NetplayZoneGroupOf(coop::PlayerNum player) {
    return g_link.player.host() ? HostlessGroupOf(player) : 0;
}

// The host: these players are one group of their own from here, beside any other he relays.
void HostlessGroupAdd(std::uint8_t group) {
    g_link.hostless |= group;
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((group & CopyBit(p)) != 0) {
            g_link.zone_group[p.slot()] = group;
        }
    }
}

// Player p out of the host-less group on this copy (its membership, the group table); false when this copy is left alone (its link ends).
bool HostlessMemberOut(const CatchRef &cx, PeerIx px, coop::PlayerNum p, const char *whose) {
    std::uint8_t made[coop::kMaxPlayers];

    g_link.hostless &= (std::uint8_t) ~CopyBit(p);
    GroupsMake(g_link.hostless, made);
    made[0] = 1;
    GroupsSet(made, "a member out of the host-less group");
    std::fprintf(stderr, "netplay: star: player %d is out of the host-less group, %s: the group %02x [link tick %lld]\n", p.n(), whose,
                 (unsigned) g_link.hostless, (long long) g_link.tick);
    if (HostlessPlayerCount(g_link.hostless) < 2) {
        char why[96];

        std::snprintf(why, sizeof why, "player %d is gone: the host-less group is this copy alone", p.n());
        CloseGroupOver(cx, px, why); // coop-pt4-p2drop: the host, this link's peer, is not gone: every player apart
        return false;
    }
    return true;
}

// (tests, DC_NETPLAY_TEST_OUT_WORD_HELD=1) This copy hears the host's word that a member is gone only once its link tick has reached the tick
// the word names, the last moment it can: it can play no tick from there without it. Beside a copy that hears it as it comes, this is one
// leave heard at two ticks (coop-v050-leavesum).
static std::int64_t g_test_held_at = -1;
COOP_LOCAL(g_test_held_at, "tests: the host's word this copy holds back, its out tick (-1: none)");
static coop::MaybePlayer g_test_held_player;
COOP_LOCAL(g_test_held_player, "tests: and its player");

bool TestOutWordHeld(coop::MaybePlayer player, std::int64_t at) {
    static const bool held = TestEnvOn("DC_NETPLAY_TEST_OUT_WORD_HELD");

    if (!held || g_link.tick > at) {
        return false;
    }
    g_test_held_at = at;
    g_test_held_player = player;
    return true;
}

// coop-v050-leavesum: a member gone whose out tick this copy has not reached yet, by player: the tick (-1: none). The host's word comes to
// each copy when it comes, so the schedule takes it only here, at its tick, once that tick's checksum is taken (CopiesCommit, the pad wait):
// no sum ever reads a change one copy has heard of and another not. It was made as the word came, due from its tick, and the checksum
// counts every change due (CopySetSum): two copies parted till both had the word (OUT OF SYNC, one copy sent to catch up).
// DC_NETPLAY_MUTATE=drop_word_at_once (twin): as the word comes, as before.
static std::int64_t g_hostless_drop_at[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // role: by_number
COOP_LOCAL(g_hostless_drop_at, "this copy's link: the host's words about a member gone that wait for their tick (lockstep machinery)");

static void HostlessDropMake(coop::PlayerNum p, std::int64_t at) {
    if (RosterAt(at).has(p)) { // (the out command may have come first)
        MembersChange((std::uint8_t) (CopiesAt(at) & ~CopyBit(p)), at);
    }
}

void HostlessDropsForget() {
    std::fill(std::begin(g_hostless_drop_at), std::end(g_hostless_drop_at), (std::int64_t) -1);
}

void HostlessDropsDue(const CatchRef &cx, PeerIx px, std::int64_t tick) {
    if (g_test_held_at >= 0 && tick >= g_test_held_at) {
        const std::int64_t at = g_test_held_at;

        g_test_held_at = -1;
        std::fprintf(stderr, "netplay: test: the held word of a member gone from tick %lld heard now [link tick %lld]\n", (long long) at, (long long) g_link.tick);
        HostlessOutHeard(cx, px, g_test_held_player, at, true);
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (const std::int64_t at = g_hostless_drop_at[p.slot()]; at >= 0 && tick >= at) {
            g_hostless_drop_at[p.slot()] = -1;
            HostlessDropMake(p, at);
        }
    }
}

void HostlessOutHeard(const CatchRef &cx, PeerIx px, coop::MaybePlayer said, std::int64_t at, bool drop) {
    // coop-groupquit: one this copy still serves into the group (its leader's): that join is over, as at its own leave. It was kept till 30 s with no word
    // from it, and nobody else could join the group. (In the group already, its J past: out as any member, below.) DC_NETPLAY_MUTATE=join_off_unheard (twin): as before.
    if (const int k = said.joiner() ? PeerOfPlayer(said.get()) : -1; !g_link.player.host() && k > 0 && !RosterHostless().has(said) && (g_sjs[k].on || g_sjs[k].want) &&
                                                                         !NetplayMutated("join_off_unheard")) {
        std::fprintf(stderr, "netplay: star: player %d's join is over, player 1's word [link tick %lld]\n", said.get().slot() + 1, (long long) g_link.tick);
        g_sjs[k].want = false;
        g_link.peers[k].peer_gave_up = true; // (StarJoinServeOne ends it; not peer_left: it may not have quit, its character stays its own)
        return;
    }
    if (g_link.player.host() || !said.joiner() || (g_link.hostless & CopyBit(said.get())) == 0 || (g_link.hostless & CopyBit(g_link.player.get())) == 0) {
        return;
    }
    const coop::PlayerNum p = said.get();
    bool                  named = false; // (S10: the host found it gone: the source's command names it on every member)
    // (R1 step 3: a member gone, the host's word stamped with its out tick: past the last frame of it the host relayed, so no member has
    // played that tick (each waits for its pad, which never comes); every member takes it out from there, the same set on each. It was the
    // leader's word from the tick it heard, relayed to the rest as they came.)
    if (drop && at >= 0 && (CopiesAt(at) & CopyBit(p)) != 0) {
        // coop-a3-close (the p2drop rule on every member, Jep 12-02): the host found that member gone (its check-in, not a split): this member
        // names it as the host does (HostlessWatch): its notice and its opening ended. Once: past this the copies hold it out from at. A member
        // said nothing: its player vanished from its group with no word. DC_NETPLAY_MUTATE=member_drop_unsaid (twin): nothing, as before.
        // coop-v04-steps (slice 1, S10): said by the group's leave, not here: the source's command below carries that the player is gone
        // (kOutGone), and every member names it and ends its opening on that command's tick (MembersCommandApply's leave: LeaveGoneNotice,
        // LeaveGoneOpener, with its forget). It was said here, as the word came: each member on the tick it happened to be at.
        named = !NetplayMutated("member_drop_unsaid");
        std::fprintf(stderr, "netplay: star: player %d is out of the host-less group's lockstep from tick %lld, the host's stamped word: the copies %02x [link tick %lld]\n",
                     p.n(), (long long) at, (unsigned) (CopiesAt(at) & ~CopyBit(p)), (long long) g_link.tick);
        if (NetplayMutated("drop_word_at_once")) {
            HostlessDropMake(p, at);
        } else {
            g_hostless_drop_at[p.slot()] = at;
        }
        at = -1;
    }
    // (an orderly leave (its split's tick, at): this copy plays to that tick first, where its own split takes the leaver out as the leaver's
    // did; the word is applied only after it, if the leaver is still in the group then (a quit, no split). DC_NETPLAY_MUTATE=hostless_out_at_once
    // (twin): at once, as before: a copy behind ended its group before its own split's tick)
    if (at >= 0 && g_link.tick <= at) {
        g_hostless_out_at[p.slot()] = at;
        std::fprintf(stderr, "netplay: star: player %d leaves the host-less group at tick %lld, the host's word: taken out after it [link tick %lld]\n", p.n(),
                     (long long) at, (long long) g_link.tick);
        return;
    }
    // R1 (Jep 11-26, step 3's open item): a quit with no split of its own is the group's change on one tick: the group's source once the
    // leaver is out (its lowest player left) stamps kCmdMembers taking it out, which every member applies on that command's tick, the
    // group's membership with it (MembersCommandApply, HostlessMemberOut). It was taken at the tick each member heard the host's word.
    // DC_NETPLAY_MUTATE=hostless_out_by_arrival (twin): each member at its own tick of hearing, as before.
    if (!NetplayMutated("hostless_out_by_arrival") && g_link.player != p) { // (the leaver's own copy, out of the lockstep: at once, below)
        const int stamper = HostlessLowest((std::uint8_t) (g_link.hostless & ~CopyBit(p)));

        if (g_link.player == coop::PlayerFromWire(stamper) && !MembersOutQueued(p)) {
            MembersCommandQueue(MembersOutCommand(p, false, named));
            std::fprintf(stderr, "netplay: star: player %d is out of the host-less group, the host's word: this copy (its source now) stamps it on its "
                                 "next frame [link tick %lld]\n", p.n(), (long long) g_link.tick);
        }
        return;
    }
    if (!HostlessMemberOut(cx, px, p, "the host's word")) {
        return;
    }
    if ((CopiesAt(g_link.tick) & CopyBit(p)) != 0) { // (a quit with no split of its own: out on every member, from the tick it is applied after)
        MembersChange((std::uint8_t) (CopiesAt(g_link.tick) & g_link.hostless), g_link.tick);
        std::fprintf(stderr, "netplay: star: this copy (player %d) plays on without player %d from tick %lld: the copies %02x\n",
                     g_link.player.n(), p.n(), (long long) g_link.tick, (unsigned) CopiesAt(g_link.tick));
    }
}

// coop-six wave 4 (the host-less group, H4): the host relaying its members' group watches each as it does a joiner of its own lockstep: one
// whose copy left, or that answered none of the check-in's probes, is out of the group; the rest hear it (kHostlessOutMagic). Under two
// left, the group is over: this copy's link ends (every player apart, as before the group). DC_NETPLAY_MUTATE=hostless_watch_off (twin).
static bool HostlessHeldSpoke(PeerIx px, coop::PlayerNum player); // coop-pt33dun (below, beside the holds)

// The host's word that player p is out of the host-less group (drop: its copy gone; at: the tick it is out at, -1 none), and the word to player q.
static Busy HostlessOutWord(coop::PlayerNum p, bool drop, std::int64_t at) {
    return Busy{kHostlessOutMagic, 1u, g_link.session, (std::uint32_t) p.n() | (drop ? 8u : 0u) | (std::uint32_t) (at + 1) << 4};
}

static void HostlessOutSay(coop::PlayerNum q, const Busy &out) {
    if (const int k = PeerOfPlayer(q); k >= 0) {
        CtlSend(PeerIx::Of(k), &out, sizeof out); // (coop-v04-answered: answered, not said 5 times)
    }
}

// The host: player p's join to first's group is over on his copy: its leader hears so (HostlessOutHeard), and can take in another.
void HostlessJoinOff(coop::PlayerNum p, coop::PlayerNum first) {
    HostlessOutSay(first, HostlessOutWord(p, false, -1));
}

// Whether no group he relays is left with player p out of it (HostlessWatch's end: his link closes then).
static bool HostlessOverWithout(coop::PlayerNum p) {
    for (const coop::PlayerNum q : coop::Joiners()) {
        if (q != p && RosterHostless().has(q) && (HostlessPlayerCount((std::uint8_t) (HostlessGroupOf(q) & ~CopyBit(p))) >= 2 || ComingTo(q))) {
            return false;
        }
    }
    return true;
}

void HostlessWatch(PeerIx px) {
    COOP_LOCAL_FN(own) static LinkCheck checks[coop::kMaxPlayers]; // (by player: peers trade places)
    const auto       now = std::chrono::steady_clock::now();

    if (NetplayMutated("hostless_watch_off")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if ((g_link.hostless & CopyBit(p)) == 0 || k < 0) {
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);
        const char  *why = nullptr;
        std::int64_t at = -1; // (an orderly leave's own tick, its split's: the rest take it out there, as their own split does)
        bool         gone = false; // coop-pt4-p2drop: its copy found gone (the check-in), not apart
        // coop-hostlessquit (Jep 12-08, the steps audit's S10): its copy said it leaves the game (its Leave, no split of its own: not apart).
        // The members of its group named it (the stamped word), player 1 and the players beside him were told nothing: he named only a
        // copy his check-in found gone. Now a leaver is named as a drop is. DC_NETPLAY_MUTATE=group_quit_unsaid (twin): not named, as before.
        bool         left = false;

        if (LinkPeer(px).peer_left) {
            why = "its copy left";
            left = LinkPeer(px).peer_apart_at < 0 && !NetplayMutated("group_quit_unsaid");
            at = NetplayMutated("hostless_out_at_once") ? -1 : LinkPeer(px).peer_apart_at;
        } else if (HostlessHeldSpoke(px, p)) {
            why = "held as the host left, it speaks again but cannot play the group's ticks";
        } else {
            const auto      word = std::max(LinkPeer(px).peer_busy_at, LinkPeer(px).word_at);
            const long long quiet = HeardQuietMs(word, now);

            if (LinkedCheckIn(px, checks[p.slot()], g_link.tick, quiet, kCheckInAfterMs)) {
                why = "it answered none of the check-in's probes";
                gone = true;
            }
        }
        if (why == nullptr) {
            continue;
        }
        // coop-pt4-p2drop: a member found gone is named here, by its own number, as a star joiner's drop is (StarDrop): its notice, its
        // opening ended, its seat free for its player to take back. A split's leaver, or a held member heard again, is apart: nobody's gone.
        // (Before, only the group's end named anyone, and named the host's peer 0, player 2, whoever it was: CloseGroupOver.)
        // coop-v04-steps (slice 1, S10, the host's side): with nobody else in the host's own lockstep it is one leave on this copy alone, as a
        // player gone from its link is (LeaveAlone: the opening's end, the forget, the seat, the notice and its split pane). With another
        // player in his lockstep it is his lockstep's own leave: he, its source, stamps the out command that says the player is gone
        // (kOutGone), and every copy of his lockstep runs the leave's steps on that command's tick (MembersCommandApply: the opening's end,
        // the forget, the notice and its split pane), as a drop beside him is. The player is in none of its copies' set, so the set stays.
        // It was said here on his copy alone, off any tick, with no forget, and the players beside him were told nothing.
        // DC_NETPLAY_MUTATE=group_drop_host_said (twin): said here on his copy alone, as before.
        // coop-hostlessquit (main, S10): a member whose copy said it leaves the game (its Leave, no split of its own) is named as a drop is.
        // Alone in his lockstep, his link's own close names it (NetplayPeerGoneApart: its leave alone, a quit's), if the last group ends with it; with
        // company the out command says it left (kOutLeft). (Both here and at the close, player 1 named it twice: its merge, job
        // 00639323350992435707-44872.) coop-groupquit: with two or more still in a group no close comes, so it is named here: one of three playing in a group,
        // or one still joining two, quit and player 1 was not told, its seat and character taken for good. DC_NETPLAY_MUTATE=group_quit_by_close (twin).
        if ((gone || left) && !NetplayMutated("group_over_as_drop")) {
            if (RosterAt(g_link.tick).count() <= 1 && !gone && (((NetplayMeeting() & CopyBit(p)) == 0 && HostlessOverWithout(p)) || NetplayMutated("group_quit_by_close"))) {
                // (a leaver: named once, by its link's close)
            } else if (RosterAt(g_link.tick).count() <= 1) { // (his lockstep: himself alone)
                const CatchRef root = RootCatch(); // (kept across LeaveAlone)
                AloneLeave     a;

                a.cx = &root;
                a.px = px;
                a.why = a.release_how = why;
                a.opener = a.forget = a.seat = true;
                LeaveAlone(a, left, CopyBit(p), "HostlessWatch"); // (left: its character free too, as at a quit beside him)
            } else {
                if (NetplayMutated("group_drop_host_said")) {
                    SetPlayerNotice(p.n(), PeerName(px, LinkPeer(px).peer_hello) + " has left", kRowLeftGame);
                    coop::PresentPlayerGone(p.n(), why);
                } else if (!MembersOutQueued(p)) {
                    MembersCommandQueue(MembersOutCommand(p, false, true, left));
                    std::fprintf(stderr, "netplay: star: player %d, gone from the host-less group, leaves this copy's own lockstep's game by its command on its "
                                         "next frame [link tick %lld]\n", p.slot() + 1, (long long) g_link.tick);
                }
                coop::lobby::SeatFreed(p.n(), true, why); // (his own table, as a drop beside him: StarDrop's)
            }
        }
        checks[p.slot()] = LinkCheck{};
        const std::uint8_t group = HostlessGroupOf(p); // (coop-zonegroups: the rest of its own group hear it)

        g_link.hostless &= (std::uint8_t) ~CopyBit(p);
        if (left) { // (coop-groupleave: it left the game: its next Hello is a new join, not one coming back from apart)
            g_link.star_left &= (std::uint8_t) ~CopyBit(p);
        }
        CoopWorldsGroupLeft(p);
        // coop-sixregroup: a member whose own split took it out is a player apart from the host, as one out of the host's own lockstep is
        // (NetplayGoApart, star_left_forgotten): unmarked, the host's next link stopped its presence to it and it never came back
        if (!gone && (!LinkPeer(px).peer_left || LinkPeer(px).peer_apart_at >= 0) && !NetplayMutated("star_left_forgotten")) {
            g_link.star_left |= CopyBit(p);
        }
        std::fprintf(stderr, "netplay: star: player %d is out of the host-less group (%s): the group %02x [link tick %lld]\n", p.n(), why,
                     (unsigned) g_link.hostless, (long long) g_link.tick);
        // (R1 step 3: a member gone with no orderly leave: out past the last frame of it relayed, stamped, every member alike)
        const bool drop = at < 0;

        if (drop) {
            at = g_relayed_newest[p.slot()] + 1;
        }
        const Busy out = HostlessOutWord(p, drop, at);

        for (const coop::PlayerNum q : coop::Joiners()) {
            if ((g_link.hostless & group & CopyBit(q)) != 0) {
                HostlessOutSay(q, out);
            }
        }
    }
    // (coop-zonegroups: each group by itself: one player left of one is alone, the others play on, and so does the host's own lockstep)
    const bool had = g_link.hostless != 0;

    for (const coop::PlayerNum q : coop::Joiners()) {
        if (const std::uint8_t of = (std::uint8_t) (HostlessGroupOf(q) & g_link.hostless); (of & CopyBit(q)) != 0 && HostlessPlayerCount(of) < 2 && !ComingTo(q)) {
            g_link.star_left |= NetplayMutated("star_left_forgotten") ? 0 : of; // (the one left of it: apart too)
            g_link.hostless &= (std::uint8_t) ~of;
            CoopWorldsGroupLeft(q);
        }
    }
    if (g_link.hostless == 0 && (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost)) == 0) {
        CloseGroupOver(RootCatch(), px, "the host-less group is over: every player apart"); // coop-pt4-p2drop (not peer 0's drop)
    } else if (had && g_link.hostless == 0) {
        std::fprintf(stderr, "netplay: star: the last group without player 1 is over: his own lockstep plays on [link tick %lld]\n", (long long) g_link.tick);
    }
}

// coop-missedstop: a player alone elsewhere whose game stops, or who quits there. His check-ins went by who shares something with him: his own lockstep
// (StarWaitStep), a group without him (HostlessWatch), or, his link down, the last player he was linked with (QuietWatchTick). A player apart and alone was in
// none: in the game for good, the seat taken, nobody told. Each tick on player 1's copy, every such player: its quit heard (NetplayQuitElsewhere), or its copy
// silent, by the one check-in every other wait runs, its probes the worlds' own (its link with him is closed). Gone, it leaves as a member of a group
// without him does (HostlessWatch): with company in his lockstep by the out command, on one tick on every copy of it; alone, on his copy.
// DC_NETPLAY_MUTATE=apart_unwatched (twin): not looked at, as before.
static std::uint8_t g_quit_elsewhere[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_quit_elsewhere, "this copy's link: the host: a player apart said it leaves the game (1 its Quit Game, 2 its game closed), not yet taken out");

// The players this copy took out of the game, by whichever wait found them (every such way ends in LeaveAlone or in an out command that says gone), till they
// play in a lockstep or a group again. Their peer can keep its name, and star_left their bit (a link closed, a group's member gone): ApartWatch would find them
// gone a second time, and say so. DC_NETPLAY_MUTATE=gone_found_again (twin): not kept.
static std::uint8_t g_counted_out = 0;
COOP_LOCAL(g_counted_out, "this copy's link: the players it took out of the game (bit player - 1), till they are linked again");

static std::chrono::steady_clock::time_point g_counted_at[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_counted_at, "this copy's link: when it counted each of those out (wall clock)");

void CountedOut(std::uint8_t players) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((players & ~g_counted_out & CopyBit(p)) != 0) {
            g_counted_at[p.slot()] = std::chrono::steady_clock::now();
        }
    }
    g_counted_out |= NetplayMutated("gone_found_again") ? 0 : players;
}

bool NetplayCountedOut(coop::PlayerNum player) {
    return g_link.player.host() && (g_counted_out & CopyBit(player)) != 0;
}

// coop-gonetold: what player 1's list last said of each player, on a copy he is not on. In his lockstep his commands say it, on one tick on every copy
// (MembersGone), and there this is only kept, not used.
enum class ListTold : std::uint8_t { None, In, Gone, Back }; // (Back: in the game again since it said gone, elsewhere: no command here said so)
static ListTold g_list_told[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_list_told, "this copy's link: what player 1's list last said of each player");

void NetplayListTold(coop::MaybePlayer player, bool in) {
    if (!player.joiner() || g_link.player.host() || player == coop::OwnPlayer()) {
        return;
    }
    const coop::PlayerNum p = player.get();
    ListTold             &told = g_list_told[p.slot()];
    const ListTold        was = told;
    const bool            beside = NetplayCopyPlays(coop::kHost), marked = (MembersGone() & CopyBit(p)) != 0; // (marked: gone by a command, till they link)

    if (in) {
        told = !NetplayCopyPlays(p) && (beside ? marked : was == ListTold::Gone || was == ListTold::Back) ? ListTold::Back : ListTold::In;
        return;
    }
    const bool named = marked && (beside || was != ListTold::Back); // (by a command: elsewhere, not one from before they were back)

    // (where a command is still to name them, player 1's lockstep or their own group, it does; this copy out of it before that tick is told here. That group's set
    // stays as it was on a copy whose own split ended its link, till its next one: there it says nothing)
    if (!named && (beside || NetplayCopyPlays(p) || (g_link.up && RosterHostless().has(p)))) {
        return;
    }
    told = ListTold::Gone;
    if (named || was == ListTold::None || was == ListTold::Gone) { // (once; and not to one who came after they went)
        return;
    }
    std::fprintf(stderr, "netplay: player %d is gone from the game, player 1's list says [link tick %lld]\n", p.slot() + 1, (long long) g_link.tick);
    coop::TransitionLeave(coop::LeaveWhy::Elsewhere, coop::Side::Alone, CopyBit(p), "NetplayListTold");
}

static void ListGoneNotice(const coop::Transition &t) {
    if (t.why != (std::uint8_t) coop::LeaveWhy::Elsewhere) {
        return;
    }
    coop::StepDid();
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            SetPlayerNotice(p.slot() + 1, NetplayShownName(p) + " has left", kRowLeftGame); // (the notice's row, by number)
        }
    }
}
COOP_STEP(Leave, Notice, ListGoneNotice);

// (local, for what this player is shown: the lockstep's own rules read NetplayPlayerInGame, alike on every copy of it. One who came back and plays apart is
// marked gone in the lockstep they left till they link with it: player 1's copy knows by the place it heard, the others by his list)
bool NetplayPlayerListed(coop::MaybePlayer player) {
    if (!player.joiner() || player == coop::OwnPlayer() || NetplayCopyPlays(player)) {
        return NetplayPlayerInGame(player);
    }
    const coop::PlayerNum p = player.get();
    const bool            marked = (MembersGone() & CopyBit(p)) != 0;

    if (g_link.player.host()) {
        return !NetplayCountedOut(p) && (marked ? CoopWorldsPlaceSince(p, g_counted_at[p.slot()]) : NetplayPlayerInGame(p));
    }
    const ListTold told = g_list_told[p.slot()];

    // (In adds nobody: his list can hold a place from an earlier session)
    return told == ListTold::Back || ((told != ListTold::Gone || NetplayCopyPlays(coop::kHost)) && NetplayPlayerInGame(p));
}

bool NetplayQuitElsewhere(PeerIx px, bool quit_game) {
    const coop::MaybePlayer player = LinkPeer(px).player;

    if (!g_link.player.host() || !g_link.up || !player.joiner() || (g_link.star_left & CopyBit(player.get())) == 0 ||
        RosterHostless().has(player) || RosterNowOrNext().has(player.get()) || NetplayMutated("apart_unwatched")) {
        return false;
    }
    g_quit_elsewhere[player.get().slot()] = quit_game ? 1 : 2;
    return true;
}

// coop-missedstop, the other half: a friend whose game stopped while they were alone elsewhere, and who comes straight back. Their new game is heard at the same
// peer, so the old one is never found gone, and StarJoinWant turns down every join of one marked apart who is not back in his place: they waited at their title
// for good, not a word said. So: which copy of the game (its stamp, coop-newcopy) each player last played with here, and the stamps of those before it. A Hello
// with a stamp of neither is a game started since, and the old one is over; a late packet of an old one has a stamp already known.
// DC_NETPLAY_MUTATE=new_game_waits (twin): not asked, as before.
static std::uint32_t g_copy_played[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_copy_played, "this copy's link: the host: the copy of the game each player last played with (its stamp)");
static std::vector<std::uint32_t> g_copies_past;
COOP_LOCAL(g_copies_past, "this copy's link: the host: the stamps of the copies whose game is over");

static bool g_was_in[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_was_in, "this copy's link: the host: each player played in a lockstep or a group at the last look (CopyPlays)");

// Player p's copy as it comes into a lockstep or a group (in), and its first known one; never as it only speaks: a new one speaks before it plays.
static void CopyPlays(int k, coop::PlayerNum p, bool in) {
    const std::uint32_t copy = k >= 0 && g_link.peers[k].copy_of == p ? g_link.peers[k].copy : 0;
    std::uint32_t      &played = g_copy_played[p.slot()];

    if (copy != 0 && copy != played && ((in && !g_was_in[p.slot()]) || played == 0)) {
        if (played != 0) {
            g_copies_past.push_back(played);
        }
        played = copy;
    }
    g_was_in[p.slot()] = in && (g_was_in[p.slot()] || copy != 0);
}

// Whether the last Hello at peer k is of a new game of player p, in the seat that is still theirs. (Another person's is not: the lobby answers them.)
static bool StartedAnew(int k, coop::PlayerNum p) {
    const NetplayHello &hello = g_link.peers[k].peer_hello; // (its own stamp: the peer's is noted later when this Hello is the first from a new address)
    const std::uint32_t played = g_copy_played[p.slot()];
    const int           seat = p.slot() + 1; // (the lobby's numbers)

    return played != 0 && (int) hello.player == p.slot() + 1 && hello.copy != 0 && hello.copy != played &&
           std::find(g_copies_past.begin(), g_copies_past.end(), hello.copy) == g_copies_past.end() &&
           (!coop::lobby::SeatHeld(seat) || coop::lobby::SeatHas(seat, coop::lobby::Friend{hello.player_id, {}})) && !NetplayMutated("new_game_waits");
}

// Taken out by a command not yet played (bit player - 1): they keep their mark as apart till it is, so a join of their new game begins after it. Begun
// before, the state it takes would be from before they left, and the leave in its replay is its own player's, which it does not step.
static std::uint8_t g_out_on_its_way = 0;
COOP_LOCAL(g_out_on_its_way, "this copy's link: the host: the players apart whose out command is not yet played (bit player - 1)");
static std::int64_t g_out_played_by[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_out_played_by, "this copy's link: the host: the link tick by which each such command is played");

// (coop-gonetold: of those, whose new game is known already: ApartGone's anew)
static std::uint8_t g_out_anew = 0;
COOP_LOCAL(g_out_anew, "this copy's link: the host: the players whose out command is of their old game, the new one heard (bit player - 1)");

// Whether player p's leave, played now, is their old game's, their new one known here: its places are taken at once, not 5 s after the leave (JustLeft).
// DC_NETPLAY_MUTATE=anew_as_left (twin): as any leave, as before: their place was unknown, and a meeting of theirs was called off as it came.
bool LeavesAnew(coop::PlayerNum p) {
    return (g_out_anew & CopyBit(p)) != 0 && !NetplayMutated("anew_as_left");
}

// (The command goes on a frame of this copy's, its input delay ahead: the queue gives it up in the very tick it was given, so the tick is noted there too.)
static void OutGoes(coop::PlayerNum p) {
    g_out_on_its_way |= CopyBit(p);
    g_out_played_by[p.slot()] = g_link.tick + g_link.delay + 2;
}

static void OutOnItsWay(coop::PlayerNum p) {
    if ((g_out_on_its_way & CopyBit(p)) == 0) {
        return;
    }
    if (g_link.up && MembersOutQueued(p)) {
        OutGoes(p);
        return;
    }
    if (!g_link.up || g_link.tick > g_out_played_by[p.slot()]) {
        g_out_on_its_way &= (std::uint8_t) ~CopyBit(p);
        g_out_anew &= (std::uint8_t) ~CopyBit(p);
        g_link.star_left &= (std::uint8_t) ~CopyBit(p);
    }
}

// Whether the player at peer px, still marked as apart, asks from a new game whose old one is not yet out: no load for it till then (JoinLoadHostAnswers).
bool ApartGoing(PeerIx px) {
    const coop::MaybePlayer player = LinkPeer(px).player;

    return g_link.up && g_link.player.host() && player.joiner() && (g_link.star_left & CopyBit(player.get())) != 0 && !NetplayMutated("apart_unwatched") &&
           ((g_out_on_its_way & CopyBit(player.get())) != 0 || StartedAnew(px.k(), player.get()));
}

// Player p, apart and alone at peer k, is out of the game (quit: g_quit_elsewhere's; anew: their new game is at that peer, and has their seat).
static void ApartGone(int k, coop::PlayerNum p, const char *why, int quit, bool anew) {
    const PeerIx px = PeerIx::Of(k);
    const bool   keep = quit != 1; // (a Quit Game's seat is free outright, else kept for its player to take back: NetplayPeerGoneApart's rule)

    std::fprintf(stderr, "netplay: star: player %d, alone elsewhere, is gone from the game (%s) [link tick %lld]\n", p.slot() + 1, why, (long long) g_link.tick);
    if (g_link.up && RosterAt(g_link.tick).count() > 1) {
        MembersCommandQueue(MembersOutCommand(p, false, true, quit != 0));
        OutGoes(p);
        g_out_anew |= anew ? CopyBit(p) : 0;
        if (!anew) {
            coop::lobby::SeatFreed(p.slot() + 1, keep, why); // (the lobby's numbers)
        }
    } else {
        const CatchRef root = RootCatch(); // (kept across LeaveAlone)
        AloneLeave     a;

        a.cx = &root;
        a.px = px;
        a.why = a.release_how = why;
        a.opener = a.forget = true;
        a.seat = !anew;
        a.seat_keep = keep;
        LeaveAlone(a, quit != 0, CopyBit(p), "ApartWatch");
        MembersGoneTake((std::uint8_t) (MembersGone() | CopyBit(p)));
        g_link.star_left &= (std::uint8_t) ~CopyBit(p);
    }
    if (k == 0) { // (the link's own peer goes to one who plays on it, as at a drop beside him: StarDrop)
        const Roster on = RosterAt(g_link.tick).count() > 1 ? RosterAt(g_link.tick) : RosterHostless();

        for (int to = 1; to < kNetSocketPeers; to++) {
            if (g_link.peers[to].player.has() && on.has(g_link.peers[to].player)) {
                PeersTradePlaces(0, to);
                std::fprintf(stderr, "netplay: star: player %d's copy takes peer 0, the link's own\n", g_link.peers[0].player.get().slot() + 1);
                k = to;
                break;
            }
        }
    }
    if (k > 0 && !anew) {
        NetSocketForgetPeer(k, quit != 0);
        g_link.peers[k] = Peer{};
        g_sjs[k].want = false; // (a join it asked for goes with it)
    }
}

void CountedOutForget() {
    g_counted_out = g_out_on_its_way = g_out_anew = 0;
    std::fill(std::begin(g_copy_played), std::end(g_copy_played), 0u);
    std::fill(std::begin(g_was_in), std::end(g_was_in), false);
    std::fill(std::begin(g_list_told), std::end(g_list_told), ListTold::None);
    std::fill(std::begin(g_counted_at), std::end(g_counted_at), std::chrono::steady_clock::time_point{});
    g_copies_past.clear();
}

void ApartWatch() {
    COOP_LOCAL_FN(own) static LinkCheck checks[coop::kMaxPlayers]; // (by player: peers trade places)
    const auto       now = std::chrono::steady_clock::now();

    if (!g_link.player.host() || NetplayMutated("apart_unwatched")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int   k = PeerOfPlayer(p);
        LinkCheck  &check = checks[p.slot()];

        const bool  in = RosterHostless().has(p) || (g_link.up && RosterNowOrNext().has(p));

        CopyPlays(k, p, in);
        // (back: coop-gonetold: or loaded in and playing apart, their place heard. Till they linked they were gone in player 1's list, and not asked after here)
        if (in || ((g_counted_out & ~g_out_on_its_way & CopyBit(p)) != 0 && CoopWorldsPlaceSince(p, g_counted_at[p.slot()]))) {
            if (!in) {
                std::fprintf(stderr, "netplay: star: player %d, gone from the game, is heard in a place again: back in it [link tick %lld]\n", p.slot() + 1, (long long) g_link.tick);
            }
            g_counted_out &= (std::uint8_t) ~CopyBit(p);
        }
        OutOnItsWay(p);
        // (his link down, everybody is apart: the last player linked with is QuietWatchTick's, and a quit comes by NetplayPeerQuitApart)
        const bool  apart = k >= 0 && ((g_counted_out | g_out_on_its_way) & CopyBit(p)) == 0 &&
                           (g_link.up ? (g_link.star_left & CopyBit(p)) != 0 : k > 0 && CoopWorldsApart() && (NetplayApartFromHost() & CopyBit(p)) != 0);

        // (not one of a group he relays, nor one on its way into a lockstep: its join's own waits ask after it)
        if (!apart || RosterHostless().has(p) || (g_link.up && RosterNowOrNext().has(p)) || (NetplayMeeting() & CopyBit(p)) != 0 || ComingTo(p) ||
            g_sjs[k].on || (k == 0 && RootCatch().c.active) || (g_joinload.sending && g_joinload.to_peer == k)) {
            check = LinkCheck{};
            if (!apart) {
                g_quit_elsewhere[p.slot()] = 0;
            }
            continue;
        }
        if (const int quit = std::exchange(g_quit_elsewhere[p.slot()], (std::uint8_t) 0); quit != 0) {
            check = LinkCheck{};
            ApartGone(k, p, quit == 1 ? "quit their game" : "closed their game", quit, false);
            continue;
        }
        if (g_link.up && StartedAnew(k, p)) {
            check = LinkCheck{};
            ApartGone(k, p, "their game was started anew", 0, true);
            continue;
        }
        const Peer &peer = g_link.peers[k];
        const auto  heard = std::max(peer.any_at, peer.peer_busy_at); // (anything at all from its copy: a word of its place, its keepalive's in a load)

        if (heard == std::chrono::steady_clock::time_point{}) {
            continue;
        }
        const int asked = check.rounds * kCheckProbes + check.probes;

        if (LinkedCheckIn(PeerIx::Of(k), check, g_link.tick, HeardQuietMs(heard, now), kCheckInAfterMs, false)) {
            check = LinkCheck{};
            ApartGone(k, p, "it answered none of the check-in's probes", 0, false);
        } else if (check.rounds * kCheckProbes + check.probes > asked) {
            CoopWorldsProbe(p);
        }
    }
}

// coop-zonegroups: the host: a group of one is apart again (its copy's link ends, it plays on).
void HostlessOneEnd(coop::PlayerNum player) {
    HostlessOutSay(player, HostlessOutWord(player, false, -1));
    g_link.sums_from[player.slot()] = INT64_MAX;
    g_link.star_left |= CopyBit(player);
    g_link.hostless &= (std::uint8_t) ~CopyBit(player);
}

// onepath S7d, coop-pairstar3: the host ends the host-less group he relays, his own link kept: each of its players hears it is out (its copy's link
// ends, it plays on apart) and comes back as any player apart from the host does (star_left).
void HostlessGroupEnd() {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((g_link.hostless & CopyBit(p)) != 0) {
            HostlessOutSay(p, HostlessOutWord(p, false, -1));
            g_link.sums_from[p.slot()] = INT64_MAX; // (as H6: its sums are its own lockstep's till its J)
        }
    }
    std::fprintf(stderr, "netplay: star: the host-less group (%02x) ends: player 1 takes another player back: its players are apart from his lockstep "
                         "[link tick %lld]\n", (unsigned) g_link.hostless, (long long) g_link.tick);
    g_link.star_left |= g_link.hostless;
    g_link.hostless = 0;
}

// coop-falsedrop (test hook DC_NETPLAY_TEST_FREEZE=synced:MS): on the tick of the link's first compare after a state file's load,
// this copy freezes whole for MS: its game thread sleeps and its keepalive says nothing (g_test_frozen_until_ms), as a starved
// or paging PC's process does (the landing's copy B). Logged before and after.
// coop-dropfreeze2: DC_NETPLAY_TEST_FREEZE=busy:MS: the game thread alone stops MS (its keepalive goes on saying Busy), as a hung
// game or a load would; =command:MS: frozen whole MS on the tick this copy's first own command (a local menu's) was put on a frame,
// before that frame goes out (the command's frame lies past the hold's tick).
std::int64_t g_test_command_placed_tick = -1;
COOP_LOCAL(g_test_command_placed_tick, "a test's hook or line (this copy's)");

// coop-dropfreeze (the cross-PC test of 11-22: a joiner's copy killed on another PC stood the host's game 16 s, and ~37 s with no
// return, since the PC there sends no word that its port is closed; on one PC, with that word, still 11.5 s of probes): the host's
// wait on a silent copy is a hold, never a stop (Jep's rule: the host never waits for a joiner). Quiet for kHoldAfterMs (under a
// second's hitch; a lockstep wait that long is no network jitter's) in the wait for its tick, that player is held from that tick (the
// hold's from): its pads at rest and no command of its, on the host and, relayed by the host, on every other joiner of a star, so its
// body stands and every other copy plays on; the check-in (LinkedCheckIn) goes on beside the host's play and decides, as before,
// whether it is gone (Jep's rule: never gone from silence alone). The link and its session stay; nothing is said to the players.
// Each player is held by itself ([kMaxPlayers]); the others play on. The host keeps the lockstep's played pads of every copy, tick by
// tick (kHoldBackTicks before any hold, all of it while one is on). A held copy that comes back (alive all along: frozen, starved,
// its network cut) hears its hold and plays the held ticks as the host played them, every copy's pads from the host's record (its
// own at rest from the hold's from), unpaced and undrawn (NetplayCatchingUp), saying how far it is (LinkHoldReport); once it is
// within kHoldCloseTicks of the host's tick, the host names the tick from which its pads count again (the release: past its newest
// pad and the input delay), and it is in the lockstep from there. Neither copy reloads. A copy that cannot play the hold (it played
// past the hold's from, or is behind the record) gives its link up (Close) as before. A held player found gone leaves the lockstep
// as before (a star's StarDrop, a two-player link's Close). DC_NETPLAY_MUTATE=wait_on_silence (twin): the host waits as before.
constexpr int kHoldBackTicks = kRing - 32; // (coop-joingiveup: and a joiner held at its first own tick, JoinRoom past its J, plays them all)
constexpr int kHoldCloseTicks = 30;
constexpr int kHoldLeadTicks = 10;
constexpr int kHoldPacketsPerPass = 8;

#pragma pack(push, 1)

struct LinkHoldReport {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t tick;    // the tick this copy plays next
    std::uint32_t have_to; // the hold's record held whole up to (kNone: none)
    std::uint32_t newest;  // its own newest pad's frame
};
#pragma pack(pop)

// The host's side of one player's hold.
struct SeatHold {
    bool                                  on = false;
    std::int64_t                          from = -1, release = -1, held_to = -1, base = -1;
    LinkCheck                             check; // the check-in, carried from the wait it began in
    std::chrono::steady_clock::time_point began{}, sent_at{};
    std::int64_t                          peer_tick = -1, peer_have = -1, peer_newest = -1;
    bool                                  heard = false; // a word of the held copy's since the hold began
    bool                                  dropping = false; // found gone in a star: at rest till it leaves the set (its release)
    bool                                  released_said = false;
    bool                                  busy = false; // held as Busy past a real load (coop-dropfreeze2), not as silent
    std::chrono::steady_clock::time_point said_at{};
    long long                             packets = 0;
    bool                                  hostless = false;  // coop-pt33dun: held on in the host-less group it stayed in (HostlessHoldRelay)
    std::int64_t                          rest_sent = -1;    // (and the newest frame of its rest sent there)
};
static SeatHold                g_holds[coop::kMaxPlayers]; // by player - 1 (the host's)
COOP_LOCAL(g_holds, "this copy's link: the host's seat holds and their trips (lockstep machinery)");
// coop-heldcmds: the host, each player's last hold's release: its packets sent before it (its freeze, its replay of the hold) are no trip
static std::int64_t            g_hold_trips_from[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_hold_trips_from, "this copy's link: the host's seat holds and their trips (lockstep machinery)");

// coop-heldcmds (test_netdrop's held-command test, a HANG on main since coop-inputdelay2-reland): the input delay follows the trips of
// a copy's tick packets (Packet::send_tick, SlackTake), and a held copy's are no trips: it was frozen (its last packets read on the
// host's ticks hundreds later, clamped to 100) and then replays the hold on its own ticks, far behind the host's. Its delay grew a tick
// a tick through the replay (2 to 30) while it read no pads (HeldSkipsInput), so its first read at the release filled 31 frames at
// once, and a tick packet carries only the newest kResend (8): the host never had its release tick's pads and both copies waited the
// full kWaitMs, then dropped. As a catch-up's (SlackCatchupGuard): no trip of a held player's packets from its hold's start to its
// release, on the host (HoldFilter blanks their send tick before they are relayed or read) and on the held copy itself (it says none
// and takes none while it plays the hold). DC_NETPLAY_MUTATE=slack_through_holds (twin): measured through a hold, as before.
bool HeldNoTrips() {
    return g_held.in && !NetplayMutated("slack_through_holds");
}

// (coop-silentrejoin: till it is in the lockstep again, its join from the host's state too: out of star_left as its join began, the host
// flat out beside the others back first, its replay never gained on him: "not gaining", a fresh state set, and again)
bool ApartSilentOut() {
    if (!g_link.up) {
        g_apart_silent = 0;
    }
    const Roster roster = RosterAt(g_link.tick);

    for (const coop::PlayerNum p : coop::Joiners()) { // (out: star_left, then its join; back: in the copies)
        if ((g_link.star_left & CopyBit(p)) == 0 && roster.has(p)) {
            g_apart_silent &= (std::uint8_t) ~CopyBit(p);
        }
    }
    return g_apart_silent != 0;
}

bool HoldsAny() {
    for (const SeatHold &h : g_holds) {
        if (h.on) {
            return true;
        }
    }
    return false;
}

// (a hold of the host's own lockstep: its record is kept whole for the held copy's replay; a host-less group's hold has none to play)
static bool HoldsInLockstep() {
    for (const SeatHold &h : g_holds) {
        if (h.on && !h.hostless) {
            return true;
        }
    }
    return false;
}

// coop-pt33dun (Jep's 3+3 playtest 12-01: her PC's three copies gone, players 5 and 6 held by the host, then he took the town menu to the
// dungeon alone: players 2, 3, 5 and 6 played on as a host-less group, and players 2 and 3 froze for good, waiting for tick 1544's pads of
// 5 and 6. The host's hold ended at the split ("it left the lockstep another way"), so nobody gave the group their rest.) A held player
// that stays in the group the host leaves stays held: the host is that group's hub (it relays every member's pads), so it relays the
// held player's rest to the group's other members, up to the newest frame any of them sent, and its check-in goes on in HostlessWatch,
// which takes it out of the group, stamped past the last rest frame, once it is gone (or once it speaks again: it froze in the host's
// lockstep, whose ticks it cannot play now; its copy gives its link up as a dropped one does). DC_NETPLAY_MUTATE=hostless_hold_dropped
// (twin): the hold ends at the split, as before. False: no such hold (it ends).
Entry HoldEntryOf(const InputPadState &pad, const NetCommand &command, std::int64_t tick); // (below)

// coop-v04-relay (design part 6): the rest goes from the socket reader (HostlessRestBy, as each member's tick packet is relayed), not from
// this copy's ticks: player 1's own load or hang no longer stands the group. Here the hold's decision alone (the plan's HoldView::rest).
std::atomic<std::int64_t> g_rest_sent[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // (each held player's newest rest frame sent; the reader's)
COOP_LOCAL(g_rest_sent, "this copy's link: the host's seat holds and their trips (lockstep machinery)");

static bool HostlessHoldRelay(coop::PlayerNum player, SeatHold &h) {
    if ((g_link.hostless & CopyBit(player)) == 0 || h.dropping || NetplayMutated("hostless_hold_dropped")) {
        return false;
    }
    if (!h.hostless) {
        h.hostless = true;
        g_rest_sent[player.slot()] = -1;
        std::fprintf(stderr, "netplay: star: player %d (held from tick %lld) stays held in the host-less group this copy left: its rest relayed to "
                             "the group [link tick %lld]\n", player.n(), (long long) h.from, (long long) g_link.tick);
    }
    g_relayed_newest[player.slot()] = std::max(g_relayed_newest[player.slot()], g_rest_sent[player.slot()].load()); // (HostlessWatch's out stamp: past its rest)
    return true;
}

// The socket reader's (RelayBy, the relay plan's views): each held player left in the host-less group, its rest to the group's other members
// up to the newest frame any of them sent (newest_of), every frame a member may still need: past the last sent, or back the input delay and a
// packet from its newest (one lost is a wait, so each member packet relayed sends the last window again).
void netplay_internal::HostlessRestBy(const HoldView (&views)[coop::kMaxPlayers], std::uint8_t hostless, int delay, std::uint32_t session,
                                      const int (&peer_of)[coop::kMaxPlayers], const std::int64_t (&newest_of)[coop::kMaxPlayers]) {
    for (const coop::PlayerNum player : coop::Joiners()) {
        const HoldView &v = views[player.slot()];
        std::int64_t    newest = -1;

        if (!v.rest) {
            continue;
        }
        for (const coop::PlayerNum q : coop::Joiners()) {
            if (q != player && (hostless & CopyBit(q)) != 0) {
                newest = std::max(newest, newest_of[q.slot()]);
            }
        }
        if (newest < 0) {
            continue;
        }
        std::int64_t       sent = g_rest_sent[player.slot()].load();
        const std::int64_t low = std::max<std::int64_t>(v.from, sent >= 0 ? std::min(sent + 1, newest - delay - kResend) : newest - kHoldBackTicks);

        for (std::int64_t top = newest; top >= low; top -= kResend) {
            Packet out{};

            out.magic = kMagic;
            out.player = (std::uint32_t) player.n();
            out.session = session;
            out.checksum_frame = kNone;
            out.resync_tick = kNone;
            out.echo_ms = kNone;
            out.send_tick = kNone; // (the host's, no trip: HoldRelayRest's)
            for (std::int8_t &trip : out.trip) {
                trip = (std::int8_t) kSlackNone;
            }
            for (int i = 0; i < kResend; i++) {
                const std::int64_t frame = top - i;

                out.entries[i].frame = kNone;
                if (frame >= low) {
                    out.entries[i] = HoldEntryOf(Neutral(), NetCommand{}, frame);
                }
            }
            for (const coop::PlayerNum q : coop::Joiners()) {
                const int k = peer_of[q.slot()];

                if (q != player && k >= 0 && (hostless & CopyBit(q)) != 0) {
                    NetSocketSendTo(k, &out, sizeof out);
                }
            }
        }
        while (sent < newest && !g_rest_sent[player.slot()].compare_exchange_weak(sent, newest)) {
        }
    }
}

// coop-pt33dun: a host-less group's held player heard again (HostlessWatch: out of the group)
static bool HostlessHeldSpoke(PeerIx px, coop::PlayerNum player) {
    const SeatHold &h = g_holds[player.slot()];

    return h.on && h.hostless && std::max(LinkPeer(px).peer_busy_at, LinkPeer(px).word_at) > h.began;
}

void HoldReset() {
    g_apart_silent = 0; // (coop-hostsilent's test pacing)
    for (SeatHold &h : g_holds) {
        h = SeatHold{};
    }
    for (std::int64_t &from : g_hold_trips_from) {
        from = -1; // coop-heldcmds
    }
    g_played.clear();
    const std::int64_t done = g_held.done_from;

    // coop-leaverrest: with the last hold this copy played through too: its tick is of the link's count that ends. Kept into the next link, whose
    // ticks count from 0 again, a copy that had stood once took the host's word of a new hold for that one's late packets, till the count was past
    // the old tick: it never played the hold and stood for good. DC_NETPLAY_MUTATE=hold_done_kept (twin): kept, as before.
    g_held = LinkHeld{};
    if (NetplayMutated("hold_done_kept")) {
        g_held.done_from = done;
    }
}

// The host: whether player's pad at tick is the hold's (at rest), not its own.
bool HostHolds(coop::MaybePlayer player, std::int64_t tick) {
    if (!g_link.player.host() || !player.joiner()) {
        return false;
    }
    const SeatHold &h = g_holds[player.get().slot()];

    return h.on && tick >= h.from && (h.release < 0 || tick < h.release);
}

// coop-holdwake (12-04, the whole list: a copy frozen 3 or 8 s, and one that lost the host's packets for 8 s, dropped the link as they came back): the
// host tells a held copy of its hold only once it speaks again, and that copy has the host's pads of the hold's first ticks already. It played 1 to 4
// of them with its own pads before the word came and could not play the hold. Only the rings' luck hid it: at 128 ticks a long freeze's later pads took
// the slots of the first ones.
// One rule now: the host holds a player from the first tick whose pad it lacks, and only after kHoldAfterMs without it. So each of the host's tick
// packets says up to which frame it has that player's pads (Packet::have; kNone while it is held), and a copy that has not heard that number grow for
// kHaveStaleMs plays no tick past it till the host has a pad read since: a hold's word comes instead, or the pad's. A load, this copy's or the host's,
// is no such gap (its keepalive speaks). DC_NETPLAY_MUTATE=hold_word_unasked (twin): it plays on at once, as before.
// 12-04 (the final list: player 1 back to players 2 and 3, his join's piece late): the host as an arriver in its own catch-up (its pads not live
// yet) plays no tick of the lockstep and holds nobody, so it says nothing of the others' pads: no word is due from it till its pads are live.
// The others stood 0.9 to 9.6 s for it. DC_NETPLAY_MUTATE=host_word_while_host_joins (twin): due then too, as before.
constexpr int kHaveStaleMs = 400; // (kHoldAfterMs less the way there and back)
// coop-silencehold: the bound follows the host's silence time for this copy (Packet::silence_ms, each of its tick packets): that time less the way
// there and back (SilenceAllowMs), kStaleFloorMs at least, kHaveStaleMs at most (its value while the host's time is kHoldAfterMs, as before).
static std::atomic<int> g_have_stale_ms{kHaveStaleMs};
COOP_LOCAL(g_have_stale_ms, "this copy's link: the host's seat holds and their trips (lockstep machinery)");
static std::atomic<std::int64_t> g_beat_ms{0};  // the keepalive thread last ran
static std::atomic<std::int64_t> g_stood_ms{0}; // it ran again after a stand: the whole copy had stopped
COOP_LOCAL(g_beat_ms, "this copy's threads and locks");
COOP_LOCAL(g_stood_ms, "this copy's threads and locks");

struct HostHas {
    std::uint32_t session = 0;
    std::int64_t  tick = -1, pass_ms = 0; // this copy's last look in a wait
    std::int64_t  have = -1, grew_ms = 0; // the host's word, and when it last grew
    std::int64_t  need = -1;              // after a gap: the frame it must reach
};
static HostHas g_host_has;
COOP_LOCAL(g_host_has, "this copy's link: the host's seat holds and their trips (lockstep machinery)");

// The host: the newest frame up to which it has every pad of player's, from its tick on (kNone: that player is held).
std::uint32_t HostHave(coop::MaybePlayer player) {
    if (!g_link.player.host() || !player.joiner()) {
        return kNone;
    }
    const SeatHold &h = g_holds[player.get().slot()];

    if (h.on && (h.release < 0 || g_link.tick < h.release)) {
        return kNone;
    }
    const std::int64_t from = std::max<std::int64_t>({0, g_link.tick, g_link.live_from[player.get().slot()]});
    std::int64_t       frame = from;

    while (frame < from + kRing && PadSlot(player.get(), frame).frame == frame) {
        frame++;
    }
    return frame > 0 ? (std::uint32_t) (frame - 1) : kNone;
}

// The keepalive thread, each time round.
void HoldBeat() {
    const std::int64_t now = NowMs();

    if (now < g_test_frozen_until_ms.load()) {
        return; // (a test's whole freeze)
    }
    const std::int64_t before = g_beat_ms.exchange(now);

    if (before != 0 && now - before > g_have_stale_ms.load()) {
        g_stood_ms = now;
    }
}

// A gap in the host's word: a load's forgiven, else the host must have a pad this copy has yet to read.
static void HostHasGap(PeerIx px, std::int64_t now) {
    HostHas &has = g_host_has;

    if (now - has.grew_ms <= g_have_stale_ms.load() || has.need >= 0) {
        return;
    }
    const bool away = now - has.pass_ms > g_have_stale_ms.load();
    const bool stood = away && (now - g_beat_ms > g_have_stale_ms.load() || g_stood_ms >= has.pass_ms);

    if (!stood && (away || PeerLoading(px))) {
        has.grew_ms = now;
        return;
    }
    has.need = g_link.newest + 1;
    std::fprintf(stderr, "netplay: the host's word of this copy's pads (up to %lld) is %lld ms old: no tick past them till it has frame %lld [link tick %lld]\n",
                 (long long) has.have, (long long) (now - has.grew_ms), (long long) has.need, (long long) g_link.tick);
}

// The host's tick packet came: it has this copy's pads up to have.
void HostHasHeard(const CatchRef &cx, PeerIx px, std::uint32_t have, std::uint16_t silence_ms) {
    HostHas &has = g_host_has;

    g_have_stale_ms = silence_ms == 0 ? kHaveStaleMs : std::clamp((int) silence_ms - SilenceAllowMs(px), kStaleFloorMs, kHaveStaleMs);

    if (has.session != g_link.session || g_held.in || cx.c.active) {
        return;
    }
    const std::int64_t now = NowMs();

    HostHasGap(px, now);
    if (have == kNone || (std::int64_t) have <= has.have) {
        return;
    }
    has.have = have;
    has.grew_ms = now;
    if (has.have >= has.need) {
        has.need = -1;
    }
}

// Whether this copy is behind for a reason it knows: after a gap, or not at its first own tick yet. Pads from far ahead are then the others' playing on.
bool HostHasBehind() {
    return !g_link.player.host() && (g_host_has.need >= 0 || g_link.tick < g_link.live_from[g_link.player.get().slot()]);
}

// A joiner in the host's lockstep, each pass of its wait for tick: whether it must hear from the host before it plays it.
bool HoldWordDue(PeerIx px, std::int64_t tick) {
    HostHas           &has = g_host_has;
    const std::int64_t now = NowMs();

    if (has.session != g_link.session || (tick != has.tick && tick != has.tick + 1) || g_link.player.host() ||
        (CopiesAt(tick) & CopyBit(coop::kHost)) == 0 || tick < g_link.live_from[g_link.player.get().slot()] || LinkPeer(px).peer_left ||
        (tick < g_link.live_from[coop::kHost.slot()] && !NetplayMutated("host_word_while_host_joins")) ||
        NetplayMutated("hold_word_unasked")) {
        has = HostHas{g_link.session, tick, now, -1, now, -1};
        return false;
    }
    HostHasGap(px, now);
    has.tick = tick;
    has.pass_ms = now;
    return has.need >= 0 && has.have < tick;
}
namespace netplay_internal {

// The host: a held player's own pads for its held ticks are not the lockstep's (they came late, or never); left out before they
// fill its ring or go on to the other joiners.
// (declared with PadsHave, in the file's unnamed namespace)
// coop-relaythread: what HoldFilter reads of each player's hold, as the relay plan carries it to the socket reader (one rule, both threads).
void HoldViewsNow(HoldView (&views)[coop::kMaxPlayers]) {
    for (int i = 0; i < coop::kMaxPlayers; i++) {
        views[i] = HoldView{};
    }
    if (!g_link.player.host()) {
        return; // (HostHolds: the host's alone)
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const SeatHold &h = g_holds[p.slot()];

        views[p.slot()] = HoldView{h.on, h.from, h.release, g_hold_trips_from[p.slot()]};
        // (coop-v04-relay: a hold the host-less group keeps, its rest the reader's: HostlessHoldRelay decided it)
        views[p.slot()].rest = h.on && h.hostless && !h.dropping && (g_link.hostless & CopyBit(p)) != 0 && !NetplayMutated("hostless_hold_dropped");
    }
}

void HoldFilterBy(const HoldView (&views)[coop::kMaxPlayers], Packet &packet) {
    const int player = (int) packet.player;

    if (player < 2 || player > coop::kMaxPlayers) {
        return;
    }
    const HoldView &h = views[player - 1];

    for (Entry &entry : packet.entries) {
        if (entry.frame != kNone && h.on && (std::int64_t) entry.frame >= h.from && (h.release < 0 || (std::int64_t) entry.frame < h.release)) {
            entry.frame = kNone;
        }
    }
    // coop-heldcmds: its packets of its hold (sent while frozen or replaying it) are no trip (HeldNoTrips' notes)
    if (packet.send_tick != kNone && !NetplayMutated("slack_through_holds") && (h.on || (std::int64_t) packet.send_tick < h.trips_from)) {
        packet.send_tick = kNone;
    }
}

void HoldFilter(Packet &packet) {
    HoldView views[coop::kMaxPlayers];

    HoldViewsNow(views);
    HoldFilterBy(views, packet);
}
} // namespace netplay_internal

Entry HoldEntryOf(const InputPadState &pad, const NetCommand &command, std::int64_t tick) {
    Entry entry{};

    entry.frame = (std::uint32_t) tick;
    entry.buttons = pad.buttons;
    entry.lx = pad.left_x;
    entry.ly = pad.left_y;
    entry.rx = pad.right_x;
    entry.ry = pad.right_y;
    entry.steer = pad.steer;
    entry.command = command;
    return entry;
}

InputPadState HoldPadOf(const Entry &entry) {
    InputPadState pad = Neutral();

    pad.buttons = entry.buttons;
    pad.left_x = entry.lx;
    pad.left_y = entry.ly;
    pad.right_x = entry.rx;
    pad.right_y = entry.ry;
    pad.steer = entry.steer;
    return pad;
}

// The host, as each lockstep tick is played: its pads and commands kept (NetplayTick, after the tick's pads are taken).
void HoldRecordPlayed(std::int64_t tick, std::uint8_t copies, const NetCommand *commands) {
    if (!g_link.player.host() || NetplayMutated("wait_on_silence")) {
        return;
    }
    PlayedTick played;

    played.tick = tick;
    played.mask = copies;
    for (const coop::PlayerNum p : coop::Players()) {
        if ((copies & CopyBit(p)) != 0) {
            played.pads[p.slot()] = HoldEntryOf(g_link.synced[p.slot()], commands[p.slot()], tick);
        }
    }
    if (!g_played.empty() && g_played.back().tick + 1 != tick) {
        g_played.clear(); // (a new link's ticks, or a resync's: only a run of ticks is a record)
    }
    g_played.push_back(played);
    while (!HoldsInLockstep() && g_played.size() > (std::size_t) kHoldBackTicks) {
        g_played.pop_front();
    }
}

// The host, in the wait for tick: whether player's silence there may become a hold (the lockstep's plain tick of a copy that has
// spoken in this link; not a link's first tick, a catch-up, a resync on its way, a split being played to, a test seat's link).
bool HoldAllowed(PeerIx px, coop::PlayerNum player, std::int64_t tick) {
    return g_link.player.host() && player.joiner() && !g_holds[player.slot()].on && LinkPeer(px).link_heard &&
           tick != g_link.first_delay && !RootCatch().c.active && g_link.resync_tick < 0 && !g_link.load_hold && !LinkPeer(px).peer_left && !PlaysOnToSplit(px) &&
           !SeatsOn() && !g_played.empty() && g_played.back().tick + 1 == tick && !NetplayMutated("wait_on_silence");
}

// The host begins player's hold at tick (px: its peer).
void HoldBegin(coop::PlayerNum player, std::int64_t tick, long long quiet, const LinkCheck &check, long long busy_ms, long long talking_ms, long long own_paused_ms) {
    SeatHold &h = g_holds[player.slot()];

    h = SeatHold{};
    h.on = true;
    h.from = tick;
    h.base = std::max<std::int64_t>(g_played.front().tick, tick - kHoldBackTicks);
    h.check = check;
    h.began = std::chrono::steady_clock::now();
    h.busy = busy_ms >= 0;
    if (talking_ms >= 0) {
        std::fprintf(stderr, "netplay: player %d has talked (its last word %lld ms ago) but sent no pad for tick %lld in %lld ms of the wait, its game not loading: "
                             "this copy plays on, player %d held from tick %lld (its pads at rest, its body stands; this copy's own pauses %lld ms)\n",
                     player.n(), quiet, (long long) tick, talking_ms, player.n(), (long long) tick, own_paused_ms);
        return;
    }
    if (h.busy) {
        std::fprintf(stderr, "netplay: player %d has said Busy (its game not ticking) for %lld ms of the wait for its tick %lld, past the longest real load: "
                             "this copy plays on, player %d held from tick %lld (its pads at rest, its body stands)\n",
                     player.n(), busy_ms, (long long) tick, player.n(), (long long) tick);
        return;
    }
    std::fprintf(stderr, "netplay: player %d not heard for %lld ms in the wait for its tick %lld: this copy plays on, player %d held from tick %lld "
                         "(its pads at rest, its body stands) while the check-in goes on\n",
                 player.n(), quiet, (long long) tick, player.n(), (long long) tick);
    if (const int k = PeerOfPlayer(player); k >= 0) { // (coop-silencehold: its link's time; coop-v04: the held player's own peer)
        SilenceSay(PeerIx::Of(k));
    }
}

// R1 step 3: a dropped player at rest from tick (held already, from its hold's tick), till its out command's tick names the release
static void HoldDropBegin(coop::PlayerNum player, std::int64_t tick) {
    SeatHold &h = g_holds[player.slot()];

    if (!h.on) {
        h = SeatHold{};
        h.on = true;
        h.from = tick;
        h.base = std::max<std::int64_t>(g_played.empty() ? tick : g_played.front().tick, tick - kHoldBackTicks);
        h.began = std::chrono::steady_clock::now();
    }
    h.dropping = true;
    h.release = -1;
}
namespace netplay_internal {

// R1 step 3: the drop's command went on frame release - 1: at rest till then, out of the set from there on every copy.
// DC_NETPLAY_MUTATE=members_drop_release_early (twin): the rest ends a tick early, a tick the others still play it in.
void HoldDropPlaced(coop::PlayerNum player, std::int64_t release) {
    if (player.host()) {
        return;
    }
    SeatHold &h = g_holds[player.slot()];

    if (h.on && h.dropping && h.release < 0) {
        h.release = NetplayMutated("members_drop_release_early") ? release - 1 : release;
        std::fprintf(stderr, "netplay: star: player %d at rest to tick %lld, out of the lockstep from tick %lld by the host's command [link tick %lld]\n", player.n(),
                     (long long) h.release - 1, (long long) release, (long long) g_link.tick);
    }
}
} // namespace netplay_internal

// The host: player's held pads at rest, to every other joiner of a star (its relayed ring), up to this copy's newest frame.
static void HoldRelayRest(coop::PlayerNum player, std::int64_t tick) {
    if (!StarCopies()) {
        return;
    }
    const SeatHold    &h = g_holds[player.slot()];
    const std::int64_t newest = std::max<std::int64_t>(tick, g_link.newest);

    // (every frame a joiner may still need: from its tick, up to the input delay behind this copy's, to this copy's newest)
    for (std::int64_t top = newest; top >= std::max<std::int64_t>(h.from, tick - g_link.delay - 2); top -= kResend) {
        Packet out{};

        out.magic = kMagic;
        out.player = (std::uint32_t) player.n();
        out.session = g_link.session;
        out.checksum_frame = kNone;
        out.resync_tick = kNone;
        out.echo_ms = kNone;
        // coop-joinhold (test_replaysums' talk through a join, 2 of 3 HANG: a star joiner held from its first own tick, its rest relayed to
        // player 2): this packet is the host's, not the held copy's, and said no tick of its: its send_tick 0 (and trips 0) read on player
        // 2's copy as player 3's packets sent at tick 0, trip 100 ticks; player 2 told player 3 so, whose input delay grew a tick a tick to
        // 30 while it played the hold; at the release its first read filled 30 frames at once, a tick packet carries the newest 8, and the
        // host never had its pads for the release tick: the host and player 2 waited there, player 3 a tick on. No trip and no word on
        // trips here. DC_NETPLAY_MUTATE=hold_rest_tick_zero (twin): tick 0 and trips 0, as before.
        if (!NetplayMutated("hold_rest_tick_zero")) {
            out.send_tick = kNone;
            for (std::int8_t &trip : out.trip) {
                trip = (std::int8_t) kSlackNone;
            }
        }
        for (int i = 0; i < kResend; i++) {
            const std::int64_t frame = top - i;

            out.entries[i].frame = kNone;
            if (frame >= h.from && frame >= 0 && (h.release < 0 || frame < h.release)) {
                out.entries[i] = HoldEntryOf(Neutral(), NetCommand{}, frame);
            }
        }
        for (const coop::PlayerNum p : coop::Joiners()) {
            const int k = PeerOfPlayer(p);

            if (p != player && k >= 0 && RosterNowOrNext().has(p)) {
                NetSocketSendTo(k, &out, sizeof out);
            }
        }
    }
}

// The host: the held ticks' record to the held copy, once it speaks again.
static void HoldSend(coop::PlayerNum player) {
    SeatHold  &h = g_holds[player.slot()];
    const auto now = std::chrono::steady_clock::now();
    const int  k = PeerOfPlayer(player);

    if (!h.heard || k < 0 || now - h.sent_at < std::chrono::milliseconds(h.peer_tick < 0 ? 250 : 15) || g_played.empty()) {
        return; // (coop-dropfreeze2: one that has said nothing of the hold yet, a Busy copy whose game reads nothing, four times a second)
    }
    h.sent_at = now;

    const std::int64_t front = g_played.front().tick;
    const std::int64_t last = g_played.back().tick;
    std::int64_t       at = std::max(h.base, h.peer_have + 1);

    for (int sent = 0; sent < (h.peer_tick < 0 ? 1 : kHoldPacketsPerPass) && (sent == 0 || at <= last); sent++) {
        LinkHoldPacket packet{};

        packet.magic = kHoldMagic;
        packet.player = (std::uint32_t) g_link.player.n();
        packet.session = g_link.session;
        packet.held = (std::uint32_t) player.n();
        packet.from = (std::uint32_t) h.from;
        packet.held_to = h.held_to >= 0 ? (std::uint32_t) h.held_to : kNone;
        packet.release = h.release >= 0 ? (std::uint32_t) h.release : kNone;
        packet.base = (std::uint32_t) h.base;
        packet.count = 0;
        for (; at <= last && at >= front; at++) {
            const PlayedTick &played = g_played[(std::size_t) (at - front)];
            int               n = 0;

            for (const coop::PlayerNum p : coop::Players()) {
                n += (played.mask & CopyBit(p)) != 0 ? 1 : 0;
            }
            if (packet.count + n > (std::uint32_t) kHoldWires) {
                break;
            }
            for (const coop::PlayerNum p : coop::Players()) {
                if ((played.mask & CopyBit(p)) != 0) {
                    packet.wires[packet.count++] = HoldWire{(std::uint8_t) p.n(), played.mask, played.pads[p.slot()]};
                }
            }
        }
        NetSocketSendTo(k, &packet, sizeof packet);
        h.packets++;
    }
}

// coop-stall015 test hook DC_NETPLAY_TEST_HOLD_BUNCHED=1: from the tick the host names a held player's release to that tick, the
// once-a-tick pass (HoldsTick) sends it no record, as each pass of a loaded host's late ticks played back to back comes within 15 ms
// of the last (HoldSend's limit). Said once a hold.
static bool HoldBunchedTest(int player, std::int64_t tick) {
    static const bool on = TestEnvInt("DC_NETPLAY_TEST_HOLD_BUNCHED", 0) != 0;
    COOP_LOCAL_FN(log) static std::int64_t said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};

    if (!on) {
        return false;
    }
    if (said[player - 1] != g_holds[player - 1].from) {
        said[player - 1] = g_holds[player - 1].from;
        std::fprintf(stderr, "netplay: test: the hold's record to player %d not sent by the once-a-tick pass from tick %lld to its release\n", player,
                     (long long) tick);
    }
    return true;
}

// The host, each tick (before its wait): every held player's check-in, the record to it, its rest relayed, and its release.
// False when the link went down (a two-player link's held copy gone: Close).
bool HoldsTick(PeerIx px, std::int64_t tick) {
    if (!HoldsAny()) {
        return true;
    }
    Receive(RootCatch(), px);

    const auto   now = std::chrono::steady_clock::now();
    std::uint8_t silent = 0; // coop-hostsilent (R5): the held players not heard for 1 s

    for (const coop::PlayerNum player : coop::Joiners()) {
        SeatHold &h = g_holds[player.slot()];
        const int k = PeerOfPlayer(player);

        if (!h.on) {
            continue;
        }
        if (h.dropping) {
            if (h.release >= 0 && tick >= h.release) {
                h = SeatHold{}; // (out of the set from here, on every copy)
            } else {
                HoldRelayRest(player, tick); // (its rest up to the tick it leaves the set, again: one lost is a joiner's wait)
            }
            continue;
        }
        if (k < 0 || (CopiesAt(tick) & CopyBit(player)) == 0) {
            if (k >= 0 && HostlessHoldRelay(player, h)) {
                continue; // coop-pt33dun: held on in the host-less group it stayed in
            }
            h = SeatHold{}; // (it left the lockstep another way)
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);
        const auto      word = std::max({h.began, LinkPeer(px).peer_busy_at, LinkPeer(px).word_at});
        const long long quiet = std::chrono::duration_cast<std::chrono::milliseconds>(now - std::max(LinkPeer(px).peer_busy_at, LinkPeer(px).word_at)).count();
        const long long held_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - h.began).count();
        const char     *gone = nullptr;

        if (now - h.said_at >= std::chrono::seconds(1)) {
            h.said_at = now;
            const auto ago = [&](std::chrono::steady_clock::time_point at) {
                return at == std::chrono::steady_clock::time_point{} ? -1LL : (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - at).count();
            };
            std::fprintf(stderr, "netplay: player %d held %lld ms (peer %d): quiet %lld ms (its last datagram %lld ms ago, its last Busy %lld ms ago), %s [link tick %lld]\n",
                         player.n(), held_ms, k, quiet, ago(LinkPeer(px).word_at), ago(LinkPeer(px).peer_busy_at),
                         h.release >= 0 ? "released" : h.heard ? "heard again" : "not heard since", (long long) tick);
        }

        // coop-hostsilent (netfail R1, same rules for every copy): its copy went on apart through the silence, as this one held it (a
        // joiner whose host is silent goes apart in place, SilentApartBegin): its Hellos come under a session of its own and say it is no new
        // copy. Its hold ends as a split's: out of the lockstep, nobody named gone, and the merge brings it back. Before, the check-in read the
        // new session as its copy gone: "has left" and a drop for a player who never left. DC_NETPLAY_MUTATE=apart_held_as_gone (twin).
        if (!LinkPeer(px).peer_left && LinkPeer(px).peer_hello.session != 0 && LinkPeer(px).peer_hello.session != LinkPeer(px).last_peer_session &&
            LinkPeer(px).peer_hello.first_link == 0 && !NetplayMutated("apart_held_as_gone")) {
            std::fprintf(stderr, "netplay: player %d's hold from tick %lld ends at tick %lld: its copy went on apart through the silence (its Hellos say "
                                 "session %08x, the link's %08x; %lld ms of the hold): apart, the merge brings it back\n", (int) LinkPeer(px).peer_hello.player, (long long) h.from,
                         (long long) tick, (unsigned) LinkPeer(px).peer_hello.session, (unsigned) LinkPeer(px).last_peer_session, held_ms);
            if (StarHostWaits()) {
                HoldRelayRest(player, tick);
                if (NetplayMutated("apart_out_host_only")) {
                    coop::TransitionLeave(coop::LeaveWhy::Silent, coop::Side::Stays, CopyBit(player),
                                          "the hold's end (twin apart_out_host_only: the host alone, outside the lockstep)");
                }
                StarDrop(px, player, tick, "its copy went on apart through the silence", true);
                continue;
            }
            h = SeatHold{};
            CloseSilentApart(RootCatch(), px, "went on apart through the silence (its own copy plays on)");
            return false;
        }
        if (LinkPeer(px).peer_left && !PlaysOnToSplit(px)) {
            gone = LinkPeer(px).peer_left_done ? "it left at the end of its run" : "it left";
        } else if (LinkedCheckIn(px, h.check, tick, quiet, kCheckInAfterMs)) {
            gone = "it answered none of the check-in's probes";
        } else if (h.peer_tick < 0 && held_ms > kLoadWaitMs) {
            gone = "its game never ticked again (only its Busy) for the load wait's limit"; // (coop-dropfreeze2: as the wait's kLoadWaitMs gave up)
        } else if (g_link.resync_tick >= 0 || RootCatch().c.active) {
            gone = "a resync came while it was held";
        }
        if (gone != nullptr) {
            std::fprintf(stderr, "netplay: player %d's hold from tick %lld ends at tick %lld: it is gone, %s (%lld ms of the hold)\n", player.n(), (long long) h.from,
                         (long long) tick, gone, held_ms);
            if (StarHostWaits()) {
                // (its pads at rest went on to the other joiners up to this copy's newest frame, which they may have played: it
                // leaves the set past them, at rest till then)
                // coop-six4 (the 3-copy soak's seed 20261124001, OUT OF SYNC at tick 1620 between the host and player 2 as held player 3
                // left): with this copy's pads and player 3's rest out up to its newest frame N, player 2's copy could step N and begin N + 1,
                // its checksum taken, before any packet said the copies change at N + 1: its sum had player 3's bag (the copy set at that
                // tick), the host's did not. The first packet after this carries N + 1's pads and the word, and player 2's copy cannot begin
                // N + 2 without them: it leaves the set there. DC_NETPLAY_MUTATE=held_drop_at_newest (twin): at N + 1, as before.
                // (R1 step 3: at rest to the command's tick, the host's next frame + 1, newest + 2 as this was: StarDrop, HoldDropPlaced)
                HoldRelayRest(player, tick); // (to this copy's newest frame, this tick too)
                StarDrop(px, player, tick, gone);
                continue;
            }
            // coop-leaveheld (the landing's smoke test went red on PC-02: her quitting copy's teardown kept its Leave back past
            // kHoldAfterMs, so his copy held her, and the Leave that came 52 ms into the hold closed the link as "the other copy left
            // while held"): a held player's Leave closes the link as the wait's does, by the same words (its quit, its run's end, a
            // given-up catch-up), so a hold never changes how a quit is told. DC_NETPLAY_MUTATE=held_leave_unnamed (twin): as before.
            h = SeatHold{};
            if (LinkPeer(px).peer_left && NetplayMutated("held_leave_unnamed")) {
                Close(RootCatch(), px, "the other copy left while held");
            } else if (LinkPeer(px).peer_left && LinkPeer(px).peer_gave_up) {
                Close(RootCatch(), px, "the other copy gave up the catch-up");
            } else if (LinkPeer(px).peer_left) {
                char why[64];

                std::snprintf(why, sizeof why, LinkPeer(px).peer_left_done ? "player %d left at the end of its run" : "player %d left", player.n());
                Close(RootCatch(), px, why);
            } else {
                Close(RootCatch(), px, "the other copy stopped answering");
            }
            return false;
        }
        if (word > h.began && !h.heard) {
            h.heard = true;
            std::fprintf(stderr, "netplay: player %d heard again at tick %lld, %lld ms into its hold: this copy sends it the held ticks\n", player.n(),
                         (long long) tick, held_ms);
        }
        if (!h.heard && quiet >= 1000) {
            silent |= CopyBit(player);
        }
        if (h.release >= 0 && tick >= h.release) {
            if (!h.released_said) {
                h.released_said = true;
                g_hold_trips_from[player.slot()] = h.release; // coop-heldcmds
                std::fprintf(stderr, "netplay: player %d plays in the lockstep again from tick %lld (held from tick %lld, %lld ticks; %lld hold packets sent)\n",
                             player.n(), (long long) h.release, (long long) h.from, (long long) (h.release - h.from), h.packets);
            }
            // (the record goes on to it till it holds every held tick: its replay may still lack some, and this copy now waits on it;
            // the wait goes on sending it, HoldsServe)
            if (h.peer_have >= h.release - 1) {
                h = SeatHold{};
            } else if (!HoldBunchedTest(player.n(), tick)) {
                HoldSend(player);
            }
            continue;
        }
        h.held_to = tick - 1; // (the record holds the ticks played; this one is played after the wait)
        if (h.release < 0 && h.peer_tick >= 0 && tick - h.peer_tick <= kHoldCloseTicks) {
            h.release = std::max<std::int64_t>(tick + g_link.delay + kHoldLeadTicks, h.peer_newest + 1);
            std::fprintf(stderr, "netplay: player %d has played the hold to tick %lld (this copy's %lld): its pads count again from tick %lld\n", player.n(),
                         (long long) h.peer_tick, (long long) tick, (long long) h.release);
        }
        HoldRelayRest(player, tick);
        if (h.release < 0 || !HoldBunchedTest(player.n(), tick)) {
            HoldSend(player);
        }
    }
    // coop-hostsilent (R5): the held players' notice: one named, or none heard of two or more (this copy's own connection, as far as it can tell)
    if (silent != 0) {
        // (coop-v04-roster: the others are the tick's Roster less this copy; "none heard" is every one of them silent and no one else)
        const Roster      roster = RosterAt(tick);
        int               count = 0;
        bool              all = true;
        coop::MaybePlayer first;

        for (const coop::PlayerNum p : coop::Joiners()) {
            const bool other = p != g_link.player && roster.has(p);
            const bool quiet = (silent & CopyBit(p)) != 0;

            count += other ? 1 : 0;
            all = all && other == quiet;
            first = first.none() && quiet ? coop::MaybePlayer(p) : first;
        }
        StallNotice(all && count >= 2 ? coop::MaybePlayer{} : first);
    }
    return true;
}

// coop-stall015 (the 3-copy soak's seed 20261124015, a HANG under load on PC-02 11-27, and seed 40): from a held player's release
// the host's tick waits on its pads, and HoldsTick sent the record only once a tick, before that wait. The held copy cannot reach the
// release before it holds every held tick (HeldTick: the record of release - 1 at least, sent first by the release tick's own pass).
// That pass sent nothing when it came within 15 ms of the last (HoldSend's limit; a loaded host plays its late ticks back to back),
// and a lost datagram would do the same: the held copy waited on the record, the host on its pads, with no end (both talking, so
// neither held nor dropped). Now the host's wait serves every hold's record on each pass (HoldSend's own limit and lead apply), so
// a held copy always gets the ticks it lacks while anyone waits. DC_NETPLAY_MUTATE=hold_unserved_in_wait (twin): only HoldsTick's
// pass, as before. Test hook DC_NETPLAY_TEST_HOLD_BUNCHED=1 (HoldBunchedTest).
void HoldsServe() {
    if (!g_link.player.host() || NetplayMutated("hold_unserved_in_wait")) {
        return;
    }
    for (const coop::PlayerNum player : coop::Joiners()) {
        const SeatHold &h = g_holds[player.slot()];

        if (h.on && !h.dropping && (h.release < 0 || h.peer_have < h.release - 1)) {
            HoldSend(player);
        }
    }
}

constexpr std::uint32_t kHoldTicksMost = 3600 * 60;

// A hold's packets (the held copy) and the held copy's reports (the host, from peer `from`).
void HoldReceive(std::uint32_t magic, const unsigned char *buffer, int got, int from) {
    if (magic == kHoldReportMagic && got == (int) sizeof(LinkHoldReport) && g_link.player.host()) {
        LinkHoldReport report;

        std::memcpy(&report, buffer, sizeof report);
        const coop::MaybePlayer said = g_link.peers[from].player;

        if (!said.joiner() || !g_holds[said.get().slot()].on) {
            return;
        }
        const coop::PlayerNum player = said.get();
        SeatHold &h = g_holds[player.slot()];

        h.peer_tick = std::max<std::int64_t>(h.peer_tick, report.tick);
        h.peer_have = report.have_to == kNone ? h.peer_have : std::max<std::int64_t>(h.peer_have, report.have_to);
        h.peer_newest = std::max<std::int64_t>(h.peer_newest, report.newest);
        return;
    }
    if (magic != kHoldMagic || got != (int) sizeof(LinkHoldPacket) || g_link.player.host()) {
        return;
    }
    LinkHoldPacket packet;

    std::memcpy(&packet, buffer, sizeof packet);
    const std::int64_t hold_from = packet.from;
    coop::WireReader   read("the host's hold", buffer, (std::size_t) got); // coop-badpackets: its ticks lie within an hour of its first

    read.within(packet.count, 0, kHoldWires, "count");
    read.within((std::int64_t) packet.from - packet.base, -(std::int64_t) kHoldTicksMost, kHoldTicksMost, "first tick");
    read.fits(packet.release == kNone || (packet.release >= packet.from && packet.release - packet.from <= kHoldTicksMost), "release", packet.release);
    for (std::uint32_t i = 0; i < packet.count && read.ok(); i++) {
        read.fits(packet.wires[i].e.frame < packet.base || packet.wires[i].e.frame - packet.base <= kHoldTicksMost * 2, "tick", packet.wires[i].e.frame);
    }
    if (!read.ok()) {
        return;
    }

    if ((int) packet.held != g_link.player.n() || hold_from <= g_held.done_from || (g_held.in && hold_from != g_held.from)) {
        return; // (a hold played through already, or a second one before this one's end: its late packets)
    }
    if (!g_held.in) {
        g_held.in = true;
        g_held.from = hold_from;
        g_held.base = packet.base;
        g_held.have_to = g_held.base - 1;
        g_held.began_tick = g_link.tick;
        g_held.began = std::chrono::steady_clock::now();
        if (g_link.tick > hold_from) {
            g_held.cannot = true;
            std::snprintf(g_held.why, sizeof g_held.why, "it played on past the hold's tick %lld (at %lld)", (long long) hold_from, (long long) g_link.tick);
        } else if (g_link.tick < g_held.base) {
            g_held.cannot = true;
            std::snprintf(g_held.why, sizeof g_held.why, "its tick %lld is behind the hold's record (from %lld)", (long long) g_link.tick, (long long) g_held.base);
        }
        std::fprintf(stderr, "netplay: the host held this copy (player %d) from tick %lld: %s\n", g_link.player.n(), (long long) hold_from,
                     g_held.cannot ? g_held.why : "this copy plays the held ticks as the host did, its own player at rest");
        // coop-dropfreeze2: this copy's own commands already put on frames from the hold's tick on (its local menu's last opens or
        // closes before it went quiet) were never played anywhere: the host played that player at rest. They go back to the front of
        // the queue, in their order, and go out on its first frames from the release on, as if made then; dropped, its menu stood
        // open or shut on its own copy alone. DC_NETPLAY_MUTATE=held_commands_dropped (twin): dropped, as before.
        if (!g_held.cannot && !NetplayMutated("held_commands_dropped")) {
            if (const std::size_t back = CommandsBack(hold_from); back > 0) {
                std::fprintf(stderr, "netplay: %zu of this copy's commands on its held frames (from tick %lld) go out again after the release\n", back,
                             (long long) hold_from);
            }
        }
    }
    if (packet.held_to != kNone) {
        g_held.held_to = std::max<std::int64_t>(g_held.held_to, packet.held_to);
    }
    if (packet.release != kNone && g_held.release < 0) {
        g_held.release = packet.release;
        g_link.newest = std::max<std::int64_t>(g_link.newest, g_held.release - 1); // (its own pads read again from the release on)
        std::fprintf(stderr, "netplay: the host names tick %lld: this copy's pads count again from there (this copy at tick %lld)\n", (long long) g_held.release,
                     (long long) g_link.tick);
    }
    for (std::uint32_t i = 0; i < packet.count; i++) {
        const HoldWire    &wire = packet.wires[i];
        const std::int64_t tick = wire.e.frame;

        if (tick < g_held.base || wire.player < 1 || wire.player > coop::kMaxPlayers) {
            continue;
        }
        const std::size_t at = (std::size_t) (tick - g_held.base);

        if (at >= g_held.got.size()) {
            g_held.got.resize(at + 1);
            g_held.have.resize(at + 1, 0);
        }
        g_held.got[at].tick = tick;
        g_held.got[at].mask = wire.mask;
        g_held.got[at].pads[wire.player - 1] = wire.e;
        g_held.have[at] |= (std::uint8_t) CopyBit(coop::PlayerFromWire(wire.player));
    }
    while ((std::size_t) (g_held.have_to + 1 - g_held.base) < g_held.have.size()) {
        const std::size_t at = (std::size_t) (g_held.have_to + 1 - g_held.base);

        if (g_held.got[at].mask == 0 || g_held.have[at] != g_held.got[at].mask) {
            break;
        }
        g_held.have_to++;
    }
}

static void HeldReport(bool now_too) {
    const auto now = std::chrono::steady_clock::now();

    if (!now_too && now - g_held.report_at < std::chrono::milliseconds(15)) {
        return;
    }
    g_held.report_at = now;

    LinkHoldReport report{};

    report.magic = kHoldReportMagic;
    report.player = (std::uint32_t) g_link.player.n();
    report.session = g_link.session;
    report.tick = (std::uint32_t) g_link.tick;
    report.have_to = g_held.have_to >= g_held.base ? (std::uint32_t) g_held.have_to : kNone;
    report.newest = (std::uint32_t) std::max<std::int64_t>(0, g_link.newest);
    NetSocketSend(&report, sizeof report);
}

// Whether this copy's own pad for frame is left unread (a held copy reads none until the host's release).
bool HeldSkipsInput(std::int64_t frame) {
    return g_held.in && (g_held.release < 0 || frame < g_held.release);
}

// The held copy, each tick of the hold it plays: once the record holds the tick, true (HeldPlayed gives its pads); false when the
// hold is over (the release: the tick waits as any) or the link went down (link_down).
bool HeldTick(PeerIx px, std::int64_t tick, bool &link_down) {
    link_down = false;
    if (!g_held.in) {
        return false;
    }
    if (g_held.cannot) {
        char why[160];

        std::snprintf(why, sizeof why, "this copy cannot play the host's hold: %s", g_held.why);
        SilentApartFromHold(RootCatch(), px, why); // (coop-silencehold: apart in place, nobody gone)
        link_down = true;
        return false;
    }
    if (g_held.release >= 0 && tick >= g_held.release) {
        std::fprintf(stderr, "netplay: this copy (player %d) played the host's hold from tick %lld to %lld in %.0f ms: in the lockstep again\n", g_link.player.n(),
                     (long long) g_held.from, (long long) tick,
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_held.began).count());
        HeldReport(true); // (the host serves the record till it hears this copy holds all of it)
        g_held.done_from = g_held.from;
        const std::int64_t done = g_held.done_from;

        g_held = LinkHeld{};
        g_held.done_from = done;
        return false;
    }
    const auto start = std::chrono::steady_clock::now();
    LinkCheck  check;

    HeldReport(true);
    LinkWaitScope waiting; // (coop-talkhold: its Busy says it waits on the link)

    while (g_held.have_to < tick) {
        Receive(RootCatch(), px);
        HeldReport(false);
        if (LinkPeer(px).peer_left && !PlaysOnToSplit(px)) {
            Close(RootCatch(), px, "player 1 left");
            link_down = true;
            return false;
        }
        if (!g_held.in) {
            link_down = !g_link.up;
            return false; // (the link went down under it)
        }
        if (g_held.release >= 0 && tick >= g_held.release) {
            return HeldTick(px, tick, link_down);
        }
        const auto      now = std::chrono::steady_clock::now();
        const long long quiet = std::chrono::duration_cast<std::chrono::milliseconds>(now - std::max({start, LinkPeer(px).peer_busy_at, LinkPeer(px).word_at})).count();

        if (LinkedCheckIn(px, check, tick, quiet, kCheckInAfterMs)) {
            Close(RootCatch(), px, "the other copy stopped answering");
            link_down = true;
            return false;
        }
        if (QaStopInWait()) {
            SayLeaving(px);
            Close(RootCatch(), px, "this copy is stopping (the test's stop file)");
            link_down = true;
            return false;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    if (tick == g_held.began_tick || tick % kChecksumTicks == 0) {
        std::fprintf(stderr, "netplay: this copy plays the host's hold: tick %lld (the host's played to %lld, release %lld)\n", (long long) tick,
                     (long long) g_held.held_to, (long long) g_held.release);
    }
    return true;
}

// The held copy: the tick's pads as the host played them (every copy's, its own at rest from the hold's from).
const PlayedTick *HeldPlayed(std::int64_t tick) {
    if (!g_held.in || g_held.cannot || tick < g_held.base || tick > g_held.have_to) {
        return nullptr;
    }
    return &g_held.got[(std::size_t) (tick - g_held.base)];
}

bool NetplayHeldReplaying() {
    return g_held.in && !g_held.cannot;
}
