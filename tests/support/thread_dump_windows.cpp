// Thread dump for Windows (see thread_dump.hpp).
//
// While a thread is suspended, its context is read and its stack (from the
// stack pointer up to the TEB's stack base) copied into a buffer allocated
// up front; it is resumed before dbghelp walks that copy. dbghelp allocates,
// and a thread suspended while it holds the heap lock would otherwise
// deadlock the dump. Walking a copy keeps the frames of a thread that is
// spinning (livelock, busy-wait) consistent: its live stack keeps changing.

#if defined(_WIN32)

#include "support/thread_dump.hpp"

#include <algorithm>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// After windows.h, which they need.
#include <dbghelp.h>
#include <tlhelp32.h>

namespace quat::test {

namespace {

constexpr int k_max_frames = 48;

bool g_symbols = false; // SymInitialize succeeded (dbghelp: watchdog thread only)

// The stack copy StackWalk64 reads from (watchdog thread only): 1 MiB, the
// default stack size; deeper frames are read live.
constexpr std::size_t k_stack_copy_bytes = std::size_t{1} << 20;
std::vector<std::byte> g_stack_copy;
DWORD64                g_copy_base = 0; // address of g_stack_copy[0] in the thread's stack
DWORD64                g_copy_size = 0;

// NtQueryInformationThread(ThreadBasicInformation): the thread's TEB, whose
// NT_TIB holds the top (StackBase) of its stack.
struct ThreadBasicInformation {
    LONG      exit_status;
    PVOID     teb_base_address;
    HANDLE    unique_process;
    HANDLE    unique_thread;
    ULONG_PTR affinity_mask;
    LONG      priority;
    LONG      base_priority;
};
using NtQueryInformationThreadFn = LONG(NTAPI*)(HANDLE, int, PVOID, ULONG, PULONG);
constexpr int k_thread_basic_information = 0;

[[nodiscard]] NtQueryInformationThreadFn query_thread_fn() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll == nullptr) return nullptr;
    const FARPROC proc = GetProcAddress(ntdll, "NtQueryInformationThread");
    return reinterpret_cast<NtQueryInformationThreadFn>(reinterpret_cast<void*>(proc));
}

// The highest address of `thread`'s stack (0 if unknown).
[[nodiscard]] DWORD64 stack_top(HANDLE thread) {
    static const NtQueryInformationThreadFn query = query_thread_fn();
    ThreadBasicInformation info{};
    if (query == nullptr ||
        query(thread, k_thread_basic_information, &info, sizeof(info), nullptr) < 0 ||
        info.teb_base_address == nullptr) {
        return 0;
    }
    return reinterpret_cast<DWORD64>(static_cast<const NT_TIB*>(info.teb_base_address)->StackBase);
}

// StackWalk64's memory reads: the copied stack where it covers the range,
// else the live process memory.
BOOL CALLBACK read_memory(HANDLE process, DWORD64 address, PVOID buffer, DWORD size, LPDWORD read) {
    if (address >= g_copy_base && address - g_copy_base <= g_copy_size &&
        size <= g_copy_size - (address - g_copy_base)) {
        std::memcpy(buffer, g_stack_copy.data() + (address - g_copy_base), size);
        *read = size;
        return TRUE;
    }
    SIZE_T got = 0;
    const BOOL ok = ReadProcessMemory(process, reinterpret_cast<LPCVOID>(address), buffer, size, &got);
    *read = static_cast<DWORD>(got);
    return ok;
}

// GetThreadDescription (Windows 10 1607+), looked up at run time.
using GetThreadDescriptionFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);

[[nodiscard]] GetThreadDescriptionFn thread_description_fn() {
    const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    if (kernel == nullptr) return nullptr;
    const FARPROC proc = GetProcAddress(kernel, "GetThreadDescription");
    return reinterpret_cast<GetThreadDescriptionFn>(reinterpret_cast<void*>(proc));
}

void thread_name(HANDLE thread, char* out, std::size_t size) {
    out[0] = '\0';
    static const GetThreadDescriptionFn get_description = thread_description_fn();
    PWSTR wide = nullptr;
    if (get_description == nullptr || thread == nullptr || FAILED(get_description(thread, &wide)) ||
        wide == nullptr) {
        return;
    }
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, static_cast<int>(size), nullptr,
                                      nullptr);
    if (n <= 0) out[0] = '\0';
    out[size - 1] = '\0';
    LocalFree(wide);
}

