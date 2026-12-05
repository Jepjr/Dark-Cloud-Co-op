#include "coop/game_ns.hpp"
#include "coop/coop_lobby_models.hpp"
#include "coop/coop_lobby.hpp" // coop-lobbycards3: DemoWellsDrawn (test hook)

#include <libvu0.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <array>
#include <chrono>
#include <new>
#include <random>
#include <span>
#include <vector>

#include "btitem.hpp"
#include "btmisc.hpp"
#include "character.hpp"
#include "cloth.hpp"
#include "common.h"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dun/gameloop.hpp" // UserStatus
#include "render/draw3d.hpp"
#include "frame.hpp"
#include "frameattr.hpp"
#include "framevu1.hpp"
#include "gameutil.hpp"
#include "gfx/gfx.hpp"
#include "itemdata.hpp"
#include "mglib.hpp"
#include "render/gs_state.hpp"
#include "renderinfo.hpp"
#include "savedata.hpp"
#include "rect.hpp"
#include "render/screen.hpp"
#include "snd.hpp"
#include "sound_effect.h"
#include "texture.hpp"
#include "textureanime.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_audio.hpp"  // SoundCoopLoadVoice, SoundCoopVoice
#include "coop/coop_combat.hpp" // StarterWeapon
#include "coop/netplay.hpp"     // NetplayTestWritePng (the sheet)
#include "coop/coop_faces.hpp"   // FacesDraw, FacesPrepare (coop-lobbycarousel: the lobby models blink)
#include "coop/coop_core.hpp"   // kModelQuads, kPackBytes, CurBody() (its voice set, put back at Close)
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);
extern const std::array<const char *, 6> charaNameTbl; // btitem.cpp: each member's .chr pack
extern std::array<SND_SE_INFO *, 11>     voice_info;   // repin: snd.cpp's, out of its anonymous namespace (recipe 0052)
} // namespace dc::game

namespace coop::lobbymodels {

namespace {

constexpr int kMembers = 6;

// A texture block each, body and weapon together (the weapon never changes in the lobby). Floor-only blocks of co-op's
// (0x3A the Atla's, 0x3C the stand-in's, 0x3D the item's) and three nothing loads into: the lobby is on the title, where
// none is in use, and Close empties them before the game starts.
constexpr int kBlocks[kMembers] = {0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F};
// coop-ingamelobby stage 2 (the developer, 11-20, option A): in play those are the game's (its item model cache 0x38-0x3D, co-op's Atla
// effect 0x3E): the in-game lobby's models go in blocks of their own (texture.hpp: 142-147, their hero shots' 148 and 149).
// DC_LOBBY_MUTATE=play_models_title_blocks (twin): the title's blocks in play too.
constexpr int kPlayBlocks[kMembers] = {142, 143, 144, 145, 146, 147};
constexpr int kPlayShowBlocks[2] = {148, 149};
bool          g_in_play = false;
COOP_LOCAL(g_in_play, "this copy's lobby models (presentation)");
bool          g_in_play_next = false; // (OpenInPlay's word to Open, past Open's own Close)
COOP_LOCAL(g_in_play_next, "this copy's lobby models (presentation)");
// coop-lobbystall (Jep's v0.3 playtest 11-30, report 13: "a hiccup when you select the multiplayer lobby from in the game"): where an
// open's time goes on the game thread, by numbers: the disc reads and the packs' loads (their textures made) of each member.
struct LoadClock {
    double disk = 0.0;  // LoadFile, ms
    double packs = 0.0; // LoadPackData2/3, ms
};
LoadClock g_load_clock;
COOP_LOCAL(g_load_clock, "this copy's lobby models (presentation)");
double MsSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}
int TimedLoadFile(const char *path, u_int *buffer, int *size) {
    const auto t = std::chrono::steady_clock::now();
    const int  ok = LoadFile(const_cast<char *>(path), buffer, size);
    g_load_clock.disk += MsSince(t);
    return ok;
}
// coop-lobbystall: the members still to load. In play, one a game frame (LoadNext from the lobby's step), the lobby's screen up at the
// press and each well its member's portrait till its model is in; on the title all in the open's frame, as before.
struct Queue {
    int    members[kMembers] = {};
    int    weapons[kMembers] = {};
    bool   weapon_asked[kMembers] = {};
    int    count = 0, next = 0, asked = 0, frames = 0;
    bool   at_once = false; // (the title's, and the twin's: all in one frame)
    char   list[64] = "";
    double longest = 0.0; // (the longest one frame's load, ms)
    int    free_slots = 0, free_staging = 0;
    std::chrono::steady_clock::time_point opened{};
};
Queue g_queue;
COOP_LOCAL(g_queue, "this copy's lobby models (presentation)");
int FreeSlots(); // (below, with the in-game open)
struct PackTimer {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    ~PackTimer() { g_load_clock.packs += MsSince(t); }
};

int Block(int chara) {
    return g_in_play ? kPlayBlocks[chara] : kBlocks[chara];
}

// The idle shot (Jep, 2026-10-31: not dead on but about 45 degrees round and angled up; dynamic poses, as the box art's, from
// the attack motions with non-standard camera angles): each member held on one frame of its swing, with a camera of its own.
// stage: which of its swing's motions (kSwing); at: how far into it (0 its first frame, 1 its last); azimuth: the camera round
// from the model's front (radians, + to the model's left); rise: the eye above (+) or below (-) the shot's centre, as a share
// of the distance; roll: the camera's tilt (radians).
struct HeroShot {
    int   stage;
    float at;
    float azimuth;
    float rise;
    float roll;
    int   motion = -1; // a motion of the member's own by number, in place of its swing's (-1: the swing's)
    const char *aims = nullptr; // bones turned on top of it, as DC_LOBBY_MODELS_AIM writes them (a pose no motion has)
    float       orb = 0.0f;     // a glowing ball of this radius between its two hands (r_hand, l_hand), 0 none
    const char *pack = nullptr; // the member's model and motions from another file (a story scene's copy), null its dungeon one
    int         face = -1;      // that model's face animation to show (its TEX_ANIME number: a wink), -1 none
    // The scene model itself drawn while the hero shot shows, its textures in ShowBlock (Jep, 2026-11-01: Ruby's wink, her
    // e228 model whole, its own face sheet), crossed over to the body (the dungeon model, every run and swing) with the
    // lock's camera move and back with the unlock's. Off: the scene model only lends the body its pose.
    bool        show = false;
    const char *shot_frame = nullptr; // the hero shot centred on this frame of the shown model (null: the pose's extent)
    float       shot_half = 0.0f;     // that shot's half height, x the model's height
    float       shot_up = 0.0f;       // its centre above the frame, x the height
    short       eyes_x = -1, eyes_y = -1; // the face animation held on the eye strip at this place on the sheet (a wink held)
    // The moving shot (Jep, 2026-11-02: a moving model once selected): motion plays and loops in place of the held frame,
    // after enter played once (-1 none). Story scene motions by their number (a set's: set x 100 + its key, as the
    // converter's names end: Toan's macho_sword_get_loop_103).
    bool        loop = false;
    int         enter = -1;
    // A story scene's motion-only file (Toan's: gedit/e03/chara/e232c01d.chr, configuration e232c01d.cfg), its motions
    // loaded onto the body as the scene's _LOAD_CHARA does: the same skeleton, no model of its own.
    const char *moves = nullptr;
    const char *moves_cfg = nullptr;
    // The hero shot's own lens (Jep, 2026-11-03: Toan's guard framed in Blender, close and wide): the projection's scale
    // in the title's pixels (750 its own; smaller is wider), eased back to the title's with the lock. 0: the title's.
    float       lens = 0.0f;
    // The hero shot's camera placed outright (Jep, 2026-11-03: Toan's card as his Blender view): the eye at eye_off from
    // this frame of the body (model space, y up, its face +z), looking along eye_look, no roll; eased to the usual camera
    // with the lock. Null: the camera from azimuth, rise and the shot.
    const char *eye_frame = nullptr;
    float       eye_off[3] = {};
    float       eye_look[3] = {};
    // (The body itself is always the dungeon model: every run, swing and combo plays its motions by their dungeon numbers.
    // Jep's 2026-11-04 playtest: Xiao's card body from her e04c04b scene file swung with that scene's motion 11, a purr.)
};

// The shown scene models' textures (HeroShot::show), a block each member, on the title and in play alike (texture.hpp: 166-171,
// co-op's own, nothing else loads there). coop-lobbycards2 (Jep's 12-03 card picks: Xiao's, Ruby's and Osmond's C and F cards are
// scene models shown whole): before, two blocks for the six, Xiao's (title 0x42, in play 148) and everyone else's (0x45, 149, which a
// pose model not shown also loads through and empties), so Osmond's load emptied Ruby's pictures. DC_LOBBY_MODELS_MUTATE=shared_show_blocks
// (twin): the two blocks, as before.
constexpr int kShowBlocks[kMembers] = {166, 167, 168, 169, 170, 171};
bool          SharedShowBlocks() {
    static const bool shared = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "shared_show_blocks");
    return shared;
}
int ShowBlock(int chara) {
    if (SharedShowBlocks()) {
        return g_in_play ? kPlayShowBlocks[chara == 1 ? 0 : 1] : chara == 1 ? 0x42 : 0x45;
    }
    return kShowBlocks[chara];
}
HeroShot g_hero[6] = {
    // Toan (Jep, 2026-11-03: his guard, the camera as his Blender view, "close enough for now"): the guard (motion 8, then
    // its loop 9) seen from his left at his neck's height, the dagger framing his face and his open hand in the card, a
    // wide lens (177); then (Jep, 04:20) slid so his fingers near the card's left and his hat its top, and turned 3 degrees
    // toward him. The lock's camera from the waist-up shot on his neck. (Before: 30% into the swing, 35 degrees round,
    // from below, tilted 8 degrees.)
    {0, 0.50f, 0.192f, 0.05f, 0.0f, 9, nullptr, 0.0f, nullptr, -1, false, "jnt11_1", 0.30f, -0.075f, -1, -1, true, 8, nullptr, nullptr, 177.0f,
     "jnt11_1", {2.133f, -0.236f, 12.183f}, {-0.186f, -0.03f, -0.982f}},
    // Xiao (Jep, 2026-11-03: her first human scene's jumping twirl, posed and framed in his Blender): that scene's model
    // (e04c04b) shown whole, its motion 10 held 29% in, arm and claws up at the top of the jump, seen a little from below
    // on her left, lens 114; crossed over to her dungeon body with the lock, as Ruby's. (Before: the box art's attack,
    // her shot, motion 13 at 80%.)
    {0, 0.288f, 0.61f, -0.10f, 0.0f, 10, nullptr, 0.0f, "gedit/e01/chara/e04c04b.chr", -1, true, nullptr, 0.0f, 0.0f, -1, -1, false, -1, nullptr, nullptr,
     114.0f, "jnt11_1", {-2.948f, 2.585f, 11.31f}, {0.2285f, -0.3289f, -0.9163f}},
    {0, 0.30f, 0.61f, -0.22f, -0.14f},
    // Ruby (Jep, 2026-11-01: as she joins, "Ruby has become an ally": a wave, palm out): her Queens event model
    // (gedit/e03/chara/e223c05a.chr, the join scene's), its motion 7 at 30%, 20 degrees round. (The orb reach she held before:
    // "3:ik:r_arm,r_farm,r_hand=-1.8,11.0,3.2,-6,12,-3;3:ik:l_arm,l_farm,l_hand=-1.6,8.9,3.2,4,7,-1" with orb 1.5.)
    // (2026-11-01, Jep: "ruby wink g is much better", the lobby's proof of concept): her Queens model e228c05a whole, its
    // wink loop (motion 17) halfway, the camera 135 degrees round (the motion faces away), a little below, 4 degrees of
    // roll, the shot on her neck waist up, the wink strip (128,34) held on her face animation 2.
    {0, 0.50f, 2.356f, -0.25f, 0.0698f, 17, nullptr, 0.0f, "gedit/e03/chara/e228c05a.chr", 2, true, "neck", 0.26f, -0.03f, 128, 34},
    {0, 0.30f, 0.61f, -0.22f, -0.14f}, {0, 0.30f, 0.61f, -0.22f, -0.14f},
};
COOP_LOCAL(g_hero, "this copy's lobby models (presentation)");

// coop-lobbycards2 (Jep's 12-03 picks from the card sheets, debug\scratch\lobby-anims\report.md: each card's letter there, A the card
// before): Toan A; Xiao A or E; Goro A; Ruby A, D or E; Ungaga G; Osmond A, C or F. A member with more than one has one picked at
// random each time the lobby opens, on this copy alone (its own generator: no game random, nothing sent: a card is presentation).
// Each card as the sheet's still drew it (that still's dev looks: HERO, PACK, SHOT): its story scene's model shown whole where it came
// from one, the body (its dungeon model) otherwise.
struct Card {
    char     letter;
    HeroShot shot;
    bool     scene_weapon = false; // its shown scene model holds the member's weapon (on that model's "weapon" frame), as its still drew it
};
const std::vector<Card> kCards[kMembers] = {
    {{'A', g_hero[0]}},
    {{'A', g_hero[1]},
     // E: her first human scene's jump in your face (e04c04b, motion 8 at its end), 30 degrees round, a little below
     {'E', {0, 1.0f, 0.524f, -0.2f, 0.0698f, 8, nullptr, 0.0f, "gedit/e01/chara/e04c04b.chr", -1, true, "jnt11_1", 0.32f, -0.08f}}},
    {{'A', g_hero[2]}},
    {{'A', g_hero[3]},
     // D: her thinking pose loop (e228c05a, motion 11), 30 degrees round, a little below
     {'D', {0, 0.5f, 0.524f, -0.2f, 0.0698f, 11, nullptr, 0.0f, "gedit/e03/chara/e228c05a.chr", -1, true, "neck", 0.28f, -0.04f}},
     // E: her stretch up (e223c05a, motion 4)
     {'E', {0, 0.5f, 0.524f, -0.2f, 0.0698f, 4, nullptr, 0.0f, "gedit/e03/chara/e223c05a.chr", -1, true, "neck", 0.32f, -0.08f}}},
    // Ungaga G (Jep 12-03: G, not E): his signature pose loop with his club (e323_2c10a, motion 9), the scene model shown whole, 25
    // degrees to his left, a little below, waist up
    {{'G', {0, 0.5f, -0.436f, -0.15f, 0.0698f, 9, nullptr, 0.0f, "gedit/e04/chara/e323_2c10a.chr", -1, true, "jnt3_1", 0.38f, -0.12f}}},
    {{'A', g_hero[5]},
     // (shown whole, his gun in the scene model's hand as the stills drew it; the shot's sizes as the stills', x the scene model's
     // height over his body's, which frames them (13.9 and 13.3 of 20.1: the body's propeller))
     // C: mission complete loop, gun up (e411ac18a, motion 18), 25 degrees to his right, below
     {'C', {0, 0.5f, -0.436f, -0.25f, 0.0698f, 18, nullptr, 0.0f, "gedit/s37/chara/e411ac18a.chr", -1, true, "neck2", 0.484f, 0.0f}, true},
     // F: his signature pose's entrance, the leap (e402c18a, motion 43 at 80%), 20 degrees round
     {'F', {0, 0.8f, 0.349f, -0.15f, 0.0698f, 43, nullptr, 0.0f, "gedit/s13/chara/e402c18a.chr", -1, true, "neck2", 0.410f, -0.066f}, true}},
};
COOP_CONST(kCards, "Jep's lobby card picks: fixed data");
// The dev looks' hero shots (DC_LOBBY_MODELS_HERO, _LOOP, _LENS, _EYE, _MOVES: read once, at the first open).
bool DevLooks() {
    static const bool set = TestEnv("DC_LOBBY_MODELS_HERO") != nullptr || TestEnv("DC_LOBBY_MODELS_LOOP") != nullptr || TestEnv("DC_LOBBY_MODELS_LENS") != nullptr ||
                            TestEnv("DC_LOBBY_MODELS_EYE") != nullptr || TestEnv("DC_LOBBY_MODELS_MOVES") != nullptr;
    return set;
}
bool g_scene_weapon[kMembers] = {}; // (this open's cards' Card::scene_weapon)
COOP_LOCAL(g_scene_weapon, "this copy's lobby models (presentation)");
bool g_cards_picked = false; // (once at least: a member the dev looks leave alone gets its card)
COOP_LOCAL(g_cards_picked, "this copy's lobby models (presentation)");
int g_card_opens = 0; // (opens so far: a test's cards by the open, PickCards)
COOP_LOCAL(g_card_opens, "this copy's lobby models (presentation)");
char g_card[kMembers] = {}; // (each member's card this open: its letter; 0 the fixed card, the twin's)
COOP_LOCAL(g_card, "this copy's lobby models (presentation)");

// coop-lobbycards2: each shown scene model's pictures as its load left them (slot and name), said again once every member is in:
// "lobby-models: member M shown from block B: K of its N pictures there" (a later load that emptied or took its block leaves fewer).
std::vector<std::pair<int, std::string>> g_shown_pictures[kMembers];
COOP_LOCAL(g_shown_pictures, "this copy's lobby models (presentation)");
int g_shown_block[kMembers] = {};
COOP_LOCAL(g_shown_block, "this copy's lobby models (presentation)");

void ShownPicturesTaken(int chara, int block) {
    g_shown_pictures[chara].clear();
    g_shown_block[chara] = block;
    for (int slot = 0; slot < kTextureCount; slot++) {
        if (const CTexture &texture = TexManager.textures[slot]; texture.name[0] != 0 && texture.block == block) {
            g_shown_pictures[chara].emplace_back(slot, texture.name);
        }
    }
}

