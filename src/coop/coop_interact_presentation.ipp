// coop_interact.cpp's part: Atlas, the key presentation, a presentation's drawing and step. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// The stance her Atla stands her in (TakeAtla's rules below; coop-opt7: her world half's too, PartnerPresentAtla): her place,
// the way she faces, the effect's turn toward her and her step back, or Toan's retail pose (AtlaOf().pose). Every copy alike.
void AtlaStanceAt(const float *ball) {
    AtlaOf().carry_on = false;
    AtlaOf().carry[0] = AtlaOf().carry[1] = 0.0f;
    AtlaOf().turn = 0.0f;
    AtlaOf().face = -PI;
    AtlaOf().end = -PI;
    AtlaOf().pose = false;
    {
        bool centre = Mutated("atlacentre");
        bool jump = centre || Mutated("atlajump");

        if (jump) {
            CurBody().pos[0] = ball[0];
            CurBody().pos[2] = ball[2] + (centre ? 0.0f : kAtlaFront);
            CurBody().chara->frame->SetPosition(CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]);
            AtlaOf().face = centre ? 0.0f : -PI;
        } else {
            const AtlaStance stance = StanceAt(ball, CurBody().pos);

            AtlaOf().turn = stance.turn;
            AtlaOf().face = stance.face;
            AtlaOf().end = stance.end;

            AtlaOf().slide = 0;
            // coop-atlaswap (Jep's 2026-11-02 playtest: "if P2 touches atla as toan he stands in the wrong spot in the
            // cutscene"): after a swap her member is Toan, whose chest set holds retail's Atla pose (0x2E: frame on the ball, his
            // body carried 9.4 out, facing it, reaching up). Her stance's chest grab (kAtlaGrab, the big chest's opening) carried
            // his body some 10 further out from where he stood, to the effect camera's edge (x-opener-view -Swap -Who 2: Toan cut
            // off in the corner, retail's in frame). Toan plays retail's pose, its frame on the ball turned to where he stood, so
            // the pose stands his body 9.4 out on his side, as retail's on its +z; his place is there through it (no step back).
            // DC_COOP_MUTATE=atlaswap_toangrab: the grab, as before (the twin).
            AtlaOf().pose = CurBody().loaded_chara == CHARA_TOAN && !Mutated("atlaswap_toangrab") && LoadChestMotions() &&
                          ChestMotionFrames(kAtlaPose) > 0;
            if (AtlaOf().pose) {
                AtlaOf().pose_ball[0] = ball[0];
                AtlaOf().pose_ball[1] = ball[2];
                CurBody().pos[0] = stance.to[0];
                CurBody().pos[2] = stance.to[1];
            } else if (!Mutated("atlacarry_off")) { // coop-atlacam: her body on retail's place, her frame the grab's carry back
                float carry[2] = {};

                CurBody().pos[0] = stance.to[0];
                CurBody().pos[2] = stance.to[1];
                if (!Mutated("atlagrab") && LoadChestMotions() && ChestMotionFrames(kAtlaGrab) > 0 && GrabCarry(CurBody().chara, carry)) {
                    CarryInWorld(carry, stance.face, AtlaOf().carry);
                    AtlaOf().carry_on = true;
                }
            } else if (stance.slides) {
                AtlaOf().slide_from[0] = CurBody().pos[0];
                AtlaOf().slide_from[1] = CurBody().pos[2];
                AtlaOf().slide_to[0] = stance.to[0];
                AtlaOf().slide_to[1] = stance.to[1];
                AtlaOf().slide = kAtlaSlideTicks;
            }
        }

        CurBody().chara->frame->SetRotation(0.0f, AtlaOf().face, 0.0f);
        CurBody().heading[0] = sinf(AtlaOf().face);
        CurBody().heading[1] = 0.0f;
        CurBody().heading[2] = cosf(AtlaOf().face);
    }
}

// coop-p2atla: what retail's Atla presentation does to the world when it starts (BtAtraGetShort_Loop's first
// step), without the presentation: the ball goes, the Atla is saved (getAtraToSaveData, which player 2's copy
// apart also queues for the host) and its name is shown. No task starts, so the player plays on and each copy
// keeps its own camera.
void TakeAtla(int active, int entry_no) {
    AtlaBallLive(selectMapNo, entry_no); // coop-atlaparts (#265)
    ATRA_BOLL &ball = NowDngMap->atra[entry_no];
    int        atra_id = UserStatus->atra_registry[selectMapNo][ball.atra_no].id;

    // (coop-actorswap, Jep's 2026-10-31 playtest: the floor's ball goes at once; the Atla rising in her presentation's effect, now
    // drawn on both screens, is the one that stays until she can move again.)
    ball.used = 0;
    NowDngMap->events[active].kind = DNG_EVENT_NONE;
    getAtraToSaveData(atra_id, ball.atra_no, SaveData, selectMapNo, UserStatus->cur_floor);

    // coop-atlaopen (Jep's 2026-10-27 playtest: "Xiao stands on the wrong side of the Atla so its light beam goes away from
    // her"): retail's presentation stands the opener on the ball, unturned (CharaMain.SetPosition(ball), SetRotation(0)),
    // and the effect's beams are laid out from there; she stood wherever her Cross found the ball. Both copies alike.
    // (Her chime, StepAtlaFx, replaces the SE_ITEM_GET played here,
    // which retail's presentation never plays.)
    // coop-openpos (Jep's 2026-10-28 playtest: her place at the Atla "still off"): retail's frame is on the ball, but its pose
    // (motion 0x2E, only in Toan's pack) carries his body out 9.4 to the ball's front (+z), facing it and reaching up to it
    // (x-opener-view atla -Who 1, his root bone through it). Hers has no such pose, so her frame on the ball left her idle in
    // its middle, facing away. She stands where his body does: kAtlaFront in front, turned to it, as retail's ends turned.
    // DC_COOP_MUTATE=atlacentre: on the ball, unturned (coop-atlaopen's place).
    // coop-actorswap (Jep's 2026-10-30 playtest, comparing hers with Toan's: she should be "relatively close to where he's
    // positioned and looking towards the atla", and "from the other player's perspective she doesn't just jump across the atla,
    // her position stays the same and the atla animation plays to her"): she stays where her Cross found the ball (inside its
    // reach, so near where retail's pose stands Toan), and the effect, whose rising Atla and light go out of its front (+z, the
    // side retail's pose stands the body on: its light01 ends some 37 out, "coop-debug: atla geometry"), is turned to her.
    // She faces the way the effect was turned, out toward its light, as retail's frame stays unturned (rotation 0, facing +z)
    // while its Atla rises in front of him (Jep's 2026-10-31 playtest: she faced the ball, away from it), and turns round to the
    // ball as it ends. DC_COOP_MUTATE=atlajump: kAtlaFront in front of the ball, unturned effect, as coop-openpos had it (twin).
    AtlaStanceAt(ball.pos);

    std::printf("coop: partner (%d) takes Atla %d: id %d, slot %d\n", CurBody().loaded_chara, entry_no, atra_id, ball.atra_no);
    StartAtlaFx(ball.pos); // coop-openercam

    // coop-joinfix (Jep's 2026-10-29 playtest, parked 3: her Atla's "acquired" name came at once, his about a second in): retail
    // shows the name as its presentation ends (BtAtraGetShort_Loop step 1, effect frame 129.5), so hers waits for her own
    // presentation's end too (StepAtlaFx); at once only when there is none to wait for. DC_COOP_MUTATE=atla_name_early (twin):
    // at the take, as before.
    AtlaOf().name = atra_id;
    if (g_atla == nullptr || g_atla->ticks == 0 || Mutated("atla_name_early")) {
        ShowAtlaName();
    }

}

// coop-p2hurt (Jep's 2026-10-28 playtest: no pickup animation for Dran's crest): her gate key's presentation, as retail's
// (BtGetGateKey_Init / _Loop) plays the player's but on her own: the pickup motion (0x22), then she holds the key up (0x23)
// with its message until her Cross or Circle, the key's model on her "item" frame and a camera 40 in front of her, 20 up,
// looking at her chest (her copy only, draw side). Nothing of the player's is held: no monster or effect freeze (she cannot
// be hit while it plays), no game task, his camera and pad untouched. The stages are simulation state (CurBody()), alike
// on both copies; the model and camera are heap, her copy only. DC_COOP_MUTATE=keypres (twin): the key's message at once,
// no presentation, as before.
constexpr int kKeyPickMotion = 0x22;
constexpr int kKeyHoldMotion = 0x23;

struct KeyFx {
    u_int         *files = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    CFrame        *item = nullptr;
    CCameraFollow *camera = nullptr;
};

KeyFx *g_key = nullptr;
COOP_LOCAL(g_key, "this copy's key presentation (heap frames and camera: presentation)");

void FreeKeyModel() {
    if (g_key != nullptr && g_key->item != nullptr) {
        g_key->item = nullptr;
        TexManager.DeleteTextureBlock(ItemBlockOf(CurSlot()));
        TexManager.CleanUpTextureList();
    }
}

