#include "cppasm/core/class_reader.hpp"
#include "cppasm/core/byte_io.hpp"
#include "cppasm/core/descriptors.hpp"
#include "cppasm/core/mutf8.hpp"
#include "cppasm/core/opcodes.hpp"
#include <algorithm>
#include <bit>
#include <unordered_map>

namespace cppasm {

Result<ClassReader> ClassReader::parse(std::span<const std::byte> classBytes) {
    ClassReader reader(classBytes);
    auto res = reader.init();
    if (!res) return res.error();
    return reader;
}

Result<void> ClassReader::init() {
    ByteReader br(data_);
    auto magic = br.readU4();
    if (!magic) return magic.error();
    if (magic.value() != 0xCAFEBABEu) {
        return Error{ErrorCode::InvalidMagic, "Not a valid JVM .class file (missing 0xCAFEBABE)"};
    }

    auto minor = br.readU2();
    auto major = br.readU2();
    if (!minor || !major) return Error{ErrorCode::TruncatedInput, "Truncated version header"};
    version_ = ClassVersion::makeVersion(major.value(), minor.value());

    auto cpCountRes = br.readU2();
    if (!cpCountRes) return cpCountRes.error();
    std::uint16_t cpCount = cpCountRes.value();
    if (cpCount == 0) return Error{ErrorCode::InvalidConstantPool, "constant_pool_count is 0"};

    cp_.resize(cpCount);
    for (std::uint16_t i = 1; i < cpCount; ++i) {
        auto tagRes = br.readU1();
        if (!tagRes) return tagRes.error();
        std::uint8_t tag = tagRes.value();
        cp_[i].tag = tag;
        cp_[i].offset = br.offset();

        switch (static_cast<ConstantTag>(tag)) {
            case ConstantTag::Utf8: {
                auto len = br.readU2();
                if (!len) return len.error();
                auto sk = br.skip(len.value());
                if (!sk) return sk.error();
                break;
            }
            case ConstantTag::Integer:
            case ConstantTag::Float:
            case ConstantTag::Fieldref:
            case ConstantTag::Methodref:
            case ConstantTag::InterfaceMethodref:
            case ConstantTag::NameAndType:
            case ConstantTag::Dynamic:
            case ConstantTag::InvokeDynamic:
                if (auto sk = br.skip(4); !sk) return sk.error();
                break;
            case ConstantTag::Long:
            case ConstantTag::Double:
                if (auto sk = br.skip(8); !sk) return sk.error();
                ++i; // 2-slot rule
                break;
            case ConstantTag::Class:
            case ConstantTag::String:
            case ConstantTag::MethodType:
            case ConstantTag::Module:
            case ConstantTag::Package:
                if (auto sk = br.skip(2); !sk) return sk.error();
                break;
            case ConstantTag::MethodHandle:
                if (auto sk = br.skip(3); !sk) return sk.error();
                break;
            default:
                return Error{ErrorCode::InvalidConstantPool,
                             "Unknown constant pool tag: " + std::to_string(tag)};
        }
    }

    auto acc = br.readU2();
    auto thisCls = br.readU2();
    auto superCls = br.readU2();
    if (!acc || !thisCls || !superCls) return Error{ErrorCode::TruncatedInput, "Truncated class header"};
    access_ = acc.value();

    auto clsName = readClassName(thisCls.value());
    if (!clsName) return clsName.error();
    className_ = std::move(clsName.value());

    if (superCls.value() != 0) {
        auto supName = readClassName(superCls.value());
        if (!supName) return supName.error();
        superName_ = std::move(supName.value());
    }

    auto ifacesCount = br.readU2();
    if (!ifacesCount) return ifacesCount.error();
    interfaces_.reserve(ifacesCount.value());
    for (std::uint16_t i = 0; i < ifacesCount.value(); ++i) {
        auto idx = br.readU2();
        if (!idx) return idx.error();
        auto iname = readClassName(idx.value());
        if (!iname) return iname.error();
        interfaces_.push_back(std::move(iname.value()));
    }

    // Skip fields & methods to locate class attributes (for BootstrapMethods pre-scan)
    auto skipMembers = [&](size_t& outOffset) -> Result<void> {
        outOffset = br.offset();
        auto count = br.readU2();
        if (!count) return count.error();
        for (std::uint16_t i = 0; i < count.value(); ++i) {
            if (auto s = br.skip(6); !s) return s.error();
            auto attrCount = br.readU2();
            if (!attrCount) return attrCount.error();
            for (std::uint16_t j = 0; j < attrCount.value(); ++j) {
                if (auto s = br.skip(2); !s) return s.error();
                auto attrLen = br.readU4();
                if (!attrLen) return attrLen.error();
                if (auto s = br.skip(attrLen.value()); !s) return s.error();
            }
        }
        return Result<void>::ok();
    };

    if (auto r = skipMembers(fieldsOffset_); !r) return r.error();
    if (auto r = skipMembers(methodsOffset_); !r) return r.error();
    classAttrsOffset_ = br.offset();

    // Pre-scan class attributes for BootstrapMethods
    auto attrCount = br.readU2();
    if (!attrCount) return attrCount.error();
    for (std::uint16_t i = 0; i < attrCount.value(); ++i) {
        auto nameIdx = br.readU2();
        auto attrLen = br.readU4();
        if (!nameIdx || !attrLen) return Error{ErrorCode::TruncatedInput, "Truncated class attribute"};
        auto attrName = readUtf8(nameIdx.value());
        if (!attrName) return attrName.error();
        size_t payloadPos = br.offset();
        if (attrName.value() == "BootstrapMethods") {
            auto numBsm = br.readU2();
            if (!numBsm) return numBsm.error();
            bootstrapMethods_.reserve(numBsm.value());
            for (std::uint16_t b = 0; b < numBsm.value(); ++b) {
                auto mhIdx = br.readU2();
                auto numArgs = br.readU2();
                if (!mhIdx || !numArgs) return Error{ErrorCode::TruncatedInput, "Truncated BootstrapMethod"};
                auto mh = readMethodHandle(mhIdx.value());
                if (!mh) return mh.error();
                BsmEntry entry;
                entry.bsm = std::move(mh.value());
                entry.args.reserve(numArgs.value());
                for (std::uint16_t a = 0; a < numArgs.value(); ++a) {
                    auto argIdx = br.readU2();
                    if (!argIdx) return argIdx.error();
                    auto argVal = readBootstrapArg(argIdx.value());
                    if (!argVal) return argVal.error();
                    entry.args.push_back(std::move(argVal.value()));
                }
                bootstrapMethods_.push_back(std::move(entry));
            }
        }
        if (auto r = br.seek(payloadPos + attrLen.value()); !r) return r.error();
    }

    return Result<void>::ok();
}

Result<std::string> ClassReader::readUtf8(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "CP index out of bounds"};
    }
    auto& e = cp_[cpIdx];
    if (e.tag != static_cast<std::uint8_t>(ConstantTag::Utf8)) {
        return Error{ErrorCode::InvalidConstantPool, "Expected CONSTANT_Utf8"};
    }
    if (e.utf8Cached) return e.cachedUtf8;

    ByteReader br(data_);
    if (auto r = br.seek(e.offset); !r) return r.error();
    auto len = br.readU2();
    if (!len) return len.error();
    auto bytes = br.readBytes(len.value());
    if (!bytes) return bytes.error();
    auto decoded = Mutf8Codec::decode(bytes.value());
    if (!decoded) return decoded.error();
    e.cachedUtf8 = decoded.value();
    e.utf8Cached = true;
    return e.cachedUtf8;
}

