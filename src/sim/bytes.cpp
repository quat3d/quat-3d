// Little-endian state and command encoding (engine/sim/bytes.hpp).

#include "engine/sim/bytes.hpp"

namespace engine::sim {

void ByteWriter::str(std::string_view s) {
    u32(static_cast<std::uint32_t>(s.size()));
    for (const char c : s) bytes_.push_back(static_cast<std::byte>(c));
}

void ByteWriter::patch_u32(std::size_t at, std::uint32_t v) {
    for (std::size_t k = 0; k < 4U; ++k) bytes_[at + k] = static_cast<std::byte>((v >> (8U * k)) & 0xFFU);
}

std::uint64_t ByteReader::get(std::size_t n) {
    if (!ok_ || remaining() < n) {
        ok_ = false;
        return 0U;
    }
    std::uint64_t v = 0U;
    for (std::size_t k = 0; k < n; ++k) v |= static_cast<std::uint64_t>(data_[pos_ + k]) << (8U * k);
    pos_ += n;
    return v;
}

std::string ByteReader::str(std::size_t max_len) {
    const std::uint32_t n = u32();
    if (!ok_ || n > max_len || n > remaining()) {
        ok_ = false;
        return {};
    }
    std::string out(n, '\0');
    for (std::size_t k = 0; k < n; ++k) out[k] = static_cast<char>(data_[pos_ + k]);
    pos_ += n;
    return out;
}

std::span<const std::byte> ByteReader::take(std::size_t n) {
    if (!ok_ || remaining() < n) {
        ok_ = false;
        return {};
    }
    const auto out = data_.subspan(pos_, n);
    pos_ += n;
    return out;
}

} // namespace engine::sim
