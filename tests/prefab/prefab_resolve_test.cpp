// Resolving prefabs (ROADMAP E3.1, docs/design/prefabs.md D4, D5): nested prefabs and variants
// flatten to one node list; patches apply; orphans are diagnostics, structural problems errors.

#include <chrono>
#include <map>
#include <string>

#include <gtest/gtest.h>

#include "engine/prefab/resolve.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine::prefab;
using nlohmann::json;

// An in-memory project: path -> document. A reference resolves by path, or by guid "g<path>".
struct Library {
    std::map<std::string, PrefabDoc> docs;
    std::map<std::string, std::uint64_t> hashes;
    int loads = 0;

    void put(const std::string& path, const std::string& text) {
        auto doc = parse_prefab(std::as_bytes(std::span<const char>(text.data(), text.size())), path);
        ASSERT_TRUE(doc.has_value()) << path << ": " << doc.error().message;
        docs[path] = std::move(*doc);
        hashes[path] = hashes[path] + 1;
    }
    [[nodiscard]] PrefabLoader loader() {
        return [this](const PrefabRef& ref) -> std::expected<LoadedPrefab, engine::core::Error> {
            ++loads;
            std::string path = ref.path;
            if (path.empty() && ref.guid.size() > 1) path = ref.guid.substr(1);
            const auto it = docs.find(path);
            if (it == docs.end()) return std::unexpected(engine::core::Error{"prefab " + (ref.path.empty() ? ref.guid : ref.path) + " is not in the project"});
            LoadedPrefab out;
            out.doc = it->second;
            out.ref.path = path;
            out.ref.guid = "g" + path;
            out.content_hash = hashes[path];
            return out;
        };
    }
    [[nodiscard]] std::expected<ResolvedPrefab, engine::core::Error> resolve(const std::string& path) { return resolve_prefab(PrefabRef{"", path}, loader()); }
};

// A unit: root with a body child and a gun child.
const char* const k_unit = R"({"format": 1, "nodes": [
  {"id": "a1b2c3d4", "parent": null, "name": "Unit", "components": {"transform": {"position": [0, 0, 0]}, "point_light": {"radius": 4.0, "color": [1, 0, 0]}}},
  {"id": "7e10aa02", "parent": "a1b2c3d4", "name": "Body", "components": {"point_light": {"radius": 1.0}}},
  {"id": "7e10aa03", "parent": "a1b2c3d4", "name": "Gun", "components": {"point_light": {"radius": 2.0}}},
  {"id": "7e10aa04", "parent": "7e10aa03", "name": "Barrel", "components": {"point_light": {"radius": 3.0}}}
]})";

[[nodiscard]] std::vector<std::string> paths(const ResolvedPrefab& r) {
    std::vector<std::string> out;
    for (const ResolvedNode& n : r.nodes) out.push_back(n.path);
    return out;
}

TEST(PrefabResolve, AFlatPrefabKeepsItsNodesWithPathsAndParents) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    auto r = lib.resolve("unit.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(paths(*r), (std::vector<std::string>{"", "7e10aa02", "7e10aa03", "7e10aa04"}));
    EXPECT_TRUE(r->nodes[0].is_root);
    EXPECT_EQ(r->nodes[0].name, "Unit");
    EXPECT_EQ(r->nodes[1].parent_path, "") << "a child of the root";
    EXPECT_EQ(r->nodes[3].parent_path, "7e10aa03");
    EXPECT_EQ(r->nodes[1].id, "7e10aa02");
    EXPECT_EQ(r->find("7e10aa04")->components["point_light"]["radius"], 3.0);
    EXPECT_EQ(r->find("nope"), nullptr);
    EXPECT_TRUE(r->diagnostics.empty());
    ASSERT_EQ(r->chain.size(), 1U);
    EXPECT_EQ(r->chain[0].ref.path, "unit.prefab.json");
}

