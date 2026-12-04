#pragma once

// entt's ENTT_ASSERT for ENGINE_ENTT_ASSERTS builds (#629). CMake force-includes
// this header into every first-party C++ translation unit, before any entt
// header, so entt's own default (<cassert>, which NDEBUG removes) never
// applies: a failed check prints the condition and aborts in every build type.
// See the ENGINE_ENTT_ASSERTS option in the root CMakeLists.txt.
//
// Misuse it catches that a release build would otherwise turn into silent
// corruption: emplacing a component the entity already has, getting one it
// lacks, using a destroyed entity.

#include <cstdio>
#include <cstdlib>

namespace engine::core::detail {

[[noreturn]] inline void entt_assert_failed(const char* condition, const char* message, const char* file,
                                            int line) {
    std::fprintf(stderr, "ENTT_ASSERT failed: %s (%s) at %s:%d\n", message, condition, file, line);
    std::fflush(stderr);
    std::abort();
}

} // namespace engine::core::detail

#ifndef ENTT_ASSERT
#define ENTT_ASSERT(condition, message)                                                                       \
    ((condition) ? void(0) : ::engine::core::detail::entt_assert_failed(#condition, message, __FILE__, __LINE__))
#endif
