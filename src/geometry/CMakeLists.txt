# ---------------------------------------------------------------------------
# engine_geometry — runtime procedural geometry kernel (R23.1): polygon offset
# and booleans (Clipper2, vendored), triangulation (earcut), the weighted straight
# skeleton and roofs, sweeps / lofts / extrusions, the MeshData builder
# (welding, crease normals, MikkTSpace tangents, UVs, meshoptimizer) and
# seeded stones. CPU only, no graphics dependency.
#
# Deterministic across compilers and OSes: no floating-point contraction
# (FMA fusion changes results between GCC, clang and MSVC, and between
# x86-64 and arm64; issue #101) and no libm transcendentals (det_math.hpp).
# Clipper2 (vendor/clipper2, Boost licence) and MikkTSpace (vendor/mikktspace,
# zlib licence) are vendored so they compile under the same rules (MikkTSpace
# as C++); their trigonometry is routed to det_math, which a prebuilt package
# could not do (round joins and tangent angles would follow each platform's
# libm).
# ---------------------------------------------------------------------------
# earcut.hpp (triangulation) is header-only: vcpkg installs the header and no
# CMake package.
find_path(EARCUT_INCLUDE_DIR mapbox/earcut.hpp REQUIRED)

add_library(engine_geometry STATIC
    det_math.cpp
    mesh_data.cpp
    polygon.cpp
    triangulate.cpp
    straight_skeleton.cpp
    skeleton_wavefront.cpp
    roof.cpp
    weld_normals.cpp
    normals_update.cpp
    tangents.cpp
    uv.cpp
    optimize.cpp
    frames.cpp
    sweep.cpp
    extrude.cpp
    stone.cpp
    mikktspace_impl.cpp
    clipper2_engine_impl.cpp
    clipper2_offset_impl.cpp
    clipper2_rectclip_impl.cpp)
target_link_libraries(engine_geometry PUBLIC engine_flags glm::glm)
target_link_libraries(engine_geometry PRIVATE meshoptimizer::meshoptimizer)
target_include_directories(engine_geometry PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_include_directories(engine_geometry PRIVATE ${PROJECT_SOURCE_DIR}/src) # "geometry/det_math.hpp"
# Third-party headers through SYSTEM dirs (MSVC /external:W0); the vendored
# MikkTSpace and Clipper2 sources are #included from there by the *_impl.cpp
# wrappers.
target_include_directories(engine_geometry SYSTEM PRIVATE
    $<BUILD_INTERFACE:${EARCUT_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/vendor/mikktspace>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/vendor/clipper2/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/vendor/clipper2/src>)
if(MSVC)
    # /fp:precise is MSVC's default and never contracts unless /fp:contract
    # is given; stated explicitly so a global /fp:fast cannot slip in.
    target_compile_options(engine_geometry PRIVATE /fp:precise)
else()
    target_compile_options(engine_geometry PRIVATE -ffp-contract=off)
endif()
set_source_files_properties(mikktspace_impl.cpp clipper2_engine_impl.cpp clipper2_offset_impl.cpp
    clipper2_rectclip_impl.cpp PROPERTIES
    COMPILE_OPTIONS "${ENGINE_THIRD_PARTY_TU_FLAGS}")
