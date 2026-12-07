#include "engine/asset_db/cook_jobs.hpp"

#include <algorithm>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "engine/asset_db/cook_stamp.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "engine/core/child_process.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::asset_db {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t k_max_running = 4;
constexpr std::size_t k_keep_finished = 16;
constexpr std::size_t k_output_tail = 2000;
constexpr auto        k_cook_timeout = std::chrono::minutes(30);

enum class State : std::uint8_t { running, done, failed, cancelled };

[[nodiscard]] std::string_view state_text(State s) {
    switch (s) {
    case State::running: return "running";
    case State::done: return "done";
    case State::failed: return "failed";
    case State::cancelled: return "cancelled";
    }
    return "failed";
}

[[nodiscard]] fs::path find_quat_cook() {
    if (const char* env = std::getenv("QUAT_COOK"); env != nullptr && *env != '\0') return core::path_from_utf8(env);
#if defined(_WIN32)
    constexpr const char* k_name = "quat-cook.exe";
#else
    constexpr const char* k_name = "quat-cook";
#endif
    if (const auto self = core::current_executable_path()) {
        std::error_code ec;
        const fs::path  sibling = self->parent_path() / k_name;
        if (fs::is_regular_file(sibling, ec)) return sibling;
    }
    return core::find_on_path("quat-cook").value_or(fs::path{});
}

} // namespace

struct CookJobs::Impl {
    struct Job {
        std::string                          id;
        std::string                          path;
        State                                state = State::running;
        std::string                          error;
        std::string                          output;
        std::thread                          worker;
        core::ProcessCanceller               canceller;
        bool                                 cancel_requested = false;
    };

    mutable std::mutex           mutex;
    mutable std::condition_variable changed;
    std::deque<std::unique_ptr<Job>> jobs; // oldest first
    std::uint64_t                next = 1;

    [[nodiscard]] json describe(const Job& j) const {
        json out{{"id", j.id}, {"path", j.path}, {"state", std::string(state_text(j.state))}};
        if (!j.error.empty()) out["error"] = j.error;
        if (!j.output.empty()) out["output"] = j.output;
        return out;
    }
    [[nodiscard]] Job* find(std::string_view id) const {
        for (const auto& j : jobs) {
            if (j->id == id) return j.get();
        }
        return nullptr;
    }
    // Drops the oldest finished jobs beyond the limit. Call with the lock held.
    void trim(std::vector<std::thread>& to_join) {
        std::size_t finished = 0;
        for (const auto& j : jobs) finished += j->state != State::running ? 1 : 0;
        for (auto it = jobs.begin(); it != jobs.end() && finished > k_keep_finished;) {
            if ((*it)->state != State::running) {
                if ((*it)->worker.joinable()) to_join.push_back(std::move((*it)->worker));
                it = jobs.erase(it);
                --finished;
            } else {
                ++it;
            }
        }
    }
};

CookJobs::CookJobs() : impl_(std::make_unique<Impl>()) {}

CookJobs::~CookJobs() {
    std::vector<std::thread> workers;
    {
        const std::scoped_lock lock(impl_->mutex);
        for (auto& j : impl_->jobs) {
            j->canceller.cancel();
            if (j->worker.joinable()) workers.push_back(std::move(j->worker));
        }
    }
    for (std::thread& t : workers) t.join();
}

CookJobs& CookJobs::instance() {
    static CookJobs jobs;
    return jobs;
}

std::expected<std::string, core::Error> CookJobs::start(const fs::path& project_root, std::string_view asset_path,
                                                        const fs::path& quat_cook) {
    const auto normal = normalize_asset_path(asset_path);
    if (!normal) return std::unexpected(core::Error{"path: " + normal.error()});
    const fs::path exe = quat_cook.empty() ? find_quat_cook() : quat_cook;
    if (exe.empty()) {
        return std::unexpected(core::Error{"quat-cook not found: set QUAT_COOK, or install it beside the engine or on PATH"});
    }
    const fs::path source = project_root / core::path_from_utf8(*normal);
    const fs::path out = cooked_path(project_root, *normal);
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    if (ec) return std::unexpected(core::Error{"cannot create '" + core::path_to_utf8(out.parent_path()) + "': " + ec.message()});
    const std::vector<std::string> args{core::path_to_utf8(source), core::path_to_utf8(out), "--project",
                                        core::path_to_utf8(project_root), "--stamp"};

    std::vector<std::thread> to_join;
    std::string              id;
    {
        const std::scoped_lock lock(impl_->mutex);
        std::size_t            running = 0;
        for (const auto& j : impl_->jobs) {
            running += j->state == State::running ? 1 : 0;
            if (j->state == State::running && j->path == *normal) {
                return std::unexpected(core::Error{"'" + *normal + "' is already being cooked (job " + j->id + ")"});
            }
        }
        if (running >= k_max_running) {
            return std::unexpected(core::Error{"too many cooks running (" + std::to_string(k_max_running) + "); wait for one"});
        }
        impl_->trim(to_join);
        auto job = std::make_unique<Impl::Job>();
        job->id = "cook-" + std::to_string(impl_->next++);
        job->path = *normal;
        id = job->id;
        Impl::Job* raw = job.get();
        impl_->jobs.push_back(std::move(job));
        Impl* impl = impl_.get();
        raw->worker = std::thread([impl, raw, exe, args] {
            core::ProcessOptions opts;
            opts.timeout = k_cook_timeout;
            opts.canceller = &raw->canceller;
            auto result = core::run_process(exe, std::span<const std::string>(args), opts);
            const std::scoped_lock done(impl->mutex);
            const auto             tail = [](std::string text) {
                if (text.size() > k_output_tail) text = text.substr(text.size() - k_output_tail);
                return text;
            };
            if (result && result->succeeded()) { // a cancel that came too late: the cook finished, keep its result
                raw->output = tail(result->output);
                raw->state = State::done;
            } else if (raw->cancel_requested) {
                raw->state = State::cancelled;
            } else if (!result) {
                raw->state = State::failed;
                raw->error = result.error().message;
            } else {
                raw->output = tail(result->output);
                raw->state = State::failed;
                raw->error = "quat-cook exited with code " + std::to_string(result->exit_code);
            }
            impl->changed.notify_all();
        });
    }
    for (std::thread& t : to_join) t.join();
    return id;
}

json CookJobs::status(std::string_view id) const {
    const std::scoped_lock lock(impl_->mutex);
    const Impl::Job*       j = impl_->find(id);
    return j != nullptr ? impl_->describe(*j) : json(nullptr);
}

json CookJobs::list() const {
    const std::scoped_lock lock(impl_->mutex);
    json                   out = json::array();
    for (auto it = impl_->jobs.rbegin(); it != impl_->jobs.rend(); ++it) out.push_back(impl_->describe(**it));
    return json{{"jobs", std::move(out)}};
}

bool CookJobs::cancel(std::string_view id) {
    const std::scoped_lock lock(impl_->mutex);
    Impl::Job*             j = impl_->find(id);
    if (j == nullptr || j->state != State::running) return false;
    j->cancel_requested = true;
    j->canceller.cancel();
    return true;
}

bool CookJobs::wait(std::string_view id, std::chrono::milliseconds timeout) const {
    std::unique_lock lock(impl_->mutex);
    return impl_->changed.wait_for(lock, timeout, [&] {
        const Impl::Job* j = impl_->find(id);
        return j == nullptr || j->state != State::running;
    });
}

} // namespace engine::asset_db
