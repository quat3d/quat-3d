// glTF structural validation (see internal.hpp).

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#include <simdjson.h>

#include "scene/gltf/gltf_io.hpp"

namespace engine::scene {

namespace gltf_detail {

namespace {

// [offset, offset + length) lies within `size` bytes.
[[nodiscard]] bool in_range(std::size_t offset, std::size_t length, std::size_t size) {
    return offset <= size && length <= size - offset;
}

// An unsigned index of `size` bytes (glTF is little-endian).
[[nodiscard]] std::uint32_t read_index(const std::byte* at, std::size_t size) {
    if (size == 1) return std::to_integer<std::uint8_t>(*at);
    if (size == 2) {
        std::uint16_t v = 0;
        std::memcpy(&v, at, 2);
        return v;
    }
    std::uint32_t v = 0;
    std::memcpy(&v, at, 4);
    return v;
}

[[nodiscard]] bool unsigned_index_type(fastgltf::ComponentType t) {
    return t == fastgltf::ComponentType::UnsignedByte ||
           t == fastgltf::ComponentType::UnsignedShort ||
           t == fastgltf::ComponentType::UnsignedInt;
}

// Buffer views lie inside loaded buffers and accessors (dense and sparse)
// inside their views: fastgltf's accessor iteration reads without bounds
// checks. Every count is bounded before any loader sizes an array from it
// (issue #243): by the bytes behind it, and by the gltf_io.hpp limits, which
// also cover a zero-filled accessor (no bufferView) that has no bytes. Runs
// after EXT_meshopt_compression decoding, so a view still on a data-less
// fallback buffer is rejected here.
[[nodiscard]] std::expected<void, core::Error> validate_buffer_ranges(const fastgltf::Asset& asset) {
    std::vector<std::span<const std::byte>> view_bytes(asset.bufferViews.size());
    for (std::size_t vi = 0; vi < asset.bufferViews.size(); ++vi) {
        const fastgltf::BufferView& view = asset.bufferViews[vi];
        const std::string what = "glTF: bufferView " + std::to_string(vi);
        if (view.bufferIndex >= asset.buffers.size()) return fail(what + " buffer index out of range");
        auto bytes = data_source_bytes(asset, asset.buffers[view.bufferIndex].data);
        if (!bytes) return fail(what + ": " + bytes.error().message);
        if (!in_range(view.byteOffset, view.byteLength, bytes->size())) {
            return fail(what + " exceeds its buffer");
        }
        // glTF 2.0 bufferView.byteStride: 4..252, a multiple of 4.
        if (view.byteStride.has_value()) {
            const std::size_t stride = view.byteStride.value();
            if (stride < 4 || stride > 252 || stride % 4 != 0) {
                return fail(what + " byteStride " + std::to_string(stride) +
                            " is not a multiple of 4 in 4..252");
            }
        }
        view_bytes[vi] = bytes->subspan(view.byteOffset, view.byteLength);
    }
    // `count` elements of `elem` bytes, `stride` apart from `offset`, fit in
    // the view; written so that no product or sum can overflow.
    const auto view_holds = [&](std::size_t view, std::size_t offset, std::size_t count,
                                std::size_t elem, std::size_t stride) {
        if (view >= asset.bufferViews.size()) return false;
        if (count == 0) return true;
        const std::size_t length = asset.bufferViews[view].byteLength;
        if (stride < elem || count - 1 > length / stride) return false;
        return in_range(offset, (count - 1) * stride + elem, length);
    };
    for (std::size_t ai = 0; ai < asset.accessors.size(); ++ai) {
        const fastgltf::Accessor& acc = asset.accessors[ai];
        const std::string what = "glTF: accessor " + std::to_string(ai);
        const std::size_t elem = fastgltf::getElementByteSize(acc.type, acc.componentType);
        if (elem == 0) return fail(what + " has an invalid type");
        if (acc.count > k_max_accessor_elements) {
            return fail(what + " count " + std::to_string(acc.count) + " exceeds the limit of " +
                        std::to_string(k_max_accessor_elements));
        }
        if (acc.bufferViewIndex.has_value()) {
            const std::size_t view = acc.bufferViewIndex.value();
            const std::size_t stride = view < asset.bufferViews.size()
                                           ? asset.bufferViews[view].byteStride.value_or(elem)
                                           : elem;
            if (!view_holds(view, acc.byteOffset, acc.count, elem, stride)) {
                return fail(what + " (count " + std::to_string(acc.count) + ", byteOffset " +
                            std::to_string(acc.byteOffset) + ") exceeds bufferView " +
                            std::to_string(view));
            }
            // The offset into the view and into the buffer are multiples of
            // the component size (glTF 2.0 spec, "Data Alignment").
            const std::size_t component = fastgltf::getComponentByteSize(acc.componentType);
            if (acc.byteOffset % component != 0 ||
                (asset.bufferViews[view].byteOffset % component + acc.byteOffset % component) %
                        component != 0) {
                return fail(what + " byteOffset " + std::to_string(acc.byteOffset) +
                            " is not aligned to its " + std::to_string(component) +
                            "-byte components");
            }
        } else if (acc.count > k_max_unbacked_accessor_elements) {
            return fail(what + " has no bufferView and count " + std::to_string(acc.count) +
                        ", past the limit of " +
                        std::to_string(k_max_unbacked_accessor_elements) +
                        " for a zero-filled accessor");
        }
        if (!acc.sparse.has_value()) continue;
        // Sparse storage: count indices (unsigned, strictly increasing, below
        // the accessor's count) and count values, each inside its view.
        const fastgltf::SparseAccessor& sp = acc.sparse.value();
        const std::string sparse = what + " sparse ";
        if (!unsigned_index_type(sp.indexComponentType)) {
            return fail(sparse + "indices are not an unsigned integer type");
        }
        const std::size_t index_size = fastgltf::getComponentByteSize(sp.indexComponentType);
        if (sp.count == 0 || sp.count > acc.count) {
            return fail(sparse + "count " + std::to_string(sp.count) + " is not in 1.." +
                        std::to_string(acc.count));
        }
        if (!view_holds(sp.indicesBufferView, sp.indicesByteOffset, sp.count, index_size,
                        index_size)) {
            return fail(sparse + "indices exceed bufferView " +
                        std::to_string(sp.indicesBufferView));
        }
        if (!view_holds(sp.valuesBufferView, sp.valuesByteOffset, sp.count, elem, elem)) {
            return fail(sparse + "values exceed bufferView " +
                        std::to_string(sp.valuesBufferView));
        }
        const std::byte* indices = view_bytes[sp.indicesBufferView].data() + sp.indicesByteOffset;
        std::uint64_t previous = 0;
        for (std::size_t k = 0; k < sp.count; ++k) {
            const std::uint32_t index = read_index(indices + k * index_size, index_size);
            if (index >= acc.count || (k > 0 && index <= previous)) {
                return fail(sparse + "index " + std::to_string(index) + " at " +
                            std::to_string(k) +
                            " is out of range or not strictly increasing");
            }
            previous = index;
        }
    }
    return {};
}

[[nodiscard]] std::string type_name(fastgltf::AccessorType type) {
    return std::string(fastgltf::getAccessorTypeName(type));
}

// What each accessor the loaders read is used as: its element type (fastgltf
// reads an element of the type the loader asks for, so a narrower accessor
// would be read past its view's end) and the per-file totals of gltf_io.hpp.
// Runs after every accessor index has been range-checked.
[[nodiscard]] std::expected<void, core::Error> validate_accessor_uses(const fastgltf::Asset& asset) {
    using Type = fastgltf::AccessorType;
    struct AttributeUse {
        std::string_view name;
        Type             type;
    };
    static constexpr std::array<AttributeUse, 6> k_attributes{{{"POSITION", Type::Vec3},
                                                               {"NORMAL", Type::Vec3},
                                                               {"TANGENT", Type::Vec4},
                                                               {"TEXCOORD_0", Type::Vec2},
                                                               {"JOINTS_0", Type::Vec4},
                                                               {"WEIGHTS_0", Type::Vec4}}};
    std::size_t vertices = 0;
    std::size_t indices = 0;
    for (std::size_t mi = 0; mi < asset.meshes.size(); ++mi) {
        const auto& prims = asset.meshes[mi].primitives;
        for (std::size_t pi = 0; pi < prims.size(); ++pi) {
            const fastgltf::Primitive& prim = prims[pi];
            const std::string where =
                "glTF: mesh " + std::to_string(mi) + " primitive " + std::to_string(pi) + ": ";
            // POSITION's count bounds every other attribute (validate_asset)
            // and enters the per-file totals: a triangle primitive without
            // it would bypass both (the loaders reject it later anyway, but
            // max_weighted_joint reads its JOINTS_0 first).
            if (prim.type == fastgltf::PrimitiveType::Triangles &&
                prim.findAttribute("POSITION") == prim.attributes.cend()) {
                return fail(where + "triangle primitive has no POSITION attribute");
            }
            std::size_t vertex_count = 0;
            for (const auto& attr : prim.attributes) {
                const std::string_view name(attr.name);
                const fastgltf::Accessor& acc = asset.accessors[attr.accessorIndex];
                if (name == "POSITION") vertex_count = acc.count;
                // Component types the skinning data may use (glTF 2.0
                // spec, "Meshes", attribute table): a float joint index
                // would be converted to an integer from an arbitrary value.
                using Component = fastgltf::ComponentType;
                const bool small_unsigned = acc.componentType == Component::UnsignedByte ||
                                            acc.componentType == Component::UnsignedShort;
                if (name == "JOINTS_0" && (!small_unsigned || acc.normalized)) {
                    return fail(where + "JOINTS_0 accessor " + std::to_string(attr.accessorIndex) +
                                " is not unsigned byte or short");
                }
                if (name == "WEIGHTS_0" && acc.componentType != Component::Float &&
                    !(small_unsigned && acc.normalized)) {
                    return fail(where + "WEIGHTS_0 accessor " + std::to_string(attr.accessorIndex) +
                                " is not float or normalized unsigned byte or short");
                }
                for (const AttributeUse& use : k_attributes) {
                    if (use.name == name && acc.type != use.type) {
                        return fail(where + std::string(name) + " accessor " +
                                    std::to_string(attr.accessorIndex) + " is " +
                                    type_name(acc.type) + ", expected " + type_name(use.type));
                    }
                }
            }
            std::size_t index_count = vertex_count;
            if (prim.indicesAccessor.has_value()) {
                const fastgltf::Accessor& acc = asset.accessors[prim.indicesAccessor.value()];
                if (acc.type != Type::Scalar || !unsigned_index_type(acc.componentType)) {
                    return fail(where + "index accessor " +
                                std::to_string(prim.indicesAccessor.value()) +
                                " is not unsigned integer scalars");
                }
                index_count = acc.count;
            }
            // Each count is at most k_max_accessor_elements, so neither sum
            // can overflow before it is compared.
            vertices += vertex_count;
            indices += index_count;
            if (vertices > k_max_vertices) {
                return fail(where + "the file's meshes exceed the limit of " +
                            std::to_string(k_max_vertices) + " vertices");
            }
            if (indices > k_max_indices) {
                return fail(where + "the file's meshes exceed the limit of " +
                            std::to_string(k_max_indices) + " indices");
            }
        }
    }
    for (std::size_t si = 0; si < asset.skins.size(); ++si) {
        const fastgltf::Skin& skin = asset.skins[si];
        if (!skin.inverseBindMatrices.has_value()) continue;
        const fastgltf::Accessor& acc = asset.accessors[skin.inverseBindMatrices.value()];
        if (acc.type != Type::Mat4 || acc.componentType != fastgltf::ComponentType::Float) {
            return fail("glTF: skin " + std::to_string(si) + ": inverse bind matrix accessor " +
                        std::to_string(skin.inverseBindMatrices.value()) +
                        " is not float MAT4");
        }
        // At least one matrix per joint (glTF 2.0 spec, "Skins");
        // extract_skin reads only the first joints.size() of them.
        if (acc.count < skin.joints.size()) {
            return fail("glTF: skin " + std::to_string(si) + ": inverse bind matrix accessor " +
                        std::to_string(skin.inverseBindMatrices.value()) + " has " +
                        std::to_string(acc.count) + " matrices for " +
                        std::to_string(skin.joints.size()) + " joints");
        }
    }
    std::size_t keys = 0;
    for (std::size_t an = 0; an < asset.animations.size(); ++an) {
        const auto& samplers = asset.animations[an].samplers;
        for (std::size_t si = 0; si < samplers.size(); ++si) {
            const std::string where = "glTF: animation " + std::to_string(an) + " sampler " +
                                      std::to_string(si) + ": ";
            const fastgltf::Accessor& in = asset.accessors[samplers[si].inputAccessor];
            const fastgltf::Accessor& out = asset.accessors[samplers[si].outputAccessor];
            if (in.type != Type::Scalar || in.componentType != fastgltf::ComponentType::Float) {
                return fail(where + "input accessor " +
                            std::to_string(samplers[si].inputAccessor) + " is not float SCALAR");
            }
            if (out.type != Type::Scalar && out.type != Type::Vec3 && out.type != Type::Vec4) {
                return fail(where + "output accessor " +
                            std::to_string(samplers[si].outputAccessor) + " is " +
                            type_name(out.type) + ", expected SCALAR, VEC3 or VEC4");
            }
            keys += in.count + out.count;
            if (keys > k_max_animation_elements) {
                return fail(where + "the file's animations exceed the limit of " +
                            std::to_string(k_max_animation_elements) + " keys and values");
            }
        }
    }
    return {};
}

// Morph targets (glTF 2.0 3.7.2.2): every primitive of a mesh has the same
// number of targets (at most k_max_morph_targets), the mesh's and each
// instancing node's default weights have one per target, and the deltas the
// loader reads (POSITION, NORMAL, TANGENT; all VEC3) are float, or (with
// KHR_mesh_quantization) byte / short, normalized for directions. Other
// target attributes are range-checked by validate_asset and never read.
// Runs after every accessor and node mesh index has been range-checked.
[[nodiscard]] std::expected<void, core::Error> validate_morph_targets(const fastgltf::Asset& asset) {
    using Component = fastgltf::ComponentType;
    std::size_t elements = 0;
    for (std::size_t mi = 0; mi < asset.meshes.size(); ++mi) {
        const fastgltf::Mesh& mesh = asset.meshes[mi];
        const std::string where = "glTF: mesh " + std::to_string(mi) + ": ";
        const std::size_t targets = mesh.primitives.empty() ? 0 : mesh.primitives[0].targets.size();
        if (targets > k_max_morph_targets) {
            return fail(where + std::to_string(targets) + " morph targets exceed the limit of " +
                        std::to_string(k_max_morph_targets));
        }
        for (std::size_t pi = 0; pi < mesh.primitives.size(); ++pi) {
            const fastgltf::Primitive& prim = mesh.primitives[pi];
            if (prim.targets.size() != targets) {
                return fail(where + "primitive " + std::to_string(pi) + " has " +
                            std::to_string(prim.targets.size()) + " morph targets, primitive 0 has " +
                            std::to_string(targets));
            }
            for (std::size_t t = 0; t < prim.targets.size(); ++t) {
                std::size_t count = 0;
                for (const auto& attr : prim.targets[t]) {
                    const std::string_view name(attr.name);
                    if (name != "POSITION" && name != "NORMAL" && name != "TANGENT") continue;
                    const fastgltf::Accessor& acc = asset.accessors[attr.accessorIndex];
                    const bool small = acc.componentType == Component::Byte ||
                                       acc.componentType == Component::Short;
                    const bool component_ok = acc.componentType == Component::Float ||
                                              (small && (name == "POSITION" || acc.normalized));
                    if (acc.type != fastgltf::AccessorType::Vec3 || !component_ok) {
                        return fail(where + "primitive " + std::to_string(pi) + " morph target " +
                                    std::to_string(t) + " " + std::string(name) + " accessor " +
                                    std::to_string(attr.accessorIndex) +
                                    " is not VEC3 float (or quantized byte / short)");
                    }
                    count = acc.count;
                }
                elements += count;
                if (elements > k_max_morph_elements) {
                    return fail(where + "the file's morph targets exceed the limit of " +
                                std::to_string(k_max_morph_elements) + " vertex deltas");
                }
            }
        }
        if (!mesh.weights.empty() && mesh.weights.size() != targets) {
            return fail(where + std::to_string(mesh.weights.size()) + " default weights for " +
                        std::to_string(targets) + " morph targets");
        }
    }
    for (std::size_t ni = 0; ni < asset.nodes.size(); ++ni) {
        const fastgltf::Node& node = asset.nodes[ni];
        if (node.weights.empty()) continue;
        const std::size_t targets =
            node.meshIndex.has_value() && !asset.meshes[*node.meshIndex].primitives.empty()
                ? asset.meshes[*node.meshIndex].primitives[0].targets.size()
                : 0;
        if (node.weights.size() != targets) {
            return fail("glTF: node " + std::to_string(ni) + ": " +
                        std::to_string(node.weights.size()) + " morph weights for " +
                        std::to_string(targets) + " morph targets");
        }
    }
    return {};
}

} // namespace

// Structural validation of a parsed asset, run before any extraction. glTF
// files are untrusted input: every cross-reference the loader follows is
// range-checked here, attribute accessors must agree with POSITION's count
// (they are written by index into arrays sized from it), and the node graph
// must be a forest (each node has at most one parent, no cycles) because
// scene assembly, skin extraction and world-matrix resolution recurse over
// it. fastgltf::validate is deliberately NOT used: it enforces the whole
// spec (e.g. POSITION min/max) and rejects files real exporters produce and
// the loader handles fine — these checks cover exactly what the loader
// dereferences.
[[nodiscard]] std::expected<void, core::Error> validate_asset(const fastgltf::Asset& asset) {
    if (auto ok = validate_buffer_ranges(asset); !ok) return ok;
    const std::size_t n_acc = asset.accessors.size();
    const std::size_t n_nodes = asset.nodes.size();

    for (std::size_t mi = 0; mi < asset.meshes.size(); ++mi) {
        for (const fastgltf::Primitive& prim : asset.meshes[mi].primitives) {
            const auto* pos = prim.findAttribute("POSITION");
            std::size_t vertex_count = 0;
            if (pos != prim.attributes.cend()) {
                if (pos->accessorIndex >= n_acc) return fail("glTF: POSITION accessor out of range");
                vertex_count = asset.accessors[pos->accessorIndex].count;
            }
            for (const auto& attr : prim.attributes) {
                if (attr.accessorIndex >= n_acc) {
                    return fail("glTF: mesh " + std::to_string(mi) + " attribute accessor out of range");
                }
                if (pos != prim.attributes.cend() &&
                    asset.accessors[attr.accessorIndex].count != vertex_count) {
                    return fail("glTF: mesh " + std::to_string(mi) + " attribute '" +
                                std::string(std::string_view(attr.name)) + "' count differs from POSITION");
                }
            }
            for (std::size_t t = 0; t < prim.targets.size(); ++t) {
                for (const auto& attr : prim.targets[t]) {
                    const std::string what = "glTF: mesh " + std::to_string(mi) + " morph target " +
                                             std::to_string(t) + " attribute '" +
                                             std::string(std::string_view(attr.name)) + "'";
                    if (attr.accessorIndex >= n_acc) return fail(what + ": accessor out of range");
                    if (pos != prim.attributes.cend() &&
                        asset.accessors[attr.accessorIndex].count != vertex_count) {
                        return fail(what + ": count differs from POSITION");
                    }
                }
            }
            if (prim.indicesAccessor.has_value() && prim.indicesAccessor.value() >= n_acc) {
                return fail("glTF: index accessor out of range");
            }
            if (prim.materialIndex.has_value() &&
                prim.materialIndex.value() >= asset.materials.size()) {
                return fail("glTF: primitive material index out of range");
            }
        }
    }

    for (const fastgltf::Texture& tex : asset.textures) {
        if ((tex.imageIndex.has_value() && tex.imageIndex.value() >= asset.images.size()) ||
            (tex.basisuImageIndex.has_value() &&
             tex.basisuImageIndex.value() >= asset.images.size())) {
            return fail("glTF: texture image index out of range");
        }
    }
    const auto check_texture = [&](const auto& info) -> bool {
        return !info.has_value() || info->textureIndex < asset.textures.size();
    };
    for (const fastgltf::Material& mat : asset.materials) {
        bool ok = check_texture(mat.pbrData.baseColorTexture) &&
                  check_texture(mat.pbrData.metallicRoughnessTexture) &&
                  check_texture(mat.normalTexture) && check_texture(mat.occlusionTexture) &&
                  check_texture(mat.emissiveTexture);
        if (mat.volume != nullptr) ok = ok && check_texture(mat.volume->thicknessTexture);
        if (!ok) return fail("glTF: material texture or image index out of range");
    }

    // Node graph: references in range, at most one parent, acyclic.
    std::vector<std::uint8_t> has_parent(n_nodes, 0);
    for (std::size_t ni = 0; ni < n_nodes; ++ni) {
        const fastgltf::Node& n = asset.nodes[ni];
        if (n.meshIndex.has_value() && n.meshIndex.value() >= asset.meshes.size()) {
            return fail("glTF: node mesh index out of range");
        }
        if (n.skinIndex.has_value() && n.skinIndex.value() >= asset.skins.size()) {
            return fail("glTF: node skin index out of range");
        }
        for (const std::size_t c : n.children) {
            if (c >= n_nodes || c == ni) return fail("glTF: node child index invalid");
            if (has_parent[c] != 0) return fail("glTF: node has more than one parent");
            has_parent[c] = 1;
        }
    }
    // With one parent per node, a cycle is exactly a set of nodes no root
    // reaches: walk down from the roots iteratively and require full coverage.
    {
        std::vector<std::uint8_t> reached(n_nodes, 0);
        std::vector<std::size_t> stack;
        for (std::size_t ni = 0; ni < n_nodes; ++ni) {
            if (has_parent[ni] == 0) stack.push_back(ni);
        }
        std::size_t count = 0;
        while (!stack.empty()) {
            const std::size_t ni = stack.back();
            stack.pop_back();
            if (reached[ni] != 0) continue;
            reached[ni] = 1;
            ++count;
            for (const std::size_t c : asset.nodes[ni].children) stack.push_back(c);
        }
        if (count != n_nodes) return fail("glTF: node hierarchy contains a cycle");
    }

    for (const fastgltf::Skin& skin : asset.skins) {
        for (const std::size_t j : skin.joints) {
            if (j >= n_nodes) return fail("glTF: skin joint index out of range");
        }
        if (skin.inverseBindMatrices.has_value() && skin.inverseBindMatrices.value() >= n_acc) {
            return fail("glTF: inverse bind matrix accessor out of range");
        }
    }
    for (const fastgltf::Animation& anim : asset.animations) {
        for (const fastgltf::AnimationSampler& smp : anim.samplers) {
            if (smp.inputAccessor >= n_acc || smp.outputAccessor >= n_acc) {
                return fail("glTF: animation sampler accessor out of range");
            }
        }
        for (const fastgltf::AnimationChannel& ch : anim.channels) {
            if (ch.samplerIndex >= anim.samplers.size() ||
                (ch.nodeIndex.has_value() && ch.nodeIndex.value() >= n_nodes)) {
                return fail("glTF: animation channel reference out of range");
            }
        }
    }
    for (const fastgltf::Scene& sc : asset.scenes) {
        for (const std::size_t ni : sc.nodeIndices) {
            if (ni >= n_nodes) return fail("glTF: scene node index out of range");
        }
    }
    if (auto ok = validate_accessor_uses(asset); !ok) return ok;
    return validate_morph_targets(asset);
}

namespace {

// fastgltf's extras callback: keeps each material's extras as JSON text.
void collect_material_extras(simdjson::dom::object* extras, std::size_t index,
                             fastgltf::Category category, void* user) {
    if (extras == nullptr || user == nullptr || category != fastgltf::Category::Materials) return;
    // Material indices come from the document's own array: bound them so a
    // hostile file cannot make this allocate without limit.
    constexpr std::size_t k_max_materials = std::size_t{1} << 16;
    if (index >= k_max_materials) return;
    std::string text = simdjson::minify(*extras);
    if (text.size() > k_max_extras_bytes) return;
    auto& out = static_cast<GltfExtras*>(user)->materials;
    if (out.size() <= index) out.resize(index + 1);
    out[index] = std::move(text);
}

} // namespace

std::expected<fastgltf::Asset, core::Error>
parse_gltf(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir,
           GltfExtras* extras, const std::filesystem::path& uri_root) {
    fastgltf::Parser parser(kParserExtensions);
    if (extras != nullptr) {
        extras->materials.clear();
        parser.setUserPointer(extras);
        parser.setExtrasParseCallback(&collect_material_extras);
    }
    fastgltf::Expected<fastgltf::Asset> parsed = parser.loadGltf(data, base_dir, kLoadOptions);
    if (parsed.error() != fastgltf::Error::None) {
        return fail(std::string("fastgltf parse failed: ") +
                    std::string(fastgltf::getErrorMessage(parsed.error())));
    }
    fastgltf::Asset asset = std::move(parsed.get());
    if (auto loaded = load_external_sources(asset, base_dir, uri_root); !loaded) {
        return std::unexpected(loaded.error());
    }
    if (auto decoded = decode_meshopt_buffers(asset); !decoded) {
        return std::unexpected(decoded.error());
    }
    if (auto valid = validate_asset(asset); !valid) return std::unexpected(valid.error());
    if (extras != nullptr) extras->materials.resize(asset.materials.size());
    return asset;
}

} // namespace gltf_detail

} // namespace engine::scene
