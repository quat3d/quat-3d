// Floating-point contraction is off project-wide (#101, root CMakeLists.txt,
// engine_flags): a*b+c rounds twice, never once as a fused multiply-add, on
// every compiler and architecture. engine_tests links engine_flags like every
// engine library, so this translation unit is compiled with the same rule.
//
// The operands make the two roundings differ: a*a = 1 + 2^-11 + 2^-24 lies
// exactly half an ulp above 1 + 2^-11, so the separately rounded product
// ties to even (1 + 2^-11) and the sum is 0, while a fused multiply-add
// keeps the 2^-24. Clang's default (-ffp-contract=on) fuses this expression
// wherever the target has FMA: arm64 (the macOS runners) and x86-64 with
// -mfma. On x86-64 without FMA both forms give 0, so this fails before #101
// only on arm64, which is exactly the platform that diverged.

#include <cmath>

#include <gtest/gtest.h>

namespace {

// The operands are read from volatiles, so the expression is evaluated at
// run time as compiled (constant folding would not tell).
template <typename T> T multiply_add(T a, T b, T c) { return a * b + c; }

TEST(FpContraction, FloatMultiplyAddRoundsTwice) {
    volatile float a = 1.0F + 0x1p-12F;
    volatile float c = -(1.0F + 0x1p-11F);
    EXPECT_EQ(multiply_add<float>(a, a, c), 0.0F) << "a*b+c was fused into an FMA";
    // The fused result, written out explicitly, is what code that wants an
    // FMA must ask for.
    EXPECT_EQ(std::fma(static_cast<float>(a), static_cast<float>(a), static_cast<float>(c)),
              0x1p-24F);
}

TEST(FpContraction, DoubleMultiplyAddRoundsTwice) {
    volatile double a = 1.0 + 0x1p-27;
    volatile double c = -(1.0 + 0x1p-26);
    EXPECT_EQ(multiply_add<double>(a, a, c), 0.0) << "a*b+c was fused into an FMA";
    EXPECT_EQ(std::fma(static_cast<double>(a), static_cast<double>(a), static_cast<double>(c)),
              0x1p-54);
}

} // namespace
