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
#include <vector>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <fcntl.h>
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
    // coop-lobbyflake: a thread's line not ended yet (a printf in parts, a fputc a character), queued once its newline comes
    struct Partial {
        std::thread::id who;
        int             fd = 0;
        std::string     text;
    };
    std::vector<Partial> partials;
};

constexpr std::size_t kPartialBytes = 64u << 10; // a line not ended by then is queued as it is (a stream of characters with no newline)

#if defined(_WIN32)
// The fd's mode, read once (fds 0-2; another each time): 1 ANSI text (\n written as \r\n), 0 binary, 2 a wide text mode (the CRT's
// own _write, which converts it).
int FdMode(int fd) {
    COOP_LOCAL_FN(log) static std::mutex lock;
    COOP_LOCAL_FN(log) static int        known[3] = {-1, -1, -1};
    std::lock_guard<std::mutex>          hold(lock);
    if (fd >= 0 && fd <= 2 && known[fd] >= 0) {
        return known[fd];
    }
    const int was = _setmode(fd, _O_BINARY);
    if (was != -1) {
        _setmode(fd, was);
    }
    const int mode = was == -1 ? 2 : (was & (_O_WTEXT | _O_U16TEXT | _O_U8TEXT)) != 0 ? 2 : (was & _O_TEXT) != 0 ? 1 : 0;
    if (fd >= 0 && fd <= 2) {
        known[fd] = mode;
    }
    return mode;
}
#endif

// The writes into the files themselves. DC_QA_LOG_STALL_MS=N (a test's: the class of Jep's 12-09 hitches, a log file's write held
// by the disk or a scanner): a write 2 s or more after the last held one is held N ms more, whichever thread makes it.
void FileWrite(int fd, const char *data, std::size_t size) {
    COOP_LOCAL_FN(log) static const int stall_ms = [] {
        const char *v = std::getenv("DC_QA_LOG_STALL_MS");
        return v != nullptr ? std::atoi(v) : 0;
    }();
    if (stall_ms > 0) {
        COOP_LOCAL_FN(log) static std::atomic<std::int64_t> lasts[2]; // (the log's two streams, and the files beside it: each held in its turn)
        std::atomic<std::int64_t> &last = lasts[fd > 2 ? 1 : 0];
        const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::int64_t       was = last.load();
        if (now - was >= 2000 && last.compare_exchange_strong(was, now)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(stall_ms));
        }
    }
#if defined(_WIN32)
    // coop-lobbyflake (the in-game lobby's split row 12-09: a line's newline landed two lines later, other lines between): the CRT's
    // _write in text mode cuts a write into 5 KB WriteFile calls, and the file is shared with other processes (the split window's
    // owner, a one-PC game's seats): one WriteFile a record, its text-mode newlines made here, keeps each record whole in the file.
    if (!CoopLogPieces()) {
        const intptr_t os = _get_osfhandle(fd);
        const HANDLE   file = reinterpret_cast<HANDLE>(os);
        const int      mode = os == -1 || os == -2 ? 2 : FdMode(fd);
        if (mode != 2 && GetFileType(file) != FILE_TYPE_CHAR) {
            std::string crlf;
            if (mode == 1) {
                crlf.reserve(size + size / 16 + 16);
                for (std::size_t i = 0; i < size; i++) {
                    if (data[i] == '\n') {
                        crlf.push_back('\r');
                    }
                    crlf.push_back(data[i]);
                }
                data = crlf.data();
                size = crlf.size();
            }
            while (size > 0) {
                DWORD put = 0;
                if (!WriteFile(file, data, static_cast<DWORD>(size < (1u << 30) ? size : (1u << 30)), &put, nullptr) || put == 0) {
                    return;
                }
                data += put;
                size -= put;
            }
            return;
        }
    }
#endif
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

// A record into the queue: head then data, one write when written (a full queue drops it, counted).
void Push(LogQueue *q, int fd, const char *head, std::size_t head_size, const char *data, std::size_t size) {
    const std::size_t all = head_size + size;
    if (all == 0) {
        return;
    }
    if (fd < 0 || fd > 255 || all > 0xFFFFFFFFu || q->pending.size() + all + 5 > kQueueBytes) {
        q->dropped++;
    } else {
        const std::uint32_t n = static_cast<std::uint32_t>(all);
        q->pending.push_back(static_cast<char>(fd));
        q->pending.append(reinterpret_cast<const char *>(&n), 4);
        q->pending.append(head, head_size);
        q->pending.append(data, size);
    }
    q->queued += all;
}

