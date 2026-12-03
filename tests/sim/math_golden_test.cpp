// The fixed-point math is bit-identical on every platform (ROADMAP G21.0,
// docs/design/rts.md §4.3 and §9.5): every operation's results over a large
// sweep hash to golden values computed on Linux / clang, which CI checks on
// Windows (MSVC) and macOS (Apple clang, arm64). Spot values come first, so
// a platform that differs names the first operation it gets wrong. Modelled
// on tests/water/ocean_golden_test.cpp. A change here is a change to the
// simulation's results: update the values only on purpose, and say so in
// the PR.

#include <cstddef>
#include <cstdint>
#include <ios>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/xxhash64.hpp"
#include "engine/sim/angle.hpp"
#include "engine/sim/fixed.hpp"
#include "engine/sim/rng.hpp"

namespace s = engine::sim;
using s::Angle16;
using s::Fix32;
using s::FixVec2;

namespace {

// Little-endian bytes, explicitly, so the hash does not depend on the host.
struct Bytes {
    std::vector<std::byte> data;
    void u64(std::uint64_t v) {
        for (int k = 0; k < 8; ++k) data.push_back(static_cast<std::byte>((v >> (8 * k)) & 0xFFU));
    }
    void i32(std::int32_t v) { u64(static_cast<std::uint32_t>(v)); }
    [[nodiscard]] std::uint64_t hash() const { return engine::core::xxhash64(std::span<const std::byte>(data)); }
};

std::uint64_t sweep_trig() {
    Bytes b;
    for (std::uint32_t r = 0; r < 65536U; ++r) {
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>(r));
        b.i32(s::sin(a).raw());
        b.i32(s::cos(a).raw());
    }
    return b.hash();
}

std::uint64_t sweep_atan2() {
    Bytes b;
    s::SimRng rng(101U);
    for (int i = 0; i < 100000; ++i) {
        const std::int32_t y = static_cast<std::int32_t>(rng.next_u32());
        const std::int32_t x = static_cast<std::int32_t>(rng.next_u32());
        b.u64(s::atan2_raw(y, x).raw());
        b.u64(s::atan2_raw(y >> 20, x >> 20).raw()); // small magnitudes too
    }
    return b.hash();
}

std::uint64_t sweep_arithmetic() {
    Bytes b;
    s::SimRng rng(202U);
    for (int i = 0; i < 100000; ++i) {
        // |x|, |y| <= 64 and |y| >= 1/4: products and quotients stay in range
        // (debug builds assert on overflow).
        const Fix32 x = Fix32::from_raw(rng.range(-(1 << 22), 1 << 22));
        const std::int32_t y_raw = rng.range(-(1 << 22), 1 << 22);
        const Fix32 y = Fix32::from_raw(y_raw < 0 ? y_raw - (1 << 14) : y_raw + (1 << 14));
        b.i32((x * y).raw());
        b.i32((x / y).raw());
        b.i32(s::sqrt(s::abs(x)).raw());
        const FixVec2 v{x, y};
        const FixVec2 n = s::normalized(v);
        b.i32(n.x.raw());
        b.i32(n.y.raw());
        b.i32(s::length(v).raw());
        const Angle16 a = Angle16::from_raw(static_cast<std::uint16_t>(rng.next_u32() & 0xFFFFU));
        const FixVec2 r = s::rotate(v, a);
        b.i32(r.x.raw());
        b.i32(r.y.raw());
        const std::uint64_t big = (static_cast<std::uint64_t>(rng.next_u32()) << 32U) | rng.next_u32();
        b.u64(s::isqrt_floor(big));
    }
    return b.hash();
}

std::uint64_t sweep_rng() {
    Bytes b;
    s::SimRng rng(303U, 7U);
    for (int i = 0; i < 100000; ++i) {
        const std::uint32_t raw = rng.next_u32();
        const std::uint32_t bounded = rng.below(1000003U);
        const std::int32_t ranged = rng.range(-50, 50);
        b.u64(raw);
        b.u64(bounded);
        b.i32(ranged);
    }
    b.u64(rng.state());
    return b.hash();
}

} // namespace

TEST(SimMathGolden, SpotValues) {
    EXPECT_EQ(s::sin(Angle16::from_raw(1)).raw(), 6);
    EXPECT_EQ(s::sin(Angle16::from_raw(12345)).raw(), 60683); // true value 60683.6: interpolation, within 1
    EXPECT_EQ(s::cos(Angle16::from_raw(777)).raw(), 65354);
    EXPECT_EQ(s::atan2_raw(123456789, -987654321).raw(), 31471);
    EXPECT_EQ(s::atan2_raw(-5, 3).raw(), 54789);
    EXPECT_EQ((Fix32::from_raw(-1234567) * Fix32::from_raw(987654)).raw(), -18605424);
    EXPECT_EQ((Fix32::from_raw(-1234567) / Fix32::from_raw(89)).raw(), -909085201);
    EXPECT_EQ(s::sqrt(Fix32::from_raw(1234567)).raw(), 284444);
    EXPECT_EQ(s::isqrt_floor(0x123456789abcdef0ULL), 1145324612U);
    s::SimRng rng(303U, 7U);
    const std::uint32_t first = rng.next_u32();
    const std::uint32_t bounded = rng.below(1000003U);
    EXPECT_EQ(first, 3197844198U);
    EXPECT_EQ(bounded, 400761U);
}

TEST(SimMathGolden, SweepsHashToGoldenValues) {
    const std::uint64_t trig = sweep_trig();
    const std::uint64_t atan = sweep_atan2();
    const std::uint64_t arith = sweep_arithmetic();
    const std::uint64_t rng = sweep_rng();
    // Hex in the message, so a mismatch on another OS can be read (and,
    // when intended, pasted) from the CI log.
    EXPECT_EQ(trig, 0x4da807ca25923e77ULL) << "trig 0x" << std::hex << trig;
    EXPECT_EQ(atan, 0xc667638a32de7298ULL) << "atan2 0x" << std::hex << atan;
    EXPECT_EQ(arith, 0x9881655030e5356dULL) << "arithmetic 0x" << std::hex << arith;
    EXPECT_EQ(rng, 0xe6f60c03dfc502cbULL) << "rng 0x" << std::hex << rng;
}
