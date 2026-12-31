#pragma once
// piece_sender.hpp: what a state set's pieces are sent by: the piece, the window's and the pace's numbers, and the sender's record of one blob.
// (Out of netplay_internal.hpp, 12-30, for debug\test\fast\slow_line.cpp, which runs the sender, netplay_pieces_send.ipp, over a made line with no game.) Jep.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace netplay_internal {

constexpr int kChunkBytes = 1024;
constexpr int kChunks = 2048; // 2 MB: the SaveData, the bags, the world (coop-savelocal: no save slots)

// coop-mergetime: at most a window of pieces go unacknowledged, and a piece goes again only once its acknowledgement
// is overdue (the round trip and
// a margin). Every missing piece every 30 ms, as before, put hundreds of datagrams on the wire at once: past a
// 64 KB receive buffer (the other copy's, a relay's) most were lost, and the next 30 ms sent the same ones again
// before any acknowledgement could come back.
// The window starts at kPieceWindowStart, grows by one for each piece acknowledged (it doubles each round trip while
// the link keeps up) up to kChunks, and halves (once a round trip) when a piece's acknowledgement is overdue: the link
// is full. A fixed pace of 2 pieces a ms (2 MB/s, train 2) was far too slow for a catch-up's 2 MB snapshot parts
// (i-bag-screen -Case p2: 2 of 9 parts before the joiner's frames ran out); DC_NETPLAY_MUTATE=fixed_pace keeps it
// (that test's twin).
constexpr int kPieceWindowStart = 32;
// coop-resendrtt (12-09, a 400 ms one-way link: a merge's catch-up 11.5 s, the link's floor some 3): one blob was in flight at a time, each
// 2 MB part of the state set and each 2-tick blob of pads sent once the one before was all held, a round trip each (9 at 800 ms), the window
// starting at 128 and doubling a round (the first part 6 rounds). Now a direct link's blobs go one after another as soon as the last one's
// pieces have all gone once (kFlightMost of them unheld at most), the taker holding those that come ahead of their turn (CatchReceiver::ahead)
// and taking them in order; one window counts every unheld piece of them, up to kWindowMost (the 8 MB state set in a round trip); and a first
// blob that went whole with no piece again (a clean path) sizes the window by its own delivery, twice the path's rate over its round trip.
// DC_NETPLAY_MUTATE=blob_waits_held (twin): one blob at a time, its window as before.
constexpr int           kWindowMost = 8 * kChunks;
constexpr std::size_t   kFlightMost = 48;

// coop-steamjoin: over Steam the pieces wait in Steam's own send queue, paced at its send rate, before they reach the wire,
// and the window above never sees that wait. Jep's 2026-10-27 Steam join: Steam paced at 256 KB/s, the window let up to
// 105 pieces out a round trip (400 ms of Steam's queue), each went again once 110 ms passed without its acknowledgement
// while it still sat in the queue, and two in three pieces sent were again (2 MB parts in 27 s, 8 MB in 2 minutes behind
// the splash). So over Steam the host hands it pieces only while its queue holds under kSteamQueueMs of sending, and a
// piece is overdue only that much later.
constexpr int kSteamQueueMs = 40;
constexpr int kFixedPerMs = 2;  // fixed_pace
constexpr int kFixedBurst = 32;
constexpr int kFixedWindow = 128;

struct Chunk {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t tick;
    std::uint32_t total;
    std::uint16_t index;
    std::uint16_t count;
    std::uint16_t part; // coop-joinstuck: a resync's part (kResyncPartLast on its last); a catch-up's: its join's mark (kJoinMark), kPieceAhead
    std::uint8_t  data[kChunkBytes];
};

