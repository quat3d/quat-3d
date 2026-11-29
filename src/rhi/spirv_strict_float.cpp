#include "engine/rhi/spirv_strict_float.hpp"

#include <algorithm>
#include <string>
#include <unordered_set>

namespace engine::rhi {

namespace {

constexpr std::uint32_t k_magic = 0x07230203U;
constexpr std::size_t k_header_words = 5;
constexpr std::uint32_t k_op_decorate = 71;
constexpr std::uint32_t k_no_contraction = 42;

[[nodiscard]] bool is_float_arithmetic(std::uint32_t op) {
    switch (op) {
    case 129: // OpFAdd
    case 131: // OpFSub
    case 133: // OpFMul
    case 136: // OpFDiv
    case 140: // OpFRem
    case 141: // OpFMod
    case 142: // OpVectorTimesScalar
    case 143: // OpMatrixTimesScalar
    case 144: // OpVectorTimesMatrix
    case 145: // OpMatrixTimesVector
    case 146: // OpMatrixTimesMatrix
    case 147: // OpOuterProduct
    case 148: // OpDot
        return true;
    default:
        return false;
    }
}

[[nodiscard]] bool is_annotation(std::uint32_t op) {
    return (op >= 71 && op <= 75) || op == 332 || op == 5632 || op == 5633;
}

struct Scan {
    std::vector<std::uint32_t> results;           // float arithmetic result ids
    std::unordered_set<std::uint32_t> decorated;  // already NoContraction
    std::size_t annotations_end = 0;              // word after the last annotation
    bool ok = true;
};

[[nodiscard]] Scan scan(std::span<const std::uint32_t> spirv) {
    Scan s;
    if (spirv.size() < k_header_words || spirv[0] != k_magic) {
        s.ok = false;
        return s;
    }
    for (std::size_t i = k_header_words; i < spirv.size();) {
        const std::uint32_t count = spirv[i] >> 16U;
        const std::uint32_t op = spirv[i] & 0xFFFFU;
        if (count == 0 || i + count > spirv.size()) {
            s.ok = false;
            return s;
        }
        if (is_annotation(op)) s.annotations_end = i + count;
        if (op == k_op_decorate && count >= 3 && spirv[i + 2] == k_no_contraction) {
            s.decorated.insert(spirv[i + 1]);
        }
        if (is_float_arithmetic(op) && count >= 3) s.results.push_back(spirv[i + 2]);
        i += count;
    }
    return s;
}

} // namespace

std::expected<std::vector<std::uint32_t>, core::Error>
spirv_forbid_contraction(std::span<const std::uint32_t> spirv) {
    const Scan s = scan(spirv);
    if (!s.ok) return std::unexpected(core::Error{"strict float: malformed SPIR-V"});
    if (s.annotations_end == 0) {
        return std::unexpected(core::Error{"strict float: the module has no annotations"});
    }
    std::vector<std::uint32_t> out;
    out.reserve(spirv.size() + 3 * s.results.size());
    out.insert(out.end(), spirv.begin(),
               spirv.begin() + static_cast<std::ptrdiff_t>(s.annotations_end));
    std::unordered_set<std::uint32_t> done = s.decorated;
    for (const std::uint32_t id : s.results) {
        if (!done.insert(id).second) continue;
        out.push_back((3U << 16U) | k_op_decorate);
        out.push_back(id);
        out.push_back(k_no_contraction);
    }
    out.insert(out.end(), spirv.begin() + static_cast<std::ptrdiff_t>(s.annotations_end),
               spirv.end());
    return out;
}

SpirvContractionCounts spirv_contraction_counts(std::span<const std::uint32_t> spirv) {
    const Scan s = scan(spirv);
    SpirvContractionCounts c;
    if (!s.ok) return c;
    c.arithmetic = static_cast<std::uint32_t>(s.results.size());
    for (const std::uint32_t id : s.results) {
        if (s.decorated.contains(id)) ++c.no_contraction;
    }
    return c;
}

} // namespace engine::rhi