// Each member's card for this open. DC_LOBBY_MODELS_PICK=<member>:<letter>[;...] (tests): that card, not a random one; member * every
// member's of that letter, else its first (the harness's default *:A: every row the same cards, the cards before but Ungaga's).
// "/" between sets: the first open's, the next one's ... (the last one's from then on).
// DC_LOBBY_MODELS_MUTATE=fixed_cards (twin): the fixed cards as before (Ungaga's and Osmond's swing frames, one card each).
void PickCards() {
    if (TestEnvIs("DC_LOBBY_MODELS_MUTATE", "fixed_cards")) {
        return;
    }
    COOP_LOCAL_FN(own) static std::minstd_rand random(std::random_device{}() ^ static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    const char *forced = TestEnv("DC_LOBBY_MODELS_PICK");
    std::string set;

    if (forced != nullptr) {
        set = forced;
        for (int open = 0; open < g_card_opens && set.find('/') != std::string::npos; open++) {
            set.erase(0, set.find('/') + 1);
        }
        set.resize(std::min(set.size(), set.find('/')));
        forced = set.c_str();
    }
    g_card_opens++;

    for (int m = 0; m < kMembers; m++) {
        const std::vector<Card> &cards = kCards[m];
        const Card              *card = &cards[std::uniform_int_distribution<size_t>(0, cards.size() - 1)(random)];

        for (const char *at = forced; at != nullptr && *at != 0;) {
            int  member = -1;
            char letter = 0;
            if (at[0] == '*' && at[1] == ':') {
                member = m;
                letter = at[2];
                card = &cards[0];
            } else if (std::sscanf(at, "%d:%c", &member, &letter) != 2) {
                member = -1;
            }
            if (member == m) {
                for (const Card &c : cards) {
                    card = c.letter == letter ? &c : card;
                }
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        g_hero[m] = card->shot;
        g_card[m] = card->letter;
        g_scene_weapon[m] = card->scene_weapon;
    }
}

// Ticks of the lock's camera move and of the unlock's ease back (Jep: about half a second).
constexpr float kEaseTicks = 30.0f;

// Each member's attack motions, as coop_combat's tap (kTapMotions): Toan, Xiao (wind-up, throw), Goro, Ruby, Ungaga,
// Osmond; -1 past the last.
constexpr int kSwing[kMembers][2] = {{0x24, -1}, {11, 13}, {0x24, -1}, {11, -1}, {0x25, -1}, {11, -1}};

// The last motion of a melee member's combo string (charakey.cpp's ToanKey: 0x24, then 0x25 to 0x28).
constexpr int kComboLast = 0x28;

// The voice cues of a swing, as coop_audio plays the partner's (kStartCue, kStrikeCue): at its start and where it strikes.
constexpr int kStartCue[kMembers] = {-1, SE_CHARA_ACTION, -1, -1, -1, -1};
constexpr int kStrikeCue[kMembers][2] = {
    {SE_CHARA_ACTION, SE_CHARA_SHOUT}, {SE_CHARA_ACTION_2, SE_CHARA_SHOUT_2}, {SE_CHARA_ACTION, SE_CHARA_SHOUT},
    {SE_CHARA_ACTION, SE_CHARA_SHOUT}, {SE_CHARA_ACTION, SE_CHARA_SHOUT},     {SE_CHARA_ACTION, SE_CHARA_SHOUT},
};

// The sword combos' own cues, each hit its own (Jep's 2026-11-04 playtest: every hit of Toan's string sounded alike), at
// the motion times retail plays them: charakey.cpp's ToanKey_Play (a swing and a shout a hit, 0x24 to 0x28) and
// UngagaKey_Play (a shout a hit, 0x25 to 0x27). The members without one strike with kStrikeCue.
struct ComboCue {
    int   chara;
    float at;
    int   se_no;
};
constexpr ComboCue kComboCues[] = {
    {0, 825.0f, SE_CHARA_ACTION},   {0, 825.0f, SE_CHARA_SHOUT},   {0, 833.0f, SE_CHARA_ACTION_2}, {0, 833.0f, SE_CHARA_SHOUT_2},
    {0, 842.0f, SE_CHARA_ACTION},   {0, 842.0f, SE_CHARA_SHOUT_2}, {0, 852.0f, SE_CHARA_ACTION},   {0, 852.0f, SE_CHARA_SHOUT},
    {0, 864.0f, SE_CHARA_ACTION_2}, {0, 864.0f, SE_CHARA_SHOUT_3}, {4, 675.0f, SE_CHARA_SHOUT},    {4, 687.0f, SE_CHARA_SHOUT_2},
    {4, 700.0f, SE_CHARA_SHOUT_2},
};

// The ground the run's footsteps sound on: the first kind (no floor under a model in the void).
constexpr int kFootKind = 0;

struct Well {
    // Kept from the first Open on (Close zeroes the model memory instead of freeing it).
    CCharacter    *body = nullptr;
    CCharacter    *weapon = nullptr;
    CTexAnimeData *tex_anime = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    // The hero shot's pose from a story scene's model (HeroShot::pack): loaded beside the body, never drawn, stepped on
    // the held frame, its bones copied onto the body's by name. Kept as the body's are.
    CCharacter    *pose = nullptr;
    u_char        *pose_model = nullptr;
    CTexAnimeData *pose_anime = nullptr; // its face animations (a wink), which write into the body's face texture
    CDataAlloc2<1> pose_arena;
    bool           posed = false;

    bool  loaded = false;
    bool  weapon_loaded = false;
    float height = 14.0f; // to the top of the head, measured on the first idle pose
    float centre[3] = {}, reach_up = 0.0f, reach_side = 0.0f; // the pose as held this tick (the hero shot frames it)
    float top = 0.0f;         // its highest frame (a hat, a propeller), which the hero shot keeps in
    float stand = 0.0f;       // its centre's height standing (the load's idle pose): what a leap is measured from
    float follow[2] = {};     // where the camera looks across the ground, eased after the pose (a lunge, a run)
    bool  followed = false;

    bool  locked = false;
    bool  silhouette = false; // a member not yet reached in the story: all black (SetSilhouette)
    float shade = 1.0f;       // its lights' brightness, 0 black .. 1 full (SetShade: an unselected card darkened)
    float azimuth = 0.0f;     // where the camera stands round the model this tick (0: in front), for the stick
    float zoom = 0.0f;     // 0 the upper-body shot, 1 the whole body, moved kEaseTicks to cover it
    float yaw = 0.0f;      // 0 faces the camera
    float ease_from = 0.0f; // the unlock's ease back: the heading it started from, and its ticks so far
    int   ease_tick = -1;
    int   zoom_ticks = -1;   // ticks since the lock or unlock, until the camera arrives (the log's ease length)
    // The camera's move as shown (coop-lobbycarousel: Smooth(zoom) before): from where it stood at the lock or unlock, at
    // the pace it moved then, to the shot (a cubic: a lock or unlock mid-move turns the camera round without a jolt; from
    // rest the same smoothstep over kEaseTicks as before). eased_from, eased_pace (a tick's change), eased_at, eased_len.
    float eased = 0.0f, eased_last = 0.0f, eased_from = 0.0f, eased_pace = 0.0f;
    int   eased_at = 0;
    float eased_len = 0.0f;
    float ease_step = 0.0f;  // the largest heading change of one tick on the way back

    float stick_x = 0.0f, stick_y = 0.0f;
    bool  attack = false, attack_was = false;
    bool  attacking = false;
    int   stage = 0, swing_motion = -1, swing_ticks = 0;
    bool  struck = false;
    float cue_time = 0.0f; // the swing's motion time its combo cues were played to (kComboCues)
    bool  queued = false; // Cross pressed during a swing: the combo's next hit follows it
    int   hits = 0;       // hits of the string so far

    int   sound_motion = -1; // the motion events last stepped from, and the time they reached
    float sound_time = 0.0f;

    int loop_phase = 0; // the moving shot's (StepLoop): 0 its enter motion, 1 its loop; back to 0 with each lock

    // coop-lobbycarousel, the lock-in (Jep 11-21: "the model shouldn't fade or clip"): one model on screen at a time, its
    // bones blended from the pose on screen at a lock or unlock into what it plays next (BlendIn). scene: the scene model
    // shown whole (HeroShot::show) is the one on screen (unlocked, the blend back done); else the body.
    std::vector<std::pair<CFrame *, std::array<float, 16>>> blend_from;
    int  blend_tick = -1;
    bool scene = false;
    bool ever_posed = false; // (stepped at least once: a lock before its first draw has no pose on screen to blend from)
    bool scene_matches = false; // coop-lobbyruby: its scene model's frames are the body's, frame for frame (SceneSkeletonMatches)
    // coop-v03pt2-lobby: each model's skinned frames as its last step left them (remake_pending), for its later draws before the
    // next step (DrawModel): the body, the scene model, the weapon.
    std::vector<std::pair<CFrame *, int>> remake[3];
    // coop-v03pt2-lobby: the body's own locals before its first hand-over from a shown scene model (kept: coop-lobbycards4), and what
    // the blend last wrote, so a frame its motion does not key eases back to its own local, not stays in the scene's.
    std::vector<std::array<float, 16>> blend_own, blend_last;
    // coop-lobbycards4's test hook (LeftForTest): the body's locals before its first lock, at the last sample, and its locked poses
    std::vector<std::pair<CFrame *, std::array<float, 16>>> left_before, left_last;
    int                                                     left_poses = 0;
    std::vector<std::vector<std::array<float, 3>>>          cloth_seen; // (ClothForTest's frames)
};

struct LobbyModels {
    Well   wells[kMembers];
    u_int *pack = nullptr; // one load's file at a time, kept with the models
    int    open = 0;
    int    voice_set = -1; // the voice set the lobby loaded into the partner's port, -1 none
} g_lobby_models;
COOP_LOCAL(g_lobby_models, "this copy's lobby models (presentation)");

void RingReset(); // (coop-lobbycarousel: the ring placed again, every slot's camera on its member at once, at the next Open)

int Chara(const Well &well) {
    return static_cast<int>(&well - g_lobby_models.wells);
}

Well *Find(int member) {
    if (member < 0 || member >= kMembers || !g_lobby_models.wells[member].loaded) {
        return nullptr;
    }
    return &g_lobby_models.wells[member];
}

int BlockTextures(int block) {
    int count = 0;

    for (const CTexture &texture : TexManager.textures) {
        count += texture.name[0] != 0 && texture.block == block ? 1 : 0;
    }
    return count;
}

void EmptyBlock(int block) {
    TexManager.DeleteTextureBlock(block);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
}

bool HasMotion(const Well &well, int motion) {
    if (motion < 0) {
        return false;
    }
    // (by the sets: a story scene's motions loaded on top number from 100)
    const MOTION_INFO *info = well.body->GetMotionInfo(motion);
    return info != nullptr && info->end > info->start && info->start >= 0;
}

void PlayMotion(Well &well, int motion, int flags) {
    well.body->motion_no = motion;
    well.body->motion_flags = flags;
    well.body->motion_speed = -1.0f;
}

// The moving shot (HeroShot::loop) on one model, the body or a scene's pose model: its enter motion played to its end
// (flag 2 holds the last frame, motion_state 3 says it got there), then the loop (flags 0). phase: 0 entering, 1 looping.
void StepLoop(CCharacter *model, const HeroShot &hero, int &phase) {
    if (phase == 0 && hero.enter >= 0 && model->GetMotionInfo(hero.enter) != nullptr) {
        if (model->motion_no != hero.enter) {
            model->motion_no = hero.enter;
            model->motion_flags = 2 | 4;
            model->motion_speed = -1.0f;
            return;
        }
        if (model->motion_state != 3) {
            return;
        }
    }
    phase = 1;
    if (model->motion_no != hero.motion && model->GetMotionInfo(hero.motion) != nullptr) {
        model->motion_no = hero.motion;
        model->motion_flags = 0;
        model->motion_speed = -1.0f;
    }
}

// The weapon item a member holds: the one asked for, the save's equipped one when its status has the member, else its
// starting weapon (StarterWeapon, the stand-in rule). how says which, for the log.
int WeaponItem(int chara, const int *asked, const char **how) {
    if (asked != nullptr && *asked > 0) {
        *how = "asked";
        return *asked;
    }

    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

    if (status != nullptr && chara < status->party_size) {
        int slot = status->equipped_weapon_slot[chara];

        if (slot >= 0 && slot < 11 && status->chara_weapons[chara][slot].item_no > 0) {
            *how = "save";
            return status->chara_weapons[chara][slot].item_no;
        }
    }

    *how = "starter";
    return StarterWeapon(chara);
}

// As coop_party's LoadWeapon: the weapon's model file into the hand's "weapon" frame, here in the body's own block.
void LoadWeapon(Well &well, int chara, const int *asked) {
    static const int first[kMembers] = {ITEM_WEAPON_DAGGER_BROKEN,    ITEM_WEAPON_WOODENSLINGSHOT_BROKEN, ITEM_WEAPON_MALLET_BROKEN,
                                        ITEM_WEAPON_GOLD_RING_BROKEN, ITEM_WEAPON_FIGHTING_STICK_BROKEN,  ITEM_WEAPON_MACHINE_GUN_BROKEN};
    const char *how = "";
    int         item = WeaponItem(chara, asked, &how);
    int         model_no = 1;

    if (item >= first[chara] && item - first[chara] < 64) {
        model_no = item - first[chara];
    }

    char name[64];
    char cfg[64];
    char path[128];
    int  size = 0;

    BtGetWeaponNamePath2(name, cfg, chara, model_no);
    std::snprintf(path, sizeof path, "commenu/weapon/%s", name);

    if (TimedLoadFile(path, g_lobby_models.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "lobby-models: member %d cannot load weapon %s\n", chara, path);
        return;
    }

    CFrame *hand = well.body->frame->SearchFrame((char *) "weapon");

    well.weapon->Initialize();
    {
        PackTimer timed;
        well.weapon->LoadPackData3(g_lobby_models.pack, cfg, &well.arena, Block(chara), &well.arena, 1, 0);
    }

    if (well.weapon->frame == nullptr || hand == nullptr) {
        std::fprintf(stderr, "lobby-models: member %d (%s) cannot hold %s\n", chara, charaNameTbl[chara], path);
        return;
    }

    well.weapon->SetPosition(0.0f, 0.0f, 0.0f);
    well.weapon->SetRotation(0.0f, 0.0f, 0.0f);
    well.weapon->frame->SetReference(hand);
    well.weapon_loaded = true;
    std::fprintf(stderr, "lobby-models: member %d weapon %s (item %d, %s)\n", chara, path, item, how);
}

float TopOf(CFrame *frame, float top) {
    for (; frame != nullptr; frame = frame->brother) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        top = std::max(top, world[3][1]);
        top = TopOf(frame->child, top);
    }
    return top;
}

void Places(CFrame *frame, std::vector<std::array<float, 3>> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        out.push_back({world[3][0], world[3][1], world[3][2]});
        Places(frame->child, out);
    }
}

// The pose's middle (the mean of its frames: a lunge carries it with the body) and how far up or down and to the side most
// of it reaches (the 85th percentile, so a lone helper frame far off does not shrink the shot).
void Measure(Well &well) {
    COOP_LOCAL_FN(cache) static std::vector<std::array<float, 3>> places;
    std::vector<float>                      ups;
    std::vector<float>                      sides;

    places.clear();
    Places(well.body->frame, places);
    if (places.empty()) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        well.centre[i] = 0.0f;
        for (const auto &place : places) {
            well.centre[i] += place[i] / (float) places.size();
        }
    }
    for (const auto &place : places) {
        ups.push_back(std::fabs(place[1] - well.centre[1]));
        sides.push_back(std::hypot(place[0] - well.centre[0], place[2] - well.centre[2]));
    }
    const size_t at = places.size() * 85 / 100;
    const size_t side_at = places.size() * 70 / 100; // (sideways a model may carry a few far helper frames: Ruby's spell points)

    std::nth_element(ups.begin(), ups.begin() + at, ups.end());
    std::nth_element(sides.begin(), sides.begin() + side_at, sides.end());
    well.reach_up = ups[at];
    well.reach_side = sides[side_at];
    well.top = -1.0e9f;
    // (only frames near the body: some models carry helper frames far off to the side, Ruby's spell points among them)
    for (const auto &place : places) {
        if (std::hypot(place[0] - well.centre[0], place[2] - well.centre[2]) <= 2.0f * well.reach_side + 1.0f) {
            well.top = std::max(well.top, place[1]);
        }
    }
}

// The frame tree with each frame's world place, once a member (DC_LOBBY_MODELS_BONES set): the names to turn.
void ListFrames(CFrame *frame, int depth, int member) {
    for (; frame != nullptr; frame = frame->brother) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        std::fprintf(stderr, "lobby-models: member %d frame %*s%s at (%.1f %.1f %.1f)\n", member, depth * 2, "", frame->name, world[3][0], world[3][1],
                     world[3][2]);
        ListFrames(frame->child, depth + 1, member);
    }
}

// DC_LOBBY_MODELS_BONES=<member>:<frame>=<x>,<y>,<z>[;<member>:<frame>=...] (dev looks: a pose the motions lack, Jep
// 2026-11-01): after the held frame, each named frame turned by those degrees about its own axes (X, then Y, then Z).
void TurnBones(Well &well) {
    static const char *spec = TestEnv("DC_LOBBY_MODELS_BONES");
    COOP_LOCAL_FN(log) static unsigned    listed = 0;
    const int          chara = Chara(well);

    if (spec == nullptr || well.locked) {
        return;
    }
    if ((listed & (1u << chara)) == 0) {
        listed |= 1u << chara;
        ListFrames(well.body->frame, 0, chara);
    }
    for (const char *at = spec; at != nullptr && *at != 0;) {
        int   member = -1;
        char  name[64] = "";
        float x = 0.0f, y = 0.0f, z = 0.0f;

        if (std::sscanf(at, "%d:%63[^=]=%f,%f,%f", &member, name, &x, &y, &z) == 5 && member == chara) {
            if (CFrame *frame = well.body->frame->SearchFrame(name)) {
                sceVu0FMATRIX turn;

                sceVu0UnitMatrix(turn);
                sceVu0RotMatrixX(turn, turn, x * 0.0174533f);
                sceVu0RotMatrixY(turn, turn, y * 0.0174533f);
                sceVu0RotMatrixZ(turn, turn, z * 0.0174533f);
                sceVu0MulMatrix(frame->local, frame->local, turn);
                frame->world_valid = false;
            }
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
}

// a * b, column-major ([column][row]) as the frames keep them.
void Mul(sceVu0FMATRIX out, const sceVu0FMATRIX a, const sceVu0FMATRIX b) {
    sceVu0FMATRIX m;

    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            m[c][r] = a[0][r] * b[c][0] + a[1][r] * b[c][1] + a[2][r] * b[c][2] + a[3][r] * b[c][3];
        }
    }
    std::memcpy(out, m, sizeof m);
}

// DC_LOBBY_MODELS_AIM=<member>:<bone>><next>=<x>,<y>,<z>[;...] (dev looks: a pose the motions lack): after the held frame,
// each bone turned so the line from it to the next joint points along (x, y, z) in the model's own space (y up, its face
// +z, its right -x), in the order given (an upper arm before its forearm). Logs how near each came.
float Smooth(float t);

void AimSpec(Well &well, const char *spec, float weight) {
    const int chara = Chara(well);

    for (const char *at = spec; at != nullptr && *at != 0;) {
        int   member = -1;
        char  bone_name[64] = "", next_name[64] = "";
        float want[3] = {};

        char  limb[3][32] = {};
        float pole[3] = {};

        // <member>:ik:<upper>,<lower>,<end>=<x>,<y>,<z>,<px>,<py>,<pz> (as MoonMod's poses reach: a hand to a place with an
        // elbow hint): the end joint taken to (x, y, z) in the model's space, the middle joint bending toward (px, py, pz),
        // the two bones aimed as the lines below do. Their lengths are kept, so the limb stays whole.
        if (std::sscanf(at, "%d:ik:%31[^,],%31[^,],%31[^=]=%f,%f,%f,%f,%f,%f", &member, limb[0], limb[1], limb[2], &want[0], &want[1], &want[2], &pole[0],
                        &pole[1], &pole[2]) == 10 &&
            member == chara) {
            CFrame *joint[3] = {well.body->frame->SearchFrame(limb[0]), well.body->frame->SearchFrame(limb[1]), well.body->frame->SearchFrame(limb[2])};

            if (joint[0] != nullptr && joint[1] != nullptr && joint[2] != nullptr) {
                sceVu0FMATRIX m[3];
                float         p[3][3];

                for (int j = 0; j < 3; j++) {
                    joint[j]->GetLWMatrix(m[j]);
                    p[j][0] = m[j][3][0];
                    p[j][1] = m[j][3][1];
                    p[j][2] = m[j][3][2];
                }
                const auto  length = [](const float *a, const float *b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
                const float upper = length(p[0], p[1]);
                const float lower = length(p[1], p[2]);
                float       to[3] = {want[0] - p[0][0], want[1] - p[0][1], want[2] - p[0][2]};
                float       reach = std::hypot(to[0], to[1], to[2]);

                for (float &v : to) {
                    v /= reach;
                }
                reach = std::clamp(reach, std::fabs(upper - lower) + 0.01f, upper + lower - 0.01f);
                const float along = (upper * upper - lower * lower + reach * reach) / (2.0f * reach);
                const float out = std::sqrt(std::max(0.0f, upper * upper - along * along));
                float       bend[3] = {pole[0] - p[0][0], pole[1] - p[0][1], pole[2] - p[0][2]};
                const float on = bend[0] * to[0] + bend[1] * to[1] + bend[2] * to[2];

                for (int i = 0; i < 3; i++) {
                    bend[i] -= on * to[i];
                }
                const float bl = std::max(1.0e-4f, std::hypot(bend[0], bend[1], bend[2]));
                float       elbow[3], end[3];

                for (int i = 0; i < 3; i++) {
                    elbow[i] = p[0][i] + to[i] * along + bend[i] / bl * out;
                    end[i] = p[0][i] + to[i] * reach;
                }
                char line[2][200];

                std::snprintf(line[0], sizeof line[0], "%d:%s>%s=%f,%f,%f", member, limb[0], limb[1], elbow[0] - p[0][0], elbow[1] - p[0][1],
                              elbow[2] - p[0][2]);
                std::snprintf(line[1], sizeof line[1], "%d:%s>%s=%f,%f,%f", member, limb[1], limb[2], end[0] - elbow[0], end[1] - elbow[1], end[2] - elbow[2]);
                for (const char *one : line) {
                    AimSpec(well, one, weight);
                }
            }
            // <member>:<chain>@<joint>: the chain's root moved onto that joint's place, turned as it was (Xiao's rig: a hand or
            // a foot is a chain of its own that only sits on its limb's end joint, so it stays behind when the limb turns).
        } else if (std::sscanf(at, "%d:%63[^@;]@%63[^;]", &member, bone_name, next_name) == 3 && member == chara) {
            CFrame *chain = well.body->frame->SearchFrame(bone_name);
            CFrame *joint = well.body->frame->SearchFrame(next_name);

            if (chain != nullptr && joint != nullptr && chain->parent != nullptr) {
                sceVu0FMATRIX world, joint_world, parent_world, parent_inverse;

                chain->GetLWMatrix(world);
                joint->GetLWMatrix(joint_world);
                for (int i = 0; i < 3; i++) {
                    world[3][i] += (joint_world[3][i] - world[3][i]) * weight;
                }
                chain->parent->GetLWMatrix(parent_world);
                sceVu0InversMatrix(parent_inverse, parent_world);
                Mul(chain->local, parent_inverse, world);
                chain->world_valid = false;
            }
        } else if (std::sscanf(at, "%d:%63[^>]>%63[^=]=%f,%f,%f", &member, bone_name, next_name, &want[0], &want[1], &want[2]) == 6 && member == chara) {
            CFrame *bone = well.body->frame->SearchFrame(bone_name);
            CFrame *next = well.body->frame->SearchFrame(next_name);

            if (bone != nullptr && next != nullptr && bone->parent != nullptr) {
                sceVu0FMATRIX world, next_world, parent_world, parent_inverse, turn, turned;

                bone->GetLWMatrix(world);
                next->GetLWMatrix(next_world);
                float have[3] = {next_world[3][0] - world[3][0], next_world[3][1] - world[3][1], next_world[3][2] - world[3][2]};
                const float hl = std::sqrt(have[0] * have[0] + have[1] * have[1] + have[2] * have[2]);
                const float wl = std::sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]);

                for (int i = 0; i < 3; i++) {
                    have[i] /= hl;
                    want[i] /= wl;
                }
                float       axis[3] = {have[1] * want[2] - have[2] * want[1], have[2] * want[0] - have[0] * want[2], have[0] * want[1] - have[1] * want[0]};
                const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
                const float angle = std::atan2(length, have[0] * want[0] + have[1] * want[1] + have[2] * want[2]) * weight;
                const float s = std::sin(angle);
                const float c = std::cos(angle);

                if (length > 1.0e-5f) {
                    for (float &v : axis) {
                        v /= length;
                    }
                    // Rodrigues: the turn taking have onto want, about the bone's own place.
                    const float t = 1.0f - c;
                    const float x = axis[0], y = axis[1], z = axis[2];
                    const float r[3][3] = {{t * x * x + c, t * x * y - s * z, t * x * z + s * y},
                                           {t * x * y + s * z, t * y * y + c, t * y * z - s * x},
                                           {t * x * z - s * y, t * y * z + s * x, t * z * z + c}};

                    sceVu0UnitMatrix(turn);
                    for (int col = 0; col < 3; col++) {
                        for (int row = 0; row < 3; row++) {
                            turn[col][row] = r[row][col];
                        }
                    }
                    sceVu0CopyMatrix(turned, world);
                    turned[3][0] = turned[3][1] = turned[3][2] = 0.0f;
                    Mul(turned, turn, turned);
                    turned[3][0] = world[3][0];
                    turned[3][1] = world[3][1];
                    turned[3][2] = world[3][2];
                    bone->parent->GetLWMatrix(parent_world);
                    sceVu0InversMatrix(parent_inverse, parent_world);
                    Mul(bone->local, parent_inverse, turned);
                    bone->world_valid = false;
                }
                bone->GetLWMatrix(world);
                next->GetLWMatrix(next_world);
                float now[3] = {next_world[3][0] - world[3][0], next_world[3][1] - world[3][1], next_world[3][2] - world[3][2]};
                const float nl = std::sqrt(now[0] * now[0] + now[1] * now[1] + now[2] * now[2]);
                const float dot = (now[0] * want[0] + now[1] * want[1] + now[2] * want[2]) / nl;

                if (COOP_LOCAL_FN(log) static int said = 0; said++ < 16) {
                    std::fprintf(stderr, "lobby-models: member %d aims %s at (%.2f %.2f %.2f): %.1f degrees off\n", chara, bone_name, want[0], want[1],
                                 want[2], std::acos(std::clamp(dot, -1.0f, 1.0f)) * 57.2958f);
                }
            }
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
}

void AimBones(Well &well) {
    static const char *asked = TestEnv("DC_LOBBY_MODELS_AIM");
    const char        *spec = asked != nullptr ? asked : g_hero[Chara(well)].aims;
    // Eased out with the lock's camera and back in with the unlock's (no snap): the turns at this share.
    const float        weight = 1.0f - well.eased;

    if (spec != nullptr && weight > 0.0f) {
        AimSpec(well, spec, weight);
    }
}

// The skinned meshes are bent in the motion's step from each frame's local matrix (MotionProc2, the proc_list2 pass): a
// frame turned after the step moves its rigid pieces at draw but leaves the skin bent as before (Jep, 2026-11-01: "a
// handless arm and a floating hand"). With turns made, that pass again, from the turned frames.
struct PoseLine;
const std::vector<PoseLine> &PoseLines(int chara);

void Reskin(Well &well) {
    static const bool bones = TestEnv("DC_LOBBY_MODELS_BONES") != nullptr;
    static const bool aims = TestEnv("DC_LOBBY_MODELS_AIM") != nullptr;

    if (!bones && !aims && g_hero[Chara(well)].aims == nullptr && !well.posed && PoseLines(Chara(well)).empty() && well.blend_tick < 0) {
        return;
    }

    int             index = -1;
    tagMOTION_TYPE *motion = well.body->motion_no >= 0 ? well.body->GetMotionParam(well.body->motion_no, &index, nullptr, nullptr, nullptr) : nullptr;

    if (motion == nullptr) {
        return;
    }
    for (Mot_List *list = motion->proc_list2; list != nullptr;) {
        list = MotionProc2(well.body->frame, motion, motion->frame_info, list);
    }
}

// a + (b - a) t, a turn kept a turn: each axis straightened after (Gram-Schmidt) and given its blended length back.
void BlendLocal(sceVu0FMATRIX out, const sceVu0FMATRIX a, const sceVu0FMATRIX b, float t) {
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            out[c][r] = a[c][r] + (b[c][r] - a[c][r]) * t;
        }
    }
    float length[3];

    for (int c = 0; c < 3; c++) {
        length[c] = std::hypot(out[c][0], out[c][1], out[c][2]);
    }
    for (int c = 0; c < 3; c++) {
        for (int k = 0; k < c; k++) {
            const float d = out[c][0] * out[k][0] + out[c][1] * out[k][1] + out[c][2] * out[k][2];

            for (int r = 0; r < 3; r++) {
                out[c][r] -= d * out[k][r];
            }
        }
        const float n = std::max(1.0e-6f, std::hypot(out[c][0], out[c][1], out[c][2]));

        for (int r = 0; r < 3; r++) {
            out[c][r] *= 1.0f / n;
        }
    }
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            out[c][r] *= length[c];
        }
    }
}

// DC_LOBBY_MODELS_POSE=<member>:<file>[;...] (dev looks, Jep 2026-11-01: a pose set by hand in Blender): each line of the
// file "<frame> m00 .. m33" is that frame's local matrix (as a glTF node's, column by column, which is the frame's own
// layout), put on the body's frame of that name over the motion's, eased out with the lock as the other turns are.
struct PoseLine {
    char          name[32];
    sceVu0FMATRIX local;
};

const std::vector<PoseLine> &PoseLines(int chara) {
    COOP_LOCAL_FN(test) static std::vector<PoseLine> lines[kMembers];
    COOP_LOCAL_FN(test) static bool                  read[kMembers] = {};
    static const char           *spec = TestEnv("DC_LOBBY_MODELS_POSE");

    if (read[chara] || spec == nullptr) {
        return lines[chara];
    }
    read[chara] = true;
    for (const char *at = spec; at != nullptr && *at != '\0';) {
        int  member = -1;
        char path[260] = {};

        if (std::sscanf(at, "%d:%259[^;]", &member, path) == 2 && member == chara) {
            if (FILE *file = std::fopen(path, "r"); file != nullptr) {
                PoseLine line{};
                float   *m = &line.local[0][0];

                while (std::fscanf(file, "%31s %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", line.name, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5],
                                   &m[6], &m[7], &m[8], &m[9], &m[10], &m[11], &m[12], &m[13], &m[14], &m[15]) == 17) {
                    lines[chara].push_back(line);
                }
                std::fclose(file);
            }
            std::fprintf(stderr, "lobby-models: member %d pose file %s: %zu frames\n", chara, path, lines[chara].size());
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
    return lines[chara];
}

void PoseFromFile(Well &well) {
    const std::vector<PoseLine> &lines = PoseLines(Chara(well));
    const float                  weight = 1.0f - well.eased;

    if (lines.empty() || weight <= 0.0f) {
        return;
    }
    int missing = 0;

    for (const PoseLine &line : lines) {
        if (CFrame *frame = well.body->frame->SearchFrame(const_cast<char *>(line.name)); frame != nullptr) {
            // The turn only: each joint's offset from its parent stays the motion's (Blender's bones sit at the bind
            // pose's offsets, a few tenths off the motion's).
            sceVu0FMATRIX turn;

            std::memcpy(turn, line.local, sizeof turn);
            std::memcpy(turn[3], frame->local[3], sizeof turn[3]);
            BlendLocal(frame->local, frame->local, turn, weight);
            frame->world_valid = false;
        } else {
            missing++;
        }
    }
    if (COOP_LOCAL_FN(log) static unsigned said = 0; missing > 0 && (said & (1u << Chara(well))) == 0) {
        said |= 1u << Chara(well);
        std::fprintf(stderr, "lobby-models: member %d pose file: %d frames not on the body\n", Chara(well), missing);
    }
}

// Each body frame below the root takes the pose model's frame of the same name, blended in at weight.
void CopyPose(CFrame *frame, CFrame *pose_root, float weight, int *copied) {
    for (; frame != nullptr; frame = frame->brother) {
        if (CFrame *from = pose_root->SearchFrame(frame->name); from != nullptr) {
            BlendLocal(frame->local, frame->local, from->local, weight);
            frame->world_valid = false;
            (*copied)++;
        }
        CopyPose(frame->child, pose_root, weight, copied);
    }
}

// Whether a frame carries a mesh of its own (a skinned body's holder, a rigid head, goggles, a glove), not a bone.
bool CarriesMesh(const CFrame *frame) {
    return static_cast<const CFrameVu1 *>(frame)->visual != nullptr;
}

// coop-lobbycards5 (the README clips, 12-03: Ungaga's head off his neck, Osmond with no face and his parts loose, for the blend of a
// lock): a card's scene model and its member's body share their bones (one bind pose, every card), not their meshes: each hangs its own
// its own way. The hand-over put the body's meshes where the scene model's of the same name stood too: a skinned mesh, which its bones
// already move, moved a second time with the model's place, the rigid ones off their bones. Class: every card shown whole, at every lock
// and unlock. A frame that carries a mesh now keeps its own place on its bone. DC_LOBBY_MODELS_MUTATE=meshes_taken (twin): as before.
bool KeepsOwnPlace(const CFrame *frame) {
    static const bool taken = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "meshes_taken");
    return !taken && CarriesMesh(frame);
}

