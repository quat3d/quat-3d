// Crash reports on Linux and macOS (see engine/core/crash_report.hpp).
//
// sigaction handlers for the fatal signals run on an alternate stack: the
// installing thread's is static, worker threads get theirs from
// crash_thread_enter (CrashThreadScope), so a stack overflow anywhere still
// reports. The handler writes the report to "<name>.txt.partial" with
// open/write, takes the stack with backtrace() / backtrace_symbols_fd()
// (backtrace's unwinder is loaded at install, while allocation is still
// safe), fsyncs and renames it to "<name>.txt" (all async-signal-safe). Then
// it hands the signal to whatever handler was installed before ours (a
// sanitizer's, a profiler's) and, if that returns, restores the default
// action and re-raises, so the process dies as it would have.

#if !defined(_WIN32)

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <csignal>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>

#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/syscall.h>
#else
#include <pthread.h>
#endif

#include "crash_report_internal.hpp"

namespace engine::core::crash_detail {

namespace {

constexpr int k_signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
constexpr std::size_t k_signal_count = sizeof(k_signals) / sizeof(k_signals[0]);
// The handlers installed before ours, per k_signals entry (chained to).
struct sigaction g_previous[k_signal_count] = {};
bool             g_have_previous[k_signal_count] = {};
constexpr int k_max_frames = 64;
// The alternate stack: SIGSTKSZ can be a run-time value (glibc 2.34+), so a
// fixed size comfortably above it. The installing thread's is static; other
// threads allocate theirs in crash_thread_enter.
constexpr std::size_t k_alt_stack_bytes = 64 * 1024;
alignas(16) char g_alt_stack[k_alt_stack_bytes];
thread_local std::unique_ptr<char[]> t_alt_stack;

[[nodiscard]] bool set_alt_stack(char* base) {
    stack_t alt{};
    alt.ss_sp = base;
    alt.ss_size = k_alt_stack_bytes;
    alt.ss_flags = 0;
    return ::sigaltstack(&alt, nullptr) == 0;
}

std::atomic_flag g_reporting = ATOMIC_FLAG_INIT;

[[nodiscard]] const char* signal_name(int sig) {
    switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGABRT: return "SIGABRT";
    case SIGTRAP: return "SIGTRAP";
    default: return "signal";
    }
}

void write_fd(void* sink, const char* data, std::size_t size) {
    const int fd = *static_cast<int*>(sink);
    while (size > 0) {
        const ssize_t n = ::write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        data += n;
        size -= static_cast<std::size_t>(n);
    }
}

[[nodiscard]] std::uint64_t thread_id() {
#if defined(__linux__)
    return static_cast<std::uint64_t>(syscall(SYS_gettid));
#else
    std::uint64_t tid = 0;
    pthread_threadid_np(nullptr, &tid);
    return tid;
#endif
}

void write_report(int sig, const siginfo_t* info) {
    const auto seconds = static_cast<std::uint64_t>(std::time(nullptr));
    const auto pid = static_cast<std::uint64_t>(::getpid());
    char path[k_max_path];
    char partial[k_max_path];
    if (!report_path(seconds, pid, path) || !report_path(seconds, pid, partial, ".txt.partial")) return;
    // Written aside and renamed when complete: a reader never sees half a
    // report under the final name.
    int fd = ::open(partial, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return;
    emit_header(write_fd, &fd, seconds, pid);
    emit_text(write_fd, &fd, "signal: ");
    emit_text(write_fd, &fd, signal_name(sig));
    emit_text(write_fd, &fd, " (");
    emit_u64(write_fd, &fd, static_cast<std::uint64_t>(sig));
    emit_text(write_fd, &fd, ")\naddress: ");
    emit_hex(write_fd, &fd, reinterpret_cast<std::uintptr_t>(info != nullptr ? info->si_addr : nullptr));
    emit_text(write_fd, &fd, "\nthread: ");
    emit_u64(write_fd, &fd, thread_id());
    emit_text(write_fd, &fd, "\n--- stack ---\n");
    void* frames[k_max_frames];
    const int n = backtrace(frames, k_max_frames);
    backtrace_symbols_fd(frames, n, fd);
    emit_tail_and_end(write_fd, &fd);
    (void)::fsync(fd);
    ::close(fd);
    if (::rename(partial, path) != 0) return;

    int err = STDERR_FILENO;
    emit_text(write_fd, &err, "[crash][error] ");
    emit_text(write_fd, &err, signal_name(sig));
    emit_text(write_fd, &err, ": report written to ");
    emit_text(write_fd, &err, path);
    emit_text(write_fd, &err, "\n");
}

[[nodiscard]] std::size_t signal_index(int sig) {
    for (std::size_t i = 0; i < k_signal_count; ++i) {
        if (k_signals[i] == sig) return i;
    }
    return k_signal_count;
}

void on_fatal_signal(int sig, siginfo_t* info, void* context) {
    const int saved_errno = errno;
    // One report per process: a second thread crashing meanwhile (or the
    // handler itself faulting) skips it.
    if (!g_reporting.test_and_set(std::memory_order_acq_rel)) write_report(sig, info);
    errno = saved_errno;
    // Chain to the handler installed before ours, with the original signal
    // information, as a chaining handler should.
    const std::size_t i = signal_index(sig);
    if (i < k_signal_count && g_have_previous[i]) {
        const struct sigaction& prev = g_previous[i];
        if ((prev.sa_flags & SA_SIGINFO) != 0 && prev.sa_sigaction != nullptr) {
            prev.sa_sigaction(sig, info, context);
        } else if (prev.sa_handler != SIG_DFL && prev.sa_handler != SIG_IGN && prev.sa_handler != nullptr) {
            prev.sa_handler(sig);
        }
    }
    // Then die as the process would have: the default action, re-raised
    // (core dump, exit status). Ignoring a fault would only fault again.
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

} // namespace

std::expected<void, Error> install_platform() {
    // backtrace() loads its unwinder on first use, which allocates: do it now.
    void* warm[4];
    (void)backtrace(warm, 4);

    if (!set_alt_stack(g_alt_stack)) {
        return std::unexpected(Error{std::string("crash reports: sigaltstack failed: ") + std::strerror(errno)});
    }
    struct sigaction action {};
    action.sa_sigaction = on_fatal_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    for (std::size_t i = 0; i < k_signal_count; ++i) {
        struct sigaction previous {};
        if (::sigaction(k_signals[i], &action, &previous) != 0) {
            return std::unexpected(Error{std::string("crash reports: sigaction(") + signal_name(k_signals[i]) +
                                         ") failed: " + std::strerror(errno)});
        }
        // Installing again keeps the handler found the first time.
        const bool ours = (previous.sa_flags & SA_SIGINFO) != 0 && previous.sa_sigaction == on_fatal_signal;
        if (!ours) {
            g_previous[i] = previous;
            g_have_previous[i] = true;
        }
    }
    return {};
}

void thread_enter_platform() {
    if (t_alt_stack != nullptr) return;
    t_alt_stack = std::make_unique<char[]>(k_alt_stack_bytes);
    if (!set_alt_stack(t_alt_stack.get())) t_alt_stack.reset();
}

void thread_exit_platform() {
    if (t_alt_stack == nullptr) return;
    stack_t off{};
    off.ss_flags = SS_DISABLE;
    (void)::sigaltstack(&off, nullptr);
    t_alt_stack.reset();
}

} // namespace engine::core::crash_detail

#endif // !_WIN32
