// render.pick's request queue (app/pick_requests.hpp, #333): one query per
// frame in order, answers routed to their request, a busy reply past the
// pending limit, and the deadline: a request no frame answers (minimised
// window, stalled renderer) gets a precise error instead of waiting forever.

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "app/pick_requests.hpp"

namespace {

using quat::app::PickAnswer;
using quat::app::PickRequests;
using Reply = std::expected<engine::remote::PickResult, engine::core::Error>;

struct Replies {
    std::vector<Reply> got;
    engine::remote::PickReply sink() {
        return [this](Reply r) { got.push_back(std::move(r)); };
    }
};

TEST(PickRequests, QueriesInOrderAndRoutesAnswers) {
    PickRequests picks;
    Replies a;
    Replies b;
    picks.request({0.25F, 0.5F}, a.sink());
    picks.request({0.75F, 0.5F}, b.sink());
    const auto q1 = picks.next_query();
    const auto q2 = picks.next_query();
    ASSERT_TRUE(q1 && q2);
    EXPECT_FLOAT_EQ(q1->u, 0.25F);
    EXPECT_FALSE(picks.next_query().has_value()) << "each request is given to one frame";
    PickAnswer answer;
    answer.ticket = q2->ticket;
    picks.answer(answer);
    ASSERT_EQ(b.got.size(), 1U);
    ASSERT_TRUE(b.got[0].has_value());
    EXPECT_FALSE(b.got[0]->hit);
    EXPECT_TRUE(a.got.empty());
}

TEST(PickRequests, RefusesPastThePendingLimit) {
    PickRequests picks;
    Replies r;
    for (std::size_t i = 0; i <= PickRequests::k_max_pending; ++i) picks.request({0.5F, 0.5F}, r.sink());
    ASSERT_EQ(r.got.size(), 1U);
    EXPECT_FALSE(r.got[0].has_value());
}

TEST(PickRequests, ExpireAfterTheDeadlineWithAPreciseError) {
    using namespace std::chrono_literals;
    const auto t0 = PickRequests::Clock::time_point{} + 1h;
    PickRequests picks;
    Replies minimised;
    Replies stalled;
    Replies fresh;
    picks.request({0.5F, 0.5F}, minimised.sink(), t0);
    picks.request({0.5F, 0.5F}, stalled.sink(), t0 + 1s);
    const auto sent = picks.next_query(); // given to a frame that never answers
    ASSERT_TRUE(sent.has_value());
    picks.request({0.5F, 0.5F}, fresh.sink(), t0 + 4s);

    picks.expire(t0 + 4s, /*drawing=*/false);
    EXPECT_TRUE(minimised.got.empty()) << "not yet past the deadline";
    picks.expire(t0 + 5s, /*drawing=*/false);
    ASSERT_EQ(minimised.got.size(), 1U);
    ASSERT_FALSE(minimised.got[0].has_value());
    EXPECT_NE(minimised.got[0].error().message.find("minimised"), std::string::npos)
        << minimised.got[0].error().message;
    picks.expire(t0 + 6s, /*drawing=*/true);
    ASSERT_EQ(stalled.got.size(), 1U);
    EXPECT_NE(stalled.got[0].error().message.find("stalled"), std::string::npos) << stalled.got[0].error().message;
    EXPECT_TRUE(fresh.got.empty());

    // A late answer for an expired request is ignored.
    PickAnswer late;
    late.ticket = sent->ticket;
    picks.answer(late);
    EXPECT_EQ(minimised.got.size() + stalled.got.size(), 2U);
}

} // namespace
