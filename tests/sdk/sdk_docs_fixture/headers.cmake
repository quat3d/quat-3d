# Fixture for sdk_docs_check_detects_drift: installs one stable header the
# docs omit (undocumented.hpp) and omits one they list (documented_only.hpp).
set(QUAT3D_SDK_STABLE_HEADERS engine/fixture/kept.hpp engine/fixture/undocumented.hpp)
set(QUAT3D_SDK_GENERATED_STABLE_HEADERS engine/version.hpp)
set(QUAT3D_SDK_SUPPORT_HEADERS engine/fixture/support.hpp)
