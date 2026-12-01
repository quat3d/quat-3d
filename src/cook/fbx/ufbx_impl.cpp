// The vendored ufbx implementation (src/cook/vendor/ufbx, MIT), compiled as
// C++ inside engine_cook: the project builds C++ only, and ufbx supports
// being compiled as either language. Its directory is a SYSTEM include path
// (MSVC /external:W0) and this TU gets the third-party flags (-w).
#include <ufbx.c>
