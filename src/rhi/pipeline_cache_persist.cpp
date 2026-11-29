// PipelineCache persistence (issue #76): seeding the VkPipelineCache from its
// file, and writing it back — see include/engine/rhi/pipeline_cache.hpp and,
// for the file itself, pipeline_cache_store.hpp.
//
// Autosave takes the driver's data on the main thread (vkGetPipelineCacheData
// is externally synchronised with pipeline creation on the same cache) and
// writes the file on a worker thread. The engine has no job system yet
// (Jolt runs its own pool), so the worker is a std::async task, as for
// screenshot encoding; at most one is in flight per cache.

#include <chrono>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "engine/core/log.hpp"
#include "engine/core/profile.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/pipeline_cache_store.hpp"

namespace engine::rhi {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] std::string vk_failure(const char* call, VkResult r) {
    return std::string(call) + " failed (VkResult " + std::to_string(static_cast<int>(r)) + ")";
}

} // namespace

PipelineCacheIdentity pipeline_cache_identity(const Device& device) {
    const VkPhysicalDeviceProperties& props = device.properties();
    PipelineCacheIdentity id;
    id.vendor_id = props.vendorID;
    id.device_id = props.deviceID;
    id.driver_version = props.driverVersion;
    std::memcpy(id.uuid.data(), props.pipelineCacheUUID, id.uuid.size());
    return id;
}

std::expected<std::filesystem::path, core::Error>
pipeline_cache_file_for(const Device& device,
                        const std::optional<std::filesystem::path>& dir_override,
                        const PipelineCacheDirEnv& env) {
    std::filesystem::path dir;
    if (dir_override && !dir_override->empty()) {
        if (!dir_override->is_absolute()) {
            return fail("QUAT_PIPELINE_CACHE_DIR '" + core::path_to_utf8(*dir_override) +
                        "' is relative; give an absolute directory");
        }
        dir = *dir_override;
    } else {
        auto def = default_pipeline_cache_dir(env);
        if (!def) return std::unexpected(def.error());
        dir = std::move(*def);
    }
    return dir / pipeline_cache_file_name(pipeline_cache_identity(device));
}

std::expected<PipelineCache, core::Error> PipelineCache::create(const Device& device,
                                                               PipelineCacheOptions options) {
    PipelineCache out;
    out.device_ptr_ = &device;
    out.device_ = device.handle();
    out.options_ = std::move(options);
    out.persist_ = !out.options_.file.empty();

    std::vector<std::byte> blob;
    if (out.persist_) {
        if (const std::size_t removed = remove_stale_pipeline_cache_temps(out.options_.file);
            removed != 0) {
            core::log(core::LogLevel::info, "rhi",
                      "pipeline cache: removed {} temporary file(s) left by an interrupted save",
                      removed);
        }
        auto read = read_pipeline_cache_file(out.options_.file, pipeline_cache_identity(device));
        if (read) {
            blob = std::move(*read);
        } else {
            out.load_.ignored_because = read.error().message;
        }
    }

    VkPipelineCacheCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    info.initialDataSize = blob.size();
    info.pInitialData = blob.empty() ? nullptr : blob.data();
    VkResult r = vkCreatePipelineCache(out.device_, &info, nullptr, &out.cache_);
    if (r != VK_SUCCESS && !blob.empty()) {
        // A driver may still refuse a blob that passed every check: start empty.
        out.load_.ignored_because = "the driver refused the cache data (VkResult " +
                                    std::to_string(static_cast<int>(r)) + ")";
        blob.clear();
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        r = vkCreatePipelineCache(out.device_, &info, nullptr, &out.cache_);
    }
    if (r != VK_SUCCESS) return fail(vk_failure("vkCreatePipelineCache", r));
    out.load_.loaded = !blob.empty();
    out.load_.bytes = blob.size();
    out.last_save_ = std::chrono::steady_clock::now();
    if (out.persist_) {
        const std::string file = core::path_to_utf8(out.options_.file);
        if (out.load_.loaded) {
            core::log(core::LogLevel::info, "rhi", "pipeline cache: loaded {} bytes from {}",
                      out.load_.bytes, file);
        } else {
            core::log(core::LogLevel::info, "rhi", "pipeline cache: starting empty ({})",
                      out.load_.ignored_because);
        }
    }
    return out;
}

