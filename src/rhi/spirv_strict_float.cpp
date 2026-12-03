#include "engine/rhi/spirv_strict_float.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_set>

namespace engine::rhi {

namespace {

constexpr std::uint32_t k_magic = 0x07230203U;
constexpr std::size_t k_header_words = 5;
constexpr std::uint32_t k_op_extension = 10;
constexpr std::uint32_t k_op_entry_point = 15;
constexpr std::uint32_t k_op_execution_mode = 16;
constexpr std::uint32_t k_op_capability = 17;
constexpr std::uint32_t k_op_decorate = 71;
constexpr std::uint32_t k_op_execution_mode_id = 331;
constexpr std::uint32_t k_no_contraction = 42;
// Float controls (SPIR-V 1.4 / SPV_KHR_float_controls): capability and
// execution mode of each 32-bit mode strict float may declare.
struct FloatMode {
    std::uint32_t capability;
    std::uint32_t mode;
};
constexpr FloatMode k_signed_zero_inf_nan_preserve{4466, 4461};
constexpr FloatMode k_rounding_rte{4467, 4462};
constexpr FloatMode k_denorm_preserve{4464, 4459};
constexpr std::uint32_t k_version_1_4 = 0x00010400U;
constexpr std::string_view k_float_controls_ext = "SPV_KHR_float_controls";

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

// A literal string operand (UTF-8, nul-terminated, zero-padded to words).
[[nodiscard]] std::vector<std::uint32_t> string_words(std::string_view text) {
    std::vector<std::uint32_t> words(text.size() / 4 + 1, 0U);
    for (std::size_t i = 0; i < text.size(); ++i) {
        words[i / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(text[i]))
                        << (8U * (i % 4));
    }
    return words;
}

struct Scan {
    std::vector<std::uint32_t> results;           // float arithmetic result ids
    std::unordered_set<std::uint32_t> decorated;  // already NoContraction
    std::vector<std::uint32_t> entry_points;      // OpEntryPoint ids, in order
    std::unordered_set<std::uint32_t> capabilities;
    std::unordered_set<std::uint64_t> modes;      // (mode << 32 | entry point), 32-bit
    std::size_t capabilities_end = 0;             // word after the last OpCapability
    std::size_t extensions_end = 0;               // ... OpExtension (else capabilities_end)
    std::size_t modes_end = 0;                    // ... execution mode (else entry point)
    std::size_t annotations_end = 0;              // ... annotation
    bool float_controls_ext = false;
    bool ok = true;
};

[[nodiscard]] Scan scan(std::span<const std::uint32_t> spirv) {
    Scan s;
    if (spirv.size() < k_header_words || spirv[0] != k_magic) {
        s.ok = false;
        return s;
    }
    const std::vector<std::uint32_t> ext = string_words(k_float_controls_ext);
    std::size_t entry_points_end = 0;
    for (std::size_t i = k_header_words; i < spirv.size();) {
        const std::uint32_t count = spirv[i] >> 16U;
        const std::uint32_t op = spirv[i] & 0xFFFFU;
        if (count == 0 || i + count > spirv.size()) {
            s.ok = false;
            return s;
        }
        const std::size_t end = i + count;
        switch (op) {
        case k_op_capability:
            s.capabilities_end = end;
            if (count >= 2) s.capabilities.insert(spirv[i + 1]);
            break;
        case k_op_extension:
            s.extensions_end = end;
            if (count == 1 + ext.size() &&
                std::equal(ext.begin(), ext.end(), spirv.begin() + static_cast<std::ptrdiff_t>(i + 1))) {
                s.float_controls_ext = true;
            }
            break;
        case k_op_entry_point:
            entry_points_end = end;
            if (count >= 3) s.entry_points.push_back(spirv[i + 2]);
            break;
        case k_op_execution_mode:
        case k_op_execution_mode_id:
            s.modes_end = end;
            if (op == k_op_execution_mode && count >= 4 && spirv[i + 3] == 32U) {
                s.modes.insert((std::uint64_t{spirv[i + 2]} << 32U) | spirv[i + 1]);
            }
            break;
        default:
            break;
        }
        if (is_annotation(op)) s.annotations_end = end;
        if (op == k_op_decorate && count >= 3 && spirv[i + 2] == k_no_contraction) {
            s.decorated.insert(spirv[i + 1]);
        }
        if (is_float_arithmetic(op) && count >= 3) s.results.push_back(spirv[i + 2]);
        i = end;
    }
    if (s.extensions_end == 0) s.extensions_end = s.capabilities_end;
    if (s.modes_end == 0) s.modes_end = entry_points_end;
    return s;
}

} // namespace

std::expected<std::vector<std::uint32_t>, core::Error>
spirv_forbid_contraction(std::span<const std::uint32_t> spirv, StrictFloatOptions options) {
    const Scan s = scan(spirv);
    if (!s.ok) return std::unexpected(core::Error{"strict float: malformed SPIR-V"});
    if (s.annotations_end == 0) {
        return std::unexpected(core::Error{"strict float: the module has no annotations"});
    }
    std::vector<FloatMode> wanted;
    if (options.preserve_signed_zero_inf_nan) wanted.push_back(k_signed_zero_inf_nan_preserve);
    if (options.rounding_rte) wanted.push_back(k_rounding_rte);
    if (options.denorm_preserve) wanted.push_back(k_denorm_preserve);
    if (!wanted.empty() && (s.capabilities_end == 0 || s.modes_end == 0)) {
        return std::unexpected(
            core::Error{"strict float: the module has no capabilities or entry points"});
    }
    // Each addition goes at the end of its section of the logical layout
    // (capabilities, extensions, execution modes, annotations), which come
    // in that order, so one pass in instruction order places them all.
    std::vector<std::uint32_t> out;
    out.reserve(spirv.size() + 3 * s.results.size() +
                (4 * s.entry_points.size() + 2) * wanted.size() + 8);
    const auto at_boundary = [&](std::size_t end) {
        if (end == s.capabilities_end) {
            for (const FloatMode& m : wanted) {
                if (s.capabilities.contains(m.capability)) continue;
                out.push_back((2U << 16U) | k_op_capability);
                out.push_back(m.capability);
            }
        }
        if (!wanted.empty() && end == s.extensions_end && !s.float_controls_ext &&
            spirv[1] < k_version_1_4) {
            const std::vector<std::uint32_t> ext = string_words(k_float_controls_ext);
            out.push_back((static_cast<std::uint32_t>(1 + ext.size()) << 16U) | k_op_extension);
            out.insert(out.end(), ext.begin(), ext.end());
        }
        if (end == s.modes_end) {
            for (const std::uint32_t ep : s.entry_points) {
                for (const FloatMode& m : wanted) {
                    if (s.modes.contains((std::uint64_t{m.mode} << 32U) | ep)) continue;
                    out.push_back((4U << 16U) | k_op_execution_mode);
                    out.push_back(ep);
                    out.push_back(m.mode);
                    out.push_back(32U);
                }
            }
        }
        if (end == s.annotations_end) {
            std::unordered_set<std::uint32_t> done = s.decorated;
            for (const std::uint32_t id : s.results) {
                if (!done.insert(id).second) continue;
                out.push_back((3U << 16U) | k_op_decorate);
                out.push_back(id);
                out.push_back(k_no_contraction);
            }
        }
    };
    out.insert(out.end(), spirv.begin(), spirv.begin() + static_cast<std::ptrdiff_t>(k_header_words));
    for (std::size_t i = k_header_words; i < spirv.size();) {
        const std::size_t end = i + (spirv[i] >> 16U);
        out.insert(out.end(), spirv.begin() + static_cast<std::ptrdiff_t>(i),
                   spirv.begin() + static_cast<std::ptrdiff_t>(end));
        at_boundary(end);
        i = end;
    }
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
    c.entry_points = static_cast<std::uint32_t>(s.entry_points.size());
    const auto declares = [&](const FloatMode& m, std::uint32_t ep) {
        return s.modes.contains((std::uint64_t{m.mode} << 32U) | ep);
    };
    for (const std::uint32_t ep : s.entry_points) {
        if (declares(k_signed_zero_inf_nan_preserve, ep)) ++c.preserving_entry_points;
        if (declares(k_rounding_rte, ep)) ++c.rte_entry_points;
        if (declares(k_denorm_preserve, ep)) ++c.denorm_entry_points;
    }
    c.preserve_capability = s.capabilities.contains(k_signed_zero_inf_nan_preserve.capability);
    c.rte_capability = s.capabilities.contains(k_rounding_rte.capability);
    c.denorm_capability = s.capabilities.contains(k_denorm_preserve.capability);
    return c;
}

} // namespace engine::rhi
