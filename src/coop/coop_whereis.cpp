#include "coop/coop_partyhud.hpp" // coop-six5 U6
#include "coop/game_ns.hpp"
#include "coop/coop_whereis.hpp"
#include "coop/coop_lobby.hpp" // coop-ingamelobby: hidden under its screen
#include "coop/coop_split.hpp" // coop-splitscreen: SplitSameScreen

#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "battlemenu/internal.hpp" // DecodeMesFromBuffer (coop-whereishouse: the Georama's part names)
#include "data/data_read.hpp"
#include "dataread.hpp"  // LoadFile2, GetPackFile
#include "editatra.hpp"  // GetEditAtraPartsData
#include "editpartsdata.hpp" // EDIT_PARTS_ATRA
#include "mainselect.hpp" // LanguageCode
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp"  // Mutated, TestEnv
#include "coop/coop.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "gfx/gfx.hpp" // UiAnchorScope: the list placed in the whole frame
#include "platform/config.hpp"
#include "text/caption_text.hpp"
#include "dun/gameloop.hpp"
#include "savedata.hpp" // coop-six5 U6: the save's name for Toan // coop-six5 U6: BtGetFloorLevel (the Gallery of Time's years)
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace dc::game {
extern s32 mode; // (coop-six5 U6: the town draws the party rows here)
} // namespace dc::game

// coop-whereis (see coop_whereis.hpp). Written by Jep.

