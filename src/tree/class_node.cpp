#include "cppasm/tree/class_node.hpp"
#include <algorithm>

namespace cppasm {

namespace {
class NodeFieldVisitor final : public IFieldVisitor {
public:
    explicit NodeFieldVisitor(FieldNode& f) : f_(f) {}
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

class NodeMethodVisitor final : public IMethodVisitor {
public:
    explicit NodeMethodVisitor(MethodNode& m) : m_(m) {}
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
    void visitInsn(std::uint8_t op) override { m_.instructions.push_back(SimpleInsn{op}); }
    void visitIntInsn(std::uint8_t op, std::int16_t operand) override {
        m_.instructions.push_back(IntInsn{op, operand});
    }
    void visitVarInsn(std::uint8_t op, std::uint16_t idx) override {
        m_.instructions.push_back(VarInsn{op, idx});
    }
    void visitTypeInsn(std::uint8_t op, std::string_view t) override {
        m_.instructions.push_back(TypeInsn{op, std::string(t)});
    }
    void visitFieldInsn(std::uint8_t op, std::string_view o, std::string_view n, std::string_view d) override {
        m_.instructions.push_back(FieldInsn{op, std::string(o), std::string(n), std::string(d)});
    }
    void visitMethodInsn(std::uint8_t op, std::string_view o, std::string_view n,
                         std::string_view d, bool iface) override {
        m_.instructions.push_back(MethodInsn{op, std::string(o), std::string(n), std::string(d), iface});
    }
    void visitInvokeDynamicInsn(std::string_view n, std::string_view d,
                                const MethodHandle& bsm, const std::vector<BootstrapArg>& args) override {
        m_.instructions.push_back(InvokeDynamicInsn{std::string(n), std::string(d), bsm, args});
    }
    void visitJumpInsn(std::uint8_t op, LabelId l) override {
        if (l != INVALID_LABEL && l >= m_.nextLabelId) m_.nextLabelId = l + 1;
        m_.instructions.push_back(JumpInsn{op, l});
    }
    void visitLabel(LabelId l) override {
        if (l != INVALID_LABEL && l >= m_.nextLabelId) m_.nextLabelId = l + 1;
        m_.instructions.push_back(LabelInsn{l});
    }
    void visitLdcInsn(const LdcValue& v) override {
        m_.instructions.push_back(LdcInsn{v});
    }
    void visitIincInsn(std::uint16_t idx, std::int16_t inc) override {
        m_.instructions.push_back(IincInsn{idx, inc});
    }
    void visitTableSwitchInsn(std::int32_t mn, std::int32_t mx, LabelId d, std::span<const LabelId> ls) override {
        if (d != INVALID_LABEL && d >= m_.nextLabelId) m_.nextLabelId = d + 1;
        for (auto l : ls) if (l != INVALID_LABEL && l >= m_.nextLabelId) m_.nextLabelId = l + 1;
        m_.instructions.push_back(TableSwitchInsn{mn, mx, d, {ls.begin(), ls.end()}});
    }
    void visitLookupSwitchInsn(LabelId d, std::span<const std::int32_t> k, std::span<const LabelId> ls) override {
        if (d != INVALID_LABEL && d >= m_.nextLabelId) m_.nextLabelId = d + 1;
        for (auto l : ls) if (l != INVALID_LABEL && l >= m_.nextLabelId) m_.nextLabelId = l + 1;
        m_.instructions.push_back(LookupSwitchInsn{d, {k.begin(), k.end()}, {ls.begin(), ls.end()}});
    }
    void visitMultiANewArrayInsn(std::string_view d, std::uint8_t dims) override {
        m_.instructions.push_back(MultiANewArrayInsn{std::string(d), dims});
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
} // namespace

AnnotationNode* FieldNode::findAnnotation(std::string_view desc) noexcept {
    for (auto& a : annotations) {
        if (a.descriptor == desc) return &a;
    }
    return nullptr;
}

AnnotationNode* MethodNode::findAnnotation(std::string_view desc) noexcept {
    for (auto& a : annotations) {
        if (a.descriptor == desc) return &a;
    }
    return nullptr;
}

std::unique_ptr<IMethodVisitor> MethodNode::createCollector() {
    return std::make_unique<NodeMethodVisitor>(*this);
}

void MethodNode::insertAtStart(std::vector<Insn> prefix) {
    instructions.insert(instructions.begin(),
                        std::make_move_iterator(prefix.begin()),
                        std::make_move_iterator(prefix.end()));
}

size_t MethodNode::replaceStringLdc(std::string_view from, std::string_view to) {
    size_t count = 0;
    for (auto& insn : instructions) {
        if (auto* ldc = std::get_if<LdcInsn>(&insn)) {
            if (auto* s = std::get_if<std::string>(&ldc->value)) {
                if (*s == from) {
                    *s = std::string(to);
                    ++count;
                }
            }
        }
    }
    return count;
}

void MethodNode::accept(IMethodVisitor& mv) const {
    if (!signature.empty()) mv.visitSignature(signature);
    for (const auto& a : annotations) mv.visitAnnotation(a);
    for (const auto& [pi, a] : parameterAnnotations) mv.visitParameterAnnotation(pi, a);
    if (annotationDefault) mv.visitAnnotationDefault(*annotationDefault);
    if (!exceptions.empty()) {
        std::vector<std::string_view> exViews(exceptions.begin(), exceptions.end());
        mv.visitExceptions(exViews);
    }
    if (deprecated) mv.visitDeprecated();
    if (synthetic) mv.visitSynthetic();
    for (const auto& p : parameters) mv.visitParameter(p.name, p.access);

    if (hasCode) {
        mv.visitCode();
        for (const auto& tc : tryCatchBlocks) {
            mv.visitTryCatchBlock(tc.start, tc.end, tc.handler, tc.type);
        }
        for (const auto& insn : instructions) {
            std::visit([&](const auto& node) {
                using T = std::decay_t<decltype(node)>;
                if constexpr (std::is_same_v<T, SimpleInsn>) mv.visitInsn(node.opcode);
                else if constexpr (std::is_same_v<T, IntInsn>) mv.visitIntInsn(node.opcode, node.operand);
                else if constexpr (std::is_same_v<T, VarInsn>) mv.visitVarInsn(node.opcode, node.varIndex);
                else if constexpr (std::is_same_v<T, TypeInsn>) mv.visitTypeInsn(node.opcode, node.type);
                else if constexpr (std::is_same_v<T, FieldInsn>) mv.visitFieldInsn(node.opcode, node.owner, node.name, node.descriptor);
                else if constexpr (std::is_same_v<T, MethodInsn>) mv.visitMethodInsn(node.opcode, node.owner, node.name, node.descriptor, node.isInterface);
                else if constexpr (std::is_same_v<T, InvokeDynamicInsn>) mv.visitInvokeDynamicInsn(node.name, node.descriptor, node.bsm, node.bsmArgs);
                else if constexpr (std::is_same_v<T, JumpInsn>) mv.visitJumpInsn(node.opcode, node.label);
                else if constexpr (std::is_same_v<T, LdcInsn>) mv.visitLdcInsn(node.value);
                else if constexpr (std::is_same_v<T, IincInsn>) mv.visitIincInsn(node.varIndex, node.increment);
                else if constexpr (std::is_same_v<T, TableSwitchInsn>) mv.visitTableSwitchInsn(node.minVal, node.maxVal, node.dflt, node.labels);
                else if constexpr (std::is_same_v<T, LookupSwitchInsn>) mv.visitLookupSwitchInsn(node.dflt, node.keys, node.labels);
                else if constexpr (std::is_same_v<T, MultiANewArrayInsn>) mv.visitMultiANewArrayInsn(node.descriptor, node.numDimensions);
                else if constexpr (std::is_same_v<T, LabelInsn>) mv.visitLabel(node.label);
                else if constexpr (std::is_same_v<T, FrameInsn>) mv.visitFrame(node.locals, node.stack);
                else if constexpr (std::is_same_v<T, LineNumberInsn>) mv.visitLineNumber(node.line, node.start);
            }, insn);
        }
        for (const auto& lv : localVariables) {
            mv.visitLocalVariable(lv.name, lv.descriptor, lv.signature, lv.start, lv.end, lv.index);
        }
        mv.visitMaxs(maxStack, maxLocals);
    }
    mv.visitEnd();
}

void ClassNode::accept(IClassVisitor& cv) const {
    std::vector<std::string_view> ifaceViews(interfaces.begin(), interfaces.end());
    cv.visit(version, access, name, signature, superName, ifaceViews);
    if (!sourceFile.empty() || !sourceDebug.empty()) cv.visitSource(sourceFile, sourceDebug);
    if (!nestHost.empty()) cv.visitNestHost(nestHost);
    if (!outerClass.empty()) cv.visitOuterClass(outerClass, outerMethod, outerMethodDesc);
    for (const auto& a : annotations) cv.visitAnnotation(a);
    if (deprecated) cv.visitDeprecated();
    if (synthetic) cv.visitSynthetic();
    for (const auto& nm : nestMembers) cv.visitNestMember(nm);
    for (const auto& ps : permittedSubclasses) cv.visitPermittedSubclass(ps);
    for (const auto& ic : innerClasses) cv.visitInnerClass(ic.name, ic.outerName, ic.innerName, ic.access);
    for (const auto& rc : recordComponents) cv.visitRecordComponent(rc);

    for (const auto& f : fields) {
        if (auto fv = cv.visitField(f.access, f.name, f.descriptor, f.signature)) {
            if (f.constantValue) fv->visitConstantValue(*f.constantValue);
            for (const auto& a : f.annotations) fv->visitAnnotation(a);
            if (!f.signature.empty()) fv->visitSignature(f.signature);
            if (f.deprecated) fv->visitDeprecated();
            if (f.synthetic) fv->visitSynthetic();
            fv->visitEnd();
        }
    }
    for (const auto& m : methods) {
        std::vector<std::string_view> exViews(m.exceptions.begin(), m.exceptions.end());
        if (auto mv = cv.visitMethod(m.access, m.name, m.descriptor, m.signature, exViews)) {
            m.accept(*mv);
        }
    }
    cv.visitEnd();
}

AnnotationNode* ClassNode::findAnnotation(std::string_view desc) noexcept {
    for (auto& a : annotations) {
        if (a.descriptor == desc) return &a;
    }
    return nullptr;
}

MethodNode* ClassNode::findMethod(std::string_view mName, std::string_view mDesc) noexcept {
    for (auto& m : methods) {
        if (m.name == mName && (mDesc.empty() || m.descriptor == mDesc)) return &m;
    }
    return nullptr;
}

const MethodNode* ClassNode::findMethod(std::string_view mName, std::string_view mDesc) const noexcept {
    for (const auto& m : methods) {
        if (m.name == mName && (mDesc.empty() || m.descriptor == mDesc)) return &m;
    }
    return nullptr;
}

void ClassNode::visit(std::uint32_t ver, std::uint16_t acc, std::string_view n,
                      std::string_view sig, std::string_view sup,
                      std::span<const std::string_view> ifaces) {
    version = ver;
    access = acc;
    name = n;
    signature = sig;
    superName = sup;
    interfaces.assign(ifaces.begin(), ifaces.end());
}

void ClassNode::visitSource(std::string_view src, std::string_view dbg) {
    sourceFile = src;
    sourceDebug = dbg;
}
void ClassNode::visitNestHost(std::string_view nh) { nestHost = nh; }
void ClassNode::visitOuterClass(std::string_view o, std::string_view n, std::string_view d) {
    outerClass = o; outerMethod = n; outerMethodDesc = d;
}
void ClassNode::visitAnnotation(const AnnotationNode& a) { annotations.push_back(a); }
void ClassNode::visitDeprecated() { deprecated = true; }
void ClassNode::visitSynthetic() { synthetic = true; }
void ClassNode::visitNestMember(std::string_view nm) { nestMembers.emplace_back(nm); }
void ClassNode::visitPermittedSubclass(std::string_view ps) { permittedSubclasses.emplace_back(ps); }
void ClassNode::visitInnerClass(std::string_view n, std::string_view o, std::string_view i, std::uint16_t a) {
    innerClasses.push_back(InnerClassInfo{std::string(n), std::string(o), std::string(i), a});
}
void ClassNode::visitRecordComponent(const RecordComponentInfo& rc) {
    recordComponents.push_back(rc);
}
void ClassNode::visitRawAttribute(std::string_view, std::span<const std::byte>) {}

std::unique_ptr<IFieldVisitor> ClassNode::visitField(std::uint16_t a, std::string_view n,
                                                     std::string_view d, std::string_view s) {
    fields.push_back(FieldNode{a, std::string(n), std::string(d), std::string(s)});
    return std::make_unique<NodeFieldVisitor>(fields.back());
}

std::unique_ptr<IMethodVisitor> ClassNode::visitMethod(std::uint16_t a, std::string_view n,
                                                       std::string_view d, std::string_view s,
                                                       std::span<const std::string_view> ex) {
    MethodNode mn;
    mn.access = a;
    mn.name = n;
    mn.descriptor = d;
    mn.signature = s;
    for (auto e : ex) mn.exceptions.emplace_back(e);
    methods.push_back(std::move(mn));
    return std::make_unique<NodeMethodVisitor>(methods.back());
}

void ClassNode::visitEnd() {}

} // namespace cppasm
