#pragma once

// Sets the process-wide async lockstep mode (#529, engine/core/async_lockstep.hpp)
// for a test's scope and restores the previous mode, so a failed assertion
// cannot leave it on for the tests that follow.

#include "engine/core/async_lockstep.hpp"

namespace quat::test {

class AsyncLockstepScope {
public:
    explicit AsyncLockstepScope(bool on) : before_(engine::core::async_lockstep()) {
        engine::core::set_async_lockstep(on);
    }
    ~AsyncLockstepScope() { engine::core::set_async_lockstep(before_); }
    AsyncLockstepScope(const AsyncLockstepScope&) = delete;
    AsyncLockstepScope& operator=(const AsyncLockstepScope&) = delete;

private:
    bool before_;
};

} // namespace quat::test
