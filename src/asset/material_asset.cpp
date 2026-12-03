#include "engine/asset/material_asset.hpp"

#include "engine/asset/material_parallax.hpp"

#include <utility>

namespace engine::asset {

namespace {

// Uploads `material.params` into a new device-local uniform buffer of its own.
[[nodiscard]] std::expected<void, core::Error> upload_params(MaterialAsset& material,
                                                             rhi::GpuAllocator& allocator,
                                                             const rhi::TransferContext& transfer) {
    auto buffer = rhi::upload_device_buffer(
        allocator, transfer, &material.params, sizeof(PbrMaterialParams),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
    if (!buffer) return std::unexpected(buffer.error());
    material.param_address = rhi::buffer_device_address(transfer.device, *buffer);
    material.param_buffer = std::move(*buffer);
    return {};
}

} // namespace

std::expected<MaterialAsset, core::Error>
upload_material(const PbrMaterialParams& params, MaterialTextures textures,
                rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer) {
    MaterialAsset material;
    material.params = params;
    material.textures = std::move(textures);
    if (auto ok = upload_params(material, allocator, transfer); !ok) {
        return std::unexpected(ok.error());
    }
    return material;
}

std::expected<MaterialAsset, core::Error>
derive_material(const MaterialAsset& base, const PbrMaterialParams& params,
                rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer) {
    // Copy of the base: every field except the GPU parameter buffer, which is
    // the derived material's own. A field added to MaterialAsset is copied here.
    MaterialAsset derived;
    derived.textures = base.textures;
    derived.shader = base.shader; // the authored material shader it draws with (A6)
    // Then the overridden parameters, uploaded into the new buffer.
    derived.params = params;
    if (auto ok = upload_params(derived, allocator, transfer); !ok) {
        return std::unexpected(ok.error());
    }
    return derived;
}

// R28: declared in material_parallax.hpp, defined here beside the asset (the
// parallax parameters' own file stays graphics-free).
bool material_asks_for_relief(const MaterialAsset& material) {
    return material.shader.empty() && material_has_relief(material.params);
}

bool material_draws_relief(const MaterialAsset& material) {
    const AssetHandle<TextureAsset>& height = material.textures.height;
    return material_asks_for_relief(material) && height.valid() && height.is_loaded() &&
           height->valid();
}

} // namespace engine::asset
