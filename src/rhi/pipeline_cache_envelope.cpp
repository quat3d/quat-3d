// The pipeline cache file's envelope and the driver blob's own header checks
// — see include/engine/rhi/pipeline_cache_store.hpp for the layout.
//
// Envelope: Arseny Kapoulkine, "Robust pipeline cache serialization",
// zeux.io, 2023-03-30 (zeux.io/2023/03/30/robust-pipeline-cache-serialization/):
// a prefix header carrying the payload's size and hash and the vendorID,
// deviceID, driverVersion, pointer size and pipelineCacheUUID it was made
// with, checked in full before the payload is handed to the driver.
//
// Driver header: Vulkan 1.3 specification, section "Pipeline Cache"
// (vkGetPipelineCacheData, VkPipelineCacheHeaderVersionOne). Both headers are
// read field by field as little-endian words, never by casting the bytes to
// a struct.

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include <vulkan/vulkan.h>

#include "engine/core/xxhash64.hpp"
#include "engine/rhi/pipeline_cache_store.hpp"
#include "pipeline_cache_bytes.hpp"

namespace engine::rhi {

namespace {

using detail::hex32;
using detail::hex_bytes;
using detail::read_le;
using detail::read_le32;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// Envelope field offsets (the table in pipeline_cache_store.hpp).
constexpr std::size_t k_off_magic = 0;
constexpr std::size_t k_off_version = 4;
constexpr std::size_t k_off_size = 8;
constexpr std::size_t k_off_hash = 16;
constexpr std::size_t k_off_vendor = 24;
constexpr std::size_t k_off_device = 28;
constexpr std::size_t k_off_driver = 32;
constexpr std::size_t k_off_abi = 36;
constexpr std::size_t k_off_uuid = 40;
static_assert(k_off_uuid + 16 == k_pipeline_cache_envelope_bytes);

[[nodiscard]] std::array<std::uint8_t, 16> uuid_at(std::span<const std::byte> bytes,
                                                   std::size_t offset) {
    std::array<std::uint8_t, 16> uuid{};
    for (std::size_t i = 0; i < uuid.size(); ++i) {
        uuid[i] = std::to_integer<std::uint8_t>(bytes[offset + i]);
    }
    return uuid;
}

} // namespace

std::expected<void, core::Error>
validate_pipeline_cache_blob(std::span<const std::byte> blob,
                             const PipelineCacheIdentity& identity) {
    if (blob.size() > k_max_pipeline_cache_bytes) {
        return fail("pipeline cache is " + std::to_string(blob.size()) +
                    " bytes, over the " + std::to_string(k_max_pipeline_cache_bytes) +
                    "-byte limit");
    }
    if (blob.size() < k_pipeline_cache_header_bytes) {
        return fail("pipeline cache is " + std::to_string(blob.size()) +
                    " bytes, shorter than its 32-byte header");
    }
    const std::uint32_t header_size = read_le32(blob, 0);
    const std::uint32_t version = read_le32(blob, 4);
    const std::uint32_t vendor = read_le32(blob, 8);
    const std::uint32_t device = read_le32(blob, 12);
    if (header_size < k_pipeline_cache_header_bytes || header_size > blob.size()) {
        return fail("pipeline cache header size " + std::to_string(header_size) +
                    " is outside [32, " + std::to_string(blob.size()) + "]");
    }
    if (version != static_cast<std::uint32_t>(VK_PIPELINE_CACHE_HEADER_VERSION_ONE)) {
        return fail("pipeline cache header version " + std::to_string(version) +
                    " is not VK_PIPELINE_CACHE_HEADER_VERSION_ONE");
    }
    if (vendor != identity.vendor_id || device != identity.device_id) {
        return fail("pipeline cache is for vendor 0x" + hex32(vendor) + " device 0x" +
                    hex32(device) + ", not this GPU (vendor 0x" + hex32(identity.vendor_id) +
                    " device 0x" + hex32(identity.device_id) + ")");
    }
    if (const auto uuid = uuid_at(blob, 16); uuid != identity.uuid) {
        return fail("pipeline cache UUID " + hex_bytes(uuid) + " is not this driver's (" +
                    hex_bytes(identity.uuid) + ")");
    }
    return {};
}

std::vector<std::byte> encode_pipeline_cache_file(std::span<const std::byte> payload,
                                                  const PipelineCacheIdentity& identity) {
    std::vector<std::byte> out(k_pipeline_cache_envelope_bytes + payload.size());
    const std::span<std::byte> header(out.data(), k_pipeline_cache_envelope_bytes);
    detail::write_le(header, k_off_magic, k_pipeline_cache_envelope_magic, 4);
    detail::write_le(header, k_off_version, k_pipeline_cache_envelope_version, 4);
    detail::write_le(header, k_off_size, payload.size(), 8);
    detail::write_le(header, k_off_hash, core::xxhash64(payload), 8);
    detail::write_le(header, k_off_vendor, identity.vendor_id, 4);
    detail::write_le(header, k_off_device, identity.device_id, 4);
    detail::write_le(header, k_off_driver, identity.driver_version, 4);
    detail::write_le(header, k_off_abi, identity.driver_abi, 4);
    for (std::size_t i = 0; i < identity.uuid.size(); ++i) {
        header[k_off_uuid + i] = std::byte{identity.uuid[i]};
    }
    std::copy(payload.begin(), payload.end(), out.begin() + k_pipeline_cache_envelope_bytes);
    return out;
}

std::expected<std::span<const std::byte>, core::Error>
decode_pipeline_cache_file(std::span<const std::byte> file, const PipelineCacheIdentity& identity) {
    if (file.size() < k_pipeline_cache_envelope_bytes) {
        return fail("pipeline cache file is " + std::to_string(file.size()) +
                    " bytes, shorter than its " +
                    std::to_string(k_pipeline_cache_envelope_bytes) + "-byte header");
    }
    if (const std::uint32_t magic = read_le32(file, k_off_magic);
        magic != k_pipeline_cache_envelope_magic) {
        return fail("not a quat-3d pipeline cache file (magic 0x" + hex32(magic) + ")");
    }
    if (const std::uint32_t version = read_le32(file, k_off_version);
        version != k_pipeline_cache_envelope_version) {
        return fail("pipeline cache file version " + std::to_string(version) + " is not " +
                    std::to_string(k_pipeline_cache_envelope_version));
    }
    const std::span<const std::byte> payload = file.subspan(k_pipeline_cache_envelope_bytes);
    if (const std::uint64_t size = read_le(file, k_off_size, 8); size != payload.size()) {
        return fail("pipeline cache file says its payload is " + std::to_string(size) +
                    " bytes, but " + std::to_string(payload.size()) + " follow the header");
    }
    if (const std::uint32_t abi = read_le32(file, k_off_abi); abi != identity.driver_abi) {
        return fail("pipeline cache file was written by a " + std::to_string(abi * 8U) +
                    "-bit build, not this " + std::to_string(identity.driver_abi * 8U) +
                    "-bit one");
    }
    const std::uint32_t vendor = read_le32(file, k_off_vendor);
    const std::uint32_t device = read_le32(file, k_off_device);
    if (vendor != identity.vendor_id || device != identity.device_id) {
        return fail("pipeline cache file is for vendor 0x" + hex32(vendor) + " device 0x" +
                    hex32(device) + ", not this GPU (vendor 0x" + hex32(identity.vendor_id) +
                    " device 0x" + hex32(identity.device_id) + ")");
    }
    if (const std::uint32_t driver = read_le32(file, k_off_driver);
        driver != identity.driver_version) {
        return fail("pipeline cache file is for driver version 0x" + hex32(driver) +
                    ", not this driver's 0x" + hex32(identity.driver_version));
    }
    if (const auto uuid = uuid_at(file, k_off_uuid); uuid != identity.uuid) {
        return fail("pipeline cache file UUID " + hex_bytes(uuid) + " is not this driver's (" +
                    hex_bytes(identity.uuid) + ")");
    }
    // Last, as the costliest check: the payload is what was written.
    if (const std::uint64_t want = read_le(file, k_off_hash, 8), got = core::xxhash64(payload);
        want != got) {
        return fail("pipeline cache payload hash mismatch (stored 0x" +
                    hex32(static_cast<std::uint32_t>(want >> 32U)) +
                    hex32(static_cast<std::uint32_t>(want)) + ", computed 0x" +
                    hex32(static_cast<std::uint32_t>(got >> 32U)) +
                    hex32(static_cast<std::uint32_t>(got)) + "): the file is corrupt");
    }
    if (auto ok = validate_pipeline_cache_blob(payload, identity); !ok) {
        return std::unexpected(ok.error());
    }
    return payload;
}

} // namespace engine::rhi
