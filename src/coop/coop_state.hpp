#pragma once

// coop_state.hpp: the co-op state registry (R2, Jep 11-26; debug\notes\r2-design.md).
//
// One registration per co-op state block, beside the block's code. What a joiner, a resync and a state file get from the co-op
// modules, and what the lockstep's checksum compares of them, is read from this list and nowhere else:
//   - the resync's carried parts (CarriedTake/Put/Hash/Say: the blocks with carried_*),
//   - the state set's extras (SnapExtras: the blocks with extra),
//   - the take hooks (a join's take and a state file's: take), the apply's keep-own and put hooks (before_apply, keep_after,
//     put_after),
//   - the checksum's co-op module parts (SumSlot: the blocks with sum, at their slot).
// Each walk goes in (order, name) order, so a list's order is the blocks' order numbers. A block's hooks touch that block alone,
// so the order between two blocks' hooks of one kind does not matter, but the wire's order (carried parts, extras) and the sum's
// fold order do: those keep the order numbers they had as hand lists (step 1: no behaviour change).
// Class: Shared (both copies must agree: carried and compared), Local (each copy's own: a keep-own hook puts it back after an
// apply), Const (written once, alike everywhere).
// Raw blocks (step 2): COOP_SHARED(var) beside a co-op static puts it in the state set (build\snapregions.py reads these lines
// from the source: the static of that name in that file); COOP_LOCAL(var, "why") and COOP_CONST(var, "why") keep it out. Every
// co-op namespace-scope static is one of the three or listed in build\statelint-baseline.txt, or the build stops (the lint, in
// snapregions.py). One macro a line, the name first. Shared raw blocks are not yet compared by the checksum (step 4).
// Step 3: COOP_CARRIED(var, "block", "why") is a static a joiner gets through that block's take and put (an extra or a carried
// part, registered with COOP_STATE("block", ...)), not as raw bytes: shared, out of the regions. The why says what of it the block
// carries when that is not all of it (a record whose other fields are each copy's own: step 5 splits those). snapregions.py
// refuses one naming no COOP_STATE block.
// DC_COOP_TEST_STATE_LIST=1 (tests): the list said once, at its first use ("coop-state: block ..." lines, then a count).
// DC_COOP_MUTATE=state_drop=<name> (twin; spaces in the name as "_"): that block left out of every walk.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace coop::state {

enum class Class : std::uint8_t { Shared, Local, Const };
enum class TakeFor : std::uint8_t { Join, File }; // a join's (or a merge's) take of the state set, or a state file's
enum Slot : std::uint8_t {
    kSlotNone = 0,
    kSlotBag,   // after the party's status: player 2's bag, the fish pools (in co-op with own bags)
    kSlotMenus, // the co-op menus' glue (with the co-op menus on)
    kSlotTown,  // in a town: its modes, the ponds
    kSlotEvery, // every tick: the in-menu bits, the presentation, the test seats
};

struct Block {
    const char *name = nullptr; // unique; a carried part's name is its wire name (15 characters at most)
    const char *file = nullptr; // __FILE__
    int         order = 0;
    Class       cls = Class::Shared;
    const char *why = nullptr; // Local, Const: the reason
    void       *at = nullptr;   // a raw block: the static (in the state set's regions when Shared)
    std::size_t size = 0;
    const char *carried_by = nullptr; // a COOP_CARRIED static: the block whose take and put carry it (not a region)
    int         count = 0;              // a raw block's array length (its first extent; 0 not an array): one sum each element (step 4)
    // Step 4: a shared raw block holding what is each copy's own beside what the step reads (heap pointers, staging): what the checksum
    // reads of element k (of an array of kMaxPlayers; 0 otherwise) instead of its bytes (COOP_SHARED_SUM).
    std::uint32_t (*sum_raw)(int element) = nullptr;
    // wr-rawarena: a sum_raw block whose every byte is a value the copies share (no heap pointer, no staging: plain values, or addresses in
    // the image), carried by a resync as its bytes as the blocks summed by their bytes are (RawTake; COOP_SHARED_SUM_CARRIED).
    bool carry_bytes = false;
    // A COOP_SHARED block whose type may hold padding (has_unique_object_representations false): copies the whole block (size bytes)
    // from at into to (aligned for it) with its padding zeroed, so the raw sum reads value bits only (pt6-resync, Jep's playtest 6: a
    // struct built on the stack and copied whole carried each copy's own stack bytes in its padding, which the sum read: a desync no
    // resync could mend). nullptr: every byte is a value's.
    void (*unpadded)(const void *at, void *to) = nullptr;

