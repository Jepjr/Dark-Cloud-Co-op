// netplay_link.cpp: starting a link: Begin, the hello and handshake, Listen, Open and Close.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/coop_actor.hpp" // root1 step 7a: ActorPoisonClock
#include "coop/coop_steps.hpp" // coop-v04-steps
#include "coop/coop_opener.hpp" // coop-v03pt2-chests2: PresentPlayerGone
#include "coop/coop_logq.hpp" // coop-loghitch: the log's own writer
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"

namespace netplay_internal {

// coop-pt4-p2drop (Jep's playtest 4, 12-02: three split panes, player 1 at the dungeon gate apart, players 2 and 3 a host-less group; player 3
// took the cave alone and player 2's pane showed PLAYER 2 DISCONNECTED, the copy alive, its member and seat freed): a host-less group's
// end (under two members left) closes a link that no player of it went down on: the host's relay, a member's group of itself. Its members
// went apart, as every player was before the group. Close read any why not "went apart ..." as its peer 0's drop and named that peer gone:
// player 2 on the host (whoever left the group, however), player 1 on a member. Now the group's end closes as apart (no one named gone,
// no area notice: nobody of this link moved here; the session Apart); a member found gone is named by HostlessWatch itself, by its own
// number. DC_NETPLAY_MUTATE=group_over_as_drop (twin): Close as a drop, as before.
static bool g_closing_group_over = false;
COOP_LOCAL(g_closing_group_over, "this copy's link: the close under way is a host-less group's end");

void CloseGroupOver(const CatchRef &cx, PeerIx px, const char *why, bool forget) {
    g_closing_group_over = !NetplayMutated("group_over_as_drop"); // (its session Apart, as a split's: the close's Session step, CloseSession)
    CloseHow how;

    how.forget = forget;
    Close(cx, px, why, how);
}

// coop-leaveheld test hook (DC_NETPLAY_TEST_SLOW_EXIT_MS=N): a closing copy holds its Leave back N ms, once, as a loaded PC's teardown did before
// coop-leavefirst (PC-02's landing: over 750 ms, so the other copies held this one, or went apart from it, before its Leave came). Silent whole: the
// network threads, which that teardown had joined, still run here, and their words kept it from being held. (coop-redsB, the 12-21 landing: also
// where a stop ends a wait of the link, QaStopInWait, which says the Leave there and then, before the exit.)
// DC_NETPLAY_TEST_EXIT_HEARD_MS=N (20 without it): the network back that long before the Leave, so its beats (one each 20 ms) come first.
void ExitSlowTest() {
    COOP_LOCAL_FN(test) static bool done = false;

    if (const int slow = TestEnvInt("DC_NETPLAY_TEST_SLOW_EXIT_MS", 0); slow > 0 && !done) {
        done = true;
        std::fprintf(stderr, "netplay: test: this copy's exit waits %d ms before its Leave\n", slow);
        std::fflush(stderr);
        NetSocketBlackout(slow);
        std::this_thread::sleep_for(std::chrono::milliseconds(slow + std::max(TestEnvInt("DC_NETPLAY_TEST_EXIT_HEARD_MS", 20), 1))); // (past the blackout's end)
    }
}

// coop-leavefirst (the 3-copy close row red 1 run in 3 on PC-02, coop-p3close: player 1's exit joined netplay's threads, flushed the
// partner log and pinned the GL driver, ~900 ms, before this said its Leave; his joiners went apart from his silence at 750 ms first):
// a closing copy's words, its Leave and its worlds "closed its game", said first, as the game's loop ends (NetplayStopThreads, before
// any thread is stopped), each answered on the control channel (the socket reader still runs: NetSocketReceive reads its queue), then
// the teardown. Every seat alike (the host and players 2-6; a window closed, a test's stop, the run's end). Once; the atexit calls it too
// (an exit that skips main). DC_NETPLAY_MUTATE=leave_after_teardown (twin, NetplayStopThreads): after the teardown, as before.
void NetplayExitSay() {
    COOP_LOCAL_FN(own) static bool done = false;

    if (done) {
        return;
    }
    done = true;
    ExitSlowTest();
    NetplayExitSaySends();
    SayLeaving(RootPeer()); // (the exit's: no scope is open)
    // coop-v04-answered: the Leave answered before the copy goes (it went 3 times blind): at most 1 s, 0.2 s at a test's --frames end
    CtlFlush(dc::app::GameFrameBudgetSpent() ? 200 : 1000);
    // coop-hostquit: the game closing, in a session (linked or apart): every other player told on the worlds channel too,
    // resent till acknowledged (at most 1 s), so a copy apart hears it as a linked one hears the Leave above.
    // (Not a test's end on its --frames budget: no player left there.)
    // coop-v04-closeinwait: a game closed (or a test's stop) inside a wait of the link (the others' pads, a hold, a catch-up)
    // said its Leave there and closed the link at once (QaStopInWait, SDL_EVENT_QUIT), so it reached here with the link down
    // and its closing word went unsaid: its Leave went under the session that Close ended (Close takes a new one), so it is said.
    // DC_NETPLAY_MUTATE=closing_word_after_close_unsaid (twin): only with the link up, as before.
    const bool left_here = g_link.told_session != 0 && (g_link.told_session == g_link.session || g_link.told_session == g_link.closed_session) &&
                           !NetplayMutated("closing_word_after_close_unsaid");

    if (g_link.started && (g_link.up || left_here || CoopWorldsPairApart()) && !dc::app::GameFrameBudgetSpent()) {
        // coop-v03pt2-g13c test hook (DC_NETPLAY_TEST_WORLDS_LEFT_LATE_MS=N): the worlds' word N ms after the Leave, as a loaded PC's
        // came: the host has let this copy go and forgotten its address by then, so every word of it is a stranger's there
        if (const int late = TestEnvInt("DC_NETPLAY_TEST_WORLDS_LEFT_LATE_MS", 0); late > 0) {
            std::fprintf(stderr, "netplay: test: this copy's worlds leaving word waits %d ms after its Leave\n", late);
            std::fflush(stderr);
            std::this_thread::sleep_for(std::chrono::milliseconds(late));
        }
        CoopWorldsSayLeft(false, 2, 1000);
    }
}

// coop-hostsilent (netfail R1): a link that ends because a copy went on apart through a silence (a joiner whose host was not heard past
// kHoldAfterMs, SilentApartBegin; on the host, that joiner's Hellos from apart: HoldsTick): each copy apart in place, as at a drop (the session
// Dropped, the worlds' DropApart, the merge bringing them back), but nobody is named gone: no "has left", no member, seat or player given up
// for a player who never left. A copy not heard again is named gone later by the check-in's own rule (SilentApartTick). Before, the joiner
// stood until the UDP drop at 37 s, every joiner of a silent host alike. DC_NETPLAY_MUTATE=silent_apart_as_drop (twin): a drop's close.
static bool g_closing_silent = false;
COOP_LOCAL(g_closing_silent, "this copy's link: the close under way is a silence's apart in place");

// coop-blipcatchup (netfail R4): the zone this copy was in as its link went down by a silence (SilentApartBegin, or the host's end of a held
// player's hold as apart), -1 none. Its merge back in the same zone is no move of anyone's: nobody entered or left the area, so no area
// notice says so (a short blip is caught up in place, unseen). A merge in another zone (a player walked on while apart) still says it.
struct SilentZone {
    int mode = -1, map = -1, floor = -1;
};
static SilentZone g_silent_zone;
COOP_LOCAL(g_silent_zone, "this copy's link: the zone its link went down in by a silence (coop-blipcatchup)");

// Whether this copy's coming link is a merge back from a silence in the zone its link went down in (read alone: SilentMergeQuiet forgets it).
static bool SilentBackInPlace() {
    SilentZone here;

    CoopWorldsHereZone(&here.mode, &here.map, &here.floor);
    return g_silent_zone.mode >= 0 && here.mode == g_silent_zone.mode && here.map == g_silent_zone.map && here.floor == g_silent_zone.floor;
}

// Whether this coming link is a merge back from a silence in the zone it went down in (said once, and forgotten either way).
static bool SilentMergeQuiet() {
    SilentZone here;

    CoopWorldsHereZone(&here.mode, &here.map, &here.floor);
    const bool quiet = g_silent_zone.mode >= 0 && here.mode == g_silent_zone.mode && here.map == g_silent_zone.map && here.floor == g_silent_zone.floor &&
                       !NetplayMutated("blip_merge_notice");

    if (g_silent_zone.mode >= 0) {
        std::fprintf(stderr, "netplay: blip: the merge back from a silence is %s (zone mode %d map %d floor %d, now mode %d map %d floor %d)\n",
                     quiet ? "in the zone it went apart in: no area notice" : "in another zone: its area notice", g_silent_zone.mode, g_silent_zone.map,
                     g_silent_zone.floor, here.mode, here.map, here.floor);
    }
    g_silent_zone = SilentZone{};
    return quiet;
}

void CloseSilentApart(const CatchRef &cx, PeerIx px, const char *why) {
    g_closing_silent = !NetplayMutated("silent_apart_as_drop");
    Close(cx, px, why, CloseHow{});
}

// coop-hostsilent (netfail R1, same rules for every copy: only the host had a way to play on past a silent copy, its hold): a joiner's copy
// (players 2-6) in the wait for its host's tick, the host silent past kHoldAfterMs, goes apart in place and plays on, at the same moments a
// host's hold of a silent joiner may begin (a lockstep tick of a link the host has spoken in: not its first, a catch-up, a resync, a load's
// hold, a split played to, a test seat's link, a hold's replay; the host's own lockstep, not a group he relays or a meeting he passes on).
// DC_NETPLAY_MUTATE=joiner_waits_on_host (twin): it waits, as before (frozen up to the UDP drop at 37 s).
// (coop-v04: px is the peer the wait is on; the host-less set read as its Roster)
bool SilentApartAllowed(PeerIx px, std::int64_t tick) {
    return g_link.player.joiner() && px == RootPeer() && LinkPeer(px).link_heard && RosterHostless().count() == 0 && // (a joiner's peer 0: the host)
           !g_link.met && tick != g_link.first_delay && !RootCatch().c.active && !g_link.awaiting_sync && g_link.resync_tick < 0 && !g_link.load_hold &&
           !LinkPeer(px).peer_left && !PlaysOnToSplit(px) && !SeatsOn() && !NetplayHeldReplaying() && !NetplayMutated("joiner_waits_on_host");
}

// A copy apart from a silent host: when it went, since when the host was quiet, and whether it has named him gone (the check-in's own rule).
struct SilentApart {
    bool                                  on = false;
    bool                                  gone = false;
    bool                                  left = false; // coop-p3close: the host's Leave heard since (SilentApartLeaveHeard)
    std::uint32_t                         left_word = 0;
    coop::MaybePlayer                     host;
    std::chrono::steady_clock::time_point began{}, quiet_from{};
    LinkCheck                             check; // (the check-in's, as the host's of this copy: one rule, one time)
};
static SilentApart g_silent;
COOP_LOCAL(g_silent, "this copy's link: apart in place from a silent host (coop-hostsilent)");
// When this copy went apart in the host's silence, kept from his first word again till it links: a Hello of his heard since (Peer hello_at;
// the one held from before his silence says nothing of now) under the session of the link it left says he never closed that link (he held
// this copy, then took it out as apart): his catch-up for its merge back comes under that same session.
static std::chrono::steady_clock::time_point g_silent_relink{};
COOP_LOCAL(g_silent_relink, "this copy's link: when it went apart from a silent host, till it links back (coop-hostsilent)");
static bool g_silent_relink_said = false;
COOP_LOCAL(g_silent_relink_said, "this copy's link: the host's held link said once (coop-silentrejoin, log)");

// coop-hostsilent (3p, player 2's own outage): the host's catch-up pieces read before this copy linked back are kept for the link, as any new
// link's are (g_prelink_pieces), though their session is the last link's: dropped as that link's lingering ones, the checkpoint's first blob
// waited for the host's overdue resend, a 2 s stand at the merge. DC_NETPLAY_MUTATE=silent_relink_pieces_dropped (twin): dropped, as before.
bool SilentApartRelinkSessionIs(PeerIx px, std::uint32_t session) {
    if (g_link.up) {
        g_silent_relink = {};
    }
    const bool held = g_silent_relink != std::chrono::steady_clock::time_point{} && LinkPeer(px).hello_at > g_silent_relink && session != 0 &&
                      session == LinkPeer(px).last_peer_session && LinkPeer(px).peer_hello.session == session;

    if (held && !g_silent_relink_said) {
        g_silent_relink_said = true;
        std::fprintf(stderr, "netplay: the host's Hello since his silence is under the link this copy left (%08x): he held it (the link never closed) [t %lld]\n",
                     (unsigned) session, LogMs());
    }
    return held;
}
bool SilentApartRelinkSession(PeerIx px, std::uint32_t session) {
    return SilentApartRelinkSessionIs(px, session) && !NetplayMutated("silent_relink_pieces_dropped");
}

void SilentApartBegin(const CatchRef &cx, PeerIx px, std::int64_t tick, long long quiet) {
    const auto now = std::chrono::steady_clock::now();

    g_silent = SilentApart{};
    g_silent.on = true;
    g_silent.host = coop::kHost; // (a joiner's link: the host's)
    g_silent.began = now;
    g_silent.quiet_from = now - std::chrono::milliseconds(quiet);
    std::fprintf(stderr, "netplay: the host not heard for %lld ms in the wait for its tick %lld: this copy goes apart in place and plays on; it listens "
                         "on for the host, who is not named gone from silence alone\n",
                 quiet, (long long) tick);
    SilenceSay(px); // coop-silencehold
    CloseSilentApart(cx, px, "the host was not heard: this copy went on apart");
}

// coop-silencehold (the held copy's side of netfail R4's race, 12-08): a held copy that cannot play the host's hold (it played on past the hold's
// tick with the host's pads it had, its input delay ahead: a one-way loss, or a hold after a short wait) has gone on apart as surely as one whose
// host went silent. The host's side already ends that hold as apart on this copy's Hellos (HoldsTick); this copy closed its link as a drop: a
// player named gone who never left, and its merge back, under the host's kept session, lost the catch-up's first pieces (a 1.6 s stand, then
// "the other copy left during the catch-up" on a lossy link). The same close as SilentApartBegin's now.
// DC_NETPLAY_MUTATE=cannot_hold_as_drop (twin): a drop's close, as before.
void SilentApartFromHold(const CatchRef &cx, PeerIx px, const char *why) {
    if (NetplayMutated("cannot_hold_as_drop")) {
        Close(cx, px, why, CloseHow{});
        return;
    }
    g_silent = SilentApart{};
    g_silent.on = true;
    g_silent.host = coop::kHost; // (a joiner's link: the host's)
    g_silent.began = g_silent.quiet_from = std::chrono::steady_clock::now();
    CloseSilentApart(cx, px, why);
}

// Each tick of a copy apart from a silent host (its link down): its notice while the host is not heard (from 1 s of his silence), and
// the end: the host heard again (the merge brings them together, as two copies apart in one place), or named gone by the check-in itself
// (drop-detect-probe: LinkedCheckIn, the very rule and schedule the host's hold of this copy runs, from the same quiet: both copies name
// the other gone on one round, never a leave notice the merge then undoes). Its link down, its Hellos are the probes.
// coop-netrejoin (12-08 netfail audit, R2): a joiner whose host it named gone (no Leave, no split: the check-in found him gone) forgets that
// link's session, as a given-up catch-up does. The host drops it too and takes it back as a late join, under his session unchanged while he
// stayed linked with another player: kept, that join's Hello and every snapshot piece read as the old link's ("a piece dropped unread"), and
// the player stayed apart for good. One rule for both ways a joiner names him gone: its link's own wait (Close) and, apart from his silence
// since coop-hostsilent, its own check-in (SilentApartTick: R2's row red on main f918f03d). DC_NETPLAY_MUTATE=drop_keeps_host_session (twin).
static bool JoinerForgetsGoneHost() {
    return !NetplayMutated("drop_keeps_host_session");
}

void SilentApartTick() {
    if (g_link.up) {
        g_silent_relink = {}; // (linked back: a later close's word is the link's own)
    }
    if (!g_silent.on) {
        return;
    }
    const auto   now = std::chrono::steady_clock::now();
    const PeerIx px = RootPeer(); // (a joiner's peer 0: the host)
    const long long quiet = (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_silent.quiet_from).count();

    // coop-p3close: his Leave came after this copy went apart from his silence (a loaded PC's teardown kept it back past kHoldAfterMs):
    // he closed his game, and this copy names him left in the close's own words, as a linked copy does (never a merge that waits for him)
    if (g_silent.left && !g_link.up) {
        const std::uint32_t word = g_silent.left_word;
        const int           ended = word == kLeaveEnded ? 1 : word == kLeaveEnding ? 2 : 0;

        std::fprintf(stderr, "netplay: the host's Leave heard %lld ms after this copy went apart from his silence: player 1 left, no merge [t %lld]\n",
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_silent.began).count(), LogMs());
        g_silent_relink = std::chrono::steady_clock::time_point{};
        g_silent_relink_said = false;
        g_silent = SilentApart{};
        NetplayPeerQuitApart(px, coop::kHost, ended, ended == 1 ? "quit their game" : "closed their game");
        return;
    }
    if (g_link.up || LinkPeer(px).any_at > g_silent.began) {
        std::fprintf(stderr, "netplay: the host heard again %lld ms after this copy went apart from his silence%s [t %lld]\n",
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_silent.began).count(),
                     g_link.up ? ": linked again" : ": the merge brings the copies together", LogMs());
        // (a host this copy's check-in named gone dropped it too: he held nothing, it joins back as R2's late join; JoinerForgetsGoneHost
        // forgot his session, and the held-host rule is never asked of him)
        g_silent_relink = g_link.up || g_silent.gone ? std::chrono::steady_clock::time_point{} : g_silent.began;
        g_silent_relink_said = false;
        g_silent = SilentApart{};
        return;
    }
    if (g_silent.gone) {
        return;
    }
    if (quiet >= 1000) {
        StallNotice(g_silent.host); // (R5)
    }
    if (NetplayMutated("silent_own_gone_rule") ? quiet < 30000 : !LinkedCheckIn(px, g_silent.check, g_link.tick, quiet, kCheckInAfterMs, false)) {
        return;
    }
    g_silent.gone = true;
    std::fprintf(stderr, "netplay: the host not heard since this copy went apart (%lld ms quiet), and the check-in says gone\n", quiet);
    coop::TransitionLeave(coop::LeaveWhy::Silent, coop::Side::Alone, CopyBit(g_silent.host), "SilentApartTick"); // (coop-v04-steps)
}

// coop-p3close (the 3-copy close row red 1 run in 3 on PC-02: player 1's exit joined netplay's threads and tore the game down before its Leave
// went, ~900 ms quiet; his joiners went apart from his silence at 750 ms, and the Leave the control channel then delivered was dropped as a
// word of a link that is down, its datagram only "heard again": both joiners waited for a merge with a closed game, "Waiting for Player 1"):
// the host's Leave under the link this copy went apart from is his close's word, read as a linked copy reads it (drop-detect-probe: the
// close notice wins over the silence). Every joiner alike (players 2-6: the joiner's silent apart). Not a split's Leave (its tick: the pair
// plays on apart) nor a given-up catch-up's. DC_NETPLAY_MUTATE=silent_apart_leave_unread (twin): dropped, as before.
// coop-redsB (that close row red on PC-02, 12-21): any word of his before that Leave (one beat, his network back 20 ms before he closed) was
// "heard again", and the Leave after it dropped: nobody was told he left. Till this copy links back with him (g_silent_relink) his close's word
// is still read. DC_NETPLAY_MUTATE=leave_after_heard_again_unread (twin): dropped, as before.
bool SilentApartLeaveHeard(PeerIx px, std::uint32_t session, const void *data) {
    const bool heard_again = !g_silent.on && !g_link.up && g_silent_relink != std::chrono::steady_clock::time_point{} && !NetplayMutated("leave_after_heard_again_unread");

    if ((!g_silent.on && !heard_again) || g_silent.gone || px != RootPeer() || NetplayMutated("silent_apart_leave_unread")) {
        return false;
    }
    Busy leave;

    std::memcpy(&leave, data, sizeof leave);
    const std::uint32_t word = leave.unused;

    // (a joiner's peer 0 is the host: his Leave, under the link it went apart from)
    if (session == 0 || session != LinkPeer(px).last_peer_session || (word & kCatchBit) != 0 || word == kLeaveGaveUp || word == kLeaveWentOn) {
        std::fprintf(stderr, "netplay: a Leave heard apart from the host's silence, not his close's (session %08x, the link's %08x, player %u, word %08x)\n",
                     (unsigned) session, (unsigned) LinkPeer(px).last_peer_session, (unsigned) leave.player, (unsigned) word);
        return false;
    }
    if (heard_again) { // (apart from his silence as before that word: SilentApartTick names him left)
        g_silent = SilentApart{};
        g_silent.on = true;
        g_silent.host = coop::kHost; // (a joiner's link: the host's)
        g_silent.began = g_silent.quiet_from = g_silent_relink;
    }
    g_silent.left = true;
    g_silent.left_word = word;
    return true;
}

