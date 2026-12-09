// coop-splitaudio: see coop_audioboard.hpp.
#include "coop/coop_audioboard.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "platform/audio.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_split.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_session.hpp"
#include "platform/config.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace coop {
namespace {

constexpr int kBoardSlots = 8;           // six players and room for a copy that has not let its slot go yet
// A slot not written for this long is a copy gone, where no process check can say so (not Windows). On Windows its process says it
// (coop-v04-stairsmusic, Jep's v0.4 playtest 12-08: an area card at its full length holds the game's step 6.6 s, its copy's music
// playing on; read as gone past 5 s, the pane beside it played its own music over his for the whole card).
constexpr std::uint64_t kStaleMs = 5000;
constexpr std::uint32_t kMagic = 0x41425333u; // 'ABS3': the board's layout; another layout is another name
constexpr int kVoiceStamps = 32;

// One copy's slot. Each field is its own atomic: a reader may see a slot half written, which costs at most a step of a
// sound on the wrong copy (never the game state).
struct Slot {
    std::atomic<std::uint32_t> pid;
    std::atomic<std::int32_t>  player;
    std::atomic<std::int32_t>  linked;
    std::atomic<std::int32_t>  apart;
    std::atomic<std::uint64_t> beat_ms;
    // step 2's records (AudioLoopRecord, AudioMusicRecord)
    std::atomic<std::int32_t> loop_se[kBoardLoops];
    std::atomic<std::int32_t> loop_level[kBoardLoops];
    std::atomic<std::int32_t> loop_playing[kBoardLoops];
    std::atomic<std::int32_t> bgm_no;
    std::atomic<std::int32_t> bgm_playing;
    std::atomic<std::int32_t> battle;
    std::atomic<std::int32_t> boss;
    std::atomic<std::int32_t> heard;
    std::atomic<std::int32_t> known; // 1 once this copy published its records
    std::atomic<std::int32_t> pick;  // its music director's answer (the lowest player's is the output's word)
};

// A sound a copy started (the voice repeat guard): its number, the copy's process and when.
struct VoiceStamp {
    std::atomic<std::int32_t>  se_no;
    std::atomic<std::uint32_t> pid;
    std::atomic<std::uint64_t> ms;
};

struct Board {
    std::atomic<std::uint32_t> magic;
    std::uint32_t              reserved;
    Slot                       slot[kBoardSlots];
    std::atomic<std::uint32_t> voice_next;
    VoiceStamp                 voice[kVoiceStamps];
};

bool Logging() {
    static const bool on = TestEnv("DC_COOP_AUDIO_LOG") != nullptr || TestEnvIs("DC_SPLIT_SOUND_LOG", "1");
    return on;
}

bool Mutated(const char *what) {
    COOP_TEST_MUTATED("DC_COOP_AUDIO_MUTATE", what, kMutateWhole);
}

std::uint64_t NowMs() {
#if defined(_WIN32)
    return GetTickCount64();
#else
    return SDL_GetTicks();
#endif
}

#if defined(_WIN32)
// The game this copy's process was started in: a copy started by another copy (a multi-window seat, a handed window) has the
// starter's in its environment; the first copy gives its own to the copies it starts. Read with the Win32 calls (the C
// runtime's getenv has its own copy of the environment, taken at the start).
std::string g_inherited_game;
COOP_LOCAL(g_inherited_game, "this copy's audio output board (presentation)");
struct GameTagAtStart {
    GameTagAtStart() {
        char value[128] = "";
        const DWORD n = GetEnvironmentVariableA("DC_COOP_AUDIO_GAME", value, sizeof value);
        if (n > 0 && n < sizeof value) {
            g_inherited_game = value;
        } else {
            char own[32];
            std::snprintf(own, sizeof own, "pid%lu", GetCurrentProcessId());
            SetEnvironmentVariableA("DC_COOP_AUDIO_GAME", own);
        }
    }
} g_game_tag_at_start;
#endif

// Whether another copy of this game started this one (a multi-window seat, a handed window; not a test's "auto").
bool StartedByCopy() {
#if defined(_WIN32)
    return !g_inherited_game.empty() && g_inherited_game != "auto";
#else
    return false;
#endif
}

std::string GameName() {
    if (SplitView() && SplitSessionName()[0] != '\0') {
        return std::string("split:") + SplitSessionName();
    }
#if defined(_WIN32)
    if (g_inherited_game == "auto") {
        return "port" + std::to_string(dc::platform::ConfigGet().netplay_port);
    }
    if (!g_inherited_game.empty()) {
        return g_inherited_game;
    }
    return "pid" + std::to_string(GetCurrentProcessId());
#else
    return "";
#endif
}

// ---- coop-padspeaker (coop_audioboard.hpp's AudioOutputDeviceStep) ----
char g_kept[128] = "";      // the device this copy keeps playing on ("" the system's default, followed)
COOP_LOCAL(g_kept, "this copy's audio output board (presentation)");
char g_last_default[128] = "";
COOP_LOCAL(g_last_default, "this copy's audio output board (presentation)");
char g_good[128] = "";      // the last default that was no controller's speaker
COOP_LOCAL(g_good, "this copy's audio output board (presentation)");
int  g_device_steps = 0;
COOP_LOCAL(g_device_steps, "this copy's audio output board (presentation)");
bool g_device_said = false;
COOP_LOCAL(g_device_said, "this copy's audio output board (presentation)");

bool PadSpeaker(const char *name) {
    std::string low;
    for (const char *c = name; *c != '\0'; c++) {
        low += static_cast<char>(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    }
    return low.find("controller") != std::string::npos || low.find("dualsense") != std::string::npos ||
           low.find("dualshock") != std::string::npos;
}

// The test hook's default at this step and its devices (every name given up to now); false without the hook.
bool TestDefaults(char *name, std::vector<std::string> &devices) {
    static const char *spec = TestEnv("DC_COOP_AUDIO_TEST_DEFAULTS");
    if (spec == nullptr) {
        return false;
    }
    name[0] = '\0';
    std::string list = spec;
    std::size_t at = 0;
    while (at < list.size()) {
        std::size_t       end = list.find(',', at);
        const std::string item = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? list.size() : end + 1;
        const std::size_t eq = item.find('=');
        if (eq == std::string::npos || std::atoi(item.c_str()) * 60 > g_device_steps) {
            continue;
        }
        const std::string device = item.substr(eq + 1);
        std::snprintf(name, 128, "%s", device.c_str());
        if (std::find(devices.begin(), devices.end(), device) == devices.end()) {
            devices.push_back(device);
        }
    }
    return true;
}

// Plays on name ("" the system's default); the test hook's copy opens nothing.
void UseDevice(const char *name, bool test) {
    const bool ok = test || AudioOutputUseDevice(name);
    std::snprintf(g_kept, sizeof g_kept, "%s", ok ? name : "");
    if (!ok) {
        std::fprintf(stderr, "coop-audio: output: '%s' could not be opened: the system's default instead\n", name);
    }
}

void DeviceStep() {
    std::vector<std::string> devices;
    char                     now[128] = "";
    const bool               test = TestDefaults(now, devices);
    if (!test) {
        if (!AudioOutputRunning()) {
            return;
        }
        AudioOutputDefaultName(now, sizeof now);
        char names[16][128];
        const int count = AudioOutputDeviceNames(names, 16);
        for (int i = 0; i < count; i++) {
            devices.emplace_back(names[i]);
        }
    }
    if (now[0] == '\0') {
        return;
    }
    if (!g_device_said) { // (the first default: whatever it is, the player's own choice)
        g_device_said = true;
        std::snprintf(g_last_default, sizeof g_last_default, "%s", now);
        std::snprintf(g_good, sizeof g_good, "%s", now);
        std::fprintf(stderr, "coop-audio: output: playing on the system's default '%s'\n", now);
        return;
    }
    // the device kept is gone (unplugged): the default again
    if (g_kept[0] != '\0' && std::find(devices.begin(), devices.end(), std::string(g_kept)) == devices.end()) {
        std::fprintf(stderr, "coop-audio: output: '%s' is gone: this copy plays on the system's default '%s'\n", g_kept, now);
        UseDevice("", test);
    }
    if (std::strcmp(now, g_last_default) == 0) {
        return;
    }
    std::snprintf(g_last_default, sizeof g_last_default, "%s", now);
    const bool keep = PadSpeaker(now) && g_good[0] != '\0' && !PadSpeaker(g_good) && !Mutated("follow_pad_speaker") &&
                      std::find(devices.begin(), devices.end(), std::string(g_good)) != devices.end();
    if (keep) {
        std::fprintf(stderr, "coop-audio: output: the system's default is now '%s' (a controller's own speaker): this copy keeps playing on '%s'\n",
                     now, g_good);
        if (std::strcmp(g_kept, g_good) != 0) {
            UseDevice(g_good, test);
        }
        return;
    }
    std::fprintf(stderr, "coop-audio: output: the system's default is now '%s': this copy follows it\n", now);
    if (g_kept[0] != '\0') {
        UseDevice("", test);
    }
    if (!PadSpeaker(now)) {
        std::snprintf(g_good, sizeof g_good, "%s", now);
    }
}
std::string OutputNameNow() {
    if (const char *test = TestEnv("DC_COOP_AUDIO_TEST_OUTPUT")) {
        return test;
    }
    // coop-pt3-split4music: a split screen's views are one window, so one output (the window's), whatever device each view's own
    // driver opened: view 0 with none and its panes on the default were two outputs, the panes' music elected among themselves; a
    // pane started after the default moved would be the same. DC_COOP_AUDIO_MUTATE=pane_own_device (twin): each view by its device.
    if (SplitView() && SplitSessionName()[0] != '\0' && !Mutated("pane_own_device")) {
        return std::string("split:") + SplitSessionName();
    }
    const char *driver = AudioOutputRunning() ? SDL_GetCurrentAudioDriver() : nullptr;
    if (driver != nullptr && std::strcmp(driver, "dummy") != 0 && std::strcmp(driver, "disk") != 0) {
        // (coop-padspeaker: the device it plays on, the one kept when the default went to a controller's speaker)
        const char *device = g_kept[0] != '\0' ? g_kept : SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
        return std::string("dev:") + (device != nullptr ? device : "default");
    }
    if (SplitView() && SplitSessionName()[0] != '\0') { // (the twin's: a view with no device)
        return std::string("split:") + SplitSessionName();
    }
    return "";
}

std::uint64_t Fnv(const std::string &text) {
    std::uint64_t h = 1469598103934665603ull;
    for (const unsigned char c : text) {
        h = (h ^ c) * 1099511628211ull;
    }
    return h;
}

struct State {
    std::string output;
    std::string game;
    std::string key;
    Board      *board = nullptr;
    int         mine = -1;
    std::uint64_t names_at = 0;
    std::uint64_t alive_at = 0;
    bool        alive[kBoardSlots] = {};
    std::uint32_t alive_pid[kBoardSlots] = {};
    // what the last step read: per player (1 up) on this output, and apart
    unsigned on = 0;
    unsigned apart = 0;
    unsigned logged_on = ~0u;
    bool     logged_waiting = false;
    std::string logged_key;
    // step 2: this copy's records to publish, and the members read
    AudioLoopRecord  loops[kBoardLoops];
    AudioMusicRecord music;
    AudioMember      members[kBoardSlots];
    int              member_count = 0;
    int              self = 0;
    int              pick = 0;
    bool             published = false;
    bool             ever_grouped = false;
    bool             waiting = false; // not in the game yet, a copy in the game on its output (AudioOutputStartWait)
#if defined(_WIN32)
    HANDLE mapping = nullptr;
#endif
} g;
COOP_LOCAL(g, "this copy's audio output board (presentation)");

void Close() {
    if (g.board != nullptr && g.mine >= 0) {
        g.board->slot[g.mine].pid.store(0);
    }
#if defined(_WIN32)
    if (g.board != nullptr) {
        UnmapViewOfFile(g.board);
    }
    if (g.mapping != nullptr) {
        CloseHandle(g.mapping);
    }
    g.mapping = nullptr;
#endif
    g.board = nullptr;
    g.mine = -1;
    std::memset(g.alive, 0, sizeof g.alive);
    std::memset(g.alive_pid, 0, sizeof g.alive_pid);
}

#if defined(_WIN32)
bool ProcessAlive(std::uint32_t pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (h == nullptr) {
        return false;
    }
    const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
}
#endif

void Open() {
#if defined(_WIN32)
    char name[96];
    std::snprintf(name, sizeof name, "Local\\DarkCloudCoopAudio-%08x-%016llx", kMagic, (unsigned long long) Fnv(g.key));
    g.mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Board), name);
    if (g.mapping == nullptr) {
        return;
    }
    g.board = static_cast<Board *>(MapViewOfFile(g.mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Board)));
    if (g.board == nullptr) {
        Close();
        return;
    }
    std::uint32_t none = 0;
    g.board->magic.compare_exchange_strong(none, kMagic);
    if (g.board->magic.load() != kMagic) {
        Close();
        return;
    }
    const std::uint32_t pid = GetCurrentProcessId();
    const std::uint64_t now = NowMs();
    // (a stale slot whose process still runs is a copy in a long load: not taken; DC_COOP_AUDIO_MUTATE=load_gone (twin): taken)
    const auto gone = [&](const Slot &s, std::uint32_t was) { return now - s.beat_ms.load() > kStaleMs && (Mutated("load_gone") || !ProcessAlive(was)); };
    for (int pass = 0; pass < 2 && g.mine < 0; pass++) {
        for (int i = 0; i < kBoardSlots && g.mine < 0; i++) {
            Slot         &s = g.board->slot[i];
            std::uint32_t was = s.pid.load();
            // pass 0: this process's own slot or a free one; pass 1: a stale one (a copy gone without letting it go)
            const bool take = was == pid || was == 0 || (pass == 1 && gone(s, was));
            if (take && (was == pid || s.pid.compare_exchange_strong(was, pid))) {
                s.beat_ms.store(now);
                g.mine = i;
            }
        }
    }
    if (g.mine < 0) {
        Close();
    }