// coop-steamrate: over Steam the host paces the pieces itself, by what reaches the joiner, with Steam's send rate (40 MB/s)
// as the ceiling only. Steam's rate is a fixed pace, not a limit (SendRateMin = SendRateMax, no bandwidth estimate), so at
// 40 MB/s it pushed each burst into a home upload of 1 to 5 MB/s and the router dropped the rest; the window halving on the
// losses was the only brake. A delivery-rate pacer, BBR-like: once a round trip (at least kPaceSampleMs) the bytes the
// joiner newly holds give the delivery rate; while filling, the pace is twice the best of the last kPaceSamples, then
// 1.25 times it (probing); a round with more than 2% of its pieces sent again backs it off to that round's delivery.
// Filling ends on such a round or after three rounds that did not grow the delivery by a quarter. The pace starts at
// kPaceStart (the 1 MB/s that joined cleanly over Steam, coop-steamjoin) and a catch-up's blobs keep it, as the window.
// game.netplay_steam_rate a number: a fixed rate, no pacer (Steam's pace alone).
constexpr int kPaceStart = 1024 * 1024;
constexpr int kPaceMin = 64 * 1024;
constexpr int kPaceSampleMs = 50;
constexpr int kPaceSamples = 4;
constexpr int kPaceBurstPieces = 32;
// coop-pacedirect: the pacer on the direct path too (UDP: join by address, a NAT code, Tailscale, the LAN, this PC). Jep's
// 2026-10-28c NAT-code joins (direct, round trip 33 ms, both lines 1 Gbps) moved 2 MB parts at 2-3 MB/s with a fifth of the
// pieces lost and a fifth sent twice. On one PC (mp-direct-join) the window alone moves 8 MB in 0.3 s with no relay and in
// 0.6 s through a 16 ms relay, nothing lost: on a path that takes its bursts it is not the limit (each 2 MB part goes in a
// round trip and a frame or two, some 30 MB/s at 33 ms). Through a 2 MB/s relay with a 256 KB queue (a home upload) it sent
// half its pieces twice: each frame's whole-window burst overflowed the queue, the acknowledgements that queued behind it came
// after the overdue time, and the window halved and grew back, round after round. So over UDP the window sends until a round
// loses pieces; from that round the pacer (by delivery samples, kDirectGains) holds the pieces back instead, at most
// kDirectBurstMs of its pace in one frame's call (8 MB in 4.3 s through that relay, 3.9 s its floor, 8.5% sent twice). Its
// ceiling, kDirectCeiling, is a gigabit line: no home path is faster. DC_NETPLAY_MUTATE=direct_pace_off (twin): the window
// alone, as before.
constexpr int kDirectCeiling = 125 * 1024 * 1024;
constexpr int kDirectBurstMs = 17;
// Once paced, the pace over the best delivery round by round (BBR's cycle): a round a quarter over it to find more room,
// one a quarter under to empty the queue that made, six at it. A quarter over every round (Steam's) kept a 2 MB/s path's
// queue full and lost an eighth of the pieces sent.
constexpr double kDirectGains[8] = {1.25, 0.75, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};

// GitHub issue 333 (12-30): until a round lost pieces only the window held them back, so on a home upload the state set filled the router's
// queue, lost up to two pieces in five and sent them again, with every pad of the game behind them; and after a back-off the pace came back a
// quarter in eight rounds (a 250 KB/s upload took 77 s for what it carries in 27: debug\test\fast\slow_line.cpp). Now the pace starts as the
// uplink's queue shows, before anything is lost: the quickest acknowledgement of a round over the quickest of all (the quickest, not the
// average: an uneven line's come late with no queue). Past kDirectQueueMs the pace is what came in that round, less what empties the queue.
// When a probe's quarter more all comes, the pace grows by kDirectGrow a round for as long as more comes. (DC2's AskPace, from this pacer.)
constexpr double kDirectQueueMs = 40.0;
constexpr int    kDirectQueueSeen = 8;     // acknowledgements a round needs to say so
constexpr double kDirectHitchMs = 34.0;    // after a call this late the acknowledgements were waiting here, not in a queue: no word of one
constexpr double kDirectGrow = 1.5;

struct PiecePacer {
    int                                   pace = 0; // bytes a second (0: not started)
    double                                tokens = 0.0;
    std::chrono::steady_clock::time_point token_at{};
    std::chrono::steady_clock::time_point sample_at{};
    std::uint32_t                         sample_held = 0, sample_sends = 0, sample_again = 0, sample_tail_again = 0;
    int                                   best[kPaceSamples] = {};
    int                                   best_next = 0;
    bool                                  filling = true;
    int                                   fill_best = 0;
    int                                   fill_flat = 0;
    int                                   pace_peak = 0, delivered_peak = 0; // the log's
    int                                   overdue_ms = -1; // coop-fx51b: the overdue bound its last direct send went by (the log's)
    std::uint32_t                         backoffs = 0;
    bool                                  direct = false; // coop-pacedirect: paced over UDP
    int                                   round_max = 0;  // and the round's best delivery sample (SendPieces)
    std::chrono::steady_clock::time_point cut_at{};       // and its last back-off
    bool                                  ran_out = false; // a call in the round had pace to spare and nothing to send
    int                                   cycle = 0;       // the round's place in kDirectGains
    bool                                  silent_round = false; // coop-mpdjflake: the receiver went silent this round (no loss signal)
    double                                ack_ms = -1.0;        // coop-pacerdark: the acknowledgement latency seen (first sends, averaged)
    double                                quick_ms = -1.0;      // the quickest acknowledgement of all, and the round's (-1: none), of so many
    double                                round_quick_ms = -1.0;
    int                                   round_quick_seen = 0;
    bool                                  growing = false;      // a probe's pieces all came: the pace grows while more comes
    double                                ack_dev_ms = 0.0;     // and how far single ones strayed from it (averaged, as a round-trip timer's deviation)
};

