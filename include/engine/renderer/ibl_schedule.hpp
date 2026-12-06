#pragma once

// The convolution steps of one DynamicIbl cycle (#673). The probe refreshes
// one step a frame; the environment bake is already cut into equal tiles, but
// the diffuse convolution (about 4000 samples per output texel) and the
// prefilter's first rough mips are far heavier than a tile, and as one step
// each they were the 4-5x `ibl_step` frames of #673. They are cut here into
// slices of at most `k_ibl_slice_samples` environment reads: the irradiance
// map a face at a time, a mip of the prefiltered specular map a few faces at
// a time (the small mips whole). A step is one dispatch.

#include <cstdint>
#include <span>
#include <vector>

namespace engine::renderer {

// Most environment-cube reads one convolution step makes. The irradiance of
// one face (16 x 16 texels x 4032 reads) is the largest unit, about 1.03M.
inline constexpr std::uint64_t k_ibl_slice_samples = 1'100'000;

// Reads per output texel: the irradiance's hemisphere walk (mirrors the
// angular step of ibl_irradiance.slang), the prefilter's importance samples
// (ibl_prefilter.slang's PREFILTER_SAMPLES), one for the mirror mip 0.
inline constexpr float         k_ibl_irradiance_delta = 0.05F;
inline constexpr std::uint32_t k_ibl_prefilter_samples = 128;
[[nodiscard]] std::uint64_t ibl_irradiance_samples_per_texel();

enum class IblConvKind : std::uint8_t { irradiance, prefilter };

struct IblConvStep {
    IblConvKind   kind = IblConvKind::irradiance;
    std::uint32_t mip = 0;        // prefilter: the mip written (0 for irradiance)
    std::uint32_t face_first = 0; // faces [face_first, face_first + face_count)
    std::uint32_t face_count = 0;
    std::uint64_t samples = 0;    // environment reads this step makes
};

// The schedule for slices of at most `slice_samples` reads (a slice below one
// face's work still gets one face a step). A cycle with a slice of
// `UINT64_MAX` is the unsliced reference: one dispatch per map or mip.
[[nodiscard]] std::vector<IblConvStep> make_ibl_schedule(std::uint64_t slice_samples);

// The steps in cycle order: the irradiance faces, then mip 0 of the
// prefiltered map to its last mip. The first prefilter step is mip 0 and the
// last is the last mip (the cycle's layout transitions hang on them).
[[nodiscard]] std::span<const IblConvStep> ibl_convolution_schedule();

} // namespace engine::renderer