#endif
}

} // namespace

void AudioOutputDeviceStep() {
    if (++g_device_steps % 60 == 1) { // (each second; the first step at once)
        DeviceStep();
    }
}

void AudioBoardStep() {
    // (the player this copy linked as, linked or apart: apart NetplayLocalPlayer says 0, and the copy still plays into the same
    // speakers as the others)
    const coop::MaybePlayer linked_as = coop::LinkedAs();
    const int               me = coop::PlayerToWire(linked_as); // (the board's number for this copy: what its slot publishes)
    const std::uint64_t now = NowMs();
    g.self = me;
    // a split screen view other than view 0 shares its window's output from its start, before its pane-mates are on the board
    g.ever_grouped = g.ever_grouped || AudioOutputShared();

    // coop-pt3-split4music: in the game (hosting, linked, apart, dropped, rejoining) or not yet (the title, joining: a pane's or a
    // window's black title before its link, its player number not settled: three panes said player 2 at once)
    const NetSession session = NetSessionNow();
    const bool       in_game = (session != NetSession::Title && session != NetSession::Joining) || Mutated("joiner_heard");
    g.waiting = false;

    if (me <= 0 && (in_game || session != NetSession::Joining)) { // single player (or no seat yet, not joining): alone
        if (g.board != nullptr) {
            Close();
        }
        g.on = 0;
        g.apart = 0;
        g.member_count = 0;
        return;
    }
    if (g.names_at == 0 || now - g.names_at >= 1000) { // the output and game, again each second (the default device may change)
        g.names_at = now;
        g.output = OutputNameNow();
        g.game = GameName();
        const std::string key = g.output.empty() ? std::string() : (Mutated("output_by_pc") ? std::string("pc") : g.output) + "|" + g.game;
        if (key != g.key) {
            Close();
            g.key = key;
            if (!g.key.empty()) {
                Open();
            }
        }
    }

    const bool linked = in_game; // (in the game; a copy gone leaves its slot or stops its beat; one joining is on the board unlisted)
    const bool apart = CoopWorldsPairApart();
    // this copy's own record first (as it publishes it)
    AudioMember others[kBoardSlots];
    int         other_count = 0;
    AudioMember self;
    self.player = me;
    self.apart = apart;
    std::copy(std::begin(g.loops), std::end(g.loops), std::begin(self.loops));
    self.music = g.music;
    self.pick = g.pick;
    self.known = true;
    unsigned   on = linked ? 1u << (me - 1) : 0u;
    unsigned   apart_bits = linked && apart ? 1u << (me - 1) : 0u;

    if (g.board != nullptr && g.mine >= 0) {
        Slot &s = g.board->slot[g.mine];
        s.player.store(me);
        s.linked.store(linked ? 1 : 0);
        s.apart.store(apart ? 1 : 0);
        for (int k = 0; k < kBoardLoops; k++) {
            s.loop_se[k].store(g.loops[k].se_no);
            s.loop_level[k].store(g.loops[k].level);
            s.loop_playing[k].store(g.loops[k].playing ? 1 : 0);
        }
        s.bgm_no.store(g.music.bgm_no);
        s.bgm_playing.store(g.music.bgm_playing ? 1 : 0);
        s.battle.store(g.music.battle);
        s.boss.store(g.music.boss ? 1 : 0);
        s.heard.store(g.music.heard ? 1 : 0);
        s.known.store(g.published ? 1 : 0);
        s.pick.store(g.pick);
        s.beat_ms.store(now);
#if defined(_WIN32)
        const std::uint32_t pid = GetCurrentProcessId();
        if (s.pid.load() != pid) { // (taken as stale by another copy after a long hold: take a slot again next second)
            g.mine = -1;
            g.key.clear();
        }
#endif
        const bool check_alive = now - g.alive_at >= 250;
        if (check_alive) {
            g.alive_at = now;
        }
        for (int i = 0; i < kBoardSlots; i++) {
            if (i == g.mine) {
                continue;
            }
            const Slot         &o = g.board->slot[i];
            const std::uint32_t pid = o.pid.load();
            const int           player = o.player.load();
            const bool stale = now - o.beat_ms.load() > kStaleMs;
            if (pid == 0 || player <= 0 || player > kMaxPlayers || (linked && player == me) || o.linked.load() == 0) {
                continue;
            }
#if defined(_WIN32)
            if (check_alive || g.alive_pid[i] != pid) {
                g.alive_pid[i] = pid;
                g.alive[i] = ProcessAlive(pid);
            }
            // coop-v04-stairsmusic: a copy whose step stands (a load under its area card) is on its output while its process runs,
            // its music playing on: the copy heard stays heard. DC_COOP_AUDIO_MUTATE=load_gone (twin): gone past kStaleMs, as before.
            if (!g.alive[i] || (stale && Mutated("load_gone"))) {
                continue;
            }
#else
            if (stale) {
                continue;
            }
#endif
            if (!linked) { // (not in the game yet: a copy in the game plays into this output, so this one waits, unlisted)
                g.waiting = true;
                continue;
            }
            on |= 1u << (player - 1);
            if (o.apart.load() != 0) {
                apart_bits |= 1u << (player - 1);
            }
            AudioMember &m = others[other_count++];
            m.player = player;
            m.apart = o.apart.load() != 0;
            m.known = o.known.load() != 0 || Mutated("board_blind");
            if (!Mutated("board_blind")) { // (DC_COOP_AUDIO_MUTATE=board_blind, step 2's twin: the others' records unread)
                for (int k = 0; k < kBoardLoops; k++) {
                    m.loops[k].se_no = o.loop_se[k].load();
                    m.loops[k].level = o.loop_level[k].load();
                    m.loops[k].playing = o.loop_playing[k].load() != 0;
                }
                m.music.bgm_no = o.bgm_no.load();
                m.music.bgm_playing = o.bgm_playing.load() != 0;
                m.music.battle = o.battle.load();
                m.music.boss = o.boss.load() != 0;
                m.music.heard = o.heard.load() != 0;
                m.pick = o.pick.load();
            }
        }
    }
    if (!linked) { // (waiting or alone: no member of the output, its own bit not on it either)
        on = 0;
        apart_bits = 0;
    }
    g.on = on;
    g.apart = apart_bits;
    // the members in player order, this copy's own among them (alone: itself)
    g.member_count = 0;
    for (const coop::PlayerNum p : coop::Players()) {
        if (!linked) {
            break;
        }
        if (linked_as == p) {
            g.members[g.member_count++] = self;
            continue;
        }
        for (int i = 0; i < other_count; i++) {
            if (coop::PlayerFromWire(others[i].player) == p) {
                g.members[g.member_count++] = others[i];
                break;
            }
        }
    }

    if (Logging() && (on != g.logged_on || g.key != g.logged_key || g.waiting != g.logged_waiting)) {
        g.logged_on = on;
        g.logged_waiting = g.waiting;
        g.logged_key = g.key;
        char players[32] = "";
        int  at = 0;
        for (const coop::PlayerNum p : coop::Players()) {
            if (on & (1u << p.slot())) {
                at += std::snprintf(players + at, sizeof players - at, "%s%d", at > 0 ? "," : "", p.n());
            }
        }
        std::fprintf(stderr, "coop-audioboard: player %d output '%s' game '%s' board %s: players on this output [%s], lowest %d%s\n", me,
                     g.output.c_str(), g.game.c_str(), g.board != nullptr ? "open" : "none", players, AudioOutputLowest(),
                     g.waiting ? " (this copy not in the game yet: it waits, unlisted)" : "");
        std::fflush(stderr);
    }
}