TEST(PrefabResolve, ANestedPrefabExpandsInPlaceWithPathsThroughTheInstanceNode) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("squad.prefab.json", R"({"format": 1, "nodes": [
      {"id": "b0000001", "parent": null, "name": "Squad", "components": {"transform": {}}},
      {"id": "b0000002", "parent": "b0000001", "name": "Alpha", "prefab": {"path": "unit.prefab.json"},
       "transform": {"position": [1, 0, 0]},
       "overrides": {"": {"set": {"point_light": {"radius": 9}}}, "7e10aa02": {"name": "Torso"}},
       "removed": ["7e10aa04"]},
      {"id": "b0000003", "parent": "b0000001", "name": "Bravo", "prefab": {"path": "unit.prefab.json"}}
    ]})");
    auto r = lib.resolve("squad.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(paths(*r), (std::vector<std::string>{"", "b0000002", "b0000002/7e10aa02", "b0000002/7e10aa03", "b0000003", "b0000003/7e10aa02", "b0000003/7e10aa03", "b0000003/7e10aa04"}));
    const ResolvedNode* alpha = r->find("b0000002");
    ASSERT_NE(alpha, nullptr);
    EXPECT_FALSE(alpha->is_root);
    EXPECT_EQ(alpha->parent_path, "") << "the instance node hangs under the squad root";
    EXPECT_EQ(alpha->name, "Alpha") << "the instance node's name replaces the inner root's";
    EXPECT_EQ(alpha->components["point_light"]["radius"], 9) << "the instance's override of the inner root";
    EXPECT_EQ(alpha->components["transform"]["position"], (json{1, 0, 0})) << "transform is the instance's placement";
    EXPECT_EQ(r->find("b0000002/7e10aa02")->name, "Torso");
    EXPECT_EQ(r->find("b0000002/7e10aa02")->parent_path, "b0000002") << "inner children hang under the instance node";
    EXPECT_EQ(r->find("b0000002/7e10aa03")->parent_path, "b0000002");
    EXPECT_EQ(r->find("b0000002/7e10aa04"), nullptr) << "removed in this instance";
    EXPECT_NE(r->find("b0000003/7e10aa04"), nullptr) << "the other instance keeps it";
    EXPECT_EQ(r->find("b0000003/7e10aa04")->parent_path, "b0000003/7e10aa03");
    EXPECT_EQ(r->find("b0000003")->components["point_light"]["radius"], 4.0) << "untouched";
    EXPECT_EQ(r->chain.size(), 2U);
}

TEST(PrefabResolve, NestingGoesSeveralLevelsDeep) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("squad.prefab.json", R"({"format": 1, "nodes": [
      {"id": "b0000001", "parent": null, "name": "Squad", "components": {}},
      {"id": "b0000002", "parent": "b0000001", "name": "Alpha", "prefab": "unit.prefab.json"}]})");
    lib.put("army.prefab.json", R"({"format": 1, "nodes": [
      {"id": "c0000001", "parent": null, "name": "Army", "components": {}},
      {"id": "c0000002", "parent": "c0000001", "name": "First", "prefab": "squad.prefab.json",
       "overrides": {"b0000002/7e10aa03": {"set": {"point_light": {"radius": 7}}}}}]})");
    auto r = lib.resolve("army.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    const ResolvedNode* gun = r->find("c0000002/b0000002/7e10aa03");
    ASSERT_NE(gun, nullptr) << "a node three prefabs down";
    EXPECT_EQ(gun->components["point_light"]["radius"], 7) << "an override addresses it through both instance nodes";
    EXPECT_EQ(gun->parent_path, "c0000002/b0000002");
    EXPECT_EQ(r->chain.size(), 3U);
}

TEST(PrefabResolve, ANestedPrefabCanBeTheRootOfAFile) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("wrapped.prefab.json", R"({"format": 1, "nodes": [{"id": "b0000001", "parent": null, "name": "Wrapped", "prefab": "unit.prefab.json",
        "overrides": {"": {"set": {"point_light": {"radius": 5}}}}}]})");
    auto r = lib.resolve("wrapped.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(paths(*r), (std::vector<std::string>{"", "7e10aa02", "7e10aa03", "7e10aa04"})) << "the instance is the root: paths stay as the inner prefab's";
    EXPECT_TRUE(r->nodes[0].is_root);
    EXPECT_EQ(r->nodes[0].name, "Wrapped");
    EXPECT_EQ(r->nodes[0].components["point_light"]["radius"], 5);
}

