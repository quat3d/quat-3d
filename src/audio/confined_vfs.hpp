#pragma once

// A miniaudio VFS that opens clips through core::open_confined (#385): the
// path a scene or script names is walked from the asset root, and miniaudio
// reads the handle that walk opened, never the path again. Streaming buses
// read from it on miniaudio's threads (positional reads; each file has its
// own position, so concurrent streams don't interfere).

#include <filesystem>

#include <miniaudio.h>

namespace engine::audio {

struct ConfinedVfs {
    ma_vfs_callbacks      callbacks{}; // first: miniaudio sees this struct as an ma_vfs
    std::filesystem::path root;
};

// Fills `vfs`'s callbacks; paths handed to miniaudio are then UTF-8 paths
// relative to `root`. `vfs` must not move while miniaudio uses it.
void init_confined_vfs(ConfinedVfs& vfs, std::filesystem::path root);

} // namespace engine::audio