    // The resync's carried part: its hash (read by the checksum's stage 1), its bytes out and in.
    std::uint32_t (*carried_hash)() = nullptr;
    void (*carried_take)(std::vector<unsigned char> &out) = nullptr;
    void (*carried_put)(const unsigned char *data, std::size_t size) = nullptr;

    // The state set's extra: its id on the wire and its bytes (nullptr: not carried this time).
    std::uint64_t extra_id = 0;
    unsigned char *(*extra)(std::size_t *size) = nullptr;

    // Before a take; around an apply: keep-own before and right after the set's bytes land, then the put (applied: the set read).
    void (*take)(TakeFor kind) = nullptr;
    void (*before_apply)() = nullptr;
    void (*keep_after)() = nullptr;
    void (*put_after)(bool applied) = nullptr;

    // The checksum: at slot, when sum_when (or always), sum() is folded in and kept in *part (the desync report's field).
    Slot slot = kSlotNone;
    bool (*sum_when)() = nullptr;
    std::uint32_t (*sum)() = nullptr;
    std::uint32_t *part = nullptr;
};

struct Reg {
    explicit Reg(const Block &block);
};

// Every block, in (order, name) order, those a twin dropped left out.
const std::vector<const Block *> &Blocks();

// Folds the checksum's parts of slot into value (FNV-1a over each part's 32 bits, as the hand list did).
void SumSlot(std::uint32_t &value, Slot slot);

void BeforeTake(TakeFor kind);
void BeforeApply();
void KeepAfter();
void PutAfter(bool applied);

// Once a state set is read: every shared raw block is a region of this copy's .snapregions (holds: SnapshotStateHolds), else a
// "coop-state: LINT:" line (the source scan that put it there and the registration disagree).
void CheckRaw(bool (*holds)(const void *pointer));

// Step 4's measure (DC_COOP_TEST_REGISTRY_SUMS=1, tests): at a checksum tick, every shared raw block's FNV-1a, one an element for an
// array of kMaxPlayers ("g_bodies[3]"), on one line, so the copies' lines can be set side by side (debug/build/rawsums.py): the
// blocks that part while the checksum agrees are the ones step 4 must sum or make COOP_LOCAL. Once a tick.
void SayRawSums(long long tick, int player);
// Tests (DC_COOP_TEST_REGISTRY_DUMP=<name>+<name>...): at a checksum tick, those raw blocks' bytes in hex (64 KB at most), so two
// copies' lines name the byte (the field) a parting block differs at.
void SayRawBytes(long long tick, int player);

