#pragma once

// On-disk VkPipelineCache blobs (issue #76).
//
// A pipeline cache saved by one run is handed to the driver by the next one
// as VkPipelineCacheCreateInfo::pInitialData, so pipelines the driver has
// compiled before are not compiled again. The file is untrusted input (it
// lives in a user-writable directory and may come from another driver, a
// crashed write or anyone with access to it), so it is validated before the
// driver sees it: the VkPipelineCacheHeaderVersionOne header (Vulkan spec,
// "Pipeline Cache", vkGetPipelineCacheData) must be complete, of version ONE,
// and name this device's vendorID, deviceID and pipelineCacheUUID, and the
// blob must fit a size cap. Anything else is ignored: the cache starts empty
// and the next save replaces the file.
//
// File location (one file per device; QUAT_PIPELINE_CACHE_DIR overrides the
// directory, QUAT_PIPELINE_CACHE=0 turns persistence off):
//   Windows        %LOCALAPPDATA%\quat-3d\pipeline-cache\<name>
//   macOS          ~/Library/Caches/quat-3d/pipeline-cache/<name>
//   Linux / other  $XDG_CACHE_HOME (default ~/.cache)/quat-3d/pipeline-cache/<name>
// <name> is pipelines-<vendorID>-<deviceID>-<pipelineCacheUUID>.bin (hex).

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::rhi {

// Size of VkPipelineCacheHeaderVersionOne: headerSize, headerVersion,
// vendorID, deviceID (4 bytes each), pipelineCacheUUID (16 bytes).
inline constexpr std::size_t k_pipeline_cache_header_bytes = 32;
// The largest blob loaded or saved. Real caches are a few MB; the cap keeps a
// planted multi-gigabyte file from being read into memory.
inline constexpr std::size_t k_max_pipeline_cache_bytes = 256u * 1024u * 1024u;

// What a blob must name to be handed to this device (from
// VkPhysicalDeviceProperties).
struct PipelineCacheIdentity {
    std::uint32_t                 vendor_id = 0;
    std::uint32_t                 device_id = 0;
    std::array<std::uint8_t, 16>  uuid{};
};

// Checks `blob` against the header rules above. The error names the first
// rule that failed (for the log); the caller then starts an empty cache.
[[nodiscard]] std::expected<void, core::Error>
validate_pipeline_cache_blob(std::span<const std::byte> blob,
                             const PipelineCacheIdentity& identity);

// The environment the default directory depends on. Empty paths mean unset.
struct PipelineCacheDirEnv {
    std::filesystem::path xdg_cache_home; // XDG_CACHE_HOME
    std::filesystem::path home;           // HOME
    std::filesystem::path local_app_data; // LOCALAPPDATA (Windows)

    [[nodiscard]] static PipelineCacheDirEnv from_process();
};

// The per-user cache directory (rules above, without the override). Relative
// XDG / HOME values are ignored. Fails when no per-user directory is known.
[[nodiscard]] std::expected<std::filesystem::path, core::Error>
default_pipeline_cache_dir(const PipelineCacheDirEnv& env);

// pipelines-<vendor>-<device>-<uuid>.bin for `identity`.
[[nodiscard]] std::string pipeline_cache_file_name(const PipelineCacheIdentity& identity);

// Reads and validates the blob at `path`. A missing file, an oversize file, a
// read error or a failed validation is an error (with the reason); the
// caller starts empty. The size is checked before anything is read.
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
read_pipeline_cache_file(const std::filesystem::path& path,
                         const PipelineCacheIdentity& identity);

// Writes `blob` to `path` atomically: a temporary file in the same directory,
// then a rename over `path`, so a reader (or a crash mid-write) never sees a
// partial file. Creates the parent directory when missing. Refuses blobs over
// k_max_pipeline_cache_bytes.
[[nodiscard]] std::expected<void, core::Error>
write_pipeline_cache_file(const std::filesystem::path& path, std::span<const std::byte> blob);

} // namespace engine::rhi
