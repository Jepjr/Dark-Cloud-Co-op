#pragma once

#include "coop/game_ns.hpp"
#include "coop/player_no.hpp"

#include <cstddef>

// Co-op turns at the Georama (game.coop): in a town's build mode one player builds at a time. Player 1
// starts with the editor; whoever has it clicks R3 to pass it to the other. While player 2 has it the
// game's first pad reads player 2's controller, so the cursor, the parts menu, the camera and the
// build-mode pause all follow player 2, and the second pad reads nothing; the debug reads (On2, Down2,
// the L3/R3 debug buttons) stay player 1's alone. Leaving build mode hands the editor back to
// player 1.
//
// Which player has the editor is game state: it changes only on the two pads every copy of a linked
// game agrees on (game.netplay) and on the editor's own mode, so linked copies stay in lockstep.

// Passes the editor on an R3 click. pad_button_read calls it once a tick, before it reads pad 0.
void CoopGeoramaTick();

// The player whose controller the game's port reads this tick: port itself, or -1 for none.
int CoopGeoramaSource(int port);

// Buttons the game's port reads as released: the ones the new holder held when the editor came to
// it, until they let go, so a button held through the handoff does not press on the first tick.
int CoopGeoramaHeld(int port);

// Whether player 2 has the editor now.
bool CoopGeoramaPartnerHolds();

// Draws whose turn it is. EditMainDraw calls it in build mode.
void CoopGeoramaDraw();

// coop-party: session reset: the editor back to player 1 (CoopResetForSession).
void CoopGeoramaResetForSession();

// coop-town: player 2's own Georama in a linked town (coop_georama_own.cpp). CoopGeoramaBuildersTick: each tick of the town,
// both copies, after the town's own mode step: her Select opens or closes it, and while it is open her editor steps.
// CoopP2Building: whether it is open now. Reset with the session (CoopResetForSession).
bool CoopP2Building();
bool CoopGeoramaWalkerBuilds(coop::MaybePlayer player); // (coop-a3-georamawalkers: by player; the int entry for callers not yet typed)
bool CoopGeoramaWalkerBuilds(int player); // coop-daytrans2: walker n's (1 up) own Georama open, every copy alike (the game's player's: retail's mode)
// coop-integrate1118: the steer row's port the Georama cursor's move reads (editloop.cpp MoveEditCursor): 1 while player 2's editor is
// in the globals (her own Georama's step), else 0. CoopP2GeoramaCameraAngle: her own Georama's view angle as this copy shows it
// (false while it is shut): the yaw her steer row carries then.
int  CoopGeoramaStepPort();
// coop-six5 (N5): the player whose own Georama editor steps now (players 2-6), 0 none.
int  CoopGeoramaStepPlayer();
bool CoopP2GeoramaCameraAngle(float *angle);
// coop-georamabar (a test's): player's (1 up) own Georama editor's menu mode (EditMenuStatus.mode: -1 the main Georama, a part placed
// or moved else), -9 while its own Georama is not open in its main view (shut, its parts menu, its pause). Player 1's: his own editor.
int CoopGeoramaEditorMode(int player);
// Whether her parts menu is open or opening (the town's own menus wait meanwhile), and the mode her copy draws
// the frame in while her Georama is open (-1 when it is shut).
bool CoopP2MenuOpen();
// coop-sixfold: whether another builder's Georama holds what the game's player opens (menu_no: ED_MENU_NONE his Georama, ED_MENU_EDIT his
// parts menu, another his walk's menu): any builder's open parts menu unless both run local (coop-stage4, coop-p1parts).
bool CoopGeoramaHolds(int menu_no);
// coop-p1parts: his parts menu run local (coop_georama_own.cpp): a parts menu of either open local (every copy keeps EditSave's state
// alike); shut here and its command on the way (his copy draws his Georama meanwhile).
// coop-pt1111d: player 1's Georama (its edit or its parts menu, as ::GameMode has it) runs off her town menu's engine, so hers may open
// beside it (false when his parts menu would share her copy's engine: HisPartsMenuOnHerEngine).
bool CoopP1GeoramaBesideHerMenu();
// coop-pt1108: a local menu's writes to the chip boards and the parts' records as pokes, around its step (collect) or draw (the overlay only).
void CoopPartsWritesBegin(bool collect);
void CoopPartsWritesEnd();
// coop-sixfold: the game's player's parts menu, by its builder: its opening (null blocks: made on this copy? else the making) and its step.
bool CoopGeoramaPartsMenuOpen(int *texture_blocks, int start_at_atora);
bool CoopPartsMenuLocalOpen();
bool CoopP1PartsMenuShutHere();
int  CoopGeoramaPartsMenuStep(); // (0 open, 1 shut, 2 shut drawing the town: coop-pt1108)
// coop-stage4: sets the parts menu's close command's handler (kCmdGeoMenu), every copy (coop_fullmenu's FullMenuCommandHandlers).
void CoopP2GeoramaCommandHandler();
// Around the town's mode step (after false: before it; true: after it): a part the game's player puts down on a walker puts them out of it
// (coop-georamavillagers: and the villagers walk on through the town's Georama).
void CoopGeoramaTownStep(bool after);
void CoopGeoramaLeaveVillagers(float (*at)[4]); // coop-pt1109c: as a Georama ends, retail's placement for the villagers a new part blocks
void CoopGeoramaDrawVillagers(); // coop-georamavillagers: the villagers in a Georama's frame (from CoopGeoramaDrawWalker)
// Around the town's frame on her copy while her Georama is open: her editor in the globals for its drawing.
// In a Georama frame, after this copy's own cursor (pass 1 and 2, as DrawPartsCursor): the other builder's hand cursor
// and the part it holds, from that editor's state. Drawing only (Jep's playtest, 2026-10-21).
void CoopGeoramaDrawOtherCursor(int pass);
// The other builder's hand (2D, beside ParamDraw's own); logs "coop-georama: pN drew player M's hand" once a second.
void CoopGeoramaDrawOtherHand();
void CoopGeoramaDrawEditorBegin();
// Her Georama's view (her camera's matrix and eye) on her copy while it is open; false otherwise.
bool CoopP2DrawCamera(float (*view)[4], float *eye);
void CoopGeoramaDrawEditorEnd();
int  CoopP2DrawnMode();
// Around the town's frame on her copy while her parts menu is open: it is drawn into a target nobody sees.
void CoopGeoramaTownFrameBegin();
void CoopGeoramaTownFrameEnd();
void CoopGeoramaBuildersTick();
// coop-stage4 4d: this copy's player builds apart, which holds no merge; parked as the link starts (not his as the stayer), and pressing its own
// Select once landed (OwnInput).
bool CoopGeoramaCarries();
void CoopGeoramaPark(int player);
void CoopGeoramaLeaveHosts(int player); // issue 333: a joiner gone apart out of player 1's Georama
bool CoopGeoramaParkedPress(int player);
void CoopGeoramaParkForget(); // the session ends on this copy, or player 1 loads a save
// coop-stage4 r4: her Georama as the stayer goes on through the merge as her own (her copy, as the link starts), carried with the set.
void           CoopGeoramaHerToOwn();
void           CoopGeoramaOwnToGame(); // coop-georamasplit: at a split, on her staying copy, her own Georama becomes the game's
unsigned char *CoopGeoramaSyncBytes(std::size_t *size);
void           CoopGeoramaSyncTake();
void           CoopGeoramaSyncClear();
void           CoopGeoramaSyncApply();
void           CoopGeoramaTestPickApart();
void CoopP2GeoramaResetForSession();
