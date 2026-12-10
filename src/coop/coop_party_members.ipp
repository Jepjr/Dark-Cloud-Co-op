// coop_party.cpp's part: members, loans and stand-ins. Included by coop_party.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

bool TableHasBlock(int block) {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.name[0] != 0 && texture.block == block) {
            return true;
        }
    }

    return false;
}

} // namespace

void DrawBlocksSnapshotApplied() {
    // (coop-b1mergehide2: each piece timed, said with its line: a loaded PC's dungeon apply spent 3.9 s in this function's call)
    auto       at = std::chrono::steady_clock::now();
    const auto lap = [&at] {
        const auto now = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - at).count();
        at = now;
        return ms;
    };
    TexManager.DeleteTextureBlock(0x42);
    TexManager.DeleteTextureBlock(0x45);
    CoopHudIconsAgain();

    COOP_LOCAL_FN(own) static std::vector<u_long128> file;
    // (64-byte aligned, as the loaders' own buffers)
    auto data = [] { return reinterpret_cast<u_char *>(file.data()) + (64 - reinterpret_cast<std::uintptr_t>(file.data()) % 64) % 64; };

    file.assign((512 * 1024 + 64) / sizeof(u_long128), u_long128{});
    const double cleared = lap(); // (the two blocks out, the HUD icons again, the buffer)

    int  size = 0;
    char itempack[] = "itempack.img";
    char icons[] = "itemlst.img";

    if (mode == GAME_MODE_DUNGEON && TexManager.GetTexture((char *) "itempack", -1) != nullptr &&
        (size = LoadFileMenuData(itempack, reinterpret_cast<unsigned int *>(data()))) > 0) {
        const double read = lap();
        const int moved = ReloadAtTableKeys(-1, [&] { TexManager.EnterIMGFile(data(), -1, 0, 0); });
        std::fprintf(stderr, "coop: after the state set: the HUD sheet (itempack.img) entered again, %d picture(s) at the table's keys (ms: "
                     "blocks out %.1f, read %.1f, entered %.1f)\n", moved, cleared, read, lap());
    }

    if (TableHasBlock(0x43) && (size = LoadFileMenuData(icons, reinterpret_cast<unsigned int *>(data()))) > 0) {
        LOADTEXTURE_INFO2 table[2] = {{(char *) data(), 0x43, 0}, {nullptr, 0, 0}};
        const int         moved = ReloadAtTableKeys(0x43, [&] { TexManager.LoadTextureBlockEX(0x43, table); });
        HudIconSheetEntered();
        std::fprintf(stderr, "coop: after the state set: the HUD's icon sheets (itemlst.img) entered again, %d picture(s) at the table's keys\n", moved);
    }

    if (u_char *bank = TableHasBlock(kWheelTextureBlock) ? CoopWheelBank() : nullptr; bank != nullptr) { // (coop-p2controls: retail's bank)
        LOADTEXTURE_INFO2 table[2] = {{(char *) bank, kWheelTextureBlock, 0}, {nullptr, 0, 0}};
        const int         moved = ReloadAtTableKeys(kWheelTextureBlock, [&] { TexManager.LoadTextureBlockEX(kWheelTextureBlock, table); });
        CoopWheelSheetNote("state set apply (rekeyed to the table)");
        std::fprintf(stderr, "coop: after the state set: the faces (quickchr.img) entered again, %d picture(s) at the table's keys\n", moved);
    }
}

// coop-p2eyehand: a character's motion clock into a BodyKept and back (the hand's and its slingshot's, PartnerMotionTake and
// PartnerSnapshotApplied; the body's own has its yaw and place besides, written out there).
static void HandMotionTake(const CCharacter &c, Partner::BodyKept &m) {
    const MOTION_STATE &state = c.motion_type.state;

    m.set = true;
    m.no = c.motion_no;
    m.flags = c.motion_flags;
    m.speed = c.motion_speed;
    m.time = state.time;
    m.blend = state.blend;
    m.blend_step = state.blend_step;
    m.frame = state.frame;
    m.next_frame = state.next_frame;
    m.asked = state.motion_no;
    m.playing = state.playing_no;
    m.blending = state.blending;
}

static void HandMotionPut(CCharacter &c, const Partner::BodyKept &m) {
    if (!m.set) {
        return;
    }
    MOTION_STATE &state = c.motion_type.state;

    c.motion_no = m.no;
    c.motion_flags = m.flags;
    c.motion_speed = m.speed;
    state.time = m.time;
    state.blend = m.blend;
    state.blend_step = m.blend_step;
    state.frame = m.frame;
    state.next_frame = m.next_frame;
    state.motion_no = m.asked;
    state.playing_no = m.playing;
    state.blending = m.blending;
}