// coop-v04-steps: the silent apart's notice step on its own copy apart (SilentApartTick): the silent host named gone.
static bool SilentHostGone(const coop::Transition &t) {
    return t.why == (std::uint8_t) coop::LeaveWhy::Silent && t.side == coop::Side::Alone && t.gone == coop::LeavePart::Whole;
}

// (its session step: the gone host's link's session forgotten, coop-netrejoin above)
static void SilentHostGoneSession(const coop::Transition &t) {
    if (!SilentHostGone(t)) {
        return;
    }
    coop::StepDid();
    if (JoinerForgetsGoneHost()) {
        LinkPeer(RootPeer()).last_peer_session = 0; // (a joiner's peer 0: the host)
    }
}
COOP_STEP(Leave, Session, SilentHostGoneSession);

static void SilentHostGoneNotice(const coop::Transition &t) {
    if (!SilentHostGone(t)) {
        return;
    }
    coop::StepDid();
    for (const coop::PlayerNum p : coop::Players()) {
        if ((t.players & CopyBit(p)) != 0) {
            const int host = p.slot() + 1; // (the players' int: the notice's and the split's)

            SetPlayerNotice(host, NetplayShownName(g_silent.host) + " has left", kRowLeftGame);
            SplitPlayerGone(host, "not heard since this copy went apart, and the check-in says gone", false, true); // (coop-panedropback: a joiner's own word of its host)
        }
    }
}
COOP_STEP(Leave, Notice, SilentHostGoneNotice);

// coop-v04-steps (slice 1): a leave on this copy alone (Side::Alone) of a player gone from its link (Close: its Leave, its Quit Game or its
// drop; NetplayPeerGoneApart: its word while apart): its steps below read the site's facts here, set around the transition by LeaveAlone
// and cleared after (none under way: cx null).
static AloneLeave g_alone;
COOP_LOCAL(g_alone, "this copy's link: the alone leave under way (its steps read it, set around the transition)");

void LeaveAlone(const AloneLeave &a, bool quit, std::uint8_t players, const char *site) {
    CountedOut(players); // coop-missedstop
    g_alone = a;
    coop::TransitionLeave(quit ? coop::LeaveWhy::Quit : coop::LeaveWhy::Drop, coop::Side::Alone, players, site, coop::LeavePart::Link);
    g_alone = AloneLeave{};
}

static bool AloneGone(const coop::Transition &t) {
    return g_alone.cx != nullptr && t.kind == coop::StepKind::Leave && t.side == coop::Side::Alone &&
           (t.why == (std::uint8_t) coop::LeaveWhy::Drop || t.why == (std::uint8_t) coop::LeaveWhy::Quit);
}

// coop-v03pt2-chests2: the gone player's opening ends here, any player (the game's player 1 too) and any going (a drop as a Leave): no end
// command of theirs comes now, and this copy plays on alone (nothing to keep alike).
static void AloneOpener(const coop::Transition &t) {
    if (!AloneGone(t)) {
        return;
    }
    coop::StepDid();
    if (!g_alone.opener) {
        return;
    }
    for (const coop::PlayerNum p : coop::Players()) {
        if ((t.players & CopyBit(p)) != 0) {
            coop::PresentPlayerGone(p.slot() + 1, g_alone.why); // (the opener's numbers)
        }
    }
}
COOP_STEP(Leave, Opener, AloneOpener);

// coop-rejoin: a gone joiner's per-player tables (Close: before the floor's checkpoint, after its leave).
static void AloneForget(const coop::Transition &t) {
    if (!AloneGone(t)) {
        return;
    }
    coop::StepDid();
    if (!g_alone.forget) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            coop::PlayerForget(p);
            // (coop-staleperson: their place too, where they said they left. One whose line only dropped keeps the last one: they may come back, and
            // the keys of the floor they were on stay for them, CoopWorldsOthersOnFloor)
            if (t.why == (std::uint8_t) coop::LeaveWhy::Quit) {
                CoopWorldsPlaceForget(p, true);
            }
        }
    }
}
COOP_STEP(Leave, Forget, AloneForget);

// coop-quitgone: a player's word they are gone (its Leave or Quit Game; apart, "quit" or "closed their game") is as their Quit Game
// (ApplyQuit): their member is free (this copy plays on alone: no other copy to keep alike). A drop (no word) keeps it for their return.
// And (same rules as a star joiner's drop, StarDrop) the host's lobby frees their seat, kept for its player to take back while free (a
// Quit Game's outright). The sites' twins (leave_as_drop, pair_drop_seat_kept, apart_gone_kept) decide quit and seat there, as before.
static void AloneMember(const coop::Transition &t) {
    if (!AloneGone(t)) {
        return;
    }
    coop::StepDid();
    for (const coop::PlayerNum p : coop::Players()) {
        if ((t.players & CopyBit(p)) == 0) {
            continue;
        }
        if (t.why == (std::uint8_t) coop::LeaveWhy::Quit) {
            g_quit_out |= CopyBit(p);
            ReleaseGoneMember(*g_alone.cx, p, g_alone.release_how);
        }
        if (g_alone.seat && g_link.player.host()) {
            coop::lobby::SeatFreed(p.slot() + 1, g_alone.seat_keep, g_alone.why); // (the lobby's numbers)
        }
    }
}
COOP_STEP(Leave, Member, AloneMember);

// The session: a player gone while this copy was apart from it already (NetplayPeerGoneApart: no link to close) is a drop's from here, as
// a link's close leaves it. A close's own session is its LinkDown part's (CloseSession).
static void AloneSession(const coop::Transition &t) {
    if (!AloneGone(t)) {
        return;
    }
    coop::StepDid();
    if (g_alone.apart_dropped && NetSessionNow() == NetSession::Apart) {
        NetSessionTo(NetSession::Dropped, g_alone.why);
    }
}
COOP_STEP(Leave, Session, AloneSession);

// The players told: the link's own word (its Leave, or its drop detection).
static void AloneNotice(const coop::Transition &t) {
    if (!AloneGone(t)) {
        return;
    }
    coop::StepDid();
    const PeerIx px = g_alone.px;

    for (const coop::PlayerNum p : coop::Players()) {
        if ((t.players & CopyBit(p)) != 0) {
            SetPlayerNotice((int) LinkPeer(px).peer_hello.player, PeerName(px, LinkPeer(px).peer_hello) + " has left", kRowLeftGame);
            SplitPlayerGone(p.slot() + 1, g_alone.why, PeerSaidLeave(LinkPeer(px)), !g_link.player.host()); // coop-splitscreen (the split's numbers; coop-panedropback: a joiner's own word of its host)
        }
    }
}
COOP_STEP(Leave, Notice, AloneNotice);

// coop-v04-steps (the hold step): a copy out of its lockstep carries no hold of it: every seat's hold, the held ticks and the play-on record end
// (HoldReset). The one place the holds end with a link (item 10's cleanup: Close reset them by hand at its start): every close's LinkDown part
// runs this once its link is down (a silence's apart and a group's end too, which run no other leave), and every leave of this copy's own
// (a split's going or pair side, a drop, a quit, a catch-up's leaver, a merge that did not hold) runs it again, its link down. Nothing of a
// close reads a hold between its start and its LinkDown part (its words, its Link part's steps, CommandsEnd). A copy whose link stays up
// through its leave keeps its holds: the host that goes apart relaying its joiners' group (NetplayStarHostLeaves) holds their seats still,
// and a link that came up again before a late leave ran (a merge that did not hold, the next merge a tick after) is the new link's.
static void LeaveHold(const coop::Transition &) {
    coop::StepDid(); // (a link still up keeps its holds: decided here)
    if (!g_link.up) {
        HoldReset();
    }
}
COOP_STEP(Leave, Hold, LeaveHold);

// coop-v04-steps (slice 5): every close of this copy's link is a leave of its own parts (coop_steps.hpp LeavePart): Link where the close
// tells the players (a gone player's leave, LeaveAlone; a silence's apart: the silent player's opening ends; a split's: the area's notice),
// then LinkDown once the link is down: the meeting forgotten and the session's state. Their steps read the close under way (g_close). The
// session's changes, the meeting's forget and a link's session forgotten were written by hand in Close, in its callers before it and in
// CloseGroupOver, and a host-less group's end on the copy relaying it (no player of the link gone, this copy apart already) ran no leave
// at all: "the link down with no leave transition" (test_hubload's players 3 and 4 beside a quit).
struct LinkClose {
    const CatchRef *cx = nullptr; // (none under way: null)
    PeerIx          px = PeerIx::Zero();
    const char     *why = "";
    int             gone = 0;             // the player whose link this is (the wire's number)
    bool            apart_session = false; // Session: Apart (a split's, a group's end), else Dropped from Linked or Rejoining
    const char     *apart_why = "";
    bool            forget = false;       // Session: the link's session forgotten: its next link is taken
};
static LinkClose g_close;
COOP_LOCAL(g_close, "this copy's link: the close under way (its steps read it, set around its transitions)");

static bool CloseSteps(const coop::Transition &t, coop::LeavePart part) {
    return g_close.cx != nullptr && t.kind == coop::StepKind::Leave && t.gone == part;
}

// (coop-hostsilent: apart by a silence, no end command of theirs comes either: its opening ends, as a gone player's)
static void CloseSilentOpener(const coop::Transition &t) {
    if (!CloseSteps(t, coop::LeavePart::Link) || t.why != (std::uint8_t) coop::LeaveWhy::Silent) {
        return;
    }
    coop::StepDid();
    coop::PresentPlayerGone(g_close.gone, g_close.why);
}
COOP_STEP(Leave, Opener, CloseSilentOpener);

// (a split's close: the area's notice, the player who left named, g_apart_mover)
static void CloseAreaNotice(const coop::Transition &t) {
    if (!CloseSteps(t, coop::LeavePart::Link) || (t.why != (std::uint8_t) coop::LeaveWhy::Split && t.why != (std::uint8_t) coop::LeaveWhy::CatchUp)) {
        return;
    }
    coop::StepDid();
    SetAreaNotice(AreaNotice(*g_close.cx, g_close.px, false, g_apart_mover));
}
COOP_STEP(Leave, Notice, CloseAreaNotice);

static void CloseMeeting(const coop::Transition &t) {
    if (!CloseSteps(t, coop::LeavePart::LinkDown)) {
        return;
    }
    coop::StepDid();
    MeetForget(); // coop-zonegroups
}
COOP_STEP(Leave, Meeting, CloseMeeting);

static void CloseSession(const coop::Transition &t) {
    if (!CloseSteps(t, coop::LeavePart::LinkDown)) {
        return;
    }
    coop::StepDid();
    if (g_close.forget) {
        LinkPeer(g_close.px).last_peer_session = 0;
    }
    if (g_close.apart_session) { // coop-session: a split's (NetplayGoApart), a group's end (coop-pt4-p2drop), the other went on (coop-zonegroups)
        NetSessionTo(NetSession::Apart, g_close.apart_why);
    }
    if (NetSessionNow() == NetSession::Linked || NetSessionNow() == NetSession::Rejoining) {
        NetSessionTo(NetSession::Dropped, g_close.why);
    }
}
COOP_STEP(Leave, Session, CloseSession);

void Close(const CatchRef &cx, PeerIx px, const char *why, const CloseHow &how) {
    // (coop-zonegroups: the other's word that its player went on to another place mid-merge: both play on apart, as a group's end)
    const bool went_on = LinkPeer(px).peer_gave_up && LinkPeer(px).peer_went_on;
    const bool group_over = g_closing_group_over || went_on; // coop-pt4-p2drop
    const bool silent = g_closing_silent;                     // coop-hostsilent
    const bool split = how.apart_why != nullptr;              // (NetplayGoApart's close: why is "went apart (...)")
    const bool apart = group_over || silent || std::strncmp(why, "went apart", 10) == 0;

    g_closing_group_over = false;
    g_closing_silent = false;
    g_silent_zone = SilentZone{};
    if (silent) { // coop-blipcatchup
        CoopWorldsHereZone(&g_silent_zone.mode, &g_silent_zone.map, &g_silent_zone.floor);
    }
    coop::StepsSeen(coop::StepKind::Leave, "the link down"); // coop-v04-steps (the check's (b))
    SayGaveUp(cx, px, group_over); // coop-catchupdrop: under this link's session, before the new one below
    StarJoinsSayGaveUp(); // coop-joingiveup: and to each joiner this copy serves beside its lockstep
    JoinLoadNoteDrop(px, apart); // coop-joinload: the rejoin exception's floor
    g_went_down = true;
    // coop-quittitle: the host's Leave said its Quit Game ended the session (a copy that missed the quit's tick: still in its
    // catch-up, or the host's last pads lost on the way): this copy goes to the title too, as the quit's tick would take it.
    if (LinkPeer(px).peer_left && LinkPeer(px).peer_ended && !g_quit_title) {
        g_quit_title = true;
        g_quit_ends = true;
        g_quit_tick = -1; // (no quit tick here: the Leave's)
        g_quit_note = "The host quit: the session has ended";
        std::fprintf(stderr, "netplay: quit: the host's Leave says it ended the session (heard at tick %lld): this copy (player %d) goes to the title\n",
                     (long long) g_link.tick, g_link.player.n());
    }
    // coop-savelocal (Jep 11-20, rule 3): the host's Leave says its game reached the ending (a copy that has not reached it on
    // the same tick): this copy goes to its own ending save screen (NetplayTakeRestart: map 1000), whose clear save is its own.
    if (LinkPeer(px).peer_left && LinkPeer(px).peer_ending && !g_ending_taken) {
        g_ending_due = true;
        std::fprintf(stderr, "netplay: ending: the host's Leave says his game reached the ending (heard at tick %lld, this copy in mode %d): this copy "
                             "(player %d) goes to its own ending save screen\n", (long long) g_link.tick, (int) mode, g_link.player.n());
    }
    g_last_close_apart = apart && !NetplayMutated("notice_area_as_link");
    // coop-quitgone: a Leave heard (its game closed, or its Quit Game's Leave), not a split's, is that player's word they are gone, as their
    // Quit Game is (ApplyQuit): their member is free (this copy plays on alone: no other copy to keep alike), before the floor's checkpoint
    // below takes the members. A drop (no word) keeps it for their return. DC_NETPLAY_MUTATE=leave_as_drop (twin): kept, as a drop's, as before.
    const int               gone = (int) LinkPeer(px).peer_hello.player; // (the player whose link this is: the notice's below)
    const coop::MaybePlayer left = coop::PlayerFromWire(gone);
    const std::uint8_t      left_bit = left.has() ? CopyBit(left.get()) : (std::uint8_t) 0;
    const bool              quit = left.has() && !apart && left.joiner() && !NetplayMutated("leave_as_drop") && (LinkPeer(px).peer_left || NetplayPlayerQuit(left));
    // (the close's leave: what kind its parts are)
    const coop::LeaveWhy leave = silent ? coop::LeaveWhy::Silent : group_over ? coop::LeaveWhy::GroupOver : split ? (how.catch_up ? coop::LeaveWhy::CatchUp : coop::LeaveWhy::Split)
                                 : quit ? coop::LeaveWhy::Quit : coop::LeaveWhy::Drop;

    g_close = LinkClose{};
    g_close.cx = &cx;
    g_close.px = px;
    g_close.why = why;
    g_close.gone = gone;
    g_close.apart_session = group_over || split;
    g_close.apart_why = split ? how.apart_why : why;
    // coop-netrejoin (R2): a joiner whose host it dropped forgets that link's session (JoinerForgetsGoneHost)
    g_close.forget = how.forget || (!apart && !LinkPeer(px).peer_left && !g_link.player.host() && JoinerForgetsGoneHost());
    if (silent) {
        coop::TransitionLeave(leave, coop::Side::Alone, left_bit, "Close", coop::LeavePart::Link);
    }
    if (g_last_close_apart) {
        if (!group_over && !silent) {
            coop::TransitionLeave(leave, coop::Side::Alone, g_apart_mover.has() ? CopyBit(g_apart_mover.get()) : (std::uint8_t) 0, "Close", coop::LeavePart::Link);
        }
    } else if (left.has()) {
        // coop-v04-steps (slice 1): the other player gone (its Leave, its Quit Game or its drop): one leave on this copy alone, its steps
        // above (AloneOpener, AloneForget, AloneMember, AloneNotice), which read the close under way (g_alone).
        AloneLeave a;

        a.cx = &cx;
        a.px = px;
        a.why = why;
        a.release_how = LinkPeer(px).peer_left ? "its Leave" : "its Quit Game";
        a.opener = a.forget = !apart; // (apart: notice_area_as_link's twin, an apart close told as a link's: its notice and seat only)
        a.seat = !NetplayMutated("pair_drop_seat_kept");
        a.seat_keep = true;
        LeaveAlone(a, quit, left_bit, "Close");
    }
    g_apart_mover = coop::MaybePlayer{};
    // (coop-a3-close: a host-less group's end names nobody: no player of this link went down, its peer 0 (the host's relay, or the host's
    // last pair partner) is no one this copy waits for; every player apart, it listens for whoever links next. It named peer 0's player.
    // DC_NETPLAY_MUTATE=group_over_as_drop (twin, coop-pt4-p2drop's): as before.)
    if (group_over) {
        std::fprintf(stderr, "netplay: link down at tick %lld: %s; every player apart: this copy plays on and listens for its next link\n",
                     (long long) g_link.tick, why);
    } else {
        std::fprintf(stderr, "netplay: link down at tick %lld: %s; this copy plays on alone and waits for player %d\n", (long long) g_link.tick,
                     // sixlint: the link's other end (a link joins two copies)
                     why, LinkPeerPlayer(px).n());
    }
    coop::state::TestPokeRaw(-2); // (tests: DC_COOP_TEST_REGISTRY_POKE=<name>@down)
    CommandsEnd(true); // coop-cmdqueue
    g_link.up = false;
    g_keepalive_on = false;
    g_link.listening = true;
    g_link.closed_session = g_link.session;
    g_link.session = NewSession();
    // (the link is down: its meeting forgotten, its session's state, its holds ended: CloseMeeting, CloseSession, LeaveHold; coop-dropfreeze)
    coop::TransitionLeave(leave, coop::Side::Alone, left_bit, "Close", coop::LeavePart::LinkDown);
    g_close = LinkClose{};
    // The next link (its Hello carries the delay) starts from the least delay and a fresh round trip,
    // not from what this one grew to.
    g_link.delay = g_link.least_delay;
    SlackReset(); // coop-inputdelay2
    LinkPeer(px).rtt_avg_ms = -1.0;
    g_link.hello_due = std::chrono::steady_clock::now();
    if (group_over) {
        std::snprintf(g_link.status, sizeof g_link.status, "Playing apart"); // (coop-a3-close: nobody lost; nobody named)
    } else {
        // sixlint: the pair link's peer (a link joins two copies)
        std::snprintf(g_link.status, sizeof g_link.status, "Link lost: waiting for %s", NetplayShownName(LinkPeerPlayer(px)).c_str()); // (coop-samevote: by name)
    }

    // coop-floorsnap: the host left on a dungeon floor under control (player 2 went apart or dropped) takes a checkpoint
    // there and records on, so player 2 can come back onto this floor by its snapshot (the floor's own start was linked,
    // so it took none). DC_NETPLAY_MUTATE=no_leave_checkpoint (twin): as before.
    // coop-resyncblack (tests): DC_NETPLAY_TEST_STAYER_BUSY=1: the stayer busy as the other leaves (Jep's rc1 run: his swap question up
    // as she left his floor for Norune), so none is taken here; the merge's own place checkpoint (Begin, stayer_floor) is then the one.
    static const bool stayer_busy = TestEnvOn("DC_NETPLAY_TEST_STAYER_BUSY");
    if (stayer_busy && g_link.player.host() && mode == GAME_MODE_DUNGEON) {
        std::fprintf(stderr, "catchup: test: the stayer is busy as the other leaves: no checkpoint on the floor here\n");
    }
    if (g_link.player.host() && mode == GAME_MODE_DUNGEON && CoopPlainPlay() && !stayer_busy && UserStatus != nullptr && CatchupArmed(cx) &&
        !NetplayMutated("no_leave_checkpoint")) {
        g_floor_started = true;
        Checkpoint(cx, px, UserStatus->cur_floor);
    }
}
std::uint32_t      g_prelink_session = 0;
COOP_LOCAL(g_prelink_session, "the link's machinery: the coming link's session");
int                g_prelink_seen = 0; // pieces of the coming link read before it (the test hook's)
COOP_LOCAL(g_prelink_seen, "a test's count (the coming link's pieces)");
bool               g_hello_asked = false; // coop-areacard: a Hello asked for now (NetplayHelloNow), not on the clock
COOP_LOCAL(g_hello_asked, "the link's machinery: a Hello asked for now");
} // namespace netplay_internal
namespace {

// The way to the other copy, from its address: this PC, Tailscale (100.64.0.0/10), a home network, or
// the internet.
const char *PathTo(const std::string &peer) {
    unsigned a = 0, b = 0;

    if (peer.rfind("steam:", 0) == 0) {
        return "steam";
    }

    std::sscanf(peer.c_str(), "%u.%u", &a, &b);

    if (a == 127) {
        return "loopback";
    }

    if (a == 100 && b >= 64 && b < 128) {
        return "tailscale";
    }

    if (a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b < 32)) {
        return "lan";
    }

