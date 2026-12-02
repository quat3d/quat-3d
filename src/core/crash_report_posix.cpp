// Crash reports on Linux and macOS (see engine/core/crash_report.hpp).
//
// sigaction handlers for the fatal signals run on an alternate stack (so a
// stack overflow of the installing thread still reports). The handler writes
// the report with open/write, takes the stack with backtrace() /
// backtrace_symbols_fd() (backtrace's unwinder is loaded at install, while
// allocation is still safe), then restores the default action and re-raises
// the signal so the process dies as it would have.

#if !defined(_WIN32)

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <csignal>
#include <cstring>
#include <ctime>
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
constexpr int k_max_frames = 64;
// The alternate stack: SIGSTKSZ can be a run-time value (glibc 2.34+), so a
// fixed size comfortably above it.
constexpr std::size_t k_alt_stack_bytes = 64 * 1024;
alignas(16) char g_alt_stack[k_alt_stack_bytes];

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
    if (!report_path(seconds, pid, path)) return;
    int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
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
    ::close(fd);

    int err = STDERR_FILENO;
    emit_text(write_fd, &err, "[crash][error] ");
    emit_text(write_fd, &err, signal_name(sig));
    emit_text(write_fd, &err, ": report written to ");
    emit_text(write_fd, &err, path);
    emit_text(write_fd, &err, "\n");
}

void on_fatal_signal(int sig, siginfo_t* info, void* /*context*/) {
    const int saved_errno = errno;
    // One report per process: a second thread crashing meanwhile (or the
    // handler itself faulting) goes straight to the default action.
    if (!g_reporting.test_and_set(std::memory_order_acq_rel)) write_report(sig, info);
    errno = saved_errno;
    // SA_RESETHAND restored the default action; raise it again so the
    // process ends with the original signal (core dump, exit status).
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

} // namespace

std::expected<void, Error> install_platform() {
    // backtrace() loads its unwinder on first use, which allocates: do it now.
    void* warm[4];
    (void)backtrace(warm, 4);

    stack_t alt{};
    alt.ss_sp = g_alt_stack;
    alt.ss_size = sizeof(g_alt_stack);
    alt.ss_flags = 0;
    if (::sigaltstack(&alt, nullptr) != 0) {
        return std::unexpected(Error{std::string("crash reports: sigaltstack failed: ") + std::strerror(errno)});
    }
    struct sigaction action {};
    action.sa_sigaction = on_fatal_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    for (const int sig : k_signals) {
        if (::sigaction(sig, &action, nullptr) != 0) {
            return std::unexpected(Error{std::string("crash reports: sigaction(") + signal_name(sig) +
                                         ") failed: " + std::strerror(errno)});
        }
    }
    return {};
}

} // namespace engine::core::crash_detail

#endif // !_WIN32
