// The vendored ufbx implementation (src/cook/vendor/ufbx, MIT), compiled as
// C++ inside engine_cook: the project builds C++ only, and ufbx supports
// being compiled as either language. Its directory is a SYSTEM include path
// (MSVC /external:W0) and this TU gets the third-party flags (-w).
// The error stack names the check that failed, so refusals say what is wrong
// with a file ("Bad array length", ...) rather than only "Failed to load".
#define UFBX_ENABLE_ERROR_STACK
#include <ufbx.c>