void LoadKeyFx(int item_no) {
    if (!DrawsPartnerPresentation()) {
        return;
    }

    if (g_key == nullptr) {
        g_key = new KeyFx;
        g_key->files = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[2 * kItemFileBytes]);
        g_key->model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kItemQuads) * 16];
        g_key->camera = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    }

    // The camera, as BtGetGateKey_Loop's second step sets SubCamera.
    sceVu0FVECTOR rotation;
    sceVu0FVECTOR eye;
    sceVu0FVECTOR ref;

    CurBody().chara->frame->GetRotation(rotation);
    *g_key->camera = MainCamera__4;
    g_key->camera->FollowOff();
    sceVu0CopyVector(ref, CurBody().pos);
    ref[1] += 12.0f;
    g_key->camera->SetRef(ref);
    sceVu0CopyVector(eye, CurBody().pos);
    eye[0] += 40.0f * sinf(rotation[1]);
    eye[1] += 20.0f;
    eye[2] += 40.0f * cosf(rotation[1]);
    g_key->camera->SetPos(eye);
    g_key->camera->Step(-1);
    g_key->camera->FollowOff();

    char   model_path[64];
    char   texture_path[64];
    int    model_size = 0;
    int    texture_size = 0;
    u_int *texture = reinterpret_cast<u_int *>(reinterpret_cast<u_char *>(g_key->files) + kItemFileBytes);

    FreeKeyModel();
    BtGetItemNamePath(model_path, texture_path, item_no);

    if (LoadFile(model_path, g_key->files, &model_size) == 0 || model_size <= 0 || model_size > kItemFileBytes ||
        LoadFile(texture_path, texture, &texture_size) == 0 || texture_size <= 0 || texture_size > kItemFileBytes) {
        std::fprintf(stderr, "coop: cannot load %s for her gate key\n", model_path);
        return;
    }

    g_key->arena.base = g_key->model;
    g_key->arena.buffer = g_key->model;
    g_key->arena.used = 0;
    g_key->arena.limit = kItemQuads;
    SetTempTexture(ItemBlockOf(CurSlot()), (char *) texture);
    g_key->item = LoadMDSFile(g_key->files, &g_key->arena, 0, NULL, NULL);

    if (g_key->item == nullptr) {
        return;
    }

    CFrame *hand = CurBody().chara->frame->SearchFrame((char *) "item");
    sceVu0FVECTOR origin = {0.0f, 0.0f, 0.0f, 1.0f};

    if (hand != nullptr) {
        g_key->item->SetReference(hand);
    }

    g_key->item->SetPosition(origin);
    g_key->item->SetRotation(0.0f, 0.0f, 0.0f);
    g_key->item->SetScale(1.0f, 1.0f, 1.0f);
    std::fprintf(stderr, "coop-keypres: her gate key model %s on %s\n", model_path, hand != nullptr ? "her item frame" : "her body (no item frame)");
}

void EndKeyPresentation(const char *why) {
    if (CurBody().key_message > 0 && SystemMesNo == CurBody().key_message) {
        ClearSystemMes();
    }

    if (CurBody().motion == kKeyPickMotion || CurBody().motion == kKeyHoldMotion) {
        PlayMotion(0, 0);
    }

    std::fprintf(stderr, "coop-keypres: her gate key %d presentation ends (%s) (player %d)\n", CurBody().key_item, why, coop::BodyPlayerNo().n());
    CurBody().key_stage = 0;
    CurBody().key_item = -1;
    CurBody().key_message = -1;
    FreeKeyModel();
}

// Her message for the key, up until she clears it, and the key held up.
void HoldKeyUp() {
    MessageBy by(coop::BodyPlayerNo()); // coop-itemprompt: on her screen only (coop-six6: the body's player's)

    ItemGetMes(CurBody().key_item, -1, -1, 0);
    CurBody().key_message = SystemMesNo;
    CurBody().key_stage = 2;

    if (HasMotion(kKeyHoldMotion)) {
        PlayMotion(kKeyHoldMotion, 0);
    }

    std::fprintf(stderr, "coop-keypres: she holds up gate key %d (motion %d)\n", CurBody().key_item, CurBody().motion);
}

// True when the presentation started (her pickup has its message from it).
bool StartKeyPresentation(int item_no) {
    if (Mutated("keypres") || CurBodyObject() == nullptr || CurBody().down > 0) {
        return false;
    }

    CurBody().key_item = item_no;
    CurBody().key_stage = 1;
    CurBody().key_message = -1;
    CurBody().velocity[0] = CurBody().velocity[2] = 0.0f;
    CurBody().attacking = false;
    LoadKeyFx(item_no);
    std::fprintf(stderr, "coop-keypres: her gate key %d presentation starts (player %d)\n", item_no, coop::BodyPlayerNo().n()); // (coop-six6: whose)

    if (!HasMotion(kKeyPickMotion)) {
        HoldKeyUp();
        return true;
    }

    PlayMotion(kKeyPickMotion, 2);
    CurBody().chara->motion_type.state.time = (float) CurBody().chara->motion_type.motion_info[kKeyPickMotion].start;
    return true;
}

// coop-chestface (q-chest-face-ungaga stood 20 from the box, -ruby faced it 0.31): the Cross that closes her presentation
// is the presentation's, as retail's (BtGetTreasurebox*_Loop takes GamePad.Down; the player's control starts the next
// tick). StepBusy let her walk on in the closing tick, so CombatInput took the same press as a swing: Ungaga's lunge
// carried her body 10 further out, Ruby's and Xiao's shots turned her. Held for that tick, the press goes nowhere else.
// DC_COOP_MUTATE=closepress (twin): she acts on it, as before.
bool ClosingPressHeld() {
    return !Mutated("closepress");
}

// One tick of it: true while it lasts, holding her still.
bool StepKeyPresentation(int pressed) {
    if (CurBody().key_stage == 0) {
        return false;
    }

    BodyHoldUnhurt(2);

    if (CurBody().key_stage == 1) {
        const MOTION_INFO &info = CurBody().chara->motion_type.motion_info[kKeyPickMotion];
        float              time = CurBody().chara->motion_type.state.time;

        if (CurBody().motion != kKeyPickMotion) { // a swap or a fall took her motion
            EndKeyPresentation("her motion changed");
            return false;
        }

        if (time >= info.end - 0.5f && time <= info.end) {
            HoldKeyUp();
        }

        return true;
    }

    if ((pressed & (kInputCross | kInputCircle)) != 0 || (HasMotion(kKeyHoldMotion) && CurBody().motion != kKeyHoldMotion)) {
        const bool by_press = (pressed & (kInputCross | kInputCircle)) != 0;

        EndKeyPresentation(by_press ? "her Cross or Circle" : "her motion changed");
        return by_press && ClosingPressHeld();
    }

    return true;
}

} // namespace

// coop-xiaoatla: the effect's frame at a tick of its presentation, the world's count (AtlaFxFrame), for the world's step
float AtlaWorldFrame(int ticks) {
    return AtlaFxFrame(ticks);
}

// coop-atlaapart (Jep's 2026-10-28 Local playtest: "P2 cannot touch an Atla when P1 is not in the same zone"): retail's Cross
// takes an Atla for Toan alone (else NotGetAtraMes, "can't take it"). Together her partner takes one as any member (TakeAtla,
// coop-p2atla); apart, her copy plays her as the game's player, her member (Xiao), so the same rule refused her. On her copy
// apart her player takes it through retail's presentation, which leaves Toan's pose pack off a member that is not Toan
// (BtAtraGetShort_Loop). Her copy by its role: apart (or before its first link) the link is down and NetplayLocalPlayer is 0.
// Player 1's own Cross stays retail's. DC_COOP_MUTATE=atlaapart: Toan alone, as before (the twin).
// coop-atlaswap (Jep's 2026-11-02 playtest: "P1 can't touch atla as xiao"): since the actor swap either player plays any member,
// and linked the game's player is player 1's on both copies, Xiao after a swap. With co-op on, the game's player takes it as
// any member on every copy, as her partner does. DC_COOP_MUTATE=atlaswap_toan: Toan alone for player 1, as before (the twin).
bool OwnPlayerTakesAtla() {
    if (NetplayJoins() && !NetplayLinkUp() && !NetplayStayerMerge()) {
        return !Mutated("atlaapart");
    }

    return NetplayConfigured() && !Mutated("atlaswap_toan");
}

// coop-atlaswap: the game's player's own Atla as a member who is not Toan (player 1 after a swap, player 2 on her copy apart).
// Retail's presentation (BtAtraGetShort_Loop) stands the player's frame on the ball, unturned, and Toan's pose (0x2E, his pack
// alone) carries his body out 9.4 in front of it, reaching up; any other member (coop-atlaapart) stood idle in the ball's
// middle, facing away, the look coop-openpos took off her partner. She now takes her partner's stance (StanceAt, TakeAtla):
// where she pressed Cross, facing out the way the effect is turned to her, her own chest set's standing grab (kAtlaGrab, the
// pack her chest presentation loads), a step back to 9.4 when closer, round to the ball as it ends.
// DC_COOP_MUTATE=atlaswap_stand: she stands idle on the ball, as coop-atlaapart had it (the twin).
bool PlayerAtlaPosed() {
    const int chara = UserStatus != nullptr ? UserStatus->cur_chara : CHARA_TOAN;

    return chara != CHARA_TOAN && chara >= 0 && chara < 6 && NetplayConfigured() && !Mutated("atlaswap_stand");
}

