// Platform-independent part of thread_dump.hpp.

#include "support/thread_dump.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstddef>
#include <cstdio>

namespace quat::test {

void print_stderr(const char* format, ...) {
    char line[1024];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (n <= 0) return;
    write_stderr(std::string_view(line, std::min(static_cast<std::size_t>(n), sizeof(line) - 1)));
}

} // namespace quat::test
