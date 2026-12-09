#pragma once

#include "coop/game_ns.hpp"

#include <cstddef>
#include <cstdint>

// The co-op link's UDP socket, apart from the game's headers, which clash with the system's socket
// headers on Windows (RECT among them). One socket, non-blocking.
//
// coop-six wave 3 (T1, the star: six-players.md D1, Jep 11-20): a peer per other copy, by peer index (0 up). A joiner links
// with the host alone (peer 0); the host has one per joiner, every joiner's datagrams relayed through it. Peer 0 is the one
// peer a link always had: every call below without a peer is peer 0's, exactly as before.
constexpr int kNetSocketPeers = 5; // (six players: the host's five joiners; coop::kMaxPlayers - 1, kept here free of game headers)

// Listens on listen_port and aims at peer:peer_port. An empty peer (or "any") is learnt instead:
// NetSocketAnswerHello aims at whoever sent the last Hello. False, with a line on stderr, when it
// cannot.
bool NetSocketOpen(int listen_port, const char *peer, int peer_port);
// coop-sixseats: a joiner's copy may listen on the next free port when its own is taken (another copy on this PC).
void NetSocketJoinerPorts(bool on);

// Whether the peer was left to be learnt, and if so aims at the sender of the last datagram that
// NetSocketKeepSender marked (a Hello), returning its address as text.
bool NetSocketLearnsPeer();
void NetSocketKeepSender();
const char *NetSocketAnswerHello();
// coop-sixseats: the same for the link alone: NetSocketKeepLinkSender marks a LINK Hello's sender (and keeps it as NetSocketKeepSender
// does); NetSocketAnswerLinkHello aims peer 0 at that one, whatever lobby message came since (the lobby keeps its own senders too).
void NetSocketKeepLinkSender();
const char *NetSocketAnswerLinkHello();
// Whether another copy's message (the lobby's) was kept since the last link Hello's sender (a test hook's: DC_NETPLAY_TEST_BEGIN_AFTER_LOBBY).
bool NetSocketKeptOtherThanLink();

// coop-six wave 3: the same, the Hello's sender learnt as peer `peer` (NetSocketAnswerHello is peer 0's).
const char *NetSocketAnswerHelloAs(int peer);

// The learnt peer's address as text ("" before one is learnt); NetSocketPeerTextOf a given peer's.
const char *NetSocketPeerText();
const char *NetSocketPeerTextOf(int peer);

// coop-six wave 3: the peer the datagram NetSocketReceive last gave came from (by its address or SteamID), -1 none of
// this socket's peers (a Hello from a copy not yet learnt, a STUN or Steam code's sender).
int NetSocketSenderPeer();
bool NetSocketSenderIsKept(); // coop-badpackets: it came from where the link's last Hello did
// coop-v03pt2-g13c: peer's address is set (a UDP address or a Steam id); the last datagram's sender as text (its address or Steam id)
bool        NetSocketPeerSet(int peer);
const char *NetSocketSenderText();

// coop-six wave 3 (T5): the sender of the datagram NetSocketReceive last gave becomes peer `peer` (1 up: a star host's joiner
// past the first, learnt by its Hello whether peer 0 was named or learnt). Its address as text.
const char *NetSocketTakeSenderAs(int peer);

// coop-six wave 3 (T9): peer `peer` (1 up) is gone: its address forgotten and the datagrams the test impairment held for it
// dropped. Peer 0 keeps its aim (the link's own open aims it again).
// coop-v04-quitack: left, its copy said it leaves: its address is remembered a few seconds as a leaver's (NetSocketSenderLeft: the last
// datagram came from one), so its closing words are still answered.
void NetSocketForgetPeer(int peer, bool left = false);
bool NetSocketSenderLeft();

// coop-six wave 3 (T9): peers a and b trade places (a star host's player 2 gone: a remaining joiner takes peer 0, the link's own).
void NetSocketSwapPeers(int a, int b);

