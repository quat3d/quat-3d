#pragma once

// On-disk VkPipelineCache blobs (issue #76).
//
// A pipeline cache saved by one run is handed to the driver by the next one
// as VkPipelineCacheCreateInfo::pInitialData, so pipelines the driver has
// compiled before are not compiled again. The file is untrusted input (it
// lives in a user-writable directory and may come from another driver, a
// crashed write, a failing disk or anyone with access to it), and the driver
// does not have to cope with a damaged blob: pInitialData must be data
// vkGetPipelineCacheData returned (VUID-VkPipelineCacheCreateInfo-
// initialDataSize-00769), and some drivers crash on anything else. So the
// driver's blob is wrapped in our own envelope and nothing reaches the driver
// unless all of it checks out.
//
// The envelope is the one in Arseny Kapoulkine, "Robust pipeline cache
// serialization" (zeux.io, 2023-03-30), plus a version field: a header that
// names the device, the driver build and the pointer size the blob was made
// with, and the payload's size and hash (XXH64), followed by the payload, the
// bytes vkGetPipelineCacheData returned. The header layout, all integers
// little-endian:
//
//   offset  size  field
//        0     4  magic            k_pipeline_cache_envelope_magic ("QPCC")
//        4     4  version          k_pipeline_cache_envelope_version
//        8     8  payload_size     bytes after the header
//       16     8  payload_hash     XXH64(payload, seed 0)
//       24     4  vendorID         VkPhysicalDeviceProperties
//       28     4  deviceID         VkPhysicalDeviceProperties
//       32     4  driverVersion    VkPhysicalDeviceProperties
//       36     4  driver_abi       sizeof(void*) of the writer
//       40    16  pipelineCacheUUID
//
// The payload must then also pass the checks on its own
// VkPipelineCacheHeaderVersionOne header (Vulkan spec, "Pipeline Cache"):
// complete, of version ONE, and naming this device's vendorID, deviceID and
// pipelineCacheUUID. A file that fails any check is ignored: the cache
// starts empty and the next save replaces the file.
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
// Size of our envelope header (layout above).
inline constexpr std::size_t k_pipeline_cache_envelope_bytes = 56;
// "QPCC" read as a little-endian 32-bit word.
inline constexpr std::uint32_t k_pipeline_cache_envelope_magic = 0x43435051U;
inline constexpr std::uint32_t k_pipeline_cache_envelope_version = 1;
// The largest payload loaded or saved. Real caches are a few MB; the cap
// keeps a planted multi-gigabyte file from being read into memory.
inline constexpr std::size_t k_max_pipeline_cache_bytes = 256u * 1024u * 1024u;

// What a file must name to be handed to this device (from
// VkPhysicalDeviceProperties, plus the pointer size of this build).
struct PipelineCacheIdentity {
    std::uint32_t                 vendor_id = 0;
    std::uint32_t                 device_id = 0;
    std::uint32_t                 driver_version = 0;
    std::uint32_t                 driver_abi = static_cast<std::uint32_t>(sizeof(void*));
    std::array<std::uint8_t, 16>  uuid{};
};

// Checks a driver blob's own VkPipelineCacheHeaderVersionOne against the
// header rules above. The error names the first rule that failed (for the
// log); the caller then starts an empty cache.
[[nodiscard]] std::expected<void, core::Error>
validate_pipeline_cache_blob(std::span<const std::byte> blob,
                             const PipelineCacheIdentity& identity);

// The file contents for driver blob `payload`: the envelope header, then the
// payload.
[[nodiscard]] std::vector<std::byte>
encode_pipeline_cache_file(std::span<const std::byte> payload,
                           const PipelineCacheIdentity& identity);

// The payload of file contents `file` once every check above passes: the
// envelope's magic, version, size, identity and hash, then the payload's own
// header. The span points into `file`.
[[nodiscard]] std::expected<std::span<const std::byte>, core::Error>
decode_pipeline_cache_file(std::span<const std::byte> file,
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

// Reads the file at `path` and returns its payload (decode_pipeline_cache_file).
// A missing file, an oversize file, a read error or a failed check is an
// error (with the reason); the caller starts empty. The size is checked
// before anything is read.
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
read_pipeline_cache_file(const std::filesystem::path& path,
                         const PipelineCacheIdentity& identity);

// Writes driver blob `payload` to `path` in its envelope, crash-safely
// (core::write_file_durably: a flushed temporary file renamed over `path`),
// so a reader never sees a partial file. Creates the parent directory when
// missing. Refuses a payload that fails validate_pipeline_cache_blob or is
// over k_max_pipeline_cache_bytes: never write what the next run would refuse.
[[nodiscard]] std::expected<void, core::Error>
write_pipeline_cache_file(const std::filesystem::path& path, std::span<const std::byte> payload,
                          const PipelineCacheIdentity& identity);

// Deletes temporary files a crashed write of `path` left behind (older than
// ten minutes, so a write in progress in another process is never touched).
// Returns how many were removed.
std::size_t remove_stale_pipeline_cache_temps(const std::filesystem::path& path);

} // namespace engine::rhi