TEST(PrefabResolve, AVariantIsItsBaseWithAPatch) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("vet.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
      "overrides": {
        "": {"name": "Veteran", "set": {"point_light": {"radius": 5, "color": [0, 1, 0]}}, "add": {"transform": {"position": [0, 1, 0]}}},
        "7e10aa02": {"set": {"point_light": {"radius": 1.5}}, "remove": ["point_light"]},
        "7e10aa04": {"parent": ""}},
      "added": [{"id": "11ee00b1", "parent": "", "name": "Chevron", "components": {"point_light": {"radius": 0.1}}},
                {"id": "11ee00b2", "parent": "11ee00b1", "name": "Pip", "components": {}}],
      "removed": ["7e10aa03"]})");
    auto r = lib.resolve("vet.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->nodes[0].name, "Veteran");
    EXPECT_EQ(r->nodes[0].components["point_light"]["radius"], 5);
    EXPECT_EQ(r->nodes[0].components["point_light"]["color"], (json{0, 1, 0})) << "an array replaces whole";
    EXPECT_EQ(r->nodes[0].components["transform"]["position"], (json{0, 1, 0})) << "the base's transform merged field by field";
    EXPECT_EQ(r->find("7e10aa03"), nullptr) << "removed";
    const ResolvedNode* barrel = r->find("7e10aa04");
    ASSERT_NE(barrel, nullptr) << "the barrel's parent (the gun) was removed with its subtree...";
    EXPECT_EQ(barrel->parent_path, "") << "...but the barrel was re-parented to the root first";
    EXPECT_TRUE(r->find("7e10aa02")->components.contains("point_light") == false) << "removed component";
    EXPECT_EQ(r->find("11ee00b1")->parent_path, "");
    EXPECT_EQ(r->find("11ee00b2")->parent_path, "11ee00b1");
    // Parents precede their children.
    std::map<std::string, std::size_t> position;
    for (std::size_t i = 0; i < r->nodes.size(); ++i) position[r->nodes[i].path] = i;
    for (const ResolvedNode& n : r->nodes) {
        if (!n.is_root) EXPECT_LT(position.at(n.parent_path), position.at(n.path)) << n.path;
    }
    EXPECT_EQ(r->chain.size(), 2U);
    EXPECT_EQ(r->chain[0].ref.path, "vet.prefab.json");
    EXPECT_TRUE(r->diagnostics.empty());
}

TEST(PrefabResolve, AVariantOfAVariantAppliesTheChainInOrder) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("vet.prefab.json", R"({"format": 1, "base": "unit.prefab.json", "overrides": {"": {"name": "Veteran", "set": {"point_light": {"radius": 5}}}}})");
    lib.put("elite.prefab.json", R"({"format": 1, "base": "vet.prefab.json", "overrides": {"": {"set": {"point_light": {"radius": 6}}}, "7e10aa02": {"name": "Plate"}}})");
    auto r = lib.resolve("elite.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->nodes[0].name, "Veteran") << "from the middle of the chain";
    EXPECT_EQ(r->nodes[0].components["point_light"]["radius"], 6) << "the last patch wins";
    EXPECT_EQ(r->find("7e10aa02")->name, "Plate");
    EXPECT_EQ(r->chain.size(), 3U);
    // A reference plus a patch (what a scene instance is).
    Patch patch;
    patch.overrides[""].name = "Alpha 1";
    auto instance = resolve_prefab(PrefabRef{"", "elite.prefab.json"}, patch, lib.loader());
    ASSERT_TRUE(instance.has_value()) << instance.error().message;
    EXPECT_EQ(instance->nodes[0].name, "Alpha 1");
    EXPECT_EQ(lib.resolve("elite.prefab.json")->nodes[0].name, "Veteran") << "the file is unchanged";
}

