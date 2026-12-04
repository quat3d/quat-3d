// Opaque pipelines are unchanged by alpha masking (R12.11, issue #35): the
// opaque GBuffer and shadow entry points contain no discard anywhere in
// their call graphs, so drivers keep early depth testing for them; only the
// MASK variants (and the translucent caster) can discard. And both GBuffer
// entry points write the same colour targets: anything a GBuffer writer
// outputs (velocity, R11) must come from the shared gbuffer_shade<A> body, or
// the masked pipeline would leave a target unwritten. Checked on the cooked
// SPIR-V the pipelines are built from.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace {

// SPIR-V opcodes the walk needs.
constexpr std::uint32_t k_op_entry_point = 15;
constexpr std::uint32_t k_op_variable = 59;
constexpr std::uint32_t k_op_decorate = 71;
constexpr std::uint32_t k_storage_input = 1;
constexpr std::uint32_t k_storage_output = 3;
constexpr std::uint32_t k_decoration_location = 30;
constexpr std::uint32_t k_op_function = 54;
constexpr std::uint32_t k_op_function_end = 56;
constexpr std::uint32_t k_op_function_call = 57;
constexpr std::uint32_t k_op_kill = 252;
constexpr std::uint32_t k_op_terminate_invocation = 4416;
constexpr std::uint32_t k_op_demote = 5380;

struct Module {
    std::map<std::string, std::uint32_t> entry_points; // name -> function id
    std::map<std::string, std::vector<std::uint32_t>> interfaces; // name -> interface ids
    std::set<std::uint32_t> inputs;                    // Input storage-class variables
    std::set<std::uint32_t> outputs;                   // Output storage-class variables
    std::map<std::uint32_t, std::uint32_t> locations;  // variable -> Location
    std::map<std::uint32_t, std::set<std::uint32_t>> calls;
    std::set<std::uint32_t> discarding; // functions containing a discard
};

std::vector<std::uint32_t> read_words(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::uint32_t> words(bytes.size() / 4);
    for (std::size_t i = 0; i < words.size(); ++i) {
        words[i] = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[4 * i])) |
                   static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[4 * i + 1])) << 8U |
                   static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[4 * i + 2])) << 16U |
                   static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[4 * i + 3])) << 24U;
    }
    return words;
}

// A SPIR-V literal string packed into words [begin, end).
std::string literal_string(const std::vector<std::uint32_t>& w, std::size_t begin,
                           std::size_t end) {
    std::string out;
    for (std::size_t k = begin; k < end; ++k) {
        for (unsigned b = 0; b < 4; ++b) {
            const char c = static_cast<char>((w[k] >> (8U * b)) & 0xFFU);
            if (c == '\0') return out;
            out.push_back(c);
        }
    }
    return out;
}

Module parse(const std::vector<std::uint32_t>& w) {
    Module m;
    std::uint32_t current = 0;
    for (std::size_t i = 5; i < w.size();) {
        const std::uint32_t count = w[i] >> 16U;
        const std::uint32_t op = w[i] & 0xFFFFU;
        if (count == 0 || i + count > w.size()) break;
        if (op == k_op_entry_point && count > 3) {
            const std::string name = literal_string(w, i + 3, i + count);
            m.entry_points[name] = w[i + 2];
            const std::size_t first = i + 3 + (name.size() + 4) / 4; // past the padded name
            m.interfaces[name].assign(w.begin() + static_cast<std::ptrdiff_t>(first),
                                      w.begin() + static_cast<std::ptrdiff_t>(i + count));
        } else if (op == k_op_variable && count > 3 && w[i + 3] == k_storage_output) {
            m.outputs.insert(w[i + 2]);
        } else if (op == k_op_variable && count > 3 && w[i + 3] == k_storage_input) {
            m.inputs.insert(w[i + 2]);
        } else if (op == k_op_decorate && count > 3 && w[i + 2] == k_decoration_location) {
            m.locations[w[i + 1]] = w[i + 3];
        } else if (op == k_op_function && count > 2) {
            current = w[i + 2];
        } else if (op == k_op_function_end) {
            current = 0;
        } else if (op == k_op_function_call && count > 3 && current != 0) {
            m.calls[current].insert(w[i + 3]);
        } else if ((op == k_op_kill || op == k_op_terminate_invocation || op == k_op_demote) &&
                   current != 0) {
            m.discarding.insert(current);
        }
        i += count;
    }
    return m;
}

// 1 when a function reachable from entry point `name` discards, 0 when none
// does, -1 when the module has no such entry point.
int can_discard(const Module& m, const std::string& name) {
    const auto entry = m.entry_points.find(name);
    if (entry == m.entry_points.end()) return -1;
    std::set<std::uint32_t> seen;
    std::vector<std::uint32_t> stack{entry->second};
    while (!stack.empty()) {
        const std::uint32_t f = stack.back();
        stack.pop_back();
        if (!seen.insert(f).second) continue;
        if (m.discarding.count(f) != 0) return 1;
        if (const auto c = m.calls.find(f); c != m.calls.end()) {
            stack.insert(stack.end(), c->second.begin(), c->second.end());
        }
    }
    return 0;
}

