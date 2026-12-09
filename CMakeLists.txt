cmake_minimum_required(VERSION 3.20)
project(cppasm VERSION 1.0.0 LANGUAGES CXX)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(cppasm STATIC
    src/core/mutf8.cpp
    src/core/opcodes.cpp
    src/core/descriptors.cpp
    src/core/symbol_table.cpp
    src/core/class_reader.cpp
    src/core/class_writer.cpp
    src/tree/class_node.cpp
    src/analysis/frame_analyzer.cpp
    src/util/check_visitor.cpp
    src/util/trace_visitor.cpp
    src/util/jar_archive.cpp
    src/builder/class_builder.cpp
)

add_library(cppasm::cppasm ALIAS cppasm)

target_include_directories(cppasm
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(cppasm PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(cppasm PUBLIC /utf-8 /W4 /permissive-)
else()
    target_compile_options(cppasm PUBLIC -Wall -Wextra -Wpedantic)
endif()

set_target_properties(cppasm PROPERTIES FOLDER "Library")

add_executable(easy_quickstart examples/easy_quickstart.cpp)
target_link_libraries(easy_quickstart PRIVATE cppasm::cppasm)
set_target_properties(easy_quickstart PROPERTIES FOLDER "Examples")

enable_testing()

add_executable(cppasm_tests tests/test_main.cpp)
target_link_libraries(cppasm_tests PRIVATE cppasm::cppasm)
set_target_properties(cppasm_tests PROPERTIES FOLDER "Tests")
add_test(NAME cppasm_unit_tests COMMAND cppasm_tests)

add_executable(cppasm_hell_test tests/hell_jar_test.cpp)
target_link_libraries(cppasm_hell_test PRIVATE cppasm::cppasm)
set_target_properties(cppasm_hell_test PROPERTIES FOLDER "Tests")
