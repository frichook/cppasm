#pragma once
#include "cppasm/core/visitors.hpp"
#include <ostream>

namespace cppasm {

// Decorator printing human-readable bytecode disassembly.
class TraceClassVisitor final : public ClassVisitorAdapter {
public:
    TraceClassVisitor(std::ostream& out, IClassVisitor* next = nullptr) noexcept
        : ClassVisitorAdapter(next), out_(out) {}

    void visit(std::uint32_t version, std::uint16_t access,
               std::string_view name, std::string_view signature,
               std::string_view superName,
               std::span<const std::string_view> interfaces) override;
    void visitAnnotation(const AnnotationNode& annotation) override;
    void visitPermittedSubclass(std::string_view permittedSubclass) override;
    void visitRecordComponent(const RecordComponentInfo& component) override;
    std::unique_ptr<IFieldVisitor> visitField(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature) override;
    std::unique_ptr<IMethodVisitor> visitMethod(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature,
        std::span<const std::string_view> exceptions) override;
    void visitEnd() override;

private:
    std::ostream& out_;
};

} // namespace cppasm
