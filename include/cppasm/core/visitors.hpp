#pragma once
#include "cppasm/core/types.hpp"
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cppasm {

// DIP abstraction for COMPUTE_FRAMES common superclass resolution.
class ITypeHierarchyProvider {
public:
    virtual ~ITypeHierarchyProvider() = default;
    [[nodiscard]] virtual std::string getCommonSuperClass(
        std::string_view type1, std::string_view type2) const = 0;
};

class DefaultTypeHierarchyProvider final : public ITypeHierarchyProvider {
public:
    [[nodiscard]] std::string getCommonSuperClass(
        std::string_view type1, std::string_view type2) const override;
};

class IFieldVisitor {
public:
    virtual ~IFieldVisitor() = default;
    virtual void visitConstantValue(const LdcValue& value) = 0;
    virtual void visitAnnotation(const AnnotationNode& annotation) = 0;
    virtual void visitSignature(std::string_view signature) = 0;
    virtual void visitDeprecated() = 0;
    virtual void visitSynthetic() = 0;
    virtual void visitRawAttribute(std::string_view name, std::span<const std::byte> data) = 0;
    virtual void visitEnd() = 0;
};

class IMethodVisitor {
public:
    virtual ~IMethodVisitor() = default;

    virtual void visitSignature(std::string_view signature) = 0;
    virtual void visitAnnotation(const AnnotationNode& annotation) = 0;
    virtual void visitParameterAnnotation(std::uint8_t paramIndex, const AnnotationNode& annotation) = 0;
    virtual void visitAnnotationDefault(const AnnotationValue& value) = 0;
    virtual void visitExceptions(std::span<const std::string_view> exceptions) = 0;
    virtual void visitDeprecated() = 0;
    virtual void visitSynthetic() = 0;
    virtual void visitParameter(std::string_view name, std::uint16_t access) = 0;
    virtual void visitRawAttribute(std::string_view name, std::span<const std::byte> data) = 0;

    virtual void visitCode() = 0;
    virtual void visitInsn(std::uint8_t opcode) = 0;
    virtual void visitIntInsn(std::uint8_t opcode, std::int16_t operand) = 0;
    virtual void visitVarInsn(std::uint8_t opcode, std::uint16_t varIndex) = 0;
    virtual void visitTypeInsn(std::uint8_t opcode, std::string_view type) = 0;
    virtual void visitFieldInsn(std::uint8_t opcode, std::string_view owner,
                                std::string_view name, std::string_view descriptor) = 0;
    virtual void visitMethodInsn(std::uint8_t opcode, std::string_view owner,
                                 std::string_view name, std::string_view descriptor,
                                 bool isInterface) = 0;
    virtual void visitInvokeDynamicInsn(std::string_view name, std::string_view descriptor,
                                        const MethodHandle& bsm,
                                        const std::vector<BootstrapArg>& bsmArgs) = 0;
    virtual void visitJumpInsn(std::uint8_t opcode, LabelId label) = 0;
    virtual void visitLabel(LabelId label) = 0;
    virtual void visitLdcInsn(const LdcValue& value) = 0;
    virtual void visitIincInsn(std::uint16_t varIndex, std::int16_t increment) = 0;
    virtual void visitTableSwitchInsn(std::int32_t minVal, std::int32_t maxVal,
                                      LabelId dflt, std::span<const LabelId> labels) = 0;
    virtual void visitLookupSwitchInsn(LabelId dflt, std::span<const std::int32_t> keys,
                                       std::span<const LabelId> labels) = 0;
    virtual void visitMultiANewArrayInsn(std::string_view descriptor, std::uint8_t numDimensions) = 0;

    virtual void visitTryCatchBlock(LabelId start, LabelId end, LabelId handler,
                                    std::string_view type) = 0;
    virtual void visitFrame(std::span<const VerificationType> locals,
                            std::span<const VerificationType> stack) = 0;
    virtual void visitLineNumber(std::uint16_t line, LabelId start) = 0;
    virtual void visitLocalVariable(std::string_view name, std::string_view descriptor,
                                    std::string_view signature, LabelId start,
                                    LabelId end, std::uint16_t index) = 0;
    virtual void visitCodeRawAttribute(std::string_view name, std::span<const std::byte> data) = 0;
    virtual void visitMaxs(std::uint16_t maxStack, std::uint16_t maxLocals) = 0;
    virtual void visitEnd() = 0;
};

class IClassVisitor {
public:
    virtual ~IClassVisitor() = default;

    virtual void visit(std::uint32_t version, std::uint16_t access,
                       std::string_view name, std::string_view signature,
                       std::string_view superName,
                       std::span<const std::string_view> interfaces) = 0;
    virtual void visitSource(std::string_view source, std::string_view debug) = 0;
    virtual void visitNestHost(std::string_view nestHost) = 0;
    virtual void visitOuterClass(std::string_view owner, std::string_view name,
                                 std::string_view descriptor) = 0;
    virtual void visitAnnotation(const AnnotationNode& annotation) = 0;
    virtual void visitDeprecated() = 0;
    virtual void visitSynthetic() = 0;
    virtual void visitNestMember(std::string_view nestMember) = 0;
    virtual void visitPermittedSubclass(std::string_view permittedSubclass) = 0;
    virtual void visitInnerClass(std::string_view name, std::string_view outerName,
                                 std::string_view innerName, std::uint16_t access) = 0;
    virtual void visitRecordComponent(const RecordComponentInfo& component) = 0;
    virtual void visitRawAttribute(std::string_view name, std::span<const std::byte> data) = 0;

    [[nodiscard]] virtual std::unique_ptr<IFieldVisitor> visitField(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature) = 0;
    [[nodiscard]] virtual std::unique_ptr<IMethodVisitor> visitMethod(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature,
        std::span<const std::string_view> exceptions) = 0;
    virtual void visitEnd() = 0;
};

// Delegating base adapters (OCP / Decorator pattern)
class FieldVisitorAdapter : public IFieldVisitor {
public:
    explicit FieldVisitorAdapter(std::unique_ptr<IFieldVisitor> next = nullptr) noexcept
        : next_(std::move(next)) {}

    void visitConstantValue(const LdcValue& v) override { if (next_) next_->visitConstantValue(v); }
    void visitAnnotation(const AnnotationNode& a) override { if (next_) next_->visitAnnotation(a); }
    void visitSignature(std::string_view s) override { if (next_) next_->visitSignature(s); }
    void visitDeprecated() override { if (next_) next_->visitDeprecated(); }
    void visitSynthetic() override { if (next_) next_->visitSynthetic(); }
    void visitRawAttribute(std::string_view n, std::span<const std::byte> d) override {
        if (next_) next_->visitRawAttribute(n, d);
    }
    void visitEnd() override { if (next_) next_->visitEnd(); }

protected:
    std::unique_ptr<IFieldVisitor> next_;
};

class MethodVisitorAdapter : public IMethodVisitor {
public:
    explicit MethodVisitorAdapter(std::unique_ptr<IMethodVisitor> next = nullptr) noexcept
        : next_(std::move(next)) {}

    void visitSignature(std::string_view s) override { if (next_) next_->visitSignature(s); }
    void visitAnnotation(const AnnotationNode& a) override { if (next_) next_->visitAnnotation(a); }
    void visitParameterAnnotation(std::uint8_t idx, const AnnotationNode& a) override {
        if (next_) next_->visitParameterAnnotation(idx, a);
    }
    void visitAnnotationDefault(const AnnotationValue& v) override {
        if (next_) next_->visitAnnotationDefault(v);
    }
    void visitExceptions(std::span<const std::string_view> e) override { if (next_) next_->visitExceptions(e); }
    void visitDeprecated() override { if (next_) next_->visitDeprecated(); }
    void visitSynthetic() override { if (next_) next_->visitSynthetic(); }
    void visitParameter(std::string_view n, std::uint16_t a) override { if (next_) next_->visitParameter(n, a); }
    void visitRawAttribute(std::string_view n, std::span<const std::byte> d) override {
        if (next_) next_->visitRawAttribute(n, d);
    }
    void visitCode() override { if (next_) next_->visitCode(); }
    void visitInsn(std::uint8_t op) override { if (next_) next_->visitInsn(op); }
    void visitIntInsn(std::uint8_t op, std::int16_t operand) override { if (next_) next_->visitIntInsn(op, operand); }
    void visitVarInsn(std::uint8_t op, std::uint16_t idx) override { if (next_) next_->visitVarInsn(op, idx); }
    void visitTypeInsn(std::uint8_t op, std::string_view t) override { if (next_) next_->visitTypeInsn(op, t); }
    void visitFieldInsn(std::uint8_t op, std::string_view o, std::string_view n, std::string_view d) override {
        if (next_) next_->visitFieldInsn(op, o, n, d);
    }
    void visitMethodInsn(std::uint8_t op, std::string_view o, std::string_view n,
                         std::string_view d, bool iface) override {
        if (next_) next_->visitMethodInsn(op, o, n, d, iface);
    }
    void visitInvokeDynamicInsn(std::string_view n, std::string_view d,
                                const MethodHandle& bsm, const std::vector<BootstrapArg>& args) override {
        if (next_) next_->visitInvokeDynamicInsn(n, d, bsm, args);
    }
    void visitJumpInsn(std::uint8_t op, LabelId l) override { if (next_) next_->visitJumpInsn(op, l); }
    void visitLabel(LabelId l) override { if (next_) next_->visitLabel(l); }
    void visitLdcInsn(const LdcValue& v) override { if (next_) next_->visitLdcInsn(v); }
    void visitIincInsn(std::uint16_t idx, std::int16_t inc) override { if (next_) next_->visitIincInsn(idx, inc); }
    void visitTableSwitchInsn(std::int32_t mn, std::int32_t mx, LabelId d, std::span<const LabelId> ls) override {
        if (next_) next_->visitTableSwitchInsn(mn, mx, d, ls);
    }
    void visitLookupSwitchInsn(LabelId d, std::span<const std::int32_t> k, std::span<const LabelId> ls) override {
        if (next_) next_->visitLookupSwitchInsn(d, k, ls);
    }
    void visitMultiANewArrayInsn(std::string_view d, std::uint8_t dims) override {
        if (next_) next_->visitMultiANewArrayInsn(d, dims);
    }
    void visitTryCatchBlock(LabelId s, LabelId e, LabelId h, std::string_view t) override {
        if (next_) next_->visitTryCatchBlock(s, e, h, t);
    }
    void visitFrame(std::span<const VerificationType> l, std::span<const VerificationType> s) override {
        if (next_) next_->visitFrame(l, s);
    }
    void visitLineNumber(std::uint16_t ln, LabelId s) override { if (next_) next_->visitLineNumber(ln, s); }
    void visitLocalVariable(std::string_view n, std::string_view d, std::string_view sig,
                            LabelId s, LabelId e, std::uint16_t idx) override {
        if (next_) next_->visitLocalVariable(n, d, sig, s, e, idx);
    }
    void visitCodeRawAttribute(std::string_view n, std::span<const std::byte> d) override {
        if (next_) next_->visitCodeRawAttribute(n, d);
    }
    void visitMaxs(std::uint16_t ms, std::uint16_t ml) override { if (next_) next_->visitMaxs(ms, ml); }
    void visitEnd() override { if (next_) next_->visitEnd(); }

protected:
    std::unique_ptr<IMethodVisitor> next_;
};

class ClassVisitorAdapter : public IClassVisitor {
public:
    explicit ClassVisitorAdapter(IClassVisitor* next = nullptr) noexcept : next_(next) {}

    void visit(std::uint32_t ver, std::uint16_t acc, std::string_view name,
               std::string_view sig, std::string_view sup,
               std::span<const std::string_view> ifaces) override {
        if (next_) next_->visit(ver, acc, name, sig, sup, ifaces);
    }
    void visitSource(std::string_view src, std::string_view dbg) override {
        if (next_) next_->visitSource(src, dbg);
    }
    void visitNestHost(std::string_view nh) override { if (next_) next_->visitNestHost(nh); }
    void visitOuterClass(std::string_view o, std::string_view n, std::string_view d) override {
        if (next_) next_->visitOuterClass(o, n, d);
    }
    void visitAnnotation(const AnnotationNode& a) override {
        if (next_) next_->visitAnnotation(a);
    }
    void visitDeprecated() override { if (next_) next_->visitDeprecated(); }
    void visitSynthetic() override { if (next_) next_->visitSynthetic(); }
    void visitNestMember(std::string_view nm) override { if (next_) next_->visitNestMember(nm); }
    void visitPermittedSubclass(std::string_view ps) override { if (next_) next_->visitPermittedSubclass(ps); }
    void visitInnerClass(std::string_view n, std::string_view o, std::string_view i, std::uint16_t a) override {
        if (next_) next_->visitInnerClass(n, o, i, a);
    }
    void visitRecordComponent(const RecordComponentInfo& rc) override {
        if (next_) next_->visitRecordComponent(rc);
    }
    void visitRawAttribute(std::string_view n, std::span<const std::byte> d) override {
        if (next_) next_->visitRawAttribute(n, d);
    }
    std::unique_ptr<IFieldVisitor> visitField(std::uint16_t a, std::string_view n,
                                              std::string_view d, std::string_view s) override {
        return next_ ? next_->visitField(a, n, d, s) : nullptr;
    }
    std::unique_ptr<IMethodVisitor> visitMethod(std::uint16_t a, std::string_view n,
                                                std::string_view d, std::string_view s,
                                                std::span<const std::string_view> ex) override {
        return next_ ? next_->visitMethod(a, n, d, s, ex) : nullptr;
    }
    void visitEnd() override { if (next_) next_->visitEnd(); }

protected:
    IClassVisitor* next_{nullptr};
};

} // namespace cppasm
