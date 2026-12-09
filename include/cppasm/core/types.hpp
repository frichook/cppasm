#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace cppasm {

enum class ErrorCode {
    None = 0,
    TruncatedInput,
    InvalidMagic,
    UnsupportedVersion,
    InvalidConstantPool,
    InvalidMutf8,
    InvalidOpcode,
    InvalidDescriptor,
    CodeTooLarge,
    VisitorProtocolError,
    VerificationError,
    IoError,
    ZipError
};

struct Error {
    ErrorCode code{ErrorCode::None};
    std::string message{};
};

template <typename T, typename E = Error>
class [[nodiscard]] Result {
public:
    Result(const T& val) : data_(val) {}
    Result(T&& val) : data_(std::move(val)) {}
    Result(const E& err) : data_(err) {}
    Result(E&& err) : data_(std::move(err)) {}

    [[nodiscard]] bool has_value() const noexcept { return std::holds_alternative<T>(data_); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }

    [[nodiscard]] T& value() & { return std::get<T>(data_); }
    [[nodiscard]] const T& value() const & { return std::get<T>(data_); }
    [[nodiscard]] T&& value() && { return std::get<T>(std::move(data_)); }

    [[nodiscard]] E& error() & { return std::get<E>(data_); }
    [[nodiscard]] const E& error() const & { return std::get<E>(data_); }

private:
    std::variant<T, E> data_;
};

template <typename E>
class [[nodiscard]] Result<void, E> {
public:
    Result() = default;
    Result(const E& err) : err_(err) {}
    Result(E&& err) : err_(std::move(err)) {}

    [[nodiscard]] static Result ok() { return Result{}; }
    [[nodiscard]] bool has_value() const noexcept { return !err_.has_value(); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }

    [[nodiscard]] const E& error() const & { return *err_; }

private:
    std::optional<E> err_{};
};

namespace AccessFlags {
inline constexpr std::uint16_t ACC_PUBLIC       = 0x0001;
inline constexpr std::uint16_t ACC_PRIVATE      = 0x0002;
inline constexpr std::uint16_t ACC_PROTECTED    = 0x0004;
inline constexpr std::uint16_t ACC_STATIC       = 0x0008;
inline constexpr std::uint16_t ACC_FINAL        = 0x0010;
inline constexpr std::uint16_t ACC_SUPER        = 0x0020;
inline constexpr std::uint16_t ACC_SYNCHRONIZED = 0x0020;
inline constexpr std::uint16_t ACC_OPEN         = 0x0020;
inline constexpr std::uint16_t ACC_TRANSITIVE   = 0x0020;
inline constexpr std::uint16_t ACC_VOLATILE     = 0x0040;
inline constexpr std::uint16_t ACC_BRIDGE       = 0x0040;
inline constexpr std::uint16_t ACC_STATIC_PHASE = 0x0040;
inline constexpr std::uint16_t ACC_VARARGS      = 0x0080;
inline constexpr std::uint16_t ACC_TRANSIENT    = 0x0080;
inline constexpr std::uint16_t ACC_NATIVE       = 0x0100;
inline constexpr std::uint16_t ACC_INTERFACE    = 0x0200;
inline constexpr std::uint16_t ACC_ABSTRACT     = 0x0400;
inline constexpr std::uint16_t ACC_STRICT       = 0x0800;
inline constexpr std::uint16_t ACC_SYNTHETIC    = 0x1000;
inline constexpr std::uint16_t ACC_ANNOTATION   = 0x2000;
inline constexpr std::uint16_t ACC_ENUM         = 0x4000;
inline constexpr std::uint16_t ACC_MANDATED     = 0x8000;
inline constexpr std::uint16_t ACC_MODULE       = 0x8000;
inline constexpr std::uint16_t ACC_RECORD       = 0x10000 & 0xFFFF; // Marker handled via Record attr
} // namespace AccessFlags

