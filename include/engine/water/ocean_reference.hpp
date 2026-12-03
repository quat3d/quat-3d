#pragma once

// Ocean surface CPU reference (ROADMAP R16.1): the deterministic evaluation of
// the FFT ocean that physics (buoyancy) uses and the GPU is tested against.
//
// Each cascade's spectrum evolves in time (Tessendorf 2001, eq. 26, with the
// time sign flipped so that waves travel along k, i.e. downwind, for the
// field h(x) = sum h(k) e^{i k.x}):
//
//   h(k, t) = h0(k) e^{-i w t} + conj(h0(-k)) e^{i w t}
//
// with w = 2 pi steps(k) / k_ocean_repeat_s, so the phase is
// 2 pi fract(steps(k) * tau) for tau = fract(t / k_ocean_repeat_s): the CPU
// wraps t in double precision and the GPU never sees a large time. The
// horizontal "choppy" displacement is D(k, t) = i (k / |k|) h(k, t)
// (Tessendorf eq. 29, signed so that a single wave A cos(k.x) moves its
// points by -k_hat A sin(k.x): the Gerstner wave, sharp crests and flat
// troughs), scaled by the choppiness lambda. One inverse FFT of
// h + i Dx and one of Dz + i dh/dx give the four real fields (both spectra
// are Hermitian, so each packed transform carries two real outputs). The GPU
// computes the same two transforms plus two more for the slope and Jacobian
// terms it shades with.
//
// The surface particles' velocity (R16.3) is the analytic time derivative
// of the same evolution (Tessendorf's eq. 26 and 29 differentiated in time;
// linear Airy waves, whose particles move with w times the displacement's
// amplitude), d/dt h(k, t) = -i w (h0 e^{-i w t} - conj(h0(-k)) e^{i w t})
// and d/dt D = i k_hat d/dt h, packed and transformed exactly like
// the displacement (two more inverse FFTs per cascade, on request): exact,
// where differencing snapshots in time would lag by half a step.
//
// Texel (i, j) of a cascade lies at world (x, z) = (i, j) * L / N; the field
// repeats every L metres. Sampling is bilinear with periodic wrap, exactly
// as the GPU's repeat sampler (texel centres at uv = (i + 0.5) / N).

#include <complex>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/water/ocean_spectrum.hpp"

namespace engine::water {

// In-place unnormalised inverse DFT (x_j = sum_k X_k e^{+2 pi i jk / N}) of an
// N x N row-major grid; N a power of two. Radix-2, twiddles in double.
void inverse_fft_2d(std::span<std::complex<float>> grid, std::uint32_t n);
// e^{+2 pi i k / n} for k < n / 2: the twiddle table of an n-point transform.
[[nodiscard]] std::vector<std::complex<float>> fft_twiddles(std::size_t n);
void inverse_fft_1d(std::span<std::complex<float>> line,
                    std::span<const std::complex<float>> twiddles);

// fract(t / k_ocean_repeat_s), the time coordinate both sides evolve with.
[[nodiscard]] float ocean_time_fraction(double time_s);

struct OceanSurfaceParams {
    OceanSpectrumParams spectrum;
    OceanCascadeLayout  layout;
    float choppiness = 0.9F; // lambda: horizontal displacement scale (0 = round crests)
};

[[nodiscard]] bool same_surface(const OceanSurfaceParams& a, const OceanSurfaceParams& b);

class OceanReference;

// One cascade's displacement at one time: (dx, h, dz) per texel, metres,
// choppiness applied. The 2D inverse FFT runs along z first, over only the
// columns (kx) the cascade's band reaches (about a quarter of them for the
// long-wave cascades), then along x one row at a time, on demand: physics
// pays only for the rows its sample points touch. A row's values do not
// depend on which other rows were resolved.
class CascadeField {
public:
    // Evolves cascade `c` of `ref` to `time_s` and runs the column transforms;
    // with `velocity`, also those of the displacement's time derivative.
    void prepare(const OceanReference& ref, int c, double time_s, bool velocity = false);
    // Resolves every row (the GPU comparison and tests).
    void resolve_all();
    // Resolves the rows bilinear samples with world z in [z_min, z_max] read
    // (all of them when the span covers the patch).
    void resolve_rows(float z_min, float z_max);

    [[nodiscard]] std::uint32_t resolution() const { return resolution_; }
    [[nodiscard]] float patch_m() const { return patch_m_; }
    [[nodiscard]] std::uint32_t rows_resolved() const { return rows_resolved_; }

