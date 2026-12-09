#include "cppasm/core/symbol_table.hpp"
#include "cppasm/core/mutf8.hpp"
#include <bit>
#include <cstring>

namespace cppasm {

namespace {
std::string makeKey(std::uint8_t tag, std::string_view a, std::string_view b = {}, std::string_view c = {}) {
    std::string k;
    k.reserve(4 + a.size() + b.size() + c.size());
    k.push_back(static_cast<char>(tag));
    k.append(a);
    k.push_back('\x01');
    k.append(b);
    k.push_back('\x01');
    k.append(c);
    return k;
}
} // namespace

SymbolTable::SymbolTable() {
    cpBytes_.reserve(4096);
}

std::uint16_t SymbolTable::addUtf8(std::string_view utf8) {
    std::string key;
    key.reserve(1 + utf8.size());
    key.push_back(static_cast<char>(ConstantTag::Utf8));
    key.append(utf8);
    if (auto it = dedup_.find(key); it != dedup_.end()) {
        return it->second;
    }
    auto mutf8 = Mutf8Codec::encode(utf8);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Utf8));
    cpBytes_.putU2(static_cast<std::uint16_t>(mutf8.size()));
    cpBytes_.putBytes(mutf8);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addInteger(std::int32_t v) {
    std::string key(5, '\0');
    key[0] = static_cast<char>(ConstantTag::Integer);
    std::memcpy(key.data() + 1, &v, 4);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Integer));
    cpBytes_.putI4(v);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addFloat(float v) {
    std::uint32_t bits = std::bit_cast<std::uint32_t>(v);
    std::string key(5, '\0');
    key[0] = static_cast<char>(ConstantTag::Float);
    std::memcpy(key.data() + 1, &bits, 4);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Float));
    cpBytes_.putU4(bits);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addLong(std::int64_t v) {
    std::string key(9, '\0');
    key[0] = static_cast<char>(ConstantTag::Long);
    std::memcpy(key.data() + 1, &v, 8);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t idx = nextCpIndex_;
    nextCpIndex_ += 2; // 2-slot rule per JVMS 4.4.5
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Long));
    cpBytes_.putI8(v);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addDouble(double v) {
    std::uint64_t bits = std::bit_cast<std::uint64_t>(v);
    std::string key(9, '\0');
    key[0] = static_cast<char>(ConstantTag::Double);
    std::memcpy(key.data() + 1, &bits, 8);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t idx = nextCpIndex_;
    nextCpIndex_ += 2; // 2-slot rule per JVMS 4.4.5
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Double));
    cpBytes_.putU8(bits);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addClass(std::string_view internalName) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::Class), internalName);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t nameIdx = addUtf8(internalName);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Class));
    cpBytes_.putU2(nameIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addString(std::string_view utf8) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::String), utf8);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t strIdx = addUtf8(utf8);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::String));
    cpBytes_.putU2(strIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addNameAndType(std::string_view name, std::string_view descriptor) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::NameAndType), name, descriptor);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t nIdx = addUtf8(name);
    std::uint16_t dIdx = addUtf8(descriptor);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::NameAndType));
    cpBytes_.putU2(nIdx);
    cpBytes_.putU2(dIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addFieldref(std::string_view owner, std::string_view name, std::string_view desc) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::Fieldref), owner, name, desc);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t cIdx = addClass(owner);
    std::uint16_t ntIdx = addNameAndType(name, desc);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Fieldref));
    cpBytes_.putU2(cIdx);
    cpBytes_.putU2(ntIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addMethodref(std::string_view owner, std::string_view name, std::string_view desc) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::Methodref), owner, name, desc);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t cIdx = addClass(owner);
    std::uint16_t ntIdx = addNameAndType(name, desc);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Methodref));
    cpBytes_.putU2(cIdx);
    cpBytes_.putU2(ntIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addInterfaceMethodref(std::string_view owner, std::string_view name, std::string_view desc) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::InterfaceMethodref), owner, name, desc);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t cIdx = addClass(owner);
    std::uint16_t ntIdx = addNameAndType(name, desc);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::InterfaceMethodref));
    cpBytes_.putU2(cIdx);
    cpBytes_.putU2(ntIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addMethodHandle(const MethodHandle& mh) {
    std::string prefix;
    prefix.push_back(static_cast<char>(mh.kind));
    prefix.push_back(mh.isInterface ? '1' : '0');
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::MethodHandle),
                       prefix + mh.owner, mh.name, mh.descriptor);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;

    std::uint16_t refIdx = 0;
    switch (mh.kind) {
        case RefKind::GetField:
        case RefKind::GetStatic:
        case RefKind::PutField:
        case RefKind::PutStatic:
            refIdx = addFieldref(mh.owner, mh.name, mh.descriptor);
            break;
        case RefKind::InvokeInterface:
            refIdx = addInterfaceMethodref(mh.owner, mh.name, mh.descriptor);
            break;
        default:
            refIdx = mh.isInterface
                ? addInterfaceMethodref(mh.owner, mh.name, mh.descriptor)
                : addMethodref(mh.owner, mh.name, mh.descriptor);
            break;
    }

    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::MethodHandle));
    cpBytes_.putU1(static_cast<std::uint8_t>(mh.kind));
    cpBytes_.putU2(refIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addMethodType(std::string_view descriptor) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::MethodType), descriptor);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t dIdx = addUtf8(descriptor);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::MethodType));
    cpBytes_.putU2(dIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addModule(std::string_view name) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::Module), name);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t nIdx = addUtf8(name);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Module));
    cpBytes_.putU2(nIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addPackage(std::string_view name) {
    auto key = makeKey(static_cast<std::uint8_t>(ConstantTag::Package), name);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;
    std::uint16_t nIdx = addUtf8(name);
    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Package));
    cpBytes_.putU2(nIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addBootstrapArg(const BootstrapArg& arg) {
    return std::visit([&](const auto& v) -> std::uint16_t {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::int32_t>) return addInteger(v);
        else if constexpr (std::is_same_v<T, float>) return addFloat(v);
        else if constexpr (std::is_same_v<T, std::int64_t>) return addLong(v);
        else if constexpr (std::is_same_v<T, double>) return addDouble(v);
        else if constexpr (std::is_same_v<T, std::string>) return addString(v);
        else if constexpr (std::is_same_v<T, TypeConstant>) return addClass(v.descriptor);
        else if constexpr (std::is_same_v<T, MethodTypeConstant>) return addMethodType(v.descriptor);
        else return addMethodHandle(v);
    }, arg);
}