std::expected<std::vector<std::byte>, core::Error> PipelineCache::snapshot() const {
    std::size_t size = 0;
    if (VkResult r = vkGetPipelineCacheData(device_, cache_, &size, nullptr); r != VK_SUCCESS) {
        return fail(vk_failure("vkGetPipelineCacheData", r));
    }
    std::vector<std::byte> blob(size);
    // VK_INCOMPLETE: the cache grew between the calls (a driver may add
    // internal entries); what fits is still a valid cache.
    if (VkResult r = vkGetPipelineCacheData(device_, cache_, &size, blob.data());
        r != VK_SUCCESS && r != VK_INCOMPLETE) {
        return fail(vk_failure("vkGetPipelineCacheData", r));
    }
    blob.resize(size);
    // Never write what the next run would refuse.
    if (auto ok = validate_pipeline_cache_blob(blob, pipeline_cache_identity(*device_ptr_)); !ok) {
        return fail("not saving the pipeline cache: " + ok.error().message);
    }
    return blob;
}

void PipelineCache::report_save_failure(const core::Error& error) {
    if (!save_failure_logged_) {
        save_failure_logged_ = true;
        core::log(core::LogLevel::warn, "rhi",
                  "pipeline cache: {} (pipelines still work, but will be compiled again next "
                  "run; later save failures are logged at debug level)",
                  error.message);
    } else {
        core::log(core::LogLevel::debug, "rhi", "pipeline cache: {}", error.message);
    }
}

void PipelineCache::collect_pending_write(bool wait) {
    if (!pending_write_.valid()) return;
    if (!wait && pending_write_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return;
    }
    const std::expected<void, core::Error> result = pending_write_.get();
    if (!result) {
        report_save_failure(result.error());
        dirty_ = true; // retried by the next autosave, or at destruction
    }
}

std::expected<bool, core::Error> PipelineCache::save() {
    collect_pending_write(/*wait=*/true);
    if (!persist_ || !dirty_ || cache_ == VK_NULL_HANDLE) return false;
    auto blob = snapshot();
    if (!blob) return std::unexpected(blob.error());
    if (auto written =
            write_pipeline_cache_file(options_.file, *blob, pipeline_cache_identity(*device_ptr_));
        !written) {
        return std::unexpected(written.error());
    }
    dirty_ = false;
    last_save_ = std::chrono::steady_clock::now();
    return true;
}

void PipelineCache::autosave(std::chrono::steady_clock::time_point now) {
    collect_pending_write(/*wait=*/false);
    if (pending_write_.valid()) return; // the last write is still going
    if (!persist_ || !dirty_ || cache_ == VK_NULL_HANDLE ||
        now - last_save_ < options_.autosave_interval) {
        return;
    }
    last_save_ = now; // a failing save is retried an interval later, not every frame
    auto blob = snapshot();
    if (!blob) {
        report_save_failure(blob.error());
        return;
    }
    dirty_ = false; // pipelines built from here on make it dirty again
    pending_write_ = std::async(
        std::launch::async,
        [file = options_.file, identity = pipeline_cache_identity(*device_ptr_),
         payload = std::move(*blob)]() -> std::expected<void, core::Error> {
            QUAT_THREAD_NAME("pipeline cache save");
            QUAT_ZONE_N("pipeline cache save");
            return write_pipeline_cache_file(file, payload, identity);
        });
}

void PipelineCache::finish_persistence() noexcept {
    if (auto saved = save(); !saved) {
        report_save_failure(saved.error());
    } else if (*saved) {
        core::log(core::LogLevel::info, "rhi", "pipeline cache: saved to {}",
                  core::path_to_utf8(options_.file));
    }
}

} // namespace engine::rhi
