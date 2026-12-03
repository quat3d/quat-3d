// Canonical serialisation of the simulation state (engine/sim/world.hpp).
//
// Layout (little-endian): u32 magic "QSIM", u16 version, u32 block count,
// then each block in name order: string name, u32 byte length, bytes.

#include <algorithm>
#include <cassert>
#include <string>
#include <utility>

#include "engine/sim/bytes.hpp"
#include "engine/sim/world.hpp"

namespace engine::sim {

namespace {
constexpr std::uint32_t k_magic = 0x4D495351U; // "QSIM"
constexpr std::uint16_t k_version = 1;
constexpr std::size_t k_max_blocks = 1024;
} // namespace

std::vector<std::byte> SimWorld::save() const {
    ByteWriter w;
    save_into(w);
    return w.take();
}

void SimWorld::save_into(ByteWriter& w) const {
    w.u32(k_magic);
    w.u16(k_version);
    w.u32(static_cast<std::uint32_t>(blocks_.size()));
    for (const NamedBlock& b : blocks_) {
        w.str(b.name);
        const std::size_t at = w.size();
        w.u32(0U);
        b.block.save(*this, w);
        w.patch_u32(at, static_cast<std::uint32_t>(w.size() - at - 4U));
    }
}

std::expected<void, core::Error> SimWorld::load(std::span<const std::byte> bytes) {
    // All or nothing: blocks load in place (game blocks write game state),
    // so keep the current state and put it back when anything is refused.
    const std::vector<std::byte> backup = save();
    auto loaded = load_blocks(bytes);
    if (loaded) loaded = check_consistent();
    if (!loaded) {
        [[maybe_unused]] const auto restored = load_blocks(backup);
        assert(restored.has_value() && "a saved state always loads back");
        return loaded;
    }
    pending_.clear();
    next_sequence_ = {};
    ring_start_ = tick_;
    rehash();
    return {};
}

std::expected<void, core::Error> SimWorld::check_consistent() const {
    if (!units_.empty() && !(units_.id.back().value < next_id_)) {
        return std::unexpected(core::make_error("sim state: unit " + std::to_string(units_.id.back().value) +
                                                " is not below next_id " + std::to_string(next_id_)));
    }
    for (std::size_t i = 0; i < units_.size(); ++i) {
        const std::string unit = "sim state: unit " + std::to_string(units_.id[i].value);
        if (units_.def[i] >= defs_.size()) {
            return std::unexpected(core::make_error(unit + " has def index " + std::to_string(units_.def[i]) + " of " +
                                                    std::to_string(defs_.size())));
        }
        if (!in_world(units_.pos[i])) return std::unexpected(core::make_error(unit + " is outside the world"));
        if (units_.radius[i] <= Fix32::zero()) return std::unexpected(core::make_error(unit + " has a radius <= 0"));
    }
    return {};
}

std::expected<void, core::Error> SimWorld::load_blocks(std::span<const std::byte> bytes) {
    ByteReader r(bytes);
    const std::uint32_t magic = r.u32();
    const std::uint16_t version = r.u16();
    const std::uint32_t count = r.u32();
    if (!r.ok() || magic != k_magic) return std::unexpected(core::make_error("sim state: not a QSIM state"));
    if (version != k_version) {
        return std::unexpected(core::make_error("sim state: unsupported version " + std::to_string(version)));
    }
    if (count > k_max_blocks) return std::unexpected(core::make_error("sim state: too many blocks"));
    std::vector<std::pair<std::string, std::span<const std::byte>>> found;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::string name = r.str(128);
        const std::uint32_t len = r.u32();
        const auto data = r.take(len);
        if (!r.ok()) return std::unexpected(core::make_error("sim state: truncated block " + std::to_string(i)));
        found.emplace_back(std::move(name), data);
    }
    if (!r.at_end()) return std::unexpected(core::make_error("sim state: trailing bytes"));
    for (std::size_t i = 1; i < found.size(); ++i) {
        if (!(found[i - 1].first < found[i].first)) {
            return std::unexpected(core::make_error("sim state: blocks out of order at '" + found[i].first + "'"));
        }
    }
    // Both lists are sorted: name the first block one side lacks.
    for (const NamedBlock& b : blocks_) {
        const bool present = std::any_of(found.begin(), found.end(), [&](const auto& f) { return f.first == b.name; });
        if (!present) return std::unexpected(core::make_error("sim state: missing block '" + b.name + "'"));
    }
    if (found.size() != blocks_.size()) {
        for (const auto& f : found) {
            const bool known =
                std::any_of(blocks_.begin(), blocks_.end(), [&](const NamedBlock& b) { return b.name == f.first; });
            if (!known) return std::unexpected(core::make_error("sim state: unexpected block '" + f.first + "'"));
        }
    }
    for (std::size_t i = 0; i < blocks_.size(); ++i) {
        ByteReader block(found[i].second);
        if (!blocks_[i].block.load(*this, block) || !block.ok() || !block.at_end()) {
            return std::unexpected(core::make_error("sim state: malformed block '" + blocks_[i].name + "'"));
        }
    }
    return {};
}