const char *AudioOutputName() {
    return g.output.c_str();
}

bool AudioOutputShared() {
    return (g.on & (g.on - 1)) != 0; // two or more bits
}

bool AudioOnOutput(int player) {
    return player >= 1 && player <= kMaxPlayers && (g.on & (1u << (player - 1))) != 0;
}

bool AudioOutputApart(int player) {
    return AudioOnOutput(player) && (g.apart & (1u << (player - 1))) != 0;
}

int AudioOutputLowest(bool ignore_apart) {
    const unsigned bits = ignore_apart ? g.on & ~g.apart : g.on;
    for (const coop::PlayerNum p : coop::Players()) {
        if (bits & (1u << p.slot())) {
            return coop::PlayerToWire(p); // (a board number, as its callers read the board's)
        }
    }
    return ignore_apart ? 0 : std::max(1, g.self);
}

int AudioOutputSelf() {
    return g.self;
}

bool AudioOutputStartWait() {
    // (asked live: a view's first track starts at its first load, before its first audio step)
    // (a window another copy started, a seat's or a handed one: from its first frame till its first read of the board, as its title's
    // track starts before it)
    return (SplitView() && SplitViewIndex() != 0 && !g.ever_grouped) || g.waiting ||
           (StartedByCopy() && g.names_at == 0 && !Mutated("joiner_heard"));
}