TEST(PrefabResolve, AddingAnArrayOverrideReplacesTheWholeArray) {
    Library lib;
    lib.put("a.prefab.json", R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "A", "components": {"point_light": {"color": [1, 1, 1], "radius": 1}}}]})");
    lib.put("b.prefab.json", R"({"format": 1, "base": "a.prefab.json", "overrides": {"": {"set": {"point_light": {"color": [0.5, 0.25, 0.125]}}}}})");
    auto r = lib.resolve("b.prefab.json");
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->nodes[0].components["point_light"]["color"], (json{0.5, 0.25, 0.125})) << "Q5: the whole array, not item by item";
    EXPECT_EQ(r->nodes[0].components["point_light"]["radius"], 1);
}

TEST(PrefabResolve, OverridesOnWhatTheBaseLacksAreOrphanDiagnosticsNotErrors) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("vet.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
      "overrides": {"deadbeef": {"name": "Ghost"}, "7e10aa02": {"set": {"decal": {"opacity": 1}}, "remove": ["audio_source"]}},
      "removed": ["cafef00d"]})");
    auto r = lib.resolve("vet.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_EQ(r->diagnostics.size(), 4U);
    std::string all;
    for (const Diagnostic& d : r->diagnostics) {
        EXPECT_EQ(d.severity, Diagnostic::Severity::warning);
        EXPECT_EQ(d.prefab, "vet.prefab.json");
        all += d.node + ": " + d.message + "\n";
    }
    EXPECT_NE(all.find("deadbeef"), std::string::npos) << all;
    EXPECT_NE(all.find("cafef00d"), std::string::npos) << all;
    EXPECT_NE(all.find("'decal'"), std::string::npos) << all;
    EXPECT_NE(all.find("'audio_source'"), std::string::npos) << all;
    EXPECT_EQ(r->nodes.size(), 4U) << "the rest still resolves";
}

TEST(PrefabResolve, AddingAComponentTheBaseGainedMeanwhileBecomesADeltaOverIt) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("vet.prefab.json", R"({"format": 1, "base": "unit.prefab.json", "overrides": {"": {"add": {"point_light": {"radius": 8}}}}})");
    auto r = lib.resolve("vet.prefab.json");
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->nodes[0].components["point_light"]["radius"], 8);
    EXPECT_EQ(r->nodes[0].components["point_light"]["color"], (json{1, 0, 0})) << "the base's other fields survive (D7)";
}

TEST(PrefabResolve, CyclesAreErrorsNamingTheLoop) {
    Library lib;
    lib.put("a.prefab.json", R"({"format": 1, "nodes": [{"id": "a0000001", "parent": null, "name": "A", "components": {}},
        {"id": "a0000002", "parent": "a0000001", "name": "InnerB", "prefab": "b.prefab.json"}]})");
    lib.put("b.prefab.json", R"({"format": 1, "nodes": [{"id": "b0000001", "parent": null, "name": "B", "components": {}},
        {"id": "b0000002", "parent": "b0000001", "name": "InnerA", "prefab": "a.prefab.json"}]})");
    auto r = lib.resolve("a.prefab.json");
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("cycle"), std::string::npos) << r.error().message;
    EXPECT_NE(r.error().message.find("a.prefab.json -> b.prefab.json -> a.prefab.json"), std::string::npos) << r.error().message;
    // A prefab that nests itself, and a variant that is its own base.
    lib.put("self.prefab.json", R"({"format": 1, "nodes": [{"id": "a0000001", "parent": null, "name": "S", "prefab": "self.prefab.json"}]})");
    EXPECT_NE(lib.resolve("self.prefab.json").error().message.find("cycle"), std::string::npos);
    lib.put("v1.prefab.json", R"({"format": 1, "base": "v2.prefab.json"})");
    lib.put("v2.prefab.json", R"({"format": 1, "base": "v1.prefab.json"})");
    EXPECT_NE(lib.resolve("v1.prefab.json").error().message.find("cycle"), std::string::npos);
    // The same prefab twice in one file is not a cycle.
    lib.put("unit.prefab.json", k_unit);
    lib.put("pair.prefab.json", R"({"format": 1, "nodes": [{"id": "a0000001", "parent": null, "name": "P", "components": {}},
        {"id": "a0000002", "parent": "a0000001", "name": "L", "prefab": "unit.prefab.json"},
        {"id": "a0000003", "parent": "a0000001", "name": "R", "prefab": "unit.prefab.json"}]})");
    EXPECT_OK(lib.resolve("pair.prefab.json"));
}

