#pragma once
#include "coop/netplay_socket.hpp"

// coop-peerargs (fable-netreview row 5): the peer a function acts on is its argument, never a global the caller swaps in. A PeerIx is
// a peer slot of g_link.peers (netplay_socket.hpp's index), made only by Of (out of range: peer 0, as PeerScope did) or Zero (peer 0
// by name: the one peer of a two-player link). It is not a player number and does not convert to or from one.
class PeerIx {
public:
    static constexpr PeerIx Of(int k) { return PeerIx(k >= 0 && k < kNetSocketPeers ? k : 0); }
    static constexpr PeerIx Zero() { return PeerIx(0); }
    constexpr int           k() const { return k_; }
    friend constexpr bool   operator==(PeerIx a, PeerIx b) { return a.k_ == b.k_; }
    friend constexpr bool   operator!=(PeerIx a, PeerIx b) { return a.k_ != b.k_; }

private:
    explicit constexpr PeerIx(int k) : k_(k) {}
    int k_;
};

// coop-peerargs: the catch-up a function serves (netplay_internal.hpp), for the headers that name it as an argument
namespace netplay_internal { struct CatchRef; }
using netplay_internal::CatchRef;
