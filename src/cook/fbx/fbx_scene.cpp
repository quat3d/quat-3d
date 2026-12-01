// Loading an untrusted FBX file with ufbx (#338): size cap before reading,
// parser memory / allocation caps, a hierarchy depth limit, no external
// files, and the scene converted to the engine's space (metres, right-handed
// +Y up) by ufbx itself.

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#include <ufbx.h>

#include "cook/fbx/internal.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::cook::fbx_detail {

namespace fs = std::filesystem;

void SceneDeleter::operator()(ufbx_scene* scene) const noexcept { ufbx_free_scene(scene); }

std::string_view axis_name(int axis) noexcept {
    switch (axis) {
    case UFBX_COORDINATE_AXIS_POSITIVE_X: return "+X";
    case UFBX_COORDINATE_AXIS_NEGATIVE_X: return "-X";
    case UFBX_COORDINATE_AXIS_POSITIVE_Y: return "+Y";
    case UFBX_COORDINATE_AXIS_NEGATIVE_Y: return "-Y";
    case UFBX_COORDINATE_AXIS_POSITIVE_Z: return "+Z";
    case UFBX_COORDINATE_AXIS_NEGATIVE_Z: return "-Z";
    default: return "unknown";
    }
}

namespace {

// What went wrong, in words a user can act on, plus ufbx's own detail.
[[nodiscard]] std::string describe_error(const ufbx_error& e, const FbxLimits& limits) {
    std::string what;
    switch (e.type) {
    case UFBX_ERROR_TRUNCATED_FILE: what = "the file is truncated (it ends in the middle of its data)"; break;
    case UFBX_ERROR_UNRECOGNIZED_FILE_FORMAT: what = "not an FBX file (no binary or ASCII FBX header)"; break;
    case UFBX_ERROR_EMPTY_FILE: what = "the file is empty"; break;
    case UFBX_ERROR_MEMORY_LIMIT:
        what = "parsing needs more than the " + std::to_string(limits.max_parser_bytes >> 20) +
               " MiB memory limit";
        break;
    case UFBX_ERROR_ALLOCATION_LIMIT:
        what = "parsing needs more than the " + std::to_string(limits.max_allocations) +
               "-allocation limit";
        break;
    case UFBX_ERROR_NODE_DEPTH_LIMIT:
        what = "the node hierarchy is deeper than " + std::to_string(limits.max_node_depth) + " levels";
        break;
    case UFBX_ERROR_OUT_OF_MEMORY: what = "out of memory while parsing"; break;
    case UFBX_ERROR_BAD_INDEX: what = "the file has an out-of-range index"; break;
    case UFBX_ERROR_INVALID_UTF8: what = "the file has a string that is not valid UTF-8"; break;
    case UFBX_ERROR_BAD_NURBS: what = "the file has an invalid NURBS surface"; break;
    default: what = "the file is malformed"; break;
    }
    std::string detail(e.description.data, e.description.length);
    if (e.info_length > 0) {
        if (!detail.empty()) detail += ": ";
        detail.append(e.info, e.info_length);
    }
    if (!detail.empty()) what += " (" + detail + ")";
    return what;
}

void cap_allocator(ufbx_allocator_opts& a, const FbxLimits& limits) {
    a.memory_limit = static_cast<std::size_t>(limits.max_parser_bytes);
    a.allocation_limit = static_cast<std::size_t>(limits.max_allocations);
}

} // namespace

