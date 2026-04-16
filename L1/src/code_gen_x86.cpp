#include <fstream>
#include <stdexcept>
#include <string>
#include <variant>

#include <L1.h>
#include <code_gen_x86.h>

namespace L1 {
namespace {

using std::int64_t;

std::string reg64(Register r) {
  return "%" + reg_to_string(r);
}

std::string reg8(Register r) {
  switch (r) {
    case Register::rax: return "%al";
    case Register::rbx: return "%bl";
    case Register::rcx: return "%cl";
    case Register::rdx: return "%dl";
    case Register::rsp: return "%spl";
    case Register::rbp: return "%bpl";
    case Register::rsi: return "%sil";
    case Register::rdi: return "%dil";
    case Register::r8:  return "%r8b";
    case Register::r9:  return "%r9b";
    case Register::r10: return "%r10b";
    case Register::r11: return "%r11b";
    case Register::r12: return "%r12b";
    case Register::r13: return "%r13b";
    case Register::r14: return "%r14b";
    case Register::r15: return "%r15b";
  }
  throw std::runtime_error("unknown register");
}

std::string mem(Register base, int64_t offset) {
  return std::to_string(offset) + "(" + reg64(base) + ")";
}

std::string function_symbol(const std::string &name) {
  if (!name.empty() && name[0] == '@') {
    return "_" + name.substr(1);
  }
  return "_" + name;
}

std::string function_symbol(const FunctionName &fn) {
  return "_" + fn.name;
}

std::string function_symbol(const Function &f) {
  return function_symbol(f.name);
}

std::string local_label(const Function &f, const std::string &label_name) {
  return function_symbol(f) + "_" + label_name;
}

bool is_function_label(const Program &p, const std::string &name) {
  for (const Function &f : p.functions) {
    std::string fname = f.name;
    if (!fname.empty() && fname[0] == '@') {
      fname = fname.substr(1);
    }
    if (fname == name) {
      return true;
    }
  }
  return false;
}

std::string resolve_label_symbol(const Program &p,
                                 const Function &f,
                                 const std::string &name) {
  if (is_function_label(p, name)) {
    return function_symbol(name);
  }
  return local_label(f, name);
}

std::string runtime_symbol(const RuntimeCall &rt) {
  switch (rt.kind) {
    case RuntimeCallKind::print:
      return "print";
    case RuntimeCallKind::input:
      return "input";
    case RuntimeCallKind::allocate:
      return "allocate";
    case RuntimeCallKind::tuple_error:
      return "tuple_error";
    case RuntimeCallKind::tensor_error:
      switch (rt.arity) {
        case 1: return "array_tensor_error_null";
        case 3: return "array_error";
        case 4: return "tensor_error";
        default: throw std::runtime_error("unsupported tensor-error arity");
      }
  }
  throw std::runtime_error("unknown runtime call kind");
}

bool is_reg(const Value &v) {
  return std::holds_alternative<Register>(v);
}

bool is_imm(const Value &v) {
  return std::holds_alternative<int64_t>(v);
}

Register as_reg(const Value &v) {
  return std::get<Register>(v);
}

int64_t as_imm(const Value &v) {
  return std::get<int64_t>(v);
}

std::string value_as_mov_src(const Value &v, const Program &p, const Function &f) {
  if (auto r = std::get_if<Register>(&v)) {
    return reg64(*r);
  }
  if (auto n = std::get_if<int64_t>(&v)) {
    return "$" + std::to_string(*n);
  }
  if (auto l = std::get_if<LabelReference>(&v)) {
    return "$" + resolve_label_symbol(p, f, l->name);
  }
  if (auto fn = std::get_if<FunctionName>(&v)) {
    return "$" + function_symbol(*fn);
  }
  throw std::runtime_error("unsupported move source");
}

std::string value_as_cmp_src(const Value &v) {
  if (auto r = std::get_if<Register>(&v)) {
    return reg64(*r);
  }
  if (auto n = std::get_if<int64_t>(&v)) {
    return "$" + std::to_string(*n);
  }
  throw std::runtime_error("cmp only supports registers and immediates");
}

int64_t stack_arg_bytes(const Function &f) {
  return (f.args > 6) ? static_cast<int64_t>(8 * (f.args - 6)) : 0;
}

int64_t local_bytes(const Function &f) {
  return static_cast<int64_t>(8 * f.locals);
}

int64_t return_cleanup_bytes(const Function &f) {
  return local_bytes(f) + stack_arg_bytes(f);
}

int64_t call_setup_bytes(int64_t arity) {
  int64_t spilled_args = (arity > 6) ? (arity - 6) : 0;
  return 8 * spilled_args + 8;
}

std::string setcc_normal(CompareOp op) {
  switch (op) {
    case CompareOp::less:       return "setl";
    case CompareOp::less_equal: return "setle";
    case CompareOp::equal:      return "sete";
  }
  throw std::runtime_error("unknown compare op");
}

std::string setcc_swapped(CompareOp op) {
  switch (op) {
    case CompareOp::less:       return "setg";
    case CompareOp::less_equal: return "setge";
    case CompareOp::equal:      return "sete";
  }
  throw std::runtime_error("unknown compare op");
}

std::string jcc_normal(CompareOp op) {
  switch (op) {
    case CompareOp::less:       return "jl";
    case CompareOp::less_equal: return "jle";
    case CompareOp::equal:      return "je";
  }
  throw std::runtime_error("unknown compare op");
}

std::string jcc_swapped(CompareOp op) {
  switch (op) {
    case CompareOp::less:       return "jg";
    case CompareOp::less_equal: return "jge";
    case CompareOp::equal:      return "je";
  }
  throw std::runtime_error("unknown compare op");
}

bool eval_compare(int64_t lhs, CompareOp op, int64_t rhs) {
  switch (op) {
    case CompareOp::less:       return lhs < rhs;
    case CompareOp::less_equal: return lhs <= rhs;
    case CompareOp::equal:      return lhs == rhs;
  }
  throw std::runtime_error("unknown compare op");
}

void emit_compare_and_set(std::ostream &out,
                          Register dst,
                          const Value &lhs,
                          CompareOp op,
                          const Value &rhs) {
  if (is_imm(lhs) && is_imm(rhs)) {
    out << "  movq $" << (eval_compare(as_imm(lhs), op, as_imm(rhs)) ? 1 : 0)
        << ", " << reg64(dst) << "\n";
    return;
  }

  if (!is_imm(lhs)) {
    out << "  cmpq " << value_as_cmp_src(rhs) << ", " << value_as_cmp_src(lhs) << "\n";
    out << "  " << setcc_normal(op) << " " << reg8(dst) << "\n";
  } else {
    out << "  cmpq " << value_as_cmp_src(lhs) << ", " << value_as_cmp_src(rhs) << "\n";
    out << "  " << setcc_swapped(op) << " " << reg8(dst) << "\n";
  }

  out << "  movzbq " << reg8(dst) << ", " << reg64(dst) << "\n";
}

void emit_compare_and_jump(std::ostream &out,
                           const Function &f,
                           const Value &lhs,
                           CompareOp op,
                           const Value &rhs,
                           const std::string &target) {
  if (is_imm(lhs) && is_imm(rhs)) {
    if (eval_compare(as_imm(lhs), op, as_imm(rhs))) {
      out << "  jmp " << local_label(f, target) << "\n";
    }
    return;
  }

  if (!is_imm(lhs)) {
    out << "  cmpq " << value_as_cmp_src(rhs) << ", " << value_as_cmp_src(lhs) << "\n";
    out << "  " << jcc_normal(op) << " " << local_label(f, target) << "\n";
  } else {
    out << "  cmpq " << value_as_cmp_src(lhs) << ", " << value_as_cmp_src(rhs) << "\n";
    out << "  " << jcc_swapped(op) << " " << local_label(f, target) << "\n";
  }
}

void emit_assign(std::ostream &out, const Program &p, const Function &f, const Assign &i) {
  out << "  movq " << value_as_mov_src(i.src, p, f) << ", " << reg64(i.dst) << "\n";
}

void emit_arithmetic(std::ostream &out, const Arithmetic &i) {
  const std::string dst = reg64(i.dst);

  switch (i.op) {
    case Operator::add:
      out << "  addq " << value_as_cmp_src(i.rhs) << ", " << dst << "\n";
      return;
    case Operator::sub:
      out << "  subq " << value_as_cmp_src(i.rhs) << ", " << dst << "\n";
      return;
    case Operator::mul:
      out << "  imulq " << value_as_cmp_src(i.rhs) << ", " << dst << "\n";
      return;
    case Operator::bit_and:
      out << "  andq " << value_as_cmp_src(i.rhs) << ", " << dst << "\n";
      return;
    case Operator::shiftl:
      if (is_reg(i.rhs)) {
        out << "  salq %cl, " << dst << "\n";
      } else {
        out << "  salq $" << as_imm(i.rhs) << ", " << dst << "\n";
      }
      return;
    case Operator::shiftr:
      if (is_reg(i.rhs)) {
        out << "  sarq %cl, " << dst << "\n";
      } else {
        out << "  sarq $" << as_imm(i.rhs) << ", " << dst << "\n";
      }
      return;
  }

  throw std::runtime_error("unsupported arithmetic op");
}

void emit_store(std::ostream &out, const Program &p, const Function &f, const Store &i) {
  out << "  movq " << value_as_mov_src(i.src, p, f) << ", " << mem(i.dst.base, i.dst.offset) << "\n";
}

void emit_call(std::ostream &out, const Function &f, const Call &i) {
  out << "  subq $" << call_setup_bytes(i.arity) << ", %rsp\n";

  if (auto fn = std::get_if<FunctionName>(&i.callee)) {
    out << "  jmp " << function_symbol(*fn) << "\n";
    return;
  }
  if (auto r = std::get_if<Register>(&i.callee)) {
    out << "  jmp *" << reg64(*r) << "\n";
    return;
  }
  if (auto l = std::get_if<LabelReference>(&i.callee)) {
    out << "  jmp " << local_label(f, l->name) << "\n";
    return;
  }

  throw std::runtime_error("unsupported L1 call target");
}

void emit_runtime_call(std::ostream &out, const RuntimeCall &i) {
  out << "  call " << runtime_symbol(i) << "\n";
}

void emit_instruction(std::ostream &out, const Program &p, const Function &f, const Instruction &instr) {
  std::visit([&](const auto &i) {
    using T = std::decay_t<decltype(i)>;

    if constexpr (std::is_same_v<T, Return>) {
      const int64_t cleanup = return_cleanup_bytes(f);
      if (cleanup != 0) {
        out << "  addq $" << cleanup << ", %rsp\n";
      }
      out << "  retq\n";
    } else if constexpr (std::is_same_v<T, Label>) {
      out << local_label(f, i.name) << ":\n";
    } else if constexpr (std::is_same_v<T, Goto>) {
      out << "  jmp " << local_label(f, i.target) << "\n";
    } else if constexpr (std::is_same_v<T, Assign>) {
      emit_assign(out, p, f, i);
    } else if constexpr (std::is_same_v<T, Arithmetic>) {
      emit_arithmetic(out, i);
    } else if constexpr (std::is_same_v<T, Load>) {
      out << "  movq " << mem(i.src.base, i.src.offset) << ", " << reg64(i.dst) << "\n";
    } else if constexpr (std::is_same_v<T, Store>) {
      emit_store(out, p, f, i);
    } else if constexpr (std::is_same_v<T, CompareAssign>) {
      emit_compare_and_set(out, i.dst, i.lhs, i.op, i.rhs);
    } else if constexpr (std::is_same_v<T, CJump>) {
      emit_compare_and_jump(out, f, i.lhs, i.op, i.rhs, i.target);
    } else if constexpr (std::is_same_v<T, MemoryArithmetic>) {
      if (i.op == Operator::add) {
        out << "  addq " << value_as_cmp_src(i.src) << ", " << mem(i.dst.base, i.dst.offset) << "\n";
      } else if (i.op == Operator::sub) {
        out << "  subq " << value_as_cmp_src(i.src) << ", " << mem(i.dst.base, i.dst.offset) << "\n";
      } else {
        throw std::runtime_error("memory arithmetic only supports += and -=");
      }
    } else if constexpr (std::is_same_v<T, ArithmeticWithMemory>) {
      if (i.op == Operator::add) {
        out << "  addq " << mem(i.src.base, i.src.offset) << ", " << reg64(i.dst) << "\n";
      } else if (i.op == Operator::sub) {
        out << "  subq " << mem(i.src.base, i.src.offset) << ", " << reg64(i.dst) << "\n";
      } else {
        throw std::runtime_error("register-memory arithmetic only supports += and -=");
      }
    } else if constexpr (std::is_same_v<T, Call>) {
      emit_call(out, f, i);
    } else if constexpr (std::is_same_v<T, RuntimeCall>) {
      emit_runtime_call(out, i);
    } else if constexpr (std::is_same_v<T, Inc>) {
      out << "  incq " << reg64(i.reg) << "\n";
    } else if constexpr (std::is_same_v<T, Dec>) {
      out << "  decq " << reg64(i.reg) << "\n";
    } else if constexpr (std::is_same_v<T, LEA>) {
      out << "  leaq (" << reg64(i.base) << ", " << reg64(i.index) << ", " << i.scale
          << "), " << reg64(i.dst) << "\n";
    }
  }, instr);
}

void emit_function(std::ostream &out, const Program &p, const Function &f) {
  out << function_symbol(f) << ":\n";

  const int64_t locals = local_bytes(f);
  if (locals != 0) {
    out << "  subq $" << locals << ", %rsp\n";
  }

  for (const Instruction &instr : f.instructions) {
    emit_instruction(out, p, f, instr);
  }

  out << "\n";
}

void emit_go_wrapper(std::ostream &out, const Program &p) {
  out << ".globl go\n";
  out << "go:\n";
  out << "  pushq %rbx\n";
  out << "  pushq %rbp\n";
  out << "  pushq %r12\n";
  out << "  pushq %r13\n";
  out << "  pushq %r14\n";
  out << "  pushq %r15\n";
  out << "  callq " << function_symbol(p.entryFunctionName) << "\n";
  out << "  popq %r15\n";
  out << "  popq %r14\n";
  out << "  popq %r13\n";
  out << "  popq %r12\n";
  out << "  popq %rbp\n";
  out << "  popq %rbx\n";
  out << "  retq\n\n";
}

} // namespace

void generate_code(const Program &p) {
  std::ofstream out("prog.S");
  if (!out) {
    throw std::runtime_error("failed to open prog.S");
  }

  out << ".text\n";
  emit_go_wrapper(out, p);

  for (const Function &f : p.functions) {
    emit_function(out, p, f);
  }
}

} // namespace L1
