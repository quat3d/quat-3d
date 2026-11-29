// The aerial perspective volume's per-frame constants (R27.4), apart from
// the pass so the CPU reference tests can build them without a device.

#include "engine/renderer/aerial_perspective_pass.hpp"

#include <cmath>

namespace engine::renderer {

ApFrameGpu make_ap_frame(const AerialPerspectiveInputs& in) {
    ApFrameGpu f;
    f.inv_view_proj = in.inv_view_proj;
    // In-scattering is linear in the lights: the output scale (sky-view LUT
    // units -> pre-exposed HDR units) folds into them.
    const float scale =
        std::isfinite(in.output_scale) && in.output_scale > 0.0F ? in.output_scale : 1.0F;
    f.sun = {in.sun_to, in.sun_irradiance * scale};
    f.moon = {in.moon_to, in.moon_irradiance * scale};
    const bool fog = in.fog_extinction > 0.0F;
    f.view = {in.camera_radius_km, in.camera_y_m, glm::max(in.fog_start_m, 0.0F), fog ? 1.0F : 0.0F};
    f.height_fog = {glm::max(in.fog_extinction, 0.0F), glm::max(in.fog_height_falloff, 0.0F),
                    in.fog_base_height_m, glm::clamp(in.fog_anisotropy, -0.95F, 0.95F)};
    f.fog_albedo = glm::vec4(glm::clamp(in.fog_albedo, glm::vec3(0.0F), glm::vec3(1.0F)), 0.0F);
    // The volume holds sky-view LUT units x output_scale (= sky_scale x
    // pre-exposure): the fog's scene-unit light comes in pre-exposed.
    const float to_volume = scale / glm::max(in.sky_scale, 1e-6F);
    f.fog_sun = glm::vec4(in.fog_sun_radiance * to_volume, 0.0F);
    f.fog_ambient = glm::vec4(in.fog_ambient * to_volume,
                              in.irradiance != VK_NULL_HANDLE ? in.ibl_intensity * to_volume : 0.0F);
    f.medium = in.medium;
    return f;
}

} // namespace engine::renderer
