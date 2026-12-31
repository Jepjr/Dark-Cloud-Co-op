// coop-eventslots (Jep's 11-11 playtest item 1: both players use Norune's fishing board at once, each with their own event,
// camera, menus and fishing). Design: debug\scratch\eventslots\design.md.

#include "coop/game_ns.hpp"
#include "coop/coop_camera.hpp" // coop-onepath S2: BesidePlayer (a test hook)
#include "coop/coop_menu.hpp"   // MenuSwapBagBack
#include "coop/snapshot_state.hpp" // (coop-fishdesync: the fishing window's pointers, the test line)
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <memory>
#include <new>
#include <optional>
#include <utility>
#include <vector>

#include "app/gameloop.hpp" // (coop-aparttick: GameFrameCount)
#include "boxvu0.hpp" // (coop-dayhouses: DistVector, the test line)
#include "camerafollow.hpp"
#include "character.hpp"
#include "clsmes.hpp"
#include "collision.hpp"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "ebattle.hpp"
#include "edit.hpp"
#include "editloop.hpp"
#include "editloop3.hpp"
#include "editmapscript.hpp" // GameMode, ED_MODE_*
#include "editground.hpp"
#include "gameutil.hpp"
#include "mapparts.hpp" // (coop-pondfish: a pond's Georama part)
#include "fish.hpp"
#include "fishing.hpp"
#include "gamepad.hpp"
#include "gfx/gfx.hpp"
#include "mglib.hpp"
#include "npcharacter.hpp" // (coop-daytrans: EdVillager)
#include "platform/input.hpp"
#include "runscript.hpp"
#include "savedata.hpp"
#include "itemdata.hpp"
#include "sysmes.hpp"
#include "texture.hpp"
#include "textureanime.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp"
#include "coop/coop_audio.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_georama.hpp"
#include "coop/coop_inventory.hpp"
#include "coop/coop_message.hpp"
#include "coop/coop_ready.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/coop_state.hpp"
#include "coop/coop_mestext.hpp" // coop-pal: MesWindowNeutralSum

using namespace coop;

namespace dc::game {
extern CRunScript EdEventScript; // editloop3.cpp
extern int        EdInteriorFlag;
extern s32        mode; // the game's mode (2: the town, its rooms)
extern s32        MapNo; // coop-joinload: the map (the town a world slot runs in)
extern CCameraFollow EventCamera; // editloop.cpp
void EdEventStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context); // editloop3.cpp (coop-eventslots)
void RunScriptStateRanges(const CRunScript *script, void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context); // runscript.cpp
void FishingStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context);   // fishing.cpp (coop-eventslots)
void EdFishingStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context); // ebattle.cpp (coop-eventslots)
struct EdFishingWeights { // (ebattle.cpp declares it alike)
    float float_weight;
    float hook_weight;
};
void EdFishingStepIn(CCharacter *chara, CCameraFollow *camera, float *pos, EdFishingWeights *out); // ebattle.cpp: EdMoveChara's fishing, split out
void EdFishingLineStep(CCharacter *chara, const EdFishingWeights &weights);
void SysMesStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context);   // sysmes.cpp (coop-eventslots)
void EdFadeStep(); // editloop3.cpp (coop-daytrans: an event's fade, stepped once a tick)
int  EdVillagerLoadOne(int i, CDataAlloc2<1> *arena); // editloop3.cpp (coop-daytrans: a villager loaded late)
void EdVillagerPlaceOne(int i, CEditGround *ground);  // editloop3.cpp (coop-daytrans: and placed)
void EdSysMesStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context); // edit.cpp (coop-eventslots)
extern int FishSlots;            // fishing.cpp (coop-pondfish: a fishing set's fish slots)
extern sceVu0FVECTOR point[24]; // fishing.cpp: the line's points (coop-fishline's test line: its first, where it is drawn from)
extern sceVu0FVECTOR rod_top;   // fishing.cpp: where FishLineStep ties the line on (coop-fishline's test line)
extern sceVu0FVECTOR ukip[4];   // fishing.cpp: the float's points (coop-desync's test line)
extern sceVu0FVECTOR hookp[3];  // fishing.cpp: the hook's points (coop-desync's test line)
extern int           LineStepped; // fishing.cpp (coop-fishline): the line stepped since FishLineInit
int        FishingRollKind(int spot); // fishing.cpp (coop-pondfish: retail's roll of one fish's kind for a spot)
} // namespace dc::game

// A player's parked event slot: the town's one event engine's whole state (EdEventStateRanges, the event script's VM stacks) as
// bytes, exchanged with the live statics around that player's own event's steps and draw while another player's own event holds
// the live engine. Static, so the snapshot's state set (snapregions) carries a slot through a merge or resync like the rest.
namespace {
struct Range {
    void       *at;
    std::size_t bytes;
    const char *name;
    std::size_t offset; // in a slot's bytes
};

constexpr int         kMostRanges = 96;
constexpr std::size_t kSlotBytes = 512 * 1024;

Range       g_ranges[kMostRanges] = {};
COOP_LOCAL(g_ranges, "the event set's ranges: a cache of this copy's addresses, made at its first use (Ranges)");
int         g_range_count = 0;
COOP_LOCAL(g_range_count, "the event set's ranges' count (a cache, Ranges)");
std::size_t g_range_bytes = 0;
COOP_LOCAL(g_range_bytes, "the event set's ranges' bytes (a cache, Ranges)");
bool        g_ranges_full = false; // the VM's stacks were there when the list was made (the town's first script load)
COOP_LOCAL(g_ranges_full, "the event set's ranges made whole (a cache, Ranges)");

alignas(16) unsigned char g_slot_bytes[coop::kMaxPlayers][kSlotBytes] = {};
COOP_SHARED(g_slot_bytes);

void AddRange(void *at, std::size_t bytes, const char *name, void *) {
    if (g_range_count >= kMostRanges || g_range_bytes + bytes > kSlotBytes) {
        std::fprintf(stderr, "coop-eventslots: the event state set does not fit a slot (%d ranges, %zu + %zu bytes, at %s)\n", g_range_count,
                     g_range_bytes, bytes, name);
        std::fflush(stderr);
        std::abort();
    }
    g_ranges[g_range_count++] = {at, bytes, name, g_range_bytes};
    g_range_bytes += (bytes + 15) & ~static_cast<std::size_t>(15);
}

// The list, made once the event script has its VM stacks (they are part of it); returns false before that.
bool Ranges() {
    if (g_ranges_full) {
        return true;
    }
    g_range_count = 0;
    g_range_bytes = 0;
    EdEventStateRanges(AddRange, nullptr);
    const int before = g_range_count;

    RunScriptStateRanges(&EdEventScript, AddRange, nullptr);
    g_ranges_full = g_range_count - before == 3; // (stack, calls, result)
    // The town's event windows (EdEventInfo.messages: EditMes1, EditEventMes1) and the system message window an event's boxes
    // use: each event's own text, page and cursor.
    AddRange(&EditMes1, sizeof EditMes1, "EditMes1", nullptr);
    AddRange(&EditEventMes1, sizeof EditEventMes1, "EditEventMes1", nullptr);
    if (g_ranges_full) {
        std::fprintf(stderr, "coop-eventslots: the event state set: %d ranges, %zu bytes a slot\n", g_range_count, g_range_bytes);
        std::fflush(stderr);
    }
    return g_ranges_full;
}

// Slot k's bytes exchanged with the live statics (twice puts everything back). DC_COOP_MUTATE=slot_swap_drops (twin): the last
// range is left out of every second exchange (the swap out), so a swap in and out leaves the slot's bytes live.
void Swap(int k) {
    static bool out = false;
    const int   count = Mutated("slot_swap_drops") && out ? g_range_count - 1 : g_range_count;

    out = !out;
    for (int i = 0; i < count; i++) {
        const Range &r = g_ranges[i];
        auto        *live = static_cast<unsigned char *>(r.at);
        auto        *kept = g_slot_bytes[k] + r.offset;

        for (std::size_t b = 0; b < r.bytes; b++) {
            std::swap(live[b], kept[b]);
        }
    }
}

std::uint64_t Hash(const unsigned char *at, std::size_t bytes, std::uint64_t h) {
    for (std::size_t i = 0; i < bytes; i++) {
        h = (h ^ at[i]) * 0x100000001b3ull;
    }
    return h;
}

// The live set's hash, and the slots' bytes' hash.
std::uint64_t LiveHash() {
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (int i = 0; i < g_range_count; i++) {
        h = Hash(static_cast<const unsigned char *>(g_ranges[i].at), g_ranges[i].bytes, h);
    }
    return h;
}

std::uint64_t SlotsHash() {
    return Hash(&g_slot_bytes[0][0], sizeof g_slot_bytes, 0xcbf29ce484222325ull);
}

void FishSetsTripForTest(); // (below: the fishing and message sets are declared there)

// Test hook (DC_COOP_TEST_EVENTSLOT_TRIP=1): the swap's round trip, nothing run between: each slot swapped in and out at once,
// on the town's first walk tick after the fixture's load (idle) and on the 30th tick of an own town event (live engine busy):
// the live set and every slot's bytes as they were. A slot never used holds zeros, so a range not put back shows in both hashes.
void TripForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_EVENTSLOT_TRIP");
    COOP_LOCAL_FN(test) static bool       idle_done = false;
    COOP_LOCAL_FN(test) static bool       event_done = false;
    COOP_LOCAL_FN(test) static long long  event_from = -1;

    if (!on || EdInteriorFlag != 0 || (TestEnv("DC_STATE_LOAD_AT") != nullptr && !NetplayStateFileLoaded()) || !Ranges()) {
        return;
    }
    const int owner = CoopTownOwnTownEvent();
    const char *when = nullptr;

