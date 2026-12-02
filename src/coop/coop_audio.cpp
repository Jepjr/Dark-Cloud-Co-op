#include "coop/game_ns.hpp"
#include "coop/coop_audio.hpp"
#include "coop/coop_present.hpp" // coop-router
#include "coop/coop_party.hpp"   // coop-entrance2: PlayerDrawnAt
#include "coop/coop_actor.hpp"   // coop-farcull: ActorLocalIndex
#include "coop/coop_player.hpp" // R3 S5: ForEachBody
#include "snd.hpp"              // coop-pt1109c: SndBgmLoad, SndBgmPlay, SndBgmStop

namespace dc::game {
enum class BgmPlayState : int; // repin: snd.cpp's (Stopped 0, Playing 1, Paused 2), out of its anonymous namespace (recipe 0052)
extern int          now_bgm_no; // coop-pt1109c: ps2/src/snd.cpp
extern BgmPlayState now_bgm_play;
extern int          now_bgm_vol;
extern float        now_bgm_fade_vol;
// coop-splitaudio (snd.cpp, recipe 0072): this copy's own driver, apart from the game's words above.
void SndCoopDriverFollowWords();
bool SndCoopDriverPlaySet(int set_no);
int  SndCoopDriverBgmNo();
int  SndCoopDriverBgmPlay();
} // namespace dc::game

#include <libvu0.h>

#include <algorithm>
#include <array> // repin: snd.cpp's tables are std::arrays now
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "boxvu0.hpp"
#include "btmisc.hpp"
#include "camera.hpp"
#include "camerafollow.hpp"
#include "character.hpp"
#include "dun/gameloop.hpp"
#include "itemdata.hpp" // coop-comboaudio: CHARA_*
#include "menu_draw.hpp"
#include "monstorunit.hpp"
#include "shot_freefuncs.hpp"
#include "snd.hpp"
#include "sound.hpp"
#include "sound_effect.h"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_camera.hpp"
#include "coop/coop_combat.hpp" // coop-comboaudio: PartnerMeleeKey
#include "coop/coop_core.hpp"
#include "coop/coop_interact.hpp" // coop-pt3xiao: SpotRunMember
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_town.hpp" // coop-soundpt: CoopTownListener
#include "coop/netplay.hpp"
#include "coop/netplay_session.hpp" // coop-pt3-split4music: NetSessionNow
#include "coop/coop_split.hpp"  // coop-splitscreen: each sound once
#include "coop/coop_audioboard.hpp" // coop-splitaudio: each sound once per audio output
#include "platform/config.hpp"  // coop-splitscreen: ConfigGet (player 1's volume)
#include "coop/coop_worlds.hpp" // coop-splitscreen: CoopWorldsApart
#include "audio/mixer.hpp"      // coop-splitscreen: player 1's volume
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

// snd.cpp's state that picks a sound's table row (GetSeInfo).
namespace dc::game {
extern int now_voice_set;
extern int se_table_no;
extern int basic_se_table_no;
extern sceVu0FVECTOR camera_pos;
extern sceVu0FVECTOR camera_dir;
// repin: snd.cpp's tables, out of its anonymous namespace (recipe 0052).
extern SND_SE_INFO                     se_info[2801];
extern SND_SE_INFO                     geo[199];
extern SND_SE_INFO                     dun[199];
extern std::array<SND_SE_INFO *, 101>  cap_se_info;
extern std::array<SND_SE_INFO *, 11>   voice_info;
extern SND_SE_INFO                     special_se_info[65];
void SndSePlay(int se_no, float volume, float pan, int voice); // repin: snd.cpp's, out of its anonymous namespace (recipe 0052)
} // namespace dc::game

// btmisc.cpp's crossfade state, which retail steps as it always does.
namespace dc::game {
extern bool  battle_music_active; // was BtBattleMusic_Flag (an int) at 6ec3b808
extern int   battle_music_wait;   // was BtBattleMusic_Wait
extern float battle_music_volume; // was BtBattleMusic_Vol
void         BtBattleMusic_Excg(float distance, float *field_volume, float *battle_volume);

extern const std::array<s32, 6> defWeapon__6; // game/dun/gameloop.cpp: each member's starter weapon (no warning for it, as motionDrive)
extern int BtEventMode;
extern s32 mode;
extern s32 gameTask; // ps2/src/dun/gameloop.cpp
extern CCharacter *Chara; // editloop.cpp: the town's player
} // namespace dc::game

namespace coop {
bool PresentEngine(); // coop_opener.hpp (not included: its PlayerPresenting(int) would meet this file's own)
// coop-onesound (below): whether this copy leaves the shared sounds to player 1's window on this PC, and its ambient port volume.
bool SharedSoundsElsewhere();
int  AmbientPortVolume(int volume);
bool SharedLoopSe(int se_no);
bool SharedFlatSe(int se_no);
}

