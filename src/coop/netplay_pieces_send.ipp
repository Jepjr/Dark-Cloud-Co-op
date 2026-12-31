// netplay_pieces_send.ipp: the sending of a blob's pieces. A part of netplay_pieces.cpp, #included there: never compiled alone.
// debug\test\fast\slow_line.cpp includes it too, with a clock and a line of its own: it reaches the game only by the names that file gives
// (PieceNow, LinkPeer, LinkSend, PieceSends, ...). Jep.
int PieceOverdueMs(PeerIx px) {
    return LinkPeer(px).rtt_avg_ms < 0.0 ? 250 : std::clamp((int) (LinkPeer(px).rtt_avg_ms * 1.25) + 40, 60, 1000);
}

// The host: the pieces of `data` the joiner does not hold (`held`, from its acknowledgements), as many as the window
// allows unacknowledged, each again only once its acknowledgement is overdue. Call it as often as you like: it sends
// what the acknowledgements since the last call make room for.
// coop-joinload: magic, the pieces' kind (kChunkMagic: a resync's or a catch-up's; kLoadPieceMagic: a join's load).
void SendPieces(PeerIx px, PieceSender &out, const std::vector<unsigned char> &data, const std::uint32_t *held, std::uint32_t tick, std::uint32_t magic) {
    using Clock = std::chrono::steady_clock;

    // coop-offthread: the game thread's time in this call (the blob's line says its longest)
    struct CallClock {
        PieceSender      &out;
        Clock::time_point at = PieceNow();
        ~CallClock() { out.call_ms_max = std::max(out.call_ms_max, std::chrono::duration<double, std::milli>(PieceNow() - at).count()); }
    } call_clock{out};

    static const bool fixed = NetplayMutated("fixed_pace");
    COOP_LOCAL_FN(test) static int        blobs = 0;
    auto              now = PieceNow();
    auto              overdue = std::chrono::milliseconds(PieceOverdueMs(px));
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
        out.window = PieceWindowFirst(px);
        COOP_LOCAL_FN(log) static std::uint32_t told = 0; // coop-p2tick: once a link (the line whole in one write: this may be the send thread)

        if (out.window == kChunks && told != LinkPeer(px).peer_hello.session) {
            char      line[160];
            const int length = std::snprintf(line, sizeof line, "netplay: a link to a window of this PC: its first window %d pieces (a whole part)\n", out.window);

            told = LinkPeer(px).peer_hello.session;
            CoopLogWrite(stderr, line, (std::size_t) std::max(0, std::min(length, (int) sizeof line - 1)));
        }
    }
    long long         since = out.paced == Clock::time_point{} ? kFixedBurst
                                                               : std::chrono::duration_cast<std::chrono::milliseconds>(now - out.paced).count() * kFixedPerMs;
    int               budget = (fixed ? (int) std::min<long long>(since, kFixedBurst) : kChunks);
    int               queued = 0, rate = 0;
    int               in_flight = 0;
    std::uint32_t     held_count = 0;
    bool              late = false;
    Clock::time_point late_sent{}; // coop-replayload: when the oldest overdue piece went
    std::uint32_t     late_lo = 0, late_hi = 0; // and the first and last overdue (the log's)
    bool              paced = false;
    bool              direct = false;
    const bool        steam = NetSocketQueueOf(px.k(), queued, rate) && rate > 0;
    // coop-offthread: over UDP the pieces go on PieceSends' thread
    // (coop-six wave 4, 4f: the send thread sent to peer 0 alone, so a star join's pieces went on the tick. v04 catchupspeed: its jobs carry
    // their peer since coop-starfirstlink, so players 3-6's catch-ups go off the game thread as player 2's do: the host's 8 MB state set to
    // player 3 on its tick held its frames 54 ms apart at a 150 ms link (sends of up to 18 ms each). DC_NETPLAY_MUTATE=star_pieces_on_tick
    // (twin): another peer's on the tick, as before)
    static const bool star_on_tick = NetplayMutated("star_pieces_on_tick");
    const bool        off_thread = !steam && !NetSocketQueueOf(px.k(), queued, rate) && (px.k() == 0 || !star_on_tick);

    // Over Steam: no more than kSteamQueueMs of sending waits in its queue, and that wait counts in the overdue time.
    if (steam) {
        int room = (int) ((long long) rate * kSteamQueueMs / 1000) - queued;

        budget = std::min(budget, std::max(0, room) / (int) sizeof(Chunk));
        overdue += std::chrono::milliseconds(kSteamQueueMs);
        out.queue_rate = rate;
        out.queue_peak = std::max(out.queue_peak, queued);
        paced = !fixed && NetSteamPaced();
    } else if (!steam && !fixed && !NetplayMutated("direct_pace_off")) {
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
        // (and a piece over it: the part of one left over is kept. Thrown away, a pace of 3.8 pieces a frame sent 3, what came was read as the
        // line's, and the pace wore down: GitHub issue 333)
        const double cap = direct ? (double) pacer.pace * std::max(since, kDirectBurstMs / 1000.0) + (double) sizeof(Chunk)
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
    if (direct) {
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
        const int bound = pacer.ack_ms > 0.0 ? (int) (pacer.ack_ms + 4.0 * dev) + 40 : LinkPeer(px).rtt_avg_ms < 0.0 ? 1000 : 0;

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

    const Clock::time_point called_before = out.paced == Clock::time_point{} ? now : out.paced;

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

    for (std::uint32_t i = 0; i < count; i++) {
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
        out.window = std::min<int>(out.pipelined ? kWindowMost : kChunks, out.window + (int) (held_count - out.held_seen));
        out.held_seen = held_count;
        out.held_at = now;
        out.first_held_at = out.first_held_at == Clock::time_point{} ? now : out.first_held_at; // coop-resendrtt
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
    // a piece sent again is held and they are still not.
    // coop-joinbudget (mp-direct-join-bottleneck with a 128-piece first window: part 1's last 650 pieces went 3 a second for
    // 130 s): with every piece of a part sent once, a lost tail shows only by a resent piece held and an overdue time after
    // it, but each probe into the "silence" was held a round trip later and moved that time on, so the overdue time never
    // passed: one probe each overdue time, for good. It counts from the first resent piece held while pieces are late.

    if (!late) {
        out.resent_held_first = Clock::time_point{};
    }
    const Clock::time_point heard = out.held_at == Clock::time_point{} ? out.began : out.held_at;
    const bool              silent = direct && late && !last && !NetplayMutated("resend_into_silence") &&
                        (now - heard >= overdue || (!sent_before(late_sent, late_index, out.acked_sent, out.acked_index) &&
                         !(sent_before(late_sent, late_index, out.resent_held_sent, out.resent_held_index) &&
                           now - out.resent_held_first >= overdue)));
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
        const bool hitch = std::chrono::duration<double, std::milli>(now - called_before).count() > kDirectHitchMs;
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
                const double lat = std::chrono::duration<double, std::milli>(now - out.sent_at[i]).count();

                ack_lat_max = std::max(ack_lat_max, lat);
                if (!hitch) {
                    pacer.quick_ms = pacer.quick_ms < 0.0 ? lat : std::min(pacer.quick_ms, lat);
                    pacer.round_quick_ms = pacer.round_quick_ms < 0.0 ? lat : std::min(pacer.round_quick_ms, lat);
                    pacer.round_quick_seen++;
                }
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
        const auto round = std::chrono::milliseconds(std::max({kPaceSampleMs, (int) LinkPeer(px).rtt_avg_ms, direct ? (int) pacer.quick_ms : 0}));

        if (pacer.sample_at == Clock::time_point{} || held_count < pacer.sample_held) {
            pacer.sample_at = now;
            pacer.sample_held = held_count;
            pacer.sample_sends = out.sends;
            pacer.sample_again = out.again;
            pacer.sample_tail_again = out.tail_again;
            pacer.round_max = 0;
            pacer.ran_out = false;
            pacer.silent_round = false;
            pacer.round_quick_ms = -1.0;
            pacer.round_quick_seen = 0;
        } else if (now - pacer.sample_at >= round || (held_count >= count && out.sends != pacer.sample_sends)) {
            // coop-fx51b (Jep, 2026-11-05: mp-direct-join-firstloss~twin passed one run in two on a fixture): a round is read on
            // the call after its clock runs out, so a part all held before that call (a host that did not call in time: a PC
            // that did not schedule it, the 157-piece checkpoint in one window since joinbudget) never had its last round read,
            // and its loss counted or not by that race. CatchSend calls once more as the part ends, and the round is read then.
            const double        secs = std::chrono::duration<double>(now - pacer.sample_at).count();
            // (Direct: the best of the round's per-piece samples, above.)
            const int           delivered = direct ? pacer.round_max : (int) std::min<double>(2e9, (double) (held_count - pacer.sample_held) * kChunkBytes / secs);
            // coop-fx51b (Jep, 2026-11-05: mp-direct-join-tailloss on a fixture, 4480 and 5752 ms of its 4000): a part's lost tail sent
            // again is no sign of a full path (its pieces were the part's last, none sent after them held: the loss came at the end,
            // not from the pace), so its pieces count as neither loss nor a lossy round; else one back-off held every part after it
            // to that part's delivery (3.5 MB/s against 5.9).
            const std::uint32_t sent = out.sends - pacer.sample_sends,
                                again = out.again - pacer.sample_again - (out.tail_again - pacer.sample_tail_again);

            // More than 2% of the round's pieces sent again: the path is full. Sent under half the pace: the window or
            // the blob's end held it, so its delivery says nothing of the path.
            const bool lossy = sent >= 20 && again * 50 > sent && !pacer.silent_round; // (coop-mpdjflake: silence is not loss)
            const bool limited = (double) sent * sizeof(Chunk) < 0.5 * pacer.pace * secs;

            const int before = *std::max_element(pacer.best, pacer.best + kPaceSamples);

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
            const bool part_bound = count < (std::uint32_t) kChunks / 4;
            // (GitHub issue 333: the uplink's queue, and what came through it in this round)
            const double queue = pacer.round_quick_seen >= kDirectQueueSeen ? pacer.round_quick_ms - pacer.quick_ms : 0.0;
            const double came = (double) (held_count - pacer.sample_held) * kChunkBytes / secs;

            if (direct) {
                // (a paced round that ran out of pieces: what came was the part's end, not the line's)
                if (queue > kDirectQueueMs && !part_bound && came > 0.0 && (pacer.cut_at == Clock::time_point{} || !pacer.ran_out)) {
                    const double trip = std::max(pacer.quick_ms, (double) kPaceSampleMs);

                    // (as the pace starts, a part's end may have come in this round: the best before it counts too)
                    const double line = pacer.cut_at == Clock::time_point{} ? std::max(came, 0.9 * before) : came;

                    pacer.pace = (int) std::min<double>(2e9, line * std::max(0.5, 1.0 - queue / (4.0 * trip)));
                    std::fill(pacer.best, pacer.best + kPaceSamples, (int) std::min<double>(2e9, line));
                    pacer.backoffs += pacer.cut_at == Clock::time_point{} ? 1 : 0;
                    pacer.cut_at = now;
                    pacer.cycle = 2;
                    pacer.growing = false;
                } else if (lossy && !part_bound) {
                    if (pacer.cut_at == Clock::time_point{} || now - pacer.cut_at >= overdue + round) {
                        pacer.pace = best > 0 ? best : pacer.pace / 2;
                        std::fill(pacer.best, pacer.best + kPaceSamples, best);
                        pacer.backoffs++;
                        pacer.cut_at = now;
                        pacer.cycle = 0;
                        // (lost with no queue: the line drops pieces whatever the pace, or its queue is a short one; the next rounds say which)
                        pacer.growing = queue < kDirectQueueMs / 2.0;
                        pacer.pace = pacer.growing ? (int) std::min<double>(2e9, kDirectGrow * pacer.pace) : pacer.pace;
                    }
                } else if (pacer.cut_at != Clock::time_point{} && !pacer.ran_out && best > 0) {
                    // (what came against the best before this round: a probe that brought more goes on growing till a round brings no more)
                    pacer.growing = came > 1.1 * before;
                    pacer.pace = (int) std::min<double>(2e9, (pacer.growing ? kDirectGrow : kDirectGains[pacer.cycle]) * best);
                    pacer.cycle = pacer.growing ? 1 : (pacer.cycle + 1) % 8;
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
            // (GitHub issue 333: what this call may send was saved up at the pace before; as the pace started, 1586 pieces went at once by it)
            if (direct) {
                pacer.tokens = std::min(pacer.tokens, (double) pacer.pace * std::max(std::chrono::duration<double>(now - called_before).count(), kDirectBurstMs / 1000.0) + (double) sizeof(Chunk));
            }
            pacer.sample_at = now;
            pacer.sample_held = held_count;
            pacer.sample_sends = out.sends;
            pacer.sample_again = out.again;
            pacer.sample_tail_again = out.tail_again;
            pacer.round_max = 0;
            pacer.ran_out = false;
            pacer.silent_round = false;
            pacer.round_quick_ms = -1.0;
            pacer.round_quick_seen = 0;
        }

        budget = std::min(budget, (int) (pacer.tokens / sizeof(Chunk)));

        if (budget <= 0) {
            return;
        }
    }

    // (coop-pacedirect: paced over UDP, once its pace has started, the pace holds the pieces back, not the window.)
    // (coop-resendrtt: one window over the pieces of every blob in flight, the blobs before this one's unheld among them)
    const int window = fixed ? kFixedWindow : direct && pacer.cut_at != Clock::time_point{} ? (out.pipelined ? kWindowMost : kChunks) : out.window;

    in_flight += out.others;

    Chunk               chunk{};
    const std::uint32_t sends_before = out.sends;
    const std::uint32_t again_before = out.again;
    const std::uint32_t tail_before = out.tail_again;
    // coop-fx51b: the late pieces are the part's lost tail when every one of them lies past the last piece held (the part's
    // end lost, nothing after it to show the loss); they go again by the resent-held rule. Not by send time: a part's first
    // window goes in one call, so pieces lost at its front were sent no earlier than the held ones after them (firstloss).
    // Only a part's first loss: a part that already lost pieces before its end is on a full path, and its end's loss is the
    // same (mp-direct-join-bottleneck's 2 MB/s drop-tail queue loses most at a part's end).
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

    for (std::uint32_t i = 0; i < count && budget > 0 && (in_flight < window); i++) {
        bool again = out.sent_at[i] != Clock::time_point{};

        if ((held[i / 32] & (1u << (i % 32))) != 0 || (again && ((now - out.sent_at[i] < overdue)))) {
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
        // retries such a send, not once it is overdue.
        if (lost) {
            std::fprintf(stderr, "pieces: test: piece %u of the join's last blob is lost [t %lld]\n", i, LogMs());
        } else if (off_thread) {
            off.push_back(chunk);
            out.sends_off++;
        } else if (!LinkSend(px, &chunk, sizeof chunk)) {
            out.refused++;

            break;
        } else {
            out.sends_here++;
        }
        out.sent_at[i] = now;
        out.held_at_send[i] = (std::uint16_t) held_count;
        out.held_since[i] = out.held_at == Clock::time_point{} ? now : out.held_at;
        out.resent[i / 32] |= again ? 1u << (i % 32) : 0;
        out.sends++;
        out.again += again ? 1 : 0;
        out.tail_again += again && tail ? 1 : 0;
        out.tail_seen += again && tail ? 1 : 0;
        budget--;
        in_flight++;

        if (paced) {
            pacer.tokens -= (double) sizeof(Chunk);
        }
    }
    out.rounds += out.sends != sends_before ? 1 : 0;
    PieceSends().Push(std::move(off), px.k()); // coop-starfirstlink: this scope's peer, taken now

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
