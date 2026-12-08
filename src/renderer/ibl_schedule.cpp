#include "engine/renderer/ibl_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/renderer/ibl_pass.hpp"

namespace engine::renderer {

namespace {

constexpr std::uint32_t k_faces = 6;
constexpr float         k_pi = 3.14159265358979F;

// Faces per step so that a step stays within the slice (at least one).
[[nodiscard]] std::uint32_t faces_per_step(std::uint64_t slice, std::uint64_t samples_per_face) {
    const std::uint64_t n = slice / std::max<std::uint64_t>(samples_per_face, 1);
    return static_cast<std::uint32_t>(std::clamp<std::uint64_t>(n, 1, k_faces));
}

void add(std::vector<IblConvStep>& out, std::uint64_t slice, IblConvKind kind, std::uint32_t mip,
         std::uint64_t samples_per_face) {
    const std::uint32_t per_step = faces_per_step(slice, samples_per_face);
    for (std::uint32_t f = 0; f < k_faces; f += per_step) {
        const std::uint32_t n = std::min(per_step, k_faces - f);
        out.push_back({kind, mip, f, n, samples_per_face * n});
    }
}

} // namespace

std::uint64_t ibl_irradiance_samples_per_texel() {
    const auto phi = static_cast<std::uint64_t>(std::ceil(2.0F * k_pi / k_ibl_irradiance_delta));
    const auto theta = static_cast<std::uint64_t>(std::ceil(0.5F * k_pi / k_ibl_irradiance_delta));
    return phi * theta;
}

std::vector<IblConvStep> make_ibl_schedule(std::uint64_t slice_samples) {
    std::vector<IblConvStep> out;
    const std::uint64_t irr_texels = std::uint64_t{ibl_irradiance_size} * ibl_irradiance_size;
    add(out, slice_samples, IblConvKind::irradiance, 0,
        irr_texels * ibl_irradiance_samples_per_texel());
    for (std::uint32_t mip = 0; mip < prefilter_mip_count; ++mip) {
        const std::uint64_t size = ibl_prefilter_size >> mip;
        // Mip 0 is a mirror copy: one read a texel.
        add(out, slice_samples, IblConvKind::prefilter, mip,
            size * size * (mip == 0 ? 1 : k_ibl_prefilter_samples));
    }
    return out;
}

std::span<const IblConvStep> ibl_convolution_schedule() {
    static const std::vector<IblConvStep> steps = make_ibl_schedule(k_ibl_slice_samples);
    return steps;
}

} // namespace engine::renderer
