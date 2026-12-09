#include <cppasm/cppasm.hpp>
#include <cstdlib>
#include <iostream>

#define CHECK(expr)                                                                 \
    do {                                                                            \
        if (!(expr)) {                                                              \
            std::cerr << "CHECK FAILED at " << __FILE__ << ":" << __LINE__          \
                      << " -> " << #expr << "\n";                                   \
            std::exit(1);                                                           \
        }                                                                           \
    } while (false)

using namespace cppasm;
using namespace cppasm::AccessFlags;

static void testByteIoAndMutf8() {
    ByteVector bv;
    bv.putU4(0xCAFEBABEu);
    bv.putI2(-1234);
    bv.putI8(9876543210123LL);
    ByteReader br(bv.span());
    CHECK(br.readU4().value() == 0xCAFEBABEu);
    CHECK(br.readI2().value() == -1234);
    CHECK(br.readI8().value() == 9876543210123LL);

    std::string orig = std::string("Привет ") + std::string("\0", 1) + " 🚀🔥!";
    auto mutf8 = Mutf8Codec::encode(orig);
    // Embedded NUL must be encoded as 0xC0 0x80 (no raw 0x00 in MUTF-8)
    for (std::byte b : mutf8) {
        CHECK(static_cast<std::uint8_t>(b) != 0);
    }
    auto decoded = Mutf8Codec::decode(mutf8);
    CHECK(decoded && decoded.value() == orig);
    std::cout << "[PASS] ByteIO & MUTF-8 (NUL + Cyrillic + Emoji surrogate pairs)\n";
}

static void testSingletonAndSymbolTable() {
    const auto& reg1 = OpcodeRegistry::instance();
    const auto& reg2 = OpcodeRegistry::instance();
    CHECK(&reg1 == &reg2);
    CHECK(reg1.get(op::INVOKEDYNAMIC).mnemonic == "invokedynamic");
    CHECK(reg1.get(op::GOTO_W).isTerminator);

    SymbolTable sym;
    auto l1 = sym.addLong(123456789012345LL);
    auto d1 = sym.addDouble(2.718281828);
    auto u1 = sym.addUtf8("test");
    CHECK(l1 == 1);
    CHECK(d1 == 3); // 2-slot rule!
    CHECK(u1 == 5); // 2-slot rule!
    CHECK(sym.addLong(123456789012345LL) == l1); // dedup
    std::cout << "[PASS] OpcodeRegistry (Meyers Singleton) & SymbolTable (2-slot Long/Double)\n";
}

static void testGenerateAndRoundTripClass() {
    ClassWriter cw(WriterFlags::ComputeFrames);

    ClassBuilder::create(cw, ClassVersion::Java21, ACC_PUBLIC | ACC_SUPER, "GeneratedDemo")
        .sourceFile("GeneratedDemo.java")
        .members()
        .defaultConstructor()
        .method(ACC_PUBLIC | ACC_STATIC, "compute", "(IJ)J", [](CodeBuilder& c) {
            auto lblElse = c.newLabel();
            auto lblEnd = c.newLabel();
            c.iload(0)
             .iconst(10)
             .if_icmplt(lblElse)
             .lload(1)
             .ldc(LdcValue{std::int64_t{100000000000LL}})
             .ladd()
             .goto_(lblEnd)
             .label(lblElse)
             .lload(1)
             .ldc(LdcValue{std::int64_t{42LL}})
             .ladd()
             .label(lblEnd)
             .lreturn();
        })
        .method(ACC_PUBLIC | ACC_STATIC, "main", "([Ljava/lang/String;)V", [](CodeBuilder& c) {
            c.printStdout("GeneratedDemo OK! Привет из C++20!")
             .getstatic("java/lang/System", "out", "Ljava/io/PrintStream;")
             .iconst(15)
             .ldc(LdcValue{std::int64_t{500LL}})
             .invokestatic("GeneratedDemo", "compute", "(IJ)J")
             .invokevirtual("java/io/PrintStream", "println", "(J)V")
             .vreturn();
        })
        .build();

    auto bytes = cw.toByteArray();
    CHECK(bytes.has_value());

    // Round-trip through ClassReader + CheckClassVisitor -> ClassNode -> ClassWriter
    auto cr = ClassReader::parse(bytes.value());
    CHECK(cr.has_value());
    ClassNode node;
    CheckClassVisitor checker(&node);
    CHECK(cr.value().accept(checker).has_value());
    CHECK(checker.valid());
    CHECK(node.name == "GeneratedDemo");
    CHECK(node.methods.size() == 3);

    auto outPath = std::filesystem::path("generated_from_cpp") / "GeneratedDemo.class";
    CHECK(writeFileBytes(outPath, bytes.value()).has_value());
    std::cout << "[PASS] Generated & verified " << outPath.string() << "\n";
}