    return "internet";
}
} // namespace
namespace netplay_internal {

// Twice a second, a line of netplay-diag.jsonl in the save folder: the link's health since the last.
// coop-redsB (test_star's frozen third copy, 12-20: with the disk busy both copies stood 165 and 119 ms in the tick that wrote this line,
// its pads long there): the diagnostics file's lines go through the log's queue, never to the disk on the game's thread.
// DC_NETPLAY_MUTATE=diag_direct (twin): on it, as before.
void DiagWrite(const std::string &line) {
    if (g_link.diag != nullptr) {
        CoopLogFileWrite(g_link.diag, line.data(), line.size(), NetplayMutated("diag_direct"));
    }
}

void Diagnose(PeerIx px) {
    auto now = std::chrono::steady_clock::now();

    if (g_link.diag == nullptr || now < g_link.diag_due) {
        return;
    }

    g_link.diag_due = now + std::chrono::milliseconds(500);

    double seconds = std::chrono::duration<double>(now - g_link.rate_at).count();

    if (g_link.rate_tick > 0 && seconds > 0.0) {
        g_link.tick_rate = (double) (g_link.tick - g_link.rate_tick) / seconds;
    }

    g_link.rate_tick = g_link.tick;
    g_link.rate_at = now;

    long long sent = 0;
    long long dropped = 0;

    NetSocketCounts(sent, dropped);

    // Inputs take a one-way trip (half the round trip) and must be there by their tick.
    double tick_ms = 1000.0 / dc::platform::ConfigGet().tick_rate;
    int    suggest = LinkPeer(px).rtt_avg_ms < 0.0 ? -1 : (int) std::ceil(LinkPeer(px).rtt_avg_ms / 2.0 / tick_ms) + 1;

    // coop-six wave 3 (T12): and each peer's own (peer 0's are the line's own fields above, as before; a star host lists a
    // line part per joiner), as "peers":[{"peer":0,"player":2,"path":...,"rtt_ms":...,"rtt_avg_ms":...,"resends":...,"received":...}].
    std::string peers;

    for (int k = 0; k < kNetSocketPeers; k++) {
        const Peer &p = g_link.peers[k];
        // sixlint: the link's other end (a link joins two copies)
        const int   who = p.player.n(); // (coop-playerno-a3: every peer by its own name; peer 0's too)

        if (who == 0) {
            continue;
        }
        char part[256];
        std::snprintf(part, sizeof part, "%s{\"peer\":%d,\"player\":%d,\"path\":\"%s\",\"rtt_ms\":%.1f,\"rtt_avg_ms\":%.1f,\"resends\":%lld,\"received\":%lld}",
                      peers.empty() ? "" : ",", k, who, PathTo(NetSocketLearnsPeer() || k != 0 ? std::string(NetSocketPeerTextOf(k)) : Settings().peer),
                      p.rtt_ms, p.rtt_avg_ms, p.resends, p.received);
        peers += part;
    }

    char line[640];
    std::snprintf(line, sizeof line,
                 "{\"t\":%.1f,\"tick\":%lld,\"player\":%d,\"path\":\"%s\",\"delay\":%d,\"suggest_delay\":%d,\"rtt_ms\":%.1f,"
                 "\"rtt_avg_ms\":%.1f,\"stalls\":%lld,\"stall_ms\":%.1f,\"stall_max_ms\":%.1f,\"resends\":%lld,\"sent\":%lld,"
                 "\"received\":%lld,\"dropped_injected\":%lld,\"resyncs\":%d,\"desync\":%s,\"ticks_per_s\":%.1f,\"adaptive\":%s,\"peers\":[",
                 std::chrono::duration<double>(now - g_link.epoch).count(), (long long) g_link.tick, g_link.player.n(),
                 PathTo(NetSocketLearnsPeer() ? std::string(NetSocketPeerTextOf(px.k())) : Settings().peer), g_link.delay, suggest, LinkPeer(px).rtt_ms, LinkPeer(px).rtt_avg_ms, g_link.stalls,
                 g_link.stall_ms, g_link.stall_max_ms, LinkPeer(px).resends, sent, LinkPeer(px).received, dropped, g_link.resyncs,
                 g_link.desync_tick >= 0 ? "true" : "false", g_link.tick_rate, g_link.adaptive ? "true" : "false");
    DiagWrite(line + peers + "]}\n");
    g_link.stall_max_ms = 0.0;
}
} // namespace netplay_internal
namespace {

// coop-georamaload: her join by her state, his Toan where his Hello says he walks in this town's outside: his copy may have
// walked about the town since its arrival (the join waited for her Georama).
bool HelloStand(PeerIx px, float *toan, float *yaw) {
    if (LinkPeer(px).peer_hello.has_stand == 0 || LinkPeer(px).peer_hello.stand_map != MapNo || EdInteriorFlag != 0) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        toan[i] = LinkPeer(px).peer_hello.stand_pos[i];
    }
    *yaw = LinkPeer(px).peer_hello.stand_yaw;
    std::fprintf(stderr, "catchup: her merge: Toan where his copy last said he walks (%.0f %.0f %.0f)\n", toan[0], toan[1], toan[2]);
    return true;
}

// A new link with the other copy, whose Hello has come: the two must agree (netplay_hello.hpp); the
// joiner takes the host's input delay; the link starts from tick 0, and unless both copies are fresh
// at one state the host sends its own first (a resync on tick delay + 30, NetplayTakeRestart).
// coop-stayerhello (x-floor-join-visuals, x-floor-join-reverse-latefall): the merge's source as one copy decides it: 1 the
// host's state, 2 player 2 stayed (her state), 3 player 1 stayed (his, player 2 arriving). Each copy decided alone, by its
// own bit as its last Hello gave it and the other's last Hello: a bit that changed with a Hello in flight left them on two
// sources (the host's said 1 and now 0, hers 1: a tie on her copy, hers on his). Now the host decides, by its bit as it is
// at the link and her last Hello, and says so in the Hello it links with (link_source); the joiner links only on that Hello
// (Listen) and takes its word.
// coop-six wave 3 (T6): the word names players, not roles: the source's player number and whether it is a stayer's merge (the
// old 2 is source 2, a stayer; 3 is source 1, a stayer; 1 is source 1, none). The arriver is the link's other end.
int StayerNow(PeerIx px); // (below)

struct MergeSource {
    coop::PlayerNum source = coop::kHost; // the player whose state the merge goes by
    bool stayer = false; // it stayed in the zone and the link's other end arrives (catches up behind its door's fade)
};

// The end of this link (this copy's player and its peer's: a link has two ends, a star's too) that is not `player`.
coop::MaybePlayer LinkOtherEnd(PeerIx px, coop::PlayerNum player) {
    return g_link.player != player ? g_link.player : MeetOther().has() ? MeetOther() : LinkPeerPlayer(px);
}

// The one that arrives at a stayer's merge: the link's end that is not the source.
coop::MaybePlayer MergeArriver(PeerIx px, const MergeSource &merge) {
    return LinkOtherEnd(px, merge.source);
}

MergeSource MergeSourceWord(PeerIx px, const NetplayHello &mine) {

    // coop-loadpull: the merge after player 1's load apart goes by his state wherever either copy was first, whatever stayer
    // bit a Hello carries (both copies know of the load before either is ready for it: CoopWorldsLoadPull).
    if (CoopWorldsLoadPull()) {
        return MergeSource{};
    }

    const NetplayHello &host = LinkPeer(px).peer_hello;

    if (const coop::MaybePlayer said = coop::PlayerFromWire(host.link_source); !g_link.player.host() && said.has()) {
        return MergeSource{said.get(), host.link_stayer != 0};
    }

    // coop-bliphitch (no hitches; merge-no-wait): a merge back from a silence in the zone the link went down in is no one's arrival: nobody
    // moved, so the host stayed and the copy that was silent catches up in place by his state. It went by the arrival order (ThereBefore),
    // which at a boot in one place is the race of the copies' first There words: player 2 numbered first, his copy took her 8 MB state set
    // in one tick (an 80 ms apply, 70-85 ms ticks on the host's screen). DC_NETPLAY_MUTATE=blip_source_by_order (twin): by the order, as before.
    if (g_link.player.host() && SilentBackInPlace() && StayerMergeOn(px) && !NetplayMutated("blip_source_by_order")) {
        std::fprintf(stderr, "netplay: blip: the merge back from a silence in its zone goes by this copy's state (the host stayed), the other catches up\n");
        return MergeSource{coop::kHost, true};
    }
    const int stay = g_link.player.host() ? StayerNow(px) : (int) mine.stayer;

    if (stay == (int) LinkPeer(px).peer_hello.stayer || !StayerMergeOn(px)) {
        return MergeSource{};
    }
    // (this copy stayed: its own player's state; else the other's)
    const coop::MaybePlayer source = stay != 0 ? g_link.player : LinkPeerPlayer(px);

    return source.has() ? MergeSource{source.get(), true} : MergeSource{};
}

// coop-playseatfree (Jep's 11-23 playtest: a refused joiner sat on its title, saying nothing): a joiner whose link the host's Hello refuses
// (another build, release, disc or language; differing shared settings are taken from the host, never refused here) gives up its join,
// and its title says why for 30 s ("Can't join: ..."), as a given-up join's note does. DC_NETPLAY_MUTATE=join_refusal_quiet (twin): it
// keeps listening, its title saying nothing, as before.
// coop-refusedpane (Jep 12-03: a black split window for a minute, then player 2 in a town that takes none of her presses): a seat's window on
// this PC (HandedWindow) has no title to say it on, and rejoined to be refused again. Its refusal is final (every seat's copy is the host's exe,
// disc and mods): it joins no more and its window is black with the reason (ArrivalHoldNow, SplitRefusedFrame), in a split pane as in a window of
// its own. DC_NETPLAY_MUTATE=refused_seat_plays (twin): as before.
void JoinRefusedHere(PeerIx px, const std::string &refusal) {
    if (g_link.player.host() || g_link.up || NetplayMutated("join_refusal_quiet")) {
        return;
    }
    const std::string note = "Can't join: " + refusal;

    JoinGiveUp(px, "refused by the host's game", note.c_str());
    if (HandedWindow() && g_links_up == 0 && g_sessions_over == 0 && !NetplayMutated("refused_seat_plays")) {
        g_seat_refused = note;
    }
}

// coop-playerno-a3 (Jep 12-02: tonight's drops named "peer 0" as player 2): the player at this link's other end is the one its Hello names.
// The peer's name (Open's for peer 0, a star host's by a joiner's first Hello) gives way to it, so Close, the drop, the pair partner and
// the merge's ends all name that player. A Hello naming no player 1-6 keeps the peer's name (none: the first joiner's seat, logged).
coop::PlayerNum PeerNamedByHello(PeerIx px) {
    const coop::MaybePlayer said = coop::PlayerFromWire((int) LinkPeer(px).peer_hello.player);

    if (said.has() && said != LinkPeer(px).player) {
        std::fprintf(stderr, "netplay: peer %d's Hello says player %d (it was named player %d): the link names player %d\n", px.k(), said.n(),
                     LinkPeer(px).player.n(), said.n());
        LinkPeer(px).player = said;
    }
    if (LinkPeer(px).player.none()) {
        std::fprintf(stderr, "netplay: peer %d names no player: the link takes it as the first joiner's seat\n", px.k());
        LinkPeer(px).player = g_link.player.host() ? coop::MaybePlayer{FirstJoinerSeat()} : coop::MaybePlayer{coop::kHost};
    }
    return LinkPeer(px).player.get();
}

// lone (coop-zonegroups, NetplayMeet): the host apart, no copy at the other end to play with: his link opens to pass a group's datagrams on,
// his own play as it is.
// coop-v04-lonejoin (3+3 back to town: player 2's join given up at link tick 630, '02 never started'): who decides a link's start (its input
// delay, coop-v04-firsttick) is the lower player of its two ends, as the link's own table has it (GroupsMake, "the link's start", made later in
// Begin). Leads() read before that is the table this copy had before the link: player 2 led the group {2..6} of player 1's split, kept apart,
// so at the relink both copies 'led': the host started at its trip's delay 30, player 2 at its own 2 and never took the host's, and waited for
// player 1's tick 162 (stamped 190) while the host played on, player 2 at rest, till its lone join was given up. Both ends compute this alike.
// DC_NETPLAY_MUTATE=start_leads_stale (twin): Leads(), as before.
bool LeadsLinkStart(coop::MaybePlayer other) {
    if (NetplayMutated("start_leads_stale")) {
        return Leads();
    }
    for (const coop::PlayerNum p : coop::Players()) { // (the lower of the two: the first of them in the players' order)
        if (other.has() && other == p) {
            return false;
        }
        if (g_link.player == p) {
            return other.has() || g_link.player.host();
        }
    }
    return false;
}

// coop-v04-steps (slice 4): a link's start on this copy is a return's (ReturnPart::Links): a merge back, a new copy of the other player
// (Rejoin), a player's first link (LateJoin). Its steps read the site's facts here, set around the transition by Begin and cleared after.
struct LinkReturn {
    bool   on = false;
    PeerIx px = RootPeer();
    bool   lone = false;  // (the host alone, relaying its group: nobody comes back)
    bool   merge = false; // (the last link ended apart: this one is a merge, the area's notice)
    // (the host's link of a joiner past the pair, ReturnPart::StarLinks: what its two sites differ by, as they did by hand)
    bool   star = false;
    bool   seat = true;      // Member: the joiner's seat and member taken in the host's lobby (a player back keeps its own; BeginStar took none)
    int    seat_player = 0;  // (the lobby's number of it)
    bool   quit_back = true; // Member: the player is no longer one who quit (StarJoinStart never cleared it: a lead, matrix S15)
    bool   pane = true;      // Member: its split pane shows its play again (StarJoinStart: its join's load did)
    int    pane_player = 0;
};
LinkReturn g_link_return;
COOP_LOCAL(g_link_return, "this copy's link: its start's return under way (its steps read it, set around the transition)");

bool LinkSteps(const coop::Transition &t) {
    return g_link_return.on && t.kind == coop::StepKind::Return && (t.back == coop::ReturnPart::Links || t.back == coop::ReturnPart::StarLinks);
}

// The member step: the players of this link are back (coop-quitgone), the joiner's seat and member the host's lobby's (coop-lobby, plan
// 4.5; coop-soak3seat: its player's seat, 0 unnamed), its split pane shows its play again.
void LinkMember(const coop::Transition &t) {
    if (!LinkSteps(t)) {
        return;
    }
    const PeerIx px = g_link_return.px;

    // coop-rejointwin: the link's own players, by the return and this copy, not by its lockstep's set alone: a pair's catch-up empties that set till
    // J (Begin, MembersBegin(0)), so a player 2 who quit and joined again stayed one who quit on player 1's copy for the whole link. Their body was
    // placed beside player 1 again on that copy alone at J (StepPresence; OUT OF SYNC once he had walked), and a later drop was a second quit,
    // their member freed. DC_NETPLAY_MUTATE=quit_mark_kept (twin): by the set alone, as before.
    if (g_link_return.quit_back) {
        const std::uint8_t pair = NetplayMutated("quit_mark_kept") ? (std::uint8_t) 0 : (std::uint8_t) (t.players | CopyBit(g_link.player));

        g_quit_out &= (std::uint8_t) ~(g_link_return.star ? t.players : (std::uint8_t) (MembersNow() | pair));
    }
    if (g_link_return.star ? g_link_return.seat : g_link.player.host() && !g_link_return.lone) {
        coop::lobby::LateJoin(LinkPeer(px).peer_hello.player_id, g_link_return.star ? g_link_return.seat_player : LinkPeer(px).player.n());
    }
    // coop-v03pt2-g1 (Jep's v0.3 playtest 2, report 19: player 2 quit her split pane, came back through his in-game lobby, and her new pane
    // showed PLAYER 2 DISCONNECTED for good): a player's split drop and Leave bits, set as it went (SplitPlayerGone), were cleared by a
    // join-as-load alone (JoinLoadHostAnswers); a link by the host's state or a catch-up left them, so the window owner took the new pane's
    // player as dropped at once. Every link clears its peer's bits (players 3-6: their star link). A leave/rejoin path that did not finish.
    // DC_NETPLAY_MUTATE=split_back_on_load_only (twin): as before.
    if (g_link_return.pane && !NetplayMutated("split_back_on_load_only")) {
        SplitPlayerBack(g_link_return.star ? g_link_return.pane_player : (int) LinkPeer(px).peer_hello.player);
    }
    coop::StepDid();
}
COOP_STEP(Return, Member, LinkMember);

// The session step: the other copy's session is the one this copy is linked with (its next Hello under another is a new link's), and
// this copy's own is Linked (coop-session).
void LinkSession(const coop::Transition &t) {
    if (!LinkSteps(t)) {
        return;
    }
    const PeerIx px = g_link_return.px;

    LinkPeer(px).last_peer_session = LinkPeer(px).peer_hello.session;
    if (!g_link_return.star) { // (a star link is beside the host's own session: it stays as it is)
        NetSessionTo(NetSession::Linked, g_links_up == 1 ? "the first link" : "linked again");
    }
    coop::StepDid();
}
COOP_STEP(Return, Session, LinkSession);

// The notice step: the players told. A merge: the area's notice (coop-uinotice); else the player's join.
void LinkNotice(const coop::Transition &t) {
    if (!LinkSteps(t)) {
        return;
    }
    const PeerIx px = g_link_return.px;

    if (g_link_return.lone) {
        // (nobody came back)
    } else if (g_link_return.merge) {
        // the arriver at a stayer's merge (the link's end that was not there first); the host's state at a plain link says neither
        // (coop-blipcatchup, DC_NETPLAY_MUTATE=blip_merge_notice (twin): a merge back from a silence in its own zone says nothing)
        if (!SilentMergeQuiet()) {
            SetAreaNotice(AreaNotice(RootCatch(), px, true, g_merge_mover));
        }
    } else {
        SetPlayerNotice((int) LinkPeer(px).peer_hello.player, g_link.player.host() ? PeerName(px, LinkPeer(px).peer_hello) + " has joined" : "Joined " + PeerName(px, LinkPeer(px).peer_hello) + (g_adopt_note.empty() ? "" : ". The host's settings are used: " + g_adopt_note),
                    kRowJoined);
        g_adopt_note.clear();
    }
    coop::StepDid();
}
COOP_STEP(Return, Notice, LinkNotice);

