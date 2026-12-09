#include "coop/game_ns.hpp"
#include "coop/coop_logq.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <io.h>
#  include <windows.h>
#else
#  include <unistd.h>
#endif

// coop-loghitch: this copy's log queue and its writer thread (coop_logq.hpp).
namespace {

constexpr std::size_t kQueueBytes = 8u << 20; // ~80 s of the old per-frame split lines; a debug run's lines are far fewer

struct LogQueue {
    std::mutex              lock;
    std::condition_variable wake;    // the writer: lines queued, or a sync
    std::condition_variable written; // CoopLogSync: the writer wrote up to `done`
    std::mutex              out;     // held through a batch's writes, taken under `lock`: batches reach the file in queue order
    std::string             pending; // records: the stream's fd (1 byte), the size (4), the bytes
    std::string             batch;   // the writer's (swapped with pending: no allocation once both have grown)
    std::uint64_t           queued = 0; // bytes queued since the start
    std::uint64_t           done = 0;   // of them, written (or dropped)
    std::uint64_t           dropped = 0;  // lines dropped on a full queue, not yet said
    bool                    direct = false; // CoopLogSync: every line at once, on its caller's thread
    std::thread::id         writer;
};

// The writes into the files themselves. DC_QA_LOG_STALL_MS=N (a test's: the class of Jep's 12-09 hitches, a log file's write held
// by the disk or a scanner): a write 2 s or more after the last held one is held N ms more, whichever thread makes it.
void FileWrite(int fd, const char *data, std::size_t size) {
    COOP_LOCAL_FN(log) static const int stall_ms = [] {
        const char *v = std::getenv("DC_QA_LOG_STALL_MS");
        return v != nullptr ? std::atoi(v) : 0;
    }();
    if (stall_ms > 0) {
        COOP_LOCAL_FN(log) static std::atomic<std::int64_t> last{0};
        const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::int64_t       was = last.load();
        if (now - was >= 2000 && last.compare_exchange_strong(was, now)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(stall_ms));
        }
    }
    while (size > 0) {
        const unsigned piece = static_cast<unsigned>(size < (1u << 30) ? size : (1u << 30));
#if defined(_WIN32)
        const int put = _write(fd, data, piece); // (the stream's own text mode: \r\n as fwrite wrote it)
#else
        const int put = static_cast<int>(::write(fd, data, piece));
#endif
        if (put <= 0) {
            return; // (no file behind the stream: a player's copy started with no log)
        }
        data += put;
        size -= static_cast<std::size_t>(put);
    }
}

// DC_COOP_MUTATE=log_direct (the loghitch row's twin): each line written on its caller's thread, as before.
bool Direct() {
    COOP_LOCAL_FN(log) static const bool on = [] {
        const char *list = std::getenv("DC_COOP_MUTATE");
        return list != nullptr && std::strstr(list, "log_direct") != nullptr;
    }();
    return on;
}

// A batch's records, each in a write of its own as its caller made it (coop-loghitch landing 12-09: records joined into one write
// were cut by the UCRT's text mode at any byte, and the other processes that share the file (a one-PC game's seats, the split window)
// wrote between the pieces, mid-line: one write a line, as before the queue, keeps each line whole).
void WriteBatch(const std::string &batch) {
    for (std::size_t at = 0; at + 5 <= batch.size();) {
        std::uint32_t size = 0;
        std::memcpy(&size, batch.data() + at + 1, 4);
        FileWrite(static_cast<unsigned char>(batch[at]), batch.data() + at + 5, size);
        at += 5 + size;
    }
}

void Written(LogQueue *q, std::uint64_t upto) {
    {
        std::lock_guard<std::mutex> hold(q->lock);
        q->done = std::max(q->done, upto);
    }
    q->written.notify_all();
}

// What is queued now, written on the caller's thread, after any batch the writer holds (CoopLogSettle, CoopLogSync).
void DrainHere(LogQueue *q) {
    std::string                  mine;
    std::unique_lock<std::mutex> hold(q->lock);
    if (q->pending.empty() && q->done >= q->queued) {
        return; // (all written already: no lock on the file's writes)
    }
    mine.swap(q->pending);
    const std::uint64_t          upto = q->queued;
    std::unique_lock<std::mutex> out(q->out);
    hold.unlock();
    WriteBatch(mine);
    out.unlock();
    Written(q, upto);
}

