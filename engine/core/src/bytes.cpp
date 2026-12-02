#include "ld/core/bytes.hpp"

#include <cstring>

namespace ld::core {
namespace {

std::uint32_t crcTableEntry(std::uint32_t index) noexcept {
    std::uint32_t c = index;
    for (int k = 0; k < 8; ++k) {
        c = (c & 1u) != 0u ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
    }
    return c;
}

struct CrcTable {
    std::uint32_t entry[256]{};
    CrcTable() noexcept {
        for (std::uint32_t i = 0; i < 256u; ++i) {
            entry[i] = crcTableEntry(i);
        }
    }
};

const CrcTable& crcTable() noexcept {
    static const CrcTable table;
    return table;
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    const CrcTable& t = crcTable();
    for (std::size_t i = 0; i < size; ++i) {
        crc = t.entry[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8u);
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t crc32(const std::vector<std::uint8_t>& data) noexcept {
    return crc32(data.data(), data.size());
}

// --- ByteWriter ------------------------------------------------------------

void ByteWriter::u8(std::uint8_t v) { buf_.push_back(v); }

void ByteWriter::u16(std::uint16_t v) {
    buf_.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    buf_.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void ByteWriter::u32(std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        buf_.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu));
    }
}

void ByteWriter::u64(std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        buf_.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu));
    }
}

void ByteWriter::f32(float v) {
    std::uint32_t bits = 0;
    static_assert(sizeof(float) == sizeof(std::uint32_t), "float must be 32-bit");
    std::memcpy(&bits, &v, sizeof(bits));
    u32(bits);
}

void ByteWriter::bytes(const std::vector<std::uint8_t>& v) {
    u32(static_cast<std::uint32_t>(v.size()));
    buf_.insert(buf_.end(), v.begin(), v.end());
}

void ByteWriter::str(const std::string& v) {
    u32(static_cast<std::uint32_t>(v.size()));
    buf_.insert(buf_.end(), v.begin(), v.end());
}

// --- ByteReader ------------------------------------------------------------

ByteReader::ByteReader(const std::uint8_t* data, std::size_t size) noexcept
    : data_(data), size_(size) {}

bool ByteReader::need(std::size_t n) noexcept {
    if (!ok_ || size_ - pos_ < n) {
        ok_ = false;
        return false;
    }
    return true;
}

bool ByteReader::u8(std::uint8_t& out) noexcept {
    if (!need(1)) return false;
    out = data_[pos_++];
    return true;
}

bool ByteReader::u16(std::uint16_t& out) noexcept {
    if (!need(2)) return false;
    out = static_cast<std::uint16_t>(data_[pos_]) |
          static_cast<std::uint16_t>(static_cast<std::uint16_t>(data_[pos_ + 1]) << 8u);
    pos_ += 2;
    return true;
}

bool ByteReader::u32(std::uint32_t& out) noexcept {
    if (!need(4)) return false;
    out = 0;
    for (int i = 0; i < 4; ++i) {
        out |= static_cast<std::uint32_t>(data_[pos_ + static_cast<std::size_t>(i)]) << (8 * i);
    }
    pos_ += 4;
    return true;
}

bool ByteReader::u64(std::uint64_t& out) noexcept {
    if (!need(8)) return false;
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<std::uint64_t>(data_[pos_ + static_cast<std::size_t>(i)]) << (8 * i);
    }
    pos_ += 8;
    return true;
}

bool ByteReader::f32(float& out) noexcept {
    std::uint32_t bits = 0;
    if (!u32(bits)) return false;
    std::memcpy(&out, &bits, sizeof(out));
    return true;
}

bool ByteReader::bytes(std::vector<std::uint8_t>& out) noexcept {
    std::uint32_t n = 0;
    if (!u32(n)) return false;
    if (!need(n)) return false;
    out.assign(data_ + pos_, data_ + pos_ + n);
    pos_ += n;
    return true;
}

bool ByteReader::str(std::string& out) noexcept {
    std::uint32_t n = 0;
    if (!u32(n)) return false;
    if (!need(n)) return false;
    out.assign(reinterpret_cast<const char*>(data_ + pos_), n);
    pos_ += n;
    return true;
}

}  // namespace ld::core
