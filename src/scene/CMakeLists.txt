# ---------------------------------------------------------------------------
# engine_scene — scene-construction side of the asset pipeline. For now just the
# glTF loader (fastgltf -> MeshAsset); gains the ECS world + systems in Phase 4.
# fastgltf is an implementation detail of the loader (PRIVATE).
# ---------------------------------------------------------------------------
add_library(engine_scene STATIC
    asset_manifest.cpp
    gltf/mesh.cpp
    gltf/morph.cpp
    gltf/mesh_lod.cpp
    gltf/material.cpp
    gltf/skin_animation.cpp
    gltf/clip_compression.cpp
    gltf/scene_assembly.cpp
    gltf/model_build.cpp
    gltf/self_tests.cpp
    gltf/texture.cpp
    components.cpp
    scene.cpp
    scene_changes.cpp
    visibility_system.cpp
    environment_changes.cpp
    anim_state_machine.cpp
    animation_system.cpp
    audio_mix.cpp
    node_animation.cpp
    physics_system.cpp
    joint_system.cpp
    nav_agent_system.cpp
    nav_separation.cpp
    navigation.cpp
    behavior.cpp
    bt_graph.cpp
    bt_graph_edit.cpp
    asset_refs.cpp
    asset_ref_walk.cpp
    asset_migrate.cpp
    asset_migrate_api.cpp
    asset_ops_api.cpp
    scene_io.cpp
    scene_io_refs.cpp
    scene_references.cpp
    scene_query.cpp
    scene_query_parse.cpp
    skeleton_pose.cpp
    component_json.cpp
    component_json_common.cpp
    component_registry.cpp
    field_table.cpp
    lens_json.cpp
    terrain_material_json.cpp
    particle_json.cpp
    script_component.cpp
    scene_snapshot.cpp
    entity_edit.cpp
    edit_history.cpp
    debug_lines.cpp
    component_json_animation.cpp
    material_override.cpp
    render_settings_json.cpp
    physics_settings.cpp
    weather_api.cpp
    weather_json.cpp
    weather_frame.cpp
    audio_system.cpp
    primitives.cpp
    primitive_resolve.cpp
    scatter.cpp
    scatter_place.cpp
    biome_blocks.cpp
    biome_models.cpp
    biome_place.cpp
    scatter_curve.cpp
    scatter_surface.cpp
    scatter_mask.cpp
    scatter_brush.cpp
    scatter_system.cpp
    scatter_json.cpp
    terrain_edits.cpp
    instanced_mesh.cpp
    instanced_mesh_resolve.cpp
    model_parts.cpp
    ground_placement.cpp
    camera_framing.cpp
    camera_rig.cpp
    camera_rig_system.cpp
    follow_rig.cpp
    follow_rig_system.cpp
    component_json_camera_rig.cpp
    component_json_follow_rig.cpp
    component_json_spline.cpp
    spline_system.cpp
    world_clock.cpp
    world_clock_json.cpp
    world_clock_api.cpp
    sim_session.cpp # G21.0: the deterministic simulation in a playing scene
    rts_map_gather.cpp # G21.0b: the RTS map's integer sources from terrain, colliders and the navmesh, in steps
    rts_map_bake.cpp
    rts_map_api.cpp # G21.0b.2: rts.map.bake / rts.map.status
    rts_map_job.cpp # G21.0b.3: bake jobs that do not block the frame
    sim_api.cpp
    sim_units_api.cpp
    world_clock_view.cpp
    season.cpp
    ocean.cpp
    ocean_api.cpp
    ocean_buoyancy.cpp
    decal_api.cpp
    season_json.cpp
    season_api.cpp
    season_view.cpp
    sun_source.cpp
    bounds.cpp
    view_clip.cpp
    dynamic_mesh_store.cpp
    dynamic_mesh_upload.cpp
    dynamic_mesh_resolve.cpp
    dynamic_mesh_api.cpp
    dynamic_mesh_physics.cpp
    geometry_spec.cpp)
# EnTT is PUBLIC: components.hpp exposes entt types (Parent/Children) to consumers.
# engine_renderer is PUBLIC: scene.hpp's RenderCollectSystem fills a renderer
# DrawItem list (no cycle — the renderer does not depend on the scene).
# engine_animation is PUBLIC: components.hpp's SkinnedMesh holds a SkeletonAsset
# handle and the glTF loader extracts skins.
target_link_libraries(engine_scene PUBLIC
    engine_flags engine_input engine_asset engine_rhi engine_renderer engine_animation engine_physics
    engine_terrain engine_nav engine_audio engine_weather engine_water engine_astro engine_spline engine_geometry engine_sim EnTT::EnTT)
# fastgltf and stb (image decode) are implementation details of the loader.
# nlohmann_json is PUBLIC: component_json.hpp exposes JSON values (the codec
# shared by scene files and the remote-control API).
target_link_libraries(engine_scene PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(engine_scene PRIVATE fastgltf::fastgltf engine_gltf_io)
target_include_directories(engine_scene SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
target_include_directories(engine_scene PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(engine_scene PUBLIC ${ENGINE_PUBLIC_INCLUDE})
# Scatter placement (R9.2 / R9.5) and ocean buoyancy (R16.1 / R16.2, sampling
# engine_water's CPU reference: ocean.cpp, ocean_buoyancy.cpp) are
# bit-identical on every platform: they rely on engine_flags' project-wide
# "no floating-point contraction" (#101).
# Codec components (ROADMAP S9): one file per component in codec/, each
# defining engine::scene::codec::register_<file stem>(ComponentRegistry&). The
# call list is generated from the directory: a new component is a new file.
quat_generate_registration(engine_scene
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/codec
    PATTERN   "*.cpp"
    TEMPLATE  ${CMAKE_CURRENT_SOURCE_DIR}/engine_components.cpp.in
    OUTPUT    ${CMAKE_CURRENT_BINARY_DIR}/generated/engine_components.cpp
    DECLARE   "[[nodiscard]] std::expected<void, core::Error> register_@NAME@(ComponentRegistry& registry)"
    CALL      "    keep_first(codec::register_@NAME@(registry))"
    INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/src)

# engine_gltf_io — glTF parse + validation, EXT_meshopt_compression decoding
# and buffer access (src/scene/gltf/gltf_io.hpp): fastgltf only, no ECS or
# GPU, so the cooker parses and validates exactly like the runtime loader.
add_library(engine_gltf_io STATIC
    gltf/validate.cpp
    gltf/external_sources.cpp
    gltf/meshopt_decode.cpp
    gltf/gltf_source.cpp)
target_link_libraries(engine_gltf_io PUBLIC engine_flags engine_image fastgltf::fastgltf)
target_link_libraries(engine_gltf_io PRIVATE engine_core) # path confinement (#363)
target_link_libraries(engine_gltf_io PRIVATE meshoptimizer::meshoptimizer simdjson::simdjson)
target_include_directories(engine_gltf_io PUBLIC
    ${ENGINE_PUBLIC_INCLUDE} $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>)

# stb_image's implementation (PNG + JPEG only), used through engine_image's
# guarded decoder. Its TU is not warning-clean under our strict flags.
add_library(engine_stb_image STATIC stb_image_impl.cpp)
target_link_libraries(engine_stb_image PRIVATE engine_flags)
target_include_directories(engine_stb_image SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
set_source_files_properties(stb_image_impl.cpp PROPERTIES COMPILE_OPTIONS "${ENGINE_THIRD_PARTY_TU_FLAGS}")