namespace coop {

// coop-comboaudio (the combo rows): the key sounds each player's attack plays, in order (KeySoundRecord: the player's through
// SndSePlay, hers through PartnerSound). Read by the test bot only; nothing in the tick reads it.
namespace {
struct KeySounds {
    int list[kMaxPlayers][64] = {};
    int count[kMaxPlayers] = {};
} g_key_sounds;
COOP_LOCAL(g_key_sounds, "this copy's sound: what it plays and for whom (presentation)");

bool KeySound(int se_no) {
    return (se_no >= SE_CHARA_ACTION && se_no <= SE_CHARA_ACTION_4) || (se_no >= SE_CHARA_SHOUT && se_no <= SE_CHARA_SHOUT_4) || se_no == SE_GORO_SMASH;
}
} // namespace

void KeySoundRecord(int player, int se_no) {
    if (player < 1 || player > kMaxPlayers || !KeySound(se_no) || g_key_sounds.count[player - 1] >= 64) {
        return;
    }
    g_key_sounds.list[player - 1][g_key_sounds.count[player - 1]++] = se_no;
}

void KeySoundsClear(int player) {
    g_key_sounds.count[player - 1] = 0;
}

int KeySoundsRead(int player, const int **list) {
    *list = g_key_sounds.list[player - 1];
    return g_key_sounds.count[player - 1];
}

namespace {

// Where a placed sound is heard at full volume and where it fades out: the player's footsteps'
// (SndPlayFootSound), as the partner's own sounds are (coop_combat.cpp).
constexpr float kNear = 50.0f;
constexpr float kFar = 300.0f;

// shot_freefuncs.cpp's floors of each dungeon: the last floor has no battle music.
constexpr int kMaxFloor[7] = {15, 17, 18, 18, 15, 25, 100};

// The ambient port's battle sequence (SetBattleStyle's SndAmbientPlay(0)).
constexpr int kBattleSequence = 0;

// Steps without a SetBattleStyle before this copy's own battle music lets go (a floor change, the
// town); a pause menu is shorter.
constexpr int kMusicIdleSteps = 600;

bool Logging() {
    COOP_TEST_SWITCH(bool, on, TestEnv("DC_COOP_AUDIO_LOG") != nullptr); // (coop-warmconvert WS7 round 4: a job switch)
    return on;
}

// The tests' mutation twins (DC_COOP_AUDIO_MUTATE): each breaks one feature, and its test must fail.
//   listener  every copy listens from the player's camera
//   music     every copy's battle music follows the player's nearest monster, as the game's does
//   voice     the partner speaks from the game's voice set (the player's)
//   flat      the player's own sounds play flat on the partner's copy, as retail plays them
//   bgm       once this copy's battle music has played, its field music stays down at the battle mix
//   menuse    a menu's sounds play on both linked copies, not only its owner's (coop-menuse)
//   chestflat the player's chest, Atla and gate key presentations play flat on the partner's copy, as retail plays them
//             (coop-chestsound)
// The value is copied: the environment may move once something else sets a variable.
// coop-warmconvert (WS7 round 4): read again at each job on a warm pair (a twin's mutation as its job's own,
// lib\ServePool.ps1 ServeJobMutations; DC_COOP_MUTATE=switch_stale: once a process).
// coop-pt1109c (Jep's 11-09 playtest 1o: she joined P1 in B5's opening and the scene had no music): the state set carries the game's words for the music (now_bgm_no,
// now_bgm_play, snd.cpp), not the sound driver's own track, which is this copy's. A join into a running scene left the words saying the scene's track played while the
// driver had whatever this copy last loaded, stopped by the zone's load, and the scene's start had run before the join, so nothing ever started it; the next SndBgmLoad of
// that number returns at once, as the word already says it. After an apply the driver is made to match the words: a track this copy hasn't got is loaded and started, a
// track this copy already plays goes on undisturbed. DC_COOP_MUTATE=no_bgm_carry (twin): as before. Open: SndBgmPlay's sequence number isn't in the set (retail
// keeps no word for it); the track starts at sequence 0, as all but the scripts' own _BGM_PLAY calls have it.
// (coop-splitaudio: now only a state set that moves this copy does that; one that leaves it where it was keeps its own track:
// AudioSnapshotApplied. The driver's own words are snd.cpp's coop_drv_bgm_*.)

bool AudioMutated(const char *what) {
    COOP_TEST_MUTATED("DC_COOP_AUDIO_MUTATE", what, kMutateWhole);
}

// coop-menuse: whose the sounds played now are (SoundOwner).
struct Owner {
    int  player = 0;
    bool menu_only = false;
} g_owner;
COOP_LOCAL(g_owner, "this copy's sound: what it plays and for whom (presentation)");

// The menu's own sounds (ComMenuSePlay's) and the lock-on's.
bool MenuSound(int se_no) {
    return (se_no >= MENU_SOUND_CURSOR && se_no <= MENU_SOUND_REFUSE) || se_no == SE_LOCK_ON;
}

// Whether the sound belongs on the other player's copy, not this one. Logged (DC_COOP_AUDIO_LOG) for every owned
// sound and for every menu sound nobody owns while linked, so a test reads each copy's.
bool OthersSound(int se_no) {
    const int  local = coop::LinkPlayer().n();
    const bool owned = g_owner.player != 0 && (!g_owner.menu_only || MenuSound(se_no));

    if (!owned) {
        if (Logging() && local != 0 && MenuSound(se_no)) {
            std::printf("coop-audio: menu sound %d of nobody played on player %d's copy\n", se_no, local);
        }
        return false;
    }

    const bool others = local != 0 && local != g_owner.player && !AudioMutated("menuse");

    if (Logging()) {
        std::printf("coop-audio: menu sound %d of player %d %s on player %d's copy\n", se_no, g_owner.player,
                    others ? "left out" : "played", local);
    }
    return others;
}

// Whether the sound is one player's alone now (a SoundOwner's), wherever it is heard.
bool OwnedNow(int se_no) {
    return g_owner.player != 0 && (!g_owner.menu_only || MenuSound(se_no));
}

bool PartnerOnFloor() {
    return Enabled() && CurBody().visible && CurBody().chara != nullptr;
}

// This copy hears from the partner: player 2's copy while the cameras are independent.
bool PartnerListens() {
    // (coop-six5 F0b: any copy whose own body is not the resident hears from it, in its own slot)
    BodyScope own(ViewSlot()); // (R3 S5: the view slot, coop_core.hpp)
    LintSite  site("audio");
    // (R3 S11, Jep 11-29: a copy whose own player is the game's player (a joiner's copy apart) hears as the game, from the globals: its slot
    // is a record no step keeps. DC_COOP_MUTATE=resident_body_read (twin): its slot read, as before.)
    return !ScopeIsResident() && PartnerOnFloor() && PresentsOwnBody() && IndependentCameras();
}

// ---------------------------------------------------------------------------------------------
// coop-splitscreen (the developer 11-20): in split screen every copy plays into the same speakers, so each sound plays on one copy:
// player 1's (view 0) plays the music and every sound that is nobody's and placed nowhere; a placed sound plays on the copy of
// the player nearest it (the players' lockstep positions: the same answer on every copy; a tie goes to the lower player
// number); a player's own sounds (a SoundOwner's) on that player's copy, as before. Not split: every copy as before.
// DC_COOP_AUDIO_MUTATE=split_all (the twin): every view plays everything, as two windows do.
// DC_SPLIT_SOUND_LOG=1: one line per sound and copy, "split-sound: <kind> <se> tick <t>: played|left (nearest player <n>)".
// coop-splitaudio (Jep 11-22): the rule is per audio OUTPUT, not per split screen (coop_audioboard.hpp): the copies playing into
// one output (a split screen's views, windows on one PC on one device) play each sound once among themselves; "player 1's copy"
// is the lowest player on the output, and "the nearest player" the nearest of the players on it (a player on another output,
// another PC or a window with its own speakers, has its own copy there that plays it). A copy alone on its output plays
// everything, as before. The lines keep their "split-sound:" name.

bool SplitSoundLogging() {
    static const bool on = TestEnvIs("DC_SPLIT_SOUND_LOG", "1");
    return on;
}

// (the twin answers "played" everywhere, and still says so)
bool SplitGates() {
    return AudioOutputShared();
}

// Where player number p (1 up) stands in the lockstep state, nullptr when not on this copy's floor. The player table is the
// rule (design-for-six); the positions known today are player 1's (the resident body) and player 2's (the partner slot).
const float *PlayerStands(int p) {
    if (p == 1) {
        return CharaMain.pos;
    }
    // coop-splitscreen (the developer's playtest 3: "P2 can't hear themselves pick up gilda bags"): her body on the floor, not "drawn this tick":
    // her step runs with CurBody().visible off (coop_core: it goes on at the step's end), so every sound of her step (her gold's,
    // her pickups', her swings and hits, all placed where she stands) found no player 2 and went to player 1's copy, which plays it
    // from his camera, far from her: too faint to hear. DC_COOP_AUDIO_MUTATE=split_partner_hidden (twin): drawn this tick, as before.
    // coop-foldaudio (v0.3 same rules): every other player where its own body stands (players 3-6 stood nowhere: a sound of theirs
    // was placed at the lowest output's player). DC_COOP_AUDIO_MUTATE=voice_two_only (twin): player 2's alone, as before.
    if (p < 2 || p > kMaxPlayers || (p != NetplayPairPartner() && (AudioMutated("voice_two_only") || !NetplaySeatPlays(coop::PlayerFromWire(p))))) { // (coop-stayer36c: the pair partner)
        return nullptr;
    }
    BodyScope body(BodySlotOf(p));

    if (AudioMutated("split_partner_hidden") ? PartnerOnFloor() : Enabled() && CurBody().chara != nullptr && CurBody().loaded_chara >= 0) {
        return CurBody().pos; // (its body's row: g_bodies outlives the scope)
    }
    return nullptr;
}

int NearestPlayer(const float *at) {
    if (CoopWorldsApart()) { // apart: this copy's world holds its own player alone
        return coop::OwnPlayer().or_host().n();
    }
    int   best = 0;
    float best_d = 0.0f;
    for (int index = 0; index < kMaxPlayers; index++) {
        // (coop-splitaudio: the players on this copy's output; DC_COOP_AUDIO_MUTATE=output_all_players (twin): every player)
        const bool   here = AudioOnOutput(ActorNumber(index)) || AudioMutated("output_all_players");
        const float *pos = here && ActorPresent(index) ? PlayerStands(ActorNumber(index)) : nullptr;
        if (pos == nullptr) {
            continue;
        }
        const float dx = pos[0] - at[0];
        const float dy = pos[1] - at[1];
        const float dz = pos[2] - at[2];
        const float d = dx * dx + dy * dy + dz * dz;
        if (best == 0 || d < best_d) { // (strictly nearer: a tie keeps the lower number)
            best = ActorNumber(index);
            best_d = d;
        }
    }
    return best != 0 ? best : AudioOutputLowest();
}

// A placed sound (at: the world's position), not one player's own: true where this copy plays it.
bool SplitHears(const float *at, int se_no, const char *kind) {
    if (!SplitGates()) {
        return true;
    }
    const int  nearest = at != nullptr ? NearestPlayer(at) : AudioOutputLowest();
    const bool here = nearest == coop::OwnPlayer().or_host().n() || AudioMutated("split_all");
    if (SplitSoundLogging()) {
        std::printf("split-sound: %s %d tick %lld: %s (nearest player %d)\n", kind, se_no, (long long) NetplayLinkTick(), here ? "played" : "left",
                    nearest);
    }
    return here;
}

// A sound nobody owns and nothing places (the game's flat ones): player 1's copy alone.
bool SplitFlat(int se_no, const char *kind) {
    if (!SplitGates()) {
        return true;
    }
    // coop-splitscreen (playtest 3): a sound a player causes is that player's, on their own copy: one inside a player's menu-only owner
    // (their fishing, their Georama, their combat's own) that is not a menu sound went to player 1's copy as nobody's; and apart each
    // copy's world is its own (no other copy plays its flat sounds: player 1's copy dropped hers, her own gold among them).
    // DC_COOP_AUDIO_MUTATE=split_flat_p1 (twin): player 1's copy alone, as before.
    const bool before = AudioMutated("split_flat_p1");
    const int  owner = g_owner.player;
    const bool apart = !before && CoopWorldsApart();
    // (coop-splitaudio: player 1's copy is the output's lowest player; an owner on another output has its own copy play it there,
    // and this output's lowest plays it here)
    const int  me = coop::OwnPlayer().or_host().n();
    const int  lowest = AudioOutputLowest();
    const bool here = AudioMutated("split_all") ||
                      (before || (!apart && owner == 0) ? me == lowest : apart || me == (AudioOnOutput(owner) ? owner : lowest));
    if (SplitSoundLogging()) {
        std::printf("split-sound: %s %d tick %lld: %s (flat: %s)\n", kind, se_no, (long long) NetplayLinkTick(), here ? "played" : "left",
                    apart ? "this copy's own world" : !before && owner != 0 ? "its player's copy" : "player 1's copy");
    }
    return here;
}

// An owned sound that passed OthersSound (its owner's copy): logged so the test sees every copy's answer.
void SplitOwned(int se_no, const char *kind) {
    if (SplitGates() && SplitSoundLogging()) {
        std::printf("split-sound: %s %d tick %lld: played (player %d's own)\n", kind, se_no, (long long) NetplayLinkTick(), g_owner.player);
    }
}

// coop-splitaudio step 5 (Jep 11-22, research 4.1 B and 4.5): a placed sound on a copy sharing its output is the nearest player's
// copy's (SplitHears), so its volume comes from the distance to that player's own body, not to the camera, which can sit far
// behind them ("faint because the camera is far"); its pan stays the camera's (that pane's view). Alone on its output: retail's
// camera distance. DC_COOP_AUDIO_MUTATE=distance_camera (twin): the camera's, as before.
void PlacedVolPan(int se_no, float *volume, float *pan, const float *at, float near_dist, float far_dist) {
    SndGetVolPan(volume, pan, const_cast<float *>(at), near_dist, far_dist);
    const float *body = AudioOutputShared() && !AudioMutated("distance_camera") ? PlayerStands(AudioOutputSelf()) : nullptr;
    if (body == nullptr) {
        return;
    }
    const float dx = body[0] - at[0];
    const float dy = body[1] - at[1];
    const float dz = body[2] - at[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    float       level = d < near_dist ? 1.0f : d > far_dist ? 0.0f : 1.0f - (d - near_dist) / (far_dist - near_dist);
    level = level * (0.7f + 0.3f * std::abs(*pan)) * 1.4f; // (retail's pan weighting and gain, SndGetVolPan's)
    if (SplitSoundLogging()) {
        std::printf("split-sound: volume of %d tick %lld: %.0f from player %d, %.0f from the camera: %.2f (the camera's %.2f)\n", se_no,
                    (long long) NetplayLinkTick(), d, AudioOutputSelf(), DistVector(camera_pos, const_cast<float *>(at)), level, *volume);
    }
    *volume = level;
}

// The voice repeat guard (research 4.5): on copies sharing an output, the same voice sound (its id in its voice set) started by
// another copy within kVoiceGuardMs is not played again here (three Toans swinging at once through the same sample: one voice,
// not three stacked). key: the voice set and the id. DC_COOP_AUDIO_MUTATE=voice_guard_off (twin): every copy plays it.
constexpr int kVoiceGuardMs = 60;

bool VoiceRepeatDrops(int se_no, int set_no) {
    if (se_no < 400 || se_no >= 500 || !AudioOutputShared() || AudioMutated("voice_guard_off")) {
        return false;
    }
    const int  key = 1000 * (set_no + 1) + se_no;
    const bool repeat = AudioBoardVoiceRecent(key, kVoiceGuardMs);
    if (!repeat) {
        AudioBoardVoiceStamp(key);
    }
    if (Logging() || SplitSoundLogging()) {
        std::fprintf(stderr, "coop-audio: voice guard: sound %d of voice set %d %s on player %d's copy at link tick %lld\n", se_no, set_no,
                     repeat ? "dropped (another copy on this output played it)" : "played", AudioOutputSelf(), (long long) NetplayLinkTick());
    }
    return repeat;
}

// ---------------------------------------------------------------------------------------------
// Sound rows, as snd.cpp's GetSeInfo and GetPortNo pick them.

SND_SE_INFO *SeInfo(int se_no) {
    static SND_SE_INFO *const basic[2] = {geo, dun};

    if (se_no < 0 || se_no >= 2800) {
        return nullptr;
    }
    if (basic_se_table_no >= 0 && se_no >= 100 && se_no < 300) {
        return basic[basic_se_table_no] + (se_no - 100);
    }
    if (se_no >= 300 && se_no < 400 && se_table_no >= 0 && cap_se_info[se_table_no] != nullptr) {
        return cap_se_info[se_table_no] + (se_no - 300);
    }
    if (se_no >= 400 && se_no < 500 && now_voice_set >= 0 && voice_info[now_voice_set] != nullptr) {
        return voice_info[now_voice_set] + (se_no - 400);
    }
    return &se_info[se_no];
}

int PortOf(const SND_SE_INFO *info) {
    return info->port >= 0 ? info->port : MIDI_PORT_SE_DEFAULT;
}

int HardwarePan(float pan) {
    return static_cast<int>(63.0f * std::clamp(pan, -1.0f, 1.0f)) + 64;
}

int Level(const SND_SE_INFO *info, int volume, float scale) {
    int level = volume;
    if (info->vol_no < 0) {
        level = 127;
    } else if (volume < 0) {
        level = CSnd.GetSeInfTbl()[info->vol_no * 2 + 1];
    }
    return std::clamp(static_cast<int>(static_cast<float>(level) * scale), 0, 127);
}

// coop-chestsound (Jep's pack 8 playtest, 2026-11-04: player 2 heard player 1 open a chest from across the floor): retail plays
// a presentation's sounds flat, as its opener is the one listening, but the player's presentation runs on the partner's copy
// too. His chest's and gate key's own sounds; their jingles are SndSPSePlay's (PlayerPresenting).
bool PresentationSound(int se_no) {
    return se_no == SE_CHEST_OPEN_BIG || se_no == SE_CHEST_OPEN_SMALL || se_no == SE_GATE_KEY_GET;
}

// Whether the game's task is one of the player's presentations (a chest's, an Atla's, a gate key's), which play the jingles.
bool PlayerPresenting() {
    if (PresentEngine()) { // coop-opt7: his presentation as this copy's engine (his copy alone)
        return true;
    }
    return mode == 3 && BtEventMode == 0 &&
           (gameTask == GAME_TASK_BOX_BIG_INIT || gameTask == GAME_TASK_BOX_BIG_LOOP || gameTask == GAME_TASK_BOX_SMALL_INIT ||
            gameTask == GAME_TASK_BOX_SMALL_LOOP || gameTask == GAME_TASK_ATRA_GET_INIT || gameTask == GAME_TASK_ATRA_GET_LOOP ||
            gameTask == GAME_TASK_GATE_KEY_LOOP);
}

// ---------------------------------------------------------------------------------------------
// The player's own unplaced sounds, placed where he stands on the partner's copy.

// What the player's fighting sounds: throws, drinks, hits on and by him, gems and bombs, his weapon
// breaking, Goro's smash, falling into water, and his voice set's sounds. His motions' own sound
// events are added from CharaMain's table.
bool PlayerSound(int se_no) {
    switch (se_no) {
        case SE_FIRE_GEM:
        case SE_ICE_GEM:
        case SE_THUNDER_GEM:
        case SE_WIND_GEM:
        case SE_HOLY_GEM:
        case SE_STATUS_AILMENT:
        case SE_EXPLOSION:
        case SE_THROW:
        case SE_DRINK:
        case SE_HIT_NO_DAMAGE:
        case SE_MONSTER_HIT:
        case SE_PLAYER_HIT:
        case SE_HIT_BLOCKED:
        case SE_WEAPON_BREAK:
        case SE_GORO_SMASH:
        case SE_WATER_SPLASH:
            return true;
        default:
            break;
    }
    if (se_no >= 400 && se_no < 500) {
        return true;
    }
    if (PresentationSound(se_no) && !AudioMutated("chestflat")) { // coop-chestsound: his presentations' (hers come placed)
        return true;
    }
    for (const CHARA_EVENT &event : CharaMain.event) {
        if (event.frame >= 0 && event.kind == static_cast<s32>(CharaEventKind::SoundEffect) && event.no == se_no) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Battle music: retail's crossfade (BtBattleMusic_Excg) run again on this copy's own distance.

struct Music {
    int   flag = 0;
    float vol = 0.0f;
    int   idle = kMusicIdleSteps;
    bool  held = false;
    int   log_wait = 0;
    int   logged_flag = -1;
} g_music;
COOP_LOCAL(g_music, "this copy's sound: what it plays and for whom (presentation)");

void MusicExcg(float distance, float *field, float *battle) {
    if (g_music.flag != 0) {
        if (distance >= 110.0f) {
            g_music.vol -= 1.0f / 30.0f;
            if (g_music.vol < 0.1f) {
                g_music.flag = 0;
                g_music.vol = 0.0f;
            }
        } else if (g_music.vol < 0.9f) {
            g_music.vol += 1.0f / 30.0f;
        }
    }
    if (g_music.flag == 0 && distance <= 100.0f) {
        g_music.flag = 1;
    }
    g_music.vol = std::clamp(g_music.vol, 0.0f, 0.9f);
    *field = 1.0f - g_music.vol;
    *battle = g_music.vol;
}

void ReleaseMusic(bool reset) {
    if (g_music.held) {
        SoundCoopMusicScale(MIDI_PORT_BGM, 1.0f);
        SoundCoopMusicVolume(MIDI_PORT_AMBIENT, AmbientPortVolume(-1)); // (coop-onesound)
        SoundCoopStopBattle();
        g_music.held = false;
        if (Logging()) {
            std::printf("coop-audio: music released\n");
        }
    }
    if (reset) {
        g_music.flag = 0;
        g_music.vol = 0.0f;
    }
}

float NearestMonster(const float *from) {
    float         nearest = 10000.0f;
    sceVu0FVECTOR position;
    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state == -1 || NowMonstorUnit->monster[i].revealed == 0) {
            continue;
        }
        NowMonstorUnit->chara[i][0].GetPosition(position);
        nearest = std::min(nearest, DistVector(const_cast<float *>(from), position));
    }
    return nearest;
}

// R3 S5 (Jep 11-27): the one copy (unlinked, every player on one screen) hears the monster nearest any player shown on the floor: *nearest
// comes in as the player's and goes out the least of it and each shown body's; false when no body is shown. It read one body outside any
// scope (slot 1, player 2's), so players 3-6 woke no music. (No twin: the one copy with three players has no row.)
static bool OneCopyNearest(float *nearest) {
    bool any = false;

    ForEachBody([&](int player) {
        BodyScope body(PlayerSlot(player));
        LintSite  site("audio");
        if (!ScopeIsResident() && PartnerOnFloor()) { // (R3 S11: the game's player's place is the caller's, the globals')
            *nearest = std::min(*nearest, NearestMonster(CurBody().pos));
            any = true;
        }
    });
    return any;
}

// After retail's SetBattleStyle has stepped and set the game's volumes: this copy plays the mix of
// its own player's nearest monster instead. retail_* are what the game set.
void BattleMix(float player_distance, int preserve_bgm, float retail_field, float retail_battle) {
    float hear;
    if (AudioMutated("music")) {
        hear = player_distance;
    } else if (PresentsOwnBody() && g_bodies[OwnSlot()].visible && g_bodies[OwnSlot()].chara != nullptr) {
        hear = NearestMonster(g_bodies[OwnSlot()].pos); // (coop-six5 F0b: this copy's own body's nearest monster, players 2-6)
    } else if (float nearest = player_distance; !NetplayHasPlayer() && OneCopyNearest(&nearest)) {
        hear = nearest;
    } else {
        ReleaseMusic(true);
        return;
    }

    float field;
    float battle;
    MusicExcg(hear, &field, &battle);
    static bool fought = false;
    fought = fought || g_music.flag != 0;
    if (AudioMutated("bgm") && fought) {
        field = std::min(field, 0.1f);
    }
    g_music.idle = 0;
    g_music.held = true;

    // The field music by this copy's share over the game's (which is at least 0.1), so the game's own
    // fades still carry it.
    if (preserve_bgm == 0) {
        SoundCoopMusicScale(MIDI_PORT_BGM, field / std::max(retail_field, 0.1f));
    }

    const int battle_default = SoundCoopSequenceVolume(MIDI_PORT_AMBIENT, kBattleSequence);
    if (battle > 0.0f && battle_default >= 0 && SoundCoopStartBattle(kBattleSequence)) {
        SoundCoopMusicVolume(MIDI_PORT_AMBIENT, AmbientPortVolume(static_cast<int>(battle * battle_default))); // (coop-onesound)
    } else {
        SoundCoopStopBattle();
        SoundCoopMusicVolume(MIDI_PORT_AMBIENT, 0);
    }

    if (Logging() && (--g_music.log_wait <= 0 || g_music.flag != g_music.logged_flag)) {
        g_music.log_wait = 60;
        g_music.logged_flag = g_music.flag;
        std::printf("coop-audio: music player %d hear %.1f field %.2f battle %.2f bgm %d amb %d (game: player %.1f field %.2f battle %.2f)\n",
                    coop::LinkPlayer().n(), hear, field, battle, SoundCoopPlayedVolume(MIDI_PORT_BGM),
                    SoundCoopPlayedVolume(MIDI_PORT_AMBIENT), player_distance, retail_field, retail_battle);
    }
}

// ---------------------------------------------------------------------------------------------
// The partner's voice: its motions' sound events and its hurts and falls, from its own voice set.

struct Voice {
    int   chara = -1;
    bool  loaded = false;
    int   set_no = -1;
    int   motion_no = -1;
    float time = 0.0f;
    int   invincible = 0;
    int   down = 0;
    int   swings = 0;
    bool  attack_hit = false;
    int   key_motion = -1; // coop-comboaudio: her attack's motion last step
};
// coop-six wave 1: one per body (by slot), CurVoice() the one CurBody() has.
Voice g_voices[kMaxPlayers];
COOP_LOCAL(g_voices, "this copy's sound: what it plays and for whom (presentation)");
Voice &CurVoice() {
    return g_voices[CurSlot()];
}

// coop-comboaudio (Jep's rc3 playtest 11-13: "P2 can do their full combo as Toan, but the audio always plays the sound from the first attack
// instead of the ones from the rest of the combo"): a melee member's key plays its swing and shout sounds at its motions' frames, each stage
// its own pair. These are the keys' tables, as they stand there: ToanKey_Play (charakey.cpp:165-176: 825/833/842/852/864 the five stages,
// 193 the leap's strike, 717 the rising slash), UngagaKey_Play (charakey.cpp:693-695) and GoroKey_Play (charakey.cpp:986-1004, half-open).
// The old cues (kStrikeCue: 400 and 420 on every hit) gave every stage the first one's. DC_COOP_AUDIO_MUTATE=combo_cue (the rows' twin): as before.
struct KeyCue {
    float from;
    float to;
    bool  closed;
    int   se_no;
};

constexpr KeyCue kToanCues[] = {
    {825.0f, 825.3f, true, 0x190}, {833.0f, 833.3f, true, 0x191}, {842.0f, 842.3f, true, 0x190}, {852.0f, 852.3f, true, 0x190},
    {864.0f, 864.3f, true, 0x191}, {193.0f, 193.3f, true, 0x191}, {717.0f, 717.3f, true, 0x191}, {825.0f, 825.3f, true, 0x1A4},
    {833.0f, 833.3f, true, 0x1A5}, {842.0f, 842.3f, true, 0x1A5}, {852.0f, 852.3f, true, 0x1A4}, {864.0f, 864.3f, true, 0x1A6},
};
constexpr KeyCue kUngagaCues[] = {{675.0f, 675.3f, true, 0x1A4}, {687.0f, 687.3f, true, 0x1A5}, {700.0f, 700.3f, true, 0x1A5}};
constexpr KeyCue kGoroCues[] = {
    {98.0f, 98.3f, false, SE_CHARA_SHOUT},     {471.0f, 471.4f, false, SE_CHARA_SHOUT_2}, {471.0f, 471.4f, false, SE_CHARA_ACTION_3},
    {478.0f, 478.4f, false, SE_CHARA_ACTION_3}, {481.0f, 481.4f, false, SE_CHARA_ACTION_4},
};

// The keys' sounds at a motion's start (their SndSePlay where the key moves to it): Toan's strike out of the air (3: SE_CHARA_SHOUT_3,
// charakey.cpp:542) and rising slash (0x18: SE_CHARA_SHOUT_4, charakey.cpp:462), Ungaga's charge pose (14 after his 13: SE_CHARA_SHOUT_3,
// charakey.cpp:849), Goro's smash (14: SE_GORO_SMASH, charakey.cpp:1091). -1 none.
int KeyStartCue(int chara, int motion, int was) {
    if (chara == CHARA_TOAN) {
        return motion == 3 ? SE_CHARA_SHOUT_3 : motion == 0x18 ? SE_CHARA_SHOUT_4 : -1;
    }
    if (chara == CHARA_UNGAGA) {
        return motion == 14 && was == 13 ? SE_CHARA_SHOUT_3 : -1;
    }
    if (chara == CHARA_GORO) {
        return motion == 14 ? SE_GORO_SMASH : -1;
    }
    return -1;
}

void PartnerSound(int se_no);

// Her key's sounds this step (her attack runs her member's key).
void StepKeyCues() {
    const int chara = CurVoice().chara;
    const int motion = CurBody().attacking ? CurBody().attack_motion : -1;

    if (motion >= 0 && motion != CurVoice().key_motion) {
        const int cue = KeyStartCue(chara, motion, CurVoice().key_motion);
        if (cue >= 0) {
            PartnerSound(cue);
        }
    }
    CurVoice().key_motion = motion;

    if (motion < 0) {
        return;
    }

    const KeyCue *cues = chara == CHARA_TOAN ? kToanCues : chara == CHARA_UNGAGA ? kUngagaCues : chara == CHARA_GORO ? kGoroCues : nullptr;
    const int     count = chara == CHARA_TOAN ? (int) std::size(kToanCues) : chara == CHARA_UNGAGA ? (int) std::size(kUngagaCues) : chara == CHARA_GORO ? (int) std::size(kGoroCues) : 0;
    const float   time = CurBody().chara->motion_type.state.time;

    for (int i = 0; i < count; i++) {
        if (time >= cues[i].from && (cues[i].closed ? time <= cues[i].to : time < cues[i].to)) {
            PartnerSound(cues[i].se_no);
        }
    }
}

// The voice cues of a swing, as retail's own attacks play them: at its start (BattleActionOn_Jinn's
// wind-up) and where it strikes (BattleActionPlay_Jinn's throw, BattleActionPlay_Ruby's shot, the
// sword combos' swing and shout in charakey.cpp), -1 for none. The partner's motions carry none.
constexpr int kStartCue[6] = {-1, SE_CHARA_ACTION, -1, -1, -1, -1};
constexpr int kStrikeCue[6][2] = {
    {SE_CHARA_ACTION, SE_CHARA_SHOUT},     {SE_CHARA_ACTION_2, SE_CHARA_SHOUT_2}, {SE_CHARA_ACTION, SE_CHARA_SHOUT},
    {SE_CHARA_ACTION, SE_CHARA_SHOUT},     {SE_CHARA_ACTION, SE_CHARA_SHOUT},     {SE_CHARA_ACTION, SE_CHARA_SHOUT},
};

// Plays one sound of the partner's at where it stands: its voice set's from the partner's port, the
// rest as any placed sound.
void PartnerSound(int se_no) {
    KeySoundRecord(coop::BodyPlayerNo().n(), se_no); // coop-comboaudio (the tests'; coop-foldaudio: the body's own player)
    if (!OwnedNow(se_no) && !SplitHears(CurBody().pos, se_no, "partner")) { // coop-splitscreen
        return;
    }
    float volume;
    float pan;
    PlacedVolPan(se_no, &volume, &pan, CurBody().pos, kNear, kFar); // (coop-splitaudio step 5)

    if (se_no >= 400 && se_no < 500) {
        const int          set_no = AudioMutated("voice") ? now_voice_set : CurVoice().chara;
        if (VoiceRepeatDrops(se_no, set_no)) { // (coop-splitaudio step 5)
            return;
        }
        const SND_SE_INFO *table = CurVoice().loaded && set_no >= 0 ? voice_info[set_no] : nullptr;
        if (table == nullptr) {
            return;
        }
        const SND_SE_INFO *info = &table[se_no - 400];
        if (info->bank < 0) {
            return;
        }
        const int level = Level(info, -1, volume);
        SoundCoopVoice(set_no, info->bank, info->prog, HardwarePan(pan), level);
        // coop-foldaudio test hook (DC_COOP_AUDIO_TEST_VOICES=1): each body's voice cue, by its player, set and port
        if (static const bool said = TestEnvOn("DC_COOP_AUDIO_TEST_VOICES"); said) {
            std::printf("coop-audio: player %d's voice %d from set %d on port %d at link tick %lld\n", coop::BodyPlayerNo().n(), se_no, set_no,
                        SoundCoopVoicePort(set_no), (long long) NetplayLinkTick());
        }
        if (Logging()) {
            std::printf("coop-audio: partner voice %d set %d program %d/%d vol %d pan %d (game's voice set %d)\n", se_no,
                        set_no, info->bank, info->prog, level, HardwarePan(pan), now_voice_set);
        }
        return;
    }
    SndSePlay(se_no, volume, pan, 0);
    if (Logging()) {
        std::printf("coop-audio: partner sound %d vol %.2f pan %.2f\n", se_no, volume, pan);
    }
}

void StepVoice() {
    // coop-foldaudio: a body gone (no member loaded) lets its set go (its bank freed with the last body that held it)
    if ((CurBody().chara == nullptr || CurBody().loaded_chara < 0) && CurVoice().loaded) {
        SoundCoopReleaseVoice(CurVoice().chara);
        CurVoice().loaded = false;
        CurVoice().chara = -1;
    }
    if (!PartnerOnFloor()) {
        CurVoice().motion_no = -1;
        return;
    }
    CCharacter *chara = CurBody().chara;

    if (CurBody().loaded_chara != CurVoice().chara) {
        if (CurVoice().loaded) {
            SoundCoopReleaseVoice(CurVoice().chara); // (its member changed: the old set's use goes)
        }
        CurVoice().chara = CurBody().loaded_chara;
        CurVoice().loaded = CurVoice().chara >= 0 && CurVoice().chara < 11 && voice_info[CurVoice().chara] != nullptr &&
                         SoundCoopLoadVoice(CurVoice().chara);
        CurVoice().motion_no = -1;
        CurVoice().invincible = CurBody().invincible;
        CurVoice().down = CurBody().down;
        CurVoice().swings = CurBody().swings;
        CurVoice().attack_hit = CurBody().attack_hit;
        if (Logging()) {
            for (const CHARA_EVENT &event : chara->event) {
                if (event.frame >= 0) {
                    std::printf("coop-audio: partner event motion set %d frame %d kind %d sound %d\n", event.motion_no,
                                event.frame, event.kind, event.no);
                }
            }
        }
    }

    // The motion's sound events, as CCharacter::Step fires them (the partner's are off there).
    int             index = -1;
    int             set_no = -1;
    tagMOTION_TYPE *motion = chara->motion_no >= 0 ? chara->GetMotionParam(chara->motion_no, &index, nullptr, nullptr, &set_no) : nullptr;
    if (motion != nullptr) {
        const float now = motion->state.time;
        const float step = now - CurVoice().time;
        if (chara->motion_no == CurVoice().motion_no && set_no == CurVoice().set_no && step > 0.0f && step < 2.0f) {
            for (const CHARA_EVENT &event : chara->event) {
                if (event.frame < 0 || event.motion_no != set_no || static_cast<float>(event.frame) < CurVoice().time ||
                    static_cast<float>(event.frame) >= now) {
                    continue;
                }
                if (event.kind == static_cast<s32>(CharaEventKind::SoundEffect)) {
                    PartnerSound(event.no);
                } else if (event.kind == static_cast<s32>(CharaEventKind::FootSound) && chara->foot_sound_enable != 0 && chara->foot_sound_id >= 0) {
                    SndPlayFootSound(chara->foot_sound_id, event.no, CurBody().pos);
                }
            }
        }
        CurVoice().motion_no = chara->motion_no;
        CurVoice().set_no = set_no;
        CurVoice().time = now;
    }

    // A swing's start and its strike; a melee member's key, its own sounds at its frames (coop-comboaudio).
    const int  chara_no = std::clamp(CurVoice().chara, 0, 5);
    const bool key = PartnerMeleeKey() && !AudioMutated("combo_cue");
    if (key) {
        StepKeyCues();
    } else {
        CurVoice().key_motion = -1;
    }
    if (!key && CurBody().swings != CurVoice().swings && CurBody().attacking && kStartCue[chara_no] >= 0) {
        PartnerSound(kStartCue[chara_no]);
    }
    if (!key && CurBody().attack_hit && !CurVoice().attack_hit && CurBody().attacking) {
        for (int cue : kStrikeCue[chara_no]) {
            PartnerSound(cue);
        }
    }
    CurVoice().swings = CurBody().swings;
    CurVoice().attack_hit = CurBody().attack_hit;

    // A hit (TakeHits sets the partner's invincibility) and a fall (it lies down). Jep, 2026-11-01: a hit in her menu is a hit
    // (her hurt voice and her launch, as anywhere); 2026-10-20's "xiao whining sound" was the voice at every menu opening,
    // from a guard's invincibility, which the hit-rise rule below keeps quiet.
    // coop-soundpt: a guard (her key's presentation, a menu, a test) holds her unhurt with an invincibility of 2 each tick;
    // a hit gives her kInvincibleTicks. Only a hit's rise is a hurt (Jep's playtest, 2026-10-30: "p2 played hurt noise when
    // picking up the crest"). DC_COOP_AUDIO_MUTATE=guardhurt: any rise, as before (twin).
    const bool hit_rise = CurBody().invincible > 2 || AudioMutated("guardhurt");
    if (CurBody().down > 0 && CurVoice().down == 0) {
        PartnerSound(SE_CHARA_KNOCKED_OUT);
    } else if (CurBody().invincible > CurVoice().invincible && hit_rise && CurBody().down == 0 &&
               !(AudioMutated("menu_hurt_muted") && FullMenuHoldsPartner())) { // (twin: muted in her menu, as before)
        PartnerSound(SE_CHARA_HURT);
    }
    CurVoice().invincible = CurBody().invincible;
    CurVoice().down = CurBody().down;
}

} // namespace

// coop-downrevive (Jep 11-30): a downed player's call for help, heard on this copy: one sound of the caller's own member's voice set
// (deathrules::kRequestSound, its first attack shout), flat at its table's volume (deathrules::kRequestFlat: heard across the floor,
// not placed). The game's player's from the game's voice set (his member's); every other player's from its body's own set. This copy
// alone (the caller decides which copies hear it); false when the set holds no such sound.
// The same for a member whose player plays in another world (a call heard from apart): the game's voice set when it is that member's,
// else a body here playing it, else its set loaded for the call (kept until a call needs another set).
int g_help_set = -1;
COOP_LOCAL(g_help_set, "this copy's voice set loaded for a call heard from apart (presentation)");

// One voice of member's set, flat at its table's volume, from the set on a port of its own (g_help_set: loaded for it, kept until a
// sound needs another set). False when it cannot load or holds no such sound. (coop-pt3xiao: a spot run's voice too.)
bool MemberSetSound(int member, int se_no) {
    if (g_help_set != member) {
        if (g_help_set >= 0) {
            SoundCoopReleaseVoice(g_help_set);
            g_help_set = -1;
        }
        if (!SoundCoopLoadVoice(member)) {
            std::printf("coop-audio: voice set %d could not load\n", member);
            return false;
        }
        g_help_set = member;
    }
    const SND_SE_INFO *table = voice_info[member];
    const SND_SE_INFO *info = table != nullptr ? &table[se_no - 400] : nullptr;

    if (info == nullptr || info->bank < 0) {
        return false;
    }
    SoundCoopVoice(member, info->bank, info->prog, HardwarePan(0.0f), Level(info, -1, 1.0f));
    return true;
}

bool HelpCallMemberSound(int member, int se_no) {
    if (member < 0 || member > 5 || se_no < 400 || se_no >= 500) {
        return false;
    }
    if (now_voice_set == member) {
        SndSePlay(se_no, -1, 0);
        std::printf("coop-audio: a call for help heard from apart: voice %d from the game's voice set %d on player %d's copy\n", se_no, member, coop::LinkPlayer().n());
        return true;
    }
    if (!MemberSetSound(member, se_no)) {
        return false;
    }
    std::printf("coop-audio: a call for help heard from apart: voice %d from voice set %d on player %d's copy\n", se_no, member, coop::LinkPlayer().n());
    return true;
}

bool HelpCallSound(int player, int se_no) {
    if (player == ResidentPlayer()) {
        SndSePlay(se_no, -1, 0);
        std::printf("coop-audio: player %d's call for help: voice %d from the game's voice set %d on player %d's copy at link tick %lld\n", player, se_no,
                    now_voice_set, coop::LinkPlayer().n(), (long long) NetplayLinkTick());
        return true;
    }
    BodyScope          body(BodySlotOf(player));
    const int          set_no = CurVoice().loaded ? CurVoice().chara : -1;
    const SND_SE_INFO *table = set_no >= 0 ? voice_info[set_no] : nullptr;
    const SND_SE_INFO *info = table != nullptr && se_no >= 400 && se_no < 500 ? &table[se_no - 400] : nullptr;

    if (info == nullptr || info->bank < 0) {
        std::printf("coop-audio: player %d's call for help: voice set %d has no sound %d\n", player, set_no, se_no);
        return false;
    }
    SoundCoopVoice(set_no, info->bank, info->prog, HardwarePan(0.0f), Level(info, -1, 1.0f));
    std::printf("coop-audio: player %d's call for help: voice %d from voice set %d on player %d's copy at link tick %lld\n", player, se_no, set_no,
                coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    return true;
}

// coop-wellsound (Jep's rc4 playtest: "P2 on Xiao hears Toan's sound effect when entering the well", the floor's healing fountain):
// her own recover voice. Retail's HealingWater and usedActiveItem play SE_CHARA_RECOVER (440) with SndSePlay, which takes a
// 400-499 sound from the game's voice set (now_voice_set): the controlled member's, so Xiao's when player 1 plays Xiao. Her
// spring heal and her items called the same SndSePlay, and the game's set is player 1's member's on every copy: Toan's "ahh"
// for Xiao. Now from her member's set at where she stands, on every copy (PartnerSound), as her hurt and fall voices are.
// DC_COOP_AUDIO_MUTATE=gamevoice (twin): the game's voice set, as before.
void PartnerVoiceSound(int se_no) {
    const bool game = AudioMutated("gamevoice");
    // the voice set the sound is taken from (PartnerSound's: her member's, loaded on her body's load)
    const int set_no = game ? now_voice_set : CurVoice().loaded ? CurVoice().chara : -1;

    std::fprintf(stderr, "coop-audio: player %d's voice sound %d from voice set %d (her member %d, the game's set %d) on player %d's copy at link tick %lld\n",
                 coop::BodyPlayerNo().n(), se_no, set_no, CurBody().loaded_chara, now_voice_set, coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    if (game) {
        SndSePlay(se_no, -1, 0);
        return;
    }
    PartnerSound(se_no);
}

// coop-osmondhum (same rules, found by coop-pt4-osmondsound, DCO-622): Osmond's propeller hum, every player's alike. Retail's play step
// (MoveChara's GAME_TASK_PLAY path, movechara.cpp) counts its ticks while Osmond plays and every 5th starts sound 460 (his voice set's
// row 60) for 5 ticks on the next of voices 0-9 (SndSeSeqPlayStop). It ran for the game's player alone: a player 2-6's Osmond body
// (Walk, coop_core.cpp) never hummed, on any copy. Now every other body's walk steps its own count (PropellerStep, retail's numbers; the game's player keeps
// retail's own count in the play step, a recipe call R3 refuses); the game's player's plays through the game's sequence as retail's, another body's from its own
// member's voice set, placed where it stands (as its other voices, PartnerSound), and stopped after its 5 ticks (PropellerStops, the
// audio step, as SndSeSeqStep stops the game's). Both stand while the world holds (the walk, as the play step, does not run then).
// DC_COOP_AUDIO_MUTATE=hum_game_only (twin): the game's player's alone, as before.
namespace {
constexpr int kHumSe = 0x1CC;  // movechara.cpp's SndSeSeqPlayStop(0x1CC, 5, id_cnt)
constexpr int kHumEvery = 5;   // its snd_cnt
constexpr int kHumLength = 5;  // its length
constexpr int kHumVoices = 10; // its id_cnt, 0-9

struct Propeller {
    int count = 0;
    int voice = 0;
    int port = -1;
    int bank = 0;
    int prog = 0;
    int left[kHumVoices] = {};
};
Propeller g_propellers[kMaxPlayers];
COOP_LOCAL(g_propellers, "this copy's sound: what it plays and for whom (presentation)");
} // namespace

int PropellerStep(int slot) {
    Propeller &hum = g_propellers[std::clamp(slot, 0, kMaxPlayers - 1)];

    if (++hum.count < kHumEvery) {
        return -1;
    }
    hum.count = 0;
    const int voice = hum.voice;
    hum.voice = (hum.voice + 1) % kHumVoices;
    return voice;
}

void PropellerHum() {
    if (CurBody().chara == nullptr || CurBody().loaded_chara != CHARA_OSMOND || AudioMutated("hum_game_only")) {
        return;
    }
    const int voice = PropellerStep(CurSlot());

    if (voice < 0 || !CurVoice().loaded || CurVoice().chara != CHARA_OSMOND) {
        return;
    }
    const SND_SE_INFO *info = voice_info[CHARA_OSMOND] != nullptr ? &voice_info[CHARA_OSMOND][kHumSe - 400] : nullptr;
    const int          port = SoundCoopVoicePort(CHARA_OSMOND);

    if (info == nullptr || info->bank < 0 || port < 0 || (!OwnedNow(kHumSe) && !SplitHears(CurBody().pos, kHumSe, "hum"))) {
        return;
    }
    float volume;
    float pan;
    PlacedVolPan(kHumSe, &volume, &pan, CurBody().pos, kNear, kFar);
    Propeller &hum = g_propellers[CurSlot()];
    if (hum.left[voice] > 0 && hum.port >= 0) { // (its last start on this voice still sounding: stopped first, as the game's sequence restarts it)
        CSnd.SE_Stop(hum.port, hum.bank, hum.prog, voice);
    }
    hum.port = port;
    hum.bank = info->bank;
    hum.prog = info->prog;
    hum.left[voice] = kHumLength;
    CSnd.SE_Play(port, info->bank, info->prog, HardwarePan(pan), 127, Level(info, -1, volume), voice);
    // (the pt4-osmondsound trace, DC_COOP_TEST_SE_TRACE=1: the game's own starts say "coop-se: sound N started ...")
    if (static const bool se_trace = TestEnvOn("DC_COOP_TEST_SE_TRACE"); se_trace) {
        std::fprintf(stderr, "coop-se: body slot %d's sound %d started on this copy at link tick %lld\n", CurSlot(), kHumSe,
                     (long long) NetplayLinkTick());
    }
}

void PropellerStops() {
    for (Propeller &hum : g_propellers) {
        for (int voice = 0; voice < kHumVoices; voice++) {
            if (hum.left[voice] > 0 && --hum.left[voice] == 0 && hum.port >= 0) {
                CSnd.SE_Stop(hum.port, hum.bank, hum.prog, voice);
            }
        }
    }
}

// coop-gapvoice (the developer's playtest 3: "xiao jumping over the xiao-only jumping pits plays toan's attacking noise"): a sound of player 2's
// own (a SoundOwner's: her gap jump's program, which runs beside the game in her name, its _PLAY_SE) that is a voice (400-499) came
// through retail's SndSePlay, which takes every voice from the game's voice set: player 1's member's on every copy, Toan's for Xiao.
// Retail never met it (only the controlled member jumps a gap, so the game's set was the jumper's). Now from her member's own set,
// where she stands, as her other voices (PartnerSound), on her copy alone (another player's own sound: OthersSound).
// DC_COOP_AUDIO_MUTATE=ownvoice_gameset (twin): the game's voice set, as before.
bool HerOwnVoiceSound(int se_no) {
    // coop-foldaudio (v0.3 same rules): every player past 1's own sound (a player 3-6's gap jump took the game's set, player 1's
    // member's voice), from its own body's set. DC_COOP_AUDIO_MUTATE=voice_two_only (twin): player 2's alone, as before.
    const int owner = g_owner.player;

    // coop-pt3xiao (Jep 12-01, Member Spots For All: "it plays toans attack noise instead of xiaos noise"): a character spot run's voice is
    // the member the run plays as (SpotRunMember: Xiao for a stand-in jump at her gap), as retail's one jumper was her (the game's set
    // hers). It took the user's own member's set (the game's for player 1, its body's for 2-6): Toan's shout for his stand-in Xiao. Any
    // player 1-6, any spot; the owner's copy alone. DC_COOP_AUDIO_MUTATE=spot_voice_user (twin): the user's member's set, as before.
    const int run_member = se_no >= 400 && se_no < 500 && owner >= 1 && owner <= kMaxPlayers ? coop::SpotRunMember(owner) : -1;

    if (run_member >= 0 && run_member <= 5 && Enabled()) {
        BodyScope  body(BodySlotOf(owner));
        const int  user_set = owner == ResidentPlayer() ? now_voice_set : CurVoice().loaded ? CurVoice().chara : -1;
        const bool own = run_member != user_set && !AudioMutated("spot_voice_user");

        if (OthersSound(se_no)) {
            return own;
        }
        // (the owner's copy: the set each spot voice is taken from, the run's member's or the user's as before)
        std::fprintf(stderr, "coop-audio: player %d's spot voice %d from voice set %d (the run's member %d, the user's set %d)\n", owner, se_no,
                     own ? run_member : user_set, run_member, user_set);
        if (own) {
            MemberSetSound(run_member, se_no);
            return true;
        }
    }

    if (se_no < 400 || se_no >= 500 || owner < 2 || owner > kMaxPlayers || (owner >= 3 && AudioMutated("voice_two_only")) || !Enabled() ||
        AudioMutated("gamevoice")) {
        return false;
    }
    if (OthersSound(se_no)) {
        return true; // (theirs: not played on another player's copy)
    }
    BodyScope  body(BodySlotOf(owner));
    const bool game = AudioMutated("ownvoice_gameset");

    std::fprintf(stderr, "coop-audio: player %d's own voice sound %d from voice set %d (her member %d, the game's set %d) on player %d's copy at link tick %lld\n",
                 owner, se_no, game ? now_voice_set : CurVoice().loaded ? CurVoice().chara : -1, CurBody().loaded_chara, now_voice_set,
                 coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    if (game) {
        return false;
    }
    PartnerSound(se_no);
    return true;
}

// coop-splitaudio (Jep 11-22: the place's music is LOCAL): the game's words for the music (now_bgm_*: what the game asked) stay
// in the state set, in lockstep, as its scripts (_GET_BGM_NO/_GET_BGM_VOL) and its restore globals (EdBeforeInBgmNo ...) read them;
// what this copy's driver plays is its own (snd.cpp's coop_drv_bgm_*, out of the set). A state set (a resync, a merge) that leaves
// this copy where it was (its zone: mode, map, floor as the worlds' presence says) leaves its track as it is; one that moves it
// (a merge into the other's floor or scene: was coop-pt1109c's join into a running scene) has its driver play what the words name
// there, by the game's own loads (SndCoopDriverFollowWords). The output's director then picks which copy is heard.
// A scene the set brings (a merge into a room's or the town's scene: coop-scenejoin, coop-exitscene; a dungeon's event) is the
// world's music too, though the copy's zone is the same: the driver follows the words then as well (DC_COOP_AUDIO_MUTATE=
// bgm_scene_kept, twin: kept as for no scene). Kept only with the same zone and no scene: a host's own (local) music, his menu's
// or his fishing's, never reaches the other copies.
// DC_COOP_AUDIO_MUTATE=no_bgm_carry (twin of the moved case): the driver as it was. DC_COOP_AUDIO_MUTATE=bgm_follow_set (twin of the
// kept case): the driver follows the set's words whatever the place, as before.
bool g_snapshot_test_scene = false; // (DC_COOP_AUDIO_TEST_SET_WORDS ...:scene)
COOP_LOCAL(g_snapshot_test_scene, "this copy's sound: what it plays and for whom (presentation)");
bool g_snapshot_seen = false;       // a state set has landed on this copy (the join_driver_silent twin's hold ends there)
COOP_LOCAL(g_snapshot_seen, "this copy's sound: what it plays and for whom (presentation)");

struct SnapshotPlace {
    int mode = -1;
    int map = -1;
    int floor = -1;
} g_snapshot_place;
COOP_LOCAL(g_snapshot_place, "this copy's sound: what it plays and for whom (presentation)");

void AudioSnapshotBefore() {
    CoopWorldsHereZone(&g_snapshot_place.mode, &g_snapshot_place.map, &g_snapshot_place.floor);
}

void AudioSnapshotApplied() {
    SnapshotPlace now;
    CoopWorldsHereZone(&now.mode, &now.map, &now.floor);
    const bool same = now.mode == g_snapshot_place.mode && now.map == g_snapshot_place.map && now.floor == g_snapshot_place.floor;
    const bool scene = (CoopWorldsTownSceneHere() || (mode == 3 && BtEventMode != 0) || g_snapshot_test_scene) && !AudioMutated("bgm_scene_kept");
    const int  had_no = SndCoopDriverBgmNo();
    const int  had_play = SndCoopDriverBgmPlay();
    const bool follow = AudioMutated("bgm_follow_set") || ((!same || scene) && !AudioMutated("no_bgm_carry"));
    g_snapshot_seen = true;

    if (follow) {
        SndCoopDriverFollowWords();
    }
    std::fprintf(stderr, "coop-audio: music after the state set: place %s (mode %d map %d floor %d), scene %d: this copy's driver %s track %d playing %d "
                         "(it had track %d playing %d; the game's words: track %d playing %d)\n",
                 same ? "unchanged" : "changed", now.mode, now.map, now.floor, scene ? 1 : 0, follow ? "follows the words:" : "keeps its own:", SndCoopDriverBgmNo(),
                 SndCoopDriverBgmPlay(), had_no, had_play, now_bgm_no, static_cast<int>(now_bgm_play));
    std::fflush(stderr);
}

// coop-atlaopen
namespace {

// coop-sixlintdown (Jep 11-24, same rules for everyone): a body's presentation sounds (the partner path's special sets) on its own player's
// copy (and the couch's one copy): the body in scope's player, players 2-6 (player 2's copy alone before). Today each presentation
// plays on its own copy's engine (retail's sounds, SndSPSePlay), so this path is not reached; one rule for when it is.
bool HearsPartnerPresentation() {
    const int local = coop::LinkPlayer().n();
    const int opener = coop::BodyPlayerNo().n();

    return local == 0 || local == opener;
}

} // namespace

void PartnerSpecialLoad(int set_no) {
    if (AudioMutated("specialse") || !HearsPartnerPresentation()) {
        return;
    }
    SoundCoopLoadSpecial(set_no);
}

void PartnerSpecialSound(int set_no, int se_no) {
    const int local = coop::LinkPlayer().n();

    if (AudioMutated("specialse") || !HearsPartnerPresentation()) {
        if (Logging()) {
            std::printf("coop-audio: partner special sound %d of set %d left out on player %d's copy\n", se_no, set_no, local);
        }
        return;
    }

    // As SndSPSePlay: the row's bank and program, at its effect-table level (vol_no), else 64.
    const SND_SE_INFO *info = se_no >= 0 && se_no < 64 ? &special_se_info[se_no] : nullptr;
    const int          level = info != nullptr && info->vol_no >= 0 ? SoundCoopEffectVolume(info->vol_no) : -1;
    const bool         played = info != nullptr && info->bank >= 0 && SoundCoopLoadSpecial(set_no) &&
                        SoundCoopSpecial(info->bank, info->prog, level >= 0 ? level : 64);

    if (Logging()) {
        std::printf("coop-audio: partner special sound %d of set %d %s on player %d's copy\n", se_no, set_no,
                    played ? "played" : "missing", local);
    }
}

namespace {
const float *g_from = nullptr; // coop-soundpt: where the sounds played now come from (SoundFrom), nullptr: flat as retail's
COOP_LOCAL(g_from, "this copy's sound: what it plays and for whom (presentation)");
} // namespace

SoundFrom::SoundFrom(const float *at) : at_(g_from) {
    g_from = at;
}

SoundFrom::~SoundFrom() {
    g_from = at_;
}

namespace {
bool g_monster_step = false; // coop-farcull: inside motionDrive's monster step (MonsterSounds)
COOP_LOCAL(g_monster_step, "this copy's sound: what it plays and for whom (presentation)");
} // namespace

MonsterSounds::MonsterSounds() : was_(g_monster_step) {
    g_monster_step = true;
}

MonsterSounds::~MonsterSounds() {
    g_monster_step = was_;
}

// coop-farcull: the monster stepping now, when its flat sound is to be placed (MonsterSounds); its place and fall-off.
// *motion: the sound is its motion's (SoundCheck's own, which retail turns down after it starts with SndSetSeVolf); any other (its
// script's SET_SND_NOW, the unit's hit sounds) was flat.
// coop-splitscreen: inside a monster's step (MonsterSounds), where that monster stands; false outside one.
static bool MonsterStepAt(float *at) {
    if (!g_monster_step || NowMonstorUnit == nullptr) {
        return false;
    }
    const int i = NowMonstorUnit->current_monster;
    if (i < 0 || i >= 16) {
        return false;
    }
    NowMonstorUnit->chara[i][0].GetPosition(at);
    return true;
}

static bool MonsterSoundPlace(int se_no, float *at, float *near_dist, float *far_dist, float *from_own, float *wake, bool *motion) {
    if (!g_monster_step || !Enabled() || !NetplayHasPlayer() || NowMonstorUnit == nullptr) {
        return false;
    }
    const int i = NowMonstorUnit->current_monster;

    if (i < 0 || i >= 16) {
        return false;
    }
    const MONSTOR_SOUND &sounds = NowMonstorUnit->sound[i];

    *motion = sounds.sequence_id == se_no;
    for (int k = 0; k < 16; k++) {
        *motion = *motion || sounds.id[k] == se_no;
    }
    if (AudioMutated("monsterflat")) { // (the twin's: said, so its row ends on it)
        if (Logging()) {
            std::printf("coop-audio: monster %d's sound %d flat on player %d's copy (monsterflat), %s\n", i, se_no, coop::LinkPlayer().n(),
                        *motion ? "its motion's" : "a flat one");
        }
        return false;
    }
    sceVu0FVECTOR own;

    // R3 S5: this copy's own body wherever its player is not the resident (players 2-6 alike; ActorLocalIndex() == 1 before: player 2's
    // copy alone, so players 3-6 heard monsters from player 1).
    if (PresentsOwnBody()) {
        sceVu0CopyVector(own, g_bodies[ViewSlot()].pos);
    } else {
        PlayerDrawnAt(own);
    }
    NowMonstorUnit->chara[i][0].GetPosition(at);
    at[3] = 1.0f;
    own[3] = 1.0f;
    *from_own = DistVector(own, at);
    *wake = NowMonstorUnit->monster[i].clip_distance;
    *near_dist = NowMonstorUnit->monster[i].kind == MONSTER_KIND_NO_LOCK_ON ? 350.0f : 50.0f;
    *far_dist = NowMonstorUnit->monster[i].kind == MONSTER_KIND_NO_LOCK_ON ? 1000.0f : 500.0f;
    const bool placed = *from_own >= *wake; // (inside it retail steps the monster for this player: its sounds as retail's)

    if (!placed && Logging()) {
        std::printf("coop-audio: monster %d's sound flat as retail's, %.0f from this copy's player (wakes within %.0f) on player %d's copy\n", i, *from_own,
                    *wake, coop::LinkPlayer().n());
    }
    return placed;
}

// coop-six6 (wave 6 #3): the body in scope's (players 3-6's too, each its own count, its beep its player's).
void PartnerWeaponWarning() {
    static int counts[kMaxPlayers] = {};
    int       &count = counts[CurSlot()];
    const int  chara = CurBody().loaded_chara;

    if (!Enabled() || CurBody().chara == nullptr || mode != 3 || chara < 0 || chara >= 6 || UserStatus == nullptr || BtEventMode != 0) {
        count = 0;
        return;
    }

    const WEAPON_HAVE &weapon = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];

    if (weapon.item_no <= 0 || weapon.durability_f > 10.0f || weapon.item_no == defWeapon__6[chara] || AudioMutated("herwarning")) {
        count = 0;
        return;
    }

    // As motionDrive's: again every durability x 10 ticks, at least 10.
    if (count > 0) {
        count--;
        return;
    }

    count = std::max(10, (int) weapon.durability_f * 10);

    // coop-router: her beep is hers (present::For forwards SoundOwner). Test hook (DC_COOP_TEST_PRESENT_ROLL=1, x-dungeon-p2
    // -Case guard): the beep rolls the generator once, as a presentation that wrote the step's state would, for the guard.
    const present::Scope hers(present::For{coop::BodyPlayerNo().n()}, COOP_PRESENT_HERE);

    if (static const bool roll = TestEnvOn("DC_COOP_TEST_PRESENT_ROLL"); roll) {
        rand();
    }

    SndSePlay(SE_WARNING, -1, 0);
}

SoundOwner::SoundOwner(int player, bool menu_only) : player_(g_owner.player), menu_only_(g_owner.menu_only) {
    g_owner.player = player;
    g_owner.menu_only = menu_only;
}

SoundOwner::~SoundOwner() {
    g_owner.player = player_;
    g_owner.menu_only = menu_only_;
}

int SoundOwnerPlayer() {
    return g_owner.player;
}

// coop-warmreset (WS7): the partner voice's edge memory as a fresh copy has it, so the job's first step copies the partner's state
// without sounding (a stale invincible, down or swing count fired or skipped a cue right after the load).
// (R3 S5: every player's voice; slot 1's alone before, outside any scope)
void AudioResetForJob() {
    for (Voice &voice : g_voices) {
        voice = Voice{};
    }
}

int VoiceJobChara() {
    int chara = -1;

    for (const Voice &voice : g_voices) {
        chara = std::max(chara, voice.chara);
    }
    return chara;
}

// ---------------------------------------------------------------------------------------------
// coop-onesound (Jep's v0.2.3 playtest, 2026-11-22, two windows on one PC: "I hear audio from torches maybe on both characters
// fairly loudly"): every window on a PC plays into the same speakers, so the world's shared sounds played once per window. Divine
// Beast Cave's background loop (SE 53, which retail sets from the torch nearest the camera: one is always near, 46-58 of 127 on
// both copies) came twice, as did the music and every other background loop. Now a window player 1's copy started on this PC
// (Local's player 2, a lobby's Multi screen seat or handed window: NetplayLocalSpawn gives each DC_NETPLAY_LOCAL_CLAIM or
// DC_NETPLAY_LOCAL_PAD), while linked to it and in its world (not apart), leaves the shared sounds to the lowest player on the PC
// (player 1's copy, the one that started it): the music ports (the music, the ambient/battle port, the third sequence port), the
// background loops (the base table's ambient block, se 50-66: the floors' loops, the town's water, fire and wind sources) and
// thunder (67-74). Its loops still run, at volume 0, so the moment player 1's copy goes (the link down: it closed or dropped) or
// the pair goes apart, this window plays them again from the next frame. Each player's own sounds (steps, swings, hits, voice,
// menus) and the monsters' stay on every window, as before; copies on other PCs are as before.
// DC_COOP_AUDIO_MUTATE=onesound_all (twin): every window plays everything, as before. DC_COOP_AUDIO_LOG: a "coop-onesound:" line a
// second with what this copy played and held.
// coop-splitaudio (Jep 11-22: group by the SHARED AUDIO OUTPUT, never by "same PC"): the windows that leave these sounds to another
// are the copies on one output (coop_audioboard.hpp), a split screen's views among them: the lowest player on the output plays the
// music, and the lowest of those not apart the background loops and thunder; a copy alone on its output (another PC, or a window
// that plays into its own speakers) plays them all. Was: a window player 1's copy started on this PC (DC_NETPLAY_LOCAL_CLAIM /
// DC_NETPLAY_LOCAL_PAD), split views left to SplitFlat.
bool SharedSoundsElsewhere() {
    if (AudioOutputStartWait() && !AudioMutated("onesound_all")) {
        return true;
    }
    if (!AudioOutputShared() || CoopWorldsApart() || AudioMutated("onesound_all")) {
        return false;
    }
    const int lowest = AudioOutputLowest(true);
    return lowest != 0 && lowest != AudioOutputSelf();
}

// coop-splitaudio step 4 (Jep 11-22, research 4.3 D): the music director. The copies on one output play ONE music between them, the
// copy heard (the others' music ports at gain 0; every copy keeps playing its own track, so a change of who is heard is a gain,
// never a load). Every copy runs the same rule on the board's records, so they agree:
//   1. a boss fight (a copy on its dungeon's last floor) wins: the lowest such player;
//   2. else a battle (a copy whose own player's battle music is up: the battle share, retail's crossfade by its own nearest
//      monster) wins: the loudest share, a tie to the lower player;
//   3. else the track most players on the output play (a tie: the lowest player's of those tracks), heard from the lowest player
//      playing it;
//   4. else (nothing playing) the lowest player.
// A new answer must hold before it is taken: 4 s (240 steps) for a track change, 0.5 s (30 steps) for a battle or boss onset, so
// two players walking in and out of a house do not flip it; the copy heard going (gone from the output) is replaced at once. The
// switch crossfades over 1.5 s (90 steps). A copy alone on its output is its own answer, at full gain. Gain only: nothing of the
// game's state. DC_COOP_AUDIO_MUTATE=music_lowest (twin): step 1's rule (the lowest player's copy, at once).
// DC_COOP_AUDIO_TEST_BATTLE=<share>@<from>-<to> (test hook): this copy's record says its player's battle share is <share> between
// those link ticks (as if its player were near a monster). DC_COOP_AUDIO_LOG: a "coop-music:" line a second and one at each switch.
constexpr int   kMusicHoldTrack = 240;
constexpr int   kMusicHoldBattle = 30;
constexpr float kMusicFade = 1.0f / 90.0f;

struct Director {
    int         heard = 0; // the player whose copy is heard (0: not decided yet)
    const char *why = "alone";
    int         candidate = 0;
    int         held = 0;    // steps the candidate held
    float       gain = 1.0f; // this copy's music gain (sound.cpp's PlayedVolume)
    bool        was_shared = false; // (the first answer after joining an output is taken at once: no 1.5 s of both musics)
    int         log_wait = 0;
} g_dir;
COOP_LOCAL(g_dir, "this copy's sound: what it plays and for whom (presentation)");

bool FightWhy(const char *why) {
    return std::strcmp(why, "boss") == 0 || std::strcmp(why, "battle") == 0;
}

// coop-pt3-split4music: the word of the lowest player on the output (its copy's published pick) for a copy that is not the lowest;
// 0 where this copy is the lowest, the lowest's records not on the board yet, or its word names no copy on the output.
// DC_COOP_AUDIO_MUTATE=own_answers (twin): every copy goes by its own rule's answer, as before.
int LowestWord(int self) {
    const int lowest = AudioOutputLowest();
    if (lowest == self || AudioMutated("own_answers")) {
        return 0;
    }
    const AudioMember *m = nullptr;
    const int          n = AudioOutputMembers(&m);
    for (int i = 0; i < n; i++) {
        if (m[i].player == lowest) {
            return m[i].known && AudioOnOutput(m[i].pick) ? m[i].pick : 0;
        }
    }
    return 0;
}

int MusicPick(const char **why) {
    const AudioMember *m = nullptr;
    const int          n = AudioOutputMembers(&m);
    for (int i = 0; i < n; i++) {
        if (m[i].music.boss) {
            *why = "boss";
            return m[i].player;
        }
    }
    int best = 0;
    int best_share = 0;
    for (int i = 0; i < n; i++) {
        if (m[i].music.battle > best_share) {
            best_share = m[i].music.battle;
            best = m[i].player;
        }
    }
    if (best != 0) {
        *why = "battle";
        return best;
    }
    int top = 0;
    int top_count = 0;
    for (int i = 0; i < n; i++) { // (in player order: a tie keeps the track of the lower player)
        if (!m[i].music.bgm_playing || m[i].music.bgm_no < 0) {
            continue;
        }
        int count = 0;
        for (int j = 0; j < n; j++) {
            count += m[j].music.bgm_playing && m[j].music.bgm_no == m[i].music.bgm_no ? 1 : 0;
        }
        if (count > top_count) {
            top_count = count;
            top = m[i].player;
        }
    }
    *why = top != 0 ? "most players' track" : "lowest player";
    return top != 0 ? top : AudioOutputLowest();
}

// Each step: who is heard on this output, and this copy's gain a fade step toward it.
void StepMusicDirector() {
    const int  self = AudioOutputSelf();
    const bool shared = AudioOutputShared();
    if (AudioMutated("onesound_all") || AudioMutated("split_all")) {
        g_dir.heard = self;
        g_dir.why = "every copy (twin)";
    } else if (AudioOutputStartWait()) {
        g_dir.heard = 0;
        g_dir.why = "waiting (a split view for its pane-mates, or a copy not in the game yet)";
    } else if (!shared) {
        g_dir.heard = self;
        g_dir.why = "alone on its output";
        g_dir.candidate = 0;
    } else if (AudioMutated("music_lowest")) {
        g_dir.heard = AudioOutputLowest();
        g_dir.why = "lowest player (twin)";
    } else if (const int word = LowestWord(self); word != 0) {
        // coop-pt3-split4music: the lowest player's copy decides; every other copy takes its word (its own rule's answer, history and
        // holds left out: copies that met the output at other moments kept other answers, and two played their music at once)
        if (word != g_dir.heard && Logging()) {
            std::printf("coop-music: player %d tick %lld: the output's music goes from player %d to player %d (the lowest player's word)\n", self,
                        (long long) NetplayLinkTick(), g_dir.heard, word);
        }
        g_dir.heard = word;
        g_dir.why = "the lowest player's word";
        g_dir.candidate = 0;
    } else {
        const char *why = "";
        int         pick = MusicPick(&why);
        // coop-pt3-split4music test hook DC_COOP_AUDIO_TEST_PICK=<player>@<from>-<to>: this copy's own rule answers <player> between
        // those link ticks (as a copy whose read of the board differs would); off in play
        if (static const char *test = TestEnv("DC_COOP_AUDIO_TEST_PICK"); test != nullptr) {
            int       forced = 0;
            long long from = 0;
            long long to = 0;
            if (std::sscanf(test, "%d@%lld-%lld", &forced, &from, &to) == 3 && NetplayLinkTick() >= from && NetplayLinkTick() < to && AudioOnOutput(forced)) {
                pick = forced;
                why = "test";
            }
        }
        // (none yet, the copy heard gone, or this copy's first step on the output (it was alone, its own answer): at once)
        if (g_dir.heard == 0 || !AudioOnOutput(g_dir.heard) || !g_dir.was_shared) {
            g_dir.heard = pick;
            g_dir.why = why;
            g_dir.candidate = 0;
        } else if (pick == g_dir.heard) {
            g_dir.candidate = 0;
            g_dir.why = why;
        } else {
            if (pick != g_dir.candidate) {
                g_dir.candidate = pick;
                g_dir.held = 0;
            }
            if (++g_dir.held >= (FightWhy(why) ? kMusicHoldBattle : kMusicHoldTrack)) {
                if (Logging()) {
                    std::printf("coop-music: player %d tick %lld: the output's music goes from player %d to player %d (%s) after %d steps\n",
                                self, (long long) NetplayLinkTick(), g_dir.heard, pick, why, g_dir.held);
                }
                g_dir.heard = pick;
                g_dir.why = why;
                g_dir.candidate = 0;
            }
        }
    }
    const float was = g_dir.gain;
    const bool  heard_here = g_dir.heard != 0 && g_dir.heard == self;
    if (!shared && !AudioOutputStartWait()) {
        g_dir.gain = 1.0f; // (alone: as retail, no fade)
    } else if (AudioOutputStartWait() || !g_dir.was_shared || AudioMutated("music_lowest")) {
        g_dir.gain = heard_here ? 1.0f : 0.0f; // (waiting for its pane-mates, or its first answer on this output: at once)
    } else if (heard_here) {
        g_dir.gain = std::min(1.0f, g_dir.gain + kMusicFade);
    } else {
        g_dir.gain = std::max(0.0f, g_dir.gain - kMusicFade);
    }
    g_dir.was_shared = shared;
    AudioBoardPick(shared ? g_dir.heard : 0);
    if (g_dir.gain != was) {
        SoundCoopMusicRefresh();
    }
    if (Logging() && self != 0 && --g_dir.log_wait <= 0) {
        g_dir.log_wait = 60;
        std::printf("coop-music: player %d tick %lld: heard player %d (%s), candidate %d (%d steps), gain %.2f, ports played %d %d\n", self,
                    (long long) NetplayLinkTick(), g_dir.heard, g_dir.why, g_dir.candidate, g_dir.candidate != 0 ? g_dir.held : 0, g_dir.gain,
                    SoundCoopPlayedVolume(MIDI_PORT_BGM), SoundCoopPlayedVolume(MIDI_PORT_AMBIENT));
    }
}

// The music ports (the music, the ambient/battle port, the third sequence port): another copy on this output is heard.
bool MusicElsewhere() {
    if (AudioMutated("onesound_all") || AudioMutated("split_all")) {
        return false;
    }
    if (AudioOutputStartWait()) {
        return true;
    }
    return AudioOutputShared() && g_dir.heard != 0 && g_dir.heard != AudioOutputSelf();
}

// snd.cpp (coop-splitaudio's join twin, DC_COOP_AUDIO_MUTATE=join_driver_silent): a joining copy's driver takes none of the game's
// music loads or plays until a state set lands on it (as if a join stopped starting its place's music). Off: never.
bool AudioDriverHeld() {
    static const bool joining = TestEnv("DC_NETPLAY_TEST_JOIN") != nullptr;
    return joining && !g_snapshot_seen && AudioMutated("join_driver_silent");
}

// coop_split.cpp's SplitMusicHere (the track notes) and SplitMusicGain (sound.cpp's PlayedVolume: ports 0-2 at this gain).
bool AudioMusicHere() {
    return !MusicElsewhere();
}

float AudioMusicGain() {
    if (AudioMutated("onesound_all") || AudioMutated("split_all")) {
        return 1.0f;
    }
    if (AudioOutputStartWait()) {
        return 0.0f;
    }
    return AudioOutputShared() ? g_dir.gain : 1.0f;
}

bool SharedLoopSe(int se_no) {
    return se_no >= 50 && se_no <= 66;
}

bool SharedFlatSe(int se_no) {
    return se_no >= SE_THUNDER_RUMBLE && se_no <= SE_THUNDER_CLAP;
}

// The ambient port's volume co-op asks for (BattleMix, ReleaseMusic). (coop-splitaudio: as asked; the music gain, PlayedVolume's,
// keeps it at 0 where another copy's music is heard)
int AmbientPortVolume(int volume) {
    return volume;
}

// coop-splitaudio step 2 (the audio board's records): the background loops this copy's game keeps running and the level its own
// camera gives each (retail sets them every frame: dungeonmap.cpp's torches, edit.cpp's town sources), kept a few steps after the
// game last set one; and the floor SetBattleStyle last ran on (its boss floor).
struct LoopSeen {
    int se_no = -1;
    int level = 0;
    int age = 0;
};
LoopSeen g_loops_seen[kBoardLoops];
COOP_LOCAL(g_loops_seen, "this copy's sound: what it plays and for whom (presentation)");
constexpr int kLoopKeepSteps = 10;

struct StyleSeen {
    int map_no = -1;
    int floor = -1;
    int age = 1000;
} g_style_seen;
COOP_LOCAL(g_style_seen, "this copy's sound: what it plays and for whom (presentation)");

void LoopSeenSet(int se_no, int level) {
    LoopSeen *slot = nullptr;
    for (LoopSeen &l : g_loops_seen) {
        if (l.se_no == se_no) {
            slot = &l;
            break;
        }
        if (slot == nullptr && l.se_no < 0) {
            slot = &l;
        }
    }
    if (slot == nullptr) { // (more loops than slots: the oldest goes)
        slot = std::max_element(std::begin(g_loops_seen), std::end(g_loops_seen), [](const LoopSeen &a, const LoopSeen &b) { return a.age < b.age; });
    }
    if (slot->se_no != se_no || slot->age > 0) { // (several sets in one step: the loudest)
        slot->level = level;
    } else {
        slot->level = std::max(slot->level, level);
    }
    slot->se_no = se_no;
    slot->age = 0;
}

// coop-splitaudio step 3 (Jep 11-22, research 4.2 B): each background loop plays on ONE copy of its output, the copy whose own
// camera gives it the loudest level (the board's records: each copy's level for each loop id, judged per id, so copies apart on
// other floors count too); every other copy keeps the loop running at gain 0 (rule 2: muted by gain, the game's calls all made).
// The copy playing a loop keeps it until another is 20% louder (no flapping between two near torches); ties go to the lower
// player. A change ramps over 0.25 s (15 steps) so a hand-over has no click. Alone on its output: every loop, as retail.
// DC_COOP_AUDIO_MUTATE=ambient_lowest (twin): step 1's rule (the lowest player not apart plays every loop).
constexpr float kLoopHold = 1.2f;
constexpr float kLoopRamp = 1.0f / 15.0f;

struct LoopGain {
    float gain = -1.0f; // (-1: not set yet: the first answer is taken at once)
    bool  here = false;
};
LoopGain g_loop_gain[17]; // se 50-66
COOP_LOCAL(g_loop_gain, "this copy's sound: what it plays and for whom (presentation)");

bool LoopHere(int se_no, int my_level) {
    if (AudioOutputStartWait() && !AudioMutated("onesound_all")) {
        return false;
    }
    if (!AudioOutputShared() || AudioMutated("onesound_all")) {
        return true;
    }
    if (AudioMutated("ambient_lowest")) {
        return !SharedSoundsElsewhere();
    }
    const int          me = AudioOutputSelf();
    const AudioMember *members = nullptr;
    const int          count = AudioOutputMembers(&members);
    int                best = 0;
    float              best_score = -1.0f;
    for (int i = 0; i < count; i++) {
        if (!members[i].known) { // (a copy whose records are not on the board yet: step 1's rule until they are, a step or two)
            return !SharedSoundsElsewhere();
        }
    }
    for (int i = 0; i < count; i++) { // (in player order: strictly louder wins, so a tie keeps the lower player)
        int  level = 0;
        bool playing = false;
        if (members[i].player == me) {
            level = my_level;
            playing = g_loop_gain[se_no - 50].here;
        } else {
            for (const AudioLoopRecord &l : members[i].loops) {
                if (l.se_no == se_no) {
                    level = l.level;
                    playing = l.playing;
                }
            }
        }
        const float score = static_cast<float>(level) * (playing ? kLoopHold : 1.0f);
        if (score > best_score) {
            best_score = score;
            best = members[i].player;
        }
    }
    return best == me || best == 0;
}

// Each step: every loop's gain a ramp step toward its answer.
void StepLoopGains() {
    for (LoopGain &l : g_loop_gain) {
        if (l.gain >= 0.0f) {
            l.gain = l.here ? std::min(1.0f, l.gain + kLoopRamp) : std::max(0.0f, l.gain - kLoopRamp);
        }
    }
}

// This copy's records for the board, each step (CoopAudioStep's end; the board publishes them at the next step's start).
void PublishBoardRecords() {
    AudioLoopRecord loops[kBoardLoops];
    int             count = 0;
    for (LoopSeen &l : g_loops_seen) {
        if (l.se_no >= 0 && ++l.age > kLoopKeepSteps) {
            l = LoopSeen{};
        }
        if (l.se_no >= 0) {
            loops[count++] = AudioLoopRecord{l.se_no, l.level, g_loop_gain[l.se_no - 50].here};
        }
    }
    AudioBoardLoops(loops, count);

    AudioMusicRecord music;
    music.bgm_no = SndCoopDriverBgmNo(); // (what this copy plays: its own place's)
    music.bgm_playing = SndCoopDriverBgmPlay() == 1;
    music.battle = static_cast<int>(100.0f * (g_music.held ? g_music.vol : battle_music_volume) + 0.5f);
    if (static const char *test = TestEnv("DC_COOP_AUDIO_TEST_BATTLE"); test != nullptr) { // (test hook: see StepMusicDirector)
        int       share = 0;
        long long from = 0;
        long long to = 0;
        if (std::sscanf(test, "%d@%lld-%lld", &share, &from, &to) == 3 && NetplayLinkTick() >= from && NetplayLinkTick() < to) {
            music.battle = share;
        }
    }
    ++g_style_seen.age;
    music.boss = mode == 3 && g_style_seen.age <= 60 && g_style_seen.map_no >= 0 && g_style_seen.map_no < 7 && g_style_seen.map_no != 5 &&
                 g_style_seen.floor >= kMaxFloor[g_style_seen.map_no] - 1;
    music.heard = !MusicElsewhere();
    AudioBoardMusic(music);
}

// DC_COOP_AUDIO_LOG: a "coop-audioboard: ... reads" line a second, each member's records as this copy read them.
void LogBoardReads() {
    const AudioMember *members = nullptr;
    const int          count = AudioOutputMembers(&members);
    char               line[1024] = "";
    int                at = 0;
    for (int i = 0; i < count && at < static_cast<int>(sizeof line) - 160; i++) {
        const AudioMember &m = members[i];
        at += std::snprintf(line + at, sizeof line - at, " p%d[loops", m.player);
        for (const AudioLoopRecord &l : m.loops) {
            if (l.se_no >= 0 && at < static_cast<int>(sizeof line) - 100) {
                at += std::snprintf(line + at, sizeof line - at, " %d:%d%s", l.se_no, l.level, l.playing ? "+" : "");
            }
        }
        at += std::snprintf(line + at, sizeof line - at, "; bgm %d %d battle %d boss %d heard %d]", m.music.bgm_no, m.music.bgm_playing ? 1 : 0,
                            m.music.battle, m.music.boss ? 1 : 0, m.music.heard ? 1 : 0);
    }
    std::fprintf(stderr, "coop-audioboard: player %d tick %lld reads%s\n", coop::LinkPlayer().n(), (long long) NetplayLinkTick(), line);
}

// What this copy did with its shared and own sounds since its last line (DC_COOP_AUDIO_LOG).
struct OneSound {
    int loops = 0;     // background loop volumes the game set
    int loops_top = 0; // the loudest of them
    int loop_se = -1;  // and its sound
    int held = 0;      // of them, played at 0 here
    int loops_heard = 0; // of them, played above 0 here (coop-splitaudio)
    int flat_held = 0; // thunder not played here
    int own = 0;       // other sounds played
} g_one;
COOP_LOCAL(g_one, "this copy's sound: what it plays and for whom (presentation)");

} // namespace coop

// snd.cpp's SndSetSeVol (coop-onesound): the volume a background loop plays at on this copy.
int CoopSharedSeVolume(int se_no, int vol) {
    if (!coop::SharedLoopSe(se_no)) {
        return vol;
    }
    // coop-splitaudio test hook DC_COOP_AUDIO_TEST_LOOP_SCALE=<scale>@<link tick>: from that tick this copy's camera hears every
    // loop at scale times the game's level (as a camera farther from the torches would); off in play.
    if (static const char *scale = TestEnv("DC_COOP_AUDIO_TEST_LOOP_SCALE"); scale != nullptr) {
        float     factor = 1.0f;
        long long from = 0;
        if (std::sscanf(scale, "%f@%lld", &factor, &from) >= 1 && NetplayLinkTick() >= from) {
            vol = std::clamp(static_cast<int>(static_cast<float>(vol) * factor + 0.5f), 0, 127);
        }
    }
    coop::LoopSeenSet(se_no, vol); // coop-splitaudio: the board's record of it
    coop::g_one.loops++;
    if (vol >= coop::g_one.loops_top) {
        coop::g_one.loops_top = vol;
        coop::g_one.loop_se = se_no;
    }
    // coop-splitaudio step 3: the loudest copy on the output plays it; here at the loop's gain (0 where another copy plays it)
    coop::LoopGain &loop = coop::g_loop_gain[se_no - 50];
    loop.here = coop::LoopHere(se_no, vol);
    if (loop.gain < 0.0f) {
        loop.gain = loop.here ? 1.0f : 0.0f;
    }
    const int played = static_cast<int>(static_cast<float>(vol) * loop.gain + 0.5f);
    if (played == 0 && (vol > 0 || !loop.here)) { // (held: another copy's to play; a loop the game sets to 0 here is not)
        coop::g_one.held++;
    }
    if (played > 0) {
        coop::g_one.loops_heard++;
    }
    return played;
}

void CoopAudioStep() {
    using namespace coop;

    AudioOutputDeviceStep(); // coop-padspeaker: never onto a controller's own speaker
    AudioBoardStep(); // coop-splitaudio: the copies on this copy's audio output

    // coop-splitscreen: every view plays at player 1's volume (his copy says it; the others take it)
    if (SplitView()) {
        if (SplitViewIndex() == 0) {
            SplitPublishVolume(dc::platform::ConfigGet().master_volume, dc::platform::ConfigGet().surround);
        } else if (float volume = 1.0f; SplitSessionVolume(volume)) {
            static float applied = -1.0f;
            if (volume != applied) {
                applied = volume;
                audio::DefaultMixer().SetMasterGain(volume);
                std::printf("split-sound: this copy plays at player 1's volume %.2f\n", volume);
            }
        }
    }
    // coop-splitscreen (the developer's playtest 2: "you can't play music tracks in both clients ... just use P1's for now"): a view that is not
    // player 1's copy plays no music by any path. Each step, the volume its music ports (the music, the ambient loop, the third
    // sequence port) actually play at is read back; one heard here (by a path that did not ask PlayedVolume) is put to 0 and said.
    // (coop-splitaudio: once its music gain is 0; the ports put back at PlayedVolume, which is 0 there)
    if (SplitView() && MusicElsewhere() && AudioMusicGain() <= 0.0f) {
        for (int port = MIDI_PORT_BGM; port <= MIDI_PORT_UNK_2; port++) {
            if (const int heard = SoundCoopPlayedVolume(port); heard > 0) {
                SoundCoopMusicRefresh();
                std::printf("split-sound: view %d music port %d was heard at volume %d: muted (player 1's copy alone plays music)\n",
                            SplitViewIndex(), port, heard);
            }
        }
    }
    // coop-pt3-split4music: each change of whether this view's music is heard at all (any music port played above 0), said at once
    if (static int heard_was = -1; SplitView() && SplitSoundLogging()) {
        const int ports[3] = {SoundCoopPlayedVolume(MIDI_PORT_BGM), SoundCoopPlayedVolume(MIDI_PORT_AMBIENT), SoundCoopPlayedVolume(MIDI_PORT_UNK_2)};
        const int heard = (ports[0] > 0 && SoundCoopPlaying(MIDI_PORT_BGM)) || (ports[1] > 0 && SoundCoopPlaying(MIDI_PORT_AMBIENT)) ||
                          (ports[2] > 0 && SoundCoopPlaying(MIDI_PORT_UNK_2)) ? 1 : 0;
        if (heard != heard_was) {
            heard_was = heard;
            std::printf("split-sound: view %d music %s (ports played %d %d %d, session %s) at link tick %lld\n", SplitViewIndex(),
                        heard ? "heard" : "silent", ports[0], ports[1], ports[2], NetSessionName(NetSessionNow()), (long long) NetplayLinkTick());
        }
    }
    if (static int music_wait = 0; SplitView() && SplitSoundLogging() && --music_wait <= 0) {
        music_wait = 300; // (the music: player 1's copy plays it, the other views at volume 0)
        std::printf("split-sound: music tick %lld: port volume %d playing %d on view %d\n", (long long) NetplayLinkTick(),
                    SoundCoopPlayedVolume(MIDI_PORT_BGM), SoundCoopPlaying(MIDI_PORT_BGM) ? 1 : 0, SplitViewIndex());
    }
    if (g_music.held && ++g_music.idle >= kMusicIdleSteps) {
        ReleaseMusic(true);
    }
    coop::PropellerStops(); // coop-osmondhum: every other body's propeller hum ends after its 5 ticks (as SndSeSeqStep's)
    // coop-foldaudio (v0.3 same rules): every body's voice, each from its own member's set (player 2's partner body, players 3-6's
    // own: a star copy's or a test seat's). Only player 2's stepped: players 3-6 swung, were hurt and fell without a voice, and
    // there was one co-op voice bank. DC_COOP_AUDIO_MUTATE=voice_two_only (twin): player 2's alone, as before.
    for (int player = 2; player <= (AudioMutated("voice_two_only") ? 2 : kMaxPlayers); player++) {
        if (player != NetplayPairPartner() && !NetplaySeatPlays(coop::PlayerFromWire(player))) { // (coop-stayer36c: the pair partner)
            continue;
        }
        BodyScope body(BodySlotOf(player));
        LintSite  site("voice"); // (R3 S11: the reader's name on the runtime lint's lines)

        if (!ScopeIsResident()) { // (R3 S11: the game's player's voice is the game's own)
            StepVoice();
        }
    }
    // coop-splitaudio test hook DC_COOP_AUDIO_TEST_SET_WORDS=<set>@<link tick>: at that tick this copy goes through a state set's
    // music as AudioSnapshotBefore/Applied see it, the set's words naming music set <set> playing and the copy's place unchanged (as
    // a set taken from a copy whose own place plays another track); the game's words are put back in the same call, no tick passes.
    // Off in play.
    if (static const char *words_test = TestEnv("DC_COOP_AUDIO_TEST_SET_WORDS"); words_test != nullptr) {
        static bool done = false;
        int         set = -1;
        long long   at = 0;
        if (!done && std::sscanf(words_test, "%d@%lld", &set, &at) == 2 && NetplayLinkTick() >= at) {
            done = true;
            g_snapshot_test_scene = std::strstr(words_test, ":scene") != nullptr; // (the set brings a scene)
            const int          no = now_bgm_no;
            const BgmPlayState play = now_bgm_play;
            AudioSnapshotBefore();
            now_bgm_no = set;
            now_bgm_play = static_cast<BgmPlayState>(1);
            AudioSnapshotApplied();
            g_snapshot_test_scene = false;
            now_bgm_no = no;
            now_bgm_play = play;
        }
    }
    // coop-splitaudio test hook DC_COOP_AUDIO_TEST_OWN_TRACK=<set>@<link tick>: at that tick this copy's driver plays music set <set>,
    // the game's words untouched (as a copy whose own place plays another track). Off in play.
    if (static const char *own_test = TestEnv("DC_COOP_AUDIO_TEST_OWN_TRACK"); own_test != nullptr) {
        static bool done = false;
        int         set = -1;
        long long   at = 0;
        if (!done && std::sscanf(own_test, "%d@%lld", &set, &at) == 2 && NetplayLinkTick() >= at) {
            done = true;
            const bool played = SndCoopDriverPlaySet(set);
            std::fprintf(stderr, "coop-audio: test: this copy's driver plays music set %d: %s (the game's words: track %d)\n", set,
                         played ? "playing" : "not loaded", now_bgm_no);
        }
    }
    if (static int drv_wait = 0; Logging() && AudioOutputSelf() > 0 && --drv_wait <= 0) {
        drv_wait = 60;
        std::fprintf(stderr, "coop-audio: music player %d tick %lld: driver track %d playing %d, words track %d playing %d\n",
                     AudioOutputSelf(), (long long) NetplayLinkTick(), SndCoopDriverBgmNo(), SndCoopDriverBgmPlay(), now_bgm_no,
                     static_cast<int>(now_bgm_play));
    }
    // coop-splitaudio test hook DC_COOP_AUDIO_TEST_VOICE=<se>:<voice set>@<tick>[,<tick>...]: at those link ticks this copy asks the
    // voice repeat guard for voice sound se of that set, as a copy whose player of that character says it would (the guard's own
    // line says played or dropped; nothing is played). Off in play.
    if (static const char *voice_test = TestEnv("DC_COOP_AUDIO_TEST_VOICE"); voice_test != nullptr && AudioOutputSelf() > 0) {
        static long long said_at = -1;
        int              se = 0;
        int              set = 0;
        const char      *at = std::strchr(voice_test, '@');
        if (std::sscanf(voice_test, "%d:%d", &se, &set) == 2 && at != nullptr && NetplayLinkTick() != said_at) {
            for (const char *t = at + 1; *t != '\0'; t = std::strchr(t, ',') != nullptr ? std::strchr(t, ',') + 1 : t + std::strlen(t)) {
                if (std::atoll(t) == NetplayLinkTick()) {
                    said_at = NetplayLinkTick();
                    VoiceRepeatDrops(se, set);
                    break;
                }
            }
        }
    }

    // coop-onesound: the music ports, held at 0 on a window whose shared sounds are player 1's copy's, the game's again after.
    // (coop-splitaudio: a copy whose output's music another copy plays)
    // (coop-splitaudio step 4: the music director's answer, its gain in sound.cpp's PlayedVolume; nothing overridden here)
    StepMusicDirector();
    static bool shared_held = false;
    const bool  hold = MusicElsewhere();
    if (hold != shared_held) {
        shared_held = hold;
        std::printf("coop-onesound: this copy (player %d) %s at link tick %lld\n", coop::LinkPlayer().n(),
                    hold ? "shares its audio output with a lower player's copy: its music and background loops play from there"
                         : "plays its own music and background loops again (alone on its audio output, or the copy heard on it)",
                    (long long) NetplayLinkTick());
        std::fflush(stdout);
    }
    if (static int one_wait = 0; Logging() && --one_wait <= 0) {
        one_wait = 60;
        std::printf("coop-onesound: player %d tick %lld: shared %s; loops %d (loudest se %d at %d), held at 0 %d; thunder held %d; "
                    "music ports played %d %d %d; other sounds played %d; loops heard %d\n",
                    coop::LinkPlayer().n(), (long long) NetplayLinkTick(), SharedSoundsElsewhere() ? "elsewhere" : "here", g_one.loops, g_one.loop_se, g_one.loops_top,
                    g_one.held, g_one.flat_held, SoundCoopPlayedVolume(MIDI_PORT_BGM), SoundCoopPlayedVolume(MIDI_PORT_AMBIENT),
                    SoundCoopPlayedVolume(MIDI_PORT_UNK_2), g_one.own, g_one.loops_heard);
        g_one = OneSound{};
        LogBoardReads(); // coop-splitaudio
    }
    StepLoopGains();       // coop-splitaudio step 3
    PublishBoardRecords(); // coop-splitaudio

    static bool said = false;
    if (Logging() && !said) {
        said = true;
        std::printf("coop-audio: on, mutation [%s]\n", TestEnvOr("DC_COOP_AUDIO_MUTATE", "none"));
    }

    static int log_wait = 0;
    BodyScope  pair(PlayerSlot(PairStepPlayer())); // (R3 S11, Jep 11-28: the log's partner is the pair's body the step steps: slot 1 outside any before)
    if (Logging() && !ScopeIsResident() && PartnerOnFloor() && --log_wait <= 0) { // (R3 S11: none for the game's player: no body)
        log_wait = 60;
        // The floor music this copy plays, by the monster nearest its own player (both in couch co-op).
        float near = 10000.0f;
        if (NowMonstorUnit != nullptr) {
            const int player = coop::LinkPlayer().n();
            // (coop-sixlintdown: players 2-6 by their own body)
            near = player >= 2 && player <= kMaxPlayers ? NearestMonster(g_bodies[BodySlotOf(player)].pos) : NearestMonster(CharaMain.pos);
            if (player == 0) {
                near = std::min(near, NearestMonster(CurBody().pos));
            }
        }
        std::printf("coop-audio: bgm player %d near %.1f playing %d played %d\n", coop::LinkPlayer().n(), near,
                    SoundCoopPlaying(MIDI_PORT_BGM) ? 1 : 0, SoundCoopPlayedVolume(MIDI_PORT_BGM));
        std::printf("coop-audio: listener player %d partner_listens %d at %.1f %.1f, player %.1f %.1f, partner %.1f %.1f\n",
                    coop::LinkPlayer().n(), PartnerListens() ? 1 : 0, camera_pos[0], camera_pos[2], CharaMain.pos[0],
                    CharaMain.pos[2], CurBody().pos[0], CurBody().pos[2]);
    }
}

// retail's, and on the partner's copy the player's fighting sounds are placed where he stands.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void SndSePlay(int se_no, int vol, int voice) {
    if (coop::HerOwnVoiceSound(se_no)) { // coop-gapvoice: her own voice from her member's set
        return;
    }
    coop::KeySoundRecord(1, se_no); // coop-comboaudio (the tests'): the player's own key sounds
    // pt4-osmondsound test trace (DC_COOP_TEST_SE_TRACE=1): every sound the game starts on this copy, by number and link tick.
    if (static const bool se_trace = TestEnvOn("DC_COOP_TEST_SE_TRACE"); se_trace) {
        std::fprintf(stderr, "coop-se: sound %d started on this copy at link tick %lld\n", se_no, (long long) NetplayLinkTick());
    }
    // coop-soundpt: the game's one SE_WARNING is motionDrive's beep for player 1's weapon about to break: his alone (Jep's
    // playtest, 2026-10-30: player 2 heard it). Player 2's own (PartnerWeaponWarning) comes owned by her.
    // DC_COOP_AUDIO_MUTATE=hiswarning: nobody's, on both copies, as before (twin).
    const bool       drive_warning = se_no == SE_WARNING && !coop::OwnedNow(se_no) && !coop::AudioMutated("hiswarning"); // (a menu-only owner around it: still nobody's)
    coop::SoundOwner warning_owner(drive_warning ? 1 : coop::g_owner.player, drive_warning ? false : coop::g_owner.menu_only);
    SND_SE_INFO     *info = coop::SeInfo(se_no);

    if (info == nullptr || coop::OthersSound(se_no)) { // coop-menuse
        return;
    }
    // coop-onesound: on a window whose shared sounds are player 1's copy's, a background loop starts at 0 (it runs, so it is heard
    // here the moment that copy goes; its volume is SndSetSeVol's) and thunder is not played here.
    // (coop-splitaudio step 3: a loop starts at 0 on a copy sharing its output that does not play it now; the game's next
    // SndSetSeVol gives it its gain)
    const bool loop_elsewhere = coop::SharedLoopSe(se_no) && coop::AudioOutputShared() &&
                                !(coop::g_loop_gain[se_no - 50].gain >= 0.0f ? coop::g_loop_gain[se_no - 50].here
                                                                           : coop::LoopHere(se_no, coop::Level(info, vol, 1.0f))) &&
                                !coop::AudioMutated("onesound_all") &&
                                (!coop::AudioMutated("ambient_lowest") || coop::SharedSoundsElsewhere());
    if (loop_elsewhere || (coop::SharedSoundsElsewhere() && coop::SharedFlatSe(se_no))) {
        if (coop::SharedFlatSe(se_no)) {
            coop::g_one.flat_held++;
            return;
        }
        CSnd.SE_Play(coop::PortOf(info), info->bank, info->prog, 0, voice); // (at 0 even for a row with no volume of its own)
        return;
    } else if (!coop::SharedLoopSe(se_no)) {
        coop::g_one.own++;
    }
    const bool owned = coop::OwnedNow(se_no);
    if (owned) {
        coop::SplitOwned(se_no, "owned");
    }

    // coop-soundpt: a sound with a place of its own (SoundFrom: her step's, a hit where it lands) comes from there, unless it is
    // one player's alone (a menu's); before the player's own placing below, which would put her hits where Toan stands.
    if (coop::g_from != nullptr && !coop::OwnedNow(se_no) && coop::Enabled() && !coop::AudioMutated("partnerflat")) {
        if (!coop::SplitHears(coop::g_from, se_no, "placed")) { // coop-splitscreen
            return;
        }
        float volume;
        float pan;
        coop::PlacedVolPan(se_no, &volume, &pan, coop::g_from, coop::kNear, coop::kFar); // (coop-splitaudio step 5)
        if (coop::VoiceRepeatDrops(se_no, now_voice_set)) {
            return;
        }
        const int level = coop::Level(info, vol, volume);
        CSnd.SE_Play(coop::PortOf(info), info->bank, info->prog, coop::HardwarePan(pan), 127, level, voice);
        if (coop::Logging()) {
            std::printf("coop-audio: partner-placed sound %d vol %d pan %d, %.0f from the listener on player %d's copy\n", se_no, level,
                        coop::HardwarePan(pan), DistVector(camera_pos, const_cast<float *>(coop::g_from)), coop::LinkPlayer().n());
        }
        return;
    }

    // coop-farcull: a monster's flat sound, from the monster when only another player woke it (MonsterSounds).
    if (!coop::OwnedNow(se_no)) {
        sceVu0FVECTOR at;
        float         near_dist;
        float         far_dist;
        float         from_own;
        float         wake;
        bool          motion = false;

        if (coop::MonsterSoundPlace(se_no, at, &near_dist, &far_dist, &from_own, &wake, &motion)) {
            if (!coop::SplitHears(at, se_no, "monster")) { // coop-splitscreen
                return;
            }
            float volume;
            float pan;
            coop::PlacedVolPan(se_no, &volume, &pan, at, near_dist, far_dist); // (coop-splitaudio step 5)
            const int level = coop::Level(info, vol, volume);
            CSnd.SE_Play(coop::PortOf(info), info->bank, info->prog, coop::HardwarePan(pan), 127, level, voice);
            if (coop::Logging()) {
                std::printf("coop-audio: monster %d's sound %d placed vol %d pan %d, %.0f from the listener, %.0f from this copy's player (wakes within %.0f) on player %d's copy, %s\n",
                            NowMonstorUnit->current_monster, se_no, level, coop::HardwarePan(pan), DistVector(camera_pos, at), from_own, wake, coop::LinkPlayer().n(),
                            motion ? "its motion's" : "a flat one");
            }
            return;
        }
    }

    // coop-entrance2 (the cave's carried walk-in, DCO-45): his sounds placed where he is drawn, not at CharaMain.pos ((0 0 0) while a
    // scene's node carries him: his steps down the cave's stairs went silent on her copy). DC_COOP_MUTATE=farplayer_main_pos: as before.
    sceVu0FVECTOR player_drawn;

    coop::PlayerDrawnAt(player_drawn);
    if (coop::PartnerListens() && coop::PlayerSound(se_no) && !coop::AudioMutated("flat")) {
        if (!coop::SplitHears(CharaMain.pos, se_no, "player")) { // coop-splitscreen (his own: his copy's)
            return;
        }
        float volume;
        float pan;
        coop::PlacedVolPan(se_no, &volume, &pan, player_drawn, coop::kNear, coop::kFar); // (coop-splitaudio step 5)
        if (coop::VoiceRepeatDrops(se_no, now_voice_set)) {
            return;
        }
        const int level = coop::Level(info, vol, volume);
        CSnd.SE_Play(coop::PortOf(info), info->bank, info->prog, coop::HardwarePan(pan), 127, level, voice);
        if (coop::Logging()) {
            std::printf("coop-audio: player sound %d placed vol %d pan %d, listener %.0f from the player\n", se_no, level,
                        coop::HardwarePan(pan), DistVector(camera_pos, player_drawn));
        }
        return;
    }

    if (coop::Logging() && coop::PresentationSound(se_no)) { // coop-chestsound
        std::printf("coop-audio: sound %d flat on player %d's copy\n", se_no, coop::LinkPlayer().n());
    }
    // coop-splitscreen: flat. A monster's own (inside its wake distance of this copy's player) is the monster's place's; the
    // player's own fighting sounds his; the rest player 1's copy's.
    if (!owned) {
        sceVu0FVECTOR monster;
        if (coop::MonsterStepAt(monster) ? !coop::SplitHears(monster, se_no, "monsterflat")
                                         : coop::PlayerSound(se_no) ? !coop::SplitHears(CharaMain.pos, se_no, "playerflat")
                                                                    : !coop::SplitFlat(se_no, "flat")) {
            return;
        }
    }
    if (coop::VoiceRepeatDrops(se_no, now_voice_set)) { // (coop-splitaudio step 5)
        return;
    }
    if (info->vol_no < 0) {
        vol = 127;
    }
    if (vol < 0) {
        CSnd.SE_Play(coop::PortOf(info), info->vol_no, voice);
    } else {
        CSnd.SE_Play(coop::PortOf(info), info->bank, info->prog, vol, voice);
    }
}
} // namespace dc::game

// retail's, but (coop-chestsound) on the partner's copy the player's presentations' jingles (a chest's acquired jingle, an
// Atla's chime, a gate key's) come from where he stands, as his chest's own sound does.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void SndSPSePlay(int se_no, int vol) {
    sceVu0FVECTOR player_drawn; // (coop-entrance2, DCO-45: where he is drawn)

