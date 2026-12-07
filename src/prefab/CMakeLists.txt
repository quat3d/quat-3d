# ---------------------------------------------------------------------------
# engine_prefab — prefab documents (ROADMAP E3.1, docs/design/prefabs.md): the
# `*.prefab.json` format, nested prefabs and variants resolved to flat node lists, the
# library that caches them, and the JSON surface behind prefab.read /
# prefab.create_variant. No graphics; sits above engine_scene (it validates component
# bodies through the scene codecs) and engine_asset_db.
# ---------------------------------------------------------------------------
add_library(engine_prefab STATIC
    prefab_doc.cpp
    resolve.cpp
    library.cpp
    prefab_api.cpp)
target_link_libraries(engine_prefab PUBLIC engine_flags engine_core engine_asset_db engine_scene nlohmann_json::nlohmann_json)
target_include_directories(engine_prefab PUBLIC ${ENGINE_PUBLIC_INCLUDE})
