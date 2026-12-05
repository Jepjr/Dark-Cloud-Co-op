// netplay_pieces.cpp: the catch-up's state on the wire: its pieces, blobs and the receiver thread.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_worlds.hpp" // boxclock: CoopWorldsDeltaPastStateSet
#include "coop/coop_items.hpp"  // coop-arrivaldesync: ItemsBytes

namespace {

// The host: a new blob's pieces start with the window the last blob of this catch-up ended with (one link, one catch-up).
// coop-replayspeed: each of the state set's 2 MB parts began again at kPieceWindowStart, so each took some seven rounds of
// the window doubling, one round a frame; with it kept, the parts after the first go in one or two (Jep's house merge:
// her 8 MB state set held his black for ~70 of her ticks). DC_NETPLAY_MUTATE=window_per_blob (twin): a fresh window each.
// The last blob's sending is logged as it is replaced: the rounds (calls that sent pieces) it took, its l-local-play check.
void NextCatchPieces() {
    const PieceSender &last = g_catch.out_pieces;
    const int          window = NetplayMutated("window_per_blob") ? kPieceWindowStart : last.window;

    if (g_catch.out_id > 1 && last.began != std::chrono::steady_clock::time_point{}) {
        // coop-steamrate: and the blob's bytes over that time, the rate it reached the other copy at (Jep's two-PC joins read here).
        // coop-pagediff: the time ends when the blob was all held, not when the next began (the page list's next waits on the
        // taker's landing).
        const auto      ended = g_catch.out_held_at != std::chrono::steady_clock::time_point{} ? g_catch.out_held_at : std::chrono::steady_clock::now();
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(ended - last.began).count();

        std::fprintf(stderr, "catchup: blob %u went in %u rounds, %u pieces (%u again), %lld ms; window %d; delivered %.2f MB/s\n", g_catch.out_id - 1,
                     last.rounds, last.sends, last.again, ms, last.window, ms > 0 ? (double) last.bytes / 1048576.0 / ((double) ms / 1000.0) : 0.0);
        if (last.queue_rate > 0) {
            std::fprintf(stderr, "catchup: blob %u over Steam: its rate %d KB/s, its queue at most %d KB; paced at most %d KB/s, delivered at most %d KB/s, "
                                 "%u back-offs, %u refused as full\n",
                         g_catch.out_id - 1, last.queue_rate / 1024, last.queue_peak / 1024, last.pacer.pace_peak / 1024, last.pacer.delivered_peak / 1024,
                         last.pacer.backoffs, last.refused);
        } else if (last.pacer.direct) {
            std::fprintf(stderr, "catchup: blob %u direct: paced at most %d KB/s, delivered at most %d KB/s, %u back-offs, acknowledged in %.0f ms (straying %.0f; the link's round trip %.0f ms), overdue %d ms\n",
                         g_catch.out_id - 1, last.pacer.pace_peak / 1024, last.pacer.delivered_peak / 1024, last.pacer.backoffs, last.pacer.ack_ms, last.pacer.ack_dev_ms, LinkPeer().rtt_avg_ms,
                         last.pacer.overdue_ms);
        }
        // coop-offthread: where its sends ran (x-town-stayermenu reads it)
        std::fprintf(stderr, "catchup: blob %u sends: %u on the game thread, %u on the send thread; the game thread's longest send call %.1f ms\n",
                     g_catch.out_id - 1, last.sends_here, last.sends_off, last.call_ms_max);
        SteamLinkLine("catchup: blob", g_catch.out_id - 1);
    }

    // coop-steamrate: the pace carries on too (its samples start again with the new blob's pieces).
    PiecePacer pacer = last.pacer;

    pacer.sample_at = pacer.token_at = std::chrono::steady_clock::time_point{};
    pacer.pace_peak = pacer.delivered_peak = 0;
    pacer.backoffs = 0;
    g_catch.out_pieces = PieceSender{};
    g_catch.out_pieces.window = window;
    g_catch.out_pieces.pacer = pacer;
    g_catch.out_held_at = {};
}

// coop-joinstuck: the host: part g_catch.out_part of a blob past one blob's pieces (g_catch.out_whole) as the blob in flight, a blob id
// of its own (as the state set's parts): kBlobPartMark, the part, the count, its length, then its bytes.
void CatchBlobPart() {
    std::vector<unsigned char> &out = g_catch.out;
    const std::size_t           at = g_catch.out_part * kSnapPartBytes;
    const std::size_t           length = std::min(kSnapPartBytes, g_catch.out_whole.size() - at);
    auto put = [&](std::uint32_t value) {
        for (int i = 0; i < 4; i++) {
            out.push_back((unsigned char) (value >> (8 * i)));
        }
    };

    out.clear();
    put(kBlobPartMark);
    put((std::uint32_t) g_catch.out_part);
    put((std::uint32_t) g_catch.out_parts);
    put((std::uint32_t) length);
    out.insert(out.end(), g_catch.out_whole.begin() + (std::ptrdiff_t) at, g_catch.out_whole.begin() + (std::ptrdiff_t) (at + length));
    g_catch.out_id++;
    std::memset(g_catch.out_held, 0, sizeof g_catch.out_held);
    NextCatchPieces();
    std::fprintf(stderr, "catchup: blob %u: part %zu of %zu of a blob of %zu bytes, %zu bytes [t %lld]\n", g_catch.out_id, g_catch.out_part + 1, g_catch.out_parts,
                 g_catch.out_whole.size(), out.size(), LogMs());
}
} // namespace
namespace netplay_internal {

// The host: the next blob, its pads from..to (runs of one pad: count, buttons, sticks), the checkpoint first if asked,
// and J if it is the last.
bool         g_star_blob = false;       // coop-six wave 4 (4f): CatchBlob for a star join (StarJoinServe sets it in its scope)
COOP_LOCAL(g_star_blob, "this copy's link: the pieces it receives (transport)");

const InputPadState &SoloPadAt(std::int64_t tick, int lane) {
    static const InputPadState neutral = Neutral();
    const std::size_t          at = lane < 2 ? (std::size_t) tick * 2 + (std::size_t) lane : (std::size_t) tick * 4 + (std::size_t) (lane - 2);
    const auto                &pads = lane < 2 ? g_solo.pads : g_solo.more;

    return at < pads.size() ? pads[at] : neutral;
}

constexpr std::uint32_t kRunAsked = 0x80000000u; // coop-questionhold: a blob's run of pads (below)

void CatchBlob(std::int64_t from, std::int64_t to, bool checkpoint, std::int64_t join, bool snap_follows) {
    std::vector<unsigned char> &out = g_catch.out;
    auto put = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; i++) {
            out.push_back((unsigned char) (value >> (8 * i)));
        }
    };

    out.clear();
    put((std::uint32_t) from, 4);
    put((std::uint32_t) to, 4);
    put(snap_follows ? kSnapFollows : join < 0 ? kNone : (std::uint32_t) join, 4); // coop-floorjoin2: kSnapFollows
    put(checkpoint ? (std::uint32_t) g_solo.checkpoint.size() : 0, 4);

    if (checkpoint) {
        out.insert(out.end(), g_solo.checkpoint.begin(), g_solo.checkpoint.end());
        g_catch.deltas_sent = 0;
    }

    // coop-worlds: player 2's progress the recording holds and no blob has carried yet: all of it with the checkpoint, then
    // what came in since. Player 2's copy goes on sending her changes from apart until the lockstep, and one the host applied
    // after the checkpoint had gone was in its play and not in her replay (T24 desync B, w-world-split -Case merge-catchup
    // about one run in three on a loaded PC: SaveData 0x12A0, Matataki's plot she had built, at the first checksum).
    // DC_NETPLAY_MUTATE=checkpoint_deltas_only (twin): only the checkpoint's blob carries them, as before.
    const std::size_t first = g_catch.deltas_sent;
    const std::size_t count = checkpoint || !NetplayMutated("checkpoint_deltas_only") ? g_solo.deltas.size() - first : 0;

    put((std::uint32_t) count, 4);

    for (std::size_t i = first; i < first + count; i++) {
        put((std::uint32_t) g_solo.deltas[i].tick, 4);

        for (std::int32_t value : g_solo.deltas[i].value) {
            put((std::uint32_t) value, 4);
        }
    }

    g_catch.deltas_sent = first + count;

    // The last blob, in a town: the town's Georama in the host's SaveData as it is at J, its live Georama written in first,
    // for the joiner to take there (EnterLockstep). That alone: the rest of the SaveData is the replay's, and on a floor
    // (or with her own bag swapped in) the host's whole SaveData put her copy's dungeon state out from under its floor
    // (bf806f0: P2's copy crashed in CFrame::GetLWMatrix at a floor-1 catch-up's lockstep). DC_NETPLAY_MUTATE=no_join_save
    // (twin): none.
    // (coop-weaktwins: the floor case's twin, join_whole_save, sent the whole SaveData again; it is gone. A floor join takes
    // the host's state set since coop-floorsnap, so the host's whole SaveData at J was what her copy held already and the
    // twin passed: o-opening-resync -CrashOnly has no twin now.)
    SV_GEORAMA_DATA *town = mode == GAME_MODE_EDIT && SaveData != nullptr && MapNo >= 0 && MapNo < 200 ? SaveData->GetGrdData(MapNo) : nullptr;
    // (coop-six wave 4, 4f: none for a star join: writing the host's live Georama into its save at J changed the host's copy alone, not
    // the others' already in its group (OUT OF SYNC at the first compare after J, 20 bytes of town 0's Georama); the joiner's snapshot and
    // replay give it the host's save as the group has it. DC_NETPLAY_MUTATE=star_join_save (twin): as for two players.)
    const bool       with_save = join >= 0 && town != nullptr && !NetplayMutated("no_join_save") && (!g_star_blob || NetplayMutated("star_join_save"));

    if (with_save) {
        CoopTownGeoramaToSave();
    }

    put(with_save ? (std::uint32_t) MapNo : kNone, 4);
    put(with_save ? (std::uint32_t) sizeof *town : 0, 4);

    if (with_save) {
        out.insert(out.end(), (const unsigned char *) town, (const unsigned char *) town + sizeof *town);
    }
    // coop-arrivaldesync (v0.3 landing, test_arrivals his_arrival_before_her_hello: OUT OF SYNC at tick 120, every resync after it): the
    // town's list of buildings has its ids in the party's lists (coop_items.cpp g_held, coop-itemloss2), so they go with it, as he has
    // them at J. DC_NETPLAY_MUTATE=join_items_left (twin): none, her replay's ids under his list, as before.
    // (packed, the state set's LZ: 22 KB of mostly empty places, a few hundred bytes on the wire)
    std::vector<unsigned char> items;

    if (with_save && !NetplayMutated("join_items_left")) {
        SnapshotPack(coop::ItemsBytes(), items);
    }
    put((std::uint32_t) items.size(), 4);
    out.insert(out.end(), items.begin(), items.end());

    // coop-joinlobby: the last blob of a join from the host: the joiner's pick (its card's, LateJoin): its member and its
    // profile's bag, which both copies give at J (EnterLockstep). Not a merge by her state (her copy sends then).
    g_catch.pick_set = false;
    g_catch.pick_bag.clear();
    // (coop-six wave 4, 4f: none for a star join: its copy gave it as player 2's member, SetPick(1), on its own copy alone, OUT OF SYNC
    // at the first compare after J; a joiner past player 2's pick, given on every copy of its group at J, is still to come)
    if (join >= 0 && g_link.player.host() && !g_star_blob) {
        g_catch.pick_set = coop::lobby::JoinPickTake(g_catch.pick_member, g_catch.pick_name);
        if (g_catch.pick_set) {
            coop::ProfileBagsJoinBag(JoinerPlayer(), g_catch.pick_name, g_catch.pick_bag);
        }
    }
    put(g_catch.pick_set ? (std::uint32_t) g_catch.pick_member : kNone, 4);
    {
        char name[16] = {};

        std::snprintf(name, sizeof name, "%s", g_catch.pick_set ? g_catch.pick_name.c_str() : "");
        out.insert(out.end(), (const unsigned char *) name, (const unsigned char *) name + sizeof name);
    }
    put((std::uint32_t) g_catch.pick_bag.size(), 4);
    out.insert(out.end(), g_catch.pick_bag.begin(), g_catch.pick_bag.end());
    // coop-b4arrive: the last blob of a join over the joiner's own arrival (the host's cut word): where both copies go on with it at
    // J, the record's tick her screen had reached (her word, kEntranceShownMagic); 0 if it never came (her first frames again).
    g_catch.entrance_from = join >= 0 && g_link.cut_word.has() ? std::max(g_catch.entrance_shown, 0) : -1;
    put(g_catch.entrance_from < 0 ? kNone : (std::uint32_t) g_catch.entrance_from, 4);
    // coop-p2tick: the sender's merge word (EnterLockstep, CompareChecksum), in every blob (read with the last)
    g_catch.join_merge = join >= 0 && CoopWorldsPairApart();
    put(g_catch.join_merge ? 1u : 0u, 4);
    if (g_catch.entrance_from >= 0) {
        std::fprintf(stderr, "catchup: the last blob says player %d's arrival goes on from record tick %d at J (her word %d)\n", g_link.cut_word.n(),
                     g_catch.entrance_from, g_catch.entrance_shown);
    }
    if (g_catch.pick_set) {
        std::fprintf(stderr, "catchup: the last blob carries the joiner's pick: %d (%s), its bag %s\n", g_catch.pick_member,
                     g_catch.pick_name.empty() ? "no profile" : g_catch.pick_name.c_str(), g_catch.pick_bag.empty() ? "not changed" : "given");
    }

    // coop-six wave 4 (4f): a star join's blobs (the host serving a joiner beside its running lockstep, StarJoinServe) carry both lanes,
    // players 1 and 2 (both play in the recording). 0: one lane. (R1 step 2: no copy set and no first own tick with the last one: the
    // join's command, kCmdMembers, is in the recording on its tick, J - 1, and says both.)
    // (coop-six wave 4 (4g): bits 16-23 the lanes it carries: 2, or every player's, kMaxPlayers, with players 3-6 after players 1-2)
    const int blob_lanes = g_star_blob && !g_solo.more.empty() && !NetplayMutated("star_lanes_two") ? coop::kMaxPlayers : 2;

    // (coop-onesender: bit 1, a lone player's last blob: Catch::joiner_rests)
    g_catch.joiner_rests = join >= 0 && !g_star_blob && !NetplayMutated("lone_waits_first_pads");
    put(g_star_blob ? 1u | (std::uint32_t) blob_lanes << 16 : g_catch.joiner_rests ? 2u | (std::uint32_t) JoinFirstDelay() << 8 : 0u, 4);
    // coop-presshook: a NEW word after the star words and the host's next copy set (the lanes' header bits stay theirs): the host's menu-press clock start for a star joiner
    put(g_star_blob && join >= 0 && g_test_press_start >= 0 ? (std::uint32_t) g_test_press_start : kNone, 4);
    // coop-jointick: and the host's press clock's lockstep start (kNone: none, -1 there too), the joiner's after a resync (TestPressLockstepFrom)
    put(g_star_blob && join >= 0 && TestPressLockstepFrom() >= 0 ? (std::uint32_t) TestPressLockstepFrom() : kNone, 4);

    // coop-localfix2: the sender's own pad (player 2's for her merge; the other's is at rest in a recording).
    const auto lane_pad = SoloPadAt;
    // coop-questionhold: a run's top bit is that player's question up on its ticks (a star join's: none, its group's questions are shared state)
    const auto asked = [](std::int64_t tick) { return !g_star_blob && (std::size_t) tick < g_solo.asked.size() && g_solo.asked[(std::size_t) tick] != 0; };

    for (int lane = g_star_blob ? 0 : SourceLane(), last_lane = g_star_blob ? blob_lanes - 1 : lane; lane <= last_lane; lane++) {
        for (std::int64_t tick = from; tick < to;) {
            const InputPadState &pad = lane_pad(tick, lane);
            std::int64_t         run = 1;

            while (tick + run < to && std::memcmp(&lane_pad(tick + run, lane), &pad, sizeof pad) == 0 && asked(tick + run) == asked(tick)) {
                run++;
            }

            put((std::uint32_t) run | (asked(tick) ? kRunAsked : 0u), 4);
            put(pad.buttons, 2);
            put(pad.left_x, 1);
            put(pad.left_y, 1);
            put(pad.right_x, 1);
            put(pad.right_y, 1);
            put((std::uint32_t) pad.steer, 4); // coop-wave3: the steer row
            tick += run;
        }
    }

    g_catch.sent_to = to;
    g_catch.join_tick = join;
    g_catch.out_whole.clear();
    g_catch.out_part = g_catch.out_parts = 0;
    // coop-joinstuck: past one blob's pieces, in parts (CatchBlobPart; the next goes as the last is held, CatchOutHeld)
    if (out.size() > (std::size_t) kChunks * kChunkBytes && !NetplayMutated("blob_one_part")) {
        std::fprintf(stderr, "catchup: blob %u: ticks %lld to %lld%s, %zu bytes%s, past one blob's %d: in parts [t %lld]\n", g_catch.out_id + 1, (long long) from,
                     (long long) to, checkpoint ? " with the checkpoint" : "", out.size(), join >= 0 ? ", the last: the lockstep starts there" : "",
                     kChunks * kChunkBytes, LogMs());
        g_catch.out_whole.swap(out);
        g_catch.out_parts = (g_catch.out_whole.size() + kSnapPartBytes - 1) / kSnapPartBytes;
        CatchBlobPart();
        return;
    }
    g_catch.out_id++;
    std::memset(g_catch.out_held, 0, sizeof g_catch.out_held);
    NextCatchPieces();
    g_catch.out_pieces.last = join >= 0;
    std::fprintf(stderr, "catchup: blob %u: ticks %lld to %lld%s, %zu bytes%s [t %lld]\n", g_catch.out_id, (long long) from, (long long) to,
                 checkpoint ? " with the checkpoint" : "", out.size(), join >= 0 ? ", the last: the lockstep starts there" : "", LogMs());
}

