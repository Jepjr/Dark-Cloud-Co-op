#pragma once

// R2 (coop_state.hpp): the helper's build of netplay_steam_core.cpp has no co-op state registry (it is not the game): its
// statics' classes are the game build's alone (the lint reads them from the source).
#define COOP_LOCAL(var, reason) static_assert(true, reason)
#define COOP_LOCAL_FN(kind)
