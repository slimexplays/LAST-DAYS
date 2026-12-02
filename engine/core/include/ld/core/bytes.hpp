#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ld::core {

/// CRC-32 (IEEE 802.3, reflected, polynomial 0xEDB88320).
///
/// Hand-written rather than pulled from a library so the save format has zero
/// third-party dependency and can never change underneath a stored save file.
[[nodiscard]] std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept;
[[nodiscard]] std::uint32_t crc32(const std::vector<std::uint8_t>& data) noexcept;

/// Minimal byte serialiser. Little-endian, intentionally explicit so the save
/// format is stable across compilers and ABIs (arm64, x86_64, host).
class ByteWriter {
public:
    void u8(std::uint8_t v);
    void u16(std::uint16_t v);
    void u32(std::uint32_t v);
    void u64(std::uint64_t v);
    void f32(float v);  ///< bit-cast, not text — deterministic
    void bytes(const std::vector<std::uint8_t>& v);
    void str(const std::string& v);

    [[nodiscard]] const std::vector<std::uint8_t>& buffer() const noexcept { return buf_; }
    [[nodiscard]] std::vector<std::uint8_t> take() noexcept { return std::move(buf_); }
    [[nodiscard]] std::size_t size() const noexcept { return buf_.size(); }

private:
    std::vector<std::uint8_t> buf_;
};

/// Bounds-checked reader. Every read validates remaining capacity, so a
/// truncated or hostile save file yields `false` instead of undefined behaviour.
class ByteReader {
public:
    ByteReader(const std::uint8_t* data, std::size_t size) noexcept;

    [[nodiscard]] bool u8(std::uint8_t& out) noexcept;
    [[nodiscard]] bool u16(std::uint16_t& out) noexcept;
    [[nodiscard]] bool u32(std::uint32_t& out) noexcept;
    [[nodiscard]] bool u64(std::uint64_t& out) noexcept;
    [[nodiscard]] bool f32(float& out) noexcept;
    [[nodiscard]] bool bytes(std::vector<std::uint8_t>& out) noexcept;
    [[nodiscard]] bool str(std::string& out) noexcept;

    [[nodiscard]] std::size_t remaining() const noexcept { return size_ - pos_; }
    [[nodiscard]] bool atEnd() const noexcept { return pos_ == size_; }
    [[nodiscard]] bool ok() const noexcept { return ok_; }

private:
    [[nodiscard]] bool need(std::size_t n) noexcept;

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

}  // namespace ld::core
