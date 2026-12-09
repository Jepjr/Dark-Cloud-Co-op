#pragma once

#include "coop/game_ns.hpp"
#include "coop/player_no.hpp"

#include <array>
#include <cstdint>
#include <optional>

// coop: audio. What each copy hears, from its own player. Sound is presentation only: nothing here
// draws the random generator or writes anything the game reads, so the copies' simulation and the
// link's checksum are the same whatever each copy hears.
//
// Listener: each copy pans and fades its placed sounds (SndGetVolPan) against the camera it draws
// from (SndSetCamera in DrawDungeon), so player 2's copy hears from Xiao's camera while the cameras
// are independent. Couch co-op has one camera, which frames both players, so it listens from there.
// On player 2's copy the player's own unplaced sounds (his swings, shouts, hurts and throws, which
// retail plays flat because the camera is always on him) are placed where he stands.
//
// Battle music: retail crossfades the field and battle music by the monster nearest the player
// (SetBattleStyle). Each copy keeps retail's game state as it is and plays the crossfade by its own
// player's nearest monster instead: player 2's copy by the partner's, couch co-op by whichever of
// the two is nearer one.
//
// Voice: the partner's voice set plays on a mixer port of its own (kCoopVoicePort), so the partner's
// shouts, hurts and falls are its own character's while the game's voice set stays the player's.
//
// Menu sounds (coop-menuse): the menus step on both linked copies for the lockstep, so their sounds played on both
// (Jep's 2026-10-25 "Both players can hear each others menu noises"; "Xiao pressing square or circle in the dungeon
// plays the menu cancel noise and p1 can hear it"). A menu's step and draw, and player 2's own input on a floor, say
// whose they are (coop::SoundOwner); a sound played inside one plays on its owner's copy only (couch: the one copy).

// The mixer port the partner's voice set is bound to: one the game never plays on.
constexpr int kCoopVoicePort = 9;
// coop-atlaopen: the mixer port player 2's special set (her presentations' sounds) is bound to: one the game never plays on.
constexpr int kCoopSpecialPort = 8;

// CSound::Step calls it once a step, before the step's effects are sent.
void CoopAudioStep();

// sound.cpp: the mixer for this copy alone.
// Plays port at volume instead of the game's (-1: the game's again).
namespace dc::game {
void SoundCoopMusicVolume(int port, int volume);
// Plays port at the game's volume times scale (1: as the game sets it), so the game's fades go on.
void SoundCoopMusicScale(int port, float scale);
// coop-splitaudio: the music ports set again at their played volume (the music gain moved).
void SoundCoopMusicRefresh();
// The volume the mixer plays port at on this copy.
int SoundCoopPlayedVolume(int port);
// Whether a sequence plays on port.
bool SoundCoopPlaying(int port);
// The sequence table's volume of a port's sequence, -1 for none.
int SoundCoopSequenceVolume(int port, int seq_no);
// Starts the ambient port's sequence seq_no when nothing plays there; true when something does.
bool SoundCoopStartBattle(int seq_no);
// Stops what SoundCoopStartBattle started, unless the game has since started it too.
void SoundCoopStopBattle();
// coop-foldaudio (v0.3 same rules: every body's own voice): a character's voice set (sound/voice/voiceN.snd) is a bank of its own
// on a port of its own (kCoopVoicePort, then the ports the game never plays on, 3-7: up to six sets, one a member), held while a
// body (or the lobby's card) uses it. Load: one use more, the bank loaded and bound on its first (false when it cannot be);
// release: one use fewer, the bank unbound and freed with its last.
bool SoundCoopLoadVoice(int set_no);
void SoundCoopReleaseVoice(int set_no);
// Plays one program of voice set set_no on its port (nothing when it is not loaded).
void SoundCoopVoice(int set_no, int bank, int program, int pan, int volume);
// The port voice set set_no is bound to, -1 none (the logs').
int SoundCoopVoicePort(int set_no);
// coop-atlaopen: binds special set set_no (sound/special/spN.snd) to kCoopSpecialPort (already bound: nothing to do).
bool SoundCoopLoadSpecial(int set_no);
// Plays one program of it, centred; false when no set is bound.
bool SoundCoopSpecial(int bank, int program, int volume);
// The game's effect table's volume of row se_no, -1 for none.
int SoundCoopEffectVolume(int se_no);
} // namespace dc::game

