#pragma once
#include "cppasm/core/types.hpp"
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cppasm {

class Mutf8Codec {
public:
    // Encodes standard UTF-8 (including embedded '\0' and 4-byte supplementary codepoints)
    // into HotSpot-compliant Modified UTF-8.
    [[nodiscard]] static std::vector<std::byte> encode(std::string_view utf8);

    // Decodes HotSpot Modified UTF-8 bytes into standard UTF-8 std::string.
    [[nodiscard]] static Result<std::string> decode(std::span<const std::byte> mutf8);
};

} // namespace cppasm