// The body put in the shown scene model's pose exactly as it is drawn, blended in at weight: each frame below the root takes
// the scene model's frame of the same name whole (the two share their skeleton: Xiao's e04c04b and c04b frame for frame),
// and the root's own frames also the scene model's offset (it stands moved so its hip meets the body's, PoseFromScene).
void CopyScene(CFrame *frame, CFrame *pose_root, float weight, const float *offset) {
    for (; frame != nullptr; frame = frame->brother) {
        if (CFrame *from = pose_root->SearchFrame(frame->name); from != nullptr && !KeepsOwnPlace(frame)) {
            sceVu0FMATRIX want;

            std::memcpy(want, from->local, sizeof want);
            if (offset != nullptr) {
                for (int i = 0; i < 3; i++) {
                    want[3][i] += offset[i];
                }
            }
            BlendLocal(frame->local, frame->local, want, weight);
            frame->world_valid = false;
        }
        CopyScene(frame->child, pose_root, weight, nullptr);
    }
}

// The body put in the shown scene model's pose by the world: each frame below the root that the scene model also has (by name) is
// placed where that frame stands, its local taken from its own parent's world as already placed (top down), blended in at weight.
// A frame the scene model lacks keeps its local under its moved parent. For a scene model that is not the body's skeleton (Ruby's
// e228c05a: her frames' names, another tree).
void CopySceneWorld(CFrame *frame, CFrame *pose_root, float weight) {
    for (; frame != nullptr; frame = frame->brother) {
        if (CFrame *from = pose_root->SearchFrame(frame->name); from != nullptr && frame->parent != nullptr && !KeepsOwnPlace(frame)) {
            sceVu0FMATRIX want_world, parent_world, parent_inverse, want;

            from->GetLWMatrix(want_world);
            frame->parent->GetLWMatrix(parent_world);
            sceVu0InversMatrix(parent_inverse, parent_world);
            Mul(want, parent_inverse, want_world); // (world = parent's world x local)
            BlendLocal(frame->local, frame->local, want, weight);
            frame->world_valid = false;
        }
        CopySceneWorld(frame->child, pose_root, weight);
    }
}

void TakeScenePose(Well &well, float weight) {
    sceVu0FMATRIX body_root, scene_root;

    if (!well.scene_matches && !TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_skeleton_assumed")) {
        well.pose->frame->world_valid = false; // (its frames as its last step left them)
        CopySceneWorld(well.body->frame->child, well.pose->frame, weight);
        return;
    }

    well.body->frame->GetLWMatrix(body_root);
    well.pose->frame->GetLWMatrix(scene_root);
    // (the scene root's place in the body root's own space: its axes are the matrix's columns)
    const float moved[3] = {scene_root[3][0] - body_root[3][0], scene_root[3][1] - body_root[3][1], scene_root[3][2] - body_root[3][2]};
    float       offset[3];

    for (int c = 0; c < 3; c++) {
        const float length = std::max(1.0e-6f, std::hypot(body_root[c][0], body_root[c][1], body_root[c][2]));

        offset[c] = (body_root[c][0] * moved[0] + body_root[c][1] * moved[1] + body_root[c][2] * moved[2]) / (length * length);
    }
    CopyScene(well.body->frame->child, well.pose->frame, weight, offset);
}

bool LockCut() {
    // DC_LOBBY_MODELS_MUTATE=lock_cut (the lock-in's twin): as before: no bone blend, the scene model and the body crossed
    // over by their fades.
    static const bool cut = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "lock_cut");
    return cut;
}

// coop-lobbyruby (Jep's 11-23 playtest: player 2 locked Ruby and her card came apart, her arm, bracelet, chest piece, boots and a red
// cloth strewn over it and her body low at its left, and stayed so): the lock and the unlock blend the body from the pose on screen,
// and with the scene model on screen that pose is the scene model's frames put on the body by name (CopyScene). That holds only where
// the two are one skeleton (Xiao's e04c04b and c04b, frame for frame); Ruby's e228c05a and her c05a share names but not their tree,
// so her bones took matrices meant for other parents, and the parts her motion never drives (body5, cube37 ...) kept them for good.
// A member whose scene model is not its body's skeleton crosses the two over by their fades at a lock and an unlock, the lock's
// other way (as lock_cut has every member). DC_LOBBY_MODELS_MUTATE=scene_skeleton_assumed (twin): every scene model taken as the
// body's skeleton, as before.
// coop-v03pt2-lobby (Jep's v0.3 playtest 2, 11-30, report 1: Ruby "doesnt have the smooth transition that everyone else has when
// selecting her"): such a member's hand-over now puts each body frame where the scene model's frame of its name stands in the world
// (CopySceneWorld: its local from its own parent's world, whatever the scene model's tree), so it blends like everyone's; the cut is
// left only for the twins. DC_LOBBY_MODELS_MUTATE=scene_cut (twin): such a member crossed over by fades, as before.
bool SceneCut() {
    static const bool cut = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_cut");
    return cut;
}

bool LockCut(const Well &well) {
    return LockCut() || (well.posed && !well.scene_matches && SceneCut() && !TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_skeleton_assumed"));
}

// Whether every frame of the body the scene model also has (by name) hangs there under a parent of the same name: the one skeleton
// a frame-by-name copy assumes (the frames only one of them has are not copied).
int CountFrames(CFrame *frame) {
    int n = 0;

    for (; frame != nullptr; frame = frame->brother) {
        n += 1 + CountFrames(frame->child);
    }
    return n;
}

bool FramesMatch(CFrame *frame, CFrame *pose_root, const char *parent, std::string &first_off) {
    for (; frame != nullptr; frame = frame->brother) {
        CFrame *from = pose_root->SearchFrame(frame->name);

        // (a frame the scene model has not is never copied; one it has under another parent is put where it does not belong)
        if (from != nullptr && (from->parent != nullptr ? std::strcmp(from->parent->name, parent) != 0 : parent[0] != 0)) {
            first_off = frame->name;
            return false;
        }
        if (!FramesMatch(frame->child, pose_root, frame->name, first_off)) {
            return false;
        }
    }
    return true;
}

bool SceneSkeletonMatches(Well &well, int chara) {
    if (well.body == nullptr || well.body->frame == nullptr || well.pose == nullptr || well.pose->frame == nullptr) {
        return false;
    }
    std::string off;
    const int   body = CountFrames(well.body->frame->child);
    const int   scene = CountFrames(well.pose->frame->child);
    const bool  same = FramesMatch(well.body->frame->child, well.pose->frame, well.body->frame->name, off);

    std::fprintf(stderr, "lobby-models: member %d's scene model %s its body's skeleton (%d frames, the scene's %d%s%s)\n", chara,
                 same ? "is" : "is not", body, scene, off.empty() ? "" : "; first apart: ", off.c_str());
    return same;
}

// coop-lobbycloth2 (Jep 12-03: "why wouldnt ungagas card show his sash before hes locked in?"): a card's scene model shown whole has cloth
// of its own (Ungaga's sash), and only the body's was stepped: one never stepped hangs nowhere on the model. Class: every member's card
// shown whole. It is stepped as the body's is, at rest from its first frame (SettleCloth).
// DC_LOBBY_MODELS_MUTATE=scene_cloth_still (twin): never stepped, as before.
bool SceneClothStill() {
    static const bool still = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_cloth_still");
    return still;
}

// The hero shot from a story scene's model (Jep, 2026-11-01: Ruby's join wave): its held frame on the body's bones,
// faded out with the lock (the body runs its own motions) and back in with the unlock.
void PoseFromScene(Well &well) {
    const float weight = 1.0f - well.eased;

    if (!well.posed || (weight <= 0.0f && !g_hero[Chara(well)].show)) {
        return;
    }

    const HeroShot    &hero = g_hero[Chara(well)];
    CCharacter        *pose = well.pose;
    if (hero.loop) {
        StepLoop(pose, hero, well.loop_phase);
    } else {
        const MOTION_INFO &info = pose->motion_type.motion_info[std::max(0, hero.motion)];

        pose->motion_no = std::max(0, hero.motion);
        pose->motion_flags = 1;
        pose->motion_speed = -1.0f;
        pose->motion_type.state.time = (float) info.start + hero.at * (float) (info.end - 1 - info.start);
    }
    if (hero.show) {
        sceVu0FVECTOR place = {0.0f, 0.0f, 0.0f, 1.0f};

        pose->frame->SetPosition(place);
        pose->frame->SetRotation(0.0f, well.yaw, 0.0f);
        pose->SetPosition(place);
        pose->SetRotation(0.0f, well.yaw, 0.0f);
        pose->Step();
        // A scene model's motion stands it where the scene had it (Ruby's e228: her hip 45 along and 20 up): moved so its
        // hip is the body's, the two crossing over in one place.
        CFrame *their = pose->frame->SearchFrame((char *) "hip");
        CFrame *ours = well.body->frame->SearchFrame((char *) "hip");

        if (their != nullptr && ours != nullptr) {
            sceVu0FMATRIX at, want;

            their->GetLWMatrix(at);
            ours->GetLWMatrix(want);
            sceVu0FVECTOR moved = {want[3][0] - at[3][0], want[3][1] - at[3][1], want[3][2] - at[3][2], 1.0f};

            pose->frame->SetPosition(moved);
            pose->SetPosition(moved);
            pose->Step();
        }
        if (!SceneClothStill()) {
            pose->ClothStep(0);
        }
        // (the body on screen unlocked, on its way back: its target is the scene model's pose, which it then hands over to)
        if (!LockCut(well) && !well.locked && !well.scene) {
            TakeScenePose(well, 1.0f);
        }
        return; // drawn itself (Draw); the body keeps its own idle
    }
    pose->frame->SetRotation(0.0f, 0.0f, 0.0f);
    pose->Step();

    int copied = 0;

    CopyPose(well.body->frame->child, pose->frame, weight, &copied);
    if (COOP_LOCAL_FN(log) static unsigned said = 0; (said & (1u << Chara(well))) == 0) {
        said |= 1u << Chara(well);
        std::fprintf(stderr, "lobby-models: member %d takes %d bones from its scene pose (motion %d at %.2f)\n", Chara(well), copied, pose->motion_no,
                     hero.at);
    }
}

// A story scene's model carries its own copy of the weapon (Ruby's e228: frame "01_1_3" over "c05w01__m"), a frame of
// the root moved by the motion's keys, not hung from the hand: a turned arm leaves it where the motion put the hand
// (Jep's target 2: a ring floating at her shoulder). The weapon loaded on the hand's "weapon" frame draws in its place,
// so the scene's copy is shrunk to nothing.
bool IsWeaponMesh(const char *name) {
    const size_t n = name != nullptr ? std::strlen(name) : 0;

    return n >= 9 && name[0] == 'c' && name[3] == 'w' && std::strcmp(name + n - 3, "__m") == 0;
}

bool HoldsWeaponMesh(CFrame *frame) {
    for (; frame != nullptr; frame = frame->brother) {
        if (IsWeaponMesh(frame->name) || HoldsWeaponMesh(frame->child)) {
            return true;
        }
    }
    return false;
}

void HideSceneWeapon(Well &well) {
    for (CFrame *top = well.body->frame->child; top != nullptr; top = top->brother) {
        if (IsWeaponMesh(top->name) || HoldsWeaponMesh(top->child)) {
            for (int c = 0; c < 3; c++) {
                for (int r = 0; r < 3; r++) {
                    top->local[c][r] = 0.0f;
                }
            }
            top->world_valid = false;
        }
    }
}

// The lock-in's blend (coop-lobbycarousel): kBlendTicks after a lock or unlock each bone eased from where it stood on
// screen (blend_from) to this tick's pose, smoothstep. A shown scene model hands over to the body at the lock in the same
// pose (BlendStart) and takes over back from it at the blend's end, in the pose it then holds.
constexpr int kBlendTicks = 20;

void BlendIn(Well &well) {
    if (well.blend_tick < 0) {
        return;
    }
    well.blend_tick++;
    const float t = Smooth(static_cast<float>(well.blend_tick) / kBlendTicks);

    const bool own = well.blend_own.size() == well.blend_from.size() && well.blend_last.size() == well.blend_from.size();

    for (std::size_t i = 0; i < well.blend_from.size(); i++) {
        auto &[frame, from] = well.blend_from[i];
        sceVu0FMATRIX was, to;

        std::memcpy(was, from.data(), sizeof was);
        std::memcpy(to, frame->local, sizeof to);
        // (a turn or a place its motion does not key holds what the blend last wrote: that part eases to the body's own local, so
        // the other skeleton's bone lengths and turns the hand-over gave it are gone by the blend's end - DCO-364)
        if (own && std::memcmp(frame->local, well.blend_last[i].data(), sizeof(float) * 12) == 0) {
            std::memcpy(to, well.blend_own[i].data(), sizeof(float) * 12);
        }
        if (own && std::memcmp(frame->local[3], well.blend_last[i].data() + 12, sizeof(float) * 3) == 0) {
            std::memcpy(to[3], well.blend_own[i].data() + 12, sizeof(float) * 3);
        }
        BlendLocal(frame->local, was, to, t);
        frame->world_valid = false;
        if (own) {
            std::memcpy(well.blend_last[i].data(), frame->local, sizeof to);
        }
    }
    if (well.blend_tick >= kBlendTicks) {
        well.blend_tick = -1;
        if (!well.locked && g_hero[Chara(well)].show && well.posed) {
            well.scene = true; // (the body holds the scene model's pose now: the scene model again, as on the card)
        }
        std::fprintf(stderr, "lobby-models: member %d blended %s after %d ticks (%s on screen)\n", Chara(well), well.locked ? "into its locked motion" : "back to its pose",
                     kBlendTicks, well.scene ? "the scene model" : "the body");
    }
}

void CollectLocals(CFrame *frame, std::vector<std::pair<CFrame *, std::array<float, 16>>> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        std::array<float, 16> local;

        std::memcpy(local.data(), frame->local, sizeof(float) * 16);
        out.emplace_back(frame, local);
        CollectLocals(frame->child, out);
    }
}

// coop-lobbycards6 (the README clips, 12-03: as the in-game lobby opened Ungaga's sash jumped to his waist and fell back, Toan's poncho began
// over one shoulder): a load's one pose steps a cloth from the model's origin, a teleport to it, which carries it along out of its place; it
// then fell to rest on screen. Class: every member with cloth (Toan, Goro, Ungaga), at its first frame shown and where a lock hands it a
// scene's pose at once. Its cloth is put on the body there (a hand-over's stays as it hangs) and stepped till it rests, before it is drawn.
// DC_LOBBY_MODELS_MUTATE=cloth_unsettled (twin): as before.
void SettleCloth(Well &well, CCharacter *model, bool shown_first) {
    static const bool unsettled = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "cloth_unsettled");
    constexpr int     kMost = 90, kQuiet = 4;
    const std::span   cloth(model->cloth, CHARA_CLOTH_MAX);

    if (unsettled || std::ranges::all_of(cloth, [](const CCloth *piece) { return piece == nullptr; })) {
        return;
    }
    const auto  began = std::chrono::steady_clock::now();
    const float rest = 0.002f * well.height;
    int         steps = 0;

    if (shown_first) {
        model->ClothStep(-1);
    }
    for (int quiet = 0; steps < kMost && quiet < kQuiet; steps++) {
        std::vector<std::array<float, 3>> was;
        float                             moved = 0.0f;
        std::size_t                       at = 0;
        const auto                        each = [&](auto &&what) {
            for (const CCloth *piece : cloth) {
                for (int i = 0; piece != nullptr && i < piece->num_i; i++) {
                    for (int j = 0; j < piece->num_j; j++) {
                        what(piece->point[i][j]);
                    }
                }
            }
        };

        each([&](const float *p) { was.push_back({p[0], p[1], p[2]}); });
        model->ClothStep(0);
        each([&](const float *p) {
            moved = std::max(moved, std::hypot(p[0] - was[at][0], p[1] - was[at][1], p[2] - was[at][2]));
            at++;
        });
        quiet = moved < rest ? quiet + 1 : 0;
    }
    std::fprintf(stderr, "lobby-models: member %d cloth settled in %d steps, %.1f ms (%s)\n", Chara(well), steps, MsSince(began),
                 shown_first ? "before its first frame" : "in the pose handed over");
}

// Its test hook (DC_LOBBY_MODELS_CLOTH=1): over a member's first 30 frames, how far at most a point of its cloth is from where it hangs by the 90th (both from
// the point's own rest place on the body, which moves with it), and how far from that place it hangs at most. Of the model on screen.
void ClothForTest(Well &well, bool first) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_CLOTH");

    if (!on) {
        return;
    }
    auto &frames = well.cloth_seen;

    if (first) {
        frames.clear();
    }
    if (frames.size() >= 90) {
        return;
    }
    std::vector<std::array<float, 3>> &now = frames.emplace_back();

    for (CCloth *piece : std::span((well.scene ? well.pose : well.body)->cloth, CHARA_CLOTH_MAX)) {
        sceVu0FMATRIX matrix;

        if (piece == nullptr || piece->frame == nullptr) {
            continue;
        }
        piece->frame->GetLWMatrix(matrix); // (not world_home: a cloth never stepped has none)
        for (int i = 0; i < piece->num_i; i++) {
            for (int j = 0; j < piece->num_j; j++) {
                const float  *p = piece->point[i][j];
                sceVu0FVECTOR home;

                sceVu0ApplyMatrix(home, matrix, piece->home[i][j]);
                now.push_back({p[0] - home[0], p[1] - home[1], p[2] - home[2]});
            }
        }
    }
    if (frames.size() < 90 || now.empty()) {
        return;
    }
    float off = 0.0f, hung = 0.0f;
    int   worst = 0;

    for (int f = 0; f < 30; f++) {
        for (std::size_t i = 0; i < now.size(); i++) {
            hung = std::max(hung, std::hypot(frames[f][i][0], frames[f][i][1], frames[f][i][2]));
            if (const float d = std::hypot(frames[f][i][0] - now[i][0], frames[f][i][1] - now[i][1], frames[f][i][2] - now[i][2]); d > off) {
                off = d;
                worst = f;
            }
        }
    }
    std::fprintf(stderr, "lobby-models: member %d cloth off by %.3f of its height at most over its first 30 frames (frame %d), %s, hung %.3f from its place on %s\n", Chara(well),
                 off / well.height, worst + 1, well.locked ? "locked" : "unlocked", hung / well.height, well.scene ? "the scene model" : "the body");
}

// The body's own locals as it loads, before any hand-over (BlendStart): a body locked in as it loads is first handed over at its unlock.
void KeepOwnLocals(Well &well) {
    static const bool matching_left = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "matching_left");
    static const bool assumed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_skeleton_assumed");

    if (!well.scene || !well.posed || assumed || (matching_left && well.scene_matches)) {
        return;
    }
    std::vector<std::pair<CFrame *, std::array<float, 16>>> own;

    CollectLocals(well.body->frame->child, own);
    for (auto &entry : own) {
        well.blend_own.push_back(entry.second);
    }
}

// coop-lobbycards5's test hook (DC_LOBBY_MODELS_LIMBS=1): the body's meshes a hand-over moved or turned on their bones, a line each time.
void MeshesForTest(const Well &well, const std::vector<std::pair<CFrame *, std::array<float, 16>>> &before) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_LIMBS");

    if (!on) {
        return;
    }
    int         meshes = 0, off = 0;
    const char *first = "-";

    for (const auto &[frame, was] : before) {
        if (!CarriesMesh(frame)) {
            continue;
        }
        float turn = 0.0f;

        for (int k = 0; k < 12; k++) {
            turn = std::max(turn, std::fabs(frame->local[k / 4][k % 4] - was[k]));
        }
        const float place = std::hypot(frame->local[3][0] - was[12], frame->local[3][1] - was[13], frame->local[3][2] - was[14]);

        meshes++;
        if (turn > 0.1f || place > 0.02f * well.height) {
            first = off++ == 0 ? frame->name : first;
        }
    }
    std::fprintf(stderr, "lobby-models: member %d card %c handed over: %d of %d meshes off their bones (%s)\n", Chara(well),
                 g_card[Chara(well)] != 0 ? g_card[Chara(well)] : '-', off, meshes, first);
}

// A lock or unlock: the pose on screen kept as the blend's start (the scene model's turns put on the body first when it
// was the one on screen), and the body on screen from now until the blend's end.
void BlendStart(Well &well) {
    if (LockCut(well)) {
        return;
    }
    if (!well.ever_posed) {
        well.scene = well.scene && !well.locked; // (nothing on screen yet: the motion as it comes)
        return;
    }
    // coop-lobbycards4 (the README clips, 12-03: Osmond's card C locked in: his body high in the card, his bag, gloves and goggles left
    // below it): the hand-over puts every frame in the scene's pose, and the body's motion writes back only the parts it keys. On card C
    // four parts stayed, on Ruby's E one (her skin's frame); only a scene model with another tree than the body's (Ruby's A and D,
    // Ungaga's, Osmond's F) had its body's own parts given back. Class: any body handed a scene model's pose. Now each is, at every lock: its own locals kept
    // from its load (KeepOwnLocals: a later hand-over finds the scene's in them).
    // DC_LOBBY_MODELS_MUTATE=matching_left (twin): not for a scene model with the body's own tree, as before.
    well.blend_last.clear();
    if (well.scene && well.posed) {
        std::vector<std::pair<CFrame *, std::array<float, 16>>> before;

        CollectLocals(well.body->frame->child, before);
        TakeScenePose(well, 1.0f);
        MeshesForTest(well, before);
        SettleCloth(well, well.body, false);
    }
    well.scene = false;
    well.blend_from.clear();
    CollectLocals(well.body->frame->child, well.blend_from);
    if (well.locked && !well.blend_own.empty()) {
        for (auto &entry : well.blend_from) {
            well.blend_last.push_back(entry.second); // (the hand-over's pose: a frame still holding it after a step is not keyed)
        }
    }
    well.blend_tick = 0;
    std::fprintf(stderr, "lobby-models: member %d blends from the pose on screen (%zu bones, %d ticks)\n", Chara(well), well.blend_from.size(), kBlendTicks);
}

// coop-lobbyruby test hook (DC_LOBBY_MODELS_LIMBS=1): how far a member's body has come apart. A motion only turns its bones, so each
// frame stays at its own distance from its parent; a frame given a matrix meant for another parent does not. At a member's first pose
// each frame's distance from its parent is kept; every 30th pose while it is locked, the largest change of one, as a share of its
// height: "lobby-models: member N limbs off by X of its height (locked)".
void LimbDistances(CFrame *frame, std::vector<float> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        if (frame->parent != nullptr) {
            sceVu0FMATRIX mine, theirs;

            frame->GetLWMatrix(mine);
            frame->parent->GetLWMatrix(theirs);
            out.push_back(std::hypot(mine[3][0] - theirs[3][0], mine[3][1] - theirs[3][1], mine[3][2] - theirs[3][2]));
        }
        LimbDistances(frame->child, out);
    }
}

// coop-lobbycards4, the same hook: "lobby-models: member N card C locked: P parts left in the scene's pose": the turns and
// places standing still while locked that are not as they stood before its first lock (a member shown as its scene model: its body idles behind it then, as it does locked).
void LeftForTest(Well &well, int chara) {
    std::vector<std::pair<CFrame *, std::array<float, 16>>> &before = well.left_before, &last = well.left_last, now;

    CollectLocals(well.body->frame->child, now);
    if (!well.locked) {
        if (well.scene && well.left_poses == 0) {
            before = now;
        }
        last.clear();
        return;
    }
    if (++well.left_poses % 30 != 0) {
        return;
    }
    int         left = 0;
    const char *first = "-";

    for (std::size_t i = 0; i < now.size() && well.posed && g_hero[chara].show && before.size() == now.size() && last.size() == now.size(); i++) {
        const auto &a = now[i].second, &b = before[i].second, &c = last[i].second;
        float       turn = 0.0f;

        for (int k = 0; k < 12; k++) {
            turn = std::max(turn, std::fabs(a[k] - b[k]));
        }
        const float place = std::hypot(a[12] - b[12], a[13] - b[13], a[14] - b[14]) / std::max(1.0f, well.height);
        const bool  turned = turn > 0.2f && std::memcmp(a.data(), c.data(), sizeof(float) * 12) == 0;
        const bool  moved = place > 0.02f && std::memcmp(a.data() + 12, c.data() + 12, sizeof(float) * 3) == 0;

        if (turned || moved) {
            first = left == 0 ? now[i].first->name : first;
            left += (turned ? 1 : 0) + (moved ? 1 : 0);
        }
    }
    if (!last.empty()) {
        std::fprintf(stderr, "lobby-models: member %d card %c locked: %d parts left in the scene's pose (%s)\n", chara,
                     g_card[chara] != 0 ? g_card[chara] : '-', left, first);
    }
    last = std::move(now);
}

