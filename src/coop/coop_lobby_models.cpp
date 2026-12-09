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

#include "coop/coop_lobby_models_pose.ipp" // (poses, blends and loading)
#include "coop/coop_lobby_models_open.ipp" // (opening and drawing a well)
#include "coop/coop_lobby_models_carousel.ipp" // (the carousel and the dev hook)
    }
}

} // namespace coop::lobbymodels
