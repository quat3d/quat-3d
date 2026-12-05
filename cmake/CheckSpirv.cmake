# Cook-time structural check of one SPIR-V file (#630):
#   cmake -DSPV=<file.spv> -P CheckSpirv.cmake
# Always on (ENGINE_VALIDATE_SHADERS adds the full spirv-val on top): a cooked
# module that is empty, not a whole number of 4-byte words, shorter than the
# 5-word header or without the SPIR-V magic number (0x07230203, little-endian
# bytes 03 02 23 07) fails the build naming the file, instead of surfacing at
# run time as a driver "SPIR-V parsing FAILED" with no module name. The full
# instruction walk (every word count fits) is done at load, in C++
# (engine/rhi/spirv_validate.hpp); spirv-val checks the rest.
if(NOT DEFINED SPV)
    message(FATAL_ERROR "CheckSpirv.cmake: pass -DSPV=<file.spv>")
endif()
if(NOT EXISTS "${SPV}")
    message(FATAL_ERROR "SPIR-V file missing: ${SPV}")
endif()
file(SIZE "${SPV}" spv_size)
math(EXPR spv_ragged "${spv_size} % 4")
if(spv_size LESS 20 OR NOT spv_ragged EQUAL 0)
    message(FATAL_ERROR "invalid SPIR-V size (${spv_size} bytes; a module is a whole number of "
        "4-byte words and at least its 20-byte header): ${SPV}")
endif()
file(READ "${SPV}" spv_magic HEX LIMIT 4)
if(NOT spv_magic STREQUAL "03022307")
    message(FATAL_ERROR "not SPIR-V (first four bytes ${spv_magic}, expected 03022307): ${SPV}")
endif()
