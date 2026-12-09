#pragma once
#include "cppasm/builder/code_builder.hpp"
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cppasm {

// Staged + Fluent Builder guaranteeing valid OW2 ASM visitor order at compile time.
class ClassBuilder {
public:
    class MemberStage {
    public:
        explicit MemberStage(IClassVisitor& cv) noexcept : cv_(cv) {}
        MemberStage(const MemberStage&) = delete;
        MemberStage& operator=(const MemberStage&) = delete;
        MemberStage(MemberStage&& other) noexcept
            : cv_(other.cv_), ended_(std::exchange(other.ended_, true)) {}
        ~MemberStage() {
            if (!ended_) cv_.visitEnd();
        }

        MemberStage& annotation(const AnnotationNode& ann) & {
            cv_.visitAnnotation(ann);
            return *this;
        }
        MemberStage&& annotation(const AnnotationNode& ann) && {
            return std::move(annotation(ann));
        }

        MemberStage& field(std::uint16_t access, std::string_view name,
                           std::string_view descriptor,
                           std::optional<LdcValue> constantValue = std::nullopt,
                           std::string_view signature = {}) & {
            if (auto fv = cv_.visitField(access, name, descriptor, signature)) {
                if (constantValue) fv->visitConstantValue(*constantValue);
                fv->visitEnd();
            }
            return *this;
        }
        MemberStage&& field(std::uint16_t access, std::string_view name,
                            std::string_view descriptor,
                            std::optional<LdcValue> constantValue = std::nullopt,
                            std::string_view signature = {}) && {
            return std::move(field(access, name, descriptor, std::move(constantValue), signature));
        }

        template <std::invocable<CodeBuilder&> Fn>
        MemberStage& method(std::uint16_t access, std::string_view name,
                            std::string_view descriptor, Fn&& body,
                            std::string_view signature = {},
                            std::span<const std::string_view> exceptions = {}) & {
            if (auto mv = cv_.visitMethod(access, name, descriptor, signature, exceptions)) {
                mv->visitCode();
                CodeBuilder cb(*mv);
                std::forward<Fn>(body)(cb);
                mv->visitMaxs(0, 0);
                mv->visitEnd();
            }
            return *this;
        }
        template <std::invocable<CodeBuilder&> Fn>
        MemberStage&& method(std::uint16_t access, std::string_view name,
                             std::string_view descriptor, Fn&& body,
                             std::string_view signature = {},
                             std::span<const std::string_view> exceptions = {}) && {
            return std::move(method(access, name, descriptor, std::forward<Fn>(body), signature, exceptions));
        }

        // Generates a standard public no-arg constructor calling super.<init>()V
        MemberStage& defaultConstructor(std::string_view superInternalName = "java/lang/Object") & {
            return method(AccessFlags::ACC_PUBLIC, "<init>", "()V", [&](CodeBuilder& c) {
                c.aload(0).invokespecial(superInternalName, "<init>", "()V").vreturn();
            });
        }
        MemberStage&& defaultConstructor(std::string_view superInternalName = "java/lang/Object") && {
            return std::move(defaultConstructor(superInternalName));
        }

        void build() {
            if (!ended_) {
                cv_.visitEnd();
                ended_ = true;
            }
        }

    private:
        IClassVisitor& cv_;
        bool ended_{false};
    };

    class HeaderStage {
    public:
        HeaderStage(IClassVisitor& cv, std::uint32_t ver, std::uint16_t acc,
                    std::string_view name) noexcept
            : cv_(cv), version_(ver), access_(acc), name_(name) {}

        HeaderStage& superClass(std::string_view s) & noexcept { super_ = s; return *this; }
        HeaderStage&& superClass(std::string_view s) && noexcept { return std::move(superClass(s)); }

        HeaderStage& sourceFile(std::string_view src) & noexcept { source_ = src; return *this; }
        HeaderStage&& sourceFile(std::string_view src) && noexcept { return std::move(sourceFile(src)); }

        HeaderStage& interface_(std::string_view iface) & {
            interfaces_.emplace_back(iface);
            return *this;
        }
        HeaderStage&& interface_(std::string_view iface) && { return std::move(interface_(iface)); }

        [[nodiscard]] MemberStage members() && {
            std::vector<std::string_view> ifaceViews(interfaces_.begin(), interfaces_.end());
            cv_.visit(version_, access_, name_, signature_, super_, ifaceViews);
            if (!source_.empty()) cv_.visitSource(source_, {});
            return MemberStage(cv_);
        }

    private:
        IClassVisitor& cv_;
        std::uint32_t version_;
        std::uint16_t access_;
        std::string_view name_;
        std::string_view super_{"java/lang/Object"};
        std::string_view signature_{};
        std::string_view source_{};
        std::vector<std::string> interfaces_{};
    };

    [[nodiscard]] static HeaderStage create(IClassVisitor& cv, std::uint32_t version,
                                            std::uint16_t access, std::string_view name) noexcept {
        return HeaderStage(cv, version, access, name);
    }
};

// Convenience file I/O helpers for dead-simple usage
[[nodiscard]] Result<std::vector<std::byte>> readFileBytes(const std::filesystem::path& path);
[[nodiscard]] Result<void> writeFileBytes(const std::filesystem::path& path,
                                          std::span<const std::byte> data);

} // namespace cppasm
