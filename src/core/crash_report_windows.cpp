// Crash reports on Windows (see engine/core/crash_report.hpp).
//
// An unhandled-exception filter writes the report for structured exceptions
// (access violations, illegal instructions, stack overflow, ...), walking the
// faulting thread's stack from the exception's context with dbghelp, after
// refreshing its module list (drivers, the Vulkan loader and SDL load after
// install). abort() (a failed assert, std::terminate) raises SIGABRT, which
// never reaches the filter: a SIGABRT handler writes the same report from its
// own stack, and so does the CRT's invalid-parameter handler. The CRT's abort
// message box and Windows Error Reporting dialog are turned off so an
// unattended engine dies at once. Each report is written to
// "<name>.txt.partial", flushed, then moved to "<name>.txt". The filter,
// SIGABRT and invalid-parameter handlers installed before ours are chained.

#if defined(_WIN32)

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// After windows.h, which it needs.
#include <dbghelp.h>

#include "crash_report_internal.hpp"

namespace engine::core::crash_detail {

namespace {

constexpr int k_max_frames = 64;

// STATUS_INVALID_CRUNTIME_PARAMETER: the exit code the CRT's own handler ends with.
constexpr UINT k_status_invalid_crt_parameter = 0xC0000417U;

std::atomic_flag g_reporting = ATOMIC_FLAG_INIT;
// The handlers installed before ours (chained to).
LPTOP_LEVEL_EXCEPTION_FILTER g_previous_filter = nullptr;
void (*g_previous_abort)(int) = nullptr;
_invalid_parameter_handler g_previous_invalid = nullptr;

void write_handle(void* sink, const char* data, std::size_t size) {
    const HANDLE file = *static_cast<HANDLE*>(sink);
    while (size > 0) {
        DWORD written = 0;
        if (!WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) || written == 0) return;
        data += written;
        size -= written;
    }
}

[[nodiscard]] const char* exception_name(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
    default: return "EXCEPTION";
    }
}

void emit_frame(HANDLE file, int index, DWORD64 pc) {
    const HANDLE process = GetCurrentProcess();
    emit_text(write_handle, &file, "  #");
    emit_u64(write_handle, &file, static_cast<std::uint64_t>(index));
    emit_text(write_handle, &file, " ");
    IMAGEHLP_MODULE64 module{};
    module.SizeOfStruct = sizeof(module);
    const bool have_module = SymGetModuleInfo64(process, pc, &module) != FALSE;
    alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO) + 256];
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;
    if (have_module) {
        emit_text(write_handle, &file, module.ModuleName);
        if (SymFromAddr(process, pc, &displacement, symbol)) {
            emit_text(write_handle, &file, "!");
            emit_text(write_handle, &file, symbol->Name);
            emit_text(write_handle, &file, "+");
            emit_hex(write_handle, &file, displacement);
        } else {
            emit_text(write_handle, &file, "+");
            emit_hex(write_handle, &file, pc - module.BaseOfImage);
        }
        emit_text(write_handle, &file, " ");
    }
    emit_text(write_handle, &file, "[");
    emit_hex(write_handle, &file, pc);
    emit_text(write_handle, &file, "]\n");
}

// Walks the stack from `context` (copied: StackWalk64 updates it).
void emit_stack_from(HANDLE file, CONTEXT context) {
    STACKFRAME64 frame{};
    DWORD machine = 0;
#if defined(_M_X64)
    machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrFrame.Offset = context.Rbp;
#elif defined(_M_ARM64)
    machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = context.Pc;
    frame.AddrStack.Offset = context.Sp;
    frame.AddrFrame.Offset = context.Fp;
#else
    emit_text(write_handle, &file, "  (no stack: unsupported architecture)\n");
    return;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    const HANDLE process = GetCurrentProcess();
    // Modules loaded since install (the GPU driver, the Vulkan loader, SDL)
    // are unknown to dbghelp until refreshed (as the test watchdog does).
    (void)SymRefreshModuleList(process);
    const HANDLE thread = GetCurrentThread();
    for (int i = 0; i < k_max_frames; ++i) {
        if (!StackWalk64(machine, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64,
                         SymGetModuleBase64, nullptr) ||
            frame.AddrPC.Offset == 0) {
            break;
        }
        emit_frame(file, i, frame.AddrPC.Offset);
    }
}

