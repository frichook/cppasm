#include <cppasm/cppasm.hpp>
#include <cassert>
#include <iostream>

using namespace cppasm;
using namespace cppasm::AccessFlags;

namespace {

std::vector<std::byte> buildGeneratedHelperClass() {
    ClassWriter cw(WriterFlags::ComputeFrames);
    ClassBuilder::create(cw, ClassVersion::Java21, ACC_PUBLIC | ACC_SUPER, "cppasm/GeneratedHelper")
        .sourceFile("GeneratedHelper.java")
        .members()
        .field(ACC_PUBLIC | ACC_STATIC, "hookCalls", "I")
        .defaultConstructor()
        .method(ACC_PUBLIC | ACC_STATIC, "onHook", "(Ljava/lang/String;)V", [](CodeBuilder& c) {
            c.getstatic("cppasm/GeneratedHelper", "hookCalls", "I")
             .iconst(1)
             .iadd()
             .putstatic("cppasm/GeneratedHelper", "hookCalls", "I")
             .getstatic("java/lang/System", "out", "Ljava/io/PrintStream;")
             .aload(0)
             .invokevirtual("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
             .vreturn();
        })
        .build();

    auto res = cw.toByteArray();
    if (!res) {
        std::cerr << "Failed building GeneratedHelper: " << res.error().message << "\n";
        std::exit(1);
    }
    return std::move(res.value());
}

void testRealJdkJarRoundTrip(const std::filesystem::path& jdkJarPath) {
    if (!std::filesystem::exists(jdkJarPath)) {
        std::cout << "[SKIP] JDK jar not found: " << jdkJarPath.string() << "\n";
        return;
    }
    auto jarRes = JarFile::open(jdkJarPath);
    if (!jarRes) {
        std::cerr << "[FAIL] Failed opening JDK jar: " << jarRes.error().message << "\n";
        std::exit(1);
    }
    size_t classCount = 0;
    size_t idyCount = 0;
    for (const auto& entry : jarRes.value().entries()) {
        if (!entry.name.ends_with(".class")) continue;
        auto cr = ClassReader::parse(entry.data);
        if (!cr) {
            std::cerr << "[FAIL] Parse failed on " << entry.name << ": " << cr.error().message << "\n";
            std::exit(1);
        }
        ClassNode cn;
        CheckClassVisitor checker(&cn);
        if (auto ar = cr.value().accept(checker); !ar) {
            std::cerr << "[FAIL] Accept failed on " << entry.name << ": " << ar.error().message << "\n";
            std::exit(1);
        }
        if (!checker.valid()) {
            std::cerr << "[FAIL] CheckClassVisitor failed on " << entry.name << "\n";
            std::exit(1);
        }
        for (const auto& m : cn.methods) {
            for (const auto& insn : m.instructions) {
                if (std::holds_alternative<InvokeDynamicInsn>(insn)) ++idyCount;
            }
        }
        ClassWriter cw(WriterFlags::ComputeMaxs);
        cn.accept(cw);
        auto out = cw.toByteArray();
        if (!out) {
            std::cerr << "[FAIL] ClassWriter failed on " << entry.name << ": " << out.error().message << "\n";
            std::exit(1);
        }
        auto cr2 = ClassReader::parse(out.value());
        if (!cr2) {
            std::cerr << "[FAIL] Re-parse failed on " << entry.name << ": " << cr2.error().message << "\n";
            std::exit(1);
        }
        ++classCount;
    }
    std::cout << "[PASS] Real JDK JAR (" << jdkJarPath.filename().string()
              << "): round-tripped " << classCount << " classes cleanly! (invokedynamic=" << idyCount << ")\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: cppasm_hell_test <input.jar> <output_patched.jar> [jdk_corpus.jar]\n";
        return 1;
    }

    std::filesystem::path inJar = argv[1];
    std::filesystem::path outJar = argv[2];

    auto jarRes = JarFile::open(inJar);
    if (!jarRes) {
        std::cerr << "Error opening " << inJar.string() << ": " << jarRes.error().message << "\n";
        return 1;
    }
    JarFile jar = std::move(jarRes.value());

    size_t totalClasses = 0;
    size_t idyTotal = 0;
    size_t switchTotal = 0;

    for (auto& entry : jar.entries()) {
        if (!entry.name.ends_with(".class")) continue;
        ++totalClasses;

        auto cr = ClassReader::parse(entry.data);
        if (!cr) {
            std::cerr << "Parse error in " << entry.name << ": " << cr.error().message << "\n";
            return 1;
        }
        ClassNode cn;
        if (auto ar = cr.value().accept(cn); !ar) {
            std::cerr << "Accept error in " << entry.name << ": " << ar.error().message << "\n";
            return 1;
        }

        for (const auto& m : cn.methods) {
            for (const auto& insn : m.instructions) {
                if (std::holds_alternative<InvokeDynamicInsn>(insn)) ++idyTotal;
                if (std::holds_alternative<TableSwitchInsn>(insn) ||
                    std::holds_alternative<LookupSwitchInsn>(insn)) ++switchTotal;
            }
        }

        if (cn.name == "HellTest") {
            std::cout << "[INFO] Found HellTest: version=" << ClassVersion::majorVersion(cn.version)
                      << ", methods=" << cn.methods.size()
                      << ", innerClasses=" << cn.innerClasses.size() << "\n";

            // 1. Patch string constant
            if (auto* gm = cn.findMethod("getMarker")) {
                size_t replaced = gm->replaceStringLdc("ORIGINAL_MARKER", "PATCHED_BY_CPPASM_NATIVE");
                std::cout << "[PATCH] Replaced marker count=" << replaced << "\n";
            }

            // 2. Inspect & edit @HellTest$HellTag annotation on testInvokeDynamic
            if (auto* idyM = cn.findMethod("testInvokeDynamic")) {
                auto* ann = idyM->findAnnotation("LHellTest$HellTag;");
                assert(ann != nullptr);
                auto* val = ann->findValue("value");
                assert(val != nullptr);
                auto& prim = std::get<PrimitiveAnnoValue>(val->data);
                assert(std::get<std::string>(prim.value) == "invokedynamic-hell");
                prim.value = std::string("invokedynamic-hell+PATCHED_ANNO");
                std::cout << "[PATCH] Updated @HellTag on testInvokeDynamic\n";
            }

            // 3. Add a runtime-visible @HellTag annotation onto HellTest class itself
            cn.annotations.push_back(
                AnnotationNode::create("LHellTest$HellTag;", true)
                    .put("value", AnnotationValue::ofString("added-by-cppasm-on-class"))
            );

            // 4. Completely rewrite computeToRewrite(int n) from scratch using CodeBuilder (sum 0..n-1)
            if (auto* rw = cn.findMethod("computeToRewrite")) {
                rw->rewrite([](CodeBuilder& c) {
                    auto loop = c.newLabel();
                    auto done = c.newLabel();
                    c.iconst(0).istore(1)   // sum = 0
                     .iconst(0).istore(2)   // i = 0
                     .label(loop)
                     .iload(2).iload(0).if_icmpge(done)
                     .iload(1).iload(2).iadd().istore(1)
                     .iinc(2, 1)
                     .goto_(loop)
                     .label(done)
                     .iload(1).ireturn();
                });
                std::cout << "[REWRITE] Generated loop in computeToRewrite(I)I via CodeBuilder\n";
            }

            // 5. Inject hook at the start of methods using CodeBuilder directly on MethodNode
            for (auto& m : cn.methods) {
                if (m.name == "testInvokeDynamic" || m.name == "testSwitches" ||
                    m.name == "testTryCatchAndWide" || m.name == "main") {
                    m.insertAtStart([&](CodeBuilder& c) {
                        c.ldc(std::string("[CPPASM HOOK] -> HellTest.") + m.name)
                         .invokestatic("cppasm/GeneratedHelper", "onHook", "(Ljava/lang/String;)V");
                    });
                }
            }

            // 6. Add a brand-new method to HellTest using ClassNode::addMethod + CodeBuilder
            cn.addMethod(ACC_PUBLIC | ACC_STATIC, "addedByCppAsm", "()V", [](CodeBuilder& c) {
                c.printStdout("[CPPASM ADDED METHOD] HellTest.addedByCppAsm() executed!")
                 .vreturn();
            });

            // Call addedByCppAsm() at the start of main()
            if (auto* mainM = cn.findMethod("main")) {
                mainM->insertAtStart([](CodeBuilder& c) {
                    c.invokestatic("HellTest", "addedByCppAsm", "()V");
                });
            }
        }

        // Re-emit with full COMPUTE_FRAMES (StackMapTable recomputation!)
        ClassWriter cw(WriterFlags::ComputeFrames);
        cn.accept(cw);
        auto outBytes = cw.toByteArray();
        if (!outBytes) {
            std::cerr << "ClassWriter error on " << entry.name << ": " << outBytes.error().message << "\n";
            return 1;
        }
        entry.data = std::move(outBytes.value());
    }

    // Inject newly synthesized class cppasm/GeneratedHelper
    jar.putEntry("cppasm/GeneratedHelper.class", buildGeneratedHelperClass());

    if (auto sr = jar.save(outJar); !sr) {
        std::cerr << "Error saving " << outJar.string() << ": " << sr.error().message << "\n";
        return 1;
    }

    std::cout << "[PASS] Patched JAR saved to " << outJar.string()
              << " (classes=" << totalClasses
              << ", invokedynamic=" << idyTotal
              << ", switches=" << switchTotal << ")\n";

    if (argc >= 4) {
        testRealJdkJarRoundTrip(argv[3]);
    }
    return 0;
}
