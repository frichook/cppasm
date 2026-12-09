#include "cppasm/util/trace_visitor.hpp"
#include "cppasm/core/opcodes.hpp"

namespace cppasm {

namespace {
class TraceMethodVisitor final : public MethodVisitorAdapter {
public:
    TraceMethodVisitor(std::ostream& out, std::unique_ptr<IMethodVisitor> next)
        : MethodVisitorAdapter(std::move(next)), out_(out) {}

    void visitCode() override {
        out_ << "  {\n";
        MethodVisitorAdapter::visitCode();
    }
    void visitInsn(std::uint8_t op) override {
        out_ << "    " << OpcodeRegistry::instance().get(op).mnemonic << "\n";
        MethodVisitorAdapter::visitInsn(op);
    }
    void visitVarInsn(std::uint8_t op, std::uint16_t idx) override {
        out_ << "    " << OpcodeRegistry::instance().get(op).mnemonic << " " << idx << "\n";
        MethodVisitorAdapter::visitVarInsn(op, idx);
    }
    void visitMethodInsn(std::uint8_t op, std::string_view owner, std::string_view name,
                         std::string_view desc, bool iface) override {
        out_ << "    " << OpcodeRegistry::instance().get(op).mnemonic
             << " " << owner << "." << name << desc << "\n";
        MethodVisitorAdapter::visitMethodInsn(op, owner, name, desc, iface);
    }
    void visitInvokeDynamicInsn(std::string_view name, std::string_view desc,
                                const MethodHandle& bsm, const std::vector<BootstrapArg>& args) override {
        out_ << "    invokedynamic " << name << desc
             << " [bsm=" << bsm.owner << "." << bsm.name << ", args=" << args.size() << "]\n";
        MethodVisitorAdapter::visitInvokeDynamicInsn(name, desc, bsm, args);
    }
    void visitJumpInsn(std::uint8_t op, LabelId l) override {
        out_ << "    " << OpcodeRegistry::instance().get(op).mnemonic << " L" << l << "\n";
        MethodVisitorAdapter::visitJumpInsn(op, l);
    }
    void visitLabel(LabelId l) override {
        out_ << "   L" << l << ":\n";
        MethodVisitorAdapter::visitLabel(l);
    }
    void visitMaxs(std::uint16_t ms, std::uint16_t ml) override {
        out_ << "    // max_stack=" << ms << ", max_locals=" << ml << "\n  }\n";
        MethodVisitorAdapter::visitMaxs(ms, ml);
    }
private:
    std::ostream& out_;
};
} // namespace

void TraceClassVisitor::visit(std::uint32_t version, std::uint16_t access,
                              std::string_view name, std::string_view signature,
                              std::string_view superName,
                              std::span<const std::string_view> interfaces) {
    out_ << "// class version " << ClassVersion::majorVersion(version)
         << "." << ClassVersion::minorVersion(version) << "\n";
    out_ << "class " << name << " extends " << superName << "\n";
    ClassVisitorAdapter::visit(version, access, name, signature, superName, interfaces);
}

void TraceClassVisitor::visitAnnotation(const AnnotationNode& ann) {
    out_ << "  @" << ann.descriptor << (ann.visible ? " (runtime)" : " (class)") << "\n";
    ClassVisitorAdapter::visitAnnotation(ann);
}

void TraceClassVisitor::visitPermittedSubclass(std::string_view ps) {
    out_ << "  permits " << ps << "\n";
    ClassVisitorAdapter::visitPermittedSubclass(ps);
}

void TraceClassVisitor::visitRecordComponent(const RecordComponentInfo& rc) {
    out_ << "  record_component " << rc.name << " : " << rc.descriptor << "\n";
    ClassVisitorAdapter::visitRecordComponent(rc);
}

std::unique_ptr<IFieldVisitor> TraceClassVisitor::visitField(
    std::uint16_t access, std::string_view name, std::string_view descriptor,
    std::string_view signature) {
    out_ << "  field " << name << " : " << descriptor << "\n";
    return ClassVisitorAdapter::visitField(access, name, descriptor, signature);
}

std::unique_ptr<IMethodVisitor> TraceClassVisitor::visitMethod(
    std::uint16_t access, std::string_view name, std::string_view descriptor,
    std::string_view signature, std::span<const std::string_view> exceptions) {
    out_ << "  method " << name << descriptor << "\n";
    return std::make_unique<TraceMethodVisitor>(
        out_, ClassVisitorAdapter::visitMethod(access, name, descriptor, signature, exceptions));
}

void TraceClassVisitor::visitEnd() {
    out_ << "// end class\n";
    ClassVisitorAdapter::visitEnd();
}

} // namespace cppasm