void WriterLoop(LogQueue *q) {
    for (;;) {
        std::uint64_t                upto = 0;
        std::uint64_t                dropped = 0;
        std::unique_lock<std::mutex> hold(q->lock);
        q->wake.wait(hold, [q] { return !q->pending.empty() || q->dropped != 0; });
        q->batch.clear();
        q->batch.swap(q->pending);
        upto = q->queued;
        dropped = q->dropped;
        q->dropped = 0;
        std::unique_lock<std::mutex> out(q->out);
        hold.unlock();
        WriteBatch(q->batch);
        if (dropped != 0) {
            char said[96];
            const int n = std::snprintf(said, sizeof said, "log: %llu lines dropped (the log's queue was full)\n", static_cast<unsigned long long>(dropped));
            FileWrite(2, said, static_cast<std::size_t>(n));
        }
        out.unlock();
        Written(q, upto);
    }
}

#if defined(_WIN32)
LPTOP_LEVEL_EXCEPTION_FILTER g_crash_before = nullptr;
COOP_LOCAL(g_crash_before, "this copy's log queue");

// A crash: what is queued reaches the file before the process ends (the filter before this one, if any, then runs).
LONG WINAPI CrashFlush(EXCEPTION_POINTERS *info) {
    CoopLogSync();
    return g_crash_before != nullptr ? g_crash_before(info) : EXCEPTION_CONTINUE_SEARCH;
}
#endif

// The queue, made with its writer on the first line (before main: the config loader's), never freed (a line written in the exit's
// last destructors still finds it).
LogQueue *Queue() {
    COOP_LOCAL_FN(log) static LogQueue *const q = [] {
        auto *made = new LogQueue;
        made->pending.reserve(1u << 20);
        made->batch.reserve(1u << 20);
        std::thread writer(WriterLoop, made);
        made->writer = writer.get_id();
        writer.detach();
        std::atexit(CoopLogSync);
#if defined(_WIN32)
        g_crash_before = SetUnhandledExceptionFilter(CrashFlush);
#endif
        return made;
    }();
    return q;
}

} // namespace

void CoopLogWrite(std::FILE *stream, const char *data, std::size_t size) {
    if (size == 0) {
        return;
    }
    if (stream != stdout && stream != stderr) {
        std::fwrite(data, 1, size, stream);
        return;
    }
#if defined(_WIN32)
    const int fd = _fileno(stream);
#else
    const int fd = fileno(stream);
#endif
    if (Direct()) {
        FileWrite(fd, data, size);
        return;
    }
    LogQueue *q = Queue();
    bool      direct = false;
    {
        std::lock_guard<std::mutex> hold(q->lock);
        direct = q->direct;
        if (!direct) {
            if (fd < 0 || fd > 255 || size > 0xFFFFFFFFu || q->pending.size() + size + 5 > kQueueBytes) {
                q->dropped++;
                q->queued += size;
            } else {
                const auto          byte = static_cast<char>(fd);
                const std::uint32_t n = static_cast<std::uint32_t>(size);
                q->pending.push_back(byte);
                q->pending.append(reinterpret_cast<const char *>(&n), 4);
                q->pending.append(data, size);
                q->queued += size;
            }
        }
    }
    if (direct) {
        FileWrite(fd, data, size);
        return;
    }
    q->wake.notify_one();
}

void CoopLogSettle() {
    if (Direct()) {
        return;
    }
    LogQueue *q = Queue();
    if (std::this_thread::get_id() == q->writer) {
        return;
    }
    // (12-09 landing: the caller writes what is left itself, never waits for the writer thread to be scheduled: a test copy reads
    // its own log back every frame, and a wait on a busy PC cost its frames)
    DrainHere(q);
}

void CoopLogSync() {
    if (Direct()) {
        return;
    }
    LogQueue *q = Queue();
    if (std::this_thread::get_id() == q->writer) {
        return; // (a crash in the writer itself: what it holds is lost, the rest stays queued)
    }
    DrainHere(q);
    std::lock_guard<std::mutex> hold(q->lock);
    q->direct = true;
}
