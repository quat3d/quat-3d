// Thread dump for Linux and macOS (see thread_dump.hpp).
//
// Each thread prints its own stack: dump_threads() sends it a signal whose
// handler calls backtrace() / backtrace_symbols_fd() (no allocation once
// prepare_thread_dump() has made backtrace() load its unwinder) and waits,
// bounded, for it to finish before signalling the next thread.

#if !defined(_WIN32)

#include "support/thread_dump.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <execinfo.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>

#if defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <sys/syscall.h>
#endif

namespace quat::test {

namespace {

// SIGUSR2: unused by the engine, its tests and their libraries. Installed only
// when a dump runs, so nothing else ever sees the handler.
constexpr int k_dump_signal = SIGUSR2;
constexpr int k_max_frames = 64;
constexpr std::chrono::seconds k_stack_wait{2};
// How long a handler waits for the print lock before printing without it
// (#370): a handler stuck holding the lock (say inside backtrace()'s loader
// lock) must not cost every later thread its stack.
constexpr std::int64_t k_print_lock_wait_ns = 100'000'000;

// The thread whose stack is being printed answers with its own id, so an
// answer that arrives after its wait ran out is never credited to the next
// thread asked (each handler prints its own header too).
std::atomic<std::uint64_t> g_answered{0};
std::atomic<std::uint64_t> g_hung_thread{0};
// One handler prints at a time: a late answer does not interleave with the
// current one. The wait for it is bounded (k_print_lock_wait_ns).
std::atomic_flag g_printing = ATOMIC_FLAG_INIT;

// Formats `value` in decimal into the end of `buf`; returns the first digit
// (async-signal-safe, unlike snprintf).
char* format_u64(std::uint64_t value, char* end) {
    char* p = end;
    do {
        *--p = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    return p;
}

// Monotonic nanoseconds; clock_gettime is async-signal-safe (POSIX).
std::int64_t monotonic_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::int64_t>(ts.tv_sec) * 1'000'000'000 + ts.tv_nsec;
}

// Takes the print lock, giving up after k_print_lock_wait_ns; false when it
// gave up (the caller then prints unlocked, which may interleave with the
// stuck handler's output, better than losing the stack).
bool acquire_print_lock() {
    if (!g_printing.test_and_set(std::memory_order_acquire)) return true;
    const std::int64_t deadline = monotonic_ns() + k_print_lock_wait_ns;
    while (g_printing.test_and_set(std::memory_order_acquire)) {
        if (monotonic_ns() >= deadline) return false;
    }
    return true;
}

void print_own_stack(int /*signal*/) {
    const int saved_errno = errno;
    const std::uint64_t self = current_thread_ref().value;
    const bool locked = acquire_print_lock();
    char digits[24];
    char* const end = digits + sizeof(digits);
    const char* first = format_u64(self, end);
    write_stderr("--- stack of thread ");
    write_stderr(std::string_view(first, static_cast<std::size_t>(end - first)));
    write_stderr(self == g_hung_thread.load(std::memory_order_relaxed) ? " (the test) ---\n" : " ---\n");
    void* frames[k_max_frames];
    const int n = backtrace(frames, k_max_frames);
    backtrace_symbols_fd(frames, n, STDERR_FILENO);
    if (locked) g_printing.clear(std::memory_order_release);
    g_answered.store(self, std::memory_order_release);
    errno = saved_errno;
}

[[nodiscard]] bool install_handler() {
    struct sigaction action {};
    action.sa_handler = print_own_stack;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    return sigaction(k_dump_signal, &action, nullptr) == 0;
}

[[nodiscard]] bool signal_thread(ThreadRef thread) {
#if defined(__linux__)
    return syscall(SYS_tgkill, static_cast<long>(getpid()), static_cast<long>(thread.value),
                   static_cast<long>(k_dump_signal)) == 0;
#else
    return pthread_kill(reinterpret_cast<pthread_t>(static_cast<std::uintptr_t>(thread.value)),
                        k_dump_signal) == 0;
#endif
}

// Has `thread` print its stack (with its own header); false when it did not
// answer within k_stack_wait (blocked signals, or stuck where a signal is not
// delivered).
bool print_stack_of(ThreadRef thread) {
    if (!signal_thread(thread)) return false;
    const auto deadline = std::chrono::steady_clock::now() + k_stack_wait;
    while (g_answered.load(std::memory_order_acquire) != thread.value) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

void print_stack_section(ThreadRef thread) {
    if (!print_stack_of(thread)) {
        print_stderr("--- stack of thread %llu%s ---\n    (no stack: the thread did not answer the signal)\n",
                     static_cast<unsigned long long>(thread.value),
                     thread.value == g_hung_thread.load(std::memory_order_relaxed) ? " (the test)" : "");
    }
}

#if defined(__linux__)

// Reads a small /proc file into `out` (NUL-terminated, trailing newline cut).
void read_proc(const char* path, char* out, std::size_t size) {
    out[0] = '\0';
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    const ssize_t n = ::read(fd, out, size - 1);
    ::close(fd);
    if (n <= 0) return;
    out[n] = '\0';
    if (char* nl = std::strchr(out, '\n'); nl != nullptr) *nl = '\0';
}

// The state letter of /proc/<pid>/task/<tid>/stat ("R", "S", "D", ...): the
// field after the parenthesised name, which may itself contain ") ".
char thread_state(const char* stat) {
    const char* close = std::strrchr(stat, ')');
    return close != nullptr && close[1] == ' ' && close[2] != '\0' ? close[2] : '?';
}

#endif

} // namespace

ThreadRef current_thread_ref() {
#if defined(__linux__)
    return ThreadRef{static_cast<std::uint64_t>(syscall(SYS_gettid))};
#else
    return ThreadRef{static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pthread_self()))};
#endif
}

