#include "engine/renderer/probe_grid.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/gtc/quaternion.hpp>

namespace engine::renderer {

namespace {

constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;

// A camera this far (in spacings) from the volume's centre along an axis
// scrolls it; 0.5 would scroll at every cell boundary.
constexpr float k_scroll_threshold = 0.75F;

[[nodiscard]] int euclid_mod(int a, int n) {
    const int r = a % n;
    return r < 0 ? r + n : r;
}

[[nodiscard]] float sign_not_zero(float v) { return v >= 0.0F ? 1.0F : -1.0F; }

// Mirrors uv across the octahedron's folded edges until it lies in [-1, 1]^2
// (a point just past an edge is the one just inside the opposite fold).
[[nodiscard]] glm::vec2 oct_wrap(glm::vec2 uv) {
    for (int k = 0; k < 2; ++k) {
        if (uv.x < -1.0F) uv = {-2.0F - uv.x, -uv.y};
        if (uv.x > 1.0F) uv = {2.0F - uv.x, -uv.y};
        if (uv.y < -1.0F) uv = {-uv.x, -2.0F - uv.y};
        if (uv.y > 1.0F) uv = {-uv.x, 2.0F - uv.y};
    }
    return uv;
}

// PCG hash (O'Neill 2014's output permutation over an LCG step).
[[nodiscard]] std::uint32_t pcg_hash(std::uint32_t v) {
    const std::uint32_t state = v * 747796405U + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

[[nodiscard]] float unit_float(std::uint32_t v) {
    return static_cast<float>(v >> 8U) * (1.0F / 16777216.0F);
}

} // namespace

ProbeGrid probe_grid_around(const GiSettings& settings, const glm::vec3& camera,
                            const ProbeGrid* previous, int level) {
    const GiSettings s = settings.sanitized();
    ProbeGrid grid;
    grid.counts = {s.probes_xz, s.probes_y, s.probes_xz};
    grid.spacing = s.probe_spacing_m * static_cast<float>(1 << std::clamp(level, 0, 8));
    const glm::vec3 half = glm::vec3(grid.counts - 1) * 0.5F;
    const glm::vec3 cell = camera / grid.spacing;
    const bool same_shape = previous != nullptr && previous->counts == grid.counts &&
                            previous->spacing == grid.spacing;
    for (int a = 0; a < 3; ++a) {
        const int wanted = static_cast<int>(std::lround(cell[a] - half[a]));
        if (same_shape) {
            const float centre = static_cast<float>(previous->base[a]) + half[a];
            if (std::abs(cell[a] - centre) <= k_scroll_threshold) {
                grid.base[a] = previous->base[a];
                continue;
            }
        }
        grid.base[a] = wanted;
    }
    return grid;
}

ProbeCascade probe_cascade_around(const GiSettings& settings, const glm::vec3& camera,
                                  const ProbeCascade* previous) {
    ProbeCascade c;
    c.count = settings.sanitized().cascades;
    for (int l = 0; l < c.count; ++l) {
        const ProbeGrid* prev = previous != nullptr && l < previous->count
                                    ? &previous->levels[static_cast<std::size_t>(l)]
                                    : nullptr;
        c.levels[static_cast<std::size_t>(l)] = probe_grid_around(settings, camera, prev, l);
    }
    return c;
}

glm::vec3 probe_position(const ProbeGrid& grid, const glm::ivec3& local) {
    return glm::vec3(grid.base + local) * grid.spacing;
}

glm::ivec3 probe_storage(const ProbeGrid& grid, const glm::ivec3& local) {
    const glm::ivec3 a = grid.base + local;
    return {euclid_mod(a.x, grid.counts.x), euclid_mod(a.y, grid.counts.y),
            euclid_mod(a.z, grid.counts.z)};
}

std::uint32_t probe_linear_index(const glm::ivec3& counts, const glm::ivec3& slot, int level) {
    return static_cast<std::uint32_t>(slot.x + counts.x * (slot.y + counts.y * slot.z) +
                                      level * counts.x * counts.y * counts.z);
}

glm::ivec2 probe_tile(const glm::ivec3& counts, const glm::ivec3& slot, int level) {
    return {slot.x + counts.x * slot.y, slot.z + level * counts.z};
}

glm::ivec2 probe_atlas_extent(const glm::ivec3& counts, int interior, int levels) {
    return glm::ivec2(counts.x * counts.y, counts.z * levels) * (interior + 2);
}

bool probe_scrolled_in(const ProbeGrid& grid, const glm::ivec3& previous_base,
                       const glm::ivec3& local) {
    const glm::ivec3 a = grid.base + local;
    for (int i = 0; i < 3; ++i) {
        if (a[i] < previous_base[i] || a[i] >= previous_base[i] + grid.counts[i]) return true;
    }
    return false;
}

glm::vec2 oct_encode(const glm::vec3& dir) {
    const float l1 = std::abs(dir.x) + std::abs(dir.y) + std::abs(dir.z);
    glm::vec2 uv = glm::vec2(dir.x, dir.y) / l1;
    if (dir.z < 0.0F) {
        uv = glm::vec2(1.0F - std::abs(uv.y), 1.0F - std::abs(uv.x)) *
             glm::vec2(sign_not_zero(uv.x), sign_not_zero(uv.y));
    }
    return uv;
}

glm::vec3 oct_decode(const glm::vec2& uv) {
    glm::vec3 d(uv.x, uv.y, 1.0F - std::abs(uv.x) - std::abs(uv.y));
    if (d.z < 0.0F) {
        const glm::vec2 xy = glm::vec2(1.0F - std::abs(uv.y), 1.0F - std::abs(uv.x)) *
                             glm::vec2(sign_not_zero(uv.x), sign_not_zero(uv.y));
        d.x = xy.x;
        d.y = xy.y;
    }
    return glm::normalize(d);
}

glm::vec3 oct_texel_direction(const glm::ivec2& texel, int interior) {
    const glm::vec2 uv = (glm::vec2(texel) + 0.5F) / static_cast<float>(interior) * 2.0F - 1.0F;
    return oct_decode(uv);
}

glm::ivec2 oct_border_source(const glm::ivec2& texel, int interior) {
    // Texel centre in [-1, 1] uv (a border texel lies half a texel outside),
    // folded back inside and snapped to the interior texel it lands in.
    const auto n = static_cast<float>(interior);
    const glm::vec2 uv = (glm::vec2(texel - 1) + 0.5F) / n * 2.0F - 1.0F;
    const glm::vec2 wrapped = oct_wrap(uv);
    const glm::ivec2 src = glm::clamp(glm::ivec2(glm::floor((wrapped + 1.0F) * 0.5F * n)),
                                      glm::ivec2(0), glm::ivec2(interior - 1));
    return src + 1;
}

glm::vec3 spherical_fibonacci(std::uint32_t i, std::uint32_t n) {
    const float golden = (std::sqrt(5.0F) * 0.5F + 0.5F) - 1.0F;
    const auto fi = static_cast<float>(i);
    const float t = fi * golden;
    const float phi = k_two_pi * (t - std::floor(t));
    const float cos_theta = 1.0F - (2.0F * fi + 1.0F) / static_cast<float>(n);
    const float sin_theta = std::sqrt(std::clamp(1.0F - cos_theta * cos_theta, 0.0F, 1.0F));
    return {std::cos(phi) * sin_theta, std::sin(phi) * sin_theta, cos_theta};
}

glm::mat3 random_rotation(std::uint32_t seed) {
    const std::uint32_t h1 = pcg_hash(seed);
    const std::uint32_t h2 = pcg_hash(h1);
    const std::uint32_t h3 = pcg_hash(h2);
    const float u1 = unit_float(h1);
    const float u2 = unit_float(h2) * k_two_pi;
    const float u3 = unit_float(h3) * k_two_pi;
    const float a = std::sqrt(1.0F - u1);
    const float b = std::sqrt(u1);
    const glm::quat q(b * std::cos(u3), a * std::sin(u2), a * std::cos(u2), b * std::sin(u3));
    return glm::mat3_cast(glm::normalize(q));
}

VoxelVolume voxel_volume_for(const ProbeGrid& grid) {
    // Twice the probe volume's extent (a margin of half of it on each side).
    const glm::vec3 span = glm::vec3(grid.counts) * grid.spacing * 2.0F;
    float voxel = grid.spacing / 3.0F;
    for (int a = 0; a < 3; ++a) {
        voxel = std::max(voxel, span[a] / static_cast<float>(k_voxel_dims_max[a]));
    }
    VoxelVolume v;
    v.voxel_size = voxel;
    for (int a = 0; a < 3; ++a) {
        v.dims[a] = std::min(k_voxel_dims_max[a],
                             static_cast<int>(std::ceil(span[a] / voxel - 1e-3F)));
    }
    const glm::vec3 centre = grid.min_corner() + grid.extent() * 0.5F;
    v.base = glm::ivec3(glm::round(centre / voxel)) - v.dims / 2;
    return v;
}

VoxelRegion full_region(const VoxelVolume& volume) {
    return {glm::ivec3(0), volume.dims - 1};
}

VoxelRegion region_of_box(const VoxelVolume& volume, const glm::vec3& lo, const glm::vec3& hi,
                          int margin) {
    if (!(volume.voxel_size > 0.0F)) return {};
    const glm::vec3 origin = volume.min_corner();
    // Clamp in float first: a far box must not overflow the int conversion.
    const glm::vec3 limit = glm::vec3(volume.dims) + 1.0F;
    const glm::vec3 a = glm::clamp((lo - origin) / volume.voxel_size, glm::vec3(-1.0F), limit);
    const glm::vec3 b = glm::clamp((hi - origin) / volume.voxel_size, glm::vec3(-1.0F), limit);
    VoxelRegion r;
    r.lo = glm::max(glm::ivec3(glm::floor(a)) - margin, glm::ivec3(0));
    r.hi = glm::min(glm::ivec3(glm::floor(b)) + margin, volume.dims - 1);
    return r;
}

VoxelRegion region_union(const VoxelRegion& a, const VoxelRegion& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    return {glm::min(a.lo, b.lo), glm::max(a.hi, b.hi)};
}

GpuVoxelScene make_gpu_voxel_scene(const VoxelVolume& volume, const glm::vec3& terrain_albedo,
                                   std::span<const VoxelRegion> clips, int z_offset) {
    GpuVoxelScene c;
    c.base = {volume.base, volume.voxel_count()};
    c.dims = {volume.dims, z_offset};
    c.voxel = {volume.voxel_size, volume.voxel_size > 0.0F ? 1.0F / volume.voxel_size : 0.0F, 0.0F,
               0.0F};
    c.terrain_albedo = {glm::clamp(terrain_albedo, glm::vec3(0.0F), glm::vec3(1.0F)), 0.0F};
    int n = 0;
    for (const VoxelRegion& clip : clips) {
        if (clip.empty() || n == k_voxel_clip_slots) continue;
        c.clip_lo[static_cast<std::size_t>(n)] = {clip.lo, 0};
        c.clip_hi[static_cast<std::size_t>(n)] = {clip.hi, 0};
        ++n;
    }
    c.clips = {n, 0, 0, 0};
    return c;
}

int probe_update_phase(const glm::ivec3& lattice, int period) {
    const int p = std::max(period, 1);
    // Reduced per axis first: no overflow, and negative coordinates wrap.
    const auto wrap = [p](long long v) { return static_cast<int>(((v % p) + p) % p); };
    return wrap(wrap(lattice.x) + 11LL * wrap(lattice.y) + 13LL * wrap(lattice.z));
}

bool probe_updates(const glm::ivec3& lattice, int period, std::uint32_t frame, bool restart) {
    const int p = std::max(period, 1);
    return restart || p == 1 ||
           probe_update_phase(lattice, p) == static_cast<int>(frame % static_cast<std::uint32_t>(p));
}

GpuProbeVolume make_gpu_probe_volume(const ProbeCascade& cascade, const ProbeCascade& previous,
                                     bool restart, const GiSettings& settings,
                                     std::uint32_t frame, float distance_error) {
    const GiSettings s = settings.sanitized();
    const ProbeGrid& finest = cascade.finest();
    GpuProbeVolume c;
    c.counts = {finest.counts, finest.probe_count()};
    c.info = {cascade.count, s.rays_per_probe, static_cast<int>(frame), restart ? 1 : 0};
    // Rays reach through the coarsest level's voxel volume.
    const VoxelVolume voxels =
        voxel_volume_for(cascade.levels[static_cast<std::size_t>(cascade.count - 1)]);
    const float max_distance = glm::length(glm::vec3(voxels.dims)) * voxels.voxel_size;
    c.params = {max_distance, s.intensity, s.relocation ? 1.0F : 0.0F,
                s.classification ? 1.0F : 0.0F};
    // A probe updated every `period` frames keeps hysteresis^period of its
    // history per update: the same decay per frame as a full update.
    const int period = s.update_period;
    c.blend = {std::pow(s.hysteresis, static_cast<float>(period)), s.enabled ? 1.0F : 0.0F,
               std::max(distance_error, 0.0F), 0.0F};
    const glm::mat3 r = random_rotation(frame);
    c.rotation = {glm::vec4(r[0], 0.0F), glm::vec4(r[1], 0.0F), glm::vec4(r[2], 0.0F)};
    c.atlas = {k_irradiance_texels, k_visibility_texels, period,
               static_cast<int>(frame % static_cast<std::uint32_t>(period))};
    for (int l = 0; l < cascade.count; ++l) {
        const auto i = static_cast<std::size_t>(l);
        const ProbeGrid& g = cascade.levels[i];
        const bool known = !restart && l < previous.count && previous.levels[i].counts == g.counts &&
                           previous.levels[i].spacing == g.spacing;
        c.levels[i].base = {g.base, 0};
        c.levels[i].prev_base = {known ? previous.levels[i].base : g.base, known ? 0 : 1};
        c.levels[i].spacing = {g.spacing, s.normal_bias * g.spacing, s.view_bias * g.spacing,
                               g.spacing};
    }
    return c;
}

} // namespace engine::renderer
