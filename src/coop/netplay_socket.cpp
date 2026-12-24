// No game header here. On Windows the system's socket headers fail their own layout checks under the
// game's types.h (which port.h puts ahead of every unit), so the few Winsock calls the link makes are
// declared here, with the address laid out as Winsock lays out sockaddr_in.
#include "coop/game_ns.hpp"
#include "coop/netplay_socket.hpp"

#include "coop/coop.hpp"
#include "coop/netplay_steam.hpp"
#include "coop/netplay_test.hpp" // (NetplayMutated: coop-stayer36b's twin)

#include <algorithm>
#include <atomic>
#include <deque>
#include <chrono>
#include <string>
#include <thread>
#include <mutex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <utility>
#include <vector>
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#if defined(_WIN32)
extern "C" {
__declspec(dllimport) int __stdcall WSAStartup(unsigned short version, void *data);
__declspec(dllimport) std::uintptr_t __stdcall socket(int family, int type, int protocol);
__declspec(dllimport) int __stdcall bind(std::uintptr_t socket, const void *address, int size);
__declspec(dllimport) int __stdcall sendto(std::uintptr_t socket, const char *data, int size, int flags, const void *to, int to_size);
__declspec(dllimport) int __stdcall recvfrom(std::uintptr_t socket, char *data, int size, int flags, void *from, int *from_size);
__declspec(dllimport) int __stdcall WSAGetLastError(); // coop-hostquit
__declspec(dllimport) int __stdcall ioctlsocket(std::uintptr_t socket, long command, unsigned long *argument);
__declspec(dllimport) int __stdcall connect(std::uintptr_t socket, const void *address, int size);
__declspec(dllimport) int __stdcall getsockname(std::uintptr_t socket, void *address, int *size);
__declspec(dllimport) int __stdcall closesocket(std::uintptr_t socket);
__declspec(dllimport) int __stdcall setsockopt(std::uintptr_t socket, int level, int name, const char *value, int size);
struct addrinfo;
__declspec(dllimport) int __stdcall getaddrinfo(const char *node, const char *service, const addrinfo *hints, addrinfo **out);
__declspec(dllimport) void __stdcall freeaddrinfo(addrinfo *info);
__declspec(dllimport) int __stdcall SetHandleInformation(void *object, unsigned long mask, unsigned long flags); // (kernel32)
struct PollFd { std::uintptr_t fd; short events; short revents; }; // (WSAPOLLFD's layout)
__declspec(dllimport) int __stdcall WSAPoll(PollFd *fds, unsigned long count, int timeout_ms); // coop-relaythread: the socket reader's wait
}
#else
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <netdb.h>
#include <poll.h>
#include <unistd.h>
#endif

#if defined(_WIN32)
#define ADDRESS(at) ((const void *) (at))
#else
#define ADDRESS(at) (reinterpret_cast<const sockaddr *>(at))
#endif

bool NetplayMutated(const char *name);   // netplay_test.cpp (its header holds game types)

namespace {
// A NAT punch's bytes (NetSocketPunch).
// The last NAT code a Steam guest sent (NetSocketNatHeard).
std::string g_nat_heard;
COOP_LOCAL(g_nat_heard, "this copy's sockets, peers and their counts (transport)");
constexpr char kPunch[4] = {'D', 'C', 'N', 'P'};

struct Address {
    std::uint16_t family;
    std::uint16_t port;
    std::uint32_t address;
    std::uint8_t  zero[8];
};

static_assert(sizeof(Address) == 16);

#if defined(_WIN32)
constexpr std::uintptr_t kNoSocket = ~std::uintptr_t{0};
std::uintptr_t           g_socket = kNoSocket;
#else
constexpr int kNoSocket = -1;
int           g_socket = kNoSocket;
#endif
COOP_LOCAL(g_socket, "this copy's sockets, peers and their counts (transport)");

// coop-six wave 3 (T1, the star: six-players.md D1): a peer per other copy this one links with, by peer index. A joiner has
// one (the host, peer 0); the host one per joiner. Peer 0 is the one peer every link had before: g_peer, g_peer_steam and
// g_peer_text name its fields, so the one-peer paths read and write exactly what they did.
struct PeerAddr {
    Address       udp{};
    std::uint64_t steam = 0; // over Steam (netplay_steam.hpp): the peer's SteamID instead of an address (0: UDP)
    char          text[32] = "";
    bool          via = false; // coop-zonegroups: reached through peer 0, behind via_head (NetSocketViaFirst)
    unsigned char via_head[kNetSocketViaHead] = {};
    long long     heard = 0; // coop-pt33dun: UDP datagrams heard from this peer's own address (NetSocketPeerTransportOf)
};
PeerAddr g_peers[kNetSocketPeers];
COOP_LOCAL(g_peers, "this copy's sockets, peers and their counts (transport)");

// coop-relaythread: bumped (under g_send_lock) at every change of g_peers: the relay plan made against another one is not used
std::uint32_t g_peer_gen = 1;
COOP_LOCAL(g_peer_gen, "this copy's sockets, peers and their counts (transport)");

Address       &g_peer = g_peers[0].udp;
std::uint64_t &g_peer_steam = g_peers[0].steam;
char (&g_peer_text)[32] = g_peers[0].text;

// With no peer given: the sender of the datagram just received, the one kept (a Hello's), and its
// address as text.
bool    g_learn = false;
COOP_LOCAL(g_learn, "this copy's sockets, peers and their counts (transport)");
Address g_from{};
COOP_LOCAL(g_from, "this copy's sockets, peers and their counts (transport)");
Address g_kept{};
COOP_LOCAL(g_kept, "this copy's sockets, peers and their counts (transport)");

// Over Steam: the sender's SteamID (0: it came by UDP).
std::uint64_t g_from_steam = 0;
COOP_LOCAL(g_from_steam, "this copy's sockets, peers and their counts (transport)");
std::uint64_t g_kept_steam = 0;
COOP_LOCAL(g_kept_steam, "this copy's sockets, peers and their counts (transport)");
// coop-sixseats (three seats on one PC): the sender of the last LINK Hello (peer 0's), kept apart from g_kept, which any Hello sets (the
// lobby's too: HostReceive keeps each lobby message's sender to answer it). NetSocketAnswerLinkHello answers this one.
Address       g_kept_link{};
COOP_LOCAL(g_kept_link, "this copy's sockets, peers and their counts (transport)");
std::uint64_t g_kept_link_steam = 0;
COOP_LOCAL(g_kept_link_steam, "this copy's sockets, peers and their counts (transport)");
long          g_keeps = 0;      // (NetSocketKeepSender's calls, any)
COOP_LOCAL(g_keeps, "this copy's sockets, peers and their counts (transport)");
long          g_keeps_link = 0; // (and its count at the last link Hello's)
COOP_LOCAL(g_keeps_link, "this copy's sockets, peers and their counts (transport)");

// The link's keepalive thread sends too, and the socket reader relays (coop-relaythread): the send path, the test impairment's held
// datagrams (Release, from either path), the peer table's writes and the counts the reader keeps, under one lock.
std::mutex g_send_lock;
COOP_LOCAL(g_send_lock, "this copy's sockets, peers and their counts (transport)");
thread_local double t_send_wait_ms = 0.0; // v04 catchupspeed: this thread's longest wait for g_send_lock since NetSocketSendWaitTake

bool PeerIndexOk(int peer) {
    return peer >= 0 && peer < kNetSocketPeers;
}

std::uint16_t NetOrder(std::uint16_t value) {
    return (std::uint16_t) ((value >> 8) | (value << 8));
}

// a.b.c.d into the four bytes in network order, as inet_pton gives them.
bool ParseAddress(const char *text, std::uint32_t &out) {
    unsigned char bytes[4];
    const char   *at = text;

    for (int i = 0; i < 4; i++) {
        char *end = nullptr;
        long  part = std::strtol(at, &end, 10);

        if (end == at || part < 0 || part > 255 || (i < 3 && *end != '.') || (i == 3 && *end != '\0')) {
            return false;
        }

        bytes[i] = (unsigned char) part;
        at = end + 1;
    }

    std::memcpy(&out, bytes, 4);
    return true;
}

} // namespace

