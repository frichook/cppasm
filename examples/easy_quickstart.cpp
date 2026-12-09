#include <cppasm/cppasm.hpp>
#include <iostream>

int main() {
    using namespace cppasm;
    using namespace cppasm::AccessFlags;

    // 1. Создаём класс Java 21 с автоматическим расчётом StackMapTable и max_stack/max_locals
    ClassWriter cw(WriterFlags::ComputeFrames);

    ClassBuilder::create(cw, ClassVersion::Java21, ACC_PUBLIC | ACC_SUPER, "QuickStart")
        .sourceFile("QuickStart.java")
        .members()
        .defaultConstructor()
        .method(ACC_PUBLIC | ACC_STATIC, "main", "([Ljava/lang/String;)V", [](CodeBuilder& c) {
            c.printStdout("Привет от cppasm (нативный C++20 ASM)!")
             .vreturn();
        })
        .build();

    auto bytes = cw.toByteArray();
    if (!bytes) {
        std::cerr << "Ошибка генерации: " << bytes.error().message << "\n";
        return 1;
    }

    auto outPath = std::filesystem::path("quickstart_out") / "QuickStart.class";
    if (auto w = writeFileBytes(outPath, bytes.value()); !w) {
        std::cerr << "Ошибка записи: " << w.error().message << "\n";
        return 1;
    }

    std::cout << "Сгенерирован " << outPath.string() << " (" << bytes.value().size() << " байт)\n";
    return 0;
}