// R3 S10 (Jep 11-28): the pair partner's body (NetplayPairPartner, alike on every copy), here and in PartnerMotionTake: both ran in no
// scope, so slot 1's (player 2's) whoever the pair partner was; with player 3 the pair partner a joiner's copy loaded its body again
// facing its own old way (the sender's facing and motion clock never taken), and the frame's turn parted the copies (test_pairstep's
// first row, OUT OF SYNC at its first checksum once every slot's frame is summed). DC_COOP_MUTATE=partner_motion_slot_two (twin):
// player 2's, as before.
static int PartnerMotionSlot() {
    return Mutated("partner_motion_slot_two") ? PlayerSlot(2) : PlayerSlot(coop::PairStepPlayer()); // pair: the twin's old body (R3 S11: the step's)
}

// coop-backonfloor (12-04, three players, OUT OF SYNC 70 ticks after player 1 came back to the floor players 2 and 3 stayed on: player 3's
// body slot alone apart on his copy): the set took the facing and motion clock of the pair partner's body alone, and loaded only that one
// again. Player 3's body, loaded again on the taking copy at its next step ("loaded again on its floor"), kept its place but faced the
// fresh frame's way, its motion started over; on the group's copies it faced where it had turned. Every body the set took goes on from its
// own (each slot's body_kept), the pair partner's as before. DC_COOP_MUTATE=body_kept_pair_only (twin): the pair partner's alone, as before.
static bool BodyKeptPairOnly() {
    return Mutated("body_kept_pair_only");
}

static void BodySnapshotApplied(bool pair_slot);

void PartnerSnapshotApplied() {
    coop::ResidentHintTick(); // (R3 S11: the lint's hint, the roles as the state set just applied has them: a joiner's merge)
    const int pair = PartnerMotionSlot();

    for (const coop::PlayerNum each : coop::Players()) {
        const int slot = each.slot();

        if (slot != pair && (BodyKeptPairOnly() || !g_bodies[slot].body_kept.set)) { // (a body the set took; the pair partner's always, as before)
            continue;
        }
        BodyScope scope(slot);
        LintSite  site("snapshot"); // (R3 S11: the reader's name on the runtime lint's lines)

        BodySnapshotApplied(slot == pair);
    }
}

// The record as it was kept, with the object's parts a load just made (the model, its arenas and what they hold: this copy's own).
static void BodyRecordBack(const Partner &kept) {
    Partner &now = CurBody();
    Partner  fresh = now;

    now = kept;
    now.chara = fresh.chara;
    now.tex_anime = fresh.tex_anime;
    now.arena = fresh.arena;
    now.pack = fresh.pack;
    now.model = fresh.model;
    now.weapon = fresh.weapon;
    now.weapon_loaded = fresh.weapon_loaded;
    now.weapon_mark = fresh.weapon_mark;
    now.hand = fresh.hand; // coop-p2eyehand: the hand loaded with the body (its weapon in the body's hand until the next step)
    now.hand_loaded = fresh.hand_loaded;
    now.hand_motion = fresh.hand_motion;
    now.held_out = fresh.held_out;
    now.ex_pack = fresh.ex_pack;
    now.ex_model = fresh.ex_model;
    now.ex_arena = fresh.ex_arena;
    now.ex_chara = fresh.ex_chara; // (the chest motions went with the old model)
}

// coop-ownobjsweep (the class of coop-ringanswer's desync): the object of a body its record already has (loaded_chara the member) on a
// copy that holds none: hers after her floor's opening joined, which she played as the game's player (her slot no body there, so her copy
// never made one, his kept the one it had). Load is the object's and the record's both: it started the record's motion, busy, swing,
// shots and chest motions again, on the copy that made the object alone. Here the object alone is made: the record and the player's own
// record go back as they were, as a state set's apply keeps them (BodySnapshotApplied). DC_COOP_MUTATE=own_object_reads (twin): Load.
bool LoadObjectAlone(int chara) {
    if (Mutated("own_object_reads")) {
        return Load(chara);
    }
    const Partner   kept = CurBody();
    const PlayerOwn kept_own = CurOwn();

    if (!Load(chara)) {
        return false;
    }
    BodyRecordBack(kept);
    CurOwn() = kept_own;
    std::fprintf(stderr, "coop: player %d's body object made for its record (member %d): the record kept [link tick %lld]\n", CurSlot() + 1, chara,
                 (long long) NetplayLinkTick());
    return true;
}