// coop-soakapart2 (the v0.2 pre-soak, seed 1142 again: OUT OF SYNC at tick 60, his menu open on her copy alone): the recorded changes
// the host's state set holds, which the joiner skips (the set has them). They were told by tick (those up to S), but a take at tick S
// comes before changes recorded on S (his menu's close and melt, recorded at 2 after the take of 2): those were skipped and never
// applied on her copy. The host now says how many of its recorded changes its set holds (g_snap.deltas, with each part), and the
// joiner skips exactly those, in the host's order (its list is the host's: all with the checkpoint, then the newer).
// DC_NETPLAY_MUTATE=snap_deltas_by_tick (twin): up to S by tick, as before.
void SnapDeltasSkip(const char *when) {
    const bool by_tick = NetplayMutated("snap_deltas_by_tick");

    while (g_solo.next_delta < g_solo.deltas.size() &&
           (by_tick ? g_solo.deltas[g_solo.next_delta].tick <= g_snap.in_tick : g_solo.next_delta < (std::size_t) g_snap.in_deltas)) {
        if (g_solo.deltas[g_solo.next_delta].value[0] == kWhatHostCopies) { // (coop-replayseats: the group's set holds on past the state set)
            MembersRecorded(g_solo.deltas[g_solo.next_delta++].value);
            continue;
        }
        CoopWorldsDeltaPastStateSet(g_solo.deltas[g_solo.next_delta].value); // (boxclock: the lone town clock's word holds on past it)
        std::fprintf(stderr, "catchup: change %zu (recorded at tick %lld) %s: in the state set of tick %lld (it holds %u), skipped\n", g_solo.next_delta,
                     (long long) g_solo.deltas[g_solo.next_delta].tick, when, (long long) g_snap.in_tick, g_snap.in_deltas);
        g_solo.next_delta++;
    }
}

// The host: part `part` of `parts` of the snapshot as a blob (CatchBlob's header with kSnapMark).
void SnapBlob(std::size_t part, std::size_t parts, const unsigned char *data, std::size_t length, std::uint32_t mark) {
    std::vector<unsigned char> &out = g_catch.out;
    auto put = [&](std::uint32_t value) {
        for (int i = 0; i < 4; i++) {
            out.push_back((unsigned char) (value >> (8 * i)));
        }
    };

    out.clear();
    g_catch.out_whole.clear(); // coop-joinstuck: no parted blob in flight
    g_catch.out_part = g_catch.out_parts = 0;
    put(mark);
    put((std::uint32_t) part);
    put((std::uint32_t) parts);
    put((std::uint32_t) length);
    put((std::uint32_t) g_snap.tick);
    put(g_snap.deltas); // coop-soakapart2
    out.insert(out.end(), data, data + length);
    g_catch.out_id++;
    std::memset(g_catch.out_held, 0, sizeof g_catch.out_held);
    NextCatchPieces();
    std::fprintf(stderr, "catchup: blob %u: snapshot part %zu of %zu, %zu bytes (tick %lld) [t %lld]%s\n", g_catch.out_id, part + 1, parts, out.size(),
                 (long long) g_snap.tick, LogMs(), mark == kPageListMark ? " (coop-pagediff: the page list)" : mark == kPageDiffMark ? " (coop-pagediff: the pages)" : "");
}

// How long the host waits for a piece's acknowledgement before it sends the piece again: the round trip and a
// margin, 250 ms before the link has measured one.
int PieceOverdueMs() {
    return LinkPeer().rtt_avg_ms < 0.0 ? 250 : std::clamp((int) (LinkPeer().rtt_avg_ms * 1.25) + 40, 60, 1000);
}