void write_stderr(std::string_view text) {
    const char* data = text.data();
    std::size_t size = text.size();
    while (size > 0) {
        const ssize_t n = ::write(STDERR_FILENO, data, size);
        if (n > 0) {
            data += n;
            size -= static_cast<std::size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return;
        }
    }
}

void hold_dump_print_lock_for_test() {
    g_printing.test_and_set(std::memory_order_acquire);
}

void prepare_thread_dump() {
    // backtrace() loads its unwinder (libgcc_s) on first use, which allocates:
    // do that now, not from a signal handler in a hung process.
    void* frames[2];
    (void)backtrace(frames, 2);
}

void dump_threads(ThreadRef hung, ThreadRef skip_a, ThreadRef skip_b) {
    g_hung_thread.store(hung.value, std::memory_order_relaxed);
    if (!install_handler()) {
        write_stderr("[ WATCHDOG ] cannot install the stack-dump signal handler\n");
        return;
    }
#if defined(__linux__)
    constexpr std::size_t k_max_threads = 512;
    std::uint64_t tids[k_max_threads];
    std::size_t count = 0;
    DIR* dir = opendir("/proc/self/task");
    if (dir == nullptr) {
        print_stack_section(hung);
        return;
    }
    write_stderr("[ WATCHDOG ] threads (id, name, state, kernel wait channel):\n");
    while (const dirent* entry = readdir(dir)) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') continue;
        const std::uint64_t tid = std::strtoull(entry->d_name, nullptr, 10);
        char path[96];
        char comm[64];
        char stat[512];
        char wchan[96];
        std::snprintf(path, sizeof(path), "/proc/self/task/%s/comm", entry->d_name);
        read_proc(path, comm, sizeof(comm));
        std::snprintf(path, sizeof(path), "/proc/self/task/%s/stat", entry->d_name);
        read_proc(path, stat, sizeof(stat));
        std::snprintf(path, sizeof(path), "/proc/self/task/%s/wchan", entry->d_name);
        read_proc(path, wchan, sizeof(wchan));
        const char* mark = tid == hung.value                               ? "  <- the test"
                           : tid == skip_a.value || tid == skip_b.value ? "  (watchdog)"
                                                                          : "";
        print_stderr("    %llu \"%s\" %c %s%s\n", static_cast<unsigned long long>(tid), comm,
                     thread_state(stat), wchan[0] != '\0' ? wchan : "-", mark);
        if (count < k_max_threads) tids[count++] = tid;
    }
    closedir(dir);
    // The test's thread first: if a later one hangs the dump, it is out.
    print_stack_section(hung);
    for (std::size_t i = 0; i < count; ++i) {
        const ThreadRef t{tids[i]};
        if (t.value == hung.value || t.value == skip_a.value || t.value == skip_b.value) continue;
        print_stack_section(t);
    }
#else
    (void)skip_a;
    (void)skip_b;
    print_stack_section(hung);
#endif
}

} // namespace quat::test

#endif // !_WIN32