static void BodySnapshotApplied(bool pair_slot) {

    // R3 S11 (lane D, Jep 11-29): the pair partner the game's player as the set has the roles (her floor's scene, joined: hers on every
    // copy, ResidentPlayer()): her body is the globals the set brought, her slot a record no step keeps and no sum reads (PlaysAsBody).
    // It loaded a body for that slot from its stale record (her copy's: the motion PartnerMotionTake took from it too). The sender takes
    // nothing for it either (PartnerMotionTake). DC_COOP_MUTATE=snapshot_resident_load (twin): loaded, as before.
    if (ScopeIsResident() && !Mutated("snapshot_resident_load")) {
        std::printf("coop: the state set's pair partner (player %d) is the game's player: no body loaded in its slot\n", coop::BodyPlayerNo().n());
        return;
    }
    const int chara = CurBody().loaded_chara;

    // coop-stayerhello (x-floor-join-reverse-start, OUT OF SYNC at the lockstep's first checksum): a copy with no partner body
    // of its own yet (his copy on the floor alone, her state taken) loads it here too. Left to its next frame's load, the body
    // went beside the player ("load: floor changed"), not where the state set has her. DC_COOP_MUTATE=partner_unloaded_skip
    // (twin): skipped, as before.
    if (Mutated("partner_stale_tex") || (CurBody().chara == nullptr && Mutated("partner_unloaded_skip")) || chara < 0 || chara > 5 ||
        UserStatus == nullptr) {
        return;
    }

    // The state set's fields are the pair's (the lockstep reads them): only the model, its arenas and what they hold are this
    // copy's own. The load's placing, motion and counters go back to the state set's.
    const Partner kept = CurBody();
    // coop-floorrejoindesync (Jep's v0.4 playtest 12-09 01:42, split: OUT OF SYNC at the lockstep's first checksum after player 2 came
    // back onto player 1's floor, every check after it): the load writes the player's own record too. His copy, the sender, still held
    // her body on that floor, so his join set her arrival stand (arrive_floor) for a load his copy never makes; this reload, on her copy
    // alone, spent it (-100), his kept it (0): g_own[1] apart for good. The own record goes back to the set's as the body's does.
    // DC_COOP_MUTATE=snapshot_own_spent (twin): the load's own record kept, as before.
    const PlayerOwn kept_own = CurOwn();
    sceVu0FVECTOR facing = {0.0f, 0.0f, 0.0f, 0.0f};

    if (CurBody().chara != nullptr && CurBody().chara->frame != nullptr) {
        CurBody().chara->frame->GetRotation(facing);
    }
    std::printf("coop: partner %d loaded again for the floor's state set%s\n", chara, CurBody().chara == nullptr ? " (no body here before)" : "");
    std::fflush(stdout);
    if (!Load(chara)) {
        CurBody().loaded_chara = -1;
        return;
    }

    BodyRecordBack(kept);
    Partner &now = CurBody();

    if (!Mutated("snapshot_own_spent")) {
        if (CurOwn().arrive_floor != kept_own.arrive_floor || CurOwn().revive != kept_own.revive) {
            std::fprintf(stderr, "coop: P%d's own record goes back to the state set's after its reload (arrive_floor %d, was %d)\n", CurSlot() + 1,
                         CurOwn().arrive_floor, kept_own.arrive_floor);
        }
        CurOwn() = kept_own;
    }
    ArrivalSnapshotApplied();

    // coop-p1follows (w-town-apart -P1Follows, OUT OF SYNC at the merge's first checksum): the body goes on from the sender's
    // motion clock and facing. Restarted at its first frame, a swing under way at the take reached its blow (StepAttack: 0.4
    // of the motion's length) ticks later here: her Xiao's shot and its weapon wear on her copy only; faced as this copy's old
    // body faced, her shot flew another way (Shoot reads the body's yaw). DC_COOP_MUTATE=partner_motion_restart (twin): this
    // copy's own facing and a restart, as before.
    const Partner::BodyKept &m = kept.body_kept;
    const bool               go_on = m.set && m.no >= 0 && !Mutated("partner_motion_restart");
    const float              yaw = go_on ? m.yaw : facing[1];
    CCharacter              *body = now.chara;

    body->frame->SetPosition(now.pos);
    body->frame->SetRotation(0.0f, yaw, 0.0f);
    body->SetPosition(now.pos);
    body->SetRotation(0.0f, yaw, 0.0f);

    if (go_on) {
        MOTION_STATE &state = body->motion_type.state;

        body->motion_no = m.no;
        body->motion_flags = m.flags;
        body->motion_speed = m.speed;
        state.time = m.time;
        state.blend = m.blend;
        state.blend_step = m.blend_step;
        state.frame = m.frame;
        state.next_frame = m.next_frame;
        state.motion_no = m.asked;
        state.playing_no = m.playing;
        state.blending = m.blending;
        std::printf("coop: partner motion %d goes on at time %.3f yaw %.3f (the state set's)\n", m.no, m.time, yaw);
    } else if (kept.motion >= 0) {
        PlayMotion(kept.motion, 0);
        std::printf("coop: partner motion %d starts again at time %.3f yaw %.3f\n", kept.motion, body->motion_type.state.time, yaw);
    }

    // coop-p2eyehand: her view's hand and the slingshot it holds go on from the sender's (the state set's hand_kept, taken by
    // PartnerMotionTake): loaded again here they start as no step has stepped them, held_out off and hand_motion -1, so a join or a
    // resync in her view restarted the hand's clock on this copy alone and her shot (EyeShotStart, EyeHandClock) went from another
    // place at another tick. DC_COOP_MUTATE=p2_hand_unsent (twin, in PartnerMotionTake): nothing taken, as before.
    const Partner::HandKept &h = kept.hand_kept;

    if (h.set && now.hand_loaded && now.hand != nullptr) {
        const bool held = h.held_out && PartnerWeaponHold(true);

        HandMotionPut(*now.hand, h.hand);
        if (held) {
            HandMotionPut(*now.weapon, h.weapon);
        }
        now.hand_motion = h.motion;
        std::fprintf(stderr, "coop: P%d hand goes on from the state set's: motion %d time %.3f, weapon %s at link tick %lld\n", CurSlot() + 1, h.motion,
                     h.hand.time, held ? "held out" : "in her body's hand", (long long) NetplayLinkTick());
    }
    std::fflush(stdout);
}

