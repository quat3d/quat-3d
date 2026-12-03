# ---------------------------------------------------------------------------
# engine_water — the FFT ocean's CPU reference (R16.1): the JONSWAP /
# Hasselmann directional spectrum, its time evolution and inverse FFTs, and
# the surface queries buoyancy uses; the hull buoyancy forces (R16.2); and
# the interaction foam map's stamps and CPU reference (R16.3).
# The renderer evaluates the same spectra on the GPU; tests compare the two.
# Graphics-free.
# ---------------------------------------------------------------------------
add_library(engine_water STATIC
    hull_buoyancy.cpp
    hull_mesh.cpp
    ocean_fft.cpp
    ocean_prefetch.cpp
    ocean_reference.cpp
    ocean_spectrum.cpp
    wake_foam.cpp)
target_link_libraries(engine_water PUBLIC engine_flags glm::glm Threads::Threads) # OceanPrefetcher's worker
# The geometry kernel's deterministic elementary functions (src/geometry/
# det_math.hpp): buoyancy feeds physics (and later networking), so the
# reference gives the same bits on Linux, Windows and macOS.
target_link_libraries(engine_water PRIVATE engine_geometry)
target_include_directories(engine_water PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_include_directories(engine_water PRIVATE ${PROJECT_SOURCE_DIR}/src) # "geometry/det_math.hpp"
# No fused multiply-adds (clang contracts by default on arm64, GCC with
# -mfma; MSVC only under /fp:contract or /fp:fast): bit-identical results.
target_compile_options(engine_water PRIVATE
    "$<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>")
