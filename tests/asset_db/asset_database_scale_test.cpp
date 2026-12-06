// Scan speed (docs/design/asset-db.md §11): an RTS project holds thousands of
// data assets (units, buildings, tech trees) and mods ship as folders; the
// target is a warm scan of 50 000 assets in under a second.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace fs = std::filesystem;
using namespace engine::asset_db;
using Clock = std::chrono::steady_clock;

constexpr std::size_t k_assets = 50'000;
constexpr std::size_t k_per_folder = 250;

TEST(AssetDatabaseScale, ScansFiftyThousandAssetsWithinTheTimeBudget) {
    quat::test::TempProject p("quat_adb_scale");
    std::error_code         ec;
    // Asset files are hard links of one file (cheap to create; their content is
    // never read), the metas are real and unique.
    p.write("assets/template.json", "{}");
    for (std::size_t i = 0; i < k_assets; ++i) {
        const fs::path dir = p.path() / "assets" / "data" / ("mod" + std::to_string(i / k_per_folder));
        if (i % k_per_folder == 0) fs::create_directories(dir);
        const std::string name = "unit_" + std::to_string(i) + ".json";
        fs::create_hard_link(p.path() / "assets" / "template.json", dir / name, ec);
        if (ec) std::ofstream(dir / name, std::ios::binary) << "{}";
        std::ofstream(dir / (name + ".meta"), std::ios::binary)
            << quat::test::meta_text(Guid{0xABCDEF, i + 1}, "data");
    }

    // The cache trusts a meta only once it is older than the racy window; the
    // generated metas are seconds old, so the window is lowered for this test.
    ScanOptions options;
    options.cache_racy_window = std::chrono::milliseconds(0);
    AssetDatabase cold(p.path());
    const auto    t0 = Clock::now();
    auto          first = cold.scan(options);
    const double  cold_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    ASSERT_OK(first);
    ASSERT_EQ(cold.snapshot()->size(), k_assets);
    EXPECT_EQ(first->metas_read, k_assets);
    EXPECT_LT(cold_ms, 30'000.0) << "cold scan of " << k_assets << " assets";

    AssetDatabase warm(p.path());
    const auto    t1 = Clock::now();
    auto          second = warm.scan(options);
    const double  warm_ms = std::chrono::duration<double, std::milli>(Clock::now() - t1).count();
    ASSERT_OK(second);
    EXPECT_EQ(second->metas_read, 0U) << "a warm start re-reads only changed metas";
    EXPECT_EQ(second->metas_cached, k_assets);
    EXPECT_EQ(warm.snapshot()->content_hash(), cold.snapshot()->content_hash());
    // The structural assertions above are the gate; wall-clock is only a sanity bound.
    // The benchmark target is a warm scan under 1 s on a developer machine (measured
    // here at about 0.5 s): trend the printed number, do not gate on it.
    EXPECT_LT(warm_ms, 10'000.0) << "warm scan of " << k_assets << " assets";
    std::printf("[ asset_db ] %zu assets: cold %.0f ms, warm %.0f ms\n", k_assets, cold_ms, warm_ms);

    // Lookups on the snapshot.
    const auto index = warm.snapshot();
    EXPECT_NE(index->find_path("assets/data/mod7/unit_1750.json"), nullptr);
    EXPECT_NE(index->find_guid(Guid{0xABCDEF, 1751}), nullptr);
}

} // namespace
