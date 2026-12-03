#pragma once

// PickRequests — render.pick's remote side (ROADMAP A14.1, #333): queues the
// requests the remote endpoint receives, hands the frame loop one query per
// frame (PickReadback answers it a few frames later) and replies. Remote
// control only: not in the shipping player.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "app/pick_readback.hpp"
#include "engine/remote/world_commands.hpp"

namespace quat::app {

class PickRequests {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::size_t k_max_pending = 16;
    // How long a request may wait for a frame to answer it. Past it the reply
    // is an error naming why (a minimised window draws no frames; a stalled
    // renderer answers none), never a request that waits forever.
    static constexpr std::chrono::seconds k_deadline{5};

    // Queues a request; replies "busy" right away past k_max_pending.
    void request(const engine::remote::PickRequest& request, engine::remote::PickReply reply,
                 Clock::time_point now = Clock::now());
    // Replies to every request older than k_deadline with an error
    // (`drawing` says whether the view is drawing frames: the message says
    // which wait ran out). Call once per main-loop iteration, drawn or not.
    void expire(Clock::time_point now, bool drawing);
    // The query the coming frame should answer (the oldest not yet given to
    // a frame), or nullopt.
    [[nodiscard]] std::optional<PickQuery> next_query();
    // A frame's answer: replies to its request.
    void answer(const PickAnswer& answer);

private:
    struct Pending {
        std::uint64_t                ticket = 0;
        engine::remote::PickRequest  request;
        engine::remote::PickReply    reply;
        bool                         sent = false; // given to a frame
        Clock::time_point            queued{};
    };
    std::vector<Pending> pending_;
    std::uint64_t        next_ticket_ = 1;
};

// The remote result of a frame's answer.
[[nodiscard]] engine::remote::PickResult pick_result(const PickAnswer& answer);

} // namespace quat::app
