# ---------------------------------------------------------------------------
# engine_weather — the scene's weather (R13.1): the WeatherState singleton
# component, its field table and accumulation, and the CPU reference of the
# global wind field the renderer evaluates on the GPU; precipitation, its
# occlusion-map geometry, transitions and lightning (R13.2). Graphics-free.
# ---------------------------------------------------------------------------
add_library(engine_weather STATIC
    climate.cpp
    climate_sequence.cpp
    lightning.cpp
    precipitation.cpp
    rain_occlusion.cpp
    snow_cover.cpp
    weather_state.cpp
    weather_transition.cpp
    wind_field.cpp)
target_link_libraries(engine_weather PUBLIC engine_flags glm::glm EnTT::EnTT)
target_include_directories(engine_weather PUBLIC ${ENGINE_PUBLIC_INCLUDE})