void LimbsForTest(Well &well, int chara) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_LIMBS");
    COOP_LOCAL_FN(test) static std::vector<float> rest[kMembers];
    COOP_LOCAL_FN(test) static int poses[kMembers] = {};

    if (!on || chara < 0 || chara >= kMembers || well.body == nullptr || well.body->frame == nullptr) {
        return;
    }
    LeftForTest(well, chara);
    std::vector<float> now;

    LimbDistances(well.body->frame->child, now);
    if (rest[chara].empty()) {
        rest[chara] = now;
        return;
    }
    if (!well.locked || ++poses[chara] % 30 != 0 || now.size() != rest[chara].size()) {
        return;
    }
    float off = 0.0f;

    for (std::size_t i = 0; i < now.size(); i++) {
        off = std::max(off, std::fabs(now[i] - rest[chara][i]));
    }
    std::fprintf(stderr, "lobby-models: member %d limbs off by %.3f of its height (locked)\n", chara, off / std::max(1.0f, well.height));
}

void Pose(Well &well) {
    sceVu0FVECTOR place = {0.0f, 0.0f, 0.0f, 1.0f};

    well.body->frame->SetPosition(place);
    well.body->frame->SetRotation(0.0f, well.yaw, 0.0f);
    well.body->SetPosition(place);
    well.body->SetRotation(0.0f, well.yaw, 0.0f);
    well.body->Step();
    PoseFromScene(well);
    PoseFromFile(well);
    TurnBones(well);
    AimBones(well);
    BlendIn(well);
    Reskin(well);
    if (well.weapon_loaded) {
        HideSceneWeapon(well);
    }
    well.body->ClothStep(0); // Goro's cape hangs from his body, as the partner's does

    Measure(well);
    LimbsForTest(well, Chara(well)); // coop-lobbyruby (a test hook)
    well.ever_posed = true;
}

// A story scene's file names its configuration info.cfg (Ruby's e228c05a) or after itself (Osmond's e402c18a.chr:
// e402c18a.cfg, Ungaga's e323_2c10a.cfg): the one the loaded pack holds.
const char *SceneConfig(const char *path) {
    COOP_LOCAL_FN(own) static char name[80];
    const char *base = std::strrchr(path, '/');

    base = base != nullptr ? base + 1 : path;
    std::snprintf(name, sizeof name, "%.*s.cfg", static_cast<int>(std::strcspn(base, ".")), base);
    return GetPackFile(g_lobby_models.pack, (char *) "info.cfg", nullptr) != nullptr ? "info.cfg" : name;
}

// As coop_party's Load: the member's pack into its own arena and texture block, then its weapon.
bool Load(int chara, const int *weapon_item) {
    Well &well = g_lobby_models.wells[chara];
    const auto      started = std::chrono::steady_clock::now();
    const LoadClock before = g_load_clock;

    if (well.body == nullptr) {
        well.body = new CCharacter();
        well.weapon = new CCharacter();
        well.tex_anime = new CTexAnimeData[64];
        well.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }

    int size = 0;

    // DC_LOBBY_MODELS_PACK=<member>=<file>[;...] (dev looks): that member from another file, a story scene's copy of it.
    static const char *asked = TestEnv("DC_LOBBY_MODELS_PACK");
    COOP_LOCAL_FN(own) static char        file[kMembers][128];
    // DC_LOBBY_MODELS_MUTATE=scene_body (l-lobby-models~scenebody): Xiao's body from her shown scene file, as 2026-11-03's card.
    const bool         scene_body = chara == 1 && g_hero[chara].pack != nullptr && TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_body");
    const char        *path = scene_body ? g_hero[chara].pack : charaNameTbl[chara];

    for (const char *at = asked; at != nullptr && *at != 0;) {
        int  member = -1;
        char named[128];

        // (into a scratch name first: another member's entry later in the list no longer takes this one's place)
        if (std::sscanf(at, "%d=%127[^;]", &member, named) == 2 && member == chara) {
            std::strcpy(file[chara], named);
            path = file[chara];
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
    if (TimedLoadFile(path, g_lobby_models.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "lobby-models: cannot load %s\n", path);
        return false;
    }
    std::fprintf(stderr, "lobby-models: member %d from %s\n", chara, path);

    const int block = Block(chara);

    if (int left = BlockTextures(block); left > 0) {
        std::fprintf(stderr, "lobby-models: block %#x held %d textures before member %d: emptied\n", block, left, chara);
    }
    EmptyBlock(block);

    well.arena.base = well.model;
    well.arena.buffer = well.model;
    well.arena.used = 0;
    well.arena.limit = kModelQuads;

    CCharacter *body = well.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        well.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(well.tex_anime, 64);
    // The dungeon packs name their configuration base.cfg, a story scene's copy as SceneConfig finds (gedit/<scene>/chara).
    {
        PackTimer timed;
        body->LoadPackData2(g_lobby_models.pack, (char *) (path == charaNameTbl[chara] ? "base.cfg" : SceneConfig(path)), &well.arena, block, &well.arena, 0);
    }

    if (body->frame == nullptr) {
        std::fprintf(stderr, "lobby-models: %s has no model\n", path);
        EmptyBlock(block);
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = false; // the void: no fog of the title's
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    // The motions' events are played by Sounds (footsteps on kFootKind, effects); Step's own would play them as the
    // character in control's.
    body->FootSoundEnable(1);
    body->SetFootSoundID(kFootKind);
    body->EventEnable(0);

    // The hero's story scene motions (HeroShot::moves), onto the body as the scene's _LOAD_CHARA puts them on its player:
    // the file's IMG textures into the body's block, its motions numbered on from 100 by their set.
    if (const HeroShot &hero = g_hero[chara]; hero.moves != nullptr && hero.moves_cfg != nullptr) {
        size = 0;
        if (TimedLoadFile(hero.moves, g_lobby_models.pack, &size) != 0 && size > 0 && size <= kPackBytes) {
            {
            PackTimer timed;
            body->LoadPackData2(g_lobby_models.pack, (char *) hero.moves_cfg, &well.arena, block, &well.arena, 0);
        }
        }
        const MOTION_INFO *info = hero.motion >= 0 ? body->GetMotionInfo(hero.motion) : nullptr;

        std::fprintf(stderr, "lobby-models: member %d moves from %s (%s): motion %d %s, arena %d of %d quadwords\n", chara, hero.moves,
                     hero.moves_cfg, hero.motion, info != nullptr ? "there" : "missing", well.arena.used, kModelQuads);
    }

    well = Well{well.body, well.weapon, well.tex_anime, well.model, well.arena, well.pose, well.pose_model, well.pose_anime, well.pose_arena};
    well.loaded = true;
    LoadWeapon(well, chara, weapon_item);

    // The hero shot's pose model, from its story scene's file (configuration info.cfg), motions only: its textures stay
    // out of the body's block.
    if (const char *pose_path = scene_body ? nullptr : g_hero[chara].pack; pose_path != nullptr) {
        if (well.pose == nullptr) {
            well.pose = new CCharacter();
            well.pose_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
            well.pose_anime = new CTexAnimeData[64];
        }
        well.pose_arena.base = well.pose_model;
        well.pose_arena.buffer = well.pose_model;
        well.pose_arena.used = 0;
        well.pose_arena.limit = kModelQuads;
        size = 0;
        if (TimedLoadFile(pose_path, g_lobby_models.pack, &size) != 0 && size > 0 && size <= kPackBytes) {
            // Into the body's own block: the scene model's face sheet (its eyes' and mouth's frames) joins the body's textures,
            // and its face animations write into the face texture both share by name. Its other textures go unused.
            well.pose->Initialize();
            for (int i = 0; i < 64; i++) {
                well.pose_anime[i].Initialize();
            }
            well.pose->InitializeTexAnime(well.pose_anime, 64);
            // (with no face animation wanted, through a scratch block emptied at once (the member's own show block, unused by
            // it), so the scene's own face texture never takes the body's place)
            // (shown whole: its own block, kept)
            const bool show = g_hero[chara].show;
            const int  pose_block = show ? ShowBlock(chara) : g_hero[chara].face >= 0 || TestEnv("DC_LOBBY_MODELS_FACE") != nullptr ? block : ShowBlock(SharedShowBlocks() ? -1 : chara);

            if (show) {
                EmptyBlock(ShowBlock(chara));
            }
            {
                PackTimer timed;
                well.pose->LoadPackData2(g_lobby_models.pack, (char *) SceneConfig(pose_path), &well.pose_arena, pose_block, &well.pose_arena, 0);
            }
            if (pose_block != block && !show) {
                EmptyBlock(pose_block);
            }
            if (show) {
                ShownPicturesTaken(chara, pose_block);
            }
            // DC_LOBBY_MODELS_FACE=<n> (dev looks): another of the scene model's face animations.
            if (const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[chara].face); face >= 0) {
                for (int i = 0; i < 8; i++) {
                    well.pose->TexAnimeOff(i);
                }
                well.pose->TexAnimeOn(face);
                // The wink held: the animation's first record kept on the hero's eye strip.
                if (CTexAnimeData *record = well.pose->tex_anime.first[face]; record != nullptr && g_hero[chara].eyes_x >= 0) {
                    record->duration = -1;
                    record->next = nullptr;
                    record->source_x = g_hero[chara].eyes_x;
                    record->source_y = g_hero[chara].eyes_y;
                    well.pose->tex_anime.current[face] = record;
                }
            }
            if (show && well.pose->frame != nullptr) {
                CFrameAttr shown;

                shown.fog_enable = false; // the void, as the body's
                shown.clip_enable = false;
                shown.program_option = 0;
                well.pose->frame->SetAttr(shown, 1, 4);
            }
            well.pose->EventEnable(0);
            well.pose->FootSoundEnable(0);
            well.posed = well.pose->frame != nullptr;
            well.scene = well.posed && g_hero[chara].show; // (the card shows the scene model whole)
            well.scene_matches = SceneSkeletonMatches(well, chara); // coop-lobbyruby
        }
        std::fprintf(stderr, "lobby-models: member %d posed from %s: %s\n", chara, pose_path, well.posed ? "loaded" : "not loaded");
    }

    // A body from a story scene's file with no pose model (Jep, 2026-11-01: Ruby's wink as her e228 model): its own face
    // animations, the face sheet they were made for.
    if (const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[chara].face); face >= 0 && !well.posed && path != charaNameTbl[chara]) {
        for (int i = 0; i < 8; i++) {
            body->TexAnimeOff(i);
        }
        body->TexAnimeOn(face);
        std::fprintf(stderr, "lobby-models: member %d shows its own face animation %d\n", chara, face);
        // DC_LOBBY_MODELS_FACE_HOLD=<n> (dev looks): the animation stops on its record n (a wink held, not blinked).
        // (each group's records logged: which copies which part of the face sheet where)
        const int hold = TestEnvInt("DC_LOBBY_MODELS_FACE_HOLD", -1);

        for (int group = 0; group < 24; group++) {
            int n = 0;

            for (CTexAnimeData *record = body->tex_anime.first[group]; record != nullptr && n < 32; record = record->next, n++) {
                std::fprintf(stderr, "lobby-models: face %d record %d: kind %d, %d frames, from (%d %d %dx%d) to (%d %d)\n", group, n, record->kind,
                             record->duration, record->source_x, record->source_y, record->source_width, record->source_height, record->dest_x, record->dest_y);
                if (group == face && n == hold) {
                    record->duration = -1;
                }
                if (record == body->tex_anime.last[group]) {
                    break;
                }
            }
        }
    }

    PlayMotion(well, 0, 0);
    Pose(well);
    well.stand = well.centre[1];
    KeepOwnLocals(well);
    // coop-lobbycards5 (the README clips, 12-03: for half a second as the in-game lobby opens, its locked-in cards moved their cameras out,
    // their bodies blended and their neighbours stood faintly behind): this pose, taken at the load for its measures, counted as one on
    // screen, so a member locked in as it loads went through a lock's whole move from a pose nobody saw. Class: every lock before a
    // member's first frame (the in-game lobby's seats, a joiner's seats as its lobby opens). It is on screen from its first step.
    // DC_LOBBY_MODELS_MUTATE=load_seen (twin): counted as seen, as before.
    well.ever_posed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "load_seen");
    if (float top = TopOf(body->frame, 0.0f); top > 4.0f && top < 60.0f) {
        well.height = top * 1.02f; // the highest frame of the body (a hat or a headdress counts): the crown, near enough
    }

    std::fprintf(stderr, "lobby-models: member %d (%s) loaded: block %#x, %d textures, arena %d of %d quadwords, height %.1f\n", chara,
                 path, block, BlockTextures(block), well.arena.used, kModelQuads, well.height); // (the body's own file: its runs' and swings' motions)
    std::fprintf(stderr, "lobby-models: member %d took %.1f ms (disc reads %.1f, packs %.1f)\n", chara, MsSince(started),
                 g_load_clock.disk - before.disk, g_load_clock.packs - before.packs);
    return true;
}

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float Wrap(float angle) {
    while (angle > 3.14159265f) {
        angle -= 6.2831853f;
    }
    while (angle < -3.14159265f) {
        angle += 6.2831853f;
    }
    return angle;
}

void Voice(int chara, int se_no) {
    if (se_no < 400 || se_no >= 500 || voice_info[chara] == nullptr) {
        return;
    }
    if (g_lobby_models.voice_set != chara) {
        if (g_lobby_models.voice_set >= 0) {
            SoundCoopReleaseVoice(g_lobby_models.voice_set); // coop-foldaudio: the card's last set lets go
        }
        g_lobby_models.voice_set = SoundCoopLoadVoice(chara) ? chara : -1;
        if (g_lobby_models.voice_set < 0) {
            std::fprintf(stderr, "lobby-models: member %d has no voice set to load\n", chara);
            return;
        }
    }
    const SND_SE_INFO &info = voice_info[chara][se_no - 400];
    if (info.bank >= 0) {
        SoundCoopVoice(chara, info.bank, info.prog, 64, 110);
    }
    std::fprintf(stderr, "lobby-models: member %d voice %d\n", chara, se_no);
}

// A member whose swings strike with retail's own combo cues (kComboCues). DC_LOBBY_MODELS_MUTATE=onecue
// (l-lobby-models~onecue): none, every hit kStrikeCue's one pair, as before.
bool HasComboCues(int chara) {
    static const bool one_cue = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "onecue");

    return !one_cue && std::any_of(std::begin(kComboCues), std::end(kComboCues), [chara](const ComboCue &cue) { return cue.chara == chara; });
}

// The motion's own sound events, as coop_audio's StepVoice plays the partner's: footsteps, and effects (a voice program
// from the member's own set).
void Sounds(Well &well, const float *listener, bool heard) {
    CCharacter     *body = well.body;
    int             index = -1;
    int             set_no = -1;
    tagMOTION_TYPE *motion = body->motion_no >= 0 ? body->GetMotionParam(body->motion_no, &index, nullptr, nullptr, &set_no) : nullptr;

    if (motion == nullptr) {
        well.sound_motion = -1;
        return;
    }

    const float now = motion->state.time;
    const float step = now - well.sound_time;

    if (heard && body->motion_no == well.sound_motion && step > 0.0f && step < 2.0f) { // (a member standing behind on the ring: silent)
        for (const CHARA_EVENT &event : body->event) {
            if (event.frame < 0 || event.motion_no != set_no || static_cast<float>(event.frame) < well.sound_time ||
                static_cast<float>(event.frame) >= now) {
                continue;
            }
            if (event.kind == static_cast<s32>(CharaEventKind::SoundEffect)) {
                if (event.no >= 400 && event.no < 500) {
                    Voice(Chara(well), event.no);
                } else {
                    SndSePlay(event.no, -1, 0); // present: this copy's own (the lobby's model, on the title: no world, no other player)
                }
            } else if (event.kind == static_cast<s32>(CharaEventKind::FootSound) && body->foot_sound_id >= 0) {
                SndPlayFootSound(body->foot_sound_id, event.no, const_cast<float *>(listener));
            }
        }
    }
    well.sound_motion = body->motion_no;
    well.sound_time = now;
}

void StartSwing(Well &well, int stage, int motion = -1) {
    const int chara = Chara(well);

    well.stage = stage;
    well.swing_motion = motion >= 0 ? motion : kSwing[chara][stage];
    well.swing_ticks = 0;
    well.struck = false;
    PlayMotion(well, well.swing_motion, 4);
    well.body->motion_type.state.time = (float) well.body->motion_type.motion_info[well.swing_motion].start;
    well.cue_time = well.body->motion_type.state.time - 1.0f; // (a cue on its first frame plays)
}

void StepSwing(Well &well) {
    const int          chara = Chara(well);
    const MOTION_INFO &info = well.body->motion_type.motion_info[well.swing_motion];
    const float        time = well.body->motion_type.state.time;
    const int          next = well.stage + 1;
    const bool         last = next >= 2 || !HasMotion(well, kSwing[chara][next]);

    well.swing_ticks++;
    // Retail's own cues of this hit, as its motion passes their times (Toan's string: each hit its own swing and shout).
    if (HasComboCues(chara)) {
        for (const ComboCue &cue : kComboCues) {
            if (cue.chara == chara && cue.at >= (float) info.start && cue.at < (float) info.end && well.cue_time < cue.at && cue.at <= time) {
                Voice(chara, cue.se_no);
            }
        }
        well.cue_time = time;
    } else if (last && !well.struck && (time >= info.start + 0.4f * (float) (info.end - info.start) || well.swing_ticks >= 45)) {
        well.struck = true;
        for (int cue : kStrikeCue[chara]) {
            Voice(chara, cue);
        }
    }

    if (time >= info.end - 1.0f || well.swing_ticks >= 90) {
        if (!last) {
            StartSwing(well, next, kSwing[chara][next]);
            return;
        }
        // The string (Jep, 2026-10-31: the whole combo, not its first hit): a press during a swing queues the next, as
        // retail's ToanKey_On queues it in the swing's combo window. Melee members go on through their combo motions
        // (charakey.cpp: 0x24 to 0x28, one after another); a ranged member shoots again.
        if (well.queued) {
            const bool ranged = chara == 1 || chara == 3 || chara == 5;
            const int  following = well.swing_motion + 1;

            well.queued = false;
            if (ranged) {
                well.hits++;
                StartSwing(well, 0);
                std::fprintf(stderr, "lobby-models: member %d shoots again (hit %d)\n", chara, well.hits + 1);
                return;
            }
            if (following <= kComboLast && HasMotion(well, following)) {
                well.hits++;
                StartSwing(well, 0, following);
                std::fprintf(stderr, "lobby-models: member %d combo hit %d (motion %d)\n", chara, well.hits + 1, following);
                return;
            }
        }
        well.attacking = false;
        well.queued = false;
        PlayMotion(well, 0, 0);
    }
}

void Step(Well &well, const float *listener, bool heard) {
    const int chara = Chara(well);

    // DC_LOBBY_MODELS_MUTATE=snap (the test's twin): the camera and the heading jump, as with no ease.
    static const bool snap = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "snap");
    const float       to = well.locked ? 1.0f : 0.0f;

    well.zoom = snap ? to : std::clamp(well.zoom + (well.locked ? 1.0f : -1.0f) / kEaseTicks, 0.0f, 1.0f);
    // (DC_LOBBY_MODELS_MUTATE=lock_cut, the twin: as before)
    well.eased_last = well.eased;
    if (snap || LockCut(well) || well.eased_len <= 0.0f) {
        well.eased = Smooth(well.zoom);
    } else if (well.eased != to) {
        const float u = std::min(1.0f, static_cast<float>(++well.eased_at) / well.eased_len);
        const float h00 = 2.0f * u * u * u - 3.0f * u * u + 1.0f, h10 = u * u * u - 2.0f * u * u + u, h01 = 3.0f * u * u - 2.0f * u * u * u;

        well.eased = u >= 1.0f ? to : std::clamp(h00 * well.eased_from + h10 * well.eased_len * well.eased_pace + h01 * to, 0.0f, 1.0f);
    }
    if (well.zoom_ticks >= 0 && ++well.zoom_ticks > 0 && well.zoom == to) {
        std::fprintf(stderr, "lobby-models: member %d camera %s after %d ticks\n", chara, well.locked ? "out on the whole body" : "back on the upper body",
                     well.zoom_ticks);
        well.zoom_ticks = -1;
    }

    const bool pressed = well.locked && well.attack && !well.attack_was;

    well.attack_was = well.attack;
    if (well.locked) {
        well.loop_phase = 0; // the moving shot enters again at the unlock
    }

    if (!well.locked) {
        // Back to idle facing the camera: the heading eased from where the unlock found it, the motion blended to idle.
        if (well.ease_tick >= 0) {
            const float was = well.yaw;

            well.ease_tick = snap ? (int) kEaseTicks : well.ease_tick + 1;
            well.yaw = Wrap(well.ease_from + Wrap(0.0f - well.ease_from) * Smooth(well.ease_tick / kEaseTicks));
            well.ease_step = std::max(well.ease_step, std::fabs(Wrap(well.yaw - was)));
            if (well.ease_tick >= (int) kEaseTicks) {
                std::fprintf(stderr, "lobby-models: member %d facing the camera again after %d ticks, from heading %.2f, largest step %.3f\n", chara,
                             well.ease_tick, well.ease_from, well.ease_step);
                well.ease_tick = -1;
                well.yaw = 0.0f;
            }
        }
        // The hero pose: one frame of the swing, held (flag 1), blended into from whatever played before.
        const HeroShot &hero = g_hero[chara];
        const int       asked = hero.motion >= 0 ? hero.motion : kSwing[chara][hero.stage];
        // (posed from a scene's model: the body stands idle and the pose model holds the frame, PoseFromScene)
        const int       motion = !well.posed && HasMotion(well, asked) ? asked : 0;

        if (hero.loop && motion != 0) {
            StepLoop(well.body, hero, well.loop_phase);
        } else if (motion == 0) {
            if (well.body->motion_no != 0) {
                PlayMotion(well, 0, 0);
            }
        } else {
            // (by its set: a story scene's motion keeps its time in its own set's state)
            int             index = 0;
            tagMOTION_TYPE *set = well.body->GetMotionParam(motion, &index, nullptr, nullptr, nullptr);
            const MOTION_INFO &info = set->motion_info[index];

            if (well.body->motion_no != motion) {
                PlayMotion(well, motion, 1);
            }
            well.body->motion_flags = 1;
            set->state.time = (float) info.start + hero.at * (float) (info.end - 1 - info.start);
        }
    } else if (well.attacking) {
        // DC_LOBBY_MODELS_MUTATE=nocombo (the combo twin): a press during a swing is dropped, as before.
        if (pressed && !TestEnvIs("DC_LOBBY_MODELS_MUTATE", "nocombo")) {
            well.queued = true;
        }
        StepSwing(well);
    } else if (pressed) {
        well.attacking = true;
        well.struck = false;
        well.queued = false;
        well.hits = 0;
        if (kStartCue[chara] >= 0) {
            Voice(chara, kStartCue[chara]);
        }
        if (HasMotion(well, kSwing[chara][0])) {
            StartSwing(well, 0);
        } else {
            well.stage = 0;
            well.swing_motion = 1;
            well.swing_ticks = 0;
            PlayMotion(well, 1, 4);
        }
        const MOTION_INFO &swung = well.body->motion_type.motion_info[well.swing_motion];

        std::fprintf(stderr, "lobby-models: member %d swings (motion %d, frames %d to %d)\n", chara, well.swing_motion, (int) swung.start, (int) swung.end);
    } else {
        // The run in place: the stick's heading on screen (the camera looks down -z from +z, its right is +x), the
        // motion the stick's push gives (keyCtrl, as the partner's Walk).
        const float x = well.stick_x;
        const float y = well.stick_y;

        if (x * x + y * y > 0.04f) {
            const float to = std::atan2(x, y) + well.azimuth; // up (y < 0) runs away from the camera, whichever way it stands
            well.yaw = Wrap(well.yaw + Wrap(to - well.yaw) * 0.3f);
        }
        well.body->motion_type.motion_info->speed = 0.05f;
        if (int motion = keyCtrl(x, y, well.body->motion_type.motion_info); motion != well.body->motion_no) {
            PlayMotion(well, motion, 0);
        }
    }

    const bool first = !well.ever_posed;

    Pose(well);
    if (first) {
        SettleCloth(well, well.body, true);
        if (well.posed && g_hero[chara].show && !SceneClothStill()) {
            SettleCloth(well, well.pose, true);
        }
    }
    ClothForTest(well, first);
    Sounds(well, listener, heard);
}

