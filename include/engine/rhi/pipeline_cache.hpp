#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/deferred_release_queue.hpp"
#include "engine/core/error.hpp"
#include "engine/rhi/compute_pipeline.hpp"
#include "engine/rhi/graphics_pipeline.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/pipeline_cache_store.hpp"
#include "engine/rhi/shader_reflection.hpp"

namespace engine::rhi {

class Device;

// A SPIR-V shader module plus the reflection parsed from its sibling .json.
struct LoadedShader {
    VkShaderModule   module = VK_NULL_HANDLE;
    ShaderReflection reflection;
    // Declared format of each storage image (spirv_storage_image_formats);
    // pipeline creation checks the device supports them (Device::
    // check_storage_image_formats).
    std::vector<VkFormat> storage_image_formats;
    // The descriptors each entry point uses, from the SPIR-V
    // (spirv_entry_point_resources); pipeline creation checks the set
    // layouts against them (#435).
    std::vector<EntryPointResources> entry_resources;
    std::string           path; // normalised .spv path (the cache key); empty if not cached
    bool                  strict_float = false; // loaded with ShaderLoadOptions::strict_float
};

struct ShaderLoadOptions {
    // Decorate every float arithmetic result NoContraction before creating
    // the module (spirv_strict_float.hpp): for shaders that must match a CPU
    // reference bit for bit. Kept across hot reloads.
    bool strict_float = false;
};

// Outcome of PipelineCache::reload for one shader.
struct PipelineReloadReport {
    bool                     shader_in_use = false; // the cache had loaded this shader
    std::size_t              rebuilt = 0;           // pipelines replaced
    std::vector<std::string> errors;                // pipelines kept (with the reason)
};

// The most recent pipeline change a cache made: a pipeline created, or
// rebuilt by a shader reload. Logged when the GPU is lost (issue #110), since
// a freshly changed shader (e.g. a model-authored material) is the likely
// cause.
struct PipelineChange {
    std::string   what;      // e.g. "created graphics pipeline from <spv>"
    std::uint64_t frame = 0; // begin_frame()'s frame number at the time
};

// Where a PipelineCache keeps its VkPipelineCache between runs (issue #76).
struct PipelineCacheOptions {
    // The cache file (pipeline_cache_store.hpp names the per-device default).
    // Empty: the cache lives in memory only, as in tests.
    std::filesystem::path file;
    // autosave() writes a changed cache at most this often.
    std::chrono::seconds autosave_interval{60};
};

// How create() used the cache file.
struct PipelineCacheLoad {
    bool          loaded = false; // the driver was given the file's contents
    std::size_t   bytes = 0;      // size of the loaded blob
    std::string   ignored_because; // why the file was not used (empty: loaded, or no file)
};

// The identity a saved blob must carry for `device`.
[[nodiscard]] PipelineCacheIdentity pipeline_cache_identity(const Device& device);

// The cache file for `device`: pipeline_cache_file_name() in `dir_override`
// when set (QUAT_PIPELINE_CACHE_DIR; must be absolute, so the file does not
// move with the working directory), else in default_pipeline_cache_dir(env).
[[nodiscard]] std::expected<std::filesystem::path, core::Error>
pipeline_cache_file_for(const Device& device,
                        const std::optional<std::filesystem::path>& dir_override,
                        const PipelineCacheDirEnv& env);

// Loads and caches SPIR-V shader modules by source path, owns the Vulkan
// VkPipelineCache used when pipelines are created (Slice 2.5), and keeps the
// registry of ManagedPipelines by shader path so a recompiled shader can
// rebuild every pipeline built from it (ROADMAP R2). Move-only; owns all cached
// VkShaderModules. Main thread only.
class PipelineCache {
public:
    // With options.file set, the file's payload seeds the VkPipelineCache when
    // decode_pipeline_cache_file accepts it for this device (otherwise the
    // cache starts empty, with the reason in load_status()), and the cache is
    // written back there by save(), autosave() and destruction. Temporary
    // files a crashed save left next to it are deleted.
    [[nodiscard]] static std::expected<PipelineCache, core::Error>
    create(const Device& device, PipelineCacheOptions options = {});

    PipelineCache() = default;
    ~PipelineCache();
    PipelineCache(PipelineCache&& other) noexcept;
    PipelineCache& operator=(PipelineCache&& other) noexcept;
    PipelineCache(const PipelineCache&) = delete;
    PipelineCache& operator=(const PipelineCache&) = delete;

    [[nodiscard]] VkPipelineCache handle() const { return cache_; }

    [[nodiscard]] const PipelineCacheLoad& load_status() const { return load_; }
    [[nodiscard]] const std::filesystem::path& file() const { return options_.file; }

    // Writes the VkPipelineCache to the cache file (crash-safely) if a
    // pipeline was created or rebuilt since the last save, on this thread,
    // after any autosave still writing has finished. Returns whether it
    // wrote. No-op without a file or after disable_persistence().
    [[nodiscard]] std::expected<bool, core::Error> save();
    // Call once per frame. At most once per autosave_interval, and only when
    // a pipeline was built since the last save, takes the driver's cache
    // data here (vkGetPipelineCacheData must not race pipeline creation) and
    // hands the file write to a worker thread, so the frame never waits for
    // the disk. A failed write is retried an interval later; the first
    // failure is a warning, later ones are logged at debug level.
    void autosave(std::chrono::steady_clock::time_point now);
    // Stops every later save, including the one at destruction: after a
    // device loss the driver's cache data is not to be trusted. (A write
    // already handed to the worker holds data taken before.)
    void disable_persistence() { persist_ = false; }