// Every thread's line not ended yet, queued as it is (the exit, a crash: nothing more will end it).
void PushPartials(LogQueue *q) {
    for (LogQueue::Partial &p : q->partials) {
        Push(q, p.fd, p.text.data(), p.text.size(), nullptr, 0);
    }
    q->partials.clear();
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
        // coop-lobbyflake test hook DC_QA_LOG_HOLD_FROM=<text>: once a line with that text is queued, this thread writes nothing more
        // (a disk that never comes back): what is left reaches the file only as the process ends (CoopLogSync), or never.
        COOP_LOCAL_FN(log) static const char *const hold_from = std::getenv("DC_QA_LOG_HOLD_FROM");
        if (hold_from != nullptr && *hold_from != '\0' && q->batch.find(hold_from) != std::string::npos) {
            static const char said[] = "log: test: the log's thread writes nothing from here (DC_QA_LOG_HOLD_FROM)\n";
            std::string       held;
            const std::uint32_t n = sizeof said - 1;
            held.push_back(static_cast<char>(2));
            held.append(reinterpret_cast<const char *>(&n), 4);
            held.append(said, n);
            q->pending = held + q->batch + q->pending;
            q->queued += n;
            return;
        }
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
        if (!direct && CoopLogPieces()) {
            Push(q, fd, nullptr, 0, data, size); // (the twin: each write a record, as it came)
        } else if (!direct) {
            // coop-lobbyflake: whole lines only. What follows this write's last newline waits for this thread's next write on the
            // stream (a printf in two parts, a fputc a character) and goes with it: another thread's or process's line never lands
            // inside one of this thread's.
            const std::thread::id me = std::this_thread::get_id();
            auto                  mine = std::find_if(q->partials.begin(), q->partials.end(),
                                                      [&](const LogQueue::Partial &p) { return p.who == me && p.fd == fd; });
            std::size_t           ended = size;
            while (ended > 0 && data[ended - 1] != '\n') {
                ended--;
            }
            if (ended > 0) {
                if (mine != q->partials.end()) {
                    Push(q, fd, mine->text.data(), mine->text.size(), data, ended);
                    mine->text.clear();
                } else {
                    Push(q, fd, nullptr, 0, data, ended);
                }
            }
            if (ended < size) {
                if (mine == q->partials.end()) {
                    q->partials.push_back({me, fd, {}});
                    mine = q->partials.end() - 1;
                }
                mine->text.append(data + ended, size - ended);
                if (mine->text.size() >= kPartialBytes) {
                    Push(q, fd, mine->text.data(), mine->text.size(), nullptr, 0);
                    mine->text.clear();
                }
            }
            if (mine != q->partials.end() && mine->text.empty()) {
                q->partials.erase(mine);
            }
        }
    }
    if (direct) {
        FileWrite(fd, data, size);
        return;
    }
    q->wake.notify_one();
}

void CoopLogFileWrite(std::FILE *file, const char *data, std::size_t size, bool now) {
#if defined(_WIN32)
    const int fd = _fileno(file);
#else
    const int fd = fileno(file);
#endif
    bool direct = now || Direct();
    if (!direct) {
        LogQueue                   *q = Queue();
        std::lock_guard<std::mutex> hold(q->lock);
        direct = q->direct;
        if (!direct) {
            Push(q, fd, nullptr, 0, data, size);
            q->wake.notify_one();
        }
    }
    if (direct) {
        FileWrite(fd, data, size);
    }
}

void CoopLogFileClose(std::FILE *file) {
    CoopLogSettle();
    std::fclose(file);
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
    {
        std::lock_guard<std::mutex> hold(q->lock);
        PushPartials(q);
    }
    DrainHere(q);
    std::lock_guard<std::mutex> hold(q->lock);
    q->direct = true;
}

bool CoopLogPieces() {
    COOP_LOCAL_FN(log) static const bool on = [] {
        const char *list = std::getenv("DC_COOP_MUTATE");
        return list != nullptr && std::strstr(list, "log_pieces") != nullptr;
    }();
    return on;
}

void CoopLogRace(const char *key, int role) {
#if defined(_WIN32)
    const char *v = std::getenv("DC_QA_LOG_RACE");
    const int   ms = v != nullptr ? std::atoi(v) : 0;
    if (ms <= 0 || key == nullptr || (role != 0 && role != 1)) {
        return;
    }
    const std::string name = std::string("Local\\dc_lograce_") + key + "_";
    std::thread([ms, role, name] {
        const char *who = role == 0 ? "view0" : "owner";
        HANDLE      mine = CreateEventA(nullptr, TRUE, FALSE, (name + std::to_string(role)).c_str());
        HANDLE      other = CreateEventA(nullptr, TRUE, FALSE, (name + std::to_string(1 - role)).c_str()); // (kept open: the other's)
        if (mine != nullptr) {
            SetEvent(mine);
        }
        const unsigned long pid = GetCurrentProcessId();
        const auto          from = std::chrono::steady_clock::now();
        int                 round = 0;
        int                 both_at = -1;
        char                line[160];
        for (; std::chrono::steady_clock::now() - from < std::chrono::milliseconds(ms); round++) {
            if (both_at < 0 && other != nullptr && WaitForSingleObject(other, 0) == WAIT_OBJECT_0) {
                both_at = round;
            }
            if (both_at >= 0 && round - both_at >= 2000) {
                break;
            }
            const std::string pad(static_cast<std::size_t>(round % 7), 'x'); // (odd and even lengths: the CRT's tail byte)
            int n = std::snprintf(line, sizeof line, "log-race: %s %lu %d fwrite %s end\n", who, pid, round, pad.c_str());
            std::fwrite(line, 1, static_cast<std::size_t>(n), stderr);
            std::snprintf(line, sizeof line, "log-race: %s %lu %d fputs %s end\n", who, pid, round, pad.c_str());
            std::fputs(line, stderr);
            std::snprintf(line, sizeof line, "log-race: %s %lu %d puts %s end", who, pid, round, pad.c_str());
            std::puts(line);
            n = std::snprintf(line, sizeof line, "log-race: %s %lu %d fputc %s end\n", who, pid, round, pad.c_str());
            for (int i = 0; i < n; i++) {
                std::fputc(line[i], stderr);
            }
            std::fprintf(stderr, "log-race: %s %lu %d parts %s", who, pid, round, pad.c_str());
            std::fprintf(stderr, " end\n");
            if (round % 4 == 3) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        std::fprintf(stderr, "log-race: %s done: %d rounds, %d with the other process racing\n", who, round, both_at < 0 ? 0 : round - both_at);
    }).detach();
#else
    (void) key, (void) role;
#endif
}