// Locations of the Output variables entry point `name` writes.
std::set<std::uint32_t> output_locations(const Module& m, const std::string& name) {
    std::set<std::uint32_t> out;
    const auto it = m.interfaces.find(name);
    if (it == m.interfaces.end()) return out;
    for (const std::uint32_t id : it->second) {
        if (m.outputs.count(id) == 0) continue;
        if (const auto loc = m.locations.find(id); loc != m.locations.end()) {
            out.insert(loc->second);
        }
    }
    return out;
}

// Locations of the Input variables entry point `name` declares (what a
// fragment entry point reads: the compiler drops the inputs it never uses).
std::set<std::uint32_t> input_locations(const Module& m, const std::string& name) {
    std::set<std::uint32_t> out;
    const auto it = m.interfaces.find(name);
    if (it == m.interfaces.end()) return out;
    for (const std::uint32_t id : it->second) {
        if (m.inputs.count(id) == 0) continue;
        if (const auto loc = m.locations.find(id); loc != m.locations.end()) {
            out.insert(loc->second);
        }
    }
    return out;
}

Module load(const char* file) {
    const std::filesystem::path path = std::filesystem::path(QUAT_COOKED_SHADER_DIR) / file;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return {};
    return parse(read_words(path));
}

TEST(AlphaVariantShaders, OpaqueEntryPointsNeverDiscard) {
    if (!std::filesystem::is_directory(QUAT_COOKED_SHADER_DIR)) {
        GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    }
    const Module gbuffer = load("gbuffer.spv");
    EXPECT_EQ(can_discard(gbuffer, "fragment_main"), 0);
    EXPECT_EQ(can_discard(gbuffer, "fragment_masked"), 1);
    EXPECT_EQ(can_discard(gbuffer, "fragment_seasonal"), 1); // leaf drop (R25.2)
    // LOD crossfade variants (R9.4.2) discard by dither.
    EXPECT_EQ(can_discard(gbuffer, "fragment_dithered"), 1);
    EXPECT_EQ(can_discard(gbuffer, "fragment_masked_dithered"), 1);
    EXPECT_EQ(can_discard(gbuffer, "fragment_seasonal_dithered"), 1);
    const Module shadow = load("shadow.spv");
    EXPECT_EQ(can_discard(shadow, "fragment_main"), 0);
    // The caster-distance fade (R9.4.2) discards by dither.
    EXPECT_EQ(can_discard(shadow, "fragment_dithered"), 1);
    const Module material = load("shadow_material.spv");
    EXPECT_EQ(can_discard(material, "vertex_main"), 0);
    EXPECT_EQ(can_discard(material, "vertex_masked"), 0);
    EXPECT_EQ(can_discard(material, "fragment_masked"), 1);
    EXPECT_EQ(can_discard(material, "vertex_seasonal"), 0);
    EXPECT_EQ(can_discard(material, "fragment_seasonal"), 1);
    EXPECT_EQ(can_discard(material, "vertex_masked_dithered"), 0);
    EXPECT_EQ(can_discard(material, "fragment_masked_dithered"), 1);
    EXPECT_EQ(can_discard(material, "vertex_seasonal_dithered"), 0);
    EXPECT_EQ(can_discard(material, "fragment_seasonal_dithered"), 1);
    EXPECT_EQ(can_discard(material, "fragment_translucent"), 1);
}

