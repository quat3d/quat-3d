# ---------------------------------------------------------------------------
# engine_cook — offline asset cooker (R17): glTF textures -> KTX2/Basis,
# meshes -> meshoptimizer passes, quantisation and EXT_meshopt_compression;
# FBX -> GLB conversion (#338, fbx/, ufbx vendored in vendor/ufbx).
# Used by tools/quat-cook and the tests; never linked into the game.
# ---------------------------------------------------------------------------
add_library(engine_cook STATIC
    gltf_access.cpp
    gltf_cooker.cpp
    lod_extension.cpp
    mesh_cook.cpp
    mesh_lods.cpp
    mesh_simplify.cpp
    mesh_streams.cpp
    model_import.cpp
    terrain_layer.cpp
    terrain_set.cpp
    texture_encode.cpp
    fbx/fbx_animation.cpp
    fbx/fbx_convert.cpp
    fbx/fbx_geometry.cpp
    fbx/fbx_image_codec.cpp
    fbx/fbx_materials.cpp
    fbx/fbx_scene.cpp
    fbx/fbx_textures.cpp
    fbx/ufbx_impl.cpp)
target_link_libraries(engine_cook PUBLIC engine_flags engine_asset_db)
target_link_libraries(engine_cook PRIVATE
    engine_core engine_image engine_gltf_io fastgltf::fastgltf KTX::ktx meshoptimizer::meshoptimizer glm::glm
    nlohmann_json::nlohmann_json engine_terrain)
target_include_directories(engine_cook PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_include_directories(engine_cook PRIVATE ${PROJECT_SOURCE_DIR}/src)
# ufbx (vendored, MIT) and stb (the FBX converter's own TGA/BMP/PSD decoder,
# fbx/fbx_image_codec.cpp) through SYSTEM dirs: MSVC /external:W0.
target_include_directories(engine_cook SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/ufbx ${Stb_INCLUDE_DIR})
set_source_files_properties(fbx/ufbx_impl.cpp PROPERTIES COMPILE_OPTIONS "${ENGINE_THIRD_PARTY_TU_FLAGS}")

add_executable(quat-cook ${PROJECT_SOURCE_DIR}/tools/quat-cook/main.cpp)
target_link_libraries(quat-cook PRIVATE engine_flags engine_cook engine_terrain)
# Full libktx (engine_cook encodes); see engine_asset.
set_target_properties(quat-cook PROPERTIES QUAT_KTX_FULL ON)
set_target_properties(quat-cook PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