// coop-p1follows: as the state set is taken on a floor, the partner body's motion clock and facing into the set
// (PartnerSnapshotApplied).
static void BodyMotionTake();

void PartnerMotionTake() {
    const int pair = PartnerMotionSlot(); // (R3 S10: the pair partner's, PartnerSnapshotApplied)

    // coop-backonfloor: every body in play, each in its own scope (the pair partner's as before); a slot not in play takes nothing, so no
    // old take of its goes with the set.
    for (const coop::PlayerNum each : coop::Players()) {
        const int slot = each.slot();

        if (slot != pair && BodyKeptPairOnly()) {
            continue;
        }
        BodyScope scope(slot);
        LintSite  site("snapshot"); // (R3 S11: the reader's name on the runtime lint's lines)

        if (slot != pair && !PlaysAsBody(each)) {
            g_bodies[slot].body_kept = Partner::BodyKept{};
            g_bodies[slot].hand_kept = Partner::HandKept{};
            continue;
        }
        BodyMotionTake();
    }
}

static void BodyMotionTake() {
    // (R3 S11, lane D: nothing of the game's player's own slot, its body the globals: PartnerSnapshotApplied loads none for it; the set's
    // record of it says nothing taken, by its slot. Twin snapshot_resident_load: taken from the slot's stale body, as before.)
    if (ScopeIsResident() && !Mutated("snapshot_resident_load")) {
        g_bodies[CurSlot()].body_kept = Partner::BodyKept{};
        g_bodies[CurSlot()].hand_kept = Partner::HandKept{};
        return;
    }
    Partner::BodyKept &m = CurBody().body_kept;

    m = Partner::BodyKept{};
    // coop-mainred3p (12-03, three players, OUT OF SYNC at the merge's first checksum): player 1 who leaves his group linked keeps the others'
    // records of the floor he left (a split that takes the link down starts them fresh), each saying its member is loaded, though the next
    // floor's start emptied its block. With such a set the taking copy loaded the body at the apply, this one at its first step after the merge,
    // and the two records parted. Nothing is loaded here: the record says so, and every copy loads the body on the merge's first step.
    // DC_COOP_MUTATE=body_emptied_loaded (twin): the record as it was.
    if (CurBody().loaded_chara >= 0 && BlockEmpty() && !Mutated("body_emptied_loaded")) {
        std::fprintf(stderr, "coop: player %d's body is not loaded here (its floor left): the state set says so\n", CurSlot() + 1);
        CurBody().loaded_chara = -1;
        CurBody().load_floor = -100; // (its place is the left floor's)
    }
    if (CurBody().chara == nullptr || CurBody().loaded_chara < 0) {
        return;
    }

    const CCharacter   &body = *CurBody().chara;
    const MOTION_STATE &state = body.motion_type.state;
    sceVu0FVECTOR       rotation = {0.0f, 0.0f, 0.0f, 0.0f};

    body.frame->GetRotation(rotation);
    m.set = true;
    m.yaw = rotation[1];
    m.no = body.motion_no;
    m.flags = body.motion_flags;
    m.speed = body.motion_speed;
    m.time = state.time;
    m.blend = state.blend;
    m.blend_step = state.blend_step;
    m.frame = state.frame;
    m.next_frame = state.next_frame;
    m.asked = state.motion_no;
    m.playing = state.playing_no;
    m.blending = state.blending;
    std::printf("coop: partner motion %d taken at time %.3f yaw %.3f\n", m.no, m.time, m.yaw);

    // coop-p2eyehand: her view's hand (and the slingshot it holds) with it, in or out of her view (a blend into the view's next
    // motion starts from the hand's last pose). DC_COOP_MUTATE=p2_hand_unsent (twin): not taken, the taker's hand starts again.
    Partner::HandKept &h = CurBody().hand_kept;

    h = Partner::HandKept{};
    if (CurBody().hand_loaded && CurBody().hand != nullptr && !Mutated("p2_hand_unsent")) {
        h.set = true;
        h.motion = CurBody().hand_motion;
        h.held_out = CurBody().held_out;
        HandMotionTake(*CurBody().hand, h.hand);
        if (CurBody().held_out && CurBody().weapon != nullptr) {
            HandMotionTake(*CurBody().weapon, h.weapon);
        }
        std::fprintf(stderr, "coop: P%d hand taken with the state set: motion %d time %.3f, weapon %s\n", CurSlot() + 1, h.motion, h.hand.time,
                     h.held_out ? "held out" : "in her body's hand");
    }
    std::fflush(stdout);
}

