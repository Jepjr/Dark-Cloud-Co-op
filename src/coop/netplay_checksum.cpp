// netplay_checksum.cpp: the lockstep's checksum, its parts and their compare.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/coop_items.hpp" // pt0305: ItemsSay
#include "coop/netplay_internal.hpp"

#include <optional>
#include "coop/coop_state.hpp"
#include "coop/coop_player.hpp" // R3 S10: PlaysAsBody

namespace {

// FNV-1a over the state the two copies must agree on: the player's and the partner's positions, the
// party's life, the task, the event mode, the random generator, and each monster's state, life and
// position.
struct Hash {
    std::uint32_t value = 2166136261u;

    void Add(const void *data, std::size_t size) {
        const auto *bytes = static_cast<const unsigned char *>(data);

        for (std::size_t i = 0; i < size; i++) {
            value = (value ^ bytes[i]) * 16777619u;
        }
    }

    template <typename T>
    void Add(const T &item) {
        Add(&item, sizeof item);
    }
};

// A body's frame, its place and turn (cand1112d: the step reads it), as one sum; said into `out` (6 floats) when given. (R3 S10: one
// rule for every slot's body, the pair partner's report and the per-slot loop.)
std::uint32_t FrameSum(CFrame *frame, float *out) {
    float turn[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float said[6];
    Hash  framed;

    frame->GetRotation(turn);
    said[0] = frame->position[0];
    said[1] = frame->position[1];
    said[2] = frame->position[2];
    said[3] = turn[0];
    said[4] = turn[1];
    said[5] = turn[2];
    framed.Add(said);
    if (out != nullptr) {
        std::memcpy(out, said, sizeof said);
    }
    return framed.value;
}
} // namespace
namespace netplay_internal {

Parts g_parts;
COOP_LOCAL(g_parts, "this copy's checksum parts (the desync line's)");
Parts g_parts_at[8];
COOP_LOCAL(g_parts_at, "this copy's checksum parts (the desync line's)");
std::int64_t g_parts_tick[8] = {-1, -1, -1, -1, -1, -1, -1, -1}; // coop-sixdesync: the tick of each g_parts_at (kept past its compare)
COOP_LOCAL(g_parts_tick, "this copy's checksum parts (the desync line's)");
// coop-desyncreg (fishdesync, 12-05): the registry's summed entries' bytes as this check held them (SumRaw's held), and each ring
// slot's (HoldRegAt), so a desync's reg file has every entry's bytes, not its sum alone. DC_NETPLAY_MUTATE=no_reg_dump (twin): none
// held, no reg file, as before.
std::vector<unsigned char> g_reg_bytes;
COOP_LOCAL(g_reg_bytes, "this copy's checksum parts (the desync line's)");
std::int64_t g_reg_tick = -1; // (the link tick g_reg_bytes is of)
COOP_LOCAL(g_reg_tick, "this copy's checksum parts (the desync line's)");
std::vector<unsigned char> g_reg_at[8];
COOP_LOCAL(g_reg_at, "this copy's checksum parts (the desync line's)");
struct RegCost {
    long long checks = 0;
    double    total_us = 0, max_us = 0;
    double    steady_us = 0, steady_max_us = 0; // (past the ring's first fill: its buffers' capacity kept, no allocation)
} g_reg_cost; // (the registry's sum with its hold, a check's time: said at a desync, a copy's 50th check and netplay's exit)
COOP_LOCAL(g_reg_cost, "this copy's checksum parts (the desync line's)");

// The ring's slot takes this check's held bytes (swapped: no copy, no allocation); none when they are not this tick's.
void HoldRegAt(int slot, std::int64_t tick) {
    if (g_reg_tick == tick) {
        g_reg_at[slot].swap(g_reg_bytes);
    } else {
        g_reg_at[slot].clear();
    }
    g_reg_bytes.clear();
    g_reg_tick = -1;
}

void SayRegCost(const char *when) {
    std::size_t ring = 0, check = 0;

    if (g_reg_cost.checks == 0) {
        return;
    }
    for (const auto &one : g_reg_at) {
        ring += one.capacity();
        check = std::max(check, one.size());
    }
    const long long steady = g_reg_cost.checks - 8;

    std::fprintf(stderr, "netplay: registry bytes held (%s): %zu bytes a check, the ring's %zu KB; the registry's sum%s %.1f us a check (max %.1f), "
                         "past the ring's first fill %.1f us (max %.1f), over %lld checks\n",
                 when, check, ring / 1024, NetplayMutated("no_reg_dump") ? " alone (no_reg_dump)" : " with its hold",
                 g_reg_cost.total_us / (double) g_reg_cost.checks, g_reg_cost.max_us, steady > 0 ? g_reg_cost.steady_us / (double) steady : 0.0,
                 g_reg_cost.steady_max_us, g_reg_cost.checks);
}

} // namespace netplay_internal
namespace {

bool InTown() {
    return mode == GAME_MODE_EDIT;
}

// R2 (Jep 11-26): the checksum's co-op module parts, the registry's blocks with a sum (coop_state.hpp), folded at their slot in
// their order, each kept in its Parts field for the desync's report. (The fish pools' part is registered with its carried part.)
COOP_STATE("bag", .order = 75, .slot = coop::state::kSlotBag, .sum_when = coop::OwnBags, .sum = coop::InventoryHash, .part = &g_parts.p2_bag); // coop-inventory: player 2's bag and gilda
COOP_STATE("menus", .order = 220, .slot = coop::state::kSlotMenus, .sum_when = coop::MenusOn, .sum = coop::MenuHash, .part = &g_parts.menus);
// coop-town: the town's mode and each player's own pause, Georama and menus (CoopTownModeSum). The town's player stands still
// through them, so a copy that alone paused or built (a press one copy lost) kept the rest in sync.
COOP_STATE("town modes", .order = 230, .slot = coop::state::kSlotTown, .sum_when = InTown, .sum = CoopTownModeSum, .part = &g_parts.town_modes);
COOP_STATE("pond", .order = 240, .slot = coop::state::kSlotTown, .sum_when = InTown, .sum = CoopPondHash, .part = &g_parts.pond); // coop-pondfish
// coop-localmenu: every player's in-menu bits (the step reads them for standing still, the pause, the stand-aside).
COOP_STATE("menu bits", .order = 250, .slot = coop::state::kSlotEvery, .sum = coop::ActorMenuBits, .part = &g_parts.in_menu);
// coop-opt7: every player's own presentation (the step reads it: the opener stands still, out of harm, counts as paused).
COOP_STATE("present", .order = 260, .slot = coop::state::kSlotEvery, .sum = coop::PresentHash, .part = &g_parts.present);
// coop-six wave 2b (tests): the test seats' agreed pads, read only with seats (two players' sums as before).
COOP_STATE("seats", .order = 270, .slot = coop::state::kSlotEvery,
           .sum_when = [] { return (SeatsOn() || StarCopiesAt(g_link.tick)) && !g_sum_without_seats; }, .sum = SeatsHash, .part = &g_parts.seats);

} // namespace
namespace {
void DumpDesyncFiles(std::int64_t frame, const std::vector<unsigned char> &status, const std::string &floor, const std::vector<unsigned char> &save,
                     const std::vector<unsigned char> &reg_held, const std::uint32_t *parts, std::size_t parts_count);
} // namespace (defined in the desync writer's, below)
void CoopEventSlotsTestSay(long long tick, const char *how, int player); // coop_eventslots.cpp (tests)
namespace netplay_internal {

// coop-p2body: every part of stage 2 (the partner) on this copy, field by field, so two copies' lines show which one parts.
void ReplayStageTwoSay(std::int64_t tick, const char *how) {
    std::fprintf(stderr, "catchup: replay sum at tick %lld (%s, player %d), stage 2 here: out %g (%a %a %a) partner (%a %a %a) member %d down %d choice %d down left %08x "
                         "revive %d held out %d hand %d %a town modes %08x pond %08x menus %08x present %08x seats %08x\n",
                 (long long) tick, how, g_link.player.n(), g_parts.partner_out[0], g_parts.partner_out[1], g_parts.partner_out[2], g_parts.partner_out[3], g_parts.partner[0],
                 g_parts.partner[1], g_parts.partner[2], g_parts.partner_chara, g_parts.partner_down, g_parts.partner_choice, (unsigned) g_parts.partner_left,
                 g_parts.partner_revive, g_parts.held_out, g_parts.hand_motion, g_parts.hand_time, g_parts.town_modes, g_parts.pond, g_parts.in_menu,
                 g_parts.present, g_parts.seats);
    // coop-replayself (tests): each slot's own sum and every registry block's, so a replay's line and the host's lockstep line at one tick
    // name the block stage 2 parts on
    std::fprintf(stderr, "catchup: replay sum at tick %lld (%s, player %d), slot sums %08x %08x %08x %08x %08x %08x indoors %g (%a %a %a) town (%a %a %a)\n",
                 (long long) tick, how, g_link.player.n(), g_parts.slot_sums[0], g_parts.slot_sums[1], g_parts.slot_sums[2], g_parts.slot_sums[3],
                 g_parts.slot_sums[4], g_parts.slot_sums[5], g_parts.indoor[0], g_parts.indoor[1], g_parts.indoor[2], g_parts.indoor[3], g_parts.town[0],
                 g_parts.town[1], g_parts.town[2]);
    char what[96];

    std::snprintf(what, sizeof what, "catchup: replay sum (%s, player %d) registry sums", how, g_link.player.n());
    coop::state::SayRawParts(what, (long long) tick, g_parts.raw, g_parts.raw_count);
    CoopEventSlotsTestSay((long long) tick, how, g_link.player.n());
}


// The joiner's replay, at its checksum of tick: the host's of the same tick, if the recording has it: alike, or the first stage that differs.
void ReplaySumCompare(std::int64_t tick, std::uint32_t sum) {
    TestPartnerTick(tick, "replay");
    if (!RootCatch().so.replay || g_host_sums.empty()) {
        return;
    }
    for (std::size_t i = 0; i < g_host_sums.size(); i++) {
        const HostSum &host = g_host_sums[i];

        if (host.tick != tick) {
            continue;
        }
        const char *stage = host.stages[0] != g_parts.stages[0] ? "1 (the settings, Toan, the world's own)"
                            : host.stages[1] != g_parts.stages[1] ? "2 (the pair partner, each slot's own record and body)"
                            : host.stages[2] != g_parts.stages[2] ? "3 (pad 2's fighting, the members, shots, the SaveData)"
                            : host.sum != sum                     ? "4 (after the SaveData: the floor, the town, the seats, the menus)"
                                                                  : nullptr;
        const bool command = g_host_sum_command_at == tick;

        // (said at the checksum ticks, and the first tick it parts at: a window's every tick is compared)
        const bool say = tick % kChecksumTicks == 0 || (stage != nullptr && !g_host_sum_parted) || !g_host_sum_said;

        g_host_sum_said = true;

        if (!say) {
            g_host_sum_parted = g_host_sum_parted || stage != nullptr;
        } else if (stage == nullptr) {
            std::fprintf(stderr, "catchup: replay sum at tick %lld alike with the host's (%08x)\n", (long long) tick, sum);
            if (static const bool parts_ticks = TestEnv("DC_NETPLAY_TEST_PARTS_TICKS") != nullptr; parts_ticks) {
                ReplayStageTwoSay(tick, "alike"); // coop-p2body (tests: the alike copy's, beside a parted one's)
            }
        } else {
            std::fprintf(stderr, "catchup: replay sum at tick %lld PARTS from the host's: %08x, the host's %08x; first differing stage %s; stages here %08x %08x %08x, "
                                 "the host's %08x %08x %08x%s%s\n",
                         (long long) tick, sum, host.sum, stage, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], host.stages[0], host.stages[1],
                         host.stages[2], command ? " (a recorded command on this tick: the host's sum is before it)" : "",
                         g_host_sum_parted ? "" : " [the first]");
            if (host.has_stage1 && host.stages[0] != g_parts.stages[0]) { // (coop-replayseats: inside stage 1)
                std::string differ;

                for (int c = 0; c < CarriedCount() && c < 18; c++) {
                    if (host.carried[c] != g_parts.carried[c]) {
                        differ += std::string(differ.empty() ? "" : ", ") + CarriedName(c);
                    }
                }
                const std::uint32_t modes = ((std::uint32_t) g_parts.task & 0xFF) | (std::uint32_t) (viewMode__2 & 0xFF) << 8 | (std::uint32_t) (BtEventMode & 0xFF) << 16;

                std::fprintf(stderr, "catchup: replay sum at tick %lld, stage 1's parts: rand %08x (the host's %08x), task/view/event %06x (%06x); carried parts that differ: %s\n",
                             (long long) tick, g_parts.rand, host.rand, modes, host.modes, differ.empty() ? "none" : differ.c_str());
            }
            if (host.stages[0] == g_parts.stages[0] && host.stages[1] != g_parts.stages[1]) {
                ReplayStageTwoSay(tick, "parts"); // coop-p2body
            }
            if (host.has_parts) { // (inside stage 2: the seats' part, the town's modes, the menus' bits, the presentation)
                std::fprintf(stderr, "catchup: replay sum at tick %lld, stage 2's parts: seats %08x (the host's %08x), town modes %08x (%08x), menus %08x (%08x), "
                                     "presentation %08x (%08x)\n",
                             (long long) tick, g_parts.seats, host.parts[0], g_parts.town_modes, host.parts[1], g_parts.in_menu, host.parts[2], g_parts.present,
                             host.parts[3]);
            }
            // coop-replayreg (itemsbyid's DCO-733: a replaying copy wrote no registry file at the tick it parts, so diffreg had one side): its desync files
            // of the first tick that parts, as a lockstep desync's. DC_NETPLAY_MUTATE=no_replay_reg (twin): none, as before.
            if (!g_host_sum_parted && g_reg_tick == tick && !NetplayMutated("no_replay_reg")) {
                DumpDesyncFiles(tick, g_status, g_floor_text, g_save_bytes, g_reg_bytes, g_parts.raw, g_parts.raw_count);
            }
            g_host_sum_parted = true;
        }
        if (g_reg_tick == tick) {
            g_reg_bytes.clear(); // (this replay tick's, held for the compare alone: no ring slot takes it)
            g_reg_tick = -1;
        }
        g_host_sums.erase(g_host_sums.begin() + (std::ptrdiff_t) i);
        return;
    }
}

// The joiner's replay: the host's sum of this tick is in the recording (a tick between the checksum ticks too).
bool HostSumAt(std::int64_t tick) {
    for (const HostSum &host : g_host_sums) {
        if (host.tick == tick) {
            return true;
        }
    }
    return false;
}

// The SaveData's hash but for its config, play time and menu cursor (Checksum, and the save and load test hooks' logs).
std::uint32_t SaveSum(const unsigned char *bytes) {
    COOP_LOCAL_FN(cache) static std::vector<unsigned char> save;
    Hash                              sum;
    const unsigned char              *from = bytes != nullptr ? bytes : (const unsigned char *) SaveData;

    save.assign(from, from + sizeof(CSaveData));
    BlankOwnSaveParts(save.data());
    sum.Add(save.data(), save.size());
    return sum.value;
}

std::uint32_t Checksum() {
    CoopPerfScope perf(kCoopPerfChecksum); // coop: perf
    Hash  hash;
    float partner[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    g_parts = Parts{};
    g_parts.rand = PortRandState();
    g_parts.task = gameTask;
    hash.Add(PortRandState());

    // coop-wave3 (local-first Wave 3): the cameras are each player's own, out of the sum. The stick is read against its pad's steer
    // row (coop::SteerAngle), never a camera, and the tick reads no view (logged below for a desync's report only).
    // DC_NETPLAY_MUTATE=cameras_summed (twin): summed as before (his angle, her camera, the view, the town camera, the walk's swing).
    const bool cameras_summed = NetplayMutated("cameras_summed");
    // The dungeon's state counts only in a dungeon: a copy that was on a floor before keeps it after it
    // has followed the host to a town where the host never fought.
    const bool dungeon = mode == GAME_MODE_DUNGEON;

    if (dungeon && NowCamera__3 != nullptr && CharaFrame != nullptr) {
        g_parts.camera = NowCamera__3->angle;
        if (cameras_summed) {
            hash.Add(NowCamera__3->angle);
        }
    }
    // coop: cameras
    // The partner's own camera, while the cameras are independent: its stick is read against it.
    float partner_camera[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (CoopPartnerCamera(&partner_camera[3], partner_camera)) {
        g_parts.camera2 = partner_camera[3];
        if (cameras_summed) {
            hash.Add(partner_camera);
        }
    }

    // The view the last draw left, which the tick's clip tests read (MGClipBox): a copy that drew from
    // its own player's camera puts the game's back (CoopViewEnd).
    Hash view;
    float town_view[4][4];

    // coop-localfix: in a town, the game's camera's view, which the tick reads now (CoopTownTickView), not the last draw's.
    if (mode == GAME_MODE_EDIT && CoopTownCameraView(town_view)) {
        view.Add(town_view);
    } else {
        view.Add(mgRenderInfo.view);
    }
    g_parts.view = view.value;
    std::memcpy(g_parts.view_m, mgRenderInfo.view, sizeof g_parts.view_m);
    if (mode == GAME_MODE_EDIT) {
        CoopTownCameraNow(g_parts.town_cam, g_parts.town_cam + 3);
    }
    if (cameras_summed) {
        hash.Add(view.value);
    }
    if (dungeon) {
        hash.Add(gameTask);
        hash.Add(viewMode__2); // coop-wave1a: his first-person view, his row (coop.hpp CoopEyeTask)
        hash.Add(BtEventMode);
    }

    // coop-carried: the parts a resync carries beside the save (CarriedParts: the settings, the place). The checksum reads
    // them through the list alone, so nothing it checks there can be left behind by a resync.
    hash.Add(CarriedHash(g_parts.carried));
    g_parts.stages[0] = hash.value; // after the settings

    // The event script under way and what it asked for (BtEventInfo's pointers would differ between
    // two PCs, so field by field).
    if (dungeon) {
        hash.Add(BtEventInfo.script_no);
        hash.Add(BtEventInfo.running_script_no);
        hash.Add(BtEventInfo.chained_script_no);
        hash.Add(BtEventInfo.request);
        hash.Add(BtEventInfo.action_mode);
        hash.Add(BtEventInfo.treasure_box);
        hash.Add(BtEventInfo.script_main_chr);
        Hash event;
        event.Add(BtEventInfo.script_no);
        event.Add(BtEventInfo.running_script_no);
        event.Add(BtEventInfo.chained_script_no);
        event.Add(BtEventInfo.request);
        event.Add(BtEventInfo.action_mode);
        event.Add(BtEventInfo.treasure_box);
        event.Add(BtEventInfo.script_main_chr);
        g_parts.event_sum = event.value;
    }

    // All of the party status: life, water, items, weapons, gold, the floor's state.
    g_status.clear();
    g_floor_text.clear();
    g_monsters_text.clear();
    g_hits_text.clear();
    if (dungeon && UserStatus != nullptr) {
        Hash status;
        // coop-settings: but for the dungeon map's status, each player's own Dungeon Map row (BlankOwnSaveParts)
        const s32 minimap = std::exchange(UserStatus->minimap_status, 0);

        status.Add(UserStatus, sizeof *UserStatus);
        hash.Add(status.value);
        g_parts.status = status.value;
        g_status.assign((const unsigned char *) UserStatus, (const unsigned char *) UserStatus + sizeof *UserStatus);
        UserStatus->minimap_status = minimap;

        // coop-p2absent: motionDrive's regeneration counter, a function static on the PS2 that no state
        // carries. Each copy's had counted its own ticks before a join, so the healing weapon's +1 HP
        // came on different ticks (Toan's life 41 against 43). After the life, in the dump.
        hash.Add(MotionDriveHealCounter);
        const unsigned char *heal = (const unsigned char *) &MotionDriveHealCounter;
        g_status.insert(g_status.end(), heal, heal + sizeof MotionDriveHealCounter);

        // coop-kocatchup: the slot the next elemental hit lights (CWeaponElFx), retail's function static: a catch-up join
        // that left it each copy's own parted random at her first wind hit, a few hundred ticks on. After the counter.
        const int weapon_fx = PortWeaponFxSlot();
        hash.Add(weapon_fx);
        const unsigned char *fx = (const unsigned char *) &weapon_fx;
        g_status.insert(g_status.end(), fx, fx + sizeof weapon_fx);

        // coop-guard: the bag's melt timer (ItemVolumeStep: the floor's step ticks it on every copy, a menu's melt and close reach
        // every copy by command, coop_fullmenu.cpp MeltTimer). Parted, ice and fish melt on different ticks. After the slot.
        hash.Add(ItemVolumeStep.frame);
        hash.Add(ItemVolumeStep.pending_volume);
        hash.Add(ItemVolumeStep.enabled);
        g_parts.heal = (int) MotionDriveHealCounter;
        g_parts.weapon_fx = weapon_fx;
        g_parts.melt_frame = (int) ItemVolumeStep.frame;
        g_parts.melt_pending = (int) ItemVolumeStep.pending_volume;
        g_parts.melt_on = (int) ItemVolumeStep.enabled;
        const unsigned char *melt = (const unsigned char *) &ItemVolumeStep;
        g_status.insert(g_status.end(), melt, melt + sizeof ItemVolumeStep);
    }

    // coop-inventory: player 2's bag and gilda, which the party status does not hold; in the dump after
    // the status.
    // R2: the registry's parts at kSlotBag: the bag (InventoryHash), the fish pools (coop-fishpools).
    if (coop::OwnBags()) {
        coop::InventoryBytes(g_status);
    }
    coop::state::SumSlot(hash.value, coop::state::kSlotBag);

    // coop-menus: the co-op menus' glue (coop_menu.cpp MenuHash), in co-op (R2: the registry's kSlotMenus).
    coop::state::SumSlot(hash.value, coop::state::kSlotMenus);

    // In a town, where the dungeon's player and monsters stand still, the town's player.
    if (mode == GAME_MODE_EDIT && MainChara.frame != nullptr) {
        float position[4];

        MainChara.GetPosition(position);
        std::memcpy(g_parts.town, position, sizeof g_parts.town);
        hash.Add(position[0]);
        hash.Add(position[1]);
        hash.Add(position[2]);
        // coop-soakfix5: the walk's camera swing behind Toan (EdMoveChara's rot_count, ebattle.cpp), which the step turns the
        // town camera by: a copy left with its own showed only once the camera had turned, if it turned at all.
        if (NetplayMutated("cameras_summed")) { // coop-wave3: the camera's own swing, out of the sum with the cameras
            hash.Add(EdMoveCharaRotCount);
        }
        g_parts.rot_count = (int) EdMoveCharaRotCount;

        // coop-inbuild: inside a building, player 2's character too (both copies step her walk from the shared pad).
        if (float partner[3]; CoopTownIndoorPose(partner)) {
            g_parts.indoor[0] = 1.0f;
            std::memcpy(g_parts.indoor + 1, partner, sizeof partner);
            hash.Add(partner[0]);
            hash.Add(partner[1]);
            hash.Add(partner[2]);
        }

        // coop-joindesync: outdoors too, whether she is shown and where (both copies step her walk from pad 2 there as well).
        // Unsummed, a join that placed her apart on her copy showed only once Toan's walk met her body on one copy (Jep's
        // 2026-10-28e Steam session, 5 to 90 units apart).
        if (EdInteriorFlag == 0) {
            float      outdoors[3] = {0.0f, 0.0f, 0.0f};
            const bool shown = coop::TownPartnerShown(outdoors, nullptr);

            g_parts.partner_out[0] = shown ? 1.0f : 0.0f;
            std::memcpy(g_parts.partner_out + 1, outdoors, sizeof outdoors);
            hash.Add(shown ? 1 : 0);
            hash.Add(outdoors[0]);
            hash.Add(outdoors[1]);
            hash.Add(outdoors[2]);
        }
    }

    // coop-town: the town's mode and each player's own pause, Georama and menus (CoopTownModeSum). The town's player
    // stands still through them, so a copy that alone paused or built (a press one copy lost) kept the rest in sync.
    // (R2: the registry's kSlotTown: the town's modes, the ponds)
    coop::state::SumSlot(hash.value, coop::state::kSlotTown);

    // R2: the registry's kSlotEvery: every player's in-menu bits, the presentation, the test seats' pads.
    coop::state::SumSlot(hash.value, coop::state::kSlotEvery);

    // R2 step 4: every shared raw block, every player's slot of a per-player one (coop_state.hpp SumRaw)
    coop::state::TestPokeRaw((long long) g_link.tick); // (tests: DC_COOP_TEST_REGISTRY_POKE)
    if (RootCatch().so.replay && HostSumAt(g_link.tick)) {
        coop::state::TestPokeRaw(-4); // (<name>@replay: this replay's first compared tick, coop-replayreg)
    }
    NetplayPerturbBodyFrame(g_link.tick); // (tests: DC_NETPLAY_PERTURB_FRAME, a body's frame for the per-slot sums below)
    {
        static const bool no_reg = NetplayMutated("no_reg_dump");
        const bool        hold = !no_reg && g_link.tick > 0 && (g_link.tick % kChecksumTicks == 0 || (RootCatch().so.replay && HostSumAt(g_link.tick))); // (a ring tick's: coop-desyncreg; a replay tick the host named: coop-replayreg)
        const auto        began = std::chrono::steady_clock::now();

        g_parts.raw_count =
            coop::state::SumRaw(hash.value, g_parts.raw, sizeof g_parts.raw / sizeof g_parts.raw[0], hold ? &g_reg_bytes : nullptr);
        g_reg_tick = hold ? (std::int64_t) g_link.tick : -1;
        if (g_link.tick > 0 && g_link.tick % kChecksumTicks == 0) {
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();

            g_reg_cost.checks++;
            g_reg_cost.total_us += us;
            g_reg_cost.max_us = std::max(g_reg_cost.max_us, us);
            if (g_reg_cost.checks > 8) {
                g_reg_cost.steady_us += us;
                g_reg_cost.steady_max_us = std::max(g_reg_cost.steady_max_us, us);
            }
            if (g_reg_cost.checks % 1000 == 50) {
                SayRegCost("its 50th check, then every 1000th"); // (a copy a test ends unexited says it too)
            }
        }
    }

    // The partner's member, pad 2's pick and its time lying down (each member's), and who has the
    // Georama editor: state the positions and life above miss until it moves someone.
    // R3 S10 (Jep 11-28): the pair partner's (NetplayPairPartner, alike on every copy), by its slot: these read slot 1 (player 2's) outside
    // any scope. Every slot's body, own record and combat are in SumRaw above besides; what that misses (a body's frame and hand clock,
    // on this copy's heap) is summed for every slot in the per-slot loop below. DC_NETPLAY_MUTATE=sum_one_body (twin, and the golden
    // trace's switch against main's sums): the cursor's body as before (whatever scope the tick runs in), its frame and hand clock alone.
    const bool             one_body = NetplayMutated("sum_one_body");
    // (the twin's old read: the scope the tick runs in, else slot 1: CurBody()'s, said without the lint's line)
    const int              pair = !one_body ? coop::PlayerSlot(NetplayPairPartner()) : coop::g_body != nullptr ? (int) (coop::g_body - coop::g_bodies) : coop::PlayerSlot(2);
    const coop::Partner   &partner_state = coop::g_bodies[pair];
    const coop::PlayerOwn &partner_own = coop::g_own[pair]; // (R3 S1: the pick and the revive stand are the player's own record)

    g_parts.partner_chara = partner_state.loaded_chara;
    g_parts.partner_down = partner_state.down;
    g_parts.partner_choice = partner_own.choice;
    g_parts.georama_two = CoopGeoramaPartnerHolds();
    hash.Add(partner_state.loaded_chara);
    hash.Add(partner_state.down);
    hash.Add(partner_own.choice);
    {
        // (coop-p2body: the members' ticks lying down, summed for the log; the cast said the array's address)
        Hash left;

        left.Add(partner_state.down_left);
        g_parts.partner_left = (int) left.value;
    }
    g_parts.partner_revive = (int) partner_own.revive;
    hash.Add(partner_state.down_left);
    hash.Add(partner_own.revive);
    // coop-p2eyehand: her view's hand, which her shot starts from and goes by (EyeShotStart, EyeHandClock): whether it holds her
    // weapon, its motion and its clock while her view steps it (out of the view it waits, hand_motion -1 on both copies).
    hash.Add(partner_state.held_out);
    hash.Add(partner_state.hand_motion);
    g_parts.held_out = partner_state.held_out ? 1 : 0;
    g_parts.hand_motion = partner_state.hand_motion;
    if (partner_state.hand_motion >= 0 && partner_state.hand != nullptr) {
        if (one_body) {
            hash.Add(partner_state.hand->motion_type.state.time);
        }
        g_parts.hand_time = partner_state.hand->motion_type.state.time;
    }
    // R3 S1 (r3-design.md 0R S-5): every player's the same way, slot by slot, in slot order (the partner slot's again: its parts above
    // name it in the report): it was the only one summed, so a seat's or player 1's own record could part unseen. All six, in play or
    // not: both tables are in the state set whole, so a slot nobody plays holds the same on every copy, and the sum must not depend on
    // who plays (a state file two copies made is loaded by three, and its saved sum is checked after the load). Player 1's slot (0)
    // sums only his own record (his body is the game's, summed above). R3 S10: on a floor each body's frame (its place and turn, which
    // the step reads) and its hand's clock too, every slot's: the pair partner's alone were summed, so a seat's frame one copy alone
    // moved parted nothing (test_sync's seat frame row). Only a body in play (PlaysAsBody): a copy loads a body for a player not playing
    // when it took its state as a partner's (a fixture's load: player 2's on the host's copy alone), and its frame is no one's.
    for (int slot = 0; slot < coop::kMaxPlayers; slot++) {
        const coop::PlayerOwn &own = coop::g_own[slot];
        Hash                   one;

        one.Add(own.choice);
        one.Add(own.revive);
        if (slot != 0) {
            const coop::Partner &body = coop::g_bodies[slot];

            one.Add(body.loaded_chara);
            one.Add(body.down);
            one.Add(body.down_left);
            if (!one_body && coop::PlaysAsBody(coop::PlayerFromWire(slot + 1))) { // (a body in play: a copy loads a body nobody plays as it was its partner)
                if (body.hand_motion >= 0 && body.hand != nullptr) {
                    one.Add(body.hand->motion_type.state.time);
                }
                if (dungeon && body.chara != nullptr && body.chara->frame != nullptr && body.loaded_chara >= 0) {
                    one.Add(FrameSum(body.chara->frame, nullptr));
                }
            }
        }
        g_parts.slot_sums[slot] = one.value != 0 ? one.value : 1;
        hash.Add(g_parts.slot_sums[slot]);
    }
    g_parts.stages[1] = hash.value; // after the partner
    hash.Add(g_parts.georama_two);

    // Pad 2's fighting: its charge, lock-on, aim, item panel and throws (coop::CurCombat()), field by field.
    const coop::Combat &combat = coop::g_combats[pair]; // (R3 S10: the pair partner's by its slot)

    g_parts.combat_panel = combat.panel;
    g_parts.combat_lock = coop::ActorLock(pair); // (root1 step 8: retail's own, in the step state's sum)
    hash.Add(combat.buttons);
    hash.Add(combat.cross_down);
    hash.Add(combat.held);
    hash.Add(combat.charging);
    hash.Add(combat.charge_ticks);
    hash.Add(combat.charge_level);
    hash.Add(combat.charged_blow);
    hash.Add(combat.scale);
    hash.Add(combat.charges);
    using coop::g_member_of;          // coop-rc2 (checksum lint): the read named as checksum-reads.txt declares it
    using coop::g_member_restore_due;
    hash.Add(g_member_of); // coop-swapcombo (A): the players' kept members
    coop::MembersSelfTest(); // coop-memberowner: the members' invariant (no two players hold one member), read where they are summed
    hash.Add(g_member_restore_due);
    hash.Add(combat.jumping); // coop-comboaudio
    hash.Add(combat.jump_vy);
    hash.Add(combat.ground_height);
    hash.Add(combat.circle_spent);
    hash.Add(combat.square_spent);
    hash.Add(combat.aiming);
    hash.Add(combat.aim_yaw);
    hash.Add(combat.aim_pitch);
    hash.Add(combat.item);
    hash.Add(combat.item_wait);
    hash.Add(combat.panel);
    hash.Add(combat.page);
    hash.Add(combat.row);
    hash.Add(combat.shot_scale);
    hash.Add(combat.chara);
    hash.Add(combat.blow);

    for (const coop::Throw &thrown : combat.throws) {
        hash.Add(thrown.pos);
        hash.Add(thrown.vector);
        hash.Add(thrown.item);
        hash.Add(thrown.life);
    }
    // Pad 2's own shots in the air (coop::Partner::shots; Ruby's ring magic flies in the game's own shots).
    Hash shots;

    if (!NetplayMutated("no_shot_sum")) {
        for (const coop::Shot &shot : partner_state.shots) {
            shots.Add(shot.pos);
            shots.Add(shot.vector);
            shots.Add(shot.damage);
            shots.Add(shot.life);
        }
    }

    g_parts.shots = shots.value;
    hash.Add(shots.value);

    // The SaveData (the story, the towns, the Georama, the stock, the clock), but for each copy's own
    // settings (config, which the settings hash covers as both copies share them) and the play time, which
    // counts on through loading screens as long as each PC takes, and the menu cursor, each player's own menu's.
    g_save_bytes.clear();
    if (SaveData != nullptr && !NetplayMutated("no_save_sum")) {
        g_parts.save = SaveSum();
        hash.Add(g_parts.save);
        g_save_bytes.assign((const unsigned char *) SaveData, (const unsigned char *) SaveData + sizeof(CSaveData));
        BlankOwnSaveParts(g_save_bytes.data());
    }

    g_parts.stages[2] = hash.value; // after pad 2's fighting, its shots and the SaveData

    if (dungeon && CharaFrame != nullptr) {
        std::memcpy(g_parts.player, CharaMain.pos, sizeof g_parts.player);
        hash.Add(CharaMain.pos[0]);
        hash.Add(CharaMain.pos[1]);
        hash.Add(CharaMain.pos[2]);
    }

    if (coop::BodyScope pair_scope(pair); CoopPartnerTarget(partner, nullptr, nullptr, nullptr)) { // (R3 lane D, Jep 11-28: the pair partner's, as the parts above)
        std::memcpy(g_parts.partner, partner, sizeof g_parts.partner);
        hash.Add(partner[0]);
        hash.Add(partner[1]);
        hash.Add(partner[2]);
    }

    // cand1112d (candfix2's draw-only desync, x-p2-lockpress): her frame's place and turn, which the simulation reads (CoopStep
    // takes her turn from it, autoCamTrial her facing when locked) apart from CurBody().pos above. A copy whose draw alone wrote
    // her frame (CCharacter::Draw, before candfix2) parted the copies there first; unsummed it showed only at her camera's lock
    // swing, ticks later and named as the camera.
    // (R3 S10: the pair partner's for the report; summed here only under sum_one_body, every slot's in the per-slot loop otherwise)
    if (dungeon && partner_state.chara != nullptr && partner_state.chara->frame != nullptr && partner_state.loaded_chara >= 0) {
        g_parts.partner_frame_sum = FrameSum(partner_state.chara->frame, g_parts.partner_frame);
        if (one_body) {
            hash.Add(g_parts.partner_frame_sum);
        }
    }

    Hash monsters;

    if (dungeon && NowMonstorUnit != nullptr && BtAllDrawFlag != 0) {
        for (int i = 0; i < 16; i++) {
            const MONSTOR &monster = NowMonstorUnit->monster[i];
            float          position[4];

            hash.Add(monster.state);
            hash.Add(monster.hp);
            monsters.Add(monster.state);
            monsters.Add(monster.hp);

            char mline[160];

            if (monster.state == 2) {
                NowMonstorUnit->chara[i][0].GetPosition(position);
                hash.Add(position[0]);
                hash.Add(position[2]);
                monsters.Add(position[0]);
                monsters.Add(position[2]);
                std::snprintf(mline, sizeof mline, "monster %d state %d hp %d at (%.3f %.3f %.3f)\n", i, (int) monster.state, (int) monster.hp,
                              position[0], position[1], position[2]);
            } else {
                std::snprintf(mline, sizeof mline, "monster %d state %d hp %d\n", i, (int) monster.state, (int) monster.hp);
            }

            g_monsters_text += mline;
        }
    }

    g_parts.monsters = monsters.value;

    // Test hook (DC_NETPLAY_TEST_MONSTER_DUMP=N, T24 desync A): the monsters' records, whole but for their two pointers, at
    // each of the first N checksums on a floor while linked (monsters-p<player>-<tick>.bin in the save folder), so a test
    // compares the two copies' records byte for byte even on a run whose monsters stay in step (w-world-split next-floor).
    if (static const int dumps = (int) 0; dumps > 0 && dungeon && g_link.up && NowMonstorUnit != nullptr &&
                                                                                      UserStatus != nullptr && UserStatus->cur_floor >= 0 && BtAllDrawFlag != 0) {
        COOP_LOCAL_FN(log) static int dumped = 0;

        if (dumped < dumps) {
            dumped++;
            char name[64];
            std::snprintf(name, sizeof name, "monsters-p%d-%lld.bin", g_link.player.n(), (long long) g_link.tick);
            std::ofstream out(PathsSaveRoot() / name, std::ios::binary);

            for (const MONSTOR &monster : NowMonstorUnit->monster) {
                MONSTOR copy;

                std::memcpy((void *) &copy, (const void *) &monster, sizeof copy); // padding and all
                copy.collision_poly = nullptr;
                copy.lockon_frame = nullptr;
                out.write((const char *) &copy, (std::streamsize) sizeof copy);
            }
        }
    }

    // coop-p2absent: the live hits (NowColData), which decide whose blows land. Their fields but the
    // monster-table pointer, which differs between processes.
    Hash hits;

    if (dungeon && NowColData != nullptr) {
        for (int i = 0; i < 96; i++) {
            if (NowColData->active[i] == 0) {
                continue;
            }

            const COLLISION_HIT &hit = NowColData->hit[i];

            hits.Add(i);
            hits.Add(NowColData->active[i]);
            hits.Add(hit.pos[0]);
            hits.Add(hit.pos[1]);
            hits.Add(hit.pos[2]);
            hits.Add(hit.damage);
            hits.Add(hit.radius);
            hits.Add(hit.life);
            hits.Add(hit.target_mask);
            hits.Add(hit.kind);
            hits.Add(hit.flags);
            hits.Add(hit.owner);
            hits.Add(hit.monster_no);
            hits.Add(hit.attack_no);
            hits.Add(hit.phase);
            hits.Add(hit.ready_phase);

            char hline[256];

            std::snprintf(hline, sizeof hline,
                          "hit %d active %d at (%.4f %.4f %.4f) damage %d radius %.4f life %d mask %d kind %d flags %d owner %d monster %d attack %d phase %d/%d\n",
                          i, (int) NowColData->active[i], hit.pos[0], hit.pos[1], hit.pos[2], (int) hit.damage, hit.radius, (int) hit.life,
                          (int) hit.target_mask, (int) hit.kind, (int) hit.flags, (int) hit.owner, (int) hit.monster_no, (int) hit.attack_no,
                          (int) hit.phase, (int) hit.ready_phase);
            g_hits_text += hline;
        }

        hash.Add(hits.value);
    }

    g_parts.hits = hits.value;

    // coop: gaps2
    // The floor's own state, which the positions and the party status miss until it moves someone:
    // each chest (there, shut, its item, kind and trap), each map event's kind (an opened chest, a
    // taken Atla, a woken mimic) and the trap circles. A copy that opened a chest or sprang a circle
    // the other did not shows here first. Not the mini-map's cells: they are drawn only, and the
    // player's reveal runs on a count of its own (DunMoveChara's static cnt) that a resync does not
    // put back. DC_NETPLAY_MUTATE=no_floor_sum leaves it out, for the floor-sum test's twin.
    if (mode == GAME_MODE_DUNGEON && NowDngMap != nullptr && BtAllDrawFlag != 0 && !NetplayMutated("no_floor_sum")) {
        Hash floor;
        // Only the slots in use: a floor's start marks the chests and circles free but leaves the rest of each
        // slot as the last floor had it, so a copy that played on before a resync keeps other leftovers than
        // one that did not (DC_NETPLAY_MUTATE=stale_floor_sum hashes them all, for the twin).
        const bool all = NetplayMutated("stale_floor_sum");

        for (const TREASURE_BOX &box : NowDngMap->boxes) {
            floor.Add(box.used);

            if (box.used == 0 && !all) {
                continue;
            }

            floor.Add(box.closed);
            floor.Add(box.item_no);
            floor.Add(box.kind);
            floor.Add(box.trap_no);
        }

        for (const DUNGEON_EVENT &event : NowDngMap->events) {
            floor.Add(event.kind);
        }

        for (const MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
            floor.Add(circle.state);

            if (circle.state == 0 && !all) {
                continue;
            }

            floor.Add(circle.kind);
        }

        g_parts.floor = floor.value;
        hash.Add(floor.value);

        // Every slot, in use or free, for the desync dump (DumpFloor).
        char line[256];

        std::snprintf(line, sizeof line, "floor sum %08x (free slots %s)\n", floor.value, all ? "hashed" : "not hashed");
        g_floor_text = line;

        for (int i = 0; i < (int) std::size(NowDngMap->boxes); i++) {
            const TREASURE_BOX &box = NowDngMap->boxes[i];

            std::snprintf(line, sizeof line, "chest %d used %d closed %d item %d kind %d trap %d\n", i, (int) box.used, (int) box.closed,
                          (int) box.item_no, (int) box.kind, (int) box.trap_no);
            g_floor_text += line;
        }

        for (int i = 0; i < (int) std::size(NowDngMap->events); i++) {
            std::snprintf(line, sizeof line, "event %d kind %d\n", i, (int) NowDngMap->events[i].kind);
            g_floor_text += line;
        }

        for (int i = 0; i < (int) std::size(NowDngMap->trap_circle); i++) {
            const MAP_TRAP_CIRCLE &circle = NowDngMap->trap_circle[i];

            std::snprintf(line, sizeof line, "circle %d state %d kind %d\n", i, (int) circle.state, (int) circle.kind);
            g_floor_text += line;
        }

        g_floor_text += g_monsters_text; // coop-floorsnap: the monsters, for a monsters-part desync

        // coop-joindesync: the settings stage's inputs and the live hits.
        float pcam[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float pangle = 0.0f;
        bool  has_pcam = CoopPartnerCamera(&pangle, pcam);

        std::snprintf(line, sizeof line, "stage0 task %d event mode %d camera %.6f partner camera %d %.6f (%.4f %.4f %.4f)\n", (int) gameTask,
                      (int) BtEventMode, g_parts.camera, has_pcam ? 1 : 0, pangle, pcam[0], pcam[1], pcam[2]);
        g_floor_text += line;
        std::snprintf(line, sizeof line, "player (%.4f %.4f %.4f) partner (%.4f %.4f %.4f)\n", g_parts.player[0], g_parts.player[1],
                      g_parts.player[2], g_parts.partner[0], g_parts.partner[1], g_parts.partner[2]);
        g_floor_text += line;
        g_floor_text += g_hits_text.empty() ? std::string("hits none\n") : g_hits_text;
    }

    // R2 step 4's measure (DC_COOP_TEST_REGISTRY_SUMS=1): every shared raw block's own sum at a checksum tick (coop_state.hpp); =T (over
    // 1): at link tick T alone (each copy's line at one compare, short enough for a long run's logs)
    if (static const std::int64_t raw_sums = TestEnvInt("DC_COOP_TEST_REGISTRY_SUMS", 0);
        raw_sums > 0 && g_link.tick > 0 && g_link.tick % kChecksumTicks == 0 && (raw_sums == 1 || g_link.tick == raw_sums)) {
        coop::state::SayRawSums((long long) g_link.tick, g_link.player.n());
    }
    if (g_link.tick > 0 && g_link.tick % kChecksumTicks == 0) { // (tests: DC_COOP_TEST_REGISTRY_DUMP, the named blocks' bytes)
        coop::state::SayRawBytes((long long) g_link.tick, g_link.player.n());
    }
    return hash.value;
}
} // namespace netplay_internal
namespace {

// coop-desyncfiles (Fable's netreview2 row 10, 12-05): a desync's files (the party status, the floor's slots, the save's 91 KB) were
// written by the frame that found it, on the game thread, into the player's save folder, and never removed: a hitch at every desync
// (three files made, each a scanned disk's open), and a resync loop's every round added three more. Now that frame only hands copies of
// the three to a writer thread of their own, which writes them into a desync folder beside this copy's log (its stderr's file: the
// launcher's save\log.txt, a test's log folder; the save folder's when the log goes to no file) and keeps this copy's last kDesyncKeep
// desyncs there: this game's first (the cause; a resync loop's later rounds are its echoes) and the newest after it. The other copies'
// files in the folder stay (each copy keeps its own: the sixdesync rule, every copy's parts of one tick side by side), and this copy's
// files of the old place (the save folder) go. netplay's exit stops and joins the writer (DesyncFilesStop).
// DC_NETPLAY_MUTATE=desync_files_inline (twin): written on the game thread, as before. (DC_NETPLAY_TEST_DESYNC_FILE_MS=N, tests: each
// file's write takes N ms more, as a scanned disk's open does.)
constexpr int kDesyncKeep = 4; // ticks' sets of three, ~100 KB each: this game's first and the 3 newest

struct DesyncFiles {
    char                       own[16] = {}; // "-p<player>-": this copy's files' mark
    std::int64_t               frame = 0;
    std::vector<unsigned char> status;
    std::string                floor;
    std::vector<unsigned char> save;
    std::vector<unsigned char> reg; // coop-desyncreg: the registry's entries' bytes (RawHeldFile), "-reg"
};

struct DesyncWriter {
    std::mutex              lock;
    std::condition_variable wake;
    std::deque<DesyncFiles> jobs;
    bool                    stop = false;
    std::thread             thread;
    std::string             first; // this game's first desync tick written (its files are kept)
} g_desync_writer;
COOP_LOCAL(g_desync_writer, "this copy's desync files (their writer thread)");

std::filesystem::path DesyncFolder() {
    std::filesystem::path log = PartnerLogOwnFolder();

    return (log.empty() ? PathsSaveRoot() : log) / "desync";
}

// This copy's file name's tick ("netplay-desync[-what]-p<player>-<tick>.<ext>", own "-p<player>-"), empty when the file is not this copy's.
std::string DesyncTickOf(const std::filesystem::path &file, const std::string &own) {
    const std::string name = file.filename().string();
    const std::size_t at = name.rfind(own);
    const std::size_t dot = name.rfind('.');

    if (name.rfind("netplay-desync-", 0) != 0 || at == std::string::npos || dot == std::string::npos || dot <= at + own.size()) {
        return {};
    }
    const std::string tick = name.substr(at + own.size(), dot - at - own.size());

    return tick.find_first_not_of("0123456789") == std::string::npos ? tick : std::string();
}

void WriteDesyncFiles(const DesyncFiles &job) {
    namespace fs = std::filesystem;
    static const int      slow_ms = TestEnvInt("DC_NETPLAY_TEST_DESYNC_FILE_MS", 0);
    const auto            began = std::chrono::steady_clock::now();
    const fs::path        folder = DesyncFolder();
    const std::string     tick = std::to_string((long long) job.frame);
    std::error_code       error;
    int                   written = 0;

    fs::create_directories(folder, error);
    auto write = [&](const char *what, const void *bytes, std::size_t size) {
        if (size == 0) {
            return;
        }
        if (slow_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(slow_ms));
        }
        std::ofstream(folder / ("netplay-desync" + std::string(what) + job.own + tick +
                                (std::strcmp(what, "-floor") == 0 ? ".txt" : ".bin")),
                      std::ios::binary)
            .write((const char *) bytes, (std::streamsize) size);
        written++;
    };
    write("", job.status.data(), job.status.size());
    write("-floor", job.floor.data(), NetplayMutated("no_floor_dump") ? 0 : job.floor.size());
    write("-save", job.save.data(), job.save.size());
    write("-reg", job.reg.data(), job.reg.size());

    // The last kDesyncKeep: this game's first and the newest; and this copy's files of the old place (the save folder).
    if (g_desync_writer.first.empty() && written > 0) {
        g_desync_writer.first = tick;
    }
    std::vector<std::pair<fs::file_time_type, std::string>> ticks; // (each tick's newest file)
    std::vector<std::pair<std::string, fs::path>>          files;
    int                                                    removed = 0;

    for (const fs::directory_entry &entry : fs::directory_iterator(folder, error)) {
        const std::string t = DesyncTickOf(entry.path(), job.own);

        if (t.empty()) {
            continue;
        }
        const fs::file_time_type when = entry.last_write_time(error);
        auto                     have = std::find_if(ticks.begin(), ticks.end(), [&](const auto &one) { return one.second == t; });

        if (have == ticks.end()) {
            ticks.emplace_back(when, t);
        } else {
            have->first = std::max(have->first, when);
        }
        files.emplace_back(t, entry.path());
    }
    std::sort(ticks.begin(), ticks.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    std::vector<std::string> keep{g_desync_writer.first};

    for (const auto &one : ticks) {
        if ((int) keep.size() < kDesyncKeep && std::find(keep.begin(), keep.end(), one.second) == keep.end()) {
            keep.push_back(one.second);
        }
    }
    for (const auto &[t, path] : files) {
        if (std::find(keep.begin(), keep.end(), t) == keep.end() && fs::remove(path, error)) {
            removed++;
        }
    }
    for (const fs::directory_entry &entry : fs::directory_iterator(PathsSaveRoot(), error)) {
        if (!DesyncTickOf(entry.path(), job.own).empty() && fs::remove(entry.path(), error)) {
            removed++;
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    std::string  kept; // (the ticks of this copy's files in the folder now, the game's first first)

    for (const std::string &t : keep) {
        if (std::any_of(ticks.begin(), ticks.end(), [&](const auto &one) { return one.second == t; })) {
            kept += " " + t;
        }
    }
    std::fprintf(stderr, "netplay: desync files of tick %lld: %d written to %s in %.1f ms, %d old removed; this copy's kept (its last %d):%s\n",
                 (long long) job.frame, written, folder.string().c_str(), ms, removed, kDesyncKeep, kept.c_str());
}

void DesyncWriterMain() {
    for (;;) {
        DesyncFiles job;
        {
            std::unique_lock<std::mutex> hold(g_desync_writer.lock);

            g_desync_writer.wake.wait(hold, [] { return g_desync_writer.stop || !g_desync_writer.jobs.empty(); });
            if (g_desync_writer.jobs.empty()) {
                return; // (stopped, everything written)
            }
            job = std::move(g_desync_writer.jobs.front());
            g_desync_writer.jobs.pop_front();
        }
        WriteDesyncFiles(job);
    }
}

// The frame that finds a desync (or hears of one): copies of the three to the writer, no file work. (Twin: written here, as before.)
void DumpDesyncFiles(std::int64_t frame, const std::vector<unsigned char> &status, const std::string &floor, const std::vector<unsigned char> &save,
                     const std::vector<unsigned char> &reg_held, const std::uint32_t *parts, std::size_t parts_count) {
    const auto  began = std::chrono::steady_clock::now();
    DesyncFiles job;
    const bool  inline_writes = NetplayMutated("desync_files_inline");

    std::snprintf(job.own, sizeof job.own, "-p%d-", g_link.player.n());
    job.frame = frame;
    job.status = status;
    job.floor = floor;
    job.save = save;
    coop::state::RawHeldFile(reg_held, parts, parts_count, job.reg); // (coop-desyncreg: ~0.1 MB, a copy and the names)
    if (inline_writes) {
        WriteDesyncFiles(job);
    } else {
        std::lock_guard<std::mutex> hold(g_desync_writer.lock);

        if (g_desync_writer.stop) {
            return; // (past netplay's exit)
        }
        g_desync_writer.jobs.push_back(std::move(job));
        if (!g_desync_writer.thread.joinable()) {
            g_desync_writer.thread = std::thread(DesyncWriterMain);
        }
        g_desync_writer.wake.notify_one();
    }
    std::fprintf(stderr, "netplay: desync files of tick %lld: %s at link tick %lld, the game thread's part %.2f ms\n", (long long) frame,
                 inline_writes ? "written on the game thread (desync_files_inline)" : "handed to their writer", (long long) g_link.tick,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
}
} // namespace
namespace netplay_internal {

// coop-desyncfiles: netplay's exit (NetplayStopThreads): the desync file writer writes what it holds, stops and is joined; true if it ran.
bool DesyncFilesStop() {
    {
        std::lock_guard<std::mutex> hold(g_desync_writer.lock);

        g_desync_writer.stop = true;
    }
    g_desync_writer.wake.notify_one();
    if (!g_desync_writer.thread.joinable()) {
        return false;
    }
    g_desync_writer.thread.join();
    return true;
}

// coop-menulocal: the latest frame whose checksums met (DC_COOP_MENUPRESS_EXIT_CLOSED=compare waits for one past the close).
std::int64_t g_test_compared = -1;
COOP_LOCAL(g_test_compared, "a test's hook or line (this copy's)");

// coop-sixdesync: this copy's parts of its checksum at `frame` (ring slot i): the lines and files of a desync, said by the copy that
// finds it and by each copy the host's resync word reaches (SayOwnPartsAt), so a desync has every copy's parts at one tick.
void SayPartsAt(const CatchRef &cx, int i, std::int64_t frame) {
    const Parts &parts = g_parts_at[i];
    std::fprintf(stderr,
                 "netplay: this copy at tick %lld: random %08x task %d camera %.4f camera2 %.4f view %08x player (%.2f %.2f %.2f) "
                 "partner (%.2f %.2f %.2f) monsters %08x status %08x town (%.2f %.2f %.2f) "
                 "in menu %08x partner member %d down %d choice %d georama player %d p2 bag %08x panel %d lock %d shots %08x save %08x stages %08x %08x %08x menus %08x floor %08x hits %08x town modes %08x\n",
                 (long long) frame, parts.rand, parts.task, parts.camera, parts.camera2, parts.view, parts.player[0], parts.player[1],
                 parts.player[2], parts.partner[0], parts.partner[1], parts.partner[2], parts.monsters, parts.status,
                 parts.town[0], parts.town[1], parts.town[2], parts.in_menu, parts.partner_chara, parts.partner_down,
                 parts.partner_choice, parts.georama_two ? 2 : 1, parts.p2_bag, parts.combat_panel ? 1 : 0, parts.combat_lock,
                 parts.shots, parts.save, parts.stages[0], parts.stages[1], parts.stages[2], parts.menus, parts.floor, parts.hits, parts.town_modes);
    // coop-localfix: the view in full and the town camera it should come from, so a "view" alone apart says which.
    {
        const float *m = parts.view_m;
        const float *c = parts.town_cam;

    // coop-soakfix4: the summed positions exactly (a low bit apart prints alike at two places)
    std::fprintf(stderr, "netplay: this copy's summed positions at tick %lld: player (%a %a %a) partner (%a %a %a)\n", (long long) frame,
                 parts.player[0], parts.player[1], parts.player[2], parts.partner[0], parts.partner[1], parts.partner[2]);
    std::fprintf(stderr, "netplay: this copy's partner at tick %lld: shown %.0f at (%.3f %.3f %.3f), down left %d, revive %d\n", (long long) frame, parts.partner_out[0], parts.partner_out[1], parts.partner_out[2],
                 parts.partner_out[3], parts.partner_left, parts.partner_revive);
    std::fprintf(stderr, "netplay: this copy's player slots at tick %lld: %08x %08x %08x %08x %08x %08x\n",
                 (long long) frame, parts.slot_sums[0], parts.slot_sums[1], parts.slot_sums[2], parts.slot_sums[3], parts.slot_sums[4],
                 parts.slot_sums[5]);
    std::fprintf(stderr, "netplay: this copy's partner frame at tick %lld: sum %08x at (%.3f %.3f %.3f) turn (%.4f %.4f %.4f)\n", (long long) frame,
                 parts.partner_frame_sum, parts.partner_frame[0], parts.partner_frame[1], parts.partner_frame[2], parts.partner_frame[3],
                 parts.partner_frame[4], parts.partner_frame[5]);
    // coop-six (S1): players 3-6 (test seats): their pads, places and members' sum, then each body's place
    if (SeatsOn()) {
        std::string bodies;

        for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
            if (g_seats.owner[s] != 0) {
                char one[96];
                std::snprintf(one, sizeof one, " player %d member %d at (%.3f %.3f %.3f)", s, coop::g_bodies[s - 1].loaded_chara,
                              coop::g_bodies[s - 1].pos[0], coop::g_bodies[s - 1].pos[1], coop::g_bodies[s - 1].pos[2]);
                bodies += one;
            }
        }
        std::fprintf(stderr, "netplay: this copy's seats at tick %lld: sum %08x; now:%s\n", (long long) frame, parts.seats, bodies.c_str());
    }
    std::fprintf(stderr, "netplay: this copy's stage 2 parts at tick %lld: event %08x heal %d weapon fx %d melt %d %d %d\n", (long long) frame, parts.event_sum,
                 parts.heal, parts.weapon_fx, parts.melt_frame, parts.melt_pending, parts.melt_on);
    std::fprintf(stderr, "netplay: this copy's stage 1 parts at tick %lld: walk swing %d present %08x fish pools %08x pond %08x her hand %d %d %a indoors %.0f (%a %a %a) town (%a %a %a) her outdoors %.0f (%a %a %a)\n",
                 (long long) frame, parts.rot_count, parts.present, parts.fish_pools, parts.pond, parts.held_out, parts.hand_motion, parts.hand_time, parts.indoor[0],
                 parts.indoor[1], parts.indoor[2], parts.indoor[3], parts.town[0], parts.town[1], parts.town[2], parts.partner_out[0],
                 parts.partner_out[1], parts.partner_out[2], parts.partner_out[3]);
    CarriedSay(cx, (long long) frame, parts.carried);
    {
        char what[64];

        std::snprintf(what, sizeof what, "netplay: this copy's (player %d) registry sums", g_link.player.n());
        coop::state::SayRawParts(what, (long long) frame, parts.raw, parts.raw_count); // R2 step 4: by block
    }
    coop::ItemsSay((long long) frame); // pt0305: the party lists' ids, the block a split start parted on
        std::fprintf(stderr,
                     "netplay: this copy's view at tick %lld: rows (%.4f %.4f %.4f %.4f) (%.4f %.4f %.4f %.4f) (%.4f %.4f %.4f %.4f) (%.3f %.3f %.3f %.4f); "
                     "town camera eye (%.3f %.3f %.3f) look (%.3f %.3f %.3f)\n",
                     (long long) frame, m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15], c[0],
                     c[1], c[2], c[3], c[4], c[5]);
    }
    DumpDesyncFiles(frame, g_status_at[i], g_floor_at[i], g_save_at[i], g_reg_at[i], parts.raw, parts.raw_count);
    SayRegCost("at the desync");
}

// coop-sixdesync (test_sixperf back_to_town_with_six, 12-04: OUT OF SYNC on player 2's copy at 120 and on the host's at 180, each copy's
// parts dumped by the one that found it alone, so no two of one tick to set side by side): a copy the host's resync word of a desync at
// `frame` reaches, which did not find that tick apart itself, says its own parts of that tick too, while its ring still holds them.
void SayOwnPartsAt(const CatchRef &cx, std::int64_t frame, const char *why) {
    if (frame < 0 || frame == g_link.desync_tick) {
        return; // (its own compare said them)
    }
    for (int i = 0; i < 8; i++) {
        if (g_parts_tick[i] == frame) {
            std::fprintf(stderr, "netplay: this copy's own parts at tick %lld (%s):\n", (long long) frame, why);
            SayPartsAt(cx, i, frame);
            return;
        }
    }
    std::fprintf(stderr, "netplay: this copy's own parts at tick %lld (%s): not held any more\n", (long long) frame, why);
}

// coop-catchupone (v0.4 item 4): the sums of each member at each checksum tick in the ring (the judge's: the lockstep's leader), so every member's
// sum of a tick is weighed, not only the first to come (that compare cleared the tick: in a group of three a third copy's sum was never weighed),
// and each sum once though its packets repeat it.
struct SumsHeard {
    std::int64_t  frame = -1;
    std::uint8_t  heard = 0;  // the players whose sum of frame came (bit player - 1)
    std::uint8_t  differ = 0; // and of those, the ones whose sum is not this copy's
    std::uint32_t of[coop::kMaxPlayers] = {};
    std::uint32_t own = 0;        // (coop-v04-firstthere) the leader's own sum of frame
    std::optional<Roster> at;     // (coop-v04-roster) the tick's Roster, kept with its sums (was: the copies as this copy summed it)
    bool          judged = false; // its verdict said (once every member's sum is weighed, or a later tick's came first)
};
SumsHeard g_heard[8];
COOP_LOCAL(g_heard, "the link's machinery: the leader's sums of each member (the desync's judge)");
std::int64_t g_catch_out_at[coop::kMaxPlayers] = {}; // the leader: the tick each copy found apart was named out to catch up (its old sums are not weighed)
COOP_LOCAL(g_catch_out_at, "the link's machinery: the leader's catch-ups named (the desync's judge)");
std::uint8_t g_catching = 0;
COOP_LOCAL(g_catching, "the link's machinery: the leader's catch-ups named (the desync's judge)");

// The verdict of a tick (the leader's): the most common sum is the group's. A tie (two copies; 2-2; 3-3) and every copy apart go to the leader's
// side, its word as before: the copies that differ from the leader's sum take its state. True: the leader in the minority (most copies agree on
// another sum): coop-v04-firstthere's hand-over (LeadOut).
// (coop-v04-roster: over the tick's Roster, the members whose sums are not in yet named: the verdict is the members', not the senders')
bool SayVerdict(const Roster &at, const SumsHeard &h, std::uint32_t own) {
    int agree = 1, most = 0, players = 1;

    for (int s = 0; s < coop::kMaxPlayers; s++) {
        if ((h.heard & (1u << s)) == 0) {
            continue;
        }
        players++;
        agree += h.of[s] == own ? 1 : 0;
        int same = 0;

        for (int t = 0; t < coop::kMaxPlayers; t++) {
            same += (h.heard & (1u << t)) != 0 && h.of[t] == h.of[s] ? 1 : 0;
        }
        most = h.of[s] != own ? std::max(most, same) : most;
    }
    const std::uint8_t waiting = (std::uint8_t) (at.bits() & ~h.heard & ~CopyBit(g_link.player));

    std::fprintf(stderr, "netplay: desync at tick %lld: the copies %02x differ from the leader's (%02x; %d of %d agree with it%s; members %02x, sums not in yet %02x)\n",
                 (long long) at.tick(), (unsigned) h.differ, (unsigned) CopyBit(g_link.player), agree, players,
                 most > agree ? ": the leader in the minority" : most == agree ? ": a tie, the leader's side" : "", (unsigned) at.bits(), (unsigned) waiting);
    return most > agree;
}

// The leader: player p's copy differs: it alone catches up (MembersCatchUpCommand), once till it is back in the lockstep.
void CatchUpOne(const Roster &at, coop::PlayerNum p) {
    const std::int64_t frame = at.tick();

    if ((g_catching & CopyBit(p)) != 0) {
        return;
    }
    g_catching |= CopyBit(p);
    g_catch_out_at[p.slot()] = g_link.tick;
    MembersCommandQueue(MembersCatchUpCommand(p));
    std::fprintf(stderr, "netplay: catch-up: the copy %02x differs at tick %lld: it alone catches up, the others play on [link tick %lld]\n",
                 (unsigned) CopyBit(p), (long long) frame, (long long) g_link.tick);
}

// coop-v04-firstthere (v0.4 item 4.5): the leader in the minority hands the lead: it leaves its group where it stands, on one tick on every copy (a
// split's leaver: kCmdLeadOut, coop_worlds.cpp ApplyLeadOut), and catches up from the group as any arriver does; the lowest of the rest leads and
// judges the next ticks (a copy that agreed with the old leader then differs from the new one and catches up alone). Before (item 4 alone) the
// leader kept its state and every copy of the majority caught up from it: the desync's wrong side taken by all. Once till it is applied.
// DC_NETPLAY_MUTATE=lead_kept (twin): as before.
std::int64_t g_lead_out_at = -1; // the link tick this copy (the leader) asked its leave at
COOP_LOCAL(g_lead_out_at, "the link's machinery: the leader's hand-over asked (the desync's judge)");

std::int64_t g_lead_out_last = -1; // coop-threefaults: when the last leave was asked (NowMs), kept once it is back
COOP_LOCAL(g_lead_out_last, "the link's machinery: the leader's last hand-over (the desync's judge)");
constexpr std::int64_t kLeadOutBrakeMs = 10000;
bool g_lead_out_soon = false; // and that one came within kLeadOutBrakeMs of the one before it
COOP_LOCAL(g_lead_out_soon, "the link's machinery: the leader's hand-overs, one soon after another (the desync's judge)");

bool LeadOutAsked() {
    return g_lead_out_at >= 0 && g_link.tick >= g_lead_out_at && g_link.tick < g_lead_out_at + 600;
}

// The brake: a copy that goes on differing would leave, come back and leave again every second or so, a stop for its player each time. After a leave
// within 10 s of the one before it, the next waits 10 s: at most two come close together. It holds this copy's own leave alone, nobody else's
// catch-up. By the clock and kept for the session: players 2 to 6 come back on a new link, whose ticks start again. DC_NETPLAY_MUTATE=
// lead_out_unbraked (twin): none.
bool LeadOutBraked() {
    return g_lead_out_soon && NowMs() - g_lead_out_last < kLeadOutBrakeMs && !NetplayMutated("lead_out_unbraked");
}

void LeadOut(std::int64_t frame) {
    if (LeadOutAsked() || LeadOutBraked()) {
        return;
    }
    NetCommand command;

    command.kind = kCmdLeadOut;
    command.c = (std::uint32_t) frame;
    g_lead_out_soon = g_lead_out_last >= 0 && NowMs() - g_lead_out_last < kLeadOutBrakeMs;
    g_lead_out_last = NowMs();
    g_lead_out_at = g_link.tick;
    NetplayQueueCommand(command);
    std::fprintf(stderr, "netplay: lead: this copy (%02x, the leader) differs from most of its group at tick %lld: it leaves the group where it stands "
                         "and catches up as an arriver; the rest play on [link tick %lld]\n",
                 (unsigned) CopyBit(g_link.player), (long long) frame, (long long) g_link.tick);
}

// coop-threefaults: the leave is over once this copy is in a lockstep again (EnterLockstep) or on a new link (SumsCatchForget). Player 1 comes back on
// the same link some 30 ticks later and leads again: his ask, kept its 600 ticks, let him judge nothing till they passed (a copy apart then stayed so
// some 10 s), and on a later link for the same tick numbers. The sums heard go with it: they are of the state he gave up, so none is judged late.
// DC_NETPLAY_MUTATE=lead_out_kept (twin): both kept, as before.
void LeadOutDone() {
    if (g_lead_out_at < 0 || NetplayMutated("lead_out_kept")) {
        return;
    }
    g_lead_out_at = -1;
    for (SumsHeard &heard : g_heard) {
        heard = SumsHeard{};
    }
}

// The session's end (SessionForget): the brake free for the next one.
void LeadOutForget() {
    g_lead_out_last = -1;
    g_lead_out_soon = false;
}

// The leader: a tick's verdict once every member's sum of it is weighed (or a later tick's sums came first: by the ones heard): the copies apart
// from the leader's side catch up, each alone; or the leader's side is the one apart (LeadOut). It judged at the first sum that differed, so a
// leader knocked alone named the first copy whose sum came before it heard the rest.
// (coop-v04-roster: at, the tick's Roster kept with its sums: the judge reads its members and leader from it alone)
void Judge(const Roster &at, SumsHeard &h) {
    if (h.judged || h.differ == 0 || !Leads()) {
        return;
    }
    h.judged = true;
    // (a tick another copy led: the group's lowest copy then. 4.5's new leader held the old leader's tick of the hand-over unjudged, judged it
    // once it led, and named the old leader to catch up in the middle of its join back: given up, the link dropped. The copies as the tick was
    // summed: CopiesAt keeps no past, so once the hand-over applied it read the new group for the old tick (job 9064: the new leader judged it);
    // coop-v04-roster: the tick's Roster, CopiesWere's set, which keeps the past)
    if (at.leader() != g_link.player) {
        if (Leads()) {
            // (design A, step 5: Leads() reads the host's group table, the Roster's leader is the same rule from the schedule; said where they
            // differ, so the switch to at.leader() is proven by the sweep's logs)
            std::fprintf(stderr, "netplay: roster: tick %lld's judge by the group table (the copy %02x) is not the roster's leader (%02x; members %02x)\n",
                         (long long) at.tick(), (unsigned) CopyBit(g_link.player), (unsigned) CopyBit(at.leader()), (unsigned) at.bits());
        }
        return;
    }
    if (SayVerdict(at, h, h.own) && !NetplayMutated("lead_kept")) {
        LeadOut(h.frame);
        return;
    }
    if (LeadOutAsked()) {
        return; // (its leave asked: the next leader judges)
    }
    for (const coop::PlayerNum p : coop::Players()) {
        if ((h.differ & CopyBit(p)) != 0) {
            CatchUpOne(at, p);
        }
    }
}

// coop-threefaults: a link's start: the copies the last one named to catch up were out by its ticks; kept, the sums of one back by a new link were
// left out till that link's ticks passed the old one's. And the sums heard in it: a tick of the new link with the number of one of its last eight
// checks was taken for that tick, weighed and said already, or judged with the old link's players (random play: "in sync" never said by player 1's
// copy up to tick 480 of a new link, the old one's last). DC_NETPLAY_MUTATE=sums_heard_kept (twin): those kept, as before.
void SumsCatchForget() {
    g_catching = 0;
    if (!NetplayMutated("sums_heard_kept")) {
        for (SumsHeard &heard : g_heard) {
            heard = SumsHeard{};
        }
    }
    LeadOutDone();
}

void JudgeWhole(const Roster &at, SumsHeard &h) {
    const std::uint8_t members = (std::uint8_t) (at.bits() & ~CopyBit(g_link.player) & ~g_catching);

    if ((h.heard & members) == members) {
        Judge(at, h);
    }
}

// coop-v04-roster (design A): at, the Roster of the sum's tick (its receive's RosterAt): the one membership the judge reads.
void CompareChecksum(const CatchRef &cx, const Roster &at, std::uint32_t theirs, coop::MaybePlayer from) {
    const std::int64_t frame = at.tick();

    g_test_compared = std::max(g_test_compared, frame);
    if (frame <= g_link.resynced_at || g_link.awaiting_sync) {
        return;
    }
    // coop-latepick test hook (DC_NETPLAY_TEST_RESYNC_AT=N, host): on the first compare of tick N or later, once, the host resyncs as a
    // desync's compare does (the same resync tick and path), with no difference between the copies: a test reaches what a resync
    // leaves (a dungeon's floor menu, each player picking there; DCO-134) without an OUT OF SYNC, which a test may not have.
    // (coop-catchupone: =+N / =^N, N ticks after the lockstep first held / last grew back to three copies, as DC_NETPLAY_TEST_DESYNC_AT's: the rows
    // that reached a resync by a desync's knock, which no longer resyncs)
    static const char *const resync_env = TestEnv("DC_NETPLAY_TEST_RESYNC_AT");
    const bool               after_three = resync_env != nullptr && (resync_env[0] == '+' || resync_env[0] == '^');
    const std::int64_t       three = !after_three ? 0 : resync_env[0] == '^' ? g_test_copies_back[3] : g_test_copies_from[3];
    const std::int64_t       resync_at = resync_env == nullptr || three < 0 ? -1 : std::atoll(resync_env + (after_three ? 1 : 0)) + three;

    if (resync_at >= 0 && frame >= resync_at && Leads() && g_link.resync_tick < 0) {
        COOP_LOCAL_FN(test) static bool asked = false;

        if (!asked) {
            asked = true;
            ResyncCause("test: a resync asked (DC_NETPLAY_TEST_RESYNC_AT), as a desync's", "CompareChecksum");
            g_link.resync_tick = g_link.tick + g_link.delay + kResyncLeadTicks;
            std::fprintf(stderr, "netplay: test: resync asked at compare tick %lld: resync at tick %lld\n", (long long) frame, (long long) g_link.resync_tick);
        }
    }

    // LOOSENED CHECK (Jep, coop-pilotfix; Jep's rule: named so): two ticks of the sync check are skipped, J and J+1 of a lockstep
    // that ends in a worlds merge, because the copies are apart there by design until the merge places in J+1. Anything that
    // differs only in those two ticks is not reported; a difference that lasts is still caught at the next checksum tick.
    // coop-pilotfix (cand57's town stayer-merge reds, x-town-stayermenu -SaveChooser and -Retail over, OUT OF SYNC at tick 240
    // 1 run in 6 under load): a worlds merge's catch-up replay and its first lockstep ticks are still apart until the merge
    // (PartnerStep: the partner's state parts the copies until then), and the merge's own placing runs in tick J+1 (365 of
    // 365 merges in the logs of 11-09..11-10: "merged at link tick J+1"). A tick's sum is taken as it starts, so the sums of J
    // and J+1 are two apart states, which differ in every catch-up (the partner stage). The host closes the catch-up at its
    // first even tick with her word within the gap, J some 240 to 250 in these rows, so a J or J+1 on a checksum tick (1 in 5
    // there) reported OUT OF SYNC; any other J compared first at the next, merged. Not compared, as a resync's own tick is
    // not.
    if (g_link.joined_at >= 0 && (frame == g_link.joined_at || frame == g_link.joined_at + 1)) {
        std::fprintf(stderr, "netplay: the lockstep's tick %lld is not compared (J+%lld, the merge not placed yet)\n", (long long) frame,
                     (long long) (frame - g_link.joined_at));
        return;
    }

    // coop-saveload: a resync already set (player 1's load from his menu, which each copy took from its own save folder)
    // replaces both copies' state, so a second before it that differs is no news. DC_NETPLAY_MUTATE=compare_pending: as before.
    if (g_link.resync_tick >= 0 && frame < g_link.resync_tick && !NetplayMutated("compare_pending")) {
        return;
    }

    // coop-catchupone: a copy named to catch up: its sums before it is back in the lockstep are its own game's, not weighed (nor said apart)
    if (from.has() && (g_catching & CopyBit(from.get())) != 0) {
        if (frame <= g_catch_out_at[from.get().slot()] + kChecksumTicks || !at.has(from)) { // (coop-v04-roster: the tick's members; CopiesAt read a tick before the set in force as the set now)
            return;
        }
        g_catching &= (std::uint8_t) ~CopyBit(from.get());
        g_link.desync_tick = g_catching == 0 ? -1 : g_link.desync_tick; // (the status line's "OUT OF SYNC" over once every copy is back)
        std::fprintf(stderr, "netplay: catch-up: the copy %02x is back in the lockstep: its sums weighed again from tick %lld\n", (unsigned) CopyBit(from.get()),
                     (long long) frame);
    }
    // DCO-733 (coop-v04: test_floormenu's three-back-in-town row, 1 run in ~10, and hubload's groups row: OUT OF SYNC on the leader, a copy
    // sent to catch up for nothing): a sum is weighed only from a copy that played in this copy's lockstep at that tick. Only one already named
    // to catch up was kept out above; player 1, alone from tick 102 (07 -> 01, the others a host-less group of their own, relayed), weighed
    // player 3's tick-120 sum of its group's game against its own, and the groups {1,2} and {3,4} that merged at 1121 weighed each other's
    // tick-1080 sums (the set before the merge: CopiesWere). Every leader alike, a host-less group's too (its own set). DC_NETPLAY_MUTATE=
    // sums_outside_lockstep_weighed (twin): weighed, as before.
    if (from.has() && !NetplayMutated("sums_outside_lockstep_weighed")) {
        const std::uint8_t were = at.bits(); // (coop-v04-roster: the Roster of the tick, CopiesWere's set)

        if (!at.empty() && !at.has(from)) {
            if (COOP_LOCAL_FN(log) static std::int64_t said = -1; said != frame) {
                said = frame;
                std::fprintf(stderr, "netplay: tick %lld's sum from the copy %02x not weighed: not in this copy's lockstep then (%02x) [link tick %lld]\n", (long long) frame,
                             (unsigned) CopyBit(from.get()), (unsigned) were, (long long) g_link.tick);
            }
            return;
        }
    }
    const bool weighs = from.has() && !NetplayMutated("desync_resyncs_all");

    for (int i = 0; i < 8; i++) {
        if (g_link.sums_frame[i] != frame) {
            continue;
        }
        SumsHeard &heard = g_heard[i];

        if (heard.frame != frame) {
            heard = SumsHeard{};
            heard.frame = frame;
            heard.at = at;
        }
        if (weighs && (heard.heard & CopyBit(from.get())) != 0) {
            return; // (this player's sum of this tick weighed already: its packets repeat it)
        }
        const bool first = heard.heard == 0; // rosterlint: only the in-sync line is said by a tick's first sum; every member's sum is weighed below

        if (weighs) {
            heard.heard |= CopyBit(from.get());
            heard.of[from.get().slot()] = theirs;
            heard.own = g_link.sums[i];
            for (SumsHeard &older : g_heard) { // (coop-v04-firstthere: a tick whose sums never all came, a member gone: judged by the ones heard)
                // (coop-threefaults: nor one from before a resync, which gave every copy one state: a copy that was apart then is not now)
                if (older.frame >= 0 && older.frame > g_link.resynced_at && older.frame < frame && older.at.has_value()) {
                    Judge(*older.at, older);
                }
            }
        }

        if (g_link.sums[i] == theirs) {
            if (weighs) {
                JudgeWhole(at, heard); // (coop-v04-firstthere: a tick another member differs in, its last sum this one)
            }
            if (weighs && !first) {
                break; // (the tick said in sync once, as before: by its first sum)
            }
            NetplayTestInSync(frame); // coop-fx51b (tests)
            // coop-six wave 4 (4f, tests: DC_NETPLAY_TEST_PARTS_LINE=1): each compare's main parts, alike or not, so a copy that parts later
            // (a star joiner) can be set beside the others' same tick
            // coop-qastop (tests): DC_NETPLAY_SYNC_LOG_EVERY=N says "in sync" every N compares (one each 60 ticks; 10, every
            // 600 ticks, by default): with 1 a check that needs both copies alike after its action has it a second later.
            static const int sync_log_every = std::max(1, TestEnvInt("DC_NETPLAY_SYNC_LOG_EVERY", 10));

            if (++g_link.checked % sync_log_every == 0) {
                std::fprintf(stderr, "netplay: in sync at tick %lld\n", (long long) frame);
            }
        } else if (weighs) {
            // coop-catchupone: the leader judges (its own sum is the group's side: SayVerdict); a member that is not the leader only says it
            heard.differ |= CopyBit(from.get());
            std::fprintf(stderr, "netplay: OUT OF SYNC at tick %lld (ours %08x, theirs %08x: the copy %02x's)\n", (long long) frame, g_link.sums[i], theirs,
                         (unsigned) CopyBit(from.get()));
            if (frame != g_link.desync_tick) {
                g_link.desync_tick = frame;
                std::snprintf(g_link.status, sizeof g_link.status, "OUT OF SYNC at tick %lld", (long long) frame);
                SayPartsAt(cx, i, frame);
            }
            JudgeWhole(at, heard); // (coop-v04-firstthere: once every member's sum is weighed: the leader's own side may be the one apart)
            return;
        } else if (g_link.desync_tick < 0) {
            g_link.desync_tick = frame;
            std::fprintf(stderr, "netplay: OUT OF SYNC at tick %lld (ours %08x, theirs %08x)\n", (long long) frame, g_link.sums[i],
                         theirs);
            std::snprintf(g_link.status, sizeof g_link.status, "OUT OF SYNC at tick %lld", (long long) frame);
            SayPartsAt(cx, i, frame);

            // DC_NETPLAY_MUTATE=desync_resyncs_all (twin, coop-catchupone): the leader sets the tick every copy takes its state at (Resync: all
            // stop, all load the zone again), as before; the joiners hear it in its packets.
            if (Leads() && g_link.resync_tick < 0) {
                char why[160];

                std::snprintf(why, sizeof why, "desync: OUT OF SYNC at tick %lld (ours %08x, theirs %08x)", (long long) frame, g_link.sums[i], theirs);
                ResyncCause(why, "CompareChecksums");
                g_link.resync_tick = g_link.tick + g_link.delay + kResyncLeadTicks;
                std::fprintf(stderr, "netplay: resync at tick %lld\n", (long long) g_link.resync_tick);
            }

            std::snprintf(g_link.status, sizeof g_link.status, "OUT OF SYNC at tick %lld: resyncing", (long long) frame);
        }

        if (!weighs) {
            g_link.sums_frame[i] = -1;
        }
    }
}

// coop-snapshot (tests): the round trip's checksum, Checksum() itself; with DC_SNAPSHOT_TRIP_PARTS=1 one line of what it
// holds each call (the take, each tick of both passes, the restore's check), so the two passes' lines at one tick name
// the part that reads state outside the snapshot's set.
std::uint32_t TripChecksum() {
    static const bool   parts = TestEnvOn("DC_SNAPSHOT_TRIP_PARTS");
    const std::uint32_t sum = Checksum();

    if (parts) {
        const Parts &p = g_parts;

        // The floor trip's one-tick parting in ref_off (2026-10-24): the move's inputs at the tick.
        std::fprintf(stderr, "trip-inputs tick %lld refoff (%.3f %.3f %.3f) lx %.3f pad on %04x down %04x routed %04x/%04x stick %d %d prev %04x\n",
                     (long long) g_link.tick, ref_off[0], ref_off[1], ref_off[2], inputH1, GamePad.GetPadOn(), GamePad.GetPadDown(),
                     g_link.synced[0].buttons, g_link.synced[1].buttons, (int) g_link.synced[0].left_x, (int) g_link.synced[0].left_y,
                     g_link.previous[0].buttons);

        std::fprintf(stderr,
                     "trip-parts tick %lld sum %08x rand %08x task %d cam %.4f cam2 %.4f view %08x player (%.3f %.3f %.3f) partner (%.3f %.3f %.3f) "
                     "monsters %08x hits %08x stages %08x %08x %08x status %08x pchara %d pdown %d pchoice %d geo2 %d bag %08x panel %d lock %d "
                     "menus %08x floor %08x shots %08x save %08x\n",
                     (long long) g_link.tick, sum, p.rand, p.task, p.camera, p.camera2, p.view, p.player[0], p.player[1], p.player[2], p.partner[0],
                     p.partner[1], p.partner[2], p.monsters, p.hits, p.stages[0], p.stages[1], p.stages[2], p.status, p.partner_chara,
                     p.partner_down, p.partner_choice, (int) p.georama_two, p.p2_bag, (int) p.combat_panel, p.combat_lock, p.menus, p.floor, p.shots,
                     p.save);
    }
    return sum;
}

// coop-p2absent: test hook (DC_NETPLAY_TICK_TRACE=N): one line a tick of what the checksum holds, so two copies' logs
// diff to the first tick they part. `kind` marks a catch-up's recorded or replayed tick (coop-p1follows).
void TickTrace(std::int64_t tick, const char *kind) {
    Checksum();
    CoopPartnerCameraTrace((long long) tick);
    std::printf("netplay-tick %lld:%s rand %08x player (%.3f %.3f) partner (%.3f %.3f) monsters %08x status %08x floor %08x shots %08x hp %d next %d save %08x town mode %d clock %.4f view %08x swing %d pframe %08x\n",
                (long long) tick, kind, g_parts.rand, g_parts.player[0], g_parts.player[2], g_parts.partner[0], g_parts.partner[2], g_parts.monsters,
                g_parts.status, g_parts.floor, g_parts.shots, UserStatus != nullptr ? (int) UserStatus->hp[0] : -1,
                UserStatus != nullptr ? (int) UserStatus->next_hp[0] : -1, g_parts.save, mode == GAME_MODE_EDIT ? (int) ::GameMode : -1,
                SaveData != nullptr ? SaveData->GetNowTime() : -1.0f, // coop-stable1: the town's clock too (the post-resync desync)
                g_parts.view, // coop-repinfix1: the view (a resync's town event draws from its own camera on its first ticks)
                EdMoveCharaRotCount, // coop-repinfix1: the town walk's camera swing (test_leave_1031_town_swing reads it a tick)
                g_parts.partner_frame_sum); // cand1112d: her frame's place and turn as summed (x-p2-lockpress -FrameSum reads the first tick apart)
    // What the player's hit check reads beside the hits (BtCheckDamageProc): recoil, invincibility, action, member. (coop-onepath S3: the game's
    // pad, then this copy's own player's lane: routed[0] on the host, its own joiner lane elsewhere; it was port 1, player 2's)
    const InputPadState &own_lane = g_link.routed[g_link.player.has() ? g_link.player.get().slot() : 0];
    std::printf("netplay-tick %lld:   act recoil %d inv %d action %d chara %d task %d mode %d pads %04x %d %d / %04x %d %d\n", (long long) tick,
                (int) BtActStatus.recoil_frames, (int) BtActStatus.invincible_frames, (int) BtActStatus.action_on,
                UserStatus != nullptr ? (int) UserStatus->cur_chara : -1, (int) gameTask, (int) BtGameModeFlag, g_link.routed[0].buttons,
                g_link.routed[0].left_x, g_link.routed[0].left_y, own_lane.buttons, own_lane.left_x, own_lane.left_y);
    if (NowColData != nullptr) {
        for (int i = 0; i < 96; i++) {
            if (NowColData->active[i] != 0) {
                const COLLISION_HIT &hit = NowColData->hit[i];

                std::printf("netplay-tick %lld:   hit%d active %d (%.3f %.3f %.3f) dmg %d r %.2f life %d mask %d kind %d mon %d own %d atk %d phase %d\n",
                            (long long) tick, i, (int) NowColData->active[i], hit.pos[0], hit.pos[1], hit.pos[2], (int) hit.damage, hit.radius,
                            (int) hit.life, (int) hit.target_mask, (int) hit.kind, (int) hit.monster_no, (int) hit.owner, (int) hit.attack_no,
                            (int) hit.phase);
            }
        }
    }
    if (NowMonstorUnit != nullptr && BtAllDrawFlag != 0) {
        for (int i = 0; i < 16; i++) {
            const MONSTOR &monster = NowMonstorUnit->monster[i];
            float          position[4] = {};

            if (monster.state != 0) {
                NowMonstorUnit->chara[i][0].GetPosition(position);
                std::printf("netplay-tick %lld:   m%d state %d hp %d (%.3f %.3f) target %d\n", (long long) tick, i, (int) monster.state,
                            (int) monster.hp, position[0], position[2], CoopMonsterTarget(i));
            }
        }
    }
    std::fflush(stdout);
}

// coop-six (tests: the no-behaviour-change proof of the six-player waves): DC_NETPLAY_SUM_LOG=<folder> writes every lockstep checksum
// this copy takes, one "tick sum stages" line each, to <folder>\<pid>.txt, whose first line is this copy's working folder (the
// harness's run and copy), so the same seed on two builds can be compared sum by sum. Off unless set; reads nothing the game keeps.
void SumLog(std::int64_t tick, std::uint32_t sum) {
    static const char *dir = std::getenv("DC_NETPLAY_SUM_LOG");
    COOP_LOCAL_FN(log) static std::FILE  *file = nullptr;
    COOP_LOCAL_FN(log) static bool        tried = false;

    if (dir == nullptr || *dir == 0) {
        return;
    }
    if (!tried) {
        tried = true;
        std::error_code    ec;
        const std::string  path = std::string(dir) + "/" + std::to_string((unsigned long) SDL_GetCurrentThreadID()) + "-" +
                                 std::to_string((long long) std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt";
        file = std::fopen(path.c_str(), "w");
        if (file != nullptr) {
            std::fprintf(file, "%s\n", std::filesystem::current_path(ec).string().c_str());
        }
    }
    if (file != nullptr) {
        std::fprintf(file, "%lld %08x %08x %08x %08x\n", (long long) tick, sum, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2]);
        std::fflush(file);
    }
}
} // namespace netplay_internal
