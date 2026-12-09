#include "coop/game_ns.hpp"
#include "coop/coop_actor.hpp" // coop-six: OtherOf
#include "coop/coop_rumble.hpp"

#include "coop/coop_actor.hpp"
#include "coop/coop_audio.hpp"
#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp" // coop-p12sweep4: ResidentPlayer
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_test.hpp" // coop-fishdesync: NetplayMutated

#include <cstdio>

#include <libpad.h>

#include "platform/config.hpp" // coop-fishdesync: this copy's own vibration option
#include "platform/input.hpp"
#include "gamepad.hpp" // coop-rumblepad's test: GamePad
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace {

struct Motors {
    unsigned char level[2] = {0, 0};
    int           timer[2] = {0, 0};
};

Motors        g_motors[coop::kMaxPlayers]; // each player's own motors but the walker's game pad (every copy alike; not game state)
COOP_LOCAL(g_motors, "this copy's controller motors (IO)");
int           g_device = -1;               // the controller this copy last shook, -1 none
COOP_LOCAL(g_device, "this copy's controller motors (IO)");
unsigned char g_said[2] = {0, 0};          // what the log last said was sent (and to which controller)
COOP_LOCAL(g_said, "this copy's controller motors (IO)");
int           g_said_device = -2;
COOP_LOCAL(g_said_device, "this copy's controller motors (IO)");
coop::MaybePlayer g_said_owner;
COOP_LOCAL(g_said_owner, "this copy's controller motors (IO)");

// The player the game's own walker (Chara, CharaMain) is on this copy: player 1 together; apart, this copy's player;
// while her town event runs on the game's pad (CoopWorldsP2Drives), player 2 (R3 S7b: the event's starter, players 2-6).
// coop-p12sweep4 (the class "the game's player is player 1", GamePlayerIndex's rule): together it was player 1 on every copy, so in a group
// player 2 leads (player 1 gone from the floor) the game's own blows on the game's player (retail's BtCheckDamageProc on the game pad) shook
// nobody: the leader's copy took them for player 1's, who was not there. Now the player the game's globals play (ResidentPlayer: player 1, a
// group's leader, a story taker). DC_COOP_MUTATE=rumble_walker_one (twin): player 1, as before.
coop::MaybePlayer WalkerPlayer(coop::MaybePlayer local) {
    if (CoopWorldsP2Drives()) {
        return coop::PlayerFromWire(CoopWorldsEventPadPlayer());
    }
    if (CoopWorldsPairApart()) {
        return local;
    }
    const coop::MaybePlayer resident = coop::Resident();

    return resident.has() && !coop::Mutated("rumble_walker_one") ? resident : coop::MaybePlayer(coop::kHost);
}

// The send's line, when what goes out (or where) changes.
void Say(coop::MaybePlayer local, int device, coop::MaybePlayer owner, const unsigned char *sent) {
    if (sent[0] == g_said[0] && sent[1] == g_said[1] && device == g_said_device && owner == g_said_owner) {
        return;
    }
    g_said[0] = sent[0];
    g_said[1] = sent[1];
    g_said_device = device;
    g_said_owner = owner;
    std::fprintf(stderr, "coop-rumble: copy of p%d: player %d's motors (%d %d) to controller %d at link tick %lld\n", local.n(), owner.n(), sent[0], sent[1],
                 device + 1, (long long) NetplayLinkTick());
}

// coop-rumblepad's test (DC_COOP_TEST_RUMBLE_ALONE=N): every N sends while this copy's link is down (playing on alone, recording for a
// catch-up or not), the game pad's big motor as retail's BtCheckDamageProc sets it for a blow (CGamePad::SetVibration(1, 0xE6, 0x16)).
// Its line names the link's answer (NetplayLocalPlayer: 0 alone, 1 recording) so a row sees both.
void CoopRumbleTestStep(bool linked, coop::MaybePlayer local) {
    struct Test {
        int  job = -1;
        int  every = 0;
        bool was_linked = false;
        int  alone = 0;
    };
    COOP_LOCAL_FN(test) static Test t;

    if (t.job != TestJobGeneration()) { // (a warm pair's job: its own switch, counted afresh)
        t = Test{TestJobGeneration(), TestEnvInt("DC_COOP_TEST_RUMBLE_ALONE", 0)};
    }
    // (coop-p12sweep4: DC_COOP_TEST_RUMBLE_LINKED=N: every N sends while linked, the same blow on the game pad, every copy alike)
    static const int linked_every = TestEnvInt("DC_COOP_TEST_RUMBLE_LINKED", 0);
    COOP_LOCAL_FN(test) static int       linked_sends = 0;

    if (linked && linked_every > 0 && ++linked_sends % linked_every == 0) {
        std::fprintf(stderr, "coop-rumble: test: copy of p%d, linked, the game pad's blow (1 230 22) at link tick %lld\n", local.n(), (long long) NetplayLinkTick());
        GamePad.SetVibration(1, 0xE6, 0x16);
    }
    if (t.every <= 0) {
        return;
    }
    if (linked) {
        t.was_linked = true;
        return;
    }
    if (!t.was_linked || !local.has() || ++t.alone % t.every != 0) {
        return;
    }
    std::fprintf(stderr, "coop-rumble: test: copy of p%d, %d sends after its link went down (the link's answer %d): the game pad's blow (1 230 22) at link tick %lld\n",
                 local.n(), t.alone, coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    GamePad.SetVibration(1, 0xE6, 0x16);
}

} // namespace

void CoopRumbleFor(coop::MaybePlayer player, int motor, int intensity, int duration) {
    if (player.none() || motor < 0 || motor >= 2 || duration < 0 || duration > 1200) {
        return;
    }

    Motors &m = g_motors[player.get().slot()];

    m.timer[motor] = duration;
    m.level[motor] = (unsigned char) (motor == 0 ? intensity != 0 : intensity);
}

void CoopRumbleNote(bool game, int motor, int intensity, int duration) {
    const int owner = coop::SoundOwnerPlayer();

    if (!game || owner == 0 || coop::Mutated("rumble_owner_off")) {
        return;
    }

    CoopRumbleFor(coop::PlayerFromWire(owner), motor, intensity, duration);
}

void CoopRumbleStopAll() {
    for (Motors &m : g_motors) {
        m = Motors{};
    }
}

void CoopRumbleSend(const unsigned char *game, int enabled) {
    // coop-fishdesync: while linked the game's pad keeps its vibration on on every copy (gameloop.cpp); this copy's own option
    // (Options' Vibration, its config) decides here whether its controller is sent any of it.
    if (NetplayOwnsPads() && !NetplayMutated("pad_record_own")) {
        enabled = enabled && dc::platform::ConfigGet().options.vibration ? 1 : 0;
    }
    // Every player's timers, as CGamePad::Step steps the game's.
    for (Motors &m : g_motors) {
        for (int motor = 0; motor < 2; motor++) {
            if (!enabled) {
                m.level[motor] = 0;
            }

            if (m.timer[motor] > 0) {
                m.timer[motor]--;
            } else {
                m.timer[motor] = 0;
                m.level[motor] = 0;
            }
        }
    }

    // coop-rumblepad (Jep's v0.3 split screen playtest 11-30: "when P2 gets hit in splitscreen, P1s controller vibrates"): a copy
    // whose link went down (the pair apart: she went into the Divine Beast Cave alone, "link down ... this copy plays on alone") is
    // still its own player, the game's walker on it, on its own controller. It read NetplayLocalPlayer(), which is 0 there (and 1 on
    // any copy recording for a catch-up), and sent retail's way, to pad 0: this process's first controller, which in a split screen
    // (every copy on one PC, each opening every controller) is player 1's, so her hits shook his controller. Now this copy's player
    // (NetplayOwnPlayer: the link's player, kept through the link going down, recording or not) on its own controller. Only single
    // player (no player at all) sends to pad 0. DC_COOP_MUTATE=rumble_alone_first (the twin): a copy whose link is down sends to pad 0.
    const bool up = NetplayLinkUp();
    const coop::MaybePlayer local = coop::OwnPlayer();

    CoopRumbleTestStep(up, local);

    // Single player: one player, the game's walker, as retail.
    if (!local.has() || (!up && coop::Mutated("rumble_alone_first"))) {
        if (local.has()) {
            Say(local, 0, local, game);
            g_device = 0;
        }
        scePadSetActDirect(0, 0, const_cast<unsigned char *>(game));
        return;
    }

    // Its link down, this copy is its own game's walker.
    const coop::MaybePlayer walker = up ? WalkerPlayer(local) : local;

    if (coop::Mutated("rumble_retail")) {
        Say(local, 0, walker, game);
        g_device = 0;
        scePadSetActDirect(0, 0, const_cast<unsigned char *>(game));
        return;
    }

    // This copy's player's motors: the game's when it plays the walker, and their own from here (their own steps' and hits'),
    // the stronger of the two. Never another player's.
    const bool    own_walker = walker == local;
    const Motors &own = g_motors[local.get().slot()];
    unsigned char mine[2];

    for (int motor = 0; motor < 2; motor++) {
        const unsigned char from_game = own_walker && enabled ? game[motor] : 0;

        mine[motor] = from_game > own.level[motor] ? from_game : own.level[motor];
    }

    const int device = NetplayOwnPad();

    // A controller this copy no longer plays is let go (never another player's: only the one this copy shook).
    if (g_device >= 0 && g_device != device) {
        InputSetRumble(g_device, {});
    }

    Say(local, device, local, mine);
    g_device = device;

    if (device >= 0) {
        InputSetRumble(device, {mine[0] != 0, mine[1]});
    }
}