// coop-joinvisuals: her member drawn in the hidden player's place through her floor's entrance (CoopWorldsEntryStandIn), on
// player 2's copy apart: a model of its own (its own arena and texture block, nothing of the partner's or the state's),
// standing where the game draws its player (a scene's node carries him in the cave) and playing what he plays when her
// model has that motion, else standing. Loaded once a floor; its textures out once the entrance is over.
namespace {

constexpr int kStandInBlock = 0x3C; // (no other user on a floor: the partner's are 0x34 and 0x35, the town's villagers 0x36 on)

struct StandIn {
    CCharacter    *body = nullptr;
    CCharacter    *weapon = nullptr; // coop-standinweapon: its member's weapon in its "weapon" frame, in the stand-in's block
    bool           weapon_loaded = false;
    int            drawn = 0;        // coop-standinweapon: frames the body was drawn since it was loaded,
    int            weapon_drawn = 0; // and its weapon with it (the put-away's line)
    float          grip_off = 0.0f;  // coop-standingrip: the worst drawn frame's weapon grip (its root) from the hand's weapon point,
    float          grip_turn = 0.0f; // its turn off the point's (largest axis difference), and the point from the hand bone it hangs on
    float          hand_off = 0.0f;
    const char    *hand_bone = nullptr; // (its frame's name: the body's, kept while the stand-in is)
    CTexAnimeData *tex_anime = nullptr;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    int            chara = -1;
    int            floor = -1000;
} g_stand_in;
COOP_LOCAL(g_stand_in, "this copy's loaded stand-in model (heap), made again for its member and floor");

bool StandInReady(int chara) {
    const int floor = selectMapNo * 256 + UserStatus->cur_floor;
    bool      block_there = false;

    for (const CTexture &texture : TexManager.textures) {
        block_there = block_there || (texture.name[0] != 0 && texture.block == kStandInBlock);
    }
    if (g_stand_in.chara == chara && g_stand_in.floor == floor && block_there) {
        return true;
    }
    if (g_stand_in.body == nullptr) {
        g_stand_in.body = new CCharacter();
        g_stand_in.tex_anime = new CTexAnimeData[64];
        g_stand_in.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        g_stand_in.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }
    g_stand_in.chara = -1;

    int size = 0;

    if (LoadFile(const_cast<char *>(charaNameTbl[chara]), g_stand_in.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        return false;
    }
    TexManager.DeleteTextureBlock(kStandInBlock);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    g_stand_in.arena.base = g_stand_in.model;
    g_stand_in.arena.buffer = g_stand_in.model;
    g_stand_in.arena.used = 0;
    g_stand_in.arena.limit = kModelQuads;

    CCharacter *body = g_stand_in.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        g_stand_in.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(g_stand_in.tex_anime, 64);
    body->LoadPackData2(g_stand_in.pack, (char *) "base.cfg", &g_stand_in.arena, kStandInBlock, &g_stand_in.arena, 0);
    coop::FacesPrepare(); // coop-faces
    if (body->frame == nullptr) {
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    body->FootSoundEnable(0);
    body->EventEnable(0);
    // coop-standinweapon (Jep's v0.3 playtest 11-30, report 6: "ungaga isnt holding his weapon during the level start animation in divine
    // beast cave"): the stand-in was its member's body alone, so every member other than Toan walked a floor's entrance empty-handed,
    // where retail's player walks in with his weapon (the game's own weapon goes with the hidden Toan). Its member's equipped weapon in
    // its hand now, as the partner's (LoadWeaponInto), in the stand-in's own block beside its body, as the lobby's models hold theirs.
    // DC_COOP_MUTATE=standin_unarmed (twin): no weapon, as before.
    g_stand_in.weapon_loaded = false;
    g_stand_in.drawn = 0;
    g_stand_in.weapon_drawn = 0;
    g_stand_in.grip_off = g_stand_in.grip_turn = g_stand_in.hand_off = 0.0f;
    g_stand_in.hand_bone = nullptr;
    if (!Mutated("standin_unarmed")) {
        LoadWeaponInto(chara, body, g_stand_in.pack, g_stand_in.arena, g_stand_in.weapon, g_stand_in.arena.used, kStandInBlock,
                       g_stand_in.weapon_loaded, "the stand-in's", true);
        // (DC_COOP_MUTATE=standin_weapon_root, coop-standingrip's twin: the weapon held from the body's root, not the hand's weapon point:
        // drawn, but off the hand)
        if (g_stand_in.weapon_loaded && Mutated("standin_weapon_root")) {
            g_stand_in.weapon->frame->SetReference(body->frame);
        }
    }
    g_stand_in.chara = chara;
    g_stand_in.floor = floor;
    std::printf("coop: her member %d (%s) loaded to stand in for the hidden player through the floor's entrance\n", chara, charaNameTbl[chara]);
    return true;
}

// coop-entryshadow test measure: the stand-in's body and shadow as posed this frame, each frame's world origin in its tree
// (CFrame::GetLWMatrix), the widest flat reach from the body's place (a bind T-pose's hands reach out, a walk's stay in),
// and the mean gap between the frames of one name in both trees. The shadow model's frames are its own, so a frame only
// in one tree counts in its reach, not in the gap.
EntryStandInPoseInfo g_stand_in_pose;
COOP_LOCAL(g_stand_in_pose, "a test's measure (this copy's)");

struct PoseNode {
    std::string name;
    float       x, y, z;
};

void PoseFrames(CFrame *frame, std::vector<PoseNode> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        out.push_back({frame->name, world[3][0], world[3][1], world[3][2]});
        PoseFrames(frame->child, out);
    }
}

// Posed where the game draws its player, this frame's motion.
CCharacter *StandInPosed() {
    int   chara = CoopWorldsEntryStandIn();
    float swap_place[4];
    float swap_yaw = 0.0f;
    int   swap_motion = 0;
    int   swap_flags = 0;
    // coop-entrance2 option C: the game's player drawn as his member on his lagged way while she plays the walk-in (EntranceSwapStandIn)
    const bool swap = chara < 0 && EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags);

    // (loaded and put away on the tick, EntryStandInTick: a texture table cleaned up inside a draw left that frame black)
    if (chara < 0 || chara != g_stand_in.chara || UserStatus == nullptr || g_stand_in.floor != selectMapNo * 256 + UserStatus->cur_floor) {
        return nullptr;
    }
    if (swap && EntranceSwapStandInWaiting()) { // (coop-entrance2: waiting its delay at his way's start: not drawn yet)
        return nullptr;
    }

    CCharacter   *body = g_stand_in.body;
    sceVu0FVECTOR place;
    float         axis_x[2];
    float         axis_z[2];

    PlayerDrawnPlace(place, axis_x, axis_z);

    const float yaw = swap ? swap_yaw : atan2f(axis_z[0], axis_z[1]);

    if (swap) {
        sceVu0CopyVector(place, swap_place);
    }

    body->frame->SetPosition(place);
    body->frame->SetRotation(0.0f, yaw, 0.0f);
    body->SetPosition(place);
    body->SetRotation(0.0f, yaw, 0.0f);

    const int          player_motion = swap ? swap_motion : CharaMain.motion_no;
    const int          player_flags = swap ? swap_flags : CharaMain.motion_flags;
    const MOTION_INFO &info = body->motion_type.motion_info[std::max(player_motion, 0)];
    const int          motion = player_motion >= 0 && info.end > info.start && info.start >= 0 ? player_motion : 0;

    if (body->motion_no != motion || (swap && body->motion_flags != (motion == player_motion ? player_flags : 0))) {
        body->motion_no = motion;
        body->motion_flags = motion == player_motion ? player_flags : 0;
        body->motion_speed = -1.0f;
    }
    body->Step();
    // coop-entrance9 (Jep 11-12, clip e57: "right as the opening turns from the cinematic into Toan actually running, Toan loses his
    // outer layer of clothes"): his poncho is a cloth (CCloth), which hangs from the body only as ClothStep steps it, as the partner's
    // and the player's are each tick; the stand-in's never was, so it stayed where it was made while the stand-in walked on (the
    // orange piece left at the niche's end, frame 412 of e58) and he walked on without it.
    // (a cloth far from the body, its first draw or a jump: put on it at rest first, as the game's Clear does, not swung across)
    for (int i = 0; body->cloth != nullptr && i < 8 && body->cloth[i] != nullptr; i++) {
        const float *corner = body->cloth[i]->point[0][0];

        if (std::hypot(corner[0] - place[0], corner[2] - place[2]) > 25.0f) {
            body->cloth[i]->Clear();
        }
    }
    body->ClothStep(0);
    // coop-entryshadow (Jep's 2026-10-27 run: "her shadow is T-posing" in her entrance): the shadow is a model of its own
    // with its own motions, set to the body's motion and frame by ShadowStep, as the partner's and the town body's are
    // each tick. Never stepped, it stood in its bind pose.
    body->ShadowStep();
    if (g_stand_in.weapon_loaded) {
        g_stand_in.weapon->Step(); // coop-standinweapon: follows the hand the body's Step posed
    }
    return body;
}

// coop-standinweapon: the stand-in's weapon, drawn after its body (StandInPosed stepped it), null when it holds none.
CCharacter *StandInWeapon() {
    return g_stand_in.weapon_loaded && g_stand_in.body != nullptr ? g_stand_in.weapon : nullptr;
}

void StandInDrawCount(bool with_weapon) {
    g_stand_in.drawn++;
    g_stand_in.weapon_drawn += with_weapon ? 1 : 0;
}

// coop-standingrip (Jep 11-30: a weapon drawn but floating off the hand would be the next playtest report): on each drawn frame, the
// drawn weapon's grip (its root frame, which the game's weapon models hold at the hand) against the body's "weapon" point, where the
// game's own players hold theirs, in place and turn, and that point against the hand bone it hangs from. The worst of each goes in the
// put-away line.
void StandInGripMeasure() {
    CCharacter *weapon = g_stand_in.weapon;
    CFrame     *point = g_stand_in.body != nullptr && g_stand_in.body->frame != nullptr ? g_stand_in.body->frame->SearchFrame((char *) "weapon") : nullptr;

    if (weapon == nullptr || weapon->frame == nullptr || point == nullptr) {
        g_stand_in.grip_off = 1e9f; // (nothing to hold it: as far off as can be)
        return;
    }
    const auto distance = [](const sceVu0FMATRIX a, const sceVu0FMATRIX b) {
        return std::sqrt((a[3][0] - b[3][0]) * (a[3][0] - b[3][0]) + (a[3][1] - b[3][1]) * (a[3][1] - b[3][1]) + (a[3][2] - b[3][2]) * (a[3][2] - b[3][2]));
    };
    // (its turn: retail's EquipWeaponFrame holds the weapon at the point with no turn of its own, so its root is the point's turn times
    // the root's own (frame.cpp's MulFrameMatrix: each row of the root's local carried by the point's world), on this frame's hand)
    sceVu0FMATRIX held;
    float         turn = 0.0f;

    for (int r = 0; r < 4; r++) {
        sceVu0ApplyMatrix(held[r], point->world, weapon->frame->local[r]);
    }
    for (int r = 0; r < 3; r++) {
        const float length = std::sqrt(held[r][0] * held[r][0] + held[r][1] * held[r][1] + held[r][2] * held[r][2]);

        for (int c = 0; c < 3 && length > 0.0f; c++) {
            turn = std::max(turn, std::fabs(weapon->frame->world[r][c] - held[r][c]) / length);
        }
    }
    g_stand_in.grip_off = std::max({g_stand_in.grip_off, distance(weapon->frame->world, point->world), distance(weapon->frame->world, held)});
    g_stand_in.grip_turn = std::max(g_stand_in.grip_turn, turn);
    if (point->parent != nullptr) {
        g_stand_in.hand_off = std::max(g_stand_in.hand_off, distance(point->world, point->parent->world));
        g_stand_in.hand_bone = point->parent->name;
    }
}

} // namespace

