#pragma once

// coop-houseload (Jep 11-21 load-time criteria: houses as short as possible): a load's parts timed, test hook
// DC_COOP_TEST_LOAD_PROFILE=1: each mark logs "houseload: <what> at <ms> (+<ms since the last mark>)" on stderr, the clock the steady
// one. Off in play (one switch read, nothing else).
void CoopLoadMark(const char *what);

// Whether DC_COOP_MUTATE names this twin (houseload_blocking: the door's music fade-out stop and its frame waited out, as retail).
bool CoopLoadMutated(const char *what);

namespace dc::game {
void SndBgmFadeOutStopSoon(); // snd.cpp (recipe 0072): SndBgmFadeOutStop's fade over the next ten frames, not waited out
} // namespace dc::game

// coop-dunload: each tick (netplay.cpp's NetplayTick, every copy, linked or not), the load profile's control watcher (test hook
// DC_COOP_TEST_LOAD_PROFILE): marks "control on|off (mode M task T)" at each change of this copy's control (the town's walk, a room's
// walk, a floor's play with no event: the perf log's rule), "mode M -> N" at each change of the game's mode, and "slow tick of X ms"
// for a tick over 25 ms since the last call.
// coop-dunload: a zone's load ran in this tick (coop_boot.cpp's CoopAreaCardLoaded notes it; each tick's start, NetplayTick's
// CoopLoadTickBegins, clears it): what a load tick need not also do waits for the next (the ready box's first layout).
void CoopLoadTickBegins();
void CoopLoadNoteLoadRan();
// coop-loadbase (DC_COOP_TEST_LOAD_PROFILE): a zone's load starts: its work and then its ticks to control are said by parts.
void CoopLoadStepStart();
bool CoopLoadRanThisTick();

// buttons: this copy's player's pad this tick ("press" marks each new button down).
// where: mode * 100000 + map * 100 + a floor's number + 1, + 50 inside a house ("place" marks each change).
void CoopLoadControlTick(bool control, int mode, int task, unsigned buttons, int where);

#include "coop/coop_transitions.hpp" // coop-transitions: the doors fade by the Transitions setting