// (coop-atlaswap: every Init that loads the player's Atla pose pack asks here, the port's override of BtAtraGetShort_Init too:
// another member's motions on her bones read wild matrices in motionDrive, the train-49 crash. Its line is the tests'.)
// DC_COOP_MUTATE=atlapack_retail: Toan's pack for every member, as that override had it (the twin).
const char *PlayerAtlaPack(const char *retail) {
    const char *pack = PlayerAtlaPosed() && !Mutated("atlapack_retail") ? kChestPacks[UserStatus->cur_chara] : retail;

    g_atla_player_pack = pack == retail ? CHARA_TOAN : UserStatus->cur_chara;
    std::fprintf(stderr, "coop: player's Atla pose pack %s (member %d)\n", pack, UserStatus != nullptr ? (int) UserStatus->cur_chara : -1);
    return pack;
}

// coop-atlaswap (the train-49 crash's guard): the pose pack loaded is the player's own member's, so its motions go on her bones.
// An Init that never asked PlayerAtlaPack loaded retail's, Toan's: only Toan's. Read by step 0 before it loads the pack.
bool PlayerAtlaPackFits() {
    const int chara = UserStatus != nullptr ? UserStatus->cur_chara : CHARA_TOAN;

    return (g_atla_player_pack < 0 ? CHARA_TOAN : g_atla_player_pack) == chara;
}

bool PlayerAtlaStance(const float *ball, const float *stood, float *turn) {
    g_atla_player = false;
    g_atla_player_slide = 0;

    if (!PlayerAtlaPosed()) {
        return false;
    }

    const AtlaStance stance = StanceAt(ball, stood);
    sceVu0FVECTOR    at = {stood[0], stood[1], stood[2], 1.0f};
    const bool       fits = PlayerAtlaPackFits();
    const bool       carried = !Mutated("atlacarry_off");

    g_atla_player_carried = carried;
    if (carried) { // coop-atlacam: her body on retail's place (kAtlaFront out on her bearing), her frame the grab's carry back
        float carry[2] = {};
        float world[2] = {};

        if (fits) {
            GrabCarry(&CharaMain, carry);
        }
        CarryInWorld(carry, stance.face, world);
        g_atla_player_body[0] = stance.to[0];
        g_atla_player_body[1] = stance.to[1];
        at[0] = stance.to[0] - world[0];
        at[2] = stance.to[1] - world[1];
        std::fprintf(stderr, "coop-atlacam: player's Atla as member %d: body on (%.1f %.1f), %.1f from the ball; frame (%.1f %.1f), the grab's carry %.2f\n",
                     (int) UserStatus->cur_chara, stance.to[0], stance.to[1], kAtlaFront, at[0], at[2], sqrtf(carry[0] * carry[0] + carry[1] * carry[1]));
    }
    g_atla_player_pack = -1;
    CharaMain.SetPosition(at);
    CharaMain.SetRotation(0.0f, stance.face, 0.0f);
    BtActStatus.motion_no = fits ? kAtlaGrab : 0; // (another member's pack was not loaded onto her: she stands)
    if (!fits) {
        std::fprintf(stderr, "coop: player's Atla: the pose pack loaded is not member %d's: she stands without her grab\n", (int) UserStatus->cur_chara);
    }
    g_atla_player = true;
    g_atla_player_end = stance.end;
    g_atla_player_time = 0.0f;
    g_atla_player_seen = false;
    if (stance.slides && !carried) {
        g_atla_player_from[0] = stood[0];
        g_atla_player_from[1] = stood[2];
        g_atla_player_to[0] = stance.to[0];
        g_atla_player_to[1] = stance.to[1];
        g_atla_player_slide = kAtlaSlideTicks;
    }
    *turn = stance.turn;
    std::fprintf(stderr, "coop: player's Atla as member %d: stands (%.1f %.1f) facing %.3f, effect turned %.3f, steps to (%.1f %.1f)\n",
                 (int) UserStatus->cur_chara, stood[0], stood[2], stance.face, stance.turn, stance.slides ? stance.to[0] : stood[0],
                 stance.slides ? stance.to[1] : stood[2]);
    return true;
}

// coop-atlahold (Jep's 2026-11-04 pack 8 playtest: "xiaos animation is looping when grabbing the atla when P1 isnt in the zone"):
// her stance's grab (kAtlaGrab) was kept to the name's end, and the player's motion drive plays a motion round again at its end,
// so on the copy that plays her own Atla (hers apart, player 1's after a swap) the grab looped. Retail's big chest goes on to
// the held pose (0x2D) as the grab ends (BtGetTreasureboxBig, pose frame 79 of 80); hers now does the same, and holds it.
// Her partner's copy holds the grab's last frame (flag 2), no loop. DC_COOP_MUTATE=atlahold_loop: the grab kept (the twin).
void PlayerAtlaHold() {
    if (BtActStatus.motion_no != kAtlaGrab) {
        return;
    }

    int         index = -1;
    const auto *type = CharaMain.GetMotionParam(kAtlaGrab, &index, nullptr, nullptr, nullptr);
    const float start = type != nullptr && index >= 0 ? type->motion_info[index].start : 10.0f;
    const float end = type != nullptr && index >= 0 ? type->motion_info[index].end : 80.0f;
    const float now = CharaMain.GetNowTime();
    const bool  wrapped = g_atla_player_seen && now + 1.0f < g_atla_player_time;

    if (!g_atla_player_seen && now >= start && now < end - 1.0f) {
        g_atla_player_seen = true; // (the first ticks can still read the motion before it)
    }
    if (wrapped) {
        std::fprintf(stderr, "coop: player's Atla grab went round again (frame %.1f -> %.1f, frames %.0f to %.0f)\n", g_atla_player_time, now,
                     start, end);
    }
    g_atla_player_time = now;
    if (Mutated("atlahold_loop") || !g_atla_player_seen || (!wrapped && now < end - 1.0f)) {
        return;
    }

    BtActStatus.motion_no = kAtlaHold;
    std::fprintf(stderr, "coop: player's Atla grab ends at frame %.1f (frames %.0f to %.0f): member %d holds it up (motion %d)\n", now, start, end,
                 (int) UserStatus->cur_chara, kAtlaHold);
}

void PlayerAtlaStep(float fx) {
    if (!g_atla_player) {
        return;
    }

    // coop-xiaoatla: her grab held at her reach's top to the effect's chime (fx: the world's clock of it; -1 retail's own task, its
    // effect's own frame)
    AtlaGrabToChime(&CharaMain, UserStatus->cur_chara == CHARA_XIAO ? NowWeapon : nullptr, UserStatus->cur_chara,
                    fx >= 0.0f ? fx : shortAtraEffect.motion_type.state.time);
    PlayerAtlaHold();
    if (g_atla_player_slide <= 0) {
        return;
    }

    const float   t = (float) (kAtlaSlideTicks - --g_atla_player_slide) / (float) kAtlaSlideTicks;
    sceVu0FVECTOR at = {g_atla_player_from[0] + (g_atla_player_to[0] - g_atla_player_from[0]) * t, CharaMain.pos[1],
                        g_atla_player_from[1] + (g_atla_player_to[1] - g_atla_player_from[1]) * t, 1.0f};

    CharaMain.SetPosition(at);
}

float PlayerAtlaEndTurn() {
    if (!g_atla_player) {
        return -PI;
    }

    g_atla_player = false;
    if (g_atla_player_carried) { // coop-atlacam: her frame to where her body stood (retail's step 5 then turns her round)
        sceVu0FVECTOR at = {g_atla_player_body[0], CharaMain.pos[1], g_atla_player_body[1], 1.0f};

        CharaMain.SetPosition(at);
        g_atla_player_carried = false;
    }
    return g_atla_player_end;
}

// coop-dungeonsuite (x-dungeon-suite small/map/crystal/atla -Who 1: player 2 stood frozen for the seconds his presentation
// ran, her stick ignored): his chest, Atla, gate key and attachment presentations are his alone.
bool PartnerPlaysThrough(int task) {
    if (Mutated("presfreeze")) {
        return false;
    }

    switch (task) {
        case GAME_TASK_BOX_BIG_LOOP:
        case GAME_TASK_BOX_SMALL_LOOP:
        case GAME_TASK_ATRA_GET_LOOP:
        case GAME_TASK_GATE_KEY_LOOP:
        case GAME_TASK_ATTACH_LOOP:
            return true;
    }

    return false;
}

// coop-p2hurt: her gate key's presentation camera while it plays, else null. (coop-opt7 step 4: her chest's and her Atla's
// cameras (coop-openercam) are gone: her copy shows retail's own, PresentEngineCamera.)
CCameraFollow *OpeningCamera() {
    if (g_key != nullptr && CurBody().key_stage > 0) {
        return g_key->camera;
    }
    return nullptr;
}

bool PartnerPresenting() {
    // (coop-opt7: her effect on the others' copies is draw only; the world's is her presentation's kind)
    // (R3 S11, Jep 11-29: the game's player's own slot is no body: its presentation the kind's and the world's alone)
    const bool body = !ScopeIsResident();

    return (body && CurBody().busy > 0) || PresentKindOf(coop::BodyPlayerNo()) != kPresentNone || (!PresentLocalOn() && g_atla != nullptr && g_atla->ticks > 0) ||
           (body && CurBody().key_stage > 0);
}

static void DrawChestOpening();