// coop-entrance9: how many of the drawn lead's cloths (Toan's poncho) hang on him: the stand-in's while it is drawn in his place,
// else the game's player's; a cloth hangs on him when its first vertex is within 25 of where the body is drawn (x-entrance-forest).
int DrawnLeadClothsOn(int *all) {
    int         chara = -1;
    float       swap_place[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float       swap_yaw = 0.0f;
    int         swap_motion = 0;
    int         swap_flags = 0;
    const bool  swap = EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags) && g_stand_in.body != nullptr &&
                      g_stand_in.chara == chara;
    CCharacter *body = swap ? g_stand_in.body : &CharaMain;
    float       at[4];

    if (swap) {
        sceVu0CopyVector(at, swap_place);
    } else {
        PlayerDrawnAt(at);
    }
    int on = 0;
    int n = 0;

    for (int i = 0; body->cloth != nullptr && i < 8 && body->cloth[i] != nullptr; i++) {
        const float *corner = body->cloth[i]->point[0][0];

        n++;
        on += std::hypot(corner[0] - at[0], corner[2] - at[2]) < 25.0f ? 1 : 0;
    }
    *all = n;
    return on;
}

bool EntryStandInPose(EntryStandInPoseInfo *out) {
    if (g_stand_in_pose.frame < 0) {
        return false;
    }
    *out = g_stand_in_pose;
    return true;
}