bool Begin(PeerIx px, const NetplayHello &mine, bool lone = false) {
    const coop::PlayerNum peer_player = PeerNamedByHello(px); // (this link's other end, all through Begin: its Hello's player)

    // (coop-zonegroups: a merge with another joiner, passed on by player 1's copy: the set from J is the two of them)
    const std::uint8_t start = LinkPeer(px).peer_hello.start_mode;

    g_link.meet_copies = !g_link.player.host() && (start & kMeet) != 0 ? (std::uint8_t) (start & (kMeet - 1)) : 0;

    // A host told no address answers whoever said Hello: its link Hello. coop-sixseats (the v0.3 setup, three seats on one PC: the third never
    // linked): the lobby's messages share the socket and the host's lobby keeps each one's sender to answer it (HostReceive), so a pane's
    // lobby message between player 2's link Hello and this aimed player 2's link, its catch-up and all, at that pane's copy (seat 3's: it took
    // player 2's catch-up as its own, linked in a session of its own, and the host never star-joined it). Now the sender of the link Hello
    // itself. DC_NETPLAY_MUTATE=link_answers_last (twin): whoever's message came last, as before.
    if (!lone && NetSocketLearnsPeer()) {
        std::fprintf(stderr, "netplay: player %d is at %s\n", peer_player.n(),
                     NetplayMutated("link_answers_last") ? NetSocketAnswerHello() : NetSocketAnswerLinkHello());
    }
    // A NAT code's host found on the LAN (Listen): play goes to where its Hello came from.
    if (const char *lan = NetSocketTakeLanSender()) {
        g_punch.lan = true;
        std::fprintf(stderr, "netplay: nat: linked over the LAN: player %d is at %s\n", peer_player.n(), lan);
    }

    // coop-linkdir: who stayed, as each copy decides the merge's source by it (below): this copy's bit as it links with it, as
    // it is now (a Hello made anew) and as its last Hello from listening said it (-1: none), and the other's.
    NetplayTiming("the merge's direction decided");
    // coop-stayerhello: the merge's source, as the host decides it and tells the joiner in the Hello it links with.
    const MergeSource word = lone ? MergeSource{} : MergeSourceWord(px, mine);
    const int         said_source = g_link.player.host() ? word.source.n() : (int) LinkPeer(px).peer_hello.link_source;
    const bool        said_stayer = g_link.player.host() ? word.stayer : LinkPeer(px).peer_hello.link_stayer != 0;

    std::fprintf(stderr, "netplay: merge direction: this copy (player %d) links saying stayer %d (now %d, its last Hello %d), player %d's Hello says %d, "
                         "the host's word %d%s, this copy goes by %d (the source's player%s)\n",
                 g_link.player.n(), (int) mine.stayer, (int) HelloMake(RootCatch(), px, false).stayer, g_link.sent_hello_set ? (int) g_link.sent_hello.stayer : -1,
                 peer_player.n(), (int) LinkPeer(px).peer_hello.stayer, said_source, said_stayer ? " (a stayer)" : "", word.source.n(),
                 word.stayer ? ", a stayer: the other arrives" : ", no stayer: the host's state");

    std::string refusal = NetplayHelloCompare(mine, LinkPeer(px).peer_hello);
    bool        adopted = false;

    // Settings alone apart: the joiner takes the host's (both copies see the same Hellos, so both know),
    // and the session starts from the host's state, so the game takes them up as the host's place loads.
    if (!refusal.empty() && NetplayHelloSettingsOnly(mine, LinkPeer(px).peer_hello)) {
        if (!g_link.player.host()) {
            NetplayHelloAdopt(LinkPeer(px).peer_hello);
            g_adopt_note = NetplayHelloAdoptNote(mine, LinkPeer(px).peer_hello); // coop-pt1111o: said in the joined notice
            std::fprintf(stderr, "netplay: took the host's settings (%s)\n", refusal.c_str());
        } else {
            std::fprintf(stderr, "netplay: player 2 takes this copy's settings (%s)\n", refusal.c_str());
        }

        refusal.clear();
        adopted = true;
    }

    // coop-v04-firsttick (a 150 ms link: the first ticks after the lobby stood 308 then 188 ms): the link started at the least delay, its round trip
    // unknown till the tick packets' echoes, so each copy's first pads came a round trip late. The leader knows the trip from the Hellos now and
    // starts at the delay it wants (the joiner takes it from the Hello below, as ever), and at a first link holds its tick 0 half the trip after
    // its first packet (StartHold), so both copies play tick 0 at about one moment. DC_NETPLAY_MUTATE=start_trip_unknown (twin): as before.
    g_link.start_hold_ms = 0;
    if (const double trip = StartTripMs(px); !lone && LeadsLinkStart(peer_player) && trip >= 0.0 && g_link.adaptive && !NetplayMutated("start_trip_unknown")) {
        g_link.delay = std::max(g_link.delay, StartTripDelay(trip));
        g_link.start_hold_ms = g_links_up == 0 ? (int) (trip / 2.0) : 0;
        std::fprintf(stderr, "netplay: the link starts at input delay %d ticks (round trip %.0f ms from the Hellos)%s\n", g_link.delay, trip,
                     g_link.start_hold_ms > 0 ? ", tick 0 held half of it" : "");
    }
    // Ours goes out a few more times, so the other copy can say why too, and again with each tick
    // until the other copy's ticks come.
    g_link.my_hello = mine;
    g_link.my_hello.delay = g_link.delay;
    g_link.my_hello.link_source = g_link.player.host() ? (std::uint8_t) word.source.n() : 0;
    g_link.my_hello.link_stayer = g_link.player.host() && word.stayer ? 1 : 0;
    // (coop-stayer36b step 3: the host's pair partner for this link's life: its other end; the joiner takes it below)
    g_link.my_hello.pair_partner = g_link.player.host() ? (std::uint8_t) peer_player.n() : 0;
    // coop-entrwin: a join in a floor's entrance window: the lead (its walk-in role 1) is the merge's source and the walker (2)
    // plays its own entrance at the lockstep. The host decides it from its role and her last Hello's, and says so in the Hello it
    // links with; her copy goes by that word (as by link_source), so both copies play it or neither.
    const coop::MaybePlayer lead = mine.walk_in == 1 && LinkPeer(px).peer_hello.walk_in == 2   ? g_link.player
                                   : mine.walk_in == 2 && LinkPeer(px).peer_hello.walk_in == 1 ? coop::MaybePlayer{peer_player}
                                                                                             : coop::MaybePlayer{};
    const coop::MaybePlayer entrance_word = g_link.player.host() ? (lead == word.source ? LinkOtherEnd(px, word.source) : coop::MaybePlayer{})
                                                                 : coop::PlayerFromWire(LinkPeer(px).peer_hello.entrance_walk);

    g_link.my_hello.entrance_walk = g_link.player.host() ? (std::uint8_t) entrance_word.n() : 0;
    // coop-b4arrive: a pick join (the arriver's own arrival under way as the merge forms, its Hello's arrival_cut): the host decides
    // it from the arriver's Hello (the arriver: the source's other, 1 when her state is the source) and says it in the Hello it links
    // with; her copy goes by that word, so both copies play the cut arrival or neither.
    const coop::MaybePlayer arriver = MergeArriver(px, word);
    const int               cut_said = arriver == g_link.player ? mine.arrival_cut : LinkPeer(px).peer_hello.arrival_cut;

    g_link.cut_word = g_link.player.host() ? (cut_said != 0 ? arriver : coop::MaybePlayer{}) : coop::PlayerFromWire(LinkPeer(px).peer_hello.cut_walk);
    g_link.my_hello.cut_walk = g_link.player.host() ? (std::uint8_t) g_link.cut_word.n() : 0;
    // coop-soakf7: whether the merge is in a floor's opening scene, so nobody walks down at the lockstep: the host's word, from both Hellos, as the
    // cut arrival's above. Each copy went by its own view, and the walk played on one copy alone when its scene began a tick after its link.
    const bool scene_word = LinkPeer(px).peer_hello.floor_scene != 0 || (g_link.player.host() && mine.floor_scene != 0);

    g_link.floor_scene = scene_word;
    g_link.my_hello.floor_scene = g_link.player.host() ? (std::uint8_t) (scene_word ? 1 : 0) : mine.floor_scene;
    if (!g_link.player.host()) { // coop-floorrejoindesync: which of the host's Hellos this link goes by (his link's own, a meeting's, a star join's)
        std::fprintf(stderr, "netplay: this copy links on the host's Hello: start mode %d%s, link stayer %d, cut walk %d, entrance walk %d\n",
                     (int) LinkPeer(px).peer_hello.start_mode, LinkPeer(px).peer_hello.start_mode == kStarBack ? " (a star join's return)" : "",
                     (int) LinkPeer(px).peer_hello.link_stayer, (int) LinkPeer(px).peer_hello.cut_walk, (int) LinkPeer(px).peer_hello.entrance_walk);
    }
    if (mine.arrival_cut != 0 || LinkPeer(px).peer_hello.arrival_cut != 0 || g_link.cut_word.has()) {
        std::fprintf(stderr, "netplay: cut arrival: this copy (player %d) says %d, player %d's Hello %d, the host's word %d\n", g_link.player.n(),
                     (int) mine.arrival_cut, peer_player.n(), (int) LinkPeer(px).peer_hello.arrival_cut, g_link.cut_word.n());
    }
    if (mine.walk_in != 0 || LinkPeer(px).peer_hello.walk_in != 0) {
        std::fprintf(stderr, "netplay: entrance window: this copy (player %d) says %d, player %d's Hello %d, the merge's source %d: %s\n", g_link.player.n(),
                     (int) mine.walk_in, peer_player.n(), (int) LinkPeer(px).peer_hello.walk_in, word.source.n(),
                     entrance_word.has() ? "the walker plays its own entrance at the lockstep" : "no entrance walk (a lead and a walker not both said, or the source not the lead)");
    }

    if (lone) {
        // (nobody links on it)
    } else {
        for (int i = 0; i < 5; i++) {
            LinkSend(px, &g_link.my_hello, sizeof g_link.my_hello);
        }
    }

    if (!refusal.empty()) {
        std::fprintf(stderr, "netplay: link refused: %s\n", refusal.c_str());
        LinkPeer(px).last_peer_session = LinkPeer(px).peer_hello.session;
        // coop-hostdead (third Fable review): player 1's copy skips that session alone and goes on listening; `dead` is a joiner's. Set on his
        // copy too, one joiner of another build ended joining, and coming back, for everyone. DC_NETPLAY_MUTATE=refused_ends_joining (twin): as before.
        if (g_link.player.host() && !NetplayMutated("refused_ends_joining")) {
            return false;
        }
        std::snprintf(g_link.status, sizeof g_link.status, "Link refused: %s", refusal.c_str());
        g_link.dead = !NetplayHelloSameBuild(mine, LinkPeer(px).peer_hello) || LinkPeer(px).peer_hello.protocol != mine.protocol || // coop-buildid
                      !NetplayHelloSameRelease(mine, LinkPeer(px).peer_hello) ||                                               // version-scheme
                      !NetplayHelloRegionsLink(mine, LinkPeer(px).peer_hello);                                                 // release2
        JoinRefusedHere(px, refusal);
        return false;
    }

    if (!LeadsLinkStart(peer_player) && LinkPeer(px).peer_hello.delay != g_link.delay) {
        std::fprintf(stderr, "netplay: input delay %d ticks, the host's\n", LinkPeer(px).peer_hello.delay);
        g_link.delay = LinkPeer(px).peer_hello.delay;
    }
    g_link.begun_delay = g_link.delay;
    StarJoinsForget();

    // A host recording alone (game.netplay_catchup) keeps its tick and its pads' routing and plays on; the joiner catches
    // up to it (Catch). The no_catchup mutation keeps the quiet resync instead. A coop-worlds merge at a dungeon's entrance
    // keeps the resync too: the host's floor play while apart turned on what it heard of the other copy (its exit gate held
    // for it, a hold given up), which its recorded pads cannot replay (w-world-split -Case next-floor -Online; twin
    // DC_WORLDS_MUTATE=catchup_merge). A town merge catches up (w-world-merge-catchup).
    // coop-floorsnap: a floor join (both apart on one floor) catches up by the host's snapshot instead (CoopWorldsFloorJoin,
    // SnapshotJoinOn), so player 2 lands in his floor as he has it.
    const bool          floor_join = CoopWorldsFloorJoin();

    // coop-localfix2 (Jep's 2026-10-26: "if P2 is in the area before P1, wouldnt P1 have to catch up?"): a merge in a town
    // where one copy stayed and the other arrives goes by the stayer's state, the arriving copy catching up behind its own
    // door's fade; both Hellos say who stayed, so both copies decide alike. Else the host's (DC_NETPLAY_MUTATE=host_always_sends).
    g_link.source = word.source;
    g_merge_mover = word.stayer ? arriver : coop::MaybePlayer{};
    if (CoopWorldsLoadPull()) {
        std::fprintf(stderr, "catchup: player 1 loaded a save apart: the merge goes by his state, player 2 takes it where he is (Hellos say stayer %d, %d)\n",
                     (int) mine.stayer, (int) LinkPeer(px).peer_hello.stayer);
    }
    g_link.stayer_merge = false;
    g_link.arriving = false;
    if (word.stayer) {
        g_link.stayer_merge = g_link.source != coop::kHost;
        g_link.arriving = g_link.source != g_link.player;
        RootCatch().s.want = RootCatch().s.want || g_link.stayer_merge; // coop-samedoorfix: her place checkpoint (below) goes by snapshot
        // coop-dungeonjoin: on a floor, the one that was on it first (CoopWorldsFloorFirst); coop-houseenter: or was there
        // first, a building too.
        std::fprintf(stderr, "catchup: player %d stayed in the %s: the merge goes by its state, player %d catches up\n", g_link.source.n(),
                     mode == GAME_MODE_DUNGEON ? "floor (it was there first)" : EdInteriorFlag != 0 ? "building" : "town", CatcherPlayer(px).n());

        // Player 2's copy records from here (a place checkpoint, below): what it kept from its own last catch-up (a replay,
        // spent) is not a recording.
        // coop-stage4 4c: this copy's retail town menu through the merge: the sender's goes on local, before her roles swap; the taker's parks.
        if (mode == GAME_MODE_EDIT) {
            if (SendsState(RootCatch())) {
                CoopScriptMenuRetailToLocal(); // coop-small2: a script's menu opened apart, likewise
                CoopTownMenuRetailToLocal(g_link.player.n());
                coop::WheelOwnRingBack(); // coop-v04-roles P9: her apart ring back in her slot before the set carries it
                if (!g_link.player.host()) {
                    CoopGeoramaHerToOwn(); // (coop-stage4 r4: hers goes on as her own, carried; his as the stayer goes on in the set)
                }
            } else if (TakesState(RootCatch())) {
                CoopTownMenuPark(g_link.player.n());
                CoopGeoramaPark(g_link.player.n());
            }
        }
        if (SendsState(RootCatch()) && !g_link.player.host()) {
            RootCatch().so = Solo{};

            // Her skin (the game's player walking as her) becomes the partner where she stands, Toan where his copy has him:
            // the state the merge goes by is then the pair's, as a merge on the host's makes it.
            float toan[3];
            float yaw = 0.0f;

            // coop-dungeonjoin: on a floor, her member becomes the partner where she stands, his where his copy has him.
            if (mode == GAME_MODE_DUNGEON) {
                if (!CoopWorldsFloorBecomePartner()) {
                    std::fprintf(stderr, "catchup: her floor merge: her member could not become the partner\n");
                }
            } else if (CoopWorldsHerEventCarries() && (CoopWorldsPeerStand(toan, &yaw) || HelloStand(px, toan, &yaw) || CoopTownPreJoinHere(toan, &yaw))) {
                CoopTownSwapDefer(toan, yaw, g_link.player.n()); // coop-stage4 4e part 2: her own talk or event goes on on her skin; the swap at its end
            } else if (!(CoopWorldsPeerStand(toan, &yaw) || HelloStand(px, toan, &yaw) || CoopTownPreJoinHere(toan, &yaw)) || !CoopTownBecomePartner(toan, yaw)) {
                std::fprintf(stderr, "catchup: her merge: player 1's place unknown or no skin here; Toan stays where her skin walked\n");
            }
        }
        // His copy takes hers: its own recording (a checkpoint of its town's arrival) is not what it catches up from.
        // (Her copy taking his too: coop-doublereset's drop below, which this one now makes first; taker_keeps_solo keeps both.)
        if (TakesState(RootCatch()) && !NetplayMutated("taker_keeps_solo")) {
            TakerDropsSolo();
        }
        // coop-cutscenejoin: her arrival on his floor: she is to stand where she came onto it (the floor's entrance), not
        // beside him; his state set, taken after this, carries it to her copy.
        if (SendsState(RootCatch()) && g_link.player.host() && floor_join) {
            CoopWorldsArriverStand(CatcherPlayer(px).n());
        }
    }
    // coop-dungeonjoin: this copy arrived on the other's floor and takes its state: its window stays black until its lockstep
    // (NetplayArrivalHold).
    g_link.floor_arrival = floor_join && TakesState(RootCatch()) && CoopWorldsArrivingOnFloor(10 * 60 * 1000);
    // coop-doublereset: any copy that takes the other's state drops what it kept of its own: her copy, the sender at their
    // last (stayer) merge, still held that merge's place checkpoint, and at her next merge (she followed him into the
    // mayor's house) CatchJoinTick left for it before his checkpoint came: out to Norune from the room (zone RESET), then in
    // again by his door (a second). DC_NETPLAY_MUTATE=taker_keeps_solo (twin): kept, as before.
    if (TakesState(RootCatch()) && !NetplayMutated("taker_keeps_solo")) {
        TakerDropsSolo();
    } else if (TakesState(RootCatch()) && (RootCatch().so.on || !RootCatch().so.checkpoint.empty())) {
        std::fprintf(stderr, "catchup: this copy takes the other's state and keeps its own %scheckpoint (taker_keeps_solo)\n", RootCatch().so.place ? "place " : "");
    }
    const bool          merge = CoopWorldsPairApart() && mode == GAME_MODE_DUNGEON && !CoopWorldsMutated("catchup_merge") && !floor_join;
    NetplayResyncEntranceMerge(merge); // coop-rc2: whether the resync this link may take is this merge's (the floor menu's split skips it)

    // coop-bldgsnap: a town or building merge with no recording here (the last link spent it, and player 2 alone went into a
    // building or out of one while this copy stayed: p2bags, outback) went by the resync, which reloaded the zone on both
    // copies. With snapshots it catches up from a place checkpoint taken now instead, the host's state set going over hers
    // where she stands (if the set is refused, the pads replay from it: the lockstep's checksum then resyncs, as before).
    // DC_NETPLAY_MUTATE=no_place_checkpoint (twin): the resync, as before.
    // coop-dungeonjoin: her floor merge (she was on the floor first) records from a place checkpoint on her floor likewise.
    const bool her_floor = SourceIsJoiner() && mode == GAME_MODE_DUNGEON && floor_join && UserStatus != nullptr;
    // coop-b2join (x-floor-scene2: he went down a gate alone, then she followed into his B2 scene): a join in this copy's floor
    // scene sends from a place checkpoint on that floor too when its own recording is not of it. Off a gate (no mode end)
    // there was none at all, and the link fell back to the resync (her copy reloaded the dungeon, out of the scene).
    const bool scene_send = g_link.source == g_link.player && mode == GAME_MODE_DUNGEON && floor_join && UserStatus != nullptr && CoopWorldsSceneJoining() == 1 &&
                            (!RootCatch().so.on || CheckpointFloor(RootCatch().so.checkpoint) >= 0);

    // coop-resyncblack (Jep's rc1 playtest, 2026-11-13: P2 came back onto his floor a second time and both copies reloaded it by the
    // resync, then her screen stayed black): his floor merge with no recording left (the first merge on the floor spent the one
    // from the floor's start, EnterLockstep) records from a place checkpoint on the floor too, as hers did alone (her_floor), whichever player stayed, so every
    // return to the floor, the first or a later one, catches up without touching the stayer; in a floor scene or event too (the
    // state set waits for its quiet frame, as hers and scene_send's do).
    const bool stayer_floor = mode == GAME_MODE_DUNGEON && floor_join && UserStatus != nullptr;

    // coop-v03pt2-g1 (Jep's v0.3 playtest 2, report 19: player 2 quit, came back through his in-game lobby as a new copy, and the pair
    // went OUT OF SYNC every 180 ticks for good): a copy that came back new (its Hello says it never linked; coop_worlds' fresh rejoin
    // takes the session to Rejoining when it sees it first, but a link may come before that: the session Dropped -> Linked) has
    // nothing of this game but its boot. Neither path took a place checkpoint (the fresh rejoin clears apart, and a pair no longer
    // apart had none), so the link went by the plain resync, which carries the save and the carried parts but none of the co-op
    // modules' shared raw blocks (g_doors, g_town_arena, g_debug_loans, ...: the host's held its play, the new copy's its boot), so
    // every checksum after it parted and every resync left it so. A new copy linking with a copy that linked before joins as any join
    // into a game under way does: by a place checkpoint and the host's state set. Every player 2-6 (a star joiner's join takes its own
    // checkpoint, BeginStar). DC_NETPLAY_MUTATE=rejoin_by_resync (twin): the resync, as before.
    const bool came_new = NetSessionNow() == NetSession::Rejoining || (LinkPeer(px).peer_hello.first_link != 0 && g_links_up >= 1);
    const bool rejoin = came_new && !NetplayMutated("rejoin_by_resync");

    // coop-v03pt2-g1b: in every mode the stayer plays in: on a dungeon floor too (not only her floor merge, floor_join), a new copy
    // lands on his floor by a checkpoint of it and his state set, as stayer_floor's merge does. Before, with no checkpoint left from
    // the drop (he was in a menu or a question as she went: the leave checkpoint takes plain play only), it went by the plain resync
    // and parted at every checksum after. DC_NETPLAY_MUTATE=rejoin_floor_by_resync (twin): the town alone, as before.
    const bool rejoin_floor = rejoin && mode == GAME_MODE_DUNGEON && UserStatus != nullptr && !NetplayMutated("rejoin_floor_by_resync");

    if (rejoin) {
        std::fprintf(stderr, "catchup: player %d came back as a new copy: the link goes by a %s checkpoint and this game's state set\n", peer_player.n(),
                     rejoin_floor ? "floor" : "place");
    }
    if (scene_send && RootCatch().so.on) {
        RootCatch().so = Solo{}; // (a checkpoint of an earlier floor: not where the scene is)
    }
    if (!lone && SendsState(RootCatch()) && !RootCatch().so.on && !RootCatch().so.replay && (CoopWorldsPairApart() || SourceIsJoiner() || rejoin) &&
        (mode == GAME_MODE_EDIT || her_floor || stayer_floor || scene_send || rejoin_floor) &&
        (CoopPlainPlay() || g_link.source != coop::kHost || scene_send || stayer_floor || rejoin_floor) && Catchup(RootCatch()) && SnapshotJoinOn(RootCatch(), px) && SnapshotJoinHere() && !NetplayMutated("no_place_checkpoint") &&
        !NetplayMutated("no_catchup")) {
        Checkpoint(RootCatch(), px, her_floor || stayer_floor || scene_send || rejoin_floor ? UserStatus->cur_floor : -1, false, true);
        if (RootCatch().so.due) {
            RootCatch().so.on = true;
            g_link.tick = 0;
            for (InputPadState &pad : g_link.previous) {
                pad = Neutral();
            }
        }
    }
    // coop-resyncblack (tests): DC_NETPLAY_TEST_HOST_NO_RECORDING=1 (the host): no recording and no place checkpoint, as an
    // earlier merge on this floor left it before stayer_floor (Jep's rc1 run): the merge goes by the resync (x-gate-flow -Spent).
    // coop-rc2 (resyncblack x resyncmenu): once a run, for the first merge only: since resyncmenu the resync lands every player at
    // their own floor menu, where they meet again; spent again there, each merge was a resync landing them apart again, endlessly.
    COOP_LOCAL_FN(test) static bool no_recording_done = false;
    const bool          catch_join = !lone && SendsState(RootCatch()) && RootCatch().so.on && !RootCatch().so.replay && !NetplayMutated("no_catchup") && !merge;
    const std::int64_t  solo_tick = g_link.tick;
    const InputPadState solo_previous[2] = {g_link.previous[0], g_link.previous[1]};

    CatchTakeFresh(RootCatch());
    g_host_sums.clear(); // coop-replaysums: a new link's own
    g_host_sum_parted = false;
    g_host_sum_said = false;
    g_host_sum_command_at = -1;
    RootCatch().s.want = floor_join || g_link.stayer_merge; // coop-samedoorfix: her merge's state set
    // coop-arrivalfull: both copies know a floor join and who takes the state (the source's other), so both play its
    // arrival from the lockstep's first tick.
    // (coop-b1lesson: none for a join in the floor's opening scene: her arrival played before she waited, and the scene goes on.)
    // coop-entrwin: a join in the floor's entrance window plays the walker's own entrance instead (EnterLockstep); the window's join
    // counts as none of the opening scene's here, so both copies agree whatever role each latched (the host's word decides).
    g_link.entrance_walk = floor_join && mode == GAME_MODE_DUNGEON ? entrance_word : coop::MaybePlayer{};
    // (coop-entrance2 rule 3: the walker's gap from the walker's own Hello, so both copies read one number)
    {
        const int gap_byte = g_link.entrance_walk.none() ? 255 : g_link.entrance_walk == g_link.player ? mine.walk_gap : LinkPeer(px).peer_hello.walk_gap;

        g_link.entrance_gap = gap_byte == 255 ? -1 : gap_byte;
    }
    // coop-six6 (C3, the floor rejoin): a player taken back into its group's running lockstep (the host's Hello says kStarBack) is no pair's
    // arriver: its own copy had its arrival apart, and the group's state set has every body where the group has it. The pair's word named
    // the source's other, player 2, and ArrivalStand moved player 2's body on the joiner's copy alone: OUT OF SYNC at its first checksum.
    // DC_NETPLAY_MUTATE=star_back_arrival_walk (twin): the pair's arrival word, as before.
    const bool star_back_link = !g_link.player.host() && LinkPeer(px).peer_hello.start_mode == kStarBack && !NetplayMutated("star_back_arrival_walk");

    if (star_back_link) {
        g_link.entrance_walk = coop::MaybePlayer{};
    }
    // coop-soakf7: DC_NETPLAY_MUTATE=arrival_walk_own_view (twin): by this copy's own view of the scene, as before
    const bool in_scene = NetplayMutated("arrival_walk_own_view") ? CoopWorldsSceneJoining() != 0 && !CoopWorldsSceneJoinIsWalkIn() : scene_word;

    if (floor_join && mode == GAME_MODE_DUNGEON && (mine.floor_scene != 0 || LinkPeer(px).peer_hello.floor_scene != 0)) {
        std::fprintf(stderr, "netplay: floor scene: this copy says %d, the other's Hello %d, the host's word %d\n",
                     (int) mine.floor_scene, (int) LinkPeer(px).peer_hello.floor_scene, scene_word ? 1 : 0);
    }
    g_link.arrival_walk = floor_join && mode == GAME_MODE_DUNGEON && g_link.entrance_walk.none() && !star_back_link && !in_scene
                              ? CatcherPlayer(px) // coop-foldlink: the one catching up walks in (was the source's other of the two)
                              : coop::MaybePlayer{};
    g_link.arrival_cut = g_link.arrival_walk.has() && g_link.cut_word == g_link.arrival_walk; // coop-b4arrive

    if (lone) {
        g_link.entrance_walk = g_link.arrival_walk = coop::MaybePlayer{};
        g_link.arrival_cut = false;
    }
    // A fresh session on tick 0.
    for (Slot &slot : g_link.local) {
        slot.frame = -1;
    }

    for (Slot &slot : LinkPeer(px).remote) {
        slot.frame = -1;
    }

    for (std::int64_t &frame : g_link.sums_frame) {
        frame = -1;
    }

    g_link.tick = 0;
    g_link.first_delay = g_link.delay;
    g_link.stayer = coop::MaybePlayer{}; // coop-mergepads
    SlackReset(); // coop-inputdelay2: a link's start
    g_link.script_delay = g_link.delay;
    g_link.script_read = -1;
    g_link.newest = g_link.delay - 1;
    g_link.last_input = Neutral();
    g_link.shrink_wait = 0;
    LinkPadsRest(true);
    g_link.last_checksum_frame = -1;
    g_link.desync_tick = -1;
    g_link.resync_tick = -1;
    g_link.resynced_at = -1;
    g_link.joined_at = -1;
    g_link.restart_map = -1;
    g_link.load_hold = false;
    LinkPeer(px).peer_ticking = false;
    LinkPeer(px).peer_send_got = false;
    LinkPeer(px).sent_ms = LinkPeer(px).slow_ms = 0; // coop-delayrise
    LinkPeer(px).link_heard = false;
    g_link.listening = false;
    g_link.up = true;
    // coop-six wave 3 (T5): the lockstep's copies: this one and its peer (a star host adds its other joiners, BeginStar; a joiner
    // takes the host's word from its tick packets)
    MembersBegin(g_link.meet_copies != 0 ? g_link.meet_copies : (std::uint8_t) (CopyBit(g_link.player.get()) | (lone ? 0 : CopyBit(peer_player))));
    g_link.catch_copies = 0; // (R1 step 7: a catch-up on this link keeps this set for its J)
    g_link.start_delay = 0; // coop-threefaults
    g_link.start_heard = lone; // (R1 step 3: the host's start set to hear before tick 0, NetplayTick)
    // (coop-stayer36c, part B's group re-forming: the host linking another player than its last pair partner (that one apart elsewhere, the
    // link given to the player in its zone, coop-stayer36b2): the last partner is a player apart from the new group, taken back by StarBack once
    // in its place, as a split of a group marks the leaver (NetplayGoApart leaves a pair's alone). Unmarked, the host read its Hello from town as a
    // new player's join under way, served a catch-up its copy never asked for and gave it up every 30 s. DC_NETPLAY_MUTATE=pair_left_forgotten.)
    // (only a partner this host was linked with: a lone host's first link with player 3 (peerfold's 3-then-2) has no last partner, player 2
    // then a fresh joiner, not one apart)
    if (const coop::MaybePlayer was = g_link.last_partner; !lone && g_link.player.host() && was.joiner() && was != peer_player &&
                                                           PeerOfPlayer(was.get()) >= 0 && !NetplayMutated("pair_left_forgotten")) {
        g_link.star_left |= CopyBit(was.get());
        std::fprintf(stderr, "netplay: star: player %d, this host's last pair partner, is apart from the group the host links with player %d: taken back "
                             "when in its place\n", was.n(), peer_player.n());
    }
    // (coop-stayer36b step 3: the pair partner for this link's life: the host's other end, the joiner itself; a star joiner's is the host's
    // word with its state set)
    // (a joiner: the host's word in the Hello it links with: a star joiner past the pair, linked at the start with no state set, named itself
    // and its bodies parted at the first checksum (test_groups' third=True starts); none said, its own: the pair's joiner)
    if (g_link.player.host() && !lone) {
        g_link.last_partner = peer_player;
    }
    {
        const coop::MaybePlayer said = coop::PlayerFromWire(LinkPeer(px).peer_hello.pair_partner); // (the host's word; none said: this joiner, the pair's)

        g_link.pair_partner = g_link.player.host() ? peer_player : said.joiner() ? said.get() : g_link.player.get();
    }
    // coop-sixregroup: a new link's copies are in no host-less group: one left by this copy's own split was kept, and linked with the host again it
    // took him as that group's relay, apart: his pads were never read, and it was held every few ticks till the link dropped.
    // DC_NETPLAY_MUTATE=hostless_kept (twin): kept, as before.
    if (!NetplayMutated("hostless_kept")) {
        g_link.hostless = 0;
    }
    // coop-v04-apartback: nor is any leave of that group still due on it. The host's word that a member leaves at a tick ahead (an orderly
    // leave, HostlessOutHeard) waits for that tick in g_hostless_out_at; this copy's own split ended its link first (players 2 and 3 each
    // took the gate after player 1: the word for player 2's leave at 167 came to player 3's copy at 166, its own link down at 167), so the
    // tick never passed there and the word stayed. On the next link, a group of the same two met in town, it was applied as that link
    // passed the old tick (168): player 2 out of the new group, both apart again, and player 1 between them left alone with no link.
    // The word is its link's: it ends with it, for every player's seat. DC_NETPLAY_MUTATE=hostless_out_tick_kept (twin): kept, as before.
    if (!NetplayMutated("hostless_out_tick_kept")) {
        std::fill(std::begin(g_hostless_out_at), std::end(g_hostless_out_at), (std::int64_t) -1);
    }
    HostlessDropsForget(); // coop-v050-leavesum: (the same for a member gone)
    g_link.begun_by = LinkPeer(px).peer_hello;
    g_link.met = false;
    MembersForgetDue(); // (coop-join120: the later words too)
    RelayNewestReset(); // (R1 step 3; coop-relaythread: the reader's too)
    std::fill(std::begin(g_link.live_from), std::end(g_link.live_from), 0); // coop-six wave 4 (4f): every player's own from the start
    LeaverRestForget();
    MembersCommandsForget();
    {
        std::uint8_t made[coop::kMaxPlayers];

        GroupsMake(MembersNow(), made); // coop-six wave 4 (4b): one group of the two (the host's packets say it from now)
        made[0] = lone ? 1 : made[0];
        GroupsSet(made, "the link's start");
        g_link.groups_heard = false;
    }
    // coop-six6 (C3, the floor rejoin): the players of this fresh link are in its lockstep, not apart from it (the host's own going apart marks
    // the others of its lockstep apart: NetplayGoApart)
    g_link.star_left &= (std::uint8_t) ~MembersNow();
    for (auto &ring : g_link.relayed) {
        for (Slot &slot : ring) {
            slot.frame = -1;
        }
    }
    g_links_up++;
    g_link_floor_seed = g_link.player.host() ? g_link.my_hello.session : LinkPeer(px).peer_hello.session; // coop-floorrand
    g_link_floor_seed_set = true;
    NetplaySharedSettingsLinked(); // coop-soakjoin
    g_went_down = false;
    if (g_links_up == 1) {
        NetplayTestInputMark("linked"); // (a test's held --input script goes on: DC_TEST_INPUT_HOLD)
    }
    LinkPeer(px).peer_busy_at = {};
    LinkPeer(px).word_at = {}; // coop-falsedrop
    SilenceGapReset(px);       // coop-silencehold
    LinkPeer(px).peer_left = false;
    LinkPeer(px).peer_left_done = false;
    LinkPeer(px).peer_gave_up = false;
    LinkPeer(px).peer_ended = false; // coop-quittitle
    LinkPeer(px).peer_ending = false; // coop-savelocal
    HoldReset();                    // coop-dropfreeze: no hold carried into a new link
    g_ending_taken = false;     // coop-savelocal: a new link, a new session's ending
    LinkPeer(px).peer_apart_at = -1;
    LinkPeer(px).apart_heard = false;
    // coop-exitghost (Jep, 2026-10-27: "leaving the mayor's house for P2 caused a dark outline to stay imprinted on P2's
    // screen for like 3-4 seconds"): the join hold is this link's. It kept the first link's state tick (291 in the test),
    // and the next link's ticks count from 0, so her merge out of the house held her frame (the town's first frame after
    // her door, dark, the sky and the far ground alone) until the new link passed that tick: 4 s after her catch-up.
    // DC_NETPLAY_MUTATE=join_hold_kept (twin): kept, as before.
    if (!NetplayMutated("join_hold_kept")) {
        g_join_hold = JoinHold{};
    }
    g_keepalive_player = (std::uint32_t) g_link.player.n();
    g_keepalive_session = g_link.session;
    g_last_tick_ms = NowMs();
    g_keepalive_on = true;

    // From the first link on, the keyboard and the mouse reach neither copy (they would steer one alone).
    ControllersOnly();

    // The player's poison bites on a clock that runs from boot, so two copies that played apart bite on different ticks
    // (Jep, 2026-10-21: OUT OF SYNC after a bat's poison). A fresh session starts it at 0 on both; a catch-up join keeps
    // the host's, which the joiner's checkpoint gives it (TakeState). DC_NETPLAY_TEST_POISON_SKEW=N (one copy, tests): N
    // more ticks on its clock, as a host that played before the link.
    poison_counter += (int) 0;

    if (!catch_join) {
        for (int k = 0; k < coop::kMaxPlayers; k++) {
            coop::ActorPoisonClock(k) = 0; // (root1 step 7a: every player's clock, each its own)
        }
    }

    if (!catch_join) {
        if (merge && g_link.player.host() && RootCatch().so.on) {
            std::fprintf(stderr, "catchup: a merge at a dungeon's entrance: the host sends its state instead (no catch-up)\n");
        }

        RootCatch().so.on = false;

        if (g_link.player.host()) {
            RootCatch().so.due = false; // coop-housemerge: the recording is spent (EnterLockstep)
        }
    }

    // (coop-mergestand: a join from the title gets player 2's stand from the resync's state, TakeState: spot 2 of Toan's, or
    // the host's partner's spot. A host-only call here, before the link's first tick, desynced the pair after a catch-up
    // join on a floor 5 times of 6 although it returned at once in a dungeon; without it, 0 of 9. Not understood; kept out.)

    // Test hook (DC_NETPLAY_TEST_HOST_SENDS=1, both copies; coop-interp199): never alike, so the host sends its state at the
    // first link. Two copies started from one --jump matched here about 1 run in 4 (a boot-time race: equal save data and
    // rand at their Hellos) and then kept floors of their own; x-atla-open's places are the host's floor's.
    static const bool host_sends = TestEnvOn("DC_NETPLAY_TEST_HOST_SENDS");
    bool              alike = lone || (!adopted && mine.fresh && LinkPeer(px).peer_hello.fresh && mine.digest == LinkPeer(px).peer_hello.digest && !host_sends);

    g_link.awaiting_sync = !alike;

    // coop-stable1 (tests): copies alike from the link's first tick (both --jump to one place, no resync, no catch-up) are an
    // epoch of their own for DC_COOP_MENUPRESS, which counted from a resync's or a catch-up's start alone (w-world-floors
    // -P1Paused: his Start never came).
    if (alike && !catch_join) {
        g_test_epoch++;
        g_test_epoch_resyncs = g_link.resyncs;
    }

    if (!alike && SendsState(RootCatch())) {
        char why[160];

        std::snprintf(why, sizeof why, "link: the copies are not alike (%s%s%s%s%s), no catch-up: the host's state at tick %lld",
                      adopted ? "adopted session" : "", !mine.fresh ? " this copy not fresh" : "", !LinkPeer(px).peer_hello.fresh ? " peer not fresh" : "",
                      mine.digest != LinkPeer(px).peer_hello.digest ? " saves differ" : "", host_sends ? " test: host sends" : "",
                      (long long) (g_link.delay + 30));
        ResyncCause(merge ? "merge at a dungeon's entrance: the host's floor play cannot be replayed" : why, "Begin");
        g_link.resync_tick = g_link.delay + 30;
    }

    if (catch_join) {
        g_link.tick = solo_tick;
        g_link.previous[0] = solo_previous[0];
        g_link.previous[1] = solo_previous[1];
        g_link.resync_tick = -1;
        g_link.awaiting_sync = false;
        RootCatch().c.active = true;
        RootCatch().c.place = CoopWorldsPlaceWord();
        RootCatch().c.heard = std::chrono::steady_clock::now();
        RootCatch().c.began = RootCatch().c.heard;
        g_catches_begun++;
        // R1 step 7 (Jep 11-26): the sender plays on alone till J, in no lockstep: its set is empty (EnterLockstep sets both from J). An empty
        // set is "no lockstep" (a catch-up's S..J), a set of one a lockstep of one (a host whose group went apart): NetplayPartnerLinked.
        // DC_NETPLAY_MUTATE=pair_set_at_link (twin): both from the link's start, as before.
        if (!NetplayMutated("pair_set_at_link")) {
            g_link.catch_copies = MembersNow();
            MembersBegin(0);
        }
        std::fprintf(stderr, "catchup: player %d joins by catching up to tick %lld; this copy plays on [t %lld; clock owes %lld, %lld ticks made up since tick 0]\n",
                     peer_player.n(), (long long) solo_tick, LogMs(), (long long) CoopPerfOwed(), (long long) (CoopPerfMadeUp() - g_tick0_made_up));
        TestSceneAtJoin(true);
    }

    // coop-v03pt2-g1 (Jep's v0.3 playtest 2, report 19: player 2 quit her split pane, came back through his in-game lobby, and her new pane
    // showed PLAYER 2 DISCONNECTED for good): a player's split drop and Leave bits, set as it went (SplitPlayerGone), were cleared by a
    // join-as-load alone (JoinLoadHostAnswers); a link by the host's state or a catch-up left them, so the window owner took the new pane's
    // player as dropped at once. Every link clears its peer's bits (players 3-6: their star link). A leave/rejoin path that did not finish.
    // DC_NETPLAY_MUTATE=split_back_on_load_only (twin): as before.
    // (its call: the link's return's member step, LinkMember)
    NetplayTiming("linked");
    g_arrival.link = NowMs(); // coop-offthread
    std::fprintf(stderr, "netplay: linked with session %08x%s\n", LinkPeer(px).peer_hello.session,
                 alike ? "" : g_link.source == coop::kHost ? "; the copies start apart, so the host sends its state first" : "; the copies start apart, so player 2 sends its state first");
    CatchReceiverTick(RootCatch(), px); // coop-joinbudget: the copy that takes the state reads it beside its game thread from here
    std::snprintf(g_link.status, sizeof g_link.status, "Linked as %s (player %d)", NetplayShownName(g_link.player).c_str(), g_link.player.n());
    if (lone) {
        g_merge_mover = coop::MaybePlayer{};
        g_link.arriving = g_link.stayer_merge = false;
        g_link.source = coop::kHost;
        std::fprintf(stderr, "netplay: star: this copy (%02x) links alone: %s [link tick 0]\n", (unsigned) CopyBit(g_link.player),
                     "it plays on apart and passes a group's datagrams on");
    }
    // coop-v04-steps (slice 4): the link's start is a return's (ReturnPart::Links): the player's member and seat back, the session Linked,
    // the players told (LinkMember, LinkSession, LinkNotice above). A link alone (the host relaying its group) brings nobody back.
    g_link_return = LinkReturn{true, px, lone, g_last_close_apart};
    coop::TransitionReturn(came_new ? coop::ReturnWhy::Rejoin : g_last_close_apart ? coop::ReturnWhy::MergeBack : coop::ReturnWhy::LateJoin, coop::ReturnPart::Links,
                           lone ? (std::uint8_t) 0 : CopyBit(peer_player), "Begin");
    g_link_return = LinkReturn{};
    g_last_close_apart = false;
    return true;
}
} // namespace
namespace netplay_internal {

// coop-v04-steps (slice 4): the host's link of a joiner past the pair is a return's too (ReturnPart::StarLinks; netplay_internal.hpp).
void LinkReturnStar(PeerIx px, int player, int seat_player, bool quit_back, bool pane, const char *site) {
    LinkReturn r;

    r.on = r.star = true;
    r.px = px;
    r.seat = seat_player > 0;
    r.seat_player = seat_player;
    r.quit_back = quit_back;
    r.pane = pane;
    r.pane_player = player;
    g_link_return = r;
    coop::TransitionReturn(coop::ReturnWhy::LateJoin, coop::ReturnPart::StarLinks, (std::uint8_t) (player >= 1 && player <= coop::kMaxPlayers ? 1u << (player - 1) : 0u), site);
    g_link_return = LinkReturn{};
}

// Test hook (DC_NETPLAY_TEST_LATE_JOIN=N, both copies; coop-exitghost): the first link as when player 2's copy links while
// its town still loads (2 runs in 5 of l-local-play -HerHouseOut, and Jep's): her Hello says she has not stayed anywhere,
// so the host sends, and the host's state set is taken no sooner than link tick N (some 250-340 when it happens by itself).
// coop-repinfix2 test hook (DC_NETPLAY_TEST_HOST_MENU=pretake, TestHostMenuFrame): the take waits for the host's menu to be open.
bool g_test_take_held = false;
COOP_LOCAL(g_test_take_held, "a test's hook (DC_NETPLAY_TEST_HOST_MENU)");

NetplayHello HelloMake(const CatchRef &cx, PeerIx px, bool fresh) {
    // coop-splitcard: a window standing still on the host's checkpoint is at its first ready tick: its Hellos fresh, with its digest
    NetplayHello hello = NetplayHelloMake(g_link.player.n(), g_link.delay, g_link.session, fresh || (!g_link.player.host() && g_preload.still));

    if (!g_link.player.host() && g_preload.still) {
        hello.digest = StillDigest(); // (its carried parts too: the host's, put as it stood still)
    }

    if ((LateJoinTestTick() > 0) && g_links_up == 0) {
        hello.stayer = 0;
    }
    // Test hook (DC_NETPLAY_TEST_STALE_STAYER=1, player 1; coop-stayerhello, x-floor-join-visuals-stale): apart, this copy's
    // Hellos say it stayed whatever its bit (StayerNow), as a Hello sent a moment before the bit changed: the joiner's view of
    // it stale at every merge, every run.
    // coop-p2toan (Jep's LAN pack 7 playtest, 2026-11-02: both bags empty once he linked): player 2's copy at its first link
    // holds no world of the session's, only what it made alone (a Local copy's town from an empty save of its own, before
    // his state ever reached it), so the first link always goes by player 1's state, his loaded save; later links (a merge
    // after a split or a drop) still go by whoever was there first.
    if (!g_link.player.host() && g_links_up == 0 && !g_joinload.loaded && hello.stayer != 0) { // (coop-joinload: her town loaded from his game is the session's)
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: first link: this copy's town is its own (player 1's state never reached it): the link goes by player 1's\n");
        }
        hello.stayer = 0;
    }
    // coop-joinload: a copy that loaded in from the host's game is in the session (its first link is a merge).
    hello.first_link = g_links_up == 0 && !g_joinload.loaded ? 1 : 0; // coop-session
    hello.start_mode = JoinLoadHelloWord(cx, px);
    return hello;
}
} // namespace netplay_internal
namespace {

// coop-stayerhello: this copy's stayer bit as it is now (a Hello's, without the stale-stayer test hook), the host's at its link.
int StayerNow(PeerIx px) {
    NetplayHello hello = NetplayHelloMake(g_link.player.n(), g_link.delay, g_link.session, false);

    if ((LateJoinTestTick() > 0) && g_links_up == 0) {
        hello.stayer = 0;
    }
    return hello.stayer;
}

// coop-linkdir (mp-title-local-hold, 1 run in 3): a link started from listening goes by the stayer bit the other copy last
// heard from this one (netplay_hello.hpp's promise that both copies decide alike). Her Hello said she had not stayed (her
// town still loading); the host linked on it. Her town's arrival then made her the stayer (CoopTownPreJoinHere) before she
// read the host's answer, and a Hello made anew there said she stayed: each copy took itself as the merge's source (the
// host "sends its state first", hers "player 2 sends"), and her join hold never ran.
NetplayHello HeardHello(PeerIx px) {
    NetplayHello hello = HelloMake(RootCatch(), px, false);

    if (g_link.sent_hello_set && g_link.sent_hello.session == hello.session) {
        hello.stayer = g_link.sent_hello.stayer;
    }
    return hello;
}

// coop-upnp: once the router has answered (the port forwarded, found forwarded already, or refused), the waiting line says
// so (once), whether that came before the first tick (Handshake) or while playing alone (Listen).
void ShowUpnpWaiting(PeerIx px) {
    COOP_LOCAL_FN(own) static bool shown = false;
    const int   state = NetUpnpState();

    if (!shown && (state == kUpnpMapped || state == kUpnpForwarded || state == kUpnpFailed) &&
        std::strncmp(g_link.status, "Waiting for player", 18) == 0) {
        shown = true;
        SetWaiting(px, g_link.status, sizeof g_link.status, g_link.player.n());
        std::fprintf(stderr, "netplay: status: %s\n", g_link.status);
    }
}
} // namespace
namespace netplay_internal {

// coop-qastop (tests; Jep, 2026-10-29: "every check ends on its log lines"): DC_QA_STOP_FILE=PATH: once that file exists
// the game stops as its frame budget would (GameRequestStop: a clean exit, stdout flushed), so a test ends a run as soon
// as its checks have their lines (CoopTest.psm1 Wait-ChecksThenStop) instead of at a fixed --frames. Looked for every
// 100 ms of the monotonic clock. True once the stop is asked.
// coop-stophang (Jep, l-lobby-local, 2026-11-01: a stop as the lobby's link opened hung past 30 s): it was looked for only
// at a frame's start, and the link's waits inside one frame (the first tick's handshake and lockstep wait, a minute each;
// a catch-up's wait) never let a frame start, so a copy waiting there for a partner that had already stopped waited out
// the minute. Those waits look too, and end as a closed window ends them.
bool QaStopSeen() {
    static const char *stop_file = TestEnv("DC_QA_STOP_FILE");
    COOP_LOCAL_FN(test) static auto        looked = std::chrono::steady_clock::time_point{};

    if (stop_file == nullptr) {
        return false;
    }
    if (dc::app::GameStopRequested()) {
        return true;
    }
    const auto now = std::chrono::steady_clock::now();

    if (now - looked < std::chrono::milliseconds(100)) {
        return false;
    }
    looked = now;
    if (!std::ifstream(PathsFromUtf8(stop_file)).good()) {
        return false;
    }
    std::fprintf(stderr, "coop-test: stop file %s seen: stopping\n", stop_file);
    dc::app::GameRequestStop();
    return true;
}

// The link's waits inside a frame (coop-stophang): the stop file ends them.
bool QaStopInWait() {
    const bool stop = QaStopSeen();

    if (stop && g_link.up) {
        ExitSlowTest();
    }
    return stop;
}
} // namespace netplay_internal
namespace {

// coop-six wave 3 (T5, tests only: DC_NETPLAY_TEST_PLAYERS=N on the host, StarJoinerAllowed): the host's first link waits for the
// Hello of every joiner it is told to expect past player 2, so the copies start their lockstep together.
// DC_NETPLAY_TEST_PLAYERS=N:later lets those joiners in without the first link waiting for them (a test whose third copy comes
// mid-game: the queue's). The star soak's 12 of 20 reds (11-21, PC-02): the queue test said N alone, so the host's first link
// waited for a player 3 the test starts only later, while player 2's copy, which links on the host's first Hello, sat at tick 1
// on the host's pads (HANG: copy B ... waiting for the saved state to load); green only when player 3's Hello came in time.
bool StarJoinersHeard() {
    static const char *const spec = TestEnv("DC_NETPLAY_TEST_PLAYERS");
    static const bool        later = spec != nullptr && std::strstr(spec, ":later") != nullptr;

    // (coop-wave7: a game whose test names no players expects none at its first link: the others join it later, by the queue)
    if (later || spec == nullptr) {
        return true;
    }
    // (coop-playerno-a3: every joiner but the link's own, by its player: it counted from player 3, so player 2 behind a first link of player 3
    // was never waited for)
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (g_link.player.host() && StarJoinerAllowed(p) && (PeerOfPlayer(p) <= 0 || !g_link.peers[PeerOfPlayer(p)].peer_hello_got)) {
            return false;
        }
    }
    return true;
}
} // namespace

