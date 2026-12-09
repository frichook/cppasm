#pragma once
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include "cppasm/tree/class_node.hpp"
#include <cstdint>
#include <string_view>

namespace cppasm {

struct FrameAnalysisResult {
    std::uint16_t maxStack{0};
    std::uint16_t maxLocals{0};
};

class FrameAnalyzer {
public:
    // Computes maxStack & maxLocals via CFG + worklist simulation.
    [[nodiscard]] static FrameAnalysisResult computeMaxs(
        std::string_view ownerInternalName,
        const MethodNode& method);

    // Computes maxStack, maxLocals AND replaces/generates FrameInsn entries in `method.instructions`
    // for every branch target & exception handler, compliant with HotSpot Split Verifier.
    [[nodiscard]] static FrameAnalysisResult computeFrames(
        std::string_view ownerInternalName,
        MethodNode& method,
        const ITypeHierarchyProvider& hierarchy);
};

} // namespace cppasm