void EntryStandInTick() {
    int   chara = CoopWorldsEntryStandIn();

    if (chara < 0) {
        chara = CoopWorldsStandInAhead(); // (v0.3 playtest 2 7b: loaded before the floor's first draw stands it in)
    }
    float swap_place[4];
    float swap_yaw = 0.0f;
    int   swap_motion = 0;
    int   swap_flags = 0;

    if (chara < 0) {
        EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags); // (coop-entrance2 option C)
    }

    if (chara >= 0 && UserStatus != nullptr && CoopWorldsHereFloor() != -1000) { // (on a floor)
        StandInReady(chara);
    } else if (g_stand_in.chara >= 0) {
        // (coop-standinweapon: what it drew, the test's numbers)
        std::printf("coop: the stand-in (member %d) put away: its body drawn %d frames, its weapon in its hand on %d\n",
                    g_stand_in.chara, g_stand_in.drawn, g_stand_in.weapon_drawn);
        // (coop-standingrip: the worst drawn frame, the test's numbers)
        std::printf("coop: the stand-in (member %d) grip: weapon root at most %.4f from the hand's weapon point, turned at most %.4f off the hand's turn; "
                    "the point at most %.3f from its bone %s\n",
                    g_stand_in.chara, g_stand_in.grip_off, g_stand_in.grip_turn, g_stand_in.hand_off, g_stand_in.hand_bone != nullptr ? g_stand_in.hand_bone : "(none)");
        g_stand_in.chara = -1;
        TexManager.DeleteTextureBlock(kStandInBlock);
        TexManager.CleanUpTextureList();
    }
    GapStandInTick(); // coop-v03pt2-g16
}

