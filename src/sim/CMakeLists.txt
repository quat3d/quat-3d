# ---------------------------------------------------------------------------
# engine_sim — the deterministic fixed-tick simulation core (ROADMAP G21.0,
# docs/design/rts.md): Fix32 / Angle16 fixed-point math, the sim RNG, and
# (as G21.0 lands) SimId storage, commands, the tick scheduler, state
# serialisation, hashing, record and replay.
#
# Bit-identical on every compiler and OS: simulation code holds no float or
# double (convert.cpp is the one bridge, for load time and presentation) and
# calls no libm. tests/sim/sim_rules_test.cpp enforces it on the sources.
# No graphics, no ECS: presentation and the remote / Lua surfaces build on it.
# ---------------------------------------------------------------------------
add_library(engine_sim STATIC
    fixed.cpp
    angle.cpp
    convert.cpp
    bytes.cpp
    command.cpp
    units.cpp
    world.cpp
    world_engine.cpp
    world_state.cpp
    tick_scheduler.cpp
    replay.cpp
    rts_map.cpp
    rts_map_bake.cpp)
target_link_libraries(engine_sim PUBLIC engine_flags engine_core)
target_include_directories(engine_sim PUBLIC ${ENGINE_PUBLIC_INCLUDE})