// Sends a datagram to the peer. With DC_NETPLAY_LAG_MS, DC_NETPLAY_JITTER_MS or DC_NETPLAY_LOSS_PCT
// set (tests), each datagram is held that long (plus up to the jitter, so they can come out of order)
// or dropped at that rate first, from a generator of its own seeded by DC_NETPLAY_NET_SEED. coop-steamrate: false only
// when Steam refused it for a full send buffer (not sent: send it again later); a datagram the impairment holds or drops
// counts as sent.
bool NetSocketSend(const void *data, std::size_t size);
// coop-zonegroups: peer `peer` (1 up) is reached through peer 0, each datagram behind these 16 bytes (nullptr: no more).
constexpr std::size_t kNetSocketViaHead = 16;
void NetSocketViaFirst(int peer, const void *head);
void NetSocketSendBack(const void *data, std::size_t size); // coop-hostdead: to the sender of the datagram just received, no peer's address changed
bool NetSocketSendTo(int peer, const void *data, std::size_t size); // coop-six wave 3: to peer `peer` (NetSocketSend: peer 0)
double NetSocketSendWaitTake(); // v04 catchupspeed: this thread's longest wait for the send lock (ms) since its last call
// coop-v04-answered (netplay_ctl.cpp): a control word sent alone, outside its answered channel: refused (a line once a kind), never sent.
// debug\build\ctllint.py refuses one in the source; this catches one a lint cannot see (a word built elsewhere).
bool NetSocketControlWordAlone(const void *data, std::size_t size);

// coop-apartsync (a test's, DC_NETPLAY_TEST_BLACKOUT): nothing this copy sends leaves it for ms, as on a network that cut out.
void NetSocketBlackout(int ms);

// Datagrams sent and dropped by the injected loss so far.
void NetSocketCounts(long long &sent, long long &dropped);

// coop-steamjoin: over Steam, the bytes Steam holds unsent to the peer and the rate it sends them at (bytes a second);
// false over UDP, which keeps no queue of its own (NetSteamQueue).
bool NetSocketQueue(int &pending_bytes, int &rate);
bool NetSocketQueueOf(int peer, int &pending_bytes, int &rate); // coop-six wave 3: peer `peer`'s (NetSocketQueue: peer 0)

// coop-steamceiling: over Steam, Steam's view of the link as one log line (NetSteamLine); false over UDP.
bool NetSocketSteamLine(char *line, std::size_t size);
bool NetSocketSteamLineOf(int peer, char *line, std::size_t size);

// coop-hostquit: what the transport itself knows of the peer: over Steam, the session's state (NetSteamSessionState: 3
// connected, 4/5 closed or failed, 0 none, -1 unknown); -2 over UDP, where udp_resets counts the system's reports that a
// datagram found no one at the peer's port (WSAECONNRESET) and udp_heard every datagram read so far, from anyone.
int NetSocketPeerTransport(long long &udp_resets, long long &udp_heard);
int NetSocketPeerTransportOf(int peer, long long &udp_resets, long long &udp_heard);

// Bytes of the next datagram waiting, copied into data; 0 when none is. coop-relaythread: from the socket reader's queue (below); the
// sender reads above (NetSocketSenderPeer, KeepSender, TakeSenderAs, SendBack) are this datagram's.
int NetSocketReceive(void *data, std::size_t size);

