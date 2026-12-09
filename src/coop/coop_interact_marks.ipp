// coop_interact.cpp's part: the key picker drawn, the partner and revive marks. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

void DrawOneKeyPick(int player) {
    const KeyPick &g_pick = g_picks[player - 1];
    const int      local = coop::PlayerToWire(coop::LinkPlayer()); // (the key windows are by number)

    COOP_LOCAL_FN(log) static bool said[kMaxPlayers] = {};

    if (!g_pick.open) {
        said[player - 1] = false;
        g_key_window_fresh[player - 1] = true; // coop-keylook
    }

    if ((!g_pick.open && g_pick.note_ticks == 0) || (local != 0 && local != player)) {
        return;
    }

    // coop-doorprompt: once per opening, which player's picker this copy draws (the tests read whose screen shows it).
    if (g_pick.open && !said[player - 1]) {
        said[player - 1] = true;
        std::fprintf(stderr, "coop: player %d's key picker%s drawn on this copy (player %d)\n", player, g_pick.town ? " at the cave door" : "", local);
        std::fflush(stderr);
    }

    dc::text::caption::LineStyle style;

    style.status_font = true;
    style.edge_width = 1.5f;

    static const spRGBA kBack = {0x08, 0x10, 0x48, 0x70};
    const int           kLeft = player == 1 ? 40 : 400; // his on the left, hers (any other player's) on the right (couch: both)
    constexpr int       kTop = 150;
    const float         kCentre = kLeft + 100.0f;

    if (!g_pick.open && DrawTextInGameWindow(Mutated("textwin_four") ? player + 1 : kMaxPlayers + player - 1, player, local, g_pick.note, 1, -1)) { // coop-keylook: the game's window
        return;
    }
    if (!g_pick.open) {
        set2DSpriteC4(Vif1Packet, CRect_i_(kLeft, kTop - 4, 200, 20), (spRGBA *) &kBack, (spRGBA *) &kBack, (spRGBA *) &kBack,
                      (spRGBA *) &kBack);
        dc::text::caption::DrawLine(g_pick.note, kCentre, (float) kTop, 8.0f, 1.0f, 190.0f, style, 1.0f, 1.0f, nullptr);
        return;
    }

    if (DrawKeyWindow(g_pick, player, local)) {
        return;
    }

    // Nine rows at most, scrolled with the cursor (as the overlay's pages scroll).
    int first = std::max(0, std::min(g_pick.cursor - 4, g_pick.count - 9));
    int shown = std::min(g_pick.count - first, 9);

    set2DSpriteC4(Vif1Packet, CRect_i_(kLeft, kTop - 4, 200, 30 + 11 * shown), (spRGBA *) &kBack, (spRGBA *) &kBack,
                  (spRGBA *) &kBack, (spRGBA *) &kBack);
    dc::text::caption::DrawLine("Use which item?", kCentre, (float) kTop, 8.0f, 1.0f, 190.0f, style, 1.0f, 1.0f, nullptr);

    for (int row = 0; row < shown; row++) {
        int                i = first + row;
        bool               current = i == g_pick.cursor;
        dc::text::caption::LineStyle row_style = style;
        std::string        text = PickItemName(g_pick.items[i].item) + (g_pick.items[i].shared ? "  (shared)" : "");

        if (current) {
            row_style.fill[2] = 120;
            text = "> " + text;
        }

        dc::text::caption::DrawLine(text, kCentre, (float) kTop + 12.0f + 11.0f * row, 8.0f, 1.0f, 190.0f, row_style, current ? 1.0f : 0.75f,
                          1.0f, nullptr);
    }

    dc::text::caption::DrawLine("X use   O close", kCentre, (float) kTop + 14.0f + 11.0f * shown, 7.0f, 1.0f, 190.0f, style, 0.8f,
                      1.0f, nullptr);
}

void DrawKeyPick() {
    for (const coop::PlayerNum player : coop::Players()) { // (coop-six6: players 3-6's own on their own copies)
        DrawOneKeyPick(coop::PlayerToWire(player)); // (the key picks are by number)
    }
}

} // namespace coop

