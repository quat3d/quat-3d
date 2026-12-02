// The descriptor interface of each SPIR-V entry point, and the check that a
// pipeline layout covers it (#435: hand-written set layouts used to reach
// vkCreatePipelineLayout unchecked, so a shader edit that moved or retyped a
// binding became undefined behaviour on the GPU instead of a startup error).
//
// SPIR-V reference: the SPIR-V 1.6 specification, sections 2.3 (physical
// layout), 3.x (enumerants) and 3.42 (instructions); the descriptor-type
// mapping follows the Vulkan specification's "Shader Resource and Descriptor
// Type Correspondence" table (15.1.x "Shader Resource Interface").

#include "engine/rhi/shader_reflection.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace engine::rhi {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr std::uint32_t kMagic = 0x07230203U;
constexpr std::size_t kHeaderWords = 5;
constexpr std::uint32_t kVersion1_4 = 0x00010400U;

// Opcodes.
constexpr std::uint32_t kOpName = 5;
constexpr std::uint32_t kOpEntryPoint = 15;
constexpr std::uint32_t kOpTypeImage = 25;
constexpr std::uint32_t kOpTypeSampler = 26;
constexpr std::uint32_t kOpTypeSampledImage = 27;
constexpr std::uint32_t kOpTypeArray = 28;
constexpr std::uint32_t kOpTypeRuntimeArray = 29;
constexpr std::uint32_t kOpTypeStruct = 30;
constexpr std::uint32_t kOpTypePointer = 32;
constexpr std::uint32_t kOpConstant = 43;
constexpr std::uint32_t kOpVariable = 59;
constexpr std::uint32_t kOpDecorate = 71;
constexpr std::uint32_t kOpTypeAccelerationStructureKHR = 5341;

// Decorations.
constexpr std::uint32_t kDecorationBlock = 2;
constexpr std::uint32_t kDecorationBufferBlock = 3;
constexpr std::uint32_t kDecorationBinding = 33;
constexpr std::uint32_t kDecorationDescriptorSet = 34;

// Storage classes that hold descriptors.
constexpr std::uint32_t kStorageUniformConstant = 0;
constexpr std::uint32_t kStorageUniform = 2;
constexpr std::uint32_t kStorageStorageBuffer = 12;

// Image dimensions and the Sampled operand.
constexpr std::uint32_t kDimBuffer = 5;
constexpr std::uint32_t kDimSubpassData = 6;
constexpr std::uint32_t kSampledStorage = 2;

[[nodiscard]] std::optional<VkShaderStageFlagBits> stage_of(std::uint32_t execution_model) {
    switch (execution_model) {
    case 0: return VK_SHADER_STAGE_VERTEX_BIT;
    case 1: return VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
    case 2: return VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
    case 3: return VK_SHADER_STAGE_GEOMETRY_BIT;
    case 4: return VK_SHADER_STAGE_FRAGMENT_BIT;
    case 5: return VK_SHADER_STAGE_COMPUTE_BIT;
    case 5364: return VK_SHADER_STAGE_TASK_BIT_EXT;
    case 5365: return VK_SHADER_STAGE_MESH_BIT_EXT;
    case 5313: return VK_SHADER_STAGE_RAYGEN_BIT_KHR;
    case 5314: return VK_SHADER_STAGE_INTERSECTION_BIT_KHR;
    case 5315: return VK_SHADER_STAGE_ANY_HIT_BIT_KHR;
    case 5316: return VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR;
    case 5317: return VK_SHADER_STAGE_MISS_BIT_KHR;
    case 5318: return VK_SHADER_STAGE_CALLABLE_BIT_KHR;
    default: return std::nullopt;
    }
}

[[nodiscard]] std::string_view stage_name(VkShaderStageFlagBits stage) {
    switch (stage) {
    case VK_SHADER_STAGE_VERTEX_BIT: return "vertex";
    case VK_SHADER_STAGE_FRAGMENT_BIT: return "fragment";
    case VK_SHADER_STAGE_COMPUTE_BIT: return "compute";
    case VK_SHADER_STAGE_GEOMETRY_BIT: return "geometry";
    case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT: return "tessellation control";
    case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT: return "tessellation evaluation";
    case VK_SHADER_STAGE_TASK_BIT_EXT: return "task";
    case VK_SHADER_STAGE_MESH_BIT_EXT: return "mesh";
    default: return "ray tracing";
    }
}