namespace {

struct Held {
    std::chrono::steady_clock::time_point due;
    std::vector<char>                     data;
    int                                   peer = 0; // coop-six wave 3: whom it goes to
};

struct Impair {
    bool              on = false;
    int               lag_ms = 0;
    int               jitter_ms = 0;
    double            loss = 0.0;
    std::mt19937      random{1};
    std::vector<Held> held;
    long long         sent = 0;
    long long         dropped = 0;
};

Impair g_impair;
COOP_LOCAL(g_impair, "this copy's sockets, peers and their counts (transport)");

// coop-punchlog: UDP datagrams this socket sent (punches, Hellos, link data) and heard from anyone but the STUN server
// (punches counted), and the last one's sender, for a NAT join's log (NetSocketUdpCounts).
// DC_NETPLAY_TEST_NAT_BLOCK=1 (test hook): every datagram but STUN's dropped as it comes, as routers that never let
// the other side's punch in (the fallback to Steam then carries the link).
long long g_udp_sent = 0, g_udp_heard = 0;
COOP_LOCAL(g_udp_heard, "this copy's sockets, peers and their counts (transport)");
COOP_LOCAL(g_udp_sent, "this copy's sockets, peers and their counts (transport)");
long long g_udp_resets = 0; // coop-hostquit: WSAECONNRESETs read (a send found the peer's port closed)
COOP_LOCAL(g_udp_resets, "this copy's sockets, peers and their counts (transport)");
Address   g_udp_from{};
COOP_LOCAL(g_udp_from, "this copy's sockets, peers and their counts (transport)");
// coop-pt1108s (Jep's 11-08 playtest: "port forward open (proven)" on any datagram): a datagram proves the port open only from an
// address this socket never sent to (a reply to our own punch or Hello comes through the hole we made). g_udp_fresh counts those,
// g_udp_fresh_from is the last one's sender.
std::vector<std::pair<std::uint32_t, std::uint16_t>> g_sent_to;
COOP_LOCAL(g_sent_to, "this copy's sockets, peers and their counts (transport)");
long long g_udp_fresh = 0;
COOP_LOCAL(g_udp_fresh, "this copy's sockets, peers and their counts (transport)");
Address   g_udp_fresh_from{};
COOP_LOCAL(g_udp_fresh_from, "this copy's sockets, peers and their counts (transport)");
void NoteSentTo(const Address &to) {
    const auto key = std::make_pair((std::uint32_t) to.address, (std::uint16_t) to.port);

    if (std::find(g_sent_to.begin(), g_sent_to.end(), key) == g_sent_to.end() && g_sent_to.size() < 256) {
        g_sent_to.push_back(key);
    }
}
bool      g_test_cut = false; // coop-natonly: NetSocketTestCut, the same drop from a moment on (a link cut mid-play)
COOP_LOCAL(g_test_cut, "this copy's sockets, peers and their counts (transport)");
bool      g_steam_codes_only = false; // coop-natonly: NetSocketSteamCodesOnly
COOP_LOCAL(g_steam_codes_only, "this copy's sockets, peers and their counts (transport)");

// False only when Steam refused the datagram for a full send buffer (coop-steamrate).
bool SendNow(int peer, const void *data, std::size_t size) {
    const PeerAddr &to = g_peers[g_peers[peer].via ? 0 : peer];
    unsigned char   wrapped[2048];

    if (g_peers[peer].via && size + kNetSocketViaHead <= sizeof wrapped) {
        std::memcpy(wrapped, g_peers[peer].via_head, kNetSocketViaHead);
        std::memcpy(wrapped + kNetSocketViaHead, data, size);
        data = wrapped;
        size += kNetSocketViaHead;
    }

    if (to.steam != 0) {
        return NetSteamSend(to.steam, data, size) != -1;
    }

    if (to.udp.address == 0) {
        return true;
    }

    sendto(g_socket, (const char *) data, (int) size, 0, ADDRESS(&to.udp), sizeof to.udp);
    NoteSentTo(to.udp);
    g_udp_sent++;
    return true;
}

// Sends what the injected lag held and is now due.
void Release() {
    auto now = std::chrono::steady_clock::now();

    for (std::size_t i = 0; i < g_impair.held.size();) {
        if (g_impair.held[i].due <= now) {
            SendNow(g_impair.held[i].peer, g_impair.held[i].data.data(), g_impair.held[i].data.size());
            g_impair.held.erase(g_impair.held.begin() + (std::ptrdiff_t) i);
        } else {
            i++;
        }
    }
}

} // namespace

namespace {
// The port the socket is bound to: opened again on it (a NAT code's early open at the title, then the link), it keeps
// the socket, so the router's mapping a STUN answer and a punch made stays the link's.
int g_bound_port = 0;
COOP_LOCAL(g_bound_port, "this copy's sockets, peers and their counts (transport)");
} // namespace


bool g_joiner_ports = false;
COOP_LOCAL(g_joiner_ports, "this copy's sockets, peers and their counts (transport)");

void NetSocketJoinerPorts(bool on) {
    g_joiner_ports = on;
}

static void SocketClose(); // coop-joinagain (below, with the STUN asker)
namespace {
void ReaderStart(); // coop-relaythread (below, with NetSocketReceive)
bool ReaderStop();
void ReaderClear();
} // namespace