// coop-dungeonp2
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void CRandomItem::Draw() {
    // On the partner's own copy the floor is drawn round her (CoopViewFrame), so her items draw within
    // 200 of her rather than of the player (Jep: P2 can't see drops). Draw only: CheckPosition's
    // distance[], which the tick reads, is untouched. DC_COOP_MUTATE=dropview is the twin.
    bool          own_view = CoopViewFrame() != CharaFrame && !coop::Mutated("dropview");
    sceVu0FVECTOR viewer;
    // coop-r3-gaps (Jep 11-28, same rules): the body this copy's floor is drawn round (ViewSlot: CoopViewFrame's), not player 2's: the
    // cursor read out of any scope was slot 1's, so on player 3's copy its own items far from player 2 never drew. DC_COOP_MUTATE=
    // drop_view_two (twin): player 2's body, as before.
    // (R3 S11, Jep 11-29: read only when the view is another body's: round the game's player the tick's distance[] serves, and a joiner's
    // copy apart, its own player the game's, read its own slot, a record no step keeps)
    if (own_view) {
        coop::BodyScope view(coop::Mutated("drop_view_two") ? coop::PlayerSlot(2) : coop::ViewSlot());
        sceVu0CopyVector(viewer, coop::CurBody().pos);
        viewer[3] = 1.0f;
    }

    for (int i = 0; i < 32; i++) {
        if (id[i] == -1 || (own_view ? DistVector(position[i], viewer) : distance[i]) > 200.0f) {
            continue;
        }

        sceVu0FVECTOR draw_position;
        int           texel_x = 0; // 9418a550 starts both at 0
        int           texel_y = 0;
        sceVu0CopyVector(draw_position, position[i]);
        draw_position[1] += 8.0f * sinf(phase[i]);

        if (amount[i] != -1) {
            texel_x = 0x40;
            texel_y = 0;
        } else {
            switch (item_no[i]) {
                case ITEM_DRAN_S_CREST:
                case ITEM_HOOK:
                case ITEM_KING_S_SLATE:
                case ITEM_GUN_POWDER:
                case ITEM_CLOCK_HANDS:
                case ITEM_POINTY_CHESTNUT:
                case ITEM_BLACK_KNIGHT_CREST:
                    texel_x = 0;
                    texel_y = 0;
                    break;
                case ITEM_SHINY_STONE:
                    texel_x = 0x40;
                    texel_y = 0x40;
                    break;
                case ITEM_RED_BERRY:
                    texel_x = 0;
                    texel_y = 0x40;
                    break;
                default:
                    texel_x = 0x40;
                    texel_y = 0xC0;
                    break;
            }

            if (item_no[i] >= ITEM_ATTACH_START && item_no[i] < ITEM_ATTACH_ELEMENT_END) {
                texel_x = 0;
                texel_y = 0x80;
            }

            if (item_no[i] >= ITEM_ATTACH_SLAYER_START && item_no[i] < ITEM_ATTACH_SLAYER_END) {
                texel_x = 0x40;
                texel_y = 0x80;
            }
        }

        BtSet3DCellModel(draw_position, gold_texture, 3.5f, texel_x, texel_y, 0x40, 0x40, 0x80);
        CamTestDropDrawn(position[i]);
    }
}
} // namespace dc::game

