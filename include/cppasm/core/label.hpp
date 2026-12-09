#pragma once
#include "cppasm/core/types.hpp"
#include <cstdint>

namespace cppasm {

struct LabelInfo {
    LabelId id{INVALID_LABEL};
    std::uint32_t bytecodeOffset{0};
    bool resolved{false};
    bool jumpTarget{false};
};

} // namespace cppasm
