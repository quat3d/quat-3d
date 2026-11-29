# ---------------------------------------------------------------------------
# engine_spline — splines and curve networks (G18): the curve library
# (centripetal Catmull-Rom, Bézier, polylines, arc length, frames, queries,
# offsets, ground projection), curve networks and stroke capture. CPU-only
# and Vulkan-free. Bit-identical results on every platform: the code uses
# only + - * / sqrt, and floating-point contraction (FMA fusion, which
# clang enables by default on arm64) is off. MSVC's default /fp:precise
# does not contract.
# ---------------------------------------------------------------------------
add_library(engine_spline STATIC
    segments.cpp
    curve.cpp
    frames.cpp
    closest.cpp
    crossings.cpp
    offset.cpp
    ground.cpp
    network.cpp
    stroke_fit.cpp
    stroke.cpp)
target_link_libraries(engine_spline PUBLIC engine_flags glm::glm)
# Stroke capture reads G5 input actions (stroke.hpp forward-declares them).
target_link_libraries(engine_spline PRIVATE engine_input)
target_include_directories(engine_spline PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_compile_options(engine_spline PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