namespace coop {

// coop-p2marks: DC_COOP_P2MARK_OFF=T (the mark test's frame check): her mark is not drawn at press-clock ticks T to T+2, both
// copies alike, so one frame of each screen shows the same moment without it.
bool PartnerMarkHeld() {
    static const int off = TestEnvInt("DC_COOP_P2MARK_OFF", -1);
    const std::int64_t clock = off >= 0 ? NetplayTestPressClock() : -1;

    return Mutated("nomarks") || (off >= 0 && clock >= off && clock <= off + 2);
}

// Draws the game's "!" at at (a point over her head, which bobs as his does) and notes where on screen it went (640x480).
// With DC_COOP_DEBUG, once a second: how many of the last 60 frames drew it and where, for the test's frame check.
namespace {
int g_mark_frames = 0; // (DrawPartnerMarkAt's log window: frames and the ones that drew it)
COOP_LOCAL(g_mark_frames, "this copy's drawing: what it drew and how (presentation)");
int g_mark_shown = 0;
COOP_LOCAL(g_mark_shown, "this copy's drawing: what it drew and how (presentation)");
int g_seat_mark_frames[kMaxPlayers] = {}; // coop-six6: players 3-6's marks' log windows, by slot
COOP_LOCAL(g_seat_mark_frames, "this copy's drawing: what it drew and how (presentation)");
int g_seat_mark_shown[kMaxPlayers] = {};
COOP_LOCAL(g_seat_mark_shown, "this copy's drawing: what it drew and how (presentation)");
} // namespace

void PartnerMarkLogReset() {
    g_mark_frames = 0;
    g_mark_shown = 0;
    for (int slot = 0; slot < kMaxPlayers; slot++) {
        g_seat_mark_frames[slot] = g_seat_mark_shown[slot] = 0;
    }
}

void DrawPartnerMarkAt(CFrame *mark, const float *at, bool drawn, int player) {
    const int   slot = PlayerSlot(player);
    const bool  seat = slot >= 2; // (coop-six6: players 3-6's marks keep their own log window, their own line)
    int        &frames = seat ? g_seat_mark_frames[slot] : g_mark_frames;
    int        &shown = seat ? g_seat_mark_shown[slot] : g_mark_shown;
    COOP_LOCAL_FN(log) static int screen_at[kMaxPlayers][2] = {}; // (coop-seat3r2: each player's own; one pair of numbers for all before)

    if (drawn && mark != nullptr && InteractMarkShown("partner")) { // (coop-gapmark: none in this copy's player's own scene)
        float point[4] = {at[0], at[1], at[2], 1.0f};
        int   screen[4];

        mark->SetPosition(point);
        mark->attr.billboard = 2;
        MGDraw(mark);
        shown++;
        screen_at[slot][0] = screen_at[slot][1] = -1;
        if (MGRotTransPers(screen, point, 0) != 0) {
            screen_at[slot][0] = (screen[0] - 0x6C00) >> 4;
            screen_at[slot][1] = ((screen[1] - GS_Y_OFFSET) >> 4) * 2;
        }
    }

    if (!CoopDebug() || ++frames < 60) {
        return;
    }

    // (coop-seat3r2: one line for every player, by number; player 2's was its own "coop-p2marks: her mark ..." and players 3-6's had no
    // screen place, so a --seat run's row read nothing)
    std::fprintf(stderr, "coop-marks: player %d's mark drawn %d/60 frames, copy of p%d, at link tick %lld, screen (%d %d) clock %lld\n", player, shown,
                 coop::LinkPlayer().n(), (long long) NetplayLinkTick(), shown ? screen_at[slot][0] : -1, shown ? screen_at[slot][1] : -1,
                 (long long) NetplayTestPressClock());
    frames = shown = 0;
}

// What her Cross or Square would act on where she stands, as DunMoveChara marks his: an event slot whose script her Cross
// starts (Interact) or whose lock her Square answers (InteractItem), or a chest, mimic or Atla in reach. Not while she opens
// a chest, lies down, or has her own prompt or picker open.
static bool PartnerMarkInReach() {
    const coop::PlayerNum player = coop::BodyPlayerNo(); // (coop-six6: the body in scope's player, players 3-6's too)

    if (!CurBody().visible || CurBody().chara == nullptr || CurBody().down != 0 || CurBody().busy != 0 || gameTask != GAME_TASK_PLAY ||
        HisActionHolds(coop::PlayerToWire(player)) || NowEventMan == nullptr || NowDngMap == nullptr || UsePromptOpen(player) || KeyPickOpenFor(player) ||
        ReviveOfferedAny(coop::PlayerToWire(player)) != 0) { // coop-revivecross: his down is his body's; a nearer player lying down has the red mark instead
        return false;
    }

    CDungeonEventData *state = NowEventMan->SearchDataSlotPos2(CurBody().pos);

    if (state != nullptr && state->event->script_no != -1 && state->event->fade == 0 &&
        !(state->event->chara_no != -1 && state->chara_done == CurBody().loaded_chara)) {
        return true;
    }

    const int active = NowDngMap->GetActiveIvent((CFrameVu1 *) CurBody().chara->frame);

    if (active == -1) {
        return false;
    }

    switch (NowDngMap->events[active].kind) {
        case DNG_EVENT_TREASURE_BOX:
        case DNG_EVENT_MIMIC:
            return true;
        case DNG_EVENT_ATRA:
            return NowDngMap->atra[NowDngMap->events[active].index].used != 0;
        default:
            return false;
    }
}

// coop-revive2 (Jep 11-18): a player lying down shows a red "!" over it (retail's own interaction mark, bic.mds, the one
// DunMoveChara draws over the player at a chest or a door, lit red) on the screen of every OTHER alive player near it
// (kReviveDistance, where its Cross asks to use a Revive Powder), never on its own screen, and not while that question is up.
// The players are a table (1 up); the floor's two bodies are player 1 (the game's own) and player 2 (the partner body).
// Draw only. DC_COOP_DEBUG: once a second, how many of the last 60 frames drew it, over whom, for whose screen (the test's
// numbers). DC_COOP_MUTATE=revivemark_all (twin): drawn on every screen, the downed player's own and far ones included.
namespace {
// coop-revivecross: the partner body is on the floor when its member is loaded and its body made: the simulation's word.
// (CurBody().visible is the draw's: CoopStep clears it at the tick's start and sets it after her body steps, so StepDown, mid-tick,
// read her as absent there and her revive was never offered; the mark's draw adds it.)
bool PartnerOnFloor() {
    return CurBody().chara != nullptr && CurBody().loaded_chara >= 0;
}

// coop-six6 (B7: revive per player, D7: any standing player near a downed one): players 3-6 by their own bodies (a star copy's or a test
// seat's, NetplaySeatPlays), each read in its own BodyScope. coop-foldcombat: the one rule of coop_combat (BodyPlays, with coop_core's BodySlotOf; its
// twin revive_two_only), which the down and the down menu read too.

bool RevivePlayerAt(int player, float at[3]) {
    if (player == 1) {
        at[0] = CharaMain.pos[0];
        at[1] = CharaMain.pos[1];
        at[2] = CharaMain.pos[2];
        return true;
    }
    if (!BodyPlays(player)) {
        return false;
    }
    BodyScope body(BodySlotOf(player));

    if (!PartnerOnFloor()) {
        return false;
    }
    at[0] = CurBody().pos[0];
    at[1] = CurBody().pos[1];
    at[2] = CurBody().pos[2];
    return true;
}

bool RevivePlayerDown(int player) {
    return PlayerDown(player); // coop-foldcombat: the down's own rule, every player alike
}

bool RevivePlayerUp(int player) {
    if (player == ResidentPlayer()) { // (R3 S3: the game's player, whoever it is; it was player 1 by number)
        return !PlayerLiesDown() && UserStatus != nullptr && UserStatus->hp[(int) UserStatus->cur_chara] > 0;
    }
    if (!BodyPlays(player)) {
        return false;
    }
    BodyScope body(BodySlotOf(player));

    return PartnerOnFloor() && CurBody().down == 0 && Life() > 0;
}

// A dungeon frame's red: the mark's tree lit by one colour for this draw (CFrameAttr::use_color, as the 'c' name flag lights a
// frame: dataset.cpp), then put back. coop-revivemark (the developer's rc5b playtest, 11-19: "the exclamation point ... shows up black
// instead of red"): the colour is the game's own scale, 128 a channel for the texture as it is (CFrameAttr::Initialize, the 'c'
// flag's 128s; frame.cpp's DrawVu1 hands it to the renderer as the ambient light, the directional lights off). The first red
// was 1.0 / 0.12 / 0.12, 1/128 of that: the mark came out black. DC_COOP_MUTATE=revivemark_unit (twin): that scale again.
constexpr float kReviveRed[4] = {128.0f, 16.0f, 16.0f, 128.0f};
float           g_revive_tint[3] = {-1.0f, -1.0f, -1.0f}; // the colour the last drawn mark's frames carried into the draw (the log's)
COOP_LOCAL(g_revive_tint, "this copy's drawing: what it drew and how (presentation)");

void DrawRed(CFrame *frame) {
    struct Kept {
        CFrame *frame;
        char    use_color;
        float   color[4];
    };
    Kept       kept[16];
    int        n = 0;
    CFrame    *stack[16];
    int        depth = 0;

    stack[depth++] = frame;
    while (depth > 0 && n < 16) {
        CFrame *f = stack[--depth];

        kept[n].frame = f;
        kept[n].use_color = f->attr.use_color;
        std::memcpy(kept[n].color, f->attr.color, sizeof kept[n].color);
        n++;
        const float scale = Mutated("revivemark_unit") ? 1.0f / 128.0f : 1.0f;

        f->attr.use_color = 1;
        for (int c = 0; c < 4; c++) {
            f->attr.color[c] = kReviveRed[c] * scale;
        }
        for (CFrame *c = f->child; c != nullptr && depth < 16; c = c->brother) {
            stack[depth++] = c;
        }
    }
    MGDraw(frame);
    g_revive_tint[0] = frame->attr.color[0];
    g_revive_tint[1] = frame->attr.color[1];
    g_revive_tint[2] = frame->attr.color[2];
    for (int i = 0; i < n; i++) {
        kept[i].frame->attr.use_color = kept[i].use_color;
        std::memcpy(kept[i].frame->attr.color, kept[i].color, sizeof kept[i].color);
    }
}

int g_revive_mark_frames = 0;
COOP_LOCAL(g_revive_mark_frames, "this copy's drawing: what it drew and how (presentation)");
int g_revive_mark_shown[kMaxPlayers] = {};
COOP_LOCAL(g_revive_mark_shown, "this copy's drawing: what it drew and how (presentation)");
int g_revive_mark_screen[kMaxPlayers][2] = {};
COOP_LOCAL(g_revive_mark_screen, "this copy's drawing: what it drew and how (presentation)");
} // namespace

float InteractTargetDistanceHere(int player); // (coop-six6, below: in the body in scope)

bool HisActionHolds(int player) {
    const bool held = BtActStatus.can_act == 0 || BtActStatus.movement_locked != 0;

    return held && !(player != 1 && PlayerLiesDown() && !Mutated("down_holds_her"));
}

float InteractTargetDistance(int player) {
    return InteractTargetDistanceHere(player);
}

// (coop-six6: players 3-6 by their own bodies, as player 2's. R3 S11, Jep 11-28: each by its number: a body that did not play was read in no
// scope, slot 1, player 2's body for any player; PartnerOnFloor's test on its own record)
float InteractTargetDistanceHere(int player) {
    // (G2 round 3, Jep 11-30: the game's player by who is resident here, not player 1 by number (a group led by player 2: player 2's place
    // and member are the globals', player 1's its body's).)
    const bool     game = BodyIsGlobals(player);
    Partner *const body = !game && player >= 1 && player <= kMaxPlayers ? &g_bodies[PlayerSlot(player)] : nullptr;

    if (NowEventMan == nullptr || NowDngMap == nullptr || UserStatus == nullptr || player < 1 || player > kMaxPlayers ||
        (body != nullptr && (body->chara == nullptr || body->loaded_chara < 0)) || (game && CharaFrame == nullptr)) {
        return -1.0f;
    }
    float    *pos = game ? CharaMain.pos : body->pos;
    const int member = BodyMember(player);

    // DunMoveChara's order: an event slot whose script the Cross starts, first
    CDungeonEventData *state = NowEventMan->SearchDataSlotPos2(pos);

    if (state != nullptr && state->event->script_no != -1 && !(state->event->chara_no != -1 && state->chara_done == member)) {
        return DistVector(state->pos, pos);
    }

    // else the map event in reach (GetActiveIvent: the first within its radius); hers as Interact acts on (chest, mimic, Atla)
    const int active = NowDngMap->GetActiveIvent((CFrameVu1 *) (player == 1 ? CharaFrame : body->chara->frame));

    if (active == -1) {
        return -1.0f;
    }
    const DUNGEON_EVENT &event = NowDngMap->events[active];

    if (player >= 2 && event.kind != DNG_EVENT_TREASURE_BOX && event.kind != DNG_EVENT_MIMIC && event.kind != DNG_EVENT_ATRA) {
        return -1.0f;
    }
    return DistVector((float *) event.pos, pos);
}

bool ReviveOffered(int reviver, int downed) {
    float at[3], by[3];

    if (reviver == downed || !RevivePlayerDown(downed) || !RevivePlayerUp(reviver) || !RevivePlayerAt(downed, at) || !RevivePlayerAt(reviver, by)) {
        return false;
    }
    const float dx = at[0] - by[0], dz = at[2] - by[2];
    const float body = sqrtf(dx * dx + dz * dz);

    if (body > kReviveDistance) {
        return false;
    }
    if (Mutated("revive_over_target")) {
        return true;
    }
    const float target = InteractTargetDistance(reviver);

    return target < 0.0f || body < target;
}

bool RevivePlayerStands(int player) {
    return RevivePlayerUp(player);
}

bool ReviveTakesCross(int player) {
    return ReviveOfferedAny(player) != 0 && !Mutated("revive_swings");
}

namespace {
int g_revive_cross_word[kMaxPlayers] = {}; // 0 none, 1 the revive's, 2 the game's own (the press's tick)
COOP_SHARED(g_revive_cross_word); // R2 5c (Jep 11-28): a Cross's word, set by the combat step and taken by the revive question's, every copy alike
} // namespace

void ReviveCrossDecided(int player, bool revive) {
    if (player >= 1 && player <= kMaxPlayers) {
        g_revive_cross_word[player - 1] = revive ? 1 : 2;
    }
}

int ReviveCrossTaken(int player) {
    if (player < 1 || player > kMaxPlayers || g_revive_cross_word[player - 1] == 0 || Mutated("cross_twice")) {
        return -1;
    }
    const int word = g_revive_cross_word[player - 1];

    g_revive_cross_word[player - 1] = 0;
    return word == 1 ? 1 : 0;
}

void NoteSwing(int player) {
    if (CoopDebug()) {
        std::printf("coop: P%d starts a swing\n", player);
    }
}

const char *ReviveOfferTrace(int reviver, int downed) {
    COOP_LOCAL_FN(own) static char line[200];
    float       at[3] = {}, by[3] = {};
    const bool  has_at = RevivePlayerAt(downed, at), has_by = RevivePlayerAt(reviver, by);

    std::snprintf(line, sizeof line, "down %d up %d at %d/%d body %.1f target %.1f", RevivePlayerDown(downed) ? 1 : 0, RevivePlayerUp(reviver) ? 1 : 0,
                  has_at ? 1 : 0, has_by ? 1 : 0, sqrtf((at[0] - by[0]) * (at[0] - by[0]) + (at[2] - by[2]) * (at[2] - by[2])),
                  InteractTargetDistance(reviver));
    return line;
}

int ReviveOfferedAny(int reviver) {
    for (const coop::PlayerNum downed : coop::Players()) {
        if (ReviveOffered(reviver, coop::PlayerToWire(downed))) { // (the revive records are by number)
            return coop::PlayerToWire(downed);
        }
    }
    return 0;
}

// coop-bots (coop_bot.cpp): this copy plays a floor now.
bool BotOnFloor() {
    return mode == GAME_MODE_DUNGEON && NowDngMap != nullptr;
}

void ReviveMarksDraw(CFrame *mark) {
    COOP_LOCAL_FN(own) static float bob = -PI_SHORT;
    COOP_TEST_JOB_RESET(bob, -PI_SHORT, "job_scratch_kept");
    const bool all = Mutated("revivemark_all");
    // Whose screen this is: linked, the copy's own player (apart, its world's); one copy alone (solo, couch) every player's.
    const coop::MaybePlayer local = CoopWorldsPairApart() ? coop::OwnPlayer() : NetplayHasPlayer() ? coop::LinkPlayer() : coop::MaybePlayer{}; // (coop-foldself: its own player apart)
    PromptView question;
    const bool asking = PromptQuestion(&question) && question.revive;

    bob += 0.104719736f;
    if (bob >= PI_SHORT) {
        bob -= TWO_PI_SHORT;
    }

    for (const coop::PlayerNum down : coop::Players()) {
        if (mark == nullptr || !Enabled() || gameTask != GAME_TASK_PLAY) {
            break;
        }
        const int downed = coop::PlayerToWire(down); // (the revive records are by number)
        float     at[3];

        // (the draw's: that player's own body shown this frame; the game's player (ResidentPlayer: its body the game's globals) as the game
        // draws it. coop-onepath S7c: every player by its own; players 1 and 2 read player 2's body by number, slot 1, so player 1's mark
        // went with player 2's body)
        const bool shown = downed == ResidentPlayer() ? BtActStatus.player_visible != 0 : g_bodies[downed - 1].visible;

        if (!RevivePlayerDown(downed) || !RevivePlayerAt(downed, at) || (asking && question.asker == downed && !all) || (!shown && !all)) {
            continue;
        }

        bool seen = all;

        // coop-revivecross: shown exactly where the Cross is offered (ReviveOffered), for this screen's own player
        for (const coop::PlayerNum reviver : coop::Players()) {
            if (seen) {
                break;
            }
            seen = (local.none() || reviver == local) && ReviveOffered(coop::PlayerToWire(reviver), downed);
        }
        if (!seen) {
            continue;
        }

        float point[4] = {at[0], at[1] + 12.0f + 0.5f * sinf(bob), at[2], 1.0f};
        int   screen[4];

        mark->SetPosition(point);
        mark->attr.billboard = 2;
        DrawRed(mark);
        g_revive_mark_shown[downed - 1]++;
        g_revive_mark_screen[downed - 1][0] = g_revive_mark_screen[downed - 1][1] = -1;
        if (MGRotTransPers(screen, point, 0) != 0) {
            g_revive_mark_screen[downed - 1][0] = (screen[0] - 0x6C00) >> 4;
            g_revive_mark_screen[downed - 1][1] = ((screen[1] - GS_Y_OFFSET) >> 4) * 2;
        }
        // coop-revivemark (DC_COOP_TEST_REVIVEMARK_SHOT=<path>, a by-hand pixel check): the 30th frame it is drawn in, written out.
        COOP_LOCAL_FN(test) static int         shot_drawn = 0;
    }

    if (!CoopDebug() || ++g_revive_mark_frames < 60) {
        return;
    }
    for (int k = 0; k < kMaxPlayers; k++) {
        if (g_revive_mark_shown[k] > 0 || RevivePlayerDown(k + 1)) {
            std::fprintf(stderr, "coop-revive: red mark over P%d drawn %d/60 frames on P%d's screen, at (%d %d)\n", k + 1, g_revive_mark_shown[k], local.n(),
                         g_revive_mark_shown[k] ? g_revive_mark_screen[k][0] : -1, g_revive_mark_shown[k] ? g_revive_mark_screen[k][1] : -1);
        }
        g_revive_mark_shown[k] = 0;
    }
    if (g_revive_tint[0] >= 0.0f) { // coop-revivemark: the light it was drawn in, on the game's 128 scale (128 = the texture as it is)
        std::fprintf(stderr, "coop-revive: red mark lit (%.1f %.1f %.1f) of 128 on P%d's screen\n", g_revive_tint[0], g_revive_tint[1], g_revive_tint[2], local.n());
        g_revive_tint[0] = -1.0f;
    }
    g_revive_mark_frames = 0;
}

} // namespace coop

