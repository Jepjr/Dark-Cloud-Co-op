#pragma once
// catchup_lag.hpp: whether a replay that is behind its sender needs a fresh state set (kRestartMagic), or gets there by itself.
// No game header: debug\test\fast\catchup_lag.cpp asks it with no game. Jep.

#include <cstdint>

namespace netplay_internal {

constexpr int    kFallbackWindowMs = 1000;
constexpr int    kFallbackCloseMs = 4000;
constexpr int    kFallbackGapTicks = 30;
constexpr double kSenderTicksPerSecond = 60.0; // what the sender plays on at
constexpr double kReplayGainLeast = 15.0;      // ticks a second over that: under it a replay is as good as standing still

// Whether to ask. lag: the sender's ticks held here and not replayed; replayed: the ticks replayed in the last `seconds`, no wait for pads
// among them; set_ms: how long the last state set took to come.
// GitHub issue 333 (two players over Tailscale: 120 s and 310 s of black): this was judged by the lag's own change. The pads of a slow line
// come many seconds at a time, so the ticks of one such batch read as a replay that lost 892 ticks in a second, against a sender that plays 60;
// and a replay that closed 420 ticks a second was thrown away because it needed 18 s, for a set that took longer to come. Each new set was as
// far behind when it was here, and was thrown away again. So: the replay's own speed, and never for a set that would be here no sooner.
constexpr bool ReplayNeedsFreshSet(std::int64_t lag, std::int64_t replayed, double seconds, double set_ms) {
    const double over = (double) (lag - kFallbackGapTicks);

    if (over <= 0.0 || seconds <= 0.0) {
        return false;
    }
    const double speed = (double) replayed / seconds;
    const double gain = speed - kSenderTicksPerSecond;

    if (gain > 0.0 && over / gain * 1000.0 <= kFallbackCloseMs) {
        return false;
    }
    // A fresh set takes set_ms, and the sender's ticks of that time are replayed after it: there at set_ms * speed / gain. This one: at over / gain.
    return gain < kReplayGainLeast || over > speed * set_ms / 1000.0;
}

} // namespace netplay_internal
