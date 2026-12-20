// The prefab document (ROADMAP E3.1, docs/design/prefabs.md §4): parse, write, validate.

#include <string>

#include <gtest/gtest.h>

#include "engine/prefab/prefab_doc.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine::prefab;
using nlohmann::json;

[[nodiscard]] std::expected<PrefabDoc, engine::core::Error> parse(const std::string& text) {
    return parse_prefab(std::as_bytes(std::span<const char>(text.data(), text.size())), "u.prefab.json");
}
[[nodiscard]] std::string message(const std::string& text) {
    auto r = parse(text);
    EXPECT_FALSE(r.has_value()) << text;
    return r ? std::string() : r.error().message;
}

const char* const k_guid = "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1";

const std::string k_good = R"({
  "format": 1,
  "nodes": [
    { "id": "a1b2c3d4", "parent": null, "name": "Rifleman",
      "components": { "transform": { "position": [0, 0, 0] }, "point_light": { "radius": 4.0 } } },
    { "id": "7e10aa02", "parent": "a1b2c3d4", "name": "Ring", "components": { "point_light": {} } },
    { "id": "d4b0be09", "parent": "a1b2c3d4", "name": "Weapon",
      "prefab": { "guid": "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1", "path": "assets/rifle.prefab.json" },
      "transform": { "position": [0.2, 1.1, 0.3] },
      "overrides": { "": { "name": "Rifle", "set": { "point_light": { "radius": 2 } } } },
      "added": [ { "id": "11ee00b1", "parent": "", "name": "Scope", "components": { "point_light": {} } } ],
      "removed": [ "22aa33bb" ] }
  ]
})";

TEST(PrefabDoc, ParsesTheDocumentOfTheDesign) {
    auto doc = parse(k_good);
    ASSERT_TRUE(doc.has_value()) << doc.error().message;
    EXPECT_FALSE(doc->is_variant());
    ASSERT_EQ(doc->nodes.size(), 3U);
    EXPECT_EQ(doc->nodes[0].id, "a1b2c3d4");
    EXPECT_FALSE(doc->nodes[0].parent.has_value());
    EXPECT_FALSE(doc->nodes[0].is_instance());
    EXPECT_EQ(doc->nodes[0].components["point_light"]["radius"], 4.0);
    EXPECT_EQ(doc->nodes[1].parent, "a1b2c3d4");
    const PrefabNode& weapon = doc->nodes[2];
    ASSERT_TRUE(weapon.is_instance());
    EXPECT_EQ(weapon.prefab->guid, k_guid);
    EXPECT_EQ(weapon.prefab->path, "assets/rifle.prefab.json");
    EXPECT_EQ(weapon.patch.overrides.at("").name, "Rifle");
    EXPECT_EQ(weapon.patch.overrides.at("").set["point_light"]["radius"], 2);
    ASSERT_EQ(weapon.patch.added.size(), 1U);
    EXPECT_EQ(weapon.patch.added[0].id, "11ee00b1");
    EXPECT_EQ(weapon.patch.removed, (std::vector<std::string>{"22aa33bb"}));
    ASSERT_TRUE(weapon.transform.has_value());
}

TEST(PrefabDoc, AVariantHasABaseAndAPatchAndNoNodes) {
    auto doc = parse(R"({"format": 1, "base": {"guid": "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1", "path": "assets/u.prefab.json"},
        "overrides": {"": {"name": "Vet"}, "7e10aa02": {"set": {"point_light": {"radius": 3}}, "remove": ["point_light"], "parent": ""}},
        "added": [{"id": "11ee00b1", "parent": "", "name": "Chevron", "components": {"point_light": {}}}],
        "removed": ["7e10aa03"]})");
    ASSERT_TRUE(doc.has_value()) << doc.error().message;
    EXPECT_TRUE(doc->is_variant());
    EXPECT_TRUE(doc->nodes.empty());
    EXPECT_EQ(doc->base->guid, k_guid);
    EXPECT_EQ(doc->patch.overrides.size(), 2U);
    EXPECT_EQ(doc->patch.overrides.at("7e10aa02").parent, "");
    EXPECT_EQ(doc->patch.removed.size(), 1U);
    // A reference may be a bare path or "guid:<hex>".
    auto bare = parse(R"({"format": 1, "base": "assets/u.prefab.json"})");
    ASSERT_TRUE(bare.has_value()) << bare.error().message;
    EXPECT_EQ(bare->base->path, "assets/u.prefab.json");
    auto by_guid = parse(R"({"format": 1, "base": "guid:5F0C3E9A4B7D4C2E8A1D6B93F27E40C1"})");
    ASSERT_TRUE(by_guid.has_value()) << by_guid.error().message;
    EXPECT_EQ(by_guid->base->guid, k_guid) << "lenient hex, stored lowercase";
}