// A literal string operand starting at words[first]: the string and the
// number of words it occupies (including the terminating NUL's word).
[[nodiscard]] std::optional<std::pair<std::string, std::size_t>>
literal_string(std::span<const std::uint32_t> words, std::size_t first) {
    std::string out;
    for (std::size_t w = first; w < words.size(); ++w) {
        for (std::uint32_t byte = 0; byte < 4; ++byte) {
            const char c = static_cast<char>((words[w] >> (8U * byte)) & 0xFFU);
            if (c == '\0') return std::pair{std::move(out), w - first + 1};
            out.push_back(c);
        }
    }
    return std::nullopt; // unterminated
}

struct Type {
    std::uint32_t opcode = 0;
    std::uint32_t a = 0; // image: Dim; array: element type; pointer: storage class
    std::uint32_t b = 0; // image: Sampled; array: length id; pointer: pointee type
};

struct Variable {
    std::uint32_t pointer_type = 0;
    std::uint32_t storage = 0;
};

struct Module {
    std::unordered_map<std::uint32_t, Type>          types;
    std::unordered_map<std::uint32_t, std::uint32_t> constants; // id -> 32-bit value
    std::unordered_map<std::uint32_t, Variable>      variables;
    std::unordered_map<std::uint32_t, std::string>   names;
    std::unordered_map<std::uint32_t, std::uint32_t> sets;
    std::unordered_map<std::uint32_t, std::uint32_t> bindings;
    std::unordered_map<std::uint32_t, std::uint32_t> block_kind; // struct id -> Block/BufferBlock
    struct Entry {
        std::string                name;
        VkShaderStageFlagBits      stage = VK_SHADER_STAGE_VERTEX_BIT;
        std::vector<std::uint32_t> interface;
    };
    std::vector<Entry> entries;
};

[[nodiscard]] std::expected<Module, core::Error>
parse_module(std::span<const std::uint32_t> spirv) {
    if (spirv.size() < kHeaderWords || spirv[0] != kMagic) {
        return fail("not a SPIR-V module (bad magic or truncated header)");
    }
    Module m;
    for (std::size_t i = kHeaderWords; i < spirv.size();) {
        const std::uint32_t word_count = spirv[i] >> 16U;
        const std::uint32_t opcode = spirv[i] & 0xFFFFU;
        if (word_count == 0 || i + word_count > spirv.size()) {
            return fail("malformed SPIR-V: instruction at word " + std::to_string(i) +
                        " overruns the module");
        }
        const std::span<const std::uint32_t> ins = spirv.subspan(i, word_count);
        switch (opcode) {
        case kOpName:
            if (word_count >= 3) {
                if (auto s = literal_string(ins, 2)) m.names[ins[1]] = std::move(s->first);
            }
            break;
        case kOpEntryPoint: {
            if (word_count < 4) return fail("malformed SPIR-V: short OpEntryPoint");
            const auto stage = stage_of(ins[1]);
            auto name = literal_string(ins, 3);
            if (!name) return fail("malformed SPIR-V: unterminated OpEntryPoint name");
            if (!stage) break; // a model Vulkan pipelines do not use (kernel)
            Module::Entry e;
            e.name = std::move(name->first);
            e.stage = *stage;
            e.interface.assign(ins.begin() + static_cast<std::ptrdiff_t>(3 + name->second),
                               ins.end());
            m.entries.push_back(std::move(e));
            break;
        }
        case kOpTypeImage:
            if (word_count >= 9) m.types[ins[1]] = Type{opcode, ins[3], ins[7]};
            break;
        case kOpTypeSampler:
        case kOpTypeSampledImage:
        case kOpTypeStruct:
        case kOpTypeAccelerationStructureKHR:
            if (word_count >= 2) m.types[ins[1]] = Type{opcode, 0, 0};
            break;
        case kOpTypeArray:
            if (word_count >= 4) m.types[ins[1]] = Type{opcode, ins[2], ins[3]};
            break;
        case kOpTypeRuntimeArray:
            if (word_count >= 3) m.types[ins[1]] = Type{opcode, ins[2], 0};
            break;
        case kOpTypePointer:
            if (word_count >= 4) m.types[ins[1]] = Type{opcode, ins[2], ins[3]};
            break;
        case kOpConstant:
            if (word_count >= 4) m.constants[ins[2]] = ins[3];
            break;
        case kOpVariable:
            if (word_count >= 4) m.variables[ins[2]] = Variable{ins[1], ins[3]};
            break;
        case kOpDecorate:
            if (word_count >= 3) {
                const std::uint32_t decoration = ins[2];
                if (decoration == kDecorationDescriptorSet && word_count >= 4) {
                    m.sets[ins[1]] = ins[3];
                } else if (decoration == kDecorationBinding && word_count >= 4) {
                    m.bindings[ins[1]] = ins[3];
                } else if (decoration == kDecorationBlock || decoration == kDecorationBufferBlock) {
                    m.block_kind[ins[1]] = decoration;
                }
            }
            break;
        default: break;
        }
        i += word_count;
    }
    return m;
}

