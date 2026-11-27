// coop_state.cpp: the co-op state registry's list and its walks (R2, Jep 11-26; coop_state.hpp).

#include "coop/coop_state.hpp"

#include "coop/coop.hpp"
#include "coop/coop_core.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace coop::state {
namespace {

std::vector<Block> &All() {
    static std::vector<Block> all;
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
        for (const Block *b : out.blocks) { // (step 3: a carried static's block carries something: an extra or a resync part)
            const auto by = b->carried_by == nullptr ? out.blocks.end() : std::find_if(out.blocks.begin(), out.blocks.end(), [b](const Block *o) {
                return o->at == nullptr && std::strcmp(o->name, b->carried_by) == 0 && (o->extra != nullptr || o->carried_take != nullptr);
            });

            if (b->carried_by != nullptr && by == out.blocks.end()) {
                std::fprintf(stderr, "coop-state: LINT: %s (%s) is carried by \"%s\", which is no extra or carried part\n", b->name, b->file, b->carried_by);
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
    static std::vector<const Block *> live;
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
    static bool checked = false;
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
