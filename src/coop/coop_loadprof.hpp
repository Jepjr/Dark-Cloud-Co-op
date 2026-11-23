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
