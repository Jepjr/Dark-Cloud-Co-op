#pragma once

#include <filesystem>
#include <memory>
#include <string>

// A save that fails leaves the older one whole (coop-savefail-older, Jep 12-24). A save is several files (save.dat, quests.json,
// coop-p2.dat, coop-bags.json, coop-party.dat); written over the old ones one by one, a failure half way left the new game beside the old bags.
// They are written into <slot>/new-save instead, and moved over the old ones once every one is there and every old one can be replaced.
//   - A failure before the first move touches nothing of the old save; at a later one, the files moved so far are put back.
//   - Reading, listing or deleting a slot never moves a file. A crash before the first move leaves the old save, one after the last the new one;
//     between the two the slot is part old, part new, and stays so until a save there succeeds. Hence nothing but the moves is done there,
//     and a file that is the same in both saves is not moved. In a new slot save.dat goes last: nothing is offered before it is whole.
//   - What a crash left in new-save is never read, and the next save there clears it; if it cannot be cleared, new-save-2 or -3 is used.
//   - One copy of the game at a time writes or clears a slot's new-save: it holds <slot>/save.lock open, which the system lets go when that
//     copy ends or dies. Another waits a quarter of a second for it, then fails without touching anything.
// DC_COOP_MUTATE=save_slot_direct (twin): straight into the slot, as before.

namespace dc::save {

class SaveSlotStage {
public:
    explicit SaveSlotStage(std::filesystem::path slot); // the slot's folder is there already
    ~SaveSlotStage();                                   // what is left in the stage is thrown away
    SaveSlotStage(const SaveSlotStage &) = delete;
    SaveSlotStage &operator=(const SaveSlotStage &) = delete;

    bool Ready() const { return ready_; }                                // false: nothing can be written
    const std::filesystem::path &Directory() const { return directory_; } // where the save's files go
    // Every file written: they become the slot's. replace false (a new save): not over a save.dat that came there meanwhile.
    bool SwapIn(bool replace);

private:
    std::filesystem::path slot_;
    std::filesystem::path directory_;
    std::shared_ptr<void> lock_; // the slot's, as long as this lives
    bool                  ready_ = false;
};

// With the slot's delete: a cut-off save's leftovers.
void SaveSlotStageClear(const std::filesystem::path &slot);

// The slot a save's files are written for: directory's own, or the one it stages.
std::filesystem::path SaveSlotOf(const std::filesystem::path &directory);

// The save written into directory has no file of that name: the slot's old one goes, with the swap when directory is a stage.
bool SaveSlotLeaveOut(const std::filesystem::path &directory, const std::string &name);

} // namespace dc::save