// Step 4: the checksum's registry part, folded after kSlotEvery: every shared raw block (a COOP_SHARED static: not a carried one,
// whose block sums it), one sum an element of an array of kMaxPlayers (every player's slot, players 1-6 alike), its bytes' FNV-1a or
// its sum_raw. Blocks over 64 KB an element without a sum_raw are not read (the eventslots arenas: their live ranges, a later
// step). Each sum is kept in parts[] (max of them), so an OUT OF SYNC can name the block (SayRawParts); returns how many.
// DC_COOP_MUTATE=registry_skip_sum=<name> (twin): that block left out of the sum.
// coop-desyncreg (fishdesync, 12-05: a desync's files named the entry whose sum parted, never its bytes, so Jep reran with a test switch):
// held (not null): every summed entry's value bytes (the bytes its sum reads, padding zeroed; an element over 64 KB, a big arena's, left
// out) in the walk's order, in the same walk; taken at each check into the checksum's ring, so a desync's reg file (RawHeldFile) has them.
std::size_t SumRaw(std::uint32_t &value, std::uint32_t *parts, std::size_t max, std::vector<unsigned char> *held = nullptr);
// The parts SumRaw kept, named ("coop_core.cpp:g_bodies[3]=..."), on one line (both copies say theirs at a desync).
void SayRawParts(const char *what, long long tick, const std::uint32_t *parts, std::size_t count);
// coop-desyncreg: one check's held bytes and parts as a desync's reg file (netplay-desync-reg-p<player>-<tick>.bin): "DCREG1\0\0", the
// entries' count (u32), then each entry: its name (64 bytes, "coop_core.cpp:g_bodies[3]"), its sum (u32), its own-bytes flag (u32: 1 for
// a block summed by its sum_raw, whose other bytes are each copy's own), its size (u32) and its bytes. debug\qa\netplay\diffreg.py sets
// two copies' files side by side: the entries whose sums differ, and their differing bytes.
void RawHeldFile(const std::vector<unsigned char> &held, const std::uint32_t *parts, std::size_t count, std::vector<unsigned char> &file);
// Test hook (DC_COOP_TEST_REGISTRY_POKE=<name>@<tick>, on one copy): at that tick's checksum this copy alone flips the first byte of
// that shared raw block (a block summed by its bytes), once, so the compare parts on it alone (test_stateregistry's step 4 case).
// "<name>@down": at this copy's link going down instead (called with tick -2): the copy's play alone moved the block on, as a
// rejoining new copy finds it (test_playseatfree's DCO-554).
// "<name>@replay": at this copy's catch-up replay's first compared tick (called with tick -4; coop-replayreg).
void TestPokeRaw(long long tick);
// wr-resync (week review 12-02, bandaid 4: DCO-656's class): a resync carried the save, the bags and the carried parts, never a shared raw
// block the checksum sums, so one the reload and the session reset do not make again stayed as each copy had it (78 of 124 in a town
// resync, test_stateregistry's poke row), and a desync of one of them came back at every compare: a resync loop. RawTake appends every
// shared raw block summed by its bytes (name, size, bytes; the host's as it takes the resync's state); RawPut writes them back on every
// copy as it takes that state (TakeState, before the session reset and the reload, which make theirs again from alike values).
// DC_NETPLAY_MUTATE=resync_raw_off (twin): none carried, as before.
void RawTake(std::vector<unsigned char> &out);
void RawPut(const unsigned char *data, std::size_t size);
// pt0305: the carried blocks (COOP_SHARED_SUM(var, fn, carried)) as the carried part "carried blocks": every start that carries the
// carried parts (a resync, the split window's preload, a catch-up's checkpoint) carries them, and the alike start's digest sums them.
std::uint32_t CarriedBlocksHash();
void          CarriedBlocksTake(std::vector<unsigned char> &out);
void          CarriedBlocksPut(const unsigned char *data, std::size_t size);

// A sum_raw's hash: FNV-1a over each field it adds (field by field: no padding read).
struct Fnv {
    std::uint32_t value = 2166136261u;
    void          Bytes(const void *data, std::size_t size) {
        for (std::size_t i = 0; i < size; i++) {
            value = (value ^ static_cast<const unsigned char *>(data)[i]) * 16777619u;
        }
    }
    template <class T> void Add(const T &field) {
        static_assert(std::is_trivially_copyable_v<T>);
        Bytes(&field, sizeof field);
    }
    // R2 5d batch 2 (Jep 11-28): bytes holding game objects (a camera, the fishing set, a message window) whose pointers are no
    // meaning the copies share by their value: each aligned word that points into a global or an arena block is summed by that
    // place's name and its offset in it (SnapshotStatePlace), one into the rest of the image (code, a vtable, a constant) by its
    // kind alone, everything else as bytes. So the sum stays across builds (any static added moves the image and its arenas) and
    // two copies agree while what they point at is one place.
    void Placed(const void *data, std::size_t size);
};

