// coop-six5 U6 (Jep 11-22, his pick A2 of debug/notes/u6-hud-mockup-v2.html): the other players in one column under this player's own status,
// in player order. A player in this player's own area (together in the lockstep, on its floor, or outdoors in its town; the same room) shows
// a life bar; anyone elsewhere their place in the game's own short words (a dungeon floor as the dungeon's own floor list names it: "B5",
// "Territory 3", ...; a town or a house by its name). A down player keeps their row: retail's own bar at 0 (empty, 0/most, the heart). A
// status shows in the heart's place (Jep 11-23, his pick B5). The where-is list's box goes away: its places are these rows.
// Retail's own HUD is left where it is (the status top left, the minimap top right, the weapon panel bottom left): the column sits under
// the status and ends above the weapon panel. Written by Jep.
//
// DC_COOP_MUTATE=hud_rows_off (twin): the other player's full bar and the where-is box, as before.
// Test hooks: DC_COOP_TEST_PARTYHUD=1 says the rows by numbers every 30 draws ("coop-partyhud: ..."); DC_COOP_TEST_PARTY=<spec> gives the
// players past the copies of a run their places and life (a run has three copies at most; the rows are drawn from it as from the real
// table): "4:town:0;5:dun:0:4;6:here:0:down" (player:here[:life percent][:down] | town:map[:room, its number or its name: i01h06] |
// dun:map:floor; any player but this copy's own); and
// DC_COOP_TEST_PARTYHUD_SHOT=DIR:TICK writes this copy's frame at link tick TICK to DIR/partyhud-p<N>.png.
#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_camera.hpp" // coop-onepath S5: BesidePlayer
#include "coop/coop_members.hpp"
#include "coop/coop_party.hpp"
#include "coop/coop_player.hpp" // R3 S11: ResidentPlayer
#include "coop/coop_partyhud.hpp"
#include "coop/coop_split.hpp"
#include "coop/coop_town.hpp" // TownPartnerShown
#include "coop/coop_wheel.hpp"
#include "coop/coop_whereis.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "gfx/gfx.hpp" // coop-partyanchor: the rows' edge anchor

#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "dataread.hpp"
#include "dun/gameloop.hpp"
#include "menu_draw.hpp"
#include "mglib.hpp"
#include "rect.hpp"
#include "savedata.hpp"
#include "snd.hpp" // set2DSprite, set2DSpriteC4
#include "shot_freefuncs.hpp"
#include "text/caption_text.hpp"

#include "texture.hpp"
#include "userstatus.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

const char *CoopDrawStatusIconOf(unsigned ailments, float x, float top, float size); // coop_hud.cpp (the old HUD's small status icons)

namespace dc::game {
extern s32 mode;
} // namespace dc::game

