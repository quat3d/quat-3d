#pragma once

// AtmosphereAmbientReadback (#271): after each static bake, AtmospherePass
// copies its transmittance and sky-irradiance LUTs into a host-visible
// buffer (with a COPY -> HOST barrier) and, once the submission that
// recorded the copy has completed (its fence waited), cooks the ambient
// table (photometry::cook_ambient_table) from the copy. The exposure's dusk
// curve then follows the `atmosphere` settings' medium instead of the
// default one.
//
// Completion is the fence's, never an event's: the barrier makes the copy
// available to the host domain, and the host may read once the fence that
// covers the submission has been waited (the frame loop waits each slot's
// fence before reusing it). One copy is in flight at a time: a bake while
// one is pending re-requests the copy once it has been consumed
// (wants_record), so the newest LUTs always win.

#include <cstdint>
#include <expected>
#include <optional>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::renderer {

class AtmosphereAmbientReadback {
public:
    [[nodiscard]] static std::expected<AtmosphereAmbientReadback, core::Error>
    create(rhi::GpuAllocator& allocator);

    // The LUTs changed (a bake was recorded): copy them on the next record().
    void request() { requested_ = true; }
    // A copy is wanted and none is in flight.
    [[nodiscard]] bool wants_record() const { return requested_ && !pending_; }
    // A copy is recorded and not yet consumed.
    [[nodiscard]] bool pending() const { return pending_; }
    // Records the copy of both LUTs (each in SHADER_READ_ONLY_OPTIMAL, written
    // by commands earlier in the same queue) and makes it available to the
    // host. Leaves both images in SHADER_READ_ONLY_OPTIMAL. Call only when
    // wants_record().
    void record(VkCommandBuffer cmd, VkImage transmittance, VkImage sky_irradiance);
    // Per-frame poll, called once per frame after the frame loop has waited
    // the fence of the slot it is about to record: the copy recorded
    // `frames_in_flight` frames ago (that slot's previous frame) has
    // completed. Returns the table cooked from it then, else nullopt.
    [[nodiscard]] std::optional<photometry::AmbientTable> poll_frame(std::uint32_t frames_in_flight);
    // The submission holding the copy has completed (a blocking submit
    // waited its fence): the table cooked from it, or nullopt if no copy is
    // pending.
    [[nodiscard]] std::optional<photometry::AmbientTable> poll_completed();

private:
    rhi::GpuBuffer buffer_;           // transmittance RGBA16F, then sky RGBA32F
    std::uint32_t  frames_waited_ = 0; // poll_frame calls since the copy
    bool           requested_ = false;
    bool           pending_ = false;
};

} // namespace engine::renderer
