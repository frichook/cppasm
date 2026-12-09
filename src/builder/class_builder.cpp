#include "cppasm/builder/class_builder.hpp"
#include <fstream>

namespace cppasm {

Result<std::vector<std::byte>> readFileBytes(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return Error{ErrorCode::IoError, "Cannot open file: " + path.string()};
    auto sz = static_cast<size_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    std::vector<std::byte> buf(sz);
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz))) {
        return Error{ErrorCode::IoError, "Failed reading file: " + path.string()};
    }
    return buf;
}

Result<void> writeFileBytes(const std::filesystem::path& path, std::span<const std::byte> data) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) return Error{ErrorCode::IoError, "Cannot write file: " + path.string()};
    if (!data.empty() && !ofs.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
        return Error{ErrorCode::IoError, "Failed writing file: " + path.string()};
    }
    return Result<void>::ok();
}

} // namespace cppasm
