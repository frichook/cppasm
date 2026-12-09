#pragma once
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace cppasm {

class ByteReader;

class ClassReader {
public:
    [[nodiscard]] static Result<ClassReader> parse(std::span<const std::byte> classBytes);

    [[nodiscard]] Result<void> accept(IClassVisitor& visitor,
                                      std::uint32_t flags = ReaderFlags::None) const;

    [[nodiscard]] std::uint32_t version() const noexcept { return version_; }
    [[nodiscard]] std::uint16_t access() const noexcept { return access_; }
    [[nodiscard]] const std::string& className() const noexcept { return className_; }
    [[nodiscard]] const std::string& superName() const noexcept { return superName_; }
    [[nodiscard]] const std::vector<std::string>& interfaces() const noexcept { return interfaces_; }

private:
    struct CpEntry {
        std::uint8_t tag{0};
        size_t offset{0}; // offset of payload after tag
        std::string cachedUtf8{};
        bool utf8Cached{false};
    };

    struct BsmEntry {
        MethodHandle bsm{};
        std::vector<BootstrapArg> args{};
    };

    ClassReader(std::span<const std::byte> data) : data_(data) {}

    Result<void> init();
    Result<std::string> readUtf8(std::uint16_t cpIdx) const;
    Result<std::string> readClassName(std::uint16_t cpIdx) const;
    Result<std::pair<std::string, std::string>> readNameAndType(std::uint16_t cpIdx) const;
    Result<MethodHandle> readMethodHandle(std::uint16_t cpIdx) const;
    Result<LdcValue> readLdcConstant(std::uint16_t cpIdx) const;
    Result<BootstrapArg> readBootstrapArg(std::uint16_t cpIdx) const;
    Result<AnnotationValue> readElementValue(ByteReader& br) const;
    Result<AnnotationNode> readAnnotation(ByteReader& br, bool visible) const;

    std::span<const std::byte> data_;
    mutable std::vector<CpEntry> cp_;
    std::uint32_t version_{0};
    std::uint16_t access_{0};
    std::string className_{};
    std::string superName_{};
    std::vector<std::string> interfaces_{};
    size_t fieldsOffset_{0};
    size_t methodsOffset_{0};
    size_t classAttrsOffset_{0};
    std::vector<BsmEntry> bootstrapMethods_{};
};

} // namespace cppasm
