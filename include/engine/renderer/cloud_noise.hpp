#pragma once

// CPU mirror of the cloud noise (ROADMAP R13.4; lib/cloud_noise.slang).
//
// The volumetric clouds read four baked, tileable textures (Schneider's
// Nubis layout, see cloud_noise.slang): the 128³ base volume
// (Perlin-Worley + Worley fBm), the 32³ detail volume, a 128² curl-noise
// texture and a 512² weather-noise texture. CloudNoisePass bakes them on
// the GPU; these functions are the reference they are tested against, and
// bake_cloud_noise_cpu() + the samplers below let CPU references of the
// cloud density (cloud shadows, the march) read the same quantised texels
// with the same REPEAT trilinear filtering the GPU uses.
//
// Integer hashing (pcg3d) makes the lattices identical on both sides; the
// float interpolation may differ by rounding only.

#include <bit>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace engine::renderer::cloud_noise {

inline constexpr std::uint32_t k_base_size = 128;   // base volume edge (texels)
inline constexpr std::uint32_t k_detail_size = 32;  // detail volume edge
// Mip levels of the detail volume (32, 16, 8, 4, 2, 1): the march samples
// the level its footprint covers (lib/clouds.slang cloud_detail_lod).
inline constexpr std::uint32_t k_detail_mips = 6;
inline constexpr std::uint32_t k_curl_size = 128;   // curl texture edge
inline constexpr std::uint32_t k_weather_size = 512; // weather texture edge
// The bakes evaluate texel centres as (i + 0.5) * (1 / size), exact only for
// a power-of-two edge (#450); the detail's mip chain halves its edge.
static_assert(std::has_single_bit(k_base_size) && std::has_single_bit(k_detail_size) &&
              std::has_single_bit(k_curl_size) && std::has_single_bit(k_weather_size));

inline constexpr std::uint32_t k_seed_perlin = 3;
inline constexpr std::uint32_t k_seed_worley = 11;
inline constexpr std::uint32_t k_seed_detail = 29;
inline constexpr std::uint32_t k_seed_curl = 41;
inline constexpr std::uint32_t k_seed_weather = 53;

// CLOUD_WEATHER_LO / HI and CLOUD_SHAPE_LO / HI of lib/cloud_noise.slang:
// the measured ranges stretched to [0, 1].
inline constexpr float k_weather_lo = 0.55F;
inline constexpr float k_weather_hi = 0.92F;
inline constexpr float k_shape_lo = 0.70F;
inline constexpr float k_shape_hi = 0.93F;

[[nodiscard]] glm::uvec3 pcg3d(glm::uvec3 v);
[[nodiscard]] glm::vec3 hash33(glm::uvec3 c, std::uint32_t seed);
[[nodiscard]] float gradient_noise(glm::vec3 p, int period, std::uint32_t seed);
[[nodiscard]] float worley_noise(glm::vec3 p, int period, std::uint32_t seed);
[[nodiscard]] float remap(float v, float lo, float hi, float new_lo, float new_hi);
[[nodiscard]] float worley_fbm(glm::vec3 uvw, int freq, std::uint32_t seed);
[[nodiscard]] float perlin_fbm(glm::vec3 uvw, int freq, int octaves, std::uint32_t seed);

// The texel functions the bake evaluates at texel centres (uvw in [0, 1)).
[[nodiscard]] glm::vec4 base_noise(glm::vec3 uvw);
[[nodiscard]] glm::vec4 detail_noise(glm::vec3 uvw);
[[nodiscard]] glm::vec2 curl_noise(glm::vec2 uv);
[[nodiscard]] glm::vec4 weather_noise(glm::vec2 uv);

// One baked texel: RGBA16 UNORM (cloud_noise_pass.hpp cloud_noise_format).
// 8 bits were not enough (#223): the base shape is remapped from a 0.23-wide
// band to 0..1 and the surviving density renormalised by the coverage
// (lib/clouds.slang cloud_density), a gain of ~10 at fair-weather coverage,
// so one UNORM8 step moved the density by ~0.04 and the quantised field's
// terraces, seen edge-on through kilometres of cloud, printed vertical
// streaks. One UNORM16 step moves it by ~1.5e-4.
using Texel = glm::u16vec4;
inline constexpr float k_texel_max = 65535.0F;

// UNORM16 quantisation, round half up: the bits the bakes store
// (lib/cloud_noise.slang unorm16_bits, through an integer view).
[[nodiscard]] std::uint16_t to_unorm16(float v);

// Baked textures, texel-for-texel what CloudNoisePass writes (RGBA16 UNORM;
// curl stored as RG in an RGBA texel, ba = 0, 1).
struct Volumes {
    std::vector<Texel> base;    // k_base_size³, x fastest
    std::vector<Texel> detail;  // k_detail_size³
    // Detail levels 1 .. k_detail_mips - 1 (level i is (k_detail_size >> i)³),
    // each the 2x2x2 box mean of the level above (downsample_volume).
    std::vector<std::vector<Texel>> detail_mips;
    std::vector<Texel> curl;    // k_curl_size²
    std::vector<Texel> weather; // k_weather_size²
    // Fractional bits of the filter weights when sampled (0 = exact). Vulkan
    // lets linear filtering quantise them to the device's
    // subTexelPrecisionBits (at least 4; 8 on lavapipe); a GPU comparison
    // sets it so the reference filters as the device does.
    std::uint32_t sub_texel_bits = 0;
    // Added to every filtered sample (then clamped to [0, 1]); 0 normally.
    // Precision tests evaluate the reference at +-1.5 UNORM8 steps to bound
    // what a device that filters at 8-bit precision may return.
    float filter_bias = 0.0F;
};

// Bakes every texture on the CPU (multi-threaded; ~1 s in release). With
// `base_only_slices` > 0 only that many z slices of the base volume are
// baked (tests that look at a few texels), the rest left zero.
[[nodiscard]] Volumes bake_cpu(std::uint32_t base_only_slices = 0);

// Trilinear / bilinear REPEAT sampling of a baked texture at normalised
// coordinates, as a Vulkan linear sampler with REPEAT addressing filters it
// (texel centres at (i + 0.5) / size). Returns values in [0, 1]. With
// `sub_texel_bits` > 0 the weights are rounded to that many fractional bits;
// `bias` is added to the result (clamped to [0, 1]).
[[nodiscard]] glm::vec4 sample3d(const std::vector<Texel>& texels, std::uint32_t size,
                                 glm::vec3 uvw, std::uint32_t sub_texel_bits = 0,
                                 float bias = 0.0F);
// The next mip level of a power-of-two volume of edge `size`: each texel is
// the mean of the 2x2x2 texels it covers, in integers to the nearest step
// with ties up, (sum + 4) >> 3: the bits cloud_noise_mip.slang writes.
[[nodiscard]] std::vector<Texel> downsample_volume(const std::vector<Texel>& texels,
                                                         std::uint32_t size);

// The detail volume sampled at a fractional mip level `lod` (0 = full
// resolution; clamped to the chain): trilinear within the two nearest
// levels, linear between them, as a sampler with a linear mip mode filters.
[[nodiscard]] glm::vec4 sample_detail(const Volumes& v, glm::vec3 uvw, float lod);

[[nodiscard]] glm::vec4 sample2d(const std::vector<Texel>& texels, std::uint32_t size,
                                 glm::vec2 uv, std::uint32_t sub_texel_bits = 0,
                                 float bias = 0.0F);

} // namespace engine::renderer::cloud_noise