// Her Atla's effect, and her chest's (its glow, retail's itemOpenSmallFx / itemOpenBigFx, and the item she holds up), on her
// copy (CoopDraw).
void DrawPartnerPresentation() {
    // coop-actorswap (Jep's 2026-10-30 playtest: "Do the light effect too"): her Atla's effect is drawn on every copy, so player 1
    // sees it rise to her where she stands; only its camera and zoom stay her copy's (StartAtlaFx). DC_COOP_MUTATE=atlafx_hers:
    // her copy alone, as before (twin).
    if (g_atla != nullptr && g_atla->ticks > 0 && (DrawsPartnerPresentation() || !Mutated("atlafx_hers"))) {
        // coop-atlalight (x-opener-view -AtlaTex): whether it draws with its own pictures, said at its first draw and whenever
        // that changes.
        const int own = AtlaOwnsBlock() ? 1 : 0;

        if (own != g_atla->said) {
            std::fprintf(stderr, "coop: partner Atla effect drawn at tick %d from block 0x%x: its own pictures %s (%d there)\n", g_atla->ticks,
                         AtlaBlock(), own ? "yes" : "no", AtlaBlockPictures(nullptr));
            g_atla->said = own;
        }
        TexManager.ReloadTexture(Vif1Packet, AtlaBlock());
        g_atla->chara->Draw();
        g_atla->drawn++; // coop-pt1111b
    }

    // coop-p2hurt: her gate key in her hand, as DrawDungeon draws the player's (gateItemFlag).
    if (DrawsPartnerPresentation() && g_key != nullptr && g_key->item != nullptr && CurBody().key_stage > 0) {
        TexManager.ReloadTexture(Vif1Packet, ItemBlockOf(CurSlot()));
        MGDraw(g_key->item);
    }

    if (!ShowsPartnerChest()) { // coop-chestseen: her chest's on every copy
        return;
    }

    // coop-atlaopen: as DrawDungeon draws the player's (itemOpenSmallFlag, itemOpenBigFlag): the glow, then the item, grown
    // from the effect's frame 50 to 55 and bobbing.
    if (g_fx == nullptr || GlowOf().playing < 0 || CurBody().busy == 0 || CurBody().open_tick < 0) {
        return;
    }
    DrawChestOpening();
}

// The slot in scope's chest opening on this copy (its glow, the opening box, the item grown and bobbing): a table body's (above), or the
// game's player's on the others' copies (DrawOthersResidentChest: no body record read, his slot names no body).
static void DrawChestOpening() {
    ChestGlow &glow = GlowOf(); // (coop-six6: the body in scope's opening, its own state on the shared models)

    CMotionModel *fx = g_fx->fx[glow.playing];
    bool          big = glow.playing == 1;
    float         time = glow.time;

    // the shared effect posed for this opening (its place, its frame), as StartOpeningFx stood it and its steps moved it
    fx->frame->SetPosition(glow.at);
    fx->frame->SetRotation(0.0f, 0.0f, 0.0f);
    fx->current_motion = 0;
    fx->motion.state.time = time - 0.5f; // Step adds the motion's 0.5
    fx->Step();
    if (!glow.said) {
        glow.said = true;
        std::fprintf(stderr, "coop: player %d's chest glow drawn on this copy (player %d's)\n", coop::BodyPlayerNo().n(), coop::LinkPlayer().n());
    }

    glow.item_drawn = 0.0f;

    // coop-chestfix: the opening box at the effect's frame, where the floor's box stands (PartnerBoxDrawBegin left that out).
    glow.box_drawn = 0.0f;
    glow.glow_drawn = 0.0f;

    if (glow.hidden_box >= 0 && g_fx->box[glow.playing] != nullptr) {
        CMotionModel *box = g_fx->box[glow.playing];

        box->frame->SetPosition(NowDngMap->boxes[glow.hidden_box].pos);
        box->frame->SetRotation(0.0f, 0.0f, 0.0f);
        box->current_motion = 0;
        box->motion.state.time = time - 0.5f; // Step adds the motion's 0.5
        box->Step();
        box->Draw();
        glow.box_drawn = box->motion.state.time;
    }

    TexManager.ReloadTexture(Vif1Packet, 0x16);

    if (big) {
        MGDraw(fx->frame);
    } else {
        fx->Draw();
    }
    glow.glow_drawn = time;

    if (ItemOf().item == nullptr || (Mutated("item_one_a_copy") && g_fx->item_owner != CurSlot()) || time <= 50.0f) { // (coop-six6: its own item)
        return;
    }

    float scale = ItemOf().full * std::min(1.0f, 0.2f * (time - 50.0f));
    float lift[4];
    float held[4];

    ItemOf().item->SetScale(scale, scale, scale);
    ItemOf().bob += 0.10471976f;

    if (ItemOf().bob >= PI) {
        ItemOf().bob -= TWO_PI;
    }

    sceVu0CopyVector(held, ItemOf().item->position);
    sceVu0CopyVector(lift, held);
    lift[1] += (big ? 0.03f : 0.5f) * sinf(ItemOf().bob);
    ItemOf().item->SetPosition(lift);
    TexManager.ReloadTexture(Vif1Packet, ItemBlockOf(CurSlot()));
    MGDraw(ItemOf().item);
    ItemOf().item->SetPosition(held);
    glow.item_drawn = scale;
}

// coop-chestfix: on her copy through her chest's opening, the floor's box she opens is left out of the frame's DrawItemBox
// (its used flag off for the draw only), as retail's draw leaves the floor's boxes out for the opening box. Put back in
// PartnerBoxDrawEnd (CoopViewEnd), so the simulation never sees it. DC_COOP_MUTATE=chestlid (twin): the floor's box, lid open
// at once, as before.
//
// coop-chestlid (Jep's 12-03 playtest: "when you open a chest, it opens instantly, it still plays the cinematic properly"): retail sets the
// floor's lid open on the tick its opening box and camera take over, its files loaded, so nobody sees that lid snap. The world opens it at
// the press (opt7: the item goes in there, on every copy), and the opener's own screen drew it wide open till the files were in. That lid is
// drawn shut till the opening box is up, then the opening box opens it; the others' copies draw theirs from the press. Draw only, put back
// in PartnerBoxDrawEnd: the world's lid stays alike on every copy. DC_COOP_MUTATE=lid_at_press (twin): drawn open at once, as before.
struct ShutLid {
    int   entry = -1; // boxes[] index, -1 none
    float lid = 0.0f;
};
ShutLid g_shut_lid;
COOP_LOCAL(g_shut_lid, "this copy's drawing: what it drew and how (presentation)");

void PartnerBoxDrawBegin() {
    // coop-six6 test hook (DC_COOP_TEST_GLOWS=1): every 30 floor draws, whose opening glows the last frame drew on this copy (draw only).
    if (static const bool glows = TestEnvOn("DC_COOP_TEST_GLOWS"); glows) {
        COOP_LOCAL_FN(log) static int draws = 0;

        if (++draws % 30 == 0) {
            char line[64] = "";
            int  at = 0;

            for (int slot = 0; slot < kMaxPlayers; slot++) {
                if (g_chest_glows[slot].playing >= 0 && g_chest_glows[slot].glow_drawn > 0.0f) {
                    // (coop-six6: "itemN" after it when its held-up item drew too, "-0" when not)
                    at += std::snprintf(line + at, sizeof line - at, " p%d%s%d", slot + 1,
                                        g_chest_glows[slot].item_drawn > 0.0f ? " item" : " -", g_chest_glows[slot].item_drawn > 0.0f ? slot + 1 : 0);
                }
            }
            std::fprintf(stderr, "coop: test: chest glows drawn in one frame on player %d's copy:%s\n", coop::LinkPlayer().n(), at > 0 ? line : " none");
        }
    }
    // (coop-six6: every opening's box: the floor's draw, CoopViewBegin, is out of any body's scope)
    for (int slot = 0; g_fx != nullptr && NowDngMap != nullptr && slot < kMaxPlayers; slot++) {
        ChestGlow &glow = g_chest_glows[slot];

        if (glow.playing < 0) {
            continue;
        }
        BodyScope opener(slot);
        // (coop-v03pt2-chests: the game's player's opening reads no body record: its own box)
        const int entry = glow.resident_box >= 0 ? glow.resident_box : CurBody().open_tick < 0 ? -1 : CurBody().open_box;

        if (entry < 0 || !ShowsPartnerChest() || Mutated("chestlid") || g_fx->box[glow.playing] == nullptr) {
            continue;
        }

        TREASURE_BOX &box = NowDngMap->boxes[entry];

        glow.hidden_box = entry;
        glow.hidden_used = box.used;
        box.used = 0;
    }
    if (const int entry = NowDngMap != nullptr && !Mutated("lid_at_press") ? PresentBoxWaits() : -1; entry >= 0) {
        g_shut_lid = {entry, NowDngMap->boxes[entry].lid_angle};
        NowDngMap->boxes[entry].lid_angle = 0.0f;
    }
    PresentLidTrace(); // coop-chestlid: test hook
}

void PartnerBoxDrawEnd() {
    if (g_shut_lid.entry >= 0 && NowDngMap != nullptr) {
        NowDngMap->boxes[g_shut_lid.entry].lid_angle = g_shut_lid.lid;
    }
    g_shut_lid = {};
    for (int slot = kMaxPlayers - 1; slot >= 0; slot--) { // (the other way round: two on one box put its flag back as it was)
        ChestGlow &glow = g_chest_glows[slot];

        if (glow.hidden_box < 0) {
            continue;
        }
        if (NowDngMap != nullptr) {
            NowDngMap->boxes[glow.hidden_box].used = glow.hidden_used;
        }
        glow.hidden_box = -1;
    }
}