namespace ClassVersion {
inline constexpr std::uint32_t Java6  = 50;
inline constexpr std::uint32_t Java7  = 51;
inline constexpr std::uint32_t Java8  = 52;
inline constexpr std::uint32_t Java9  = 53;
inline constexpr std::uint32_t Java11 = 55;
inline constexpr std::uint32_t Java17 = 61;
inline constexpr std::uint32_t Java21 = 65;
inline constexpr std::uint32_t Java23 = 67;
inline constexpr std::uint32_t PreviewFlag = 0xFFFF0000u;

[[nodiscard]] constexpr std::uint16_t majorVersion(std::uint32_t v) noexcept {
    return static_cast<std::uint16_t>(v & 0xFFFFu);
}
[[nodiscard]] constexpr std::uint16_t minorVersion(std::uint32_t v) noexcept {
    return static_cast<std::uint16_t>((v >> 16) & 0xFFFFu);
}
[[nodiscard]] constexpr std::uint32_t makeVersion(std::uint16_t major, std::uint16_t minor = 0) noexcept {
    return (static_cast<std::uint32_t>(minor) << 16) | static_cast<std::uint32_t>(major);
}
} // namespace ClassVersion

enum class ConstantTag : std::uint8_t {
    Utf8               = 1,
    Integer            = 3,
    Float              = 4,
    Long               = 5,
    Double             = 6,
    Class              = 7,
    String             = 8,
    Fieldref           = 9,
    Methodref          = 10,
    InterfaceMethodref = 11,
    NameAndType        = 12,
    MethodHandle       = 15,
    MethodType         = 16,
    Dynamic            = 17,
    InvokeDynamic      = 18,
    Module             = 19,
    Package            = 20
};

enum class RefKind : std::uint8_t {
    GetField         = 1,
    GetStatic        = 2,
    PutField         = 3,
    PutStatic        = 4,
    InvokeVirtual    = 5,
    InvokeStatic     = 6,
    InvokeSpecial    = 7,
    NewInvokeSpecial = 8,
    InvokeInterface  = 9
};

enum class VerificationTag : std::uint8_t {
    Top               = 0,
    Integer           = 1,
    Float             = 2,
    Double            = 3,
    Long              = 4,
    Null              = 5,
    UninitializedThis = 6,
    Object            = 7,
    Uninitialized     = 8
};

using LabelId = std::uint32_t;
inline constexpr LabelId INVALID_LABEL = 0xFFFFFFFFu;

struct VerificationType {
    VerificationTag tag{VerificationTag::Top};
    std::string className{};          // For VerificationTag::Object
    LabelId uninitializedLabel{INVALID_LABEL}; // For VerificationTag::Uninitialized

    bool operator==(const VerificationType& o) const noexcept {
        return tag == o.tag && className == o.className && uninitializedLabel == o.uninitializedLabel;
    }
};

struct TypeConstant {
    std::string descriptor{};
    bool operator==(const TypeConstant&) const = default;
};

struct MethodTypeConstant {
    std::string descriptor{};
    bool operator==(const MethodTypeConstant&) const = default;
};

struct MethodHandle {
    RefKind kind{RefKind::InvokeStatic};
    std::string owner{};
    std::string name{};
    std::string descriptor{};
    bool isInterface{false};
    bool operator==(const MethodHandle&) const = default;
};

struct DynamicConstant;

using BootstrapArg = std::variant<
    std::int32_t,
    float,
    std::int64_t,
    double,
    std::string,
    TypeConstant,
    MethodTypeConstant,
    MethodHandle
>;

struct DynamicConstant {
    std::string name{};
    std::string descriptor{};
    MethodHandle bsm{};
    std::vector<BootstrapArg> bsmArgs{};
    bool operator==(const DynamicConstant&) const = default;
};

using LdcValue = std::variant<
    std::int32_t,
    float,
    std::int64_t,
    double,
    std::string,
    TypeConstant,
    MethodTypeConstant,
    MethodHandle,
    DynamicConstant
>;

struct EnumConstValue {
    std::string descriptor{};
    std::string constName{};
    bool operator==(const EnumConstValue&) const = default;
};

struct ClassLiteralValue {
    std::string descriptor{};
    bool operator==(const ClassLiteralValue&) const = default;
};

struct PrimitiveAnnoValue {
    char tag{'I'}; // 'B','C','I','S','Z','F','J','D','s'
    std::variant<std::int32_t, float, std::int64_t, double, std::string> value{};
    bool operator==(const PrimitiveAnnoValue&) const = default;
};

struct AnnotationNode;

struct AnnotationValue {
    std::variant<
        PrimitiveAnnoValue,
        EnumConstValue,
        ClassLiteralValue,
        std::shared_ptr<AnnotationNode>,
        std::vector<AnnotationValue>
    > data;