    [[nodiscard]] bool has_velocity() const { return velocity_; }
    // Airy's depth decay of this cascade's orbital velocity, e^{-k depth}:
    // the spectrum's velocity_k.
    [[nodiscard]] float velocity_k() const { return velocity_k_; }

    [[nodiscard]] glm::vec3 texel(std::uint32_t i, std::uint32_t j); // resolves row j
    [[nodiscard]] glm::vec3 sample(glm::vec2 xz);                     // bilinear, periodic
    // d(displacement)/dt, m/s (zero unless prepared with velocity).
    [[nodiscard]] glm::vec3 velocity_texel(std::uint32_t i, std::uint32_t j);
    [[nodiscard]] glm::vec3 sample_velocity(glm::vec2 xz);

private:
    void resolve_row(std::uint32_t j);

    const CascadeSpectrum* spectrum_ = nullptr;
    std::uint32_t resolution_ = 0;
    float patch_m_ = 0.0F;
    float choppiness_ = 0.0F;
    std::uint32_t rows_resolved_ = 0;
    // Column-transformed packed spectra, [active column][z]: h + i Dx and Dz.
    std::vector<std::complex<float>> columns_a_;
    std::vector<std::complex<float>> columns_b_;
    std::vector<std::complex<float>> twiddles_;
    std::vector<std::complex<float>> row_a_; // scratch of resolve_row
    std::vector<std::complex<float>> row_b_;
    std::vector<glm::vec3> displacement_; // N x N, row-major
    // The time derivative (R16.3): d/dt (h + i Dx) and d/dt Dz, and per texel.
    bool  velocity_ = false;
    float velocity_k_ = 0.0F;
    std::vector<std::complex<float>> columns_c_;
    std::vector<std::complex<float>> columns_d_;
    std::vector<glm::vec3> velocity_field_;
    std::vector<std::uint8_t> row_ready_;
};

// The spectra of every cascade, rebuilt when the sea state changes.
class OceanReference {
public:
    // Rebuilds the spectra when `params` differs from the current ones.
    // Returns false (and keeps nothing) for an invalid layout.
    bool configure(const OceanSurfaceParams& params);
    [[nodiscard]] bool configured() const { return !spectra_.empty(); }
    [[nodiscard]] const OceanSurfaceParams& params() const { return params_; }
    [[nodiscard]] std::span<const CascadeSpectrum> spectra() const { return spectra_; }

    // The whole displacement of cascade `c` at `time_s`.
    void evaluate(int c, double time_s, CascadeField& out) const;

private:
    OceanSurfaceParams params_{};
    std::vector<CascadeSpectrum> spectra_;
};

// The surface at one instant, from the first `cascade_count` cascades
// (physics leaves out the shortest waves; see OceanBuoyancy).
class OceanSnapshot {
public:
    void prepare(const OceanReference& ref, double time_s, int cascade_count, bool velocity = false);
    [[nodiscard]] bool has_velocity() const;

    [[nodiscard]] double time_s() const { return time_s_; }
    [[nodiscard]] int cascade_count() const { return static_cast<int>(cascades_.size()); }
    [[nodiscard]] CascadeField& cascade(int c) { return cascades_[static_cast<std::size_t>(c)]; }

    // Summed displacement of the undisplaced grid point at `xz`.
    [[nodiscard]] glm::vec3 displacement(glm::vec2 xz);
    // The surface elevation above sea level at world `xz`: inverts the
    // horizontal displacement by fixed-point iteration (x0 = xz - D(x0)),
    // which converges while the surface does not fold over itself
    // (|lambda dD/dx| < 1, the same condition as no foam).
    [[nodiscard]] float height(glm::vec2 xz, int iterations = 6);
    // The undisplaced grid point the surface over world `xz` came from (the
    // inversion height() performs); height(xz) == displacement(source(xz)).y.
    [[nodiscard]] glm::vec2 source(glm::vec2 xz, int iterations = 6);
    // The velocity of the water particle from `source` (R16.3), `depth`
    // metres below the surface: each cascade's surface velocity times
    // e^{-k_c depth} (Airy's decay with that cascade's velocity_k; no decay
    // at or above the surface). Zero unless prepared with velocity.
    [[nodiscard]] glm::vec3 velocity_at_source(glm::vec2 source, float depth = 0.0F);

private:
    std::vector<CascadeField> cascades_;
    double time_s_ = 0.0;
};

} // namespace engine::water