// coop-p2marks (Jep's 2026-10-27 playtest: "P2 gets no exclamation mark at the locked door or at chests, though Square and X
// still work"): retail's mark (BtEventInfo.event_marker) is set from his spot alone and drawn over him. Hers is drawn over her,
// at his height above the feet (22 + the member's height - 15), on both copies as his is. DC_COOP_MUTATE=nomarks (twin): none.
// coop-six6 (wave 6, R1's floor hooks): every body's mark, players 3-6's too (a player 3 at a chest had none), each in its body's scope.
// DC_COOP_MUTATE=mark_partner_only (twin): player 2's alone, as before.
static void DrawBodyMark(CFrame *mark, float &bob);

void CoopDrawBodyMarks(CFrame *mark) {
    using namespace coop;
    COOP_LOCAL_FN(own) static float bob = -PI_SHORT;
    COOP_LOCAL_FN(own) static float seat_bob[kMaxPlayers] = {};
    COOP_TEST_JOB_RESET(bob, -PI_SHORT, "job_scratch_kept"); // (coop-warmreset, WS7: the mark's bob from its start each job)

    // (R3 S11: every body in its own scope, coop_core.cpp DrawEachBody; the pair partner's bob its own, each seat's by its slot)
    DrawEachBody(
        [](bool pair, void *with) {
            if (ScopeIsResident()) { // (R3 S11: the game's player's mark is the game's own)
            } else if (pair) {
                DrawBodyMark(static_cast<CFrame *>(with), bob);
            } else if (!Mutated("mark_partner_only") && CurBody().chara != nullptr) {
                DrawBodyMark(static_cast<CFrame *>(with), seat_bob[CurSlot()]);
            }
        },
        mark);
    ReviveMarksDraw(mark); // coop-revive2: the red mark over a player lying down
}

