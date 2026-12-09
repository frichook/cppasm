#include "cppasm/core/opcodes.hpp"

namespace cppasm {

const OpcodeRegistry& OpcodeRegistry::instance() noexcept {
    static const OpcodeRegistry inst;
    return inst;
}

OpcodeRegistry::OpcodeRegistry() noexcept {
    auto s = [&](std::uint8_t op, std::string_view name, std::int8_t delta,
                 bool term = false, bool jump = false) {
        table_[op] = OpcodeMeta{name, delta, term, jump, true};
    };

    s(0x00, "nop", 0);
    s(0x01, "aconst_null", 1);
    s(0x02, "iconst_m1", 1);
    s(0x03, "iconst_0", 1);
    s(0x04, "iconst_1", 1);
    s(0x05, "iconst_2", 1);
    s(0x06, "iconst_3", 1);
    s(0x07, "iconst_4", 1);
    s(0x08, "iconst_5", 1);
    s(0x09, "lconst_0", 2);
    s(0x0A, "lconst_1", 2);
    s(0x0B, "fconst_0", 1);
    s(0x0C, "fconst_1", 1);
    s(0x0D, "fconst_2", 1);
    s(0x0E, "dconst_0", 2);
    s(0x0F, "dconst_1", 2);
    s(0x10, "bipush", 1);
    s(0x11, "sipush", 1);
    s(0x12, "ldc", 1);
    s(0x13, "ldc_w", 1);
    s(0x14, "ldc2_w", 2);
    s(0x15, "iload", 1);
    s(0x16, "lload", 2);
    s(0x17, "fload", 1);
    s(0x18, "dload", 2);
    s(0x19, "aload", 1);
    s(0x1A, "iload_0", 1); s(0x1B, "iload_1", 1); s(0x1C, "iload_2", 1); s(0x1D, "iload_3", 1);
    s(0x1E, "lload_0", 2); s(0x1F, "lload_1", 2); s(0x20, "lload_2", 2); s(0x21, "lload_3", 2);
    s(0x22, "fload_0", 1); s(0x23, "fload_1", 1); s(0x24, "fload_2", 1); s(0x25, "fload_3", 1);
    s(0x26, "dload_0", 2); s(0x27, "dload_1", 2); s(0x28, "dload_2", 2); s(0x29, "dload_3", 2);
    s(0x2A, "aload_0", 1); s(0x2B, "aload_1", 1); s(0x2C, "aload_2", 1); s(0x2D, "aload_3", 1);
    s(0x2E, "iaload", -1); s(0x2F, "laload", 0); s(0x30, "faload", -1); s(0x31, "daload", 0);
    s(0x32, "aaload", -1); s(0x33, "baload", -1); s(0x34, "caload", -1); s(0x35, "saload", -1);
    s(0x36, "istore", -1); s(0x37, "lstore", -2); s(0x38, "fstore", -1); s(0x39, "dstore", -2); s(0x3A, "astore", -1);
    s(0x3B, "istore_0", -1); s(0x3C, "istore_1", -1); s(0x3D, "istore_2", -1); s(0x3E, "istore_3", -1);
    s(0x3F, "lstore_0", -2); s(0x40, "lstore_1", -2); s(0x41, "lstore_2", -2); s(0x42, "lstore_3", -2);
    s(0x43, "fstore_0", -1); s(0x44, "fstore_1", -1); s(0x45, "fstore_2", -1); s(0x46, "fstore_3", -1);
    s(0x47, "dstore_0", -2); s(0x48, "dstore_1", -2); s(0x49, "dstore_2", -2); s(0x4A, "dstore_3", -2);
    s(0x4B, "astore_0", -1); s(0x4C, "astore_1", -1); s(0x4D, "astore_2", -1); s(0x4E, "astore_3", -1);
    s(0x4F, "iastore", -3); s(0x50, "lastore", -4); s(0x51, "fastore", -3); s(0x52, "dastore", -4);
    s(0x53, "aastore", -3); s(0x54, "bastore", -3); s(0x55, "castore", -3); s(0x56, "sastore", -3);
    s(0x57, "pop", -1); s(0x58, "pop2", -2);
    s(0x59, "dup", 1); s(0x5A, "dup_x1", 1); s(0x5B, "dup_x2", 1);
    s(0x5C, "dup2", 2); s(0x5D, "dup2_x1", 2); s(0x5E, "dup2_x2", 2);
    s(0x5F, "swap", 0);
    s(0x60, "iadd", -1); s(0x61, "ladd", -2); s(0x62, "fadd", -1); s(0x63, "dadd", -2);
    s(0x64, "isub", -1); s(0x65, "lsub", -2); s(0x66, "fsub", -1); s(0x67, "dsub", -2);
    s(0x68, "imul", -1); s(0x69, "lmul", -2); s(0x6A, "fmul", -1); s(0x6B, "dmul", -2);
    s(0x6C, "idiv", -1); s(0x6D, "ldiv", -2); s(0x6E, "fdiv", -1); s(0x6F, "ddiv", -2);
    s(0x70, "irem", -1); s(0x71, "lrem", -2); s(0x72, "frem", -1); s(0x73, "drem", -2);
    s(0x74, "ineg", 0); s(0x75, "lneg", 0); s(0x76, "fneg", 0); s(0x77, "dneg", 0);
    s(0x78, "ishl", -1); s(0x79, "lshl", -1); s(0x7A, "ishr", -1); s(0x7B, "lshr", -1);
    s(0x7C, "iushr", -1); s(0x7D, "lushr", -1);
    s(0x7E, "iand", -1); s(0x7F, "land", -2); s(0x80, "ior", -1); s(0x81, "lor", -2);
    s(0x82, "ixor", -1); s(0x83, "lxor", -2);
    s(0x84, "iinc", 0);
    s(0x85, "i2l", 1); s(0x86, "i2f", 0); s(0x87, "i2d", 1);
    s(0x88, "l2i", -1); s(0x89, "l2f", -1); s(0x8A, "l2d", 0);
    s(0x8B, "f2i", 0); s(0x8C, "f2l", 1); s(0x8D, "f2d", 1);
    s(0x8E, "d2i", -1); s(0x8F, "d2l", 0); s(0x90, "d2f", -1);
    s(0x91, "i2b", 0); s(0x92, "i2c", 0); s(0x93, "i2s", 0);
    s(0x94, "lcmp", -3); s(0x95, "fcmpl", -1); s(0x96, "fcmpg", -1); s(0x97, "dcmpl", -3); s(0x98, "dcmpg", -3);
    s(0x99, "ifeq", -1, false, true); s(0x9A, "ifne", -1, false, true);
    s(0x9B, "iflt", -1, false, true); s(0x9C, "ifge", -1, false, true);
    s(0x9D, "ifgt", -1, false, true); s(0x9E, "ifle", -1, false, true);
    s(0x9F, "if_icmpeq", -2, false, true); s(0xA0, "if_icmpne", -2, false, true);
    s(0xA1, "if_icmplt", -2, false, true); s(0xA2, "if_icmpge", -2, false, true);
    s(0xA3, "if_icmpgt", -2, false, true); s(0xA4, "if_icmple", -2, false, true);
    s(0xA5, "if_acmpeq", -2, false, true); s(0xA6, "if_acmpne", -2, false, true);
    s(0xA7, "goto", 0, true, true);
    s(0xA8, "jsr", 1, false, true);
    s(0xA9, "ret", 0, true);
    s(0xAA, "tableswitch", -1, true);
    s(0xAB, "lookupswitch", -1, true);
    s(0xAC, "ireturn", -1, true); s(0xAD, "lreturn", -2, true);
    s(0xAE, "freturn", -1, true); s(0xAF, "dreturn", -2, true);
    s(0xB0, "areturn", -1, true); s(0xB1, "return", 0, true);
    s(0xB2, "getstatic", 0); s(0xB3, "putstatic", 0);
    s(0xB4, "getfield", 0); s(0xB5, "putfield", 0);
    s(0xB6, "invokevirtual", 0); s(0xB7, "invokespecial", 0);
    s(0xB8, "invokestatic", 0); s(0xB9, "invokeinterface", 0);
    s(0xBA, "invokedynamic", 0);
    s(0xBB, "new", 1); s(0xBC, "newarray", 0); s(0xBD, "anewarray", 0);
    s(0xBE, "arraylength", 0);
    s(0xBF, "athrow", -1, true);
    s(0xC0, "checkcast", 0); s(0xC1, "instanceof", 0);
    s(0xC2, "monitorenter", -1); s(0xC3, "monitorexit", -1);
    s(0xC4, "wide", 0);
    s(0xC5, "multianewarray", 0);
    s(0xC6, "ifnull", -1, false, true); s(0xC7, "ifnonnull", -1, false, true);
    s(0xC8, "goto_w", 0, true, true); s(0xC9, "jsr_w", 1, false, true);
}

} // namespace cppasm
