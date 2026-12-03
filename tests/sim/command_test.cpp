// Command encoding (ROADMAP G21.0, docs/design/rts.md §5.2, §9.1): the
// binary form round-trips and refuses malformed input.

#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "engine/sim/bytes.hpp"
#include "engine/sim/command.hpp"

namespace s = engine::sim;

namespace {

s::Command sample() {
    s::Command c;
    c.tick = 42;
    c.player = 3;
    c.sequence = 7;
    c.kind = 1025;
    c.flags = 0x8001;
    c.units = {s::SimId{5}, s::SimId{9}, s::SimId{12}};
    c.target.kind = s::TargetKind::point;
    c.target.point = {s::Fix32::ratio(-5, 2), s::Fix32::from_int(100)};
    c.param = 0xDEADBEEF;
    c.data = {std::byte{1}, std::byte{2}, std::byte{255}};
    return c;
}

} // namespace

TEST(SimCommand, RoundTrips) {
    s::ByteWriter w;
    encode(w, sample());
    encode(w, s::Command{});
    s::ByteReader r(w.bytes());
    const auto a = s::decode_command(r);
    const auto b = s::decode_command(r);
    ASSERT_TRUE(a.has_value()) << a.error().message;
    ASSERT_TRUE(b.has_value()) << b.error().message;
    EXPECT_EQ(*a, sample());
    EXPECT_EQ(*b, s::Command{});
    EXPECT_TRUE(r.at_end());
}

TEST(SimCommand, EncodingIsLittleEndianAndStable) {
    s::ByteWriter w;
    s::Command c;
    c.tick = 0x01020304;
    encode(w, c);
    const auto bytes = w.bytes();
    ASSERT_GE(bytes.size(), 5U);
    EXPECT_EQ(bytes[0], std::byte{1}); // version
    EXPECT_EQ(bytes[1], std::byte{4});
    EXPECT_EQ(bytes[4], std::byte{1});
    EXPECT_EQ(bytes.size(), 1U + 4 + 1 + 4 + 2 + 2 + 4 + 1 + 8 + 4 + 4 + 4);
}

TEST(SimCommand, EveryTruncationIsRefused) {
    s::ByteWriter w;
    encode(w, sample());
    const auto full = w.bytes();
    for (std::size_t n = 0; n < full.size(); ++n) {
        s::ByteReader r(full.first(n));
        EXPECT_FALSE(s::decode_command(r).has_value()) << "truncated at " << n;
    }
}

TEST(SimCommand, RefusesBadVersionTargetAndHugeCounts) {
    s::ByteWriter w;
    encode(w, sample());
    std::vector<std::byte> bytes(w.bytes().begin(), w.bytes().end());
    {
        auto bad = bytes;
        bad[0] = std::byte{9};
        s::ByteReader r(bad);
        const auto c = s::decode_command(r);
        ASSERT_FALSE(c.has_value());
        EXPECT_NE(c.error().message.find("version"), std::string::npos);
    }
    {
        // units count: offset 1 + 4 + 1 + 4 + 2 + 2 = 14.
        auto bad = bytes;
        bad[14] = std::byte{0xFF};
        bad[15] = std::byte{0xFF};
        bad[16] = std::byte{0xFF};
        bad[17] = std::byte{0x7F};
        s::ByteReader r(bad);
        EXPECT_FALSE(s::decode_command(r).has_value());
    }
    {
        // target kind after 3 units: 18 + 12 = 30.
        auto bad = bytes;
        bad[30] = std::byte{7};
        s::ByteReader r(bad);
        const auto c = s::decode_command(r);
        ASSERT_FALSE(c.has_value());
        EXPECT_NE(c.error().message.find("target"), std::string::npos);
    }
}

TEST(SimCommand, SpawnDataRoundTripsAndRefusesMalformedPayloads) {
    s::SpawnData d;
    d.def = "rifle_squad";
    d.team = 2;
    d.owner = 1;
    d.facing = s::Angle16::from_degrees(90);
    d.radius = s::Fix32::ratio(9, 20);
    d.positions = {{s::Fix32::from_int(1), s::Fix32::from_int(2)}, {s::Fix32::from_int(-3), s::Fix32::zero()}};
    const auto bytes = s::encode_spawn(d);
    const auto back = s::decode_spawn(bytes);
    ASSERT_TRUE(back.has_value()) << back.error().message;
    EXPECT_EQ(*back, d);
    auto trailing = bytes;
    trailing.push_back(std::byte{0});
    EXPECT_FALSE(s::decode_spawn(trailing).has_value());
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        const std::vector<std::byte> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_FALSE(s::decode_spawn(cut).has_value()) << n;
    }
}

TEST(SimCommand, OrderIsTickPlayerSequence) {
    s::Command a;
    s::Command b;
    a.tick = 2;
    b.tick = 3;
    EXPECT_TRUE(s::command_before(a, b));
    b.tick = 2;
    a.player = 1;
    b.player = 0;
    EXPECT_TRUE(s::command_before(b, a));
    b.player = 1;
    a.sequence = 4;
    b.sequence = 5;
    EXPECT_TRUE(s::command_before(a, b));
    EXPECT_FALSE(s::command_before(a, a));
}
