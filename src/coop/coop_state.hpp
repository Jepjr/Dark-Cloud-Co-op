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
#include <string_view>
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

// v04-addrcheck: a pointer field of a COOP_SHARED_SUM block's element: its offset in the element and its name (the compiler's).
struct PointerField {
    std::size_t offset = 0;
    const char *name = "";
};

struct Block {
    const char *name = nullptr; // unique; a carried part's name is its wire name (15 characters at most)
    const char *file = nullptr; // __BASE_FILE__: the translation unit, so a block in a .ipp part keeps its .cpp's name (Jep, v0.4 item 10)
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
    // v04-addrcheck (netreview2 row 6: mainred4c put the bodies' own buffers back after a put that loaded into the sender's): a sum_raw
    // block holds each copy's own addresses beside the shared values, so every one names who puts this copy's back after an apply: the
    // block whose keep-own hook does it (COOP_KEPT_BY("name"), a block with before_apply or keep_after: else the game stops at its first
    // walk), or kImageOnly (COOP_IMAGE_ONLY: its addresses lie in the image or the state set's arenas alone, alike on every copy). A
    // carried one (carry_bytes: a resync puts its bytes whole, no keep-own) must be kImageOnly. Dev builds test it after each apply
    // (AddrBefore, AddrCheck).
    const char *own = nullptr;
    // ...and, in dev builds (DCO_QA_STAMP), its element type's pointer fields as the compiler knows them (PointerFieldsOf: their offsets
    // and names), which AddrCheck tests. nullptr in a published build.
    void (*pointer_fields)(std::vector<PointerField> &out) = nullptr;
    // v04-carrylint: a sum_raw block's fourth word as written: carried, or what makes it alike on every copy after a resync.
    const char *remade = nullptr;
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

inline constexpr char kImageOnly[] = "addresses in the image only";

// v04-carrylint (g_body_shots, 12-08: a summed block added that no resync carried and no reset emptied parted every compare after a
// resync): a COOP_SHARED_SUM's fourth word is carried (a resync puts its bytes whole) or a string naming what makes it alike on every
// copy after a resync (the reset that empties it and where, the part that carries it, or that its sum reads nothing). Refused at
// compile time without one.
constexpr bool CarryWord(std::string_view word) {
    return word == "carried";
}
constexpr bool CarryNamed(std::string_view word) {
    return CarryWord(word) || (word.size() >= 22 && word.front() == '"' && word.back() == '"');
}

#ifdef DCO_QA_STAMP
bool InImage(const void *pointer); // (SnapshotInImage)

// The pointer fields of T's element type, found by the compiler (clang's __builtin_dump_struct, nested records and bases too): a probe
// element whose every 8-byte word holds a marker of its own offset is dumped, and each pointer-typed field's value (a marker) names its
// offset; the field's name is the last string the dump gave before it that lies in the image (the compiler's literals). A field the dump
// cannot print it gives by its address (not a marker: left out), so arrays inside a record are not read. A pointer element (an array of
// pointers) is one field at 0.
constexpr std::uint64_t kPointerMark = 0x00007f0000000000ull;
struct PointerProbe {
    std::vector<PointerField> *out;
    const unsigned char       *probe = nullptr; // (the probe element: a record the dump gives by its address lies in it)
    std::size_t                size = 0;
    int                        depth = 0;
    const char                *label = "";

    // (the dump's literals come as char arrays or char pointers: a label when in the image; a char-like pointer holding a marker is a
    // pointer field all the same: the dump may hand a u_char * as a string)
    template <class ProbeArg> void One(const ProbeArg &value_in) {
        if constexpr (std::is_array_v<ProbeArg> && std::is_same_v<std::remove_cv_t<std::remove_extent_t<ProbeArg>>, char>) {
            if (InImage(value_in)) {
                label = value_in;
            }
        } else if constexpr (std::is_class_v<ProbeArg>) {
            // (a member record given by value, as one with constructors may be: a copy of the probe's bytes, so its pointer fields still
            // hold their markers, by their offsets in the element)
            if (depth < 4) {
                PointerProbe inner{out, probe, size, depth + 1};

                __builtin_dump_struct(&value_in, inner);
            }
        } else if constexpr (std::is_pointer_v<ProbeArg>) {
            using Pointee = std::remove_cv_t<std::remove_pointer_t<ProbeArg>>;
            const auto value = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(value_in));
            const auto from = reinterpret_cast<std::uintptr_t>(probe);

            if ((value & ~0xffffffffffull) == kPointerMark) {
                out->push_back({static_cast<std::size_t>(value & 0xffffffffffull), label});
            } else if constexpr (std::is_class_v<Pointee>) {
                // (a member record the dump cannot print, given by its address: in the probe, so dumped there in turn)
                if (depth < 4 && value >= from && value + sizeof(Pointee) <= from + size) {
                    PointerProbe inner{out, probe, size, depth + 1};

                    __builtin_dump_struct(value_in, inner);
                }
            } else if constexpr (std::is_same_v<Pointee, char>) {
                if (InImage(value_in)) {
                    label = value_in;
                }
            }
        }
    }
    template <class... ProbeArgs> void operator()(const char *, const ProbeArgs &...values) { // (the format itself is no label)
        (One(values), ...);
    }
};
template <class T> void PointerFieldsOf(std::vector<PointerField> &out) {
    using Element = std::remove_all_extents_t<T>;

    if constexpr (std::is_pointer_v<Element>) {
        out.push_back({0, ""});
    } else if constexpr (std::is_class_v<Element>) {
        alignas(Element) unsigned char probe[sizeof(Element)] = {};

        for (std::size_t i = 0; i + 8 <= sizeof(Element); i += 8) {
            const std::uint64_t mark = kPointerMark | i;

            std::memcpy(probe + i, &mark, sizeof mark);
        }
        PointerProbe visit{&out, probe, sizeof probe};

        __builtin_dump_struct(reinterpret_cast<const Element *>(probe), visit);
    }
}
#define COOP_POINTER_FIELDS(var) , .pointer_fields = &::coop::state::PointerFieldsOf<decltype(var)>
#else
#define COOP_POINTER_FIELDS(var)
#endif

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

