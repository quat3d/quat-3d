#pragma once

// Canonical binary encoding for simulation state and commands (ROADMAP
// G21.0, docs/design/rts.md §9.3–9.4): explicit little-endian integers, so
// the bytes (and the state hash over them) do not depend on the host. The
// reader is bounds-checked and never trusts lengths: replay files and
// remote requests are untrusted.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/sim/angle.hpp"
#include "engine/sim/fixed.hpp"
#include "engine/sim/sim_id.hpp"

namespace engine::sim {

class ByteWriter {
public:
    void u8(std::uint8_t v) { bytes_.push_back(static_cast<std::byte>(v)); }
    void u16(std::uint16_t v) { put(v, 2); }
    void u32(std::uint32_t v) { put(v, 4); }
    void u64(std::uint64_t v) { put(v, 8); }
    void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }
    void fix(Fix32 v) { i32(v.raw()); }
    void vec(FixVec2 v) {
        fix(v.x);
        fix(v.y);
    }
    void angle(Angle16 a) { u16(a.raw()); }
    void id(SimId v) { u32(v.value); }
    // A u32 byte length, then the bytes.
    void str(std::string_view s);
    void raw(std::span<const std::byte> data) { bytes_.insert(bytes_.end(), data.begin(), data.end()); }
    // Overwrites 4 bytes at `at` (a length reserved earlier).
    void patch_u32(std::size_t at, std::uint32_t v);

    [[nodiscard]] std::size_t size() const { return bytes_.size(); }
    [[nodiscard]] std::span<const std::byte> bytes() const { return bytes_; }
    [[nodiscard]] std::vector<std::byte> take() { return std::move(bytes_); }
    void clear() { bytes_.clear(); }

private:
    void put(std::uint64_t v, int n) {
        for (int k = 0; k < n; ++k) bytes_.push_back(static_cast<std::byte>((v >> (8 * k)) & 0xFFU));
    }
    std::vector<std::byte> bytes_;
};

// Reads what ByteWriter wrote. A read past the end returns zero and marks
// the reader failed; callers check ok() once after a group of reads.
class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data) : data_(data) {}

    [[nodiscard]] std::uint8_t u8() { return static_cast<std::uint8_t>(get(1)); }
    [[nodiscard]] std::uint16_t u16() { return static_cast<std::uint16_t>(get(2)); }
    [[nodiscard]] std::uint32_t u32() { return static_cast<std::uint32_t>(get(4)); }
    [[nodiscard]] std::uint64_t u64() { return get(8); }
    [[nodiscard]] std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
    [[nodiscard]] Fix32 fix() { return Fix32::from_raw(i32()); }
    [[nodiscard]] FixVec2 vec() {
        const Fix32 x = fix();
        const Fix32 y = fix();
        return {x, y};
    }
    [[nodiscard]] Angle16 angle() { return Angle16::from_raw(u16()); }
    [[nodiscard]] SimId id() { return SimId{u32()}; }
    // A string of at most max_len bytes; longer marks the reader failed.
    [[nodiscard]] std::string str(std::size_t max_len = 4096);
    // The next n bytes (empty and failed when fewer remain).
    [[nodiscard]] std::span<const std::byte> take(std::size_t n);

    [[nodiscard]] bool ok() const { return ok_; }
    [[nodiscard]] std::size_t remaining() const { return data_.size() - pos_; }
    [[nodiscard]] bool at_end() const { return pos_ == data_.size(); }
    [[nodiscard]] std::size_t position() const { return pos_; }
    void fail() { ok_ = false; }

private:
    [[nodiscard]] std::uint64_t get(std::size_t n);

    std::span<const std::byte> data_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace engine::sim