    if (!idle_done && owner == 0) {
        idle_done = true;
        when = "idle";
    } else if (!event_done && owner != 0) {
        if (event_from < 0) {
            event_from = NetplayLinkTick();
        } else if (NetplayLinkTick() - event_from >= 30) {
            event_done = true;
            when = "in an own town event";
        }
    }
    if (when == nullptr) {
        return;
    }
    if (std::strcmp(when, "idle") == 0) {
        CoopTownWalkersForTest(); // (design for three: every index's walker as the town's table has it)
        FishSetsTripForTest();    // (and every player's fishing and message sets' own round trip)
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        const std::uint64_t live = LiveHash();
        const std::uint64_t slots = SlotsHash();

        Swap(k);
        Swap(k);
        const std::uint64_t live_after = LiveHash();
        const std::uint64_t slots_after = SlotsHash();

        std::fprintf(stderr, "coop-eventslots: test: trip %s, player %d's slot: %d ranges, %zu bytes; live %016llx -> %016llx, slots %016llx -> %016llx: %s at link tick %lld\n",
                     when, k + 1, g_range_count, g_range_bytes, (unsigned long long) live, (unsigned long long) live_after, (unsigned long long) slots,
                     (unsigned long long) slots_after, live == live_after && slots == slots_after ? "as they were" : "CHANGED", (long long) NetplayLinkTick());
    }
    std::fflush(stderr);
}
} // namespace

// Once a town walk tick (CoopTownStep), every copy.
void CoopEventSlotsStep() {
    TripForTest();
}

// coop-eventslots B: a player's own town event while another player's own event holds the town's live engine, or while that player's
// fishing asks for one (its Circle: quit, 133; its Square: the bait, 134). The live one runs as before (retail's event mode, its owner's
// camera and windows, the others walking beside it). Another player's Cross at a story-free map event (CoopTownPlayerEventAt) starts
// that player's event in their parked slot: the live engine's state swapped out, the slot's in, retail's own EdEventInit / EdEventMode
// run on that player's body, pad, bag, sounds and camera, swapped back. Its windows are drawn from the slot on every copy (they step
// as they draw), shown on its player's copy alone, and that copy's screen shows the slot's camera. It runs to its own end in its slot,
// whatever the live engine does meanwhile. DC_COOP_MUTATE=eventslots_off (twin): no parked start, the one engine as before.
//
// coop-eventslots C (Jep's 11-11: each player fishes on their own, the world running on, their fishing on their own screen): together
// the town never goes into retail's fishing mode. A player's own event that answers "fish" (_GOTO_FISHING) starts that player's own
// fishing: retail's fishing step (EdFishingStepIn / EdFishingLineStep, split out of EdMoveChara) runs on their body and camera with
// their own fishing set (FishingStateRanges, EdFishingStateRanges: the line, hook, float, bait, fish, rod and the step's counters)
// swapped in, their pad, bag and help message. Each player's own event and fishing use their own work arena (kArenaBytes) and their
// own texture blocks (CoopEventTexBlock: the fish, the fish caught, the bait, the event's 45 to 49), so the town's villagers are never
// displaced and never loaded again (CoopEventKeepsVillagers). The fish and the catch's window are drawn on the fisher's copy alone;
// the body, rod, line and float on every copy. Cause of the crash found on the way (P1 fishing together, the clock's period change):
// retail's fishing carves the villagers' buffer (_CLEAR_VILLAGER_BUFF) and loads the fishing body and fish into it; together the clock
// runs on, and the period change's villager load (_LOAD_VILLAGER: EdVillagerBuffer.used = 0) wrote over the fisher's body and both
// copies crashed in its step. Now the town's buffers are put back at every own event's end and the fisher's data is in their arena.
namespace {
constexpr std::size_t kArenaBytes = 4u << 20; // a player's own events' and fishing's work arena (the live one's: the town's EdWorkBuffer rest)
constexpr int         kFishQuit = 0x85;       // retail's fishing: Circle queues event 133 (quit), Square 134 (the bait)
constexpr int         kFishBait = 0x86;

struct Parked {
    bool      on = false;
    int       event = 0;
    long long tick = 0;
    CGamePad  pad{};
    bool      cross_was = false;
    bool      camera_made = false;
    int       frames_hidden = 0; // this copy: its pictures drawn out of sight (another player's), or shown (this copy's player's)
    int       frames_shown = 0;
    int       steps = 0;
    int       queued = 0; // an event of theirs to start at the next step (their fishing's Circle or Square)
    long long pressed = -1; // the link tick their Cross came with nothing live (a tie the other's read took: theirs at the next step)
    bool      room = false;  // coop-roompickup: started in a room beside its door mode (stepped by the room, CoopEventSlotsRoomStep)
    bool      own_body = false; // coop-roompickup: apart on its player's copy, its main character the game's player (their skin)
};

// The event engine's buffers an own event of a player carves (the villagers', the event's, its extra), kept between that player's
// events while they fish (the fishing's data lies in them), and the town's own put back at each own event's end.
struct Buffers {
    bool           valid = false;
    CDataAlloc2<1> villager{-1}, event{-1}, extra{-1};
};

// A player's own fishing: its set (as bytes), its catch window, its pad.
constexpr std::size_t kFishBytes = 16 * 1024;
struct Fishing {
    bool      on = false;
    bool      set_made = false;
    bool      window_made = false;
    long long tick = 0;
    int       steps = 0;
    int       frames_hidden = 0;
    int       frames_shown = 0;
    CGamePad  pad{};
    alignas(16) unsigned char set[kFishBytes];
    alignas(16) unsigned char window[sizeof(ClsMes)];
    // coop-statics: their body holds the fishing model (the rod), as the board's event loaded it, and where its motion stood after their last
    // step: the line hangs from the rod it poses. A joiner's copy loads their body new and makes it so (CoopEventFishingBodyAgain).
    bool  holds = false;
    char  info[32] = {};
    bool  posed = false;
    int   motion_no = 0;
    float motion_speed = -1.0f;
    float times[3] = {};  // MOTION_STATE: time, blend, blend_step
    int   frames[5] = {}; // and frame, next_frame, motion_no, playing_no, blending
};

Parked  g_parked[coop::kMaxPlayers];
// R2 step 4 (Jep): a parked slot's sum leaves out its draw counts (frames_hidden/_shown: this copy's pictures, out of sight or shown):
// they parted test_seed6, each copy drawing its own player's event in sight.
std::uint32_t ParkedSum(int k) {
    const Parked    &p = g_parked[k];
    coop::state::Fnv sum;

    sum.Add(p.on), sum.Add(p.event), sum.Add(p.tick), sum.Add(p.pad), sum.Add(p.cross_was), sum.Add(p.camera_made), sum.Add(p.steps);
    sum.Add(p.queued), sum.Add(p.pressed);
    return sum.value;
}
COOP_SHARED_SUM(g_parked, ParkedSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes every slot Parked{}");
} // namespace

// coop-replayself (tests: the parts lines, DC_NETPLAY_TEST_PARTS_TICKS): each player's parked record field by field, its pad as bytes, so a
// replay's line and the host's at one tick name the field that parts (ParkedSum's)
void CoopEventSlotsTestSay(long long tick, const char *how, int player) {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        const Parked        &p = g_parked[k];
        const unsigned char *pad = reinterpret_cast<const unsigned char *>(&p.pad);
        std::string          bytes;

        for (std::size_t i = 0; i < sizeof p.pad; i++) {
            static const char hex[] = "0123456789abcdef";
            bytes += hex[pad[i] >> 4];
            bytes += hex[pad[i] & 15];
        }
        std::fprintf(stderr, "coop-eventslots: test: parked at tick %lld (%s, player %d): slot %d on %d event %d tick %lld cross %d camera %d steps %d "
                             "queued %d pressed %lld pad %s\n",
                     tick, how, player, k + 1, p.on ? 1 : 0, p.event, p.tick, p.cross_was ? 1 : 0, p.camera_made ? 1 : 0, p.steps, p.queued, p.pressed,
                     bytes.c_str());
    }
}