Result<std::string> ClassReader::readClassName(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "Class CP index out of bounds"};
    }
    const auto& e = cp_[cpIdx];
    if (e.tag != static_cast<std::uint8_t>(ConstantTag::Class)) {
        return Error{ErrorCode::InvalidConstantPool, "Expected CONSTANT_Class"};
    }
    ByteReader br(data_);
    if (auto r = br.seek(e.offset); !r) return r.error();
    auto nameIdx = br.readU2();
    if (!nameIdx) return nameIdx.error();
    return readUtf8(nameIdx.value());
}

Result<std::pair<std::string, std::string>> ClassReader::readNameAndType(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "NameAndType CP index out of bounds"};
    }
    const auto& e = cp_[cpIdx];
    if (e.tag != static_cast<std::uint8_t>(ConstantTag::NameAndType)) {
        return Error{ErrorCode::InvalidConstantPool, "Expected CONSTANT_NameAndType"};
    }
    ByteReader br(data_);
    if (auto r = br.seek(e.offset); !r) return r.error();
    auto nIdx = br.readU2();
    auto dIdx = br.readU2();
    if (!nIdx || !dIdx) return Error{ErrorCode::TruncatedInput, "Truncated NameAndType"};
    auto n = readUtf8(nIdx.value());
    auto d = readUtf8(dIdx.value());
    if (!n) return n.error();
    if (!d) return d.error();
    return std::pair{std::move(n.value()), std::move(d.value())};
}

Result<MethodHandle> ClassReader::readMethodHandle(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "MethodHandle CP index out of bounds"};
    }
    const auto& e = cp_[cpIdx];
    if (e.tag != static_cast<std::uint8_t>(ConstantTag::MethodHandle)) {
        return Error{ErrorCode::InvalidConstantPool, "Expected CONSTANT_MethodHandle"};
    }
    ByteReader br(data_);
    if (auto r = br.seek(e.offset); !r) return r.error();
    auto kind = br.readU1();
    auto refIdx = br.readU2();
    if (!kind || !refIdx) return Error{ErrorCode::TruncatedInput, "Truncated MethodHandle"};
    if (refIdx.value() == 0 || refIdx.value() >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "Invalid MethodHandle ref"};
    }
    const auto& ref = cp_[refIdx.value()];
    if (auto r = br.seek(ref.offset); !r) return r.error();
    auto clsIdx = br.readU2();
    auto ntIdx = br.readU2();
    if (!clsIdx || !ntIdx) return Error{ErrorCode::TruncatedInput, "Truncated member ref"};
    auto owner = readClassName(clsIdx.value());
    auto nt = readNameAndType(ntIdx.value());
    if (!owner) return owner.error();
    if (!nt) return nt.error();

    MethodHandle mh;
    mh.kind = static_cast<RefKind>(kind.value());
    mh.owner = std::move(owner.value());
    mh.name = std::move(nt.value().first);
    mh.descriptor = std::move(nt.value().second);
    mh.isInterface = (ref.tag == static_cast<std::uint8_t>(ConstantTag::InterfaceMethodref));
    return mh;
}

Result<BootstrapArg> ClassReader::readBootstrapArg(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "BootstrapArg CP index out of bounds"};
    }
    const auto& e = cp_[cpIdx];
    ByteReader br(data_);
    if (auto r = br.seek(e.offset); !r) return r.error();
    switch (static_cast<ConstantTag>(e.tag)) {
        case ConstantTag::Integer: {
            auto v = br.readI4();
            if (!v) return v.error();
            return BootstrapArg{v.value()};
        }
        case ConstantTag::Float: {
            auto v = br.readU4();
            if (!v) return v.error();
            return BootstrapArg{std::bit_cast<float>(v.value())};
        }
        case ConstantTag::Long: {
            auto v = br.readI8();
            if (!v) return v.error();
            return BootstrapArg{v.value()};
        }
        case ConstantTag::Double: {
            auto v = br.readU8();
            if (!v) return v.error();
            return BootstrapArg{std::bit_cast<double>(v.value())};
        }
        case ConstantTag::String: {
            auto sIdx = br.readU2();
            if (!sIdx) return sIdx.error();
            auto s = readUtf8(sIdx.value());
            if (!s) return s.error();
            return BootstrapArg{std::move(s.value())};
        }
        case ConstantTag::Class: {
            auto c = readClassName(cpIdx);
            if (!c) return c.error();
            return BootstrapArg{TypeConstant{std::move(c.value())}};
        }
        case ConstantTag::MethodType: {
            auto dIdx = br.readU2();
            if (!dIdx) return dIdx.error();
            auto d = readUtf8(dIdx.value());
            if (!d) return d.error();
            return BootstrapArg{MethodTypeConstant{std::move(d.value())}};
        }
        case ConstantTag::MethodHandle: {
            auto mh = readMethodHandle(cpIdx);
            if (!mh) return mh.error();
            return BootstrapArg{std::move(mh.value())};
        }
        default:
            return Error{ErrorCode::InvalidConstantPool, "Unsupported BootstrapArg tag"};
    }
}

Result<LdcValue> ClassReader::readLdcConstant(std::uint16_t cpIdx) const {
    if (cpIdx == 0 || cpIdx >= cp_.size()) {
        return Error{ErrorCode::InvalidConstantPool, "LDC CP index out of bounds"};
    }
    const auto& e = cp_[cpIdx];
    if (e.tag == static_cast<std::uint8_t>(ConstantTag::Dynamic)) {
        ByteReader br(data_);
        if (auto r = br.seek(e.offset); !r) return r.error();
        auto bsmIdx = br.readU2();
        auto ntIdx = br.readU2();
        if (!bsmIdx || !ntIdx) return Error{ErrorCode::TruncatedInput, "Truncated CONSTANT_Dynamic"};
        if (bsmIdx.value() >= bootstrapMethods_.size()) {
            return Error{ErrorCode::InvalidConstantPool, "BootstrapMethod index out of bounds"};
        }
        auto nt = readNameAndType(ntIdx.value());
        if (!nt) return nt.error();
        DynamicConstant dc;
        dc.name = std::move(nt.value().first);
        dc.descriptor = std::move(nt.value().second);
        dc.bsm = bootstrapMethods_[bsmIdx.value()].bsm;
        dc.bsmArgs = bootstrapMethods_[bsmIdx.value()].args;
        return LdcValue{std::move(dc)};
    }
    auto ba = readBootstrapArg(cpIdx);
    if (!ba) return ba.error();
    return std::visit([](auto&& v) -> LdcValue { return LdcValue{std::move(v)}; }, std::move(ba.value()));
}

