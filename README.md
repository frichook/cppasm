# cppasm — Нативная C++20 Java ASM библиотека

Полноценный порт архитектуры **OW2 ASM** на современный C++20 для **Visual Studio 2026** (MSVC v180 / CMake), совместимый с **HotSpot JVM (Java 6–21+)**.

## Быстрый старт (генерация `.class` в 10 строк)

```cpp
#include <cppasm/cppasm.hpp>
using namespace cppasm;
using namespace cppasm::AccessFlags;

ClassWriter cw(WriterFlags::ComputeFrames);
ClassBuilder::create(cw, ClassVersion::Java21, ACC_PUBLIC | ACC_SUPER, "Hello")
    .members()
    .defaultConstructor()
    .method(ACC_PUBLIC | ACC_STATIC, "main", "([Ljava/lang/String;)V", [](CodeBuilder& c) {
        c.printStdout("Hello from native C++20 ASM!").vreturn();
    })
    .build();

auto bytes = cw.toByteArray().value();
writeFileBytes("Hello.class", bytes);
```

## Простой патч целого `.jar` архива + генерация через `CodeBuilder` + аннотации

```cpp
JarFile::transformClasses("app.jar", "app_patched.jar", [](ClassNode& cls) {
    // Добавить аннотацию на класс
    cls.annotations.push_back(
        AnnotationNode::create("Lmy/Patched;", true)
            .put("author", AnnotationValue::ofString("cppasm"))
    );

    // Полностью переписать метод через CodeBuilder
    if (auto* m = cls.findMethod("compute")) {
        m->rewrite([](CodeBuilder& c) {
            c.iload(0).iconst(42).iadd().ireturn();
        });
    }

    // Или дописать инструкции в начало метода
    if (auto* mainM = cls.findMethod("main")) {
        mainM->insertAtStart([](CodeBuilder& c) {
            c.printStdout("Started via cppasm!");
        });
    }
});
```

## Сборка в Visual Studio 2026

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```
Откройте `build/cppasm.sln` (или `build/cppasm.slnx`) в Visual Studio 2026.
