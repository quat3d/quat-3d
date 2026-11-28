// Clipper2's clipper.rectclip.cpp (vendor/clipper2, Boost Software License 1.0),
// compiled inside engine_geometry so it follows the kernel's floating-point
// rules (no contraction) and its trigonometry goes through det_math: polygon
// offsets and booleans are bit-identical across compilers, C libraries and
// CPUs (docs/geometry.md, "Determinism"). vendor/clipper2/src is a SYSTEM
// include path, so MSVC's /external:W0 covers the vendored code's warnings;
// -w does on clang / GCC (ENGINE_THIRD_PARTY_TU_FLAGS).
#include <clipper.rectclip.cpp>