TEST(PrefabDoc, WriteThenParseGivesTheSameDocumentAndKeepsTheAuthorsOrder) {
    auto doc = parse(k_good);
    ASSERT_TRUE(doc.has_value());
    const std::string text = write_prefab(*doc);
    EXPECT_EQ(text.back(), '\n');
    auto again = parse(text);
    ASSERT_TRUE(again.has_value()) << again.error().message;
    EXPECT_EQ(prefab_to_json(*again), prefab_to_json(*doc));
    EXPECT_EQ(write_prefab(*again), text) << "deterministic";
    // Fixed key order within a node, nodes in the author's order.
    EXPECT_LT(text.find("\"id\""), text.find("\"parent\""));
    EXPECT_LT(text.find("\"parent\""), text.find("\"name\""));
    EXPECT_LT(text.find("\"name\""), text.find("\"components\""));
    EXPECT_LT(text.find("a1b2c3d4"), text.find("7e10aa02"));
    EXPECT_LT(text.find("7e10aa02"), text.find("d4b0be09"));
    // A variant too.
    auto variant = parse(R"({"format": 1, "base": "assets/u.prefab.json", "overrides": {"": {"name": "V"}}, "removed": ["7e10aa02"]})");
    ASSERT_TRUE(variant.has_value());
    auto variant_again = parse(write_prefab(*variant));
    ASSERT_TRUE(variant_again.has_value()) << variant_again.error().message;
    EXPECT_EQ(prefab_to_json(*variant_again), prefab_to_json(*variant));
}

TEST(PrefabDoc, RefusesWhatIsNotAPrefabFile) {
    EXPECT_NE(message("").find("not valid JSON"), std::string::npos);
    EXPECT_NE(message("{\"format\": 1, \"nodes\": [").find("not valid JSON"), std::string::npos) << "truncated";
    EXPECT_NE(message("[]").find("expected an object"), std::string::npos);
    EXPECT_NE(message(R"({"nodes": []})").find("format"), std::string::npos);
    EXPECT_NE(message(R"({"format": 2, "nodes": []})").find("newer"), std::string::npos);
    EXPECT_NE(message(R"({"format": 0, "nodes": []})").find("unsupported format"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1})").find("nodes"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "nodes": [], "base": "a"})").find("not both"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "nodes": [], "extra": 1})").find("extra"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "nodes": [], "extra": 1})").find("known:"), std::string::npos) << "names the known keys";
    EXPECT_NE(message(R"({"format": 1, "nodes": [], "removed": []})").find("variant"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "nodes": {}})").find("array"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "nodes": []})").find("root"), std::string::npos) << "a prefab needs its root";
}