    // Loads `spv_path` (and its sibling reflection .json), creating and caching
    // the shader module. Repeated calls for the same path return the cached
    // entry. The returned pointer is stable for the cache's lifetime (a reload
    // updates the entry in place).
    [[nodiscard]] std::expected<const LoadedShader*, core::Error>
    load(const std::string& spv_path, ShaderLoadOptions options = {});

    // Create a pipeline registered for hot reload under its shaders' paths.
    // Same inputs as ComputePipeline/GraphicsPipeline::create; the spans are
    // copied. Shaders not loaded through this cache make a plain pipeline that
    // is never rebuilt.
    [[nodiscard]] std::expected<ManagedPipeline, core::Error>
    create_compute_pipeline(const ComputePipeline::CreateInfo& info);
    [[nodiscard]] std::expected<ManagedPipeline, core::Error>
    create_graphics_pipeline(const GraphicsPipeline::CreateInfo& info);

    // Re-reads `spv_path` + reflection after a recompile and rebuilds every live
    // pipeline using it. If the new reflection no longer fits any of those
    // pipelines' layouts (see check_reflection_compatible), nothing changes:
    // the old module and pipelines stay, and the misfits are listed in
    // `errors`. A pipeline whose re-creation fails keeps its old pipeline and
    // is listed too. Replaced pipelines and shader modules are destroyed by
    // begin_frame() once the frames in flight are done. Fails (changing
    // nothing) when the shader cannot be loaded.
    [[nodiscard]] std::expected<PipelineReloadReport, core::Error>
    reload(const std::string& spv_path);

    // Per-frame bookkeeping for deferred destruction: `frame_number` counts
    // submitted frames; call after waiting for the fence of the frame about to
    // be recorded. Objects replaced at frame N are destroyed at frame
    // N + frames_in_flight.
    void begin_frame(std::uint64_t frame_number);
    void set_frames_in_flight(std::uint32_t frames) { retired_.set_frames_in_flight(frames); }
    [[nodiscard]] std::size_t retired_count() const { return retired_.size(); }

    // The last pipeline created or rebuilt (none before the first).
    [[nodiscard]] const std::optional<PipelineChange>& last_change() const { return last_change_; }

    // Live registered pipelines using `spv_path` (diagnostics/tests).
    [[nodiscard]] std::size_t pipeline_count(const std::string& spv_path) const;

private:
    void destroy() noexcept;
    // pipeline_cache_persist.cpp:
    // The driver's cache data, validated for this device.
    [[nodiscard]] std::expected<std::vector<std::byte>, core::Error> snapshot() const;
    // Collects the worker's write: waits for it when `wait`, else only when
    // it has finished. A failure is reported and leaves the cache dirty.
    void collect_pending_write(bool wait);
    // A failed save: a warning the first time, debug afterwards.
    void report_save_failure(const core::Error& error);
    // At destruction: waits for the worker, then saves what is left.
    void finish_persistence() noexcept;
    [[nodiscard]] std::expected<LoadedShader, core::Error>
    read_shader(const std::string& key, ShaderLoadOptions options) const;
    void register_slot(const std::shared_ptr<detail::PipelineSlot>& slot);
    // Whether `slot`'s layout fits its shaders with `key` replaced by `updated`.
    [[nodiscard]] std::expected<void, core::Error>
    check_compatible(const detail::PipelineSlot& slot, const std::string& key,
                     const ShaderReflection& updated) const;
    [[nodiscard]] std::expected<void, core::Error> rebuild(detail::PipelineSlot& slot);
    [[nodiscard]] const LoadedShader* find(const std::string& key) const;

    const Device*   device_ptr_ = nullptr;
    VkDevice        device_ = VK_NULL_HANDLE;
    VkPipelineCache cache_  = VK_NULL_HANDLE;
    PipelineCacheOptions options_;
    PipelineCacheLoad    load_;
    bool                 persist_ = false; // a file is set and saving is allowed
    bool                 dirty_ = false;   // pipelines built since the last save
    std::chrono::steady_clock::time_point last_save_{};
    // The worker thread's write (autosave); invalid when none is pending.
    std::future<std::expected<void, core::Error>> pending_write_;
    bool save_failure_logged_ = false;
    mutable bool float_controls_logged_ = false; // read_shader() is const
    std::unordered_map<std::string, LoadedShader> modules_;
    // Shader path -> pipelines built from it (expired entries are pruned lazily).
    std::unordered_map<std::string, std::vector<std::weak_ptr<detail::PipelineSlot>>> slots_;
    core::DeferredReleaseQueue retired_;
    std::uint64_t              frame_ = 0;
    std::optional<PipelineChange> last_change_;
};

} // namespace engine::rhi