float Det3(const sceVu0FMATRIX m) {
    return m[0][0] * (m[1][1] * m[2][2] - m[2][1] * m[1][2]) - m[1][0] * (m[0][1] * m[2][2] - m[2][1] * m[0][2]) +
           m[2][0] * (m[0][1] * m[1][2] - m[1][1] * m[0][2]);
}

// World to eye, the game's way round (eye x right, y down the screen, z into it; column-major [column][row]), from eye
// looking at target. side: the handedness of the view the title draws from, so faces cull as they do there.
void LookAt(sceVu0FMATRIX view, const float *eye, const float *target, float side, float roll) {
    float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    float length = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);

    for (float &v : f) {
        v /= length;
    }

    // Down the screen: world down, less its part along f.
    float d[3] = {0.0f, -1.0f, 0.0f};
    float along = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];

    for (int i = 0; i < 3; i++) {
        d[i] -= along * f[i];
    }
    length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (float &v : d) {
        v /= length;
    }

    float       r[3] = {side * (d[1] * f[2] - d[2] * f[1]), side * (d[2] * f[0] - d[0] * f[2]), side * (d[0] * f[1] - d[1] * f[0])};
    const float c = std::cos(roll);
    const float n = std::sin(roll);

    // The tilt: right and down turned about the line of sight.
    for (int i = 0; i < 3; i++) {
        const float right = r[i];
        const float down = d[i];

        r[i] = c * right + n * down;
        d[i] = c * down - n * right;
    }
    const float *axes[3] = {r, d, f};

    std::memset(view, 0, sizeof(sceVu0FMATRIX));
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            view[col][row] = axes[row][col];
        }
        view[3][row] = -(axes[row][0] * eye[0] + axes[row][1] * eye[1] + axes[row][2] * eye[2]);
    }
    view[3][3] = 1.0f;
}

} // namespace

namespace {

// The hero shot's orb (Ruby's box art): the title's own soft particle ("p01"), added onto the frame between the hands, a
// little brighter in its middle, faded with the lock as the pose is.
void DrawOrb(const Well &well, const HeroShot &hero, const sceVu0FMATRIX view, const float *eye, const gfx::LogicalRect &rect, float scale, int alpha) {
    static const char *texture_name = TestEnvOr("DC_LOBBY_MODELS_ORB_TEXTURE", "p01");
    const float        weight = 1.0f - well.eased;
    CFrame            *right = hero.orb > 0.0f ? well.body->frame->SearchFrame((char *) "r_hand") : nullptr;
    CFrame            *left = hero.orb > 0.0f ? well.body->frame->SearchFrame((char *) "l_hand") : nullptr;
    CTexture          *texture = TexManager.GetTexture((char *) texture_name, -1);

    if (right == nullptr || left == nullptr || texture == nullptr || weight <= 0.0f) {
        return;
    }

    sceVu0FMATRIX a, b;

    right->GetLWMatrix(a);
    left->GetLWMatrix(b);
    // (the hand frames sit at the wrists: the ball is a little on toward the fingers, ahead of her)
    const float at[3] = {0.5f * (a[3][0] + b[3][0]), 0.5f * (a[3][1] + b[3][1]), 0.5f * (a[3][2] + b[3][2]) + 0.4f};
    float       seen[3];

    for (int r = 0; r < 3; r++) {
        seen[r] = view[0][r] * at[0] + view[1][r] * at[1] + view[2][r] * at[2] + view[3][r];
    }
    if (seen[2] <= 1.0f) {
        return;
    }
    (void) eye;
    const float x = rect.x + rect.w * 0.5f + scale * seen[0] / seen[2];
    const float y = rect.y + rect.h * 0.5f + scale * seen[1] / seen[2];
    const float r = scale * hero.orb / seen[2];
    sceGsAlpha  add = {};

    add.A = 0; // source colour
    add.B = 2; // less nothing
    add.C = 0; // by the source's alpha
    add.D = 1; // onto what is there
    MGSetGsALPHA(&add);
    const CRect_i_ texel(0, 0, texture->width, texture->height);
    const int      a8 = (int) (std::clamp(alpha, 0, 0x80) * weight);

    for (int ring = 0; ring < 2; ring++) {
        const float k = ring == 0 ? 1.6f : 0.8f;

        set2DSprite(Vif1Packet, texture, CRect_i_((int) (x - r * k), (int) (y - r * k), (int) (2.0f * r * k), (int) (2.0f * r * k)), texel, 255, 248, 236,
                    (unsigned char) a8);
    }
}

} // namespace