TEST(AlphaVariantShaders, GBufferEntryPointsWriteTheSameTargets) {
    if (!std::filesystem::is_directory(QUAT_COOKED_SHADER_DIR)) {
        GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    }
    const Module gbuffer = load("gbuffer.spv");
    const std::set<std::uint32_t> opaque = output_locations(gbuffer, "fragment_main");
    // albedo, normal, material, coat, emission (A6), velocity (R11)
    EXPECT_EQ(opaque, (std::set<std::uint32_t>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(output_locations(gbuffer, "fragment_masked"), opaque);
    EXPECT_EQ(output_locations(gbuffer, "fragment_seasonal"), opaque);
    EXPECT_EQ(output_locations(gbuffer, "fragment_dithered"), opaque);
    EXPECT_EQ(output_locations(gbuffer, "fragment_masked_dithered"), opaque);
    EXPECT_EQ(output_locations(gbuffer, "fragment_seasonal_dithered"), opaque);
}

// render.pick (#333): each GBuffer variant's pick twin has the same coverage
// (opaque never discards, the rest may) and writes the pick targets: the id
// and the normal.
TEST(AlphaVariantShaders, PickEntryPointsMatchTheGBufferCoverage) {
    if (!std::filesystem::is_directory(QUAT_COOKED_SHADER_DIR)) {
        GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    }
    const Module gbuffer = load("gbuffer.spv");
    for (const char* name : {"fragment_main", "fragment_masked", "fragment_seasonal",
                             "fragment_dithered", "fragment_masked_dithered",
                             "fragment_seasonal_dithered"}) {
        const std::string pick = "pick" + std::string(name).substr(std::string("fragment").size());
        EXPECT_EQ(can_discard(gbuffer, pick), can_discard(gbuffer, name)) << pick;
        EXPECT_EQ(output_locations(gbuffer, pick), (std::set<std::uint32_t>{0, 1})) << pick;
    }
    const Module terrain = load("terrain.spv");
    EXPECT_EQ(can_discard(terrain, "pick_main"), 0);
    EXPECT_EQ(output_locations(terrain, "pick_main"), (std::set<std::uint32_t>{0, 1}));
}

// A vertex output no fragment input consumes is reported by the validation
// layer when the pipeline is created (WARNING-Shader-OutputNotConsumed, #512;
// GpuGBufferVaryings creates them). The locations GBufferVsOut declares are
// read by every GBuffer and pick program; vertex_main carries nothing else
// (opaque, no pick id), so its output count is that shared block, derived
// here instead of written down. From there on, a program's vertex entry point
// writes exactly the optional varyings its fragment entry point reads
// (gbuffer_common.slang VsOut<X, P>: the object-space position, the instance
// hash, the pick id), and every fragment input has a vertex output.
std::size_t shared_varyings(const Module& m) { return output_locations(m, "vertex_main").size(); }

void expect_varyings_consumed(const Module& m, const std::string& vertex,
                              const std::string& fragment) {
    ASSERT_EQ(m.entry_points.count(vertex), 1U) << vertex;
    ASSERT_EQ(m.entry_points.count(fragment), 1U) << fragment;
    const std::size_t shared = shared_varyings(m);
    const std::set<std::uint32_t> written = output_locations(m, vertex);
    const std::set<std::uint32_t> read = input_locations(m, fragment);
    for (const std::uint32_t location : read) {
        EXPECT_EQ(written.count(location), 1U)
            << fragment << " reads location " << location << " that " << vertex << " never writes";
    }
    for (const std::uint32_t location : written) {
        if (location < shared) continue;
        EXPECT_EQ(read.count(location), 1U)
            << vertex << " writes location " << location << " that " << fragment << " never reads";
    }
}

TEST(AlphaVariantShaders, GBufferVertexOutputsAreWhatTheirFragmentReads) {
    if (!std::filesystem::is_directory(QUAT_COOKED_SHADER_DIR)) {
        GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    }
    const Module gbuffer = load("gbuffer.spv");
    // The vertex entry point of each alpha mode: opaque, MASK (the alpha
    // test's position), seasonal (position and instance hash); the relief
    // twins draw with their alpha mode's. The pick twins add the instance id.
    struct Pair {
        const char* vertex;
        const char* fragment;
    };
    const Pair pairs[] = {
        {"vertex_main", "fragment_main"},
        {"vertex_main", "fragment_dithered"},
        {"vertex_masked", "fragment_masked"},
        {"vertex_masked", "fragment_masked_dithered"},
        {"vertex_seasonal", "fragment_seasonal"},
        {"vertex_seasonal", "fragment_seasonal_dithered"},
        {"vertex_main", "fragment_parallax"},
        {"vertex_main", "fragment_parallax_dithered"},
        {"vertex_masked", "fragment_masked_parallax"},
        {"vertex_masked", "fragment_masked_parallax_dithered"},
        {"vertex_pick", "pick_main"},
        {"vertex_pick", "pick_dithered"},
        {"vertex_pick_masked", "pick_masked"},
        {"vertex_pick_masked", "pick_masked_dithered"},
        {"vertex_pick_seasonal", "pick_seasonal"},
        {"vertex_pick_seasonal", "pick_seasonal_dithered"},
    };
    for (const Pair& pair : pairs) expect_varyings_consumed(gbuffer, pair.vertex, pair.fragment);
    // The GBuffer programs carry no pick id; the pick ones carry it and no more.
    const std::size_t shared = shared_varyings(gbuffer);
    EXPECT_GT(shared, 0U);
    EXPECT_EQ(output_locations(gbuffer, "vertex_masked").size(), shared + 1);
    EXPECT_EQ(output_locations(gbuffer, "vertex_seasonal").size(), shared + 2);
    EXPECT_EQ(output_locations(gbuffer, "vertex_pick").size(), shared + 1);
}

// An authored material's program (A6) reads no optional varying either. A
// tree with cooked shaders has it (the shader target cooks every material
// under assets/shaders/materials), so a missing file fails the test: only a
// tree with no cooked shaders at all skips.
TEST(AlphaVariantShaders, AuthoredMaterialVertexOutputsAreWhatTheirFragmentReads) {
    if (!std::filesystem::is_directory(QUAT_COOKED_SHADER_DIR)) {
        GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    }
    const std::filesystem::path lava =
        std::filesystem::path(QUAT_COOKED_SHADER_DIR) / "materials" / "lava.gbuffer.spv";
    std::error_code ec;
    ASSERT_TRUE(std::filesystem::is_regular_file(lava, ec)) << "missing cooked " << lava;
    const Module m = parse(read_words(lava));
    expect_varyings_consumed(m, "vertex_main", "fragment_main");
    expect_varyings_consumed(m, "vertex_pick", "pick_main");
    EXPECT_EQ(output_locations(m, "vertex_pick").size(), shared_varyings(m) + 1);
}

} // namespace
