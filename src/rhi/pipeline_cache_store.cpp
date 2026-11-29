// On-disk VkPipelineCache blobs — see include/engine/rhi/pipeline_cache_store.hpp.
//
// Header layout: Vulkan 1.3 specification, section "Pipeline Cache"
// (vkGetPipelineCacheData, VkPipelineCacheHeaderVersionOne). The header is
// read field by field as little-endian 32-bit words, as the specification
// defines it, never by casting the blob to the struct.

#include "engine/rhi/pipeline_cache_store.hpp"

#include <chrono>
#include <fstream>
#include <string_view>
#include <system_error>
#include <utility>

#include <vulkan/vulkan.h>

#include "engine/core/env.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::rhi {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] std::uint32_t read_le32(std::span<const std::byte> bytes, std::size_t offset) {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + i]))
             << (8U * i);
    }
    return v;
}

[[nodiscard]] std::string hex32(std::uint32_t v) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = digits[v & 0xFU];
        v >>= 4U;
    }
    return out;
}

[[nodiscard]] std::string hex_bytes(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4U]);
        out.push_back(digits[b & 0xFU]);
    }
    return out;
}

[[nodiscard]] bool usable_dir(const fs::path& p) { return !p.empty() && p.is_absolute(); }

[[nodiscard]] fs::path env_dir(const char* name) {
    return core::env_path(name).value_or(fs::path());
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
    std::array<std::uint8_t, 16> uuid{};
    for (std::size_t i = 0; i < uuid.size(); ++i) {
        uuid[i] = std::to_integer<std::uint8_t>(blob[16 + i]);
    }
    if (uuid != identity.uuid) {
        return fail("pipeline cache UUID " + hex_bytes(uuid) + " is not this driver's (" +
                    hex_bytes(identity.uuid) + ")");
    }
    return {};
}

PipelineCacheDirEnv PipelineCacheDirEnv::from_process() {
    PipelineCacheDirEnv env;
    env.xdg_cache_home = env_dir("XDG_CACHE_HOME");
    env.home = env_dir("HOME");
    env.local_app_data = env_dir("LOCALAPPDATA");
    return env;
}

std::expected<fs::path, core::Error> default_pipeline_cache_dir(const PipelineCacheDirEnv& env) {
#if defined(_WIN32)
    if (!usable_dir(env.local_app_data)) {
        return fail("LOCALAPPDATA is not set; set QUAT_PIPELINE_CACHE_DIR");
    }
    return env.local_app_data / "quat-3d" / "pipeline-cache";
#elif defined(__APPLE__)
    if (!usable_dir(env.home)) return fail("HOME is not set; set QUAT_PIPELINE_CACHE_DIR");
    return env.home / "Library" / "Caches" / "quat-3d" / "pipeline-cache";
#else
    if (usable_dir(env.xdg_cache_home)) {
        return env.xdg_cache_home / "quat-3d" / "pipeline-cache";
    }
    if (!usable_dir(env.home)) {
        return fail("neither XDG_CACHE_HOME nor HOME is set; set QUAT_PIPELINE_CACHE_DIR");
    }
    return env.home / ".cache" / "quat-3d" / "pipeline-cache";
#endif
}

std::string pipeline_cache_file_name(const PipelineCacheIdentity& identity) {
    return "pipelines-" + hex32(identity.vendor_id) + "-" + hex32(identity.device_id) + "-" +
           hex_bytes(identity.uuid) + ".bin";
}

std::expected<std::vector<std::byte>, core::Error>
read_pipeline_cache_file(const fs::path& path, const PipelineCacheIdentity& identity) {
    const std::string name = core::path_to_utf8(path);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        return fail(ec ? "cannot stat " + name + ": " + ec.message() : name + " does not exist");
    }
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec) return fail("cannot stat " + name + ": " + ec.message());
    if (size > k_max_pipeline_cache_bytes) {
        return fail(name + " is " + std::to_string(size) + " bytes, over the " +
                    std::to_string(k_max_pipeline_cache_bytes) + "-byte limit");
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) return fail("cannot open " + name);
    std::vector<std::byte> blob(static_cast<std::size_t>(size));
    if (!blob.empty()) {
        file.read(reinterpret_cast<char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
        if (!file || file.gcount() != static_cast<std::streamsize>(blob.size())) {
            return fail("failed reading " + name);
        }
    }
    // A file that grew after the size check is read only up to that size,
    // and validation sees exactly the bytes that were read.
    if (auto ok = validate_pipeline_cache_blob(blob, identity); !ok) {
        return fail(name + ": " + ok.error().message);
    }
    return blob;
}

std::expected<void, core::Error> write_pipeline_cache_file(const fs::path& path,
                                                           std::span<const std::byte> blob) {
    const std::string name = core::path_to_utf8(path);
    if (blob.size() > k_max_pipeline_cache_bytes) {
        return fail("not saving " + name + ": " + std::to_string(blob.size()) +
                    " bytes is over the limit");
    }
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            return fail("cannot create " + core::path_to_utf8(path.parent_path()) + ": " +
                        ec.message());
        }
    }
    // Unique per writer, so two processes saving at once never share a
    // temporary file; the last rename wins, and either file is complete.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path tmp = path;
    tmp += ".tmp-" + std::to_string(stamp);
    {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        if (!file) return fail("cannot create " + core::path_to_utf8(tmp));
        file.write(reinterpret_cast<const char*>(blob.data()),
                   static_cast<std::streamsize>(blob.size()));
        file.flush();
        if (!file) {
            file.close();
            fs::remove(tmp, ec);
            return fail("failed writing " + core::path_to_utf8(tmp));
        }
    }
    fs::rename(tmp, path, ec); // replaces an existing file (MoveFileEx on Windows)
    if (ec) {
        const std::string why = ec.message();
        fs::remove(tmp, ec);
        return fail("cannot replace " + name + ": " + why);
    }
    return {};
}

} // namespace engine::rhi
