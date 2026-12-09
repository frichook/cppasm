#pragma once
#include "cppasm/core/types.hpp"
#include "cppasm/tree/class_node.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace cppasm {

struct JarEntry {
    std::string name{};
    std::vector<std::byte> data{};
    std::uint16_t compressionMethod{0}; // 0 = STORE, 8 = DEFLATE
};

// Self-contained zero-dependency ZIP/JAR archive reader & writer (supports STORE & DEFLATE).
class JarFile {
public:
    [[nodiscard]] static Result<JarFile> open(const std::filesystem::path& path);
    [[nodiscard]] Result<void> save(const std::filesystem::path& path) const;

    [[nodiscard]] std::vector<JarEntry>& entries() noexcept { return entries_; }
    [[nodiscard]] const std::vector<JarEntry>& entries() const noexcept { return entries_; }

    JarEntry* findEntry(std::string_view name) noexcept;
    void putEntry(std::string name, std::vector<std::byte> data);

    // Dead-simple helper: iterates all .class entries in inputJar, lets callback edit ClassNode,
    // and writes valid patched outputJar ready for `java -jar`.
    [[nodiscard]] static Result<size_t> transformClasses(
        const std::filesystem::path& inputJar,
        const std::filesystem::path& outputJar,
        const std::function<void(ClassNode&)>& transformer,
        std::uint32_t writerFlags = WriterFlags::ComputeFrames,
        const ITypeHierarchyProvider* hierarchy = nullptr);

private:
    std::vector<JarEntry> entries_;
};

} // namespace cppasm