static void DrawBodyMark(CFrame *mark, float &bob) {
    using namespace coop;
    static const float kMemberHeight[6] = {16.0f, 14.0f, 16.0f, 16.0f, 18.0f, 15.0f}; // gameloop's CharaHeight

    const bool drawn = !PartnerMarkHeld() && PartnerMarkInReach();
    float      at[3] = {CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]};

    if (drawn) {
        const int member = CurBody().loaded_chara >= 0 && CurBody().loaded_chara < 6 ? CurBody().loaded_chara : 0;

        bob += 0.104719736f;
        if (bob >= PI_SHORT) {
            bob -= TWO_PI_SHORT;
        }

        at[1] += 7.0f + kMemberHeight[member] + 0.5f * sinf(bob);
    }

    DrawPartnerMarkAt(mark, at, drawn, coop::BodyPlayerNo());
}

namespace coop {
std::uint16_t BoneDoorTestButtons() {
    return g_bonedoor_buttons;
}
} // namespace coop

// coop-xiaogap2: the draw half of the gap's cutscene (see GapScene's note).
namespace coop {
namespace {
struct GapRig {
    CCharacter    *rig = nullptr;
    CCameraFollow *camera = nullptr;
    char           cfg[24] = {};
    char           file[64] = {};
    bool           failed = false;
    // the jump's timing line (DC_COOP_MUTATE=gap_cam_off measures without the private step)
    int            frames = 0;
    double         step_ms = 0.0, step_max = 0.0, frame_ms = 0.0, frame_max = 0.0;
    std::uint64_t  last = 0;
    int            player = 0;
    // the projection the rig's field-of-view key set for this draw, the play one put back after it (SpotJumpViewEnd)
    bool           projected = false;
    float          play_projection = 0.0f;
    // the HUD as retail's scene has it (none): the mini-map's switch kept for the draw, and the trace's draws after the jump
    s32            map_kept = 0;
    int            hud_after = 0;
    int            hud_drawn = 0;
    int            mark_after = 0; // (coop-gapmark: the trace's mark lines after the jump)
};
GapRig g_gap_rig;
COOP_LOCAL(g_gap_rig, "this copy's jump camera rig (draw only)");

bool GapRigLoad(const DoorRun &door) {
    GapRig &r = g_gap_rig;

    if (r.rig != nullptr && std::strncmp(r.cfg, door.rig_cfg, sizeof r.cfg) == 0 && std::strncmp(r.file, door.scene_file, sizeof r.file) == 0) {
        return true;
    }
    if (r.failed || !GapPackRead(g_gap_pack[0], door.scene_file, false)) {
        r.failed = true;
        return false;
    }
    if (r.rig == nullptr) {
        r.rig = new CCharacter();
        r.camera = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    } else {
        r.rig->Initialize();
    }
    r.rig->LoadPackData(reinterpret_cast<u_int *>(g_gap_pack[0].pack), const_cast<char *>(door.rig_cfg), &g_gap_pack[0].arena, &g_gap_pack[0].arena);
    r.rig->SetMotionCamera(r.camera);
    std::snprintf(r.cfg, sizeof r.cfg, "%s", door.rig_cfg);
    std::snprintf(r.file, sizeof r.file, "%s", door.scene_file);
    std::fprintf(stderr, "coop-gapcam: camera rig %s of %s loaded on this copy (%d quadwords, draw only)\n", r.cfg, r.file, g_gap_pack[0].arena.used);
    return r.rig->frame != nullptr && r.rig->motion_type.motion_info != nullptr;
}

const DoorRun *LocalJump() {
    const coop::MaybePlayer me = coop::LinkPlayer();
    const int               i = me.slot_or(0);

    return me.has() && g_doors[i].on && g_doors[i].spot && g_doors[i].moving ? &g_doors[i] : nullptr;
}

double Ms(std::uint64_t ticks) {
    return (double) ticks * 1000.0 / (double) SDL_GetPerformanceFrequency();
}

void GapTimingEnd() {
    GapRig &r = g_gap_rig;

    if (r.frames > 0) {
        r.hud_after = 30; // (the trace's HUD lines go on 30 draws past the jump)
        r.mark_after = 600; // (and its mark lines, for the marks asked for in the 600 after)
        std::fprintf(stderr, "coop-gapcam: player %d's jump drawn %d frames: frame mean %.3f ms max %.3f ms, private step mean %.4f ms max %.4f ms (camera %s)\n",
                     r.player, r.frames, r.frame_ms / r.frames, r.frame_max, r.step_ms / r.frames, r.step_max, Mutated("gap_cam_off") ? "off" : "on");
        std::fflush(stderr);
    }
    r.frames = 0;
    r.step_ms = r.step_max = r.frame_ms = r.frame_max = 0.0;
    r.last = 0;
}
} // namespace

// The jumper's own copy, as its floor is drawn (CoopViewChoose): the rig at the run's tick, its camera for this draw. Nothing of it is
// world state: the rig, its pack and its camera are this copy's heap objects, posed from the run's tick (the state set's) each draw.
CCameraFollow *SpotJumpCamera() {
    GapRig        &r = g_gap_rig;
    const DoorRun *door = LocalJump();

    r.projected = false;
    if (door == nullptr || Mutated("gap_arc")) {
        GapTimingEnd();
        return nullptr;
    }

    const std::uint64_t now = SDL_GetPerformanceCounter();

    if (r.last != 0) {
        const double frame = Ms(now - r.last);

        r.frame_ms += frame;
        r.frame_max = std::max(r.frame_max, frame);
        r.frames++;
    }
    r.last = now;
    r.player = coop::PlayerToWire(coop::LinkPlayer()); // (the record's by number)

    if (!door->cam || door->rig_cfg[0] == '\0' || Mutated("gap_cam_off") || !GapRigLoad(*door)) {
        return nullptr;
    }

    CCharacter        &rig = *r.rig;
    MOTION_STATE      &state = rig.motion_type.state;
    const MOTION_INFO &info = rig.motion_type.motion_info[0];
    const float        time = std::min((float) info.start + info.speed * (float) door->motion_tick, (float) info.end - 0.01f);
    sceVu0FVECTOR      at;

    std::memcpy(at, door->scene_pos, sizeof at);
    at[3] = 1.0f;
    r.play_projection = MGGetProjection();
    rig.SetPosition(at);
    rig.SetRotation(0.0f, door->scene_rot, 0.0f);
    rig.motion_no = 0;
    rig.motion_flags = 2;
    rig.motion_speed = -1.0f;
    state.motion_no = 0;
    state.playing_no = 0;
    state.blending = 0;
    state.blend = 0.0f;
    state.time = time;
    rig.Step();
    r.projected = true;
    // coop-xiaogap2 (Jep 11-18): retail's scene draws no HUD (BtSystemScriptInit's BtAllClear): the jumper's screen leaves out the
    // mini-map for this draw (its switch put back after it, SpotJumpViewEnd) and the status pieces sit where retail hides them
    // (FullMenuHudY, -0x60, as a player's own menu does). BtAllClear itself is not touched: it also holds back player 1's lock-on
    // countdown, which retail runs in the draw. DC_COOP_MUTATE=gap_hud_shown (twin): the HUD drawn through the cutscene.
    if (!Mutated("gap_hud_shown")) {
        r.map_kept = infoMap;
        infoMap = 0;
    }

    const double step = Ms(SDL_GetPerformanceCounter() - now);

    r.step_ms += step;
    r.step_max = std::max(r.step_max, step);

    if (static const bool trace = TestEnvOn("DC_COOP_TEST_GAP_TRACE"); trace) {
        std::fprintf(stderr, "coop-gapcam: player %d tick %d time %.2f eye (%.1f %.1f %.1f) ref (%.1f %.1f %.1f) roll %.3f projection %.1f step %.4f ms\n",
                     r.player, door->motion_tick, time, r.camera->pos[0], r.camera->pos[1], r.camera->pos[2], r.camera->ref[0], r.camera->ref[1],
                     r.camera->ref[2], r.camera->roll, MGGetProjection(), step);
    }
    return r.camera;
}

bool SpotJumpCameraOn() {
    return g_gap_rig.projected;
}

// After the draw: the play projection back (the rig's field-of-view key set the game's one projection for the draw alone).
void SpotJumpViewEnd() {
    if (g_gap_rig.projected) {
        MGSetProjection(g_gap_rig.play_projection);
        if (!Mutated("gap_hud_shown")) {
            infoMap = g_gap_rig.map_kept;
        }
        g_gap_rig.projected = false;
    }
}

// coop-gapmark: whether this draw shows interaction marks (InteractMarkShown, below).
static bool MarksShownNow() {
    return !ViewPrivateScene() || Mutated("private_marks_shown");
}

// The status HUD's place for this draw (FullMenuHudY's): retail's hidden one while the gap cutscene's camera is this copy's.
int SpotJumpHudY(int y, bool map_shown) {
    GapRig &r = g_gap_rig;

    if (r.projected && !Mutated("gap_hud_shown")) {
        y = -0x60;
    }
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_GAP_TRACE"); trace) {
        const DoorRun *door = LocalJump();

        if (r.projected && door != nullptr) {
            std::fprintf(stderr, "coop-gaphud: player %d tick %d hud y %d map %d marks %d\n", coop::LinkPlayer().n(), door->motion_tick, y, map_shown ? 1 : 0,
                         MarksShownNow() ? 1 : 0);
        } else if (door != nullptr || r.hud_after > 0) {
            // (coop-pt3xiao: this copy's player's own play camera's eye, each draw after; coop-xiaogapcam: and each draw of the jump
            // the cutscene camera is not drawn on, "mid-jump")
            r.hud_after -= door == nullptr ? 1 : 0;
            BodyScope    own(OwnSlot());
            const float *eye = OwnSlot() > 0 ? CoopCameraObject()->pos : MainCamera__4.pos;

            std::fprintf(stderr, "coop-gaphud: player %d %s the jump, hud y %d map %d marks %d eye (%.1f %.1f %.1f)\n", coop::LinkPlayer().n(), door != nullptr ? "mid-way through" : "after", y,
                         map_shown ? 1 : 0, MarksShownNow() ? 1 : 0, eye ? eye[0] : 0.0f, eye ? eye[1] : 0.0f, eye ? eye[2] : 0.0f);
        }
    }
    return y;
}

