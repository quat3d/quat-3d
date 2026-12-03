// miniaudio VFS over core::open_confined; see confined_vfs.hpp.

#include "confined_vfs.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <utility>

#include "engine/core/confined_file.hpp"

namespace engine::audio {

namespace {

using core::ConfinedFile;

[[nodiscard]] ConfinedVfs& self(ma_vfs* vfs) { return *static_cast<ConfinedVfs*>(vfs); }
[[nodiscard]] ConfinedFile& file_of(ma_vfs_file file) { return *static_cast<ConfinedFile*>(file); }

[[nodiscard]] ma_result to_ma(core::ConfinedError::Kind kind) {
    using Kind = core::ConfinedError::Kind;
    switch (kind) {
    case Kind::not_found:
        return MA_DOES_NOT_EXIST;
    case Kind::invalid:
        return MA_INVALID_ARGS;
    case Kind::escapes:
    case Kind::not_regular:
        return MA_ACCESS_DENIED;
    case Kind::too_large:
        return MA_TOO_BIG;
    case Kind::io:
        break;
    }
    return MA_IO_ERROR;
}

ma_result on_open(ma_vfs* vfs, const char* path, ma_uint32 mode, ma_vfs_file* out) {
    if (out == nullptr || path == nullptr) return MA_INVALID_ARGS;
    *out = nullptr;
    if ((mode & MA_OPEN_MODE_WRITE) != 0) return MA_ACCESS_DENIED; // clips are only read
    auto opened = core::open_confined(self(vfs).root, path);
    if (!opened) return to_ma(opened.error().kind);
    // Owned by miniaudio until on_close hands it back.
    *out = std::make_unique<ConfinedFile>(std::move(*opened)).release();
    return MA_SUCCESS;
}

ma_result on_open_w(ma_vfs*, const wchar_t*, ma_uint32, ma_vfs_file*) {
    return MA_NOT_IMPLEMENTED; // the engine only passes UTF-8 paths
}

ma_result on_close(ma_vfs*, ma_vfs_file file) {
    std::unique_ptr<ConfinedFile> owned(static_cast<ConfinedFile*>(file));
    return MA_SUCCESS;
}

ma_result on_read(ma_vfs*, ma_vfs_file file, void* dst, std::size_t bytes, std::size_t* read) {
    if (read != nullptr) *read = 0;
    std::size_t total = 0;
    auto*       out = static_cast<std::byte*>(dst);
    while (total < bytes) {
        auto n = file_of(file).read(std::span<std::byte>(out + total, bytes - total));
        if (!n) return MA_IO_ERROR;
        if (*n == 0) break;
        total += *n;
    }
    if (read != nullptr) *read = total;
    return total == 0 && bytes > 0 ? MA_AT_END : MA_SUCCESS;
}

ma_result on_write(ma_vfs*, ma_vfs_file, const void*, std::size_t, std::size_t*) {
    return MA_ACCESS_DENIED;
}

ma_result on_seek(ma_vfs*, ma_vfs_file file, ma_int64 offset, ma_seek_origin origin) {
    ConfinedFile& f = file_of(file);
    ma_int64      base = 0;
    if (origin == ma_seek_origin_current) base = static_cast<ma_int64>(f.tell());
    if (origin == ma_seek_origin_end) base = static_cast<ma_int64>(f.size());
    if ((offset > 0 && base > std::numeric_limits<ma_int64>::max() - offset) || base + offset < 0) {
        return MA_INVALID_ARGS;
    }
    f.seek(static_cast<std::uint64_t>(base + offset));
    return MA_SUCCESS;
}

ma_result on_tell(ma_vfs*, ma_vfs_file file, ma_int64* cursor) {
    if (cursor == nullptr) return MA_INVALID_ARGS;
    *cursor = static_cast<ma_int64>(file_of(file).tell());
    return MA_SUCCESS;
}

ma_result on_info(ma_vfs*, ma_vfs_file file, ma_file_info* info) {
    if (info == nullptr) return MA_INVALID_ARGS;
    info->sizeInBytes = file_of(file).size();
    return MA_SUCCESS;
}

} // namespace

void init_confined_vfs(ConfinedVfs& vfs, std::filesystem::path root) {
    vfs.callbacks.onOpen = &on_open;
    vfs.callbacks.onOpenW = &on_open_w;
    vfs.callbacks.onClose = &on_close;
    vfs.callbacks.onRead = &on_read;
    vfs.callbacks.onWrite = &on_write;
    vfs.callbacks.onSeek = &on_seek;
    vfs.callbacks.onTell = &on_tell;
    vfs.callbacks.onInfo = &on_info;
    vfs.root = std::move(root);
}

} // namespace engine::audio