// coop-v04-rowfaults (tests only): DC_NETPLAY_TEST_PLAYERS=N:later:paced: while a joiner the host is told to expect has not said Hello
// (its copy still booting), the host keeps the game's pace (netplay.cpp's headless clock). Run flat out, the pair counted a third copy's
// boot as 900-2000 of its ticks, so a press or a wait a row set on the pair's clock fell before or after the join by how busy the PC was;
// in play that boot is a few seconds of 60 ticks each.
bool NetplayTestLaterAwaited() {
    static const char *const spec = TestEnv("DC_NETPLAY_TEST_PLAYERS");
    static const bool        paced = spec != nullptr && std::strstr(spec, ":later:paced") != nullptr;

    if (!paced || !g_link.up || !g_link.player.host()) {
        return false;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (StarJoinerAllowed(p) && (PeerOfPlayer(p) <= 0 || !g_link.peers[PeerOfPlayer(p)].peer_hello_got)) {
            return true;
        }
    }
    return false;
}
namespace netplay_internal {

// The host, its link with player 2 begun (Begin): every other joiner it heard joins that lockstep from its first tick, each a
// peer of its own (its Hello compared as Begin compares player 2's, its own session, the link Hello sent to it and with every
// tick packet until its ticks come). The copies' set grows by it, and every joiner hears the set in the host's tick packets.
// coop-playseatfree (Jep's 11-23 playtest: a joining PC's copies whose settings differed from the host's were refused for good, in
// silence: they sat on their title, and their seats stayed 'Locked in' on the host): a joiner past player 2 whose Hello differs from the
// host's in the shared settings alone is taken as player 2 is (Begin): its copy takes the host's settings as its link begins.
// DC_NETPLAY_MUTATE=star_settings_refused (twin): refused, as before. In scope: the joiner's peer.
bool StarRefusalSettingsOnly(PeerIx px, const NetplayHello &mine, coop::PlayerNum p, const std::string &refusal) {
    if (!NetplayHelloSettingsOnly(mine, LinkPeer(px).peer_hello) || NetplayMutated("star_settings_refused")) {
        return false;
    }
    std::fprintf(stderr, "netplay: star: player %d takes this copy's settings (%s)\n", p.n(), refusal.c_str());
    return true;
}

// coop-playseatfree: a joiner past player 2 this host cannot take (another build, release or disc, another language): said once, and its
// copy told why (this copy's Hello: its own compare then refuses the link and its title says so, JoinRefusedHere), its seat freed at once.
// DC_NETPLAY_MUTATE=star_refusal_unsaid (twin): only the log line, as before. In scope: the joiner's peer.
void StarRefuse(PeerIx px, coop::PlayerNum p, const std::string &refusal) {
    COOP_LOCAL_FN(log) static std::string said[coop::kMaxPlayers];

    if (said[p.slot()] != refusal) {
        said[p.slot()] = refusal;
        std::fprintf(stderr, "netplay: star: player %d refused: %s\n", p.n(), refusal.c_str());
    }
    if (NetplayMutated("star_refusal_unsaid")) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        LinkSend(px, &g_link.my_hello, sizeof g_link.my_hello);
    }
    coop::lobby::SeatFreed(p.n(), false, refusal.c_str());
}
} // namespace netplay_internal
namespace {

bool StillHelloAlike(const NetplayHello &mine, const NetplayHello &peer); // coop-splitcard (below)

// coop-laghitch (a star of 3 on a 100 ms link: players 2 and 3 waited 60-166 ms for each other's buttons every 4-9 ticks till tick 74): a link
// started from its first joiner's round trip, but a joiner's buttons reach the other joiners through the host, both legs: 200 ms there, 12 ticks
// and more against the pair's 8. So a star's start (joiners star-linked before tick 0) starts from the two slowest joiners' trips, each the Hellos'
// (one unknown yet: the slowest known), and the host's Hello says it again to every joiner, which each takes before its tick 0 (StartSetWait); the
// host's own pads come down to their one leg by AdaptDelay. DC_NETPLAY_MUTATE=star_start_one_leg (twin): the first joiner's trip, as before.
void StarStartDelay() {
    if (g_link.tick != 0 || !g_link.adaptive || RootCatch().c.active || NetplayMutated("star_start_one_leg")) {
        return;
    }
    const Roster roster = RosterAt(g_link.tick);
    double       slowest = -1.0, next = -1.0;
    int    unknown = 0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if (k < 0 || !roster.has(p)) {
            continue;
        }
        const double trip = PeerRttMs(g_link.peers[k]);

        unknown += trip < 0.0 ? 1 : 0;
        next = std::max(next, std::min(slowest, trip));
        slowest = std::max(slowest, trip);
    }
    if (slowest < 0.0) {
        return;
    }
    const double path = slowest + (next >= 0.0 ? next : slowest);
    const int    delay = StartTripDelay(path);

