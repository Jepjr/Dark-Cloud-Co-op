#include "slot_stage.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <optional>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "coop/game_ns.hpp"
#include "coop/coop_inventory.hpp" // CoopSaveSlotDirect
#include "platform/files.hpp"
#include "platform/paths.hpp" // (PathsDisplay: path::string() throws for a name outside the Windows code page)

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h> // (last: its macros must not reach the game's headers)
#endif

namespace dc::save {

namespace fs = std::filesystem;

namespace {

constexpr const char      *kStages[] = {"new-save", "new-save-2", "new-save-3"};
constexpr const char      *kGame = "save.dat";
constexpr std::string_view kGone = ".gone";     // (in the stage: <name>.gone, the new save has no <name>)
constexpr std::size_t      kMaxFile = 1u << 24; // (far more than any of them)
constexpr auto             kWait = std::chrono::milliseconds(250); // (for another copy, or a scanner, to let go of a file)

// An error is no answer: neither type.
bool Is(const fs::path &path, fs::file_type type) {
    std::error_code error;
    return fs::symlink_status(path, error).type() == type;
}

// One copy of the game at a time on a slot's stage. The system closes the file when its owner dies, so no stale lock is ever left.
std::shared_ptr<void> LockSlot(const fs::path &slot) {
#ifdef _WIN32
    const auto until = std::chrono::steady_clock::now() + kWait;
    DWORD      why = 0;

    do {
        const HANDLE file = CreateFileW((slot / "save.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                        FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            return std::shared_ptr<void>(file, [](void *held) { CloseHandle(held); });
        }
        why = GetLastError();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while ((why == ERROR_SHARING_VIOLATION || why == ERROR_ACCESS_DENIED) && std::chrono::steady_clock::now() < until);
    std::fprintf(stderr, "coop-save: %s is not to be had (error %lu; %d: another copy of the game is at it)\n", PathsDisplay(slot / "save.lock").c_str(),
                 (unsigned long) why, (int) ERROR_SHARING_VIOLATION);
    return nullptr;
#else
    return std::make_shared<int>(0); // (this build ships for Windows alone)
#endif
}

// A file's bytes. nullopt: there, but not readable now. A file that is not there: there false.
std::optional<std::string> Read(const fs::path &file, bool &there) {
    std::error_code error;

    there = !Is(file, fs::file_type::not_found);
    if (!there) {
        return std::string();
    }
    const std::uintmax_t size = fs::file_size(file, error);
    if (error || size > kMaxFile) {
        return std::nullopt;
    }
    std::string bytes((std::size_t) size, '\0');
    if (FilesRead(file, bytes.data(), bytes.size()) != bytes.size()) {
        return std::nullopt;
    }
    return bytes;
}

struct Entry {
    std::string name;
    fs::path    from, to;
    bool        was = false, is = false; // in the old save, in the new one
    std::string old_bytes;
};

// False: a move over it, or its removal, would fail.
bool Replaceable(const fs::path &file) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(file.c_str());

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    if ((attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY)) != 0) {
        return false;
    }
    const auto until = std::chrono::steady_clock::now() + kWait;
    HANDLE     open;

    // (0: no other handle at all, a move over a shared one fails too; a scanner's is waited out)
    while ((open = CreateFileW(file.c_str(), DELETE, 0, nullptr, OPEN_EXISTING, 0, nullptr)) == INVALID_HANDLE_VALUE) {
        if (std::chrono::steady_clock::now() >= until) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CloseHandle(open);
#endif
    return true;
}

// (No write-through, for the time: the new bytes are on the disk already.)
bool Put(const Entry &entry) {
#ifdef _WIN32
    return entry.is ? MoveFileExW(entry.from.c_str(), entry.to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0 : DeleteFileW(entry.to.c_str()) != 0;
#else
    std::error_code error;
    entry.is ? fs::rename(entry.from, entry.to, error) : (void) fs::remove(entry.to, error);
    return !error;
#endif
}

bool PutBack(const Entry &entry) {
    const auto      until = std::chrono::steady_clock::now() + kWait;
    std::error_code error;

    while (true) {
        if (entry.was) {
            if (FilesWrite(entry.to, entry.old_bytes.data(), entry.old_bytes.size(), true) == FilesResult::kWritten) {
                return true;
            }
        } else if (fs::remove(entry.to, error); !error) {
            return true;
        }
        if (std::chrono::steady_clock::now() >= until) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5)); // (a scanner at the file just moved)
    }
}

// Files only, and the folder once it is empty: anything else put in there by hand stays. True: the folder is gone.
bool Clear(const fs::path &stage) {
    std::error_code       error;
    std::vector<fs::path> files;

    if (!Is(stage, fs::file_type::directory)) {
        return Is(stage, fs::file_type::not_found);
    }
    for (fs::directory_iterator entry(stage, error), end; !error && entry != end; entry.increment(error)) {
        if (Is(entry->path(), fs::file_type::regular)) {
            files.push_back(entry->path());
        }
    }
    for (const fs::path &file : files) {
        fs::remove(file, error);
    }
    fs::remove(stage, error);
    return !error;
}

} // namespace

SaveSlotStage::SaveSlotStage(fs::path slot) : slot_(std::move(slot)), directory_(slot_) {
    if (CoopSaveSlotDirect()) {
        directory_ = slot_;
        ready_ = true;
        return;
    }
    std::error_code error;

    lock_ = LockSlot(slot_);
    for (const char *name : kStages) { // (the first that can be cleared of what a cut-off save left)
        directory_ = slot_ / name;
        ready_ = lock_ && Clear(directory_) && fs::create_directory(directory_, error);
        if (ready_) {
            break;
        }
    }
    if (!ready_) {
        std::fprintf(stderr, "coop-save: no new save can be written in %s\n", PathsDisplay(slot_).c_str());
    }
}

SaveSlotStage::~SaveSlotStage() {
    if (ready_ && directory_ != slot_) {
        Clear(directory_);
    }
}

bool SaveSlotStage::SwapIn(bool replace) {
    if (!ready_) {
        return false;
    }
    if (directory_ == slot_) {
        std::fprintf(stderr, "coop-save: the save is whole in its slot\n");
        return true;
    }
    if (!replace && !Is(slot_ / kGame, fs::file_type::not_found)) {
        return false;
    }
    std::error_code    error;
    std::vector<Entry> entries;

    for (fs::directory_iterator file(directory_, error), end; !error && file != end; file.increment(error)) {
        const bool        gone = file->path().extension() == kGone;
        const std::string name = (gone ? file->path().stem() : file->path().filename()).string();
        entries.push_back({name, file->path(), slot_ / name, false, !gone, ""});
    }
    if (error || std::ranges::none_of(entries, [](const Entry &entry) { return entry.name == kGame && entry.is; })) {
        return false;
    }
    for (Entry &entry : entries) {
        bool there = false;

        const std::optional<std::string> old_bytes = Read(entry.to, entry.was);
        const std::optional<std::string> new_bytes = Read(entry.from, there);
        if (!new_bytes || !there) {
            return false;
        }
        if (old_bytes && (entry.is ? entry.was && *new_bytes == *old_bytes : !entry.was)) {
            entry.name.clear(); // (the same in both saves: no move, so it need not be replaceable)
            continue;
        }
        if (!old_bytes || !Replaceable(entry.to)) {
            std::fprintf(stderr, "coop-save: %s cannot be replaced: the older save stays\n", PathsDisplay(entry.to).c_str());
            return false;
        }
        entry.old_bytes = *old_bytes;
    }
    std::erase_if(entries, [](const Entry &entry) { return entry.name.empty(); });
    // Over an old save, save.dat first: the largest, and until its move is done the slot is the old save's. Then the friends' bags, by name.
    // In a slot with no save.dat it goes last: no list offers the slot before it is there.
    std::ranges::sort(entries, {}, [](const Entry &entry) { return std::pair(entry.name != kGame ? 1 : entry.was ? 0 : 2, entry.name); });

    std::size_t done = 0;

    while (done < entries.size() && Put(entries[done])) { // (from the first to the last of these a crash mixes the slot: nothing else in here)
        ++done;
    }
    if (done == entries.size()) {
        std::fprintf(stderr, "coop-save: the save is whole in its slot\n");
        return true;
    }
    std::fprintf(stderr, "coop-save: %s could not be replaced: the older save is put back\n", PathsDisplay(entries[done].to).c_str());
    while (done-- > 0) {
        if (!PutBack(entries[done])) {
            std::fprintf(stderr, "coop-save: %s could NOT be put back: the slot is part old, part new\n", PathsDisplay(entries[done].to).c_str());
        }
    }
    return false;
}

void SaveSlotStageClear(const fs::path &slot) {
    if (std::ranges::all_of(kStages, [&](const char *name) { return Is(slot / name, fs::file_type::not_found); })) {
        return;
    }
    if (const std::shared_ptr<void> lock = LockSlot(slot)) {
        for (const char *name : kStages) {
            Clear(slot / name);
        }
    }
}

fs::path SaveSlotOf(const fs::path &directory) {
    return std::ranges::any_of(kStages, [&](const char *name) { return directory.filename() == name; }) ? directory.parent_path() : directory;
}

bool SaveSlotLeaveOut(const fs::path &directory, const std::string &name) {
    if (SaveSlotOf(directory) != directory) {
        return FilesWrite(directory / (name + std::string(kGone)), "gone\n", 5, true) == FilesResult::kWritten;
    }
    std::error_code error;

    fs::remove(directory / name, error);
    return !error;
}

} // namespace dc::save
