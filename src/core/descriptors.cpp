#include "cppasm/core/descriptors.hpp"
#include "cppasm/core/visitors.hpp"
#include <unordered_map>

namespace cppasm {

namespace {
std::string_view builtinSuperClass(std::string_view t) noexcept {
    static const std::unordered_map<std::string_view, std::string_view> map{
        {"java/lang/Throwable", "java/lang/Object"},
        {"java/lang/Error", "java/lang/Throwable"},
        {"java/lang/Exception", "java/lang/Throwable"},
        {"java/lang/RuntimeException", "java/lang/Exception"},
        {"java/lang/IllegalStateException", "java/lang/RuntimeException"},
        {"java/lang/IllegalArgumentException", "java/lang/RuntimeException"},
        {"java/lang/NullPointerException", "java/lang/RuntimeException"},
        {"java/lang/IndexOutOfBoundsException", "java/lang/RuntimeException"},
        {"java/lang/ArrayIndexOutOfBoundsException", "java/lang/IndexOutOfBoundsException"},
        {"java/lang/ArithmeticException", "java/lang/RuntimeException"},
        {"java/lang/ClassCastException", "java/lang/RuntimeException"},
        {"java/lang/UnsupportedOperationException", "java/lang/RuntimeException"},
        {"java/lang/SecurityException", "java/lang/RuntimeException"},
        {"java/io/IOException", "java/lang/Exception"},
        {"java/lang/Record", "java/lang/Object"},
        {"java/lang/Enum", "java/lang/Object"},
        {"java/lang/String", "java/lang/Object"},
        {"java/lang/StringBuilder", "java/lang/Object"},
        {"java/lang/StringBuffer", "java/lang/Object"},
        {"java/lang/Number", "java/lang/Object"},
        {"java/lang/Integer", "java/lang/Number"},
        {"java/lang/Long", "java/lang/Number"},
        {"java/lang/Double", "java/lang/Number"},
        {"java/lang/Float", "java/lang/Number"},
    };
    if (auto it = map.find(t); it != map.end()) return it->second;
    return "java/lang/Object";
}
} // namespace

std::string DefaultTypeHierarchyProvider::getCommonSuperClass(
    std::string_view type1, std::string_view type2) const {
    if (type1 == type2) return std::string(type1);
    if (type1 == "java/lang/Object" || type2 == "java/lang/Object") return "java/lang/Object";

    std::vector<std::string_view> chain1;
    for (std::string_view cur = type1; !cur.empty();) {
        chain1.push_back(cur);
        if (cur == "java/lang/Object") break;
        cur = builtinSuperClass(cur);
    }
    for (std::string_view cur = type2; !cur.empty();) {
        for (auto c1 : chain1) {
            if (c1 == cur) return std::string(cur);
        }
        if (cur == "java/lang/Object") break;
        cur = builtinSuperClass(cur);
    }
    return "java/lang/Object";
}

int typeSlotSize(std::string_view desc) noexcept {
    if (desc.empty()) return 0;
    switch (desc[0]) {
        case 'V': return 0;
        case 'J':
        case 'D': return 2;
        default:  return 1;
    }
}

namespace {
size_t skipOneType(std::string_view s, size_t pos) noexcept {
    if (pos >= s.size()) return pos;
    while (pos < s.size() && s[pos] == '[') ++pos;
    if (pos >= s.size()) return pos;
    if (s[pos] == 'L') {
        auto semi = s.find(';', pos);
        return (semi == std::string_view::npos) ? s.size() : (semi + 1);
    }
    return pos + 1;
}
} // namespace

std::pair<int, int> methodArgAndReturnSlots(std::string_view methodDesc) noexcept {
    int args = 0;
    size_t pos = 0;
    if (pos < methodDesc.size() && methodDesc[pos] == '(') {
        ++pos;
        while (pos < methodDesc.size() && methodDesc[pos] != ')') {
            char c = methodDesc[pos];
            if (c == 'J' || c == 'D') args += 2;
            else args += 1;
            pos = skipOneType(methodDesc, pos);
        }
        if (pos < methodDesc.size() && methodDesc[pos] == ')') ++pos;
    }
    int ret = (pos < methodDesc.size()) ? typeSlotSize(methodDesc.substr(pos)) : 0;
    return {args, ret};
}

VerificationType verificationTypeFromDescriptor(std::string_view desc) {
    if (desc.empty()) return VerificationType{VerificationTag::Top, {}, INVALID_LABEL};
    switch (desc[0]) {
        case 'Z':
        case 'B':
        case 'C':
        case 'S':
        case 'I':
            return VerificationType{VerificationTag::Integer, {}, INVALID_LABEL};
        case 'F':
            return VerificationType{VerificationTag::Float, {}, INVALID_LABEL};
        case 'J':
            return VerificationType{VerificationTag::Long, {}, INVALID_LABEL};
        case 'D':
            return VerificationType{VerificationTag::Double, {}, INVALID_LABEL};
        case 'L': {
            auto end = desc.find(';');
            std::string internal = (end == std::string_view::npos)
                ? std::string(desc.substr(1))
                : std::string(desc.substr(1, end - 1));
            return VerificationType{VerificationTag::Object, std::move(internal), INVALID_LABEL};
        }
        case '[':
            return VerificationType{VerificationTag::Object, std::string(desc), INVALID_LABEL};
        default:
            return VerificationType{VerificationTag::Top, {}, INVALID_LABEL};
    }
}

std::vector<VerificationType> initialLocalTypes(
    std::string_view ownerInternalName,
    std::uint16_t accessFlags,
    std::string_view methodName,
    std::string_view methodDesc) {
    std::vector<VerificationType> locals;
    if ((accessFlags & AccessFlags::ACC_STATIC) == 0) {
        if (methodName == "<init>") {
            locals.push_back(VerificationType{VerificationTag::UninitializedThis, {}, INVALID_LABEL});
        } else {
            locals.push_back(VerificationType{VerificationTag::Object, std::string(ownerInternalName), INVALID_LABEL});
        }
    }
    size_t pos = methodDesc.find('(');
    if (pos == std::string_view::npos) return locals;
    ++pos;
    while (pos < methodDesc.size() && methodDesc[pos] != ')') {
        size_t next = skipOneType(methodDesc, pos);
        auto vt = verificationTypeFromDescriptor(methodDesc.substr(pos, next - pos));
        locals.push_back(vt);
        if (vt.tag == VerificationTag::Long || vt.tag == VerificationTag::Double) {
            locals.push_back(VerificationType{VerificationTag::Top, {}, INVALID_LABEL});
        }
        pos = next;
    }
    return locals;
}

VerificationType methodReturnType(std::string_view methodDesc) {
    auto close = methodDesc.find(')');
    if (close == std::string_view::npos || close + 1 >= methodDesc.size()) {
        return VerificationType{VerificationTag::Top, {}, INVALID_LABEL};
    }
    return verificationTypeFromDescriptor(methodDesc.substr(close + 1));
}

} // namespace cppasm
