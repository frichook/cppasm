#include "cppasm/core/class_writer.hpp"
#include "cppasm/analysis/frame_analyzer.hpp"
#include "cppasm/core/descriptors.hpp"
#include "cppasm/core/opcodes.hpp"
#include "cppasm/tree/class_node.hpp"
#include <algorithm>
#include <unordered_map>

namespace cppasm {

namespace {

std::uint8_t invertBranchOpcode(std::uint8_t op) noexcept {
    switch (op) {
        case op::IFEQ: return op::IFNE;
        case op::IFNE: return op::IFEQ;
        case op::IFLT: return op::IFGE;
        case op::IFGE: return op::IFLT;
        case op::IFGT: return op::IFLE;
        case op::IFLE: return op::IFGT;
        case op::IF_ICMPEQ: return op::IF_ICMPNE;
        case op::IF_ICMPNE: return op::IF_ICMPEQ;
        case op::IF_ICMPLT: return op::IF_ICMPGE;
        case op::IF_ICMPGE: return op::IF_ICMPLT;
        case op::IF_ICMPGT: return op::IF_ICMPLE;
        case op::IF_ICMPLE: return op::IF_ICMPGT;
        case op::IF_ACMPEQ: return op::IF_ACMPNE;
        case op::IF_ACMPNE: return op::IF_ACMPEQ;
        case op::IFNULL: return op::IFNONNULL;
        case op::IFNONNULL: return op::IFNULL;
        default: return op;
    }
}

class WriterFieldVisitor final : public IFieldVisitor {
public:
    explicit WriterFieldVisitor(FieldNode& f) : f_(f) {}
    void visitConstantValue(const LdcValue& v) override { f_.constantValue = v; }
    void visitAnnotation(const AnnotationNode& a) override { f_.annotations.push_back(a); }
    void visitSignature(std::string_view s) override { f_.signature = s; }
    void visitDeprecated() override { f_.deprecated = true; }
    void visitSynthetic() override { f_.synthetic = true; }
    void visitRawAttribute(std::string_view, std::span<const std::byte>) override {}
    void visitEnd() override {}
private:
    FieldNode& f_;
};

class WriterMethodVisitor final : public IMethodVisitor {
public:
    explicit WriterMethodVisitor(MethodNode& m) : m_(m) {}
    void visitSignature(std::string_view s) override { m_.signature = s; }
    void visitAnnotation(const AnnotationNode& a) override { m_.annotations.push_back(a); }
    void visitParameterAnnotation(std::uint8_t idx, const AnnotationNode& a) override {
        m_.parameterAnnotations.emplace_back(idx, a);
    }
    void visitAnnotationDefault(const AnnotationValue& v) override { m_.annotationDefault = v; }
    void visitExceptions(std::span<const std::string_view> ex) override {
        for (auto e : ex) m_.exceptions.emplace_back(e);
    }
    void visitDeprecated() override { m_.deprecated = true; }
    void visitSynthetic() override { m_.synthetic = true; }
    void visitParameter(std::string_view n, std::uint16_t a) override {
        m_.parameters.push_back(MethodParameterInfo{std::string(n), a});
    }
    void visitRawAttribute(std::string_view, std::span<const std::byte>) override {}
    void visitCode() override { m_.hasCode = true; }
    void visitInsn(std::uint8_t opcode) override { m_.instructions.push_back(SimpleInsn{opcode}); }
    void visitIntInsn(std::uint8_t opcode, std::int16_t operand) override {
        m_.instructions.push_back(IntInsn{opcode, operand});
    }
    void visitVarInsn(std::uint8_t opcode, std::uint16_t varIndex) override {
        m_.instructions.push_back(VarInsn{opcode, varIndex});
    }
    void visitTypeInsn(std::uint8_t opcode, std::string_view type) override {
        m_.instructions.push_back(TypeInsn{opcode, std::string(type)});
    }
    void visitFieldInsn(std::uint8_t opcode, std::string_view owner, std::string_view name, std::string_view desc) override {
        m_.instructions.push_back(FieldInsn{opcode, std::string(owner), std::string(name), std::string(desc)});
    }
    void visitMethodInsn(std::uint8_t opcode, std::string_view owner, std::string_view name,
                         std::string_view desc, bool isInterface) override {
        m_.instructions.push_back(MethodInsn{opcode, std::string(owner), std::string(name), std::string(desc), isInterface});
    }
    void visitInvokeDynamicInsn(std::string_view name, std::string_view desc,
                                const MethodHandle& bsm, const std::vector<BootstrapArg>& args) override {
        m_.instructions.push_back(InvokeDynamicInsn{std::string(name), std::string(desc), bsm, args});
    }
    void visitJumpInsn(std::uint8_t opcode, LabelId label) override {
        m_.instructions.push_back(JumpInsn{opcode, label});
    }
    void visitLabel(LabelId label) override {
        m_.instructions.push_back(LabelInsn{label});
    }
    void visitLdcInsn(const LdcValue& value) override {
        m_.instructions.push_back(LdcInsn{value});
    }
    void visitIincInsn(std::uint16_t varIndex, std::int16_t increment) override {
        m_.instructions.push_back(IincInsn{varIndex, increment});
    }
    void visitTableSwitchInsn(std::int32_t mn, std::int32_t mx, LabelId d, std::span<const LabelId> ls) override {
        m_.instructions.push_back(TableSwitchInsn{mn, mx, d, {ls.begin(), ls.end()}});
    }
    void visitLookupSwitchInsn(LabelId d, std::span<const std::int32_t> k, std::span<const LabelId> ls) override {
        m_.instructions.push_back(LookupSwitchInsn{d, {k.begin(), k.end()}, {ls.begin(), ls.end()}});
    }
    void visitMultiANewArrayInsn(std::string_view desc, std::uint8_t dims) override {
        m_.instructions.push_back(MultiANewArrayInsn{std::string(desc), dims});
    }
    void visitTryCatchBlock(LabelId s, LabelId e, LabelId h, std::string_view t) override {
        m_.tryCatchBlocks.push_back(TryCatchBlockNode{s, e, h, std::string(t)});
    }
    void visitFrame(std::span<const VerificationType> l, std::span<const VerificationType> s) override {
        m_.instructions.push_back(FrameInsn{{l.begin(), l.end()}, {s.begin(), s.end()}});
    }
    void visitLineNumber(std::uint16_t ln, LabelId s) override {
        m_.instructions.push_back(LineNumberInsn{ln, s});
    }
    void visitLocalVariable(std::string_view n, std::string_view d, std::string_view sig,
                            LabelId s, LabelId e, std::uint16_t idx) override {
        m_.localVariables.push_back(LocalVariableNode{std::string(n), std::string(d), std::string(sig), s, e, idx});
    }
    void visitCodeRawAttribute(std::string_view, std::span<const std::byte>) override {}
    void visitMaxs(std::uint16_t ms, std::uint16_t ml) override {
        m_.maxStack = ms;
        m_.maxLocals = ml;
    }
    void visitEnd() override {}
private:
    MethodNode& m_;
};

void writeVerificationType(ByteVector& out, SymbolTable& sym,
                           const VerificationType& vt,
                           const std::unordered_map<LabelId, std::uint32_t>& labelOffsets) {
    out.putU1(static_cast<std::uint8_t>(vt.tag));
    if (vt.tag == VerificationTag::Object) {
        out.putU2(sym.addClass(vt.className));
    } else if (vt.tag == VerificationTag::Uninitialized) {
        auto it = labelOffsets.find(vt.uninitializedLabel);
        std::uint16_t off = (it != labelOffsets.end()) ? static_cast<std::uint16_t>(it->second) : 0;
        out.putU2(off);
    }
}

void writeElementValue(ByteVector& out, SymbolTable& sym, const AnnotationValue& val);

void writeAnnotation(ByteVector& out, SymbolTable& sym, const AnnotationNode& ann) {
    out.putU2(sym.addUtf8(ann.descriptor));
    out.putU2(static_cast<std::uint16_t>(ann.values.size()));
    for (const auto& [k, v] : ann.values) {
        out.putU2(sym.addUtf8(k));
        writeElementValue(out, sym, v);
    }
}

void writeElementValue(ByteVector& out, SymbolTable& sym, const AnnotationValue& val) {
    std::visit([&](const auto& node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, PrimitiveAnnoValue>) {
            out.putU1(static_cast<std::uint8_t>(node.tag));
            if (node.tag == 's') {
                out.putU2(sym.addUtf8(std::get<std::string>(node.value)));
            } else if (node.tag == 'F') {
                out.putU2(sym.addFloat(std::get<float>(node.value)));
            } else if (node.tag == 'J') {
                out.putU2(sym.addLong(std::get<std::int64_t>(node.value)));
            } else if (node.tag == 'D') {
                out.putU2(sym.addDouble(std::get<double>(node.value)));
            } else {
                out.putU2(sym.addInteger(std::get<std::int32_t>(node.value)));
            }
        } else if constexpr (std::is_same_v<T, EnumConstValue>) {
            out.putU1(static_cast<std::uint8_t>('e'));
            out.putU2(sym.addUtf8(node.descriptor));
            out.putU2(sym.addUtf8(node.constName));
        } else if constexpr (std::is_same_v<T, ClassLiteralValue>) {
            out.putU1(static_cast<std::uint8_t>('c'));
            out.putU2(sym.addUtf8(node.descriptor));
        } else if constexpr (std::is_same_v<T, std::shared_ptr<AnnotationNode>>) {
            out.putU1(static_cast<std::uint8_t>('@'));
            if (node) writeAnnotation(out, sym, *node);
        } else if constexpr (std::is_same_v<T, std::vector<AnnotationValue>>) {
            out.putU1(static_cast<std::uint8_t>('['));
            out.putU2(static_cast<std::uint16_t>(node.size()));
            for (const auto& elem : node) writeElementValue(out, sym, elem);
        }
    }, val.data);
}

void writeAnnotationsAttrs(ByteVector& body, SymbolTable& sym,
                           const std::vector<AnnotationNode>& annotations,
                           std::uint16_t& attrCnt) {
    std::vector<const AnnotationNode*> vis, invis;
    for (const auto& a : annotations) {
        if (a.visible) vis.push_back(&a);
        else invis.push_back(&a);
    }
    auto emitGroup = [&](std::string_view attrName, const std::vector<const AnnotationNode*>& list) {
        if (list.empty()) return;
        ++attrCnt;
        ByteVector buf;
        buf.putU2(static_cast<std::uint16_t>(list.size()));
        for (const auto* a : list) writeAnnotation(buf, sym, *a);
        body.putU2(sym.addUtf8(attrName));
        body.putU4(static_cast<std::uint32_t>(buf.size()));
        body.putBytes(buf.span());
    };
    emitGroup("RuntimeVisibleAnnotations", vis);
    emitGroup("RuntimeInvisibleAnnotations", invis);
}

Result<void> serializeMethodCode(MethodNode& m,
                                 std::string_view ownerName,
                                 std::uint32_t writerFlags,
                                 const ITypeHierarchyProvider& hierarchy,
                                 SymbolTable& sym,
                                 ByteVector& outCodeAttrBody) {
    if (writerFlags & WriterFlags::ComputeFrames) {
        auto res = FrameAnalyzer::computeFrames(ownerName, m, hierarchy);
        m.maxStack = res.maxStack;
        m.maxLocals = res.maxLocals;
    } else if (writerFlags & WriterFlags::ComputeMaxs) {
        auto res = FrameAnalyzer::computeMaxs(ownerName, m);
        m.maxStack = res.maxStack;
        m.maxLocals = res.maxLocals;
    }

    const size_t n = m.instructions.size();
    std::vector<bool> jumpIsWide(n, false);
    std::unordered_map<LabelId, std::uint32_t> labelOffsets;

    // Pre-register CP indices for LDC so we know 1-byte vs 2-byte size before layout
    struct LdcInfo { std::uint16_t cpIdx{0}; bool twoSlot{false}; };
    std::vector<LdcInfo> ldcInfos(n);
    for (size_t i = 0; i < n; ++i) {
        if (auto* ldc = std::get_if<LdcInsn>(&m.instructions[i])) {
            ldcInfos[i].cpIdx = sym.addLdcConstant(ldc->value, ldcInfos[i].twoSlot);
        }
    }

    // Iterative layout pass until all jump offsets fit
    std::uint32_t totalCodeLen = 0;
    for (int pass = 0; pass < 8; ++pass) {
        std::uint32_t pc = 0;
        for (size_t i = 0; i < n; ++i) {
            const auto& insn = m.instructions[i];
            if (auto* li = std::get_if<LabelInsn>(&insn)) {
                labelOffsets[li->label] = pc;
            } else if (std::holds_alternative<FrameInsn>(insn) ||
                       std::holds_alternative<LineNumberInsn>(insn)) {
                // Pseudo-instructions occupy 0 bytecode bytes
            } else if (std::holds_alternative<SimpleInsn>(insn)) {
                pc += 1;
            } else if (auto* ii = std::get_if<IntInsn>(&insn)) {
                pc += (ii->opcode == op::SIPUSH) ? 3u : 2u;
            } else if (auto* vi = std::get_if<VarInsn>(&insn)) {
                if (vi->varIndex <= 3 && vi->opcode != op::RET) pc += 1;
                else if (vi->varIndex <= 255) pc += 2;
                else pc += 4; // wide
            } else if (std::holds_alternative<TypeInsn>(insn) ||
                       std::holds_alternative<FieldInsn>(insn)) {
                pc += 3;
            } else if (auto* mi = std::get_if<MethodInsn>(&insn)) {
                pc += (mi->opcode == op::INVOKEINTERFACE) ? 5u : 3u;
            } else if (std::holds_alternative<InvokeDynamicInsn>(insn)) {
                pc += 5;
            } else if (auto* ji = std::get_if<JumpInsn>(&insn)) {
                if (jumpIsWide[i]) {
                    pc += (ji->opcode == op::GOTO || ji->opcode == op::JSR) ? 5u : 8u; // inverted if + goto_w
                } else {
                    pc += 3;
                }
            } else if (std::holds_alternative<LdcInsn>(insn)) {
                if (ldcInfos[i].twoSlot || ldcInfos[i].cpIdx > 255) pc += 3;
                else pc += 2;
            } else if (auto* inc = std::get_if<IincInsn>(&insn)) {
                if (inc->varIndex <= 255 && inc->increment >= -128 && inc->increment <= 127) pc += 3;
                else pc += 6; // wide iinc
            } else if (auto* ts = std::get_if<TableSwitchInsn>(&insn)) {
                std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
                pc += 1 + pad + 12 + static_cast<std::uint32_t>(ts->labels.size()) * 4;
            } else if (auto* ls = std::get_if<LookupSwitchInsn>(&insn)) {
                std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
                pc += 1 + pad + 8 + static_cast<std::uint32_t>(ls->keys.size()) * 8;
            } else if (std::holds_alternative<MultiANewArrayInsn>(insn)) {
                pc += 4;
            }
        }
        totalCodeLen = pc;

        bool changed = false;
        pc = 0;
        for (size_t i = 0; i < n; ++i) {
            const auto& insn = m.instructions[i];
            if (auto* ji = std::get_if<JumpInsn>(&insn)) {
                if (!jumpIsWide[i]) {
                    auto it = labelOffsets.find(ji->label);
                    if (it != labelOffsets.end()) {
                        std::int64_t off = static_cast<std::int64_t>(it->second) - static_cast<std::int64_t>(pc);
                        if (off < -32768 || off > 32767) {
                            jumpIsWide[i] = true;
                            changed = true;
                        }
                    }
                }
                pc += jumpIsWide[i] ? ((ji->opcode == op::GOTO || ji->opcode == op::JSR) ? 5u : 8u) : 3u;
            } else if (std::holds_alternative<LabelInsn>(insn) ||
                       std::holds_alternative<FrameInsn>(insn) ||
                       std::holds_alternative<LineNumberInsn>(insn)) {
                // 0
            } else if (std::holds_alternative<SimpleInsn>(insn)) pc += 1;
            else if (auto* ii = std::get_if<IntInsn>(&insn)) pc += (ii->opcode == op::SIPUSH) ? 3u : 2u;
            else if (auto* vi = std::get_if<VarInsn>(&insn)) {
                if (vi->varIndex <= 3 && vi->opcode != op::RET) pc += 1;
                else if (vi->varIndex <= 255) pc += 2;
                else pc += 4;
            } else if (std::holds_alternative<TypeInsn>(insn) || std::holds_alternative<FieldInsn>(insn)) pc += 3;
            else if (auto* mi = std::get_if<MethodInsn>(&insn)) pc += (mi->opcode == op::INVOKEINTERFACE) ? 5u : 3u;
            else if (std::holds_alternative<InvokeDynamicInsn>(insn)) pc += 5;
            else if (std::holds_alternative<LdcInsn>(insn)) pc += (ldcInfos[i].twoSlot || ldcInfos[i].cpIdx > 255) ? 3u : 2u;
            else if (auto* inc = std::get_if<IincInsn>(&insn)) {
                pc += (inc->varIndex <= 255 && inc->increment >= -128 && inc->increment <= 127) ? 3u : 6u;
            } else if (auto* ts = std::get_if<TableSwitchInsn>(&insn)) {
                std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
                pc += 1 + pad + 12 + static_cast<std::uint32_t>(ts->labels.size()) * 4;
            } else if (auto* ls = std::get_if<LookupSwitchInsn>(&insn)) {
                std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
                pc += 1 + pad + 8 + static_cast<std::uint32_t>(ls->keys.size()) * 8;
            } else if (std::holds_alternative<MultiANewArrayInsn>(insn)) pc += 4;
        }
        if (!changed) break;
    }

    if (totalCodeLen == 0 || totalCodeLen > 65535) {
        return Error{ErrorCode::CodeTooLarge, "Method code_length must be in [1, 65535]"};
    }

    // Emit bytecode
    ByteVector code;
    code.reserve(totalCodeLen);

    struct EmittedFrame { std::uint32_t pc; const FrameInsn* frame; };
    struct EmittedLine { std::uint32_t pc; std::uint16_t line; };
    std::vector<EmittedFrame> emittedFrames;
    std::vector<EmittedLine> emittedLines;

    for (size_t i = 0; i < n; ++i) {
        std::uint32_t pc = static_cast<std::uint32_t>(code.size());
        const auto& insn = m.instructions[i];

        if (std::holds_alternative<LabelInsn>(insn)) {
            continue;
        } else if (auto* fi = std::get_if<FrameInsn>(&insn)) {
            if (emittedFrames.empty() || emittedFrames.back().pc != pc) {
                emittedFrames.push_back({pc, fi});
            }
        } else if (auto* ln = std::get_if<LineNumberInsn>(&insn)) {
            auto it = labelOffsets.find(ln->start);
            std::uint32_t lpc = (it != labelOffsets.end()) ? it->second : pc;
            emittedLines.push_back({lpc, ln->line});
        } else if (auto* si = std::get_if<SimpleInsn>(&insn)) {
            code.putU1(si->opcode);
        } else if (auto* ii = std::get_if<IntInsn>(&insn)) {
            code.putU1(ii->opcode);
            if (ii->opcode == op::SIPUSH) code.putI2(ii->operand);
            else code.putU1(static_cast<std::uint8_t>(ii->operand));
        } else if (auto* vi = std::get_if<VarInsn>(&insn)) {
            if (vi->varIndex <= 3 && vi->opcode != op::RET) {
                if (vi->opcode >= op::ILOAD && vi->opcode <= op::ALOAD) {
                    code.putU1(static_cast<std::uint8_t>(op::ILOAD_0 + (vi->opcode - op::ILOAD) * 4 + vi->varIndex));
                } else if (vi->opcode >= op::ISTORE && vi->opcode <= op::ASTORE) {
                    code.putU1(static_cast<std::uint8_t>(op::ISTORE_0 + (vi->opcode - op::ISTORE) * 4 + vi->varIndex));
                } else {
                    code.putU1(vi->opcode);
                    code.putU1(static_cast<std::uint8_t>(vi->varIndex));
                }
            } else if (vi->varIndex <= 255) {
                code.putU1(vi->opcode);
                code.putU1(static_cast<std::uint8_t>(vi->varIndex));
            } else {
                code.putU1(op::WIDE);
                code.putU1(vi->opcode);
                code.putU2(vi->varIndex);
            }
        } else if (auto* ti = std::get_if<TypeInsn>(&insn)) {
            code.putU1(ti->opcode);
            code.putU2(sym.addClass(ti->type));
        } else if (auto* fli = std::get_if<FieldInsn>(&insn)) {
            code.putU1(fli->opcode);
            code.putU2(sym.addFieldref(fli->owner, fli->name, fli->descriptor));
        } else if (auto* mi = std::get_if<MethodInsn>(&insn)) {
            code.putU1(mi->opcode);
            std::uint16_t idx = mi->isInterface
                ? sym.addInterfaceMethodref(mi->owner, mi->name, mi->descriptor)
                : sym.addMethodref(mi->owner, mi->name, mi->descriptor);
            code.putU2(idx);
            if (mi->opcode == op::INVOKEINTERFACE) {
                auto [argSlots, retSlots] = methodArgAndReturnSlots(mi->descriptor);
                (void)retSlots;
                code.putU1(static_cast<std::uint8_t>(argSlots + 1));
                code.putU1(0);
            }
        } else if (auto* idy = std::get_if<InvokeDynamicInsn>(&insn)) {
            code.putU1(op::INVOKEDYNAMIC);
            code.putU2(sym.addInvokeDynamic(idy->name, idy->descriptor, idy->bsm, idy->bsmArgs));
            code.putU1(0);
            code.putU1(0);
        } else if (auto* ji = std::get_if<JumpInsn>(&insn)) {
            std::uint32_t targetPc = labelOffsets[ji->label];
            if (!jumpIsWide[i]) {
                std::int32_t off = static_cast<std::int32_t>(targetPc) - static_cast<std::int32_t>(pc);
                code.putU1(ji->opcode);
                code.putI2(static_cast<std::int16_t>(off));
            } else if (ji->opcode == op::GOTO || ji->opcode == op::JSR) {
                std::int32_t off = static_cast<std::int32_t>(targetPc) - static_cast<std::int32_t>(pc);
                code.putU1(ji->opcode == op::GOTO ? op::GOTO_W : op::JSR_W);
                code.putI4(off);
            } else {
                // Invert conditional branch (+8 skips the 5-byte goto_w)
                code.putU1(invertBranchOpcode(ji->opcode));
                code.putI2(8);
                code.putU1(op::GOTO_W);
                std::int32_t off = static_cast<std::int32_t>(targetPc) - static_cast<std::int32_t>(pc + 3);
                code.putI4(off);
            }
        } else if (std::holds_alternative<LdcInsn>(insn)) {
            const auto& info = ldcInfos[i];
            if (info.twoSlot) {
                code.putU1(op::LDC2_W);
                code.putU2(info.cpIdx);
            } else if (info.cpIdx > 255) {
                code.putU1(op::LDC_W);
                code.putU2(info.cpIdx);
            } else {
                code.putU1(op::LDC);
                code.putU1(static_cast<std::uint8_t>(info.cpIdx));
            }
        } else if (auto* inc = std::get_if<IincInsn>(&insn)) {
            if (inc->varIndex <= 255 && inc->increment >= -128 && inc->increment <= 127) {
                code.putU1(op::IINC);
                code.putU1(static_cast<std::uint8_t>(inc->varIndex));
                code.putI1(static_cast<std::int8_t>(inc->increment));
            } else {
                code.putU1(op::WIDE);
                code.putU1(op::IINC);
                code.putU2(inc->varIndex);
                code.putI2(inc->increment);
            }
        } else if (auto* ts = std::get_if<TableSwitchInsn>(&insn)) {
            code.putU1(op::TABLESWITCH);
            std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
            for (std::uint32_t p = 0; p < pad; ++p) code.putU1(0);
            code.putI4(static_cast<std::int32_t>(labelOffsets[ts->dflt]) - static_cast<std::int32_t>(pc));
            code.putI4(ts->minVal);
            code.putI4(ts->maxVal);
            for (auto l : ts->labels) {
                code.putI4(static_cast<std::int32_t>(labelOffsets[l]) - static_cast<std::int32_t>(pc));
            }
        } else if (auto* ls = std::get_if<LookupSwitchInsn>(&insn)) {
            code.putU1(op::LOOKUPSWITCH);
            std::uint32_t pad = (4 - ((pc + 1) % 4)) % 4;
            for (std::uint32_t p = 0; p < pad; ++p) code.putU1(0);
            code.putI4(static_cast<std::int32_t>(labelOffsets[ls->dflt]) - static_cast<std::int32_t>(pc));
            code.putI4(static_cast<std::int32_t>(ls->keys.size()));
            for (size_t k = 0; k < ls->keys.size(); ++k) {
                code.putI4(ls->keys[k]);
                code.putI4(static_cast<std::int32_t>(labelOffsets[ls->labels[k]]) - static_cast<std::int32_t>(pc));
            }
        } else if (auto* ma = std::get_if<MultiANewArrayInsn>(&insn)) {
            code.putU1(op::MULTIANEWARRAY);
            code.putU2(sym.addClass(ma->descriptor));
            code.putU1(ma->numDimensions);
        }
    }

    // Write Code attribute body
    outCodeAttrBody.putU2(m.maxStack);
    outCodeAttrBody.putU2(m.maxLocals);
    outCodeAttrBody.putU4(static_cast<std::uint32_t>(code.size()));
    outCodeAttrBody.putBytes(code.span());

    // exception_table
    outCodeAttrBody.putU2(static_cast<std::uint16_t>(m.tryCatchBlocks.size()));
    for (const auto& tc : m.tryCatchBlocks) {
        outCodeAttrBody.putU2(static_cast<std::uint16_t>(labelOffsets[tc.start]));
        outCodeAttrBody.putU2(static_cast<std::uint16_t>(labelOffsets[tc.end]));
        outCodeAttrBody.putU2(static_cast<std::uint16_t>(labelOffsets[tc.handler]));
        outCodeAttrBody.putU2(tc.type.empty() ? 0 : sym.addClass(tc.type));
    }

    // Sub-attributes of Code
    std::uint16_t subAttrCount = 0;
    size_t subAttrCountPos = outCodeAttrBody.size();
    outCodeAttrBody.putU2(0);

    if (!emittedLines.empty()) {
        ++subAttrCount;
        outCodeAttrBody.putU2(sym.addUtf8("LineNumberTable"));
        outCodeAttrBody.putU4(static_cast<std::uint32_t>(2 + emittedLines.size() * 4));
        outCodeAttrBody.putU2(static_cast<std::uint16_t>(emittedLines.size()));
        for (const auto& el : emittedLines) {
            outCodeAttrBody.putU2(static_cast<std::uint16_t>(el.pc));
            outCodeAttrBody.putU2(el.line);
        }
    }

    if (!m.localVariables.empty()) {
        ++subAttrCount;
        outCodeAttrBody.putU2(sym.addUtf8("LocalVariableTable"));
        outCodeAttrBody.putU4(static_cast<std::uint32_t>(2 + m.localVariables.size() * 10));
        outCodeAttrBody.putU2(static_cast<std::uint16_t>(m.localVariables.size()));
        for (const auto& lv : m.localVariables) {
            std::uint16_t startPc = static_cast<std::uint16_t>(labelOffsets[lv.start]);
            std::uint16_t endPc = static_cast<std::uint16_t>(labelOffsets[lv.end]);
            std::uint16_t len = (endPc >= startPc) ? static_cast<std::uint16_t>(endPc - startPc) : 0;
            outCodeAttrBody.putU2(startPc);
            outCodeAttrBody.putU2(len);
            outCodeAttrBody.putU2(sym.addUtf8(lv.name));
            outCodeAttrBody.putU2(sym.addUtf8(lv.descriptor));
            outCodeAttrBody.putU2(lv.index);
        }
    }

    if (!emittedFrames.empty()) {
        ++subAttrCount;
        ByteVector smt;
        smt.putU2(static_cast<std::uint16_t>(emittedFrames.size()));

        std::vector<VerificationType> prevLocals;
        {
            auto initLoc = initialLocalTypes(ownerName, m.access, m.name, m.descriptor);
            for (size_t li = 0; li < initLoc.size(); ++li) {
                prevLocals.push_back(initLoc[li]);
                if (initLoc[li].tag == VerificationTag::Long || initLoc[li].tag == VerificationTag::Double) {
                    ++li;
                }
            }
        }
        std::int32_t prevPc = -1;

        for (const auto& ef : emittedFrames) {
            std::uint32_t delta = (prevPc < 0) ? ef.pc : (ef.pc - static_cast<std::uint32_t>(prevPc) - 1);
            prevPc = static_cast<std::int32_t>(ef.pc);

            const auto& curLoc = ef.frame->locals;
            const auto& curStk = ef.frame->stack;

            bool sameLocals = (curLoc == prevLocals);
            if (sameLocals && curStk.empty()) {
                if (delta <= 63) {
                    smt.putU1(static_cast<std::uint8_t>(delta));
                } else {
                    smt.putU1(251);
                    smt.putU2(static_cast<std::uint16_t>(delta));
                }
            } else if (sameLocals && curStk.size() == 1) {
                if (delta <= 63) {
                    smt.putU1(static_cast<std::uint8_t>(64 + delta));
                } else {
                    smt.putU1(247);
                    smt.putU2(static_cast<std::uint16_t>(delta));
                }
                writeVerificationType(smt, sym, curStk[0], labelOffsets);
            } else if (curStk.empty() && curLoc.size() < prevLocals.size() &&
                       prevLocals.size() - curLoc.size() <= 3 &&
                       std::equal(curLoc.begin(), curLoc.end(), prevLocals.begin())) {
                std::size_t chop = prevLocals.size() - curLoc.size();
                smt.putU1(static_cast<std::uint8_t>(251 - chop));
                smt.putU2(static_cast<std::uint16_t>(delta));
            } else if (curStk.empty() && curLoc.size() > prevLocals.size() &&
                       curLoc.size() - prevLocals.size() <= 3 &&
                       std::equal(prevLocals.begin(), prevLocals.end(), curLoc.begin())) {
                std::size_t app = curLoc.size() - prevLocals.size();
                smt.putU1(static_cast<std::uint8_t>(251 + app));
                smt.putU2(static_cast<std::uint16_t>(delta));
                for (size_t k = prevLocals.size(); k < curLoc.size(); ++k) {
                    writeVerificationType(smt, sym, curLoc[k], labelOffsets);
                }
            } else {
                smt.putU1(255);
                smt.putU2(static_cast<std::uint16_t>(delta));
                smt.putU2(static_cast<std::uint16_t>(curLoc.size()));
                for (const auto& lv : curLoc) writeVerificationType(smt, sym, lv, labelOffsets);
                smt.putU2(static_cast<std::uint16_t>(curStk.size()));
                for (const auto& sv : curStk) writeVerificationType(smt, sym, sv, labelOffsets);
            }

            prevLocals = curLoc;
        }

        outCodeAttrBody.putU2(sym.addUtf8("StackMapTable"));
        outCodeAttrBody.putU4(static_cast<std::uint32_t>(smt.size()));
        outCodeAttrBody.putBytes(smt.span());
    }

    outCodeAttrBody.patchU2(subAttrCountPos, subAttrCount);
    return Result<void>::ok();
}

} // namespace