// coop-b4story (Jep's LAN pack 7 playtest, 2026-11-01: B4's miniboss dropped its boxes, "P1 opened a chest and P2 couldn't see
// the other chest anymore"): through his chest's presentation (itemOpenSmallFlag, itemOpenBigFlag) retail's DrawDungeon draws his
// opening box alone and leaves every floor box out, and the presentation runs on both copies, so her screen lost all of them
// until his Cross. On her copy, from DrawDungeon's opening branch, the floor's boxes are drawn as in play from where she
// stands, all but the one he opens (the opening box's frame stands on it), that one left out for the draw only.
// DC_COOP_MUTATE=hisbox_hides (twin): every box left out on her screen, as before.
void HisPresentationBoxesDraw(const float *centre) {
    COOP_LOCAL_FN(log) static int said = 0; // the presentation said for (1 small, 2 big), 0 none
    // (coop-warmconvert, WS7: said again at each job on a warm pair, as a fresh copy says it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(said, 0);

    const int open = itemOpenSmallFlag != 0 ? 1 : itemOpenBigFlag != 0 ? 2 : 0;

    if (open == 0 || !coop::LinkPlayer().joiner() || NowDngMap == nullptr) { // (a copy not player 1's: coop-six6, players 3-6's too)
        said = open == 0 ? 0 : said;
        return;
    }

    const bool          hides = Mutated("hisbox_hides");
    const CMotionModel &model = open == 1 ? itemOpenSmall : itemOpenBig;
    int                 his = -1;
    int                 others = 0;
    sceVu0FVECTOR       pos = {centre[0], centre[1], centre[2], 1.0f};

    for (int i = 0; i < 24; i++) {
        TREASURE_BOX &box = NowDngMap->boxes[i];

        if (box.used == 0) {
            continue;
        }
        if (his < 0 && model.frame != nullptr && std::hypot(box.pos[0] - model.frame->position[0], box.pos[2] - model.frame->position[2]) < 1.0f) {
            his = i;
        } else if (DistVector(box.pos, pos) <= 160.0f * NowDngMap->draw_dist_scale) {
            others++;
        }
    }

    if (!hides) {
        const int used = his >= 0 ? NowDngMap->boxes[his].used : 0;

        if (his >= 0) {
            NowDngMap->boxes[his].used = 0;
        }
        NowDngMap->DrawItemBox(pos);
        if (his >= 0) {
            NowDngMap->boxes[his].used = used;
        }
    }

    // (the tests' line: x-opener-view -BoxBeside)
    if (said != open) {
        said = open;
        std::fprintf(stderr, "coop-hisbox: P1's %s chest presentation on her copy: %d other box(es) in reach, %d drawn, his box %d left out\n",
                     open == 1 ? "small" : "big", others, hides ? 0 : others, his);
    }
}

float PartnerBoxDrawn() {
    return g_fx != nullptr ? GlowOf().box_drawn : 0.0f;
}

float PartnerGlowDrawn() {
    return g_fx != nullptr && CurBody().busy > 0 ? GlowOf().glow_drawn : 0.0f;
}

bool PartnerPresentationLight(const float *stood, sceVu0FMATRIX light, sceVu0FMATRIX colour) {
    // Her old path's own light (unlinked, present_lockstep), else retail's from her copy's engine when the Atla is hers (coop-opt7e).
    return AtlaLight(stood, light, colour) || PresentLight(coop::BodyPlayerNo(), stood, light, colour); // (coop-six6)
}

float PartnerLightDrawn() {
    return g_atla != nullptr && g_atla->ticks > 0 ? g_atla->lit : 0.0f;
}

float PartnerItemDrawn() {
    return g_fx != nullptr && CurBody().busy > 0 ? GlowOf().item_drawn : 0.0f;
}

bool PartnerAtlaPresenting() {
    // (coop-opt7: the world's; her effect on the others' copies is draw only)
    return PresentKindOf(coop::BodyPlayerNo()) == kPresentAtla || (!PresentLocalOn() && g_atla != nullptr && g_atla->ticks > 0);
}

namespace {

// As retail's opening ends (BtGetTreasurebox*_Loop's Cross): she stands 10 in front of the box, facing it, and the item's
// message goes (if it is still hers on show).
void EndOpening() {
    PlayMotion(0, 0);

    if (!Mutated("chestturn")) { // as retail's presentation ends: 10 in front of the box, facing it
        CurBody().chara->frame->SetRotation(0.0f, -PI, 0.0f);
        CurBody().heading[0] = 0.0f;
        CurBody().heading[1] = 0.0f;
        CurBody().heading[2] = -1.0f;
    }

    if (CurBody().open_message > 0 && SystemMesNo == CurBody().open_message) {
        ClearSystemMes();
    }

    std::printf("coop: partner closes her chest's presentation after %d ticks\n", CurBody().open_tick);
    CurBody().busy = 0;
    CurBody().open_tick = -1;
    CurBody().open_hold = false;
    CurBody().open_message = -1;
    FreeOpeningItem();
    g_pose.after = 15;
    g_pose.swings = CurBody().swings;
}

// coop-atlaopen: one tick of her opening as retail's (kOpenHold): its sounds, then her pose and the item's message held
// until her Cross or Circle. True while it lasts.
bool StepOpening(int pressed) {
    if (CurBody().open_hold) {
        StepOpeningFx();

        if ((pressed & (kInputCross | kInputCircle)) != 0) {
            EndOpening();
            return ClosingPressHeld();
        }

        return true;
    }

    StepOpeningFx();
    CurBody().open_tick++;

    // coop-actorswap: where her opening's motion stands a few ticks in (r-chest-motion reads it).
    if (CurBody().open_tick == 6) {
        const int motion = CurBody().open_big ? kOpenBig : kOpenSmall;
        float     now = 0.0f;
        int       start = 0, end = 0;

        if (ChestMotionAt(motion, &now, &start, &end)) {
            std::fprintf(stderr, "coop: partner opening motion %d at frame %.1f, 6 ticks in (frames %d to %d)\n", motion, now, start, end);
        }
    }

    if (CurBody().open_tick == g_pose.ticks / 2 && BodyMatrix(g_pose.body)) {
        g_pose.sampled = true;
    }

    if (CurBody().open_tick == (CurBody().open_big ? kOpenSoundBig : kOpenSoundSmall)) {
        SndSePlay(CurBody().open_big ? SE_CHEST_OPEN_BIG : SE_CHEST_OPEN_SMALL, -1, 0);
        PartnerSpecialSound(2, 2);
    }

    if (CurBody().open_tick >= kOpenHold) {
        MessageBy by(coop::BodyPlayerNo()); // coop-itemprompt: on her screen only (coop-six6: the body's player's)
        int       motion = (CurBody().open_big ? kOpenBig : kOpenSmall) + 1;

        if (ChestMotionFrames(motion) > 0) {
            PlayMotion(motion, ChestPlayFlags(2));
        }

        // Retail's waits for Cross on player 1's pad (input_key 1); hers is up until her own press clears it.
        ItemGetMes(CurBody().open_item, CurBody().open_volume != 0 ? CurBody().open_volume : -1, -1, 0);
        CurBody().open_message = SystemMesNo;
        CurBody().open_hold = true;
        std::printf("coop: partner holds up item %d after %d ticks\n", CurBody().open_item, CurBody().open_tick);
    }

    return true;
}

} // namespace

// The partner's opening: true while it lasts, holding the partner still; then back to standing.
bool StepBusy(const InputPadState &pad) {
    int pressed = pad.buttons & ~CurBody().open_buttons;

    CurBody().open_buttons = pad.buttons;

    int &pose_after = g_pose.after; // (coop-warmreset, WS7: a close in the job before logs no pose in this one)
    COOP_TEST_TRACE_RESET(pose_after, 0);
    if (g_pose.after > 0 && --g_pose.after == 0) {
        LogPose();
    }

    // coop-opt7 step 3: her own presentation (the world half; on her copy its engine), held until its end command. coop-six6: the body
    // in scope's player's (players 3-6 with copies of their own present as she does).
    if (PresentStepFor(coop::BodyPlayerNo())) {
        return true;
    }

    if (StepAtlaFx()) { // coop-openercam: she stands through her Atla's presentation
        return true;
    }

    if (StepKeyPresentation(pressed)) { // coop-p2hurt: her gate key's
        return true;
    }

    if (CurBody().busy == 0) {
        if (g_fx != nullptr && GlowOf().playing >= 0) { // (coop-six6: its own body's; every body steps here)
            EndOpeningGlow(); // coop-openercam
        }
        return false;
    }

    if (CurBody().open_tick >= 0) { // coop-atlaopen
        return StepOpening(pressed);
    }

    StepOpeningFx(); // coop-openercam

    if (CurBody().busy == g_pose.ticks / 2 && BodyMatrix(g_pose.body)) {
        g_pose.sampled = true;
    }

    if (--CurBody().busy == 0) {
        PlayMotion(0, 0);

        if (!Mutated("chestturn")) { // as retail's presentation ends: 10 in front of the box, facing it
            CurBody().chara->frame->SetRotation(0.0f, -PI, 0.0f);
            CurBody().heading[0] = 0.0f;
            CurBody().heading[1] = 0.0f;
            CurBody().heading[2] = -1.0f;
        }

        g_pose.after = 15;
        g_pose.swings = CurBody().swings;
        return false;
    }

    return true;
}