// The host's pieces of one blob in flight (a resync's state or a catch-up blob): when each went last, the pace's
// last send, the first send, how many went and how many of those again.
struct PieceSender {
    std::chrono::steady_clock::time_point sent_at[kChunks]{};
    std::chrono::steady_clock::time_point paced{};
    std::chrono::steady_clock::time_point began{};
    std::uint32_t                         sends = 0;
    std::uint32_t                         again = 0;
    std::uint32_t                         tail_again = 0; // coop-fx51b: of them, a part's lost tail (no piece sent after it held)
    std::uint32_t                         tail_seen = 0;  // and the same pieces whatever the twin (its first-loss rule's count)
    std::uint32_t                         rounds = 0; // coop-replayspeed: the calls that sent any
    int                                   window = 0; // the pieces that may go unacknowledged (0: PieceWindowFirst, at the first send)
    std::uint32_t                         held_seen = 0;              // held at the last call
    std::chrono::steady_clock::time_point cut_at{};                   // the window's last halving
    bool                                  last = false;               // coop-onesender: a join's last blob: the arriver starts with it
    int                                   queue_rate = 0;             // coop-steamjoin: Steam's send rate (0: UDP)
    int                                   queue_peak = 0;             // and the most its queue held
    std::uint32_t                         refused = 0;                // coop-steamrate: sends Steam refused (its buffer full)
    PiecePacer                            pacer;                      // coop-steamrate: over Steam, the pace by arrivals
    std::uint16_t                         held_at_send[kChunks]{};    // coop-pacedirect: the pieces held as each went
    std::chrono::steady_clock::time_point held_since[kChunks]{};      // and since when that many were
    std::chrono::steady_clock::time_point held_at{};                  // when the last newly held piece was seen
    std::chrono::steady_clock::time_point probe_at{};                 // coop-mpdjflake: the last probe piece into a silent receiver
    std::uint32_t                         sampled[kChunks / 32]{};    // its acknowledgement sampled
    std::uint32_t                         resent[kChunks / 32]{};     // it went more than once (no sample)
    std::size_t                           bytes = 0;                  // coop-steamrate: the blob's size (the log's rate)
    std::chrono::steady_clock::time_point acked_sent{};               // coop-replayload: the newest send of a piece held (sent once)
    std::chrono::steady_clock::time_point resent_held_sent{};         // and the newest send of a piece sent again held
    std::chrono::steady_clock::time_point resent_held_at{};           // and when it was seen held
    std::chrono::steady_clock::time_point resent_held_first{};        // coop-joinbudget: when the first such was held, while pieces are late
    std::uint32_t                         acked_index = 0;            // coop-burstloss: the index of acked_sent's piece (send order: time, then index)
    std::uint32_t                         resent_held_index = 0;      // and of resent_held_sent's
    std::uint16_t                         part = 0;                   // coop-joinstuck: the pieces' part word (Chunk::part, a resync's)
    std::uint32_t                         sends_here = 0;             // coop-offthread: pieces sent on the game thread
    std::uint32_t                         sends_off = 0;              // and handed to the send thread (PieceSends)
    double                                call_ms_max = 0.0;          // the game thread's longest SendPieces call
    bool                                  pipelined = false;          // coop-resendrtt: one of a catch-up's blobs in flight together (PipelinedTo)
    int                                   others = 0;                 // and the pieces of the blobs before it still unheld (one window over all)
    std::chrono::steady_clock::time_point first_held_at{};            // and when its first piece was seen held (its delivery's spread)
};

} // namespace netplay_internal