TEST(PrefabResolve, ChainsDeeperThanTheCapAreErrors) {
    Library lib;
    lib.put("p0.prefab.json", k_unit);
    for (std::size_t i = 1; i <= k_max_chain_depth + 1; ++i) {
        lib.put("p" + std::to_string(i) + ".prefab.json", R"({"format": 1, "base": "p)" + std::to_string(i - 1) + R"(.prefab.json"})");
    }
    EXPECT_OK(lib.resolve("p" + std::to_string(k_max_chain_depth - 1) + ".prefab.json"));
    auto deep = lib.resolve("p" + std::to_string(k_max_chain_depth + 1) + ".prefab.json");
    ASSERT_FALSE(deep.has_value());
    EXPECT_NE(deep.error().message.find("deeper than 8"), std::string::npos) << deep.error().message;
}

TEST(PrefabResolve, MissingBasesAndNestedPrefabsAreErrorsNamingThePath) {
    Library lib;
    lib.put("vet.prefab.json", R"({"format": 1, "base": "gone.prefab.json"})");
    auto variant = lib.resolve("vet.prefab.json");
    ASSERT_FALSE(variant.has_value());
    EXPECT_NE(variant.error().message.find("vet.prefab.json"), std::string::npos) << variant.error().message;
    EXPECT_NE(variant.error().message.find("gone.prefab.json"), std::string::npos) << variant.error().message;
    EXPECT_NE(variant.error().message.find("base"), std::string::npos) << variant.error().message;
    lib.put("outer.prefab.json", R"({"format": 1, "nodes": [{"id": "a0000001", "parent": null, "name": "O", "components": {}},
        {"id": "a0000002", "parent": "a0000001", "name": "Missing", "prefab": {"guid": "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1", "path": "gone.prefab.json"}}]})");
    auto nested = lib.resolve("outer.prefab.json");
    ASSERT_FALSE(nested.has_value());
    EXPECT_NE(nested.error().message.find("outer.prefab.json"), std::string::npos) << nested.error().message;
    EXPECT_NE(nested.error().message.find("a0000002"), std::string::npos) << nested.error().message;
    EXPECT_NE(nested.error().message.find("nested prefab"), std::string::npos) << nested.error().message;
    EXPECT_FALSE(lib.resolve("never.prefab.json").has_value());
}

TEST(PrefabResolve, PatchesThatCannotApplyAreErrors) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    const auto resolve_variant = [&](const std::string& body) {
        lib.put("v.prefab.json", R"({"format": 1, "base": "unit.prefab.json", )" + body + "}");
        return lib.resolve("v.prefab.json");
    };
    auto into_own_subtree = resolve_variant(R"("overrides": {"7e10aa03": {"parent": "7e10aa04"}})");
    ASSERT_FALSE(into_own_subtree.has_value());
    EXPECT_NE(into_own_subtree.error().message.find("own subtree"), std::string::npos) << into_own_subtree.error().message;
    auto missing_parent = resolve_variant(R"("overrides": {"7e10aa03": {"parent": "11111111"}})");
    ASSERT_FALSE(missing_parent.has_value());
    EXPECT_NE(missing_parent.error().message.find("not a node"), std::string::npos) << missing_parent.error().message;
    auto root_parent = resolve_variant(R"("overrides": {"": {"parent": "7e10aa02"}})");
    ASSERT_FALSE(root_parent.has_value());
    EXPECT_NE(root_parent.error().message.find("root"), std::string::npos) << root_parent.error().message;
    auto id_collision = resolve_variant(R"("added": [{"id": "7e10aa02", "parent": "", "name": "x", "components": {}}])");
    ASSERT_FALSE(id_collision.has_value());
    EXPECT_NE(id_collision.error().message.find("7e10aa02"), std::string::npos) << id_collision.error().message;
    auto orphan_parent = resolve_variant(R"("added": [{"id": "11ee00b1", "parent": "99999999", "name": "x", "components": {}}])");
    ASSERT_FALSE(orphan_parent.has_value());
    EXPECT_NE(orphan_parent.error().message.find("99999999"), std::string::npos) << orphan_parent.error().message;
    // An added node under a removed one has lost its parent: not silently dropped.
    auto under_removed = resolve_variant(R"("removed": ["7e10aa03"], "added": [{"id": "11ee00b1", "parent": "7e10aa03", "name": "x", "components": {}}])");
    ASSERT_FALSE(under_removed.has_value());
    EXPECT_NE(under_removed.error().message.find("not a node"), std::string::npos) << under_removed.error().message;
    // The root of the instance cannot be removed through the API either.
    ResolvedPrefab flat = *lib.resolve("unit.prefab.json");
    Patch          root_removal;
    root_removal.removed.push_back("");
    EXPECT_FALSE(apply_patch(flat, root_removal, "test").has_value());
}

