#pragma once
#include "cppasm/builder/code_builder.hpp"
#include "cppasm/core/types.hpp"
#include "cppasm/core/visitors.hpp"
#include "cppasm/tree/insn.hpp"
#include <concepts>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace cppasm {

struct TryCatchBlockNode {
    LabelId start{INVALID_LABEL};
    LabelId end{INVALID_LABEL};
    LabelId handler{INVALID_LABEL};
    std::string type{}; // empty = catch-all (finally)
};

struct LocalVariableNode {
    std::string name{};
    std::string descriptor{};
    std::string signature{};
    LabelId start{INVALID_LABEL};
    LabelId end{INVALID_LABEL};
    std::uint16_t index{0};
};

struct FieldNode {
    std::uint16_t access{0};
    std::string name{};
    std::string descriptor{};
    std::string signature{};
    std::optional<LdcValue> constantValue{};
    std::vector<AnnotationNode> annotations{};
    bool deprecated{false};
    bool synthetic{false};

    [[nodiscard]] AnnotationNode* findAnnotation(std::string_view desc) noexcept;
};

struct MethodNode {
    std::uint16_t access{0};
    std::string name{};
    std::string descriptor{};
    std::string signature{};
    std::vector<std::string> exceptions{};
    std::vector<MethodParameterInfo> parameters{};
    std::vector<AnnotationNode> annotations{};
    std::vector<std::pair<std::uint8_t, AnnotationNode>> parameterAnnotations{};
    std::optional<AnnotationValue> annotationDefault{};
    bool deprecated{false};
    bool synthetic{false};
    bool hasCode{false};

    std::vector<Insn> instructions{};
    std::vector<TryCatchBlockNode> tryCatchBlocks{};
    std::vector<LocalVariableNode> localVariables{};
    std::uint16_t maxStack{0};
    std::uint16_t maxLocals{0};
    LabelId nextLabelId{0};

    LabelId newLabel() noexcept { return nextLabelId++; }

    [[nodiscard]] AnnotationNode* findAnnotation(std::string_view desc) noexcept;
    [[nodiscard]] std::unique_ptr<IMethodVisitor> createCollector();

    // Convenience helpers for raw instruction editing
    void insertAtStart(std::vector<Insn> prefix);
    size_t replaceStringLdc(std::string_view from, std::string_view to);

    // Ergonomic CodeBuilder integration directly on MethodNode
    template <std::invocable<CodeBuilder&> Fn>
    void rewrite(Fn&& fn) {
        instructions.clear();
        tryCatchBlocks.clear();
        localVariables.clear();
        hasCode = true;
        nextLabelId = 0;
        auto mv = createCollector();
        CodeBuilder cb(*mv, 0);
        std::forward<Fn>(fn)(cb);
        nextLabelId = cb.nextLabelId();
    }

    template <std::invocable<CodeBuilder&> Fn>
    void insertBefore(size_t index, Fn&& fn) {
        MethodNode tmp;
        tmp.nextLabelId = nextLabelId;
        {
            auto mv = tmp.createCollector();
            CodeBuilder cb(*mv, nextLabelId);
            std::forward<Fn>(fn)(cb);
            nextLabelId = cb.nextLabelId();
        }
        hasCode = true;
        if (index > instructions.size()) index = instructions.size();
        instructions.insert(instructions.begin() + static_cast<ptrdiff_t>(index),
                            std::make_move_iterator(tmp.instructions.begin()),
                            std::make_move_iterator(tmp.instructions.end()));
        for (auto& tc : tmp.tryCatchBlocks) tryCatchBlocks.push_back(std::move(tc));
    }

    template <std::invocable<CodeBuilder&> Fn>
    void insertAtStart(Fn&& fn) {
        insertBefore(0, std::forward<Fn>(fn));
    }

    template <std::invocable<CodeBuilder&> Fn>
    void insertAfter(size_t index, Fn&& fn) {
        insertBefore(index + 1, std::forward<Fn>(fn));
    }

    template <std::invocable<CodeBuilder&> Fn>
    void append(Fn&& fn) {
        insertBefore(instructions.size(), std::forward<Fn>(fn));
    }

    void accept(IMethodVisitor& mv) const;
};

class ClassNode final : public IClassVisitor {
public:
    std::uint32_t version{ClassVersion::Java21};
    std::uint16_t access{AccessFlags::ACC_PUBLIC | AccessFlags::ACC_SUPER};
    std::string name{};
    std::string signature{};
    std::string superName{"java/lang/Object"};
    std::vector<std::string> interfaces{};
    std::string sourceFile{};
    std::string sourceDebug{};
    std::string nestHost{};
    std::string outerClass{};
    std::string outerMethod{};
    std::string outerMethodDesc{};
    bool deprecated{false};
    bool synthetic{false};
    std::vector<std::string> nestMembers{};
    std::vector<std::string> permittedSubclasses{};
    std::vector<InnerClassInfo> innerClasses{};
    std::vector<RecordComponentInfo> recordComponents{};
    std::vector<AnnotationNode> annotations{};
    std::vector<FieldNode> fields{};
    std::vector<MethodNode> methods{};

    void accept(IClassVisitor& cv) const;

    // Convenience lookups & builders
    [[nodiscard]] AnnotationNode* findAnnotation(std::string_view desc) noexcept;
    MethodNode* findMethod(std::string_view mName, std::string_view mDesc = {}) noexcept;
    const MethodNode* findMethod(std::string_view mName, std::string_view mDesc = {}) const noexcept;

    template <std::invocable<CodeBuilder&> Fn>
    MethodNode& addMethod(std::uint16_t mAccess, std::string_view mName,
                          std::string_view mDesc, Fn&& body,
                          std::string_view mSig = {}) {
        MethodNode mn;
        mn.access = mAccess;
        mn.name = mName;
        mn.descriptor = mDesc;
        mn.signature = mSig;
        mn.rewrite(std::forward<Fn>(body));
        methods.push_back(std::move(mn));
        return methods.back();
    }

    // IClassVisitor implementation (Core -> Tree bridge)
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
};

} // namespace cppasm