namespace {
// Open's first part: the old models closed, the dev looks read, the members queued (LoadNext loads them, one a call).
void OpenBegin(const int members[], int count, const int weapon_items[]) {
    const auto opened = std::chrono::steady_clock::now();
    Close();
    coop::FacesPrepare(); // (the face sheets read with the models' loads, once: a draw never waits on the disc)
    g_in_play = g_in_play_next; // (in play: the blocks of its own; the title's lobby: the title's)
    g_in_play_next = false;
    // coop-lobbycards2: each member's card, picked anew each open (none once the dev looks set theirs: those stay as they set them).
    if (!g_cards_picked || !DevLooks()) {
        g_cards_picked = true;
        PickCards();
    }

    // DC_LOBBY_MODELS_HERO=<member>:<stage>,<at>,<azimuth deg>,<rise>,<roll deg>[;...] (dev looks): another hero shot.
    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        for (const char *at = TestEnv("DC_LOBBY_MODELS_HERO"); at != nullptr && *at != 0;) {
            int   member = -1, stage = 0;
            float frac = 0.0f, azimuth = 0.0f, rise = 0.0f, roll = 0.0f;

            int motion = -1; // (an optional seventh: a motion by number)

            if (std::sscanf(at, "%d:%d,%f,%f,%f,%f,%d", &member, &stage, &frac, &azimuth, &rise, &roll, &motion) >= 6 && member >= 0 && member < kMembers) {
                g_hero[member] = {stage, frac, azimuth * 0.0174533f, rise, roll * 0.0174533f, motion};
                std::fprintf(stderr, "lobby-models: member %d hero shot: stage %d at %.2f, camera %.0f round, rise %.2f, roll %.0f\n", member, stage, frac,
                             azimuth, rise, roll);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_LOOP=<member>:<enter>,<loop>[;...] (dev looks): the moving shot, loop after enter (-1 none).
        for (const char *at = TestEnv("DC_LOBBY_MODELS_LOOP"); at != nullptr && *at != 0;) {
            int member = -1, enter = -1, loop = -1;

            if (std::sscanf(at, "%d:%d,%d", &member, &enter, &loop) == 3 && member >= 0 && member < kMembers && loop >= 0) {
                g_hero[member].loop = true;
                g_hero[member].enter = enter;
                g_hero[member].motion = loop;
                std::fprintf(stderr, "lobby-models: member %d moving shot: motion %d after %d\n", member, loop, enter);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_LENS=<member>:<scale>[;...] (dev looks): the hero shot's own lens (HeroShot::lens).
        for (const char *at = TestEnv("DC_LOBBY_MODELS_LENS"); at != nullptr && *at != 0;) {
            int   member = -1;
            float lens = 0.0f;

            if (std::sscanf(at, "%d:%f", &member, &lens) == 2 && member >= 0 && member < kMembers) {
                g_hero[member].lens = lens;
                std::fprintf(stderr, "lobby-models: member %d lens %.0f\n", member, lens);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_EYE=<member>:<frame>,<dx>,<dy>,<dz>,<lx>,<ly>,<lz>[;...] (dev looks): the camera placed outright
        // (HeroShot::eye_frame, eye_off, eye_look).
        COOP_LOCAL_FN(test) static char eye_frames[kMembers][32];

        for (const char *at = TestEnv("DC_LOBBY_MODELS_EYE"); at != nullptr && *at != 0;) {
            int   member = -1;
            char  frame[32];
            float v[6];

            if (std::sscanf(at, "%d:%31[^,],%f,%f,%f,%f,%f,%f", &member, frame, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 8 && member >= 0 &&
                member < kMembers) {
                std::strcpy(eye_frames[member], frame);
                g_hero[member].eye_frame = eye_frames[member];
                std::copy(v, v + 3, g_hero[member].eye_off);
                std::copy(v + 3, v + 6, g_hero[member].eye_look);
                std::fprintf(stderr, "lobby-models: member %d eye at %s + (%.2f %.2f %.2f) looking (%.3f %.3f %.3f)\n", member, frame, v[0], v[1], v[2], v[3],
                             v[4], v[5]);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_MOVES=<member>=<file>,<configuration>[;...] (dev looks): a story scene's motions on the body.
        COOP_LOCAL_FN(test) static char moves[kMembers][128], moves_cfg[kMembers][64];

        for (const char *at = TestEnv("DC_LOBBY_MODELS_MOVES"); at != nullptr && *at != 0;) {
            int  member = -1;
            char file[128], cfg[64];

            if (std::sscanf(at, "%d=%127[^,;],%63[^;]", &member, file, cfg) == 3 && member >= 0 && member < kMembers) {
                std::strcpy(moves[member], file);
                std::strcpy(moves_cfg[member], cfg);
                g_hero[member].moves = moves[member];
                g_hero[member].moves_cfg = moves_cfg[member];
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
    }
    // (the cards as they open: the coop-lobbycards2 test reads each member's against Jep's picks)
    for (int m = 0; m < kMembers; m++) {
        const HeroShot &hero = g_hero[m];
        std::fprintf(stderr, "lobby-models: member %d card %c: motion %d at %.2f from %s (%s), show block %d\n", m, g_card[m] != 0 ? g_card[m] : '-', hero.motion,
                     hero.at, hero.pack != nullptr ? hero.pack : "its body", hero.show ? "shown whole" : "the body", ShowBlock(m));
    }

    if (g_lobby_models.pack == nullptr) {
        g_lobby_models.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
    }

    g_load_clock = LoadClock{};
    g_queue = Queue{};
    g_queue.opened = opened;
    g_queue.asked = count;
    for (int i = 0; i < count && i < kMembers; i++) {
        g_queue.members[g_queue.count] = members[i];
        g_queue.weapons[g_queue.count] = weapon_items != nullptr ? weapon_items[i] : -1;
        g_queue.weapon_asked[g_queue.count] = weapon_items != nullptr;
        g_queue.count++;
    }
}

void ShownPicturesSaid() {
    for (int m = 0; m < kMembers; m++) {
        const Well &well = g_lobby_models.wells[m];
        if (!well.loaded || !g_hero[m].show || !well.posed) {
            continue;
        }
        int there = 0;
        for (const auto &[slot, name] : g_shown_pictures[m]) {
            const CTexture &texture = TexManager.textures[slot];
            there += texture.block == g_shown_block[m] && name == texture.name ? 1 : 0;
        }
        std::fprintf(stderr, "lobby-models: member %d shown from block %d: %d of its %zu pictures there\n", m, g_shown_block[m], there, g_shown_pictures[m].size());
    }
}

// The queue's last load done: the textures counted and the open said (in play, the room it took).
void OpenSaid() {
    int used = 0;

    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 ? 1 : 0;
        // (dev looks: the textures there are to draw with, by name and block)
        if (static const bool list_textures = TestEnvOn("DC_LOBBY_MODELS_TEXTURES"); list_textures && texture.name[0] != 0) {
            std::fprintf(stderr, "lobby-models: texture %s block %d\n", texture.name, texture.block);
        }
    }
    std::fprintf(stderr, "lobby-models: open %d of %d members (%s), texture slots %d of %d, staging %d of %d quadwords\n", g_lobby_models.open,
                 g_queue.asked, g_queue.list, used, kTextureCount, TexManager.buffer_used, TexManager.buffer_size);
    std::fprintf(stderr, "lobby-models: open took %.1f ms over %d frames (disc reads %.1f, packs %.1f; the longest frame's load %.1f)\n", MsSince(g_queue.opened),
                 g_queue.at_once ? 1 : g_queue.frames, g_load_clock.disk, g_load_clock.packs, g_queue.longest);
    ShownPicturesSaid(); // coop-lobbycards2
    if (g_in_play) {
        std::fprintf(stderr, "lobby-models: in play: %d models in blocks %s; texture slots free %d -> %d, staging free %d -> %d quadwords\n",
                     g_lobby_models.open, "142-147+166-171", g_queue.free_slots, FreeSlots(), g_queue.free_staging, TexManager.buffer_size - TexManager.buffer_used);
    }
}
} // namespace

int LoadNext() {
    if (g_queue.next >= g_queue.count) {
        return -1;
    }
    const auto t = std::chrono::steady_clock::now();
    const int  i = g_queue.next++;
    const int  chara = g_queue.members[i];
    int        shown = -1;

    if (chara < 0 || chara >= kMembers || g_lobby_models.wells[chara].loaded) {
        std::fprintf(stderr, "lobby-models: member %d left out (out of range or twice)\n", chara);
    } else if (Load(chara, g_queue.weapon_asked[i] ? &g_queue.weapons[i] : nullptr)) {
        g_lobby_models.open++;
        std::snprintf(g_queue.list + std::strlen(g_queue.list), sizeof g_queue.list - std::strlen(g_queue.list), "%s%d", g_lobby_models.open > 1 ? " " : "", chara);
        shown = chara;
    }
    g_queue.frames++;
    g_queue.longest = std::max(g_queue.longest, MsSince(t));
    if (g_queue.next == g_queue.count) {
        OpenSaid();
    }
    return shown;
}

bool Loading() {
    return g_queue.next < g_queue.count;
}

bool Open(const int members[], int count, const int weapon_items[]) {
    OpenBegin(members, count, weapon_items);
    g_queue.at_once = true;
    while (Loading()) {
        LoadNext();
    }
    return g_lobby_models.open > 0;
}

void Close() {
    int closed = 0;

    for (int chara = 0; chara < kMembers; chara++) {
        Well &well = g_lobby_models.wells[chara];

        if (!well.loaded) {
            continue;
        }
        // (DC_LOBBY_MUTATE=play_models_kept, a twin: in play the blocks left full at the close: their slots never come back)
        if (!(g_in_play && TestEnvIs("DC_LOBBY_MUTATE", "play_models_kept"))) {
            EmptyBlock(Block(chara));
        }
        if (g_hero[chara].show && well.posed) {
            EmptyBlock(ShowBlock(chara));
            std::memset(well.pose_model, 0, static_cast<size_t>(well.pose_arena.used) * 16);
        }
        // The renderer keeps a built model's record until its block loses its tag: zeroed, the records go at the next
        // frame's sweep; freed, the sweep would read released pages.
        std::memset(well.model, 0, static_cast<size_t>(well.arena.used) * 16);
        well = Well{well.body, well.weapon, well.tex_anime, well.model, well.arena, well.pose, well.pose_model, well.pose_anime, well.pose_arena};
        closed++;
    }

    // coop-foldaudio: the lobby's set lets go (each set has its own bank and port now: the partner's was never swapped out).
    if (g_lobby_models.voice_set >= 0) {
        SoundCoopReleaseVoice(g_lobby_models.voice_set);
    }
    g_lobby_models.voice_set = -1;

    if (closed > 0 || g_lobby_models.open > 0) {
        std::fprintf(stderr, "lobby-models: closed %d models\n", closed);
    }
    g_lobby_models.open = 0;
    g_queue = Queue{}; // (a queue still loading: dropped with the models)
    g_in_play = false;
    RingReset();
}

namespace {
int FreeSlots() {
    int used = 0;
    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 ? 1 : 0;
    }
    return kTextureCount - used;
}

bool PlayBlock(int block) {
    return (block >= kPlayBlocks[0] && block <= kPlayBlocks[kMembers - 1]) || block == kPlayShowBlocks[0] || block == kPlayShowBlocks[1] ||
           (block >= kShowBlocks[0] && block <= kShowBlocks[kMembers - 1]); // (coop-lobbycards2: the members' own show blocks)
}
} // namespace

// What six models take, with a margin: measured in play 11-20, the six with their weapons and hero shots took 37 table slots in
// Norune (three bodies loaded) and 42 on Rockanoff's floor; their pixels stay in their own model memory (each load's own arena:
// the staging buffer is untouched, 0 of 0 free in that town before and after). And the slots the game keeps free for its own
// loads beside them (as a town's other bodies do: kTownBodySlotsKept).
// coop-lobbycarousel: and each model's face sheet beside it in its block (coop-faces: one picture a member, six bodies and the two
// scene models shown whole), 8 more.
constexpr int kPlaySlotsWanted = 56;
constexpr int kPlaySlotsKept = 24;

bool OpenInPlay(const int members[], int count, std::string &why) {
    const int  free_slots = FreeSlots();
    const int  free_staging = TexManager.buffer_size - TexManager.buffer_used;
    // (DC_LOBBY_TEST_PLAY_ROOM=0: as if there were no room, the fallback's test)
    const bool room = TestEnvInt("DC_LOBBY_TEST_PLAY_ROOM", 1) != 0;
    const bool forced = TestEnvIs("DC_LOBBY_TEST_PLAY_ROOM", "force"); // (a measurement's: no room check)
    if (!forced && (!room || free_slots < kPlaySlotsWanted + kPlaySlotsKept)) {
        char line[160];
        std::snprintf(line, sizeof line, "%d texture slots free (%d wanted)%s", free_slots, kPlaySlotsWanted + kPlaySlotsKept,
                      room ? "" : " (the test's: no room)");
        why = line;
        std::fprintf(stderr, "lobby-models: in play: no models here: %s\n", line);
        return false;
    }
    // (a state another copy sent can hold its in-game lobby's textures: none of this copy's)
    for (int block = kPlayBlocks[0]; block <= kShowBlocks[kMembers - 1]; block++) {
        if (!PlayBlock(block)) {
            continue; // (150-165: the floors' bodies' and items')
        }
        if (BlockTextures(block) > 0) {
            EmptyBlock(block);
        }
    }
    g_in_play_next = !TestEnvIs("DC_LOBBY_MUTATE", "play_models_title_blocks");
    // coop-lobbystall (Jep's v0.3 playtest 11-30, report 13: the lobby "stalls for a split second before opening"): the six models are
    // queued and loaded one a game frame from the lobby's step (LoadNext), the screen up at the press, each well its member's portrait
    // till its model is in. Loaded all in the press's frame, that frame held ~175 ms on his PC (each member 3-45 ms: its packs, their
    // textures made, and its disc reads), every time he opened it. DC_LOBBY_MUTATE=play_models_at_once (the twin): all in the press's
    // frame, as before.
    OpenBegin(members, count, nullptr);
    g_queue.free_slots = free_slots;
    g_queue.free_staging = free_staging;
    if (TestEnvIs("DC_LOBBY_MUTATE", "play_models_at_once") || !g_in_play) {
        g_queue.at_once = true;
        while (Loading()) {
            LoadNext();
        }
        if (!g_in_play) { // (the twin's title blocks: said as before)
            std::fprintf(stderr, "lobby-models: in play: %d models in blocks %s; texture slots free %d -> %d, staging free %d -> %d quadwords\n",
                         g_lobby_models.open, "0x3A-0x3F (the twin's: the title's)", free_slots, FreeSlots(), free_staging,
                         TexManager.buffer_size - TexManager.buffer_used);
        }
        if (g_lobby_models.open == 0) {
            why = "no model loaded";
            Close();
            return false;
        }
    }
    return true;
}

bool InPlay() {
    return g_lobby_models.open > 0 || Loading();
}

void DropStateGhosts() {
    if ((g_lobby_models.open > 0 || Loading()) && g_in_play) {
        return;
    }
    int        dropped = 0;
    const bool title_open = g_lobby_models.open > 0 || Loading(); // (the title's lobby: its own show blocks are its cards')
    for (int block = kPlayBlocks[0]; block <= kShowBlocks[kMembers - 1]; block++) {
        if (!PlayBlock(block) || (title_open && block >= kShowBlocks[0])) {
            continue; // (150-165: the floors' bodies' and items')
        }
        if (const int n = BlockTextures(block); n > 0) {
            dropped += n;
            EmptyBlock(block);
        }
    }
    if (dropped > 0) {
        std::fprintf(stderr, "lobby-models: %d textures of another copy's in-game lobby dropped after a state\n", dropped);
    }
}

void GameTexturesSaid(const char *when) {
    static const bool on = TestEnvOn("DC_LOBBY_TEST_GAME_TEXTURES");
    if (!on) {
        return;
    }
    // FNV-1a over each texture's name, registers, pixels and palette: every texture outside the in-game lobby's blocks, the item
    // model cache's (0x38-0x3D) and the Atla's (0x3E) apart
    const auto mix = [](std::uint64_t &h, const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; i++) {
            h = (h ^ p[i]) * 0x100000001b3ull;
        }
    };
    std::uint64_t all = 0xcbf29ce484222325ull, cache = all, atla = all;
    int           count = 0, blocks_seen = 0;
    bool          seen[kTextureBlockCount] = {};
    for (const CTexture &texture : TexManager.textures) {
        // (coop-lobbytex: "itempack" left out: the HUD's item cells, a page the game itself fills again with the quick slots' icons as a
        // menu closes (BtItemListCashFlag); G13's Norune row moved with it, with the lobby closed as well as open)
        if (texture.name[0] == 0 || PlayBlock(texture.block) || std::strcmp(texture.name, "itempack") == 0) {
            continue;
        }
        std::uint64_t h = 0xcbf29ce484222325ull;
        mix(h, texture.name, sizeof texture.name);
        mix(h, &texture.tex0, sizeof texture.tex0);
        mix(h, &texture.tex1, sizeof texture.tex1);
        const std::size_t pixels = static_cast<std::size_t>(texture.width) * texture.height * static_cast<std::size_t>(texture.bpp > 0 ? texture.bpp : 0) / 8;
        if (texture.image[0] != nullptr && pixels > 0 && pixels < (64u << 20)) {
            mix(h, texture.image[0], pixels);
        }
        // (all: without the palettes: a floor's own palettes cycle as it plays (Seda's floor, 11-21: its hash moved with no lobby open);
        // the item cache's and the Atla's with them: nothing there cycles)
        mix(all, &h, sizeof h);
        // (coop-lobbytex: the one that moved since the last read, by name: a test's red says which texture, not a hash alone)
        COOP_LOCAL_FN(log) static std::map<std::string, std::uint64_t> last;
        const std::string key = std::string(texture.name, strnlen(texture.name, sizeof texture.name)) + "@" + std::to_string(texture.block);
        if (const auto it = last.find(key); it != last.end() && it->second != h) {
            std::fprintf(stderr, "lobby-models: the game's texture %s (block %d, %dx%d) changed since the last read (%s)\n", texture.name, texture.block,
                         texture.width, texture.height, when);
        }
        last[key] = h;
        const std::size_t clut = texture.bpp == 4 ? 16 * 4 : texture.bpp == 8 ? 256 * 4 : 0;
        if (texture.clut != nullptr && clut > 0) {
            mix(h, texture.clut, clut);
        }
        if (texture.block >= 0x38 && texture.block <= 0x3D) {
            mix(cache, &h, sizeof h);
        }
        if (texture.block == 0x3E) {
            mix(atla, &h, sizeof h);
        }
        count++;
        if (texture.block >= 0 && texture.block < kTextureBlockCount && !seen[texture.block]) {
            seen[texture.block] = true;
            blocks_seen++;
        }
    }
    std::fprintf(stderr, "lobby-models: the game's textures %s: %d in %d blocks, hash %016llx; item cache %016llx, Atla %016llx; slots free %d, staging free %d\n",
                 when, count, blocks_seen, (unsigned long long) all, (unsigned long long) cache, (unsigned long long) atla, FreeSlots(),
                 TexManager.buffer_size - TexManager.buffer_used);
}

bool Loaded(int member) {
    return Find(member) != nullptr;
}

void SetLocked(int member, bool locked) {
    Well *well = Find(member);

    if (well == nullptr || well->locked == locked) {
        return;
    }

    well->locked = locked;
    BlendStart(*well); // (from the pose on screen: no cut, no fade)
    // (the camera's move from where it stands at the pace it moves: as far as it has to go at the lock's pace, a third of
    // a second at least when it must turn round)
    well->eased_from = well->eased;
    well->eased_pace = well->eased - well->eased_last;
    well->eased_at = 0;
    well->eased_len = std::max(well->eased_pace != 0.0f ? 20.0f : 1.0f, kEaseTicks * std::fabs((locked ? 1.0f : 0.0f) - well->eased));
    well->stick_x = well->stick_y = 0.0f;
    well->attack = well->attack_was = false;
    well->zoom_ticks = 0;
    if (!well->ever_posed) { // (never on screen: its shot from its first frame, no move to it)
        well->zoom = well->eased = well->eased_last = locked ? 1.0f : 0.0f;
        well->eased_len = 0.0f;
        well->zoom_ticks = -1;
    }
    if (locked) {
        well->ease_tick = -1;
    } else {
        well->attacking = false;
        well->ease_from = well->yaw;
        well->ease_tick = 0;
        well->ease_step = 0.0f;
    }
    std::fprintf(stderr, "lobby-models: member %d %s (heading %.2f)\n", member, locked ? "locked: whole body, driven" : "unlocked: easing back to idle", well->yaw);
}

void SetSilhouette(int member, bool silhouette) {
    Well *well = Find(member);

    if (well == nullptr || well->silhouette == silhouette) {
        return;
    }
    well->silhouette = silhouette;
    std::fprintf(stderr, "lobby-models: member %d %s\n", member, silhouette ? "a silhouette (not yet in the story)" : "shown in colour");
}

void SetShade(int member, float shade) {
    Well *well = Find(member);

    shade = std::clamp(shade, 0.0f, 1.0f);
    if (well == nullptr || well->shade == shade) {
        return;
    }
    well->shade = shade;
}

void Drive(int member, float stick_x, float stick_y, bool attack) {
    Well *well = Find(member);

    if (well == nullptr || !well->locked) {
        return;
    }
    well->stick_x = std::clamp(stick_x, -1.0f, 1.0f);
    well->stick_y = std::clamp(stick_y, -1.0f, 1.0f);
    well->attack = attack;
}

namespace {

// One member's own camera this frame, in its own space (it stands at the origin, its face +z): the upper-body hero shot
// and the locked whole-body shot, eased by the lock (well.zoom). rest: the hero shot itself (s = 0), nothing of the well
// changed (the carousel places the member on its ring by it).
struct Shot {
    float eye[3] = {};
    float target[3] = {};
    float scale = 0.0f; // the projection (the hero's lens eased to the title's)
    float roll = 0.0f;
    float distance = 0.0f;
};

Shot ShotOf(Well &well, int member, float w, float h, float title_scale, bool step, bool rest = false) {
    // The two shots, eased: the upper body (head and chest fill the well; Jep, 2026-10-31: not dead on but about 45 degrees round,
    // the eye a little below looking up) and the whole body from the front with room for a swing, the eye a little above. The
    // distance that fits each in the well's height and width.
    const float s = rest ? 0.0f : well.eased;
    const float tall = well.height;
    const float lens = g_hero[member].lens;
    const float scale = lens > 0.0f ? lens + (title_scale - lens) * s : title_scale;
    // The hero shot frames the pose as it is held (a swing leans, lunges and reaches): its frames' extent, crown down to
    // about the knees, centred on it. The locked shot: crown to feet about the model's place, room for a swing.
    // (the card is tall and narrow: the pose fills its height, and a reaching arm or weapon may run off its sides)
    // DC_LOBBY_MODELS_BUST=1 (Jep, 2026-11-01, a step at a time: a zoomed bust shot): head and shoulders fill the card.
    static const bool bust = TestEnvOn("DC_LOBBY_MODELS_BUST");
    float hero_half = bust ? 0.17f * tall : std::max(1.15f * well.reach_up + 0.04f * tall, well.top - well.centre[1] + 0.06f * tall);
    float hero_wide = bust ? 0.0f : 0.80f * well.reach_side + 0.04f * tall;
    float hero_y = bust ? well.top + 0.07f * tall - hero_half : well.centre[1]; // (hair stands above the highest frame)
    float centre_x = well.centre[0], centre_z = well.centre[2];
    // The hero's own shot (HeroShot::shot_frame): centred on that frame of the model the hero shot shows.
    if (const HeroShot &shot = g_hero[member]; shot.shot_frame != nullptr) {
        CCharacter *shown = shot.show && well.posed ? well.pose : well.body;

        if (CFrame *frame = shown->frame->SearchFrame(const_cast<char *>(shot.shot_frame)); frame != nullptr) {
            sceVu0FMATRIX world;

            frame->GetLWMatrix(world);
            hero_half = shot.shot_half * tall;
            hero_wide = 0.0f;
            hero_y = world[3][1] + shot.shot_up * tall;
            // (across the ground eased over to the body's own place as the lock's camera moves out: the shown model stands
            // still, the body runs)
            centre_x = world[3][0] + (well.centre[0] - world[3][0]) * s;
            centre_z = world[3][2] + (well.centre[2] - world[3][2]) * s;
        }
    }
    // DC_LOBBY_MODELS_SHOT=<member>:<frame>,<half>,<up>[;...] (dev looks, Jep 2026-11-01's two card pictures: waist up, whole
    // body): the shot centred on that frame, <up> x the height above it, <half> x the height from the centre to the card's top.
    // (a scene model's helper frames pull the frames' mean off the body)
    for (const char *at = TestEnv("DC_LOBBY_MODELS_SHOT"); at != nullptr && *at != 0;) {
        int   shot_member = -1;
        char  name[32] = "";
        float shot_half = 0.0f, up = 0.0f;

        if (std::sscanf(at, "%d:%31[^,],%f,%f", &shot_member, name, &shot_half, &up) == 4 && shot_member == member) {
            if (CFrame *frame = well.body->frame->SearchFrame(name); frame != nullptr) {
                sceVu0FMATRIX world;

                frame->GetLWMatrix(world);
                hero_half = shot_half * tall;
                hero_wide = 0.0f;
                hero_y = world[3][1] + up * tall;
                centre_x = world[3][0];
                centre_z = world[3][2];
            }
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
    const float half = hero_half + (0.56f * tall - hero_half) * s; // (locked: crown to feet, room for a swing)
    const float wide = hero_wide + (0.30f * tall - hero_wide) * s;
    const float distance = std::max(scale * half / (0.5f * h), scale * wide / (0.5f * w));
    // Across the ground the camera follows the pose, eased (a swing's lunge carries the body forward, idle or locked).
    if (!well.followed) {
        well.followed = true;
        well.follow[0] = centre_x;
        well.follow[1] = centre_z;
    }
    // coop-lobbycards4 (the README lobby clips: Toan's last combo hit leapt out of the top of his card): locked, the camera goes up with a
    // body that leaves the ground (its centre over where it stands; Toan's leaps 0.65 of his height, Goro's hits as high) and never lags
    // far behind it across the ground, so the body stays in its card. DC_LOBBY_MODELS_MUTATE=leap_unfollowed (twin): as before.
    static const bool unfollowed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "leap_unfollowed");
    const float       lift = unfollowed ? 0.0f : std::max(0.0f, well.centre[1] - well.stand - 0.03f * tall) * s;
    if (step && !rest) {
        well.follow[0] += (centre_x - well.follow[0]) * 0.15f;
        well.follow[1] += (centre_z - well.follow[1]) * 0.15f;
        if (!unfollowed) {
            const float lag = (0.08f + (1.0f - s)) * tall;

            well.follow[0] = std::clamp(well.follow[0], centre_x - lag, centre_x + lag);
            well.follow[1] = std::clamp(well.follow[1], centre_z - lag, centre_z + lag);
        }
    }
    Shot            out;
    float          *target = out.target;
    float          *eye = out.eye;
    const HeroShot &hero = g_hero[member];
    const float     azimuth = hero.azimuth * (1.0f - s);
    const float     rise = hero.rise * (1.0f - s) + 0.06f * s;

    target[0] = well.follow[0];
    target[1] = hero_y + (0.52f * tall - hero_y) * s + lift;
    target[2] = well.follow[1];
    eye[0] = target[0] + distance * std::sin(azimuth);
    eye[1] = target[1] + rise * distance;
    eye[2] = target[2] + distance * std::cos(azimuth);

    // The camera placed outright (HeroShot::eye_frame), eased over to the one above with the lock. Logged once a member.
    // DC_LOBBY_MODELS_MUTATE=eye_unplaced (l-lobby -Case slots' twin): the camera from azimuth and rise, as before.
    static const bool eye_unplaced = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "eye_unplaced");
    // (on the model the hero shot shows: a scene model shown whole stands where its hip meets the body's)
    CCharacter *framed = hero.show && well.posed ? well.pose : well.body;
    if (CFrame *frame = hero.eye_frame != nullptr && !eye_unplaced ? framed->frame->SearchFrame(const_cast<char *>(hero.eye_frame)) : nullptr; frame != nullptr) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        if (COOP_LOCAL_FN(log) static unsigned placed_said = 0; (placed_said & (1u << member)) == 0) {
            placed_said |= 1u << member;
            std::fprintf(stderr, "lobby-models: member %d eye placed from %s (%.2f %.2f %.2f), looking (%.2f %.2f %.2f)\n", member, hero.eye_frame, hero.eye_off[0],
                         hero.eye_off[1], hero.eye_off[2], hero.eye_look[0], hero.eye_look[1], hero.eye_look[2]);
        }
        for (int i = 0; i < 3; i++) {
            const float placed = world[3][i] + hero.eye_off[i];

            eye[i] = placed + (eye[i] - placed) * s;
            target[i] = placed + hero.eye_look[i] * 10.0f + (target[i] - placed - hero.eye_look[i] * 10.0f) * s;
        }
    }

    if (!rest) {
        well.azimuth = azimuth;
        if (static const bool trace = TestEnvOn("DC_LOBBY_MODELS_TRACE"); trace && member == 3 && s > 0.0f && s < 1.0f) {
            std::fprintf(stderr, "lobby-models: trace s %.2f target (%.1f %.1f %.1f) eye (%.1f %.1f %.1f) dist %.1f half %.1f centre (%.1f %.1f %.1f)\n", s,
                         target[0], target[1], target[2], eye[0], eye[1], eye[2], distance, half, well.centre[0], well.centre[1], well.centre[2]);
        }
    }
    out.scale = scale;
    out.roll = hero.roll * (1.0f - s);
    out.distance = distance;
    return out;
}

// The well's own viewport, scissor, depth (cleared) and projection, for the rect; the caller puts the renderer's settings
// back (saved_info, saved_registers).
void OpenWell(const gfx::LogicalRect &rect, float scale) {
    dc::render::MGPortRestoreRegisters(); // depth tested and written: the title's 2D turned the test off
    dc::render::MGPortCurrent().window = rect;
    const uint8_t black[4] = {0, 0, 0, 0};
    gfx::Clear(false, black, true, 0.0f, &rect); // the backdrop's depth out of the well
    mgRenderInfo.offset[0] = 2048.0f - dc::render::kScreenWidth * 0.5f + rect.x + rect.w * 0.5f;
    mgRenderInfo.offset[1] = 2048.0f - dc::render::kScreenHeight * 0.5f + rect.y + rect.h * 0.5f;
    mgRenderInfo.projection = mgRenderInfo.scale[0] = mgRenderInfo.scale[1] = scale; // (the hero's lens; back with saved_info)
}

// The model's face (coop-faces, Jep 11-21: the lobby's models blink too): its own member's face kit stepped, built in the model's
// own block (the lobby's, title or in play: a game body of the same member keeps its own), once a frame (first: the frame's
// first draw of it; a member in three wells blinks at its pace, not three times it). A silhouette is all black: none.
// DC_LOBBY_MODELS_MUTATE=faces_off (the twin): still faces, as before.
// coop-lobbycards2: a card whose shown scene model holds the member's weapon (Card::scene_weapon: Osmond's C and F, his gun as their
// stills drew it), the weapon on that model's "weapon" frame while it is on screen, then back on the body's hand.
void DrawModel(Well &well, int part, CCharacter *model, int member);
void DrawSceneWeapon(Well &well, int member, bool step) {
    CFrame *hand = g_scene_weapon[member] && well.weapon_loaded ? well.pose->frame->SearchFrame((char *) "weapon") : nullptr;
    if (hand == nullptr) {
        return;
    }
    well.weapon->frame->SetReference(hand);
    if (step) {
        well.weapon->Step();
    }
    TexManager.ReloadTexture(Vif1Packet, Block(member)); // (the weapon's pictures are in the body's block)
    DrawModel(well, 2, well.weapon, member);
    well.weapon->frame->SetReference(well.body->frame->SearchFrame((char *) "weapon"));
}

void LobbyFace(const Well &well, CCharacter *model, int block, bool first) {
    static const bool off = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "faces_off");

    if (first && !off && !well.silhouette) {
        const auto t = std::chrono::steady_clock::now();
        coop::FacesDraw(model, block, -1, block == ShowBlock(Chara(well)) ? "a lobby scene model" : "a lobby model");
        if (const double ms = MsSince(t); ms > 5.0) {
            std::fprintf(stderr, "lobby-models: member %d's face drawn in %.1f ms\n", Chara(well), ms);
        }
    }
}

// coop-v03pt2-lobby (Jep's v0.3 playtest 2, 11-30, report 1: "rubys body is invisible for P2"): a skinned frame's mesh is bent in its
// model's step, which flags the frame remake_pending; CFrameVu1::DrawVu1 then draws it whatever its bound says (its bound is the
// rest pose's, not the bent mesh's) and clears the flag. A model drawn again before its next step (the same member on a second
// card, or standing behind another card's member on the ring) had its skinned frames culled by that rest bound: Ruby's card is
// her story scene's model (e228c05a), whose skinned body's rest bound lies off the shot, so on every card after the first her body
// was culled and only her rigid parts (head piece, sleeves, bangles) drew, the ring behind showing through. Class: a model stepped
// once and drawn more than once a frame. Each model's draw now takes its frames' flags as its last step left them.
// DC_LOBBY_MODELS_MUTATE=redraw_culled (twin): a later draw as the game leaves it, as before.
// DC_LOBBY_MODELS_SKIN_TRACE=1 (tests): each slot's draw of its member, its skinned frames drawn ("lobby-models: slot S member M
// <model> skinned frames drawn D of K").
void CollectRemake(CFrame *frame, std::vector<std::pair<CFrame *, int>> &out) {
    if (frame == nullptr) {
        return;
    }
    if (frame->attr.remake_pending != 0) {
        out.emplace_back(frame, frame->attr.remake_pending);
    }
    for (CFrame *child = frame->child; child != nullptr; child = child->brother) {
        CollectRemake(child, out);
    }
}

int g_skin_slot = -1; // (the slot whose card Draw is drawing, for the trace; -1 none)
COOP_LOCAL(g_skin_slot, "this copy's lobby models (presentation)");

void DrawModel(Well &well, int which, CCharacter *model, int member) {
    static const bool kept_culled = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "redraw_culled");
    static const bool trace = TestEnvOn("DC_LOBBY_MODELS_SKIN_TRACE");
    std::vector<std::pair<CFrame *, int>> now;
    auto &last = well.remake[which];

    CollectRemake(model->frame, now);
    if (!now.empty()) {
        last = now; // (stepped since its last draw: these are this step's)
    } else if (!kept_culled) {
        for (auto &[frame, pending] : last) {
            frame->attr.remake_pending = pending;
        }
    }
    std::vector<char> forced;
    if (trace) {
        for (auto &entry : last) {
            forced.push_back(entry.first->attr.remake_pending != 0 ? 1 : 0); // (flagged: drawn whatever its bound says)
        }
    }
    model->Draw();
    if (trace && g_skin_slot >= 0 && !last.empty()) {
        // A frame not flagged is drawn only where its bound passes DrawVu1's cull: that test again here, by its world matrix as the
        // draw left it (its corners through the view, over the depth, against the target's half extent).
        const dc::render::Draw3DExtent extent = dc::render::Draw3DVisibleExtent();
        const float                    inv_scale = 1.0f / mgRenderInfo.scale[0];
        int                            drawn = 0;

        for (size_t i = 0; i < last.size(); i++) {
            const CFrame *frame = last[i].first;
            float         hi[3] = {-1e30f, -1e30f, -1e30f}, lo[3] = {1e30f, 1e30f, 1e30f};

            for (int c = 0; c < 8; c++) {
                float w[4], s[4];
                for (int j = 0; j < 4; j++) {
                    w[j] = frame->corner[c][0] * frame->world[0][j] + frame->corner[c][1] * frame->world[1][j] + frame->corner[c][2] * frame->world[2][j] +
                           frame->world[3][j];
                }
                for (int j = 0; j < 4; j++) {
                    s[j] = w[0] * mgRenderInfo.view_scaled[0][j] + w[1] * mgRenderInfo.view_scaled[1][j] + w[2] * mgRenderInfo.view_scaled[2][j] +
                           mgRenderInfo.view_scaled[3][j];
                }
                const float inv_depth = 1.0f / std::max(1e-6f, std::fabs(s[2]));
                const float p[3] = {s[0] * inv_depth, s[1] * inv_depth, s[2]};
                for (int j = 0; j < 3; j++) {
                    hi[j] = std::max(hi[j], p[j]);
                    lo[j] = std::min(lo[j], p[j]);
                }
            }
            const float half_w = extent.half_width * inv_scale, half_h = extent.half_height * inv_scale;
            const bool  in_view = lo[0] <= half_w && hi[0] >= -half_w && lo[1] <= half_h && hi[1] >= -half_h && hi[2] >= mgRenderInfo.near[2];

            drawn += forced[i] != 0 || in_view ? 1 : 0;
        }
        std::fprintf(stderr, "lobby-models: slot %d member %d %s skinned frames drawn %d of %zu\n", g_skin_slot + 1, member,
                     which == 0 ? "body" : which == 1 ? "scene model" : "weapon", drawn, last.size());
    }
}

// One member's model (the shown scene model, the body, its weapon, its orb) with the view already set: its lights at
// shade (0 black .. 1 full; a silhouette black), faded by alpha (0 .. 0x80). step_weapon: the weapon follows the hand the
// body's Step posed this frame.
void DrawBody(Well &well, int member, const sceVu0FMATRIX view, const float *eye, const gfx::LogicalRect &rect, float scale, int alpha, float shade,
              bool step_weapon, bool orb) {
    const float   s = well.eased;
    sceVu0FVECTOR light0 = {2.4578f, 9.9294f, -2.8074f, 0.0f}; // the title's own directions
    sceVu0FVECTOR light1 = {4.6086f, -10.4028f, -0.8286f, 0.0f};
    sceVu0FVECTOR light2 = {0.0f, 0.0f, -10.0f, 0.0f};
    sceVu0FMATRIX light;
    sceVu0FMATRIX colour = {
        {120.0f, 116.0f, 108.0f, 0.0f},
        {40.0f,  44.0f,  56.0f,  0.0f},
        {48.0f,  48.0f,  48.0f,  0.0f},
        {0.0f,   0.0f,   0.0f,   0.0f},
    };
    sceVu0FVECTOR ambient = {48.0f, 48.0f, 48.0f, (float) std::clamp(alpha, 0, 0x80)};

    // A silhouette: no light at all, so the body and its weapon draw black at the well's fade.
    if (well.silhouette) {
        std::memset(colour, 0, sizeof colour);
        ambient[0] = ambient[1] = ambient[2] = 0.0f;
    }
    // Darkened (an unselected card): every light scaled down, the fade (ambient's alpha) kept.
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            colour[c][r] *= shade;
        }
        ambient[c] *= shade;
    }

    sceVu0Normalize(light0, light0);
    sceVu0Normalize(light1, light1);
    sceVu0Normalize(light2, light2);
    sceVu0NormalLightMatrix(light, light0, light1, light2);
    MGSetPLight(light, colour);
    MGSetAmbient(ambient);

    // Shown whole (HeroShot::show): the scene model and the body crossed over the lock's camera move and back over the
    // unlock's, each whole across the middle of it (two half-faded models read as an empty well).
    const HeroShot &hero = g_hero[member];
    const bool      shows = hero.show && well.posed;
    const float     fade = ambient[3];

    // One model on screen (coop-lobbycarousel's lock-in): the scene model while it holds the card, else the body, whole.
    if (!LockCut(well)) {
        if (well.scene) {
            TexManager.ReloadTexture(Vif1Packet, ShowBlock(member));
            well.pose->TextureAnime(ShowBlock(member));
            LobbyFace(well, well.pose, ShowBlock(member), step_weapon);
            DrawModel(well, 1, well.pose, member);
            DrawSceneWeapon(well, member, step_weapon);
        } else {
            TexManager.ReloadTexture(Vif1Packet, Block(member));
            well.body->TextureAnime(Block(member));
            LobbyFace(well, well.body, Block(member), step_weapon);
            if (well.posed && hero.face >= 0 && s < 0.5f && !shows) {
                well.pose->TextureAnime(Block(member)); // the scene's face (a wink) while the hero shot shows
            }
            DrawModel(well, 0, well.body, member);
            if (well.weapon_loaded) {
                if (step_weapon) {
                    well.weapon->Step(); // follows the hand the body's Step posed
                }
                DrawModel(well, 2, well.weapon, member);
            }
        }
        if (orb) {
            DrawOrb(well, hero, view, eye, rect, scale, alpha);
        }
        return;
    }
    // coop-rubywink: the crossed-over models' faces too (their own animation, else their blink kit), as the one model's above. The
    // cross-over was the lock_cut twin's alone until coop-lobbyfix gave it every member whose scene model is not its body's skeleton
    // (Ruby's): her card drew with no face step, her scene's held wink and her body's blink gone. DC_LOBBY_MODELS_MUTATE=cut_faceless
    // (twin): no face step here, as before.
    static const bool faceless = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "cut_faceless");

    if (shows && s < 1.0f) {
        ambient[3] = fade * std::min(1.0f, 2.0f * (1.0f - s));
        MGSetAmbient(ambient);
        TexManager.ReloadTexture(Vif1Packet, ShowBlock(member));
        well.pose->TextureAnime(ShowBlock(member));
        if (!faceless) {
            LobbyFace(well, well.pose, ShowBlock(member), step_weapon);
        }
        DrawModel(well, 1, well.pose, member);
        DrawSceneWeapon(well, member, step_weapon);
    }
    if (!shows || s > 0.0f) {
        ambient[3] = shows ? fade * std::min(1.0f, 2.0f * s) : fade;
        MGSetAmbient(ambient);
        TexManager.ReloadTexture(Vif1Packet, Block(member));
        well.body->TextureAnime(Block(member));
        if (!faceless) {
            LobbyFace(well, well.body, Block(member), step_weapon);
        }
        if (well.posed && hero.face >= 0 && s < 0.5f && !shows) {
            well.pose->TextureAnime(Block(member)); // the scene's face (a wink) while the hero shot shows
        }
        DrawModel(well, 0, well.body, member);
        if (well.weapon_loaded) {
            if (step_weapon) {
                well.weapon->Step(); // follows the hand the body's Step posed
            }
            DrawModel(well, 2, well.weapon, member);
        }
    }
    if (orb) {
        DrawOrb(well, hero, view, eye, rect, scale, alpha);
    }
}

// The first draw of each model: the shot it is framed in, for a look at the log.
// DC_LOBBY_MODELS_BONE_TRACE=1 (tests, coop-lobbycarousel's lock-in): each frame a slot draws its member, the most any
// named frame of the model on screen moved since the frame before (model space, as a share of its height; a frame of
// another model by the same name counts as the same frame: a model swapped shows as a jump), which model that is (the
// scene model shown whole, or the body) and its fade (1 opaque; the less faded one when both are drawn).
struct BoneSeen {
    char  name[32];
    float at[3];
};

// A skinned mesh's own frame (its step flags it remake_pending: the frames DrawModel keeps): its mesh is bent by the bones, and each model
// hangs it its own way (Ruby's scene model e228c05a and her body put "skin" 2.8 of her height apart), so its place is no point of the body.
bool SkinHolder(const Well &well, const CFrame *frame) {
    for (const auto &list : well.remake) {
        for (const auto &entry : list) {
            if (entry.first == frame) {
                return true;
            }
        }
    }
    return false;
}

void CollectBones(const Well &well, CFrame *frame, std::vector<BoneSeen> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        // (the effect points, "eff..": a spell's or a hit's place, no part of the body drawn, and placed by each model its own way;
        // a skinned mesh's holder, SkinHolder; a rigid mesh's, whose place is its own model's way of hanging it: coop-lobbycards5)
        if (frame->name[0] != 0 && std::strncmp(frame->name, "eff", 3) != 0 && !SkinHolder(well, frame) && !CarriesMesh(frame)) {
            sceVu0FMATRIX world;
            BoneSeen      seen = {};

            frame->GetLWMatrix(world);
            std::memcpy(seen.name, frame->name, sizeof seen.name - 1);
            seen.at[0] = world[3][0];
            seen.at[1] = world[3][1];
            seen.at[2] = world[3][2];
            out.push_back(seen);
        }
        CollectBones(well, frame->child, out);
    }
}

void BoneTrace(Well &well, int member, long frame) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_BONE_TRACE");

    if (!on) {
        return;
    }
    COOP_LOCAL_FN(log) static std::vector<BoneSeen> last[kMembers];
    COOP_LOCAL_FN(log) static long                  traced_frame[kMembers] = {-9, -9, -9, -9, -9, -9};
    std::vector<BoneSeen>        now;
    const float                  s = well.eased;
    const bool                   shows = g_hero[member].show && well.posed;
    // (as DrawBody draws them: the scene model faded out over the first half of the camera's move, the body in over it)
    const bool  cut = LockCut(well);
    const float scene_fade = !cut ? (well.scene ? 1.0f : 0.0f) : shows && s < 1.0f ? std::min(1.0f, 2.0f * (1.0f - s)) : 0.0f;
    const float body_fade = !cut ? (well.scene ? 0.0f : 1.0f) : !shows ? 1.0f : s > 0.0f ? std::min(1.0f, 2.0f * s) : 0.0f;
    const bool  scene = scene_fade > body_fade;
    const int   models = (scene_fade > 0.0f ? 1 : 0) + (body_fade > 0.0f ? 1 : 0);

    if (frame < 0) {
        frame = traced_frame[member] + 1; // (the demo: each member drawn once a frame)
    } else if (traced_frame[member] == frame) {
        return; // (a second slot showing it this frame)
    }
    CollectBones(well, (scene ? well.pose : well.body)->frame, now);
    float       moved = 0.0f;
    const char *most = "-";