// The descriptor type and array size of descriptor variable `id`.
[[nodiscard]] std::expected<std::pair<VkDescriptorType, std::uint32_t>, core::Error>
describe(const Module& m, const Variable& var, const std::string& label) {
    const auto ptr = m.types.find(var.pointer_type);
    if (ptr == m.types.end() || ptr->second.opcode != kOpTypePointer) {
        return fail(label + ": variable type is not a pointer");
    }
    std::uint32_t type_id = ptr->second.b;
    std::uint32_t count = 1;
    auto type = m.types.find(type_id);
    if (type != m.types.end() && type->second.opcode == kOpTypeArray) {
        const auto length = m.constants.find(type->second.b);
        if (length == m.constants.end()) return fail(label + ": array length is not a constant");
        count = length->second;
        type_id = type->second.a;
        type = m.types.find(type_id);
    } else if (type != m.types.end() && type->second.opcode == kOpTypeRuntimeArray) {
        count = 0;
        type_id = type->second.a;
        type = m.types.find(type_id);
    }
    if (type == m.types.end()) return fail(label + ": unknown resource type");
    const Type& t = type->second;

    if (var.storage == kStorageStorageBuffer) {
        return std::pair{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, count};
    }
    if (var.storage == kStorageUniform) {
        const auto block = m.block_kind.find(type_id);
        if (block != m.block_kind.end() && block->second == kDecorationBufferBlock) {
            return std::pair{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, count};
        }
        return std::pair{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, count};
    }
    switch (t.opcode) {
    case kOpTypeSampler: return std::pair{VK_DESCRIPTOR_TYPE_SAMPLER, count};
    case kOpTypeSampledImage: return std::pair{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, count};
    case kOpTypeAccelerationStructureKHR:
        return std::pair{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, count};
    case kOpTypeImage:
        if (t.a == kDimSubpassData) return std::pair{VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, count};
        if (t.a == kDimBuffer) {
            return std::pair{t.b == kSampledStorage ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
                                                    : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
                             count};
        }
        return std::pair{t.b == kSampledStorage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                                : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                         count};
    default: break;
    }
    return fail(label + ": unsupported descriptor resource type (opcode " +
                std::to_string(t.opcode) + ")");
}

[[nodiscard]] bool is_descriptor_storage(std::uint32_t storage) {
    return storage == kStorageUniformConstant || storage == kStorageUniform ||
           storage == kStorageStorageBuffer;
}

[[nodiscard]] bool types_match(VkDescriptorType layout, VkDescriptorType shader) {
    if (layout == shader) return true;
    // A dynamic buffer is the same resource as seen from the shader.
    return (layout == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC &&
            shader == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) ||
           (layout == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC &&
            shader == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
}

} // namespace

std::string_view descriptor_type_name(VkDescriptorType type) {
    switch (type) {
    case VK_DESCRIPTOR_TYPE_SAMPLER: return "sampler";
    case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER: return "combined image sampler";
    case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE: return "sampled image";
    case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE: return "storage image";
    case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: return "uniform texel buffer";
    case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER: return "storage texel buffer";
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER: return "uniform buffer";
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER: return "storage buffer";
    case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC: return "dynamic uniform buffer";
    case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC: return "dynamic storage buffer";
    case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT: return "input attachment";
    case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR: return "acceleration structure";
    default: return "other descriptor type";
    }
}

