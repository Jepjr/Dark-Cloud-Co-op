#pragma once

// coop-whoami (A2 of player-type, Jep 12-01, same rules for every player): "who am I" answered by a type, not an int.
//
// A player number is 1-6. The old answers were ints that also meant "nobody" (0: no link, apart, single player) and were read against
// literals ("NetplayLocalPlayer() == 2" for "a joiner's copy", max(1, ...) for "else player 1"): each new spelling slipped past the
// pattern lints (tonight's dun0-f1 desync, the apart rumble on player 1's pad). Here:
//   PlayerNum    a player 1-6. Compares only with another PlayerNum: a bare int literal does not compile. n() is the number, slot() its body slot.
//   MaybePlayer  a player or nobody. has() first; compares with a PlayerNum (false when nobody); host() / joiner() name the two seat
//                classes the old literals meant (player 1; players 2-6).
//   kHost        player 1: the session's first seat (the star's centre, the catch-up sender, the merge source).
// The functions (coop_core.hpp, netplay.hpp):
//   coop::LinkPlayer()    the link's answer (NetplayLocalPlayer): the player while the link is up, player 1 on a host recording for a
//                         catch-up, nobody unlinked or apart.
//   coop::OwnPlayer()     this copy's own player kept through the link going down (NetplayOwnPlayer); nobody single player.
//   coop::LinkedAs()      the player this copy linked as since its link first began (NetplayLinkPlayer); nobody before.
//   coop::BodyPlayerNo()  the stepping body's player (CurSlot() + 1).
// n() is the escape to an int (a printf, an int parameter not yet typed, a wire field): sixlint counts it (raw_n, per file, only
// down) and refuses it against a literal (n_literal: always 0). A player meant on purpose by number is spelled PlayerNum{k} and
// counted (seat_literal), so every fixed-seat read is in one list. Same size as an int, trivially copyable: no layout moves, no
// runtime cost (every member constexpr). The int entries stay for the recipes (C ABI), unchanged.

namespace coop {

struct PlayerNum {
    constexpr explicit PlayerNum(int number) : v(number) {}
    constexpr int n() const {
        return v;
    }
    constexpr int slot() const {
        return v - 1;
    }
    constexpr bool host() const {
        return v == 1;
    }
    constexpr bool joiner() const {
        return v >= 2;
    }
    friend constexpr bool operator==(PlayerNum a, PlayerNum b) {
        return a.v == b.v;
    }
    friend constexpr bool operator!=(PlayerNum a, PlayerNum b) {
        return a.v != b.v;
    }
    int v;
};
static_assert(sizeof(PlayerNum) == sizeof(int), "PlayerNum stays int-sized");

inline constexpr PlayerNum kHost{1};

struct MaybePlayer {
    constexpr MaybePlayer() : v(0) {}
    constexpr explicit MaybePlayer(int number) : v(number > 0 ? number : 0) {}
    constexpr MaybePlayer(PlayerNum p) : v(p.v) {} // (a player is a MaybePlayer that has one)
    constexpr bool has() const {
        return v != 0;
    }
    constexpr bool none() const {
        return v == 0;
    }
    constexpr PlayerNum get() const { // (has() first)
        return PlayerNum{v};
    }
    constexpr PlayerNum or_host() const { // nobody reads as player 1: only where player 1 is what nobody means (sixlint counts it)
        return PlayerNum{v != 0 ? v : 1};
    }
    constexpr int n() const { // 0 nobody
        return v;
    }
    constexpr bool host() const {
        return v == 1;
    }
    constexpr bool joiner() const {
        return v >= 2;
    }
    constexpr bool is(int player) const = delete; // (compare with a PlayerNum)
    friend constexpr bool operator==(MaybePlayer a, MaybePlayer b) {
        return a.v == b.v;
    }
    friend constexpr bool operator!=(MaybePlayer a, MaybePlayer b) {
        return a.v != b.v;
    }
    friend constexpr bool operator==(MaybePlayer a, PlayerNum b) {
        return a.v == b.v;
    }
    friend constexpr bool operator!=(MaybePlayer a, PlayerNum b) {
        return a.v != b.v;
    }
    int v;
};
static_assert(sizeof(MaybePlayer) == sizeof(int), "MaybePlayer stays int-sized");

// No comparison with a bare int: a literal compare must say which player it means.
bool operator==(MaybePlayer, int) = delete;
bool operator!=(MaybePlayer, int) = delete;
bool operator==(PlayerNum, int)   = delete;
bool operator!=(PlayerNum, int)   = delete;
bool operator<(MaybePlayer, int)  = delete;
bool operator>(MaybePlayer, int)  = delete;
bool operator<=(MaybePlayer, int) = delete;
bool operator>=(MaybePlayer, int) = delete;

MaybePlayer LinkPlayer();   // netplay.cpp
MaybePlayer OwnPlayer();    // netplay.cpp
MaybePlayer LinkedAs();     // netplay.cpp

} // namespace coop