namespace coop {
// coop-comboaudio (the combo rows): the key sounds (the voice set's swings and shouts, Goro's smash) player 1's attacks played
// through SndSePlay and player 2's through her own voice, in order (up to 64 each); cleared by the bot.
void KeySoundRecord(MaybePlayer player, int se_no);
void KeySoundsClear(int player);
int  KeySoundsRead(int player, const int **list);

void AudioSnapshotBefore();  // coop-pt1109c: the sound driver's track, before a state set lands over the words for it
void AudioSnapshotApplied(); // coop-pt1109c: after: the driver made to match the set

// coop-menuse: the sounds played while one lives are player's (1 or 2; 0 everyone's, as retail's), heard on that
// player's copy alone. menu_only: only the menu's own sounds (cursor, confirm, refuse; lock-on) are the player's,
// for input that also plays the world's (player 2's swings, items and lock on a floor). They nest.
// DC_COOP_AUDIO_MUTATE=menuse (the twin): every copy plays them, as before.
class SoundOwner {
public:
    explicit SoundOwner(int player, bool menu_only = false); // (the int entry: the recipes', and 0 everyone's)
    explicit SoundOwner(MaybePlayer player, bool menu_only = false) : SoundOwner(PlayerToWire(player), menu_only) {} // (A3: a typed player; nobody: everyone's)
    ~SoundOwner();
    SoundOwner(const SoundOwner &) = delete;
    SoundOwner &operator=(const SoundOwner &) = delete;

private:
    int  player_;
    bool menu_only_;
};

// coop-p2rumble: the player (1 up) a SoundOwner names now (whose own step or menu runs: menu_only or not), 0 none.
int SoundOwnerPlayer();

// coop-soundpt (Jep's playtest, 2026-10-30: "p1 can hear p2 shooting an enemy from really far away"): the sounds played
// while one lives come from where `at` stands (the partner's step: her swings, shots, hits, items, traps), placed against
// this copy's listener as the game places a monster's (SndGetVolPan), so the other player hears them fade with distance.
// Nests; a SoundOwner's player-only sounds still play on their owner's copy alone.
// DC_COOP_AUDIO_MUTATE=partnerflat (the twin): played flat on every copy, as before.
class SoundFrom {
public:
    explicit SoundFrom(const float *at);
    ~SoundFrom();
    SoundFrom(const SoundFrom &) = delete;
    SoundFrom &operator=(const SoundFrom &) = delete;

private:
    const float *at_;
};

// root1 step 7b: retail's hit lines (BtCheckDamageProc) run for a body under its swap (Walk, around DunBodyStep), whose SoundOwner makes every sound the body's
// player's alone; a hit's sounds are the world's (the blow, the block, its hurt voice: co-op's TakeHits played them for every copy where
// the body stood). While one lives inside a body's swap: only the menu's sounds are its player's, the rest placed where it stands (its
// voice from its own set, PartnerSound). Nothing outside a swap (the game's player's hits: retail's, untouched). root1 design E: and the
// sound sequences its step starts (BodySeqSounds) are its own, taken as it ends.
class BodyStepWorldSounds {
public:
    BodyStepWorldSounds();
    ~BodyStepWorldSounds();
    BodyStepWorldSounds(const BodyStepWorldSounds &) = delete;
    BodyStepWorldSounds &operator=(const BodyStepWorldSounds &) = delete;

private:
    std::optional<SoundOwner> owner_;
    std::optional<SoundFrom>  from_;
    std::array<std::uint64_t, 32> seq_{}; // root1 design E: the game's sound sequences as the step began (snd.cpp se_seq, 8 bytes a slot)
};

// coop-farcull (Jep's rc1 playtest: player 1 heard the mimic player 2 opened across the floor): while one lives (motionDrive's
// monster step), a monster's own flat sounds (its script's SET_SND_NOW: the mimic's reveal, a roar; the unit's hit sounds) play
// as retail's while the monster is inside its wake distance of this copy's own player (retail only steps a monster there), and
// past it, where only another player woke it, from the monster, placed against this copy's listener with the monster's own
// fall-off (SoundCheck's: 50 to 500, 350 to 1000 for one that cannot be locked on), so across the floor it is not heard.
// DC_COOP_AUDIO_MUTATE=monsterflat (twin): flat on every copy, as before.
class MonsterSounds {
public:
    MonsterSounds();
    ~MonsterSounds();
    MonsterSounds(const MonsterSounds &) = delete;
    MonsterSounds &operator=(const MonsterSounds &) = delete;

private:
    bool was_;
};

// coop-soundpt: player 2's own weapon about to break (as motionDrive's warning for player 1): its beep on her copy alone,
// on her own clock. Called once a tick on a floor from her step.
void PartnerWeaponWarning();

// coop-wellsound: a voice sound of player 2's own (400-499: her recover at a healing spring, her items' recover), from her
// member's voice set at where she stands, on every copy; the game's SndSePlay takes it from player 1's member's set.
void PartnerVoiceSound(int se_no);
// coop-osmondhum (same rules): Osmond's propeller hum, one count per player (body slot 0-5). PropellerStep: a play tick of that player's
// Osmond, the voice (0-9) whose 5-tick hum starts now, -1 none (retail's MoveChara count). PropellerHum: the body in scope's (Walk), from its own voice set, placed where it stands.
// PropellerStops: the audio step's, each body's hum ended after its 5 ticks.
int  PropellerStep(int slot);
void PropellerHum();
void PropellerStops();
// coop-downrevive: a downed player's call for help heard on this copy (coop_deathmenu): its member's voice, flat; false: no such sound.
bool HelpCallSound(coop::PlayerNum player, int se_no);
bool HelpCallMemberSound(int member, int se_no); // (a call heard from apart: by its member, flat)

// coop-atlaopen: player 2's chest and Atla presentations' special sounds (retail's SndSPSePlay: the acquired jingle,
// the Atla's chime), from her own special set on kCoopSpecialPort, so player 1's (the game's MIDI_PORT_SE_SPECIAL set)
// is never swapped. Presentation sound: heard on her copy (and the one copy unlinked), as her presentation is drawn there.
// PartnerSpecialLoad binds set_no ahead of the sound; PartnerSpecialSound plays its se_no (special_se_info's row).
void PartnerSpecialLoad(int set_no);
void PartnerSpecialSound(int set_no, int se_no);

} // namespace coop