std::expected<std::vector<EntryPointResources>, core::Error>
spirv_entry_point_resources(std::span<const std::uint32_t> spirv) {
    auto parsed = parse_module(spirv);
    if (!parsed) return std::unexpected(parsed.error());
    const Module& m = *parsed;
    const bool exact_interface = spirv[1] >= kVersion1_4;

    // Every descriptor variable the module declares (set + binding + a
    // descriptor storage class).
    std::vector<std::uint32_t> all;
    for (const auto& [id, var] : m.variables) {
        if (is_descriptor_storage(var.storage) && m.sets.contains(id) && m.bindings.contains(id)) {
            all.push_back(id);
        }
    }
    std::sort(all.begin(), all.end());

    std::vector<EntryPointResources> out;
    out.reserve(m.entries.size());
    for (const Module::Entry& e : m.entries) {
        EntryPointResources entry;
        entry.name = e.name;
        entry.stage = e.stage;
        entry.exact = exact_interface;
        const std::vector<std::uint32_t>& ids = exact_interface ? e.interface : all;
        for (const std::uint32_t id : ids) {
            const auto var = m.variables.find(id);
            if (var == m.variables.end() || !is_descriptor_storage(var->second.storage)) continue;
            const auto set = m.sets.find(id);
            const auto binding = m.bindings.find(id);
            if (set == m.sets.end() || binding == m.bindings.end()) continue;
            const auto name = m.names.find(id);
            DescriptorBinding r;
            r.set = set->second;
            r.binding = binding->second;
            r.stages = e.stage;
            r.name = name != m.names.end() ? name->second : "%" + std::to_string(id);
            auto kind = describe(m, var->second, "'" + r.name + "' in " + e.name);
            if (!kind) return std::unexpected(kind.error());
            r.type = kind->first;
            r.count = kind->second;
            entry.resources.push_back(std::move(r));
        }
        std::stable_sort(entry.resources.begin(), entry.resources.end(),
                         [](const DescriptorBinding& a, const DescriptorBinding& b) {
                             return std::pair{a.set, a.binding} < std::pair{b.set, b.binding};
                         });
        // Slang declares one variable per element width a ByteAddressBuffer
        // is read at, all at the parameter's slot: one resource. Aliases of
        // another type or size stay, and the layout check rejects one.
        const auto same = [](const DescriptorBinding& a, const DescriptorBinding& b) {
            return a.set == b.set && a.binding == b.binding && a.type == b.type &&
                   a.count == b.count;
        };
        entry.resources.erase(std::unique(entry.resources.begin(), entry.resources.end(), same),
                              entry.resources.end());
        out.push_back(std::move(entry));
    }
    return out;
}

std::expected<void, core::Error>
check_set_layouts(std::span<const std::span<const DescriptorBinding>> set_layouts,
                  const EntryPointResources& entry) {
    for (const DescriptorBinding& used : entry.resources) {
        const std::string where = "'" + used.name + "' (set " + std::to_string(used.set) +
                                  ", binding " + std::to_string(used.binding) + ", used by " +
                                  std::string(stage_name(entry.stage)) + " entry point '" +
                                  entry.name + "')";
        // An inexact entry point (pre-1.4 SPIR-V) may not use a declared
        // resource, or use it from another stage: only bindings a layout
        // holds are checked, for type and size.
        if (used.set >= set_layouts.size()) {
            if (!entry.exact) continue;
            return fail(where + ": the pipeline layout has only " +
                        std::to_string(set_layouts.size()) + " set layout(s)");
        }
        const std::span<const DescriptorBinding> layout = set_layouts[used.set];
        const auto it = std::find_if(layout.begin(), layout.end(), [&](const DescriptorBinding& b) {
            return b.binding == used.binding;
        });
        if (it == layout.end()) {
            if (!entry.exact) continue;
            return fail(where + ": the set layout has no binding " + std::to_string(used.binding));
        }
        if (!types_match(it->type, used.type)) {
            return fail(where + ": the shader declares a " +
                        std::string(descriptor_type_name(used.type)) + ", the set layout a " +
                        std::string(descriptor_type_name(it->type)));
        }
        if (used.count != 0 && it->count < used.count) {
            return fail(where + ": the shader declares " + std::to_string(used.count) +
                        " array elements, the set layout " + std::to_string(it->count));
        }
        if (!entry.exact) continue;
        if (used.count == 0 && it->count == 0) {
            return fail(where + ": a runtime-sized array needs at least one descriptor");
        }
        if ((it->stages & entry.stage) == 0) {
            return fail(where + ": the set layout's binding is not visible to the " +
                        std::string(stage_name(entry.stage)) + " stage");
        }
    }
    return {};
}

} // namespace engine::rhi