    coop::PlayerDrawnAt(player_drawn);
    SND_SE_INFO *info = se_no >= 0 && se_no < 64 ? &special_se_info[se_no] : nullptr;

    if (info == nullptr) {
        return;
    }
    if (info->vol_no < 0) {
        vol = 64;
    }

    if (coop::PartnerListens() && coop::PlayerPresenting() && !coop::AudioMutated("chestflat")) {
        if (!coop::SplitHears(CharaMain.pos, se_no, "special")) { // coop-splitscreen (his presentation's: his copy's)
            return;
        }
        float volume;
        float pan;
        SndGetVolPan(&volume, &pan, player_drawn, coop::kNear, coop::kFar);
        const int base = vol >= 0 ? vol : CSnd.GetSeInfTbl()[info->vol_no * 2 + 1];
        const int level = std::clamp(static_cast<int>(static_cast<float>(base) * volume), 0, 127);
        CSnd.SE_Play(MIDI_PORT_SE_SPECIAL, info->bank, info->prog, coop::HardwarePan(pan), 127, level, 0);
        if (coop::Logging()) {
            std::printf("coop-audio: player special sound %d placed vol %d pan %d, listener %.0f from the player\n", se_no, level,
                        coop::HardwarePan(pan), DistVector(camera_pos, player_drawn));
        }
        return;
    }