void AudioBoardLoops(const AudioLoopRecord *loops, int count) {
    for (int k = 0; k < kBoardLoops; k++) {
        g.loops[k] = k < count ? loops[k] : AudioLoopRecord{};
    }
}

void AudioBoardPick(int player) {
    g.pick = player;
}

void AudioBoardMusic(const AudioMusicRecord &music) {
    g.music = music;
    g.published = true;
}

int AudioOutputMembers(const AudioMember **members) {
    *members = g.members;
    return g.member_count;
}

bool AudioBoardVoiceRecent(int se_no, int window_ms) {
#if defined(_WIN32)
    if (g.board == nullptr || !AudioOutputShared()) {
        return false;
    }
    const std::uint32_t pid = GetCurrentProcessId();
    const std::uint64_t now = NowMs();
    for (const VoiceStamp &v : g.board->voice) {
        if (v.se_no.load() == se_no && v.pid.load() != pid && now - v.ms.load() <= static_cast<std::uint64_t>(window_ms)) {
            return true;
        }
    }
#else
    (void) se_no;
    (void) window_ms;
#endif
    return false;
}

void AudioBoardVoiceStamp(int se_no) {
#if defined(_WIN32)
    if (g.board == nullptr || !AudioOutputShared()) {
        return;
    }
    VoiceStamp &v = g.board->voice[g.board->voice_next.fetch_add(1) % kVoiceStamps];
    v.ms.store(0); // (a reader between these stores sees an old stamp, never this sound with an old time)
    v.se_no.store(se_no);
    v.pid.store(GetCurrentProcessId());
    v.ms.store(NowMs());
#else
    (void) se_no;
#endif
}

} // namespace coop
