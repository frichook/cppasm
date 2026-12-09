#include "cppasm/analysis/frame_analyzer.hpp"
#include "cppasm/core/descriptors.hpp"
#include "cppasm/core/opcodes.hpp"
#include <algorithm>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace cppasm {

namespace {

struct ExecFrame {
    std::vector<VerificationType> locals;
    std::vector<VerificationType> stack;
};

VerificationType topType() { return VerificationType{VerificationTag::Top, {}, INVALID_LABEL}; }
VerificationType intType() { return VerificationType{VerificationTag::Integer, {}, INVALID_LABEL}; }
VerificationType floatType() { return VerificationType{VerificationTag::Float, {}, INVALID_LABEL}; }
VerificationType longType() { return VerificationType{VerificationTag::Long, {}, INVALID_LABEL}; }
VerificationType doubleType() { return VerificationType{VerificationTag::Double, {}, INVALID_LABEL}; }
VerificationType nullType() { return VerificationType{VerificationTag::Null, {}, INVALID_LABEL}; }
VerificationType objType(std::string name) { return VerificationType{VerificationTag::Object, std::move(name), INVALID_LABEL}; }

void push1(ExecFrame& f, VerificationType t) {
    f.stack.push_back(std::move(t));
}
void push2(ExecFrame& f, VerificationType t) {
    f.stack.push_back(std::move(t));
    f.stack.push_back(topType());
}
void pushByDesc(ExecFrame& f, std::string_view desc) {
    if (desc.empty() || desc[0] == 'V') return;
    auto vt = verificationTypeFromDescriptor(desc);
    if (vt.tag == VerificationTag::Long || vt.tag == VerificationTag::Double) {
        push2(f, std::move(vt));
    } else {
        push1(f, std::move(vt));
    }
}

void popN(ExecFrame& f, size_t n) {
    if (n >= f.stack.size()) f.stack.clear();
    else f.stack.resize(f.stack.size() - n);
}

VerificationType pop1(ExecFrame& f) {
    if (f.stack.empty()) return topType();
    auto v = std::move(f.stack.back());
    f.stack.pop_back();
    return v;
}

void setLocal(ExecFrame& f, std::uint16_t idx, VerificationType t, bool twoSlot) {
    size_t needed = twoSlot ? (static_cast<size_t>(idx) + 2) : (static_cast<size_t>(idx) + 1);
    if (f.locals.size() < needed) f.locals.resize(needed, topType());
    // Clear previous 2-slot left-half if overwriting second half
    if (idx > 0 && (f.locals[idx - 1].tag == VerificationTag::Long ||
                    f.locals[idx - 1].tag == VerificationTag::Double)) {
        f.locals[idx - 1] = topType();
    }
    f.locals[idx] = std::move(t);
    if (twoSlot) f.locals[idx + 1] = topType();
}

VerificationType getLocal(const ExecFrame& f, std::uint16_t idx) {
    if (idx < f.locals.size()) return f.locals[idx];
    return topType();
}

VerificationType mergeType(const VerificationType& a, const VerificationType& b,
                           const ITypeHierarchyProvider& hierarchy) {
    if (a == b) return a;
    if (a.tag == VerificationTag::Top || b.tag == VerificationTag::Top) return topType();
    if (a.tag == VerificationTag::Null && b.tag == VerificationTag::Object) return b;
    if (b.tag == VerificationTag::Null && a.tag == VerificationTag::Object) return a;
    if (a.tag == VerificationTag::Object && b.tag == VerificationTag::Object) {
        return objType(hierarchy.getCommonSuperClass(a.className, b.className));
    }
    return topType();
}

bool mergeInto(ExecFrame& dst, const ExecFrame& src, const ITypeHierarchyProvider& hierarchy) {
    bool changed = false;
    if (dst.locals.size() > src.locals.size()) {
        // Shrink or set extra to Top? In JVMS, locals at merge have min size or Top
        for (size_t i = src.locals.size(); i < dst.locals.size(); ++i) {
            if (dst.locals[i].tag != VerificationTag::Top) {
                dst.locals[i] = topType();
                changed = true;
            }
        }
    }
    size_t minLoc = std::min(dst.locals.size(), src.locals.size());
    for (size_t i = 0; i < minLoc; ++i) {
        auto m = mergeType(dst.locals[i], src.locals[i], hierarchy);
        if (!(m == dst.locals[i])) {
            dst.locals[i] = std::move(m);
            changed = true;
        }
    }
    size_t minStk = std::min(dst.stack.size(), src.stack.size());
    for (size_t i = 0; i < minStk; ++i) {
        auto m = mergeType(dst.stack[i], src.stack[i], hierarchy);
        if (!(m == dst.stack[i])) {
            dst.stack[i] = std::move(m);
            changed = true;
        }
    }
    return changed;
}

std::vector<VerificationType> toCompressedLocals(const std::vector<VerificationType>& locals) {
    std::vector<VerificationType> out;
    out.reserve(locals.size());
    for (size_t i = 0; i < locals.size(); ++i) {
        out.push_back(locals[i]);
        if (locals[i].tag == VerificationTag::Long || locals[i].tag == VerificationTag::Double) {
            ++i; // skip paired Top
        }
    }
    // Trim trailing Top slots
    while (!out.empty() && out.back().tag == VerificationTag::Top) {
        out.pop_back();
    }
    return out;
}

std::vector<VerificationType> toCompressedStack(const std::vector<VerificationType>& stack) {
    std::vector<VerificationType> out;
    out.reserve(stack.size());
    for (size_t i = 0; i < stack.size(); ++i) {
        out.push_back(stack[i]);
        if (stack[i].tag == VerificationTag::Long || stack[i].tag == VerificationTag::Double) {
            ++i; // skip paired Top
        }
    }
    return out;
}

std::string_view arrayElementDesc(std::string_view arrType) {
    if (!arrType.empty() && arrType[0] == '[') return arrType.substr(1);
    return "Ljava/lang/Object;";
}

std::string newArrayTypeName(std::int16_t atype) {
    switch (atype) {
        case 4: return "[Z";
        case 5: return "[C";
        case 6: return "[F";
        case 7: return "[D";
        case 8: return "[B";
        case 9: return "[S";
        case 10: return "[I";
        case 11: return "[J";
        default: return "[I";
    }
}

FrameAnalysisResult runAnalysis(std::string_view ownerInternalName,
                                MethodNode& method,
                                const ITypeHierarchyProvider& hierarchy,
                                bool emitFrames) {
    // 1. Strip existing FrameInsn if emitting frames
    if (emitFrames) {
        std::erase_if(method.instructions, [](const Insn& insn) {
            return std::holds_alternative<FrameInsn>(insn);
        });
        // Ensure every TypeInsn{NEW} is immediately preceded by a LabelInsn
        for (size_t i = 0; i < method.instructions.size(); ++i) {
            if (auto* ti = std::get_if<TypeInsn>(&method.instructions[i])) {
                if (ti->opcode == op::NEW) {
                    bool hasLabelBefore = (i > 0 && std::holds_alternative<LabelInsn>(method.instructions[i - 1]));
                    if (!hasLabelBefore) {
                        method.instructions.insert(method.instructions.begin() + static_cast<ptrdiff_t>(i),
                                                   LabelInsn{method.newLabel()});
                        ++i;
                    }
                }
            }
        }
    }

    const size_t n = method.instructions.size();
    std::unordered_map<LabelId, size_t> labelPos;
    for (size_t i = 0; i < n; ++i) {
        if (auto* li = std::get_if<LabelInsn>(&method.instructions[i])) {
            labelPos[li->label] = i;
        }
    }

    // Identify frame-required targets (jump targets + exception handlers)
    std::unordered_set<size_t> branchTargets;
    for (const auto& insn : method.instructions) {
        if (auto* ji = std::get_if<JumpInsn>(&insn)) {
            if (auto it = labelPos.find(ji->label); it != labelPos.end()) branchTargets.insert(it->second);
        } else if (auto* ts = std::get_if<TableSwitchInsn>(&insn)) {
            if (auto it = labelPos.find(ts->dflt); it != labelPos.end()) branchTargets.insert(it->second);
            for (auto l : ts->labels) {
                if (auto it = labelPos.find(l); it != labelPos.end()) branchTargets.insert(it->second);
            }
        } else if (auto* ls = std::get_if<LookupSwitchInsn>(&insn)) {
            if (auto it = labelPos.find(ls->dflt); it != labelPos.end()) branchTargets.insert(it->second);
            for (auto l : ls->labels) {
                if (auto it = labelPos.find(l); it != labelPos.end()) branchTargets.insert(it->second);
            }
        }
    }
    for (const auto& tc : method.tryCatchBlocks) {
        if (auto it = labelPos.find(tc.handler); it != labelPos.end()) branchTargets.insert(it->second);
    }

    ExecFrame initFrame;
    initFrame.locals = initialLocalTypes(ownerInternalName, method.access, method.name, method.descriptor);
    std::uint16_t maxLocals = static_cast<std::uint16_t>(initFrame.locals.size());
    std::uint16_t maxStack = 0;

    std::vector<bool> visited(n, false);
    std::vector<ExecFrame> inFrames(n);
    std::queue<size_t> worklist;

    if (n > 0) {
        visited[0] = true;
        inFrames[0] = initFrame;
        worklist.push(0);
    }

    auto enqueueTarget = [&](size_t targetIdx, const ExecFrame& f) {
        if (targetIdx >= n) return;
        if (!visited[targetIdx]) {
            visited[targetIdx] = true;
            inFrames[targetIdx] = f;
            worklist.push(targetIdx);
        } else if (mergeInto(inFrames[targetIdx], f, hierarchy)) {
            worklist.push(targetIdx);
        }
    };

    // Map try-catch ranges to instruction index spans
    struct TryRange { size_t start, end, handler; std::string type; };
    std::vector<TryRange> tryRanges;
    for (const auto& tc : method.tryCatchBlocks) {
        auto sIt = labelPos.find(tc.start);
        auto eIt = labelPos.find(tc.end);
        auto hIt = labelPos.find(tc.handler);
        if (sIt != labelPos.end() && eIt != labelPos.end() && hIt != labelPos.end()) {
            tryRanges.push_back({sIt->second, eIt->second, hIt->second, tc.type});
        }
    }

    while (!worklist.empty()) {
        size_t startIdx = worklist.front();
        worklist.pop();

        ExecFrame f = inFrames[startIdx];
        for (size_t i = startIdx; i < n; ++i) {
            if (i != startIdx && branchTargets.contains(i)) {
                enqueueTarget(i, f);
                break;
            }
            // Propagate locals to exception handlers covering instruction i
            for (const auto& tr : tryRanges) {
                if (i >= tr.start && i < tr.end) {
                    ExecFrame hf;
                    hf.locals = f.locals;
                    hf.stack.push_back(objType(tr.type.empty() ? "java/lang/Throwable" : tr.type));
                    maxStack = std::max<std::uint16_t>(maxStack, 1);
                    enqueueTarget(tr.handler, hf);
                }
            }

            const Insn& insn = method.instructions[i];
            bool terminated = false;

            if (auto* si = std::get_if<SimpleInsn>(&insn)) {
                std::uint8_t op = si->opcode;
                switch (op) {
                    case op::NOP: break;
                    case op::ACONST_NULL: push1(f, nullType()); break;
                    case op::ICONST_M1: case op::ICONST_0: case op::ICONST_1:
                    case op::ICONST_2: case op::ICONST_3: case op::ICONST_4: case op::ICONST_5:
                        push1(f, intType()); break;
                    case op::LCONST_0: case op::LCONST_1:
                        push2(f, longType()); break;
                    case op::FCONST_0: case op::FCONST_1: case op::FCONST_2:
                        push1(f, floatType()); break;
                    case op::DCONST_0: case op::DCONST_1:
                        push2(f, doubleType()); break;
                    case op::IALOAD: case op::BALOAD: case op::CALOAD: case op::SALOAD:
                        popN(f, 2); push1(f, intType()); break;
                    case op::LALOAD:
                        popN(f, 2); push2(f, longType()); break;
                    case op::FALOAD:
                        popN(f, 2); push1(f, floatType()); break;
                    case op::DALOAD:
                        popN(f, 2); push2(f, doubleType()); break;
                    case op::AALOAD: {
                        pop1(f); // index
                        auto arr = pop1(f);
                        if (arr.tag == VerificationTag::Object) {
                            pushByDesc(f, arrayElementDesc(arr.className));
                        } else {
                            push1(f, objType("java/lang/Object"));
                        }
                        break;
                    }
                    case op::IASTORE: case op::FASTORE: case op::AASTORE:
                    case op::BASTORE: case op::CASTORE: case op::SASTORE:
                        popN(f, 3); break;
                    case op::LASTORE: case op::DASTORE:
                        popN(f, 4); break;
                    case op::POP: popN(f, 1); break;
                    case op::POP2: popN(f, 2); break;
                    case op::DUP: {
                        auto v1 = pop1(f); push1(f, v1); push1(f, std::move(v1)); break;
                    }
                    case op::DUP_X1: {
                        auto v1 = pop1(f); auto v2 = pop1(f);
                        push1(f, v1); push1(f, std::move(v2)); push1(f, std::move(v1)); break;
                    }
                    case op::DUP_X2: {
                        auto v1 = pop1(f); auto v2 = pop1(f); auto v3 = pop1(f);
                        push1(f, v1); push1(f, std::move(v3)); push1(f, std::move(v2)); push1(f, std::move(v1)); break;
                    }
                    case op::DUP2: {
                        auto v1 = pop1(f); auto v2 = pop1(f);
                        push1(f, v2); push1(f, v1); push1(f, std::move(v2)); push1(f, std::move(v1)); break;
                    }
                    case op::DUP2_X1: {
                        auto v1 = pop1(f); auto v2 = pop1(f); auto v3 = pop1(f);
                        push1(f, v2); push1(f, v1); push1(f, std::move(v3)); push1(f, std::move(v2)); push1(f, std::move(v1)); break;
                    }
                    case op::DUP2_X2: {
                        auto v1 = pop1(f); auto v2 = pop1(f); auto v3 = pop1(f); auto v4 = pop1(f);
                        push1(f, v2); push1(f, v1); push1(f, std::move(v4)); push1(f, std::move(v3));
                        push1(f, std::move(v2)); push1(f, std::move(v1)); break;
                    }
                    case op::SWAP: {
                        auto v1 = pop1(f); auto v2 = pop1(f);
                        push1(f, std::move(v1)); push1(f, std::move(v2)); break;
                    }
                    case op::IADD: case op::ISUB: case op::IMUL: case op::IDIV: case op::IREM:
                    case op::ISHL: case op::ISHR: case op::IUSHR: case op::IAND: case op::IOR: case op::IXOR:
                        popN(f, 2); push1(f, intType()); break;
                    case op::LADD: case op::LSUB: case op::LMUL: case op::LDIV: case op::LREM:
                    case op::LAND: case op::LOR: case op::LXOR:
                        popN(f, 4); push2(f, longType()); break;
                    case op::LSHL: case op::LSHR: case op::LUSHR:
                        popN(f, 3); push2(f, longType()); break;
                    case op::FADD: case op::FSUB: case op::FMUL: case op::FDIV: case op::FREM:
                        popN(f, 2); push1(f, floatType()); break;
                    case op::DADD: case op::DSUB: case op::DMUL: case op::DDIV: case op::DREM:
                        popN(f, 4); push2(f, doubleType()); break;
                    case op::INEG: case op::I2B: case op::I2C: case op::I2S:
                        popN(f, 1); push1(f, intType()); break;
                    case op::LNEG: popN(f, 2); push2(f, longType()); break;
                    case op::FNEG: popN(f, 1); push1(f, floatType()); break;
                    case op::DNEG: popN(f, 2); push2(f, doubleType()); break;
                    case op::I2L: popN(f, 1); push2(f, longType()); break;
                    case op::I2F: popN(f, 1); push1(f, floatType()); break;
                    case op::I2D: popN(f, 1); push2(f, doubleType()); break;
                    case op::L2I: popN(f, 2); push1(f, intType()); break;
                    case op::L2F: popN(f, 2); push1(f, floatType()); break;
                    case op::L2D: popN(f, 2); push2(f, doubleType()); break;
                    case op::F2I: popN(f, 1); push1(f, intType()); break;
                    case op::F2L: popN(f, 1); push2(f, longType()); break;
                    case op::F2D: popN(f, 1); push2(f, doubleType()); break;
                    case op::D2I: popN(f, 2); push1(f, intType()); break;
                    case op::D2L: popN(f, 2); push2(f, longType()); break;
                    case op::D2F: popN(f, 2); push1(f, floatType()); break;
                    case op::LCMP: case op::DCMPL: case op::DCMPG:
                        popN(f, 4); push1(f, intType()); break;
                    case op::FCMPL: case op::FCMPG:
                        popN(f, 2); push1(f, intType()); break;
                    case op::ARRAYLENGTH:
                        popN(f, 1); push1(f, intType()); break;
                    case op::MONITORENTER: case op::MONITOREXIT:
                        popN(f, 1); break;
                    case op::IRETURN: case op::FRETURN: case op::ARETURN:
                        popN(f, 1); terminated = true; break;
                    case op::LRETURN: case op::DRETURN:
                        popN(f, 2); terminated = true; break;
                    case op::RETURN:
                        terminated = true; break;
                    case op::ATHROW:
                        popN(f, 1); terminated = true; break;
                    default: break;
                }
            } else if (auto* ii = std::get_if<IntInsn>(&insn)) {
                if (ii->opcode == op::NEWARRAY) {
                    popN(f, 1);
                    push1(f, objType(newArrayTypeName(ii->operand)));
                } else {
                    push1(f, intType()); // BIPUSH / SIPUSH
                }
            } else if (auto* vi = std::get_if<VarInsn>(&insn)) {
                bool isTwo = (vi->opcode == op::LLOAD || vi->opcode == op::DLOAD ||
                              vi->opcode == op::LSTORE || vi->opcode == op::DSTORE);
                maxLocals = std::max<std::uint16_t>(maxLocals, static_cast<std::uint16_t>(vi->varIndex + (isTwo ? 2 : 1)));
                switch (vi->opcode) {
                    case op::ILOAD: push1(f, intType()); break;
                    case op::FLOAD: push1(f, floatType()); break;
                    case op::LLOAD: push2(f, longType()); break;
                    case op::DLOAD: push2(f, doubleType()); break;
                    case op::ALOAD: push1(f, getLocal(f, vi->varIndex)); break;
                    case op::ISTORE: popN(f, 1); setLocal(f, vi->varIndex, intType(), false); break;
                    case op::FSTORE: popN(f, 1); setLocal(f, vi->varIndex, floatType(), false); break;
                    case op::LSTORE: popN(f, 2); setLocal(f, vi->varIndex, longType(), true); break;
                    case op::DSTORE: popN(f, 2); setLocal(f, vi->varIndex, doubleType(), true); break;
                    case op::ASTORE: setLocal(f, vi->varIndex, pop1(f), false); break;
                    case op::RET: terminated = true; break;
                    default: break;
                }
            } else if (auto* inc = std::get_if<IincInsn>(&insn)) {
                maxLocals = std::max<std::uint16_t>(maxLocals, static_cast<std::uint16_t>(inc->varIndex + 1));
            } else if (auto* ldc = std::get_if<LdcInsn>(&insn)) {
                std::visit([&](const auto& v) {
                    using T = std::decay_t<decltype(v)>;
                    if constexpr (std::is_same_v<T, std::int32_t>) push1(f, intType());
                    else if constexpr (std::is_same_v<T, float>) push1(f, floatType());
                    else if constexpr (std::is_same_v<T, std::int64_t>) push2(f, longType());
                    else if constexpr (std::is_same_v<T, double>) push2(f, doubleType());
                    else if constexpr (std::is_same_v<T, std::string>) push1(f, objType("java/lang/String"));
                    else if constexpr (std::is_same_v<T, TypeConstant>) push1(f, objType("java/lang/Class"));
                    else if constexpr (std::is_same_v<T, MethodTypeConstant>) push1(f, objType("java/lang/invoke/MethodType"));
                    else if constexpr (std::is_same_v<T, MethodHandle>) push1(f, objType("java/lang/invoke/MethodHandle"));
                    else pushByDesc(f, v.descriptor);
                }, ldc->value);
            } else if (auto* ti = std::get_if<TypeInsn>(&insn)) {
                if (ti->opcode == op::NEW) {
                    LabelId newLbl = INVALID_LABEL;
                    if (i > 0) {
                        if (auto* li = std::get_if<LabelInsn>(&method.instructions[i - 1])) newLbl = li->label;
                    }
                    push1(f, VerificationType{VerificationTag::Uninitialized, ti->type, newLbl});
                } else if (ti->opcode == op::ANEWARRAY) {
                    popN(f, 1);
                    std::string arrDesc = (!ti->type.empty() && ti->type[0] == '[')
                        ? ("[" + ti->type)
                        : ("[L" + ti->type + ";");
                    push1(f, objType(std::move(arrDesc)));
                } else if (ti->opcode == op::CHECKCAST) {
                    popN(f, 1);
                    push1(f, objType(ti->type));
                } else if (ti->opcode == op::INSTANCEOF) {
                    popN(f, 1);
                    push1(f, intType());
                }
            } else if (auto* fi = std::get_if<FieldInsn>(&insn)) {
                int slots = typeSlotSize(fi->descriptor);
                if (fi->opcode == op::GETSTATIC) {
                    pushByDesc(f, fi->descriptor);
                } else if (fi->opcode == op::PUTSTATIC) {
                    popN(f, static_cast<size_t>(slots));
                } else if (fi->opcode == op::GETFIELD) {
                    popN(f, 1);
                    pushByDesc(f, fi->descriptor);
                } else if (fi->opcode == op::PUTFIELD) {
                    popN(f, static_cast<size_t>(slots) + 1);
                }
            } else if (auto* mi = std::get_if<MethodInsn>(&insn)) {
                auto [argSlots, retSlots] = methodArgAndReturnSlots(mi->descriptor);
                (void)retSlots;
                popN(f, static_cast<size_t>(argSlots));
                if (mi->opcode != op::INVOKESTATIC) {
                    auto target = pop1(f);
                    if (mi->opcode == op::INVOKESPECIAL && mi->name == "<init>") {
                        VerificationType initialized = (target.tag == VerificationTag::UninitializedThis)
                            ? objType(std::string(ownerInternalName))
                            : objType(mi->owner);
                        for (auto& lv : f.locals) {
                            if (lv == target) lv = initialized;
                        }
                        for (auto& sv : f.stack) {
                            if (sv == target) sv = initialized;
                        }
                    }
                }
                auto ret = methodReturnType(mi->descriptor);
                if (ret.tag != VerificationTag::Top) {
                    if (ret.tag == VerificationTag::Long || ret.tag == VerificationTag::Double) push2(f, std::move(ret));
                    else push1(f, std::move(ret));
                }
            } else if (auto* idy = std::get_if<InvokeDynamicInsn>(&insn)) {
                auto [argSlots, retSlots] = methodArgAndReturnSlots(idy->descriptor);
                (void)retSlots;
                popN(f, static_cast<size_t>(argSlots));
                auto ret = methodReturnType(idy->descriptor);
                if (ret.tag != VerificationTag::Top) {
                    if (ret.tag == VerificationTag::Long || ret.tag == VerificationTag::Double) push2(f, std::move(ret));
                    else push1(f, std::move(ret));
                }
            } else if (auto* ma = std::get_if<MultiANewArrayInsn>(&insn)) {
                popN(f, ma->numDimensions);
                push1(f, objType(ma->descriptor));
            } else if (auto* ji = std::get_if<JumpInsn>(&insn)) {
                std::uint8_t op = ji->opcode;
                if (op >= op::IFEQ && op <= op::IFLE) popN(f, 1);
                else if (op == op::IFNULL || op == op::IFNONNULL) popN(f, 1);
                else if (op >= op::IF_ICMPEQ && op <= op::IF_ACMPNE) popN(f, 2);
                else if (op == op::JSR || op == op::JSR_W) push1(f, intType());

                if (auto it = labelPos.find(ji->label); it != labelPos.end()) {
                    enqueueTarget(it->second, f);
                }
                if (op == op::GOTO || op == op::GOTO_W) terminated = true;
            } else if (auto* ts = std::get_if<TableSwitchInsn>(&insn)) {
                popN(f, 1);
                if (auto it = labelPos.find(ts->dflt); it != labelPos.end()) enqueueTarget(it->second, f);
                for (auto l : ts->labels) {
                    if (auto it = labelPos.find(l); it != labelPos.end()) enqueueTarget(it->second, f);
                }
                terminated = true;
            } else if (auto* ls = std::get_if<LookupSwitchInsn>(&insn)) {
                popN(f, 1);
                if (auto it = labelPos.find(ls->dflt); it != labelPos.end()) enqueueTarget(it->second, f);
                for (auto l : ls->labels) {
                    if (auto it = labelPos.find(l); it != labelPos.end()) enqueueTarget(it->second, f);
                }
                terminated = true;
            }

            maxStack = std::max<std::uint16_t>(maxStack, static_cast<std::uint16_t>(f.stack.size()));
            if (terminated) break;
        }
    }

    if (emitFrames && !branchTargets.empty()) {
        std::vector<size_t> sortedTargets(branchTargets.begin(), branchTargets.end());
        std::sort(sortedTargets.begin(), sortedTargets.end());
        // Insert FrameInsn right after LabelInsn at each visited branchTarget (descending order to keep indices valid)
        for (auto it = sortedTargets.rbegin(); it != sortedTargets.rend(); ++it) {
            size_t idx = *it;
            if (!visited[idx]) continue;
            FrameInsn fi;
            fi.locals = toCompressedLocals(inFrames[idx].locals);
            fi.stack = toCompressedStack(inFrames[idx].stack);
            method.instructions.insert(method.instructions.begin() + static_cast<ptrdiff_t>(idx) + 1, std::move(fi));
        }
    }

    return FrameAnalysisResult{maxStack, maxLocals};
}

} // namespace

FrameAnalysisResult FrameAnalyzer::computeMaxs(std::string_view ownerInternalName, const MethodNode& method) {
    MethodNode copy = method;
    DefaultTypeHierarchyProvider defHierarchy;
    return runAnalysis(ownerInternalName, copy, defHierarchy, false);
}

FrameAnalysisResult FrameAnalyzer::computeFrames(std::string_view ownerInternalName,
                                                 MethodNode& method,
                                                 const ITypeHierarchyProvider& hierarchy) {
    return runAnalysis(ownerInternalName, method, hierarchy, true);
}

} // namespace cppasm