namespace coop {
namespace {

// The column's layout, in the HUD's 640 by 448 places (Jep 11-22): every row the same height, whatever it holds. A row: the member's face
// at the left; beside it, its own two lines: the player's profile name above, and below it retail's own life row (topStatusInfo's: the
// heart, the bar of cells whose number grows with the most life, its fill in the status palette's colours, the life and most life in
// its digits), drawn at kScale of its size and lined up at one x for every row, or the place in words. Nothing passes the right edge
// of this player's own status block (its life and weapon rows, by retail's own lengths: OwnStatusRight): the bars' length is scaled
// down alike for every row when the longest would pass it, the names and places squeezed to it.
constexpr int   kLeft = 16;     // (Jep 11-22) halfway through the own block's portrait (x 1, 30 wide), so the rows start left of retail's 0x20
constexpr int   kRowH = 24;     // a row's height
// (Jep 11-22) the game's most life a row is laid out for: 180, Ungaga's. Max life starts at CDngStatusData::Initialize's 70, 60, 100,
// 90, 110, 100 and only the Fruit of Eden raises it (menu_misc.cpp), refused at and clamped to {170, 140, 170, 140, 180, 160}; nothing
// else of the game writes it. However many fruits the random sources give, no member passes its limit.
constexpr int   kMostLife = 180;
constexpr int   kPitch = 28;    // from a row's top to the next's
constexpr int   kFace = 22;     // the member's face, square
constexpr int   kText = kFace + 4; // the name, the bar line and the place: their left, from kLeft (one column for every row)
constexpr float kNameTop = 0.0f, kNameCap = 8.0f;
// (Jep 11-22) a place too long for its room ("Sun & Moon Temple Level 18") wraps: the dungeon on one line, its floor under it, the row's
// three lines smaller so it stays kRowH tall as every row
constexpr float kWrapCap = 6.5f, kWrapTop1 = 8.0f, kWrapTop2 = 16.0f;
constexpr int   kBarTop = 11;   // the bar line's top in the row
constexpr float kScale = 0.75f; // retail's life row (16 tall) at 12
constexpr float kPlaceCap = 8.5f;
// (Jep 11-23, his pick: B5 at 1.85 px cells, the rows as wide as before) a bar's cell kCellW wide in the HUD's places (retail's 4 at kScale
// would be 3), so the game's most life, 180/180 with its numbers, grows whole and ends at the own status's edge (34 cells).
// DC_COOP_MUTATE=partyrows_cells_three (twin): 3 wide, the most capped at 21 cells (109 most life), as before.
constexpr float kCellW = 1.85f;

struct Row {
    int   player = 0;
    int   member = -1;
    bool  bar = false;
    int   life = 0, max = 1;
    bool  down = false;
    int   ailments = 0; // its member's (CUserStatus::ailments), or a test player's
    char  place[64] = "";
    int   split = 0; // a dungeon's place: its name's length in place (where it wraps, the floor on the second line)
    float dim = 1.0f;
};

// ---- the test's players past the run's copies (DC_COOP_TEST_PARTY) ----
struct TestPlayer {
    bool        set = false;
    Where       where{};
    bool        here = false;
    int         life_pct = 100;
    int         max = 0; // its most life (":max=N"), 0 its body's
    bool        down = false;
    int         ailments = 0; // (":ail=freeze|stamina|poison|curse|goo")
    std::string name;    // its profile name (":name=X", last in the spec), "" none
};
TestPlayer g_test[kMaxPlayers + 1];
COOP_LOCAL(g_test, "a test's hook or line (this copy's)");
bool       g_test_read = false;
COOP_LOCAL(g_test_read, "a test's hook or line (this copy's)");

void ReadTest() {
    if (g_test_read) {
        return;
    }
    g_test_read = true;
    // (DC_COOP_TEST_FLOORWORDS=1: every dungeon's floor labels, its first, fifth and last floor, once: the notes' and the test's table)
    if (TestEnv("DC_COOP_TEST_FLOORWORDS") != nullptr) {
        static const int kLast[7] = {15, 17, 18, 18, 15, 25, 100};

        for (int d = 0; d < 7; d++) {
            char first[64], fifth[64], last[64];

            FloorWords(d, 0, first, sizeof first);
            FloorWords(d, 4, fifth, sizeof fifth);
            FloorWords(d, kLast[d] - 1, last, sizeof last);
            std::fprintf(stderr, "coop-partyhud: dungeon %d floors: '%s', '%s', last '%s'\n", d, first, fifth, last);
        }
        WhereHousesForTest();
    }
    const char *spec = TestEnv("DC_COOP_TEST_PARTY");

    for (const char *at = spec; at != nullptr && *at != 0;) {
        const char *end = std::strchr(at, ';');
        std::string one = end != nullptr ? std::string(at, end) : std::string(at);
        int         p = 0, a = 0, b = 0;
        char        kind[8] = "";

        at = end != nullptr ? end + 1 : nullptr;
        if (std::sscanf(one.c_str(), "%d:%7[a-z]", &p, kind) != 2 || (p = TestSeatOf(p)) < 1 || p > kMaxPlayers) {
            continue;
        }
        TestPlayer &t = g_test[p];

        if (const std::size_t at_name = one.find(":name="); at_name != std::string::npos) {
            t.name = one.substr(at_name + 6);
            one.erase(at_name);
        }
        if (const std::size_t at_max = one.find(":max="); at_max != std::string::npos) {
            t.max = std::atoi(one.c_str() + at_max + 5);
        }
        if (const std::size_t at_ail = one.find(":ail="); at_ail != std::string::npos) {
            const std::string ail = one.substr(at_ail + 5, one.find(':', at_ail + 5) - (at_ail + 5));

            t.ailments = ail == "freeze" ? AILMENT_FREEZE : ail == "stamina" ? AILMENT_STAMINA : ail == "poison" ? AILMENT_POISON :
                         ail == "curse"  ? AILMENT_CURSE  : ail == "goo"     ? AILMENT_GOO     : 0;
        }
        const char *rest = std::strchr(std::strchr(one.c_str(), ':') + 1, ':');

        t.set = true;
        if (std::strcmp(kind, "here") == 0) {
            t.here = true;
            t.life_pct = rest != nullptr ? std::atoi(rest + 1) : 100;
            t.down = std::strstr(one.c_str(), ":down") != nullptr;
        } else if (std::strcmp(kind, "town") == 0) {
            t.where.kind = WhereKind::Town;
            t.where.map = rest != nullptr ? std::atoi(rest + 1) : 0;
            const char *room = rest != nullptr ? std::strchr(rest + 1, ':') : nullptr;
            t.where.room = room == nullptr ? 0 : room[1] >= '0' && room[1] <= '9' ? std::atoi(room + 1) : CoopWorldsInteriorId(room + 1);
        } else if (std::strcmp(kind, "dun") == 0 && rest != nullptr && std::sscanf(rest + 1, "%d:%d", &a, &b) == 2) {
            t.where.kind = WhereKind::Dungeon;
            t.where.map = a;
            t.where.floor = b - 1;
        }
    }
}

// ---- each player's life: the floor's body (player 1 the game's own; the others their body's), in town the save's member ----
void LifeOf(int player, int member, int *life, int *max, bool *down) {
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? reinterpret_cast<CUserStatus *>(SaveData->GetDngStatus()) : nullptr;

    *life = 0;
    *max = 1;
    *down = false;
    if (status == nullptr) {
        return;
    }
    // (R3 S11, Jep 11-29: the game's player's life is the game's own, whoever that player is (ResidentPlayer(): player 2 on her copy apart,
    // or in her floor's scene); the others' their bodies, player 1's too there (slot 0). It took player 1 for the game's player: her own
    // life from her slot, a record no step keeps, and player 1's from her member. DC_COOP_MUTATE=resident_body_read (twin): as before.)
    const int game = Mutated("resident_body_read") || ResidentPlayer() < 1 ? 1 : ResidentPlayer();

    if (player == game || mode == 2) {
        const int chara = player == game && mode != 2 ? status->cur_chara : member;

        if (chara >= 0 && chara < 6) {
            *life = status->hp[chara];
            *max = std::max<int>(1, status->max_hp[chara]);
            *down = mode != 2 && (*life <= 0 || (status->ailments[chara] & AILMENT_KNOCKED_OUT) != 0);
        }
        return;
    }
    BodyScope body(BodySlotOf(player));
    LintSite  site("partyhud life");

    *life = Life();
    *max = std::max(1, MaxLife());
    *down = CurBody().down > 0 || *life <= 0;
}

// Each player's member, for its face: player 1 the game's own, player 2 hers (the members' word, else the partner body's), players 3-6
// their seats' (SeatMember); a test's player past the run's copies one of its own.
int MemberFor(int player) {
    if (const coop::MaybePlayer who = coop::PlayerFromWire(player); g_test[player].set && who.joiner() && !NetplayJoinerPlays(who) && !NetplayCopyPlays(who)) { // (a test's player with no body; coop-onepath S5: one rule, no port)
        return (player - 1) % 6;
    }
    if (player == 1) {
        // (v0.3 playtest 2 item 7's one rule: his face the member he plays; the game's cur_chara is Toan in town whoever he plays.
        // DC_COOP_MUTATE=shown_member_game (twin): the game's, as before)
        return ShownMember(1);
    }
    if (mode == 2) { // (in town the member its town body is: the town walker's)
        BodyScope body(BodySlotOf(player));
        int       member = -1;

        if (TownPartnerShown(nullptr, &member) && member >= 0) {
            return member;
        }
    }
    // (coop-sixlintdown: players 2-6 by one rule, the members' word, else the body's own member: player 2's rule, every player's; players
    // 3-6 read the seat's word alone before, -1 with none kept)
    const int slot = BodySlotOf(player);

    return Member(slot) >= 0 ? Member(slot) : g_bodies[slot].loaded_chara;
}

// ---- the rows ----
int Rows(Row *rows, int max) {
    ReadTest();
    // (this copy's own player by the link: CoopWorldsSelf says 2 for any joiner, a star copy 3-6 too)
    const int self = coop::OwnPlayer().or_host().n();
    int       players = CoopWorldsPlayers();

    for (int p = 3; p <= kMaxPlayers; p++) {
        players = NetplaySeatPlays(coop::PlayerFromWire(p)) ? std::max(players, p) : players;
    }

    for (int p = 1; p <= kMaxPlayers; p++) {
        players = g_test[p].set ? std::max(players, p) : players;
    }
    // (one PC, two pads, no link: player 2 plays the partner body beside player 1, together)
    const bool local_pair = players < 2 && coop::LinkPlayer().none() && g_bodies[coop::BesidePlayer().slot()].visible; // (the couch's second pad: BesidePlayer, unlinked the first joiner seat)

    const int notice_player = NetplayRowNoticePlayer(); // (coop-six5 U6, Jep's A: the player a join, leave or area notice is about)

    if (players < 2 && !local_pair && notice_player == 0) {
        return 0;
    }
    players = std::max(players, 2);
    Where own{};

    if (!CoopWorldsWhere(coop::OwnPlayer().or_host(), &own)) {
        own = Where{};
    }
    int count = 0;

    for (int p = 1; p <= std::min(std::max(players, notice_player), kMaxPlayers) && count < max; p++) {
        if (p == self || SplitSameScreen(p)) {
            continue; // (a pane-mate has a pane and its own status of its own)
        }
        const coop::MaybePlayer who = coop::PlayerFromWire(p);
        // coop-seat3r2: a number nobody plays (player 2 with the joiner at seat 3, or gone from a group of three) has no row; the rows ran
        // over every number up to the highest and drew "Player 2", place "?". (A test row, a notice's player, the couch pair's partner keep
        // theirs.) DC_COOP_MUTATE=hud_gap_rows (twin): every number's row, as before.
        if (!g_test[p].set && p != notice_player && !(local_pair && who == coop::BesidePlayer()) && !NetplayPlayerInGame(who) && !NetplaySeatPlays(who) && !Mutated("hud_gap_rows")) {
            continue;
        }
        Row  &row = rows[count++];
        Where where{};

        if (g_test[p].set) {
            where = g_test[p].where;
            where.together = g_test[p].here;
            where.room = g_test[p].here ? own.room : where.room;
        // (the couch pair's second pad is BesidePlayer's: one copy, no link; coop-onepath S5)
        } else if (NetplaySeatPlays(who) || (NetplayCopyPlays(who) && NetplayCopyPlays(coop::OwnPlayer().or_host()) && !CoopWorldsPairApart()) || (local_pair && who == coop::BesidePlayer())) {
            // A player in the lockstep with this copy (a star copy, a test seat, or both linked copies together) is where this copy is: together
            // (the worlds' presence table, made for two copies apart, knows no star copy's players until wave 4's groups).
            where = own;
            where.together = true;
        } else if (!CoopWorldsWhere(who, &where)) {
            where = Where{};
            if (p == notice_player) {
                where.kind = WhereKind::Away; // (a player gone from the link: its row holds its notice while it lasts)
            }
        }
        row = Row{};
        row.player = p;
        row.member = MemberFor(p);
        // In this player's own area: together in the lockstep and in the same room (a house is a place apart from its town's outside).
        row.bar = where.together && where.room == own.room;
        if (row.bar) {
            LifeOf(p, row.member, &row.life, &row.max, &row.down);
            row.ailments = UserStatus != nullptr && row.member >= 0 && row.member < 6 ? UserStatus->ailments[row.member] : 0;
            if (g_test[p].set) {
                row.max = g_test[p].max > 0 ? g_test[p].max : row.max;
                row.life = g_test[p].down ? 0 : row.max * g_test[p].life_pct / 100;
                row.down = g_test[p].down;
                row.ailments |= g_test[p].ailments; // (a test's on top of the member's own: player 1 frozen by the game shows)
            }
        } else {
            WhereShort(where, row.place, sizeof row.place);
            row.split = where.kind == WhereKind::Dungeon && where.floor >= 0 ? (int) std::strlen(GameDungeonName(where.map)) : 0;
            row.dim = where.stale ? 0.6f : 1.0f;
        }
    }
    return count;
}

// ---- the status sheets in a town (Jep 11-22: the rows as on a floor, retail's own life row everywhere) ----
// A floor's start enters retail's HUD sheets (dun/gameloop: itempack.img, the heart and the bar's cells; stayframe.img, the digits); a
// town has neither. There they are read once into a block of the rows' own, when the texture table has room for them and still keeps
// kSheetSlotsKept for the town's own loads (as the faces kit and the lobby's models count it); a floor's own are used where present.
constexpr int kSheetBlock = 0x48;     // (0x43 the HUD's icons, 0x44 the wheel's, 0x46 the floor's)
constexpr int kSheetSlotsKept = 24;

int TextureSlotsInUse(int block = -1) {
    int used = 0;

    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 && (block < 0 || texture.block == block) ? 1 : 0;
    }
    return used;
}

bool StatusSheets(CTexture **icons, CTexture **frame) {
    *icons = TexManager.GetTexture((char *) "itempack", -1);
    *frame = TexManager.GetTexture((char *) "stayframe", -1);
    // (DC_COOP_MUTATE=partyrows_town_plain, twin: never the rows' own block, a floor's sheets alone, as before; a saved state restores the
    // block by name, so the twin leaves those found there too)
    if (Mutated("partyrows_town_plain")) {
        const bool floor_own = *icons != nullptr && *frame != nullptr && (*icons)->block != kSheetBlock && (*frame)->block != kSheetBlock;
        return floor_own;
    }
    if (*icons != nullptr && *frame != nullptr) {
        return true;
    }
    COOP_LOCAL_FN(own) static std::vector<u_char> file[2];
    COOP_LOCAL_FN(own) static int                 wait = 0;

    if (wait > 0) {
        wait--;
        return false;
    }
    wait = 60;
    const int in_use = TextureSlotsInUse() - TextureSlotsInUse(kSheetBlock);

    if (PortTextureSlotsLimit() - in_use <= kSheetSlotsKept + 4) {
        std::fprintf(stderr, "coop-partyhud: no room for the status sheets in this town (%d of %d texture slots in use): the plain bar\n", in_use,
                     PortTextureSlotsLimit());
        return false;
    }
    const char *const names[2] = {"itempack.img", "stayframe.img"};
    char             *data[2] = {};

    for (int i = 0; i < 2; i++) {
        if (file[i].empty()) {
            file[i].resize(2 * 1024 * 1024 + 64);
        }
        u_char   *at = file[i].data() + ((64 - reinterpret_cast<std::uintptr_t>(file[i].data()) % 64) % 64);
        const int size = LoadFileMenuData((char *) names[i], reinterpret_cast<unsigned int *>(at));

        if (size <= 0 || size > 2 * 1024 * 1024) {
            std::fprintf(stderr, "coop-partyhud: cannot read %s for the town's rows (%d bytes)\n", names[i], size);
            return false;
        }
        data[i] = reinterpret_cast<char *>(at);
    }
    LOADTEXTURE_INFO2 table[3] = {
        {data[0], kSheetBlock, 0},
        {data[1], kSheetBlock, 0},
        {nullptr, 0,           0},
    };

    TexManager.DeleteTextureBlock(kSheetBlock);
    TexManager.CleanUpTextureList();
    TexManager.LoadTextureBlockEX(kSheetBlock, table);
    *icons = TexManager.GetTexture((char *) "itempack", kSheetBlock);
    *frame = TexManager.GetTexture((char *) "stayframe", kSheetBlock);
    std::fprintf(stderr, "coop-partyhud: the status sheets read into block %d for the town's rows: itempack %s, stayframe %s, %d texture slots (%d of %d in use)\n",
                 kSheetBlock, *icons != nullptr ? "found" : "NOT found", *frame != nullptr ? "found" : "NOT found", TextureSlotsInUse(kSheetBlock),
                 TextureSlotsInUse(), PortTextureSlotsLimit());
    return *icons != nullptr && *frame != nullptr;
}

// ---- drawing ----
// (Jep 11-23, his pick B5) a row's status is the old HUD's small icon (lang/coop/status: CoopDrawStatusIconOf, retail's priority: freeze,
// stamina, poison, curse, goo) in the heart's own place and size, instead of the heart, never over it; no status, the heart. Down above all:
// a down row is retail's own bar at 0 (empty, 0/most, the heart as retail's blinks it). Nothing after the numbers.

// A line from its left edge (DrawLine centres): its width from the last frame it was drawn with the same text.
float DrawLeft(int slot, const char *text, float left, float top, float max_width, const dc::text::caption::LineStyle &style, float cap = 9.0f) {
    COOP_LOCAL_FN(own) static std::string measured[kMaxPlayers * 3]; // (a row's name, its place and its numbers: slots 3i, 3i + 1, 3i + 2)
    COOP_LOCAL_FN(own) static float       width[kMaxPlayers * 3] = {};
    const float        w = measured[slot] == text ? width[slot] : max_width / 2.0f;
    dc::text::caption::LineBounds bounds;

    dc::text::caption::DrawLine(text, left + w / 2.0f, top, cap, 1.0f, max_width, style, 1.0f, 1.0f, &bounds);
    measured[slot] = text;
    width[slot] = bounds.right > bounds.left ? bounds.right - bounds.left : w;
    return width[slot];
}

// A place's width at its own size, unsqueezed: measured once per text, off the screen and clear (a draw at fade 0 still shows its edge).
float NaturalWidth(const char *text, const dc::text::caption::LineStyle &style, float cap = kPlaceCap) {
    COOP_LOCAL_FN(own) static std::unordered_map<std::string, float> measured;
    const std::string                             key = std::string(text) + "@" + std::to_string(cap);

    if (const auto found = measured.find(key); found != measured.end()) {
        return found->second;
    }
    dc::text::caption::LineStyle  clear = style;
    dc::text::caption::LineBounds bounds;

    clear.alpha = 0.0f;
    clear.opacity = 0.0f;
    dc::text::caption::DrawLine(text, -4096.0f, -4096.0f, cap, 1.0f, 0.0f, clear, 0.0f, 1.0f, &bounds);
    if (measured.size() > 64) {
        measured.clear();
    }
    return measured[key] = bounds.right - bounds.left;
}

// The player's profile name (as the notices name them): every copy's table of them (kCmdProfileName), a test seat's, a test's; a player
// with no profile "Player N", as the lobby and the notices name them.
std::string Name(int player, int member) {
    std::string              name = g_test[player].set && !g_test[player].name.empty() ? g_test[player].name : NetplayPlayerName(coop::PlayerFromWire(player));

    if (name.empty() && NetplaySeatInSession(coop::PlayerFromWire(player))) {
        name = NetplaySeatName(player);
    }
    if (name.empty()) {
        name = "Player " + std::to_string(player); // (the lobby's own word for a player with no profile, as the notices say it)
    }
    (void) member;
    return name;
}

int Digits(int value) {
    return value >= 100 ? 3 : 2; // (ValuePrint: the tens always, the hundreds when any)
}

// The right edge of this player's own status block as retail lays it out (topStatusInfo): its life row and its weapon row, each a bar
// of 4-wide cells whose number grows with its most (0.74 a life, 1.49 a durability), then the value, the slash and the most.
int OwnStatusRight(int self) {
    int  life = 0, max = 1;
    bool down = false;
    const int member = MemberFor(self);

    LifeOf(self, member, &life, &max, &down);
    const int life_cells = std::max(2, (std::max(2, (int) (0.74f * (float) max)) >> 2) + 1);
    int       right = (life_cells - 1) * 4 + 0x38 + Digits(life) * 10 + 10 + (Digits(max) - 1) * 10 + 12;

    if (UserStatus != nullptr && member >= 0 && member < 6) {
        const int slot = UserStatus->equipped_weapon_slot[member];

        if (slot >= 0 && slot < 11) {
            const WEAPON_HAVE &weapon = UserStatus->chara_weapons[member][slot];
            const int          cells = std::max(2, (std::max(2, (int) (1.4949495f * weapon.durability)) >> 2) + 2);
            const int          shown = (int) std::ceil(weapon.durability_f);

            right = std::max(right, (cells - 1) * 4 + 0x38 + Digits(shown) * 10 + 10 + (Digits((int) weapon.durability) - 1) * 10 + 12);
        }
    }
    return right;
}

// ValuePrint's digits (stayframe, 12 by 12 from (12 * digit, 0xB0)) at a scale: the hundreds when any, the tens always, the ones; the x after.
float DigitsDraw(CTexture *frame, float x, float y, int value, float s, int alpha) {
    const int size = (int) std::lround(12.0f * s);
    int       digit = value / 100;

    if (digit > 0) {
        set2DSprite(Vif1Packet, frame, CRect_i_((int) x, (int) y, size, size), CRect_i_(digit * 12, 0xB0, 12, 12), alpha);
        value -= digit * 100;
        x += 10.0f * s;
    }
    set2DSprite(Vif1Packet, frame, CRect_i_((int) x, (int) y, size, size), CRect_i_(value / 10 * 12, 0xB0, 12, 12), alpha);
    set2DSprite(Vif1Packet, frame, CRect_i_((int) (x + 10.0f * s), (int) y, size, size), CRect_i_(value % 10 * 12, 0xB0, 12, 12), alpha);
    return x + 20.0f * s;
}

// Retail's life row (topStatusInfo's) for life of most at (x, y): the heart, the cells, the fill and the numbers, s tall, its cells sx
// wide each 4; the x after the numbers. icons (itempack) and frame (stayframe) the game's own.
float NativeLifeRow(CTexture *icons, CTexture *frame, float x, float y, float s, float sx, int life, int most, int most_cells, unsigned status = 0,
                    const char **status_drawn = nullptr) {
    // (retail's: it blinks at a fifth; a town that has not been on a floor yet has no blink started, so fully there)
    const int   alpha = life <= most / 5 && statusAlarmRate > 0 ? statusAlarmRate : 0x80;
    const int   h = (int) std::lround(16.0f * s);
    const int   cells = std::min(std::max(2, (std::max(2, (int) (0.74f * (float) most)) >> 2) + 1), std::max(2, most_cells)); // (the cap: see DrawPartyRows)
    const float cw = 4.0f * sx;
    const float bar = x + (float) h + 1.0f;
    auto        cell = [&](int i, int u) {
        set2DSprite(Vif1Packet, icons, CRect_i_((int) std::lround(bar + (float) i * cw), (int) y, std::max(1, (int) std::lround((float) (i + 1) * cw) - (int) std::lround((float) i * cw)), h),
                    CRect_i_(u, 0x70, 4, 0x10), alpha);
    };

    // (a status's small icon in the heart's place, the heart when it has none or its icon cannot be drawn)
    const char *icon = status != 0 ? CoopDrawStatusIconOf(status, x, y, (float) h) : nullptr;

    if (status_drawn != nullptr) {
        *status_drawn = icon;
    }
    if (icon == nullptr) {
        set2DSprite(Vif1Packet, icons, CRect_i_((int) x, (int) y, h, h), CRect_i_(0x40, 0xA0, 0x10, 0x10), alpha); // the heart
    }
    cell(0, 0x68);
    for (int i = 1; i < cells - 1; i++) {
        cell(i, 0x6C);
    }
    cell(cells - 1, 0x70);
    if (life > 0) {
        const int trough = cells * 4 - 5;
        const int fill = std::clamp(trough * life / std::max(1, most), 0, trough);
        auto     *upper = reinterpret_cast<spRGBA *>(BtGetStatusPal(0, (float) most, (float) life));
        auto     *lower = reinterpret_cast<spRGBA *>(BtGetStatusPal2(0, (float) most, (float) life));
        // (Jep 11-22, the town's bars empty: retail's fill colours are set by a floor's start, BtStatusAlarmInit, so a town not yet left
        // has them all clear. Retail's own starting colours then, by its thresholds; nothing of the game's is written from a draw.
        // DC_COOP_MUTATE=partyrows_town_clear_fill (twin): the clear ones, as before)
        COOP_LOCAL_FN(own) static spRGBA kRetail[3][2] = {{{0x40, 0xC1, 0x82, 0x80}, {0x00, 0x81, 0xFF, 0x80}},   // above a fifth
                                       {{0xFF, 0x00, 0xC6, 0x80}, {0x3F, 0x00, 0x31, 0x80}},   // to three tenths
                                       {{0xFF, 0x00, 0x00, 0x80}, {0x3F, 0x00, 0x00, 0x80}}};  // to three twentieths
        const bool unset = reinterpret_cast<const u_char *>(upper)[3] == 0 && reinterpret_cast<const u_char *>(lower)[3] == 0;

        if (unset && !Mutated("partyrows_town_clear_fill")) {
            const float v = (float) life, m = (float) most;
            const int   band = !(v <= 0.2f * m) ? 0 : (v <= 0.3f * m && !(v <= 0.15f * m)) ? 1 : 2;

            upper = &kRetail[band][0];
            lower = &kRetail[band][1];
        }
        if (static const bool log = TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr; log) {
            COOP_LOCAL_FN(log) static int said = 0;

            if (said++ % 120 == 0) {
                std::fprintf(stderr, "coop-partyhud: a bar's fill colour alpha %d (the game's %s)\n", reinterpret_cast<const u_char *>(upper)[3],
                             unset ? "unset: retail's own put in" : "set");
            }
        }

        set2DSpriteC4(Vif1Packet, CRect_i_((int) std::lround(bar + 3.0f * sx), (int) std::lround(y + 4.0f * s), std::max(1, (int) std::lround((float) fill * sx)),
                                           (int) std::lround(7.0f * s)), upper, lower, upper, lower);
    }
    float nx = bar + (float) cells * cw + 3.0f;
    const float ny = y + 2.0f * s; // (centred on the bar, as the own block's numbers now are: topStatusInfo's recipe)

    nx = DigitsDraw(frame, nx, ny, life, s, alpha);
    set2DSprite(Vif1Packet, frame, CRect_i_((int) nx, (int) ny, (int) std::lround(12.0f * s), (int) std::lround(12.0f * s)), CRect_i_(0x78, 0xB0, 0xC, 0xC), alpha);
    nx = DigitsDraw(frame, nx + 10.0f * s, ny, most, s, alpha);
    return nx + 2.0f * s;
}

// The width the life row's numbers take at scale s (as NativeLifeRow lays them out).
float NumbersWidth(int life, int most, float s) {
    return 3.0f + (float) (Digits(life) + 1 + Digits(most)) * 10.0f * s + 2.0f * s + 2.0f * s;
}

int g_status_bottom = -1; // the own status block's bottom this frame (the HUD's: PartyRowsStatusBottom), -1 none (a town)
COOP_LOCAL(g_status_bottom, "this copy's party HUD (presentation)");

} // namespace