Result<AnnotationValue> ClassReader::readElementValue(ByteReader& br) const {
    auto tagRes = br.readU1();
    if (!tagRes) return tagRes.error();
    char tag = static_cast<char>(tagRes.value());
    switch (tag) {
        case 'B': case 'C': case 'I': case 'S': case 'Z': {
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto c = readBootstrapArg(idx.value());
            if (!c) return c.error();
            if (auto* iv = std::get_if<std::int32_t>(&c.value())) {
                return AnnotationValue{PrimitiveAnnoValue{tag, *iv}};
            }
            return Error{ErrorCode::InvalidConstantPool, "Expected Integer for annotation element"};
        }
        case 'F': {
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto c = readBootstrapArg(idx.value());
            if (!c) return c.error();
            if (auto* fv = std::get_if<float>(&c.value())) {
                return AnnotationValue::ofFloat(*fv);
            }
            return Error{ErrorCode::InvalidConstantPool, "Expected Float for annotation element"};
        }
        case 'J': {
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto c = readBootstrapArg(idx.value());
            if (!c) return c.error();
            if (auto* lv = std::get_if<std::int64_t>(&c.value())) {
                return AnnotationValue::ofLong(*lv);
            }
            return Error{ErrorCode::InvalidConstantPool, "Expected Long for annotation element"};
        }
        case 'D': {
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto c = readBootstrapArg(idx.value());
            if (!c) return c.error();
            if (auto* dv = std::get_if<double>(&c.value())) {
                return AnnotationValue::ofDouble(*dv);
            }
            return Error{ErrorCode::InvalidConstantPool, "Expected Double for annotation element"};
        }
        case 's': {
            // JVMS 4.7.16.1: 's' references CONSTANT_Utf8 directly!
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto s = readUtf8(idx.value());
            if (!s) return s.error();
            return AnnotationValue::ofString(std::move(s.value()));
        }
        case 'e': {
            auto tIdx = br.readU2();
            auto cIdx = br.readU2();
            if (!tIdx || !cIdx) return Error{ErrorCode::TruncatedInput, "Truncated enum annotation value"};
            auto t = readUtf8(tIdx.value());
            auto c = readUtf8(cIdx.value());
            if (!t) return t.error();
            if (!c) return c.error();
            return AnnotationValue::ofEnum(std::move(t.value()), std::move(c.value()));
        }
        case 'c': {
            auto idx = br.readU2();
            if (!idx) return idx.error();
            auto c = readUtf8(idx.value());
            if (!c) return c.error();
            return AnnotationValue::ofClass(std::move(c.value()));
        }
        case '@': {
            auto nested = readAnnotation(br, true);
            if (!nested) return nested.error();
            return AnnotationValue::ofAnnotation(std::move(nested.value()));
        }
        case '[': {
            auto cnt = br.readU2();
            if (!cnt) return cnt.error();
            std::vector<AnnotationValue> elems;
            elems.reserve(cnt.value());
            for (std::uint16_t i = 0; i < cnt.value(); ++i) {
                auto ev = readElementValue(br);
                if (!ev) return ev.error();
                elems.push_back(std::move(ev.value()));
            }
            return AnnotationValue::ofArray(std::move(elems));
        }
        default:
            return Error{ErrorCode::InvalidConstantPool, std::string("Unknown annotation element tag: ") + tag};
    }
}

Result<AnnotationNode> ClassReader::readAnnotation(ByteReader& br, bool visible) const {
    auto typeIdx = br.readU2();
    auto numPairs = br.readU2();
    if (!typeIdx || !numPairs) return Error{ErrorCode::TruncatedInput, "Truncated annotation"};
    auto desc = readUtf8(typeIdx.value());
    if (!desc) return desc.error();

    AnnotationNode node;
    node.descriptor = std::move(desc.value());
    node.visible = visible;
    node.values.reserve(numPairs.value());
    for (std::uint16_t i = 0; i < numPairs.value(); ++i) {
        auto nameIdx = br.readU2();
        if (!nameIdx) return nameIdx.error();
        auto k = readUtf8(nameIdx.value());
        if (!k) return k.error();
        auto v = readElementValue(br);
        if (!v) return v.error();
        node.values.emplace_back(std::move(k.value()), std::move(v.value()));
    }
    return node;
}