void SpotJumpPoseFor(int player, CCharacter *body) {
    SpotJumpPose(player, body);
}

// coop-v03pt2-g16: the player's run is a stand-in jump not landed yet: their body is drawn nowhere (body, weapon, shadow), every copy.
// DC_COOP_MUTATE=gap_body_shown (twin): drawn as ever.
static bool StandInRunOn(int player) {
    if (player < 1 || player > kMaxPlayers) {
        return false;
    }
    const DoorRun &door = g_doors[player - 1];

    return door.on && door.spot && door.stand_in && !door.landed;
}

bool SpotBodyHidden(int player) {
    return StandInRunOn(player) && !Mutated("gap_body_shown");
}

bool SpotBodyHidden(coop::MaybePlayer player) {
    return SpotBodyHidden(coop::PlayerToWire(player)); // (the stand-in runs by number)
}

int SpotRunMember(int player) {
    return player >= 1 && player <= kMaxPlayers && g_doors[player - 1].on && g_doors[player - 1].spot ? g_doors[player - 1].member : -1;
}

// coop-v03pt2-g16: the Xiao stand-in's pose for the player's stand-in jump, a function of the shared run alone (so a join mid-jump, or a
// copy that loaded the stand-in late, poses it alike): before the jump's motion, where the user stands, as the user turns, standing (motion
// 0); through it, where the sequence put the body (_ASQ_SET_POS/_ASQ_SET_ROT), the jump's motion at the run's motion tick. False when
// the player has none.
bool SpotStandInPose(int player, SpotStandIn *out) {
    if (!StandInRunOn(player)) {
        return false;
    }
    const DoorRun &door = g_doors[player - 1];

    std::snprintf(out->scene_file, sizeof out->scene_file, "%s", door.scene_file);
    std::snprintf(out->body_cfg, sizeof out->body_cfg, "%s", door.body_cfg);
    out->moving = door.moving && door.motion >= 0;
    out->motion = out->moving ? door.motion : 0;
    out->tick = door.motion_tick;
    if (out->moving) {
        std::memcpy(out->pos, door.body_pos, sizeof out->pos);
        out->yaw = door.body_rot;
    } else {
        BodyScope   user(PlayerSlot(player));
        CCharacter *body = SpotBody(player);
        sceVu0FVECTOR rot = {};

        if (body == nullptr) {
            return false;
        }
        body->GetPosition(out->pos);
        body->GetRotation(rot);
        out->yaw = rot[1];
    }
    out->pos[3] = 1.0f;
    return true;
}

