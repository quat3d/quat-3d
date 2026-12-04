// The simulation's JSON control surface: status, stepping, hashes, record
// and replay (engine/scene/sim_api.hpp). units.* are in sim_units_api.cpp.

#include "engine/scene/sim_api.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#include "engine/core/durable_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/sim_session.hpp"
#include "engine/sim/convert.hpp"
#include "engine/version.hpp"
#include "scene/sim_api_internal.hpp"

namespace engine::scene {

using nlohmann::json;
using namespace sim_api_detail;

namespace sim_api_detail {

std::unexpected<SimApiError> fail(SimApiFailure kind, std::string message) {
    return std::unexpected(SimApiError{kind, std::move(message)});
}

std::unexpected<SimApiError> invalid(std::string message) { return fail(SimApiFailure::invalid, std::move(message)); }

std::expected<SimSession*, SimApiError> session(entt::registry& registry) {
    SimSession* s = find_sim_session(registry);
    if (s == nullptr) {
        return fail(SimApiFailure::unavailable,
                    "no simulation is running: add a sim_world component to the scene and press Play (sim.play)");
    }
    return s;
}

std::expected<void, SimApiError> finish(const core::JsonFields& f) {
    if (auto ok = f.finish(); !ok) return invalid(ok.error().message);
    return {};
}

} // namespace sim_api_detail

std::string sim_hash_hex(std::uint64_t hash) {
    char buf[19];
    std::snprintf(buf, sizeof(buf), "0x%016llx", static_cast<unsigned long long>(hash));
    return buf;
}

namespace {

json status_of(const SimSession& s) {
    const sim::SimWorld& w = s.world();
    json out{{"running", true},
             {"tick", w.tick()},
             {"tick_hz", w.tick_hz()},
             {"speed", sim::to_double(s.scheduler().speed())},
             {"paused", s.scheduler().paused()},
             {"units", w.units().size()},
             {"pending", w.pending().size()},
             {"hash", sim_hash_hex(w.hash())},
             {"seed", s.settings().seed},
             {"recording", nullptr},
             {"replay", nullptr}};
    return out;
}

} // namespace

SimApiResult sim_status(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "sim.status");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    SimSession* s = find_sim_session(registry);
    if (s == nullptr) return json{{"running", false}};
    json out = status_of(*s);
    if (s->recorder().recording()) {
        out["recording"] = json{{"ticks", s->recorder().ticks()}, {"commands", s->recorder().commands()}};
    }
    if (const auto last = s->last_replay()) {
        out["last_replay"] = json{{"tick", last->check.tick},
                                  {"end_tick", last->end_tick},
                                  {"first_mismatch_tick",
                                   last->check.first_mismatch ? json(*last->check.first_mismatch) : json(nullptr)},
                                  {"error", last->error ? json(last->error->message) : json(nullptr)}};
    } else {
        out["last_replay"] = nullptr;
    }
    if (const sim::ReplayPlayer* p = s->replay()) {
        const auto& check = p->check();
        out["replay"] = json{{"tick", check.tick},
                             {"end_tick", p->replay().end_tick()},
                             {"first_mismatch_tick", check.first_mismatch ? json(*check.first_mismatch) : json(nullptr)}};
    }
    return out;
}

SimApiResult sim_step(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "sim.step");
    std::uint32_t ticks = 1;
    f.integer("ticks", ticks, 1, 1000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    (*s)->run_ticks(registry, ticks);
    return json{{"tick", (*s)->world().tick()}, {"hash", sim_hash_hex((*s)->world().hash())}};
}

SimApiResult sim_speed(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "sim.speed");
    double factor = 0.0;
    const bool has = f.has("factor");
    f.number("factor", factor, 1.0 / 16.0, 16.0);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!has) return invalid("sim.speed.factor: required (1/16 .. 16; 1 is real time)");
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    const auto fixed = sim::fix_from_double(factor);
    if (!fixed) return invalid("sim.speed.factor: out of range");
    (*s)->scheduler().set_speed(*fixed);
    return json{{"speed", sim::to_double((*s)->scheduler().speed())}};
}

SimApiResult sim_pause(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "sim.pause");
    bool paused = true;
    const bool has = f.has("paused");
    f.boolean("paused", paused);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!has) return invalid("sim.pause.paused: required (true or false)");
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    (*s)->scheduler().set_paused(paused);
    return json{{"paused", paused}, {"tick", (*s)->world().tick()}};
}

SimApiResult sim_hash(entt::registry& registry, const json& params) {
    core::JsonFields f(params, "sim.hash");
    std::uint32_t tick = 0;
    const bool has_tick = f.has("tick");
    f.integer("tick", tick, 0, 0xFFFFFFFFLL);
    const json* range = f.raw("range");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    const sim::SimWorld& w = (*s)->world();
    if (has_tick && range != nullptr) return invalid("sim.hash: give tick or range, not both");
    std::uint32_t first = w.tick();
    std::uint32_t last = w.tick();
    if (has_tick) first = last = tick;
    if (range != nullptr) {
        std::int64_t a = 0;
        std::int64_t b = 0;
        if (!range->is_array() || range->size() != 2 || !core::JsonFields::read_int((*range)[0], a) ||
            !core::JsonFields::read_int((*range)[1], b) || a < 0 || b < a || b > 0xFFFFFFFFLL) {
            return invalid("sim.hash.range: expected [first, last] ticks with first <= last");
        }
        if (b - a >= 1000) return invalid("sim.hash.range: at most 1000 ticks per call");
        first = static_cast<std::uint32_t>(a);
        last = static_cast<std::uint32_t>(b);
    }
    json hashes = json::array();
    for (std::uint32_t t = first;; ++t) {
        const auto h = w.hash_at(t);
        if (!h) {
            return fail(SimApiFailure::not_found, "sim.hash: tick " + std::to_string(t) +
                                                      " is not in the hash history (oldest " +
                                                      std::to_string(w.oldest_hashed_tick()) + ", current " +
                                                      std::to_string(w.tick()) + ")");
        }
        hashes.push_back(json{{"tick", t}, {"hash", sim_hash_hex(*h)}});
        if (t == last) break;
    }
    return json{{"hashes", std::move(hashes)}, {"oldest_tick", w.oldest_hashed_tick()}, {"tick", w.tick()}};
}