std::uint16_t SymbolTable::addBootstrapMethod(const MethodHandle& bsm, const std::vector<BootstrapArg>& args) {
    std::uint16_t bsmRef = addMethodHandle(bsm);
    std::vector<std::uint16_t> argRefs;
    argRefs.reserve(args.size());
    for (const auto& a : args) {
        argRefs.push_back(addBootstrapArg(a));
    }

    std::string key;
    key.reserve(4 + argRefs.size() * 2);
    key.push_back(static_cast<char>(bsmRef >> 8));
    key.push_back(static_cast<char>(bsmRef & 0xFF));
    key.push_back(static_cast<char>(argRefs.size() >> 8));
    key.push_back(static_cast<char>(argRefs.size() & 0xFF));
    for (auto ar : argRefs) {
        key.push_back(static_cast<char>(ar >> 8));
        key.push_back(static_cast<char>(ar & 0xFF));
    }
    if (auto it = bsmDedup_.find(key); it != bsmDedup_.end()) {
        return it->second;
    }

    std::uint16_t idx = bsmCount_++;
    bsmBytes_.putU2(bsmRef);
    bsmBytes_.putU2(static_cast<std::uint16_t>(argRefs.size()));
    for (auto ar : argRefs) {
        bsmBytes_.putU2(ar);
    }
    bsmDedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addInvokeDynamic(std::string_view name, std::string_view descriptor,
                                            const MethodHandle& bsm, const std::vector<BootstrapArg>& args) {
    std::uint16_t bsmIdx = addBootstrapMethod(bsm, args);
    std::uint16_t ntIdx = addNameAndType(name, descriptor);
    std::string key = makeKey(static_cast<std::uint8_t>(ConstantTag::InvokeDynamic),
                              std::to_string(bsmIdx), name, descriptor);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;

    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::InvokeDynamic));
    cpBytes_.putU2(bsmIdx);
    cpBytes_.putU2(ntIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addDynamic(const DynamicConstant& dyn) {
    std::uint16_t bsmIdx = addBootstrapMethod(dyn.bsm, dyn.bsmArgs);
    std::uint16_t ntIdx = addNameAndType(dyn.name, dyn.descriptor);
    std::string key = makeKey(static_cast<std::uint8_t>(ConstantTag::Dynamic),
                              std::to_string(bsmIdx), dyn.name, dyn.descriptor);
    if (auto it = dedup_.find(key); it != dedup_.end()) return it->second;

    std::uint16_t idx = nextCpIndex_++;
    cpBytes_.putU1(static_cast<std::uint8_t>(ConstantTag::Dynamic));
    cpBytes_.putU2(bsmIdx);
    cpBytes_.putU2(ntIdx);
    dedup_.emplace(std::move(key), idx);
    return idx;
}

std::uint16_t SymbolTable::addLdcConstant(const LdcValue& val, bool& isTwoSlot) {
    isTwoSlot = false;
    return std::visit([&](const auto& v) -> std::uint16_t {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::int32_t>) return addInteger(v);
        else if constexpr (std::is_same_v<T, float>) return addFloat(v);
        else if constexpr (std::is_same_v<T, std::int64_t>) { isTwoSlot = true; return addLong(v); }
        else if constexpr (std::is_same_v<T, double>) { isTwoSlot = true; return addDouble(v); }
        else if constexpr (std::is_same_v<T, std::string>) return addString(v);
        else if constexpr (std::is_same_v<T, TypeConstant>) return addClass(v.descriptor);
        else if constexpr (std::is_same_v<T, MethodTypeConstant>) return addMethodType(v.descriptor);
        else if constexpr (std::is_same_v<T, MethodHandle>) return addMethodHandle(v);
        else {
            isTwoSlot = (!v.descriptor.empty() && (v.descriptor[0] == 'J' || v.descriptor[0] == 'D'));
            return addDynamic(v);
        }
    }, val);
}

void SymbolTable::writeConstantPoolTo(ByteVector& out) const {
    out.putU2(nextCpIndex_);
    out.putBytes(cpBytes_.span());
}

void SymbolTable::writeBootstrapMethodsAttributeTo(ByteVector& out) {
    std::uint16_t attrNameIdx = addUtf8("BootstrapMethods");
    out.putU2(attrNameIdx);
    out.putU4(static_cast<std::uint32_t>(2 + bsmBytes_.size()));
    out.putU2(bsmCount_);
    out.putBytes(bsmBytes_.span());
}

} // namespace cppasm