// While the partner opens a chest its frame stands on the box, unturned, as retail's presentation
// stands the player's (StartOpening); Walk calls it after putting the frame where the partner is.
void PoseBusy() {
    if (CurBody().busy == 0 || Mutated("chestturn")) {
        return;
    }

    CurBody().chara->frame->SetPosition(CurBody().pos[0], CurBody().pos[1], CurBody().pos[2] - kOpenFront);
    CurBody().chara->frame->SetRotation(0.0f, 0.0f, 0.0f);
}

// coop-opt7 step 3 (debug\notes\opt7-design.md; Jep 11-09): her chest's and her Atla's presentation is her copy's alone, retail's
// own Init and Loop run there as its engine (coop_opener.cpp, as player 1's); these are the world half's moves of her body, on
// every copy alike (CurBody(), the state set's). others: this copy is not hers; it draws her chest's glow and item and her Atla's
// effect where she stands (coop-chestseen, coop-actorswap), draw only, never their camera, chime or messages.
void PartnerPresentChest(int entry, bool big, int item, bool posed, bool others) {
    const TREASURE_BOX &box = NowDngMap->boxes[entry];

    if (!posed) { // refused: the box stays shut, she stands where she is until her own close (kCmdPresent)
        std::printf("coop: partner's chest %d refused her: she stands for her own message\n", entry);
        return;
    }
    StartOpening(box.pos, big, true, others);
    CurBody().busy = 1;
    CurBody().open_tick = 0;
    CurBody().open_big = big;
    CurBody().open_hold = false;
    CurBody().open_message = -1;
    CurBody().open_box = entry;
    CurBody().open_item = item;
    CurBody().open_volume = 0;
    if (others) {
        LoadOpeningItem(box.pos, big, item); // ("coop: partner chest item <its model>": the tests' anchor)
    } else {
        std::printf("coop: partner chest item %d (her presentation on her copy)\n", item); // (the same anchor on her copy)
    }
    std::printf("coop: partner opens %s box %d: item %d (her presentation on her copy)\n", big ? "large" : "small", entry, item);
}

// coop-pt1111b (Jep's 11-11 playtest, item 12: "P1 opens an Atla: on P2's screen the Atla vanishes instantly instead of staying
// until the end of the opening animation"): the world takes the ball at the press on every copy (StartAtla: retail's step 0 sets
// its used to 0, and the effect on the ball stands in its place on the opener's screen until the presentation ends). The others'
// copies drew that effect for player 2's Atla alone (PartnerPresentAtla); for player 1's, the game's player, nothing stood in the
// ball's place there and it vanished. Any opener's now, on every copy but the opener's: the effect on the ball, turned as the
// opener's, stepped by the world's tick and drawn until the presentation ends. One such effect a copy (one other opener at a time
// with two players; a third player's Atla while another's plays on this copy is said and not drawn here).
// coop-atlafly (Jep's rc1 playtest: "when PLAYER 2 opens an Atla, on PLAYER 1's screen the light ... does NOT fly to Xiao; it just
// goes up and down in place"): retail's effect (saget.chr) carries its light balls (the four "null9" frames under "null11_1_1",
// each a few "tama" spheres) up off the ball and down to hand height some 4 out on its +z, where retail's pose holds Toan's hands
// (his body 9.4 out, kAtlaFront): nothing in it reads where the player is. A member in her stance (coop-actorswap: she stays
// where she pressed, the effect turned to her, her grab carrying her body some 10 further out) stands 20 out, so the balls came
// down at the ball, 16 short of her, on every copy (her own screen's close-up camera, which the effect carries, hid it; his
// screen showed it). Now, after each step of an opener's effect (retail's on the opener's copy, motionDrive; the others' draw of
// it, OthersAtlaFxStep), the balls are carried by the gap between where retail's pose stands the body and where the opener's
// body stands, from nothing as they rise (effect frame 70) to all of it as they land (frame 114): they come down where retail's
// do against Toan, against her. Retail's own pose (Toan: his body 9.4 out) has no gap, so his is as before. Every copy reads the
// same body (the world's), so every screen agrees. DC_COOP_MUTATE=atlafly_off (twin): not carried, as before.
constexpr float kAtlaFlyFrom = 70.0f;  // the effect frame its balls start up off the ball
constexpr float kAtlaFlyTo = 114.0f;   // ... and the frame they have come down
constexpr int   kAtlaFlyGroups = 4;
// Its light balls: the "null9" children of "null11_1_1" (by walking them: the game's name search stops at "__", so all four
// names find the first). Their count, up to kAtlaFlyGroups, into balls.
int AtlaFlyBalls(CCharacter *fx, CFrame **balls) {
    CFrame *group = fx != nullptr && fx->frame != nullptr ? fx->frame->SearchFrame((char *) "null11_1_1") : nullptr;
    int     n = 0;

    for (CFrame *f = group != nullptr ? group->child : nullptr; f != nullptr && n < kAtlaFlyGroups; f = f->brother) {
        if (std::strncmp(f->name, "null9", 5) == 0) {
            balls[n++] = f;
        }
    }
    return n;
}

// The opener's body on this copy (its skeleton's root, where retail's pose stands it), false when it has none here.
bool AtlaOpenerBody(int opener, float *at) {
    // (coop-six6: players 3-6's own body slot)
    // (R3 S11, Jep 11-28: player 2's by number too: it read the scope's body, slot 1 outside any, where the others' effect steps it)
    const Partner *other = opener >= 2 && opener <= kMaxPlayers ? &g_bodies[PlayerSlot(opener)] : nullptr;
    CFrame *body = opener == ActorNumber(0) ? (CFrame *) CharaFrame
                   : other != nullptr && other->chara != nullptr ? other->chara->frame
                                                                 : nullptr;

    if (body == nullptr) {
        return false;
    }
    at[0] = body->position[0];
    at[1] = body->position[2];
    if (body->child != nullptr) {
        sceVu0FMATRIX root;

        body->child->GetLWMatrix(root);
        at[0] = root[3][0];
        at[1] = root[3][2];
    }
    return true;
}

void AtlaFlyToOpener(CCharacter *fx, int opener) {
    static const bool off = Mutated("atlafly_off");
    float             body[2];

    if (off || fx == nullptr || fx->frame == nullptr || !AtlaOpenerBody(opener, body)) {
        return;
    }

    // What each ball was carried by at its last step, and where that left it: a step whose motion has no key for a ball leaves its
    // place as it was (the carry still in it), so the last carry comes off before the new one goes on, unless the motion put the
    // ball back itself (its place no longer the one left). One slot per effect on this copy (retail's and the others' draw).
    struct Carried {
        CFrame *ball = nullptr;
        float   by[3] = {};
        float   left[3] = {};
    };
    COOP_LOCAL_FN(own) static Carried carried[2][kAtlaFlyGroups];
    Carried       *mine = fx == &shortAtraEffect ? carried[0] : carried[1];

    const float time = fx->motion_type.state.time;
    float       s = (time - kAtlaFlyFrom) / (kAtlaFlyTo - kAtlaFlyFrom);

    if (s <= 0.0f) {
        for (int i = 0; i < kAtlaFlyGroups; i++) {
            mine[i] = Carried{};
        }
        return;
    }
    s = std::min(s, 1.0f);
    s = s * s * (3.0f - 2.0f * s);

    sceVu0FVECTOR turn = {};

    fx->frame->GetRotation(turn);
    // where retail's pose stands the body: kAtlaFront out on the effect's +z
    const float gap[2] = {body[0] - (fx->pos[0] + kAtlaFront * sinf(turn[1])), body[1] - (fx->pos[2] + kAtlaFront * cosf(turn[1]))};

    CFrame   *balls[kAtlaFlyGroups];
    const int count = AtlaFlyBalls(fx, balls);

    for (int i = 0; i < count; i++) {
        CFrame  *ball = balls[i];
        Carried &c = mine[i];

        if (ball == nullptr || ball->parent == nullptr) {
            continue;
        }

        const bool kept = c.ball == ball && ball->local[3][0] == c.left[0] && ball->local[3][1] == c.left[1] && ball->local[3][2] == c.left[2];

        // the world gap in its parent's own axes (a turn about y, no scale)
        sceVu0FMATRIX parent;

        ball->parent->GetLWMatrix(parent);
        for (int axis = 0; axis < 3; axis++) {
            const float by = s * (gap[0] * parent[axis][0] + gap[1] * parent[axis][2]);

            ball->local[3][axis] += by - (kept ? c.by[axis] : 0.0f);
            c.by[axis] = by;
            c.left[axis] = ball->local[3][axis];
        }
        c.ball = ball;
        ball->world_valid = false;
    }
}

