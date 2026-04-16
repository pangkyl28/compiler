#pragma once

#include <string>
#include <vector>
#include <variant>
#include <cstdint>
#include <iostream>
#include <ostream>

namespace L1 {

    enum class Register {
        rax, rbx, rcx, rdx, rsp, rbp, rsi, rdi,
        r8, r9, r10, r11, r12, r13, r14, r15
    };

    enum class Operator {
        // +=,  -=,  *=,  &=,     <<=,    >>=
           add, sub, mul, bit_and, shiftl, shiftr 
    };

    // Instructions
    struct Return {};

    struct Label {
        std::string name;
    };

    struct LabelReference {
        std::string name;
    };

    struct FunctionName {
        std::string name;
    };

    using Value = std::variant<Register, std::int64_t, LabelReference, FunctionName>;

    enum class CompareOp {
        less, less_equal, equal
    };

    struct MemoryReference {
        Register base;
        std::int64_t offset; // M
    };

    struct Goto {
        std::string target;
    };

    struct CompareAssign {
        Register dst;
        Value lhs; // t
        CompareOp op;
        Value rhs; // t
    };

    struct CJump {
        Value lhs; // t
        CompareOp op;
        Value rhs; // t
        std::string target;
    };

    struct Load {
        Register dst;
        MemoryReference src;
    };

    struct Store {
        MemoryReference dst;
        Value src; // t
    };

    struct MemoryArithmetic {
        MemoryReference dst;
        Operator op; // add/sub only for now
        Value src; // t
    };

    struct ArithmeticWithMemory {
        Register dst;
        Operator op; // add/sub only for now
        MemoryReference src;
    };

    struct Call {
        Value callee; // u = w | l
        std::int64_t arity; // N
    };

    enum class RuntimeCallKind {
        print, input, allocate, tuple_error, tensor_error
    };

    struct RuntimeCall {
        RuntimeCallKind kind;
        std::uint64_t arity = 0; // Only used for tensor-error, ignored otherwise
    };

    struct Inc {
        Register reg;
    };

    struct Dec {
        Register reg;
    };

    struct LEA {
        Register dst;
        Register base;
        Register index;
        std::int64_t scale;
    };

    struct Assign {
        Register dst;
        Value src;
    };

    struct Arithmetic {
        Register dst;
        Operator op;
        Value rhs;
    };

    using Instruction = std::variant<
        Return,
        Assign,
        Arithmetic,
        Label,
        Goto,
        CompareAssign,
        CJump,
        Load,
        Store,
        Call,
        RuntimeCall,
        MemoryArithmetic,
        ArithmeticWithMemory,
        Inc,
        Dec,
        LEA
    >;

    struct Function {
        std::string name;
        std::uint64_t args; // # of args
        std::uint64_t locals;
        std::vector<Instruction> instructions;
    };

    struct Program {
        std::string entryFunctionName;
        std::vector<Function> functions;
    };

    // Operator Overloading for printing the program
    inline std::ostream& operator<<(std::ostream& os, const Return& ret) {
        os << "return";
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Instruction& instr) {
        std::visit([&](const auto& i) {
            os << i;
        }, instr);
        return os;
    }

    inline std::string reg_to_string(Register r) {
        switch (r) {
            case Register::rax: return "rax";
            case Register::rbx: return "rbx";
            case Register::rcx: return "rcx";
            case Register::rdx: return "rdx";
            case Register::rsp: return "rsp";
            case Register::rbp: return "rbp";
            case Register::rsi: return "rsi";
            case Register::rdi: return "rdi";
            case Register::r8:  return "r8";
            case Register::r9:  return "r9";
            case Register::r10: return "r10";
            case Register::r11: return "r11";
            case Register::r12: return "r12";
            case Register::r13: return "r13";
            case Register::r14: return "r14";
            case Register::r15: return "r15";
        }
        return "";
    }