// coop-gapmark (the developer's rc4 playtest: "when Xiao jumps across a gap, she can still see the interact exclamation point hovering in
// the cutscene"): retail's scenes stop the play task (BtEventMode, the script's own task), so DunMoveChara never sets the "!"
// (BtEventInfo.event_marker) and none is drawn. A private scene here runs beside play: the jumper's copy still drew the marks
// play asked for (his, over player 1; hers, over the partner). This copy's player's own scene (ViewPrivateScene: the gap's
// cutscene, its own chest or Atla engine, her gate key) draws no interaction mark of anyone's on this copy; draw only (the
// marker is still consumed as its draw does), the other copies unchanged. Every in-world prompt mark asks here (retail's in
// gameloop.cpp, DrawPartnerMarkAt). DC_COOP_MUTATE=private_marks_shown (twin): drawn as before.
bool InteractMarkShown(const char *which) {
    const bool shown = MarksShownNow();

    if (static const bool trace = TestEnvOn("DC_COOP_TEST_GAP_TRACE"); trace) {
        GapRig        &r = g_gap_rig;
        const DoorRun *door = LocalJump();

        if (door != nullptr) {
            std::fprintf(stderr, "coop-gapmark: player %d tick %d mark %s %s\n", coop::LinkPlayer().n(), door->motion_tick, which, shown ? "drawn" : "hidden");
        } else if (r.mark_after > 0) {
            r.mark_after--;
            std::fprintf(stderr, "coop-gapmark: player %d after the jump, mark %s %s\n", coop::LinkPlayer().n(), which, shown ? "drawn" : "hidden");
        }
    }
    return shown;
