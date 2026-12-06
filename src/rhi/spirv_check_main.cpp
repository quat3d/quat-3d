// spirv_check <file.spv>...: the cook-time structural check of cooked SPIR-V
// (#630). The build runs it after every slangc invocation, so a module that
// came out truncated (an instruction claiming more words than the file has)
// fails the build naming the file, instead of failing at run time with the
// driver's "SPIR-V parsing FAILED". It is the loader's own check
// (read_spirv_file); spirv-val (ENGINE_VALIDATE_SHADERS) checks the rest.

#include <cstdio>

#include "engine/rhi/spirv_validate.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: spirv_check <file.spv>...\n");
        return 2;
    }
    int failures = 0;
    for (int i = 1; i < argc; ++i) {
        const auto words = engine::rhi::read_spirv_file(argv[i]);
        if (!words) {
            std::fprintf(stderr, "spirv_check: %s\n", words.error().message.c_str());
            ++failures;
        }
    }
    return failures == 0 ? 0 : 1;
}