// Opens the report's temporary file ("<path>.partial", its final name into
// `path`) and writes the header; INVALID_HANDLE_VALUE on failure.
[[nodiscard]] HANDLE open_report(wchar_t* path, wchar_t* partial) {
    const auto seconds = static_cast<std::uint64_t>(std::time(nullptr));
    const auto pid = static_cast<std::uint64_t>(GetCurrentProcessId());
    if (!report_path(seconds, pid, path) || !report_path(seconds, pid, partial, ".txt.partial")) {
        return INVALID_HANDLE_VALUE;
    }
    HANDLE file = CreateFileW(partial, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return file;
    emit_header(write_handle, &file, seconds, pid);
    return file;
}

void finish_report(HANDLE file, const wchar_t* partial, const wchar_t* path, const char* what) {
    emit_tail_and_end(write_handle, &file);
    (void)FlushFileBuffers(file);
    CloseHandle(file);
    if (!MoveFileExW(partial, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (err == nullptr || err == INVALID_HANDLE_VALUE) return;
    char narrow[k_max_path * 3];
    const int n = WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, static_cast<int>(sizeof(narrow)), nullptr,
                                      nullptr);
    emit_text(write_handle, &err, "[crash][error] ");
    emit_text(write_handle, &err, what);
    emit_text(write_handle, &err, ": report written to ");
    if (n > 0) emit_text(write_handle, &err, narrow);
    emit_text(write_handle, &err, "\n");
}

[[nodiscard]] LONG chain_filter(EXCEPTION_POINTERS* info) {
    return g_previous_filter != nullptr ? g_previous_filter(info) : EXCEPTION_CONTINUE_SEARCH;
}

LONG WINAPI on_unhandled_exception(EXCEPTION_POINTERS* info) {
    if (g_reporting.test_and_set(std::memory_order_acq_rel)) return chain_filter(info);
    wchar_t path[k_max_path];
    wchar_t partial[k_max_path];
    HANDLE file = open_report(path, partial);
    if (file == INVALID_HANDLE_VALUE) return chain_filter(info);
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    emit_text(write_handle, &file, "exception: ");
    emit_text(write_handle, &file, exception_name(code));
    emit_text(write_handle, &file, " (");
    emit_hex(write_handle, &file, code);
    emit_text(write_handle, &file, ")\naddress: ");
    std::uint64_t address = reinterpret_cast<std::uintptr_t>(info->ExceptionRecord->ExceptionAddress);
    if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2) {
        address = static_cast<std::uint64_t>(info->ExceptionRecord->ExceptionInformation[1]);
    }
    emit_hex(write_handle, &file, address);
    emit_text(write_handle, &file, "\nthread: ");
    emit_u64(write_handle, &file, GetCurrentThreadId());
    emit_text(write_handle, &file, "\n--- stack ---\n");
    emit_stack_from(file, *info->ContextRecord);
    finish_report(file, partial, path, exception_name(code));
    return chain_filter(info); // then as the process would have
}

// A report for a fault without an exception record (abort, an invalid CRT
// parameter): `header` is its signal / exception lines.
void report_here(const char* header, const char* what) {
    if (g_reporting.test_and_set(std::memory_order_acq_rel)) return;
    wchar_t path[k_max_path];
    wchar_t partial[k_max_path];
    HANDLE file = open_report(path, partial);
    if (file == INVALID_HANDLE_VALUE) return;
    emit_text(write_handle, &file, header);
    emit_text(write_handle, &file, "address: 0x0\nthread: ");
    emit_u64(write_handle, &file, GetCurrentThreadId());
    emit_text(write_handle, &file, "\n--- stack ---\n");
    CONTEXT context{};
    RtlCaptureContext(&context);
    emit_stack_from(file, context);
    finish_report(file, partial, path, what);
}

void __cdecl on_invalid_parameter(const wchar_t* expression, const wchar_t* function, const wchar_t* file,
                                  unsigned int line, uintptr_t reserved) {
    report_here("exception: INVALID_CRT_PARAMETER (0xc0000417)\n", "INVALID_CRT_PARAMETER");
    if (g_previous_invalid != nullptr) {
        g_previous_invalid(expression, function, file, line, reserved);
        return;
    }
    // What the CRT's own handler ends with: the process is not continued.
    TerminateProcess(GetCurrentProcess(), k_status_invalid_crt_parameter);
}

void on_abort(int sig) {
    report_here("signal: SIGABRT (22)\n", "SIGABRT");
    if (g_previous_abort != nullptr && g_previous_abort != SIG_DFL && g_previous_abort != SIG_IGN &&
        g_previous_abort != SIG_ERR) {
        g_previous_abort(sig);
    }
    // Exit with abort()'s status without re-entering the handler.
    TerminateProcess(GetCurrentProcess(), 3);
}

} // namespace

std::expected<void, Error> install_platform() {
    // Fails harmlessly when something else in the process (the test
    // watchdog's thread dump) already initialised dbghelp: lookups work.
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_NO_PROMPTS);
    (void)SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    // Room for the filter to run after a stack overflow on this thread.
    ULONG guarantee = 64 * 1024;
    (void)SetThreadStackGuarantee(&guarantee);
    // No dialogs: an unattended engine must die, not wait for a click.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    // Chain to what was installed before (installing again keeps the
    // handler found the first time).
    if (LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(on_unhandled_exception);
        previous != on_unhandled_exception) {
        g_previous_filter = previous;
    }
    if (_invalid_parameter_handler previous = _set_invalid_parameter_handler(on_invalid_parameter);
        previous != on_invalid_parameter) {
        g_previous_invalid = previous;
    }
    void (*previous_abort)(int) = std::signal(SIGABRT, on_abort);
    if (previous_abort == SIG_ERR) {
        return std::unexpected(Error{"crash reports: cannot install the SIGABRT handler"});
    }
    if (previous_abort != on_abort) g_previous_abort = previous_abort;
    return {};
}

void thread_enter_platform() {
    // Room for the filter to run after a stack overflow on this thread.
    ULONG guarantee = 64 * 1024;
    (void)SetThreadStackGuarantee(&guarantee);
}

void thread_exit_platform() {}

} // namespace engine::core::crash_detail

#endif // _WIN32