namespace {

std::expected<std::filesystem::path, SimApiError> resolve_file(const SimPathResolver& resolve, std::string_view field,
                                                               const std::string& path) {
    if (path.empty()) return invalid(std::string(field) + ": required (a project-relative path)");
    if (!resolve) return fail(SimApiFailure::unavailable, std::string(field) + ": no project root to resolve paths in");
    auto p = resolve(path);
    if (!p) return invalid(std::string(field) + ": " + p.error().message);
    return *p;
}

std::expected<std::vector<std::byte>, SimApiError> read_bytes(const std::filesystem::path& path, std::string_view field) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return fail(SimApiFailure::not_found, std::string(field) + ": cannot read " + core::path_to_generic_utf8(path));
    if (size > sim::Replay::k_max_snapshot * 2U) return invalid(std::string(field) + ": file too large");
    std::ifstream in(path, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in.good() && !in.eof()) return fail(SimApiFailure::io, std::string(field) + ": read failed");
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

} // namespace

SimApiResult sim_record(entt::registry& registry, const json& params, const SimPathResolver& resolve) {
    core::JsonFields f(params, "sim.record");
    std::string op;
    std::string path;
    f.string("op", op, 16).string("path", path, 1024);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    SimSession& session = **s;
    if (op == "start") {
        if (!path.empty()) return invalid("sim.record.path: give the path when stopping (op: \"stop\")");
        if (session.recorder().recording()) return invalid("sim.record: already recording; stop it first");
        if (session.replay() != nullptr) return invalid("sim.record: a replay is playing");
        std::string label = "sim";
        session.recorder().start(session.world(), label, std::string(QUAT3D_VERSION_STRING));
        return json{{"recording", true}, {"tick", session.world().tick()}};
    }
    if (op == "stop") {
        if (!session.recorder().recording()) return invalid("sim.record: not recording (op: \"start\" first)");
        auto file = resolve_file(resolve, "sim.record.path", path);
        if (!file) return std::unexpected(file.error());
        const sim::Replay replay = session.recorder().stop(session.world());
        const std::vector<std::byte> bytes = sim::write_replay(replay);
        if (auto ok = core::write_file_durably(*file, bytes); !ok) {
            return fail(SimApiFailure::io, "sim.record.path: " + ok.error().message);
        }
        return json{{"path", path},
                    {"ticks", replay.ticks.size()},
                    {"commands", replay.commands.size()},
                    {"bytes", bytes.size()},
                    {"start_tick", replay.header.start_tick},
                    {"end_tick", replay.end_tick()}};
    }
    return invalid("sim.record.op: expected \"start\" or \"stop\"");
}

SimApiResult sim_replay(entt::registry& registry, const json& params, const SimPathResolver& resolve) {
    core::JsonFields f(params, "sim.replay");
    std::string path;
    std::string mode = "run";
    std::uint32_t until = 0;
    bool verify = true;
    const bool has_until = f.has("until_tick");
    f.string("path", path, 1024).string("mode", mode, 16).integer("until_tick", until, 0, 0xFFFFFFFFLL).boolean("verify", verify);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (mode != "run" && mode != "play") return invalid("sim.replay.mode: expected \"run\" or \"play\"");
    auto s = session(registry);
    if (!s) return std::unexpected(s.error());
    SimSession& session = **s;
    if (session.recorder().recording()) return invalid("sim.replay: stop the recording first (sim.record)");
    auto file = resolve_file(resolve, "sim.replay.path", path);
    if (!file) return std::unexpected(file.error());
    auto bytes = read_bytes(*file, "sim.replay.path");
    if (!bytes) return std::unexpected(bytes.error());
    auto replay = sim::parse_replay(*bytes);
    if (!replay) return invalid("sim.replay.path: " + replay.error().message);
    const std::uint32_t start = replay->header.start_tick;
    const std::uint32_t end = replay->end_tick();
    if (auto ok = session.begin_replay(registry, std::move(*replay)); !ok) {
        return invalid("sim.replay.path: " + ok.error().message);
    }
    if (mode == "play") {
        return json{{"playing", true}, {"start_tick", start}, {"end_tick", end}};
    }
    auto check = session.run_replay(registry, has_until ? std::optional<std::uint32_t>(until) : std::nullopt, verify);
    session.end_replay();
    if (!check) return invalid("sim.replay: " + check.error().message);
    json out{{"ok", !check->first_mismatch.has_value()},
             {"tick", check->tick},
             {"start_tick", start},
             {"end_tick", end},
             {"first_mismatch_tick", nullptr}};
    if (check->first_mismatch) {
        out["first_mismatch_tick"] = *check->first_mismatch;
        out["expected"] = sim_hash_hex(check->expected);
        out["actual"] = sim_hash_hex(check->actual);
    }
    return out;
}

} // namespace engine::scene