    for (const BoneSeen &b : now) {
        for (const BoneSeen &a : last[member]) {
            if (std::strcmp(a.name, b.name) == 0) {
                if (const float d = std::hypot(b.at[0] - a.at[0], b.at[1] - a.at[1], b.at[2] - a.at[2]); d > moved) {
                    moved = d;
                    most = b.name;
                }
                break;
            }
        }
    }
    const bool fresh = traced_frame[member] == frame - 1; // (the member was on screen the frame before)

    traced_frame[member] = frame;
    last[member] = std::move(now);
    std::fprintf(stderr, "lobby-models: bones member %d moved %.4f model %s fade %.2f models %d zoom %.3f locked %d bone %s%s\n", member, fresh ? moved / well.height : 0.0f,
                 scene ? "scene" : "body", std::max(scene_fade, body_fade), models, well.zoom, well.locked ? 1 : 0, most, fresh ? "" : " (first)");
}

void SayFirstDraw(int member, const gfx::LogicalRect &rect, const Shot &shot, float tall, float near) {
    if (COOP_LOCAL_FN(log) static unsigned said = 0; (said & (1u << member)) == 0) {
        said |= 1u << member;
        std::fprintf(stderr, "lobby-models: member %d drawn in (%.0f %.0f %.0f %.0f): projection %.1f, height %.1f, eye %.1f at %.1f, near %.1f\n", member,
                     rect.x, rect.y, rect.w, rect.h, shot.scale, tall, shot.distance, shot.eye[1], near);
    }
}

// ---- coop-lobbycarousel (Jep's idea 2026-11-02, built 11-21) -----------------------------------------------------------
// Every slot's well draws the same six models, so they stand in one ring: member m at m x 60 degrees round its centre
// (Toan at 0; each next one to the right of the one before, the ring seen from outside), each turned so its own hero shot
// looks in at the ring's centre: the eye outside the ring, the member's pose shot exactly as before, the members across
// the ring faintly behind it. A slot's Left / Right (its member changes) pans its camera round the ring to the next
// member's exact pose shot: eye and target each moved in rings about the centre (angle round, distance out, height) with
// the lens and roll, eased over PanTicks; a press mid-pan pans on from where the camera is to the newest member.
// Each model is stepped, posed, framed and lit in its own space exactly as on its own, and drawn with the view turned by
// its place on the ring: nothing of the models changes, nothing more loads. Drawn: the slot's member, and each other one
// whose centre stands behind the slot's target point and inside the well (a cull on centres), far first, faint (its
// lights and fade scaled, DC_LOBBY_CAROUSEL_FAINT), full again as the camera comes round to it.
// DC_LOBBY_MODELS_MUTATE=carousel_off (the twin): each slot its member alone, as before. Log lines "lobby-carousel:".
constexpr float kRingStep = 6.2831853f / kMembers;
constexpr int   kRingSlots = 8;
constexpr int   kPlacings = 60;

struct Polar {
    float eye_angle = 0.0f, eye_out = 0.0f, eye_y = 0.0f;
    float target_angle = 0.0f, target_out = 0.0f, target_y = 0.0f;
    float scale = 0.0f, roll = 0.0f;
};

struct Pan {
    int   to = -1;   // the member the slot's camera is on, or pans to (-1: not drawn yet)
    int   from = -1; // the member it set out from
    int   tick = 0;  // ticks into the pan
    bool  active = false;
    Polar start, now; // where it set out from; where it is this frame
    // The lock-in's flourish (Jep 11-21: the camera flourishes a bit as a member is picked, over the bones' blend): ticks
    // into it (-1 none), and whether the slot's member was locked the frame before (a lock while on it starts one).
    int   flourish = -1;
    bool  was_locked = false;
};

struct Ring {
    int      placings[kMembers] = {}; // steps placed so far (kPlacings, then fixed)
    float    turn[kMembers] = {};     // the member's own space turned by this about y onto the ring
    float    shift[kMembers][2] = {}; // then moved by this (x, z)
    unsigned stepped = 0;             // members stepped this frame
    unsigned weapons = 0;             // members whose weapon followed its hand this frame
    unsigned shown_now = 0, shown_last = 0; // members some slot is on, this frame and the last (their sounds play)
    int      last_slot = 1 << 30;     // the slot drawn last: a slot not after it starts a new frame
    long     frame = 0;
    // draw time (DC_LOBBY_CAROUSEL_TIME=1): this frame's, and the window's
    double   frame_us = 0.0, sum_us = 0.0, max_us = 0.0;
    std::chrono::steady_clock::time_point frame_at{}; // the frame's start, for the frames' interval (the frame rate)
    double   sum_gap_us = 0.0, max_gap_us = 0.0;
    int      frame_models = 0, sum_models = 0, frames = 0, frame_slots = 0, sum_slots = 0;
    Pan      pans[kRingSlots];
    // coop-pt6roulette: each view this frame's draws set, in order (slot x 8 + member), the last frame's, and whether this
    // frame's came in another order (ViewSet's trace)
    std::vector<int> views_now, views_last;
    bool             views_cut = false;
} g_ring;
COOP_LOCAL(g_ring, "this copy's lobby models (presentation)");

void RingReset() {
    g_ring = Ring{};
}

bool CarouselOff() {
    static const bool off = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "carousel_off");
    return off;
}

float RingRadius() {
    static const float radius = [] {
        const char *v = TestEnv("DC_LOBBY_CAROUSEL_RADIUS");
        return v != nullptr ? static_cast<float>(std::atof(v)) : 10.5f;
    }();
    return radius;
}

// The flourish (default h4b, Jep 11-22, 52 ticks; DC_LOBBY_CAROUSEL_FLOURISH=arc|push|rise|helix|circle|none, its length DC_LOBBY_CAROUSEL_FLOURISH_TICKS):
// over its ticks the eye swung round the target (arc), in toward it (push) or up over it (rise) and back, by a bump that
// leaves and lands at rest (0.5 - 0.5 cos 2 pi t: no jolt at either end); or (Jep 11-21's prototypes) a whole turn round
// the target, eased in and out (smootherstep), rising and settling as it goes (helix) or on a plane tilted 25 degrees,
// low in front and high behind (circle). On top of the lock's own camera move; it lands on the shot exactly (a turn of
// 2 pi, the bump at 0). Members it passes between and its target are culled (Draw: only those behind the target show).
int FlourishKind() {
    static const int kind = [] {
        const char *v = TestEnv("DC_LOBBY_CAROUSEL_FLOURISH");
        return v == nullptr                    ? 8
               : std::strcmp(v, "push") == 0   ? 1
               : std::strcmp(v, "rise") == 0   ? 2
               : std::strcmp(v, "helix") == 0  ? 3
               : std::strcmp(v, "circle") == 0 ? 4
               : std::strcmp(v, "h2") == 0     ? 5
               : std::strcmp(v, "h3") == 0     ? 6
               : std::strcmp(v, "h4") == 0     ? 7
               : std::strcmp(v, "h4b") == 0    ? 8
               : std::strcmp(v, "arc") == 0    ? 0
               : std::strcmp(v, "none") == 0   ? -1
                                               : 0;
    }();
    return kind;
}

int FlourishTicks() {
    static const int ticks = std::max(2, TestEnvInt("DC_LOBBY_CAROUSEL_FLOURISH_TICKS", FlourishKind() == 8 ? 52 : FlourishKind() >= 3 ? 54 : 36));
    return ticks;
}

// d turned by angle about the unit axis k (Rodrigues).
void TurnAbout(float *d, const float *k, float angle) {
    const float c = std::cos(angle), n = std::sin(angle);
    const float along = k[0] * d[0] + k[1] * d[1] + k[2] * d[2];
    const float cross[3] = {k[1] * d[2] - k[2] * d[1], k[2] * d[0] - k[0] * d[2], k[0] * d[1] - k[1] * d[0]};

    for (int i = 0; i < 3; i++) {
        d[i] = d[i] * c + cross[i] * n + k[i] * along * (1.0f - c);
    }
}

// Jep 11-21's second round of full turns (helix "a bit flat", circle "stops halfway and goes back down"): the eye on a sphere
// about the target, its turn round her (smootherstep, a whole turn) and its climb toward overhead set apart, so the climb has
// a shape of its own. h2: up to 65% of the way from its height to overhead, climbing on past the half turn (smoothstep to
// three quarters of the time) and settling only in the last quarter. h3: a follow-through spiral, one climb over three
// quarters (fast first, easing to the top), a push in of 15% at the top, then one sweep down onto the shot. h4: h2 banking
// into the turn (up to 7 degrees of roll at the middle), level as it lands. Each lands on the shot (a whole turn, the climb,
// push and roll back to 0 with no pace left).
void FlourishSphere(float t, float *d, float &roll) {
    const int   kind = FlourishKind();
    const float out = std::hypot(d[0], d[1], d[2]);
    float       azimuth = std::atan2(d[0], d[2]);
    float       elevation = std::asin(std::clamp(d[1] / std::max(out, 1.0e-3f), -1.0f, 1.0f));
    const float turn = 6.2831853f * t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    float       climb, push = 0.0f;

    if (kind == 6) {
        climb = t < 0.75f ? std::sin(1.5707963f * t / 0.75f) : 0.5f + 0.5f * std::cos(3.1415927f * (t - 0.75f) / 0.25f);
        push = 0.15f * climb;
    } else if (kind == 8) {
        // h4b (Jep 11-21: no dip at the start, a settle rather than a drop): the climb leaves at once (a sine's rise, under
        // the lock's own camera move lowering the shot) to its top at 60% of the time, then down over the last 40%, smoothstep
        climb = t < 0.6f ? std::sin(1.5707963f * t / 0.6f) : Smooth((1.0f - t) / 0.4f);
    } else {
        climb = t < 0.75f ? Smooth(t / 0.75f) : Smooth((1.0f - t) / 0.25f);
    }
    elevation += (1.48f - elevation) * 0.65f * climb; // (1.48: just short of overhead, so the view never flips)
    azimuth += turn;
    const float r = out * (1.0f - push);

    d[0] = r * std::cos(elevation) * std::sin(azimuth);
    d[1] = r * std::sin(elevation);
    d[2] = r * std::cos(elevation) * std::cos(azimuth);
    if (kind == 7 || kind == 8) {
        roll += 0.122f * std::sin(3.1415927f * t) * std::sin(3.1415927f * t);
    }
}

void Flourish(float t, float *eye, const float *target, float &roll) {
    const float bump = 0.5f - 0.5f * std::cos(6.2831853f * t);
    float       d[3] = {eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};

    if (FlourishKind() >= 5) {
        FlourishSphere(t, d, roll);
    } else if (FlourishKind() >= 3 && FlourishKind() <= 4) {
        const float turn = 6.2831853f * t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); // (smootherstep: still at both ends)
        const float out = std::hypot(d[0], d[1], d[2]);
        const float flat = std::max(1.0e-3f, std::hypot(d[0], d[2]));

        if (FlourishKind() == 3) {
            const float up[3] = {0.0f, 1.0f, 0.0f};

            TurnAbout(d, up, turn);
            d[1] += 0.35f * bump * out; // (up a third of the way over her at the half turn, back down to land)
            const float now = std::hypot(d[0], d[1], d[2]);

            for (float &v : d) {
                v *= out / now;
            }
        } else {
            // (the axis leans 25 degrees from upright toward the eye: the far side of the circle rides higher)
            const float lean = 0.436f;
            const float k[3] = {std::sin(lean) * d[0] / flat, std::cos(lean), std::sin(lean) * d[2] / flat};

            TurnAbout(d, k, turn);
        }
    } else if (FlourishKind() == 0) {
        const float a = 0.45f * bump, c = std::cos(a), n = std::sin(a); // (about 26 degrees round at its height)

        const float x = c * d[0] + n * d[2];
        d[2] = -n * d[0] + c * d[2];
        d[0] = x;
        for (float &v : d) {
            v *= 1.0f - 0.08f * bump;
        }
    } else if (FlourishKind() == 1) {
        for (float &v : d) {
            v *= 1.0f - 0.22f * bump; // (a push in to about four fifths of the way)
        }
    } else {
        const float out = std::hypot(d[0], d[1], d[2]);
        const float a = 0.2f * bump, c = std::cos(a), n = std::sin(a); // (a little round as it rises)
        const float x = c * d[0] + n * d[2];

        d[2] = -n * d[0] + c * d[2];
        d[0] = x;
        d[1] += 0.25f * bump * out;
        const float now = std::hypot(d[0], d[1], d[2]);

        for (float &v : d) {
            v *= out / now;
        }
    }
    for (int i = 0; i < 3; i++) {
        eye[i] = target[i] + d[i];
    }
}

int PanTicks() {
    static const int ticks = std::max(1, TestEnvInt("DC_LOBBY_CAROUSEL_PAN_TICKS", 14));
    return ticks;
}

// The members behind: their lights' brightness and their fade, as shares of the slot's, and a silhouette's fade on top
// (one not yet in the story: all black, so it reads as a dark mass behind; 0 leaves it out)
// (DC_LOBBY_CAROUSEL_FAINT=<shade>,<fade>[,<silhouette fade>]).
void Faint(float &shade, float &fade, float &dark) {
    COOP_LOCAL_FN(test) static float s = 0.6f, f = 0.7f, d = 0.3f;
    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        if (const char *v = TestEnv("DC_LOBBY_CAROUSEL_FAINT"); v != nullptr) {
            std::sscanf(v, "%f,%f,%f", &s, &f, &d);
        }
    }
    shade = s;
    fade = f;
    dark = d;
}

// A point of member m's own space on the ring, and back.
void ToRing(int m, const float *p, float *out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);
    const float x = c * p[0] + n * p[2] + g_ring.shift[m][0];
    const float z = -n * p[0] + c * p[2] + g_ring.shift[m][1];

    out[0] = x;
    out[1] = p[1];
    out[2] = z;
}

void FromRing(int m, const float *p, float *out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);
    const float x = p[0] - g_ring.shift[m][0], z = p[2] - g_ring.shift[m][1];

    out[0] = c * x - n * z;
    out[1] = p[1];
    out[2] = n * x + c * z;
}

// Member m's own space to the ring's, as a matrix (column-major, [column][row]).
void RingMatrix(int m, sceVu0FMATRIX out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);

    std::memset(out, 0, sizeof(sceVu0FMATRIX));
    out[0][0] = c;
    out[0][2] = -n;
    out[1][1] = 1.0f;
    out[2][0] = n;
    out[2][2] = c;
    out[3][0] = g_ring.shift[m][0];
    out[3][2] = g_ring.shift[m][1];
    out[3][3] = 1.0f;
}

// Placed once an Open, by its hero shot (the pose shot, unlocked): its line of sight across the ground pointing in at the
// centre, and the point of that line nearest the member's feet (its own origin) on the ring at m x 60 degrees: the member
// stands on the ring, its shot looks through it at the ring's centre.
void Place(int m, const Shot &rest, bool say) {
    float       look_x = rest.target[0] - rest.eye[0], look_z = rest.target[2] - rest.eye[2];
    const float length = std::hypot(look_x, look_z);

    if (length > 1.0e-3f) {
        look_x /= length;
        look_z /= length;
    } else {
        look_x = 0.0f;
        look_z = -1.0f;
    }
    const float look = std::atan2(look_x, look_z);
    const float along = -(rest.eye[0] * look_x + rest.eye[2] * look_z); // (the line's point nearest the origin)
    const float anchor[2] = {rest.eye[0] + along * look_x, rest.eye[2] + along * look_z};
    const float angle = static_cast<float>(m) * kRingStep;
    const float turn = angle + 3.14159265f - look;
    const float c = std::cos(turn), n = std::sin(turn);
    const float r = RingRadius();

    g_ring.turn[m] = turn;
    g_ring.shift[m][0] = r * std::sin(angle) - (c * anchor[0] + n * anchor[1]);
    g_ring.shift[m][1] = r * std::cos(angle) - (-n * anchor[0] + c * anchor[1]);
    if (!say) {
        return;
    }
    std::fprintf(stderr, "lobby-carousel: member %d placed at %.0f degrees on a ring of %.1f, turned %.1f degrees (its shot looks in at the centre)\n", m,
                 angle * 57.29578f, r, Wrap(turn) * 57.29578f);
}

Polar PolarOf(const float *eye, const float *target, float scale, float roll) {
    Polar p;

    p.eye_angle = std::atan2(eye[0], eye[2]);
    p.eye_out = std::hypot(eye[0], eye[2]);
    p.eye_y = eye[1];
    p.target_angle = std::atan2(target[0], target[2]);
    p.target_out = std::hypot(target[0], target[2]);
    p.target_y = target[1];
    p.scale = scale;
    p.roll = roll;
    return p;
}

void FromPolar(const Polar &p, float *eye, float *target) {
    eye[0] = p.eye_out * std::sin(p.eye_angle);
    eye[1] = p.eye_y;
    eye[2] = p.eye_out * std::cos(p.eye_angle);
    target[0] = p.target_out * std::sin(p.target_angle);
    target[1] = p.target_y;
    target[2] = p.target_out * std::cos(p.target_angle);
}

Polar Between(const Polar &a, const Polar &b, float t) {
    Polar p;

    p.eye_angle = a.eye_angle + Wrap(b.eye_angle - a.eye_angle) * t;
    p.eye_out = a.eye_out + (b.eye_out - a.eye_out) * t;
    p.eye_y = a.eye_y + (b.eye_y - a.eye_y) * t;
    p.target_angle = a.target_angle + Wrap(b.target_angle - a.target_angle) * t;
    p.target_out = a.target_out + (b.target_out - a.target_out) * t;
    p.target_y = a.target_y + (b.target_y - a.target_y) * t;
    p.scale = a.scale + (b.scale - a.scale) * t;
    p.roll = a.roll + (b.roll - a.roll) * t;
    return p;
}

// A slot's draw begins: a slot not after the last one drawn starts a new frame (the lobby draws its slots in order).
void RingFrame(int slot) {
    if (slot > g_ring.last_slot) {
        g_ring.last_slot = slot;
        return;
    }
    g_ring.last_slot = slot;
    g_ring.stepped = g_ring.weapons = 0;
    g_ring.shown_last = g_ring.shown_now;
    g_ring.shown_now = 0;
    g_ring.frame++;
    g_ring.views_last = std::move(g_ring.views_now);
    g_ring.views_now.clear();
    g_ring.views_cut = false;
    const auto   now = std::chrono::steady_clock::now();
    const double gap = g_ring.frame_at.time_since_epoch().count() != 0 ? std::chrono::duration<double, std::micro>(now - g_ring.frame_at).count() : 0.0;

    g_ring.frame_at = now;
    if (g_ring.frame_slots > 0) {
        g_ring.sum_gap_us += gap;
        g_ring.max_gap_us = std::max(g_ring.max_gap_us, gap);
        g_ring.sum_us += g_ring.frame_us;
        g_ring.max_us = std::max(g_ring.max_us, g_ring.frame_us);
        g_ring.sum_models += g_ring.frame_models;
        g_ring.sum_slots += g_ring.frame_slots;
        g_ring.frames++;
    }
    g_ring.frame_us = 0.0;
    g_ring.frame_models = g_ring.frame_slots = 0;
    // DC_LOBBY_CAROUSEL_TIME=1: the models' time a frame (stepping, framing and drawing every slot's well), every 120 frames.
    if (static const bool timed = TestEnvOn("DC_LOBBY_CAROUSEL_TIME"); timed && g_ring.frames >= 120) {
        std::fprintf(stderr, "lobby-carousel: draw time %.3f ms a frame (max %.3f) over %d frames: %.1f slots, %.1f models a frame (%s); frames %.2f ms apart (max %.2f)\n",
                     g_ring.sum_us / 1000.0 / g_ring.frames, g_ring.max_us / 1000.0, g_ring.frames, (double) g_ring.sum_slots / g_ring.frames,
                     (double) g_ring.sum_models / g_ring.frames, CarouselOff() ? "each slot its member alone" : "the ring", g_ring.sum_gap_us / 1000.0 / g_ring.frames,
                     g_ring.max_gap_us / 1000.0);
        g_ring.sum_us = g_ring.max_us = g_ring.sum_gap_us = g_ring.max_gap_us = 0.0;
        g_ring.sum_models = g_ring.sum_slots = g_ring.frames = 0;
    }
}

// Member m stepped once a frame, whichever slot draws first, its listener its own shot's eye (as before); its sounds only
// when some slot is on it (a member standing behind is silent). Placed on the ring at its first step.
void StepOnce(Well &well, int m, float w, float h, float title_scale) {
    if ((g_ring.stepped & (1u << m)) != 0) {
        return;
    }
    g_ring.stepped |= 1u << m;
    const Shot shot = ShotOf(well, m, w, h, title_scale, true);
    const bool heard = ((g_ring.shown_now | g_ring.shown_last) & (1u << m)) != 0;

    Step(well, shot.eye, heard);
    // (placed again each of its first steps while its pose and the camera's follow settle, then fixed: a member running
    // locked keeps its place on the ring)
    if (g_ring.placings[m] < kPlacings) {
        g_ring.placings[m]++;
        Place(m, ShotOf(well, m, w, h, title_scale, false, true), g_ring.placings[m] == kPlacings);
    }
}

// coop-pt6roulette (Jep's playtest 6, 12-02: "when rotating from ungaga to ruby ... xiaos model flashing over the closer models
// during the rotation, this happens on every rotation very very briefly"; and player 1's card flickering black hovering Ruby): a
// window between ticks shows each tick's list interpolated from the last one's, and the renderer paired a tick's cameras (its distinct
// views, in the order first drawn with) with the last tick's BY INDEX. Every member a card draws has a view of its own (the card's
// camera turned by the member's ring place), drawn far first, so when the order changed (members passing in depth in a pan or an
// idle sway, a member eased in or out, a second card's) a member's camera was paired with another member's: the frames between those
// ticks drew it through a view half way to another place on the ring, huge and near (Xiao over the nearer members; a member's back
// filling Ruby's card dark). Headless runs present each tick as it is, so only an interpolating window showed it. Class: views
// whose order is not the same tick to tick (the lobby's alone: the game's own cameras draw in a fixed order). Each view a card sets
// now carries its own key (the card and the member: gfx::SetCameraKey, Kazarov recipes K011/K014/K015/K019), and the renderer pairs a
// keyed camera with the last tick's camera of its key: every frame between ticks sees each member through its own camera half way,
// whatever the order (no cut: the pan as smooth as any other camera). The keys end with the card's draw (Draw). The trace notes each
// frame whose views came in another order than the last one's. DC_LOBBY_MODELS_MUTATE=camera_reorder (twin): no keys, the cameras
// paired by their order, as before.
constexpr gfx::InterpKey kLobbyCameraKey = 0x4C4F424200000000ull; // ("LOBB": the lobby's cards; + slot x 8 + member + 1)

void ViewSet(sceVu0FMATRIX view, float *eye, int slot, int member) {
    static const bool reorder = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "camera_reorder");

    if (slot >= 0) {
        const std::size_t i = g_ring.views_now.size();
        const int         id = slot * 8 + member;

        g_ring.views_now.push_back(id);
        if (!g_ring.views_cut && (i >= g_ring.views_last.size() || g_ring.views_last[i] != id)) {
            g_ring.views_cut = true;
            if (static const bool trace = TestEnvOn("DC_LOBBY_CAROUSEL_TRACE"); trace) {
                std::fprintf(stderr, "lobby-carousel: frame %ld's views reordered at %zu (slot %d member %d)%s\n", g_ring.frame, i, slot + 1, member,
                             reorder ? " (camera_reorder: paired by their order)" : ": paired by their keys");
            }
        }
    }
    gfx::SetCameraKey(slot >= 0 && !reorder ? kLobbyCameraKey + static_cast<gfx::InterpKey>(slot * 8 + member + 1) : 0);
    MGPortSetViewMatrixNoCut(view, eye);
}

// coop-pt4carousel: how much a member seen at o (its half reach on the card ho) hides one seen at s (hs, height tall): the share of the
// smaller one's box the two cover together on the card, across times up, eased, times how far it stands nearer than that one's centre
// (eased over that one's reach, 0.35 of its height). 0 beside it or behind it, 1 well in front and over it; smooth in both.
float Hides(const float *o, const float *ho, const float *s, const float *hs, float height, float scale) {
    const float at_s = scale / s[2], at_o = scale / o[2];
    const float across = std::clamp((hs[0] + ho[0] - std::fabs(o[0] * at_o - s[0] * at_s)) / (2.0f * std::min(hs[0], ho[0])), 0.0f, 1.0f);
    const float up = std::clamp((hs[1] + ho[1] - std::fabs(o[1] * at_o - s[1] * at_s)) / (2.0f * std::min(hs[1], ho[1])), 0.0f, 1.0f);
    return Smooth(across * up) * Smooth((s[2] - o[2]) / (0.35f * height));
}

} // namespace