TEST(PrefabResolve, TheNodeCapIsAnError) {
    Library lib;
    // 1 000 children, nested 101 times: more than 100 000 nodes.
    const auto id = [](int i) {
        char buf[9];
        std::snprintf(buf, sizeof buf, "%08x", i);
        return std::string(buf);
    };
    json wide = {{"format", 1}, {"nodes", json::array({{{"id", id(1)}, {"parent", nullptr}, {"name", "W"}, {"components", json::object()}}})}};
    for (int i = 0; i < 1000; ++i) wide["nodes"].push_back({{"id", id(i + 2)}, {"parent", id(1)}, {"name", "c"}, {"components", json::object()}});
    lib.put("wide.prefab.json", wide.dump());
    json huge = {{"format", 1}, {"nodes", json::array({{{"id", id(1)}, {"parent", nullptr}, {"name", "H"}, {"components", json::object()}}})}};
    for (int i = 0; i < 101; ++i) huge["nodes"].push_back({{"id", id(i + 2)}, {"parent", id(1)}, {"name", "i"}, {"prefab", "wide.prefab.json"}});
    lib.put("huge.prefab.json", huge.dump());
    auto r = lib.resolve("huge.prefab.json");
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("more than 100000 nodes"), std::string::npos) << r.error().message;
}

namespace {
std::string hex_id(int i) {
    char buf[9];
    std::snprintf(buf, sizeof buf, "%08x", i);
    return std::string(buf);
}
json prefab_root(const char* name) {
    return {{"format", 1}, {"nodes", json::array({{{"id", hex_id(1)}, {"parent", nullptr}, {"name", name}, {"components", json::object()}}})}};
}
} // namespace

// Review of #692: a level of F instances whose patches remove everything stays tiny but used to cost F^depth resolves.
TEST(PrefabResolve, AShrinkingFanOutBombResolvesOncePerPrefab) {
    Library lib;
    lib.put("l0.prefab.json", prefab_root("leaf").dump());
    for (int level = 1; level <= 7; ++level) {
        json doc = prefab_root("level");
        json everything = json::array(); // each instance drops all of its prefab's children
        for (int i = 0; i < 100; ++i) everything.push_back(hex_id(i + 2));
        for (int i = 0; i < 100; ++i) {
            doc["nodes"].push_back({{"id", hex_id(i + 2)}, {"parent", hex_id(1)}, {"name", "i"},
                                    {"prefab", "l" + std::to_string(level - 1) + ".prefab.json"},
                                    {"removed", level == 1 ? json::array() : everything}});
        }
        lib.put("l" + std::to_string(level) + ".prefab.json", doc.dump());
    }
    const auto start = std::chrono::steady_clock::now();
    auto       r = lib.resolve("l7.prefab.json");
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    // Memoised: every prefab resolves once, each instance copies a small result. Never 100^7 loads.
    EXPECT_LT(ms, 5000);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->nodes.size(), 101U);
}

