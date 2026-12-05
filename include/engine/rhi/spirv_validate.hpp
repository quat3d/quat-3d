#pragma once

// Structural validation of a SPIR-V module, and loading one from a file (#630).
//
// The driver's own parse of a damaged module says only "SPIR-V parsing FAILED"
// with a byte offset and no module name: on one CI runner a cooked shader came
// back truncated and 406 GPU tests failed with that one opaque error. This
// check runs when the file is read, before the driver ever sees it, and names
// the file. It is the structure the loader needs, not a replacement for
// `spirv-val` (the cook runs that where ENGINE_VALIDATE_SHADERS is on): the
// magic number, the five-word header, a non-zero id bound, and an instruction
// stream that ends exactly at the end of the module (every instruction's word
// count is at least one and fits in what remains).
//
// SPIR-V reference: the SPIR-V 1.6 specification, section 2.3 (physical
// layout of a module).

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::rhi {

inline constexpr std::uint32_t k_spirv_magic = 0x07230203U;

// Whether `words` is a well-formed SPIR-V instruction stream. The error says
// what is wrong and where (word offset), e.g. "instruction at word 14675
// (opcode 59) wants 5 words, 2 remain: the module is truncated".
[[nodiscard]] std::expected<void, core::Error> validate_spirv_structure(std::span<const std::uint32_t> words);

// Reads the `.spv` file at `path` (UTF-8) and validates it. Every error names
// the file: it cannot be opened, its size is not a whole number of words, or
// its contents fail validate_spirv_structure.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, core::Error>
read_spirv_file(const std::string& path);

} // namespace engine::rhi