TEST(PrefabDoc, ChecksNodeIdsAndTheTree) {
    const auto doc = [](const std::string& nodes) { return R"({"format": 1, "nodes": [)" + nodes + "]}"; };
    const auto node = [](const std::string& id, const std::string& parent, const std::string& name = "n") {
        return R"({"id": ")" + id + R"(", "parent": )" + parent + R"(, "name": ")" + name + R"(", "components": {}})";
    };
    EXPECT_NE(message(doc(node("A1B2C3D4", "null"))).find("8 lowercase hex"), std::string::npos);
    EXPECT_NE(message(doc(node("a1b2c3", "null"))).find("8 lowercase hex"), std::string::npos);
    EXPECT_NE(message(doc(node("a1b2c3d4", "null") + "," + node("a1b2c3d4", "\"a1b2c3d4\"", "twin"))).find("also the id"), std::string::npos);
    const std::string dup = message(doc(node("a1b2c3d4", "null", "first") + "," + node("a1b2c3d4", "\"a1b2c3d4\"", "second")));
    EXPECT_NE(dup.find("first"), std::string::npos) << "names both nodes: " << dup;
    EXPECT_NE(dup.find("second"), std::string::npos) << dup;
    EXPECT_NE(message(doc(node("a1b2c3d4", "null") + "," + node("b1b2c3d4", "null"))).find("exactly one"), std::string::npos) << "two roots";
    EXPECT_NE(message(doc(node("a1b2c3d4", "\"b1b2c3d4\"") + "," + node("b1b2c3d4", "\"a1b2c3d4\""))).find("exactly one"), std::string::npos) << "no root";
    EXPECT_NE(message(doc(node("a1b2c3d4", "null") + "," + node("b1b2c3d4", "\"ffffffff\""))).find("not a node of this file"), std::string::npos);
    // A parent cycle next to a valid root never reaches the root.
    const std::string cycle = message(doc(node("a1b2c3d4", "null") + "," + node("b1b2c3d4", "\"c1b2c3d4\"") + "," + node("c1b2c3d4", "\"b1b2c3d4\"")));
    EXPECT_NE(cycle.find("cycle"), std::string::npos) << cycle;
    EXPECT_NE(message(doc(node("a1b2c3d4", "7"))).find("node id"), std::string::npos);
    EXPECT_NE(message(doc(R"({"id": "a1b2c3d4", "name": "n", "components": {}})")).find("parent"), std::string::npos);
}

TEST(PrefabDoc, EnforcesTheDepthAndNodeCaps) {
    std::string nodes;
    char        id[9];
    for (std::size_t i = 0; i <= k_max_node_depth + 1; ++i) {
        std::snprintf(id, sizeof id, "%08zx", i + 1);
        char parent[16];
        if (i == 0) std::snprintf(parent, sizeof parent, "null");
        else std::snprintf(parent, sizeof parent, "\"%08zx\"", i);
        nodes += (i == 0 ? "" : ",") + std::string(R"({"id": ")") + id + R"(", "parent": )" + parent + R"(, "name": "n", "components": {}})";
    }
    const std::string deep = message(R"({"format": 1, "nodes": [)" + nodes + "]}");
    EXPECT_NE(deep.find("deeper than"), std::string::npos) << deep;
    // A chain within the cap is fine.
    std::string ok_nodes;
    for (std::size_t i = 0; i < k_max_node_depth; ++i) {
        std::snprintf(id, sizeof id, "%08zx", i + 1);
        char parent[16];
        if (i == 0) std::snprintf(parent, sizeof parent, "null");
        else std::snprintf(parent, sizeof parent, "\"%08zx\"", i);
        ok_nodes += (i == 0 ? "" : ",") + std::string(R"({"id": ")") + id + R"(", "parent": )" + parent + R"(, "name": "n", "components": {}})";
    }
    EXPECT_OK(parse(R"({"format": 1, "nodes": [)" + ok_nodes + "]}"));
    // More nodes than the cap (cheap nodes; the count is checked before anything else walks them).
    std::string many = R"({"format": 1, "nodes": [)";
    for (std::size_t i = 0; i <= k_max_nodes; ++i) many += (i == 0 ? "" : ",") + std::string("{}");
    many += "]}";
    EXPECT_NE(message(many).find("more than"), std::string::npos);
}

TEST(PrefabDoc, ALimitedFileSizeAndNesting) {
    std::string big = R"({"format": 1, "nodes": [], "pad": ")";
    big += std::string(k_max_file_bytes, 'a') + "\"}";
    EXPECT_NE(message(big).find("larger than"), std::string::npos);
    std::string deep = R"({"format": 1, "nodes": [)";
    deep += std::string(1000, '[') + std::string(1000, ']') + "]}";
    EXPECT_NE(message(deep).find("nested deeper"), std::string::npos) << "before anything recurses";
}

TEST(PrefabDoc, ANodeIsAComponentNodeOrAnInstanceNode) {
    const auto doc = [](const std::string& body) {
        return R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "n", )" + body + "}]}";
    };
    EXPECT_NE(message(doc(R"("components": {}, "prefab": "assets/x.prefab.json")")).find("never both"), std::string::npos);
    EXPECT_NE(message(doc(R"("name2": 1)")).find("components"), std::string::npos);
    EXPECT_NE(message(doc(R"("components": {}, "overrides": {})")).find("belong to instance nodes"), std::string::npos);
    EXPECT_NE(message(doc(R"("prefab": {"guid": "xyz"})")).find("guid"), std::string::npos);
    EXPECT_NE(message(doc(R"("prefab": {})")).find("needs a guid or a path"), std::string::npos);
    EXPECT_NE(message(doc(R"("prefab": 7)")).find("expected {guid, path}"), std::string::npos);
    EXPECT_NE(message(doc(R"("prefab": "assets/x.prefab.json", "transform": 3)")).find("transform"), std::string::npos);
    EXPECT_OK(parse(doc(R"("prefab": "assets/x.prefab.json")")));
}