TEST(PrefabResolve, TheWorkBudgetStopsCopiesThatPatchesThrowAway) {
    Library lib;
    // 1 500 nodes under one child "c" (removable with a single path).
    json big = prefab_root("big");
    big["nodes"].push_back({{"id", hex_id(2)}, {"parent", hex_id(1)}, {"name", "c"}, {"components", json::object()}});
    for (int i = 0; i < 1500; ++i) big["nodes"].push_back({{"id", hex_id(i + 3)}, {"parent", hex_id(2)}, {"name", "g"}, {"components", json::object()}});
    lib.put("big.prefab.json", big.dump());
    json fan = prefab_root("fan");
    for (int i = 0; i < 1000; ++i) {
        fan["nodes"].push_back({{"id", hex_id(i + 2)}, {"parent", hex_id(1)}, {"name", "i"}, {"prefab", "big.prefab.json"}, {"removed", json::array({hex_id(2)})}});
    }
    lib.put("fan.prefab.json", fan.dump());
    auto r = lib.resolve("fan.prefab.json");
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("units of work"), std::string::npos) << r.error().message;
    EXPECT_NE(r.error().message.find("fan.prefab.json"), std::string::npos) << r.error().message;
}

// Review of #692 (4): component bodies are checked on every patched node, not only added ones.
TEST(PrefabResolve, ABadComponentValueInAPatchIsAnErrorNamingTheNode) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("bad_set.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
        "overrides": {"": {"set": {"point_light": {"radius": "wide"}}}}})");
    auto set = lib.resolve("bad_set.prefab.json");
    ASSERT_FALSE(set.has_value());
    EXPECT_NE(set.error().message.find("point_light"), std::string::npos) << set.error().message;
    lib.put("bad_add.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
        "overrides": {"": {"add": {"point_light": {"radius": [1]}}}}})");
    EXPECT_FALSE(lib.resolve("bad_add.prefab.json").has_value());
    lib.put("bad_added.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
        "added": [{"id": "0badc0de", "parent": "", "name": "X", "components": {"point_light": {"radius": "x"}}}]})");
    EXPECT_FALSE(lib.resolve("bad_added.prefab.json").has_value());
    lib.put("good.prefab.json", R"({"format": 1, "base": "unit.prefab.json",
        "overrides": {"": {"set": {"point_light": {"radius": 9}}}}})");
    EXPECT_TRUE(lib.resolve("good.prefab.json").has_value());
}

TEST(PrefabResolve, ABadInstanceTransformIsAnError) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    const auto host = [](const char* transform) {
        return std::string(R"({"format": 1, "nodes": [
          {"id": "a1b2c3d4", "parent": null, "name": "Host", "components": {}},
          {"id": "5e5e5e5e", "parent": "a1b2c3d4", "name": "U", "prefab": "unit.prefab.json", "transform": )") + transform + "}]}";
    };
    lib.put("bad.prefab.json", host(R"({"position": "up"})"));
    auto bad = lib.resolve("bad.prefab.json");
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("instance transform"), std::string::npos) << bad.error().message;
    lib.put("ok.prefab.json", host(R"({"position": [1, 2, 3]})"));
    EXPECT_TRUE(lib.resolve("ok.prefab.json").has_value());
}

TEST(PrefabResolve, TheChainHashChangesWhenAnyFileOfTheChainDoes) {
    Library lib;
    lib.put("unit.prefab.json", k_unit);
    lib.put("vet.prefab.json", R"({"format": 1, "base": "unit.prefab.json"})");
    const std::uint64_t first = lib.resolve("vet.prefab.json")->hash;
    EXPECT_EQ(lib.resolve("vet.prefab.json")->hash, first) << "deterministic";
    lib.put("unit.prefab.json", k_unit); // rewritten: the loader reports another content hash
    const std::uint64_t second = lib.resolve("vet.prefab.json")->hash;
    EXPECT_NE(second, first);
    EXPECT_NE(lib.resolve("unit.prefab.json")->hash, second) << "another chain, another hash";
}

} // namespace