    [[nodiscard]] static AnnotationValue ofString(std::string s) {
        return AnnotationValue{PrimitiveAnnoValue{'s', std::move(s)}};
    }
    [[nodiscard]] static AnnotationValue ofInt(std::int32_t v) {
        return AnnotationValue{PrimitiveAnnoValue{'I', v}};
    }
    [[nodiscard]] static AnnotationValue ofByte(std::int8_t v) {
        return AnnotationValue{PrimitiveAnnoValue{'B', static_cast<std::int32_t>(v)}};
    }
    [[nodiscard]] static AnnotationValue ofChar(std::uint16_t v) {
        return AnnotationValue{PrimitiveAnnoValue{'C', static_cast<std::int32_t>(v)}};
    }
    [[nodiscard]] static AnnotationValue ofShort(std::int16_t v) {
        return AnnotationValue{PrimitiveAnnoValue{'S', static_cast<std::int32_t>(v)}};
    }
    [[nodiscard]] static AnnotationValue ofBool(bool v) {
        return AnnotationValue{PrimitiveAnnoValue{'Z', static_cast<std::int32_t>(v ? 1 : 0)}};
    }
    [[nodiscard]] static AnnotationValue ofFloat(float v) {
        return AnnotationValue{PrimitiveAnnoValue{'F', v}};
    }
    [[nodiscard]] static AnnotationValue ofLong(std::int64_t v) {
        return AnnotationValue{PrimitiveAnnoValue{'J', v}};
    }
    [[nodiscard]] static AnnotationValue ofDouble(double v) {
        return AnnotationValue{PrimitiveAnnoValue{'D', v}};
    }
    [[nodiscard]] static AnnotationValue ofEnum(std::string desc, std::string constName) {
        return AnnotationValue{EnumConstValue{std::move(desc), std::move(constName)}};
    }
    [[nodiscard]] static AnnotationValue ofClass(std::string desc) {
        return AnnotationValue{ClassLiteralValue{std::move(desc)}};
    }
    [[nodiscard]] static AnnotationValue ofAnnotation(AnnotationNode nested);
    [[nodiscard]] static AnnotationValue ofArray(std::vector<AnnotationValue> elems) {
        return AnnotationValue{std::move(elems)};
    }
};

struct AnnotationNode {
    std::string descriptor{};
    bool visible{true};
    std::vector<std::pair<std::string, AnnotationValue>> values{};

    [[nodiscard]] static AnnotationNode create(std::string desc, bool isVisible = true) {
        return AnnotationNode{std::move(desc), isVisible, {}};
    }

    AnnotationNode& put(std::string key, AnnotationValue val) & {
        for (auto& [k, v] : values) {
            if (k == key) {
                v = std::move(val);
                return *this;
            }
        }
        values.emplace_back(std::move(key), std::move(val));
        return *this;
    }
    AnnotationNode&& put(std::string key, AnnotationValue val) && {
        return std::move(put(std::move(key), std::move(val)));
    }

    [[nodiscard]] AnnotationValue* findValue(std::string_view key) noexcept {
        for (auto& [k, v] : values) {
            if (k == key) return &v;
        }
        return nullptr;
    }
    [[nodiscard]] const AnnotationValue* findValue(std::string_view key) const noexcept {
        for (const auto& [k, v] : values) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

inline AnnotationValue AnnotationValue::ofAnnotation(AnnotationNode nested) {
    return AnnotationValue{std::make_shared<AnnotationNode>(std::move(nested))};
}

struct InnerClassInfo {
    std::string name{};
    std::string outerName{};
    std::string innerName{};
    std::uint16_t access{0};
};

struct RecordComponentInfo {
    std::string name{};
    std::string descriptor{};
    std::string signature{};
    std::vector<AnnotationNode> annotations{};
};

struct MethodParameterInfo {
    std::string name{};
    std::uint16_t access{0};
};

struct RawAttribute {
    std::string name{};
    std::vector<std::byte> data{};
};

struct WriterFlags {
    static constexpr std::uint32_t None          = 0;
    static constexpr std::uint32_t ComputeMaxs   = 1u << 0;
    static constexpr std::uint32_t ComputeFrames = 1u << 1;
};

struct ReaderFlags {
    static constexpr std::uint32_t None        = 0;
    static constexpr std::uint32_t SkipCode    = 1u << 0;
    static constexpr std::uint32_t SkipDebug   = 1u << 1;
    static constexpr std::uint32_t SkipFrames  = 1u << 2;
};

} // namespace cppasm
