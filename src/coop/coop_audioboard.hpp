#pragma once

#include <cstdint>

// coop-splitaudio (Jep 11-22, debug/notes/split-audio-research.md): the copies that play into ONE audio output.
//
// Every player's copy has its own sound driver. Copies whose drivers play into the same output (the same speakers: the
// split screen's views, several windows on one PC on the same device) hear each other's sounds, so a sound the world makes
// must play on one of them only; a copy alone on its output (another PC, or later a window that picked its own output: a
// monitor's or a TV's speakers) plays everything. The grouping is by the output, never by the PC.
//
// Each copy names its output (AudioOutputName) and the game it is in, and keeps a slot in a small shared record of that
// output and game (the audio board: a named shared memory block on this PC, one per output and game). Audio only READS the
// board and the game state and writes only its own slot and its own mixer: nothing here reaches the game state, so the
// copies' simulations are the same whatever each hears. A copy that cannot open the board plays everything (fail open).
//
// The output's name: DC_COOP_AUDIO_TEST_OUTPUT=<name> (tests: two copies with other names are on other outputs); else the
// device the copy's driver plays on ("dev:<the default playback device's name>", as every copy opens the system default
// today); else, with no device (a test's silent driver), a split screen view's window ("split:<session>"); else none
// (alone). The game: a split screen view's session; else DC_COOP_AUDIO_GAME (a copy with none set gives "pid<its pid>" to the
// copies it starts, the multi-window seats and handed windows; "auto" (tests): the link's port); else its own pid.
// DC_COOP_AUDIO_MUTATE=output_by_pc (twin): the output is left out, so every copy of the game on this PC is one group.
// DC_COOP_AUDIO_LOG / DC_SPLIT_SOUND_LOG: "coop-audioboard:" lines (stderr) when this copy's output or group changes.

namespace coop {

// coop-padspeaker (Jep's v0.3 playtest, 11-23: "all sound stopped" when a DualSense was plugged in for player 2): Windows makes a
// controller's own speaker ("Speakers (Wireless Controller)") the default playback device as it arrives, and the stream, opened on
// the default, followed it there. CoopAudioStep, each second: when the system's default moves to a game controller's speaker, this
// copy keeps playing on the device it had; when it moves anywhere else, it follows. A copy started with a controller's speaker as
// the default plays there (the player's own choice). Logged "coop-audio: output: ...".
// DC_COOP_AUDIO_MUTATE=follow_pad_speaker (twin): follows the default wherever it goes, as before.
// Test hook DC_COOP_AUDIO_TEST_DEFAULTS="<second>=<name>,...": the system's default is <name> from that second of this copy's audio
// steps (60 a second) on, the devices every name given so far; nothing is opened (the decision logged alone).
void AudioOutputDeviceStep();

// CoopAudioStep: names the output, keeps this copy's slot and reads the others'.
void AudioBoardStep();

// The output this copy plays into ("" none).
const char *AudioOutputName();

// Whether another copy of this game (linked, its process alive) plays into this copy's output.
bool AudioOutputShared();

// Whether player (1 up) is a copy on this output (this copy's own player always, while it is linked).
bool AudioOnOutput(int player);

// Whether player (1 up) on this output is in a world of its own (apart). False for a player not on it.
bool AudioOutputApart(int player);

// The lowest player on this output (this copy's own when alone); ignore_apart: of those not apart (0: none).
int AudioOutputLowest(bool ignore_apart = false);

// The player this copy is on the board as (the one it linked as, linked or apart; 0 none).
int AudioOutputSelf();

// A split screen view other than view 0 before it has met its pane-mates on the board: it leaves the music and the background
// loops to view 0 meanwhile (DC_COOP_AUDIO_MUTATE=split_start_alone, twin: it plays them). Also (coop-pt3-split4music, Jep's
// playtest 3, 12-01: a four-pane start played the town music from several panes) a copy not in the game yet (its session at the
// title or joining: a pane's or a window's black title before its link) while a copy in the game plays into its output: it is no
// member of the output (no vote, never the one heard) and plays none of the shared sounds till its link lands.
// DC_COOP_AUDIO_MUTATE=joiner_heard (twin): a joining copy is a member as before (its title track votes; it may be the one heard).
bool AudioOutputStartWait();

// ---- the audio board's records (step 2): what each copy on the output says of its own sound, read by the others ----
// Audio facts only: written from what this copy's game asked of its own sound driver, read to decide which copy plays what.

// A background loop (a world sound the game keeps running: the floors' and the town's, se 50-66) and the level this copy's
// own camera gives it (0-127, the game's), and whether this copy plays it now (hold: the winner keeps it).
constexpr int kBoardLoops = 8;
struct AudioLoopRecord {
    int  se_no = -1;
    int  level = 0;
    bool playing = false;
};

// This copy's music: the track the game plays (its number, -1 none), the battle music's share (0-100: retail's crossfade by
// this copy's own player's nearest monster), a boss fight, and whether this copy is the one heard now.
struct AudioMusicRecord {
    int  bgm_no = -1;
    bool bgm_playing = false;
    int  battle = 0;
    bool boss = false;
    bool heard = false;
};

struct AudioMember {
    int              player = 0;
    bool             apart = false;
    bool             known = false; // its records published at least once (a copy just started has none yet)
    AudioLoopRecord  loops[kBoardLoops];
    AudioMusicRecord music;
    int              pick = 0; // the player its music director says is heard (0: none yet); the lowest player's is the output's word
};

// This copy's records for the board (written at its next AudioBoardStep).
void AudioBoardLoops(const AudioLoopRecord *loops, int count);
void AudioBoardMusic(const AudioMusicRecord &music);
// This copy's music director's answer (AudioMember::pick), published with the records.
void AudioBoardPick(int player);

// The copies on this output as the last step read them (this copy's own included, its records as last published), in player
// order. Returns how many.
int AudioOutputMembers(const AudioMember **members);

// Voice repeat guard: whether another copy on this output started sound se_no within window_ms; AudioBoardVoiceStamp says
// this copy starts it now.
bool AudioBoardVoiceRecent(int se_no, int window_ms);
void AudioBoardVoiceStamp(int se_no);

} // namespace coop
