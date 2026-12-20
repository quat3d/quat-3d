# ---------------------------------------------------------------------------
# engine_renderer — high-level passes built on the RHI. Starts with the deferred
# GBuffer pass (mesh_pass); lighting/tonemap/imgui passes follow in later slices.
# ---------------------------------------------------------------------------
add_library(engine_renderer STATIC
    csm.cpp
    draw_batching.cpp
    pick.cpp
    pick_pass.cpp
    render_settings.cpp
    grass.cpp
    grass_pass.cpp
    grass_params.cpp
    gtao_pass.cpp
    hiz_pass.cpp
    instance_buffer.cpp
    instance_cull.cpp
    instance_lod.cpp
    instance_lod_history.cpp
    instance_cull_pass.cpp
    non_finite_counters.cpp
    mesh_pass.cpp
    mesh_pass_pick.cpp
    mesh_pass_pipelines.cpp
    material_pipelines.cpp
    lighting_pass.cpp
    probe_ambient.cpp
    probe_grid.cpp
    gi_lit_boxes.cpp
    gi_spacing_advice.cpp
    gi_auto_spacing.cpp
    probe_volume.cpp
    voxel_regions.cpp
    voxel_scene.cpp
    voxel_scene_changes.cpp
    voxel_scene_terrain.cpp
    voxel_tracer.cpp
    light_clusters.cpp
    light_cull_pass.cpp
    particles.cpp
    particle_emitters.cpp
    particle_pass.cpp
    precipitation_draw.cpp
    precipitation_pass.cpp
    particle_sort.cpp
    particle_draw.cpp
    tonemap_pass.cpp
    color_grading.cpp
    color_lut.cpp
    physical_camera.cpp
    post_stage.cpp
    dof_pass.cpp
    motion_blur_pass.cpp
    skinning_pass.cpp
    morph_pass.cpp
    shadow_casters.cpp
    shadow_pass.cpp
    transparent_pass.cpp
    ibl_pass.cpp
    ibl_kernels.cpp
    dynamic_ibl.cpp
    ibl_schedule.cpp
    compute_kernel.cpp
    hdri_environment.cpp
    hdri_sun.cpp
    ssr_pass.cpp
    bloom_pass.cpp
    exposure_pass.cpp
    ambient_illuminance.cpp
    photometry.cpp
    star_field_pass.cpp
    debug_line_pass.cpp
    taa_pass.cpp
    jitter.cpp
    velocity.cpp
    parallax.cpp
    velocity_pass.cpp
    motion_history.cpp
    upscaler.cpp
    atmosphere_pass.cpp
    atmosphere_ambient_readback.cpp
    atmosphere_settings.cpp
    atmosphere_reference.cpp
    terrain_attributes.cpp
    terrain_cdlod.cpp
    terrain_material_gpu.cpp
    standing_water.cpp
    weather_gbuffer_pass.cpp
    decal.cpp
    decal_cluster_pass.cpp
    forward_decal_binding.cpp
    decal_cache.cpp
    decal_clusters.cpp
    decal_pass.cpp
    decal_textures.cpp
    terrain_pass.cpp
    terrain_pass_material.cpp
    terrain_textures.cpp
    terrain_gpu_tiles.cpp
    terrain_synth_pass.cpp
    terrain_edit_pass.cpp
    terrain_synth_edits.cpp
    terrain_vista_jobs.cpp
    terrain_vista_synth.cpp
    terrain_shadow.cpp
    terrain_pick.cpp
    rain_occlusion_pass.cpp
    wind_field_pass.cpp
    foliage_shading.cpp
    foliage_wind.cpp
    biome_arena.cpp
    biome_place_pass.cpp
    foliage_wind_pass.cpp
    ocean_lod.cpp
    ocean_sim_pass.cpp
    ocean_surface_pass.cpp
    ocean_wake_pass.cpp
    cloud_shadow_pass.cpp
    cloud_noise.cpp
    cloud_noise_pass.cpp
    cloud_reference.cpp
    volumetric_cloud_pass.cpp
    aerial_perspective_pass.cpp
    aerial_perspective_frame.cpp
    fog_pass.cpp
    fog_volume_bins.cpp
    atmospherics_pass.cpp
    media_binding.cpp
    gi_binding.cpp
    csm_binding.cpp)
target_link_libraries(engine_renderer PUBLIC
    engine_flags engine_rhi engine_asset engine_terrain engine_weather engine_water engine_astro glm::glm)
target_include_directories(engine_renderer PUBLIC ${ENGINE_PUBLIC_INCLUDE})

# The ImGui overlay pass is editor-only. It is a from-scratch renderer on the
# engine RHI (descriptor buffers — the stock imgui_impl_vulkan backend uses
# descriptor pools, which may not be mixed with descriptor buffers in one
# command buffer). imgui_pass.cpp and imgui_textures.cpp (the GPU side of
# ImGui's dynamic textures) are the only renderer TUs allowed to include
# ImGui headers.
if(ENGINE_EDITOR)
    target_sources(engine_renderer PRIVATE imgui_pass.cpp imgui_textures.cpp)
    target_link_libraries(engine_renderer PRIVATE imgui::imgui)
endif()

# The cloud-noise CPU mirror is the reference the GPU bake (loaded without
# contraction, CloudNoisePass) is tested against texel for texel (#391): it
# relies on engine_flags' project-wide "no floating-point contraction" (#101).
