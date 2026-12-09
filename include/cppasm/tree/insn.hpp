#pragma once
#include "cppasm/core/types.hpp"
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace cppasm {

struct SimpleInsn {
    std::uint8_t opcode{0};
};

struct IntInsn {
    std::uint8_t opcode{0};
    std::int16_t operand{0};
};

struct VarInsn {
    std::uint8_t opcode{0};
    std::uint16_t varIndex{0};
};

struct TypeInsn {
    std::uint8_t opcode{0};
    std::string type{};
};

struct FieldInsn {
    std::uint8_t opcode{0};
    std::string owner{};
    std::string name{};
    std::string descriptor{};
};

struct MethodInsn {
    std::uint8_t opcode{0};
    std::string owner{};
    std::string name{};
    std::string descriptor{};
    bool isInterface{false};
};

struct InvokeDynamicInsn {
    std::string name{};
    std::string descriptor{};
    MethodHandle bsm{};
    std::vector<BootstrapArg> bsmArgs{};
};

struct JumpInsn {
    std::uint8_t opcode{0};
    LabelId label{INVALID_LABEL};
};

struct LdcInsn {
    LdcValue value{};
};

struct IincInsn {
    std::uint16_t varIndex{0};
    std::int16_t increment{0};
};

struct TableSwitchInsn {
    std::int32_t minVal{0};
    std::int32_t maxVal{0};
    LabelId dflt{INVALID_LABEL};
    std::vector<LabelId> labels{};
};

struct LookupSwitchInsn {
    LabelId dflt{INVALID_LABEL};
    std::vector<std::int32_t> keys{};
    std::vector<LabelId> labels{};
};

struct MultiANewArrayInsn {
    std::string descriptor{};
    std::uint8_t numDimensions{1};
};

struct LabelInsn {
    LabelId label{INVALID_LABEL};
};

struct FrameInsn {
    std::vector<VerificationType> locals{};
    std::vector<VerificationType> stack{};
};

struct LineNumberInsn {
    std::uint16_t line{0};
    LabelId start{INVALID_LABEL};
};

using Insn = std::variant<
    SimpleInsn,
    IntInsn,
    VarInsn,
    TypeInsn,
    FieldInsn,
    MethodInsn,
    InvokeDynamicInsn,
    JumpInsn,
    LdcInsn,
    IincInsn,
    TableSwitchInsn,
    LookupSwitchInsn,
    MultiANewArrayInsn,
    LabelInsn,
    FrameInsn,
    LineNumberInsn
>;

} // namespace cppasm
