#pragma once
#include "cppasm/core/byte_io.hpp"
#include "cppasm/core/symbol_table.hpp"
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include <cstdint>
#include <memory>
#include <vector>

namespace cppasm {

class ClassWriter final : public IClassVisitor {
public:
    explicit ClassWriter(std::uint32_t flags = WriterFlags::ComputeMaxs,
                         const ITypeHierarchyProvider* hierarchy = nullptr);
    ~ClassWriter() override;

    ClassWriter(const ClassWriter&) = delete;
    ClassWriter& operator=(const ClassWriter&) = delete;
    ClassWriter(ClassWriter&&) noexcept;
    ClassWriter& operator=(ClassWriter&&) noexcept;

    [[nodiscard]] Result<std::vector<std::byte>> toByteArray();

    void visit(std::uint32_t version, std::uint16_t access,
               std::string_view name, std::string_view signature,
               std::string_view superName,
               std::span<const std::string_view> interfaces) override;
    void visitSource(std::string_view source, std::string_view debug) override;
    void visitNestHost(std::string_view nestHost) override;
    void visitOuterClass(std::string_view owner, std::string_view name,
                         std::string_view descriptor) override;
    void visitAnnotation(const AnnotationNode& annotation) override;
    void visitDeprecated() override;
    void visitSynthetic() override;
    void visitNestMember(std::string_view nestMember) override;
    void visitPermittedSubclass(std::string_view permittedSubclass) override;
    void visitInnerClass(std::string_view name, std::string_view outerName,
                         std::string_view innerName, std::uint16_t access) override;
    void visitRecordComponent(const RecordComponentInfo& component) override;
    void visitRawAttribute(std::string_view name, std::span<const std::byte> data) override;

    [[nodiscard]] std::unique_ptr<IFieldVisitor> visitField(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature) override;
    [[nodiscard]] std::unique_ptr<IMethodVisitor> visitMethod(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature,
        std::span<const std::string_view> exceptions) override;
    void visitEnd() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cppasm
