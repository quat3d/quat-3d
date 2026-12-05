// render.gi.status (#442): the diffuse GI's probe spacing as the remote
// endpoint reports it, from the app's WorldServices::gi_status.

#include <gtest/gtest.h>

#include "engine/remote/world_commands.hpp"
#include "remote/world_fixture.hpp"

namespace {

using engine::remote::GiStatus;
using engine::remote::Json;
using engine::remote::rpc_code::invalid_params;
using engine::remote::rpc_code::unavailable;

class WorldGiStatus : public quat::test::WorldCommands {
protected:
    GiStatus status;
    void SetUp() override {
        services.gi_status = [this] { return status; };
        register_commands();
    }
};

TEST_F(WorldGiStatus, AutoReportsThePickAndTheHeightBehindIt) {
    status.enabled = true;
    status.automatic = true;
    status.measured = true;
    status.free_height_m = 4.0F;
    status.spacing_m = 0.75F;
    status.probes_xz = 24;
    status.probes_y = 8;
    status.cascades = 3;
    status.limited = true;
    status.wanted_spacing_m = 0.5F;
    status.probes_per_cascade = 6336;
    status.rays_per_frame = 608256;
    const Json s = ok("render.gi.status");
    EXPECT_EQ(s["spacing_limited"], true);
    EXPECT_FLOAT_EQ(s["wanted_spacing_m"].get<float>(), 0.5F);
    EXPECT_EQ(s["probes_per_cascade"], 6336);
    EXPECT_EQ(s["rays_per_frame"], 608256);
    EXPECT_EQ(s["enabled"], true);
    EXPECT_EQ(s["probe_spacing"], "auto");
    EXPECT_FLOAT_EQ(s["spacing_m"].get<float>(), 0.75F);
    EXPECT_FLOAT_EQ(s["free_height_m"].get<float>(), 4.0F);
    EXPECT_EQ(s["frozen"], false);
    EXPECT_EQ(s["probes_xz"], 24);
    EXPECT_EQ(s["cascades"], 3);
}

TEST_F(WorldGiStatus, AutoWithNothingMeasuredHasNoHeight) {
    status.automatic = true;
    status.measured = false;
    status.free_height_m = 3.0F; // stale: not reported
    status.frozen = true;
    const Json s = ok("render.gi.status");
    EXPECT_TRUE(s["free_height_m"].is_null());
    EXPECT_EQ(s["frozen"], true);
}

TEST_F(WorldGiStatus, AManualSpacingIsReportedAsSuch) {
    status.enabled = true;
    status.automatic = false;
    status.spacing_m = 1.0F;
    const Json s = ok("render.gi.status");
    EXPECT_EQ(s["probe_spacing"], "manual");
    EXPECT_FLOAT_EQ(s["spacing_m"].get<float>(), 1.0F);
    EXPECT_TRUE(s["free_height_m"].is_null());
}

TEST_F(WorldGiStatus, RefusesParametersAndNeedsTheService) {
    (void)err("render.gi.status", Json{{"x", 1}}, invalid_params);
    services.gi_status = nullptr;
    register_commands();
    (void)err("render.gi.status", Json::object(), unavailable);
}

} // namespace