TEST(PrefabDoc, UnknownComponentsAreErrorsNamingTheNodeAndTheComponent) {
    const std::string unknown = message(R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "n", "components": {"warp_drive": {}}}]})");
    EXPECT_NE(unknown.find("warp_drive"), std::string::npos) << unknown;
    EXPECT_NE(unknown.find("nodes[0]"), std::string::npos) << unknown;
    EXPECT_NE(message(R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "n", "components": {"point_light": 3}}]})").find("expected an object"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "base": "a", "overrides": {"": {"set": {"warp_drive": {}}}}})").find("warp_drive"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "base": "a", "overrides": {"": {"remove": ["warp_drive"]}}})").find("warp_drive"), std::string::npos);
    EXPECT_NE(message(R"({"format": 1, "base": "a", "added": [{"id": "11ee00b1", "parent": "", "name": "x", "components": {"warp_drive": {}}}]})").find("warp_drive"), std::string::npos);
}

TEST(PrefabDoc, PatchesAreCheckedForShape) {
    const auto variant = [](const std::string& sections) { return R"({"format": 1, "base": "assets/u.prefab.json", )" + sections + "}"; };
    EXPECT_NE(message(variant(R"("overrides": {"nope": {}})")).find("not a node path"), std::string::npos);
    EXPECT_NE(message(variant(R"("overrides": {"a1b2c3d4/": {}})")).find("not a node path"), std::string::npos);
    EXPECT_OK(parse(variant(R"("overrides": {"": {}, "a1b2c3d4": {}, "a1b2c3d4/7e10aa02": {}})")));
    EXPECT_NE(message(variant(R"("overrides": [])")).find("overrides"), std::string::npos);
    EXPECT_NE(message(variant(R"("overrides": {"": {"colour": 1}})")).find("known:"), std::string::npos);
    EXPECT_NE(message(variant(R"("overrides": {"": {"parent": "zz"}})")).find("parent"), std::string::npos);
    EXPECT_NE(message(variant(R"("overrides": {"": {"set": 3}})")).find("object of components"), std::string::npos);
    EXPECT_NE(message(variant(R"("overrides": {"": {"remove": "point_light"}})")).find("remove"), std::string::npos);
    EXPECT_NE(message(variant(R"("added": [{"id": "11ee00b1", "parent": ""}, {"id": "11ee00b1", "parent": ""}])")).find("two added nodes"), std::string::npos);
    EXPECT_NE(message(variant(R"("added": [{"id": "XX", "parent": ""}])")).find("8 lowercase hex"), std::string::npos);
    EXPECT_NE(message(variant(R"("added": [{"parent": ""}])")).find("id"), std::string::npos);
    EXPECT_NE(message(variant(R"("added": [{"id": "11ee00b1"}])")).find("parent"), std::string::npos);
    EXPECT_NE(message(variant(R"("removed": [""])")).find("root cannot be removed"), std::string::npos);
    EXPECT_NE(message(variant(R"("removed": [3])")).find("removed"), std::string::npos);
    EXPECT_NE(message(variant(R"("removed": "x")")).find("array"), std::string::npos);
}