void OthersAtlaFxStart(int opener, int entry, float turn) {
    if (g_atla != nullptr && g_atla->ticks > 0 && g_atla->opener != opener) {
        std::printf("coop: player %d's Atla effect not drawn on this copy: player %d's plays\n", opener, g_atla->opener);
        return;
    }
    if (PlaceAtlaFx(NowDngMap->atra[entry].pos, turn)) { // (another player's effect: no body read, R3 S11)
        std::printf("coop: partner Atla effect drawn on this copy (her presentation is her copy's)\n");
    }
    if (g_atla != nullptr && g_atla->ticks > 0) {
        g_atla->opener = opener;
        std::printf("coop: player %d's Atla effect drawn on this copy from link tick %lld (its presentation is its opener's copy's)\n", opener,
                    (long long) NetplayLinkTick());
    }
}

void OthersAtlaFxStep(int opener) {
    if (g_atla != nullptr && g_atla->ticks > 0 && g_atla->opener == opener) { // (draw only: its frame for the next draw)
        g_atla->chara->Step();
        AtlaFlyToOpener(g_atla->chara, opener); // coop-atlafly
        g_atla->ticks++;
    }
}

// coop-atlafly test hook (DC_COOP_TEST_ATLA_FLY, x-opener-view -AtlaFly): each tick of an opener's Atla on this copy, where the
// effect's main light ball ("null9__ba_1_1_1", the one carrying "light01_1") stands against the opener's body (its skeleton's
// root): retail's effect on the opener's copy, the others' draw of it elsewhere. Read only.
void LogAtlaFly(int opener, bool here, int tick) {
    static const bool log = TestEnv("DC_COOP_TEST_ATLA_FLY") != nullptr;

    if (!log) {
        return;
    }

    CCharacter *fx = nullptr;

    if (here) {
        // coop-atlafix: the Atla's status on the opener's copy is its engine's own screen state (coop-tripwires3, ScreenOwn), read as
        // the engine's step, motionDrive and the draw see it; the world's word, which this world half's hook ran beside, stays 0 there.
        const PresentScreenIn screen;

        fx = atraGetStatus != 0 ? &shortAtraEffect : nullptr;
    } else if (g_atla != nullptr && g_atla->ticks > 0 && g_atla->opener == opener) {
        fx = g_atla->chara;
    }
    CFrame *first[kAtlaFlyGroups];
    CFrame *ball = AtlaFlyBalls(fx, first) > 0 ? first[0] : nullptr;
    float   body[2];

    if (ball == nullptr || !AtlaOpenerBody(opener, body)) {
        return;
    }

    sceVu0FMATRIX at;

    ball->GetLWMatrix(at);

    const float dx = at[3][0] - body[0];
    const float dz = at[3][2] - body[1];
    const float bx = at[3][0] - fx->pos[0];
    const float bz = at[3][2] - fx->pos[2];
    const float sx = body[0] - fx->pos[0];
    const float sz = body[1] - fx->pos[2];

    // (coop-xiaoatla: the opener body's motion and its frame, against the effect's)
    const Partner *other = opener >= 2 && opener <= kMaxPlayers ? &g_bodies[PlayerSlot(opener)] : nullptr;
    CCharacter    *posed = opener == ActorNumber(0) ? &CharaMain : other != nullptr ? other->chara : nullptr;

    std::fprintf(stderr, "coop-atlafly: player %d's Atla on p%d (%s) tick %d frame %.1f light (%.1f %.1f %.1f) body (%.1f %.1f) %.1f from the ball: light to body %.1f, from ball %.1f; motion %d at %.2f\n",
                 opener, coop::OwnPlayer().or_host().n(), here ? "opener" : "other", tick, fx->motion_type.state.time, at[3][0], at[3][1], at[3][2],
                 body[0], body[1], sqrtf(sx * sx + sz * sz), sqrtf(dx * dx + dz * dz), sqrtf(bx * bx + bz * bz), posed != nullptr ? posed->motion_no : -1,
                 posed != nullptr ? posed->GetNowTime() : -1.0f);
}

void OthersAtlaFxEnd(coop::MaybePlayer opener) {
    if (g_atla == nullptr || g_atla->ticks == 0 || (g_atla->opener != 0 && coop::PlayerFromWire(g_atla->opener) != opener)) {
        return;
    }
    std::printf("coop: player %d's Atla effect ends on this copy at link tick %lld after %d ticks, drawn %d times\n", opener.n(),
                (long long) NetplayLinkTick(), g_atla->ticks, g_atla->drawn);
    g_atla->ticks = 0;
    g_atla->opener = 0;
}

// coop-v03pt2-chests (Jep's v0.3 playtest 2, 11/11b): the game's player's chest on every other copy. Retail's presentation runs on
// his copy alone (coop-opt7), and coop-chestseen drew an opening's glow, box and item on the others' copies for a table body's
// (PartnerPresentChest, players 2-6) only: the resident's (CharaMain's) chest showed there as a bare open box. Now his too, from the
// world half's press (coop_opener PresentStartFor), in his own slot's glow and item (no body record read: his slot names no body).
void OthersResidentChestStart(int opener, int entry, bool big, int item) {
    if (Mutated("resident_chest_unseen") || NowDngMap == nullptr || entry < 0 || opener < 1 || opener > kMaxPlayers) {
        return;
    }
    const float *at = NowDngMap->boxes[entry].pos;
    BodyScope    scope(PlayerSlot(opener));

    StartOpeningFx(at, big);
    if (GlowOf().playing < 0) {
        return;
    }
    GlowOf().resident_box = entry;
    LoadOpeningItem(at, big, item); // ("coop: partner chest item <its model>")
    std::printf("coop: player %d's chest %d drawn on this copy from link tick %lld: item %d (the game's player's, his presentation is his copy's)\n",
                opener, entry, (long long) NetplayLinkTick(), item);
}

void OthersResidentChestStep(int opener) {
    if (opener < 1 || opener > kMaxPlayers || g_chest_glows[PlayerSlot(opener)].resident_box < 0) {
        return;
    }
    BodyScope scope(PlayerSlot(opener));

    StepOpeningFx(); // (it stops itself at 79 and holds, as the opener's)
}

void OthersResidentChestEnd(coop::MaybePlayer opener) {
    if (!opener.has() || g_chest_glows[opener.get().slot()].resident_box < 0) {
        return;
    }
    BodyScope scope(opener.get().slot());

    FreeOpeningItem();
    EndOpeningGlow();
    GlowOf().resident_box = -1;
    std::printf("coop: player %d's chest drawn on this copy ends at link tick %lld\n", opener.n(), (long long) NetplayLinkTick());
}

void DrawOthersResidentChest() {
    for (int slot = 0; g_fx != nullptr && NowDngMap != nullptr && slot < kMaxPlayers; slot++) {
        if (g_chest_glows[slot].resident_box < 0 || g_chest_glows[slot].playing < 0) {
            continue;
        }
        BodyScope scope(slot);

        if (ShowsPartnerChest()) {
            DrawChestOpening();
        }
    }
}

void PartnerPresentAtla(int entry, bool others, float *turn) {
    const ATRA_BOLL &ball = NowDngMap->atra[entry];

    AtlaStanceAt(ball.pos);
    AtlaPoseStart();
    *turn = AtlaOf().turn;
    if (others) {
        StartAtlaFx(ball.pos, true);
        if (g_atla != nullptr && g_atla->ticks > 0) {
            g_atla->opener = coop::PlayerToWire(coop::BodyPlayerNo()); // (by number) (the body's player: the partner's 2; coop-six6: players 3-6's own)
            std::printf("coop: player %d's Atla effect drawn on this copy from link tick %lld (its presentation is its opener's copy's)\n",
                        coop::BodyPlayerNo().n(), (long long) NetplayLinkTick());
        }
    }
    // (the tests' line, as her old path's: x-atla-open reads the ball, her place, her facing and her step back)
    std::printf("coop: partner Atla presentation starts at (%.1f %.1f %.1f), she stands (%.1f %.1f) facing %.3f, effect turned %.3f, steps to (%.1f %.1f) (her presentation on her copy, member %d)\n",
                ball.pos[0], ball.pos[1], ball.pos[2], CurBody().pos[0], CurBody().pos[2], AtlaOf().face, AtlaOf().turn,
                AtlaOf().slide > 0 ? AtlaOf().slide_to[0] : CurBody().pos[0], AtlaOf().slide > 0 ? AtlaOf().slide_to[1] : CurBody().pos[2],
                CurBody().loaded_chara);
}