static void testAnnotationsAndMethodCodeBuilder() {
    ClassNode cn;
    cn.version = ClassVersion::Java21;
    cn.access = ACC_PUBLIC | ACC_SUPER;
    cn.name = "AnnoDemo";
    cn.annotations.push_back(
        AnnotationNode::create("Lmy/ComplexAnno;", true)
            .put("name", AnnotationValue::ofString("hello"))
            .put("count", AnnotationValue::ofInt(42))
            .put("flag", AnnotationValue::ofBool(true))
            .put("ratio", AnnotationValue::ofDouble(3.5))
            .put("kind", AnnotationValue::ofEnum("Lmy/Kind;", "FAST"))
            .put("target", AnnotationValue::ofClass("Ljava/lang/String;"))
            .put("nested", AnnotationValue::ofAnnotation(
                AnnotationNode::create("Lmy/Inner;", true).put("id", AnnotationValue::ofLong(9999999999LL))))
            .put("arr", AnnotationValue::ofArray({AnnotationValue::ofInt(1), AnnotationValue::ofInt(2)}))
    );

    auto& m = cn.addMethod(ACC_PUBLIC | ACC_STATIC, "calc", "(I)I", [](CodeBuilder& c) {
        c.iload(0).iconst(1).iadd().ireturn();
    });
    m.annotations.push_back(AnnotationNode::create("Ljava/lang/Deprecated;", true));
    m.insertBefore(0, [](CodeBuilder& c) {
        c.nop();
    });

    ClassWriter cw(WriterFlags::ComputeFrames);
    cn.accept(cw);
    auto bytes = cw.toByteArray();
    CHECK(bytes.has_value());

    auto cr = ClassReader::parse(bytes.value());
    CHECK(cr.has_value());
    ClassNode parsed;
    CHECK(cr.value().accept(parsed).has_value());

    auto* cAnn = parsed.findAnnotation("Lmy/ComplexAnno;");
    CHECK(cAnn != nullptr);
    CHECK(std::get<std::string>(std::get<PrimitiveAnnoValue>(cAnn->findValue("name")->data).value) == "hello");
    CHECK(std::get<std::int32_t>(std::get<PrimitiveAnnoValue>(cAnn->findValue("count")->data).value) == 42);
    CHECK(std::get<EnumConstValue>(cAnn->findValue("kind")->data).constName == "FAST");
    CHECK(std::get<ClassLiteralValue>(cAnn->findValue("target")->data).descriptor == "Ljava/lang/String;");
    CHECK(std::get<std::vector<AnnotationValue>>(cAnn->findValue("arr")->data).size() == 2);

    auto* pm = parsed.findMethod("calc");
    CHECK(pm != nullptr);
    CHECK(pm->findAnnotation("Ljava/lang/Deprecated;") != nullptr);
    std::cout << "[PASS] Annotations (all element_value types) & MethodNode CodeBuilder integration\n";
}

int main() {
    testByteIoAndMutf8();
    testSingletonAndSymbolTable();
    testGenerateAndRoundTripClass();
    testAnnotationsAndMethodCodeBuilder();
    std::cout << "ALL CPPASM UNIT TESTS PASSED!\n";
    return 0;
}
