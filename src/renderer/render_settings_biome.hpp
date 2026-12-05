#pragma once

// Private to render_settings.cpp: the biome rows of the descriptor table
// (R14.4).

#include <array>

#include "render_settings_fields.hpp"

namespace engine::renderer::settings_table {

inline constexpr std::array k_biome_fields = {
    RenderSettingDesc{"biome", "arena_instances", "arena", T::integer, 0.0F,
                      static_cast<float>(BiomeSettings::k_max_arena_instances),
                      static_cast<float>(BiomeSettings{}.arena_instances), "instances",
                      "Placed instances (times each model's parts) the GPU biome can draw at once",
                      &field_ref<&S::biome, &BiomeSettings::arena_instances>},
};

} // namespace engine::renderer::settings_table
