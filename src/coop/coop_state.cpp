// coop_state.cpp: the co-op state registry's list and its walks (R2, Jep 11-26; coop_state.hpp).

#include "coop/coop_state.hpp"

#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/snapshot.hpp" // wr-rawarena: SnapshotPack

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

bool SnapshotStatePlace(const void *pointer, std::uint32_t &name, std::uint64_t &offset);
bool SnapshotInImage(const void *pointer);
void SnapshotStatePlaceNewSum();
bool SnapshotImageOrArena(const void *pointer);

namespace coop::state {

void Fnv::Placed(const void *data, std::size_t size) {
    const auto *at = static_cast<const unsigned char *>(data);
    std::size_t i = 0;

    SnapshotStatePlaceNewSum();
    for (; i < size && reinterpret_cast<std::uintptr_t>(at + i) % 8 != 0; i++) {
        Bytes(at + i, 1);
    }
    for (; i + 8 <= size; i += 8) {
        std::uint64_t word;
        std::uint32_t name = 0;
        std::uint64_t offset = 0;

        std::memcpy(&word, at + i, sizeof word);
        const void *pointer = reinterpret_cast<const void *>(static_cast<std::uintptr_t>(word));
        const bool  could = word >= 0x10000 && word < (std::uint64_t{1} << 47); // (a user-space address; floats and small counts are not)

        if (could && SnapshotStatePlace(pointer, name, offset)) {
            Add('P'), Add(name), Add(offset);
        } else if (could && SnapshotInImage(pointer)) {
            Add('C');
        } else {
            Add(word);
        }
    }
    Bytes(at + i, size - i);
}

} // namespace coop::state

