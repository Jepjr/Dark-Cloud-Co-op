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

inline constexpr int kPlayerNoMax = 6; // coop::kMaxPlayers (static_assert in netplay_internal.hpp)
struct MaybePlayer;
constexpr MaybePlayer PlayerFromWire(int number);

struct PlayerNum {
    // coop-playerno-a3: PlayerNum{k} takes a constant 1-6 only (consteval): a seat named on purpose. A number known only at run time (a wire
    // byte, an int parameter, a loop counter) becomes a player through PlayerFromWire, which checks it and answers a MaybePlayer: an unchecked
    // int never becomes a player, so no player read needs its own "1 <= p <= 6" again.
    consteval explicit PlayerNum(int number) : v(number) {
        if (number < 1 || number > kPlayerNoMax) {
            throw "PlayerNum{k}: a player is 1-6";
        }
    }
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

private:
    struct Checked {};
    constexpr PlayerNum(Checked, int number) : v(number) {} // (MaybePlayer and PlayerFromWire alone: their number is checked)
    friend struct MaybePlayer;
    friend constexpr MaybePlayer PlayerFromWire(int number);
};
static_assert(sizeof(PlayerNum) == sizeof(int), "PlayerNum stays int-sized");

inline constexpr PlayerNum kHost{1};

struct MaybePlayer {
    constexpr MaybePlayer() : v(0) {}
    constexpr explicit MaybePlayer(int number) : v(number >= 1 && number <= kPlayerNoMax ? number : 0) {} // (0, or past 6: nobody)
    constexpr MaybePlayer(PlayerNum p) : v(p.v) {} // (a player is a MaybePlayer that has one)
    constexpr bool has() const {
        return v != 0;
    }
    constexpr bool none() const {
        return v == 0;
    }
    constexpr PlayerNum get() const { // (has() first)
        return PlayerNum{PlayerNum::Checked{}, v};
    }
    constexpr PlayerNum or_host() const { // nobody reads as player 1: only where player 1 is what nobody means (sixlint counts it)
        return PlayerNum{PlayerNum::Checked{}, v != 0 ? v : 1};
    }
    constexpr int n() const { // 0 nobody
        return v;
    }
    constexpr int slot_or(int none) const { // its slot (0-5), or none for nobody
        return v != 0 ? v - 1 : none;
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

// coop-playerno-a3: a loop over the players yields PlayerNum (for (PlayerNum p : Players())), not an int counted from a literal:
// Players() 1-6, Joiners() 2-6 (every player but the host).
struct PlayerRange {
    struct It {
        int v;
        constexpr PlayerNum operator*() const {
            return PlayerFromWire(v).get(); // (1-6 by the range)
        }
        constexpr It &operator++() {
            ++v;
            return *this;
        }
        constexpr bool operator!=(It o) const {
            return v != o.v;
        }
    };
    int first;
    constexpr It begin() const {
        return It{first};
    }
    constexpr It end() const {
        return It{kPlayerNoMax + 1};
    }
};
// A player number off the wire or a test's setting (a Hello's byte, an env int): nobody unless 1-6, so a bad number names nobody rather than
// indexing with it.
constexpr MaybePlayer PlayerFromWire(int number) {
    return number >= 1 && number <= kPlayerNoMax ? MaybePlayer{PlayerNum{PlayerNum::Checked{}, number}} : MaybePlayer{};
}
constexpr PlayerRange Players() {
    return PlayerRange{1};
}
constexpr PlayerRange Joiners() {
    return PlayerRange{2};
}
// coop-playerno-a3 (Jep 12-02: "make the player-number mistake impossible"): the one place the link names player 2 before anyone is heard:
// the seat a host's first joiner takes (the lobby's first joiner seat), the player its peer 0 waits for at Open and the pair partner before
// any link. Every other read names the peer's player by its own Hello (Peer::player, nobody until then): never "peer 0 is player 2".
constexpr PlayerNum FirstJoinerSeat() {
    return PlayerNum{2}; // sixlint: the host's first joiner's seat before any Hello (the one named fixed seat of the link)
}
// A joiner past that seat: the old "player >= 3" reads, each a rule for players 3-6 apart from player 2 kept as it was (seat runs, B, check
// them; the mutation twins' "players 3-6"): one name, so every such read is in one list (grep PastFirstSeat), never a number.
constexpr bool PastFirstSeat(MaybePlayer p) {
    return p.joiner() && p != FirstJoinerSeat();
}
// The players numbered past one (PlayersAfter(FirstJoinerSeat()): players 3-6, a save's bags kept after player 2's), none past player 6.
constexpr PlayerRange PlayersAfter(PlayerNum last) {
    return PlayerRange{last.v + 1};
}
// The player of a slot (0 up: a body slot, a lobby seat, a pad in one copy for everyone), the inverse of PlayerNum::slot(): nobody unless
// 0-5. (A slot's index is not a player's number: this is the one place one becomes the other; sixlint counts it, from_slot.)
constexpr MaybePlayer PlayerAtSlot(int slot) {
    return PlayerFromWire(slot + 1);
}
// A player's number written where only a number goes (a message's byte, a shared board's slot, the recipes' int entries): 0 nobody.
// PlayerFromWire reads it back. The one way a player becomes a number outside a print (sixlint counts it, to_wire).
constexpr int PlayerToWire(MaybePlayer player) {
    return player.v;
}

MaybePlayer LinkPlayer();   // netplay.cpp
MaybePlayer OwnPlayer();    // netplay.cpp
MaybePlayer LinkedAs();     // netplay.cpp
MaybePlayer TestJoiner();   // coop_core.cpp: a two-copy test's joiner, at its seat (TestJoinerPlayer)

} // namespace coop
