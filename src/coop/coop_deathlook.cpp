// coop-deathmenub (Jep 11-30, his pick B): the death menu drawn as retail's own (the member change in its mode 1, menu_dungeon.cpp
// CharaChangeDraw), with co-op's one line under it: "[Triangle] Request help", a prompt in a help window of retail's own kind (no row of
// the menu: the hand never goes to it). Over the live world (retail draws its still frame: FrameImageDraw), dimmed as retail dims it.
#include "coop/coop_deathmenu.hpp"

#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_core.hpp"    // g_bodies, PlayerSlot
#include "coop/coop_actor.hpp"   // kMaxPlayers
#include "coop/coop_player.hpp"  // ResidentPlayer
#include "coop/coop_state.hpp"   // COOP_LOCAL
#include "coop/coop_wheel.hpp" // CoopWheelFacesTexture, CoopQuickChrMes
#include "coop/netplay.hpp"
#include "coop/coop_members.hpp" // G2 round 3: BodyMember, BodyDown

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "clsmes.hpp"
#include "dun/gameloop.hpp" // UserStatus
#include "gameutil.hpp" // MesWinTexBuff_*
#include "main.hpp"     // SystemMes
#include "mathconst.h"  // PI, TWO_PI
#include "snd.hpp"      // setbilinear
#include "memcard.hpp"  // DrawMenuWaku, DrawMenuNumber, MenuHelpWinDraw, DrawMenuObjectVibe, StayTex, CursorVibeCnt
#include "menu_draw.hpp"
#include "menuetc.hpp"   // CommonMenuMes3
#include "platform/glyphs.hpp"
#include "text/glyph_draw.hpp"
#include "texture.hpp"
#include "ui/framework.hpp"
#include "userstatus.hpp"

namespace dc::game {
void ResetMenuMes(ClsMes *mes); // menu_draw.cpp's (coop-deathblank: out of its anonymous namespace, recipe 0060)
} // namespace dc::game