void PartyRowsStatusBottom(int y) {
    g_status_bottom = y;
}

bool PartyRowsOn() {
    return Enabled() && !Mutated("hud_rows_off");
}

bool PartyRowsHiddenByUi() {
    return CoopWorldsOwnUiOpen() && !Mutated("partyrows_over_menus");
}

// coop-partyanchor (Jep 11-23, his 2553x721 pane in town: the rows floated near the middle left): the rows are laid out in the HUD's 640 by
// 448 places, and a window wider than the frame shows past it; each of their draws goes to the frame's left and top edges as retail's own
// status block's (gameloop's kStatusAnchor: its life and weapon rows to the left edge) and the clock's and minimap's to the right, so they
// sit kLeft from the window's left edge at any aspect, in town and on floors. DC_COOP_MUTATE=partyrows_unanchored (twin): where the frame
// puts them, as before. And (Jep: our boxes never over the game's UI) none while this player has a game menu, shop, talk or event up on its
// own screen (CoopWorldsOwnUiOpen), as retail's HUD goes; back on its close. DC_COOP_MUTATE=partyrows_over_menus (twin): drawn over them.
int DrawPartyRows(float top_f) {
    const bool hidden = PartyRowsHiddenByUi();

    if (COOP_LOCAL_FN(log) static int was = -1; TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr && was != (hidden ? 1 : 0)) {
        was = hidden ? 1 : 0;
        std::fprintf(stderr, "coop-partyhud: copy of p%d rows %s at link tick %lld\n", coop::LinkPlayer().n(),
                     hidden ? "hidden (its player's game UI is up)" : "shown", NetplayLinkTick());
    }
    if (hidden) {
        return (int) top_f;
    }
    gfx::UiAnchorScope edge(Mutated("partyrows_unanchored") ? gfx::CurrentUiAnchor() : gfx::UiAnchor::Side(-1, -1));

    // (the test's: each change of the frame's visible left, a pane's size changing with it)
    if (COOP_LOCAL_FN(log) static long said = 1L << 30; TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr && said != std::lround(gfx::VisibleLogicalRect(gfx::kMainTarget).x)) {
        const gfx::LogicalRect visible = gfx::VisibleLogicalRect(gfx::kMainTarget);

        said = std::lround(visible.x);
        std::fprintf(stderr, "coop-partyhud: copy of p%d rows anchored %s: the frame's visible left %.0f, the rows' left %.0f from the window's left edge\n",
                     coop::LinkPlayer().n(), Mutated("partyrows_unanchored") ? "no" : "left and top", visible.x,
                     Mutated("partyrows_unanchored") ? (float) kLeft - visible.x : (float) kLeft);
    }
    // (test_faces, Ruby's face: the rows' first draws in a town load the wheel's face sheet, the status sheets and the mark's into the
    // texture table; a fixture put back after that has none of them, and the GS memory a face kit's plate stood on held a colour image
    // then. Nothing of the rows is drawn, so nothing loaded, while a fixture's load is still to come. DC_COOP_MUTATE=partyrows_before_load
    // (twin): drawn from the first frame, as before)
    if (NetplayStateLoadPending() && !Mutated("partyrows_before_load")) {
        return (int) top_f;
    }
    Row         rows[kMaxPlayers];
    const int   count = Rows(rows, kMaxPlayers);
    const int   top = (int) top_f;
    const int   self = coop::OwnPlayer().or_host().n();
    const int   limit = OwnStatusRight(self);
    const float text_x = (float) (kLeft + kText);
    CTexture   *icons = nullptr;
    CTexture   *frame = nullptr;
    const bool  native = StatusSheets(&icons, &frame) && !Mutated("partyrows_plain_bar");
    std::string said;

    WhereIsRowsDrawn(); // (the test's draw order against retail's HUD in this pass)

    // The bars (Jep 11-22): retail's life row grows a cell per 5.4 life with no end (topStatusInfo: 999 would be 185 cells, past the
    // screen); a row's grows the same, its cells kCellW wide, up to a cap: the game's most life's (180: 34 cells), so a life draws one
    // length on every copy, and never more cells than end, with the widest numbers (180/180), at the own status's edge (which at kCellW
    // is all of 180's where the own block is retail's at the start, 180 wide). DC_COOP_MUTATE=partyrows_bar_uncapped (twin): no cap.
    const float sx = Mutated("partyrows_cells_three") ? kScale : kCellW / 4.0f;
    const float head = (float) std::lround(16.0f * kScale) + 1.0f; // (NativeLifeRow's heart and the cells' start)
    const float worst_numbers = NumbersWidth(kMostLife, kMostLife, kScale);
    const int   worst_cells = std::max(2, (std::max(2, (int) (0.74f * (float) kMostLife)) >> 2) + 1);
    const int   cap_cells = Mutated("partyrows_bar_uncapped") ? 1 << 10 :
                            std::clamp((int) (((float) limit - text_x - head - 3.0f - worst_numbers) / (4.0f * sx)), 2, worst_cells);
    int         cap_life = 1; // (the most life whose bar first reaches the cap: past it, bars stop growing)

    while (cap_life < 999 && std::max(2, (std::max(2, (int) (0.74f * (float) cap_life)) >> 2) + 1) < cap_cells) {
        cap_life++;
    }
    const int worst_end = (int) std::ceil(text_x + head + 4.0f * sx * (float) std::min(worst_cells, cap_cells) + 3.0f + worst_numbers);

    for (int i = 0; i < count; i++) {
        const Row &row = rows[i];
        const int  y = top + i * kPitch;
        unsigned char rgb[3];

        WhereColour(row.player, rgb);
        const bool face = CoopDrawHudFace(row.member, kLeft, y + (kRowH - kFace) / 2, kFace);

        dc::text::caption::LineStyle style;

        style.status_font = true;
        style.edge_width = 1.5f;
        style.fill[0] = rgb[0];
        style.fill[1] = rgb[1];
        style.fill[2] = rgb[2];
        style.alpha = row.dim;
        const std::string name = Name(row.player, row.member);
        std::string       notice;
        float             fade = 1.0f;
        const bool        noticed = NetplayRowNotice(coop::PlayerFromWire(row.player), &notice, &fade);
        dc::text::caption::LineStyle line_style = style;

        if (noticed) {
            line_style.fill[0] = line_style.fill[1] = line_style.fill[2] = 0xFF; // (the notice's own white, the player's colour for the name)
            line_style.alpha = row.dim * fade;
        }
        // (a dungeon's place measured at its own size, unseen at fade 0: past its room it wraps; DC_COOP_MUTATE=partyrows_place_squeezed,
        // twin: one line squeezed to the room, as before)
        const float room = (float) limit - text_x;
        float       natural = 0.0f;
        bool        wrap = false;

        if (!row.bar && row.split > 0) {
            natural = NaturalWidth(row.place, style);
            wrap = natural > room && !Mutated("partyrows_place_squeezed");
        }
        const float name_w = DrawLeft(i * 3, noticed ? notice.c_str() : name.c_str(), text_x, (float) y + kNameTop, room, line_style, wrap ? kWrapCap : kNameCap);

        {
            COOP_LOCAL_FN(log) static int shown[kMaxPlayers + 1] = {};

            if (noticed) {
                shown[row.player]++;
            } else if (shown[row.player] > 0) {
                std::fprintf(stderr, "coop-partyhud: copy of p%d: player %d's row showed its notice %d frames\n", coop::LinkPlayer().n(), row.player, shown[row.player]);
                shown[row.player] = 0;
            }
        }

        char part[320];
        int  right = (int) std::ceil(text_x + name_w); // the row's right edge as drawn (the test's: within the own status)
        const float by = (float) (y + kBarTop);

        const char *heart_status = nullptr; // (the status icon drawn in the heart's place)

        if (row.bar) {
            float end = 0.0f;

            if (native) {
                // (down above all: a down row's heart, whatever its ailments; DC_COOP_MUTATE=partyrows_down_status, twin: its status instead.
                // DC_COOP_MUTATE=partyrows_status_off, twin: the heart always)
                const bool ailing = !Mutated("partyrows_status_off") && (!row.down || Mutated("partyrows_down_status"));

                end = NativeLifeRow(icons, frame, text_x, by, kScale, sx, row.life, row.max, cap_cells, ailing ? (unsigned) row.ailments : 0u, &heart_status);
            } else {
                // (no status sheets loaded here, a town's: a bar of the floor gauge's own teal to blue and the numbers in words)
                COOP_LOCAL_FN(own) static spRGBA town_upper = {0x18, 0x70, 0x60, 0x80}, town_lower = {0x08, 0x38, 0x80, 0x80}, trough = {0x00, 0x00, 0x00, 0x60};
                const int     cells = std::min(std::max(2, (std::max(2, (int) (0.74f * (float) row.max)) >> 2) + 1), cap_cells);
                const int     w = (int) std::lround(4.0f * sx * (float) cells), fill = std::clamp(w * row.life / std::max(1, row.max), 0, w);
                char          numbers[24];

                set2DSpriteC4(Vif1Packet, CRect_i_((int) text_x, (int) by + 2, w, 8), &trough, &trough, &trough, &trough);
                if (fill > 0) {
                    set2DSpriteC4(Vif1Packet, CRect_i_((int) text_x, (int) by + 2, fill, 8), &town_upper, &town_lower, &town_upper, &town_lower);
                }
                std::snprintf(numbers, sizeof numbers, "%d/%d", row.life, row.max);
                end = text_x + (float) w + 3.0f + DrawLeft(i * 3 + 2, numbers, text_x + (float) w + 3.0f, by + 1.5f, 60.0f, style, kPlaceCap);
            }
            const int cells = std::min(std::max(2, (std::max(2, (int) (0.74f * (float) row.max)) >> 2) + 1), cap_cells);

            std::snprintf(part, sizeof part, " p%d name \"%s\" bar (%d %d %d %d) life %d/%d member %d face %d gauge %s sx %.2f cells %d%s", row.player,
                          name.c_str(), (int) text_x, (int) by, (int) std::lround(end - text_x), (int) std::lround(16.0f * kScale), row.life, row.max,
                          row.member, face ? 1 : 0, native ? "retail" : "town", sx, cells, row.down ? " down" : "");
            right = std::max(right, (int) std::ceil(end));
            if (heart_status != nullptr) {
                std::snprintf(part + std::strlen(part), sizeof part - std::strlen(part), " status \"%s\" in the heart (%d %d %d %d)", heart_status,
                              (int) text_x, (int) by, (int) std::lround(16.0f * kScale), (int) std::lround(16.0f * kScale));
            } else if (native) {
                std::snprintf(part + std::strlen(part), sizeof part - std::strlen(part), " heart (%d %d %d %d)", (int) text_x, (int) by,
                              (int) std::lround(16.0f * kScale), (int) std::lround(16.0f * kScale));
            }
        } else if (wrap) {
            const std::string dungeon(row.place, (std::size_t) row.split);
            const std::string floor(row.place + row.split + 1);
            const float       w1 = DrawLeft(i * 3 + 1, dungeon.c_str(), text_x, (float) y + kWrapTop1, room, style, kWrapCap);
            const float       w2 = DrawLeft(i * 3 + 2, floor.c_str(), text_x, (float) y + kWrapTop2, room, style, kWrapCap);

            std::snprintf(part, sizeof part, " p%d name \"%s\" place \"%s\" (%d %d) natural %.0f room %.0f wrapped \"%s\" %.0f \"%s\" %.0f", row.player,
                          name.c_str(), row.place, (int) text_x, (int) by, natural, room, dungeon.c_str(), w1, floor.c_str(), w2);
            right = std::max(right, (int) std::ceil(text_x + std::max(w1, w2)));
        } else {
            const float w = DrawLeft(i * 3 + 1, row.place, text_x, by + 1.5f, room, style, kPlaceCap);

            std::snprintf(part, sizeof part, " p%d name \"%s\" place \"%s\" (%d %d) natural %.0f room %.0f", row.player, name.c_str(), row.place, (int) text_x,
                          (int) by, natural, room);
            right = std::max(right, (int) std::ceil(text_x + w));
        }
        said += std::string(";") + part + (noticed ? " notice \"" + notice + "\"" : std::string()) + " row (" + std::to_string(kLeft) + " " +
                std::to_string(y) + " " + std::to_string(kRowH) + ") right " + std::to_string(right);
    }
    said = " limit " + std::to_string(limit) + " worst end " + std::to_string(worst_end) + " cap cells " + std::to_string(cap_cells) + said;
    if (static const bool log = TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr; log) {
        COOP_LOCAL_FN(log) static int told = 0;

        if (told++ % 120 == 0) {
            std::fprintf(stderr, "coop-partyhud: bars: cells %.2f wide, numbers %.1f wide, cap %d cells = %d most life (bars stop growing there)\n", 4.0f * sx,
                         worst_numbers, cap_cells, cap_life);
        }
    }
    if (static const bool log = TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr; log) {
        COOP_LOCAL_FN(log) static int draws = 0;

        if (draws++ % 30 == 0) { // (often: the last line the HUD settled, past its slide in)
            std::fprintf(stderr, "coop-partyhud: copy of p%d rows %d from y %d pitch %d height %d status bottom %d%s\n", coop::LinkPlayer().n(), count, top, kPitch,
                         kRowH, g_status_bottom, said.c_str());
        }
    }
    if (static const char *const shot = TestEnv("DC_COOP_TEST_PARTYHUD_SHOT"); shot != nullptr) {
        COOP_LOCAL_FN(test) static bool taken = false;
        const char *colon = std::strrchr(shot, ':');
        const long long at = colon != nullptr ? std::atoll(colon + 1) : -1;

        // (DC_COOP_TEST_PARTYHUD_SHOT_QUIET=1: and no row's notice showing: a notice lasts 6 s of the wall clock, which unpaced test copies
        // pass in under 1000 ticks, so a frame for looking at waits it out)
        static const bool quiet = TestEnv("DC_COOP_TEST_PARTYHUD_SHOT_QUIET") != nullptr;

        if (!taken && at >= 0 && NetplayLinkTick() >= at && !(quiet && NetplayRowNoticePlayer() != 0)) {
            COOP_LOCAL_FN(test) static char path[512];

            taken = true;
            std::error_code made;

            std::filesystem::create_directories(std::string(shot, colon), made);
            std::snprintf(path, sizeof path, "%.*s/partyhud-p%d.png", (int) (colon - shot), shot, coop::LinkPlayer().n());
            NetplayTestShotTo(path);
            std::fprintf(stderr, "coop-partyhud: copy of p%d frame to %s at link tick %lld\n", coop::LinkPlayer().n(), path, NetplayLinkTick());
            // (beside it, its rows' line and where the cap lands, to read with the picture)
            std::string text_path = path;
            text_path.replace(text_path.size() - 4, 4, ".txt");
            if (std::FILE *file = std::fopen(text_path.c_str(), "w")) {
                std::fprintf(file, "cells %.2f wide, numbers %.1f wide, cap %d cells = %d most life (bars stop growing there)\nrows%s\n", 4.0f * sx,
                             worst_numbers, cap_cells, cap_life, said.c_str());
                std::fclose(file);
            }
        }
    }
    return top + count * kPitch;
}

} // namespace coop