// The host: the pieces of `data` the joiner does not hold (`held`, from its acknowledgements), as many as the window
// allows unacknowledged, each again only once its acknowledgement is overdue. Call it as often as you like: it sends
// what the acknowledgements since the last call make room for.
// coop-joinload: magic, the pieces' kind (kChunkMagic: a resync's or a catch-up's; kLoadPieceMagic: a join's load).
void SendPieces(PieceSender &out, const std::vector<unsigned char> &data, const std::uint32_t *held, std::uint32_t tick, std::uint32_t magic) {
    using Clock = std::chrono::steady_clock;

    // coop-offthread: the game thread's time in this call (the blob's line says its longest)
    struct CallClock {
        PieceSender      &out;
        Clock::time_point at = Clock::now();
        ~CallClock() { out.call_ms_max = std::max(out.call_ms_max, std::chrono::duration<double, std::milli>(Clock::now() - at).count()); }
    } call_clock{out};

    static const bool burst = NetplayMutated("burst_pieces");
    static const bool fixed = NetplayMutated("fixed_pace");
    COOP_LOCAL_FN(test) static int        blobs = 0;
    const bool        once = blobs > 1 && NetplayMutated("no_retransmit");
    auto              now = Clock::now();
    auto              overdue = std::chrono::milliseconds(burst ? 30 : PieceOverdueMs());
    std::uint32_t     count = (std::uint32_t) ((data.size() + kChunkBytes - 1) / kChunkBytes);

    // coop-joinstuck: a blob is kChunks pieces at most (the acknowledgement's bitmap, the joiner's checks, out's arrays): past it no
    // piece goes (the joiner would drop each, and out's arrays end at kChunks), said once a blob. Its maker sends it in parts.
    if (count > (std::uint32_t) kChunks) {
        if (out.began == Clock::time_point{}) {
            out.began = now;
            std::fprintf(stderr, "pieces: a blob of %zu bytes is %u pieces, past one blob's %d: none sent (its maker sends such a blob in parts) [t %lld]\n",
                         data.size(), count, kChunks, LogMs());
        }
        return;
    }

    if (out.window == 0) {
        out.window = PieceWindowFirst();
        COOP_LOCAL_FN(log) static std::uint32_t told = 0; // coop-p2tick: once a link (the line whole in one write: this may be the send thread)

        if (out.window == kChunks && told != LinkPeer().peer_hello.session) {
            char      line[160];
            const int length = std::snprintf(line, sizeof line, "netplay: a link to a window of this PC: its first window %d pieces (a whole part)\n", out.window);

            told = LinkPeer().peer_hello.session;
            std::fwrite(line, 1, (std::size_t) std::max(0, std::min(length, (int) sizeof line - 1)), stderr);
        }
    }
    long long         since = out.paced == Clock::time_point{} ? kFixedBurst
                                                               : std::chrono::duration_cast<std::chrono::milliseconds>(now - out.paced).count() * kFixedPerMs;
    int               budget = burst ? (now - out.paced >= overdue ? kChunks : 0) : fixed ? (int) std::min<long long>(since, kFixedBurst) : kChunks;
    int               queued = 0, rate = 0;
    int               in_flight = 0;
    std::uint32_t     held_count = 0;
    bool              late = false;
    Clock::time_point late_sent{}; // coop-replayload: when the oldest overdue piece went
    std::uint32_t     late_lo = 0, late_hi = 0; // and the first and last overdue (the log's)
    bool              paced = false;
    bool              direct = false;
    const bool        steam = NetSocketQueueOf(LinkSocketPeer(), queued, rate) && rate > 0;
    // coop-offthread: over UDP the pieces go on PieceSends' thread
    static const bool on_tick = NetplayMutated("send_on_tick");
    // (coop-six wave 4, 4f: the send thread sends to peer 0, the link's own: pieces to another peer, a star join's, go on the tick)
    const bool        off_thread = !steam && !on_tick && !NetSocketQueueOf(LinkSocketPeer(), queued, rate) && g_link.cur_peer == 0;

    // Over Steam: no more than kSteamQueueMs of sending waits in its queue, and that wait counts in the overdue time.
    if (!burst && steam && !NetplayMutated("steam_queue_blind")) {
        int room = (int) ((long long) rate * kSteamQueueMs / 1000) - queued;

        budget = std::min(budget, std::max(0, room) / (int) sizeof(Chunk));
        overdue += std::chrono::milliseconds(kSteamQueueMs);
        out.queue_rate = rate;
        out.queue_peak = std::max(out.queue_peak, queued);
        paced = !fixed && NetSteamPaced();
    } else if (!burst && !steam && !fixed && !NetplayMutated("direct_pace_off")) {
        // coop-pacedirect: over UDP the pacer, kDirectCeiling its ceiling.
        rate = kDirectCeiling;
        paced = direct = true;
    }

    // coop-steamrate: the pacer's tokens (PiecePacer), whatever this call sends.
    PiecePacer &pacer = out.pacer;

    if (paced) {
        if (pacer.pace == 0) {
            pacer.pace = direct ? rate : std::min(rate, kPaceStart);
        }
        pacer.pace = std::clamp(pacer.pace, std::min(rate, kPaceMin), rate);
        pacer.direct = direct;

        // (Direct: the time since the last call's worth, at least kDirectBurstMs: the calls come once a frame, and frames
        // of 30-50 ms are common, so a cap of one 17 ms frame threw the rest of the pace away and the pacer sent half of it,
        // its samples "held back", the pace never grew. Nothing saved up past that: after a pause, one burst's worth. A
        // blob's first call too, not kPaceBurstPieces: each part would lose a frame.)
        const double since = pacer.token_at == Clock::time_point{} ? 0.0 : std::chrono::duration<double>(now - pacer.token_at).count();
        const double cap = direct ? (double) pacer.pace * std::max(since, kDirectBurstMs / 1000.0)
                                  : std::max<double>((double) pacer.pace * kSteamQueueMs / 1000.0, (double) kPaceBurstPieces * sizeof(Chunk));

        if (pacer.token_at == Clock::time_point{}) {
            pacer.tokens = direct ? cap : (double) kPaceBurstPieces * sizeof(Chunk);
        } else {
            pacer.tokens = std::min(cap, pacer.tokens + pacer.pace * since);
        }
        pacer.token_at = now;
        pacer.pace_peak = std::max(pacer.pace_peak, pacer.pace);
    }

    // coop-pacerdark (Jep, 2026-11-01; x-floor-join-late-seamless under 100 ms of lag crawled: blob 3 in 820 rounds, 637 of 2685
    // again, 24 s, 11 back-offs down to 373 KB/s): a piece's acknowledgement comes a round trip after it, but the overdue
    // bound came from the link's measured round trip, 250 ms before the link has one, so under lag every piece went again
    // before its acknowledgement could arrive, every round read as lossy and the pace backed off and off. The bound now
    // follows the acknowledgement latency the pacer sees itself (first sends, averaged), a quarter and 40 ms over it.
    // DC_NETPLAY_MUTATE=overdue_link_rtt (twin, mp-direct-join-lag150~twin): the link's bound alone, as before.
    if (direct && !NetplayMutated("overdue_link_rtt")) {
        // (no acknowledgement seen yet, and no round trip from the link: a title join's first part goes out at the ceiling in
        // under a round trip, so by the old 250 ms every piece of it was overdue before its acknowledgement could arrive and
        // went again once (989 of 8789 again under a 150 ms relay, with the bound following the latency from the second part on);
        // until the first acknowledgement the bound is a second)
        // (the average plus four deviations plus 40 ms, a round-trip timer's bound: the acknowledgements of a part stray past
        // the average as the receiver works through it)
        // (the deviation never under an eighth of the average: a part's acknowledgements come near-identical, so the averaged
        // deviation fell to 0 within one part and the bound sat 40 ms over the average; then under a 150 ms relay with the PC
        // loaded the acknowledgements came 312 to 371 ms and a whole 1024-piece window went again (1477 of 9279, 15.9%))
        const double dev = std::max(pacer.ack_dev_ms, pacer.ack_ms / 8.0);
        const int bound = pacer.ack_ms > 0.0 ? (int) (pacer.ack_ms + 4.0 * dev) + 40 : LinkPeer().rtt_avg_ms < 0.0 ? 1000 : 0;

        overdue = std::max(overdue, std::chrono::milliseconds(std::clamp(bound, 60, 2000)));
        // coop-loadreds (test-time plan WS5, mp-direct-join-outage under load): on a busy PC the joiner's map load strays its
        // acknowledgements (278-444 ms, straying 300), this bound climbs to 1.5-2 s and a real outage then costs two overdue
        // times more (the probe, then the lost tail: 5.2 s against 3.1 s), no loss and no desync. Test hook
        // DC_NETPLAY_TEST_OVERDUE_MS=N: that bound on a quiet PC.
        static const int overdue_floor = TestEnvInt("DC_NETPLAY_TEST_OVERDUE_MS", 0);

        overdue = std::max(overdue, std::chrono::milliseconds(overdue_floor));
    }
    if (direct) {
        pacer.overdue_ms = (int) overdue.count(); // (coop-fx51b: mp-direct-join-lag150 sets it against the acknowledgements)
    }

    // coop-onesender (12-04, a bad link: a join's last piece lost twice): it went again once overdue, 0.7 s there, and whoever was there first gives up an
    // arriver not heard 1.4 s after it: the whole catch-up ran again, 18 s. It is small: again each 100 ms till it is held.
    // DC_NETPLAY_MUTATE=last_piece_slow (twin): once overdue, as before.
    const bool last = out.last && count <= 32 && !NetplayMutated("last_piece_slow");

    if (last) {
        overdue = std::min(overdue, std::chrono::milliseconds(100));
    }
    // (tests, DC_NETPLAY_TEST_LAST_LOST_MS=N: what is sent of a join's last blob in its first N ms is lost on the way)
    static const int lost_ms = TestEnvInt("DC_NETPLAY_TEST_LAST_LOST_MS", 0);
    const bool       lost = out.last && lost_ms > 0 && (out.began == Clock::time_point{} || now - out.began < std::chrono::milliseconds(lost_ms));

    if (budget <= 0 || count == 0) {
        return;
    }

    if (out.began == Clock::time_point{}) {
        out.began = now;
        blobs++;
    }
    out.bytes = data.size();

    out.paced = now;

    std::int64_t held_last = -1; // coop-fx51b: the highest piece held (a lost tail lies past it)

    // coop-burstloss (resync-pack's lag-profile resyncs, 15 pieces in 1.1 to 4.2 s): the pieces of one call go in index order at one
    // send time, so a lost piece of a burst was never sent before a piece held, by time alone: RACK's rule never showed it lost, the
    // host took it as silence and sent one probe each overdue time (k pieces lost, k overdue times). Send order is time, then index:
    // a piece overdue that went before one held is lost, and the lost ones go again together; a lost tail (none sent after it held)
    // is still probed as into silence. DC_NETPLAY_MUTATE=rack_by_send (twin): by send time alone, as before.
    static const bool by_time = NetplayMutated("rack_by_send");
    auto              sent_before = [&](Clock::time_point a, std::uint32_t a_i, Clock::time_point b, std::uint32_t b_i) {
        return a < b || (!by_time && a == b && a_i < b_i);
    };
    std::uint32_t late_index = 0; // coop-burstloss: the index of the oldest overdue piece (late_sent's)

    for (std::uint32_t i = 0; i < count && !burst; i++) {
        if ((held[i / 32] & (1u << (i % 32))) != 0) {
            held_count++;
            held_last = i;

            // coop-replayload: the newest send acknowledged (a piece sent once: a resent one's acknowledgement may be its first's)
            if ((out.resent[i / 32] & (1u << (i % 32))) == 0 && sent_before(out.acked_sent, out.acked_index, out.sent_at[i], i)) {
                out.acked_sent = out.sent_at[i];
                out.acked_index = i;
            } else if ((out.resent[i / 32] & (1u << (i % 32))) != 0 && sent_before(out.resent_held_sent, out.resent_held_index, out.sent_at[i], i)) {
                out.resent_held_sent = out.sent_at[i];
                out.resent_held_index = i;
                out.resent_held_at = now;
                out.resent_held_first = out.resent_held_first == Clock::time_point{} ? now : out.resent_held_first;
            }
        } else if (out.sent_at[i] != Clock::time_point{}) {
            if (now - out.sent_at[i] < overdue) {
                in_flight++;
            } else {
                late_index = late && !(out.sent_at[i] < late_sent) ? late_index : i;
                late_sent = late && late_sent < out.sent_at[i] ? late_sent : out.sent_at[i];
                late_lo = late ? late_lo : i;
                late_hi = i;
                late = true;
            }
        }
    }

    // The window: one more for each piece acknowledged since the last call, half when one is overdue (once a round trip).
    if (held_count > out.held_seen) {
        out.window = std::min<int>(kChunks, out.window + (int) (held_count - out.held_seen));
        out.held_seen = held_count;
        out.held_at = now;
    }

    // coop-mpdjflake (Jep, 2026-10-31; the mp-direct-join flakes under load): a receiver that has gone silent, no new
    // acknowledgement for an overdue time while pieces are overdue (the joiner loading its map as the snapshot streams, a
    // copy the PC did not schedule), is not a lossy path. Into silence one overdue piece goes again per overdue time (a
    // probe), not the whole window, the window is not halved and the pacer takes no loss from such a round. Before, the
    // whole window went again every overdue time (128 duplicates in a 2 MB part), the round read as lossy, the pace fell to
    // next to nothing and climbed back a quarter a round: 8 MB in 3.3 s instead of 0.7. DC_NETPLAY_MUTATE=resend_into_silence
    // (twin, mp-direct-join-stall~twin): as before.
    // coop-replayload (train 48's runs under load: blob 1 of every red house-out merge "111 pieces (32 again)", the pace
    // backed off to the stall's delivery, 26 to 65 MB/s, and held every 2 MB part after to 2 to 5 rounds): his copy came out
    // of its 850-930 ms load wait at the merge and acknowledged part of a burst (32 of the checkpoint's pieces, or the first
    // half of a part while the second half was still on its way), then went quiet again; the rest of that burst, overdue,
    // went again as lost (31 again 16 ms after his acknowledgement, the pieces 1032 ms old). They were only behind: an
    // acknowledgement shows a piece lost only once a piece sent after it is held (RACK's rule, by send). Until then the late
    // pieces wait on his reading, a probe each overdue time as into silence. A path that drops pieces still shows it: the
    // next round's pieces come to be held, or (a part's last pieces lost, none sent after them) an overdue time passes after
    // a piece sent again is held and they are still not. DC_NETPLAY_MUTATE=silence_from_last_ack (twin,
    // l-local-play-houseout-stall~silence): silence only an overdue time after his last acknowledgement, as before.
    // coop-joinbudget (mp-direct-join-bottleneck with a 128-piece first window: part 1's last 650 pieces went 3 a second for
    // 130 s): with every piece of a part sent once, a lost tail shows only by a resent piece held and an overdue time after
    // it, but each probe into the "silence" was held a round trip later and moved that time on, so the overdue time never
    // passed: one probe each overdue time, for good. It counts from the first resent piece held while pieces are late.
    // DC_NETPLAY_MUTATE=probe_wait_from_last (twin, mp-direct-join-tailloss~twin): from the last, as before.
    static const bool probe_wait_last = NetplayMutated("probe_wait_from_last");

    if (!late) {
        out.resent_held_first = Clock::time_point{};
    }
    const Clock::time_point heard = out.held_at == Clock::time_point{} ? out.began : out.held_at;
    const bool              silent = direct && late && !last && !NetplayMutated("resend_into_silence") &&
                        (now - heard >= overdue || (!NetplayMutated("silence_from_last_ack") && !sent_before(late_sent, late_index, out.acked_sent, out.acked_index) &&
                         !(sent_before(late_sent, late_index, out.resent_held_sent, out.resent_held_index) &&
                           now - (probe_wait_last ? out.resent_held_at : out.resent_held_first) >= overdue)));
    int        probes = silent ? (now - out.probe_at >= overdue ? 1 : 0) : 1 << 30;

    if (silent) {
        pacer.silent_round = true;
    }

    if (late && !silent && (!direct || pacer.cut_at == Clock::time_point{}) && now - out.cut_at >= overdue) {
        out.window = std::max(kPieceWindowStart, out.window / 2);
        out.cut_at = now;
    }

    // coop-pacedirect: a delivery sample for each piece newly held (BBR's): the pieces that came to be held since the count
    // it went at was reached (not since it went: after the joiner stalled, its acknowledgements come at once and a piece
    // sent just before said 4.7 MB/s through a 2 MB/s relay), over that time; a lossy round backs the pace off to the best
    // of them. A round's count of pieces newly held (Steam's sample) also counts the time each 2 MB part waits for its last
    // acknowledgements, which is not the path's. A piece sent more than once gives none (its acknowledgement may be its
    // first send's).
    if (direct) {
        double ack_lat_max = -1.0; // coop-pacerdark: the slowest first-send piece this call sees acknowledged (one sample a call)

        for (std::uint32_t i = 0; i < count; i++) {
            const std::uint32_t bit = 1u << (i % 32);

            if ((held[i / 32] & bit) == 0 || (out.sampled[i / 32] & bit) != 0) {
                continue;
            }
            out.sampled[i / 32] |= bit;

            const double secs = std::chrono::duration<double>(now - out.held_since[i]).count();

            if (out.sent_at[i] != Clock::time_point{} && (out.resent[i / 32] & bit) == 0 && secs > 0.001 && held_count > out.held_at_send[i]) {
                pacer.round_max = std::max(pacer.round_max, (int) std::min<double>(2e9, (double) (held_count - out.held_at_send[i]) * kChunkBytes / secs));
            }
            // coop-pacerdark: the acknowledgement latency of a piece sent once (its first acknowledgement is its own).
            if (out.sent_at[i] != Clock::time_point{} && (out.resent[i / 32] & bit) == 0) {
                ack_lat_max = std::max(ack_lat_max, std::chrono::duration<double, std::milli>(now - out.sent_at[i]).count());
            }
        }
        // One sample a call, the slowest piece the call's acknowledgements cover (the bound must cover it): a per-piece update
        // took an acknowledgement of 157 pieces as 157 observations and the deviation decayed to its floor within one, so on a
        // loaded PC the first blob's later acknowledgements (98 ms average, straying 13) fell past the bound and 32 pieces went
        // again, one back-off, and the pace held every part after at 2 MB/s (mp-direct-join-outage beside 13 other copies).
        if (ack_lat_max >= 0.0) {
            if (pacer.ack_ms < 0.0) {
                pacer.ack_ms = ack_lat_max;
                pacer.ack_dev_ms = ack_lat_max / 2.0; // (a round-trip timer's first deviation: half the first sample)
            } else {
                // (the deviation first, from the old average: a round-trip timer's way; half the part's acknowledgements
                // came past the average plus a quarter under a 150 ms relay, 989 pieces sent again for nothing)
                pacer.ack_dev_ms = pacer.ack_dev_ms * 0.75 + std::fabs(ack_lat_max - pacer.ack_ms) * 0.25;
                pacer.ack_ms = pacer.ack_ms * 0.875 + ack_lat_max * 0.125;
            }
        }
    }

    // coop-steamrate: once a round trip, the delivery rate (what the joiner newly holds) sets the pace; then the tokens
    // bound this call's pieces.
    if (paced) {
        const auto round = std::chrono::milliseconds(std::max(kPaceSampleMs, (int) LinkPeer().rtt_avg_ms));

        if (pacer.sample_at == Clock::time_point{} || held_count < pacer.sample_held) {
            pacer.sample_at = now;
            pacer.sample_held = held_count;
            pacer.sample_sends = out.sends;
            pacer.sample_again = out.again;
            pacer.sample_tail_again = out.tail_again;
            pacer.round_max = 0;
            pacer.ran_out = false;
            pacer.silent_round = false;
        } else if (now - pacer.sample_at >= round || (held_count >= count && out.sends != pacer.sample_sends && !NetplayMutated("last_round_unread"))) {
            // coop-fx51b (Jep, 2026-11-05: mp-direct-join-firstloss~twin passed one run in two on a fixture): a round is read on
            // the call after its clock runs out, so a part all held before that call (a host that did not call in time: a PC
            // that did not schedule it, the 157-piece checkpoint in one window since joinbudget) never had its last round read,
            // and its loss counted or not by that race. CatchSend calls once more as the part ends, and the round is read then.
            // DC_NETPLAY_MUTATE=last_round_unread (twin, mp-direct-join-firstloss~lastround): only on its clock, as before.
            const double        secs = std::chrono::duration<double>(now - pacer.sample_at).count();
            // (Direct: the best of the round's per-piece samples, above.)
            const int           delivered = direct ? pacer.round_max : (int) std::min<double>(2e9, (double) (held_count - pacer.sample_held) * kChunkBytes / secs);
            // coop-fx51b (Jep, 2026-11-05: mp-direct-join-tailloss on a fixture, 4480 and 5752 ms of its 4000): a part's lost tail sent
            // again is no sign of a full path (its pieces were the part's last, none sent after them held: the loss came at the end,
            // not from the pace), so its pieces count as neither loss nor a lossy round; else one back-off held every part after it
            // to that part's delivery (3.5 MB/s against 5.9). DC_NETPLAY_MUTATE=tail_counts_loss (twin): counted, as before.
            const std::uint32_t sent = out.sends - pacer.sample_sends,
                                again = out.again - pacer.sample_again - (out.tail_again - pacer.sample_tail_again);

            // More than 2% of the round's pieces sent again: the path is full. Sent under half the pace: the window or
            // the blob's end held it, so its delivery says nothing of the path.
            const bool lossy = sent >= 20 && again * 50 > sent && !pacer.silent_round; // (coop-mpdjflake: silence is not loss)
            const bool limited = (double) sent * sizeof(Chunk) < 0.5 * pacer.pace * secs;

            if (delivered > 0) {
                pacer.best[pacer.best_next] = delivered;
                pacer.best_next = (pacer.best_next + 1) % kPaceSamples;
                pacer.delivered_peak = std::max(pacer.delivered_peak, delivered);
            }

            const int best = *std::max_element(pacer.best, pacer.best + kPaceSamples);

            // coop-pacedirect: direct, the first lossy round starts the pace, at the best delivery of the last kPaceSamples
            // rounds (the lossy round's own came out under the path's, a slow climb back: 2 MB parts at 1.1 MB/s on the
            // 2 MB/s relay); until then the window alone sends, as before (kDirectCeiling is no brake). A later lossy round
            // backs it off so again, once:
            // the pieces lost before it go again only once overdue, in the rounds after, so a round stays lossy for that
            // long whatever the new pace (the 2 MB/s relay: five back-offs in a row down to 165 KB/s, 8 MB in 47 s).
            // Between, kDirectGains' cycle over the best delivery; a round that ran out of pieces keeps the pace (its
            // samples were its part's, not the path's).
            // coop-joinlate (train 49's x-floor-join-late-seamless under 100 ms of lag: the first part, the 80 KB checkpoint, had
            // a lossy round; the pace backed off to that part's own delivery, 145 KB/s, and every 2 MB part after it crawled at
            // 263 KB/s, 12.9 s each): a part under a quarter of a full one goes out in a few windows, so its delivery is its
            // window's, not the path's; a lossy round of it takes no pace (its pieces go again by the window's rule), and the
            // pace starts from a full part's rounds. (Not "a round that ran out": a 2 MB part's last rounds run out too, and
            // through a 2 MB/s drop-tail queue they are the lossy ones: mp-direct-join-bottleneck never backed off.)
            // DC_NETPLAY_MUTATE=backoff_small_part (twin): it backs off, as before.
            const bool part_bound = count < (std::uint32_t) kChunks / 4 && !NetplayMutated("backoff_small_part");

            if (direct) {
                if (lossy && !part_bound) {
                    if (pacer.cut_at == Clock::time_point{} || now - pacer.cut_at >= overdue + round) {
                        pacer.pace = best > 0 ? best : pacer.pace / 2;
                        std::fill(pacer.best, pacer.best + kPaceSamples, best);
                        pacer.backoffs++;
                        pacer.cut_at = now;
                        pacer.cycle = 0;
                    }
                } else if (pacer.cut_at != Clock::time_point{} && !pacer.ran_out && best > 0) {
                    pacer.pace = (int) std::min<double>(2e9, kDirectGains[pacer.cycle] * best);
                    pacer.cycle = (pacer.cycle + 1) % 8;
                }
            } else if (lossy && delivered > 0) {
                pacer.pace = delivered;
                std::fill(pacer.best, pacer.best + kPaceSamples, delivered);
                pacer.filling = false;
                pacer.backoffs++;
            } else if (!limited && best > 0) {
                if (pacer.filling) {
                    if (best >= pacer.fill_best + pacer.fill_best / 4) {
                        pacer.fill_best = best;
                        pacer.fill_flat = 0;
                    } else if (++pacer.fill_flat >= 3) {
                        pacer.filling = false;
                    }
                }
                pacer.pace = (int) std::min<double>(2e9, (pacer.filling ? 2.0 : 1.25) * best);
            }
            pacer.pace = std::clamp(pacer.pace, std::min(rate, kPaceMin), rate);
            pacer.pace_peak = std::max(pacer.pace_peak, pacer.pace);
            pacer.sample_at = now;
            pacer.sample_held = held_count;
            pacer.sample_sends = out.sends;
            pacer.sample_again = out.again;
            pacer.sample_tail_again = out.tail_again;
            pacer.round_max = 0;
            pacer.ran_out = false;
            pacer.silent_round = false;
        }

        budget = std::min(budget, (int) (pacer.tokens / sizeof(Chunk)));

        if (budget <= 0) {
            return;
        }
    }

    // (coop-pacedirect: paced over UDP, once its pace has started, the pace holds the pieces back, not the window.)
    const int window = fixed ? kFixedWindow : direct && pacer.cut_at != Clock::time_point{} ? kChunks : out.window;

    Chunk               chunk{};
    const std::uint32_t sends_before = out.sends;
    const std::uint32_t again_before = out.again;
    const std::uint32_t tail_before = out.tail_again;
    // coop-fx51b: the late pieces are the part's lost tail when every one of them lies past the last piece held (the part's
    // end lost, nothing after it to show the loss); they go again by the resent-held rule. Not by send time: a part's first
    // window goes in one call, so pieces lost at its front were sent no earlier than the held ones after them (firstloss).
    // Only a part's first loss: a part that already lost pieces before its end is on a full path, and its end's loss is the
    // same (mp-direct-join-bottleneck's 2 MB/s drop-tail queue loses most at a part's end). DC_NETPLAY_MUTATE=tail_counts_loss (twin).
    static const bool tail_loss = NetplayMutated("tail_counts_loss");
    const bool        tail = direct && late && held_last < (std::int64_t) late_lo && out.again == out.tail_seen;

    chunk.magic = magic;
    chunk.player = (std::uint32_t) g_link.player.n(); // coop-localfix2: the sender (player 2 for her merge)
    chunk.session = g_link.session;
    chunk.tick = tick;
    chunk.total = (std::uint32_t) data.size();
    chunk.count = (std::uint16_t) count;
    chunk.part = out.part;

    // coop-offthread: the send thread still sends an earlier call's pieces: none picked now (the game thread waited them out before)
    if (off_thread && PieceSends().Busy()) {
        budget = 0;
    }
    std::vector<Chunk> off;

    for (std::uint32_t i = 0; i < count && budget > 0 && (burst || in_flight < window); i++) {
        bool again = out.sent_at[i] != Clock::time_point{};

        if ((held[i / 32] & (1u << (i % 32))) != 0 || (again && (once || (!burst && now - out.sent_at[i] < overdue)))) {
            continue;
        }
        if (again && silent) { // coop-mpdjflake: one probe into a silent receiver
            if (probes <= 0) {
                continue;
            }
            probes--;
            out.probe_at = now;
        }

        std::size_t at = (std::size_t) i * kChunkBytes;

        chunk.index = (std::uint16_t) i;
        std::memset(chunk.data, 0, sizeof chunk.data);
        std::memcpy(chunk.data, data.data() + at, std::min<std::size_t>(kChunkBytes, data.size() - at));
        // coop-steamrate: a piece Steam refused (its send buffer full) did not go: it goes at the next call, as KeeperFX
        // retries such a send, not once it is overdue. DC_NETPLAY_MUTATE=steam_full_lost (twin): counted as sent, as before.
        if (lost) {
            std::fprintf(stderr, "pieces: test: piece %u of the join's last blob is lost [t %lld]\n", i, LogMs());
        } else if (off_thread) {
            off.push_back(chunk);
            out.sends_off++;
        } else if (!LinkSend(&chunk, sizeof chunk)) {
            out.refused++;

            if (!NetplayMutated("steam_full_lost")) {
                break;
            }
        } else {
            out.sends_here++;
        }
        out.sent_at[i] = now;
        out.held_at_send[i] = (std::uint16_t) held_count;
        out.held_since[i] = out.held_at == Clock::time_point{} ? now : out.held_at;
        out.resent[i / 32] |= again ? 1u << (i % 32) : 0;
        out.sends++;
        out.again += again ? 1 : 0;
        out.tail_again += again && tail && !tail_loss ? 1 : 0;
        out.tail_seen += again && tail ? 1 : 0;
        budget--;
        in_flight++;

        if (paced) {
            pacer.tokens -= (double) sizeof(Chunk);
        }
    }
    out.rounds += out.sends != sends_before ? 1 : 0;
    PieceSends().Push(std::move(off), LinkSocketPeer()); // coop-starfirstlink: this scope's peer, taken now

    // coop-fx51b: a call that sent a part's lost tail again says how the pacer reads it (mp-direct-join-tailloss reads it).
    if (tail && out.again - again_before >= 4) {
        std::fprintf(stderr, "pieces: %u again as the part's lost tail (pieces %u-%u): %s\n", out.again - again_before, late_lo, late_hi,
                     out.tail_again - tail_before > 0 ? "not loss, the pace kept" : "read as loss");
    }
    // coop-replayload: a call that sends 4 or more pieces again says why (the l-local-play stall rows read it).
    if (out.again - again_before >= 4) {
        std::fprintf(stderr, "pieces: %u again in one call of %u: late %d silent %d, heard %lld ms ago, oldest late sent %lld ms ago, overdue %lld ms, held %u of %u, window %d; late pieces %u-%u, newest held send %lld ms ago, newest resend held %lld ms ago [t %lld]\n",
                     out.again - again_before, out.sends - sends_before, late ? 1 : 0, silent ? 1 : 0,
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - heard).count(),
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - late_sent).count(), (long long) overdue.count(), held_count, count,
                     window, late_lo, late_hi, (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - out.acked_sent).count(),
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - out.resent_held_sent).count(), LogMs());
    }

    // (coop-pacedirect: pace to spare and none left to send this call: the round ran out, SendPieces' samples.)
    if (direct && budget > 0) {
        pacer.ran_out = true;
    }
}
} // namespace netplay_internal
namespace {

std::uint32_t CatchPieces() {
    return (std::uint32_t) ((g_catch.out.size() + kChunkBytes - 1) / kChunkBytes);
}
} // namespace
namespace netplay_internal {

bool CatchOutHeld() {
    for (std::uint32_t i = 0; i < CatchPieces(); i++) {
        if ((g_catch.out_held[i / 32] & (1u << (i % 32))) == 0) {
            return false;
        }
    }

    if (g_catch.out_held_at == std::chrono::steady_clock::time_point{}) {
        g_catch.out_held_at = std::chrono::steady_clock::now();

        // coop-replayload (train 48's red house-out merges: part 1 ended with the window at 1012 to 1838, so part 2 took 2 to 5
        // rounds): SendPieces grows the window by the pieces acknowledged since its last call, but the acknowledgement that makes
        // the blob whole is read here, in the same pass that starts the next blob (NextCatchPieces), and no SendPieces call
        // sees it. Under load his acknowledgements come in bunches, so that last one held many. They count now, as the blob
        // ends. DC_NETPLAY_MUTATE=window_held_late (twin, l-local-play-houseout-stall~heldlate): not counted, as before.
        PieceSender        &out = g_catch.out_pieces;
        const std::uint32_t pieces = CatchPieces();

        if (pieces > out.held_seen && !NetplayMutated("window_held_late")) {
            out.window = std::min<int>(kChunks, out.window + (int) (pieces - out.held_seen));
            out.held_seen = pieces;
        }
        // coop-fx51b: and its last round is read here (SendPieces' rounds: all held, it sends nothing), the same way.
        // (window_held_late leaves this read out too: SendPieces here counts the pieces just held into the window, which would undo the twin.)
        if (!g_catch.out.empty() && !NetplayMutated("last_round_unread") && !NetplayMutated("window_held_late")) {
            const std::uint32_t unread = out.sends - out.pacer.sample_sends;

            SendPieces(out, g_catch.out, g_catch.out_held, kCatchBit | g_catch.out_id);
            std::fprintf(stderr, "catchup: blob %u all held: its last round read as it ended (%u sends not read before)\n", g_catch.out_id, unread);
        }
    }
    // coop-joinstuck: a parted blob is held once its last part is; the next part goes now
    if (g_catch.out_part + 1 < g_catch.out_parts) {
        g_catch.out_part++;
        CatchBlobPart();
        return false;
    }
    if (!g_catch.out_whole.empty()) {
        g_catch.out_whole = {}; // (its last part held)
    }
    return true;
}

// The host: the pieces of the blob in flight the joiner lacks (SendPieces).
void CatchSend() {
    if (!g_catch.out.empty() && !CatchOutHeld()) {
        SendPieces(g_catch.out_pieces, g_catch.out, g_catch.out_held, kCatchBit | g_catch.out_id);
    }
}
} // namespace netplay_internal
namespace {

// The joiner: a whole blob, its checkpoint (the first) and its pads (pad 2 neutral) appended.
// WS5: the blob being taken came whole in one piece, the first time (his replay's pads).
bool CatchOnePiece() {
    return g_catch.in.size() <= kChunkBytes && g_catch.in_pieces == 1 && g_catch.in_again == 0;
}
} // namespace
namespace netplay_internal {

// coop-firsttick: this copy's arenas prepared for the state set's apply, once a link (SnapshotApplyPrepare): from the first pass
// that knows it lands where it stands (blob 1's word that a set follows, ~100 ms before the set is whole), else at its landing.
// DC_NETPLAY_MUTATE=apply_zeros_all (twin): none, every zero put, as before.
void ApplyPrepareOnce() {
    COOP_LOCAL_FN(own) static std::uint32_t done_for = 0;

    if (done_for != g_link.session && !NetplayMutated("apply_zeros_all")) {
        done_for = g_link.session;
        SnapshotApplyPrepare();
    }
}
} // namespace netplay_internal
namespace {

// coop-badpackets: a blob that does not read: none of it is taken and the catch-up is given up (CatchLost, next tick).
void CatchRefused() {
    g_catch.refused = true;
    std::fprintf(stderr, "catchup: blob %u does not read: the catch-up is given up [t %lld]\n", g_catch.in_id, LogMs());
}

constexpr std::uint32_t kBlobPartsMost = 256;                 // (2 MB each)
constexpr std::int64_t  kBlobTicksMost = 24 * 3600 * 60;      // a recording of a day

struct PadRun {
    std::uint32_t ticks;
    InputPadState pad;
};

// coop-snapshot: a part of the host's state set (read and checked by CatchTake).
void CatchTakeSnapPart(std::uint32_t mark, std::size_t part, std::size_t parts, const unsigned char *bytes, std::size_t length, std::int64_t snap_tick,
                       std::uint32_t snap_deltas) {
    if (part == 0) {
        if (g_catch.restart_waiting) { // coop-reds2: the fresh set asked for is coming
            g_catch.restart_waiting = false;
            std::fprintf(stderr, "catchup: the fresh state set (tick %lld) is coming: this copy replays on meanwhile [t %lld]\n", (long long) snap_tick, LogMs());
        }
        g_snap.in.clear();
        g_snap.in.reserve(std::min<std::size_t>(parts, 16) * kSnapPartBytes); // coop-small1: one buffer for its parts, not one a part
        g_snap.in_parts = 0;
        g_snap.in_total = parts;
        g_snap.in_tick = snap_tick;
        g_snap.in_deltas = snap_deltas;
        g_snap.in_mark = mark;
        g_snap.answered = g_snap.answered || mark != kPageListMark;
    }
    if (part == g_snap.in_parts) {
        g_snap.in.insert(g_snap.in.end(), bytes, bytes + length);
        g_snap.in_parts++;
    }
    std::fprintf(stderr, "catchup: took blob %u: snapshot part %zu of %zu (%zu bytes so far) [t %lld]\n", g_catch.in_id, part + 1, parts, g_snap.in.size(),
                 LogMs());

    if (g_snap.in_parts == g_snap.in_total && g_snap.in_mark == kPageListMark) {
        g_snap.list_in = SnapshotUnpack(g_snap.in, g_snap.list);
        g_snap.in.clear();
        if (!g_snap.list_in) { // (never seen) the whole set instead
            g_snap.asked_whole = true;
            std::fprintf(stderr, "catchup: the page list did not unpack: asking for the whole state set\n");
        }
    } else if (g_snap.in_parts == g_snap.in_total && g_snap.in_mark == kPageDiffMark) {
        g_snap.diff_due = true;
    } else if (g_snap.in_parts == g_snap.in_total) {
        g_snap.apply_due = true;
    }
}

void CatchTake() {
    const std::vector<unsigned char> &in = g_catch.in;

    // coop-joinstuck: a part of a blob past one blob's pieces: kept until the last, then the parts together are the blob taken
    if (in.size() >= 16 && (std::uint32_t) (in[0] | in[1] << 8 | in[2] << 16 | (std::uint32_t) in[3] << 24) == kBlobPartMark) {
        coop::WireReader head("a part of a catch-up blob", in.data(), in.size());

        head.word("mark");
        const std::size_t part = head.word("part");
        const std::size_t parts = head.within(head.word("parts"), 1, kBlobPartsMost, "parts");
        const std::size_t length = head.word("length");

        head.index(part, parts, "part");
        head.bytes(length, "length");
        if (!head.ok()) {
            CatchRefused();
            return;
        }
        if (part == 0) {
            g_catch.in_whole.clear();
            g_catch.in_whole_parts = 0;
        }
        if (part == g_catch.in_whole_parts) {
            g_catch.in_whole.insert(g_catch.in_whole.end(), in.begin() + 16, in.begin() + (std::ptrdiff_t) (16 + length));
            g_catch.in_whole_parts++;
        }
        std::fprintf(stderr, "catchup: took blob %u: part %zu of %zu of a blob (%zu bytes so far) [t %lld]\n", g_catch.in_id, part + 1, parts,
                     g_catch.in_whole.size(), LogMs());
        if (g_catch.in_whole_parts < parts) {
            return;
        }
        g_catch.in.swap(g_catch.in_whole); // (in: the blob whole, taken below as any)
        g_catch.in_whole.clear();
        g_catch.in_whole_parts = 0;
    }
    coop::WireReader read("a catch-up blob", in.data(), in.size());
    std::int64_t  from = read.word("from");
    std::int64_t  to = read.word("to");
    std::uint32_t join = read.word("join");
    std::uint32_t checkpoint = read.word("checkpoint's length");

    // coop-floorjoin2: the host's first blob says its state set follows (SnapshotJoinOn), below.
    const bool          snap_follows = join == kSnapFollows;
    const std::uint32_t mark = (std::uint32_t) from;
    const bool          snap = mark == kSnapMark || mark == kPageListMark || mark == kPageDiffMark;

    // coop-badpackets: the whole blob read before any of it is taken: a length, a count or a run that does not fit refuses it.
    if (snap) {
        const std::int64_t         snap_tick = read.word("state set's tick");
        const std::uint32_t        snap_deltas = read.word("state set's changes"); // coop-soakapart2
        const std::size_t          part = (std::size_t) to, parts = read.within(join, 1, kBlobPartsMost, "parts");
        const unsigned char *const bytes = read.bytes(checkpoint, "length");

        read.index(part, parts, "part");
        if (!read.ok()) {
            CatchRefused();
            return;
        }
        CatchTakeSnapPart(mark, part, parts, bytes, checkpoint, snap_tick, snap_deltas);
        return;
    }
    read.within(to, 0, kBlobTicksMost, "to");
    read.within(from, 0, to, "from");

    const unsigned char *const checkpoint_bytes = read.bytes(checkpoint, "checkpoint's length");

    if (checkpoint > 0 && read.ok()) {
        read.fits(StateReads(std::vector<unsigned char>(checkpoint_bytes, checkpoint_bytes + checkpoint)), "checkpoint", checkpoint);
    }
    const std::uint32_t      added = read.within(read.word("changes"), 0, (std::int64_t) (read.left() / 24), "changes");
    std::vector<Solo::Delta> deltas(added);

    for (Solo::Delta &delta : deltas) {
        delta.tick = read.word("change's tick");
        for (std::int32_t &value : delta.value) {
            value = (std::int32_t) read.word("change");
        }
    }
    const std::uint32_t        save_town = read.word("town");
    const std::uint32_t        save_bytes = read.word("town's length");
    const unsigned char *const save = read.bytes(save_bytes, "town's length");
    const std::uint32_t        items_bytes = read.word("ids' length");
    const unsigned char *const items = read.bytes(items_bytes, "ids' length");
    const std::uint32_t        pick_member = read.word("pick");
    char                       pick_name[17] = {};

    if (const unsigned char *name = read.bytes(16, "name"); name != nullptr) {
        std::memcpy(pick_name, name, 16);
    }
    const std::uint32_t        pick_bytes = read.word("bag's length");
    const unsigned char *const pick = read.bytes(pick_bytes, "bag's length");
    const std::uint32_t        entrance_from = read.word("arrival");
    const std::uint32_t        merge = read.word("merge");
    const std::uint32_t        lanes_word = read.word("lanes");
    const std::uint32_t        star_press = read.word("press clock");         // coop-presshook (CatchBlob)
    const std::uint32_t        star_press_lockstep = read.word("press clock"); // coop-jointick (CatchBlob)
    const bool                 both = (lanes_word & 1u) != 0;
    // coop-six wave 4 (4g): a star join's lanes: players 1 and 2 (pads), then players 3 to 6 (more) when the host sends every player's
    const int           lanes = both ? read.within((int) ((lanes_word >> 16) & 0xFF), 2, coop::kMaxPlayers, "lanes") : 0;
    std::vector<PadRun> runs;

    read.fits(pick_member == kNone || pick_member < 6, "pick", pick_member);
    // (each lane's runs are the blob's ticks, no more and no fewer)
    for (int lane = 0; lane < std::max(lanes, 1); lane++) {
        for (std::int64_t ticks = 0; read.ok() && ticks < to - from;) {
            PadRun              run{read.word("run"), Neutral()};
            const std::uint32_t length = read.within(run.ticks & ~kRunAsked, 1, to - from - ticks, "run");

            run.pad.buttons = read.take<std::uint16_t>("buttons");
            run.pad.left_x = read.take<std::uint8_t>("stick");
            run.pad.left_y = read.take<std::uint8_t>("stick");
            run.pad.right_x = read.take<std::uint8_t>("stick");
            run.pad.right_y = read.take<std::uint8_t>("stick");
            run.pad.steer = read.take<std::int32_t>("steer"); // coop-wave3
            runs.push_back(run);
            ticks += length;
        }
    }
    read.fits(read.left() == 0, "end", (long long) read.left());
    if (!read.ok()) {
        CatchRefused();
        return;
    }

    // coop-floorjoin2: the host's first blob says its state set follows (SnapshotJoinOn): the floor this copy lands on for it
    // skips its opening scene (NetplayFloorStarted), the host being past it, or soon past (its take waits for a quiet tick).
    if (snap_follows) {
        g_snap.expected = true;
        join = kNone;
        std::fprintf(stderr, "catchup: the host's state set follows this checkpoint\n");
    }

    if (checkpoint > 0) {
        g_solo = Solo{};
        g_solo.replay = true;
        g_solo.checkpoint.assign(checkpoint_bytes, checkpoint_bytes + checkpoint);
    }
    // (R1 11-27: no state set follows: its replay steps the sender's ticks from tick 0, alike on both)
    if (checkpoint > 0 && !g_snap.expected && TakesState() && !g_catch.star_join) {
        MembersAlikeFrom(0, g_link.source, "the checkpoint, no state set: the pads from tick 0");
    }

    // Player 2's changes from apart this blob carries (all so far with the checkpoint, then the newer), on their ticks.
    g_solo.deltas.insert(g_solo.deltas.end(), deltas.begin(), deltas.end());

    // coop-soakapart (soak seed 1142, apart: OUT OF SYNC at tick 60, the carried melt timer): the host's own changes recorded
    // between its checkpoint and its state set's take reach this copy in the blob after the state set; those the set holds are
    // skipped here too, as the apply skips them (SnapDeltasSkip). DC_NETPLAY_MUTATE=late_deltas_applied (twin): applied, as before.
    if (g_snap.applied && !NetplayMutated("late_deltas_applied")) {
        SnapDeltasSkip("came after the state set");
    }

    if (added > 0) {
        std::fprintf(stderr, checkpoint > 0 ? "catchup: the checkpoint comes with %u of player 2's changes from apart\n"
                                            : "catchup: blob %u brings %u more of player 2's changes from apart (from tick %lld)\n",
                     checkpoint > 0 ? added : g_catch.in_id, added, (long long) g_solo.deltas.back().tick);
    }

    // The host's town Georama at J, with the last blob in a town (EnterLockstep takes it).
    g_catch.join_town = save_town == kNone ? -1 : (int) save_town;

    if (save_bytes > 0) {
        g_catch.join_save.assign(save, save + save_bytes);
    }
    g_catch.join_items.assign(items, items + (items != nullptr ? items_bytes : 0));

    // coop-joinlobby: the joiner's pick, with the last blob (EnterLockstep gives it).
    g_catch.pick_name = pick_name;
    g_catch.pick_bag.assign(pick, pick + pick_bytes);
    g_catch.pick_set = pick_member != kNone;
    g_catch.pick_member = g_catch.pick_set ? (int) pick_member : -1;
    // coop-b4arrive: the host's word of where this copy's own arrival goes on at J (CatchBlob), -1 none
    {
        g_catch.entrance_from = entrance_from == kNone ? -1 : (int) entrance_from;
        if (g_catch.entrance_from >= 0) {
            std::fprintf(stderr, "catchup: the last blob says this copy's arrival goes on from record tick %d at J (its screen showed %d)\n",
                         g_catch.entrance_from, g_catch.entrance_shown);
        }
    }
    // coop-p2tick: the sender's word that its copy is apart at J (CatchBlob)
    if (join != kNone) {
        g_catch.join_merge = merge != 0;
    }

    if (from != g_catch.have_to && g_snap.in_total == 0) { // (after a snapshot the pads start at S, as they should)
        std::fprintf(stderr, "catchup: blob %u starts at tick %lld, not %lld\n", g_catch.in_id, (long long) from, (long long) g_catch.have_to);
    }

    // coop-six wave 4 (4f): a star join's blob: both lanes (R1 step 2: the set at J and this copy's first own tick are the join's command's)
    g_catch.joiner_rests = (lanes_word & 2u) != 0; // coop-onesender
    if (g_catch.joiner_rests) {
        g_link.join_delay = (int) ((lanes_word >> 8) & 63);
    }

    if (both && !g_catch.star_join) {
        g_catch.star_join = true;
        std::fprintf(stderr, "catchup: a star join: the host's group plays on beside it, player 2 in it (present through the replay)\n");
    }

    if (both && join != kNone) {
        g_catch.star_join_at = (std::int64_t) join;
        g_catch.star_press = star_press == kNone ? -1 : (std::int64_t) star_press;
        g_catch.star_press_lockstep = star_press_lockstep == kNone ? -1 : (std::int64_t) star_press_lockstep;
        std::fprintf(stderr, "catchup: the last blob of a star join: J %lld\n", (long long) join);
    }

    g_solo.pads.resize((std::size_t) from * 2);
    g_solo.asked.resize((std::size_t) from);

    if (lanes > 2) {
        g_solo.more.resize((std::size_t) from * 4, Neutral());
        g_solo.more.resize((std::size_t) to * 4, Neutral());
        if (!g_catch.star_lanes_said) {
            g_catch.star_lanes_said = true;
            std::fprintf(stderr, "catchup: a star join's blobs carry %d lanes: every player of the group plays in the replay\n", lanes);
        }
    }

    int lane = 0, ticks_in = 0;

    for (const PadRun &one : runs) {
        const std::uint32_t run = one.ticks & ~kRunAsked;
        const InputPadState pad = one.pad;

        g_solo.asked.insert(g_solo.asked.end(), both ? 0 : run, (one.ticks & kRunAsked) != 0 ? 1 : 0); // (coop-questionhold)

        for (std::uint32_t i = 0; i < run; i++) {
            if (both) { // (lane 0's runs for the blob's ticks, then lane 1's over them)
                const std::size_t at_tick = (std::size_t) from + (std::size_t) ticks_in;

                if (lane == 0) {
                    g_solo.pads.push_back(pad);
                    g_solo.pads.push_back(Neutral());
                } else if (lane == 1 && at_tick * 2 + 1 < g_solo.pads.size()) {
                    g_solo.pads[at_tick * 2 + 1] = pad;
                } else if (lane >= 2 && at_tick * 4 + (std::size_t) (lane - 2) < g_solo.more.size()) {
                    g_solo.more[at_tick * 4 + (std::size_t) (lane - 2)] = pad;
                }
                ticks_in++;
                continue;
            }
            // coop-localfix2: her merge's pads are player 2's; coop-stayer36b (step 2): a stayer's are its own player's lane, players 3-6 in more
            const int own = SourceLane();

            g_solo.pads.push_back(own == 0 ? pad : Neutral());
            g_solo.pads.push_back(own == 1 ? pad : Neutral());
            if (own >= 2) {
                const std::size_t at = g_solo.pads.size() / 2 - 1;

                g_solo.more.resize((at + 1) * 4, Neutral());
                g_solo.more[at * 4 + (std::size_t) (own - 2)] = pad;
            }
        }
        if (both && lane + 1 < std::max(lanes, 2) && (std::uint32_t) ticks_in >= to - from) {
            lane++;
            ticks_in = 0;
        }
    }

    g_catch.have_to = (std::int64_t) g_solo.pads.size() / 2;
    g_catch.join_tick = join == kNone ? -1 : (std::int64_t) join;
    if (join != kNone) {
        CoopWorldsTestSlotOnLastBlob(); // coop-catchuprace (tests): DC_WORLDS_TEST_SLOT_AT_MERGE_WHEN=lastblob
    }
    // WS5: a one-piece pad blob (30 a second in his replay) says so once a second, and the last one always (CatchReceiveChunk).
    if (!CatchOnePiece() || join != kNone || g_catch.in_id % 30 == 0 || NetplayMutated("pad_blob_lines")) {
        std::fprintf(stderr, "catchup: took blob %u: pads to tick %lld%s [t %lld]\n", g_catch.in_id, (long long) g_catch.have_to,
                     join == kNone ? "" : ", the last", LogMs());
    }

    if (g_catch.have_to != to) {
        std::fprintf(stderr, "catchup: blob %u ends at tick %lld, not %lld\n", g_catch.in_id, (long long) g_catch.have_to, (long long) to);
    }
}

void CatchAckNow(std::uint32_t id, bool all) {
    Ack ack{};

    ack.magic = kAckMagic;
    ack.player = (std::uint32_t) g_link.player.n();
    ack.session = g_link.session;
    ack.tick = kCatchBit | id;

    if (all) {
        std::memset(ack.held, 0xFF, sizeof ack.held);
    } else {
        std::memcpy(ack.held, g_catch.in_held, sizeof ack.held);
    }

    LinkSend(&ack, sizeof ack);

    // coop-ackbatch: the acknowledgements a blob took, told once it is whole.
    if (id == g_catch.in_id) {
        g_catch.in_acks++;
    }

    if (all && id == g_catch.in_done && g_catch.acks_told != id) {
        g_catch.acks_told = id;
        if (CatchOnePiece() && g_catch.in_acks == 1 && !NetplayMutated("pad_blob_lines")) {
            return; // (WS5: a one-piece blob's one acknowledgement goes unsaid, CatchReceiveChunk)
        }
        std::fprintf(stderr, "catchup: blob %u: %u acknowledgements for %u pieces\n", id, g_catch.in_acks, g_catch.in_pieces);
    }
}

void CatchAck(std::uint32_t id, bool all) {
    if (NetplayMutated("ack_per_piece")) {
        CatchAckNow(id, all);
        return;
    }

    if (g_ack_due.catchup && g_ack_due.catch_id != id) {
        CatchAckNow(g_ack_due.catch_id, g_ack_due.catch_all);
        g_ack_due.catch_all = false;
    }

    g_ack_due.catch_all = (g_ack_due.catchup && g_ack_due.catch_id == id && g_ack_due.catch_all) || all;
    g_ack_due.catchup = true;
    g_ack_due.catch_id = id;
}
} // namespace
namespace netplay_internal {

// coop-ackbatch: the acknowledgements due from this pass of Receive.
void SendAcksDue() {
    // (coop-six wave 4, the host-less group H5: the host taking its group's state acknowledges to the group's leader, whichever peer it is)
    const int  leader_peer = g_link.player.host() && g_link.hostless != 0 && g_link.source != coop::kHost ? PeerOfPlayer(g_link.source) : -1;
    PeerScope  ack_peer(leader_peer >= 0 ? leader_peer : g_link.cur_peer);

    if (g_ack_due.resync) {
        SendAckNow(g_ack_due.resync_tick);
    }

    if (g_ack_due.catchup) {
        CatchAckNow(g_ack_due.catch_id, g_ack_due.catch_all);
    }

    g_ack_due = AckDue{};
}
} // namespace netplay_internal
namespace {

void CatchReceiveChunk(const Chunk &chunk);
long long CatchReceiverWholeAgo(std::uint32_t id); // coop-small1 (below)
bool CatchReceiverTakesGamePiece(const Chunk &chunk); // coop-blob1 (below, beside the receiver)

// coop-replayload test hook (DC_NETPLAY_TEST_ACK_STALL=L:B:K[,L:B:K...], the copy that takes the state): once blob B of
// link L's catch-up (1: the first link, 2: the next, a merge) holds K pieces, its further pieces wait here unread and
// unacknowledged, as in a stall of this copy's (a zone load, a loaded PC) with them queued in the socket, until one comes
// that already waits (the host sending again into the quiet). Then all are taken at once and acknowledged in one, the
// bunch a stall ends with. No clock: the host's own resend ends it.
bool CatchStallHolds(const Chunk &chunk, std::uint32_t id) {
    if (CatchReceiverOn()) { // (coop-joinbudget: the receiver thread reads the socket then: the stall is its, RxStallHolds)
        return false;
    }
    struct Stall {
        std::uint32_t link, blob, at;
        bool          over;
    };
    COOP_LOCAL_FN(test) static std::vector<Stall> stalls = [] {
        std::vector<Stall> list;
        const char        *spec = TestEnv("DC_NETPLAY_TEST_ACK_STALL");

        for (const char *at = spec; at != nullptr && *at != '\0';) {
            unsigned link = 0, blob = 0, pieces = 0;

            if (std::sscanf(at, "%u:%u:%u", &link, &blob, &pieces) == 3) {
                list.push_back({link, blob, pieces, false});
            }
            at = std::strchr(at, ',');
            at = at != nullptr ? at + 1 : nullptr;
        }

        return list;
    }();
    COOP_LOCAL_FN(test) static std::vector<Chunk> waiting;

    for (Stall &stall : stalls) {
        if (stall.over || stall.link != (std::uint32_t) g_links_up || stall.blob != id || g_catch.in_pieces - g_catch.in_again < stall.at) {
            continue;
        }

        const bool again = std::any_of(waiting.begin(), waiting.end(), [&](const Chunk &w) { return w.index == chunk.index; });

        if (!again) {
            if (waiting.empty()) {
                std::fprintf(stderr, "catchup: test: blob %u stalls at %u pieces held [t %lld]\n", id, g_catch.in_pieces - g_catch.in_again, LogMs());
            }
            waiting.push_back(chunk);
            return true;
        }

        std::vector<Chunk> take;

        take.swap(waiting);
        stall.over = true;
        std::fprintf(stderr, "catchup: test: blob %u's stall ends on piece %u sent again: %zu pieces waited [t %lld]\n", id, (unsigned) chunk.index, take.size(),
                     LogMs());
        for (const Chunk &w : take) {
            CatchReceiveChunk(w);
        }
        CatchReceiveChunk(chunk);
        return true;
    }

    return false;
}

// coop-pairstarsums (S7d's table, switch on, she-comes-back under lag: OUT OF SYNC at tick 720): a copy taking a lockstep's state holds no
// sum of that lockstep before its J: its sums are the lockstep it leaves (a host-less group's, the host's own alone). Her copy, served back
// by the host at 741, still held her group's sum of 720 and weighed the host's 720 against it (his packets say his last sum till 780).
// The sums its replay takes from here are the new lockstep's; EnterLockstep clears them again at J. Nor does it send its last one (its
// packets say none till its replay sums one). Every take: its first piece (CatchReceiveChunk: under lag his pieces came before his serve's
// Hello, whose CatchTakeFresh then did not run) and a take started afresh (CatchTakeFresh). The host's side of the same rule is sums_from
// (a sender's sums before its J). DC_NETPLAY_MUTATE=take_keeps_sums (twin): the old lockstep's sums kept, as before.
static void TakeDropsOldSums() {
    if (NetplayMutated("take_keeps_sums")) {
        return;
    }
    for (std::int64_t &frame : g_link.sums_frame) {
        frame = -1;
    }
    g_link.last_checksum_frame = -1;
}

// The joiner: a piece of a blob. The host's first piece starts the catch-up here.
std::vector<unsigned char> *g_catch_whole = nullptr; // coop-small1: CatchReceiveWhole's blob, while CatchReceiveChunk takes it (by swap)
COOP_LOCAL(g_catch_whole, "this copy's link: the pieces it receives (transport)");

} // namespace
namespace netplay_internal {

// coop-badpackets: the one rule for a piece, whatever it is a piece of and whichever thread read it: it lies in its blob, which is no longer
// than a blob may be and cut as SendPieces cuts it.
bool PieceFits(const Chunk &chunk, const char *what) {
    coop::WireReader read(what, &chunk, sizeof chunk);

    read.within(chunk.total, 1, (std::int64_t) kChunks * kChunkBytes, "total");
    read.fits(chunk.count == (chunk.total + (std::uint64_t) kChunkBytes - 1) / kChunkBytes, "count", chunk.count);
    read.index(chunk.index, chunk.count, "index");
    return read.ok();
}
} // namespace netplay_internal
namespace {

void CatchReceiveChunk(const Chunk &chunk) {
    std::uint32_t id = chunk.tick & ~kCatchBit;

    if (!g_catch.active && g_catch.in_done == 0) {
        g_catch = Catch{};
        g_catch.active = true;
        g_catch.heard = std::chrono::steady_clock::now();
        g_catch.began = g_catch.heard;
        g_catches_begun++;
        TakeDropsOldSums();
        // R1 step 7 (Jep 11-26): this copy steps no tick of a lockstep till its J: its set is empty, no lockstep (a pair's for its whole
        // replay, EnterLockstep setting both at J; a star join's until its state set's recorded schedule, MembersTakeRecorded).
        // DC_NETPLAY_MUTATE=pair_set_at_link (twin): itself and its sender from the link's start, as before.
        // (not the host taking its host-less group's state, H5: it keeps its own set through it, as MembersRecorded does)
        if (!(g_link.player.host() && g_link.hostless != 0) && !NetplayMutated("pair_set_at_link")) {
            g_link.catch_copies = MembersNow();
            MembersBegin(0);
        }
        std::fprintf(stderr, "catchup: the host sends its checkpoint: this copy catches up\n");
        CoopWorldsTestSlotOnCatch(); // coop-fx51c (tests): DC_WORLDS_TEST_SLOT_AT_MERGE_WHEN=catchup
        CatchReceiverTick(); // coop-joinbudget: before this copy's next frame, which may be its floor's load

        // coop-joinbudget (a test's, DC_NETPLAY_TEST_CATCH_STALL_MS=N): this copy's game thread stops N ms here, as her floor's
        // load held it (some 1.3 s) as the checkpoint came: mp-direct-join -CatchStallMs.
        if (static const int stall = TestEnvInt("DC_NETPLAY_TEST_CATCH_STALL_MS", 0); stall > 0) {
            std::fprintf(stderr, "catchup: test: this copy stops %d ms as the catch-up begins\n", stall);
            std::this_thread::sleep_for(std::chrono::milliseconds(stall));
        }
    }

    // coop-blob1: while the receiver thread runs, a piece the game thread read goes into the receiver's blob (one assembler for a blob).
    if (g_catch_whole == nullptr && CatchReceiverTakesGamePiece(chunk)) {
        return;
    }

    if (id <= g_catch.in_done) {
        CatchAck(id, true);
        return;
    }

    if (id != g_catch.in_id || g_catch.in.size() != chunk.total) {
        // coop-blob1: a blob left before it was whole (its pieces split between this thread and the receiver, each side's share
        // acknowledged: the host counted it held and went on) says so: the star join's skipped checkpoint, the twin's stop line.
        if (g_catch.in_id > g_catch.in_done && g_catch.in_pieces > g_catch.in_again) {
            std::fprintf(stderr, "catchup: blob %u left unwhole (%u pieces held here) as blob %u begins [t %lld]\n", g_catch.in_id,
                         g_catch.in_pieces - g_catch.in_again, id, LogMs());
        }
        // coop-ackbatch: one due for the blob before goes now, while the pieces held are still that blob's.
        if (g_ack_due.catchup) {
            CatchAckNow(g_ack_due.catch_id, g_ack_due.catch_all);
            g_ack_due.catchup = g_ack_due.catch_all = false;
        }

        g_catch.in_id = id;
        if (g_catch_whole == nullptr) {
            g_catch.in.assign(chunk.total, 0);
        }
        std::memset(g_catch.in_held, 0, sizeof g_catch.in_held);
        g_catch.in_pieces = g_catch.in_again = g_catch.in_acks = 0;

        // coop-steamrate (a test's, DC_NETPLAY_TEST_JOIN_HITCH_MS=N): once, at the first piece of the third big blob (a
        // snapshot part), this copy stops N ms, as a zone load or the apply stops it while pieces still arrive. The third:
        // by then the host's window (2048 pieces) and pace are up, so more than Steam's default 1000 messages can arrive
        // in the stop; at the first part the window (some 150) held what was in flight below it.
        static int  hitch = TestEnvInt("DC_NETPLAY_TEST_JOIN_HITCH_MS", 0);
        COOP_LOCAL_FN(test) static int  big = 0;
        COOP_LOCAL_FN(test) static bool hitched = false;

        if (hitch > 0 && !hitched && chunk.count >= 1024 && ++big == 3) {
            hitched = true;
            std::fprintf(stderr, "catchup: test: blob %u: this copy stops %d ms\n", id, hitch);
            std::this_thread::sleep_for(std::chrono::milliseconds(hitch));
        }
    }

    if (g_catch_whole != nullptr) { // coop-small1: the whole blob at once (CatchReceiveWhole)
        g_catch.in.swap(*g_catch_whole); // (its bytes, any the game thread held before the thread began among them)
        for (std::uint32_t i = 0; i < chunk.count; i++) {
            g_catch.in_pieces += (g_catch.in_held[i / 32] & (1u << (i % 32))) == 0 ? 1 : 0;
            g_catch.in_held[i / 32] |= 1u << (i % 32);
        }
    } else {
        if (CatchStallHolds(chunk, id)) {
            return;
        }

        std::size_t at = (std::size_t) chunk.index * kChunkBytes;

        g_catch.in_pieces++;
        g_catch.in_again += (g_catch.in_held[chunk.index / 32] & (1u << (chunk.index % 32))) != 0 ? 1 : 0;
        std::memcpy(g_catch.in.data() + at, chunk.data, std::min<std::size_t>(kChunkBytes, chunk.total - at));
        g_catch.in_held[chunk.index / 32] |= 1u << (chunk.index % 32);
    }

    bool whole = true;

    for (std::uint32_t i = 0; i < chunk.count && whole; i++) {
        whole = (g_catch.in_held[i / 32] & (1u << (i % 32))) != 0;
    }

    if (whole) {
        // WS5: a one-piece blob (his replay's pads, 30 a second) writes no "came as 1 pieces of 1" and no "1 acknowledgements
        // for 1 pieces", and its "took blob" once a second (CatchTake): three lines a blob, some 10 ms each beside a pinned PC,
        // held his first Receive behind her blobs for seconds (l-local-play-houseout-slowreplay, 4-10 s stalls).
        // DC_NETPLAY_MUTATE=pad_blob_lines (l-local-play-houseout-slowlog~twin): all three, as before.
        if (!CatchOnePiece() || NetplayMutated("pad_blob_lines")) {
            char waited[64] = "";

            if (const long long ago = CatchReceiverWholeAgo(id); ago >= 0) {
                std::snprintf(waited, sizeof waited, "; whole on the receiver %lld ms before", ago);
            }
            std::fprintf(stderr, "catchup: blob %u came as %u pieces of %u (%u held already%s) [t %lld]\n", id, g_catch.in_pieces, (unsigned) chunk.count,
                         g_catch.in_again, waited, LogMs());
        }
        SteamLinkLine("catchup: took blob", id);
        CatchTake();
        g_catch.in_done = id;
    }

    CatchAck(id, whole);
}
} // namespace
namespace netplay_internal {

// pt4-dungeon-tps (Jep's playtest 4, 12-02: three split, the dungeon ran stalled 30-40% of the time, input lag): a catch-up starts on its
// first piece only while this copy holds none done (in_done 0; the last one's pieces, sent again, are acknowledged, not a new start).
// A link's Begin cleared it, but player 1 taking his host-less group's state (H5) does so on the link he kept up, so his second join's
// pieces read as the first's: never landed, never caught up, its leader sending him 2-tick blobs for good and his ticks waiting on each.
// Every catch-up taken now starts here, on whichever path. DC_NETPLAY_MUTATE=hostless_catch_kept (twin): the H5 path keeps the last.
void CatchTakeFresh() {
    g_catch = Catch{};
    g_snap = Snap{};
    TakeDropsOldSums();
}

// The joiner: a piece of the host's state, kept and acknowledged. A piece of a resync already done
// is acknowledged again, in case the host missed the last acknowledgement.
void ReceiveChunk(const Chunk &chunk) {
    if (!PieceFits(chunk, "a piece of the state")) {
        return;
    }

    // coop-localfix2: a catch-up's pieces go to the copy that takes the state (player 1's for a stayer's merge); a
    // resync's to player 2 alone.
    if ((chunk.tick & kCatchBit) != 0) {
        if (TakesState()) {
            CatchReceiveChunk(chunk);
            g_catch.piece_at = std::chrono::steady_clock::now(); // (after: its first piece starts g_catch afresh)
        } else if ((chunk.tick & ~kCatchBit) != 0 && (chunk.tick & ~kCatchBit) <= g_catch.in_done && !NetplayMutated("last_blob_unheld")) {
            CatchAck(chunk.tick & ~kCatchBit, true); // (WS5: a blob this copy took, past its lockstep: its acknowledgement was lost; ReceiveAck)
        } else {
            std::fprintf(stderr, "catchup: a piece dropped: this copy does not take the state (player %d, source %d) [t %lld]\n", g_link.player.n(),
                         g_link.source.n(), LogMs());
        }
        return;
    }

    // coop-starfirstlink: every joiner's copy takes the host's resync (a star's players 3-6 too). Before, player 2's alone: player 3's
    // copy dropped every piece of the host's state at a star's first link, the resync did not complete in 10 s and the host dropped
    // both joiners. DC_NETPLAY_MUTATE=resync_player_2_alone (twin): as before (SettingsPartPut likewise).
    if (g_link.player.host() || (g_link.player != coop::PlayerNum{2} && NetplayMutated("resync_player_2_alone"))) { // sixlint: the twin's old pair (resync_player_2_alone)
        return;
    }

    if ((std::int64_t) chunk.tick == g_link.resynced_at) {
        SendAck(chunk.tick);
        return;
    }

    if ((std::int64_t) chunk.tick != g_link.resync_tick) {
        return;
    }

    // coop-joinstuck: the state's part p (Resync): the host sends part p only once this copy held all of part p - 1, so a piece of
    // a later part starts it (the parts before kept); a piece of an earlier part is one sent again, already held.
    const std::uint32_t part = chunk.part & ~kResyncPartLast;
    const std::size_t   from = (std::size_t) part * kResyncPartBytes;

    // (coop-badpackets: the part in hand or the next, each before it a whole one)
    if (part < g_link.resync_in_part ||
        !coop::WireReader("a piece of the resync", &chunk, sizeof chunk)
             .fits(part == g_link.resync_in_part || (part == g_link.resync_in_part + 1 && g_link.resync_state.size() == from && part < kBlobPartsMost), "part", part)) {
        return;
    }
    if (part > g_link.resync_in_part || g_link.resync_state.size() != from + chunk.total) {
        if (part == 0) {
            g_link.resync_state.assign(chunk.total, 0);
        } else {
            g_link.resync_state.resize(from + chunk.total);
        }
        g_link.resync_in_part = part;
        std::memset(LinkPeer().resync_held, 0, sizeof LinkPeer().resync_held);
    }
    g_link.resync_in_last = (chunk.part & kResyncPartLast) != 0;

    std::size_t at = (std::size_t) chunk.index * kChunkBytes;
    std::size_t size = std::min<std::size_t>(kChunkBytes, chunk.total - at);

    std::memcpy(g_link.resync_state.data() + from + at, chunk.data, size);
    LinkPeer().resync_held[chunk.index / 32] |= 1u << (chunk.index % 32);
    SendAck(chunk.tick);
}

// The host: which pieces the joiner holds.
// WS5 (l-local-play-houseout's and -slowreplay's FLAKE on her screen through his merge, beside a pinned PC): in a stayer's
// merge her copy sends the blobs, and its lockstep starts as its last blob goes out; EnterLockstep gives the source back to
// the host there (player 1), so SendsState() was false on her copy when his acknowledgement of that last blob came, and it was
// read as nothing. CatchSend sent the blob again on every pass for the rest of the link (62 to 367 times a run), and his copy,
// no longer the one that takes the state, dropped each piece unacknowledged with a log line on its game thread, in the ticks
// after the merge whose pads her copy waited on. Now the copy that sent the blob takes its acknowledgement, whoever is the
// source, and a copy past its lockstep acknowledges again a piece of a blob it took (one lost acknowledgement).
// DC_NETPLAY_MUTATE=last_blob_unheld (twin, l-local-play-houseout~unheld): both as before.
void ReceiveAck(const Ack &ack) {
    if ((ack.tick & kCatchBit) != 0) {
        const bool sent = NetplayMutated("last_blob_unheld") ? SendsState() : !g_catch.out.empty();

        if (sent && (ack.tick & ~kCatchBit) == g_catch.out_id) {
            for (int i = 0; i < kChunks / 32; i++) {
                g_catch.out_held[i] |= ack.held[i];
            }
        }

        return;
    }

    if (Leads() && (std::int64_t) ack.tick == g_link.resync_tick && ack.part == g_link.resync_out_part) {
        // (the host-less group's leader, H2: its members' acknowledgements all come relayed by the host (peer 0): a piece is held once every
        // member holds it)
        const int p = (int) ack.player;

        if (!g_link.player.host() && g_link.hostless != 0 && p >= 2 && p <= coop::kMaxPlayers && (g_link.hostless & CopyBit(coop::PlayerFromWire(p))) != 0) {
            for (int i = 0; i < kChunks / 32; i++) {
                std::uint32_t all = ~0u;

                g_link.hostless_held[p - 1][i] |= ack.held[i];
                for (const coop::PlayerNum q : coop::Joiners()) {
                    all &= (g_link.hostless & CopyBit(q)) != 0 && q != g_link.player ? g_link.hostless_held[q.slot()][i] : ~0u;
                }
                LinkPeer().resync_held[i] = all;
            }
            return;
        }
        for (int i = 0; i < kChunks / 32; i++) {
            LinkPeer().resync_held[i] |= ack.held[i];
        }
    }
}

// coop-quitcrash (x-fixture-join-quit): the game ending while this copy still takes a catch-up stops the receiver with the
// other exit work (netplay's atexit, before the statics go), and says so. The destructor above stays the backstop.
// DC_NETPLAY_MUTATE=rx_exit_unstopped (twin): not here, the destructor's join alone, unsaid.
void CatchReceiverStopAtExit() {
    if (!g_rx.running || NetplayMutated("rx_exit_unstopped")) {
        return;
    }
    g_rx.stop = true;
    NetSocketSetTaker(nullptr); // coop-relaythread: the reader's taker (the reader itself stops after: NetSocketReaderStop)
    g_rx.running = false;
    g_rx.blob.clear();
    std::fprintf(stderr, "catchup: receiver thread stopped as the game ends (catch-up %s) [t %lld]\n", g_catch.active ? "under way" : "over", LogMs());
    std::fflush(stderr);
}

bool CatchReceiverOn() {
    return g_rx.running;
}

// coop-small1: the receiver thread's last catch-up piece (NowMs), 0 none.
long long CatchReceiverPieceMs() {
    return g_rx.piece_ms.load(std::memory_order_relaxed);
}
} // namespace netplay_internal
namespace {

// coop-small1: how long ago the receiver thread found blob id whole (and acknowledged it), -1 if it did not.
long long CatchReceiverWholeAgo(std::uint32_t id) {
    if (g_rx.whole_id[id % 64].load(std::memory_order_acquire) != id) {
        return -1;
    }
    return (long long) (NowMs() - g_rx.whole_ms[id % 64].load(std::memory_order_relaxed));
}

void CatchReceiverAck(std::uint32_t id, bool all) {
    Ack ack{};

    ack.magic = kAckMagic;
    ack.player = g_rx.player;
    ack.session = g_rx.session;
    ack.tick = kCatchBit | id;
    if (all) {
        std::memset(ack.held, 0xFF, sizeof ack.held);
    } else {
        std::memcpy(ack.held, g_rx.held, sizeof ack.held);
    }
    LinkSend(&ack, sizeof ack);
    g_rx.acks++;
}

// The receiver's record of a datagram it has: a catch-up piece is held (acknowledged at once when its blob is whole or an
// older one's, else with the pass's acknowledgement: ack_due). coop-small1: and put in its blob; true when the datagram is
// such a piece, which then reaches the game thread only with its blob, whole (or not at all: an older blob's, sent again).
// Under the lock (a whole blob goes on the queue here).
bool CatchReceiverTake(const unsigned char *data, int got, bool &ack_due) {
    Chunk chunk;

    if (got != (int) sizeof(Chunk)) {
        return false;
    }
    std::memcpy(&chunk, data, sizeof chunk);
    if (chunk.magic != kChunkMagic || chunk.player != g_rx.peer_player || chunk.session != g_rx.peer_session || (chunk.tick & kCatchBit) == 0 ||
        !PieceFits(chunk, "a piece of a catch-up")) {
        return false; // (one refused goes on to the game thread, which refuses it too)
    }
    const std::uint32_t id = chunk.tick & ~kCatchBit;
    const bool          assemble = !NetplayMutated("rx_pieces_to_game");

    g_rx.piece_ms.store(NowMs(), std::memory_order_relaxed);
    if (id <= g_rx.done) {
        CatchReceiverAck(id, true);
        return assemble;
    }
    if (id != g_rx.id || (assemble && g_rx.blob.size() != chunk.total)) {
        if (ack_due && id != g_rx.id) {
            CatchReceiverAck(g_rx.id, false);
        }
        std::memset(g_rx.held, 0, sizeof g_rx.held); // (coop-badpackets: the same blob of another length too: what was held was another's)
        g_rx.id = id;
        g_rx.count = chunk.count;
        g_rx.blob.assign(assemble ? chunk.total : 0, 0);
    }
    g_rx.held[chunk.index / 32] |= 1u << (chunk.index % 32);
    ack_due = true;
    if (assemble) {
        const std::size_t at = (std::size_t) chunk.index * kChunkBytes;

        std::memcpy(g_rx.blob.data() + at, chunk.data, std::min<std::size_t>(kChunkBytes, chunk.total - at));
        g_rx.head = chunk;
    } else {
        g_rx.pieces_out++;
    }

    bool whole = true;

    for (std::uint32_t i = 0; i < g_rx.count && whole; i++) {
        whole = (g_rx.held[i / 32] & (1u << (i % 32))) != 0;
    }
    if (whole) {
        g_rx.done = id;
        g_rx.whole_ms[id % 64].store(NowMs(), std::memory_order_relaxed);
        g_rx.whole_id[id % 64].store(id, std::memory_order_release);
        CatchReceiverAck(id, true);
        ack_due = false;
        if (assemble) {
            RxItem item;

            item.whole = true;
            item.session = g_rx.head.session;
            item.tick = g_rx.head.tick;
            item.total = g_rx.head.total;
            item.count = g_rx.head.count;
            item.bytes.swap(g_rx.blob);
            g_rx.queue.push_back(std::move(item));
            g_rx.wholes++;
            g_rx.blob.clear();
        }
    }
    return assemble;
}

// coop-blob1 (the star join's "blob 1 never taken": test_starjoin, test_star's third copy, test_groups' host joins, 1-2 in ~65 joins):
// a star joiner's receiver is off as it links (no state awaited), so the catch-up's first piece starts it: CatchReceiveChunk begins
// the catch-up and calls CatchReceiverTick, which starts the receiver on blob 0 with nothing, and then put that piece into the game
// thread's own blob. The receiver read the other 79 of the checkpoint into its blob, each side acknowledged its own share, the host
// counted blob 1 held and went on to blob 2, and neither side ever had it whole (the joiner's log: "the host sends its checkpoint"
// then "receiver thread on (blob 0)", no "blob 1 came"; the host's: "blob 1 all held"). It happens when the checkpoint's pieces are
// read after the link (behind its Hello in the socket); read before it, coop-small1b's stash starts the receiver with them. Now,
// while the receiver runs, a catch-up piece the game thread reads goes into the receiver's blob, acknowledged by it: one assembler,
// one record of what is held. DC_NETPLAY_MUTATE=rx_piece_on_game (twin): the game thread keeps it, as before.
bool CatchReceiverTakesGamePiece(const Chunk &chunk) {
    if (!g_rx.running || NetplayMutated("rx_piece_on_game") || NetplayMutated("rx_pieces_to_game")) {
        return false;
    }
    std::lock_guard<std::mutex> hold(g_rx.lock);
    bool                        ack_due = false;
    const std::uint32_t         id = chunk.tick & ~kCatchBit;
    const bool                  taken = CatchReceiverTake((const unsigned char *) &chunk, (int) sizeof chunk, ack_due);

    if (ack_due) {
        CatchReceiverAck(g_rx.id, false);
    }
    COOP_LOCAL_FN(log) static std::uint32_t said = 0;

    if (taken && said != id) {
        said = id;
        std::fprintf(stderr, "catchup: blob %u: piece %u read on the game thread goes into the receiver's blob [t %lld]\n", id, (unsigned) chunk.index, LogMs());
    }
    return taken;
}

// coop-small1: a blob the thread had only part of as it stops goes to the game thread as its pieces, after what is queued, so
// the game thread holds what the host was told is held. Under the lock, the thread stopped.
void CatchReceiverPartOut() {
    if (g_rx.blob.empty() || g_rx.id <= g_rx.done) {
        g_rx.blob.clear();
        return;
    }
    for (std::uint32_t i = 0; i < g_rx.head.count; i++) {
        if ((g_rx.held[i / 32] & (1u << (i % 32))) == 0) {
            continue;
        }
        Chunk             piece = g_rx.head;
        const std::size_t at = (std::size_t) i * kChunkBytes;
        RxItem            item;

        piece.index = (std::uint16_t) i;
        std::memset(piece.data, 0, sizeof piece.data);
        std::memcpy(piece.data, g_rx.blob.data() + at, std::min<std::size_t>(kChunkBytes, g_rx.blob.size() - at));
        item.bytes.assign((const unsigned char *) &piece, (const unsigned char *) &piece + sizeof piece);
        g_rx.queue.push_back(std::move(item));
        g_rx.part_out++;
    }
    g_rx.blob.clear();
}

// coop-joinbudget (l-local-play-houseout-stall red with the receiver thread: blob 2's first 128 pieces came, the game thread's hook
// held the rest unacknowledged, but the thread had acknowledged them all, so the host never sent one again to end the stall,
// moved on to part 2, and part 1 was lost): DC_NETPLAY_TEST_ACK_STALL's stall is the reading side's, so with the thread on it
// is the thread's: once blob B of link L holds K pieces, its further datagrams are not queued or acknowledged until one comes
// that already waits; then all go on as read. The same lines as CatchStallHolds'.
bool RxStallHolds(const unsigned char *data, int got, std::vector<std::vector<unsigned char>> &release) {
    struct Stall {
        std::uint32_t link, blob, at;
        bool          over;
    };
    COOP_LOCAL_FN(test) static std::vector<Stall> stalls = [] {
        std::vector<Stall> list;
        const char        *spec = TestEnv("DC_NETPLAY_TEST_ACK_STALL");

        for (const char *at = spec; at != nullptr && *at != '\0';) {
            unsigned link = 0, blob = 0, pieces = 0;

            if (std::sscanf(at, "%u:%u:%u", &link, &blob, &pieces) == 3) {
                list.push_back({link, blob, pieces, false});
            }
            at = std::strchr(at, ',');
            at = at != nullptr ? at + 1 : nullptr;
        }

        return list;
    }();
    COOP_LOCAL_FN(test) static std::vector<std::vector<unsigned char>> waiting;
    COOP_LOCAL_FN(test) static std::vector<std::uint16_t>              waiting_index;
    Chunk                                          chunk;

    if (stalls.empty() || got != (int) sizeof(Chunk)) {
        return false;
    }
    std::memcpy(&chunk, data, sizeof chunk);
    if (chunk.magic != kChunkMagic || (chunk.tick & kCatchBit) == 0) {
        return false;
    }
    const std::uint32_t id = chunk.tick & ~kCatchBit;
    std::uint32_t       held = 0;

    for (std::uint32_t i = 0; id == g_rx.id && i < g_rx.count; i++) {
        held += (g_rx.held[i / 32] >> (i % 32)) & 1u;
    }
    for (Stall &stall : stalls) {
        if (stall.over || stall.link != g_rx.link || stall.blob != id || (held < stall.at && waiting.empty())) {
            continue;
        }
        if (std::find(waiting_index.begin(), waiting_index.end(), chunk.index) == waiting_index.end()) {
            if (waiting.empty()) {
                std::fprintf(stderr, "catchup: test: blob %u stalls at %u pieces held [t %lld]\n", id, held, LogMs());
            }
            waiting.emplace_back(data, data + got);
            waiting_index.push_back(chunk.index);
            return true;
        }
        stall.over = true;
        std::fprintf(stderr, "catchup: test: blob %u's stall ends on piece %u sent again: %zu pieces waited [t %lld]\n", id, (unsigned) chunk.index,
                     waiting.size(), LogMs());
        release.swap(waiting);
        release.emplace_back(data, data + got);
        waiting.clear();
        waiting_index.clear();
        return true;
    }
    return false;
}

// coop-houseblack test hook (DC_NETPLAY_TEST_TAIL_DROP=L:B:N, the copy that takes the state, with the receiver thread): the
// first arrival of each of the last N pieces of blob B of link L's catch-up is dropped unread, a part's lost tail. Jep's
// 2026-11-04 pack 8 playtest: player 2 out of a house to him in town, the state set's pieces 1800 over the internet, the
// first burst's losses resent but a tail of them then went one probe each overdue time: her screen black 117 s (the lost
// tail's livelock coop-joinbudget fixed). The relay's --tail-drop, on one PC with no relay.
bool RxTailDrops(const unsigned char *data, int got) {
    COOP_LOCAL_FN(test) static unsigned link = 0, blob = 0, tail = 0;
    COOP_LOCAL_FN(test) static bool     parsed = false;
    COOP_LOCAL_FN(test) static std::vector<std::uint16_t> dropped;
    Chunk           chunk;

    if (!parsed) {
        parsed = true;
        const char *spec = TestEnv("DC_NETPLAY_TEST_TAIL_DROP");

        if (spec == nullptr || std::sscanf(spec, "%u:%u:%u", &link, &blob, &tail) != 3) {
            tail = 0;
        }
    }
    if (tail == 0 || got != (int) sizeof(Chunk)) {
        return false;
    }
    std::memcpy(&chunk, data, sizeof chunk);
    if (chunk.magic != kChunkMagic || (chunk.tick & kCatchBit) == 0 || g_rx.link != link || (chunk.tick & ~kCatchBit) != blob ||
        chunk.count == 0 || chunk.index + tail < chunk.count) {
        return false;
    }
    if (std::find(dropped.begin(), dropped.end(), chunk.index) != dropped.end()) {
        return false;
    }
    dropped.push_back(chunk.index);
    // (the line whole in one write: this is the receiver thread, and the game thread's printf lines went into the middle of
    // a fprintf here, so x-pagediff-floor-tailloss once missed its mode line, train 51)
    if (dropped.size() == 1 || dropped.size() == std::min<std::size_t>(tail, chunk.count)) {
        char line[160];
        const int length = std::snprintf(line, sizeof line, "catchup: test: blob %u's lost tail: %zu of its last %u pieces dropped (of %u) [t %lld]\n", blob,
                                         dropped.size(), tail, (unsigned) chunk.count, LogMs());

        std::fwrite(line, 1, (std::size_t) std::max(0, std::min(length, (int) sizeof line - 1)), stderr);
    }
    return true;
}

// coop-relaythread (v0.4 design part 6, step 6.1): the catch-up's receiver is a taker on the socket reader's thread (netplay_socket.cpp), no
// thread of its own reading the socket beside the game thread's reads: one reader, every datagram in its order. Each datagram: a catch-up
// piece goes into its blob (CatchReceiverTake), the rest into g_rx.queue with its peer, as this receiver's own thread queued them; after
// each of the reader's passes, one acknowledgement for the blob (the game thread's batching, coop-ackbatch), at most one a millisecond.
bool g_rx_ack_due = false; // (the reader's thread, between its passes)
COOP_LOCAL(g_rx_ack_due, "this copy's link: the pieces it receives (transport)");
std::chrono::steady_clock::time_point g_rx_ack_at{}; // (the last pass's acknowledgement sent)
COOP_LOCAL(g_rx_ack_at, "this copy's link: the pieces it receives (transport)");

void CatchReceiverQueue(const unsigned char *data, int got, int peer) { // (g_rx.lock held)
    if (!CatchReceiverTake(data, got, g_rx_ack_due)) {
        RxItem item{std::vector<unsigned char>(data, data + got), false};

        item.peer = peer;
        g_rx.queue.push_back(std::move(item));
    }
}

bool CatchReceiverOffer(const unsigned char *data, int got, int peer) {
    std::vector<std::vector<unsigned char>> release;

    g_rx.datagrams++;
    if (RxTailDrops(data, got)) {
        return true;
    }
    if (RxStallHolds(data, got, release)) {
        for (const std::vector<unsigned char> &kept : release) {
            std::lock_guard<std::mutex> hold(g_rx.lock);

            CatchReceiverQueue(kept.data(), (int) kept.size(), peer);
        }
        return true;
    }
    std::lock_guard<std::mutex> hold(g_rx.lock);

    CatchReceiverQueue(data, got, peer);
    return true;
}

// coop-relaythread2: the receiver's own thread drained the socket, acknowledged, then slept a millisecond: some 35 acknowledgements a join.
// The reader waits on the socket instead and wakes for each datagram, so its passes are one piece or a few, and an acknowledgement a pass was
// 6400-7400 a join: player 1's copy read thousands of them while it sent the state set's pieces, its reader under the send lock its game
// thread's sends take (the test_hubload taken_in row: his worst frame 51-55 ms with players 3 and 4 joining, 35-47 before). Now one a
// millisecond at most; one held back is due (true), and the reader comes back for it within a millisecond.
// DC_NETPLAY_MUTATE=ack_every_pass (twin): one each pass, as before.
bool CatchReceiverPassDone() {
    static const bool every = NetplayMutated("ack_every_pass");
    const auto        now = std::chrono::steady_clock::now();

    if (!g_rx_ack_due) {
        return false;
    }
    if (!every && now - g_rx_ack_at < std::chrono::milliseconds(1)) {
        return true;
    }
    g_rx_ack_due = false;
    g_rx_ack_at = now;
    CatchReceiverAck(g_rx.id, false);
    return false;
}

const NetSocketTaker kCatchTaker{CatchReceiverOffer, CatchReceiverPassDone};

// coop-replayload: the pieces kept from before this copy linked, now it has, if they are this link's.
// coop-small1b (l-local-play-houseout and -stall on bin-m4: her copy read 128 of the checkpoint's 157 pieces before it
// linked, and blob 1 never came whole; she gave up the catch-up after 240 s): CatchReceiverTick starts the receiver thread
// with the game thread's part of the blob, and the first of these pieces started it: CatchReceiveChunk begins the catch-up
// and calls CatchReceiverTick before it places the piece, so the receiver began on blob 0 with nothing, and the rest of
// these went into g_catch.in after the receiver had its copy; the receiver held only the other 29, and each side
// acknowledged its own share, so his copy counted the blob held. Now no receiver starts while these go in (g_prelink_taking);
// it starts after, with the part of blob 1 they make (the receiver's start takes a part the game thread holds).
// DC_NETPLAY_MUTATE=prelink_after_receiver (l-local-play-houseout-stall~prelate): the receiver starts inside, as before.
bool g_prelink_taking = false;
COOP_LOCAL(g_prelink_taking, "this copy's link: the pieces it receives (transport)");
} // namespace
namespace netplay_internal {

void TakePrelinkPieces() {
    if (g_link.up && !g_prelink_pieces.empty()) {
        std::vector<Chunk> kept;

        kept.swap(g_prelink_pieces);
        // coop-blob1 (tests): DC_NETPLAY_TEST_PIECES_AFTER_LINK=1: the pieces read before the link are read after it instead, as
        // datagrams in the socket behind the linking Hello (Receive's next reads, ahead of the socket): the star join's race.
        static const bool after_link = TestEnvOn("DC_NETPLAY_TEST_PIECES_AFTER_LINK");

        if (after_link && g_prelink_session == LinkPeer().peer_hello.session) {
            std::lock_guard<std::mutex> hold(g_rx.lock);

            std::fprintf(stderr, "catchup: test: %zu pieces read before this copy linked are read after it (receiver %s) [t %lld]\n", kept.size(),
                         g_rx.running ? "on" : "off", LogMs());
            for (const Chunk &chunk : kept) {
                g_rx.queue.push_back(RxItem{std::vector<unsigned char>((const unsigned char *) &chunk, (const unsigned char *) &chunk + sizeof chunk), false});
            }
            return;
        }
        if (g_prelink_session == LinkPeer().peer_hello.session) {
            const bool before = g_rx.running;

            std::fprintf(stderr, "catchup: %zu pieces read before this copy linked, taken now [t %lld]\n", kept.size(), LogMs());
            g_prelink_taking = !NetplayMutated("prelink_after_receiver");
            for (const Chunk &chunk : kept) {
                ReceiveChunk(chunk);
            }
            g_prelink_taking = false;
            if (g_rx.running) {
                // (the twin's stop line: no receiver runs here unless the mutation let one start, inside or before)
                std::fprintf(stderr, "catchup: the receiver thread started without the pieces read before the link (%s)\n", before ? "before" : "inside");
            }
        }
    }
}

// The game thread, each frame and as a catch-up begins: the receiver on while this copy takes the host's catch-up.
void CatchReceiverTick() {
    // (from the link on, the state still to come: her floor's load came between the link and the checkpoint's first piece, so
    // a receiver started at that piece started after the load, paced-b5)
    // (coop-six wave 4, the host-less group H5: not on the host taking its group's state: its queue would lose each datagram's peer, and the host
    // relays the group's by it)
    const bool want = TakesState() && g_link.up && (g_catch.active || g_link.awaiting_sync) && NetSteamSelf() == 0 && !NetplayMutated("catch_receive_inline") &&
                      !(g_link.player.host() && g_link.hostless != 0);

    if (g_prelink_taking) {
        return; // coop-small1b: the pieces read before the link go in first (TakePrelinkPieces), then the receiver starts
    }
    if (want && !g_rx.running) {
        // (coop-small1b: those pieces first, so the receiver starts with their part of the blob; the twin's: ReceivePass, after)
        if (!NetplayMutated("prelink_after_receiver")) {
            TakePrelinkPieces();
        }
        g_rx.player = (std::uint32_t) g_link.player.n();
        g_rx.session = g_link.session;
        g_rx.peer_session = LinkPeer().peer_hello.session;
        // sixlint: the link's other end (a link joins two copies)
        g_rx.peer_player = (std::uint32_t) LinkPeerPlayer().n(); // coop-foldlink: the pieces' sender (was the other of the two)
        g_rx.id = g_catch.in_id;
        g_rx.done = g_catch.in_done;
        g_rx.count = (std::uint32_t) ((g_catch.in.size() + kChunkBytes - 1) / kChunkBytes);
        std::memcpy(g_rx.held, g_catch.in_held, sizeof g_rx.held);
        g_rx.acks = g_rx.datagrams = g_rx.wholes = g_rx.pieces_out = g_rx.part_out = 0;
        g_rx.link = (std::uint32_t) g_links_up;
        // coop-small1: the blob the game thread has part of goes on here, with its bytes (the held bits above say which).
        g_rx.blob = g_catch.in_id > g_catch.in_done ? g_catch.in : std::vector<unsigned char>{};
        g_rx.head = Chunk{};
        g_rx.head.magic = kChunkMagic;
        g_rx.head.player = g_rx.peer_player;
        g_rx.head.session = g_rx.peer_session;
        g_rx.head.tick = kCatchBit | g_catch.in_id;
        g_rx.head.total = (std::uint32_t) g_catch.in.size();
        g_rx.head.count = (std::uint16_t) g_rx.count;
        {
            // (the datagrams queued already, the pieces kept from before the link among them: held, and said so at once; a
            // catch-up piece goes into its blob, the rest stay queued in order)
            std::lock_guard<std::mutex> hold(g_rx.lock);
            bool                        ack_due = false;
            std::deque<RxItem>          kept;

            kept.swap(g_rx.queue);
            for (RxItem &item : kept) {
                if (item.whole || !CatchReceiverTake(item.bytes.data(), (int) item.bytes.size(), ack_due)) {
                    g_rx.queue.push_back(std::move(item));
                }
            }
            if (ack_due) {
                CatchReceiverAck(g_rx.id, false);
            }
        }
        g_rx.stop = false;
        g_rx.running = true;
        g_rx_ack_due = false;
        NetSocketSetTaker(&kCatchTaker); // coop-relaythread: on the socket reader's thread (the datagrams it queued so far first)
        std::fprintf(stderr, "catchup: receiver thread on (blob %u) [t %lld]\n", g_rx.id, LogMs());
    } else if (!want && g_rx.running) {
        g_rx.stop = true;
        NetSocketSetTaker(nullptr);
        g_rx.running = false;
        {
            std::lock_guard<std::mutex> hold(g_rx.lock);

            CatchReceiverPartOut();
        }
        std::fprintf(stderr, "catchup: receiver thread off: %u datagrams read, %u acknowledgements sent; %u blobs handed over whole, %u pieces one by one (and %u of a blob held in part) [t %lld]\n",
                     g_rx.datagrams, g_rx.acks, g_rx.wholes, g_rx.pieces_out, g_rx.part_out, LogMs());
    }
}

// Receive's next datagram: the receiver's queue first (while it runs, or until the game thread has read what it left), then
// the socket.
// coop-small1: a catch-up blob the receiver thread put together (its pieces' head, its bytes), taken as its pieces were,
// in one: on the link it came on, by the copy that takes the state (else dropped, as its pieces were in Receive).
void CatchReceiveWhole(RxItem &item) {
    if (!g_link.up || !LinkPeer().peer_hello_got || item.session != LinkPeer().peer_hello.session || !TakesState() || item.bytes.size() != item.total) {
        std::fprintf(stderr, "catchup: a whole blob dropped: link %s, its session %08x, the Hello's %08x [t %lld]\n", g_link.up ? "up" : "down",
                     item.session, LinkPeer().peer_hello.session, LogMs());
        return;
    }
    Chunk head{};

    head.magic = kChunkMagic;
    // sixlint: the link's other end (a link joins two copies)
    head.player = (std::uint32_t) (LinkPeerPlayer()).n();
    head.session = item.session;
    head.tick = item.tick;
    head.total = item.total;
    head.count = (std::uint16_t) item.count;
    g_catch_whole = &item.bytes;
    CatchReceiveChunk(head);
    g_catch_whole = nullptr;
    g_catch.piece_at = std::chrono::steady_clock::now();
}

// coop-six wave 3 (T5): the peer the datagram ReceiveNext last gave came from: 0 for the catch-up receiver's queue (a joiner's,
// whose one peer is the host), the socket's word for one read there (NetSocketSenderPeer, -1 a sender it does not know).
int g_rx_from_peer = 0;
COOP_LOCAL(g_rx_from_peer, "this copy's link: the pieces it receives (transport)");
} // namespace netplay_internal
