#pragma once
#include "cppasm/core/visitors.hpp"
#include <string>
#include <vector>

namespace cppasm {

// Decorator validating OW2 ASM visitor protocol order.
class CheckClassVisitor final : public ClassVisitorAdapter {
public:
    explicit CheckClassVisitor(IClassVisitor* next = nullptr) noexcept
        : ClassVisitorAdapter(next) {}

    [[nodiscard]] bool valid() const noexcept { return errors_.empty(); }
    [[nodiscard]] const std::vector<std::string>& errors() const noexcept { return errors_; }

    void visit(std::uint32_t version, std::uint16_t access,
               std::string_view name, std::string_view signature,
               std::string_view superName,
               std::span<const std::string_view> interfaces) override;
    void visitSource(std::string_view source, std::string_view debug) override;
    std::unique_ptr<IFieldVisitor> visitField(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature) override;
    std::unique_ptr<IMethodVisitor> visitMethod(
        std::uint16_t access, std::string_view name, std::string_view descriptor,
        std::string_view signature,
        std::span<const std::string_view> exceptions) override;
    void visitEnd() override;

private:
    enum class State { Init, Visited, SourceVisited, Members, Ended };
    State state_{State::Init};
    std::vector<std::string> errors_;
};

} // namespace cppasm