bool NetSocketOpen(int listen_port, const char *peer_text, int peer_port) {
    constexpr int kInet = 2, kDatagram = 2, kUdp = 17;

    // "a.b.c.d:port": a peer at that port (a NAT code's mapped port), not the player's usual one.
    std::string peer_host = peer_text != nullptr ? peer_text : "";
    if (std::size_t colon = peer_host.rfind(':'); colon != std::string::npos && peer_host.rfind("steam:", 0) != 0) {
        peer_port = std::atoi(peer_host.c_str() + colon + 1);
        peer_host.resize(colon);
    }
    const char *peer = peer_text != nullptr ? peer_host.c_str() : nullptr;

    if (g_socket != kNoSocket && g_bound_port == listen_port) {
        std::fprintf(stderr, "netplay: keeping the socket on UDP port %d\n", listen_port);
    } else {
#if defined(_WIN32)
    alignas(8) unsigned char wsa[1024];

    if (WSAStartup(0x0202, wsa) != 0) {
        std::fprintf(stderr, "netplay: WSAStartup failed\n");
        return false;
    }
#endif

    // coop-joinagain: this copy's last socket, at another port (a host that now joins, a friend that now hosts), closes: left open it held that
    // port, and this copy could not host on it again ("cannot listen"). Its outside address was that port's: asked again for the new one.
    // DC_NETPLAY_MUTATE=session_kept (twin): left open, as before.
    if (g_socket != kNoSocket && !TestEnvIs("DC_NETPLAY_MUTATE", "session_kept")) {
        SocketClose();
        std::fprintf(stderr, "netplay: the socket on UDP port %d closed\n", g_bound_port);
    }
    g_socket = socket(kInet, kDatagram, kUdp);

    if (g_socket == kNoSocket) {
        std::fprintf(stderr, "netplay: socket failed\n");
        return false;
    }

    // coop-sockinherit (train 49's survey, 2026-11-03: x-floor-gate-b4story's player 1 "cannot listen on UDP port 61401", the
    // port of the row before it, mp-nat-split~jumpplace): a socket is inheritable by default, and the processes this copy starts
    // take its handles (dcsteam.exe, CreateProcess with inheritance on for its log; Local's player 2), so the Steam helper held
    // this copy's port open after the game had gone, through its own Steam shutdown, and the next copy on that port could not
    // listen. The port is this process's alone.
#if defined(_WIN32)
    SetHandleInformation(reinterpret_cast<void *>(g_socket), 1, 0); // HANDLE_FLAG_INHERIT off
#else
    {
        fcntl(g_socket, F_SETFD, fcntl(g_socket, F_GETFD, 0) | FD_CLOEXEC);
    }
#endif

    Address local{};
    local.family = kInet;
    local.port = NetOrder((std::uint16_t) listen_port);

    // coop-fwprompt (Jep, 2026-10-30): DC_NETPLAY_BIND=loopback listens on 127.0.0.1 alone. The harness sets it for
    // every test copy: each run starts from a fresh copy of the exe, and Windows asks about the firewall for every new
    // exe that listens on the network, never for one on loopback only. Players never set it. A test whose copies meet at
    // another loopback address (127.0.0.2: mp-direct-join's relay, n-join-partner's typed address) names it instead; only
    // 127.x.x.x is taken.
    const char *bind_to = std::getenv("DC_NETPLAY_BIND");
    unsigned    part[4] = {127, 0, 0, 1};
    const bool  named = bind_to != nullptr && std::sscanf(bind_to, "%u.%u.%u.%u", &part[0], &part[1], &part[2], &part[3]) == 4 &&
                       part[0] == 127 && part[1] < 256 && part[2] < 256 && part[3] < 256;
    if (bind_to != nullptr && (named || std::strcmp(bind_to, "loopback") == 0)) {
        if (!named) {
            part[0] = 127; part[1] = 0; part[2] = 0; part[3] = 1;
        }
        const std::uint8_t loopback[4] = {(std::uint8_t) part[0], (std::uint8_t) part[1], (std::uint8_t) part[2], (std::uint8_t) part[3]};
        std::memcpy(&local.address, loopback, sizeof loopback);
        std::fprintf(stderr, "netplay: listening on loopback only (DC_NETPLAY_BIND %u.%u.%u.%u)\n", part[0], part[1], part[2], part[3]);
    }

    // coop-sixseats (step 4): a joiner's own port is only its own (the host learns where it sends from), so with another copy on this PC
    // already there (a split session's joiners, each its own) it takes the next free one. DC_NETPLAY_MUTATE=joiner_port_fixed (twin): no.
    int bound = bind(g_socket, ADDRESS(&local), sizeof local);
    for (int next = 1; bound != 0 && g_joiner_ports && next <= 8 && !NetplayMutated("joiner_port_fixed"); next++) {
        local.port = NetOrder((std::uint16_t) (listen_port + next));
        bound = bind(g_socket, ADDRESS(&local), sizeof local);
        if (bound == 0) {
            std::fprintf(stderr, "netplay: UDP port %d taken on this PC (another copy's): this joiner listens on %d\n", listen_port, listen_port + next);
            listen_port += next;
        }
    }
    if (bound != 0) {
        std::fprintf(stderr, "netplay: cannot listen on UDP port %d\n", listen_port);
        return false;
    }
    g_bound_port = listen_port;
    std::fprintf(stderr, "netplay: socket on UDP port %d, %s\n", listen_port, "kept from the processes it starts");

    // coop-mergetime: room for a window of a resync's or catch-up's pieces (up to 2 MB) arriving between two reads of a
    // copy that reads once a frame; the default 64 KB lost most of a burst.
    const int buffer = 4 << 20;
#if defined(_WIN32)
    setsockopt(g_socket, 0xFFFF, 0x1002, (const char *) &buffer, sizeof buffer); // SOL_SOCKET, SO_RCVBUF
    setsockopt(g_socket, 0xFFFF, 0x1001, (const char *) &buffer, sizeof buffer); // SO_SNDBUF
#else
    setsockopt(g_socket, SOL_SOCKET, SO_RCVBUF, &buffer, sizeof buffer);
    setsockopt(g_socket, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer);
#endif

#if defined(_WIN32)
    unsigned long nonblocking = 1;
    ioctlsocket(g_socket, (long) 0x8004667E, &nonblocking); // FIONBIO
#else
    fcntl(g_socket, F_SETFL, fcntl(g_socket, F_GETFL, 0) | O_NONBLOCK);
#endif
    }

    std::unique_lock<std::mutex> peers(g_send_lock); // coop-relaythread: the reader may run (a socket kept)
    g_peer_gen++;
    g_peer.family = kInet;
    g_peer.port = NetOrder((std::uint16_t) peer_port);

    g_learn = peer == nullptr || *peer == '\0' || std::strcmp(peer, "any") == 0;

    g_peer_steam = 0;

    if (!g_learn && std::strncmp(peer, "steam:", 6) == 0) {
        // A Steam host (one client's "Steam friend" join): its SteamID, through Valve's relays.
        g_peer_steam = std::strtoull(peer + 6, nullptr, 10);
        g_peer.address = 0;
        std::snprintf(g_peer_text, sizeof g_peer_text, "%s", peer);
        peers.unlock();

        if (g_peer_steam == 0 || !NetSteamStart()) {
            std::fprintf(stderr, "netplay: cannot reach %s: %s\n", peer, NetSteamStatus());
            return false;
        }
    } else if (g_learn) {
        g_peer.address = 0;
    } else if (!ParseAddress(peer, g_peer.address)) {
        std::fprintf(stderr, "netplay: bad peer address %s (four numbers, like 127.0.0.1)\n", peer);
        return false;
    }
    if (peers.owns_lock()) {
        peers.unlock();
    }

    g_impair.lag_ms = TestEnvInt("DC_NETPLAY_LAG_MS", 0);
    g_impair.jitter_ms = TestEnvInt("DC_NETPLAY_JITTER_MS", 0);
    g_impair.loss = TestEnvInt("DC_NETPLAY_LOSS_PCT", 0) / 100.0;
    g_impair.random.seed((unsigned) (TestEnvInt("DC_NETPLAY_NET_SEED", 0) * 2 + listen_port));
    g_impair.on = g_impair.lag_ms > 0 || g_impair.jitter_ms > 0 || g_impair.loss > 0.0;

    if (g_impair.on) {
        std::fprintf(stderr, "netplay: test: sending with %d ms lag, %d ms jitter, %.0f%% loss\n", g_impair.lag_ms, g_impair.jitter_ms,
                     g_impair.loss * 100.0);
    }

    ReaderStart(); // coop-relaythread: on from the open to the close
    return true;
}

