#pragma once

// AtmosphereAmbientReadback (#271): after each static bake, AtmospherePass
// copies its transmittance and sky-irradiance LUTs into a host-visible
// buffer and sets an event; a later frame (one or two in flight) polls the
// event and cooks the ambient table (photometry::cook_ambient_table) from
// the copy. The exposure's dusk curve then follows the `atmosphere`
// settings' medium instead of the default one. One copy is in flight at a
// time: a bake while one is pending re-requests the copy once it has landed
// (wants_record), so the newest LUTs always win.

#include <expected>
#include <optional>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::rhi {
class Device;
}

namespace engine::renderer {

class AtmosphereAmbientReadback {
public:
    [[nodiscard]] static std::expected<AtmosphereAmbientReadback, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator);

    AtmosphereAmbientReadback() = default;
    AtmosphereAmbientReadback(AtmosphereAmbientReadback&& other) noexcept;
    AtmosphereAmbientReadback& operator=(AtmosphereAmbientReadback&& other) noexcept;
    AtmosphereAmbientReadback(const AtmosphereAmbientReadback&) = delete;
    AtmosphereAmbientReadback& operator=(const AtmosphereAmbientReadback&) = delete;
    ~AtmosphereAmbientReadback();

    // The LUTs changed (a bake was recorded): copy them on the next record().
    void request() { requested_ = true; }
    // A copy is wanted and none is in flight.
    [[nodiscard]] bool wants_record() const { return requested_ && !pending_; }
    // Records the copy of both LUTs (each in SHADER_READ_ONLY_OPTIMAL, written
    // by commands earlier in the same queue) and the event that marks it done.
    // Leaves both images in SHADER_READ_ONLY_OPTIMAL. Call only when
    // wants_record().
    void record(VkCommandBuffer cmd, VkImage transmittance, VkImage sky_irradiance);
    // The table cooked from the last copy, once the GPU has finished it
    // (nullopt while none has landed since the last poll).
    [[nodiscard]] std::optional<photometry::AmbientTable> poll();

private:
    void destroy();

    VkDevice        device_ = VK_NULL_HANDLE; // non-owning
    rhi::GpuBuffer  buffer_;                  // transmittance RGBA16F, then sky RGBA32F
    VkEvent         done_ = VK_NULL_HANDLE;
    bool            requested_ = false;
    bool            pending_ = false;
};

} // namespace engine::renderer
