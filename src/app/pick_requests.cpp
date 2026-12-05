// render.pick's remote side — see pick_requests.hpp.

#include "app/pick_requests.hpp"

#include <algorithm>
#include <utility>

namespace quat::app {

void PickRequests::request(const engine::remote::PickRequest& request,
                           engine::remote::PickReply reply, Clock::time_point now) {
    if (pending_.size() >= k_max_pending) {
        reply(std::unexpected(engine::core::Error{
            "too many render.pick requests in flight; wait for their replies"}));
        return;
    }
    pending_.push_back(Pending{next_ticket_++, request, std::move(reply), false, now});
}

void PickRequests::expire(Clock::time_point now, bool drawing) {
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (now - it->queued < k_deadline) {
            ++it;
            continue;
        }
        engine::remote::PickReply reply = std::move(it->reply);
        it = pending_.erase(it);
        reply(std::unexpected(engine::core::Error{
            drawing ? "render.pick timed out: no frame answered it within 5 s (the renderer is stalled)"
                    : "render.pick timed out: the view draws no frames (the window is minimised or "
                      "hidden); restore it and pick again"}));
    }
}

std::optional<PickQuery> PickRequests::next_query() {
    for (Pending& p : pending_) {
        if (p.sent) continue;
        p.sent = true;
        return PickQuery{p.ticket, p.request.x, p.request.y};
    }
    return std::nullopt;
}

void PickRequests::answer(const PickAnswer& answer) {
    const auto it = std::ranges::find(pending_, answer.ticket, &Pending::ticket);
    if (it == pending_.end()) return;
    engine::remote::PickReply reply = std::move(it->reply);
    pending_.erase(it);
    if (answer.failed) {
        reply(std::unexpected(engine::core::Error{"the pick pass could not run this frame"}));
        return;
    }
    reply(pick_result(answer));
}

engine::remote::PickResult pick_result(const PickAnswer& answer) {
    engine::remote::PickResult out;
    if (!answer.hit) return out;
    out.hit = true;
    out.point = answer.hit->point;
    out.normal = answer.hit->normal;
    out.distance = answer.hit->distance;
    out.terrain = answer.terrain;
    if (!answer.terrain) {
        out.object = answer.owner.object;
        out.instanced = answer.owner.element != engine::renderer::PickOwner::none;
        out.element = out.instanced ? answer.owner.element : 0;
        if (answer.biome) {
            out.biome = engine::remote::PickResult::Biome{answer.biome->recipe, answer.biome->name,
                                                          answer.biome->block, answer.biome->placement,
                                                          answer.biome->part};
        }
    }
    return out;
}

} // namespace quat::app