TEST(PrefabDoc, NodeIdsAndPaths) {
    EXPECT_TRUE(is_node_id("a1b2c3d4"));
    EXPECT_FALSE(is_node_id("A1B2C3D4"));
    EXPECT_FALSE(is_node_id("a1b2c3d"));
    EXPECT_FALSE(is_node_id("a1b2c3d4e"));
    EXPECT_FALSE(is_node_id("g1b2c3d4"));
    EXPECT_TRUE(is_node_path(""));
    EXPECT_TRUE(is_node_path("a1b2c3d4"));
    EXPECT_TRUE(is_node_path("a1b2c3d4/7e10aa02/11ee00b1"));
    EXPECT_FALSE(is_node_path("/a1b2c3d4"));
    EXPECT_FALSE(is_node_path("a1b2c3d4//7e10aa02"));
    EXPECT_FALSE(is_node_path("a1b2c3d4/"));
    EXPECT_FALSE(is_node_path("../a1b2c3d4"));
    // Minting: 8 hex digits, never one that is taken.
    std::uint32_t next = 0xdeadbeef;
    EXPECT_EQ(mint_node_id([&] { return next; }, nullptr), "deadbeef");
    int calls = 0;
    const std::string id = mint_node_id([&] { return static_cast<std::uint32_t>(calls++); }, [](std::string_view s) { return s == "00000000" || s == "00000001"; });
    EXPECT_EQ(id, "00000002");
    EXPECT_TRUE(is_node_id(mint_node_id({}, nullptr)));
}

TEST(PrefabDoc, MergeOverrideValueMergesObjectsAndReplacesArraysAndScalars) {
    json base = {{"radius", 4}, {"color", {1, 0, 0}}, {"nested", {{"a", 1}, {"b", 2}}}, {"keep", true}};
    merge_override_value(base, json{{"radius", 6}, {"color", {0, 1, 0}}, {"nested", {{"b", 3}, {"c", 4}}}});
    EXPECT_EQ(base["radius"], 6);
    EXPECT_EQ(base["color"], (json{0, 1, 0})) << "an array replaces whole";
    EXPECT_EQ(base["nested"], (json{{"a", 1}, {"b", 3}, {"c", 4}})) << "objects merge";
    EXPECT_EQ(base["keep"], true);
    json list = {{"items", {1, 2, 3}}};
    merge_override_value(list, json{{"items", {9}}});
    EXPECT_EQ(list["items"], (json{9})) << "not item by item";
    json with_null = {{"x", 1}};
    merge_override_value(with_null, json{{"x", nullptr}});
    EXPECT_TRUE(with_null["x"].is_null()) << "null is a value, not a delete";
    json scalar = 3;
    merge_override_value(scalar, json{{"a", 1}});
    EXPECT_EQ(scalar, (json{{"a", 1}}));
}

TEST(PrefabDoc, ComponentBodiesAreCheckedThroughTheSceneCodecs) {
    auto good = parse(k_good);
    ASSERT_TRUE(good.has_value());
    EXPECT_OK(check_components(*good, "u.prefab.json"));
    auto bad = parse(R"({"format": 1, "nodes": [{"id": "a1b2c3d4", "parent": null, "name": "Lamp", "components": {"point_light": {"radius": "huge"}}}]})");
    ASSERT_TRUE(bad.has_value()) << "parse does not decode bodies";
    auto checked = check_components(*bad, "u.prefab.json");
    ASSERT_FALSE(checked.has_value());
    EXPECT_NE(checked.error().message.find("a1b2c3d4"), std::string::npos) << checked.error().message;
    EXPECT_NE(checked.error().message.find("point_light"), std::string::npos) << checked.error().message;
    auto added = parse(R"({"format": 1, "base": "a", "added": [{"id": "11ee00b1", "parent": "", "name": "x", "components": {"point_light": {"radius": "huge"}}}]})");
    ASSERT_TRUE(added.has_value());
    EXPECT_FALSE(check_components(*added).has_value());
}

} // namespace