namespace coop {

namespace {

const char *TownName(int map) {
    const char *name = CoopWorldsTownName(map);

    return name != nullptr ? name : "a town";
}

// coop-whereishouse (Jep's rc1 playtest: the list said "a house" for every house but the mayor's). A room is named as the
// Georama names its building: each town's mapinfo.cfg says which building part (BLD_PARTS / ON_RIVER_PARTS n) a room's door
// (MAPJUMP "i01h02") hangs off, and the part's name is the first line of its message in the Georama menu's atrames.bin
// (emenu.pak): message 1000 + 200 * town + the part's msg_no (GetEditAtraPartsData), e.g. "Macho's House". A room whose
// building is no Georama part is named by its resident (the mayor: editsys.bin villager 13) or by hand. Keyed by
// CoopWorldsInteriorId(room name), the id a record carries.
struct HouseName {
    int         id;
    char        room[16];
    int         town; // 0 to 4
    int         part; // -1: a building that is no Georama part (the mayor's house, ...)
    std::string name; // "" none
};

// The rooms with no Georama part and no villager text of their own, kept apart: the Muska Racka item shop (the game's
// e04talk message 240: "This is Odd Gaffer's Item Shop.").
struct Hand {
    const char *room;
    const char *text;
};

const Hand kHand[] = {
    {"i04h09", "Odd Gaffer's Item Shop"},
};

// The first line of a message, its quotation marks off: "\"Macho's House\"|..." is Macho's House.
std::string FirstLine(const std::string &text) {
    std::string line = text.substr(0, text.find('\n'));

    if (line.size() >= 2 && line.front() == '"' && line.back() == '"') {
        line = line.substr(1, line.size() - 2);
    }
    return line;
}

// coop-pal (Jep 12-09: French house names read "Maison de " with the name missing): a message with its control tags kept (DecodeMesFromBuffer
// strips them), and a character's name tag ("{name 1}", the game fills in the save's name for that character) made the one byte kNameMark + the
// character's number, for ForOthers to write; any other tag goes. English words the owner's house "My House" and has no tag.
constexpr char kNameMark = '';

std::string FirstLineWithNames(short *buffer, int mes_no) {
    short *saved = dc::game::CommonMenuMes3.buff;

    dc::game::CommonMenuMes3.buff = buffer;

    const short *codes = dc::game::CommonMenuMes3.GetTextLineDataTop(mes_no);

    dc::game::CommonMenuMes3.buff = saved;
    if (codes == nullptr) {
        return {};
    }

    const std::string raw = FirstLine(dc::text::GameTextDecode(codes));
    std::string       out;

    for (std::size_t at = 0; at < raw.size(); at++) {
        if (raw[at] != '{' || (at + 1 < raw.size() && raw[at + 1] == '{')) {
            out += raw[at];
            at += raw[at] == '{' ? 1 : 0;
            continue;
        }

        const std::size_t end = raw.find('}', at);

        if (end == std::string::npos) {
            break;
        }

        int who = 0;

        if (std::sscanf(raw.c_str() + at, "{name %d}", &who) == 1 && who >= 1 && who <= 9) {
            out += kNameMark;
            out += (char) ('0' + who);
        }
        at = end;
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

// The Georama's name for a town's building part: its message in atrames.bin, the first line.
std::string GeoramaPartName(short *georama, int town, int part) {
    const EDIT_PARTS_ATRA *atra = GetEditAtraPartsData(town, part);

    return atra != nullptr ? FirstLineWithNames(georama, 1000 + 200 * town + atra->msg_no) : std::string();
}

// coop-loadbase: a data file read whole into a buffer of its size (whole 2048-byte sectors and one more, as the town's mapinfo.cfg
// below), not zero-filled; nullptr when it is not there or past cap. DC_COOP_MUTATE=houses_zero_fill (twin): cap's bytes, zero-filled.
std::unique_ptr<char[]> ReadWhole(const char *path, std::size_t cap, int *got) {
    const std::uintmax_t size = Mutated("houses_zero_fill") ? cap - 4096 : dc::data::DataFileSize(path);

    if (size == 0 || size > cap - 4096) {
        return nullptr;
    }
    const std::size_t       bytes = ((std::size_t) size / 2048 + 2) * 2048;
    std::unique_ptr<char[]> buffer = Mutated("houses_zero_fill") ? std::make_unique<char[]>(bytes) : std::unique_ptr<char[]>(new char[bytes]);

    if (LoadFile2((char *) path, buffer.get(), got, 0) == 0) {
        return nullptr;
    }
    return buffer;
}

// coop-splittick (playtest 4: players 2 and 3 stood 8-9 frames on the split tick when player 1 went into a house): the table is built
// in a mode's load (WhereHousesWarm), never on a draw: built on the rows' first draw of a player in a house it opened 7 data files on
// the game thread mid-play, 33-45 ms. Built again only when the language changed (the Options' language takes hold at a load).
struct HouseTable {
    std::vector<HouseName> houses;
    bool                   built = false;
    int                    language = -1; // (LanguageCode it was built in)
};

HouseTable &Table() {
    COOP_LOCAL_FN(cache) static HouseTable table;
    return table;
}

void BuildHouses(std::vector<HouseName> &houses) {
    houses.clear();

    // The villagers' names (the mayor's room): editsys.bin; the Georama's part names: atrames.bin in the menu pack of the
    // game's language (the dir a_eng here). coop-loadbase: each read into a buffer of its own file's size (34 KB, 0.6 MB), not
    // 16 + 8 MB zero-filled: built on the rows' first draw of a player in a house (the tick after a door out apart), that fill
    // was 8-10 ms of the door's last press to control with two copies (none alone: no rows). DC_COOP_MUTATE=houses_zero_fill (twin): as before.
    int                     got = 0;
    std::unique_ptr<char[]> system = ReadWhole("gedit/system/editsys.bin", 16u << 20, &got);
    const bool              have_names = system != nullptr;
    const char *const       kLanguageDirs[] = {"a_jpn", "a_usa", "a_eng", "a_fre", "a_ger", "a_ita", "a_spa"};
    std::unique_ptr<char[]> pack;
    short                  *georama = nullptr;

    for (const char *dir : {LanguageCode >= 0 && LanguageCode < 7 ? kLanguageDirs[LanguageCode] : "a_eng", "a_eng"}) {
        char path[64];

        std::snprintf(path, sizeof path, "commenu/%s/emenu.pak", dir);
        if ((pack = ReadWhole(path, 8u << 20, &got)) != nullptr) {
            georama = reinterpret_cast<short *>(GetPackFile(reinterpret_cast<u_int *>(pack.get()), (char *) "atrames.bin", nullptr));
            if (georama != nullptr) {
                break;
            }
        }
    }

    for (int town = 0; town < 5; town++) {
        char path[64];

        std::snprintf(path, sizeof path, "gedit/e%02d/mapinfo.cfg", town + 1);

        const std::uintmax_t size = dc::data::DataFileSize(path);

        if (size == 0 || size > (1u << 20)) {
            continue;
        }

        std::vector<char> text(((std::size_t) size / 2048 + 2) * 2048, 0);

        if (LoadFile2(path, text.data(), &got, 0) == 0) {
            continue;
        }

        int         part = -1;
        std::size_t at = 0;

        while (at < (std::size_t) got) {
            std::size_t end = at;

            while (end < (std::size_t) got && text[end] != '\n') {
                end++;
            }

            const std::string line(&text[at], end - at);
            std::size_t       k = line.find_first_not_of(" \t");

            at = end + 1;
            if (k == std::string::npos) {
                continue;
            }

            int         n = 0;
            char        room[16] = "";
            const char *s = line.c_str() + k;
            const char *word_end = s;

            while (*word_end >= 'A' && *word_end <= 'Z' || *word_end == '_') {
                word_end++;
            }

            const std::string word(s, word_end);

            if (word.size() > 5 && word.compare(word.size() - 5, 5, "PARTS") == 0 && std::sscanf(word_end, " %d", &n) == 1) {
                part = n; // BLD_PARTS n, ON_RIVER_PARTS n: the building part the lines after it belong to
            } else if (word == "MAPJUMP" && std::sscanf(word_end, " %*d , \"%15[^\"]\"", room) == 1) {
                HouseName h{};

                std::snprintf(h.room, sizeof h.room, "%s", room);
                h.id = CoopWorldsInteriorId(room);
                h.town = town;
                h.part = part;
                if (part >= 0 && georama != nullptr) {
                    h.name = GeoramaPartName(georama, town, part);
                } else if (part < 0 && have_names && std::strcmp(room, "i01h06") == 0) {
                    h.name = dc::battlemenu::detail::DecodeMesFromBuffer(reinterpret_cast<short *>(system.get()), 1013) + "'s House"; // villager 13, "Mayor"
                }
                for (const Hand &hand : kHand) {
                    if (std::strcmp(hand.room, room) == 0) {
                        h.name = hand.text;
                    }
                }
                houses.push_back(h);
            }
        }
    }
}

double MsSince(std::chrono::steady_clock::time_point began) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

void Build(HouseTable &table, const char *where) {
    const auto began = std::chrono::steady_clock::now();

    BuildHouses(table.houses);
    table.built = true;
    table.language = LanguageCode;
    std::fprintf(stderr, "coop-whereis: the house names built %s (language %d, %zu rooms, %.1f ms)\n", where, (int) LanguageCode,
                 table.houses.size(), MsSince(began));
}

// The table as a load built it. A draw builds it only when no load has (DC_COOP_MUTATE=houses_on_draw, the twin: as before).
const std::vector<HouseName> &Houses() {
    HouseTable &table = Table();

    if (!table.built) {
        Build(table, "on a draw");
    }
    return table.houses;
}

// coop-six5 U6 (Jep 11-22: "the text for my house should read toans house or whatever toan was named in the save"): a name the game words
// for its own player ("My House", the Georama's part name) means nothing to the others: "<the save's name for Toan>'s House".
// DC_COOP_MUTATE=house_my_kept (twin): "My House", as before.
std::string ForOthers(const std::string &name) {
    if (Mutated("house_my_kept") || SaveData == nullptr) {
        return name;
    }

    // The save's name for a character, in the name entry's letters (battle_globals: from code 162, A to Z, then a to z; ten at most, 0 ends it),
    // not message text (GameTextDecode read past its end); empty when the save has none.
    const auto saved = [](int character) {
        const s16  *codes = SaveData->GetCharaName(character);
        std::string text;

        for (int i = 0; codes != nullptr && i < 10 && codes[i] != 0; i++) {
            const int c = codes[i];

            text += c >= 162 && c < 188 ? (char) ('A' + (c - 162)) : c >= 188 && c < 214 ? (char) ('a' + (c - 188)) : '?';
        }
        return text;
    };

    if (name.rfind("My ", 0) == 0) {
        const std::string toan = saved(0);

        return (toan.empty() ? std::string("Toan") : toan) + "'s " + name.substr(3);
    }

    // coop-pal: a name tag the language's own words keep ("Maison de {name 1}"): that character's name in the save
    std::string out;

    for (std::size_t at = 0; at < name.size(); at++) {
        if (name[at] != kNameMark || at + 1 >= name.size()) {
            out += name[at];
            continue;
        }

        const int         who = name[++at] - '1';
        const std::string text = saved(who);

        out += text.empty() ? std::string(who == 0 ? "Toan" : "") : text;
    }
    return out;
}

const char *RoomName(int room) {
    COOP_LOCAL_FN(own) static char out[80];
    for (const HouseName &h : Houses()) {
        if (h.id == room && !h.name.empty()) {
            std::snprintf(out, sizeof out, "%s", ForOthers(h.name).c_str());
            return out;
        }
    }
    return "a house";
}

const char *ActivityText(int activity) {
    switch (activity) {
    case kWhereScene:
        return " - in a scene";
    case kWhereGeorama:
        return " - Georama";
    case kWhereFishing:
        return " - fishing";
    case kWhereTalk:
        return " - talking";
    default:
        return "";
    }
}

// pt4-twoosmond (Jep 12-02: player 2 on B14's front, player 1 on its back half, his row read "B14" and they were taken for one place):
// a floor's back half says so. DC_COOP_MUTATE=whereis_half_off (twin): the floor alone, as before.
const char *BackWords(const Where &where, const char *words) {
    return where.half != 0 && !Mutated("whereis_half_off") ? words : "";
}

} // namespace

void WhereText(const Where &where, char *out, std::size_t size) {
    char place[80];

    if (where.together) {
        std::snprintf(out, size, "here%s", ActivityText(where.activity));
        return;
    }
    switch (where.kind) {
    case WhereKind::Unknown:
        std::snprintf(out, size, "?");
        return;
    case WhereKind::Away:
        std::snprintf(place, sizeof place, "on the way");
        break;
    case WhereKind::Town:
        if (where.room != 0) {
            std::snprintf(place, sizeof place, "%s, %s", TownName(where.map), RoomName(where.room));
        } else {
            std::snprintf(place, sizeof place, "%s", TownName(where.map));
        }
        break;
    case WhereKind::Dungeon:
        if (where.floor >= 0) {
            std::snprintf(place, sizeof place, "%s, floor %d%s", CoopWorldsDungeonName(where.map), where.floor + 1, BackWords(where, " (back half)"));
        } else if (where.floor == -1) {
            std::snprintf(place, sizeof place, "%s entrance", CoopWorldsDungeonName(where.map));
        } else {
            std::snprintf(place, sizeof place, "on the way to %s", CoopWorldsDungeonName(where.map));
        }
        break;
    }
    std::snprintf(out, size, "%s%s%s", where.stale ? "last seen: " : "", place, where.stale ? "" : ActivityText(where.activity));
}

// coop-six5 U6 (Jep 11-22: "exactly the shorthand the floor-select screen shows", short, no boss room's name): a dungeon floor as the dungeon's
// floor menu ("Select floor to be explored", menu_dungeon's DEnterMenu) labels its row: DrawDunEnterFloorName's word from the sheet kaisou, a
// row a dungeon, its number after it ("B 11" tightened to "B11" for the row) but for the Moon Sea's "No. n Craters" and the Gallery of Time's
// "n Years ago" (the floor's year, BtGetFloorLevel). The menu's painted board on a dungeon's last floor (its boss room) is left out.
void FloorWords(int dungeon, int floor, char *out, std::size_t size) {
    const int n = floor + 1;

    switch (dungeon) {
    case 0:
        std::snprintf(out, size, "B%d", n);
        return;
    case 1:
        std::snprintf(out, size, "Territory %d", n);
        return;
    case 2:
        std::snprintf(out, size, "Layer %d", n);
        return;
    case 3:
        std::snprintf(out, size, "Level %d", n);
        return;
    case 4:
        std::snprintf(out, size, "No.%d Craters", n);
        return;
    case 5:
        std::snprintf(out, size, "%d Years ago", BtGetFloorLevel(floor));
        return;
    default:
        std::snprintf(out, size, "Floor %d", n);
        return;
    }
}

// coop-six5 U6: a place in the party rows' short words: a floor as its dungeon names it, a house by its name, a town by its name.
void WhereShort(const Where &where, char *out, std::size_t size) {
    switch (where.kind) {
    case WhereKind::Unknown:
        std::snprintf(out, size, "?");
        return;
    case WhereKind::Away:
        std::snprintf(out, size, "on the way");
        return;
    case WhereKind::Town:
        std::snprintf(out, size, "%s", where.room != 0 ? RoomName(where.room) : TownName(where.map));
        return;
    case WhereKind::Dungeon:
        // (Jep 11-22: which dungeon too, "<dungeon> <floor>", the floor as its menu labels it)
        if (where.floor >= 0) {
            char floor[32];

            FloorWords(where.map, where.floor, floor, sizeof floor);
            std::snprintf(out, size, "%s %s%s", GameDungeonName(where.map), floor, BackWords(where, " (back)"));
        } else {
            std::snprintf(out, size, "%s", GameDungeonName(where.map));
        }
        return;
    }
}

// coop-six5 U6: a dungeon's name as the game writes it (its place names, meswin's message file: "Sun & Moon Temple", not the notices'
// "Sun and Moon Temple").
const char *GameDungeonName(int map) {
    static const char *const kNames[7] = {"Divine Beast Cave", "Wise Owl Forest", "Shipwreck", "Sun & Moon Temple", "Moon Sea", "Gallery of Time",
                                          "Demon Shaft"};

    return map >= 0 && map < 7 ? kNames[map] : CoopWorldsDungeonName(map);
}

// coop-splittick: at each mode's load (coop_boot's CoopAreaCardLoaded, every copy, players 1-6 alike).
void WhereHousesWarm() {
    HouseTable &table = Table();

    if (Mutated("houses_on_draw") || (table.built && table.language == LanguageCode)) {
        return;
    }
    Build(table, "in a load");
}

// coop-six5 U6 test hook (DC_COOP_TEST_FLOORWORDS): every house's name as the rows write it, once.
void WhereHousesForTest() {
    for (const HouseName &h : Houses()) {
        std::fprintf(stderr, "coop-partyhud: house %s (town %d) is \"%s\"\n", h.room, h.town, h.name.empty() ? "" : ForOthers(h.name).c_str());
    }
}

void WhereColour(coop::MaybePlayer player, unsigned char rgb[3]) {
    const PlayerRgb colour = PlayerColour(player); // coop-six: the one table (coop_actor)

    rgb[0] = colour.r;
    rgb[1] = colour.g;
    rgb[2] = colour.b;
}

const char *WhereColourName(int player) {
    return PlayerColourName(player);
}

int WhereLines(int viewer, const Where *table, int count, WhereLine *out, int max) {
    int        lines = 0;

    for (int k = 0; k < count && lines < max; k++) {
        const int player = k + 1;

        if (player == viewer) {
            continue;
        }

        Where where = table[k];
        // (the twin's own entry is never "together" with itself: as the bug drew it, its own place)
        WhereLine &line = out[lines++];

        line.player = player;
        WhereText(where, line.text, sizeof line.text);
        WhereColour(coop::PlayerAtSlot(k), line.rgb);
        line.dim = where.together;
    }
    return lines;
}

// coop-six5 U6 (Jep 11-22): no setting any more: the Where Is Everyone option is gone with its box (game.coop_whereis retired: its places
// are the party rows, which are there anyway).
bool WhereIsSetting() {
    return true;
}

int g_left_for_screen = 0; // coop-splitscreen: the lines WhereIsNow left out last (players on this split screen)
COOP_LOCAL(g_left_for_screen, "this copy's where-is HUD lines (presentation)");

int WhereIsNow(WhereLine *out, int max) {
    const int players = CoopWorldsPlayers();

    if (players < 2) {
        return 0;
    }

    Where table[kMaxPlayers];

    for (const PlayerNum p : Players()) {
        if (p.slot() < players && !CoopWorldsWhere(p, &table[p.slot()])) {
            table[p.slot()] = Where{};
        }
    }
    const int count = WhereLines(coop::PlayerToWire(CoopWorldsSelfPlayer()), table, players < kMaxPlayers ? players : kMaxPlayers, out, max);
    // coop-splitscreen (the developer 11-20): no line for a player who shares this player's split screen (they are in the next pane); every
    // other player's as before. SplitSameScreen asks the split session, so the pair agrees.
    int kept = 0;
    for (int i = 0; i < count; i++) {
        if (!SplitSameScreen(out[i].player)) {
            out[kept++] = out[i];
        }
    }
    g_left_for_screen = count - kept;
    return kept;
}

namespace {

// Whether the list may be drawn on this screen now, and if not why (for the log).
bool Shown(const char **why, bool setting_too = true) {
    if (coop::lobby::PlayingHidesHud("the where-is lines")) {
        *why = "the lobby's screen replaces the view";
        return false;
    }
    if (setting_too && !WhereIsSetting()) {
        *why = "game.coop_whereis is off";
        return false;
    }
    if (CoopWorldsPlayers() < 2) {
        *why = "single player";
        return false;
    }
    if (!CoopWorldsWhereIsFree(why)) {
        return false;
    }
    return true;
}

struct DrawLog {
    std::string said;
};
DrawLog g_draw_log;
COOP_LOCAL(g_draw_log, "this copy's where-is HUD lines (presentation)");

void SayDrawn(const std::string &now) {
    static const bool log = TestEnv("DC_COOP_TEST_WHEREIS") != nullptr;

    if (!log || now == g_draw_log.said) {
        return;
    }
    g_draw_log.said = now;
    std::fprintf(stderr, "coop-whereis: copy of p%d %s\n", coop::OwnPlayer().n(), now.c_str());
    std::fflush(stderr);
}

} // namespace

namespace {

struct HudPass {
    bool pass = false;
    int  seq = 0, list = 0, hud = 0;
};
HudPass g_pass;
COOP_LOCAL(g_pass, "this copy's where-is HUD lines (presentation)");

void SayPass() {
    static const bool log = TestEnv("DC_COOP_TEST_WHEREIS") != nullptr;

    if (!g_pass.pass || g_pass.list == 0 || g_pass.hud == 0) {
        return;
    }
    g_pass.pass = false;
    if (!log) {
        return;
    }
    std::fprintf(stderr, "coop-whereis: copy of p%d draw order: list %d, game HUD %d: %s\n", coop::OwnPlayer().n(), g_pass.list, g_pass.hud,
                 g_pass.list < g_pass.hud ? "UNDER" : "OVER");
    std::fflush(stderr);
}

} // namespace

void WhereIsHudBegin() {
    g_pass = HudPass{};
    g_pass.pass = true;
}

// coop-six5 U6: the party rows drawn in this HUD pass (their number in the pass's order, as the list's was).
void WhereIsRowsDrawn() {
    if (g_pass.pass && g_pass.list == 0) {
        g_pass.list = ++g_pass.seq;
        SayPass();
    }
}

void WhereIsHudDrawn() {
    if (g_pass.pass && g_pass.hud == 0) {
        g_pass.hud = ++g_pass.seq;
        SayPass();
    }
}

void DrawWhereIs() {
    const char *why = "";

    // coop-six5 U6 (Jep's A2): the box goes away, its places in the party rows: on a floor the HUD draws them under the status
    // (CoopDrawHud); in a town, where retail draws no status, here at its top left. DC_COOP_MUTATE=hud_rows_off (twin): the box.
    if (PartyRowsOn()) {
        const bool town = dc::game::mode == 2;
        const bool shown = town && Shown(&why, false);
        if (shown) { // (the setting hides the place rows alone: the bars stay, PartyRows)
            gfx::UiAnchorScope whole{gfx::UiAnchor{}};

            PartyRowsStatusBottom(-1);
            DrawPartyRows(44.0f); // (under the join notice's line at the top left)
        }
        // (the test's: each change of whether this copy's town rows are drawn, and why not)
        if (COOP_LOCAL_FN(log) static std::string said = "?"; town && TestEnv("DC_COOP_TEST_PARTYHUD") != nullptr && said != (shown ? std::string("drawn") : std::string(why))) {
            said = shown ? "drawn" : why;
            std::fprintf(stderr, "coop-partyhud: copy of p%d town rows %s%s at link tick %lld\n", coop::LinkPlayer().n(), shown ? "drawn" : "not drawn: ",
                         shown ? "" : why, NetplayLinkTick());
        }
        return;
    }
    if (!Shown(&why)) {
        SayDrawn(std::string("draws nothing: ") + why);
        return;
    }

    WhereLine lines[kMaxPlayers];
    const int count = WhereIsNow(lines, kMaxPlayers);

    if (count == 0) {
        SayDrawn("draws nothing: no other player");
        return;
    }

    // The placeholder: at the right, a line a player, in the whole frame (not under the floor HUD's anchor), 640 x 448 units.
    // Its top under the game's own top-right pieces (Jep's screenshots 11-12: the town's clock dial ends near 92, a floor's
    // "Floor N" badge and gate key near 62), each line's right edge at 624 (from the width it measured last frame).
    gfx::UiAnchorScope whole{gfx::UiAnchor{}};
    constexpr float    kRight = 640.0f - 16.0f;
    constexpr float    kTop = 100.0f;
    constexpr float    kStep = 13.0f;
    COOP_LOCAL_FN(own) static std::string measured[kMaxPlayers];
    COOP_LOCAL_FN(own) static float       width[kMaxPlayers] = {};
    std::string        said = "draws " + std::to_string(count) + " line(s) at the top right:";

    for (int i = 0; i < count; i++) {
        dc::text::caption::LineStyle style;
        char                         text[112];

        style.status_font = true;
        style.edge_width = 1.5f;
        style.fill[0] = lines[i].rgb[0];
        style.fill[1] = lines[i].rgb[1];
        style.fill[2] = lines[i].rgb[2];
        style.alpha = lines[i].dim ? 0.6f : 1.0f;
        std::snprintf(text, sizeof text, "P%d  %s", lines[i].player, lines[i].text);
        dc::text::caption::LineBounds bounds;
        const float                  w = measured[i] == text ? width[i] : 120.0f;

        dc::text::caption::DrawLine(text, kRight - w / 2.0f, kTop + kStep * (float) i, 9.0f, 1.0f, 200.0f, style, 1.0f, 1.0f, &bounds);
        measured[i] = text;
        width[i] = bounds.right > bounds.left ? bounds.right - bounds.left : w;
        said += std::string(" [") + text + "]";
    }
    SayDrawn(said);
    if (g_pass.pass && g_pass.list == 0) {
        g_pass.list = ++g_pass.seq;
        SayPass();
    }
}

namespace {

struct Case {
    const char *name;
    int         viewer;
    int         count;
    Where       table[3];
    const char *want; // the lines, "P<n> (<colour>) <text>" joined by " | "
};

std::string Joined(const WhereLine *lines, int count) {
    std::string s;

    for (int i = 0; i < count; i++) {
        char one[128];

        std::snprintf(one, sizeof one, "%sP%d (%s) %s", i > 0 ? " | " : "", lines[i].player, WhereColourName(lines[i].player), lines[i].text);
        s += one;
    }
    return s;
}

Where Town(int map, int room = 0, int activity = kWhereNone) {
    Where w;

    w.kind = WhereKind::Town;
    w.map = map;
    w.room = room;
    w.activity = activity;
    return w;
}

Where Dungeon(int map, int floor, int activity = kWhereNone) {
    Where w;

    w.kind = WhereKind::Dungeon;
    w.map = map;
    w.floor = floor;
    w.activity = activity;
    return w;
}

Where Together(Where w, int activity = kWhereNone) {
    w.together = true;
    w.activity = activity;
    return w;
}

Where Stale(Where w) {
    w.stale = true;
    return w;
}

// The text table: what each copy holds for every other player, both orientations, apart and together, and three players.
void RunTable() {
    const int mayor = CoopWorldsInteriorId("i01h06");
    const int other = CoopWorldsInteriorId("i01h01");
    const Case cases[] = {
        {"town, P1 sees P2", 1, 2, {Town(0), Town(0)}, "P2 (teal) Norune"},
        {"town, P2 sees P1", 2, 2, {Town(1), Dungeon(0, 0)}, "P1 (pink) Matataki"},
        {"house, P1 sees P2", 1, 2, {Dungeon(0, 2), Town(0, mayor)}, "P2 (teal) Norune, Mayor's House"},
        {"house, P2 sees P1", 2, 2, {Town(0, other), Town(0)}, "P1 (pink) Norune, My House"},
        {"floor N, P1 sees P2", 1, 2, {Town(1), Dungeon(1, 0)}, "P2 (teal) Wise Owl Forest, floor 1"},
        {"floor N, P2 sees P1", 2, 2, {Dungeon(0, 2), Town(0)}, "P1 (pink) Divine Beast Cave, floor 3"},
        {"entrance", 1, 2, {Town(0), Dungeon(1, -1)}, "P2 (teal) Wise Owl Forest entrance"},
        {"merged, P1 sees P2", 1, 2, {Town(0), Together(Town(0))}, "P2 (teal) here"},
        {"merged, P2 sees P1", 2, 2, {Together(Dungeon(0, 2)), Dungeon(0, 2)}, "P1 (pink) here"},
        {"merged, fishing", 2, 2, {Together(Town(0), kWhereFishing), Town(0)}, "P1 (pink) here - fishing"},
        {"apart, fishing", 1, 2, {Dungeon(0, 0), Town(0, 0, kWhereFishing)}, "P2 (teal) Norune - fishing"},
        {"apart, Georama", 2, 2, {Town(1, 0, kWhereGeorama), Town(0)}, "P1 (pink) Matataki - Georama"},
        {"apart, scene", 1, 2, {Town(1), Town(0, mayor, kWhereScene)}, "P2 (teal) Norune, Mayor's House - in a scene"},
        {"not heard for 30 s", 1, 2, {Town(1), Stale(Town(0))}, "P2 (teal) last seen: Norune"},
        {"not heard yet", 2, 2, {Where{}, Town(0)}, "P1 (pink) ?"},
        // Three players (design for three): every other player, in player order, never the viewer.
        {"3 players, P1 sees", 1, 3, {Town(0), Town(0, mayor), Dungeon(2, 3)}, "P2 (teal) Norune, Mayor's House | P3 (yellow) Shipwreck, floor 4"},
        {"3 players, P2 sees", 2, 3, {Together(Town(0)), Town(0), Dungeon(2, 3)}, "P1 (pink) here | P3 (yellow) Shipwreck, floor 4"},
        {"3 players, P3 sees", 3, 3, {Town(0), Town(0, mayor), Dungeon(2, 3)}, "P1 (pink) Norune | P2 (teal) Norune, Mayor's House"},
    };
    int right = 0;
    int total = 0;

    // coop-whereishouse: every room the towns' doors lead to, read from the game's mapinfo.cfg and message file: the text a
    // record in that room gets. The wants are what the game's data holds (Georama part name = the resident's); a room whose
    // part has no message in the file (Queens' and Muska Racka's, one shop of Matataki's) stays "a house".
    struct HouseCase {
        const char *room;
        int         town;
        const char *want;
    };
    static const HouseCase houses[] = {
        {"i01h01", 0, "My House"}, {"i01h011", 0, "My House"}, {"i01h02", 0, "Macho's House"}, {"i01h03", 0, "Laura's House"},
        {"i01h04", 0, "Claude's House"}, {"i01h05", 0, "Alnet's House"}, {"i01h051", 0, "Alnet's House"}, {"i01h06", 0, "Mayor's House"},
        {"i01h07", 0, "Dran's Windmill"}, {"i01h10", 0, "Paige's House"}, {"i01h11", 0, "Hag's House"},
        {"i02c09", 1, "Watermill 1"}, {"i02c15", 1, "Watermill 2"}, {"i02c16", 1, "Watermill 3"}, {"i02h01", 1, "Pao's house"},
        {"i02h02", 1, "Cacao's house"}, {"i02h03", 1, "Bunbuku's house"}, {"i02h04", 1, "Kye & Momo's house"}, {"i02h05", 1, "Baron's house"},
        {"i02h06", 1, "Couscous' house"}, {"i02h07", 1, "Gob's house"}, {"i02h08", 1, "Mushroom house"}, {"i02h10", 1, "Wise Owl Shop"},
        {"i03h04", 2, "Jack's"}, {"i03h05", 2, "Joker's"}, {"i03h06", 2, "Divining House"}, {"i03h07", 2, "Cathedral"},
        {"i03h08", 2, "Basker's"}, {"i03h081", 2, "Basker's"}, {"i03h09", 2, "King's Hideout"}, {"i03h10", 2, "Sheriff's Office"},
        {"i04h01", 3, "Chief Bonka's House"}, {"i04h02", 3, "Jibubu's House"}, {"i04h03", 3, "Zabo's House"}, {"i04h04", 3, "The 3 Sisters' House"},
        {"i04h05", 3, "Brooke's House"}, {"i04h06", 3, "Enga"}, {"i04h08", 3, "Toto's House"}, {"i04h09", 3, "Odd Gaffer's Item Shop"},
    };    for (const HouseCase &h : houses) {
        Where       w[2] = {Town(0), Town(h.town, CoopWorldsInteriorId(h.room))};
        WhereLine   line[kMaxPlayers];
        const int   n = WhereLines(1, w, 2, line, kMaxPlayers);
        std::string want = std::string(CoopWorldsTownName(h.town)) + ", " + h.want;
        const bool  ok = n > 0 && want == line[0].text;

        total++;
        right += ok ? 1 : 0;
        std::fprintf(stderr, "coop-whereis: table: house %s: \"%s\" %s%s%s\n", h.room, n > 0 ? line[0].text : "", ok ? "right" : "WRONG, want \"", ok ? "" : want.c_str(),
                     ok ? "" : "\"");
    }
    for (const Case &c : cases) {
        WhereLine  lines[kMaxPlayers];
        const int  n = WhereLines(c.viewer, c.table, c.count, lines, kMaxPlayers);
        const auto got = Joined(lines, n);
        const bool ok = got == c.want;

        total++;
        right += ok ? 1 : 0;
        std::fprintf(stderr, "coop-whereis: table: %s: \"%s\" %s%s%s\n", c.name, got.c_str(), ok ? "right" : "WRONG, want \"", ok ? "" : c.want,
                     ok ? "" : "\"");
    }
    std::fprintf(stderr, "coop-whereis: table: %d of %d right\n", right, total);
    std::fflush(stderr);
}

} // namespace

void WhereIsFrame() {
    static const char *test = TestEnv("DC_COOP_TEST_WHEREIS");

    if (test == nullptr) {
        return;
    }

    // What this copy holds for every other player, said when it changes (and the drawing, by DrawWhereIs).
    {
        COOP_LOCAL_FN(log) static std::string said = "\x01";
        WhereLine          lines[kMaxPlayers];
        const int          n = WhereIsNow(lines, kMaxPlayers);
        const std::string  now = n == 0 ? std::string("nothing (") + (CoopWorldsPlayers() < 2       ? "single player)"
                                                                     : g_left_for_screen > 0 ? "every other player shares this split screen)"
                                                                                             : "no other player)")
                                        : Joined(lines, n);

        // coop-lastseen: a list held unchanged past the stale time (DC_COOP_TEST_WHEREIS_STALE_MS, else 30 s), said once: a
        // player heard all that while still shows where it is, never "last seen" (w-whereis -Case split, A's long scene).
        COOP_LOCAL_FN(log) static auto      since = std::chrono::steady_clock::now();
        COOP_LOCAL_FN(log) static bool      held_said = false;

        if (now != said) {
            said = now;
            since = std::chrono::steady_clock::now();
            held_said = false;
            std::fprintf(stderr, "coop-whereis: copy of p%d holds: %s\n", coop::OwnPlayer().n(), now.c_str());
            std::fflush(stderr);
        } else if (!held_said && std::chrono::steady_clock::now() - since > std::chrono::milliseconds(30000)) {
            held_said = true;
            std::fprintf(stderr, "coop-whereis: copy of p%d held past the stale time (%d ms): %s\n", coop::OwnPlayer().n(), 30000, now.c_str());
            std::fflush(stderr);
        }
    }

    COOP_LOCAL_FN(test) static bool tabled = false;

    if (std::strstr(test, "table") != nullptr && !tabled && NetplayStateFileLoaded()) {
        tabled = true;
        RunTable();
        // (single player: the list's own check, from the live state: this copy is not linked)
        const char *why = "";

        std::fprintf(stderr, "coop-whereis: table: this copy shows the list: %s\n", Shown(&why) ? "yes" : (std::string("no, ") + why).c_str());
        std::fflush(stderr);
    }
}

} // namespace coop
