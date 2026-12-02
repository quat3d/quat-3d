#pragma once

// PickRequests — render.pick's remote side (ROADMAP A14.1, #333): queues the
// requests the remote endpoint receives, hands the frame loop one query per
// frame (PickReadback answers it a few frames later) and replies. Remote
// control only: not in the shipping player.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "app/pick_readback.hpp"
#include "engine/remote/world_commands.hpp"

namespace quat::app {

class PickRequests {
public:
    static constexpr std::size_t k_max_pending = 16;

    // Queues a request; replies "busy" right away past k_max_pending.
    void request(const engine::remote::PickRequest& request, engine::remote::PickReply reply);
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
    };
    std::vector<Pending> pending_;
    std::uint64_t        next_ticket_ = 1;
};

// The remote result of a frame's answer.
[[nodiscard]] engine::remote::PickResult pick_result(const PickAnswer& answer);

} // namespace quat::app
