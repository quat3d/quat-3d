// On-disk VkPipelineCache files: where they live, reading and writing them —
// see include/engine/rhi/pipeline_cache_store.hpp. The envelope and header
// checks are in pipeline_cache_envelope.cpp.

#include "engine/rhi/pipeline_cache_store.hpp"

#include <chrono>
#include <fstream>
#include <system_error>
#include <utility>

#include "engine/core/durable_file.hpp"
#include "engine/core/env.hpp"
#include "engine/core/utf8_path.hpp"
#include "pipeline_cache_bytes.hpp"

namespace engine::rhi {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] bool usable_dir(const fs::path& p) { return !p.empty() && p.is_absolute(); }

[[nodiscard]] fs::path env_dir(const char* name) {
    return core::env_path(name).value_or(fs::path());
}

} // namespace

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
    return "pipelines-" + detail::hex32(identity.vendor_id) + "-" +
           detail::hex32(identity.device_id) + "-" + detail::hex_bytes(identity.uuid) + ".bin";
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
    if (size > k_max_pipeline_cache_bytes + k_pipeline_cache_envelope_bytes) {
        return fail(name + " is " + std::to_string(size) + " bytes, over the " +
                    std::to_string(k_max_pipeline_cache_bytes) + "-byte limit");
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) return fail("cannot open " + name);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        file.read(reinterpret_cast<char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size())) {
            return fail("failed reading " + name);
        }
    }
    // A file that grew after the size check is read only up to that size,
    // and the checks see exactly the bytes that were read (a grown file then
    // fails the payload size check).
    auto payload = decode_pipeline_cache_file(bytes, identity);
    if (!payload) return fail(name + ": " + payload.error().message);
    return std::vector<std::byte>(payload->begin(), payload->end());
}

std::expected<void, core::Error> write_pipeline_cache_file(const fs::path& path,
                                                           std::span<const std::byte> payload,
                                                           const PipelineCacheIdentity& identity) {
    const std::string name = core::path_to_utf8(path);
    if (auto ok = validate_pipeline_cache_blob(payload, identity); !ok) {
        return fail("not saving " + name + ": " + ok.error().message);
    }
    return core::write_file_durably(path, encode_pipeline_cache_file(payload, identity));
}

std::size_t remove_stale_pipeline_cache_temps(const fs::path& path) {
    // Far longer than any write takes; a younger file may be another
    // process's write in progress.
    return core::remove_stale_temp_files(path, std::chrono::minutes(10));
}

} // namespace engine::rhi