    if (coop::Logging() && coop::PlayerPresenting()) {
        std::printf("coop-audio: special sound %d flat on player %d's copy\n", se_no, coop::LinkPlayer().n());
    }
    if (!coop::OwnedNow(se_no) && !(coop::PlayerPresenting() ? coop::SplitHears(CharaMain.pos, se_no, "specialflat") : coop::SplitFlat(se_no, "specialflat"))) {
        return; // coop-splitscreen
    }
    if (vol < 0) {
        CSnd.SE_Play(MIDI_PORT_SE_SPECIAL, info->vol_no, 0);
    } else {
        CSnd.SE_Play(MIDI_PORT_SE_SPECIAL, info->bank, info->prog, vol, 0);
    }
}
} // namespace dc::game

// retail's, then this copy's own battle music (BattleMix).
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
float SetBattleStyle(int map_no, int preserve_bgm) {
    float         nearest = 10000;
    sceVu0FVECTOR position;
    sceVu0FVECTOR player;
    float         bgm_volume = 0.0f;     // 9418a550 starts both at 0
    float         ambient_volume = 0.0f;

    sceVu0CopyVector(player, CharaMain.pos);

    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state == -1) {
            continue;
        }
        if (NowMonstorUnit->monster[i].revealed == 0) {
            continue;
        }
        NowMonstorUnit->chara[i][0].GetPosition(position);
        float distance = DistVector(player, position);
        if (distance < nearest) {
            nearest = distance;
        }
    }

    if (map_no != 5) {
        int floors = coop::kMaxFloor[map_no];

        if (UserStatus->cur_floor < floors - 1) {
            BtBattleMusic_Excg(nearest, &bgm_volume, &ambient_volume);

            if (ambient_volume > 0.0f) {
                SndAmbientPlay(0);
            }

            if (preserve_bgm == 0) {
                SndSetBgmVolf(bgm_volume);
            }

            SndAmbientSetVolf(ambient_volume);
            coop::BattleMix(nearest, preserve_bgm, bgm_volume, ambient_volume); // coop: audio
        }
    }
    coop::g_style_seen = coop::StyleSeen{map_no, UserStatus->cur_floor, 0}; // coop-splitaudio: the board's boss floor

    return nearest;
}
} // namespace dc::game