// coop-relaythread (v0.4 design part 6, steps 6.1 + 6.2): one reader thread per copy owns the socket's receive side (UDP, then Steam's),
// on from NetSocketOpen to the socket's close. Each datagram goes first to the relay (set once: netplay_wire.cpp's relay plan, which
// passes others' datagrams on from this thread), then to a taker if one is set (the catch-up's receiver), else into the queue
// NetSocketReceive pops, in order. from_peer: the peer it came from as read (-1 none); peer_gen: the peer table's generation then.
// coop-v04-relay (design part 6, steps 6.3 + 6.4): the relay's verdict goes with the datagram (NetSocketReceivedVerdict): the game
// thread passes on only what the plan could not judge (kNetRxStale), by the same rule, and nothing else.
constexpr int kNetRxUrgent = 0; // (judged: none of it to pass on; this copy's own)
constexpr int kNetRxLater = 1;  // (judged: a tick packet relayed, a keepalive; its bookkeeping at the game thread's next tick)
constexpr int kNetRxPassed = 2; // (judged: passed on whole from the reader (a meeting's, a Via's, a host-less group's piece); bookkeeping only)
constexpr int kNetRxStale = 3;  // (not judged: no plan, one of another peer table, the relay_on_game_thread twin, or no reader)
using NetSocketRelayFn = int (*)(const void *data, int size, int from_peer, std::uint32_t peer_gen);
void NetSocketSetRelay(NetSocketRelayFn relay);
struct NetSocketTaker {
    bool (*take)(const unsigned char *data, int size, int from_peer); // true: taken, not queued (called on the reader's thread)
    bool (*pass_done)();                                              // after a pass of the reader's that it took from; true: still due (again within 1 ms)
};
// Set (the datagrams queued so far offered to it first, in order) or cleared (nullptr); returns after any call of the last one ended.
void NetSocketSetTaker(const NetSocketTaker *taker);
// The relay's verdict on the datagram NetSocketReceive last gave (kNetRx*).
int NetSocketReceivedVerdict();
// The peer table's generation (bumped at every NetSocketOpen, answer, take, swap and forget).
std::uint32_t NetSocketPeerGeneration();
// Stopped and joined as the game ends (NetplayStopThreads); true when it ran.
bool NetSocketReaderStop();

// Whether text is an IPv4 address (four numbers 0-255 with dots, not 0.0.0.0).
bool NetSocketValidAddress(const char *text);

// This PC's address on the network its outgoing route leaves by (a LAN address on a home network),
// found once without sending anything; "" when there is none.
const char *NetSocketLocalAddress();

// The host's internet (WAN) address by STUN from the link's own socket (server "host:port", or "off"): asked once,
// in the background; NetSocketWan is "" until the answer comes (port: the router's mapped port). Likely CGNAT: a
// 100.64.0.0/10 answer, or a mapped port unlike this PC's (joining by address will not work; Steam will).
void        NetSocketStunStart(const char *server, int local_port);
// coop-cand58: the STUN asker's thread stopped and joined (NetplayStopThreads); true when there was one.
bool        NetSocketStunStop();
const char *NetSocketWan(int &port);
bool        NetSocketWanLikelyCgnat();

// A NAT punch: 4 bytes from the link's socket to address:port, so this side's router lets that peer's datagrams in
// (a NAT code, netplay.cpp). The other side's NetSocketReceive drops it. NetSocketOpen on the port already bound keeps
// the socket (the mapping stays); a peer "a.b.c.d:port" is aimed at that port.
void NetSocketPunch(const char *address, int port);
// coop-punchlog: UDP datagrams sent (punches counted) and heard (all but STUN's answers, punches counted) since the
// game started, and the address:port the last heard came from, for a NAT join's log.
void NetSocketUdpCounts(long long &sent, long long &heard, const char *&last_from);
// coop-pt1108s: the datagrams heard from an address this socket had not sent to (they prove a forwarded port), and the last one's sender.
void NetSocketUdpFresh(long long &fresh, const char *&from);
// coop-natonly test hook: from now on every datagram but STUN's is dropped as it comes (DC_NETPLAY_TEST_NAT_BLOCK's
// drop, from a moment in play on: a direct link cut for good).
void NetSocketTestCut();
// coop-natonly: Steam carries a NAT > Steam host's codes only ("DCNAT"); anything else that comes over it is dropped (a
// guest that came over Steam is never answered).
void NetSocketSteamCodesOnly(bool on);
// The last "DCNAT <code>" a Steam guest sent this host (Host > NAT > Steam), "" before one: a code to punch towards.
const char *NetSocketNatHeard();
// Joining by a NAT code whose internet address is this PC's own (both on one network, where a router that does not
// loop its own address back never passes the punch): NetSocketLanBroadcast sends to 255.255.255.255:port too, and
// NetSocketTakeLanSender, once a Hello has come, aims at its sender from then on ("a.b.c.d:port", nullptr when it was
// the code's address anyway or not looking) and stops looking. Port 0 stops looking.
void        NetSocketLanSearch(int port);
void        NetSocketLanBroadcast(const void *data, std::size_t size);
const char *NetSocketTakeLanSender();