struct ClassWriter::Impl {
    std::uint32_t flags{WriterFlags::ComputeMaxs};
    DefaultTypeHierarchyProvider defaultHierarchy{};
    const ITypeHierarchyProvider* hierarchy{&defaultHierarchy};
    ClassNode model{};
};

ClassWriter::ClassWriter(std::uint32_t flags, const ITypeHierarchyProvider* hierarchy)
    : impl_(std::make_unique<Impl>()) {
    impl_->flags = flags;
    if (hierarchy) impl_->hierarchy = hierarchy;
}

ClassWriter::~ClassWriter() = default;
ClassWriter::ClassWriter(ClassWriter&&) noexcept = default;
ClassWriter& ClassWriter::operator=(ClassWriter&&) noexcept = default;

void ClassWriter::visit(std::uint32_t version, std::uint16_t access,
                        std::string_view name, std::string_view signature,
                        std::string_view superName,
                        std::span<const std::string_view> interfaces) {
    impl_->model.visit(version, access, name, signature, superName, interfaces);
}
void ClassWriter::visitSource(std::string_view source, std::string_view debug) {
    impl_->model.visitSource(source, debug);
}
void ClassWriter::visitNestHost(std::string_view nh) { impl_->model.visitNestHost(nh); }
void ClassWriter::visitOuterClass(std::string_view o, std::string_view n, std::string_view d) {
    impl_->model.visitOuterClass(o, n, d);
}
void ClassWriter::visitAnnotation(const AnnotationNode& a) {
    impl_->model.visitAnnotation(a);
}
void ClassWriter::visitDeprecated() { impl_->model.visitDeprecated(); }
void ClassWriter::visitSynthetic() { impl_->model.visitSynthetic(); }
void ClassWriter::visitNestMember(std::string_view nm) { impl_->model.visitNestMember(nm); }
void ClassWriter::visitPermittedSubclass(std::string_view ps) { impl_->model.visitPermittedSubclass(ps); }
void ClassWriter::visitInnerClass(std::string_view n, std::string_view o, std::string_view i, std::uint16_t a) {
    impl_->model.visitInnerClass(n, o, i, a);
}
void ClassWriter::visitRecordComponent(const RecordComponentInfo& rc) {
    impl_->model.visitRecordComponent(rc);
}
void ClassWriter::visitRawAttribute(std::string_view, std::span<const std::byte>) {}