namespace coop::state {
namespace {

std::vector<Block> &All() {
    COOP_LOCAL_FN(cache) static std::vector<Block> all;
    return all;
}

const char *ClassName(Class cls) {
    return cls == Class::Shared ? "shared" : cls == Class::Local ? "local" : "const";
}

struct Sorted {
    std::vector<const Block *> blocks;
    std::vector<std::string>   twins; // "state_drop=<name>", spaces as "_"
};

// Built at the first walk (every registration ran at static init, before main). Two blocks of one name stop the game: a list
// that named a block twice would carry or sum it twice.
const Sorted &AllSorted() {
    static const Sorted sorted = [] {
        Sorted out;

        for (const Block &block : All()) {
            out.blocks.push_back(&block);
        }
        std::sort(out.blocks.begin(), out.blocks.end(), [](const Block *a, const Block *b) {
            return a->order != b->order ? a->order < b->order : std::strcmp(a->name, b->name) < 0;
        });
        for (std::size_t i = 0; i < out.blocks.size(); i++) {
            for (std::size_t j = 0; j < i; j++) {
                // (raw blocks are named as their static: two files' statics may share a name, never one file's)
                const bool raw = out.blocks[i]->at != nullptr && out.blocks[j]->at != nullptr;

                if (std::strcmp(out.blocks[i]->name, out.blocks[j]->name) == 0 && (!raw || std::strcmp(out.blocks[i]->file, out.blocks[j]->file) == 0)) {
                    std::fprintf(stderr, "coop-state: LINT: two blocks named \"%s\" (%s, %s)\n", out.blocks[i]->name, out.blocks[j]->file,
                                 out.blocks[i]->file);
                    std::abort();
                }
            }
            std::string twin = std::string("state_drop=") + out.blocks[i]->name;

            std::replace(twin.begin(), twin.end(), ' ', '_');
            out.twins.push_back(twin);
        }
        // (step 3: a carried static's block carries it with the state set: an extra. coop-storyresync: "ready" was a resync's carried
        // part alone, its statics out of the set's regions, and a catch-up (by the set since coop-catchupone) dropped them: a carried
        // part alone does not reach a copy that takes a set.)
        for (const Block *b : out.blocks) {
            const auto by = b->carried_by == nullptr ? out.blocks.end() : std::find_if(out.blocks.begin(), out.blocks.end(), [b](const Block *o) {
                return o->at == nullptr && std::strcmp(o->name, b->carried_by) == 0 && o->extra != nullptr;
            });

            if (b->carried_by != nullptr && by == out.blocks.end()) {
                std::fprintf(stderr, "coop-state: LINT: %s (%s) is carried by \"%s\", which is no state set extra (a resync's carried part alone misses a catch-up)\n",
                             b->name, b->file, b->carried_by);
            }
        }
        for (const Block *b : out.blocks) { // (v04-addrcheck: a sum_raw block names who keeps this copy's own addresses: Block::own)
            if (b->sum_raw == nullptr || b->at == nullptr) {
                continue;
            }
            const bool image_only = b->own != nullptr && std::strcmp(b->own, kImageOnly) == 0;
            const auto keeper = b->own == nullptr || image_only ? out.blocks.end() : std::find_if(out.blocks.begin(), out.blocks.end(), [b](const Block *o) {
                return o->at == nullptr && std::strcmp(o->name, b->own) == 0 && (o->before_apply != nullptr || o->keep_after != nullptr);
            });

            if (b->own == nullptr || (!image_only && keeper == out.blocks.end()) || (b->carry_bytes && !image_only)) {
                std::fprintf(stderr, "coop-state: LINT: %s (%s) keeps its own addresses by \"%s\", which is %s\n", b->name, b->file, b->own != nullptr ? b->own : "",
                             b->carry_bytes && !image_only ? "no way for a carried block (a resync puts its bytes whole): COOP_IMAGE_ONLY"
                                                           : "no block with a keep-own hook, nor COOP_IMAGE_ONLY");
                std::abort();
            }
        }
        if (TestEnv("DC_COOP_TEST_STATE_LIST") != nullptr) {
            std::size_t said = 0, statics = 0;

            for (std::size_t i = 0; i < out.blocks.size(); i++) {
                const Block *b = out.blocks[i];
                const char  *file = b->file;

                if (coop::Mutated(out.twins[i].c_str())) { // (the list as the walks see it: a twin's drop left out)
                    std::fprintf(stderr, "coop-state: test: block \"%s\" left out of the registry (%s)\n", b->name, out.twins[i].c_str());
                    continue;
                }
                said++;

                for (const char *c = b->file; *c != '\0'; c++) {
                    if (*c == '/' || *c == '\\') {
                        file = c + 1;
                    }
                }
                if (b->at != nullptr) { // a static (step 2): a line of its own, named with its file (two files' statics may share a name)
                    statics++;
                    std::fprintf(stderr, "coop-state: static %s %s:%s %zu bytes%s%s\n", b->carried_by != nullptr ? "carried" : ClassName(b->cls), file, b->name, b->size,
                                 b->carried_by != nullptr ? " by " : "", b->carried_by != nullptr ? b->carried_by : "");
                    continue;
                }
                std::fprintf(stderr, "coop-state: block %d \"%s\" %s %s: carried %d extra %llx take %d keep %d put %d sum %d\n", b->order, b->name,
                             ClassName(b->cls), file, b->carried_take != nullptr ? 1 : 0, (unsigned long long) b->extra_id, b->take != nullptr ? 1 : 0,
                             b->before_apply != nullptr || b->keep_after != nullptr ? 1 : 0, b->put_after != nullptr ? 1 : 0, (int) b->slot);
            }
            std::fprintf(stderr, "coop-state: %zu blocks, %zu statics\n", said - statics, statics);
        }
        return out;
    }();
    return sorted;
}

} // namespace

Reg::Reg(const Block &block) {
    All().push_back(block);
}

// (a twin's drop read at each walk: a warm pair's next job may name another)
const std::vector<const Block *> &Blocks() {
    COOP_LOCAL_FN(cache) static std::vector<const Block *> live;
    const Sorted                     &all = AllSorted();

    live.clear();
    for (std::size_t i = 0; i < all.blocks.size(); i++) {
        if (!coop::Mutated(all.twins[i].c_str())) {
            live.push_back(all.blocks[i]);
        }
    }
    return live;
}

void SumSlot(std::uint32_t &value, Slot slot) {
    for (const Block *b : Blocks()) {
        if (b->slot != slot || b->sum == nullptr || (b->sum_when != nullptr && !b->sum_when())) {
            continue;
        }
        const std::uint32_t one = b->sum();

        if (b->part != nullptr) {
            *b->part = one;
        }
        const auto *bytes = reinterpret_cast<const unsigned char *>(&one);

        for (std::size_t i = 0; i < sizeof one; i++) {
            value = (value ^ bytes[i]) * 16777619u;
        }
    }
}

void CheckRaw(bool (*holds)(const void *pointer)) {
    COOP_LOCAL_FN(own) static bool checked = false;
    std::size_t raw = 0, bad = 0;

    if (checked) {
        return;
    }
    checked = true;
    for (const Block *b : AllSorted().blocks) {
        if (b->at == nullptr || b->cls != Class::Shared || b->carried_by != nullptr) { // (a carried static goes by its block, not a region)
            continue;
        }
        raw++;
        if (!holds(b->at)) {
            bad++;
            std::fprintf(stderr, "coop-state: LINT: the shared static %s (%s, %zu bytes) is not in this copy's state set (.snapregions)\n", b->name, b->file,
                         b->size);
        }
    }
    std::fprintf(stderr, "coop-state: %zu shared statics in the state set's regions, %zu not\n", raw - bad, bad);
}

void BeforeTake(TakeFor kind) {
    for (const Block *b : Blocks()) {
        if (b->take != nullptr) {
            b->take(kind);
        }
    }
}

void BeforeApply() {
    for (const Block *b : Blocks()) {
        if (b->before_apply != nullptr) {
            b->before_apply();
        }
    }
}

void KeepAfter() {
    for (const Block *b : Blocks()) {
        if (b->keep_after != nullptr) {
            b->keep_after();
        }
    }
}

void PutAfter(bool applied) {
    for (const Block *b : Blocks()) {
        if (b->put_after != nullptr) {
            b->put_after(applied);
        }
    }
}

} // namespace coop::state