    if (delay <= g_link.delay) {
        return;
    }
    std::fprintf(stderr, "netplay: star: the link starts at input delay %d ticks (was %d): a joiner's buttons go through this copy, %.0f ms there and back%s\n",
                 delay, g_link.delay, path, unknown > 0 ? " (a trip not known yet: the slowest's)" : "");
    g_link.delay = g_link.begun_delay = g_link.first_delay = g_link.script_delay = delay;
    g_link.newest = delay - 1;
    g_link.my_hello.delay = g_link.star_hello.delay = delay;
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if (k >= 0 && roster.has(p)) {
            for (int i = 0; i < 5; i++) { // (peer 0: the link's own Hello; the others their star link's)
                k == 0 ? LinkSend(PeerIx::Of(k), &g_link.my_hello, sizeof g_link.my_hello) : LinkSend(PeerIx::Of(k), &g_link.star_hello, sizeof g_link.star_hello);
            }
        }
    }
}

bool BeginStar(const NetplayHello &mine, bool still_only) {
    bool linked_star = false;

    // (coop-playerno-a3: every joiner but the link's own peer, by its player; it counted from player 3, so player 2 behind a first link of
    // player 3 joined only by the queue later)
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if (!g_link.player.host() || !StarJoinerAllowed(p) || k <= 0) {
            continue;
        }
        // (coop-splitcard, the alike start: only the windows standing still on this copy's checkpoint, alike; the others join later)
        if (still_only && !StillHelloAlike(mine, g_link.peers[k].peer_hello)) {
            const NetplayHello &peer = g_link.peers[k].peer_hello;

            std::fprintf(stderr, "netplay: still start: fallback: player %d's window %s: it joins by the state set\n", p.n(),
                         peer.start_mode != kJoinStill ? "is not standing still at this copy's tick 0 (slow, or no window of this PC's)"
                                                       : "stands still but its digest differs");
            continue;
        }
        // coop-giveupleave test hook (DC_NETPLAY_TEST_START_WITHOUT=P, the host): player P joins by the state set, as a slow window's fallback
        // above (landing v04t16's loaded PC-02: players 3 and 4 caught up past the row's first door)
        if (StartWithoutTest(p)) {
            continue;
        }
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);
        const std::string refusal = NetplayHelloCompare(mine, LinkPeer(px).peer_hello);

        if (!refusal.empty() && !StarRefusalSettingsOnly(px, mine, p, refusal)) {
            StarRefuse(px, p, refusal);
            continue;
        }
        for (Slot &slot : LinkPeer(px).remote) {
            slot.frame = -1;
        }
        LinkPeer(px).peer_ticking = false;
        LinkPeer(px).peer_send_got = false;
        LinkPeer(px).sent_ms = LinkPeer(px).slow_ms = 0; // coop-delayrise
        LinkPeer(px).link_heard = false;
        LinkPeer(px).peer_busy_at = {};
        LinkPeer(px).word_at = {};
        SilenceGapReset(px); // coop-silencehold
        LinkPeer(px).peer_left = LinkPeer(px).peer_left_done = LinkPeer(px).peer_gave_up = LinkPeer(px).peer_ended = LinkPeer(px).peer_ending = false;
        LinkPeer(px).peer_apart_at = -1;
        LinkPeer(px).apart_heard = false;
        // coop-v04-steps (slice 4): its link's return (its session, the player back from a quit, its pane: coop-quitgone, coop-v03pt2-g1)
        LinkReturnStar(px, p.n(), 0, true, true, "BeginStar");
        MembersAddNow(p);
        linked_star = true;
        // (the Hello the host linked with, for this joiner: the host's state as at any link, no stayer, no entrance or cut walk)
        g_link.star_hello = g_link.my_hello;
        g_link.star_hello.link_source = 1;
        g_link.star_hello.link_stayer = 0;
        g_link.star_hello.entrance_walk = 0;
        g_link.star_hello.cut_walk = 0;
        g_link.star_hello.floor_scene = LinkPeer(px).peer_hello.floor_scene; // coop-soakf7: (a star joiner's walk is the group's, not this link's word)
        for (int i = 0; i < 5; i++) {
            LinkSend(px, &g_link.star_hello, sizeof g_link.star_hello);
        }
        std::fprintf(stderr, "netplay: star: player %d linked (peer %d, session %08x): the lockstep's copies %02x\n", p.n(), k,
                     (unsigned) LinkPeer(px).peer_hello.session, (unsigned) MembersNow());
        // coop-six4 (the group desync of 11-23: player 3's worlds "no link" for good): this joiner's copy weighs its Hello against this host's as
        // Begin does player 2's (fresh, the save's digest): not alike, it waits for the host's state (awaiting_sync, its worlds down until it
        // lands) and plays the lockstep meanwhile. The host weighed player 2's alone, so it sent none: player 3 played on with its worlds layer
        // down for good (no hooks, no place, a test's warp on the others only: OUT OF SYNC). Now the host weighs each joiner's too, and one not
        // alike gets the host's state with everyone (the resync, as Begin's). DC_NETPLAY_MUTATE=star_joiner_unweighed (twin): as before.
        static const bool host_sends = TestEnvOn("DC_NETPLAY_TEST_HOST_SENDS");
        const bool        alike = mine.fresh && LinkPeer(px).peer_hello.fresh && mine.digest == LinkPeer(px).peer_hello.digest && !host_sends;

        if (!alike && g_link.resync_tick < 0 && !NetplayMutated("star_joiner_unweighed")) {
            char why[160];

            std::snprintf(why, sizeof why, "link: player %d's copy is not alike (%s%s%s), no catch-up: the host's state at tick %lld", p.n(),
                          !mine.fresh ? " this copy not fresh" : "", !LinkPeer(px).peer_hello.fresh ? " its copy not fresh" : "",
                          mine.digest != LinkPeer(px).peer_hello.digest ? " saves differ" : "", (long long) (g_link.delay + 30));
            ResyncCause(why, "BeginStar");
            g_link.resync_tick = g_link.delay + 30;
            std::fprintf(stderr, "netplay: star: %s\n", why);
        }
    }
    if (linked_star) {
        StarStartDelay();
    }
    return true;
}
} // namespace
namespace netplay_internal {

// coop-v04-firsttick: the round trip the link starts from, from the Hellos (Peer::hello_rtt_ms): its other end's, on the leader as on a
// joiner; -1 while it has none yet. coop-v04-sixgoalong (sixperf back to town, PC-01's two copies last: the host's town link with player 6
// started at delay 7 from a 167 ms trip on 127.0.0.1): every link starts with one other copy, the rest come in by star join at the delay
// the link adapts to, but the leader took the slowest trip of every peer it had heard, players apart and still loading (player 5's Hellos
// read late while its town loaded) among them, and waited up to a second for one with no trip yet.
// DC_NETPLAY_MUTATE=start_trip_all_heard (twin): the slowest of all heard, as before.
double StartTripMs(PeerIx px) {
    if (!g_link.player.host() || !NetplayMutated("start_trip_all_heard")) {
        return LinkPeer(px).hello_rtt_ms;
    }
    double slowest = -1.0;

    for (const Peer &peer : g_link.peers) {
        if (peer.peer_hello_got && peer.hello_rtt_ms < 0.0) {
            return -1.0;
        }
        slowest = std::max(slowest, peer.peer_hello_got ? peer.hello_rtt_ms : -1.0);
    }
    return slowest;
}

// The input delay a round trip wants: its half and a tick to spare (AdaptDelay's), within the least delay and 30.
int StartTripDelay(double trip) {
    const double tick_ms = 1000.0 / dc::platform::ConfigGet().tick_rate;

    return std::clamp((int) std::ceil(trip / 2.0 / tick_ms) + 1, g_link.least_delay, 30);
}

// A Hello just heard from peer px: its stamp kept for this copy's next Hello's echo, and the trip its echo of this copy's brings.
void HelloTripTake(PeerIx px) {
    const NetplayHello &hello = LinkPeer(px).peer_hello;
    const auto          now = std::chrono::steady_clock::now();

    if (hello.hello_ms != 0) {
        LinkPeer(px).hello_heard_ms = hello.hello_ms;
        LinkPeer(px).hello_heard_at = now;
    }
    static const int fake_ms = TestEnvInt("DC_NETPLAY_FAKE_RTT_MS", 0); // (a test's round trip on 127.0.0.1, as the tick packets' echoes)

    if (hello.echo_ms != 0) {
        const double at = (double) std::chrono::duration_cast<std::chrono::microseconds>(now - g_link.epoch).count() / 1000.0;
        const double trip = at - (double) (hello.echo_ms - 1) - (double) hello.echo_hold_ms + fake_ms;

        // coop-v04-lonejoin (sixperf back_to_town_with_six: trips of 1118, 1606, 2246 ms on 127.0.0.1, so its links started at delay 30 and
        // every star join of the town's merges crawled): a Hello waits unread while its copy's game thread is held (a load), on either end, and
        // that wait counted as trip. A held read only adds to a trip, so the least of its last few is the link's: the Hellos go every 500 ms,
        // the last ~3 s. DC_NETPLAY_MUTATE=hello_trip_last (twin): the last one, as before.
        // (a test's, DC_NETPLAY_TEST_HELLO_TRIP_UNKNOWN=P: player P's trip is not read from its Hellos here, as when it linked on its first ones)
        static const int untold = TestEnvInt("DC_NETPLAY_TEST_HELLO_TRIP_UNKNOWN", 0);

        if (trip >= 0.0 && trip < 10000.0 && (int) hello.player != untold) {
            Peer &peer = LinkPeer(px);

            peer.hello_trips[peer.hello_trip_next] = trip;
            peer.hello_trip_next = (peer.hello_trip_next + 1) % (int) std::size(peer.hello_trips);
            peer.hello_rtt_ms = trip;
            for (const double t : peer.hello_trips) {
                peer.hello_rtt_ms = t >= 0.0 && !NetplayMutated("hello_trip_last") ? std::min(peer.hello_rtt_ms, t) : peer.hello_rtt_ms;
            }
        }
    }
}
} // namespace netplay_internal
namespace {

// coop-v04-firsttick: the leader at its first link waits a little longer for the trip (the joiner's next Hello echoes its first), up to a second.
bool HandshakeTripDue(PeerIx px, std::chrono::steady_clock::time_point heard) {
    return LeadsLinkStart(LinkPeer(px).player) && g_link.adaptive && StartTripMs(px) < 0.0 && !NetplayMutated("start_trip_unknown") &&
           std::chrono::steady_clock::now() - heard < std::chrono::milliseconds(1000);
}
} // namespace
namespace netplay_internal {

// The first ready tick: waits up to a minute for the other copy (both launched together start on
// the same tick), keeping the window alive. False when it never came or the two cannot link.
bool Handshake(PeerIx px) {
    NetplayHello mine = HelloMake(RootCatch(), px, true);
    auto         start = std::chrono::steady_clock::now();
    auto         sent = start - std::chrono::seconds(1);

    SetWaiting(px, g_link.status, sizeof g_link.status, g_link.player.n());
    // sixlint: the link's other end (a link joins two copies)
    std::fprintf(stderr, "netplay: waiting for player %d\n", LinkPeerPlayer(px).n());

    std::chrono::steady_clock::time_point heard{}; // coop-v04-firsttick: when every Hello was in (the trip's wait counts from it)

    while (!LinkPeer(px).peer_hello_got || !StarJoinersHeard() ||
           (heard != std::chrono::steady_clock::time_point{} ? HandshakeTripDue(px, heard) : (heard = std::chrono::steady_clock::now(), true))) {
        auto now = std::chrono::steady_clock::now();

        if (const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count(); waited > FirstWaitMs()) {
            // sixlint: the link's other end (a link joins two copies)
            std::fprintf(stderr, "netplay: player %d has not come; this copy plays alone and keeps waiting\n", LinkPeerPlayer(px).n());
            // coop-slowrows (WS6): how long the first wait held this copy; a test whose host plays alone first reads it
            // (a host left on the minute's default cost every fixture join 60 s before its load).
            std::fprintf(stderr, "netplay: the first wait gave up after %lld ms\n", (long long) waited);
            return false;
        }

        if (now - sent > std::chrono::milliseconds(100)) {
            LinkSend(px, &mine, sizeof mine);
            sent = now;
        }

        SDL_PumpEvents();

        if (SDL_HasEvent(SDL_EVENT_QUIT)) {
            return false;
        }
        if (QaStopInWait()) {
            // sixlint: the link's other end (a link joins two copies)
            std::fprintf(stderr, "netplay: the stop file ended the wait for player %d\n", LinkPeerPlayer(px).n());
            return false;
        }

        Receive(RootCatch(), px);
        ShowUpnpWaiting(px);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return Begin(px, mine) && BeginStar(mine, false);
}
} // namespace netplay_internal
namespace {

// coop-splitcard (Jep's 11-23 playtest: the first load showed player 1's game before every pane's character was in; the card held over it since
// lasted 680-750 ms past his load, each pane linked by a state set, the third only once the second's was over). Every pane's window takes the
// host's checkpoint under his card (the preload) and loads it there; the host loads the same place from the same state. Each window now stands
// still at the end of its load (its first frame there: no tick played) and says so, fresh, with its digest (kJoinStill); the host, at the same
// point of its own (its place's first frame, before its tick 0), links every window standing alike at once, as two copies started together
// link (Begin's and BeginStar's alike start): one lockstep from tick 0, no catch-up and no state set. A window not standing still or not alike
// joins as before (the host's tick-0 link by the state set, under the card). DC_NETPLAY_MUTATE=still_start_off (twin): as before.
constexpr std::int64_t kStillMs = 15000; // a window stands still this long at most (the host's card is ~7 s): then it plays on

bool StillHelloAlike(const NetplayHello &mine, const NetplayHello &peer) {
    return peer.start_mode == kJoinStill && peer.fresh != 0 && mine.fresh != 0 && peer.digest == mine.digest;
}
} // namespace
namespace netplay_internal {

// The window (player 2 or past it), its load of the host's checkpoint done: it stands still till the host links it (its Hellos go on).
void PreloadStandStill(PeerIx px) {
    if (g_link.player.host() || !g_preload.left || g_preload.still_done || g_link.up || g_links_up > 0 || !g_link.listening || g_link.dead ||
        g_mode_frames < 1 || (mode != GAME_MODE_EDIT && mode != GAME_MODE_DUNGEON) || NetplayMutated("still_start_off") || StartByStateTest()) {
        return;
    }
    g_preload.still_done = true;
    g_preload.still = true;
    CarriedPut(g_preload.in); // (the host's carried parts as its preload began, after this load: CarriedTake in PreloadHostAnswers)
    // coop-splitdigest test hook (DC_NETPLAY_TEST_STILL_PLAY_TIME_NUDGE=1, the windows): its play time one on, as a window whose load ended a wall
    // clock tick later than the host's has it (PlayTimeCount counts the clock's ticks, not the game's): a part each copy keeps for itself.
    if (static const bool nudge = TestEnvOn("DC_NETPLAY_TEST_STILL_PLAY_TIME_NUDGE"); nudge && SaveData != nullptr) {
        SaveData->AddPlayTime(1);
        std::fprintf(stderr, "netplay: test: this window's play time one on as it stands still (%d)\n", SaveData->GetPlayTime());
    }
    const std::int64_t from = NowMs();
    std::uint32_t      each[16] = {};

    CarriedHash(each);
    CarriedSay(RootCatch(), 0, each);
    std::fprintf(stderr, "netplay: preload: this window stands still where its load of the host's checkpoint left it (digest %016llx, mode %d map %d) till "
                         "the host links it [t %lld]\n",
                 (unsigned long long) StillDigest(), (int) mode, (int) MapNo, LogMs());
    g_link.hello_due = {}; // (its first fresh Hello now)
    while (!g_link.up && !g_link.dead && g_seat_refused.empty() && NowMs() - from < kStillMs && !QaStopInWait()) {
        Listen(px);
        if (g_link.up) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    g_preload.still = false;
    if (g_link.up) {
        std::fprintf(stderr, "netplay: preload: this window linked after standing still %lld ms (%s) [t %lld]\n", (long long) (NowMs() - from),
                     g_link.awaiting_sync ? "not alike: the host's state comes" : "alike: the lockstep from tick 0", LogMs());
    } else {
        std::fprintf(stderr, "netplay: preload: this window stood still %lld ms unlinked: it plays on (the host's state set lands over it) [t %lld]\n",
                     (long long) (NowMs() - from), LogMs());
    }
}
} // namespace netplay_internal
namespace {

// The host, its place's first frame (SoloTick's tick 0 is next): player 2's window stands still on this copy's checkpoint, alike.
bool StillStartHere(PeerIx px) {
    if (!g_link.player.host() || g_links_up > 0 || !RootCatch().so.due || RootCatch().so.on || RootCatch().so.replay || !AtCheckpointPlace() ||
        NetplayMutated("still_start_off") || StartByStateTest()) {
        return false;
    }
    // (a window that took this copy's checkpoint but is not standing still at this copy's tick 0: too slow; it joins by the state set)
    if (LinkPeer(px).peer_hello.start_mode != kJoinStill) {
        COOP_LOCAL_FN(log) static std::uint32_t said = 0;

        if (g_preload.done_session != 0 && said != g_preload.done_session) {
            said = g_preload.done_session;
            std::fprintf(stderr, "netplay: still start: fallback: player 2's window is not standing still at this copy's tick 0 (slow: its Hello's word %d): "
                                 "it joins by the state set\n",
                         (int) LinkPeer(px).peer_hello.start_mode);
        }
        return false;
    }
    NetplayHello mine = HelloMake(RootCatch(), px, true);

    mine.digest = StillDigest();
    if (!StillHelloAlike(mine, LinkPeer(px).peer_hello)) {
        COOP_LOCAL_FN(log) static std::uint32_t said = 0;

        if (said != LinkPeer(px).peer_hello.session) {
            said = LinkPeer(px).peer_hello.session;
            std::fprintf(stderr, "netplay: still start: fallback: player 2's window stands still but not alike (its digest %016llx, this copy's %016llx, the state's "
                                 "alone %016llx): it joins by the state set\n",
                         (unsigned long long) LinkPeer(px).peer_hello.digest, (unsigned long long) mine.digest, (unsigned long long) NetplayStateDigest());
            std::uint32_t each[16] = {};

            CarriedHash(each);
            CarriedSay(RootCatch(), 0, each);
        }
        return false;
    }
    return true;
}

// Playing alone: twice a second a Hello goes to the other copy, and one from a session not yet tried
// starts a link.
// coop-stayer36b (step 1, v0.3 same rules: any peer can be the link's pair partner): the host with no link, whose peer 0 (the link's own:
// player 2's at Open) has said nothing for 2 s, and a joiner past it saying Hello: that joiner takes peer 0 (as StarDrop gives it to another
// joiner when player 2's copy goes), and the link goes on with it as with player 2; player 2 then joins as any later player does (its
// slot the one it gave up). A lone host dropped a player 3-6's Hello (no link: no star join, no queue): player 3 could never come back to it
// first. DC_NETPLAY_MUTATE=pair_partner_two_only (twin): as before.
void LinkPartnerFromAnyPeer(PeerIx px) {
    auto                                        &heard = g_link.partner_heard;
    const auto                                   now = std::chrono::steady_clock::now();

    if (!g_link.player.host() || g_link.up || g_link.dead || NetplayMutated("pair_partner_two_only")) {
        return;
    }
    // (a game's first link after a lobby that seated player 2 waits for it: the lobby aimed every seat at its peer (AimSeat), and player 3
    // linked first as the pair parted the six's start at tick 60 (test_sixsplit); after a link, or with no lobby seat for player 2, whoever
    // comes first)
    if (g_links_up == 0 && coop::lobby::PickOf(1) >= 0) {
        return;
    }
    for (int k = 0; k < kNetSocketPeers; k++) {
        if (g_link.peers[k].peer_hello_got) {
            heard[k] = now;
        }
    }
    // (peer 0 keeps the first 2 s of this copy's listening too: copies started together link in the usual order)
    if (heard[0] == std::chrono::steady_clock::time_point{}) {
        heard[0] = now;
    }
    if (g_joinload.sending && g_joinload.star) {
        return; // (coop-seattwo: its load goes by peer: no two trade places meanwhile)
    }
    const bool silent = !(g_link.peers[0].peer_hello_got || (heard[0] != std::chrono::steady_clock::time_point{} && now - heard[0] < std::chrono::seconds(2)));

    for (int k = 1; k < kNetSocketPeers; k++) {
        Peer &peer = g_link.peers[k];

        if (!peer.peer_hello_got || !peer.player.joiner() || peer.peer_hello.session == peer.last_peer_session) {
            continue;
        }
        // coop-stayer36b (step 2, R2: the host arrives where a player apart was first): peer 0's player still says Hello but plays in another
        // zone, and this player was last heard in the host's: it takes peer 0 and the link goes by its stayer's merge (its state). The host
        // waited on peer 0's Hello there, the stayer never linked (test_stayerany's house). DC_NETPLAY_MUTATE=stayer_source_two_only (twin).
        const bool here = !NetplayMutated("stayer_source_two_only") && CoopWorldsPairElsewhereStarHere(peer.player.n());

        if (!silent && !here) {
            continue;
        }
        const int was = g_link.peers[0].player.n();

        PeersTradePlaces(0, k);
        if (here) {
            CoopWorldsPairRowFrom(g_link.peers[0].player.n());
        }
        std::fprintf(stderr, "netplay: player %d's copy takes peer 0, the link's own: player %d %s (it goes to peer %d)\n", g_link.peers[0].player.n(), was,
                     silent ? "has said nothing for 2 s" : "plays elsewhere and this one was last heard here", k);
        return;
    }
}
} // namespace
namespace netplay_internal {

void Listen(PeerIx px) {
    auto now = std::chrono::steady_clock::now();

    if (g_link.dead) {
        return;
    }
    PeersTradeTest();
    if (g_joinload.star) {
        JoinLoadStarTick(); // coop-seattwo: a load to a friend who joins while this copy is apart, at its own peer
    } else {
        JoinLoadHostTick(px); // coop-joinload: the host's load pieces to a joiner, while they go
    }
    if (JoinLoadUnread(px)) {
        JoinRefusedHere(px, "this copy could not read player 1's game. Please try again");
        return;
    }
    PreloadHostTick(px);  // coop-p2boot: the checkpoint's pieces to a window that starts with this copy
    PreloadStarTick(); // coop-splitcard: and to every window past player 2

    // The internet address arrived (STUN): the waiting line shows it.
    int         wan_port = 0;

    if (!g_link.wan_shown && NetSocketWan(wan_port)[0] != '\0' && std::strncmp(g_link.status, "Waiting for player", 18) == 0) {
        g_link.wan_shown = true;
        SetWaiting(px, g_link.status, sizeof g_link.status, g_link.player.n());
        std::fprintf(stderr, "netplay: status: %s\n", g_link.status);
    }
    ShowUpnpWaiting(px);

    // Joining by a NAT code that carries this PC's own internet address: the host is on this network, and a router
    // that does not loop its own address back drops the punch (two PCs on one LAN, playtest note 24), so the Hellos go
    // to the host's port on the LAN by broadcast as well (the host answers whoever said Hello).
    int         own_port = 0;
    const char *own_wan = NetSocketWan(own_port);

    if (!g_link.lan_checked && !g_link.player.host() && (g_nat == 2 || g_nat == 4) && own_wan[0] != '\0') {
        const std::string host = Settings().peer.substr(0, Settings().peer.rfind(':'));

        g_link.lan_checked = true;
        if (host == own_wan) {
            NetSocketLanSearch(Settings().port + 1);
            std::fprintf(stderr, "netplay: nat: the host's code has this PC's internet address (%s): looking on the LAN too, at port %d\n",
                         host.c_str(), Settings().port + 1);
        }
    }

    // Test hook (DC_NETPLAY_TEST_LINK_AFTER_SAID=1, Local's player 2; coop-localrace -HerFirst): no Hellos and nothing read
    // until her copy has said, unlinked, whom it draws and where she stands (CoopWorldsPrelinkSaid; a minute at most), the
    // lines the l-local-play rows' pre-link checks read: on a busy PC she linked within her first second in town, before
    // either (trains 25-36). Gated on those lines, not on a tick count. coop-p2toan: never at the title (a copy joining from
    // there has no town to say anything of; l-lobby -Case handed sets it so that her copy, as before, is first in town).
    COOP_LOCAL_FN(log) static auto       said_wait = now;

    // coop-slowrows (WS6, Jep): her first link only. After a split her copy is unlinked in town again and has said nothing
    // pre-link (she joined from her title), so the hook kept her Hellos back at his way out until its minute ran out: the
    // merge came 28 s after it (l-local-play-houseout).

    // Test hook (DC_NETPLAY_TEST_LINK_AFTER_TITLE_PRESS=1, the lobby's handed window; coop-pt1106-batch, l-lobby -Case handed):
    // no Hellos and nothing read until its controller has pressed on its title (a minute at most), so the test's presses
    // come before its first link however fast the link is (one run in three linked first). Gated on the press, not a tick.
    COOP_LOCAL_FN(own) static auto       press_wait = now;

    // coop-joinlobby: a join picked at the title says no Hello while its card is open (the host's game has not accepted its
    // pick yet): the joiner waits on itself only, the host plays on. What comes in is read (the host's table among it), but
    // no Hello of the host's links it meanwhile (below).
    const bool card_holds = !g_link.player.host() && coop::lobby::JoinHoldsHello();

    // coop-areacard (option 5: the arriver's 0.2-0.7 s before its merge started): a test hook, DC_NETPLAY_TEST_NO_TIMED_HELLO=1:
    // apart, no Hello on the half-second clock, only those a change asks for (NetplayHelloNow, the stayer bit's), so a merge
    // that links only on a timed Hello never links (x-merge-hello~timed).
    static const bool no_timed_hello = TestEnvOn("DC_NETPLAY_TEST_NO_TIMED_HELLO");
    const bool        timed_off = no_timed_hello && CoopWorldsPairApart() && !g_hello_asked;

    if (now >= g_link.hello_due && !card_holds && !timed_off) {
        NetplayHello hello = HelloMake(RootCatch(), px, false);

        // coop-stayerhello's twin: apart, a bit that became 1 (there first as the
        // other arrived) stays out of the Hellos, so the other copy links on the 0 gone stale, every run.
        LinkSend(px, &hello, sizeof hello);
        NetSocketLanBroadcast(&hello, sizeof hello);
        g_link.hello_due = now + std::chrono::milliseconds(PreloadWaitsLink(px) ? 50 : 500);
        g_link.sent_hello = hello; // coop-linkdir
        g_link.sent_hello_set = true;
        g_hello_asked = false;
    }

    LinkPeer(px).peer_hello_got = false;
    Receive(RootCatch(), px);
    LinkPartnerFromAnyPeer(px); // coop-stayer36b (step 1: any peer can be the link's pair partner)

    // coop-p2tick (l-lobby-handed: his link at his tick 15 under load, 84 ms after his tick 0; 54 ms alone): a window that holds
    // this copy's checkpoint (the preload) has said its Hello already, every 50 ms under the card, and nothing of it changes
    // before the link; Listen heard only what came since its last pass, so the link waited for her next one, while this copy's
    // clock repaid the load's owed ticks (up to kMaxOwed) as fast as it could. The link now goes on the Hello already heard, on
    // this copy's first pass at its tick 0.
    // (Under load her next Hello came in this same pass at times: the link went on it, on the same pass, but the line was left
    // out, and l-lobby-handed's check read that as a late link (load group, bin-r5). The line names either.)
    if (g_link.player.host() && PreloadWaitsLink(px) && RootCatch().so.on) {
        const bool           fresh = LinkPeer(px).peer_hello_got;
        COOP_LOCAL_FN(log) static std::uint32_t said = 0;

        LinkPeer(px).peer_hello_got = true;
        RememberPeerName(px); // coop-areanotice
        if (said != LinkPeer(px).peer_hello.session) {
            said = LinkPeer(px).peer_hello.session;
            std::fprintf(stderr, "netplay: preload: this copy links on its first pass at its tick 0, on its window's Hello %s (session %08x) [t %lld]\n",
                         fresh ? "come in this pass" : "already heard", (unsigned) LinkPeer(px).peer_hello.session, LogMs());
        }
    }
    // coop-splitcard (the alike start): or before its tick 0, its window standing still alike: the link goes on now, from tick 0 together
    const bool still_start = StillStartHere(px);

    if (still_start) {
        LinkPeer(px).peer_hello_got = true;
        RememberPeerName(px); // coop-areanotice
        std::fprintf(stderr, "netplay: still start: player 2's window stands still on this copy's checkpoint, alike: the link goes on before tick 0 (session "
                             "%08x) [t %lld]\n",
                     (unsigned) LinkPeer(px).peer_hello.session, LogMs());
    }

    if (card_holds) {
        COOP_LOCAL_FN(log) static bool told = false;

        if (!told) {
            told = true;
            std::fprintf(stderr, "netplay: the join's Hellos wait for its card (the host's lobby table)\n");
        }
        // coop-hostdead: but his Hello answering a lobby message of another build says this copy can't join: its title says why, no card
        if (LinkPeer(px).peer_hello_got && !NetplayMutated("refused_ends_joining")) {
            const NetplayHello mine = HelloMake(RootCatch(), px, false);
            const std::string  refusal = NetplayHelloCompare(mine, LinkPeer(px).peer_hello);

            if (!refusal.empty() && !NetplayHelloSettingsOnly(mine, LinkPeer(px).peer_hello)) {
                JoinRefusedHere(px, refusal);
            }
        }
        LinkPeer(px).peer_hello_got = false;
        return;
    }

    if (now >= LinkPeer(px).heard_report) {
        if (LinkPeer(px).heard_report != std::chrono::steady_clock::time_point{}) {
            std::fprintf(stderr, "netplay: listening (player %d, mode %d): heard %lld datagrams, %lld Hellos in 10 s%s\n", g_link.player.n(),
                         (int) mode, LinkPeer(px).heard_datagrams, LinkPeer(px).heard_hellos,
                         LinkPeer(px).peer_hello_got && LinkPeer(px).peer_hello.session == LinkPeer(px).last_peer_session ? " (the last one's session is the last link's)" : "");
        }
        LinkPeer(px).heard_datagrams = LinkPeer(px).heard_hellos = 0;
        LinkPeer(px).heard_report = now + std::chrono::seconds(10);
    }

    // coop-housemerge: a host that has taken its checkpoint but is not yet at its tick 0 (the new place still loading)
    // links once it is there, so the join catches up from tick 0 instead of a resync that reloads the host's town too
    // (o-opening-resync, 2 joins of 9 right after the opening). Its Hellos keep the joiner waiting meanwhile.
    // So too a host that has no place yet (the title, a new game's opening: its first checkpoint comes as it arrives in its
    // first town): linked there, the join was a resync postponed to the town's arrival, which reloaded it on both copies
    // (o-opening-resync paced, 2026-10-25).
    const bool loading = RootCatch().so.due && !RootCatch().so.on;
    const bool no_place = !RootCatch().so.due && RestartTarget(mode, MapNo, selectMapNo) < 0; // (the link may have opened already)
    // coop-houseenter: not for a merge by her state (she was there first, his checkpoint is not what the merge goes by): her
    // copy links on his Hello at once, and his waiting for his own building's checkpoint left that link one-sided (her copy
    // linked, his never did, l-local-play -HouseEnter 2 runs of 5).
    const bool her_merge = LinkPeer(px).peer_hello_got && LinkPeer(px).peer_hello.stayer != 0 && !CoopWorldsSendsMerge() && StayerMergeOn(px);

    // coop-p2boot: a window that starts with this copy takes the checkpoint now, its place loaded under this copy's card.
    PreloadHostAnswers(px);

    if (g_link.player.host() && LinkPeer(px).peer_hello_got && (loading || no_place) && !her_merge && !RootCatch().so.replay && Catchup(RootCatch()) && !still_start) {
        COOP_LOCAL_FN(log) static std::int64_t said_for = -1;

        if (said_for != (std::int64_t) LinkPeer(px).peer_hello.session) {
            said_for = (std::int64_t) LinkPeer(px).peer_hello.session;
            std::fprintf(stderr, loading ? "netplay: player 2 waits: the checkpoint's place is still loading (the join catches up from its tick 0)\n"
                                         : "netplay: player 2 waits: this copy is in no town or dungeon yet (the join catches up from its first checkpoint)\n");
        }
        return;
    }

    // coop-georamaload (Jep, 2026-10-27: Xiao in the Georama before Toan's first load-in was thrown out of it and his copy never
    // finished loading): her copy waiting to join builds in the Georama (her Hello says so): neither copy starts the link until
    // she closes it, his copy playing on alone meanwhile. Linked there, her state's place checkpoint waited for a walking frame
    // for good (SnapshotQuietTick), behind his black. Unless the other copy has started the link already (a Hello that said
    // otherwise crossed her opening it): one copy linked alone would wait it out. DC_NETPLAY_MUTATE=link_in_georama (twin):
    // the link at once, as before.
    const bool her_builds = !g_link.player.host() ? CoopWorldsPreJoinBuilds() : LinkPeer(px).peer_hello.builds != 0; // (her last Hello's word)

    if (COOP_LOCAL_FN(log) static bool said = false; her_builds != said) {
        said = her_builds;
        std::fprintf(stderr, her_builds ? "netplay: player 2 builds in the Georama: the join waits until she closes it (this copy plays on; frame %lld)\n"
                                        : "netplay: player 2's Georama is closed: the join may go on (frame %lld)\n",
                     (long long) dc::app::GameFrameCount());
    }
    if (her_builds && LinkPeer(px).peer_hello_got && !NetplayPeerLinking() && !NetplayMutated("link_in_georama")) {
        return;
    }

    // coop-stayerhello: the joiner links on the host's link alone (the Hello it links with carries the merge's source); its own
    // Begin first decided the source by its view.
    if (!g_link.player.host() && LinkPeer(px).peer_hello_got && LinkPeer(px).peer_hello.link_source == 0) {
        if (COOP_LOCAL_FN(log) static std::uint32_t said = 0; said != LinkPeer(px).peer_hello.session) {
            said = LinkPeer(px).peer_hello.session;
            std::fprintf(stderr, "netplay: player 1's Hello (session %08x) is no link of its yet: this copy waits for the host's link\n",
                         (unsigned) LinkPeer(px).peer_hello.session);
        }
        return;
    }

    // Test hook (DC_NETPLAY_TEST_LINK_AFTER_BUILDS=1, both copies; coop-georamafix): the first link waits until her copy has
    // built in the Georama once (her copy: her own word; his: her Hello's), as when player 1 is still on the title or the
    // load screen while she waits in town. Since coop-mainmenu her copy starts at his Local pick and links within a few of
    // its frames, before her pad is claimed, so l-local-play -HerGeoramaFirst never had her in the Georama first.
    COOP_LOCAL_FN(test) static bool       built_once = false;

    // coop-replayload test hook (DC_NETPLAY_TEST_LINK_AFTER_PIECE=1, both copies): the copy that is to take the state links
    // only once it has read a catch-up piece of the coming link, so the sender's first pieces always come before its link is
    // up (the race the red merges lost by chance). Since coop-stayerhello the joiner links only on the host's linking Hello,
    // whose link_source names the sender, and only it can wait: the host links first, so a host waiting on her pieces never
    // linked (train 49: her copy waited for his link, his for her piece). No clock: the host's own sending ends the wait. The
    // linking Hello it waited past is the one it links on later (the host's stop once it has linked: -HostFirst never linked).
    COOP_LOCAL_FN(own) static bool       held_hello = false;
    const bool        takes_next = !g_link.player.host() && coop::PlayerFromWire(LinkPeer(px).peer_hello.link_source).has() && coop::PlayerFromWire(LinkPeer(px).peer_hello.link_source) != g_link.player;
    bool              hello_now = LinkPeer(px).peer_hello_got;

    // coop-sixseats test hook (DC_NETPLAY_TEST_BEGIN_AFTER_LOBBY=1): the host's link on a Hello starts only once another copy's lobby message has
    // come after it (up to 3 s), on that held Hello: a pane's lobby message always between player 2's link Hello and the link's start, three
    // seats on one PC's race every run (Begin answered whoever's message came last: DC_NETPLAY_MUTATE=link_answers_last, the twin).
    if (static const bool after_lobby = TestEnvOn("DC_NETPLAY_TEST_BEGIN_AFTER_LOBBY"); after_lobby && g_link.player.host()) {
        COOP_LOCAL_FN(own) static bool                                  pending = false;
        COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point since{};
        const auto                                   now = std::chrono::steady_clock::now();

        if (!pending && hello_now && LinkPeer(px).peer_hello.session != LinkPeer(px).last_peer_session) {
            pending = true;
            since = now;
            std::fprintf(stderr, "netplay: test: the link on a Hello waits for another copy's lobby message after it\n");
        }
        if (pending) {
            if (!NetSocketKeptOtherThanLink() && now - since < std::chrono::seconds(3)) {
                return;
            }
            pending = false;
            hello_now = true; // (the held Hello: peer_hello is still the link's)
            std::fprintf(stderr, "netplay: test: %s after the link Hello: the link goes on\n",
                         NetSocketKeptOtherThanLink() ? "another copy's lobby message came" : "no other copy's lobby message in 3 s");
        }
    }
    // coop-joinload: the host answers a join from a title with its load (the joiner loads in apart; no link), before the
    // worlds' link check (a new copy of a dropped player would be taken there as a rejoin by the host's state).
    if (g_link.player.host() && LinkPeer(px).peer_hello_got && LinkPeer(px).peer_hello.session != LinkPeer(px).last_peer_session) {
        const bool was_sending = g_joinload.sending;

        if (JoinLoadHostAnswers(RootCatch(), px, HelloMake(RootCatch(), px, false))) {
            if (!was_sending) {
                g_link.hello_due = {}; // its answer (kJoinLoads) goes on the next pass, not half a second on
            }
            return;
        }
    }
    // coop-six wave 4 (4g): or the host's word that this copy, back in its group's zone, links again into the lockstep it left (kStarBack: that
    // lockstep's session, the one this copy last linked with). DC_NETPLAY_MUTATE=star_rejoin_off (twin): not taken (it waits apart for good).
    const bool star_back = !g_link.player.host() && LinkPeer(px).peer_hello.start_mode == kStarBack && !NetplayMutated("star_rejoin_off");

    // coop-zonegroups: or his word to merge with another joiner, player 1 elsewhere (NetplayMeet)
    const bool meets = !g_link.player.host() && (LinkPeer(px).peer_hello.start_mode & kMeet) != 0;

    // coop-v04-silentport: or the host who held this copy through his silence: his Hello since it, under the session it left, is his whole word
    // (CoopWorldsMayLink joins back from his state). Asked only on a new session or his star-back/meet word, it waited for his meeting's offer,
    // 0.9-1.5 s past his first word again (3p host cut 5 s: player 3 back 2376 ms). DC_NETPLAY_MUTATE=held_host_link_waits (twin): as before.
    const bool held = px == RootPeer() && !NetplayMutated("held_host_link_waits") && NetplayHostHeldThroughSilence();

    if (hello_now && (LinkPeer(px).peer_hello.session != LinkPeer(px).last_peer_session || star_back || meets || held) && CoopWorldsMayLink()) { // coop-worlds
        held_hello = false;
        LinkPeer(px).peer_hello_got = true; // (linked on the held Hello: the link's traffic filter reads it)
        RememberPeerName(px); // coop-areanotice
        g_prelink_seen = 0;
        NetplayHello mine = HeardHello(px); // coop-linkdir

        if (still_start) { // coop-splitcard: fresh, at its place's first frame as the window is at its own
            mine.fresh = 1;
            mine.digest = StillDigest();
        }
        // (player 1 comes to this copy, alone: it leads a group of one, which takes him in: MeetByHost)
        const bool one = meets && (LinkPeer(px).peer_hello.start_mode & (kMeet - 1)) == CopyBit(g_link.player.get());

        if (Begin(px, mine, one) && one && g_link.up) {
            g_link.meet_copies = 0;
            g_link.stayer_merge = true; // (it stands where it stood)
            HostlessFromHere(px, "player 1 comes to this player, alone");
        }
        if (still_start && g_link.up && !g_link.awaiting_sync) {
            BeginStar(mine, true); // (every other window standing still alike: the same lockstep from tick 0)
            RootCatch().so.due = false;    // (no recording: no one catches up to this tick 0)
            std::fprintf(stderr, "netplay: still start: the lockstep from tick 0 with the copies %02x, no catch-up [t %lld]\n", (unsigned) MembersNow(), LogMs());
        }
    }
}

// Test hook (DC_NETPLAY_TEST_JOIN_WAIT_S=N): a host listening for its first join keeps its --frames budget for up to
// N s of wall clock, so the frames it runs alone (unpaced when headless, about 200 a second) while the joiner boots
// or its test waits (Jep playing, a slow PC) do not count. Without it a title-join test's host could spend its whole
// budget before the joiner picked Join and end cleanly, and the joiner logged "joining player 1" and never linked
// (2026-10-21, about 1 in 3 under load: n-debug-start, t-p2-town-pause, the Triangle menu thread's fast tier). The
// held frames count again from the first link, or after N s. Mutation no_join_hold: the old budget (netplay-joinwait's twin).
// coop-p2boot part 2: the host under its first place's card (coop_boot's CoopAreaCardWaited, each of the load's yields to the
// card and its wait for the card's end; retail's town EditInit spins there mid-init): only what a window that starts with this
// copy needs before the link, never a link (that waits for this copy's tick 0, Listen's coop-housemerge hold): its Hello, what
// came in (the lobby's answer to her window, PlayingReceive), and the preload's answer and pieces. A host that has linked once,
// or whose checkpoint's place is not the one loading, does nothing here.
void UnderCardTick(PeerIx px) {
    if (!g_link.player.host() || !g_link.started || g_link.up || !g_link.listening || g_link.dead || g_links_up > 0 ||
        !(RootCatch().so.due && !RootCatch().so.on) || mode == GAME_MODE_TITLE) {
        return;
    }
    COOP_LOCAL_FN(log) static bool said = false;

    if (!said) {
        said = true;
        std::fprintf(stderr, "netplay: under the card: this host hears its windows while its place loads (mode %d map %d) [t %lld]\n", (int) mode,
                     (int) MapNo, LogMs());
    }
    const auto now = std::chrono::steady_clock::now();

    if (now >= g_link.hello_due) {
        NetplayHello hello = HelloMake(RootCatch(), px, false);

        LinkSend(px, &hello, sizeof hello);
        NetSocketLanBroadcast(&hello, sizeof hello);
        g_link.hello_due = now + std::chrono::milliseconds(500);
        g_link.sent_hello = hello;
        g_link.sent_hello_set = true;
    }
    LinkPeer(px).peer_hello_got = false;
    Receive(RootCatch(), px);
    PreloadHostAnswers(px);
    PreloadHostTick(px);
    PreloadStarTick(); // coop-splitcard: and to every window past player 2
    LinkPeer(px).peer_hello_got = false; // (Listen hears the next one; nothing links here)
}

// coop-zonegroups: the host apart, unlinked: his link opens to pass a group's datagrams on (NetplayMeet); his own play is as it was.
void BeginRelay(int k) {
    [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

    Begin(px, HelloMake(RootCatch(), px, false), true);
}

void HoldBudgetForJoin() {
    static const int wait_s = TestEnvInt("DC_NETPLAY_TEST_JOIN_WAIT_S", 0);
    COOP_LOCAL_FN(test) static bool      done = false;
    COOP_LOCAL_FN(test) static bool      said = false;
    COOP_LOCAL_FN(test) static std::int64_t                          frames = 0;
    COOP_LOCAL_FN(test) static std::int64_t                          held = 0;
    COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point until;

    if (done || wait_s <= 0 || !g_link.player.host()) {
        return;
    }

    auto         now = std::chrono::steady_clock::now();
    std::int64_t count = dc::app::GameFrameCount();

    if (!said) {
        said = true;
        frames = count;
        until = now + std::chrono::seconds(wait_s);
        std::fprintf(stderr, "netplay: test: the frame budget waits up to %d s for the first join\n", wait_s);
        return;
    }

    if (g_link.up || now >= until) {
        done = true;
        std::fprintf(stderr, "netplay: test: the frame budget held %lld frames for the first join (%s)\n", (long long) held,
                     g_link.up ? "linked" : "no join in time");
        return;
    }

    if (!NetplayMutated("no_join_hold")) {
        dc::app::GameExtendFrameBudget(count - frames);
        held += count - frames;
    }

    frames = count;
}

// The socket, the keyboard filter and the diagnostics file; NetplayTick then shakes hands.
bool Open(PeerIx px) {
    const LinkSettings config = Settings();

    g_link.player = coop::PlayerFromWire(config.netplay); // (0, netplay off: nobody)
    // coop-six wave 3 (tests only, Jep 11-21: the third seat stays shut for players until wave 7): DC_NETPLAY_TEST_PLAYER=3..6 makes a
    // joiner's copy (netplay 2) that player, linking to the host as a star's third copy does. Its peer 0 is the host either way.
    // sixlint: a test hook (DC_NETPLAY_TEST_PLAYER) on the joiner's copy
    if (static const int test_player = TestEnvInt("DC_NETPLAY_TEST_PLAYER", 0); g_link.player == coop::PlayerNum{2} && test_player >= 3 && test_player <= coop::kMaxPlayers) {
        g_link.player = coop::PlayerFromWire(test_player);
        std::fprintf(stderr, "netplay: test: this joiner's copy is player %d (DC_NETPLAY_TEST_PLAYER)\n", g_link.player.n());
    }
    // (peer 0, the link's own: a joiner's is the host; a host's the first joiner's seat until a Hello names its player: PeerNamedByHello)
    g_link.peers[0].player = g_link.player.host() ? coop::MaybePlayer{FirstJoinerSeat()} : coop::MaybePlayer{coop::kHost};
    // coop-seatswap (B of player-type, Jep 12-01, tests only): DC_NETPLAY_TEST_SEAT=3..6 on both copies of a two-copy run seats its
    // joiner as that player and nobody as player 2 (a row's same flow at another seat: the outcome must not change). The joiner's copy is
    // that player (as DC_NETPLAY_TEST_PLAYER); the host's first link is with that player (its peer 0), as a group whose player 2 left.
    // DC_NETPLAY_MUTATE=seat_swap_off (the seat rows' twin): player 2 as ever, so the harness's seat check goes red.
    if (static const int seat = TestEnvInt("DC_NETPLAY_TEST_SEAT", 0); seat >= 3 && seat <= coop::kMaxPlayers && g_link.player.has() && !NetplayMutated("seat_swap_off")) {
        if (g_link.player.host()) {
            g_link.peers[0].player = coop::PlayerFromWire(seat);
        } else {
            g_link.player = coop::PlayerFromWire(seat);
        }
        std::fprintf(stderr, "netplay: test: seat swap: the joiner is player %d, nobody player 2 (DC_NETPLAY_TEST_SEAT)\n", seat);
    }
    g_link.delay = config.delay;
    g_link.least_delay = config.delay;
    if (Twin3() && std::getenv("DC_NETPLAY_DELAY") == nullptr) { // coop-inputdelay's twin: the floor of 3, as before
        g_link.delay = g_link.least_delay = 3;
    }
    // A delay given to the launcher (DC_NETPLAY_DELAY) holds; else it grows with the round trip. The
    // delay_env_adapts mutation lets it grow anyway, for net-fixed-delay's twin.
    g_link.adaptive = (std::getenv("DC_NETPLAY_DELAY") == nullptr);
    g_link.session = NewSession();

    NetSocketJoinerPorts(!g_link.player.host());
    // sixlint: the link's other end (a link joins two copies): its port
    if (!NetSocketOpen(config.port + g_link.player.n(), config.peer.c_str(), config.port + LinkPeerPlayer(px).n())) { // (a port per player: the transport's)
        return false;
    }

    // coop-upnp: a host asks the router to forward its port (in the background; NetplayTitleNat may have asked already).
    if (g_link.player.host() && UpnpOn()) {
        NetUpnpStart(config.port + 1);
    }

    // One client hosting: this PC's internet address, asked in the background from the link's own port.
    if (config.one_client && (g_link.player.host() || g_nat == 2 || g_nat == 4) && dc::platform::ConfigGet().netplay_wan_lookup) {
        const char *stun = TestEnv("DC_NETPLAY_STUN");

        NetSocketStunStart(stun != nullptr ? stun : "stun.l.google.com:19302", config.port + g_link.player.n());
    }

    g_link.epoch = std::chrono::steady_clock::now();

    COOP_LOCAL_FN(own) static bool keepalive = false;

    if (!keepalive) {
        keepalive = true;
        g_keepalive_thread = std::thread(Keepalive); // (coop-cand58: joined by NetplayStopThreads)
        std::atexit([] {
            NetplayStopThreads(); // coop-cand58: (done in main as RunGame returns; this for an exit that skips it)
            NetplayExitSay();     // coop-leavefirst: said there already, first (this for an exit that skips main, or the twin)
            CatchReceiverStopAtExit(); // coop-quitcrash
        });
    }

    std::filesystem::path diag = PathsSaveRoot() / "netplay-diag.jsonl";

    g_link.diag = std::fopen(PathsDisplay(diag).c_str(), "w");
    g_link.diag_due = std::chrono::steady_clock::now();

    std::fprintf(stderr, "netplay: floor-builder guards %s\n", PortBuildMapGuardsPlaced() ? "in place" : "NOT in place");
    NetplayHelloLogVersion(); // coop-buildid
    // coop-pt1108s (Jep's 11-08 playtest: "peer 1.2.3.4:47201:47201"): a peer that names its own port (a typed "ip:port", a NAT
    // code's address) shows it once; the socket always took that port (NetSocketOpen), so this was the line only.
    {
        const std::size_t colon = config.peer.rfind(':');
        const bool        named = colon != std::string::npos && config.peer.rfind("steam:", 0) != 0;
        // sixlint: the link's other end (a link joins two copies): its port
        const std::string usual = named ? std::string() : ":" + std::to_string(config.port + LinkPeerPlayer(px).n());

        std::fprintf(stderr, "netplay: player %d, listening on %d, peer %s%s, input delay %d ticks\n", g_link.player.n(), config.port + g_link.player.n(),
                     config.peer.c_str(), usual.c_str(), g_link.delay);
    }

    if (Catchup(RootCatch())) {
        std::fprintf(stderr, "catchup: on: this host records its play, so a join catches up instead of reloading it\n");
    }

    // The co-op features this copy plays with (its config and the launcher's environment), for the launcher audit
    // (l-launcher-features). Catch-up is the host's only.
    std::fprintf(stderr, "netplay: features: worlds %s, menus %s, cameras %s, own bags %s, catch-up %s, party rows %s\n",
                 TestEnvIs("DC_COOP_WORLDS", "0") ? "off" : "on", coop::MenusOn() ? "on" : "off",
                 coop::Enabled() ? "on" : "off", coop::OwnBags() ? "on" : "off",
                 Catchup(RootCatch()) ? "on" : "off", coop::PartyRowsOn() ? "on" : "off"); // (coop-six5 U6: the party rows of Jep's A2)
    return true;
}
} // namespace netplay_internal

// coop-silentrejoin: see netplay.hpp. Its peer 0, the host's link: his last Hello's session is the one this copy went apart from (each
// joiner alike, players 2-6: its own link to the host). Two players: the host goes apart too (CloseSilentApart: a new session), so his
// Hellos come under a new one and his play apart merges as any.
bool NetplayHostHeldThroughSilence() {
    using namespace netplay_internal;
    const PeerIx px = RootPeer(); // (a joiner's peer 0: the host)

    return !g_link.up && g_link.player.joiner() && LinkPeer(px).peer_hello.session != 0 && SilentApartRelinkSessionIs(px, LinkPeer(px).peer_hello.session);
}
