# ---------------------------------------------------------------------------
# engine_water — the FFT ocean's CPU reference (R16.1): the JONSWAP /
# Hasselmann directional spectrum, its time evolution and inverse FFTs, and
# the surface queries buoyancy uses. The renderer evaluates the same spectra
# on the GPU; tests compare the two. Graphics-free.
# ---------------------------------------------------------------------------
add_library(engine_water STATIC
    ocean_fft.cpp
    ocean_reference.cpp
    ocean_spectrum.cpp)
target_link_libraries(engine_water PUBLIC engine_flags glm::glm)
target_include_directories(engine_water PUBLIC ${ENGINE_PUBLIC_INCLUDE})
