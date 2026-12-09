#pragma once
#include "cppasm/core/byte_io.hpp"
#include "cppasm/core/types.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cppasm {

// Hash-deduplicated Constant Pool + BootstrapMethods builder for a single ClassWriter.
// Strictly non-singleton per SOLID/SRP.
class SymbolTable {
public:
    SymbolTable();

    [[nodiscard]] std::uint16_t constantPoolCount() const noexcept { return nextCpIndex_; }
    [[nodiscard]] std::uint16_t bootstrapMethodCount() const noexcept { return bsmCount_; }

    std::uint16_t addUtf8(std::string_view utf8);
    std::uint16_t addInteger(std::int32_t v);
    std::uint16_t addFloat(float v);
    std::uint16_t addLong(std::int64_t v);
    std::uint16_t addDouble(double v);
    std::uint16_t addClass(std::string_view internalName);
    std::uint16_t addString(std::string_view utf8);
    std::uint16_t addNameAndType(std::string_view name, std::string_view descriptor);
    std::uint16_t addFieldref(std::string_view owner, std::string_view name, std::string_view desc);
    std::uint16_t addMethodref(std::string_view owner, std::string_view name, std::string_view desc);
    std::uint16_t addInterfaceMethodref(std::string_view owner, std::string_view name, std::string_view desc);
    std::uint16_t addMethodHandle(const MethodHandle& mh);
    std::uint16_t addMethodType(std::string_view descriptor);
    std::uint16_t addModule(std::string_view name);
    std::uint16_t addPackage(std::string_view name);
    std::uint16_t addInvokeDynamic(std::string_view name, std::string_view descriptor,
                                   const MethodHandle& bsm, const std::vector<BootstrapArg>& args);
    std::uint16_t addDynamic(const DynamicConstant& dyn);
    std::uint16_t addLdcConstant(const LdcValue& val, bool& isTwoSlot);

    void writeConstantPoolTo(ByteVector& out) const;
    void writeBootstrapMethodsAttributeTo(ByteVector& out);

private:
    std::uint16_t addBootstrapMethod(const MethodHandle& bsm, const std::vector<BootstrapArg>& args);
    std::uint16_t addBootstrapArg(const BootstrapArg& arg);

    ByteVector cpBytes_;
    std::uint16_t nextCpIndex_{1}; // 1-based!

    ByteVector bsmBytes_;
    std::uint16_t bsmCount_{0};

    std::unordered_map<std::string, std::uint16_t> dedup_;
    std::unordered_map<std::string, std::uint16_t> bsmDedup_;
};

} // namespace cppasm
