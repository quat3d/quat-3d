# ---------------------------------------------------------------------------
# engine_asset_db — the asset database (ROADMAP E2.1, docs/design/asset-db.md):
# `.meta` sidecars, 128-bit GUIDs, a scanned immutable index with a rebuildable
# cache, and the JSON surface the remote methods and Lua share. Graphics-free:
# engine_core (confined files, JsonFields) and engine_image (the asset-kind
# table) only.
# ---------------------------------------------------------------------------
add_library(engine_asset_db STATIC
    guid.cpp
    meta_layout.cpp
    asset_meta.cpp
    gltf_files.cpp
    asset_ops.cpp
    asset_commands.cpp
    import_settings.cpp
    cook_stamp.cpp
    cook_jobs.cpp
    asset_index.cpp
    asset_index_file.cpp
    scan_cache.cpp
    scan_walk.cpp
    scan.cpp
    asset_database.cpp
    asset_db_api.cpp)
target_link_libraries(engine_asset_db PUBLIC engine_flags engine_core engine_image nlohmann_json::nlohmann_json)
target_include_directories(engine_asset_db PUBLIC ${ENGINE_PUBLIC_INCLUDE})
target_include_directories(engine_asset_db PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