namespace coop::state {
namespace {

// Step 4: the shared raw blocks the registry's sum reads (in walk order), and each one's element count and stride.
// (A LOCAL or CONST block is never read here, nor its count: only Shared ones. But the sum depends on the build's layout: the raw
// arena blocks (eventslots' g_slot_bytes, g_parked_arena, g_parked_camera, g_world_bytes, g_pond_arena, g_sys_slot, and the
// fishing set and window g_fishing sums by bytes) hold game objects whose pointers point into those arenas at the image's fixed
// addresses: alike on every copy of one build, moved by any static added anywhere (Jep 11-28, R2 5d: a COOP_LOCAL added alone
// changed main's stage 1/3 sums from tick 60). So a golden sum trace across two builds compares blocks (the registry lines at a
// knock), not whole sums.)
bool RawSummed(const Block *b) {
    if (b->at == nullptr || b->cls != Class::Shared || b->carried_by != nullptr) {
        return false;
    }
    const int parts = b->count == coop::kMaxPlayers ? b->count : 1;

    // (an arena over 64 KB an element: summed by its live ranges, not whole; its pinned pages need not all be readable)
    return b->sum_raw != nullptr || b->size / (std::size_t) parts <= 64 * 1024;
}

int RawElements(const Block *b) {
    return b->count == coop::kMaxPlayers ? b->count : 1;
}

// pt6-resync: a padded block's value bits (Block::unpadded), taken once a sum for all its elements: the padding of a struct built on
// the stack and copied whole is each copy's own stack bytes, never a value the copies share. DC_COOP_MUTATE=raw_sum_padding=<name>
// (twin): that block by every byte, padding too, as before (Jep's playtest 6: Wise Owl Forest's walk-on ends, g_forest_spots, parted
// the copies again on every resync).
const unsigned char *RawValueBytes(const Block *b) {
    COOP_LOCAL_FN(cache) static std::vector<std::max_align_t> unpadded; // (scratch: rebuilt from the block at each sum)

    if (b->sum_raw != nullptr || b->unpadded == nullptr || coop::Mutated((std::string("raw_sum_padding=") + b->name).c_str())) {
        return static_cast<const unsigned char *>(b->at);
    }
    unpadded.resize((b->size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    b->unpadded(b->at, unpadded.data());
    return reinterpret_cast<const unsigned char *>(unpadded.data());
}

std::uint32_t RawElementSum(const Block *b, int k, const unsigned char *bytes) {
    if (b->sum_raw != nullptr) {
        return b->sum_raw(k);
    }
    const std::size_t stride = b->size / (std::size_t) RawElements(b);
    Fnv               sum;

    sum.Bytes(bytes + stride * (std::size_t) k, stride);
    return sum.value;
}

const char *BaseName(const char *path) {
    const char *file = path;

    for (const char *c = path; *c != '\0'; c++) {
        if (*c == '/' || *c == '\\') {
            file = c + 1;
        }
    }
    return file;
}

void RawName(char *out, std::size_t size, const Block *b, int k) {
    if (RawElements(b) > 1) {
        std::snprintf(out, size, "%s:%s[%d]", BaseName(b->file), b->name, k);
    } else {
        std::snprintf(out, size, "%s:%s", BaseName(b->file), b->name);
    }
}

// The twin's skip (DC_COOP_MUTATE=registry_skip_sum=<name>), read at each sum (a warm pair's next job may name another).
bool SumSkipped(const Block *b) {
    std::string twin = std::string("registry_skip_sum=") + b->name;

    return coop::Mutated(twin.c_str());
}

} // namespace

// coop-desyncreg: an element a desync's reg file holds (its stride at most 64 KB: a big arena's, summed by its live ranges, is not).
constexpr std::size_t kHeldMax = 64 * 1024;

std::size_t HeldStride(const Block *b) {
    const std::size_t stride = b->size / (std::size_t) RawElements(b);

    return stride <= kHeldMax ? stride : 0;
}

std::size_t SumRaw(std::uint32_t &value, std::uint32_t *parts, std::size_t max, std::vector<unsigned char> *held) {
    std::size_t n = 0;

    if (held != nullptr) {
        held->clear(); // (its capacity kept: no allocation once the ring is full)
    }
    for (const Block *b : Blocks()) {
        if (!RawSummed(b) || SumSkipped(b)) {
            continue;
        }
        const unsigned char *bytes = RawValueBytes(b);

        if (held != nullptr && HeldStride(b) != 0) { // (coop-desyncreg: the bytes the sum reads, in the same walk)
            held->insert(held->end(), bytes, bytes + HeldStride(b) * (std::size_t) RawElements(b));
        }

        for (int k = 0; k < RawElements(b); k++) {
            const std::uint32_t one = RawElementSum(b, k, bytes);
            const auto         *bytes = reinterpret_cast<const unsigned char *>(&one);

            for (std::size_t i = 0; i < sizeof one; i++) {
                value = (value ^ bytes[i]) * 16777619u;
            }
            if (n < max) {
                parts[n] = one;
            }
            n++;
        }
    }
    return n < max ? n : max;
}

// A block list said in parts of kSayEntries entries a line: a test's patterns scan every line, and one starting with a free run
// (a line's [^\n]*) is quadratic in a line's length: the six-player lines (12 KB) held the harness past its hang watch (test_seed6).
constexpr std::size_t kSayEntries = 24;

static void SayEntries(const char *head, const std::vector<std::string> &entries) {
    const std::size_t parts = std::max<std::size_t>(1, (entries.size() + kSayEntries - 1) / kSayEntries);

    for (std::size_t part = 0; part < parts; part++) {
        std::string line;

        for (std::size_t i = part * kSayEntries; i < std::min(entries.size(), (part + 1) * kSayEntries); i++) {
            line += entries[i];
        }
        std::fprintf(stderr, "%s (part %zu of %zu):%s\n", head, part + 1, parts, line.c_str());
    }
}

void SayRawParts(const char *what, long long tick, const std::uint32_t *parts, std::size_t count) {
    std::vector<std::string> entries;
    char                     name[96], one[128], head[160];
    std::size_t              n = 0;

    for (const Block *b : Blocks()) {
        if (!RawSummed(b) || SumSkipped(b)) {
            continue;
        }
        for (int k = 0; k < RawElements(b) && n < count; k++, n++) {
            RawName(name, sizeof name, b, k);
            std::snprintf(one, sizeof one, " %s=%08x", name, parts[n]);
            entries.emplace_back(one);
        }
    }
    std::snprintf(head, sizeof head, "%s at tick %lld", what, tick);
    SayEntries(head, entries);
}

void RawHeldFile(const std::vector<unsigned char> &held, const std::uint32_t *parts, std::size_t count, std::vector<unsigned char> &file) {
    auto put32 = [&](std::uint32_t v) { file.insert(file.end(), reinterpret_cast<unsigned char *>(&v), reinterpret_cast<unsigned char *>(&v) + sizeof v); };
    std::size_t   n = 0, at = 0;
    std::uint32_t entries = 0;

    file.clear();
    if (held.empty()) {
        return;
    }
    file.reserve(held.size() + 16 + count * 76);
    file.insert(file.end(), {'D', 'C', 'R', 'E', 'G', '1', 0, 0});
    put32(0); // (the entries' count, set below)
    for (const Block *b : Blocks()) {
        if (!RawSummed(b) || SumSkipped(b)) {
            continue;
        }
        const std::size_t stride = HeldStride(b);

        for (int k = 0; k < RawElements(b) && n < count; k++, n++) {
            if (stride == 0) {
                continue;
            }
            if (at + stride > held.size()) {
                break; // (a list unlike the check's: a twin's skip changed between them)
            }
            char name[64] = {};

            RawName(name, sizeof name, b, k);
            file.insert(file.end(), name, name + sizeof name);
            put32(parts[n]);
            put32(b->sum_raw != nullptr ? 1u : 0u);
            put32((std::uint32_t) stride);
            file.insert(file.end(), held.data() + at, held.data() + at + stride);
            at += stride;
            entries++;
        }
    }
    std::memcpy(file.data() + 8, &entries, sizeof entries);
}

namespace {
// A carried block (COOP_SHARED_SUM(var, fn, carried)): a sum_raw block whose bytes are carried as they are.
// (coop-arrivaldesync: DC_COOP_MUTATE=not_carried=<block> (a twin): that carried block left out, as before it was carried)
bool BlockCarried(const Block *b) {
    return RawSummed(b) && b->sum_raw != nullptr && b->carry_bytes && b->size != 0 && !coop::Mutated("sum_blocks_kept") &&
           !coop::Mutated((std::string("not_carried=") + b->name).c_str());
}

// The blocks' names, sizes and bytes, packed (SnapshotPack) onto packed_out; how many.
int BlocksTake(std::vector<unsigned char> &packed_out, bool carried_only, std::size_t &bytes) {
    int                        blocks = 0;
    std::vector<unsigned char> out; // (wr-rawarena: packed onto packed_out below: a resync's raw blocks are mostly zeros)

    bytes = 0;
    for (const Block *b : Blocks()) {
        if (carried_only ? !BlockCarried(b) : !RawSummed(b) || (b->sum_raw != nullptr && !BlockCarried(b)) || b->size == 0) {
            continue;
        }
        char                name[48] = {};
        const std::uint32_t size = (std::uint32_t) b->size;

        std::snprintf(name, sizeof name, "%s:%s", BaseName(b->file), b->name);
        out.insert(out.end(), name, name + sizeof name);
        out.insert(out.end(), reinterpret_cast<const unsigned char *>(&size), reinterpret_cast<const unsigned char *>(&size) + sizeof size);
        out.insert(out.end(), static_cast<const unsigned char *>(b->at), static_cast<const unsigned char *>(b->at) + b->size);
        blocks++;
        bytes += b->size;
    }
    // wr-rawarena (measured 12-02: 126,605 bytes raw took the resync's state from 91 KB to 224 KB, 90 pieces to 220): packed with the
    // state set's LZ coding (SnapshotPack; RawPut unpacks it).
    std::vector<unsigned char> packed;

    SnapshotPack(out, packed);
    packed_out.insert(packed_out.end(), packed.begin(), packed.end());
    return blocks;
}

// The blocks BlocksTake took, put back by their names; how many (unknown: not this build's). False: they do not unpack.
bool BlocksPut(const unsigned char *wire, std::size_t wire_size, int &put, int &unknown, std::vector<const Block *> *written = nullptr) {
    std::vector<unsigned char> raw(wire, wire + wire_size), unpacked;

    put = unknown = 0;
    if (!SnapshotUnpack(raw, unpacked)) {
        return false;
    }
    const unsigned char *data = unpacked.data();
    const std::size_t    size = unpacked.size();
    std::size_t          at = 0;

    AddrBefore(); // (v04-addrcheck: the carried blocks' bytes go whole: each must hold no copy's own heap address)
    while (at + 48 + 4 <= size) {
        char          name[49] = {};
        std::uint32_t length = 0;

        std::memcpy(name, data + at, 48);
        std::memcpy(&length, data + at + 48, sizeof length);
        at += 48 + 4;
        if (at + length > size) {
            break;
        }
        bool found = false;

        for (const Block *b : Blocks()) {
            char mine[48] = {};

            std::snprintf(mine, sizeof mine, "%s:%s", BaseName(b->file), b->name);
            if (b->at != nullptr && b->size == length && std::strcmp(mine, name) == 0) {
                std::memcpy(b->at, data + at, length);
                found = true;
                if (written != nullptr) {
                    written->push_back(b);
                }
                break;
            }
        }
        put += found ? 1 : 0;
        unknown += found ? 0 : 1;
        at += length;
    }
    return true;
}
} // namespace

void RawTake(std::vector<unsigned char> &packed_out) {
    std::size_t       bytes = 0;
    const std::size_t was = packed_out.size();
    const int         blocks = BlocksTake(packed_out, false, bytes);

    std::fprintf(stderr, "coop-state: the resync carries %d raw blocks (%zu bytes, %zu on the wire)\n", blocks, bytes, packed_out.size() - was);
}

void RawPut(const unsigned char *wire, std::size_t wire_size) {
    int                       put = 0, unknown = 0;
    std::vector<const Block *> written; // (the blocks the put wrote: the check reads these alone)

    if (!BlocksPut(wire, wire_size, put, unknown, &written)) {
        std::fprintf(stderr, "coop-state: the resync's raw blocks do not unpack: none put\n");
        return;
    }
    std::fprintf(stderr, "coop-state: the resync's raw blocks put: %d (%d not this build's)\n", put, unknown);
    AddrCheck("a resync's raw blocks", &written);
}

// pt0305 (Jep's v0.3 playtest, 12-05: two split players on one PC, OUT OF SYNC at the first compare on g_held, the party lists' ids):
// a carried block holds what each copy's own history made (the ids its look at the lists gave, the loans debug mode lent and put back at
// the lobby's start on player 1's copy alone), which no load makes again. A resync carried them (RawTake), a state set too, but the split
// window's preload (PreloadHostAnswers, PreloadStar) and a lobby catch-up's checkpoint carried the save and the carried parts alone: the
// window's own ids stood under his lists. So they are one carried part, and every start that carries the parts carries them: put on the
// window as it stands still, and in the alike start's digest (CarriedHash). DC_COOP_MUTATE=start_blocks_uncarried (twin): none, as before.
std::uint32_t CarriedBlocksHash() {
    Fnv sum;

    if (coop::Mutated("start_blocks_uncarried")) {
        return sum.value;
    }
    for (const Block *b : Blocks()) {
        for (int k = 0; BlockCarried(b) && k < RawElements(b); k++) {
            sum.Add(b->sum_raw(k));
        }
    }
    return sum.value;
}

void CarriedBlocksTake(std::vector<unsigned char> &out) {
    std::size_t bytes = 0;

    if (!coop::Mutated("start_blocks_uncarried")) {
        BlocksTake(out, true, bytes);
    }
}

void CarriedBlocksPut(const unsigned char *data, std::size_t size) {
    int put = 0, unknown = 0;

    if (size != 0 && BlocksPut(data, size, put, unknown)) {
        std::fprintf(stderr, "coop-state: the carried blocks put: %d (%d not this build's)\n", put, unknown);
    }
}

void TestPokeRaw(long long tick) {
    COOP_LOCAL_FN(test) static bool        read = false, done = false;
    COOP_LOCAL_FN(test) static std::string name;
    COOP_LOCAL_FN(test) static long long   at = -1;

    if (!read) {
        read = true;
        if (const char *poke = TestEnv("DC_COOP_TEST_REGISTRY_POKE"); poke != nullptr && std::strchr(poke, '@') != nullptr) {
            name.assign(poke, std::strchr(poke, '@'));
            // ("<name>@down": at this copy's link going down, tick -2 (NetplayLinkDown): its play alone moved the block on; "@resync": as this
            // copy takes a resync's state, tick -3 (TakeState): the old mode is over, so what the reload and the session reset do not make
            // again stays poked)
            const char *when = std::strchr(poke, '@') + 1;

            at = std::strcmp(when, "down") == 0 ? -2 : std::strcmp(when, "resync") == 0 ? -3 : std::strcmp(when, "replay") == 0 ? -4 : std::atoll(when);
        }
    }
    if (done || at == -1 || tick != at) {
        return;
    }
    done = true;
    // wr-resync (week review 12-02, bandaid 4): "*" pokes every shared raw block summed by its bytes (the first byte of each element), so
    // the resync must make each alike again (carry it, or its reload or session reset rebuild it); one it leaves as it was
    // parts the next compare again, named by the desync's registry parts (a resync loop, as Wise Owl Forest's walk-on ends looped).
    if (name == "*") {
        int poked = 0;

        for (const Block *b : Blocks()) {
            if (RawSummed(b) && b->sum_raw == nullptr && b->size > 0 && !SumSkipped(b)) {
                const std::size_t stride = b->size / (std::size_t) RawElements(b);

                for (int k = 0; k < RawElements(b); k++) {
                    static_cast<unsigned char *>(b->at)[stride * (std::size_t) k] ^= 1u;
                }
                poked++;
            }
        }
        std::fprintf(stderr, "coop-state: test: poked every shared raw block summed by its bytes (%d) at tick %lld\n", poked, tick);
        return;
    }
    // v04-carrylint: "+<block>": that summed block's first element alone, at the last byte whose change changes its sum (a field a reset's
    // first lines may leave: g_world's held steps, a door run's camera).
    if (name.size() > 1 && name[0] == '+') {
        for (const Block *b : Blocks()) {
            if (!RawSummed(b) || b->sum_raw == nullptr || b->size == 0 || name.compare(1, std::string::npos, b->name) != 0) {
                continue;
            }
            unsigned char      *element = static_cast<unsigned char *>(b->at);
            const std::uint32_t was = b->sum_raw(0);

            for (std::size_t at = b->size / (std::size_t) RawElements(b); at-- > 0;) {
                element[at] ^= 1u;
                if (b->sum_raw(0) != was) {
                    std::fprintf(stderr, "coop-state: test: poked %s:%s at its last summed byte %zu at tick %lld\n", BaseName(b->file), b->name, at, tick);
                    return;
                }
                element[at] ^= 1u;
            }
        }
        std::fprintf(stderr, "coop-state: test: no summed block \"%s\" with a byte its sum reads\n", name.c_str() + 1);
        return;
    }
    // wr-rawarena: "+" pokes every shared raw block with a sum of its own (sum_raw: what it reads of a block holding each copy's own
    // pointers and staging beside): in each element, the first byte (of its first 4 KB) whose change changes that element's sum.
    if (name == "+") {
        for (const Block *b : Blocks()) {
            if (!RawSummed(b) || b->sum_raw == nullptr || b->size == 0 || SumSkipped(b)) {
                continue;
            }
            // (v04-carrylint: a block named unsummed has nothing to poke, COOP_SHARED_UNSUMMED. DC_COOP_MUTATE=empty_sum_unnamed (twin): read
            // as any other, as before the name: its empty sum refused below.)
            if (b->sum_raw == &NoSum && !coop::Mutated("empty_sum_unnamed")) {
                continue;
            }
            const std::size_t stride = b->size / (std::size_t) RawElements(b);
            bool              any = false;

            for (int k = 0; k < RawElements(b); k++) {
                unsigned char      *element = static_cast<unsigned char *>(b->at) + stride * (std::size_t) k;
                const std::uint32_t was = b->sum_raw(k);
                std::size_t         at = 0;

                for (; at < stride && at < 4096; at++) {
                    element[at] ^= 1u;
                    if (b->sum_raw(k) != was) {
                        break;
                    }
                    element[at] ^= 1u;
                }
                char name_k[96];

                RawName(name_k, sizeof name_k, b, k);
                if (at < stride && at < 4096) {
                    std::fprintf(stderr, "coop-state: test: poked %s at byte %zu (its sum %08x -> %08x)\n", name_k, at, was, b->sum_raw(k));
                    any = true;
                    // v04-carrylint: and the last byte (of its last 4 KB) whose change changes the sum again: a reset that clears a record's
                    // first field alone mends the first poke, not this one (g_world, g_doors).
                    const std::uint32_t first = b->sum_raw(k);

                    for (std::size_t last = stride; last-- > at + 1 && last + 4096 >= stride;) {
                        element[last] ^= 1u;
                        if (b->sum_raw(k) != first) {
                            std::fprintf(stderr, "coop-state: test: poked %s at its last summed byte %zu too\n", name_k, last);
                            break;
                        }
                        element[last] ^= 1u;
                    }
                } else {
                    std::fprintf(stderr, "coop-state: test: %s: no byte of its first 4 KB changes its sum (sum %08x): not poked\n", name_k, was);
                }
            }
            if (!any) { // (v04-carrylint: a sum that reads no byte of its block is no sum: named so, with its reason, or made COOP_LOCAL)
                std::fprintf(stderr, "coop-state: assertion failed: %s:%s: its sum reads no byte of it: COOP_SHARED_UNSUMMED with its reason, or COOP_LOCAL\n",
                             BaseName(b->file), b->name);
                std::fflush(stderr);
                std::abort();
            }
        }
        std::fprintf(stderr, "coop-state: test: poked the shared raw blocks with sums of their own at tick %lld\n", tick);
        return;
    }
    for (const Block *b : Blocks()) {
        if (RawSummed(b) && b->sum_raw == nullptr && b->size > 0 && name == b->name) {
            *static_cast<unsigned char *>(b->at) ^= 1u;
            std::fprintf(stderr, "coop-state: test: poked %s:%s at tick %lld\n", BaseName(b->file), b->name, tick);
            return;
        }
    }
    std::fprintf(stderr, "coop-state: test: no shared raw block \"%s\" to poke\n", name.c_str());
}

void SayRawBytes(long long tick, int player) {
    COOP_LOCAL_FN(log) static long long said = -1;
    static const char *want = TestEnv("DC_COOP_TEST_REGISTRY_DUMP");

    if (want == nullptr || tick == said) {
        return;
    }
    said = tick;
    static const char hex[] = "0123456789abcdef";

    for (const Block *b : AllSorted().blocks) {
        if (b->at == nullptr || b->size > 64 * 1024) {
            continue;
        }
        const std::size_t len = std::strlen(b->name);
        bool              named = false;

        for (const char *c = want; (c = std::strstr(c, b->name)) != nullptr; c += len) {
            named = named || ((c == want || c[-1] == '+') && (c[len] == '\0' || c[len] == '+'));
        }
        if (!named) {
            continue;
        }
        // (128 bytes a line, all-zero lines left out: a test's wait patterns scan every line, and one starting with \d+ is quadratic
        // over a long run of digits: a 49 KB line of zeros held the harness past its hang watch)
        const unsigned char *bytes = static_cast<const unsigned char *>(b->at);

        for (std::size_t from = 0; from < b->size; from += 128) {
            const std::size_t to = std::min(b->size, from + 128);
            std::string       line;
            bool              zero = true;

            for (std::size_t i = from; i < to; i++) {
                zero = zero && bytes[i] == 0;
                line += hex[bytes[i] >> 4];
                line += hex[bytes[i] & 15];
            }
            if (!zero) {
                std::fprintf(stderr, "coop-state: test: bytes at tick %lld (player %d): %s:%s %zu +%zu %s\n", tick, player, BaseName(b->file), b->name, b->size,
                             from, line.c_str());
            }
        }
    }
}

void SayRawSums(long long tick, int player) {
    COOP_LOCAL_FN(log) static long long said = -1;

    if (tick == said) {
        return;
    }
    said = tick;
    std::vector<std::string> entries;
    char                     name[96], one[128], head[96];

    for (const Block *b : AllSorted().blocks) {
        if (!RawSummed(b)) {
            continue;
        }
        const unsigned char *bytes = RawValueBytes(b);

        for (int k = 0; k < RawElements(b); k++) {
            RawName(name, sizeof name, b, k);
            std::snprintf(one, sizeof one, " %s=%08x", name, RawElementSum(b, k, bytes));
            entries.emplace_back(one);
        }
    }
    std::snprintf(head, sizeof head, "coop-state: test: raw sums at tick %lld (player %d)", tick, player);
    SayEntries(head, entries);
}

} // namespace coop::state

#ifdef DCO_QA_STAMP
namespace coop::state {

bool InImage(const void *pointer) {
    return SnapshotInImage(pointer);
}

namespace {

// v04-addrcheck: each COOP_SHARED_SUM block's bytes as an apply began (AddrBefore), read by AddrCheck once; and its element's pointer
// fields (found once, at the first apply).
struct AddrKept {
    const Block                *block;
    std::vector<std::max_align_t> bytes; // (aligned as the block's element for its fields' words)
};
std::vector<AddrKept> &AddrKeptList() {
    COOP_LOCAL_FN(cache) static std::vector<AddrKept> kept;
    return kept;
}
const std::vector<PointerField> &PointerFields(const Block *b) {
    COOP_LOCAL_FN(cache) static std::vector<std::pair<const Block *, std::vector<PointerField>>> found;

    for (const auto &f : found) {
        if (f.first == b) {
            return f.second;
        }
    }
    found.emplace_back(b, std::vector<PointerField>{});
    if (b->pointer_fields != nullptr) {
        b->pointer_fields(found.back().second);
    }
    return found.back().second;
}

} // namespace

void AddrBefore() {
    std::vector<AddrKept> &kept = AddrKeptList();
    COOP_LOCAL_FN(log) static bool said = false;

    kept.clear();
    if (coop::Mutated("addr_check_off")) {
        return;
    }
    std::size_t fields = 0, blocks = 0;

    for (const Block *b : Blocks()) {
        if (b->sum_raw != nullptr && b->at != nullptr && b->cls == Class::Shared && b->carried_by == nullptr && !PointerFields(b).empty()) {
            AddrKept k{b, std::vector<std::max_align_t>((b->size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t))};

            std::memcpy(k.bytes.data(), b->at, b->size);
            kept.push_back(std::move(k));
            fields += PointerFields(b).size(), blocks++;
        }
    }
    if (!said) { // (once: what the check reads, so a row sees it covered)
        said = true;
        std::string names;

        for (const AddrKept &k : kept) {
            names += std::string(names.empty() ? "" : " ") + k.block->name + "(";
            for (const PointerField &f : PointerFields(k.block)) {
                names += std::string(&f == &PointerFields(k.block)[0] ? "" : ",") + (f.name[0] != '\0' ? f.name : "?");
            }
            names += ")";
        }
        std::fprintf(stderr, "coop-state: the address check reads %zu pointer fields of %zu blocks: %s\n", fields, blocks, names.c_str());
    }
}

void AddrCheck(const char *what, const std::vector<const Block *> *written) {
    std::vector<AddrKept>                  &kept = AddrKeptList();
    COOP_LOCAL_FN(test) static bool           forced_done = false;
    COOP_LOCAL_FN(test) static unsigned char *heap = nullptr; // (the forced case's address: this copy's own heap)
    const char                               *force = TestEnv("DC_COOP_TEST_ADDR_WRONG");
    const bool                                say = TestEnvOn("DC_COOP_TEST_ADDR_SAY"); // (tests: named, play goes on: a row reads them)
    int                                       wrong = 0;
    const bool                                all = written == nullptr || coop::Mutated("addr_check_unwritten");

    COOP_TEST_TRACE_RESET(forced_done, false);
    for (const AddrKept &k : kept) {
        const Block                     *b = k.block;
        auto                            *at = static_cast<unsigned char *>(b->at);
        const auto                      *before = reinterpret_cast<const unsigned char *>(k.bytes.data());
        const bool                       image_only = std::strcmp(b->own, kImageOnly) == 0;
        const std::vector<PointerField> &fields = PointerFields(b);
        const std::size_t                elements = (std::size_t) (b->count > 0 ? b->count : 1);
        const std::size_t                stride = b->size / elements;
        std::uintptr_t                   forced_was = 0;
        bool                             forced = false;

        if (!all && std::find(written->begin(), written->end(), b) == written->end()) {
            continue; // (a block the apply did not write: this copy's own bytes, mended by its own reset; coop_state.hpp)
        }
        if (force != nullptr && !forced_done && std::strcmp(force, b->name) == 0) {
            const auto word = reinterpret_cast<std::uintptr_t>(heap != nullptr ? heap : heap = new unsigned char[64]);

            std::memcpy(&forced_was, at + fields[0].offset, sizeof forced_was);
            std::memcpy(at + fields[0].offset, &word, sizeof word);
            forced = forced_done = true;
        }
        for (std::size_t e = 0; e < elements; e++) {
            for (const PointerField &f : fields) {
                const std::size_t at_byte = e * stride + f.offset;
                std::uintptr_t    now = 0, was = 0;

                if (at_byte + sizeof now > b->size) {
                    continue;
                }
                std::memcpy(&now, at + at_byte, sizeof now);
                std::memcpy(&was, before + at_byte, sizeof was);
                if (now == 0 || SnapshotImageOrArena(reinterpret_cast<const void *>(now)) || (!image_only && now == was)) {
                    continue;
                }
                const bool test = forced && e == 0 && &f == &fields[0];
                const bool goes_on = test || say;

                std::fprintf(stderr, "coop-state: %swrong address after %s: %s:%s[%zu] +0x%zx (%s) holds %p, %s (this copy's before it: %p)%s\n",
                             goes_on ? "" : "assertion failed: ", what, BaseName(b->file), b->name, e, f.offset, f.name, reinterpret_cast<const void *>(now),
                             image_only ? "outside this copy's image and arenas in a block of addresses in the image only"
                                        : "neither this copy's own nor in its image or arenas",
                             reinterpret_cast<const void *>(was), test ? " (the test's forced one: put back, play goes on)" : say ? " (a test's: play goes on)" : "");
                wrong += goes_on ? 0 : 1;
            }
        }
        if (forced) {
            std::memcpy(at + fields[0].offset, &forced_was, sizeof forced_was);
        }
    }
    kept.clear();
    if (wrong > 0) { // (the test stops here, named: a later put would load into another process's memory, or a draw read it)
        std::fflush(stderr);
        std::abort();
    }
}

} // namespace coop::state
#endif