namespace {

// coop-apartsync: the end of a test's network blackout (NetSocketBlackout): nothing leaves this copy until then.
std::atomic<long long> g_blackout_until_ms{0};
COOP_LOCAL(g_blackout_until_ms, "this copy's sockets, peers and their counts (transport)");

long long SteadyMs() {
    return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// coop-netfail (Jep 12-07): the blackout is this copy's network down, both ways: nothing leaves it and nothing reaches it (one player's
// router or Wi-Fi gone), so a cut on one copy alone is that player's outage and the others' links stay up.
bool InBlackout() {
    const long long until = g_blackout_until_ms.load();
    long long       seen = until;

    if (until != 0 && SteadyMs() >= until && g_blackout_until_ms.compare_exchange_strong(seen, 0)) {
        std::fprintf(stderr, "netplay: test: the network is back (the blackout ended) at wall %lld ms\n", SteadyMs());
    }
    return until != 0 && SteadyMs() < until;
}

} // namespace

void NetSocketBlackout(int ms) {
    g_blackout_until_ms = SteadyMs() + ms;
    std::fprintf(stderr, "netplay: test: network blackout for %d ms (nothing sent or heard) at wall %lld ms\n", ms, SteadyMs());
    std::fflush(stderr);
}


bool NetSocketSend(const void *data, std::size_t size) {
    return NetSocketSendTo(0, data, size);
}

void NetSocketViaFirst(int peer, const void *head) {
    if (!PeerIndexOk(peer) || peer == 0) {
        return;
    }
    std::lock_guard<std::mutex> hold(g_send_lock);

    g_peers[peer].via = head != nullptr;
    if (head != nullptr) {
        std::memcpy(g_peers[peer].via_head, head, kNetSocketViaHead);
    }
}

void NetSocketSendBack(const void *data, std::size_t size) {
    std::lock_guard<std::mutex> hold(g_send_lock);

    if (InBlackout()) {
        return;
    }
    if (g_from_steam != 0) {
        NetSteamSend(g_from_steam, data, size);
    } else if (g_from.address != 0) {
        sendto(g_socket, (const char *) data, (int) size, 0, ADDRESS(&g_from), sizeof g_from);
        NoteSentTo(g_from);
        g_udp_sent++;
    }
}

double NetSocketSendWaitTake() {
    const double ms = t_send_wait_ms;

    t_send_wait_ms = 0.0;
    return ms;
}

bool NetSocketSendTo(int peer, const void *data, std::size_t size) {
    if (!PeerIndexOk(peer) || NetSocketControlWordAlone(data, size)) { // (coop-v04-answered: a control word goes on its channel, never alone)
        return true;
    }
    // v04 catchupspeed: how long a caller waited for the lock (the host's join watcher reads the game thread's own: the piece thread's
    // bursts take it for each piece)
    std::unique_lock<std::mutex> hold(g_send_lock, std::try_to_lock);

    if (!hold.owns_lock()) {
        const auto from = std::chrono::steady_clock::now();

        hold.lock();
        t_send_wait_ms = std::max(t_send_wait_ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }

    g_impair.sent++;

    if (InBlackout()) {
        g_impair.dropped++;
        return true;
    }

    if (!g_impair.on) {
        return SendNow(peer, data, size);
    }

    Release();

    if (std::uniform_real_distribution<double>(0.0, 1.0)(g_impair.random) < g_impair.loss) {
        g_impair.dropped++;
        return true;
    }

    int  jitter = g_impair.jitter_ms > 0 ? std::uniform_int_distribution<int>(0, g_impair.jitter_ms)(g_impair.random) : 0;
    Held held;

    held.due = std::chrono::steady_clock::now() + std::chrono::milliseconds(g_impair.lag_ms + jitter);
    held.data.assign((const char *) data, (const char *) data + size);
    held.peer = peer;
    g_impair.held.push_back(std::move(held));
    return true;
}

bool NetSocketLearnsPeer() {
    return g_learn;
}

void NetSocketKeepSender() {
    g_kept = g_from;
    g_kept_steam = g_from_steam;
    g_keeps++;
}

const char *NetSocketAnswerHello() {
    return NetSocketAnswerHelloAs(0);
}

void NetSocketKeepLinkSender() {
    g_kept_link = g_from;
    g_kept_link_steam = g_from_steam;
    NetSocketKeepSender();
    g_keeps_link = g_keeps;
}

bool NetSocketKeptOtherThanLink() {
    return g_keeps > g_keeps_link && (g_kept_steam != g_kept_link_steam || g_kept.address != g_kept_link.address || g_kept.port != g_kept_link.port);
}

const char *NetSocketAnswerLinkHello() {
    if (g_kept_link.address == 0 && g_kept_link_steam == 0) {
        return NetSocketAnswerHello(); // (no link Hello kept: as before)
    }
    const Address       kept = g_kept;
    const std::uint64_t kept_steam = g_kept_steam;

    g_kept = g_kept_link;
    g_kept_steam = g_kept_link_steam;
    const char *text = NetSocketAnswerHelloAs(0);
    g_kept = kept;
    g_kept_steam = kept_steam;
    return text;
}

const char *NetSocketAnswerHelloAs(int peer) {
    if (!PeerIndexOk(peer)) {
        return "";
    }
    std::lock_guard<std::mutex> hold(g_send_lock);
    PeerAddr                   &to = g_peers[peer];

    g_peer_gen++;
    if (g_learn && g_kept_steam != 0) {
        to.steam = g_kept_steam;
        std::snprintf(to.text, sizeof to.text, "steam:%llu", (unsigned long long) to.steam);
    } else if (g_learn && g_kept.address != 0) {
        to.steam = 0;
        to.udp = g_kept;

        const auto *bytes = (const unsigned char *) &to.udp.address;
        std::snprintf(to.text, sizeof to.text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(to.udp.port));
    }

    return to.text;
}

const char *NetSocketPeerText() {
    return g_peer_text;
}

const char *NetSocketPeerTextOf(int peer) {
    return PeerIndexOk(peer) ? g_peers[peer].text : "";
}

// coop-six wave 3: which peer the datagram NetSocketReceive last gave came from (its address, or its SteamID), -1 none of them.
bool NetSocketPeerSet(int peer) {
    return PeerIndexOk(peer) && (g_peers[peer].steam != 0 || g_peers[peer].udp.address != 0);
}

const char *NetSocketSenderText() {
    COOP_LOCAL_FN(own) static char text[40];
    if (g_from_steam != 0) {
        std::snprintf(text, sizeof text, "steam:%llu", (unsigned long long) g_from_steam);
    } else {
        const auto *bytes = (const unsigned char *) &g_from.address;
        std::snprintf(text, sizeof text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(g_from.port));
    }
    return text;
}

int NetSocketSenderPeer() {
    for (int i = 0; i < kNetSocketPeers; i++) {
        const PeerAddr &p = g_peers[i];
        const bool      same = g_from_steam != 0 ? p.steam == g_from_steam
                                                 : p.steam == 0 && p.udp.address != 0 && p.udp.address == g_from.address && p.udp.port == g_from.port;

        if (same) {
            return i;
        }
    }
    return -1;
}

bool NetSocketSenderIsKept() {
    return g_from_steam != 0 ? g_kept_link_steam == g_from_steam
                             : g_kept_link_steam == 0 && g_kept_link.address == g_from.address && g_kept_link.port == g_from.port;
}

const char *NetSocketTakeSenderAs(int peer) {
    if (!PeerIndexOk(peer) || peer == 0) {
        return "";
    }
    std::lock_guard<std::mutex> hold(g_send_lock);
    PeerAddr                   &to = g_peers[peer];

    g_peer_gen++;
    if (g_from_steam != 0) {
        to.steam = g_from_steam;
        std::snprintf(to.text, sizeof to.text, "steam:%llu", (unsigned long long) to.steam);
    } else {
        to.steam = 0;
        to.udp = g_from;

        const auto *bytes = (const unsigned char *) &to.udp.address;
        std::snprintf(to.text, sizeof to.text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(to.udp.port));
    }
    // coop-newcopy: one address is one copy. A friend's game stopped and another one, started at the same address (the same PC and port), took another
    // seat: all it said was read as the stopped one's (the first peer with that address), who so never went quiet: its load was sent for good, and
    // the new one, who was never heard, got none. The peer whose copy it was has no address till it is heard from one again; its silence is then its own.
    // DC_NETPLAY_MUTATE=address_at_two_peers (twin): both, as before.
    for (PeerAddr &other : g_peers) {
        const bool same = to.steam != 0 ? other.steam == to.steam
                                        : other.steam == 0 && to.udp.address != 0 && other.udp.address == to.udp.address && other.udp.port == to.udp.port;

        if (&other != &to && same && !NetplayMutated("address_at_two_peers")) {
            std::fprintf(stderr, "netplay: %s is peer %d's now: the copy it was at peer %d is there no more\n", to.text, peer, (int) (&other - g_peers));
            other = PeerAddr{};
        }
    }
    return to.text;
}

void NetSocketSwapPeers(int a, int b) {
    if (!PeerIndexOk(a) || !PeerIndexOk(b) || a == b) {
        return;
    }
    std::lock_guard<std::mutex> hold(g_send_lock);

    std::swap(g_peers[a], g_peers[b]);
    g_peer_gen++;
    for (Held &h : g_impair.held) {
        h.peer = h.peer == a ? b : h.peer == b ? a : h.peer;
    }
    // coop-stayer36b (step 2, R2): peer 0's new copy is the link's own: the next link's Hello answer (Begin's NetSocketAnswerLinkHello) aims at
    // it, not at the copy that left peer 0 (its link Hello was the one kept: the host linked player 3 and sent to player 2, player 3's blobs
    // came from a sender it no longer knew). DC_NETPLAY_MUTATE=stayer_source_two_only (twin): kept, as before.
    if ((a == 0 || b == 0) && (g_peers[0].udp.address != 0 || g_peers[0].steam != 0) && !NetplayMutated("stayer_source_two_only")) {
        g_kept_link = g_peers[0].udp;
        g_kept_link_steam = g_peers[0].steam;
    }
}

// coop-v04-quitack: the peers forgotten because their copy said it leaves (its Leave), for kLeftMs: its closing words come from this address
// still (NetSocketSenderLeft), and the one that is told so stops saying them.
namespace {
constexpr long long kLeftMs = 3000; // (a closing copy says its words for 1 s each at most, CtlFlush)
struct LeftAddr {
    Address       udp{};
    std::uint64_t steam = 0;
    long long     until = 0;
};
LeftAddr g_left[kNetSocketPeers];
COOP_LOCAL(g_left, "this copy's sockets, peers and their counts (transport)");
int g_left_next = 0;
COOP_LOCAL(g_left_next, "this copy's sockets, peers and their counts (transport)");
} // namespace

bool NetSocketSenderLeft() {
    const long long now = SteadyMs();

    for (const LeftAddr &l : g_left) {
        if (now < l.until && (g_from_steam != 0 ? l.steam == g_from_steam
                                                : l.steam == 0 && l.udp.address != 0 && l.udp.address == g_from.address && l.udp.port == g_from.port)) {
            return true;
        }
    }
    return false;
}

void NetSocketForgetPeer(int peer, bool left) {
    if (!PeerIndexOk(peer) || peer == 0) { // (peer 0 keeps its aim, as the one peer always has: the link's own open re-aims it)
        return;
    }
    std::lock_guard<std::mutex> hold(g_send_lock);

    if (left && (g_peers[peer].steam != 0 || g_peers[peer].udp.address != 0)) {
        g_left[g_left_next] = LeftAddr{g_peers[peer].udp, g_peers[peer].steam, SteadyMs() + kLeftMs};
        g_left_next = (g_left_next + 1) % kNetSocketPeers;
    }
    NetSteamCloseSession(g_peers[peer].steam); // coop-six wave 3 (T2): its own Steam session (0: it came by UDP)
    g_peers[peer] = PeerAddr{};
    g_peer_gen++;
    g_impair.held.erase(std::remove_if(g_impair.held.begin(), g_impair.held.end(), [peer](const Held &h) { return h.peer == peer; }),
                        g_impair.held.end());
}

void NetSocketCounts(long long &sent, long long &dropped) {
    sent = g_impair.sent;
    dropped = g_impair.dropped;
}

bool NetSocketQueue(int &pending_bytes, int &rate) {
    return NetSocketQueueOf(0, pending_bytes, rate);
}

bool NetSocketQueueOf(int peer, int &pending_bytes, int &rate) {
    pending_bytes = rate = 0;
    return PeerIndexOk(peer) && g_peers[peer].steam != 0 && NetSteamQueue(g_peers[peer].steam, pending_bytes, rate);
}

// coop-hostquit: netplay_socket.hpp.
int NetSocketPeerTransport(long long &udp_resets, long long &udp_heard) {
    return NetSocketPeerTransportOf(0, udp_resets, udp_heard);
}

// coop-pt33dun (Jep's 3+3 playtest 12-01: PC-02's three copies gone, the host held players 5 and 6 for good: "answered none of 25 probes
// (86928 ms quiet) but the connection does not say closed (UDP)"): the check-in's "nothing at all heard over UDP for 30 s" read the
// socket's count of every datagram, and the host's star socket hears its other joiners all the time (his own panes, players 2 and 3), so a
// copy gone across the network was never found gone. Now the datagrams from that peer's own address. DC_NETPLAY_MUTATE=udp_heard_any_peer
// (twin): the socket's count, as before.
int NetSocketPeerTransportOf(int peer, long long &udp_resets, long long &udp_heard) {
    std::lock_guard<std::mutex> hold(g_send_lock); // (the reader counts them)
    udp_resets = g_udp_resets;
    udp_heard = PeerIndexOk(peer) && !NetplayMutated("udp_heard_any_peer") ? g_peers[peer].heard : g_udp_heard;
    return PeerIndexOk(peer) && g_peers[peer].steam != 0 ? NetSteamSessionState(g_peers[peer].steam) : -2;
}

bool NetSocketSteamLine(char *line, std::size_t size) {
    return NetSocketSteamLineOf(0, line, size);
}

bool NetSocketSteamLineOf(int peer, char *line, std::size_t size) {
    return PeerIndexOk(peer) && g_peers[peer].steam != 0 && NetSteamLine(g_peers[peer].steam, line, size);
}

namespace {

// STUN (RFC 5389): one Binding request from the link's own socket asks a public server which address and port
// this PC's datagrams leave the router with: the host's internet (WAN) address, shown for a friend outside the
// network. Asynchronous (a thread resolves the server and sends three requests); the answer is taken from the
// link's socket as it reads (NetSocketReceive), never handed to the link.
constexpr std::uint32_t kStunCookie = 0x2112A442;
std::atomic<int>        g_stun_state{0}; // 0 not asked, 1 asking, 2 answered, 3 no answer
COOP_LOCAL(g_stun_state, "this copy's sockets, peers and their counts (transport)");
Address                 g_stun_server{};
COOP_LOCAL(g_stun_server, "this copy's sockets, peers and their counts (transport)");
unsigned char           g_stun_id[12];
COOP_LOCAL(g_stun_id, "this copy's sockets, peers and their counts (transport)");
char                    g_wan[24] = "";
COOP_LOCAL(g_wan, "this copy's sockets, peers and their counts (transport)");
int                     g_wan_port = 0;
COOP_LOCAL(g_wan_port, "this copy's sockets, peers and their counts (transport)");
int                     g_local_port = 0;
COOP_LOCAL(g_local_port, "this copy's sockets, peers and their counts (transport)");
std::thread             g_stun_thread;          // coop-cand58: joined as the game ends (NetSocketStunStop)
COOP_LOCAL(g_stun_thread, "this copy's sockets, peers and their counts (transport)");
std::atomic<bool>       g_stun_stop{false};
COOP_LOCAL(g_stun_stop, "this copy's sockets, peers and their counts (transport)");
// (its waits, cut short by NetSocketStunStop)
void StunWait(int ms) {
    for (int waited = 0; waited < ms && !g_stun_stop.load(); waited += 20) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

struct AddressInfo { // addrinfo's layout (Windows and Linux on x64 agree up to ai_addr)
    int           flags, family, socktype, protocol;
    std::size_t   addrlen;
#if defined(_WIN32)
    char         *canonname;
    Address      *addr;
#else
    Address      *addr;
    char         *canonname;
#endif
    AddressInfo  *next;
};

bool Resolve(const std::string &host, std::uint32_t &out) {
    if (ParseAddress(host.c_str(), out)) {
        return true;
    }
    AddressInfo hints{};
    hints.family = 2; // IPv4
    hints.socktype = 2;
    AddressInfo *found = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, reinterpret_cast<const addrinfo *>(&hints), reinterpret_cast<addrinfo **>(&found)) != 0 || found == nullptr) {
        return false;
    }
    out = found->addr->address;
    freeaddrinfo(reinterpret_cast<addrinfo *>(found));
    return true;
}

// The answer, if data is one: its XOR-MAPPED-ADDRESS (or plain MAPPED-ADDRESS).
bool TakeStun(const unsigned char *data, int size) {
    if (size < 20 || data[0] != 0x01 || data[1] != 0x01 || std::memcmp(data + 8, g_stun_id, 12) != 0) {
        return false;
    }
    std::uint32_t cookie = (std::uint32_t) data[4] << 24 | (std::uint32_t) data[5] << 16 | (std::uint32_t) data[6] << 8 | data[7];
    if (cookie != kStunCookie || TestEnvIs("DC_NETPLAY_MUTATE", "stun_ignored")) {
        return cookie == kStunCookie;
    }
    int length = data[2] << 8 | data[3];
    for (int at = 20; at + 4 <= 20 + length && at + 4 <= size;) {
        int type = data[at] << 8 | data[at + 1];
        int len = data[at + 2] << 8 | data[at + 3];
        const unsigned char *value = data + at + 4;
        if ((type == 0x0020 || type == 0x0001) && len >= 8 && value[1] == 0x01 && at + 4 + 8 <= size) {
            bool          x = type == 0x0020;
            int           port = (value[2] << 8 | value[3]) ^ (x ? kStunCookie >> 16 : 0);
            unsigned char ip[4];
            for (int i = 0; i < 4; i++) {
                ip[i] = value[4 + i] ^ (x ? (unsigned char) (kStunCookie >> (24 - 8 * i)) : 0);
            }
            std::snprintf(g_wan, sizeof g_wan, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
            g_wan_port = port;
            g_stun_state = 2;
            std::fprintf(stderr, "netplay: internet address %s:%d (STUN; this PC listens on %d)%s\n", g_wan, port, g_local_port,
                         NetSocketWanLikelyCgnat() ? ": likely carrier-grade or strict NAT, so joining by address will not work; use a Steam friend" : "");
            return true;
        }
        at += 4 + ((len + 3) & ~3);
    }
    return true;
}

} // namespace

void NetSocketStunStart(const char *server, int local_port) {
    if (g_stun_state != 0 || g_socket == kNoSocket || server == nullptr || std::strcmp(server, "off") == 0) {
        return;
    }
    g_stun_state = 1;
    g_local_port = local_port;
    std::string spec = server;
    g_stun_thread = std::thread([spec] {
        std::size_t colon = spec.rfind(':');
        std::string host = colon == std::string::npos ? spec : spec.substr(0, colon);
        int         port = colon == std::string::npos ? 3478 : std::atoi(spec.c_str() + colon + 1);
        std::uint32_t address = 0;
        if (!Resolve(host, address)) {
            g_stun_state = 3;
            std::fprintf(stderr, "netplay: internet address: cannot find %s\n", host.c_str());
            return;
        }
        g_stun_server.family = 2;
        g_stun_server.port = NetOrder((std::uint16_t) port);
        g_stun_server.address = address;
        std::mt19937 random((unsigned) std::chrono::steady_clock::now().time_since_epoch().count());
        for (unsigned char &b : g_stun_id) {
            b = (unsigned char) random();
        }
        unsigned char request[20] = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
        std::memcpy(request + 8, g_stun_id, 12);
        for (int i = 0; i < 3 && g_stun_state == 1 && !g_stun_stop.load(); i++) {
            sendto(g_socket, (const char *) request, sizeof request, 0, ADDRESS(&g_stun_server), sizeof g_stun_server);
            StunWait(700);
        }
        StunWait(1500);
        int asking = 1;
        if (!g_stun_stop.load() && g_stun_state.compare_exchange_strong(asking, 3)) {
            std::fprintf(stderr, "netplay: internet address: no STUN answer from %s\n", spec.c_str());
        }
    });
}

// coop-cand58: the STUN asker stopped and joined as the game ends (NetplayStopThreads): its waits end at once. True when it ran.
bool NetSocketStunStop() {
    if (!g_stun_thread.joinable()) {
        return false;
    }
    g_stun_stop = true;
    g_stun_thread.join();
    return true;
}

// coop-joinagain: the socket closed, its outside address with it (not asked yet for the next one's port).
static void SocketClose() {
    if (ReaderStop()) { // coop-relaythread: no read of a socket being closed
        std::fprintf(stderr, "netplay: socket reader thread off (the socket closes)\n");
    }
    ReaderClear(); // (its unread datagrams go with it, as the system's buffer did)
    NetSocketStunStop();
    g_stun_stop = false;
    g_stun_state = 0;
    std::lock_guard<std::mutex> hold(g_send_lock);
#if defined(_WIN32)
    closesocket(g_socket);
#else
    close(g_socket);
#endif
    g_socket = kNoSocket;
}

const char *NetSocketWan(int &port) {
    port = g_wan_port;
    return g_stun_state == 2 ? g_wan : "";
}

bool NetSocketWanLikelyCgnat() {
    unsigned a = 0, b = 0;
    std::sscanf(g_wan, "%u.%u", &a, &b);
    return g_stun_state == 2 && ((a == 100 && b >= 64 && b < 128) || (g_local_port != 0 && g_wan_port != g_local_port));
}

namespace {

// coop-relaythread (v0.4 design part 6, steps 6.1 + 6.2; Jep 12-05: before v0.3): the 3p town load ran 42-99 ms over alone because the hub (player 1's
// copy) read the socket on its game thread, so players 2 and 3's pads, a host-less group elsewhere, went on only from inside his own load (HubUnderLoadWork's
// passes, each a whole Receive). Now one reader thread per copy owns the socket's receive side from the open to the close: it reads every datagram (UDP,
// then Steam's), offers each to the relay plan (netplay_wire.cpp: a joiner's tick packet goes on to its group from here, whether or not this copy's game
// thread is free) and to a taker (the catch-up's receiver, netplay_pieces.cpp), and queues the rest, in order, for NetSocketReceive. The sender's address
// goes with each queued datagram, so the reads by "the last datagram received" (NetSocketSenderPeer, KeepSender, TakeSenderAs, SendBack) are the
// popped datagram's, as they were the read one's. The peer table is written under g_send_lock; each change bumps g_peer_gen, and the relay plan
// carries the generation it was made against: a datagram read under another one is not relayed by a stale plan (the game thread's next plan does).
struct Queued {
    std::vector<unsigned char> bytes;
    Address                    from{};
    std::uint64_t              from_steam = 0;
    int                        verdict = kNetRxStale; // (the relay plan's: NetSocketReceivedVerdict)
};

constexpr std::size_t kReaderHeldMax = 4 << 20; // (as the socket's own receive buffer: a resync's window of pieces; past it the newest are dropped, as the system did)

struct Reader {
    std::thread                    thread;
    std::atomic<bool>              stop{false};
    std::mutex                     lock; // the queue
    std::deque<Queued>             queue;
    std::size_t                    held = 0;
    long long                      overflow = 0;
    int                            verdict = kNetRxStale; // (the game thread's: the last datagram NetSocketReceive gave)
    std::atomic<bool>              pass_due{false}; // (the taker's pass_done held something back: called again within a millisecond)
    std::mutex                     taker_lock;
    const NetSocketTaker          *taker = nullptr;
    std::atomic<NetSocketRelayFn>  relay{nullptr};

    // (the game's end: a joinable thread's destructor ends the program; NetSocketReaderStop stops it first, this is the last word)
    ~Reader() {
        stop = true;
        if (thread.joinable()) {
            thread.join();
        }
    }
};
Reader g_reader;
COOP_LOCAL(g_reader, "this copy's sockets, peers and their counts (transport)");
int PeerOf(const Address &from, std::uint64_t from_steam) { // (g_send_lock held, or the game thread, the table's one writer)
    for (int i = 0; i < kNetSocketPeers; i++) {
        const PeerAddr &p = g_peers[i];
        const bool      same = from_steam != 0 ? p.steam == from_steam
                                               : p.steam == 0 && p.udp.address != 0 && p.udp.address == from.address && p.udp.port == from.port;

        if (same) {
            return i;
        }
    }
    return -1;
}

// One datagram off the socket (then Steam's), into data, its sender into from / from_steam; 0 none. The reader thread's alone.
int ReadOne(unsigned char *data, std::size_t size, Address &from, std::uint64_t &from_steam) {
    for (;;) {
        from_steam = 0;
#if defined(_WIN32)
        int from_size = sizeof from;
        int got = (int) recvfrom(g_socket, (char *) data, (int) size, 0, (void *) &from, &from_size);
#else
        socklen_t from_size = sizeof from;
        int got = (int) recvfrom(g_socket, (char *) data, size, 0, reinterpret_cast<sockaddr *>(&from), &from_size);
#endif
#if defined(_WIN32)
        // coop-hostquit: the system's word that a datagram this socket sent found no one listening at its port (ICMP port
        // unreachable, WSAECONNRESET 10054): the peer's game is gone from that address. Counted; the next read goes on.
        // coop-dropfreeze test hook (DC_NETPLAY_TEST_NO_RESET=1): the word never comes, as across two PCs, where the other's
        // PC sends none (Windows Firewall drops a datagram to a closed port silently): a killed copy is then known by silence only.
        if (got < 0 && WSAGetLastError() == 10054) {
            static const bool no_reset = TestEnvOn("DC_NETPLAY_TEST_NO_RESET");

            if (!no_reset) {
                std::lock_guard<std::mutex> hold(g_send_lock);
                g_udp_resets++;
            }
            continue;
        }
#endif
        if (got > 0 && g_stun_state != 0 && from.address == g_stun_server.address && TakeStun(data, got)) {
            continue; // the STUN server's answer, not the other copy's
        }
        static const bool blocked = TestEnvInt("DC_NETPLAY_TEST_NAT_BLOCK", 0) != 0;
        COOP_LOCAL_FN(log) static bool said = false;
        // coop-steamsplit (mp-nat -OldGuest): the block said as the socket is first read, not at its first datagram dropped: a
        // copy nobody punched (the old guest went by Steam at once) never said it, though its "router" was shut all along.
        if (blocked && !said) {
            said = true;
            std::fprintf(stderr, "netplay: test: NAT block: every datagram but STUN's dropped\n");
        }
        if (got > 0 && InBlackout()) {
            continue; // coop-netfail: heard by no one while this copy's network is down
        }
        if (got > 0 && (blocked || g_test_cut)) {
            if (!said) {
                said = true;
                std::fprintf(stderr, "netplay: test: NAT block: every datagram but STUN's dropped\n");
            }
            continue;
        }
        if (got > 0) {
            std::lock_guard<std::mutex> hold(g_send_lock);

            g_udp_heard++;
            g_udp_from = from;
            for (PeerAddr &peer : g_peers) { // (coop-pt33dun: each peer's own count, below)
                if (peer.steam == 0 && peer.udp.address == from.address && peer.udp.port == from.port) {
                    peer.heard++;
                }
            }
            if (std::find(g_sent_to.begin(), g_sent_to.end(), std::make_pair((std::uint32_t) from.address, (std::uint16_t) from.port)) == g_sent_to.end()) {
                g_udp_fresh++;
                g_udp_fresh_from = from;
            }
        }
        if (got == 4 && std::memcmp(data, kPunch, 4) == 0) {
            continue; // a NAT punch (NetSocketPunch): it only opens the way
        }
        if (got > 0) {
            return got;
        }
        break;
    }

    // Nothing by UDP: anything over Steam (once it is up: a Steam host, or a guest joined through it).
    if (NetSteamSelf() != 0) {
        std::uint64_t steam_from = 0;

        for (;;) {
            const int got = NetSteamReceive(data, size, steam_from);

            // A NAT code a Steam guest sends (netplay.cpp, Host > NAT > Steam): where to punch, not link data.
            if (got > 6 && std::memcmp(data, "DCNAT ", 6) == 0) {
                std::lock_guard<std::mutex> hold(g_send_lock);
                g_nat_heard.assign(reinterpret_cast<const char *>(data) + 6, (std::size_t) got - 6);
                continue;
            }
            // coop-natonly: Steam carries the codes only (NetSocketSteamCodesOnly): anything else over it is dropped, so a
            // guest that came over Steam is never answered (no Hello back, no one-sided link).
            if (got > 0 && g_steam_codes_only) {
                COOP_LOCAL_FN(log) static bool said = false;

                if (!said) {
                    said = true;
                    std::fprintf(stderr, "netplay: nat: a guest came over Steam (steam:%llu): not taken, NAT > Steam plays direct only\n",
                                 (unsigned long long) steam_from);
                }
                continue;
            }
            if (got > 0) {
                std::memset(&from, 0, sizeof from);
                from_steam = steam_from;
                return got;
            }
            break;
        }
    }
    return 0;
}

// The reader's datagram: the relay plan's look, the taker's, else the queue.
bool Deliver(const unsigned char *data, int got, const Address &from, std::uint64_t from_steam) {
    int           peer;
    std::uint32_t gen;
    {
        std::lock_guard<std::mutex> hold(g_send_lock);
        peer = PeerOf(from, from_steam);
        gen = g_peer_gen;
    }
    int verdict = kNetRxStale;

    if (const NetSocketRelayFn relay = g_reader.relay.load(); relay != nullptr) {
        verdict = relay(data, got, peer, gen); // (its sends take g_send_lock themselves: none held here)
    }
    {
        std::lock_guard<std::mutex> hold(g_reader.taker_lock);

        // (coop-v04-relay: one passed on whole was another copy's, never this copy's catch-up's)
        if (verdict != kNetRxPassed && g_reader.taker != nullptr && g_reader.taker->take(data, got, peer)) {
            return true;
        }
    }
    std::lock_guard<std::mutex> hold(g_reader.lock);

    if (g_reader.held + (std::size_t) got > kReaderHeldMax) {
        if (g_reader.overflow++ % 1000 == 0) {
            std::fprintf(stderr, "netplay: socket reader: %zu bytes unread by the game: a datagram dropped (%lld so far)\n", g_reader.held, g_reader.overflow);
        }
        return false;
    }
    Queued q;

    q.bytes.assign(data, data + got);
    q.from = from;
    q.from_steam = from_steam;
    q.verdict = verdict;
    g_reader.held += (std::size_t) got;
    g_reader.queue.push_back(std::move(q));
    return false;
}

// Until the socket is readable (or Steam may have something, or the test impairment has a datagram due): at most ms.
void ReaderWait(int ms) {
#if defined(_WIN32)
    PollFd fd{g_socket, 0x0100, 0}; // POLLRDNORM

    WSAPoll(&fd, 1, ms);
#else
    pollfd fd{g_socket, POLLIN, 0};

    poll(&fd, 1, ms);
#endif
}

void ReaderRun() {
    std::vector<unsigned char> buffer(65536);

    while (!g_reader.stop.load()) {
        if (g_impair.on) {
            std::lock_guard<std::mutex> hold(g_send_lock);

            Release(); // (the test impairment's held datagrams, sent as they fall due: this thread runs every ms or two)
        }
        bool taken = false, any = false;
        int  read = 0;
        Address       from{};
        std::uint64_t from_steam = 0;

        for (int got; read < 512 && (got = ReadOne(buffer.data(), buffer.size(), from, from_steam)) > 0; read++) {
            any = true;
            taken = Deliver(buffer.data(), got, from, from_steam) || taken;
        }
        if (taken || g_reader.pass_due.load()) {
            std::lock_guard<std::mutex> hold(g_reader.taker_lock);

            g_reader.pass_due = g_reader.taker != nullptr && g_reader.taker->pass_done != nullptr && g_reader.taker->pass_done();
        }
        if (!any) {
            ReaderWait(g_reader.pass_due.load() || g_impair.on || NetSteamSelf() != 0 ? 1 : 5);
        }
    }
}

void ReaderStart() {
    if (g_reader.thread.joinable() || g_socket == kNoSocket) {
        return;
    }
    g_reader.stop = false;
    g_reader.thread = std::thread(ReaderRun);
    std::fprintf(stderr, "netplay: socket reader thread on (UDP port %d%s)\n", g_bound_port, NetSteamSelf() != 0 ? " and Steam" : "");
}

void ReaderClear() {
    std::lock_guard<std::mutex> hold(g_reader.lock);

    g_reader.queue.clear();
    g_reader.held = 0;
}

bool ReaderStop() {
    if (!g_reader.thread.joinable()) {
        return false;
    }
    g_reader.stop = true;
    g_reader.thread.join();
    return true;
}

} // namespace

void NetSocketSetRelay(NetSocketRelayFn relay) {
    g_reader.relay = relay;
}

void NetSocketSetTaker(const NetSocketTaker *taker) {
    std::lock_guard<std::mutex> hold_taker(g_reader.taker_lock);

    if (taker != nullptr) {
        // (what the reader queued before: the taker's first, in their order, as a thread of its own read them from the socket's buffer)
        std::lock_guard<std::mutex> hold(g_reader.lock);
        std::deque<Queued>          kept;

        kept.swap(g_reader.queue);
        for (Queued &q : kept) {
            if (q.verdict != kNetRxPassed && taker->take(q.bytes.data(), (int) q.bytes.size(), PeerOf(q.from, q.from_steam))) { // (its peer now, by its address: peers trade places)
                g_reader.held -= q.bytes.size();
            } else {
                g_reader.queue.push_back(std::move(q));
            }
        }
        if (taker->pass_done != nullptr) {
            g_reader.pass_due = taker->pass_done();
        }
    }
    g_reader.taker = taker;
}

int NetSocketReceivedVerdict() {
    return g_reader.verdict;
}

std::uint32_t NetSocketPeerGeneration() {
    std::lock_guard<std::mutex> hold(g_send_lock);

    return g_peer_gen;
}

bool NetSocketReaderStop() {
    return ReaderStop();
}

int NetSocketReceive(void *data, std::size_t size) {
    for (;;) {
        Queued q;
        {
            std::lock_guard<std::mutex> hold(g_reader.lock);

            if (g_reader.queue.empty() && (g_reader.thread.joinable() || g_socket == kNoSocket)) {
                return 0;
            }
            if (g_reader.queue.empty()) {
                // (no reader: the game's end, after NetplayStopThreads stopped it, where the worlds layer still waits for player 1's
                // word that he heard this copy leave: read here, as before the reader. starleave's player 2 closed with no answer.)
                Address             from{};
                std::uint64_t       from_steam = 0;
                COOP_LOCAL_FN(own) static std::vector<unsigned char> read(65536);
                const int           got = ReadOne(read.data(), read.size(), from, from_steam);

                if (got <= 0 || (std::size_t) got > size) {
                    return 0;
                }
                std::memcpy(data, read.data(), (std::size_t) got);
                g_from = from;
                g_from_steam = from_steam;
                g_reader.verdict = kNetRxStale; // (no plan judged it)
                return got;
            }
            q = std::move(g_reader.queue.front());
            g_reader.queue.pop_front();
            g_reader.held -= q.bytes.size();
        }
        if (q.bytes.size() > size) {
            continue; // (longer than the caller reads: dropped, as the system's read refused it, WSAEMSGSIZE)
        }
        std::memcpy(data, q.bytes.data(), q.bytes.size());
        g_from = q.from;
        g_from_steam = q.from_steam;
        g_reader.verdict = q.verdict;
        return (int) q.bytes.size();
    }
}

bool NetSocketValidAddress(const char *text) {
    std::uint32_t address = 0;

    return text != nullptr && ParseAddress(text, address) && address != 0;
}

const char *NetSocketLocalAddress() {
    COOP_LOCAL_FN(own) static char text[24] = "";

    if (text[0] != '\0') {
        return text;
    }

    constexpr int kInet = 2, kDatagram = 2, kUdp = 17;
#if defined(_WIN32)
    alignas(8) unsigned char wsa[1024];

    if (WSAStartup(0x0202, wsa) != 0) {
        return text;
    }

    std::uintptr_t probe = socket(kInet, kDatagram, kUdp);
#else
    int probe = socket(kInet, kDatagram, kUdp);
#endif

    if (probe == kNoSocket) {
        return text;
    }

    // A datagram socket "connected" to an outside address sends nothing; the system only picks the
    // interface its route leaves by, whose address getsockname then gives (the LAN one, not WSL's).
    Address outside{};
    Address local{};

    outside.family = kInet;
    outside.port = NetOrder(53);
    ParseAddress("8.8.8.8", outside.address);
#if defined(_WIN32)
    int size = sizeof local;
    bool ok = connect(probe, ADDRESS(&outside), sizeof outside) == 0 && getsockname(probe, &local, &size) == 0;
    closesocket(probe);
#else
    socklen_t size = sizeof local;
    bool ok = connect(probe, ADDRESS(&outside), sizeof outside) == 0 && getsockname(probe, reinterpret_cast<sockaddr *>(&local), &size) == 0;
    close(probe);
#endif

    if (ok && local.address != 0) {
        const auto *bytes = reinterpret_cast<const unsigned char *>(&local.address);

        std::snprintf(text, sizeof text, "%u.%u.%u.%u", bytes[0], bytes[1], bytes[2], bytes[3]);
    }

    return text;
}
void NetSocketPunch(const char *address, int port) {
    Address to{};

    if (g_socket == kNoSocket || !ParseAddress(address, to.address)) {
        return;
    }
    to.family = 2;
    to.port = NetOrder((std::uint16_t) port);
    std::lock_guard<std::mutex> hold(g_send_lock); // (the reader reads the sent-to list)
    sendto(g_socket, kPunch, 4, 0, ADDRESS(&to), sizeof to);
    NoteSentTo(to);
    g_udp_sent++;
}
void NetSocketUdpCounts(long long &sent, long long &heard, const char *&last_from) {
    std::lock_guard<std::mutex> hold(g_send_lock); // (the reader counts them)
    COOP_LOCAL_FN(own) static char text[24];
    const auto *bytes = (const unsigned char *) &g_udp_from.address;

    std::snprintf(text, sizeof text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(g_udp_from.port));
    sent = g_udp_sent;
    heard = g_udp_heard;
    last_from = text;
}
void NetSocketUdpFresh(long long &fresh, const char *&from) {
    std::lock_guard<std::mutex> hold(g_send_lock); // (the reader counts them)
    COOP_LOCAL_FN(own) static char text[24];
    const auto *bytes = (const unsigned char *) &g_udp_fresh_from.address;

    std::snprintf(text, sizeof text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(g_udp_fresh_from.port));
    fresh = g_udp_fresh;
    from = text;
}
void NetSocketTestCut() {
    g_test_cut = true;
}
void NetSocketSteamCodesOnly(bool on) {
    g_steam_codes_only = on;
}
const char *NetSocketNatHeard() {
    COOP_LOCAL_FN(own) static std::string heard; // (the reader writes g_nat_heard)
    std::lock_guard<std::mutex> hold(g_send_lock);

    heard = g_nat_heard;
    return heard.c_str();
}

namespace {
// A NAT code's host on this PC's own network (its internet address is this PC's): the LAN port its Hellos go to by
// broadcast as well, 0 when not looking.
int g_lan_port = 0;
COOP_LOCAL(g_lan_port, "this copy's sockets, peers and their counts (transport)");
} // namespace

void NetSocketLanSearch(int port) {
    if (g_socket == kNoSocket || port <= 0) {
        g_lan_port = 0;
        return;
    }
    int on = 1;
#if defined(_WIN32)
    const int ok = setsockopt(g_socket, 0xFFFF, 0x0020, (const char *) &on, sizeof on); // SOL_SOCKET, SO_BROADCAST
#else
    const int ok = setsockopt(g_socket, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
#endif
    g_lan_port = ok == 0 ? port : 0;
    if (ok != 0) {
        std::fprintf(stderr, "netplay: nat: cannot broadcast on the LAN\n");
    }
}

void NetSocketLanBroadcast(const void *data, std::size_t size) {
    Address to{};

    if (g_lan_port == 0 || g_socket == kNoSocket) {
        return;
    }
    to.family = 2;
    to.port = NetOrder((std::uint16_t) g_lan_port);
    to.address = 0xFFFFFFFFu; // 255.255.255.255
    sendto(g_socket, (const char *) data, (int) size, 0, ADDRESS(&to), sizeof to);
}

const char *NetSocketTakeLanSender() {
    if (g_lan_port == 0 || g_kept.address == 0 || g_kept_steam != 0) {
        return nullptr;
    }
    g_lan_port = 0;
    if (g_kept.address == g_peer.address && g_kept.port == g_peer.port) {
        return nullptr; // the punch got through after all
    }
    std::lock_guard<std::mutex> hold(g_send_lock);
    g_peer_gen++;
    g_peer = g_kept;

    const auto *bytes = (const unsigned char *) &g_peer.address;
    std::snprintf(g_peer_text, sizeof g_peer_text, "%u.%u.%u.%u:%u", bytes[0], bytes[1], bytes[2], bytes[3], (unsigned) NetOrder(g_peer.port));
    return g_peer_text;
}
