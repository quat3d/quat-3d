// One unwinder for the process on Linux (#194, root CMakeLists.txt).
//
// Ubuntu's libc++ loads LLVM's libunwind next to libgcc_s. Mesa's
// llvmpipe / lavapipe JIT (LLVM's RuntimeDyld, built against libgcc)
// registers each compiled shader's unwind tables with
// __register_frame@GCC_3.0, passing a whole .eh_frame section the way
// libgcc's version expects. If libunwind's unversioned __register_frame is
// found first it reads the section's leading CIE as an FDE, prints
// "libunwind: __unw_add_dynamic_fde: bad fde: FDE is really a CIE" for
// every shader and registers nothing. engine_flags links libgcc_s as the
// first needed library so that symbol, and every _Unwind_* one, resolves
// to libgcc_s. This test looks the symbol up in the process's global scope,
// the order the JIT's reference binds in. (dlvsym would not do: it refuses
// libunwind's unversioned definition, which the dynamic linker accepts for
// the JIT's versioned reference.)

#include <gtest/gtest.h>

#if defined(__linux__)
#include <dlfcn.h>

#include <string_view>
#endif

namespace {

TEST(Unwinder, JitFrameRegistrationReachesLibgcc) {
#if defined(__linux__)
    void* const symbol = dlsym(RTLD_DEFAULT, "__register_frame");
    ASSERT_NE(symbol, nullptr) << "no __register_frame in the process";
    Dl_info info{};
    ASSERT_NE(dladdr(symbol, &info), 0);
    ASSERT_NE(info.dli_fname, nullptr);
    EXPECT_NE(std::string_view(info.dli_fname).find("libgcc_s"), std::string_view::npos)
        << "__register_frame resolves to " << info.dli_fname
        << ": a JIT registering a whole .eh_frame section reaches an unwinder that expects "
           "one FDE";
#else
    GTEST_SKIP() << "Linux only: other platforms have one unwinder";
#endif
}

} // namespace