namespace coop {

namespace {

constexpr int   kRingX = 0x128, kRingY = 0xD8; // retail's QuickCharaPos (BtMiniChrSelect's blocks)
constexpr float kRingLong = 60.0f;             // changeMenu_long
constexpr int   kTextX = 200, kTextY = 190;    // CharaChangeInit's CommonMenuMes3 place
constexpr int   kRowPitch = 0x18;
// The prompt: a help window of retail's kind under the text window, one row's gap below its last row (the window centred as retail's
// is, its rows at text_y + 0x10 and + 0x28), right-aligned with it, clear of the gilda panel (retail's 0x138). Retail's frame
// (debug/scratch/down-revive/look/p1-330.png): the box ends y 254 of 480, the gilda starts 317.
constexpr int kPromptW = 200, kPromptH = 44;
int g_prompt_x = 0;
COOP_LOCAL(g_prompt_x, "this copy's death menu windows (presentation)");
int g_prompt_y = 0;
COOP_LOCAL(g_prompt_y, "this copy's death menu windows (presentation)");

// Its own windows (retail's CommonMenuMes3 and 1 belong to the menus): the text window and the Stand-in help's words.
ClsMes g_text_mes;
COOP_LOCAL(g_text_mes, "this copy's death menu windows (presentation)");
ClsMes g_help_mes;
COOP_LOCAL(g_help_mes, "this copy's death menu windows (presentation)");
short *g_mes_file = nullptr;
COOP_LOCAL(g_mes_file, "this copy's death menu windows (presentation)");
int g_made = -1;
COOP_LOCAL(g_made, "this copy's death menu windows (presentation)");
float g_hand[2] = {0.0f, 0.0f};
COOP_LOCAL(g_hand, "this copy's death menu windows (presentation)");
int g_drawn = 0;
COOP_LOCAL(g_drawn, "this copy's death menu windows (presentation)");

bool Ready() {
    short *file = CoopQuickChrMes();

    if (file == nullptr) {
        return false;
    }
    if (file != g_mes_file) {
        g_mes_file = file;
        // (retail's own windows' settings, font and frame, as its menus have them: copies of CommonMenuMes3 and 1; PC-02's frame of a
        // fresh ClsMes drew its words a tenth larger than retail's)
        g_text_mes = CommonMenuMes3;
        g_help_mes = CommonMenuMes1;
        for (ClsMes *m : {&g_text_mes, &g_help_mes}) {
            // coop-deathblank (Jep 12-05): emptied as retail's menus empty theirs (ResetMenuMes). The copy is taken when the menu first
            // draws, so it held whatever the player's last menu left in the shared window: a weapons page shut by the player going
            // down left its row places (line_pos at 132 368), and the words drew there, under the Stand-in panel, the box blank. It
            // also kept that menu's message (MakeMesWin of the same number lays nothing out), cursor and fade (edge_alpha).
            // DC_COOP_MUTATE=deathmenu_stale (twin): the copy as it was.
            if (!Mutated("deathmenu_stale")) {
                ResetMenuMes(m);
            }
            m->tex_block = 0x1A;
            m->SetBuff(file);
            m->SetBuff_system(SystemMes);
        }
        g_text_mes.tex_buff = MesWinTexBuff_11;
        g_help_mes.tex_buff = MesWinTexBuff_01;
        g_text_mes.Preset(MES_PRESET_SYSTEM);
        g_help_mes.Preset(MES_PRESET_SYSTEM);
        g_text_mes.auto_pos = MES_POS_CENTRE; // (retail's draw: centred every frame)
        g_text_mes.text_x = kTextX;
        g_text_mes.text_y = kTextY;
        g_help_mes.MakeMesWin(3); // "Stand-in\nPowder"
        g_made = -1;
    }
    return true;
}

// coop-deathblank: of a framed window's letters shown now, how many stand in its frame, placed as DrawMesWin places them (its row's
// line_pos when it has one, else text_x / text_y); *letters: all of them. The draw's log reads it (a word drawn off its box is a blank box).
int LettersInWindow(const ClsMes &mes, int *letters) {
    const int offset_y = mes.centre_rows != 0 ? mes.char_height * (mes.rows - mes.text_rows) >> 1 : 0;
    const int frame_x = mes.text_x - 0x10;
    const int frame_y = mes.text_y + offset_y - 0xE;
    const int frame_w = mes.stay_width > 0 ? mes.stay_width : mes.char_width * mes.text_columns + 0x20;
    const int frame_h = mes.stay_height > 0 ? mes.stay_height : mes.char_height * mes.text_rows + 0x1C;
    int       inside = 0;

    *letters = 0;
    for (int i = std::max(0, mes.text_from); i < mes.text_no && i < MES_WIN_LINE_MAX; i++) {
        const MES_WIN_LINE &line = mes.win_line[i];

        if (line.code < -0x300 || line.code >= -0x251 || mes.char_height <= 0) {
            continue; // (not a letter DrawMesWin draws)
        }
        const int row = line.y / mes.char_height;
        const bool placed = row >= 0 && row < (int) std::size(mes.line_pos) && mes.line_pos[row].x >= 0 && mes.line_pos[row].y >= 0;
        const int  x = placed ? line.x + mes.line_pos[row].x : line.x + mes.text_x;
        const int  y = placed ? line.y + mes.line_pos[row].y - row * mes.char_height : line.y + mes.text_y + offset_y - 3;

        ++*letters;
        inside += x >= frame_x && x < frame_x + frame_w && y >= frame_y && y < frame_y + frame_h;
    }
    return inside;
}

// The prompt line: retail's help window, the pad's own Triangle (its art, as the game's text draws a button; retail's font art without
// one), then "Request help" in the game's message font.
void DrawPrompt(int alpha) {
    const int kPromptX = g_prompt_x, kPromptY = g_prompt_y;

    MenuHelpWinDraw(kPromptX, kPromptY, (kPromptW - 48) / 16.0f, (kPromptH - 44) / 16.0f, alpha);
    MenuTextureReload(0x1A);
    constexpr int kSlot = 22;
    const int     mid = kPromptY + kPromptH / 2;
    glyphs::Image image;

    if (glyphs::Find(glyphs::Button::Triangle, image)) {
        dc::text::GlyphDrawSlot(glyphs::Button::Triangle, CRect_i_(kPromptX + 14, mid - kSlot / 2, kSlot, kSlot), alpha);
    } else {
        dc::ui::Label mark("{triangle}", dc::ui::ColorWhite, dc::ui::Alignment::Center, true, 1.0f);

        mark.Draw(kPromptX + 14 + kSlot / 2, mid - 11, alpha);
    }
    dc::ui::Label words(deathrules::kRowRequest, dc::ui::ColorWhite, dc::ui::Alignment::Left, true, 1.0f);

    words.Draw(kPromptX + 14 + kSlot + 8, mid - 11, alpha);
}

} // namespace

bool DrawDeathMenuRetail(coop::MaybePlayer local, int cursor, bool grey, bool waits, int gilda, int powders) {
    int       block = -1;
    CTexture *faces = CoopWheelFacesTexture(&block);

    if (faces == nullptr || UserStatus == nullptr || !Ready()) {
        return false;
    }
    const int alpha = 0x80;

    setbilinear(0);
    AllFadeForMenu(0x40); // (retail's dim of its menus, over the world going on)

    // The ring: each party member's portrait round the fallen one at the front (retail's turn 0: the menu opens on its own member).
    MenuTextureReload(block);
    const int   member = BodyMember(local); // (the resident's the game's, the others' their bodies': coop_members' one rule)
    const int   party = std::max<int>(1, UserStatus->party_size);
    const float step = TWO_PI / party;

    for (int chara = 0; chara < party; chara++) {
        int slot = chara - member;

        if (slot < 0) {
            slot += party;
        }
        const float angle = PI + step * slot;
        const float x = kRingX + kRingLong * std::cos(angle);
        const float y = kRingY + kRingLong * std::sin(angle);
        const int   u = chara > 2 ? (chara - 3) * 0x30 : chara * 0x30;
        const int   v = chara > 2 ? 0x30 : 0;
        const int   shade = UserStatus->hp[chara] <= 0 ? 0x40 : 0x80;

        DrawMenu2DSprite(faces, CRect_i_(x, y, 0x30, 0x30), CRect_i_(u, v, 0x30, 0x30), shade, shade, shade, alpha);
    }
    if (CTexture *frame = TexManager.GetTexture((char *) "stayframe", -1); frame != nullptr) {
        DrawMenuWaku(kRingX - kRingLong - 11.0f, kRingY - 12, 0x34, 0x34, 0, frame, 0x80);
    }

    // The text window: qchr.mes 1 ("Use Stand-in Powder." / "Leave (1/2 the $)"), 2 with the first row greyed (a Limited Zone).
    const int message = grey ? 2 : 1;

    if (g_made != message) {
        g_text_mes.MakeMesWin(message);
        g_made = message;
    }
    g_text_mes.stay_frame = true;
    g_text_mes.auto_pos = MES_POS_CENTRE;
    MenuTextureReload(g_text_mes.tex_block);
    g_text_mes.Step();
    g_text_mes.DrawMesWin();
    // (the window centres itself; its rows stand where retail's hand and ours point, kTextY + 0x10 and + 0x28: retail's frame. The
    // text_x / text_y the centring leaves are not that place, so the hand and the prompt go by retail's own numbers, as its cursor does)
    g_prompt_y = std::min(kTextY + 0x10 + 2 * kRowPitch + 0x0C, 0x138 - kPromptH - 2);
    g_prompt_x = kTextX + 0x18;

    // The gilda and the Stand-in Powders, as retail's panels show them (CharaChangeDraw's mode-1 block).
    MenuTextureReload(block);
    DrawMenu2DSprite(faces, CRect_i_(0x5C, 0x138, 0x1A, 0x1B), CRect_i_(0xA6, 0, 0x1A, 0x1C), alpha);
    DrawMenu2DSprite(faces, CRect_i_(0x76, 0x138, 0x30, 0x1B), CRect_i_(0xC0, 0, 0x20, 0x1C), alpha);
    DrawMenu2DSprite(faces, CRect_i_(0xA6, 0x138, 0x1A, 0x1B), CRect_i_(0xE0, 0, 0x1A, 0x1C), alpha);
    RECT value_digits = {0x70, 0x74, 0xC, 0xC};
    DrawMenuNumber(gilda, 0xB7, 0x140, faces, value_digits, 0, alpha);
    const int   lang = GetMenuLangFlag();
    const float help_width[7] = {10.6f, 10.6f, 10.6f, 14.0f, 12.0f, 11.8f, 10.7f};
    MenuHelpWinDraw(100, 0x154, help_width[lang >= 0 && lang < 7 ? lang : 0], 0.9f, alpha);
    const unsigned char count_shift[7] = {0, 0, 0, 56, 28, 16, 0};
    int                 count_x = count_shift[lang >= 0 && lang < 7 ? lang : 0];
    MenuTextureReload(block);
    DrawMenu2DSprite(faces, CRect_i_(0x76, 0x164, 0x20, 0x20), CRect_i_(0, 0x60, 0x20, 0x20), alpha);
    DrawMenu2DSprite(faces, CRect_i_(count_x + 0x104, 0x16C, 0x10, 0x10), CRect_i_(0x20, 0x60, 0x10, 0x10), alpha);
    MenuTextureReload(g_help_mes.tex_block);
    g_help_mes.line_pos[0].x = 0xA0;
    g_help_mes.line_pos[0].y = 0x15E;
    g_help_mes.line_pos[1].x = 0xA6;
    g_help_mes.line_pos[1].y = 0x172;
    g_help_mes.Step();
    g_help_mes.DrawMesWin();
    if (CTexture *stay = TexManager.GetTexture((char *) "stayframe", -1); stay != nullptr) {
        RECT count_digits = {0, 0x9E, 0xC, 0x12};

        count_x += 0x122 + (count_digits.width >> 1) * GetNumberKeta(powders);
        DrawMenuNumber(powders, count_x, 0x16C, count_digits, stay, 0, 0, SCREEN_HEIGHT, alpha);
    }

    // The prompt under the box (Jep's B): its own window, never a row; the hand stays on retail's two.
    DrawPrompt(waits ? alpha / 2 : alpha);

    // The hand on its row, gliding there as retail's does (a quarter of the way each frame).
    const float to_x = kTextX - 0x1E;
    const float to_y = kTextY + 0x10 + std::clamp(cursor, 0, 1) * kRowPitch;

    g_hand[0] = g_drawn == 0 ? to_x : g_hand[0] + (to_x - g_hand[0]) / 4.0f;
    g_hand[1] = g_drawn == 0 ? to_y : g_hand[1] + (to_y - g_hand[1]) / 4.0f;
    if (++CursorVibeCnt > 1080000) {
        CursorVibeCnt = 0;
    }
    DrawMenuObjectVibe((int) g_hand[0], (int) g_hand[1], 1, 0x40);
    setbilinear(1);

    if (g_drawn++ % 60 == 0) {
        int       letters = 0;
        const int inside = LettersInWindow(g_text_mes, &letters);

        std::fprintf(stderr, "coop-deathmenu: retail's death menu drawn on player %d's screen: message %d, hand on row %d at (%d %d), prompt at (%d %d %d %d)%s, "
                     "%d frames; its words: %d of %d letters in its window\n", local.n(), message, std::clamp(cursor, 0, 1), (int) to_x, (int) to_y, g_prompt_x,
                     g_prompt_y, kPromptW, kPromptH, waits ? " (waiting)" : "", g_drawn, inside, letters);
    }
    return true;
}

void DrawDeathMenuRetailReset() {
    g_drawn = 0;
}

} // namespace coop
