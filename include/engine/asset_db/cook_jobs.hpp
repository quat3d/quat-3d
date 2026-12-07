#pragma once

// Background re-cooks of models (ROADMAP E2.4): `asset.set_import {recook: true}`
// starts one, `asset.cook_job` reports on it. A job runs quat-cook as a child
// process (found by QUAT_COOK, beside the running executable, or on PATH) with
// the asset's `.meta` settings, writing <project>/cooked/<path> and its stamp,
// so the frame never waits for it (the same shape as rts.map.bake{async}).
// The process-wide table keeps the last 16 finished jobs.

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::asset_db {

class CookJobs {
public:
    static CookJobs& instance();
    ~CookJobs();
    CookJobs(const CookJobs&) = delete;
    CookJobs& operator=(const CookJobs&) = delete;

    // Starts a re-cook of the model at `asset_path` (project-relative, checked)
    // and returns its job id. Fails when quat-cook cannot be found or four jobs
    // already run. `quat_cook` overrides the lookup (tests).
    [[nodiscard]] std::expected<std::string, core::Error>
    start(const std::filesystem::path& project_root, std::string_view asset_path,
          const std::filesystem::path& quat_cook = {});

    // {id, path, state: running | done | failed | cancelled, error?, output?}
    // or null for an unknown id.
    [[nodiscard]] nlohmann::json status(std::string_view id) const;
    // {jobs: [status...]}, newest first.
    [[nodiscard]] nlohmann::json list() const;
    // Stops a running job; false for an unknown or finished one.
    bool cancel(std::string_view id);
    // Waits for the job to leave `running` (tests and shutdown); true if it did in time.
    bool wait(std::string_view id, std::chrono::milliseconds timeout) const;

private:
    CookJobs();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::asset_db
