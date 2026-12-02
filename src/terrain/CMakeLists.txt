# ---------------------------------------------------------------------------
# engine_terrain — procedural terrain (Phase 12). Pure CPU heightmap generation
# in 12.1; chunked LOD rendering and Jolt height fields layer on in 12.2/12.3.
# ---------------------------------------------------------------------------
add_library(engine_terrain STATIC
    budget.cpp
    cdlod.cpp
    cpu_tile_jobs.cpp
    det_float.cpp
    edits.cpp
    edits_apply.cpp
    edit_sync.cpp
    far_field.cpp
    generator.cpp
    grid_erosion.cpp
    height_pages.cpp
    material.cpp
    streamer.cpp
    talus_relax.cpp
    texture_set.cpp
    threads.cpp
    vista_blocks.cpp
    vista_generate.cpp
    vista_synth.cpp
    world_map.cpp
    world_map_cache.cpp)
target_link_libraries(engine_terrain PUBLIC engine_flags glm::glm)
target_link_libraries(engine_terrain PRIVATE engine_core) # profiler zones + thread names (R4)
target_include_directories(engine_terrain PUBLIC ${ENGINE_PUBLIC_INCLUDE})
# No fused multiply-adds anywhere in engine_terrain (clang contracts by
# default on arm64, GCC with -mfma; MSVC only under /fp:contract or /fp:fast):
# terrain edits (G19.1) must round exactly like their GPU mirror
# (terrain_edit.slang, NoContraction), the vista world solve (R27.1,
# world_map.cpp) must give the same bits on every platform, and the CPU
# tiles track their GPU mirrors. Target-wide, not per file: the inline noise
# helpers (noise.hpp) are compiled into several files, and the linker keeps
# any one copy of them.
target_compile_options(engine_terrain PRIVATE
    "$<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>")
