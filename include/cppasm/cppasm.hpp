#pragma once

// Umbrella header for cppasm — native C++20 Java ASM library.
#include "cppasm/core/types.hpp"
#include "cppasm/core/byte_io.hpp"
#include "cppasm/core/mutf8.hpp"
#include "cppasm/core/opcodes.hpp"
#include "cppasm/core/descriptors.hpp"
#include "cppasm/core/symbol_table.hpp"
#include "cppasm/core/visitors.hpp"
#include "cppasm/core/class_reader.hpp"
#include "cppasm/core/class_writer.hpp"

#include "cppasm/tree/insn.hpp"
#include "cppasm/tree/class_node.hpp"

#include "cppasm/analysis/frame_analyzer.hpp"

#include "cppasm/util/check_visitor.hpp"
#include "cppasm/util/trace_visitor.hpp"
#include "cppasm/util/jar_archive.hpp"

#include "cppasm/builder/code_builder.hpp"
#include "cppasm/builder/class_builder.hpp"
