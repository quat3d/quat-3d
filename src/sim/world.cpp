// The fixed-tick simulation world (engine/sim/world.hpp): registration,
// command scheduling and stepping. Engine command kinds and state blocks are
// in world_engine.cpp, serialisation in world_state.cpp.

#include "engine/sim/world.hpp"

#include <algorithm>
#include <string>

#include "engine/core/xxhash64.hpp"
#include "engine/sim/bytes.hpp"

namespace engine::sim {

SimWorld::SimWorld(const SimConfig& config)
    : seed_(config.seed),
      rng_(config.seed),
      hash_ring_(std::clamp<std::uint32_t>(config.hash_history, 1U, k_max_hash_history), 0U) {
    set_tick_hz(config.tick_hz);
    register_engine();
    rehash();
    ring_start_ = 0;
}

void SimWorld::set_tick_hz(std::uint32_t hz) {
    tick_hz_ = std::clamp<std::uint32_t>(hz, 1U, k_max_tick_hz);
    dt_ = Fix32::ratio(1, tick_hz_);
}

std::expected<void, core::Error> SimWorld::registration_open(std::string_view what) const {
    if (tick_ > 0U) {
        return std::unexpected(core::make_error("sim: " + std::string(what) +
                                                " must be registered before the first tick (tick is " +
                                                std::to_string(tick_) + ")"));
    }
    return {};
}

std::expected<void, core::Error> SimWorld::register_command(std::uint16_t kind, CommandHandler h) {
    if (auto open = registration_open("command '" + h.name + "'"); !open) return open;
    if (kind == 0) return std::unexpected(core::make_error("sim: command kind 0 is reserved"));
    if (!h.apply) return std::unexpected(core::make_error("sim: command '" + h.name + "' has no apply function"));
    const auto it = std::lower_bound(kinds_.begin(), kinds_.end(), kind,
                                     [](const KindEntry& e, std::uint16_t k) { return e.kind < k; });
    if (it != kinds_.end() && it->kind == kind) {
        return std::unexpected(core::make_error("sim: command kind " + std::to_string(kind) + " ('" + h.name +
                                                "') is already registered as '" + it->handler.name + "'"));
    }
    for (const KindEntry& e : kinds_) {
        if (e.handler.name == h.name) {
            return std::unexpected(core::make_error("sim: command name '" + h.name + "' is already registered"));
        }
    }
    kinds_.insert(it, KindEntry{kind, std::move(h)});
    return {};
}

std::expected<void, core::Error> SimWorld::register_system(std::string name, SystemFn fn) {
    if (auto open = registration_open("system '" + name + "'"); !open) return open;
    if (!fn) return std::unexpected(core::make_error("sim: system '" + name + "' has no function"));
    for (const NamedSystem& s : systems_) {
        if (s.name == name) return std::unexpected(core::make_error("sim: system '" + name + "' is already registered"));
    }
    systems_.push_back(NamedSystem{std::move(name), std::move(fn)});
    return {};
}

std::expected<void, core::Error> SimWorld::register_state(std::string name, StateBlock block) {
    if (auto open = registration_open("state block '" + name + "'"); !open) return open;
    if (name.starts_with("sim.")) {
        return std::unexpected(core::make_error("sim: state block '" + name + "': the 'sim.' prefix is the engine's"));
    }
    if (auto added = add_block(std::move(name), std::move(block)); !added) return added;
    rehash(); // hash() and the history now cover the new block
    return {};
}

std::expected<void, core::Error> SimWorld::add_block(std::string name, StateBlock block) {
    if (name.empty() || name.size() > 128) {
        return std::unexpected(core::make_error("sim: state block names are 1-128 characters"));
    }
    if (!block.save || !block.load) {
        return std::unexpected(core::make_error("sim: state block '" + name + "' needs save and load functions"));
    }
    const auto it = std::lower_bound(blocks_.begin(), blocks_.end(), name,
                                     [](const NamedBlock& b, const std::string& n) { return b.name < n; });
    if (it != blocks_.end() && it->name == name) {
        return std::unexpected(core::make_error("sim: state block '" + name + "' is already registered"));
    }
    blocks_.insert(it, NamedBlock{std::move(name), std::move(block)});
    return {};
}

const CommandHandler* SimWorld::handler(std::uint16_t kind) const {
    const auto it = std::lower_bound(kinds_.begin(), kinds_.end(), kind,
                                     [](const KindEntry& e, std::uint16_t k) { return e.kind < k; });
    return it != kinds_.end() && it->kind == kind ? &it->handler : nullptr;
}

std::expected<CommandStamp, core::Error> SimWorld::submit(Command c, std::uint32_t delay) {
    if (delay == 0) return std::unexpected(core::make_error("sim: a command executes at least one tick ahead"));
    c.tick = tick_ + delay;
    c.sequence = next_sequence_[c.player];
    if (auto ok = submit_stamped(c); !ok) return std::unexpected(ok.error());
    return CommandStamp{c.tick, c.sequence};
}

std::expected<void, core::Error> SimWorld::submit_stamped(Command c, Validation validation) {
    const CommandHandler* h = handler(c.kind);
    if (h == nullptr) return std::unexpected(core::make_error("sim: unknown command kind " + std::to_string(c.kind)));
    if (c.tick <= tick_) {
        return std::unexpected(core::make_error("sim: command for tick " + std::to_string(c.tick) +
                                                " arrived at tick " + std::to_string(tick_) + " (too late)"));
    }
    // A live submitter's sequences only grow. A replayed log arrives in
    // application order, where a player's sequences may step back between
    // ticks (a changed input delay); there only an exact duplicate is wrong.
    const auto at = std::lower_bound(pending_.begin(), pending_.end(), c, command_before);
    const bool duplicate = at != pending_.end() && at->tick == c.tick && at->player == c.player && at->sequence == c.sequence;
    if (duplicate || (validation == Validation::run && c.sequence < next_sequence_[c.player])) {
        return std::unexpected(core::make_error("sim: player " + std::to_string(c.player) + " already issued sequence " +
                                                std::to_string(c.sequence)));
    }
    if (pending_.size() >= k_max_pending) return std::unexpected(core::make_error("sim: too many pending commands"));
    if (h->validate && validation == Validation::run) {
        if (auto ok = h->validate(*this, c); !ok) {
            return std::unexpected(core::make_error(h->name + ": " + ok.error().message));
        }
    }
    next_sequence_[c.player] = std::max(next_sequence_[c.player], c.sequence + 1U);
    insert_pending(std::move(c));
    return {};
}

void SimWorld::insert_pending(Command c) {
    const auto it = std::upper_bound(pending_.begin(), pending_.end(), c, command_before);
    pending_.insert(it, std::move(c));
}

void SimWorld::step() {
    ++tick_;
    // Commands for this tick sit at the front of the sorted queue.
    std::size_t n = 0;
    while (n < pending_.size() && pending_[n].tick == tick_) ++n;
    std::vector<Command> due(std::make_move_iterator(pending_.begin()),
                             std::make_move_iterator(pending_.begin() + static_cast<std::ptrdiff_t>(n)));
    pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(n));
    for (const Command& c : due) {
        if (const CommandHandler* h = handler(c.kind)) h->apply(*this, c);
        if (observer_) observer_(c);
    }
    for (const NamedSystem& s : systems_) s.fn(*this);
    rehash();
    if (step_observer_) step_observer_(*this);
}

void SimWorld::rehash() {
    scratch_.clear();
    save_into(scratch_);
    hash_ = core::xxhash64(scratch_.bytes());
    hash_ring_[tick_ % hash_ring_.size()] = hash_;
}

std::optional<std::uint64_t> SimWorld::hash_at(std::uint32_t t) const {
    if (t > tick_ || t < oldest_hashed_tick()) return std::nullopt;
    return hash_ring_[t % hash_ring_.size()];
}

std::uint32_t SimWorld::oldest_hashed_tick() const {
    const auto size = static_cast<std::uint32_t>(hash_ring_.size());
    const std::uint32_t window_start = tick_ >= size ? tick_ - size + 1U : 0U;
    return std::max(window_start, ring_start_);
}

} // namespace engine::sim
