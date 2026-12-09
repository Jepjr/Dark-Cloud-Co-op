#pragma once

#include <cstdint>
#include <initializer_list>

// coop-v04-flagbits (Jep 12-08): the bits and packed fields that share one word of a command or a packet. A main branch and a v0.4 branch
// each gave bit 31 of kCmdMembers' c a meaning (kOutApart, kCatchUpOut): each compiled, the merge compiled, and an apart out command read
// as a catch-up's. Every such word now names its bits and fields in ONE block, with COOP_BITS_APART straight after it: the build fails if
// two of them share a bit or one is empty. A new bit goes into the block AND into the check's list, which is kept on one line so two
// branches that each add one meet as a merge conflict there. A word read in several forms (a join's c, an out command's c) has one check
// per form, and says what tells the forms apart.
namespace coop {
constexpr bool BitsApart(std::initializer_list<std::uint64_t> masks) {
    std::uint64_t seen = 0;

    for (const std::uint64_t mask : masks) {
        if (mask == 0 || (seen & mask) != 0) {
            return false;
        }
        seen |= mask;
    }
    return true;
}
} // namespace coop

#define COOP_BITS_APART(word, ...) static_assert(coop::BitsApart({__VA_ARGS__}), word ": two of its bits or fields overlap")