void print_frame(HANDLE process, int index, DWORD64 pc) {
    char module[64] = "";
    DWORD64 base = 0;
    IMAGEHLP_MODULE64 info{};
    info.SizeOfStruct = sizeof(info);
    if (SymGetModuleInfo64(process, pc, &info)) {
        std::snprintf(module, sizeof(module), "%s", info.ModuleName);
        base = info.BaseOfImage;
    }
    alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO) + 256];
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;
    if (SymFromAddr(process, pc, &displacement, symbol)) {
        print_stderr("    #%-2d %s!%s+0x%llx\n", index, module, symbol->Name,
                     static_cast<unsigned long long>(displacement));
    } else if (base != 0) {
        print_stderr("    #%-2d %s+0x%llx\n", index, module, static_cast<unsigned long long>(pc - base));
    } else {
        print_stderr("    #%-2d 0x%llx\n", index, static_cast<unsigned long long>(pc));
    }
}

void print_stack(HANDLE process, HANDLE thread) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    const DWORD64 top = stack_top(thread); // before suspending: nothing below allocates
    g_copy_base = 0;
    g_copy_size = 0;
    bool captured = false;
    if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
        captured = GetThreadContext(thread, &context) != 0;
#if defined(_M_X64)
        const DWORD64 sp = context.Rsp;
#elif defined(_M_ARM64)
        const DWORD64 sp = context.Sp;
#else
        const DWORD64 sp = 0;
#endif
        if (captured && sp != 0 && top > sp && !g_stack_copy.empty()) {
            g_copy_size = std::min<DWORD64>(top - sp, g_stack_copy.size());
            std::memcpy(g_stack_copy.data(), reinterpret_cast<const void*>(sp),
                        static_cast<std::size_t>(g_copy_size));
            g_copy_base = sp;
        }
        ResumeThread(thread);
    }
    if (!captured) {
        write_stderr("    (no stack: cannot read the thread's context)\n");
        return;
    }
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
    write_stderr("    (no stack: unsupported architecture)\n");
    return;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    for (int i = 0; i < k_max_frames; ++i) {
        if (!StackWalk64(machine, process, thread, &frame, &context, read_memory,
                         SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
            frame.AddrPC.Offset == 0) {
            break;
        }
        print_frame(process, i, frame.AddrPC.Offset);
    }
}

} // namespace

ThreadRef current_thread_ref() {
    return ThreadRef{GetCurrentThreadId()};
}

void write_stderr(std::string_view text) {
    const HANDLE out = GetStdHandle(STD_ERROR_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE) return;
    const char* data = text.data();
    std::size_t size = text.size();
    while (size > 0) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(size, 1U << 16));
        if (!WriteFile(out, data, chunk, &written, nullptr) || written == 0) return;
        data += written;
        size -= written;
    }
}

void prepare_thread_dump() {
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_NO_PROMPTS);
    g_symbols = SymInitialize(GetCurrentProcess(), nullptr, TRUE) != 0;
    g_stack_copy.resize(k_stack_copy_bytes);
}

void dump_threads(ThreadRef hung, ThreadRef skip_a, ThreadRef skip_b) {
    const HANDLE process = GetCurrentProcess();
    if (g_symbols) (void)SymRefreshModuleList(process); // DLLs loaded since start-up
    constexpr std::size_t k_max_threads = 512;
    DWORD ids[k_max_threads];
    std::size_t count = 0;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        const DWORD pid = GetCurrentProcessId();
        for (BOOL ok = Thread32First(snapshot, &entry); ok && count < k_max_threads;
             ok = Thread32Next(snapshot, &entry)) {
            if (entry.th32OwnerProcessID == pid) ids[count++] = entry.th32ThreadID;
        }
        CloseHandle(snapshot);
    }
    // The test's thread first: if a later one hangs the dump, it is out.
    for (std::size_t i = 1; i < count; ++i) {
        if (ids[i] == hung.value) std::swap(ids[0], ids[i]);
    }
    print_stderr("[ WATCHDOG ] %zu thread(s)%s:\n", count,
                 g_symbols ? "" : " (no symbols: dbghelp failed to start)");
    for (std::size_t i = 0; i < count; ++i) {
        const DWORD id = ids[i];
        const HANDLE thread = OpenThread(
            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
        char name[128];
        thread_name(thread, name, sizeof(name));
        const bool skip = id == skip_a.value || id == skip_b.value;
        print_stderr("--- thread %lu \"%s\"%s ---\n", static_cast<unsigned long>(id), name,
                     id == hung.value ? " (the test)" : skip ? " (watchdog)" : "");
        if (thread == nullptr) {
            write_stderr("    (no stack: cannot open the thread)\n");
            continue;
        }
        if (!skip && g_symbols) print_stack(process, thread);
        CloseHandle(thread);
    }
}

} // namespace quat::test

#endif // _WIN32