// A COOP_SHARED block's unpadded copy (Block::unpadded): its bytes into to, then its padding zeroed (clang's __builtin_clear_padding
// knows the type's layout: nested structs, member arrays, a bool before a float). A type whose every byte is a value's needs none.
// Element by element: given an array type itself, clang 23's builtin clears nothing (seen: a ForestSpot[6] kept all its padding).
template <class T> void Unpadded(const void *at, void *to) {
    using Element = std::remove_all_extents_t<T>;

    std::memcpy(to, at, sizeof(T));
    for (std::size_t i = 0; i < sizeof(T) / sizeof(Element); i++) {
        __builtin_clear_padding(static_cast<Element *>(to) + i);
    }
}
template <class T> constexpr void (*UnpaddedFor())(const void *, void *) {
    if constexpr (std::has_unique_object_representations_v<std::remove_all_extents_t<T>>) {
        return nullptr;
    } else {
        return &Unpadded<T>;
    }
}

} // namespace coop::state

#define COOP_STATE_CAT2(a, b) a##b
#define COOP_STATE_CAT(a, b) COOP_STATE_CAT2(a, b)
// One block: COOP_STATE("name", .order = 10, .carried_hash = ...): the fields in Block's order (designated initializers).
#define COOP_STATE(block_name, ...)                                                                                                \
    static const ::coop::state::Reg COOP_STATE_CAT(coop_state_reg_, __LINE__) {                                                   \
        ::coop::state::Block { .name = block_name, .file = __FILE__, __VA_ARGS__ }                                                   \
    }

// A co-op static's class (one a line, after its definition, in its namespace; the name as the source names it).
#define COOP_SHARED(var)                                                                                                       \
    static_assert(std::is_trivially_copyable_v<std::remove_all_extents_t<decltype(var)>>, #var ": the state set copies it as bytes"); \
    static_assert(!std::is_pointer_v<std::remove_all_extents_t<decltype(var)>>,                                                   \
                  #var ": an address summed as raw bytes (R2 5d): sum its meaning (COOP_SHARED_SUM) or make it COOP_LOCAL");          \
    COOP_STATE(#var, .order = 1000, .at = (void *) &(var), .size = sizeof(var), .count = (int) std::extent_v<decltype(var)>,      \
               .unpadded = ::coop::state::UnpaddedFor<decltype(var)>())
// A shared raw block the checksum reads through fn (std::uint32_t fn(int element)): its other bytes are each copy's own (heap
// pointers, staging), carried by the set all the same (their keep-own hooks put them back).
#define COOP_SHARED_SUM(var, fn, ...)                                                                                             \
    static_assert(std::is_trivially_copyable_v<std::remove_all_extents_t<decltype(var)>>, #var ": the state set copies it as bytes"); \
    COOP_STATE(#var, .order = 1000, .at = (void *) &(var), .size = sizeof(var), .count = (int) std::extent_v<decltype(var)>, .sum_raw = fn, \
               .carry_bytes = sizeof(#__VA_ARGS__) > 1)
// (COOP_SHARED_SUM(var, fn, carried): a third word sets carry_bytes, wr-rawarena)
#define COOP_CARRIED(var, block, reason)                                                                                       \
    COOP_STATE(#var, .order = 1000, .why = reason, .at = (void *) &(var), .size = sizeof(var), .carried_by = block)
#define COOP_LOCAL(var, reason) COOP_STATE(#var, .order = 1000, .cls = ::coop::state::Class::Local, .why = reason, .at = (void *) &(var), .size = sizeof(var))
// coop-statics: a changing function-local static is in no state set, so it may hold nothing the step reads of play: it is written
// COOP_LOCAL_FN(kind) static ..., its kind why this copy keeps it alone (play state is a namespace-scope static with COOP_SHARED instead):
//   log    said once, or counts for a log line            test   a test hook's own progress
//   draw   what this copy shows or plays (a frame's look)  own    this copy's own pad, picture, sound, link or files
//   cache  a buffer, or made again from the same data      twin   a DC_*_MUTATE twin's old way
// debug\build\replaylint.py refuses one without it.
#define COOP_LOCAL_FN(kind)
#define COOP_CONST(var, reason) COOP_STATE(#var, .order = 1000, .cls = ::coop::state::Class::Const, .why = reason, .at = (void *) &(var), .size = sizeof(var))