bool PartnerPresentStep(int kind, int ticks, bool others) {
    if (kind == kPresentAtla) {
        if (others) {
            OthersAtlaFxStep(coop::PlayerToWire(coop::BodyPlayerNo())); // (the Atla effect is by number) (coop-six6: the body's player's)
        }
        if (AtlaOf().slide > 0) { // coop-actorswap: her step back to retail's distance
            const float t = (float) (kAtlaSlideTicks - --AtlaOf().slide) / (float) kAtlaSlideTicks;

            CurBody().pos[0] = AtlaOf().slide_from[0] + (AtlaOf().slide_to[0] - AtlaOf().slide_from[0]) * t;
            CurBody().pos[2] = AtlaOf().slide_from[1] + (AtlaOf().slide_to[1] - AtlaOf().slide_from[1]) * t;
            CurBody().chara->frame->SetPosition(CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]);
        }
        AtlaGrabToChime(CurBody().chara, nullptr, CurBody().loaded_chara, AtlaWorldFrame(ticks)); // coop-xiaoatla
        if (ticks == 6) { // coop-actorswap: where her grab stands a few ticks in (r-chest-motion reads it)
            float now = 0.0f;
            int   start = 0, end = 0;

            if (CurBody().motion == kAtlaGrab && ChestMotionAt(kAtlaGrab, &now, &start, &end)) {
                std::fprintf(stderr, "coop: partner Atla grab motion %d at frame %.1f, 6 ticks in (frames %d to %d)\n", kAtlaGrab, now, start, end);
            }
        }
        // coop-atlaswap: Toan's pose from the effect's end (frame 129.5, its tick), as retail's step 1 sets it (motion_no 0x2F)
        // coop-xiaoatla: from his pose's frame 129 (retail's PAL rule, the game's player's: StepWorld), not a tick count (twin: tick 130)
        float pose_now = 0.0f;
        int   pose_start = 0, pose_end = 0;

        if (AtlaOf().pose && CurBody().motion == kAtlaPose &&
            (Mutated("atla_tick_clock") ? ticks == kAtlaEndTick : ChestMotionAt(kAtlaPose, &pose_now, &pose_start, &pose_end) && pose_now >= 129.0f)) {
            PlayMotion(kAtlaPoseEnd, ChestPlayFlags(0));
        }
        return false;
    }
    if (CurBody().open_tick < 0) {
        return false; // refused: nothing to step
    }
    if (others) {
        StepOpeningFx(); // the glow's next frame on the others' copies (it stops itself at 79)
    }
    if (CurBody().open_hold) {
        return false;
    }
    CurBody().open_tick++;
    if (CurBody().open_tick == 6) { // coop-actorswap: where her opening's motion stands a few ticks in (r-chest-motion reads it)
        const int motion = CurBody().open_big ? kOpenBig : kOpenSmall;
        float     now = 0.0f;
        int       start = 0, end = 0;

        if (ChestMotionAt(motion, &now, &start, &end)) {
            std::fprintf(stderr, "coop: partner opening motion %d at frame %.1f, 6 ticks in (frames %d to %d)\n", motion, now, start, end);
        }
    }
    if (CurBody().open_tick == g_pose.ticks / 2 && BodyMatrix(g_pose.body)) {
        g_pose.sampled = true;
    }
    if (CurBody().open_tick < kOpenHold) {
        return false;
    }

    const int motion = (CurBody().open_big ? kOpenBig : kOpenSmall) + 1;

    if (ChestMotionFrames(motion) > 0) {
        PlayMotion(motion, ChestPlayFlags(2));
    }
    CurBody().open_hold = true;
    std::printf("coop: partner holds up item %d after %d ticks\n", CurBody().open_item, CurBody().open_tick);
    return true;
}

void PartnerPresentEnd(int kind, bool posed) {
    if (kind == kPresentAtla) {
        OthersAtlaFxEnd(coop::BodyPlayerNo()); // (the others' effect; coop-six6: the body's player's)
        if (CurBody().motion == kAtlaGrab || CurBody().motion == kAtlaHold || AtlaOf().pose) {
            PlayMotion(0, 0);
        }
        AtlaOf().pose = false;
        AtlaOf().slide = 0;
        AtlaOf().carry_on = false; // coop-atlacam: her frame back on her place, where her body stood
        // as retail's end turns the opener round, toward the ball (AtlaOf().end)
        CurBody().chara->frame->SetRotation(0.0f, AtlaOf().end, 0.0f);
        CurBody().heading[0] = sinf(AtlaOf().end);
        CurBody().heading[1] = 0.0f;
        CurBody().heading[2] = cosf(AtlaOf().end);
        return;
    }
    if (posed && CurBody().open_tick >= 0) {
        EndOpening();
    }
    EndOpeningGlow(); // (coop-six6: its own body's glow)
}

// rolesslice (the transitions audit's P2): a body's presentation state ended in its record alone, where the record is no body any more (a copy
// apart whose player is the game's: a drop's or a waited stay's member change; its member is the game's player's, posed as the resident):
// nothing of it is posed or drawn, its record is not read as a body (the scope lint's "resident's body read in its own scope").
static void PartnerPresentForgetDraw(int slot);
void PartnerPresentForget(int slot) {
    if (slot < 0 || slot >= kMaxPlayers) {
        return;
    }
    Partner &record = g_bodies[slot];

    record.busy = 0;
    record.open_tick = -1;
    record.open_hold = false;
    record.open_message = -1;
    g_atla_poses[slot].pose = false;
    g_atla_poses[slot].slide = 0;
    g_atla_poses[slot].carry_on = false;
    PartnerPresentForgetDraw(slot);
    std::fprintf(stderr, "coop: player %d's record ends its presentation pose (no body: its player is the game's)\n", slot + 1);
}

// (its draw: this copy's own glow, item and Atla effect of that record)
static void PartnerPresentForgetDraw(int slot) {
    g_chest_glows[slot].playing = -1;
    if (g_fx != nullptr) {
        if (g_fx->item_owner == slot) {
            g_fx->item_owner = -1;
        }
        if (g_chest_items[slot].item != nullptr) {
            g_chest_items[slot].item = nullptr;
            g_chest_glows[slot].item_drawn = 0.0f;
            TexManager.DeleteTextureBlock(ItemBlockOf(slot));
            TexManager.CleanUpTextureList();
        }
    }
    OthersAtlaFxEnd(coop::PlayerAtSlot(slot)); // (draw only)
}

// coop-openpos (Jep's 2026-10-28 playtest: her chest opening "starts too far away from the chest"): where her character goes
// for the tick's step and draw (CoopStep's partner->SetPosition, which sets the frame and shadow too): her place, but on the box
// while she opens a chest, as PoseBusy puts the frame. That step put the frame back on her place, 10 in front, every tick, so
// the opening's motion carried her body out to 19 from the box instead of retail's 10 (LogPose: "body 19.1 from it").
// DC_COOP_MUTATE=openframe: her place, as before.
void PartnerFramePlace(float *at) {
    sceVu0CopyVector(at, CurBody().pos);

    if (AtlaOf().pose) { // coop-atlaswap: Toan's Atla pose stands on the ball
        at[0] = AtlaOf().pose_ball[0];
        at[2] = AtlaOf().pose_ball[1];
        return;
    }
    if (AtlaOf().carry_on) { // coop-atlacam: posed, her frame the grab's carry back from her place, so her body stands on it
        at[0] -= AtlaOf().carry[0];
        at[2] -= AtlaOf().carry[1];
        return;
    }

    if (CurBody().busy > 0 && !Mutated("chestturn") && !Mutated("openframe")) {
        at[2] -= kOpenFront;
    }
}

// coop-pickup (Jep's rc1 playtest, 2026-11-13: on B11 Xiao picked up a dragon's attachment, and its "acquired" came about 3 s
// later): her attachment or story item was handed to player 1's tick (the pickup event), which retail reads only in his own
// play step and only while his character is up (DunMoveChara: CheckLife, no script or event first), so her message waited for
// his knock-down to end (the log: "the player is down", her pickup, "the player gets up", then GetITEM), and would for his
// chest or a script too. Retail's pickup is BtGetAttach_Init on the tick the player's step reads it: the item (an attachment
// with its volume), the "acquired" message for 0x78 ticks, the dungeon message hidden as long, SE_ITEM_GET; no motion and no
// task (GAME_TASK_ATTACH_LOOP is entered by nothing). The picker gets the same on her own pickup tick, its message hers.
// BtGetAttach_Init itself is not called: it writes the small chest's item (BtGetTreasureboxSmall_itemNo), which another
// player's chest presentation may be reading; its autoCamTrial is the player's camera, not hers (hers runs its own each tick).
// Any player: picker is the player number, on every copy alike (the floor and the message slot are the same on all).
// False (the pickup event as before): DC_COOP_MUTATE=pickup_waits (twin), or the message slot holds another player's message
// that waits for a key (his chest's "acquired"): one slot, so hers waits for his tick rather than wipe his.
static bool PickerGetsDrop(coop::PlayerNum picker, int item) {
    // (R3 S11 test hook DC_COOP_TEST_PICKUP_WAITS=1: as the twin pickup_waits, for a row whose own proof is another switch)
    if (static const bool waits = TestEnvOn("DC_COOP_TEST_PICKUP_WAITS"); Mutated("pickup_waits") || waits) {
        return false;
    }
    if (const int held = SystemMesFor(); SystemMesInputKey != 0 && held != 0 && coop::PlayerFromWire(held) != picker) {
        std::printf("coop-pickup: player %d's item %d waits: player %d's message %d is up for a key\n", picker.n(), item, held, SystemMesNo);
        return false;
    }

    int volume = 0;

    if (item >= ITEM_ATTACH_START && item < ITEM_ATTACH_SLAYER_END) {
        volume = createAttachVolume(item, selectMapNo);
    }
    {
        MessageBy by(picker);
        ((CDngStatusData *) UserStatus)->GetItem(item, volume);
        ClearSystemMes();
        ItemGetMes(item, volume, 0x78, 0);
    }
    DngMessMan.hide_timer = 0x78;
    SndSePlay(SE_ITEM_GET, -1, 0);
    std::printf("coop-pickup: player %d gets item %d (volume %d) on its pickup's tick %lld, its message set\n", picker.n(), item, volume,
                (long long) NetplayLinkTick());
    return true;
}
