#pragma once

#include "coop/game_ns.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

// coop-badpackets: what came from another copy (a packet, a received state, a blob's words) is read through this and nothing else. Every
// take is checked against the bytes left, every count, index and player number against what it must fit in. The first that does not fit
// refuses the whole message: one log line, ok() false, and every take after it gives zeros, so a reader needs one ok() before it changes
// anything, not a test beside each read. Nothing here touches game state, and it may be used on any thread.
namespace coop {

// The line of a refused message (netplay_wire.cpp).
// (tests' twin: DC_NETPLAY_MUTATE=wire_unchecked: every value is taken as it came, as before)
bool WireUnchecked();
void WireRefused(const char *what, std::size_t size, const char *name, long long value);

class WireReader {
  public:
    WireReader(const char *what, const void *data, std::size_t size) : what_(what), data_(static_cast<const unsigned char *>(data)), size_(size) {}

    bool        ok() const { return ok_; }
    std::size_t left() const { return ok_ ? size_ - at_ : 0; }
    std::size_t at() const { return at_; }

    // The next value, as it lies in the message (zeros once refused).
    template <typename T> T take(const char *name) {
        T value{};

        if (const unsigned char *from = bytes(sizeof value, name); from != nullptr) {
            std::memcpy(&value, from, sizeof value);
        }
        return value;
    }
    std::uint32_t word(const char *name) { return take<std::uint32_t>(name); }

    // The next n bytes, inside the message (nullptr once refused).
    const unsigned char *bytes(std::size_t n, const char *name) {
        if (!fits(n <= size_ - at_, name, (long long) n)) {
            return nullptr;
        }
        const unsigned char *from = data_ + at_;

        at_ += n;
        return from;
    }

    // A value that must lie in [low, high]: given back, or low with the message refused.
    template <typename T> T within(T value, std::int64_t low, std::int64_t high, const char *name) {
        return fits((std::int64_t) value >= low && (std::int64_t) value <= high, name, (long long) value) ? value : (T) low;
    }
    template <typename T> T index(T value, std::size_t count, const char *name) { return within(value, 0, (std::int64_t) count - 1, name); }

    // Any other rule of the message's: refused unless it holds.
    bool fits(bool holds, const char *name, long long value) {
        if (ok_ && !holds && !WireUnchecked()) {
            ok_ = false;
            WireRefused(what_, size_, name, value);
        }
        return ok_;
    }

  private:
    const char          *what_;
    const unsigned char *data_;
    std::size_t          size_;
    std::size_t          at_ = 0;
    bool                 ok_ = true;
};

} // namespace coop
