#include "cppasm/util/check_visitor.hpp"

namespace cppasm {

void CheckClassVisitor::visit(std::uint32_t version, std::uint16_t access,
                              std::string_view name, std::string_view signature,
                              std::string_view superName,
                              std::span<const std::string_view> interfaces) {
    if (state_ != State::Init) errors_.emplace_back("visit() must be called first and only once");
    if (name.empty()) errors_.emplace_back("class internal name must not be empty");
    state_ = State::Visited;
    ClassVisitorAdapter::visit(version, access, name, signature, superName, interfaces);
}

void CheckClassVisitor::visitSource(std::string_view source, std::string_view debug) {
    if (state_ != State::Visited) errors_.emplace_back("visitSource() must follow visit()");
    state_ = State::SourceVisited;
    ClassVisitorAdapter::visitSource(source, debug);
}

std::unique_ptr<IFieldVisitor> CheckClassVisitor::visitField(
    std::uint16_t access, std::string_view name, std::string_view descriptor,
    std::string_view signature) {
    if (state_ == State::Init || state_ == State::Ended) {
        errors_.emplace_back("visitField() called in invalid state");
    }
    state_ = State::Members;
    return ClassVisitorAdapter::visitField(access, name, descriptor, signature);
}

std::unique_ptr<IMethodVisitor> CheckClassVisitor::visitMethod(
    std::uint16_t access, std::string_view name, std::string_view descriptor,
    std::string_view signature, std::span<const std::string_view> exceptions) {
    if (state_ == State::Init || state_ == State::Ended) {
        errors_.emplace_back("visitMethod() called in invalid state");
    }
    state_ = State::Members;
    return ClassVisitorAdapter::visitMethod(access, name, descriptor, signature, exceptions);
}

void CheckClassVisitor::visitEnd() {
    if (state_ == State::Init || state_ == State::Ended) {
        errors_.emplace_back("visitEnd() called in invalid state");
    }
    state_ = State::Ended;
    ClassVisitorAdapter::visitEnd();
}

} // namespace cppasm