// retail's, and this copy's own battle music goes with the game's.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void BtBattleMusic_Init() {
    battle_music_active = false;
    battle_music_wait = 0;
    battle_music_volume = 0.0f;
    coop::ReleaseMusic(true); // coop: audio
}
} // namespace dc::game

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void BtBattleMusic_Stop() {
    coop::ReleaseMusic(true); // coop: audio
    if (battle_music_active) {
        SndSetBgmVolf(1.0f);
        SndAmbientSetVolf(0.0f);
        BtBattleMusic_Init();
    }
}
} // namespace dc::game

// retail's, but on player 2's copy walking a town with her own camera the town's placed sounds (EdSetSoundSrcVol: rivers,
// fires, doors; then the footsteps) listen from her camera, not the game's (coop-soundpt, CoopTownListener). The town's
// sources are still gathered round the game's camera (its parts in reach), only heard from hers.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void SndSetCamera(float *position, float *rotation) {
    sceVu0CopyVector(camera_pos, position);
    sceVu0CopyVector(camera_dir, rotation);

    if (mode == 2 && !coop::AudioMutated("listener")) { // GAME_MODE_EDIT
        CoopTownListener(camera_pos, camera_dir);
    }

    // DC_COOP_AUDIO_LOG: where player 2's copy listens in town against where she and Toan stand, once a second.
    static int said = 0;
    float      her[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    // sixlint: a test hook's or log's player 2 (copy B), not a player rule
    if (coop::Logging() && mode == 2 && coop::LinkPlayer() == coop::PlayerNum{2} && Chara != nullptr && coop::TownPartnerShown(her, nullptr) && ++said % 60 == 1) {
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        std::printf("coop-audio: town listener at (%.0f %.0f) on player 2's copy, %.0f from her, %.0f from Toan\n", camera_pos[0], camera_pos[2],
                    DistVector(camera_pos, her), DistVector(camera_pos, toan));
    }
}
} // namespace dc::game

// coop-pt1108: the listener set again as it stands, through the town's own path above, for a tick no town walk sets it (CoopTownListenerTick).
void CoopAudioListenerAgain() {
    SndSetCamera(camera_pos, camera_dir);
}

// retail's: the sound listens from the camera the copy draws from (the partner's on its own copy).
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void SndSetCamera(CCamera *camera) {
    if (coop::AudioMutated("listener")) {
        camera = (CCamera *) &MainCamera__4;
    }
    camera->GetPos(camera_pos);
    camera->GetDir(camera_dir);
}
} // namespace dc::game