namespace {
Buffers g_buffers[coop::kMaxPlayers];
Buffers g_town_buffers; // the town's, while a live own event uses a player's arena
// (R2 5d, Jep 11-28: an address is no meaning the copies share): an arena by what it holds (its use, its limit, where its base stands past its buffer), not where it is.
void AllocAdd(coop::state::Fnv &sum, const CDataAlloc2<1> &a) {
    sum.Add(a.base != nullptr), sum.Add(a.used), sum.Add(a.limit);
    sum.Add(a.base != nullptr && a.buffer != nullptr ? (long long) (a.base - a.buffer) : -1LL);
}
std::uint32_t BuffersSum(const Buffers &b) {
    coop::state::Fnv sum;

    sum.Add(b.valid);
    AllocAdd(sum, b.villager), AllocAdd(sum, b.event), AllocAdd(sum, b.extra);
    return sum.value;
}
std::uint32_t PlayerBuffersSum(int k) {
    return BuffersSum(g_buffers[k]);
}
std::uint32_t TownBuffersSum(int) {
    return BuffersSum(g_town_buffers);
}
COOP_SHARED_SUM(g_buffers, PlayerBuffersSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes each player's as at boot (AsBooted)");
COOP_SHARED_SUM(g_town_buffers, TownBuffersSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes it as at boot (AsBooted)");
Fishing g_fishing[coop::kMaxPlayers];
// (its draw counts left out as a parked slot's: frames_hidden/_shown are this copy's pictures of their fishing)
// Test hook (DC_COOP_TEST_FISH_SUMS=1): at each sum of a fishing set made, each of its ranges' own sum (one over 64 bytes a sum each
// 64 bytes too), on one line, so two copies' lines name the range (the field) a parting set differs at.
extern Range g_fish_ranges[64]; // (the fishing set's ranges, below)
extern int   g_fish_range_count;
void         FishRanges();
void FishSumsForTest(int k) {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_COOP_TEST_FISH_SUMS"));

    if (!on || !g_fishing[k].set_made) {
        return;
    }
    std::string line;
    char        word[24];

    for (int i = 0; i < g_fish_range_count; i++) {
        const unsigned char *at = g_fishing[k].set + g_fish_ranges[i].offset;
        coop::state::Fnv     whole;

        whole.Bytes(at, g_fish_ranges[i].bytes);
        std::snprintf(word, sizeof word, " %s=%08x", g_fish_ranges[i].name, whole.value);
        line += word;
        for (std::size_t from = 0; g_fish_ranges[i].bytes > 64 && from < g_fish_ranges[i].bytes; from += 64) {
            coop::state::Fnv part;

            part.Bytes(at + from, std::min<std::size_t>(64, g_fish_ranges[i].bytes - from));
            std::snprintf(word, sizeof word, " +%zu:%08x", from, part.value);
            line += word;
        }
    }
    // (coop-fishdesync: the fishing's pad record as summed, byte by byte)
    {
        const auto *bytes = reinterpret_cast<const unsigned char *>(&g_fishing[k].pad);
        std::string hex = " pad=";

        for (std::size_t i = 0; i < sizeof g_fishing[k].pad; i++) {
            static const char digits[] = "0123456789abcdef";

            hex += digits[bytes[i] >> 4];
            hex += digits[bytes[i] & 15];
        }
        line += hex;
        line += " on=" + std::to_string((int) g_fishing[k].on) + " set_made=" + std::to_string((int) g_fishing[k].set_made) + " window_made=" +
                std::to_string((int) g_fishing[k].window_made) + " tick=" + std::to_string(g_fishing[k].tick) + " steps=" + std::to_string(g_fishing[k].steps) +
                " holds=" + std::to_string((int) g_fishing[k].holds);
        // (and the window by 64-byte parts, as the set's ranges)
        for (std::size_t from = 0; from < sizeof g_fishing[k].window; from += 64) {
            coop::state::Fnv part;

            part.Bytes(g_fishing[k].window + from, std::min<std::size_t>(64, sizeof g_fishing[k].window - from));
            std::snprintf(word, sizeof word, " w+%zu:%08x", from, part.value);
            line += word;
        }
    }
    // (coop-fishdesync: the catch window too, whole and the fields its draw writes, so two copies' lines name a window that parts)
    if (g_fishing[k].window_made) {
        const ClsMes    *mes = reinterpret_cast<const ClsMes *>(g_fishing[k].window);
        coop::state::Fnv whole;

        whole.Bytes(g_fishing[k].window, sizeof g_fishing[k].window);
        std::snprintf(word, sizeof word, " window=%08x", whole.value);
        line += word + std::string(" blink=") + std::to_string(mes->blink) + " fade=" + std::to_string(mes->fade) + " text=" + std::to_string(mes->text_x) + "," +
                std::to_string(mes->text_y);
        // (each pointer the window holds as the sum takes it: P placed (a block or a global), C in the image, R its raw address)
        const void *const pointers[] = {mes->buff, mes->buff_system, mes->text, mes->text_system, mes->tex_buff, mes->clut};
        const char *const names[] = {"buff", "buff_system", "text", "text_system", "tex_buff", "clut"};

        for (int i = 0; i < 6; i++) {
            std::uint32_t name = 0;
            std::uint64_t offset = 0;
            const auto    word = reinterpret_cast<std::uintptr_t>(pointers[i]);
            const bool    could = word >= 0x10000 && word < (std::uint64_t{1} << 47);
            const char    how = !could ? '-' : SnapshotStatePlace(pointers[i], name, offset) ? 'P' : SnapshotInImage(pointers[i]) ? 'C' : 'R';

            line += std::string(" ") + names[i] + "=" + how;
            if (how == 'R') {
                char hex[24];

                std::snprintf(hex, sizeof hex, "%llx", (unsigned long long) word);
                line += hex;
            }
        }
    }
    std::fprintf(stderr, "coop-eventslots: test: fishing set sums, player %d, link tick %lld:%s\n", k + 1, (long long) NetplayLinkTick(), line.c_str());
}

std::uint32_t FishingSum(int k) {
    const Fishing   &f = g_fishing[k];
    coop::state::Fnv sum;

    FishSumsForTest(k);

    // (R2 5d batch 2, Jep 11-28: the window and the set hold the game's frames, models and textures by pointer: summed by where they
    // point (Fnv::Placed), not their address.)
    const auto add = [&](const void *at, std::size_t bytes) { sum.Placed(at, bytes); };

    sum.Add(f.on), sum.Add(f.set_made), sum.Add(f.window_made), sum.Add(f.tick), sum.Add(f.steps), sum.Add(f.pad), sum.Add(f.holds);
    // coop-pal: on data with several languages the window's text, its layout and reveal are each copy's own language's (coop_mestext):
    // its neutral part alone (MesWindowNeutralSum). DC_COOP_MUTATE=mes_window_shared (twin): the window whole, as before.
    if (coop::MesLanguagesMany() && !Mutated("mes_window_shared")) {
        sum.Add(coop::MesWindowNeutralSum(f.window));
    } else {
        add(f.window, sizeof f.window);
    }
    if (Mutated("fish_float_frame_summed")) {
        add(f.set, sizeof f.set);
        return sum.value;
    }
    // R3 lane C (Jep, 11-27, the fishing rows under the registry's sum): the set's ranges but the float's draw frame. Retail's float
    // draw (FishingDraw: UkiFrameTop.Initialize, SetTransMatrix, SetPosition(ukip[0])) makes that frame anew from the float's points
    // each time it draws the float, and nothing else reads it, so it holds this copy's last picture: each copy draws its own fisher's
    // float in sight (test_eventslots' his_fishing_runs_in_a_slot_of_its_own OUT OF SYNC at 300, its world, local and position the
    // only bytes apart). The points it is made from (ukip) are summed. DC_COOP_MUTATE=fish_float_frame_summed (twin): the set whole.
    FishRanges();
    for (int i = 0; i < g_fish_range_count; i++) {
        if (std::strcmp(g_fish_ranges[i].name, "UkiFrameTop") != 0) {
            add(f.set + g_fish_ranges[i].offset, g_fish_ranges[i].bytes);
        }
    }
    return sum.value;
}
COOP_SHARED_SUM(g_fishing, FishingSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes each player's as at boot (AsBooted)");
alignas(64) unsigned char g_parked_arena[coop::kMaxPlayers][kArenaBytes];
COOP_SHARED(g_parked_arena);
CDataAlloc2<1>            g_parked_alloc[coop::kMaxPlayers] = {CDataAlloc2<1>(-1), CDataAlloc2<1>(-1), CDataAlloc2<1>(-1),
                                                               CDataAlloc2<1>(-1), CDataAlloc2<1>(-1), CDataAlloc2<1>(-1)};
std::uint32_t ParkedAllocSum(int k) { // (R2 5d, Jep 11-28: an address is no meaning the copies share)
    coop::state::Fnv sum;

    AllocAdd(sum, g_parked_alloc[k]);
    return sum.value;
}
COOP_SHARED_SUM(g_parked_alloc, ParkedAllocSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes each slot's as at boot");
alignas(16) unsigned char g_parked_camera[coop::kMaxPlayers][sizeof(CCameraFollow)];
// (R2 5d batch 2, Jep 11-28: the camera's frame holds pointers (its parent and children, its vtable): summed by where they point
// (Fnv::Placed), not their address.)
std::uint32_t ParkedCameraSum(int k) {
    coop::state::Fnv sum;

    sum.Placed(g_parked_camera[k], sizeof g_parked_camera[k]);
    return sum.value;
}
COOP_SHARED_SUM(g_parked_camera, ParkedCameraSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset zeroes each slot's");
int g_stepping = 0;     // the player (1 up) whose parked event steps or draws now
COOP_SHARED(g_stepping);
int g_event_player = 0; // the player (1 up) whose own event or fishing runs now (its arena, blocks, villagers kept)
COOP_SHARED(g_event_player);
int g_live_own = 0;     // the player (1 up) whose own event the live engine runs on their arena (the town's buffers saved)
COOP_SHARED(g_live_own);
int g_live_in = 0;      // inside that event's step (CoopEventSlotsLiveIn/Out)
COOP_SHARED(g_live_in);

// Test hook (DC_COOP_TEST_PARKED_FRAMES=1): as a parked event ends, the frames this copy drew its pictures out of sight and shown.
void FramesForTest(int k) {
    static const bool on = TestEnvOn("DC_COOP_TEST_PARKED_FRAMES");

    if (on) {
        std::fprintf(stderr, "coop-eventslots: test: player %d's parked event's pictures %d frames out of sight, %d shown on this copy\n", k + 1,
                     g_parked[k].frames_hidden, g_parked[k].frames_shown);
    }
}

CCameraFollow *SlotCamera(int k) {
    return std::launder(reinterpret_cast<CCameraFollow *>(g_parked_camera[k]));
}

bool Together() {
    return NetplayHasPlayer() && CoopWorldsLinkedTogether() && !CoopWorldsPairApart();
}

int  SysIn(int player); // (each player's own message slot, below)
void SysOut(int token);

// The fishing set's ranges (fishing.cpp's globals, the step's counters).
Range       g_fish_ranges[64] = {};
COOP_LOCAL(g_fish_ranges, "the fishing set's ranges: a cache of this copy's addresses, made at its first use (FishRanges)");
int         g_fish_range_count = 0;
COOP_LOCAL(g_fish_range_count, "the fishing set's ranges' count (a cache, FishRanges)");
std::size_t g_fish_range_bytes = 0;
COOP_LOCAL(g_fish_range_bytes, "the fishing set's ranges' bytes (a cache, FishRanges)");

void AddFishRange(void *at, std::size_t bytes, const char *name, void *) {
    if (g_fish_range_count >= 64 || g_fish_range_bytes + bytes > kFishBytes) {
        std::fprintf(stderr, "coop-eventslots: the fishing set does not fit (%d ranges, %zu + %zu bytes, at %s)\n", g_fish_range_count, g_fish_range_bytes, bytes, name);
        std::fflush(stderr);
        std::abort();
    }
    g_fish_ranges[g_fish_range_count++] = {at, bytes, name, g_fish_range_bytes};
    g_fish_range_bytes += (bytes + 15) & ~static_cast<std::size_t>(15);
}

void FishRanges() {
    if (g_fish_range_count > 0) {
        return;
    }
    FishingStateRanges(AddFishRange, nullptr);
    EdFishingStateRanges(AddFishRange, nullptr);
    std::fprintf(stderr, "coop-eventslots: the fishing set: %d ranges, %zu bytes a player\n", g_fish_range_count, g_fish_range_bytes);
}

void SwapBytes(void *live, void *kept, std::size_t bytes) {
    auto *a = static_cast<unsigned char *>(live);
    auto *b = static_cast<unsigned char *>(kept);

    for (std::size_t i = 0; i < bytes; i++) {
        std::swap(a[i], b[i]);
    }
}

// Player k's fishing set (and, for its step and draw, its catch window: EditMes1) exchanged with the live one. A set never used
// starts as the live one at rest (nobody's fishing). DC_COOP_MUTATE=fishing_one_set (twin): no exchange, one fishing for all.
void FishSwap(int k, bool window) {
    coop::FishRecordSwap(k); // (their own fishing points and log, when each player's: Jep's game.coop_fishing_shared off)
    if (Mutated("fishing_one_set")) {
        return;
    }
    FishRanges();
    Fishing &f = g_fishing[k];

    if (!f.set_made) {
        for (int i = 0; i < g_fish_range_count; i++) {
            std::memcpy(f.set + g_fish_ranges[i].offset, g_fish_ranges[i].at, g_fish_ranges[i].bytes);
        }
        f.set_made = true;
    }
    for (int i = 0; i < g_fish_range_count; i++) {
        SwapBytes(g_fish_ranges[i].at, f.set + g_fish_ranges[i].offset, g_fish_ranges[i].bytes);
    }
    if (window) {
        if (!f.window_made) {
            std::memcpy(f.window, static_cast<void *>(&EditMes1), sizeof(ClsMes));
            f.window_made = true;
        }
        SwapBytes(&EditMes1, f.window, sizeof(ClsMes));
    }
}

// #311 (Jep, 12-07, the reporter's fishing loop: OUT OF SYNC on g_fishing at 120, then after each resync again, 9 times): a slot made
// fresh (set_made off: a session reset makes every slot so, AsBooted below) starts as a copy of the live fishing set (FishSwap), so
// the live set is state the next fishing reads. A join's state set carries it (fishing.cpp's and ebattle.cpp's globals); a resync
// carries the save and its carried parts only, so two copies whose live sets drifted apart kept them through each resync, and the
// next fishing started from two sets: apart again, every time. The live set is carried, the host's on every copy. Its hash is a
// constant: the part adds no new compare (the slots' sums, g_fishing, are where a drift shows). coop-v04: every resync path loads
// the whole state set (the one-copy catch-up's checkpoint, Resync's TakeState, a join's), the live set in it, so this part only
// writes the same bytes again; its twin fishset_uncarried turned no row red and was retired (coop-v04-landreds).
std::uint32_t FishLivePartHash() {
    return 0;
}
void FishLivePartTake(std::vector<unsigned char> &out) {
    FishRanges();
    for (int i = 0; i < g_fish_range_count; i++) {
        const auto *at = static_cast<const unsigned char *>(g_fish_ranges[i].at);

        out.insert(out.end(), at, at + g_fish_ranges[i].bytes);
    }
}
void FishLivePartPut(const unsigned char *data, std::size_t size) {
    FishRanges();
    std::size_t total = 0;

    for (int i = 0; i < g_fish_range_count; i++) {
        total += g_fish_ranges[i].bytes;
    }
    if (size != total) {
        std::fprintf(stderr, "coop-eventslots: carried: the live fishing set is %zu bytes, the host's %zu: not taken\n", total, size);
        return;
    }
    bool differs = false;

    for (int i = 0; i < g_fish_range_count; i++) {
        // (the float's draw frame, UkiFrameTop: each copy's last picture, not compared; FishingSum leaves it out too)
        differs = differs || (std::strcmp(g_fish_ranges[i].name, "UkiFrameTop") != 0 && std::memcmp(g_fish_ranges[i].at, data, g_fish_ranges[i].bytes) != 0);
        std::memcpy(g_fish_ranges[i].at, data, g_fish_ranges[i].bytes);
        data += g_fish_ranges[i].bytes;
    }
    std::fprintf(stderr, "coop-eventslots: carried: the live fishing set (%zu bytes): %s\n", total, differs ? "differs, the host's taken" : "alike");
}
COOP_STATE("fishing set", .order = 85, .carried_hash = FishLivePartHash, .carried_take = FishLivePartTake, .carried_put = FishLivePartPut);

void BuffersTake(Buffers &into) {
    into.villager = EdVillagerBuffer;
    into.event = EdEventBuffer;
    into.extra = EdEventExBuffer;
}

void BuffersPut(const Buffers &from) {
    EdVillagerBuffer = from.villager;
    EdEventBuffer = from.event;
    EdEventExBuffer = from.extra;
}

// Around player k's fishing step: their own buffers (the ones their board carved, where their fishing's data lies) live, the
// town's kept aside: the catch's model goes past the villager buffer's used part (EdFishingStepIn's ED_FISHING_BATTLE), so in their
// arena, never where the town's villagers load.
struct FishBuffersIn {
    int     k;
    bool    in = false;
    Buffers town;

    explicit FishBuffersIn(int index) : k(index) {
        if (g_buffers[k].valid) {
            BuffersTake(town);
            BuffersPut(g_buffers[k]);
            in = true;
        }
    }
    ~FishBuffersIn() {
        if (in) {
            BuffersTake(g_buffers[k]);
            BuffersPut(town);
        }
    }
    FishBuffersIn(const FishBuffersIn &) = delete;
    FishBuffersIn &operator=(const FishBuffersIn &) = delete;
};

// Test hook (DC_COOP_TEST_FISH_CATCH=1): the fisher's Cross pressed for them where retail's fishing waits for it on a catch (the
// float pulled under: HOOKED; the catch's window: RESULT), from the fishing state every copy has alike, so the catch path runs
// without a human's timing. Into the pad their fishing step reads.
// Jep (coop-aparttick, 11-23): every eighth tick of a clock that runs: the link's while linked (every copy alike), the game's own
// frames apart. Apart the link tick stands at the split's, and the press came every frame or never by where the split fell
// (95 % 8: never; the catch-apart test red once the input delay moved the split a tick). DC_COOP_MUTATE=catch_press_link_tick
// (the twin): the link tick apart too, as before.
void CatchPressForTest(CGamePad &pad) {
    static const bool on = TestEnvOn("DC_COOP_TEST_FISH_CATCH");
    const long long   clock = CoopWorldsPairApart() && !coop::Mutated("catch_press_link_tick") ? (long long) dc::app::GameFrameCount() : (long long) NetplayLinkTick();

    if (!on || (chara_fishing != ED_FISHING_HOOKED && chara_fishing != ED_FISHING_RESULT) || clock % 8 != 0) {
        return;
    }
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&pad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    data[0].input.status.button |= kInputCross;
    data[2].input.status.button &= ~kInputCross;
}

void ArenaFresh(int k) {
    g_parked_alloc[k].base = g_parked_arena[k];
    g_parked_alloc[k].limit = static_cast<int>(kArenaBytes / 16);
    g_parked_alloc[k].used = 0;
}

// Around each start, step and draw of slot k: the slot's state live (and for a start or step its player's pad, bag, sounds and
// fishing set); the step-wide flags an event's step sets (motion, texture animation and camera stops, the pause) put back as the
// live one left them.
struct SlotIn {
    int                       k;
    bool                      step;
    bool                      bag = false;
    int                       player_was;
    int                       sys = 0;
    std::optional<SoundOwner> sound;
    int                       motion_stop, stop_anime, stop_camera, pause;

    SlotIn(int index, bool stepping) : k(index), step(stepping) {
        motion_stop = CCharacter::MotionStopFlag;
        stop_anime = CTextureAnime::stop_anime;
        stop_camera = CCamera::StopCamera;
        pause = EdPauseFlag;
        Swap(k);
        g_stepping = k + 1;
        player_was = g_event_player;
        g_event_player = k + 1;
        if (step) {
            std::swap(GamePad, g_parked[k].pad);
            bag = CoopTownEventBagSwap(k);
            sound.emplace(k + 1, true);
            FishSwap(k, false);
            sys = SysIn(k + 1);
        }
    }
    ~SlotIn() {
        if (step) {
            SysOut(sys);
            FishSwap(k, false);
            sound.reset();
            if (bag) {
                MenuSwapBagBack();
            }
            std::swap(GamePad, g_parked[k].pad);
        }
        g_event_player = player_was;
        g_stepping = 0;
        Swap(k);
        CCharacter::MotionStopFlag = motion_stop;
        CTextureAnime::stop_anime = stop_anime;
        CCamera::StopCamera = stop_camera;
        EdPauseFlag = pause;
    }
    SlotIn(const SlotIn &) = delete;
    SlotIn &operator=(const SlotIn &) = delete;
};

// Test hook (DC_COOP_TEST_FISH_TRACE=1): each change of player k's fishing step (chara_fishing, its set live), on every copy, with
// the frames this copy drew their fish out of sight and shown so far.
int g_fish_state_said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_fish_state_said, "the frames this copy drew each fish out of sight (a test's line)");

// coop-faces: each fisher's fishing step as their own step left it (chara_fishing is the live set's; each player's is swapped in for
// their step), for their face (presentation only: the same on every copy, never read by the game).
int g_fish_state_now[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_SHARED(g_fish_state_now);

int PondOfFish(const CFish *fish); // (coop-pondfish, below)

void FishTrace(int k) {
    static const bool on = TestEnvOn("DC_COOP_TEST_FISH_TRACE");

    g_fish_state_now[k] = chara_fishing;

    if (!on) {
        return;
    }
    // coop-fishspot: their float in the water by retail's own test, on the step retail first applies it (its reel-in, st_cnt over 30).
    static long long wait_from[coop::kMaxPlayers] = {};

    if (chara_fishing == ED_FISHING_WAIT_BITE && g_fish_state_said[k] != ED_FISHING_WAIT_BITE) {
        wait_from[k] = NetplayLinkTick();
    }
    if (chara_fishing == ED_FISHING_WAIT_BITE && NetplayLinkTick() == wait_from[k] + 31) {
        sceVu0FVECTOR float_at;

        FishLineGetUki(float_at);
        std::fprintf(stderr, "coop-fishspot: test: player %d's float at (%.1f %.1f %.1f) %s at link tick %lld\n", k + 1, float_at[0], float_at[1], float_at[2],
                     FishingCheckUkiHook() == 0 ? "in the water" : "OUT of the water (reeled in)", (long long) NetplayLinkTick());
    }
    if (g_fish_state_said[k] == chara_fishing) {
        return;
    }
    g_fish_state_said[k] = chara_fishing;
    std::fprintf(stderr, "coop-eventslots: test: player %d's fishing state %d at link tick %lld (fish %d frames out of sight, %d shown on this copy)\n", k + 1,
                 chara_fishing, (long long) NetplayLinkTick(), g_fishing[k].frames_hidden, g_fishing[k].frames_shown);
    if (chara_fishing == ED_FISHING_REEL_IN) {
        // coop-fishing3: where the float and hook were as retail reeled the line in (FishingCheckUkiHook: outside the area's box,
        // or above the water's level 5 over)
        sceVu0FVECTOR uki, hook;

        FishLineGetUki(uki);
        FishLineGetHook(hook);
        std::fprintf(stderr, "coop-fishspot: test: player %d reels in: float at (%.1f %.1f %.1f), hook at (%.1f %.1f %.1f), the water's level %.1f, at link tick %lld\n", k + 1,
                     uki[0], uki[1], uki[2], hook[0], hook[1], hook[2], FishingGetWaterLevel(), (long long) NetplayLinkTick());
    }
    if (chara_fishing == ED_FISHING_RESULT && AngleFish != nullptr) {
        const auto *model = reinterpret_cast<const unsigned char *>(AngleFish->angle_model.frame);
        const bool  own = model != nullptr && model >= g_parked_arena[k] && model < g_parked_arena[k] + kArenaBytes;

        std::fprintf(stderr, "coop-eventslots: test: player %d's catch's model %s their own arena at link tick %lld\n", k + 1, own ? "in" : "OUTSIDE",
                     (long long) NetplayLinkTick());
        // coop-pondfish: which fish of which pond (-1: the twin's own fish)
        std::fprintf(stderr, "coop-pondfish: test: player %d lands fish %d (kind %d) of pond %d at link tick %lld\n", k + 1, Fish != nullptr ? (int) (AngleFish - Fish) : -1,
                     AngleFish->fish_kind, PondOfFish(Fish), (long long) NetplayLinkTick());
    }
    if (chara_fishing == ED_FISHING_FINISH && SaveData != nullptr) {
        const SV_FISH_DATA *best = SaveData->GetFishingRank(0);

        std::string catchers; // (coop-fishing3: every entry's catcher, best first: a catch need not top the log to be in it)

        for (int rank = 0; rank < 20 && SaveData->GetFishingRank(rank) != nullptr && SaveData->GetFishingRank(rank)->fish_id > 0; rank++) {
            catchers += (rank > 0 ? " " : "") + coop::FishLogWho(rank);
        }
        std::fprintf(stderr, "coop-eventslots: test: player %d's catch: the fishing points now %d, the log's first fish %d size %.2f caught by %s, their own pool %d, "
                     "the log's catchers [%s] at link tick %lld\n", k + 1, (int) SaveData->GetFishingPoint(), best != nullptr ? (int) best->fish_id : -1,
                     best != nullptr ? (double) best->rank : -1.0, coop::FishLogWho(0).c_str(), coop::FishPointsOf(k), catchers.c_str(), (long long) NetplayLinkTick());
    }
    if (chara_fishing == ED_FISHING_WAIT_BITE) {
        sceVu0FVECTOR float_at;
        sceVu0FVECTOR body_at;
        CCharacter   *body = CoopTownPlayerBody(k, nullptr, nullptr);

        FishLineGetUki(float_at);
        if (body != nullptr) {
            body->GetPosition(body_at);
        }
        std::fprintf(stderr, "coop-eventslots: test: player %d's float out at (%.1f %.1f %.1f), %.1f from them\n", k + 1, float_at[0], float_at[1], float_at[2],
                     body != nullptr ? std::hypot(float_at[0] - body_at[0], float_at[2] - body_at[2]) : -1.0f);
        // And every other fisher's float on this same tick, each from their own set (one set for all would put them in one place).
        for (int j = 0; j < coop::kMaxPlayers; j++) {
            if (j == k || !g_fishing[j].on) {
                continue;
            }
            sceVu0FVECTOR other;

            FishSwap(k, false);
            FishSwap(j, false);
            FishLineGetUki(other);
            FishSwap(j, false);
            FishSwap(k, false);
            std::fprintf(stderr, "coop-eventslots: test: floats on one tick: player %d's at (%.1f %.1f %.1f), player %d's at (%.1f %.1f %.1f)\n", k + 1, float_at[0],
                         float_at[1], float_at[2], j + 1, other[0], other[1], other[2]);
        }
    }
}

// coop-six5 (N7): player k's agreed pad: player 1 by the game's port; every joiner by its own (NetplayJoinerPad, coop-onepath S2/S3: player 2's
// was the second port). DC_COOP_MUTATE=slot_pad_ports (twin): players 3-6 read none, as before.
bool SlotPad(int k, InputPadState &out) {
    if (k == 0) {
        return NetplayPad(0, out);
    }
    return (k < 2 || !Mutated("slot_pad_ports")) && NetplayJoinerPad(coop::PlayerFromWire(k + 1), out);
}

// Player k's agreed pad into a pad of theirs (as the game's own is updated each tick).
void FeedPad(int k, CGamePad &pad) {
    InputPadState now{};

    if (SlotPad(k, now)) {
        PadUpdateFrom(pad, now);
    }
}

// A pad starting as a press's own start: the tick before without the button, then now.
void PadFresh(int k, CGamePad &pad) {
    InputPadState now{};

    pad = GamePad;
    pad.AutoRepeatOff();
    if (SlotPad(k, now)) {
        InputPadState before = now;

        before.buttons &= ~(kInputCross | kInputCircle | kInputSquare);
        PadUpdateFrom(pad, before);
        PadUpdateFrom(pad, now);
    }
}

void FishingStarts(int k, const char *how) {
    Fishing &f = g_fishing[k];

    f.on = true;
    f.tick = NetplayLinkTick();
    f.steps = 0;
    PadFresh(k, f.pad);
    std::fprintf(stderr, "coop-eventslots: player %d fishes on their own (%s) at link tick %lld\n", k + 1, how, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// An own event of player k ended (live or parked): its buffers kept while k fishes, the town's own back in the live statics.
bool g_town_arena = false; // the live own event runs on its player's arena, the town's buffers kept aside (not the twin's own_arena_off)
COOP_SHARED(g_town_arena);

void OwnEventEnds(int k, bool live) {
    Buffers &b = g_buffers[k];

    b.valid = g_fishing[k].on && (!live || g_town_arena);
    if (live && g_town_arena) {
        BuffersTake(b);
        // (twin: the town's villager buffer left in the player's arena, where their fish lie)
        BuffersPut(g_town_buffers);
    }
}

// Start player k's event in its slot (every copy alike, on the tick its Cross or fishing asked for it). cross: the Cross that asked
// came on the tick before (a tie's): it is given to the event's first step as a press, as it would have been on its own tick.
// (coop-roompickup: answer, if given: its event's return code, a talk script's that went straight to a talk retail's talk takes)
bool Start(int k, int event, bool cross = false, int villager = -1, int *answer = nullptr) {
    CTexAnimeData *anime = nullptr;
    int            anime_count = 0;
    CCharacter    *body = CoopTownPlayerBody(k, &anime, &anime_count);
    // R3 S11 town (Jep 11-29): the slot's camera starts from the player's body, never from its camera. Cameras are each copy's own
    // (coop-wave3; players 3-6's town camera steps on their own copy alone, and stands where it was made on the others), but the slot's
    // event writes its camera into the game's buffers the checksum reads: player 3's reading beside the host's went OUT OF SYNC on
    // its next tick (its camera at the board on its own copy, at its spawn on the others). Every player alike: behind its body as it
    // faces, the town camera's distance and height. DC_COOP_MUTATE=slot_camera_own (twin): from the player's own camera, as before.
    const bool     own_camera = Mutated("slot_camera_own");
    CCamera       *from = own_camera ? CoopTownPlayerCamera(k) : nullptr;

    if (body == nullptr || (own_camera && from == nullptr) || !Ranges()) {
        return false;
    }
    Parked &slot = g_parked[k];

    g_fishing[k].holds = g_fishing[k].holds && (event == kFishQuit || event == kFishBait); // (left by a fishing that ended with the town)
    slot.room = EdInteriorFlag != 0; // (coop-roompickup: before its start, whose _INITIALIZE asks whose it is: CoopEventSlotsRoomStepping)
    // The slot begins as a copy of the live engine (the town's event set-up: main character, windows, NPCs, ground), then retail's
    // EdEventInit makes it this event, in the player's own arena (its fishing's buffers, while they fish).
    for (int i = 0; i < g_range_count; i++) {
        std::memcpy(g_slot_bytes[k] + g_ranges[i].offset, g_ranges[i].at, g_ranges[i].bytes);
    }
    if (!slot.camera_made) {
        new (g_parked_camera[k]) CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
        slot.camera_made = true;
    }
    sceVu0FVECTOR pos;
    sceVu0FVECTOR ref;

    if (own_camera) {
        from->GetPos(pos);
        from->GetRef(ref);
    } else {
        constexpr float kBehind = 70.0f; // (the town camera's distance; its eye 19 up, its look 14 up: retail's town follow)
        sceVu0FVECTOR   at;
        sceVu0FVECTOR   rotation;

        body->GetPosition(at);
        body->GetRotation(rotation);
        ref[0] = at[0];
        ref[1] = at[1] + 14.0f;
        ref[2] = at[2];
        ref[3] = 1.0f;
        pos[0] = at[0] - kBehind * sinf(rotation[1]);
        pos[1] = at[1] + 19.0f;
        pos[2] = at[2] - kBehind * cosf(rotation[1]);
        pos[3] = 1.0f;
    }
    SlotCamera(k)->FollowOff();
    SlotCamera(k)->SetPos(pos);
    SlotCamera(k)->SetRef(ref);
    SlotCamera(k)->Step(-1);
    ArenaFresh(k);
    PadFresh(k, slot.pad);
    if (cross) {
        PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&slot.pad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

        data[0].input.status.button |= kInputCross;
        data[2].input.status.button &= ~kInputCross;
    }

    const bool fishing = g_fishing[k].on;

    g_fishing[k].on = false; // (retail's: its fishing mode ends as its event begins)
    int started = 0;
    {
        SlotIn in(k, true);

        EdEventInfo.main_character = body;
        if (anime != nullptr) {
            EdEventInfo.main_texture_animation = anime;
            EdEventInfo.main_texture_animation_count = anime_count;
        }
        if (g_buffers[k].valid) {
            BuffersPut(g_buffers[k]);
        }
        if (villager >= 0 && villager < 10 && EdTalkModeInit(&EdVillager[villager], -1) == 0) { // coop-roompickup: a villager's talk script, as the room's talk start
            std::fprintf(stderr, "coop-eventslots: player %d's talk with villager %d: the game would not set it up\n", k + 1, villager);
        }
        started = EdEventInit(event, &g_parked_alloc[k], EdEventData);
        if (answer != nullptr) {
            *answer = EdEventInfo.return_code; // (coop-roompickup: read in the slot, before it is swapped back out)
        }
        if (started != 0) {
            EdInitMesParam();
        } else {
            g_buffers[k].valid = false;
        }
    }
    std::fprintf(stderr, "coop-eventslots: player %d's %s starts the town's event %d in their parked slot (player %d's own holds the live engine) at link tick %lld: %s\n",
                 k + 1, fishing ? "fishing" : "Cross", event, CoopTownOwnTownEvent(), (long long) NetplayLinkTick(),
                 started != 0 ? "it runs" : "nothing to run (a simple event)");
    std::fflush(stderr);
    if (started == 0) {
        return false;
    }
    slot.on = true;
    slot.own_body = false;
    slot.event = event;
    slot.tick = NetplayLinkTick();
    slot.frames_hidden = 0;
    slot.frames_shown = 0;
    slot.steps = 0;
    return true;
}

void Over(int k, int result) {
    Parked &slot = g_parked[k];

    slot.on = false;
    FramesForTest(k);
    std::fprintf(stderr, "coop-eventslots: player %d's own town event %d over in their parked slot at link tick %lld (%lld ticks, return %d): its pictures %d frames out of sight here\n",
                 k + 1, slot.event, (long long) NetplayLinkTick(), (long long) (NetplayLinkTick() - slot.tick), result, slot.frames_hidden);
    std::fflush(stderr);
}

void Step(int k, bool fed = false) {
    Parked &slot = g_parked[k];
    int     result = 0;

    if (!fed) {
        FeedPad(k, slot.pad);
    }
    {
        SlotIn in(k, true);

        // coop-roompickup: a room's slot steps as the room's event mode does (edit_in's ED_IN_MODE_EVENT): the event's clock, then after
        // its step its main character and people (EdEventNPCStep: the town's slot bodies are their walkers', stepped with them)
        if (slot.room) {
            EdEventInfo.current_time = NowTime;
        }
        result = EdEventMode(SlotCamera(k), 0);
        if (slot.room) {
            EdEventNPCStep();
        }
        SlotCamera(k)->Step(-1);
        if (CoopTownFadeStepped()) { // coop-daytrans: the slot's fade steps with its event, every copy (its draw only draws it)
            EdFadeStep();
        }
        if (result > 0) {
            BuffersTake(g_buffers[k]); // (the slot's: its fishing's, if it fishes now)
        }
    }
    slot.steps++;
    if (result <= 0) {
        return;
    }
    if (result == ED_EVENT_RETURN_FISHING) {
        FishingStarts(k, "its parked event's answer");
    } else if (result == ED_EVENT_RETURN_TALK || result == ED_EVENT_RETURN_FISHING || result == ED_EVENT_RETURN_INTERIOR ||
               result == ED_EVENT_RETURN_DUNGEON || result == ED_EVENT_RETURN_MAP_JUMP) {
        std::fprintf(stderr, "coop-eventslots: player %d's parked event %d asks for return %d: not run from a parked slot (ends here)\n", k + 1, slot.event, result);
    }
    g_buffers[k].valid = g_fishing[k].on;
    Over(k, result);
}

// Player k's Cross pressed this tick (its agreed pad), every copy.
bool CrossPressed(int k) {
    InputPadState now{};
    const bool    cross = SlotPad(k, now) && (now.buttons & kInputCross) != 0;
    const bool    pressed = cross && !g_parked[k].cross_was;

    g_parked[k].cross_was = cross;
    return pressed;
}

gfx::TextureHandle g_es_hidden = gfx::kNullTexture;
COOP_LOCAL(g_es_hidden, "this copy's render target");
gfx::TextureHandle g_es_previous = gfx::kNullTexture;
COOP_LOCAL(g_es_previous, "the render target this copy drew into before");

// (coop-roompickup: own: a room's slot, read by this copy's own player, kept through the link going down apart)
bool HideBegin(int k, bool own = false) {
    if (coop::LinkPlayer().n() == k + 1 || (own && coop::OwnPlayer().slot_or(-1) == k) || Mutated("parked_shown")) {
        return false;
    }
    if (g_es_hidden == gfx::kNullTexture) {
        g_es_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_es_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_es_hidden);
    return true;
}

void HideEnd(bool hidden) {
    if (hidden) {
        gfx::SetRenderTarget(g_es_previous);
    }
}

// Player k's fishing step, on their body and camera (not the game's player: his is his walk's own, CoopFishingWalkIn/Out).
void FishStep(int k) {
    Fishing       &f = g_fishing[k];
    CCharacter    *body = CoopTownPlayerBody(k, nullptr, nullptr);
    CCameraFollow *camera = CoopTownPlayerFollowCamera(k);

    if (body == nullptr || camera == nullptr) {
        return;
    }
    FeedPad(k, f.pad);
    const ED_MOVE_CHARA_INFO info = EdMoveCharaInfo;

    EdMoveCharaInfo.fishing = 1;
    EdMoveCharaInfo.chara = body;
    EdMoveCharaInfo.camera = camera;
    EdMoveCharaInfo.event_no = -1;
    EdMoveCharaInfo.system_event_no = -1;
    EdMoveCharaInfo.acted = false;
    int event = -1;
    {
        const int                 player_was = g_event_player;
        const int                 sys = SysIn(k + 1); // (their help bar and messages their own)
        const bool                bag = CoopTownEventBagSwap(k);
        coop::MessageBy           by(k + 1);
        std::optional<SoundOwner> sound;

        sound.emplace(k + 1, true); // (ended before the bag and message slots go back, below)
        g_event_player = k + 1;
        std::swap(GamePad, f.pad);
        FishSwap(k, true);
        std::optional<FishBuffersIn> buffers;

        buffers.emplace(k);
        CatchPressForTest(GamePad);

        sceVu0FVECTOR    pos;
        EdFishingWeights weights{};

        CoopTownFishWalk(k, body, camera); // coop-xiaofish: her walk with the rod before the cast, as EdMoveChara's for its player
        body->GetPosition(pos);
        EdFishingStepIn(body, camera, pos, &weights);
        body->Step();
        body->ShadowStep();
        body->ClothStep(0);
        EdFishingLineStep(body, weights);
        int index = -1;

        if (const tagMOTION_TYPE *const motion = body->GetMotionParam(body->motion_no, &index, nullptr, nullptr, nullptr); motion != nullptr) {
            const MOTION_STATE &state = motion->state;

            f.posed = true;
            f.motion_no = body->motion_no;
            f.motion_speed = body->motion_speed;
            f.times[0] = state.time, f.times[1] = state.blend, f.times[2] = state.blend_step;
            f.frames[0] = (int) state.frame, f.frames[1] = (int) state.next_frame, f.frames[2] = state.motion_no, f.frames[3] = state.playing_no, f.frames[4] = state.blending;
        }
        event = EdMoveCharaInfo.event_no;
        FishTrace(k);
        buffers.reset();

        FishSwap(k, true);
        std::swap(GamePad, f.pad);
        g_event_player = player_was;
        sound.reset();
        if (bag) {
            MenuSwapBagBack();
        }
        SysOut(sys);
    }
    EdMoveCharaInfo = info;
    camera->Step(1);
    f.steps++;
    if (event == kFishQuit || event == kFishBait) {
        g_parked[k].queued = event;
    }
}
} // namespace

int CoopVillagerLoadFrom(); // (coop-daytrans, below)

namespace {
// coop-daytrans (Jep 11-11: the time of day's change plays only for players not busy). Retail's change (MainEditMode's change_time_event,
// then town event 0x84 on the one event engine, the game in its event mode): its script freezes the main character, climbs the camera to
// the sky with "Day N" (160 frames), waits, fades out, and under the black clears the villagers' buffer, sets who is out this period and
// loads the period's villagers again (_CLEAR_VILLAGER_BUFF, _APPEAR_VILLAGER_*, _LOAD_VILLAGER), then fades in. Together it ran as one
// scene for everyone and waited (eventslots' dayhold, pt1109c's owe) while anyone talked or had an event of their own. Now, together
// outdoors, it starts on the tick the change is asked for, every copy alike, in a world slot of its own (the event engine's state set,
// as a player's parked slot, owned by nobody, on the town's work buffer as retail's): what it does to the world (the villagers, who is
// out) happens on every copy on one tick. Its presentation (the camera's climb, the title, the fades, the window, the walk held) is for
// the players free as it began (CoopTownPlayerBusy), each from their own camera; a busy player keeps their own state and skips it, and
// is in the new period when they come out of it. A villager in someone's talk as the villagers load is kept as it is (its body and its
// data: the load goes past it) and given its new period's model and place as that talk ends (EdVillagerLoadOne, EdVillagerPlaceOne).
// DC_COOP_MUTATE=daytrans_off (twin): retail's event for everyone together, waiting for talks and own events, as before.
struct World {
    bool          on = false;
    long long     tick = 0;
    int           steps = 0;
    bool          camera_made = false;
    bool          viewer[coop::kMaxPlayers] = {};        // by player number (n - 1), as the town's table holds them together
    bool          decided[coop::kMaxPlayers] = {};       // coop-joinload (daytrans2's owed item): whether each player's watch is settled
    int           map = -1;                              // ...the town it runs in
    sceVu0FVECTOR from_pos = {};                         // the world camera as it began (the game's walk camera, as retail's RunEvent)
    sceVu0FVECTOR from_ref = {};
    sceVu0FVECTOR own_pos[coop::kMaxPlayers] = {};       // each watcher's own camera as it began
    sceVu0FVECTOR own_ref[coop::kMaxPlayers] = {};
    sceVu0FVECTOR body_from[coop::kMaxPlayers] = {};     // each player's body's place as it began (its test line: a watcher stands)
    bool          had_body[coop::kMaxPlayers] = {};
    bool          kept[10] = {};                         // villagers left as they were by its load (in a talk then)
    bool          late[10] = {};                         // ...still owed their new period's model and place
    float         clock_from = 0.0f;                     // coop-daytrans2: the clock as it began (its line: it stood, or ran)
    int           held = 0;                              // ...its steps with the world held (every player in a pause state)
};

World g_world;
// coop-mainreds (Jep 11-28): the slot's sum leaves out its cameras' points (from_pos/from_ref: this copy's walk camera as it began;
// own_pos/own_ref: each watcher's own camera on this copy), and the world camera below is summed by nothing: every camera is each
// copy's own and out of the checksum (coop-wave3), and these are copied from them as the slot starts. Summed as bytes they parted a
// copy whose own cameras stood elsewhere (soak3 seed 1000: player 3's copy, back in with its own Georama open, OUT OF SYNC at the
// change's first checksum). DC_COOP_MUTATE=world_cameras_summed (twin): its raw bytes and the camera's, as before.
std::uint32_t WorldSum(int) {
    const World     &w = g_world;
    coop::state::Fnv sum;

    if (Mutated("world_cameras_summed") && w.on) { // (while it runs: a state file's saved sum is the same either way)
        sum.Bytes(&w, sizeof w);
        return sum.value;
    }
    sum.Add(w.on), sum.Add(w.tick), sum.Add(w.steps), sum.Add(w.camera_made), sum.Add(w.viewer), sum.Add(w.decided), sum.Add(w.map);
    sum.Add(w.body_from), sum.Add(w.had_body), sum.Add(w.kept), sum.Add(w.late), sum.Add(w.clock_from), sum.Add(w.held);
    return sum.value;
}
COOP_SHARED_SUM(g_world, WorldSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes it as at boot (AsBooted)");
int   g_dt_frames_shown = 0; // (this copy's draw counts: the tests' lines; out of the state set)
COOP_LOCAL(g_dt_frames_shown, "this copy's draw counts (a test's line)");
int   g_dt_frames_hidden = 0;
COOP_LOCAL(g_dt_frames_hidden, "this copy's draw counts (a test's line)");
int   g_dt_frames_view = 0;
COOP_LOCAL(g_dt_frames_view, "this copy's draw counts (a test's line)");
alignas(16) unsigned char g_world_bytes[kSlotBytes] = {};
COOP_SHARED(g_world_bytes);
alignas(16) unsigned char g_world_camera[sizeof(CCameraFollow)];
// (a camera: carried by the set, summed by nothing: WorldSum above)
COOP_SHARED_UNSUMMED(g_world_camera, COOP_IMAGE_ONLY, "a camera is each copy's own view; carried with g_world's camera_made, which says it is made");
alignas(16) unsigned char g_view_camera[sizeof(CCameraFollow)];
COOP_LOCAL(g_view_camera, "a watcher's view camera made from this copy's camera (draw only)");
bool               g_view_camera_made = false;
COOP_LOCAL(g_view_camera_made, "a watcher's view camera made from this copy's camera (draw only)");
bool               g_world_in = false; // inside its step
COOP_SHARED(g_world_in);
bool               g_world_loaded = false; // a villager loaded in that step (its _LOAD_VILLAGER)
COOP_SHARED(g_world_loaded);
int                g_late_index = -1;  // the villager loaded or placed late now (the others left as they are)
COOP_SHARED(g_late_index);
const unsigned char *g_span_from[10] = {};
const unsigned char *g_span_to[10] = {};
// coop-readylast (Jep 11-28): where this copy's own arena holds each villager's data (EdLoadVillager's addresses, read back by PastSpans
// for a late or kept load), raw pointers summed as state since R2's step 2: a copy whose own load put a villager there and a copy
// that never loaded it (his town under his held arrival; her catch-up's load of it) parted on them (test_arrivals' his arrival
// before her hello, OUT OF SYNC at 120/180). Carried as bytes still (as before), summed as nothing.
COOP_SHARED_UNSUMMED(g_span_from, COOP_IMAGE_ONLY, "where the carried arena holds each villager's data: which a copy loaded is its own history");
COOP_SHARED_UNSUMMED(g_span_to, COOP_IMAGE_ONLY, "where the carried arena holds each villager's data: which a copy loaded is its own history");

CCameraFollow *WorldCamera() {
    return std::launder(reinterpret_cast<CCameraFollow *>(g_world_camera));
}

// This copy's own player index (0 up), a player's number from their index (the lines), and player n's (1 up) index on this copy, or -1:
// together every copy steps the town's players by their table index; apart a copy is one player, the game's (index 0), the link down.
// coop-joinload: this copy's own player number (1 up): the link's while together; else (apart, or alone after every other copy's Leave,
// when the link's is 0) its role, as apart. Before, alone it was 0: the watcher here lost its own scene (drawn out of sight: x-town-daytrans-drop,
// 11-12: "shown 31 frames, out of sight 319" after the Leave).
int OwnNo() {
    const coop::MaybePlayer linked = coop::LinkPlayer();
    const coop::MaybePlayer own = linked.has() && Together() ? linked : NetplayConfigured() ? coop::OwnPlayer() : coop::MaybePlayer(coop::kHost);

    return coop::PlayerToWire(own); // (the slots' records are by number)
}

// The world slot's watchers are kept by player number: this copy's own player's slot in them.
int LocalIndex() {
    return OwnNo() - 1;
}

int IndexPlayer(int k) {
    return k + 1;
}

int IndexOf(int n) {
    if (!Together()) { // (coop-joinload: apart, or alone after a Leave: index 0 is this copy's own player)
        return n == OwnNo() ? 0 : -1;
    }
    return n >= 1 && n <= coop::kMaxPlayers ? n - 1 : -1;
}

// coop-joinload (daytrans2's owed item: a merge or a split under the scene left the world slot's watchers at the wrong index): the player
// number (1 up) of index k on this copy now, 0 none. The world slot keeps its watchers by player number; together the index is the number
// less one, apart index 0 is this copy's own player (IndexOf's other way).
int NoOfIndex(int k) {
    if (!Together()) {
        return k == 0 ? OwnNo() : 0;
    }
    return k >= 0 && k < coop::kMaxPlayers ? k + 1 : 0;
}

// Whether player n (1 up) watches the scene.
bool Watches(int n) {
    return g_world.on && n >= 1 && n <= coop::kMaxPlayers && g_world.viewer[n - 1];
}

// The world slot's bytes exchanged with the live statics (twice puts everything back).
void WorldSwap() {
    for (int i = 0; i < g_range_count; i++) {
        const Range &r = g_ranges[i];
        auto        *live = static_cast<unsigned char *>(r.at);
        auto        *kept = g_world_bytes + r.offset;

        for (std::size_t b = 0; b < r.bytes; b++) {
            std::swap(live[b], kept[b]);
        }
    }
}

// Around the world slot's start, steps and draw: its state live; the step-wide flags an event's step sets put back as the live one left them.
struct WorldIn {
    bool     step;
    CGamePad pad{};
    int      motion_stop, stop_anime, stop_camera, pause;

    explicit WorldIn(bool stepping) : step(stepping) {
        motion_stop = CCharacter::MotionStopFlag;
        stop_anime = CTextureAnime::stop_anime;
        stop_camera = CCamera::StopCamera;
        pause = EdPauseFlag;
        WorldSwap();
        if (step) {
            pad = GamePad;
            pad.AutoRepeatOff();
            PadUpdateFrom(pad, InputPadState{}); // (nobody's pad: the scene asks for none)
            PadUpdateFrom(pad, InputPadState{});
            std::swap(GamePad, pad);
            g_world_in = true;
        }
    }
    ~WorldIn() {
        if (step) {
            g_world_in = false;
            std::swap(GamePad, pad);
        }
        WorldSwap();
        CCharacter::MotionStopFlag = motion_stop;
        CTextureAnime::stop_anime = stop_anime;
        CCamera::StopCamera = stop_camera;
        EdPauseFlag = pause;
    }
    WorldIn(const WorldIn &) = delete;
    WorldIn &operator=(const WorldIn &) = delete;
};

// The villagers in a talk now (every copy alike: the talks' slots).
void KeptNow(bool *kept) {
    for (int i = 0; i < 10; i++) {
        kept[i] = false;
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (const int v = CoopTalkVillager(k); v >= 0) {
            kept[v] = true;
        }
    }
}

// The town's villager buffer as the walk has it (the live one, or the one set aside while a live own event runs on a player's arena).
CDataAlloc2<1> &TownVillagerBuffer() {
    return g_live_own != 0 && g_town_arena ? g_town_buffers.villager : EdVillagerBuffer;
}

void WorldOver(int result) {
    g_world.on = false;
    std::fprintf(stderr, "coop-daytrans: the time of day's event over in its world slot at link tick %lld (%lld ticks, return %d): shown %d frames, out of sight %d here\n",
                 (long long) NetplayLinkTick(), (long long) (NetplayLinkTick() - g_world.tick), result, g_dt_frames_shown, g_dt_frames_hidden);
    // (each player's body: how far it went through the scene; a watcher's is held: it stands)
    // (coop-joinload: by player number, as the slot keeps them; index k is this copy's body, apart or alone index 0 its own player)
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        CCharacter *body = CoopTownPlayerBody(k, nullptr, nullptr);
        const int   n = NoOfIndex(k);

        if (body == nullptr || n < 1 || n > coop::kMaxPlayers || !g_world.had_body[n - 1]) {
            continue;
        }
        sceVu0FVECTOR now;

        body->GetPosition(now);
        std::fprintf(stderr, "coop-daytrans: player %d %s through it: moved %.1f\n", n, g_world.viewer[n - 1] ? "watched" : "skipped it",
                     std::hypot(now[0] - g_world.body_from[n - 1][0], now[2] - g_world.body_from[n - 1][2]));
    }
    // coop-daytrans2: the world through it (retail's event mode stands the clock and the villagers; here while every player is in a pause state)
    std::fprintf(stderr, "coop-daytrans: through it the world held %d of %d ticks; the clock %.4f -> %.4f\n", g_world.held, g_world.steps, g_world.clock_from, NowTime);
    std::printf("coop: time of day event ends (clock %.3f, world slot)\n", NowTime);
    std::fflush(stderr);
}

// A kept villager whose talk has ended: its new period's model (past every villager's data) and place, every copy alike.
void LateVillagers() {
    bool talking[10];

    KeptNow(talking);
    for (int i = 0; i < 10; i++) {
        if (!g_world.late[i] || talking[i]) {
            continue;
        }
        g_world.late[i] = false;

        CDataAlloc2<1> &town = TownVillagerBuffer();
        const int       from = CoopVillagerLoadFrom();
        const int       used_was = town.used;
        int             loaded = 0;

        g_late_index = i;
        if (EdVillagerInfo[i].placed != 0 || EdVillagerInfo[i].name[0] != '\0') {
            town.used = std::max(town.used, from);
            loaded = EdVillagerLoadOne(i, &town);
            EdVillagerPlaceOne(i, pEditGround);
        } else {
            EdVillager[i].Initialize(); // (not in this period: gone as its talk ends)
        }
        g_late_index = -1;
        std::fprintf(stderr, "coop-daytrans: villager %d's talk is over: its new period's %s %s at link tick %lld (buffer %d -> %d of %d)\n", i,
                     EdVillagerInfo[i].name, loaded != 0 ? "loaded and placed" : "not loaded", (long long) NetplayLinkTick(), used_was, town.used, town.limit);
        std::fflush(stderr);
    }
}

// Past the data of the villagers flagged in which (their spans as EdLoadVillager put them), in quads from buffer's base; 0 when none.
int PastSpans(const CDataAlloc2<1> &buffer, const bool *which) {
    int from = 0;

    for (int i = 0; i < 10; i++) {
        if (!which[i] || g_span_to[i] == nullptr || buffer.base == nullptr) {
            continue;
        }
        const std::ptrdiff_t past = (g_span_to[i] - buffer.base + 15) / 16;

        if (past > from && past <= buffer.limit) {
            from = static_cast<int>(past);
        }
    }
    return from;
}

// The world slot's step (every copy, every town tick outdoors together, from the tick's start).
void WorldStep() {
    int            result = 0;
    CDataAlloc2<1> villagers{-1};
    bool           loaded = false;

    KeptNow(g_world.kept);
    {
        WorldIn in(true);

        g_world_loaded = false;
        result = EdEventMode(WorldCamera(), 0);
        WorldCamera()->Step(-1);
        if (CoopTownFadeStepped()) {
            EdFadeStep();
        }
        villagers = EdVillagerBuffer;
        loaded = g_world_loaded;
        g_world_loaded = false;
    }
    g_world.steps++;
    if (loaded) {
        // (its villagers' buffer is the town's from now: the walk's events carve after it, as after retail's 0x84)
        TownVillagerBuffer() = villagers;
        for (int i = 0; i < 10; i++) {
            if (g_world.kept[i]) {
                g_world.late[i] = true;
            }
        }
        std::fprintf(stderr, "coop-daytrans: the villagers of the period loaded at link tick %lld, %d of %d quads used; kept as they were (a talk):", (long long) NetplayLinkTick(),
                     villagers.used, villagers.limit);
        for (int i = 0; i < 10; i++) {
            if (g_world.kept[i]) {
                std::fprintf(stderr, " %d", i);
            }
        }
        std::fprintf(stderr, "\n");
    }
    if (result > 0) {
        WorldOver(result);
    }
}

// Every watcher stands through the scene, as retail's event mode stands its player (their walk held: CoopDayTransHolds).
void WatchersStand() {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        // (k this copy's index of a body; the watcher by its player's number: apart index 0 is this copy's own, coop-joinload)
        const int n = NoOfIndex(k);

        if (!Watches(n)) {
            continue;
        }
        CCharacter *body = CoopTownPlayerBody(k, nullptr, nullptr);

        if (body == nullptr || body->frame == nullptr) {
            continue;
        }
        body->motion_no = 0;
        body->motion_flags = 0;
        body->motion_speed = -1.0f;
        body->SetVelocity(CVector3_f_(0.0f, 0.0f, 0.0f));
        body->Step();
        body->ShadowStep();
        body->ClothStep(0);
    }
}

// Hidden draws: this copy's player does not watch the scene (drawn out of sight: its parts step as they draw).
gfx::TextureHandle g_dt_hidden = gfx::kNullTexture;
COOP_LOCAL(g_dt_hidden, "this copy's render target");
gfx::TextureHandle g_dt_previous = gfx::kNullTexture;
COOP_LOCAL(g_dt_previous, "the render target this copy drew into before");

bool WorldHideBegin() {
    const int k = LocalIndex();

    if (k >= 0 && k < coop::kMaxPlayers && g_world.viewer[k]) {
        return false;
    }
    if (Mutated("daytrans_shown")) { // (twin: on every screen, a busy player's too)
        return false;
    }
    if (g_dt_hidden == gfx::kNullTexture) {
        g_dt_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_dt_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_dt_hidden);
    return true;
}

void WorldHideEnd(bool hidden) {
    if (hidden) {
        gfx::SetRenderTarget(g_dt_previous);
    }
}

// Test hook (DC_COOP_TEST_DAYTRANS_SAY=1, or DC_COOP_DEBUG): a watcher's drawn eye every 10 frames, the vertical share of its look ("up": the
// climb to the sky), and their own camera's eye as the scene began (the shot from their own place: n-time-event).
void DayTransViewSay(const float *eye, const float (*view)[4]) {
    static const bool on = CoopDebug();
    const int         k = LocalIndex();

    if (on && (g_dt_frames_view % 10) == 1 && k >= 0 && k < coop::kMaxPlayers) {
        std::fprintf(stderr, "coop-daytrans: test: player %d watches from eye (%.1f %.1f %.1f) up %.2f, their own camera's eye then (%.1f %.1f %.1f), at link tick %lld\n",
                     IndexPlayer(k), eye[0], eye[1], eye[2], view[1][2], g_world.own_pos[k][0], g_world.own_pos[k][1], g_world.own_pos[k][2], (long long) NetplayLinkTick());
    }
}
} // namespace

#include "coop/coop_eventslots_daytrans.ipp" // (the world slot's hooks (the time of day's scene))
#include "coop/coop_eventslots_clips.ipp" // (the event clips and fishing's models)
#include "coop/coop_eventslots_ponds.ipp" // (the ponds)
    }
}
