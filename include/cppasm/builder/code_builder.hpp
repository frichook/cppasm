#pragma once
#include "cppasm/core/opcodes.hpp"
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cppasm {

// Ergonomic Fluent Builder for method bytecode with & and && ref-qualifiers.
class CodeBuilder {
public:
    explicit CodeBuilder(IMethodVisitor& mv, LabelId startLabel = 0) noexcept
        : mv_(mv), nextLabel_(startLabel) {}

    [[nodiscard]] LabelId newLabel() noexcept { return nextLabel_++; }
    [[nodiscard]] LabelId nextLabelId() const noexcept { return nextLabel_; }

    CodeBuilder& label(LabelId l) & { mv_.visitLabel(l); return *this; }
    CodeBuilder&& label(LabelId l) && { return std::move(label(l)); }

    // --- Constants & Stack ---
    CodeBuilder& aconstNull() & { mv_.visitInsn(op::ACONST_NULL); return *this; }
    CodeBuilder&& aconstNull() && { return std::move(aconstNull()); }

    CodeBuilder& iconst(std::int32_t v) & {
        if (v >= -1 && v <= 5) {
            mv_.visitInsn(static_cast<std::uint8_t>(op::ICONST_0 + v));
        } else if (v >= -128 && v <= 127) {
            mv_.visitIntInsn(op::BIPUSH, static_cast<std::int16_t>(v));
        } else if (v >= -32768 && v <= 32767) {
            mv_.visitIntInsn(op::SIPUSH, static_cast<std::int16_t>(v));
        } else {
            mv_.visitLdcInsn(LdcValue{v});
        }
        return *this;
    }
    CodeBuilder&& iconst(std::int32_t v) && { return std::move(iconst(v)); }

    CodeBuilder& ldc(LdcValue v) & { mv_.visitLdcInsn(std::move(v)); return *this; }
    CodeBuilder&& ldc(LdcValue v) && { return std::move(ldc(std::move(v))); }

    CodeBuilder& lconst(std::int64_t v) & {
        if (v == 0) mv_.visitInsn(op::LCONST_0);
        else if (v == 1) mv_.visitInsn(op::LCONST_1);
        else mv_.visitLdcInsn(LdcValue{v});
        return *this;
    }
    CodeBuilder&& lconst(std::int64_t v) && { return std::move(lconst(v)); }

    CodeBuilder& fconst(float v) & {
        if (v == 0.0f) mv_.visitInsn(op::FCONST_0);
        else if (v == 1.0f) mv_.visitInsn(op::FCONST_1);
        else if (v == 2.0f) mv_.visitInsn(op::FCONST_2);
        else mv_.visitLdcInsn(LdcValue{v});
        return *this;
    }
    CodeBuilder&& fconst(float v) && { return std::move(fconst(v)); }

    CodeBuilder& dconst(double v) & {
        if (v == 0.0) mv_.visitInsn(op::DCONST_0);
        else if (v == 1.0) mv_.visitInsn(op::DCONST_1);
        else mv_.visitLdcInsn(LdcValue{v});
        return *this;
    }
    CodeBuilder&& dconst(double v) && { return std::move(dconst(v)); }

    CodeBuilder& nop() & { mv_.visitInsn(op::NOP); return *this; }
    CodeBuilder&& nop() && { return std::move(nop()); }
    CodeBuilder& dup() & { mv_.visitInsn(op::DUP); return *this; }
    CodeBuilder&& dup() && { return std::move(dup()); }
    CodeBuilder& dup2() & { mv_.visitInsn(op::DUP2); return *this; }
    CodeBuilder&& dup2() && { return std::move(dup2()); }
    CodeBuilder& pop() & { mv_.visitInsn(op::POP); return *this; }
    CodeBuilder&& pop() && { return std::move(pop()); }
    CodeBuilder& pop2() & { mv_.visitInsn(op::POP2); return *this; }
    CodeBuilder&& pop2() && { return std::move(pop2()); }
    CodeBuilder& swap() & { mv_.visitInsn(op::SWAP); return *this; }
    CodeBuilder&& swap() && { return std::move(swap()); }

    // --- Locals ---
    CodeBuilder& iload(std::uint16_t idx) & { mv_.visitVarInsn(op::ILOAD, idx); return *this; }
    CodeBuilder&& iload(std::uint16_t idx) && { return std::move(iload(idx)); }

    CodeBuilder& lload(std::uint16_t idx) & { mv_.visitVarInsn(op::LLOAD, idx); return *this; }
    CodeBuilder&& lload(std::uint16_t idx) && { return std::move(lload(idx)); }

    CodeBuilder& fload(std::uint16_t idx) & { mv_.visitVarInsn(op::FLOAD, idx); return *this; }
    CodeBuilder&& fload(std::uint16_t idx) && { return std::move(fload(idx)); }

    CodeBuilder& dload(std::uint16_t idx) & { mv_.visitVarInsn(op::DLOAD, idx); return *this; }
    CodeBuilder&& dload(std::uint16_t idx) && { return std::move(dload(idx)); }

    CodeBuilder& aload(std::uint16_t idx) & { mv_.visitVarInsn(op::ALOAD, idx); return *this; }
    CodeBuilder&& aload(std::uint16_t idx) && { return std::move(aload(idx)); }

    CodeBuilder& istore(std::uint16_t idx) & { mv_.visitVarInsn(op::ISTORE, idx); return *this; }
    CodeBuilder&& istore(std::uint16_t idx) && { return std::move(istore(idx)); }

    CodeBuilder& lstore(std::uint16_t idx) & { mv_.visitVarInsn(op::LSTORE, idx); return *this; }
    CodeBuilder&& lstore(std::uint16_t idx) && { return std::move(lstore(idx)); }

    CodeBuilder& fstore(std::uint16_t idx) & { mv_.visitVarInsn(op::FSTORE, idx); return *this; }
    CodeBuilder&& fstore(std::uint16_t idx) && { return std::move(fstore(idx)); }

    CodeBuilder& dstore(std::uint16_t idx) & { mv_.visitVarInsn(op::DSTORE, idx); return *this; }
    CodeBuilder&& dstore(std::uint16_t idx) && { return std::move(dstore(idx)); }

    CodeBuilder& astore(std::uint16_t idx) & { mv_.visitVarInsn(op::ASTORE, idx); return *this; }
    CodeBuilder&& astore(std::uint16_t idx) && { return std::move(astore(idx)); }

    CodeBuilder& iinc(std::uint16_t idx, std::int16_t inc) & { mv_.visitIincInsn(idx, inc); return *this; }
    CodeBuilder&& iinc(std::uint16_t idx, std::int16_t inc) && { return std::move(iinc(idx, inc)); }

    // --- Arithmetic ---
    CodeBuilder& iadd() & { mv_.visitInsn(op::IADD); return *this; }
    CodeBuilder&& iadd() && { return std::move(iadd()); }
    CodeBuilder& isub() & { mv_.visitInsn(op::ISUB); return *this; }
    CodeBuilder&& isub() && { return std::move(isub()); }
    CodeBuilder& imul() & { mv_.visitInsn(op::IMUL); return *this; }
    CodeBuilder&& imul() && { return std::move(imul()); }
    CodeBuilder& idiv() & { mv_.visitInsn(op::IDIV); return *this; }
    CodeBuilder&& idiv() && { return std::move(idiv()); }
    CodeBuilder& irem() & { mv_.visitInsn(op::IREM); return *this; }
    CodeBuilder&& irem() && { return std::move(irem()); }
    CodeBuilder& ineg() & { mv_.visitInsn(op::INEG); return *this; }
    CodeBuilder&& ineg() && { return std::move(ineg()); }

    CodeBuilder& ladd() & { mv_.visitInsn(op::LADD); return *this; }
    CodeBuilder&& ladd() && { return std::move(ladd()); }
    CodeBuilder& lsub() & { mv_.visitInsn(op::LSUB); return *this; }
    CodeBuilder&& lsub() && { return std::move(lsub()); }
    CodeBuilder& lmul() & { mv_.visitInsn(op::LMUL); return *this; }
    CodeBuilder&& lmul() && { return std::move(lmul()); }
    CodeBuilder& ldiv() & { mv_.visitInsn(op::LDIV); return *this; }
    CodeBuilder&& ldiv() && { return std::move(ldiv()); }
    CodeBuilder& lneg() & { mv_.visitInsn(op::LNEG); return *this; }
    CodeBuilder&& lneg() && { return std::move(lneg()); }

    CodeBuilder& fadd() & { mv_.visitInsn(op::FADD); return *this; }
    CodeBuilder&& fadd() && { return std::move(fadd()); }
    CodeBuilder& fsub() & { mv_.visitInsn(op::FSUB); return *this; }
    CodeBuilder&& fsub() && { return std::move(fsub()); }
    CodeBuilder& fmul() & { mv_.visitInsn(op::FMUL); return *this; }
    CodeBuilder&& fmul() && { return std::move(fmul()); }
    CodeBuilder& fdiv() & { mv_.visitInsn(op::FDIV); return *this; }
    CodeBuilder&& fdiv() && { return std::move(fdiv()); }

    CodeBuilder& dadd() & { mv_.visitInsn(op::DADD); return *this; }
    CodeBuilder&& dadd() && { return std::move(dadd()); }
    CodeBuilder& dsub() & { mv_.visitInsn(op::DSUB); return *this; }
    CodeBuilder&& dsub() && { return std::move(dsub()); }
    CodeBuilder& dmul() & { mv_.visitInsn(op::DMUL); return *this; }
    CodeBuilder&& dmul() && { return std::move(dmul()); }
    CodeBuilder& ddiv() & { mv_.visitInsn(op::DDIV); return *this; }
    CodeBuilder&& ddiv() && { return std::move(ddiv()); }

    CodeBuilder& i2l() & { mv_.visitInsn(op::I2L); return *this; }
    CodeBuilder&& i2l() && { return std::move(i2l()); }
    CodeBuilder& l2i() & { mv_.visitInsn(op::L2I); return *this; }
    CodeBuilder&& l2i() && { return std::move(l2i()); }
    CodeBuilder& i2d() & { mv_.visitInsn(op::I2D); return *this; }
    CodeBuilder&& i2d() && { return std::move(i2d()); }
    CodeBuilder& d2i() & { mv_.visitInsn(op::D2I); return *this; }
    CodeBuilder&& d2i() && { return std::move(d2i()); }
    CodeBuilder& lcmp() & { mv_.visitInsn(op::LCMP); return *this; }
    CodeBuilder&& lcmp() && { return std::move(lcmp()); }

    // --- Objects, Fields & Methods ---
    CodeBuilder& new_(std::string_view internalName) & { mv_.visitTypeInsn(op::NEW, internalName); return *this; }
    CodeBuilder&& new_(std::string_view internalName) && { return std::move(new_(internalName)); }

    CodeBuilder& checkcast(std::string_view internalName) & { mv_.visitTypeInsn(op::CHECKCAST, internalName); return *this; }
    CodeBuilder&& checkcast(std::string_view internalName) && { return std::move(checkcast(internalName)); }

    CodeBuilder& instanceof_(std::string_view internalName) & { mv_.visitTypeInsn(op::INSTANCEOF, internalName); return *this; }
    CodeBuilder&& instanceof_(std::string_view internalName) && { return std::move(instanceof_(internalName)); }

    CodeBuilder& newarray(std::uint8_t atype) & { mv_.visitIntInsn(op::NEWARRAY, atype); return *this; }
    CodeBuilder&& newarray(std::uint8_t atype) && { return std::move(newarray(atype)); }
    CodeBuilder& anewarray(std::string_view internalName) & { mv_.visitTypeInsn(op::ANEWARRAY, internalName); return *this; }
    CodeBuilder&& anewarray(std::string_view internalName) && { return std::move(anewarray(internalName)); }
    CodeBuilder& arraylength() & { mv_.visitInsn(op::ARRAYLENGTH); return *this; }
    CodeBuilder&& arraylength() && { return std::move(arraylength()); }
    CodeBuilder& aaload() & { mv_.visitInsn(op::AALOAD); return *this; }
    CodeBuilder&& aaload() && { return std::move(aaload()); }
    CodeBuilder& aastore() & { mv_.visitInsn(op::AASTORE); return *this; }
    CodeBuilder&& aastore() && { return std::move(aastore()); }
    CodeBuilder& iaload() & { mv_.visitInsn(op::IALOAD); return *this; }
    CodeBuilder&& iaload() && { return std::move(iaload()); }
    CodeBuilder& iastore() & { mv_.visitInsn(op::IASTORE); return *this; }
    CodeBuilder&& iastore() && { return std::move(iastore()); }

    CodeBuilder& getstatic(std::string_view owner, std::string_view name, std::string_view desc) & {
        mv_.visitFieldInsn(op::GETSTATIC, owner, name, desc); return *this;
    }
    CodeBuilder&& getstatic(std::string_view owner, std::string_view name, std::string_view desc) && {
        return std::move(getstatic(owner, name, desc));
    }

    CodeBuilder& putstatic(std::string_view owner, std::string_view name, std::string_view desc) & {
        mv_.visitFieldInsn(op::PUTSTATIC, owner, name, desc); return *this;
    }
    CodeBuilder&& putstatic(std::string_view owner, std::string_view name, std::string_view desc) && {
        return std::move(putstatic(owner, name, desc));
    }

    CodeBuilder& getfield(std::string_view owner, std::string_view name, std::string_view desc) & {
        mv_.visitFieldInsn(op::GETFIELD, owner, name, desc); return *this;
    }
    CodeBuilder&& getfield(std::string_view owner, std::string_view name, std::string_view desc) && {
        return std::move(getfield(owner, name, desc));
    }

    CodeBuilder& putfield(std::string_view owner, std::string_view name, std::string_view desc) & {
        mv_.visitFieldInsn(op::PUTFIELD, owner, name, desc); return *this;
    }
    CodeBuilder&& putfield(std::string_view owner, std::string_view name, std::string_view desc) && {
        return std::move(putfield(owner, name, desc));
    }

    CodeBuilder& invokevirtual(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) & {
        mv_.visitMethodInsn(op::INVOKEVIRTUAL, owner, name, desc, isIface); return *this;
    }
    CodeBuilder&& invokevirtual(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) && {
        return std::move(invokevirtual(owner, name, desc, isIface));
    }

    CodeBuilder& invokespecial(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) & {
        mv_.visitMethodInsn(op::INVOKESPECIAL, owner, name, desc, isIface); return *this;
    }
    CodeBuilder&& invokespecial(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) && {
        return std::move(invokespecial(owner, name, desc, isIface));
    }

    CodeBuilder& invokestatic(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) & {
        mv_.visitMethodInsn(op::INVOKESTATIC, owner, name, desc, isIface); return *this;
    }
    CodeBuilder&& invokestatic(std::string_view owner, std::string_view name, std::string_view desc, bool isIface = false) && {
        return std::move(invokestatic(owner, name, desc, isIface));
    }

    CodeBuilder& invokeinterface(std::string_view owner, std::string_view name, std::string_view desc) & {
        mv_.visitMethodInsn(op::INVOKEINTERFACE, owner, name, desc, true); return *this;
    }
    CodeBuilder&& invokeinterface(std::string_view owner, std::string_view name, std::string_view desc) && {
        return std::move(invokeinterface(owner, name, desc));
    }

    CodeBuilder& invokedynamic(std::string_view name, std::string_view desc,
                               const MethodHandle& bsm, const std::vector<BootstrapArg>& args) & {
        mv_.visitInvokeDynamicInsn(name, desc, bsm, args); return *this;
    }
    CodeBuilder&& invokedynamic(std::string_view name, std::string_view desc,
                                const MethodHandle& bsm, const std::vector<BootstrapArg>& args) && {
        return std::move(invokedynamic(name, desc, bsm, args));
    }

    // --- Control Flow ---
    CodeBuilder& ifeq(LabelId l) & { mv_.visitJumpInsn(op::IFEQ, l); return *this; }
    CodeBuilder&& ifeq(LabelId l) && { return std::move(ifeq(l)); }

    CodeBuilder& ifne(LabelId l) & { mv_.visitJumpInsn(op::IFNE, l); return *this; }
    CodeBuilder&& ifne(LabelId l) && { return std::move(ifne(l)); }

    CodeBuilder& iflt(LabelId l) & { mv_.visitJumpInsn(op::IFLT, l); return *this; }
    CodeBuilder&& iflt(LabelId l) && { return std::move(iflt(l)); }

    CodeBuilder& ifge(LabelId l) & { mv_.visitJumpInsn(op::IFGE, l); return *this; }
    CodeBuilder&& ifge(LabelId l) && { return std::move(ifge(l)); }

    CodeBuilder& ifgt(LabelId l) & { mv_.visitJumpInsn(op::IFGT, l); return *this; }
    CodeBuilder&& ifgt(LabelId l) && { return std::move(ifgt(l)); }

    CodeBuilder& ifle(LabelId l) & { mv_.visitJumpInsn(op::IFLE, l); return *this; }
    CodeBuilder&& ifle(LabelId l) && { return std::move(ifle(l)); }

    CodeBuilder& if_icmpeq(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPEQ, l); return *this; }
    CodeBuilder&& if_icmpeq(LabelId l) && { return std::move(if_icmpeq(l)); }

    CodeBuilder& if_icmpne(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPNE, l); return *this; }
    CodeBuilder&& if_icmpne(LabelId l) && { return std::move(if_icmpne(l)); }

    CodeBuilder& if_icmplt(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPLT, l); return *this; }
    CodeBuilder&& if_icmplt(LabelId l) && { return std::move(if_icmplt(l)); }

    CodeBuilder& if_icmpge(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPGE, l); return *this; }
    CodeBuilder&& if_icmpge(LabelId l) && { return std::move(if_icmpge(l)); }

    CodeBuilder& if_icmpgt(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPGT, l); return *this; }
    CodeBuilder&& if_icmpgt(LabelId l) && { return std::move(if_icmpgt(l)); }

    CodeBuilder& if_icmple(LabelId l) & { mv_.visitJumpInsn(op::IF_ICMPLE, l); return *this; }
    CodeBuilder&& if_icmple(LabelId l) && { return std::move(if_icmple(l)); }

    CodeBuilder& if_acmpeq(LabelId l) & { mv_.visitJumpInsn(op::IF_ACMPEQ, l); return *this; }
    CodeBuilder&& if_acmpeq(LabelId l) && { return std::move(if_acmpeq(l)); }

    CodeBuilder& if_acmpne(LabelId l) & { mv_.visitJumpInsn(op::IF_ACMPNE, l); return *this; }
    CodeBuilder&& if_acmpne(LabelId l) && { return std::move(if_acmpne(l)); }

    CodeBuilder& ifnull(LabelId l) & { mv_.visitJumpInsn(op::IFNULL, l); return *this; }
    CodeBuilder&& ifnull(LabelId l) && { return std::move(ifnull(l)); }

    CodeBuilder& ifnonnull(LabelId l) & { mv_.visitJumpInsn(op::IFNONNULL, l); return *this; }
    CodeBuilder&& ifnonnull(LabelId l) && { return std::move(ifnonnull(l)); }

    CodeBuilder& goto_(LabelId l) & { mv_.visitJumpInsn(op::GOTO, l); return *this; }
    CodeBuilder&& goto_(LabelId l) && { return std::move(goto_(l)); }

    CodeBuilder& tableswitch(std::int32_t mn, std::int32_t mx, LabelId dflt, std::span<const LabelId> labels) & {
        mv_.visitTableSwitchInsn(mn, mx, dflt, labels); return *this;
    }
    CodeBuilder&& tableswitch(std::int32_t mn, std::int32_t mx, LabelId dflt, std::span<const LabelId> labels) && {
        return std::move(tableswitch(mn, mx, dflt, labels));
    }

    CodeBuilder& lookupswitch(LabelId dflt, std::span<const std::int32_t> keys, std::span<const LabelId> labels) & {
        mv_.visitLookupSwitchInsn(dflt, keys, labels); return *this;
    }
    CodeBuilder&& lookupswitch(LabelId dflt, std::span<const std::int32_t> keys, std::span<const LabelId> labels) && {
        return std::move(lookupswitch(dflt, keys, labels));
    }

    CodeBuilder& tryCatch(LabelId start, LabelId end, LabelId handler, std::string_view type = {}) & {
        mv_.visitTryCatchBlock(start, end, handler, type); return *this;
    }
    CodeBuilder&& tryCatch(LabelId start, LabelId end, LabelId handler, std::string_view type = {}) && {
        return std::move(tryCatch(start, end, handler, type));
    }

    // --- Returns ---
    CodeBuilder& ireturn() & { mv_.visitInsn(op::IRETURN); return *this; }
    CodeBuilder&& ireturn() && { return std::move(ireturn()); }
    CodeBuilder& lreturn() & { mv_.visitInsn(op::LRETURN); return *this; }
    CodeBuilder&& lreturn() && { return std::move(lreturn()); }
    CodeBuilder& freturn() & { mv_.visitInsn(op::FRETURN); return *this; }
    CodeBuilder&& freturn() && { return std::move(freturn()); }
    CodeBuilder& dreturn() & { mv_.visitInsn(op::DRETURN); return *this; }
    CodeBuilder&& dreturn() && { return std::move(dreturn()); }
    CodeBuilder& areturn() & { mv_.visitInsn(op::ARETURN); return *this; }
    CodeBuilder&& areturn() && { return std::move(areturn()); }
    CodeBuilder& vreturn() & { mv_.visitInsn(op::RETURN); return *this; }
    CodeBuilder&& vreturn() && { return std::move(vreturn()); }
    CodeBuilder& athrow() & { mv_.visitInsn(op::ATHROW); return *this; }
    CodeBuilder&& athrow() && { return std::move(athrow()); }

    // --- Ultra-convenience macros ---
    CodeBuilder& printStdout(std::string_view text) & {
        return getstatic("java/lang/System", "out", "Ljava/io/PrintStream;")
            .ldc(std::string(text))
            .invokevirtual("java/io/PrintStream", "println", "(Ljava/lang/String;)V");
    }
    CodeBuilder&& printStdout(std::string_view text) && { return std::move(printStdout(text)); }

    CodeBuilder& insn(std::uint8_t opcode) & { mv_.visitInsn(opcode); return *this; }
    CodeBuilder&& insn(std::uint8_t opcode) && { return std::move(insn(opcode)); }

    [[nodiscard]] IMethodVisitor& rawVisitor() noexcept { return mv_; }

private:
    IMethodVisitor& mv_;
    LabelId nextLabel_{0};
};

} // namespace cppasm