// coop-v03pt2-g16 (#16, Jep 12-01; G11-estimate16.md B2): the Xiao stand-in of a stand-in jump at Xiao's gap (coop_interact.cpp
// SpotStandInPose): Xiao's own body (base.cfg) with her weapon and the gap's jump motions (the run's _LOAD_CHARA pack, c04bjump), a model
// of each copy's own (heap, its own texture block 165), loaded on the tick while any player's stand-in jump runs on this floor and put
// away after. Nothing of it is game state: its pose is read each draw from the shared run alone (the run's tick), so every copy draws the
// same jump, a copy joined mid-jump too (it loads the model on its first tick). Never Toan: it is always Xiao. One model serves every
// jumper on the floor (posed and drawn for each in turn).
namespace {

constexpr int         kGapStandInBlock = 165; // (texture.hpp's kTextureBlockCount note)
constexpr std::size_t kGapJumpBytes = 384u * 1024;
constexpr int         kGapJumpQuads = 0x10000;

struct GapStandIn {
    CCharacter    *body = nullptr;
    CCharacter    *weapon = nullptr;
    bool           weapon_loaded = false;
    CTexAnimeData *tex_anime = nullptr;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    u_char        *jump_pack = nullptr;
    u_char        *jump_model = nullptr;
    CDataAlloc2<1> jump_arena;
    bool           loaded = false;     // (Xiao's body, weapon and textures in its block)
    char           jump[96] = {};      // (the jump pack and cfg its motions came from, "" none yet)
    int            floor = -1000;
    int            drawn = 0;
    int            said_tick[kMaxPlayers + 1] = {};
} g_gap_stand_in;
COOP_LOCAL(g_gap_stand_in, "this copy's Xiao stand-in for a stand-in gap jump (heap model, drawn from the shared run)");

bool GapStandInLoad() {
    GapStandIn &g = g_gap_stand_in;

    if (g.body == nullptr) {
        g.body = new CCharacter();
        g.tex_anime = new CTexAnimeData[64];
        g.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        g.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
        g.jump_pack = new (std::align_val_t{64}) u_char[kGapJumpBytes];
        g.jump_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kGapJumpQuads) * 16];
    }
    g.loaded = false;
    g.jump[0] = '\0';

    int size = 0;

    if (LoadFile(const_cast<char *>(charaNameTbl[1]), g.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop-gapstandin: cannot load %s\n", charaNameTbl[1]);
        return false;
    }
    TexManager.DeleteTextureBlock(kGapStandInBlock);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    g.arena.base = g.model;
    g.arena.buffer = g.model;
    g.arena.used = 0;
    g.arena.limit = kModelQuads;

    CCharacter *body = g.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        g.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(g.tex_anime, 64);
    body->LoadPackData2(g.pack, (char *) "base.cfg", &g.arena, kGapStandInBlock, &g.arena, 0);
    coop::FacesPrepare(); // coop-faces
    if (body->frame == nullptr) {
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    body->FootSoundEnable(0);
    body->EventEnable(0);
    LoadWeaponInto(1, body, g.pack, g.arena, g.weapon, g.arena.used, kGapStandInBlock, g.weapon_loaded, "the gap stand-in's", true);
    g.loaded = true;

    int pictures = 0;

    for (const CTexture &texture : TexManager.textures) {
        pictures += texture.name[0] != 0 && texture.block == kGapStandInBlock ? 1 : 0;
    }
    std::fprintf(stderr, "coop-gapstandin: Xiao's stand-in loaded for a gap jump (block %d: %d pictures, weapon %s)\n", kGapStandInBlock, pictures,
                 g.weapon_loaded ? "in hand" : "none");
    return true;
}