std::optional<std::uint32_t> SimWorld::tick_of(std::span<const std::byte> state) {
    ByteReader r(state);
    const std::uint32_t magic = r.u32();
    const std::uint16_t version = r.u16();
    const std::uint32_t count = r.u32();
    if (!r.ok() || magic != k_magic || version != k_version || count > k_max_blocks) return std::nullopt;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::string name = r.str(128);
        const auto data = r.take(r.u32());
        if (!r.ok()) return std::nullopt;
        if (name == "sim.core") {
            ByteReader core(data);
            const std::uint32_t tick = core.u32();
            return core.ok() ? std::optional<std::uint32_t>(tick) : std::nullopt;
        }
    }
    return std::nullopt;
}

void SimWorld::save_core(ByteWriter& w) const {
    w.u32(tick_);
    w.u32(tick_hz_);
    w.u64(rng_.state());
    w.u64(rng_.increment());
    w.u32(next_id_);
}

bool SimWorld::load_core(ByteReader& r) {
    const std::uint32_t tick = r.u32();
    const std::uint32_t hz = r.u32();
    const std::uint64_t state = r.u64();
    const std::uint64_t inc = r.u64();
    const std::uint32_t next = r.u32();
    if (!r.ok() || hz == 0U || hz > k_max_tick_hz || next == 0U) return false;
    tick_ = tick;
    set_tick_hz(hz);
    rng_ = SimRng::from_state(state, inc);
    next_id_ = next;
    return true;
}

std::vector<std::byte> SimWorld::save_pending() const {
    ByteWriter w;
    std::uint32_t players = 0;
    for (const std::uint32_t s : next_sequence_) players += s != 0U ? 1U : 0U;
    w.u32(players);
    for (std::size_t p = 0; p < next_sequence_.size(); ++p) {
        if (next_sequence_[p] == 0U) continue;
        w.u8(static_cast<std::uint8_t>(p));
        w.u32(next_sequence_[p]);
    }
    w.u32(static_cast<std::uint32_t>(pending_.size()));
    for (const Command& c : pending_) encode(w, c);
    return w.take();
}

std::expected<void, core::Error> SimWorld::load_pending(std::span<const std::byte> bytes) {
    ByteReader r(bytes);
    const std::uint32_t players = r.u32();
    if (!r.ok() || players > next_sequence_.size()) return std::unexpected(core::make_error("pending: malformed counters"));
    std::array<std::uint32_t, 256> sequences{};
    for (std::uint32_t i = 0; i < players; ++i) {
        const std::uint8_t p = r.u8();
        const std::uint32_t next = r.u32();
        if (!r.ok() || next == 0U || sequences[p] != 0U) {
            return std::unexpected(core::make_error("pending: player " + std::to_string(p) +
                                                    "'s counter is zero or listed twice"));
        }
        sequences[p] = next;
    }
    const std::uint32_t n = r.u32();
    if (!r.ok() || n > k_max_pending) return std::unexpected(core::make_error("pending: malformed queue"));
    std::vector<Command> pending;
    pending.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        auto c = decode_command(r);
        if (!c) return std::unexpected(core::make_error("pending: " + c.error().message));
        if (!pending.empty() && !command_before(pending.back(), *c)) {
            return std::unexpected(core::make_error("pending: commands out of order"));
        }
        if (c->tick <= tick_ || handler(c->kind) == nullptr) {
            return std::unexpected(core::make_error("pending: a command is stale or of an unknown kind"));
        }
        if (c->sequence >= sequences[c->player]) {
            return std::unexpected(core::make_error("pending: player " + std::to_string(c->player) + "'s sequence " +
                                                    std::to_string(c->sequence) + " is not below its counter"));
        }
        pending.push_back(std::move(*c));
    }
    if (!r.at_end()) return std::unexpected(core::make_error("pending: trailing bytes"));
    next_sequence_ = sequences;
    pending_ = std::move(pending);
    return {};
}

} // namespace engine::sim
