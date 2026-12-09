#pragma once
#include "cppasm/core/types.hpp"
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace cppasm {

class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data) noexcept : data_(data) {}

    [[nodiscard]] size_t offset() const noexcept { return offset_; }
    [[nodiscard]] size_t size() const noexcept { return data_.size(); }
    [[nodiscard]] size_t remaining() const noexcept { return data_.size() - offset_; }
    [[nodiscard]] bool eof() const noexcept { return offset_ >= data_.size(); }

    Result<void> seek(size_t pos) noexcept {
        if (pos > data_.size()) {
            return Error{ErrorCode::TruncatedInput, "Seek out of bounds"};
        }
        offset_ = pos;
        return Result<void>::ok();
    }

    Result<void> skip(size_t n) noexcept {
        if (n > remaining()) {
            return Error{ErrorCode::TruncatedInput, "Skip out of bounds"};
        }
        offset_ += n;
        return Result<void>::ok();
    }

    Result<std::uint8_t> readU1() noexcept {
        if (remaining() < 1) return Error{ErrorCode::TruncatedInput, "Unexpected EOF reading u1"};
        return static_cast<std::uint8_t>(data_[offset_++]);
    }

    Result<std::int8_t> readI1() noexcept {
        auto r = readU1();
        if (!r) return r.error();
        return static_cast<std::int8_t>(r.value());
    }

    Result<std::uint16_t> readU2() noexcept {
        if (remaining() < 2) return Error{ErrorCode::TruncatedInput, "Unexpected EOF reading u2"};
        std::uint16_t v = (static_cast<std::uint16_t>(data_[offset_]) << 8) |
                           static_cast<std::uint16_t>(data_[offset_ + 1]);
        offset_ += 2;
        return v;
    }

    Result<std::int16_t> readI2() noexcept {
        auto r = readU2();
        if (!r) return r.error();
        return static_cast<std::int16_t>(r.value());
    }

    Result<std::uint32_t> readU4() noexcept {
        if (remaining() < 4) return Error{ErrorCode::TruncatedInput, "Unexpected EOF reading u4"};
        std::uint32_t v = (static_cast<std::uint32_t>(data_[offset_]) << 24) |
                          (static_cast<std::uint32_t>(data_[offset_ + 1]) << 16) |
                          (static_cast<std::uint32_t>(data_[offset_ + 2]) << 8) |
                           static_cast<std::uint32_t>(data_[offset_ + 3]);
        offset_ += 4;
        return v;
    }

    Result<std::int32_t> readI4() noexcept {
        auto r = readU4();
        if (!r) return r.error();
        return static_cast<std::int32_t>(r.value());
    }

    Result<std::uint64_t> readU8() noexcept {
        if (remaining() < 8) return Error{ErrorCode::TruncatedInput, "Unexpected EOF reading u8"};
        std::uint64_t hi = readU4().value();
        std::uint64_t lo = readU4().value();
        return (hi << 32) | lo;
    }

    Result<std::int64_t> readI8() noexcept {
        auto r = readU8();
        if (!r) return r.error();
        return static_cast<std::int64_t>(r.value());
    }

    Result<std::span<const std::byte>> readBytes(size_t count) noexcept {
        if (count > remaining()) {
            return Error{ErrorCode::TruncatedInput, "Unexpected EOF reading byte slice"};
        }
        auto slice = data_.subspan(offset_, count);
        offset_ += count;
        return slice;
    }

    [[nodiscard]] std::span<const std::byte> sliceAt(size_t pos, size_t count) const noexcept {
        if (pos > data_.size()) return {};
        if (count > data_.size() - pos) count = data_.size() - pos;
        return data_.subspan(pos, count);
    }

private:
    std::span<const std::byte> data_;
    size_t offset_{0};
};

class ByteVector {
public:
    ByteVector() = default;
    explicit ByteVector(size_t reserveBytes) { data_.reserve(reserveBytes); }

    [[nodiscard]] size_t size() const noexcept { return data_.size(); }
    [[nodiscard]] bool empty() const noexcept { return data_.empty(); }
    [[nodiscard]] std::span<const std::byte> span() const noexcept { return data_; }
    [[nodiscard]] std::vector<std::byte>& raw() noexcept { return data_; }
    [[nodiscard]] const std::vector<std::byte>& raw() const noexcept { return data_; }

    void clear() noexcept { data_.clear(); }
    void reserve(size_t n) { data_.reserve(n); }

    void putU1(std::uint8_t v) { data_.push_back(static_cast<std::byte>(v)); }
    void putI1(std::int8_t v) { putU1(static_cast<std::uint8_t>(v)); }

    void putU2(std::uint16_t v) {
        data_.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
        data_.push_back(static_cast<std::byte>(v & 0xFF));
    }
    void putI2(std::int16_t v) { putU2(static_cast<std::uint16_t>(v)); }

    void putU4(std::uint32_t v) {
        data_.push_back(static_cast<std::byte>((v >> 24) & 0xFF));
        data_.push_back(static_cast<std::byte>((v >> 16) & 0xFF));
        data_.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
        data_.push_back(static_cast<std::byte>(v & 0xFF));
    }
    void putI4(std::int32_t v) { putU4(static_cast<std::uint32_t>(v)); }

    void putU8(std::uint64_t v) {
        putU4(static_cast<std::uint32_t>(v >> 32));
        putU4(static_cast<std::uint32_t>(v & 0xFFFFFFFFu));
    }
    void putI8(std::int64_t v) { putU8(static_cast<std::uint64_t>(v)); }

    void putFloat(float f) { putU4(std::bit_cast<std::uint32_t>(f)); }
    void putDouble(double d) { putU8(std::bit_cast<std::uint64_t>(d)); }

    void putBytes(std::span<const std::byte> bytes) {
        data_.insert(data_.end(), bytes.begin(), bytes.end());
    }

    void patchU2(size_t pos, std::uint16_t v) noexcept {
        data_[pos]     = static_cast<std::byte>((v >> 8) & 0xFF);
        data_[pos + 1] = static_cast<std::byte>(v & 0xFF);
    }

    void patchI2(size_t pos, std::int16_t v) noexcept {
        patchU2(pos, static_cast<std::uint16_t>(v));
    }

    void patchU4(size_t pos, std::uint32_t v) noexcept {
        data_[pos]     = static_cast<std::byte>((v >> 24) & 0xFF);
        data_[pos + 1] = static_cast<std::byte>((v >> 16) & 0xFF);
        data_[pos + 2] = static_cast<std::byte>((v >> 8) & 0xFF);
        data_[pos + 3] = static_cast<std::byte>(v & 0xFF);
    }

    void patchI4(size_t pos, std::int32_t v) noexcept {
        patchU4(pos, static_cast<std::uint32_t>(v));
    }

private:
    std::vector<std::byte> data_;
};

} // namespace cppasm
