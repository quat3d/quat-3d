// glTF KHR_materials_diffuse_transmission (#164): the factor reaches
// PbrMaterialParams::diffuse_transmission (the GBuffer's emissive.a, lit by
// lib/diffuse_transmission.slang); materials without it stay opaque (0).

#include <cstddef>
#include <span>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;

std::span<const std::byte> bytes(const std::string& text) {
    return {reinterpret_cast<const std::byte*>(text.data()), text.size()};
}

TEST(GltfDiffuseTransmission, FactorReachesTheMaterialParams) {
    const std::string text =
        R"({"asset":{"version":"2.0"},)"
        R"("extensionsUsed":["KHR_materials_diffuse_transmission"],)"
        R"("materials":[)"
        R"({"extensions":{"KHR_materials_diffuse_transmission":{"diffuseTransmissionFactor":0.6}}},)"
        R"({"pbrMetallicRoughness":{"baseColorFactor":[0.2,0.5,0.1,1.0]}}]})";
    auto mats = s::GltfLoader::load_material_data_from_memory(bytes(text), ".");
    ASSERT_OK(mats);
    ASSERT_EQ(mats->size(), 2U);
    EXPECT_FLOAT_EQ((*mats)[0].params.diffuse_transmission, 0.6F);
    EXPECT_FLOAT_EQ((*mats)[1].params.diffuse_transmission, 0.0F); // absent: opaque
    // Diffuse transmission is not glass: the material stays in the deferred path.
    EXPECT_EQ((*mats)[0].params.flags & engine::asset::material_transmission, 0U);
}

} // namespace
