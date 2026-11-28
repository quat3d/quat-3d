// Inspector sections (ROADMAP S9): one file per component under
// src/editor/inspectors/, registered from a table the build generates from
// that directory, drawn in a fixed order.

#ifdef ENGINE_EDITOR

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "editor/inspectors/inspect.hpp"
#include "editor/panels/inspector_parts.hpp"
#include "editor/ui/icons.hpp"
#include "engine/scene/component_json.hpp"

namespace {

namespace ed = engine::editor;

TEST(InspectorSections, GeneratedFromTheInspectorsDirectory) {
    std::set<std::string> files;
    for (const auto& entry : std::filesystem::directory_iterator(
             std::filesystem::path(QUAT_PROJECT_ROOT) / "src" / "editor" / "inspectors")) {
        if (entry.path().extension() == ".cpp") files.insert(entry.path().stem().string());
    }
    std::set<std::string> generated;
    for (const std::string_view n : ed::engine_inspector_sources()) generated.emplace(n);
    EXPECT_EQ(files, generated);

    std::set<std::string> registered;
    for (const ed::InspectorEntry& e : ed::inspector_registry().entries()) {
        EXPECT_TRUE(e.draw || e.icon != nullptr) << e.name << " neither draws nor declares an icon";
        registered.emplace(e.name);
    }
    EXPECT_EQ(registered, files) << "each inspectors/<name>.cpp registers section <name>";
}

// The section order is pinned by what it is for, not as one list: a section
// comes after the ones it lists in `after` (the registry records any
// contradiction), transform comes first, game-module sections come last, and
// order values are distinct. A new section edits only its own file.
TEST(InspectorSections, OrderMeetsEveryConstraint) {
    const ed::InspectorRegistry& registry = ed::inspector_registry();
    for (const std::string& v : registry.violations()) ADD_FAILURE() << v;
    std::set<std::int32_t> orders;
    std::set<std::string_view> names;
    for (const ed::InspectorEntry& e : registry.entries()) names.insert(e.name);
    for (const ed::InspectorEntry& e : registry.entries()) {
        EXPECT_TRUE(orders.insert(e.order).second) << e.name << ": order " << e.order << " is taken";
        for (const std::string_view dep : e.after) {
            EXPECT_TRUE(names.contains(dep)) << e.name << " lists unknown section '" << dep << "'";
        }
    }
    ASSERT_FALSE(registry.entries().empty());
    EXPECT_EQ(registry.entries().front().name, "transform");
    // Game-module components (G17.1) draw after every engine section.
    EXPECT_EQ(registry.entries().back().name, "field_table");
}

// Every codec component the Add Component list offers has its own icon,
// declared next to its section rather than in a central table.
TEST(InspectorSections, EveryAddableComponentHasAnIcon) {
    for (const engine::scene::ComponentInfo& c : engine::scene::component_infos()) {
        if (!c.addable) continue;
        EXPECT_NE(ed::inspector_registry().icon_for(c.name), nullptr) << c.name;
    }
}

// The Add Component icon comes from the section's own file; an unknown
// component gets the generic one.
TEST(InspectorSections, AddComponentIconComesFromTheSection) {
    EXPECT_STREQ(ed::panels::component_icon("world_clock"), ed::icon::clock_3);
    EXPECT_STREQ(ed::panels::component_icon("character"), ed::icon::person_standing);
    EXPECT_STREQ(ed::panels::component_icon("no_such_component"), ed::icon::box);
}

// A wrong order is recorded, whichever of the two sections registers first.
TEST(InspectorSections, RecordsAnOrderThatContradictsAfter) {
    {
        ed::InspectorRegistry registry;
        registry.add({.name = "base", .order = 200});
        registry.add({.name = "user", .order = 100, .after = {"base"}});
        ASSERT_EQ(registry.violations().size(), 1U);
        EXPECT_NE(registry.violations()[0].find("'base'"), std::string::npos) << registry.violations()[0];
    }
    {
        ed::InspectorRegistry registry;
        registry.add({.name = "user", .order = 100, .after = {"base"}});
        registry.add({.name = "base", .order = 200});
        ASSERT_EQ(registry.violations().size(), 1U);
        EXPECT_NE(registry.violations()[0].find("'user'"), std::string::npos) << registry.violations()[0];
    }
    {
        ed::InspectorRegistry registry;
        registry.add({.name = "base", .order = 100});
        registry.add({.name = "user", .order = 200, .after = {"base"}});
        registry.add({.name = "base", .order = 300});
        EXPECT_EQ(registry.violations().size(), 2U) << "added twice, and after its user";
    }
}

TEST(InspectorSections, ANewSectionSortsByOrder) {
    ed::InspectorRegistry registry;
    registry.add({.name = "late", .order = 300, .draw = {}});
    registry.add({.name = "early", .order = 100, .draw = {}});
    registry.add({.name = "tie", .order = 300, .draw = {}});
    std::vector<std::string_view> order;
    for (const ed::InspectorEntry& e : registry.entries()) order.push_back(e.name);
    EXPECT_EQ(order, (std::vector<std::string_view>{"early", "late", "tie"}));
}

} // namespace

#endif // ENGINE_EDITOR
