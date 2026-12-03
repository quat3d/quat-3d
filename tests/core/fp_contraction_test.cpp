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
// -mfma. It also folds a contracted expression whose operands are known at
// compile time as a fused multiply-add on every target, x86-64 without FMA
// included: an optimised build then gives 2^-24 where the same expression
// evaluated at run time (or in a debug build) gives 0.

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

// Constant operands after inlining: clang -O2 with -ffp-contract=on folds
// llvm.fmuladd as a fused operation even on x86-64 without FMA, so this
// failed before #101 in Linux and Windows release builds too.
TEST(FpContraction, ConstantFoldedMultiplyAddRoundsTwice) {
    EXPECT_EQ(multiply_add(1.0F + 0x1p-12F, 1.0F + 0x1p-12F, -(1.0F + 0x1p-11F)), 0.0F)
        << "a*b+c with constant operands was folded as an FMA";
    EXPECT_EQ(multiply_add(1.0 + 0x1p-27, 1.0 + 0x1p-27, -(1.0 + 0x1p-26)), 0.0)
        << "a*b+c with constant operands was folded as an FMA";
}

TEST(FpContraction, DoubleMultiplyAddRoundsTwice) {
    volatile double a = 1.0 + 0x1p-27;
    volatile double c = -(1.0 + 0x1p-26);
    EXPECT_EQ(multiply_add<double>(a, a, c), 0.0) << "a*b+c was fused into an FMA";
    EXPECT_EQ(std::fma(static_cast<double>(a), static_cast<double>(a), static_cast<double>(c)),
              0x1p-54);
}

} // namespace
