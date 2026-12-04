#pragma once

// Diagnostics for a hung test process (issue #361): name every thread and
// print what each one is doing, without taking a lock the hung code may hold.
//
// Output goes straight to the stderr file descriptor / handle, never through
// the C runtime's FILE locks or iostreams: the hung thread may be stuck
// inside a write to stderr or stdout and hold the stream's lock.
//
//   Windows  every thread: id, description (SetThreadDescription) and a stack
//            walked with dbghelp (names from the PDB when there is one, else
//            from the module's exports, else module+offset).
//   Linux    every thread: id, name, scheduler state and kernel wait channel
//            from /proc/self/task, then each thread's stack (a signal makes
//            the thread print its own backtrace()).
//   macOS    the hung thread's stack (signal + backtrace()).

#include <cstdint>
#include <string_view>

namespace quat::test {

// A thread of this process, as the platform names it (Windows thread id,
// Linux tid, macOS pthread_t).
struct ThreadRef {
    std::uint64_t value = 0;
};

[[nodiscard]] ThreadRef current_thread_ref();

// Writes `text` to the process's stderr descriptor (no CRT stream lock).
void write_stderr(std::string_view text);

// printf-style write_stderr; a line longer than 1 KiB is truncated.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
void print_stderr(const char* format, ...);

// Prepares what dump_threads() needs while the process is still healthy
// (signal handler, symbol handler, backtrace's lazy library load).
void prepare_thread_dump();

#if !defined(_WIN32)
// Test seam (#370): takes the stack-print lock and never releases it, as a
// signal handler stuck inside backtrace() would. dump_threads() must still
// print every thread's stack.
void hold_dump_print_lock_for_test();
#endif

// Lists every thread (marking `hung`) and their stacks to stderr. Threads
// in `skip` (the watchdog's own) are listed without a stack.
void dump_threads(ThreadRef hung, ThreadRef skip_a, ThreadRef skip_b);

} // namespace quat::test
