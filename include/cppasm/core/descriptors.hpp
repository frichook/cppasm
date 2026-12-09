#pragma once
#include "cppasm/core/types.hpp"
#include <cstdint>
#include <string_view>
#include <vector>

namespace cppasm {

// Returns 1 for normal types, 2 for J (long) and D (double), 0 for V (void).
[[nodiscard]] int typeSlotSize(std::string_view desc) noexcept;

// Returns (argSlots, returnSlots) for a method descriptor like "(IJLjava/lang/String;)D".
// Note: argSlots does NOT include 'this' for instance methods.
[[nodiscard]] std::pair<int, int> methodArgAndReturnSlots(std::string_view methodDesc) noexcept;

// Converts a JVM type descriptor (e.g. "I", "J", "Ljava/lang/String;", "[I") into VerificationType.
[[nodiscard]] VerificationType verificationTypeFromDescriptor(std::string_view desc);

// Parses method parameters into initial VerificationTypes (including 'this' if !isStatic).
[[nodiscard]] std::vector<VerificationType> initialLocalTypes(
    std::string_view ownerInternalName,
    std::uint16_t accessFlags,
    std::string_view methodName,
    std::string_view methodDesc);

// Returns return VerificationType (or Top if void).
[[nodiscard]] VerificationType methodReturnType(std::string_view methodDesc);

} // namespace cppasm
