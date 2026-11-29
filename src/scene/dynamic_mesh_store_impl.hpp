#pragma once

// DynamicMeshStore internals (ROADMAP R23.2): the latest CPU version of every
// mesh, the resident GPU version the renderer draws, and the uploads in
// between. Private to engine_scene; the frame loop drives it through
// engine/scene/dynamic_mesh_gpu.hpp.

#include <deque>
#include <map>
#include <memory>
#include <string>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/deferred_release_queue.hpp"
#include "engine/rhi/staging_ring.hpp"
#include "engine/scene/dynamic_mesh.hpp"

namespace engine::scene {

using MeshSlot = std::shared_ptr<asset::AssetSlot<asset::MeshAsset>>;
using MeshVersion = std::shared_ptr<const geometry::MeshData>;

struct DynamicMeshStore::Impl {
    struct Entry {
        MeshVersion data;        // latest version (never null)
        std::uint64_t version = 0;
        std::uint64_t hash = 0;
        asset::Aabb bounds{};
        MeshSlot resident;       // drawn now (null: nothing uploaded yet, or empty)
        std::uint64_t resident_version = 0;
        std::string error;       // last upload failure
    };

    // A version on its way to the GPU, with its own copy of the data (shared
    // with the entry while it is the latest), so a newer submit never
    // changes the bytes an upload is staging.
    struct Upload {
        std::string id;
        std::uint64_t version = 0;
        MeshVersion data;
        asset::Aabb bounds{};
        MeshSlot slot;           // destination buffers (created when first scheduled)
        MeshSlot base;           // region updates: the resident version copied from
        std::size_t dirty_begin = 0; // region updates: vertex bytes [begin, end) staged
        std::size_t dirty_end = 0;
        bool region = false;
        bool base_copied = false;
        std::size_t staged = 0;  // bytes of the staged stream done
        bool done = false;
        std::uint64_t done_frame = 0;

        // Nothing recorded yet: a newer version may simply replace it.
        [[nodiscard]] bool started() const { return done || base_copied || staged > 0; }
    };

    Config config;
    std::map<std::string, Entry, std::less<>> entries;
    std::deque<Upload> uploads;  // in submission order; one id's uploads promote in order
    core::DeferredReleaseQueue retired;
    rhi::StagingRing ring;
    std::size_t uploaded_last_frame = 0;
    std::size_t total_bytes = 0; // latest versions of every entry
    // The frame being prepared (dynamic_mesh_begin_frame): what is retired
    // now may still be read by frames up to this one.
    std::uint64_t frame = 0;

    explicit Impl(const Config& c) : config(c), retired(c.frames_in_flight) {}

    // Retires a GPU mesh as of the current frame: freed once no frame in
    // flight can read it (or copy into it).
    void retire(MeshSlot slot) {
        if (slot) {
            retired.push(frame, [s = std::move(slot)]() mutable { s.reset(); });
        }
    }

    // The newest upload of `id` (null if none).
    [[nodiscard]] Upload* latest_upload(std::string_view id) {
        for (auto it = uploads.rbegin(); it != uploads.rend(); ++it) {
            if (it->id == id) return &*it;
        }
        return nullptr;
    }
};

} // namespace engine::scene