void Draw(int member, float x, float y, float w, float h, int alpha, bool step, int slot) {
    Well *found = Find(member);

    if (found == nullptr || w < 4.0f || h < 4.0f) {
        return;
    }

    Well &well = *found;

    // The rect in the renderer's logical frame (the title's 448 rows are centred in it, as its MENU_Y lowers them).
    const gfx::LogicalRect            rect = {x, y + (SCREEN_HEIGHT - 448) / 2.0f, w, h};
    const RenderInfo                  saved_info = mgRenderInfo;
    const dc::render::MGPortRegisters saved_registers = dc::render::MGPortCurrent();
    const float                       side = Det3(saved_info.view) < 0.0f ? -1.0f : 1.0f;
    const float                       title_scale = saved_info.scale[0] > 1.0f ? saved_info.scale[0] : 512.0f;
    const auto                        began = std::chrono::steady_clock::now();
    const bool                        ring = slot >= 0 && slot < kRingSlots && !CarouselOff();

    if (slot >= 0) {
        RingFrame(slot);
        g_ring.frame_slots++;
    }
    g_skin_slot = slot;
    struct SkinSlotEnd {
        ~SkinSlotEnd() { g_skin_slot = -1; }
    } skin_slot_end;

    if (!ring) {
        // Each slot its member alone, in its own space (the demo, the sheet, the twin).
        const Shot shot = ShotOf(well, member, w, h, title_scale, step);

        // (a second draw of the member this frame, in another player's slot: drawn as it stands, not stepped again)
        if (step) {
            Step(well, shot.eye, true);
        }
        SayFirstDraw(member, rect, shot, well.height, saved_info.near[2]);

        sceVu0FMATRIX view;

        LookAt(view, shot.eye, shot.target, side, shot.roll);
        OpenWell(rect, shot.scale);
        ViewSet(view, const_cast<float *>(shot.eye), slot, member);
        DrawBody(well, member, view, shot.eye, rect, shot.scale, alpha, well.shade, step, true);
        BoneTrace(well, member, slot >= 0 ? g_ring.frame : -1);
        g_ring.frame_models++;
    } else {
        g_ring.shown_now |= 1u << member;
        // Every loaded member stepped and placed while the ring settles (its first kPlacings frames); then the slot's own
        // member, and each other one as a well first draws it this frame (a member no well shows is not stepped).
        for (int m = 0; m < kMembers; m++) {
            if (Well *other = Find(m); other != nullptr && g_ring.placings[m] < kPlacings) {
                StepOnce(*other, m, w, h, title_scale);
            }
        }
        StepOnce(well, member, w, h, title_scale);
        // The slot's member's own shot this frame, on the ring.
        const Shot live = ShotOf(well, member, w, h, title_scale, false);
        float      eye[4] = {0.0f, 0.0f, 0.0f, 1.0f}, target[3];

        ToRing(member, live.eye, eye);
        ToRing(member, live.target, target);
        SayFirstDraw(member, rect, live, well.height, saved_info.near[2]);

        // The pan: a new member for the slot sets out from where its camera is (mid-pan too) to the new one's live shot.
        // DC_LOBBY_MODELS_MUTATE=pan_snap (the pan's twin): the camera jumps to the new member.
        static const bool snap = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "pan_snap");
        Pan              &pan = g_ring.pans[slot];
        const Polar       at = PolarOf(eye, target, live.scale, live.roll);

        if (pan.to != member) {
            const bool mid = pan.active;

            if (pan.to >= 0 && !snap) {
                pan.start = pan.now;
                pan.active = true;
                pan.tick = 0;
                std::fprintf(stderr, "lobby-carousel: slot %d pans from member %d to %d (%.1f degrees round%s)\n", slot + 1, pan.to, member,
                             Wrap(at.target_angle - pan.start.target_angle) * 57.29578f, mid ? ", pressed mid-pan: on from where the camera is" : "");
            } else {
                pan.active = false;
            }
            pan.from = pan.to;
            pan.to = member;
            pan.was_locked = well.locked; // (a slot come round to a member already locked: no flourish)
        }
        if (well.locked && !pan.was_locked && FlourishKind() >= 0 && pan.flourish < 0) {
            pan.flourish = 0;
            std::fprintf(stderr, "lobby-carousel: slot %d flourishes on member %d's lock-in (%d ticks)\n", slot + 1, member, FlourishTicks());
        }
        pan.was_locked = well.locked;
        Polar cam = at;

        if (pan.active) {
            pan.tick++;
            if (pan.tick >= PanTicks()) {
                pan.active = false;
                // (the eye and target in the member's own space against its own shot's: the pose shot exactly, off by rounding only)
                float own_eye[3], own_target[3], off = 0.0f;

                FromRing(member, eye, own_eye);
                FromRing(member, target, own_target);
                for (int i = 0; i < 3; i++) {
                    off = std::max({off, std::fabs(own_eye[i] - live.eye[i]), std::fabs(own_target[i] - live.target[i])});
                }
                std::fprintf(stderr, "lobby-carousel: slot %d on member %d after %d ticks: its pose shot, eye (%.3f %.3f %.3f) target (%.3f %.3f %.3f) lens %.1f, off its own by %.5f\n",
                             slot + 1, member, pan.tick, own_eye[0], own_eye[1], own_eye[2], own_target[0], own_target[1], own_target[2], cam.scale, off);
            } else {
                cam = Between(pan.start, at, Smooth(static_cast<float>(pan.tick) / static_cast<float>(PanTicks())));
                FromPolar(cam, eye, target);
            }
        }
        pan.now = cam;

        if (pan.flourish >= 0) {
            pan.flourish++;
            if (pan.flourish >= FlourishTicks()) {
                pan.flourish = -1;
            } else {
                Flourish(static_cast<float>(pan.flourish) / static_cast<float>(FlourishTicks()), eye, target, cam.roll);
            }
        }

        sceVu0FMATRIX view;

        LookAt(view, eye, target, side, cam.roll);
        OpenWell(rect, cam.scale);

        // The members to draw: the slot's own, and each other one at its strength on the card (below); far ones first. Each one's
        // weight: 1 where the camera's target is on it, 0 a place round (60 degrees) on.
        // coop-pt4carousel (Jep's playtest 4, 12-02: "they still flicker when you're moving between characters"; "when Ungaga is
        // hovered, you can't see the other characters behind him"): a member's strength, 1 whole .. 0 left out, follows the camera
        // and the poses smoothly, never cut on one frame. The well's scissor clips each member to the card exactly (one off it draws
        // nothing), so being outside the well takes no test of its own; and a member fades out only where it would hide the slot's
        // member: as it stands nearer than his centre (by up to his own reach) and covers him on the card. Before, a member was cut
        // outright when a reach guessed from its height put it outside the well (arms, a weapon or a big body still in the card), or
        // when its centre stood nearer than the camera's target point by any amount: a target and a centre lie off the member's ring
        // place (Ungaga's shot looks at a point 7 behind him), so his neighbours level beside him were cut, and a member crossing
        // either line in a pan, an idle sway or the pan's last frame (the member left lost its pass then) blinked out and back.
        // DC_LOBBY_MODELS_MUTATE=cut_cull (the twin): the cuts as before.
        static const bool cut = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "cut_cull");
        struct Drawn {
            int   m;
            float depth;
            float weight;
            float strength;
        } drawn[kMembers];
        int         count = 0;
        const float target_depth = view[0][2] * target[0] + view[1][2] * target[1] + view[2][2] * target[2] + view[3][2];
        float       seen[kMembers][3] = {}, half[kMembers][2] = {}; // (each one's centre seen, its half reach across and up on the card)
        bool        inside[kMembers] = {};                              // (its reach into the card: the trace's)

        for (int m = 0; m < kMembers; m++) {
            if (Well *other = Find(m); other != nullptr) {
                float centre[3];

                ToRing(m, other->centre, centre);
                for (int r = 0; r < 3; r++) {
                    seen[m][r] = view[0][r] * centre[0] + view[1][r] * centre[1] + view[2][r] * centre[2] + view[3][r];
                }
                // (a member's reach about its centre: half its height up and down, a third across for arms and a weapon)
                const float at = cam.scale / std::max(seen[m][2], 1.0f);
                half[m][0] = 0.35f * other->height * at;
                half[m][1] = 0.6f * other->height * at;
                inside[m] = seen[m][2] > 1.0f && std::fabs(seen[m][0]) * at - half[m][0] < 0.5f * w && std::fabs(seen[m][1]) * at - half[m][1] < 0.5f * h;
            }
        }
        float looked[kMembers] = {}, looked_sum = 0.0f; // (each member's share of the camera's look: its weight, below)

        for (int m = 0; m < kMembers; m++) {
            if (Find(m) != nullptr) {
                looked[m] = Smooth(1.0f - std::fabs(Wrap(static_cast<float>(m) * kRingStep - cam.target_angle)) / kRingStep);
                looked_sum += looked[m];
            }
        }
        looked_sum = std::max(looked_sum, 1.0e-6f);
        for (int m = 0; m < kMembers; m++) {
            Well *other = Find(m);

            if (other == nullptr) {
                continue;
            }
            const float weight = Smooth(1.0f - std::fabs(Wrap(static_cast<float>(m) * kRingStep - cam.target_angle)) / kRingStep);
            float       strength = 1.0f;

            if (cut && m != member && !(pan.active && m == pan.from)) {
                const float reach_x = 0.35f * other->height, reach_y = 0.6f * other->height;

                if (seen[m][2] <= target_depth || seen[m][2] <= 1.0f) {
                    continue; // (in front of the slot's member, or behind the eye)
                }
                if ((std::fabs(seen[m][0]) - reach_x) * cam.scale / seen[m][2] > 0.5f * w || (std::fabs(seen[m][1]) - reach_y) * cam.scale / seen[m][2] > 0.5f * h) {
                    continue; // (outside the well)
                }
            } else if (!cut) {
                if (seen[m][2] <= 1.0f) {
                    continue; // (behind the eye: the camera stands outside the ring, so none is)
                }
                // (how much it hides each member the camera looks at, by that one's share of the look: on the slot's member at rest;
                // the one left and the one come to, eased over, through a pan: no one judged anew on a press's frame)
                // coop-lobbycards4 (the README lobby clip, 12-03: Toan, locked in, see-through through his combo's last hits): a hit carries
                // him off his place on the ring, the camera after him, so it looked partly at his neighbours' places and he faded for
                // hiding them, though a lock takes everyone else off its card. One counts only by how much of it this card shows (as
                // `dark` below). DC_LOBBY_MODELS_MUTATE=hides_unshown (twin): whole, as before.
                static const bool unshown = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "hides_unshown");
                for (int j = 0; j < kMembers; j++) {
                    if (j != m && looked[j] > 0.0f && seen[j][2] > 1.0f) {
                        const float shown = unshown || j == member ? 1.0f : (1.0f - well.eased) * (1.0f - Find(j)->eased);

                        strength -= shown * looked[j] / looked_sum * Hides(seen[m], half[m], seen[j], half[j], Find(j)->height, cam.scale);
                    }
                }
                strength = std::max(strength, 0.0f);
            }
            drawn[count++] = {m, seen[m][2], m == member && !pan.active ? 1.0f : weight, strength};
        }
        std::sort(drawn, drawn + count, [](const Drawn &a, const Drawn &b) { return a.depth > b.depth; });

        float faint_shade, faint_fade, faint_dark;

        Faint(faint_shade, faint_fade, faint_dark);
        char  list[64] = "";
        int   used = 0;
        float strengths[kMembers] = {}; // (each one's share of the slot's alpha as drawn: the trace's)

        for (int i = 0; i < count; i++) {
            const int     m = drawn[i].m;
            Well         &body = *Find(m);
            const float   k = drawn[i].weight;
            sceVu0FMATRIX place, seen_from;
            float         own_eye[3];
            StepOnce(body, m, w, h, title_scale);
            const bool    weapon = (g_ring.weapons & (1u << m)) == 0;

            g_ring.weapons |= 1u << m;
            RingMatrix(m, place);
            Mul(seen_from, view, place);
            FromRing(m, eye, own_eye);
            ViewSet(seen_from, own_eye, slot, m);
            // (Jep 11-21: nobody behind a locked-in card, silhouettes or not: each other member eased out with the lock's camera
            // move, back in with the unlock's. DC_LOBBY_MODELS_MUTATE=locked_others, the twin: they stay)
            static const bool kept = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "locked_others");
            // coop-lobbytaken (Jep, the v0.3 lobby clip 11-28: player 1 locked Toan in, and Toan, run and swung by him, still stood in
            // player 2's card behind Ungaga): a member locked in is its player's, out of every other card's ring, eased out with its own
            // lock's camera move (its well.eased), back in with its unlock; on its own card as before. DC_LOBBY_MODELS_MUTATE=taken_others
            // (the twin): it stays.
            static const bool taken_kept = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "taken_others");
            const float   dark = (body.silhouette ? faint_dark + (1.0f - faint_dark) * k : 1.0f) * (kept || m == member ? 1.0f : 1.0f - well.eased) *
                               (taken_kept || m == member ? 1.0f : 1.0f - body.eased);

            const float strong = (faint_fade + (1.0f - faint_fade) * k) * dark * drawn[i].strength;

            if (strong <= 0.0f) {
                continue; // (a silhouette behind, or one covering the slot's member, left out)
            }
            strengths[m] = strong;
            DrawBody(body, m, seen_from, own_eye, rect, cam.scale, (int) ((float) alpha * strong),
                     well.shade * (faint_shade + (1.0f - faint_shade) * k), weapon, m == member);
            if (m == member) {
                BoneTrace(body, m, g_ring.frame);
            }
            used += std::snprintf(list + used, sizeof list - used, "%s%d", used > 0 ? "," : "", m);
            g_ring.frame_models++;
        }

        // DC_LOBBY_CAROUSEL_TRACE=1 (tests): the slot's camera each frame: its member, the ring angle its target stands at
        // (a member's place: m x 60), the eye's angle, distance out and height, the lens, the members drawn far to near.
        // (strengths: each member's share as drawn, 0 left out, and '+' where its reach comes into the card)
        if (static const bool trace = TestEnvOn("DC_LOBBY_CAROUSEL_TRACE"); trace) {
            char shown[96] = "";
            // (its highest frame over its centre, on the card: 1 its edge up, +-1 its sides)
            const float crown[3] = {well.centre[0], well.top, well.centre[2]};
            float       on_ring[3], at_eye[3];

            ToRing(member, crown, on_ring);
            for (int r = 0; r < 3; r++) {
                at_eye[r] = view[0][r] * on_ring[0] + view[1][r] * on_ring[1] + view[2][r] * on_ring[2] + view[3][r];
            }
            const float to_card = cam.scale / std::max(at_eye[2], 1.0f);
            for (int m = 0, at = 0; m < kMembers; m++) {
                at += std::snprintf(shown + at, sizeof shown - at, "%s%.2f%s", m > 0 ? "," : "", strengths[m], inside[m] ? "+" : "");
            }
            std::fprintf(stderr, "lobby-carousel: slot %d frame %ld member %d pan %d/%d target at %.2f eye at %.2f out %.2f y %.2f lens %.1f drawn %s flourish %d eye (%.3f %.3f %.3f) target (%.3f %.3f %.3f) roll %.3f strengths %s top %.2f side %.2f\n", slot + 1,
                         g_ring.frame, member, pan.active ? pan.tick : 0, PanTicks(), Wrap(cam.target_angle) * 57.29578f, Wrap(cam.eye_angle) * 57.29578f,
                         cam.eye_out, cam.eye_y, cam.scale, list, pan.flourish, eye[0], eye[1], eye[2], target[0], target[1], target[2], cam.roll, shown,
                         -at_eye[1] * to_card / (0.5f * h), at_eye[0] * to_card / (0.5f * w));
        }
    }

    gfx::SetCameraKey(0); // (coop-pt6roulette: the card's camera keys end with its draw)
    MGPortSetViewMatrixNoCut(const_cast<RenderInfo &>(saved_info).view, const_cast<RenderInfo &>(saved_info).view_position);
    mgRenderInfo = saved_info;
    dc::render::MGPortCurrent() = saved_registers;
    if (slot >= 0) {
        g_ring.frame_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
    }
}

// ---- The dev hook ------------------------------------------------------------------------------------------------------

namespace {

// The demo's wells: the lobby's own (coop-lobby: 84-wide columns, 68 x 150 wells), six across.
constexpr int kDemoW = 68, kDemoH = 150, kDemoPitch = 96, kDemoLeft = 46;

struct Demo {
    bool opened = false;
    int  tick = 0;
} g_lobby_models_demo;
COOP_LOCAL(g_lobby_models_demo, "this copy's lobby models (presentation)");

} // namespace

// DC_LOBBY_MODELS_SHEET=<member>:<dir> (dev looks: finding a pose, Jep 2026-10-31): one member's every motion, a page each,
// the same model drawn in six wells at 0, 20 ... 100% of it, 24 ticks a page in the log's order (<dir> is only logged).
bool SheetDraw(int fade) {
    static const char *spec = TestEnv("DC_LOBBY_MODELS_SHEET");
    COOP_LOCAL_FN(test) static int         member = -1, motion = -1, tick = 0;
    COOP_LOCAL_FN(test) static char        dir[400];

    if (spec == nullptr) {
        return false;
    }
    if (member < 0) {
        if (std::sscanf(spec, "%d:%399[^\n]", &member, dir) != 2 || member < 0 || member >= kMembers) {
            spec = nullptr;
            return false;
        }
        Open(&member, 1);
        std::fprintf(stderr, "lobby-models: sheet of member %d to %s\n", member, dir);
    }

    Well *well = Find(member);

    if (well == nullptr) {
        return true;
    }
    // A page: 24 ticks (the motion blended in), its frame taken on the 22nd (the frame before is whole).
    if (motion < 0 || ++tick >= 24) {
        tick = 0;
        do {
            motion++;
        } while (motion < 96 && !HasMotion(*well, motion));
        if (motion >= 96) {
            std::fprintf(stderr, "lobby-models: sheet done\n");
            spec = nullptr;
            return true;
        }
        const MOTION_INFO &info = well->body->motion_type.motion_info[motion];
        std::fprintf(stderr, "lobby-models: sheet motion %d: frames %d to %d\n", motion, info.start, info.end);
        // The frames: netplay's series (DC_COOP_TEST_SHOT_SERIES=<dir>:22:<to>:24, _MARK=1) counted from here, one a page on
        // its 22nd tick (a frame cannot be read back from inside the draw).
        if (COOP_LOCAL_FN(test) static bool marked = false; !marked) {
            marked = true;
            NetplayTestSeriesMark();
        }
    }
    for (int cell = 0; cell < 6; cell++) {
        g_hero[member].motion = motion;
        g_hero[member].at = (float) cell / 5.0f;
        g_hero[member].aims = nullptr; // (the motions as they are)
        g_hero[member].orb = 0.0f;
        well->followed = false; // each cell framed on its own pose at once
        Draw(member, (float) (kDemoLeft + kDemoPitch * cell), 40.0f, (float) kDemoW, (float) kDemoH, fade);
    }
    return true;
}

// coop-lobbycards3 (Jep 12-03, after the card sheets: "You can still see the multiplayer menu over Goro's portrait"): the title's
// Multi-player submenu drew its rows after the demo's wells (TitleMpDraw drew the demo first), so HOST and JOIN lay over the third
// well, Goro's, in every still and sheet; the real lobby (host, guest, in game) covers the menu with its own screen. Now a demo that
// drew says so and the submenu draws no rows under it, nor the title its hand (TitleMpCovered), as under the lobby.
// DC_LOBBY_MODELS_MUTATE=demo_under_rows (twin): the rows and the hand drawn over the wells, as before.
bool DemoDraw(int fade) {
    static const char *mode = TestEnv("DC_LOBBY_MODELS_DEMO");
    static const bool  under_rows = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "demo_under_rows");

    if (SheetDraw(fade)) {
        return !under_rows;
    }
    if (mode == nullptr || mode[0] == '0') {
        return false;
    }

    Demo &demo = g_lobby_models_demo;

    if (!demo.opened) {
        static const int members[kMembers] = {0, 1, 2, 3, 4, 5};

        demo.opened = true;
        demo.tick = 0;
        Open(members, kMembers);
        // =well: as the lobby on a fresh save, Goro on not yet reached (silhouettes).
        for (int member = 2; member < kMembers && std::strcmp(mode, "well") == 0; member++) {
            SetSilhouette(member, true);
        }
        // DC_LOBBY_MODELS_DIM=<shade> (dev looks): every member but Ruby (3) drawn at that brightness, as unselected cards.
        if (const char *shade = TestEnv("DC_LOBBY_MODELS_DIM"); shade != nullptr) {
            for (int member = 0; member < kMembers; member++) {
                SetShade(member, member == 3 ? 1.0f : static_cast<float>(std::atof(shade)));
            }
        }
        std::fprintf(stderr, "lobby-models: demo (%s) on the title menu\n", mode);
        NetplayTestSeriesMark(); // (dev looks: DC_COOP_TEST_SHOT_SERIES with _MARK=1 counts the demo's ticks from here)
    }

    // Each well in turn, six seconds each: locked, run round a circle with three swings, unlocked at 4.5 s.
    if (std::strcmp(mode, "idle") != 0 && std::strcmp(mode, "lobby") != 0) { // (lobby: idle too)
        const int member = (demo.tick / 360) % kMembers;
        const int t = demo.tick % 360;

        if (t == 0) {
            SetLocked(member, true);
        } else if (t == 270) {
            SetLocked(member, false);
        } else if (t > 30 && t < 270) {
            const float angle = (float) (t - 30) * 0.03f;
            // a string of four presses 12 ticks apart (the combo), then single swings
            const bool  swing = (t >= 120 && t < 168 && (t - 120) % 12 < 4) || (t >= 190 && t < 194) || (t >= 236 && t < 240);
            const bool  still = t >= 200 && t < 230; // a moment at rest: the run blends back to idle

            Drive(member, still || swing ? 0.0f : std::sin(angle), still || swing ? 0.0f : -std::cos(angle), swing);
        }
    }
    demo.tick++;

    // DC_LOBBY_MODELS_FACE_SCAN=<member> (dev looks: finding a wink on a face sheet): its face animation's first record held
    // and moved over the sheet's eye strips, 128x50 each (4 across from x 0, 7 down from y 34), one a page of 24 ticks.
    // DC_LOBBY_MODELS_FACE_EYES=<member>:<x>,<y>: held on that one strip (e228c05a's wink: 128,34).
    COOP_LOCAL_FN(test) static int eyes_member = -1, eyes_x = 0, eyes_y = 0;

    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        if (const char *eyes = TestEnv("DC_LOBBY_MODELS_FACE_EYES"); eyes != nullptr && std::sscanf(eyes, "%d:%d,%d", &eyes_member, &eyes_x, &eyes_y) != 3) {
            eyes_member = -1;
        }
    }
    if (static const int scan = TestEnvInt("DC_LOBBY_MODELS_FACE_SCAN", eyes_member); scan >= 0) {
        const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[scan].face);

        if (Well *well = Find(scan); well != nullptr && face >= 0) {
            if (CTexAnimeData *record = well->body->tex_anime.first[face]; record != nullptr) {
                const int page = std::min(demo.tick / 24, 27);

                record->duration = -1;
                record->next = nullptr;
                record->source_x = (short) (eyes_member >= 0 ? eyes_x : 128 * (page % 4));
                record->source_y = (short) (eyes_member >= 0 ? eyes_y : 34 + 50 * (page / 4));
                well->body->tex_anime.current[face] = record;
                if (demo.tick % 24 == 0) {
                    std::fprintf(stderr, "lobby-models: face scan page %d: eyes from (%d %d)\n", page, record->source_x, record->source_y);
                }
            }
        }
    }

    // DC_LOBBY_MODELS_DEMO=lobby: the wells exactly where coop-lobby's cards put them (columns 88 apart from 60, each
    // well 8 in and 30 down a board at 136 in the 480-row frame), lit as the lobby lights them, for a look inside its frame.
    static const bool lobby = std::strcmp(mode, "lobby") == 0;
    const int         left = lobby ? 68 : kDemoLeft, pitch = lobby ? 88 : kDemoPitch, top = lobby ? 150 : 40;

    if (lobby) {
        coop::lobby::DemoWellsDrawn(); // (coop-lobbycards3 test hook DC_LOBBY_TEST_WELLS: the rows drawn after them, against them)
    }

    for (int member = 0; member < kMembers; member++) {
        // DC_LOBBY_MODELS_DEMO=well (and lobby): the lobby's lit well behind each (coop-lobby's gradient), drawn first.
        if (static const bool well = std::strcmp(mode, "well") == 0 || lobby; well) {
            spRGBA top_colour = {58, 70, 96, (unsigned char) std::clamp(fade, 0, 128)};
            spRGBA bottom_colour = {14, 17, 28, (unsigned char) std::clamp(fade, 0, 128)};

            set2DSpriteC4(Vif1Packet, CRect_i_(left + pitch * member, top + (SCREEN_HEIGHT - 448) / 2, kDemoW, kDemoH), &top_colour, &top_colour,
                          &bottom_colour, &bottom_colour);
        }
        Draw(member, (float) (left + pitch * member), (float) top, (float) kDemoW, (float) kDemoH, fade);
    }
    return !under_rows;
}

void DemoClose() {
    if (g_lobby_models_demo.opened) {
        g_lobby_models_demo.opened = false;
        Close();
    }
}

} // namespace coop::lobbymodels