std::unique_ptr<IFieldVisitor> ClassWriter::visitField(std::uint16_t access, std::string_view name,
                                                       std::string_view descriptor, std::string_view signature) {
    impl_->model.fields.push_back(FieldNode{access, std::string(name), std::string(descriptor), std::string(signature)});
    return std::make_unique<WriterFieldVisitor>(impl_->model.fields.back());
}

std::unique_ptr<IMethodVisitor> ClassWriter::visitMethod(std::uint16_t access, std::string_view name,
                                                         std::string_view descriptor, std::string_view signature,
                                                         std::span<const std::string_view> exceptions) {
    MethodNode mn;
    mn.access = access;
    mn.name = name;
    mn.descriptor = descriptor;
    mn.signature = signature;
    for (auto e : exceptions) mn.exceptions.emplace_back(e);
    impl_->model.methods.push_back(std::move(mn));
    return std::make_unique<WriterMethodVisitor>(impl_->model.methods.back());
}

void ClassWriter::visitEnd() {}

Result<std::vector<std::byte>> ClassWriter::toByteArray() {
    SymbolTable sym;
    auto& cls = impl_->model;

    std::uint16_t thisIdx = sym.addClass(cls.name);
    std::uint16_t superIdx = cls.superName.empty() ? 0 : sym.addClass(cls.superName);
    std::vector<std::uint16_t> ifaceIdxs;
    ifaceIdxs.reserve(cls.interfaces.size());
    for (const auto& iface : cls.interfaces) {
        ifaceIdxs.push_back(sym.addClass(iface));
    }

    // Serialize fields, methods, and class attributes into a body buffer first
    // so SymbolTable receives all Utf8/Class/Methodref/BootstrapMethod entries before CP is written.
    ByteVector body;

    // Fields
    body.putU2(static_cast<std::uint16_t>(cls.fields.size()));
    for (const auto& f : cls.fields) {
        body.putU2(f.access);
        body.putU2(sym.addUtf8(f.name));
        body.putU2(sym.addUtf8(f.descriptor));
        std::uint16_t attrCnt = 0;
        size_t attrCntPos = body.size();
        body.putU2(0);
        if (f.constantValue) {
            ++attrCnt;
            bool dummyTwo = false;
            std::uint16_t cIdx = sym.addLdcConstant(*f.constantValue, dummyTwo);
            body.putU2(sym.addUtf8("ConstantValue"));
            body.putU4(2);
            body.putU2(cIdx);
        }
        if (!f.signature.empty()) {
            ++attrCnt;
            body.putU2(sym.addUtf8("Signature"));
            body.putU4(2);
            body.putU2(sym.addUtf8(f.signature));
        }
        if (f.deprecated) { ++attrCnt; body.putU2(sym.addUtf8("Deprecated")); body.putU4(0); }
        if (f.synthetic) { ++attrCnt; body.putU2(sym.addUtf8("Synthetic")); body.putU4(0); }
        writeAnnotationsAttrs(body, sym, f.annotations, attrCnt);
        body.patchU2(attrCntPos, attrCnt);
    }

    // Methods
    body.putU2(static_cast<std::uint16_t>(cls.methods.size()));
    for (auto& m : cls.methods) {
        body.putU2(m.access);
        body.putU2(sym.addUtf8(m.name));
        body.putU2(sym.addUtf8(m.descriptor));
        std::uint16_t attrCnt = 0;
        size_t attrCntPos = body.size();
        body.putU2(0);

        if (m.hasCode) {
            ++attrCnt;
            ByteVector codeBody;
            auto res = serializeMethodCode(m, cls.name, impl_->flags, *impl_->hierarchy, sym, codeBody);
            if (!res) return res.error();
            body.putU2(sym.addUtf8("Code"));
            body.putU4(static_cast<std::uint32_t>(codeBody.size()));
            body.putBytes(codeBody.span());
        }
        if (!m.exceptions.empty()) {
            ++attrCnt;
            body.putU2(sym.addUtf8("Exceptions"));
            body.putU4(static_cast<std::uint32_t>(2 + m.exceptions.size() * 2));
            body.putU2(static_cast<std::uint16_t>(m.exceptions.size()));
            for (const auto& ex : m.exceptions) body.putU2(sym.addClass(ex));
        }
        if (!m.signature.empty()) {
            ++attrCnt;
            body.putU2(sym.addUtf8("Signature"));
            body.putU4(2);
            body.putU2(sym.addUtf8(m.signature));
        }
        if (!m.parameters.empty()) {
            ++attrCnt;
            body.putU2(sym.addUtf8("MethodParameters"));
            body.putU4(static_cast<std::uint32_t>(1 + m.parameters.size() * 4));
            body.putU1(static_cast<std::uint8_t>(m.parameters.size()));
            for (const auto& p : m.parameters) {
                body.putU2(p.name.empty() ? 0 : sym.addUtf8(p.name));
                body.putU2(p.access);
            }
        }
        if (m.deprecated) { ++attrCnt; body.putU2(sym.addUtf8("Deprecated")); body.putU4(0); }
        if (m.synthetic) { ++attrCnt; body.putU2(sym.addUtf8("Synthetic")); body.putU4(0); }
        writeAnnotationsAttrs(body, sym, m.annotations, attrCnt);
        if (m.annotationDefault) {
            ++attrCnt;
            ByteVector defBuf;
            writeElementValue(defBuf, sym, *m.annotationDefault);
            body.putU2(sym.addUtf8("AnnotationDefault"));
            body.putU4(static_cast<std::uint32_t>(defBuf.size()));
            body.putBytes(defBuf.span());
        }
        if (!m.parameterAnnotations.empty()) {
            std::uint8_t maxP = 0;
            for (const auto& [pi, _] : m.parameterAnnotations) {
                if (pi > maxP) maxP = pi;
            }
            auto emitParamGroup = [&](bool vis, std::string_view attrName) {
                std::vector<std::vector<const AnnotationNode*>> perParam(maxP + 1);
                bool any = false;
                for (const auto& [pi, ann] : m.parameterAnnotations) {
                    if (ann.visible == vis) {
                        perParam[pi].push_back(&ann);
                        any = true;
                    }
                }
                if (!any) return;
                ++attrCnt;
                ByteVector pBuf;
                pBuf.putU1(static_cast<std::uint8_t>(perParam.size()));
                for (const auto& list : perParam) {
                    pBuf.putU2(static_cast<std::uint16_t>(list.size()));
                    for (const auto* a : list) writeAnnotation(pBuf, sym, *a);
                }
                body.putU2(sym.addUtf8(attrName));
                body.putU4(static_cast<std::uint32_t>(pBuf.size()));
                body.putBytes(pBuf.span());
            };
            emitParamGroup(true, "RuntimeVisibleParameterAnnotations");
            emitParamGroup(false, "RuntimeInvisibleParameterAnnotations");
        }
        body.patchU2(attrCntPos, attrCnt);
    }

    // Class attributes
    std::uint16_t clsAttrCnt = 0;
    size_t clsAttrCntPos = body.size();
    body.putU2(0);

    if (!cls.sourceFile.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("SourceFile"));
        body.putU4(2);
        body.putU2(sym.addUtf8(cls.sourceFile));
    }
    if (!cls.signature.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("Signature"));
        body.putU4(2);
        body.putU2(sym.addUtf8(cls.signature));
    }
    if (!cls.nestHost.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("NestHost"));
        body.putU4(2);
        body.putU2(sym.addClass(cls.nestHost));
    }
    if (!cls.outerClass.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("EnclosingMethod"));
        body.putU4(4);
        body.putU2(sym.addClass(cls.outerClass));
        body.putU2(cls.outerMethod.empty() ? 0 : sym.addNameAndType(cls.outerMethod, cls.outerMethodDesc));
    }
    if (!cls.nestMembers.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("NestMembers"));
        body.putU4(static_cast<std::uint32_t>(2 + cls.nestMembers.size() * 2));
        body.putU2(static_cast<std::uint16_t>(cls.nestMembers.size()));
        for (const auto& nm : cls.nestMembers) body.putU2(sym.addClass(nm));
    }
    if (!cls.permittedSubclasses.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("PermittedSubclasses"));
        body.putU4(static_cast<std::uint32_t>(2 + cls.permittedSubclasses.size() * 2));
        body.putU2(static_cast<std::uint16_t>(cls.permittedSubclasses.size()));
        for (const auto& ps : cls.permittedSubclasses) body.putU2(sym.addClass(ps));
    }
    if (!cls.innerClasses.empty()) {
        ++clsAttrCnt;
        body.putU2(sym.addUtf8("InnerClasses"));
        body.putU4(static_cast<std::uint32_t>(2 + cls.innerClasses.size() * 8));
        body.putU2(static_cast<std::uint16_t>(cls.innerClasses.size()));
        for (const auto& ic : cls.innerClasses) {
            body.putU2(sym.addClass(ic.name));
            body.putU2(ic.outerName.empty() ? 0 : sym.addClass(ic.outerName));
            body.putU2(ic.innerName.empty() ? 0 : sym.addUtf8(ic.innerName));
            body.putU2(ic.access);
        }
    }
    if (!cls.recordComponents.empty()) {
        ++clsAttrCnt;
        ByteVector recBuf;
        recBuf.putU2(static_cast<std::uint16_t>(cls.recordComponents.size()));
        for (const auto& rc : cls.recordComponents) {
            recBuf.putU2(sym.addUtf8(rc.name));
            recBuf.putU2(sym.addUtf8(rc.descriptor));
            std::uint16_t rcAttrCnt = 0;
            size_t rcAttrCntPos = recBuf.size();
            recBuf.putU2(0);
            if (!rc.signature.empty()) {
                ++rcAttrCnt;
                recBuf.putU2(sym.addUtf8("Signature"));
                recBuf.putU4(2);
                recBuf.putU2(sym.addUtf8(rc.signature));
            }
            writeAnnotationsAttrs(recBuf, sym, rc.annotations, rcAttrCnt);
            recBuf.patchU2(rcAttrCntPos, rcAttrCnt);
        }
        body.putU2(sym.addUtf8("Record"));
        body.putU4(static_cast<std::uint32_t>(recBuf.size()));
        body.putBytes(recBuf.span());
    }
    if (cls.deprecated) { ++clsAttrCnt; body.putU2(sym.addUtf8("Deprecated")); body.putU4(0); }
    if (cls.synthetic) { ++clsAttrCnt; body.putU2(sym.addUtf8("Synthetic")); body.putU4(0); }
    writeAnnotationsAttrs(body, sym, cls.annotations, clsAttrCnt);

    if (sym.bootstrapMethodCount() > 0) {
        ++clsAttrCnt;
        sym.writeBootstrapMethodsAttributeTo(body);
    }
    body.patchU2(clsAttrCntPos, clsAttrCnt);

    // Final assembly
    ByteVector out(64 + body.size());
    out.putU4(0xCAFEBABEu);
    out.putU2(ClassVersion::minorVersion(cls.version));
    out.putU2(ClassVersion::majorVersion(cls.version));
    sym.writeConstantPoolTo(out);
    out.putU2(cls.access);
    out.putU2(thisIdx);
    out.putU2(superIdx);
    out.putU2(static_cast<std::uint16_t>(ifaceIdxs.size()));
    for (auto idx : ifaceIdxs) out.putU2(idx);
    out.putBytes(body.span());

    return std::move(out.raw());
}

} // namespace cppasm