    inline std::ostream& print_value(std::ostream& os, const Value& v) {
        if (std::holds_alternative<Register>(v)) {
            os << reg_to_string(std::get<Register>(v));
        } else if (std::holds_alternative<std::int64_t>(v)) {
            os << std::get<std::int64_t>(v);
        } else if (std::holds_alternative<LabelReference>(v)) {
            os << ":" << std::get<LabelReference>(v).name;
        } else if (std::holds_alternative<FunctionName>(v)) {
            os << "@" << std::get<FunctionName>(v).name;
        }
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Assign& assign) {
        //os << reg_to_string(assign.dst) << " <- " << reg_to_string(assign.src);
        os << reg_to_string(assign.dst) << " <- ";
        return print_value(os, assign.src);
        
    }

    inline std::string operator_to_string(Operator op) {
        switch (op) {
            case Operator::add: return "+=";
            case Operator::sub: return "-=";
            case Operator::mul: return "*=";
            case Operator::bit_and: return "&=";
            case Operator::shiftl: return "<<=";
            case Operator::shiftr: return ">>=";
        }
        return "";
    }

    inline std::ostream& operator<<(std::ostream& os, const Arithmetic& arithmetic) {
        os << reg_to_string(arithmetic.dst) << " " << operator_to_string(arithmetic.op) << " ";
        return print_value(os, arithmetic.rhs);
    }

    inline std::ostream& operator<<(std::ostream& os, const Function& f) {
        os << "(" << f.name << '\n';
        os << f.args << " " << f.locals << '\n';
        for (const auto& instr : f.instructions) {
            os << instr << '\n';
        }
        os << ")\n";
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Program& p) {
        os << "(" << p.entryFunctionName << '\n';
        for (const auto& f : p.functions) {
            os << f;
        }
        os << ")";
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Label& l) {
        os << ":" << l.name;
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Goto& g) {
        os << "goto :" << g.target;
        return os;
    }

    inline std::string compare_op_to_string(CompareOp op) {
        switch (op) {
            case CompareOp::less: return "<";
            case CompareOp::less_equal: return "<=";
            case CompareOp::equal: return "=";
        }
        return "";
    }

    inline std::ostream& operator<<(std::ostream& os, const CompareAssign& c) {
        os << reg_to_string(c.dst) << " <- ";
        print_value(os, c.lhs);
        os << " " << compare_op_to_string(c.op) << " ";
        return print_value(os, c.rhs);
    }

    inline std::ostream& operator<<(std::ostream& os, const CJump& c) {
        os << "cjump ";
        print_value(os, c.lhs);
        os << " " << compare_op_to_string(c.op) << " ";
        print_value(os, c.rhs);
        os << " :" << c.target;
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Load& L){
        os  << reg_to_string(L.dst) << " <- mem "
            << reg_to_string(L.src.base) << " " << L.src.offset;
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Store& S){
        os  << "mem "
            << reg_to_string(S.dst.base) << " "
            << S.dst.offset
            << " <- ";
        return print_value(os, S.src);
    }

    inline std::ostream& operator <<(std::ostream& os, const RuntimeCall& rc){
        switch (rc.kind) {
            case RuntimeCallKind::print:
                os << "call print 1"; break;
            case RuntimeCallKind::input:
                os << "call input 0"; break;
            case RuntimeCallKind::allocate:
                os << "call allocate 2"; break;
            case RuntimeCallKind::tuple_error:
                os << "call tuple-error 3"; break;
            case RuntimeCallKind::tensor_error:
                os << "call tensor-error " << rc.arity; break;
        }
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Call& c) {
        os << "call ";
        print_value(os, c.callee);
        os << " " << c.arity;
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const MemoryArithmetic& m) {
        os << "mem " 
           << reg_to_string(m.dst.base) << " "
           << m.dst.offset << " "
           << operator_to_string(m.op) << " ";
        return print_value(os, m.src);
    }

    inline std::ostream& operator<<(std::ostream& os, const ArithmeticWithMemory& a) {
        os << reg_to_string(a.dst) << " "
           << operator_to_string(a.op) << " mem "
           << reg_to_string(a.src.base) << " "
           << a.src.offset;
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Inc& i){
        os << reg_to_string(i.reg) << "++";
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const Dec& d){
        os << reg_to_string(d.reg) << "--";
        return os;
    }

    inline std::ostream& operator<<(std::ostream& os, const LEA& lea){
        os << reg_to_string(lea.dst) << " @ "
           << reg_to_string(lea.base) << " "
           << reg_to_string(lea.index) << " "
           << lea.scale;
        return os;
    }

}