std::expected<ScenePtr, core::Error> load_scene(const fs::path& input, const FbxLimits& limits) {
    const std::string name = core::path_to_utf8(input);
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(input, ec);
    if (ec) return fail("cannot read '" + name + "': " + ec.message());
    if (size > limits.max_file_bytes) {
        return fail("'" + name + "' is " + std::to_string(size) + " bytes, over the " +
                    std::to_string(limits.max_file_bytes) + "-byte limit");
    }
    // Read through std::filesystem::path (never a UTF-8 char* on Windows).
    std::ifstream in(input, std::ios::binary);
    if (!in) return fail("cannot open '" + name + "'");
    std::vector<char> bytes(static_cast<std::size_t>(size));
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (static_cast<std::uintmax_t>(in.gcount()) != size) return fail("cannot read '" + name + "'");

    ufbx_load_opts o{};
    cap_allocator(o.temp_allocator, limits);
    cap_allocator(o.result_allocator, limits);
    o.node_depth_limit = limits.max_node_depth;
    o.load_external_files = false;          // never follow paths from the file
    o.generate_missing_normals = true;
    o.clean_skin_weights = true;            // negative / zero / NaN weights dropped
    o.normalize_normals = true;
    o.normalize_tangents = true;
    o.target_axes = ufbx_axes_right_handed_y_up;
    o.target_unit_meters = 1.0;
    o.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    // glTF nodes have no geometric transforms or pivots: fold them into the
    // geometry (helper nodes where a mesh is instanced).
    o.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY;
    o.pivot_handling = UFBX_PIVOT_HANDLING_ADJUST_TO_PIVOT;
    // glTF only has standard scale inheritance.
    o.inherit_mode_handling = UFBX_INHERIT_MODE_HANDLING_COMPENSATE;
    o.unicode_error_handling = UFBX_UNICODE_ERROR_HANDLING_UNDERSCORE;
    o.filename.data = name.c_str();
    o.filename.length = name.size();

    ufbx_error error{};
    ufbx_scene* scene = ufbx_load_memory(bytes.data(), bytes.size(), &o, &error);
    if (scene == nullptr) return fail("'" + name + "': " + describe_error(error, limits));
    return ScenePtr(scene);
}

void describe_scene(const ufbx_scene& scene, FbxReport& r) {
    r.file_version = scene.metadata.version;
    r.ascii = scene.metadata.ascii;
    r.creator.assign(scene.metadata.creator.data, scene.metadata.creator.length);
    const ufbx_coordinate_axes& axes = scene.settings.axes;
    r.source_up_axis = axis_name(axes.up);
    r.source_front_axis = axis_name(axes.front);
    r.source_unit_meters = scene.settings.unit_meters > 0 ? scene.settings.unit_meters : 1.0;
    r.axes_converted = axes.up != UFBX_COORDINATE_AXIS_POSITIVE_Y ||
                       axes.front != UFBX_COORDINATE_AXIS_POSITIVE_Z ||
                       axes.right != UFBX_COORDINATE_AXIS_POSITIVE_X;
    r.units_converted = std::abs(r.source_unit_meters - 1.0) > 1e-9;
    r.nodes = scene.nodes.count > 0 ? static_cast<std::uint32_t>(scene.nodes.count - 1) : 0; // minus root
    if (r.axes_converted) {
        r.notes.push_back("axes: the file is " + r.source_up_axis + " up, " + r.source_front_axis +
                          " front; converted to +Y up (glTF)");
    }
    if (r.units_converted) {
        const double cm = r.source_unit_meters * 100.0;
        r.notes.push_back(std::abs(cm - 1.0) < 1e-9
                              ? std::string("units: centimetres converted to metres (scale 0.01)")
                              : "units: 1 file unit = " + std::to_string(r.source_unit_meters) +
                                    " m; converted to metres");
    }
    for (const ufbx_warning& w : scene.metadata.warnings) {
        std::string text(w.description.data, w.description.length);
        if (w.count > 1) text += " (" + std::to_string(w.count) + " times)";
        r.notes.push_back("ufbx warning: " + text);
    }
    if (scene.cameras.count > 0 || scene.lights.count > 0) {
        r.notes.push_back(std::to_string(scene.cameras.count) + " camera(s) and " +
                          std::to_string(scene.lights.count) + " light(s) are not converted");
    }
    if (scene.blend_deformers.count > 0) {
        r.notes.push_back(std::to_string(scene.blend_deformers.count) +
                          " blend shape deformer(s) are not converted (no morph targets)");
    }
}

} // namespace engine::cook::fbx_detail
