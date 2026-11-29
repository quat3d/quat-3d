#include "engine/scene/dynamic_mesh.hpp"

#include <algorithm>
#include <map>
#include <format>

#include "scene/dynamic_mesh_store_impl.hpp"

namespace engine::scene {

namespace {

std::size_t gpu_bytes(const geometry::MeshData& m) {
    return m.vertices.size() * sizeof(asset::Vertex) + m.indices.size() * sizeof(std::uint32_t);
}

} // namespace

bool valid_dynamic_mesh_id(std::string_view id) {
    return !id.empty() && id.size() <= 128 &&
           std::all_of(id.begin(), id.end(), [](char c) { return c > 0x20 && c < 0x7F; });
}

DynamicMeshStore::DynamicMeshStore() : DynamicMeshStore(Config{}) {}
DynamicMeshStore::DynamicMeshStore(const Config& config) : impl_(std::make_unique<Impl>(config)) {}
DynamicMeshStore::DynamicMeshStore(DynamicMeshStore&&) noexcept = default;
DynamicMeshStore& DynamicMeshStore::operator=(DynamicMeshStore&&) noexcept = default;
DynamicMeshStore::~DynamicMeshStore() = default;

const DynamicMeshStore::Config& DynamicMeshStore::config() const { return impl_->config; }

std::expected<std::uint64_t, core::Error> DynamicMeshStore::submit(std::string_view id, geometry::MeshData mesh) {
    if (!valid_dynamic_mesh_id(id)) {
        return std::unexpected(core::make_error(
            std::format("dynamic mesh id \"{}\" must be 1-128 printable ASCII characters without spaces", id)));
    }
    if (auto valid = geometry::validate(mesh); !valid) {
        return std::unexpected(core::make_error(std::format("dynamic mesh \"{}\": {}", id, valid.error().message)));
    }
    Impl& m = *impl_;
    const std::size_t bytes = gpu_bytes(mesh);
    if (bytes > m.config.max_mesh_bytes) {
        return std::unexpected(core::make_error(std::format("dynamic mesh \"{}\": {} bytes is over the {} byte limit",
                                                            id, bytes, m.config.max_mesh_bytes)));
    }
    const auto existing = m.entries.find(id);
    const std::size_t replaced = existing == m.entries.end() ? 0 : gpu_bytes(*existing->second.data);
    if (m.total_bytes - replaced + bytes > m.config.max_total_bytes) {
        return std::unexpected(core::make_error(std::format(
            "dynamic mesh \"{}\": the store would hold {} bytes, over its {} byte budget (remove meshes first)", id,
            m.total_bytes - replaced + bytes, m.config.max_total_bytes)));
    }
    return store_version(id, std::make_shared<const geometry::MeshData>(std::move(mesh)));
}

std::uint64_t DynamicMeshStore::store_version(std::string_view id, std::shared_ptr<const geometry::MeshData> data) {
    Impl& m = *impl_;
    auto [it, inserted] = m.entries.try_emplace(std::string(id));
    Impl::Entry& e = it->second;
    const std::size_t replaced = e.data ? gpu_bytes(*e.data) : 0;
    m.total_bytes = m.total_bytes - replaced + gpu_bytes(*data);
    e.data = std::move(data);
    e.version += 1;
    e.hash = geometry::mesh_hash(*e.data);
    e.bounds = geometry::compute_bounds(*e.data);
    e.error.clear();

    Impl::Upload next;
    next.id = std::string(id);
    next.version = e.version;
    next.data = e.data;
    next.bounds = e.bounds;
    if (Impl::Upload* latest = m.latest_upload(id); latest != nullptr && !latest->started()) {
        // Queued but not begun: the newer version takes its place. Its
        // buffers (if any) were never written; they may still be in a frame
        // in flight's resource list, so they are retired, not freed.
        m.retire(std::move(latest->slot));
        m.retire(std::move(latest->base));
        *latest = std::move(next);
    } else {
        // An upload under way (or done, waiting to be drawn) finishes first;
        // this version follows it.
        m.uploads.push_back(std::move(next));
    }
    return e.version;
}

std::expected<std::uint64_t, core::Error>
DynamicMeshStore::update_vertices(std::string_view id, std::uint32_t first, std::span<const asset::Vertex> vertices) {
    Impl& m = *impl_;
    const auto it = m.entries.find(id);
    if (it == m.entries.end()) {
        return std::unexpected(core::make_error(std::format("dynamic mesh \"{}\" does not exist", id)));
    }
    Impl::Entry& e = it->second;
    if (static_cast<std::size_t>(first) + vertices.size() > e.data->vertices.size()) {
        return std::unexpected(core::make_error(std::format(
            "dynamic mesh \"{}\": vertices [{}, {}) are outside its {} vertices", id, first,
            static_cast<std::size_t>(first) + vertices.size(), e.data->vertices.size())));
    }
    geometry::MeshData updated = *e.data;
    std::copy(vertices.begin(), vertices.end(), updated.vertices.begin() + first);
    if (auto valid = geometry::validate(updated); !valid) {
        return std::unexpected(core::make_error(std::format("dynamic mesh \"{}\": {}", id, valid.error().message)));
    }
    // A region update needs the previous version resident and no other
    // upload of this mesh queued or in flight; otherwise it is a full upload.
    const bool region = m.latest_upload(id) == nullptr && e.resident && e.resident_version == e.version;
    MeshSlot base = region ? e.resident : nullptr;
    auto version = submit(id, std::move(updated));
    if (!version) {
        return version;
    }
    if (region && !vertices.empty()) {
        Impl::Upload* u = m.latest_upload(id);
        u->region = true;
        u->base = std::move(base);
        u->dirty_begin = static_cast<std::size_t>(first) * sizeof(asset::Vertex);
        u->dirty_end = u->dirty_begin + vertices.size() * sizeof(asset::Vertex);
    }
    return version;
}

bool DynamicMeshStore::remove(std::string_view id) {
    Impl& m = *impl_;
    const auto it = m.entries.find(id);
    if (it == m.entries.end()) {
        return false;
    }
    m.retire(std::move(it->second.resident));
    for (auto u = m.uploads.begin(); u != m.uploads.end();) {
        if (u->id == id) {
            m.retire(std::move(u->slot));
            m.retire(std::move(u->base));
            u = m.uploads.erase(u);
        } else {
            ++u;
        }
    }
    m.total_bytes -= gpu_bytes(*it->second.data);
    m.entries.erase(it);
    return true;
}

void DynamicMeshStore::clear() {
    impl_->uploads.clear();
    impl_->entries.clear();
    impl_->total_bytes = 0;
    impl_->retired.flush(); // the caller guarantees an idle device
}

DynamicMeshStore::Snapshot DynamicMeshStore::snapshot() const {
    Snapshot out;
    out.meshes.reserve(impl_->entries.size());
    for (const auto& [id, e] : impl_->entries) {
        out.meshes.emplace_back(id, e.data);
    }
    return out;
}

void DynamicMeshStore::restore(const Snapshot& snapshot) {
    std::map<std::string_view, const MeshVersion*> wanted;
    for (const auto& [id, data] : snapshot.meshes) {
        wanted.emplace(id, &data);
    }
    std::vector<std::string> gone;
    for (const auto& [id, e] : impl_->entries) {
        if (!wanted.contains(id)) {
            gone.push_back(id);
        }
    }
    for (const std::string& id : gone) {
        (void)remove(id); // first, so the restored set fits the byte budget
    }
    for (const auto& [id, data] : snapshot.meshes) {
        const auto it = impl_->entries.find(id);
        if (data && (it == impl_->entries.end() || it->second.data != data)) {
            (void)store_version(id, data);
        }
    }
}

bool DynamicMeshStore::contains(std::string_view id) const { return impl_->entries.contains(id); }

const geometry::MeshData* DynamicMeshStore::mesh(std::string_view id) const {
    const auto it = impl_->entries.find(id);
    return it == impl_->entries.end() ? nullptr : it->second.data.get();
}

std::optional<DynamicMeshInfo> DynamicMeshStore::info(std::string_view id) const {
    const auto it = impl_->entries.find(id);
    if (it == impl_->entries.end()) {
        return std::nullopt;
    }
    const Impl::Entry& e = it->second;
    return DynamicMeshInfo{it->first,           e.version, e.resident_version, e.data->vertices.size(),
                           e.data->triangle_count(), gpu_bytes(*e.data), e.bounds, e.hash};
}

std::vector<DynamicMeshInfo> DynamicMeshStore::list() const {
    std::vector<DynamicMeshInfo> out;
    for (const auto& [id, e] : impl_->entries) {
        out.push_back(*info(id));
    }
    return out;
}

DynamicMeshStats DynamicMeshStore::stats() const {
    DynamicMeshStats s;
    s.meshes = impl_->entries.size();
    s.pending_uploads = impl_->uploads.size();
    for (const Impl::Upload& u : impl_->uploads) {
        s.pending_bytes += gpu_bytes(*u.data);
    }
    for (const auto& [id, e] : impl_->entries) {
        if (e.resident) {
            s.resident_bytes += e.resident->value.vertex_buffer.size() + e.resident->value.index_buffer.size();
        }
    }
    s.uploaded_bytes_last_frame = impl_->uploaded_last_frame;
    s.total_bytes = impl_->total_bytes;
    return s;
}

} // namespace engine::scene