Result<void> ClassReader::accept(IClassVisitor& visitor, std::uint32_t flags) const {
    std::vector<std::string_view> ifaceViews;
    ifaceViews.reserve(interfaces_.size());
    for (const auto& s : interfaces_) ifaceViews.push_back(s);

    // Pre-read class-level attributes to follow strict OW2 ASM visit order
    std::string sourceFile;
    std::string sourceDebug;
    std::string classSig;
    std::string nestHost;
    std::string outerOwner, outerName, outerDesc;
    bool hasOuter = false;
    bool deprecated = false;
    bool synthetic = false;
    std::vector<std::string> nestMembers;
    std::vector<std::string> permittedSubclasses;
    std::vector<InnerClassInfo> innerClasses;
    std::vector<RecordComponentInfo> recordComponents;
    std::vector<AnnotationNode> classAnnotations;

    {
        ByteReader br(data_);
        if (auto r = br.seek(classAttrsOffset_); !r) return r.error();
        auto attrCount = br.readU2();
        if (!attrCount) return attrCount.error();
        for (std::uint16_t i = 0; i < attrCount.value(); ++i) {
            auto nameIdx = br.readU2();
            auto attrLen = br.readU4();
            if (!nameIdx || !attrLen) return Error{ErrorCode::TruncatedInput, "Truncated class attr"};
            auto attrNameRes = readUtf8(nameIdx.value());
            if (!attrNameRes) return attrNameRes.error();
            const std::string& attrName = attrNameRes.value();
            size_t nextPos = br.offset() + attrLen.value();

            if (attrName == "SourceFile") {
                auto idx = br.readU2();
                if (!idx) return idx.error();
                auto s = readUtf8(idx.value());
                if (!s) return s.error();
                sourceFile = std::move(s.value());
            } else if (attrName == "Signature") {
                auto idx = br.readU2();
                if (!idx) return idx.error();
                auto s = readUtf8(idx.value());
                if (!s) return s.error();
                classSig = std::move(s.value());
            } else if (attrName == "Deprecated") {
                deprecated = true;
            } else if (attrName == "Synthetic") {
                synthetic = true;
            } else if (attrName == "NestHost") {
                auto idx = br.readU2();
                if (!idx) return idx.error();
                auto s = readClassName(idx.value());
                if (!s) return s.error();
                nestHost = std::move(s.value());
            } else if (attrName == "EnclosingMethod") {
                auto cIdx = br.readU2();
                auto mIdx = br.readU2();
                if (!cIdx || !mIdx) return Error{ErrorCode::TruncatedInput, "Truncated EnclosingMethod"};
                auto o = readClassName(cIdx.value());
                if (!o) return o.error();
                outerOwner = std::move(o.value());
                if (mIdx.value() != 0) {
                    auto nt = readNameAndType(mIdx.value());
                    if (!nt) return nt.error();
                    outerName = std::move(nt.value().first);
                    outerDesc = std::move(nt.value().second);
                }
                hasOuter = true;
            } else if (attrName == "NestMembers") {
                auto cnt = br.readU2();
                if (!cnt) return cnt.error();
                for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                    auto cIdx = br.readU2();
                    if (!cIdx) return cIdx.error();
                    auto c = readClassName(cIdx.value());
                    if (!c) return c.error();
                    nestMembers.push_back(std::move(c.value()));
                }
            } else if (attrName == "PermittedSubclasses") {
                auto cnt = br.readU2();
                if (!cnt) return cnt.error();
                for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                    auto cIdx = br.readU2();
                    if (!cIdx) return cIdx.error();
                    auto c = readClassName(cIdx.value());
                    if (!c) return c.error();
                    permittedSubclasses.push_back(std::move(c.value()));
                }
            } else if (attrName == "InnerClasses") {
                auto cnt = br.readU2();
                if (!cnt) return cnt.error();
                for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                    auto icIdx = br.readU2();
                    auto ocIdx = br.readU2();
                    auto inIdx = br.readU2();
                    auto icAcc = br.readU2();
                    if (!icIdx || !ocIdx || !inIdx || !icAcc) {
                        return Error{ErrorCode::TruncatedInput, "Truncated InnerClasses"};
                    }
                    InnerClassInfo info;
                    auto ic = readClassName(icIdx.value());
                    if (!ic) return ic.error();
                    info.name = std::move(ic.value());
                    if (ocIdx.value() != 0) {
                        auto oc = readClassName(ocIdx.value());
                        if (!oc) return oc.error();
                        info.outerName = std::move(oc.value());
                    }
                    if (inIdx.value() != 0) {
                        auto in = readUtf8(inIdx.value());
                        if (!in) return in.error();
                        info.innerName = std::move(in.value());
                    }
                    info.access = icAcc.value();
                    innerClasses.push_back(std::move(info));
                }
            } else if (attrName == "Record") {
                auto cnt = br.readU2();
                if (!cnt) return cnt.error();
                for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                    auto nIdx = br.readU2();
                    auto dIdx = br.readU2();
                    auto aCnt = br.readU2();
                    if (!nIdx || !dIdx || !aCnt) return Error{ErrorCode::TruncatedInput, "Truncated Record"};
                    RecordComponentInfo rc;
                    auto n = readUtf8(nIdx.value());
                    auto d = readUtf8(dIdx.value());
                    if (!n) return n.error();
                    if (!d) return d.error();
                    rc.name = std::move(n.value());
                    rc.descriptor = std::move(d.value());
                    for (std::uint16_t a = 0; a < aCnt.value(); ++a) {
                        auto rNameIdx = br.readU2();
                        auto rLen = br.readU4();
                        if (!rNameIdx || !rLen) return Error{ErrorCode::TruncatedInput, "Truncated Record attr"};
                        size_t rNext = br.offset() + rLen.value();
                        auto rName = readUtf8(rNameIdx.value());
                        if (!rName) return rName.error();
                        if (rName.value() == "Signature") {
                            auto sIdx = br.readU2();
                            if (!sIdx) return sIdx.error();
                            auto s = readUtf8(sIdx.value());
                            if (!s) return s.error();
                            rc.signature = std::move(s.value());
                        } else if (rName.value() == "RuntimeVisibleAnnotations" ||
                                   rName.value() == "RuntimeInvisibleAnnotations") {
                            bool vis = (rName.value() == "RuntimeVisibleAnnotations");
                            auto numAnn = br.readU2();
                            if (!numAnn) return numAnn.error();
                            for (std::uint16_t an = 0; an < numAnn.value(); ++an) {
                                auto ann = readAnnotation(br, vis);
                                if (!ann) return ann.error();
                                rc.annotations.push_back(std::move(ann.value()));
                            }
                        }
                        if (auto r = br.seek(rNext); !r) return r.error();
                    }
                    recordComponents.push_back(std::move(rc));
                }
            } else if (attrName == "RuntimeVisibleAnnotations" ||
                       attrName == "RuntimeInvisibleAnnotations") {
                bool vis = (attrName == "RuntimeVisibleAnnotations");
                auto numAnn = br.readU2();
                if (!numAnn) return numAnn.error();
                for (std::uint16_t an = 0; an < numAnn.value(); ++an) {
                    auto ann = readAnnotation(br, vis);
                    if (!ann) return ann.error();
                    classAnnotations.push_back(std::move(ann.value()));
                }
            }
            if (auto r = br.seek(nextPos); !r) return r.error();
        }
    }

    visitor.visit(version_, access_, className_, classSig, superName_, ifaceViews);
    if (!sourceFile.empty() || !sourceDebug.empty()) visitor.visitSource(sourceFile, sourceDebug);
    if (!nestHost.empty()) visitor.visitNestHost(nestHost);
    if (hasOuter) visitor.visitOuterClass(outerOwner, outerName, outerDesc);
    for (const auto& ann : classAnnotations) visitor.visitAnnotation(ann);
    if (deprecated) visitor.visitDeprecated();
    if (synthetic) visitor.visitSynthetic();
    for (const auto& nm : nestMembers) visitor.visitNestMember(nm);
    for (const auto& ps : permittedSubclasses) visitor.visitPermittedSubclass(ps);
    for (const auto& ic : innerClasses) visitor.visitInnerClass(ic.name, ic.outerName, ic.innerName, ic.access);
    for (const auto& rc : recordComponents) visitor.visitRecordComponent(rc);

    // Parse fields
    {
        ByteReader br(data_);
        if (auto r = br.seek(fieldsOffset_); !r) return r.error();
        auto fCount = br.readU2();
        if (!fCount) return fCount.error();
        for (std::uint16_t i = 0; i < fCount.value(); ++i) {
            auto fAcc = br.readU2();
            auto fNameIdx = br.readU2();
            auto fDescIdx = br.readU2();
            auto fAttrCnt = br.readU2();
            if (!fAcc || !fNameIdx || !fDescIdx || !fAttrCnt) {
                return Error{ErrorCode::TruncatedInput, "Truncated field_info"};
            }
            auto fName = readUtf8(fNameIdx.value());
            auto fDesc = readUtf8(fDescIdx.value());
            if (!fName) return fName.error();
            if (!fDesc) return fDesc.error();

            std::string fSig;
            std::optional<LdcValue> constVal;
            std::vector<AnnotationNode> fAnns;
            bool fDep = false, fSyn = false;
            for (std::uint16_t a = 0; a < fAttrCnt.value(); ++a) {
                auto aNameIdx = br.readU2();
                auto aLen = br.readU4();
                if (!aNameIdx || !aLen) return Error{ErrorCode::TruncatedInput, "Truncated field attr"};
                size_t nextPos = br.offset() + aLen.value();
                auto aName = readUtf8(aNameIdx.value());
                if (!aName) return aName.error();
                if (aName.value() == "Signature") {
                    auto sIdx = br.readU2();
                    if (!sIdx) return sIdx.error();
                    auto s = readUtf8(sIdx.value());
                    if (!s) return s.error();
                    fSig = std::move(s.value());
                } else if (aName.value() == "ConstantValue") {
                    auto cIdx = br.readU2();
                    if (!cIdx) return cIdx.error();
                    auto cv = readLdcConstant(cIdx.value());
                    if (!cv) return cv.error();
                    constVal = std::move(cv.value());
                } else if (aName.value() == "RuntimeVisibleAnnotations" ||
                           aName.value() == "RuntimeInvisibleAnnotations") {
                    bool vis = (aName.value() == "RuntimeVisibleAnnotations");
                    auto numAnn = br.readU2();
                    if (!numAnn) return numAnn.error();
                    for (std::uint16_t an = 0; an < numAnn.value(); ++an) {
                        auto ann = readAnnotation(br, vis);
                        if (!ann) return ann.error();
                        fAnns.push_back(std::move(ann.value()));
                    }
                } else if (aName.value() == "Deprecated") {
                    fDep = true;
                } else if (aName.value() == "Synthetic") {
                    fSyn = true;
                }
                if (auto r = br.seek(nextPos); !r) return r.error();
            }

            if (auto fv = visitor.visitField(fAcc.value(), fName.value(), fDesc.value(), fSig)) {
                if (constVal) fv->visitConstantValue(*constVal);
                for (const auto& ann : fAnns) fv->visitAnnotation(ann);
                if (!fSig.empty()) fv->visitSignature(fSig);
                if (fDep) fv->visitDeprecated();
                if (fSyn) fv->visitSynthetic();
                fv->visitEnd();
            }
        }
    }

    // Parse methods
    {
        ByteReader br(data_);
        if (auto r = br.seek(methodsOffset_); !r) return r.error();
        auto mCount = br.readU2();
        if (!mCount) return mCount.error();
        for (std::uint16_t i = 0; i < mCount.value(); ++i) {
            auto mAcc = br.readU2();
            auto mNameIdx = br.readU2();
            auto mDescIdx = br.readU2();
            auto mAttrCnt = br.readU2();
            if (!mAcc || !mNameIdx || !mDescIdx || !mAttrCnt) {
                return Error{ErrorCode::TruncatedInput, "Truncated method_info"};
            }
            auto mName = readUtf8(mNameIdx.value());
            auto mDesc = readUtf8(mDescIdx.value());
            if (!mName) return mName.error();
            if (!mDesc) return mDesc.error();

            std::string mSig;
            std::vector<std::string> exceptions;
            std::vector<MethodParameterInfo> params;
            std::vector<AnnotationNode> mAnns;
            std::vector<std::pair<std::uint8_t, AnnotationNode>> mParamAnns;
            std::optional<AnnotationValue> mAnnoDefault;
            bool mDep = false, mSyn = false;
            size_t codeAttrOffset = 0;
            bool hasCode = false;

            for (std::uint16_t a = 0; a < mAttrCnt.value(); ++a) {
                auto aNameIdx = br.readU2();
                auto aLen = br.readU4();
                if (!aNameIdx || !aLen) return Error{ErrorCode::TruncatedInput, "Truncated method attr"};
                size_t nextPos = br.offset() + aLen.value();
                auto aName = readUtf8(aNameIdx.value());
                if (!aName) return aName.error();

                if (aName.value() == "Signature") {
                    auto sIdx = br.readU2();
                    if (!sIdx) return sIdx.error();
                    auto s = readUtf8(sIdx.value());
                    if (!s) return s.error();
                    mSig = std::move(s.value());
                } else if (aName.value() == "Exceptions") {
                    auto cnt = br.readU2();
                    if (!cnt) return cnt.error();
                    for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                        auto cIdx = br.readU2();
                        if (!cIdx) return cIdx.error();
                        auto ex = readClassName(cIdx.value());
                        if (!ex) return ex.error();
                        exceptions.push_back(std::move(ex.value()));
                    }
                } else if (aName.value() == "MethodParameters") {
                    auto cnt = br.readU1();
                    if (!cnt) return cnt.error();
                    for (std::uint8_t k = 0; k < cnt.value(); ++k) {
                        auto pNameIdx = br.readU2();
                        auto pAcc = br.readU2();
                        if (!pNameIdx || !pAcc) return Error{ErrorCode::TruncatedInput, "Truncated MethodParameters"};
                        MethodParameterInfo mpi;
                        if (pNameIdx.value() != 0) {
                            auto pn = readUtf8(pNameIdx.value());
                            if (!pn) return pn.error();
                            mpi.name = std::move(pn.value());
                        }
                        mpi.access = pAcc.value();
                        params.push_back(std::move(mpi));
                    }
                } else if (aName.value() == "Deprecated") {
                    mDep = true;
                } else if (aName.value() == "Synthetic") {
                    mSyn = true;
                } else if (aName.value() == "RuntimeVisibleAnnotations" ||
                           aName.value() == "RuntimeInvisibleAnnotations") {
                    bool vis = (aName.value() == "RuntimeVisibleAnnotations");
                    auto numAnn = br.readU2();
                    if (!numAnn) return numAnn.error();
                    for (std::uint16_t an = 0; an < numAnn.value(); ++an) {
                        auto ann = readAnnotation(br, vis);
                        if (!ann) return ann.error();
                        mAnns.push_back(std::move(ann.value()));
                    }
                } else if (aName.value() == "RuntimeVisibleParameterAnnotations" ||
                           aName.value() == "RuntimeInvisibleParameterAnnotations") {
                    bool vis = (aName.value() == "RuntimeVisibleParameterAnnotations");
                    auto numParams = br.readU1();
                    if (!numParams) return numParams.error();
                    for (std::uint8_t pi = 0; pi < numParams.value(); ++pi) {
                        auto numAnn = br.readU2();
                        if (!numAnn) return numAnn.error();
                        for (std::uint16_t an = 0; an < numAnn.value(); ++an) {
                            auto ann = readAnnotation(br, vis);
                            if (!ann) return ann.error();
                            mParamAnns.emplace_back(pi, std::move(ann.value()));
                        }
                    }
                } else if (aName.value() == "AnnotationDefault") {
                    auto ev = readElementValue(br);
                    if (!ev) return ev.error();
                    mAnnoDefault = std::move(ev.value());
                } else if (aName.value() == "Code") {
                    hasCode = true;
                    codeAttrOffset = br.offset();
                }
                if (auto r = br.seek(nextPos); !r) return r.error();
            }

            std::vector<std::string_view> exViews;
            exViews.reserve(exceptions.size());
            for (const auto& e : exceptions) exViews.push_back(e);

            auto mv = visitor.visitMethod(mAcc.value(), mName.value(), mDesc.value(), mSig, exViews);
            if (!mv) continue;

            if (!mSig.empty()) mv->visitSignature(mSig);
            for (const auto& ann : mAnns) mv->visitAnnotation(ann);
            for (const auto& [pi, ann] : mParamAnns) mv->visitParameterAnnotation(pi, ann);
            if (mAnnoDefault) mv->visitAnnotationDefault(*mAnnoDefault);
            if (!exViews.empty()) mv->visitExceptions(exViews);
            if (mDep) mv->visitDeprecated();
            if (mSyn) mv->visitSynthetic();
            for (const auto& p : params) mv->visitParameter(p.name, p.access);

            if (hasCode && !(flags & ReaderFlags::SkipCode)) {
                size_t savedPos = br.offset();
                if (auto r = br.seek(codeAttrOffset); !r) return r.error();

                auto maxStack = br.readU2();
                auto maxLocals = br.readU2();
                auto codeLenRes = br.readU4();
                if (!maxStack || !maxLocals || !codeLenRes) {
                    return Error{ErrorCode::TruncatedInput, "Truncated Code header"};
                }
                std::uint32_t codeLen = codeLenRes.value();
                auto codeBytesRes = br.readBytes(codeLen);
                if (!codeBytesRes) return codeBytesRes.error();
                auto codeSpan = codeBytesRes.value();

                // Map bytecode PC -> LabelId
                std::unordered_map<std::uint32_t, LabelId> pcToLabel;
                LabelId nextLabel = 0;
                auto getOrCreateLabel = [&](std::uint32_t pc) -> LabelId {
                    auto [it, inserted] = pcToLabel.emplace(pc, nextLabel);
                    if (inserted) ++nextLabel;
                    return it->second;
                };

                // Read exception table
                struct RawTryCatch { std::uint16_t start, end, handler; std::string type; };
                std::vector<RawTryCatch> tryCatches;
                auto excLen = br.readU2();
                if (!excLen) return excLen.error();
                tryCatches.reserve(excLen.value());
                for (std::uint16_t e = 0; e < excLen.value(); ++e) {
                    auto sPc = br.readU2();
                    auto ePc = br.readU2();
                    auto hPc = br.readU2();
                    auto cType = br.readU2();
                    if (!sPc || !ePc || !hPc || !cType) {
                        return Error{ErrorCode::TruncatedInput, "Truncated exception_table"};
                    }
                    std::string catchType;
                    if (cType.value() != 0) {
                        auto ct = readClassName(cType.value());
                        if (!ct) return ct.error();
                        catchType = std::move(ct.value());
                    }
                    getOrCreateLabel(sPc.value());
                    getOrCreateLabel(ePc.value());
                    getOrCreateLabel(hPc.value());
                    tryCatches.push_back({sPc.value(), ePc.value(), hPc.value(), std::move(catchType)});
                }

                // Pre-scan code for jump targets
                {
                    ByteReader cr(codeSpan);
                    while (!cr.eof()) {
                        std::uint32_t pc = static_cast<std::uint32_t>(cr.offset());
                        std::uint8_t opcode = cr.readU1().value();
                        if (opcode == op::WIDE) {
                            auto subOp = cr.readU1();
                            if (!subOp) return subOp.error();
                            if (subOp.value() == op::IINC) {
                                if (auto sk = cr.skip(4); !sk) return sk.error();
                            } else {
                                if (auto sk = cr.skip(2); !sk) return sk.error();
                            }
                        } else if (opcode == op::TABLESWITCH) {
                            size_t pad = (4 - ((pc + 1) % 4)) % 4;
                            if (auto sk = cr.skip(pad); !sk) return sk.error();
                            auto dflt = cr.readI4();
                            auto lo = cr.readI4();
                            auto hi = cr.readI4();
                            if (!dflt || !lo || !hi) return Error{ErrorCode::TruncatedInput, "Truncated tableswitch"};
                            getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + dflt.value()));
                            std::int64_t cnt = static_cast<std::int64_t>(hi.value()) - static_cast<std::int64_t>(lo.value()) + 1;
                            for (std::int64_t k = 0; k < cnt; ++k) {
                                auto off = cr.readI4();
                                if (!off) return off.error();
                                getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off.value()));
                            }
                        } else if (opcode == op::LOOKUPSWITCH) {
                            size_t pad = (4 - ((pc + 1) % 4)) % 4;
                            if (auto sk = cr.skip(pad); !sk) return sk.error();
                            auto dflt = cr.readI4();
                            auto npairs = cr.readI4();
                            if (!dflt || !npairs) return Error{ErrorCode::TruncatedInput, "Truncated lookupswitch"};
                            getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + dflt.value()));
                            for (std::int32_t k = 0; k < npairs.value(); ++k) {
                                auto key = cr.readI4();
                                auto off = cr.readI4();
                                if (!key || !off) return Error{ErrorCode::TruncatedInput, "Truncated lookupswitch pair"};
                                getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off.value()));
                            }
                        } else if ((opcode >= op::IFEQ && opcode <= op::JSR) ||
                                   opcode == op::IFNULL || opcode == op::IFNONNULL) {
                            auto off = cr.readI2();
                            if (!off) return off.error();
                            getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off.value()));
                        } else if (opcode == op::GOTO_W || opcode == op::JSR_W) {
                            auto off = cr.readI4();
                            if (!off) return off.error();
                            getOrCreateLabel(static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off.value()));
                        } else {
                            // Skip operands by opcode
                            size_t skipBytes = 0;
                            if (opcode == op::BIPUSH || opcode == op::LDC ||
                                (opcode >= op::ILOAD && opcode <= op::ALOAD) ||
                                (opcode >= op::ISTORE && opcode <= op::ASTORE) ||
                                opcode == op::RET || opcode == op::NEWARRAY) {
                                skipBytes = 1;
                            } else if (opcode == op::SIPUSH || opcode == op::LDC_W || opcode == op::LDC2_W ||
                                       opcode == op::IINC || (opcode >= op::GETSTATIC && opcode <= op::INVOKESTATIC) ||
                                       opcode == op::NEW || opcode == op::ANEWARRAY ||
                                       opcode == op::CHECKCAST || opcode == op::INSTANCEOF) {
                                skipBytes = 2;
                            } else if (opcode == op::MULTIANEWARRAY) {
                                skipBytes = 3;
                            } else if (opcode == op::INVOKEINTERFACE || opcode == op::INVOKEDYNAMIC) {
                                skipBytes = 4;
                            }
                            if (skipBytes > 0) {
                                if (auto sk = cr.skip(skipBytes); !sk) return sk.error();
                            }
                        }
                    }
                }

                // Read Code sub-attributes (LineNumberTable, LocalVariableTable, StackMapTable)
                struct LineEntry { std::uint16_t pc, line; };
                struct LocalVarEntry { std::uint16_t startPc, len, index; std::string name, desc; };
                struct FrameEntry {
                    std::uint32_t pc;
                    std::vector<VerificationType> locals;
                    std::vector<VerificationType> stack;
                };
                std::vector<LineEntry> lineNumbers;
                std::vector<LocalVarEntry> localVars;
                std::vector<FrameEntry> frames;

                auto codeAttrCnt = br.readU2();
                if (!codeAttrCnt) return codeAttrCnt.error();
                for (std::uint16_t ca = 0; ca < codeAttrCnt.value(); ++ca) {
                    auto caNameIdx = br.readU2();
                    auto caLen = br.readU4();
                    if (!caNameIdx || !caLen) return Error{ErrorCode::TruncatedInput, "Truncated Code sub-attr"};
                    size_t caNext = br.offset() + caLen.value();
                    auto caName = readUtf8(caNameIdx.value());
                    if (!caName) return caName.error();

                    if (caName.value() == "LineNumberTable" && !(flags & ReaderFlags::SkipDebug)) {
                        auto cnt = br.readU2();
                        if (!cnt) return cnt.error();
                        for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                            auto pc = br.readU2();
                            auto ln = br.readU2();
                            if (!pc || !ln) return Error{ErrorCode::TruncatedInput, "Truncated LineNumberTable"};
                            getOrCreateLabel(pc.value());
                            lineNumbers.push_back({pc.value(), ln.value()});
                        }
                    } else if (caName.value() == "LocalVariableTable" && !(flags & ReaderFlags::SkipDebug)) {
                        auto cnt = br.readU2();
                        if (!cnt) return cnt.error();
                        for (std::uint16_t k = 0; k < cnt.value(); ++k) {
                            auto sPc = br.readU2();
                            auto len = br.readU2();
                            auto nIdx = br.readU2();
                            auto dIdx = br.readU2();
                            auto idx = br.readU2();
                            if (!sPc || !len || !nIdx || !dIdx || !idx) {
                                return Error{ErrorCode::TruncatedInput, "Truncated LocalVariableTable"};
                            }
                            auto n = readUtf8(nIdx.value());
                            auto d = readUtf8(dIdx.value());
                            if (!n) return n.error();
                            if (!d) return d.error();
                            getOrCreateLabel(sPc.value());
                            getOrCreateLabel(static_cast<std::uint32_t>(sPc.value()) + len.value());
                            localVars.push_back({sPc.value(), len.value(), idx.value(),
                                                 std::move(n.value()), std::move(d.value())});
                        }
                    } else if (caName.value() == "StackMapTable" && !(flags & ReaderFlags::SkipFrames)) {
                        auto numEntries = br.readU2();
                        if (!numEntries) return numEntries.error();
                        std::vector<VerificationType> curLocals =
                            initialLocalTypes(className_, mAcc.value(), mName.value(), mDesc.value());
                        // Strip Top markers after Long/Double for compressed locals representation?
                        // Actually, keep 1-slot per VerificationType (without Top after Long/Double) for symbolic frame!
                        std::vector<VerificationType> symLocals;
                        for (size_t li = 0; li < curLocals.size(); ++li) {
                            symLocals.push_back(curLocals[li]);
                            if (curLocals[li].tag == VerificationTag::Long ||
                                curLocals[li].tag == VerificationTag::Double) {
                                ++li; // skip paired Top
                            }
                        }

                        auto readVType = [&]() -> Result<VerificationType> {
                            auto t = br.readU1();
                            if (!t) return t.error();
                            VerificationType vt;
                            vt.tag = static_cast<VerificationTag>(t.value());
                            if (vt.tag == VerificationTag::Object) {
                                auto cIdx = br.readU2();
                                if (!cIdx) return cIdx.error();
                                auto cn = readClassName(cIdx.value());
                                if (!cn) return cn.error();
                                vt.className = std::move(cn.value());
                            } else if (vt.tag == VerificationTag::Uninitialized) {
                                auto off = br.readU2();
                                if (!off) return off.error();
                                vt.uninitializedLabel = getOrCreateLabel(off.value());
                            }
                            return vt;
                        };

                        std::int32_t prevPc = -1;
                        for (std::uint16_t k = 0; k < numEntries.value(); ++k) {
                            auto fTypeRes = br.readU1();
                            if (!fTypeRes) return fTypeRes.error();
                            std::uint8_t fType = fTypeRes.value();
                            std::uint32_t offsetDelta = 0;
                            std::vector<VerificationType> stack;

                            if (fType <= 63) {
                                offsetDelta = fType;
                            } else if (fType <= 127) {
                                offsetDelta = fType - 64;
                                auto sv = readVType();
                                if (!sv) return sv.error();
                                stack.push_back(std::move(sv.value()));
                            } else if (fType == 247) {
                                auto od = br.readU2();
                                if (!od) return od.error();
                                offsetDelta = od.value();
                                auto sv = readVType();
                                if (!sv) return sv.error();
                                stack.push_back(std::move(sv.value()));
                            } else if (fType >= 248 && fType <= 250) {
                                auto od = br.readU2();
                                if (!od) return od.error();
                                offsetDelta = od.value();
                                std::size_t chop = 251 - fType;
                                for (std::size_t c = 0; c < chop && !symLocals.empty(); ++c) {
                                    symLocals.pop_back();
                                }
                            } else if (fType == 251) {
                                auto od = br.readU2();
                                if (!od) return od.error();
                                offsetDelta = od.value();
                            } else if (fType >= 252 && fType <= 254) {
                                auto od = br.readU2();
                                if (!od) return od.error();
                                offsetDelta = od.value();
                                std::size_t app = fType - 251;
                                for (std::size_t c = 0; c < app; ++c) {
                                    auto lv = readVType();
                                    if (!lv) return lv.error();
                                    symLocals.push_back(std::move(lv.value()));
                                }
                            } else if (fType == 255) {
                                auto od = br.readU2();
                                auto nLoc = br.readU2();
                                if (!od || !nLoc) return Error{ErrorCode::TruncatedInput, "Truncated full_frame"};
                                offsetDelta = od.value();
                                symLocals.clear();
                                for (std::uint16_t c = 0; c < nLoc.value(); ++c) {
                                    auto lv = readVType();
                                    if (!lv) return lv.error();
                                    symLocals.push_back(std::move(lv.value()));
                                }
                                auto nStk = br.readU2();
                                if (!nStk) return nStk.error();
                                for (std::uint16_t c = 0; c < nStk.value(); ++c) {
                                    auto sv = readVType();
                                    if (!sv) return sv.error();
                                    stack.push_back(std::move(sv.value()));
                                }
                            } else {
                                return Error{ErrorCode::VerificationError, "Reserved StackMapTable frame_type"};
                            }

                            std::uint32_t pc = (prevPc < 0)
                                ? offsetDelta
                                : static_cast<std::uint32_t>(prevPc) + offsetDelta + 1;
                            prevPc = static_cast<std::int32_t>(pc);
                            getOrCreateLabel(pc);
                            frames.push_back(FrameEntry{pc, symLocals, std::move(stack)});
                        }
                    }
                    if (auto r = br.seek(caNext); !r) return r.error();
                }

                // Index frames and lines by PC for inline emission
                std::unordered_map<std::uint32_t, const FrameEntry*> pcToFrame;
                for (const auto& f : frames) pcToFrame[f.pc] = &f;

                std::unordered_map<std::uint32_t, std::vector<std::uint16_t>> pcToLines;
                for (const auto& ln : lineNumbers) pcToLines[ln.pc].push_back(ln.line);

                mv->visitCode();
                for (const auto& tc : tryCatches) {
                    mv->visitTryCatchBlock(pcToLabel[tc.start], pcToLabel[tc.end],
                                           pcToLabel[tc.handler], tc.type);
                }

                // Decode bytecode stream
                ByteReader cr(codeSpan);
                while (!cr.eof()) {
                    std::uint32_t pc = static_cast<std::uint32_t>(cr.offset());
                    if (auto it = pcToLabel.find(pc); it != pcToLabel.end()) {
                        mv->visitLabel(it->second);
                    }
                    if (auto it = pcToFrame.find(pc); it != pcToFrame.end()) {
                        mv->visitFrame(it->second->locals, it->second->stack);
                    }
                    if (auto it = pcToLines.find(pc); it != pcToLines.end()) {
                        LabelId lbl = pcToLabel[pc];
                        for (auto lineNum : it->second) mv->visitLineNumber(lineNum, lbl);
                    }

                    std::uint8_t opcode = cr.readU1().value();
                    if (opcode == op::WIDE) {
                        std::uint8_t subOp = cr.readU1().value();
                        std::uint16_t idx = cr.readU2().value();
                        if (subOp == op::IINC) {
                            std::int16_t inc = cr.readI2().value();
                            mv->visitIincInsn(idx, inc);
                        } else {
                            mv->visitVarInsn(subOp, idx);
                        }
                    } else if (opcode == op::BIPUSH) {
                        mv->visitIntInsn(opcode, cr.readI1().value());
                    } else if (opcode == op::SIPUSH) {
                        mv->visitIntInsn(opcode, cr.readI2().value());
                    } else if (opcode == op::NEWARRAY) {
                        mv->visitIntInsn(opcode, cr.readU1().value());
                    } else if (opcode == op::LDC) {
                        auto val = readLdcConstant(cr.readU1().value());
                        if (!val) return val.error();
                        mv->visitLdcInsn(val.value());
                    } else if (opcode == op::LDC_W || opcode == op::LDC2_W) {
                        auto val = readLdcConstant(cr.readU2().value());
                        if (!val) return val.error();
                        mv->visitLdcInsn(val.value());
                    } else if ((opcode >= op::ILOAD && opcode <= op::ALOAD) ||
                               (opcode >= op::ISTORE && opcode <= op::ASTORE) ||
                               opcode == op::RET) {
                        mv->visitVarInsn(opcode, cr.readU1().value());
                    } else if (opcode >= op::ILOAD_0 && opcode <= op::ALOAD_3) {
                        std::uint8_t base = static_cast<std::uint8_t>(op::ILOAD + ((opcode - op::ILOAD_0) / 4));
                        std::uint16_t idx = static_cast<std::uint16_t>((opcode - op::ILOAD_0) % 4);
                        mv->visitVarInsn(base, idx);
                    } else if (opcode >= op::ISTORE_0 && opcode <= op::ASTORE_3) {
                        std::uint8_t base = static_cast<std::uint8_t>(op::ISTORE + ((opcode - op::ISTORE_0) / 4));
                        std::uint16_t idx = static_cast<std::uint16_t>((opcode - op::ISTORE_0) % 4);
                        mv->visitVarInsn(base, idx);
                    } else if (opcode == op::IINC) {
                        std::uint16_t idx = cr.readU1().value();
                        std::int16_t inc = cr.readI1().value();
                        mv->visitIincInsn(idx, inc);
                    } else if ((opcode >= op::IFEQ && opcode <= op::JSR) ||
                               opcode == op::IFNULL || opcode == op::IFNONNULL) {
                        std::int16_t off = cr.readI2().value();
                        std::uint32_t target = static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off);
                        mv->visitJumpInsn(opcode, pcToLabel[target]);
                    } else if (opcode == op::GOTO_W || opcode == op::JSR_W) {
                        std::int32_t off = cr.readI4().value();
                        std::uint32_t target = static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off);
                        std::uint8_t normOp = (opcode == op::GOTO_W) ? op::GOTO : op::JSR;
                        mv->visitJumpInsn(normOp, pcToLabel[target]);
                    } else if (opcode == op::TABLESWITCH) {
                        size_t pad = (4 - ((pc + 1) % 4)) % 4;
                        if (auto r = cr.skip(pad); !r) return r.error();
                        std::int32_t dfltOff = cr.readI4().value();
                        std::int32_t lo = cr.readI4().value();
                        std::int32_t hi = cr.readI4().value();
                        LabelId dfltLbl = pcToLabel[static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + dfltOff)];
                        std::vector<LabelId> lbls;
                        std::int64_t cnt = static_cast<std::int64_t>(hi) - static_cast<std::int64_t>(lo) + 1;
                        lbls.reserve(static_cast<size_t>(cnt));
                        for (std::int64_t k = 0; k < cnt; ++k) {
                            std::int32_t off = cr.readI4().value();
                            lbls.push_back(pcToLabel[static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off)]);
                        }
                        mv->visitTableSwitchInsn(lo, hi, dfltLbl, lbls);
                    } else if (opcode == op::LOOKUPSWITCH) {
                        size_t pad = (4 - ((pc + 1) % 4)) % 4;
                        if (auto r = cr.skip(pad); !r) return r.error();
                        std::int32_t dfltOff = cr.readI4().value();
                        std::int32_t npairs = cr.readI4().value();
                        LabelId dfltLbl = pcToLabel[static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + dfltOff)];
                        std::vector<std::int32_t> keys;
                        std::vector<LabelId> lbls;
                        keys.reserve(static_cast<size_t>(npairs));
                        lbls.reserve(static_cast<size_t>(npairs));
                        for (std::int32_t k = 0; k < npairs; ++k) {
                            keys.push_back(cr.readI4().value());
                            std::int32_t off = cr.readI4().value();
                            lbls.push_back(pcToLabel[static_cast<std::uint32_t>(static_cast<std::int32_t>(pc) + off)]);
                        }
                        mv->visitLookupSwitchInsn(dfltLbl, keys, lbls);
                    } else if (opcode >= op::GETSTATIC && opcode <= op::PUTFIELD) {
                        std::uint16_t cpIdx = cr.readU2().value();
                        ByteReader fr(data_);
                        if (auto r = fr.seek(cp_[cpIdx].offset); !r) return r.error();
                        auto cIdx = fr.readU2().value();
                        auto ntIdx = fr.readU2().value();
                        auto owner = readClassName(cIdx);
                        auto nt = readNameAndType(ntIdx);
                        if (!owner) return owner.error();
                        if (!nt) return nt.error();
                        mv->visitFieldInsn(opcode, owner.value(), nt.value().first, nt.value().second);
                    } else if (opcode >= op::INVOKEVIRTUAL && opcode <= op::INVOKESTATIC) {
                        std::uint16_t cpIdx = cr.readU2().value();
                        bool isIface = (cp_[cpIdx].tag == static_cast<std::uint8_t>(ConstantTag::InterfaceMethodref));
                        ByteReader mr(data_);
                        if (auto r = mr.seek(cp_[cpIdx].offset); !r) return r.error();
                        auto cIdx = mr.readU2().value();
                        auto ntIdx = mr.readU2().value();
                        auto owner = readClassName(cIdx);
                        auto nt = readNameAndType(ntIdx);
                        if (!owner) return owner.error();
                        if (!nt) return nt.error();
                        mv->visitMethodInsn(opcode, owner.value(), nt.value().first, nt.value().second, isIface);
                    } else if (opcode == op::INVOKEINTERFACE) {
                        std::uint16_t cpIdx = cr.readU2().value();
                        if (auto r = cr.skip(2); !r) return r.error(); // count + 0
                        ByteReader mr(data_);
                        if (auto r = mr.seek(cp_[cpIdx].offset); !r) return r.error();
                        auto cIdx = mr.readU2().value();
                        auto ntIdx = mr.readU2().value();
                        auto owner = readClassName(cIdx);
                        auto nt = readNameAndType(ntIdx);
                        if (!owner) return owner.error();
                        if (!nt) return nt.error();
                        mv->visitMethodInsn(opcode, owner.value(), nt.value().first, nt.value().second, true);
                    } else if (opcode == op::INVOKEDYNAMIC) {
                        std::uint16_t cpIdx = cr.readU2().value();
                        if (auto r = cr.skip(2); !r) return r.error(); // 0, 0
                        ByteReader idr(data_);
                        if (auto r = idr.seek(cp_[cpIdx].offset); !r) return r.error();
                        auto bsmIdx = idr.readU2().value();
                        auto ntIdx = idr.readU2().value();
                        if (bsmIdx >= bootstrapMethods_.size()) {
                            return Error{ErrorCode::InvalidConstantPool, "BootstrapMethod index out of bounds"};
                        }
                        auto nt = readNameAndType(ntIdx);
                        if (!nt) return nt.error();
                        mv->visitInvokeDynamicInsn(nt.value().first, nt.value().second,
                                                   bootstrapMethods_[bsmIdx].bsm,
                                                   bootstrapMethods_[bsmIdx].args);
                    } else if (opcode == op::NEW || opcode == op::ANEWARRAY ||
                               opcode == op::CHECKCAST || opcode == op::INSTANCEOF) {
                        auto cIdx = cr.readU2().value();
                        auto t = readClassName(cIdx);
                        if (!t) return t.error();
                        mv->visitTypeInsn(opcode, t.value());
                    } else if (opcode == op::MULTIANEWARRAY) {
                        auto cIdx = cr.readU2().value();
                        auto dims = cr.readU1().value();
                        auto t = readClassName(cIdx);
                        if (!t) return t.error();
                        mv->visitMultiANewArrayInsn(t.value(), dims);
                    } else {
                        mv->visitInsn(opcode);
                    }
                }

                // Emit end-of-code label if referenced (e.g. try-catch end_pc == codeLen or LocalVar end)
                if (auto it = pcToLabel.find(codeLen); it != pcToLabel.end()) {
                    mv->visitLabel(it->second);
                }

                for (const auto& lv : localVars) {
                    mv->visitLocalVariable(lv.name, lv.desc, {},
                                           pcToLabel[lv.startPc],
                                           pcToLabel[static_cast<std::uint32_t>(lv.startPc) + lv.len],
                                           lv.index);
                }

                mv->visitMaxs(maxStack.value(), maxLocals.value());
                if (auto r = br.seek(savedPos); !r) return r.error();
            }

            mv->visitEnd();
        }
    }

    visitor.visitEnd();
    return Result<void>::ok();
}

} // namespace cppasm