// v04-addrcheck, dev builds alone (DCO_QA_STAMP; a published build has none of it, the calls empty): AddrBefore keeps every COOP_SHARED_SUM
// block's bytes as an apply begins; AddrCheck(what), once the keep-own hooks ran and before any put, tests every pointer field of them
// (Block::pointer_fields): it must be null or lie in this copy's image or arenas, or, in a block with a keeper (COOP_KEPT_BY), be this
// copy's own as it was before the apply. Anything else is another copy's address left in (mainred4c's class) or a heap address in a block
// declared image-only: "coop-state: assertion failed: wrong address after <what>: <file>:<block>[k] +0x<offset> (<field>) ..." stops the
// copy. (Only typed pointers: the game objects kept as raw bytes, the fishing set and the cameras, are not read; the checksum's Placed sum
// parts the copies on a pointer of theirs into no shared place.) Test hook DC_COOP_TEST_ADDR_WRONG=<block> (once, on the copy that sets
// it): a heap address of this copy written into that block's first pointer field before the test, named (without "assertion failed":
// play goes on) and put back; DC_COOP_TEST_ADDR_SAY=1: every wrong one named so, play going on (a row reads them). DC_COOP_MUTATE=
// addr_check_off (twin): no test. written (a resync's raw put): only the blocks the apply wrote are tested; a block it never wrote
// holds this copy's own bytes still, which its own reset mends later (v04 stateregistry rows: their poked g_parked_alloc, reset by the
// session reset after the put, read as a wrong address). DC_COOP_MUTATE=addr_check_unwritten (twin): every block, as before.
#ifdef DCO_QA_STAMP
void AddrBefore();
void AddrCheck(const char *what, const std::vector<const Block *> *written = nullptr);
#else
inline void AddrBefore() {}
inline void AddrCheck(const char *, const std::vector<const Block *> * = nullptr) {}
#endif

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

// v04-carrylint: the sum of a block named unsummed (COOP_SHARED_UNSUMMED): nothing of it is read (the empty sum's value, as its own
// empty function gave before).
inline std::uint32_t NoSum(int) {
    return Fnv{}.value;
}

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
        ::coop::state::Block { .name = block_name, .file = __BASE_FILE__, __VA_ARGS__ }                                           \
    }

// A co-op static's class (one a line, after its definition, in its namespace; the name as the source names it).
#define COOP_SHARED(var)                                                                                                       \
    static_assert(std::is_trivially_copyable_v<std::remove_all_extents_t<decltype(var)>>, #var ": the state set copies it as bytes"); \
    static_assert(!std::is_pointer_v<std::remove_all_extents_t<decltype(var)>>,                                                   \
                  #var ": an address summed as raw bytes (R2 5d): sum its meaning (COOP_SHARED_SUM) or make it COOP_LOCAL");          \
    COOP_STATE(#var, .order = 1000, .at = (void *) &(var), .size = sizeof(var), .count = (int) std::extent_v<decltype(var)>,      \
               .unpadded = ::coop::state::UnpaddedFor<decltype(var)>())
// A shared raw block the checksum reads through fn (std::uint32_t fn(int element)): its other bytes are each copy's own (heap
// pointers, staging), carried by the set all the same (their keep-own hooks put them back). keeper (v04-addrcheck, required): who puts
// this copy's own addresses back after an apply: COOP_KEPT_BY("block") or COOP_IMAGE_ONLY (Block::own).
#define COOP_SHARED_SUM(var, fn, keeper, carry)                                                                                   \
    static_assert(::coop::state::CarryNamed(#carry), #var ": a summed shared block a resync does not carry names what makes it alike after one: carried, or \"<the reset or part, 20+ characters>\""); \
    static_assert(std::is_trivially_copyable_v<std::remove_all_extents_t<decltype(var)>>, #var ": the state set copies it as bytes"); \
    COOP_STATE(#var, .order = 1000, .at = (void *) &(var), .size = sizeof(var), .count = (int) std::extent_v<decltype(var)>, .sum_raw = fn, \
               .carry_bytes = ::coop::state::CarryWord(#carry), .own = keeper COOP_POINTER_FIELDS(var), .remade = #carry)
// (the fourth word: carried sets carry_bytes, wr-rawarena; else the reason, v04-carrylint)
// A shared raw block the set carries and no sum reads (each copy's own addresses or camera, needed beside shared state): its reason. A
// COOP_SHARED_SUM whose function reads nothing is refused by the registry rows' poke (test_stateregistry: assertion failed).
#define COOP_SHARED_UNSUMMED(var, keeper, why) COOP_SHARED_SUM(var, ::coop::state::NoSum, keeper, why)
#define COOP_KEPT_BY(block) block
#define COOP_IMAGE_ONLY ::coop::state::kImageOnly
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
