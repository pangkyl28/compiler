/*
 * SUGGESTION FROM THE CC TEAM:
 * double check the order of actions that are fired.
 * You can do this in (at least) two ways:
 * 1) by using gdb adding breakpoints to actions
 * 2) by adding printing statements in each action
 *
 * For 2), we suggest writing the code to make it straightforward to enable/disable all of them 
 * (e.g., assuming shouldIPrint is a global variable
 *    if (shouldIPrint) std::cerr << "MY OUTPUT" << std::endl;
 * )
 */
#include <sched.h>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>
#include <set>
#include <iterator>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <stdint.h>
#include <assert.h>

#include <tao/pegtl.hpp>
#include <tao/pegtl/contrib/analyze.hpp>
#include <tao/pegtl/contrib/raw_string.hpp>

#include <L1.h>
#include <parser.h>

namespace pegtl = TAO_PEGTL_NAMESPACE;

using namespace pegtl;

namespace L1 {

  static Register parse_register_name(const std::string &s) {
    if (s == "rax") return Register::rax;
    if (s == "rbx") return Register::rbx;
    if (s == "rcx") return Register::rcx;
    if (s == "rdx") return Register::rdx;
    if (s == "rsp") return Register::rsp;
    if (s == "rbp") return Register::rbp;
    if (s == "rsi") return Register::rsi;
    if (s == "rdi") return Register::rdi;
    if (s == "r8")  return Register::r8;
    if (s == "r9")  return Register::r9;
    if (s == "r10") return Register::r10;
    if (s == "r11") return Register::r11;
    if (s == "r12") return Register::r12;
    if (s == "r13") return Register::r13;
    if (s == "r14") return Register::r14;
    if (s == "r15") return Register::r15;
    assert(false && "unknown register");
    return Register::rax;
  }

  static Operator parse_operator(const std::string &s) {
    if (s == "+=") return Operator::add;
    if (s == "-=") return Operator::sub;
    if (s == "*=") return Operator::mul;
    if (s == "&=") return Operator::bit_and;
    if (s == "<<=") return Operator::shiftl;
    if (s == ">>=") return Operator::shiftr;
    assert(false && "unknown operator");
    return Operator::add;
  }

  static CompareOp parse_compare_operator(const std::string &s) {
    if (s == "<") return CompareOp::less;
    if (s == "<=") return CompareOp::less_equal;
    if (s == "=") return CompareOp::equal;
    assert(false && "unknown compare operator");
    return CompareOp::less;
  }

  struct ParserState {
    Program program;

    Register current_assign_dst = Register::rax;
    Value current_assign_src = std::int64_t{0};

    Register current_arithmetic_dst = Register::rax;
    Operator current_arithmetic_op = Operator::add;
    Value current_arithmetic_src = std::int64_t{0};

    Register current_mem_base = Register::rax;
    std::int64_t current_mem_offset = 0;

    std::string current_goto_target;
    std::string current_label;
    std::string current_cjump_target;

    std::uint64_t current_tensor_error_arity = 0;

    Value current_call_callee = Register::rax;
    std::uint64_t current_call_arity = 0;

    Value current_cmp_lhs = std::int64_t{0};
    CompareOp current_cmp_op = CompareOp::less;
    Value current_cmp_rhs = std::int64_t{0};
    Register current_cmp_dst = Register::rax;

    Register current_lea_dst = Register::rax;
    Register current_lea_base = Register::rax;
    Register current_lea_index = Register::rax;
    std::int64_t current_lea_scale = 1;

    Value current_store_src = std::int64_t{0};
  };


  /* 
   * Grammar rules from now on.
   */
  struct name:
    pegtl::seq<
      pegtl::plus< 
        pegtl::sor<
          pegtl::alpha,
          pegtl::one< '_' >
        >
      >,
      pegtl::star<
        pegtl::sor<
          pegtl::alpha,
          pegtl::one< '_' >,
          pegtl::digit
        >
      >
    > {};

  /* 
   * Keywords.
   */
  struct str_return : TAO_PEGTL_STRING( "return" ) {};
  struct str_arrow : TAO_PEGTL_STRING( "<-" ) {};
  struct str_goto : TAO_PEGTL_STRING("goto") {};
  struct str_mem : TAO_PEGTL_STRING("mem") {};
  struct str_cjump : TAO_PEGTL_STRING("cjump") {};
  struct str_at : TAO_PEGTL_STRING("@") {};

  struct str_call : TAO_PEGTL_STRING("call") {};
  struct str_print : TAO_PEGTL_STRING("print") {};
  struct str_input : TAO_PEGTL_STRING("input") {};
  struct str_allocate : TAO_PEGTL_STRING("allocate") {};
  struct str_tuple_error : TAO_PEGTL_STRING("tuple-error") {};
  struct str_tensor_error : TAO_PEGTL_STRING("tensor-error") {};

  struct str_inc : TAO_PEGTL_STRING("++") {};
  struct str_dec : TAO_PEGTL_STRING("--") {};


  struct E_rule :
    pegtl::sor<
      TAO_PEGTL_STRING( "1" ),
      TAO_PEGTL_STRING( "2" ),
      TAO_PEGTL_STRING( "4" ),
      TAO_PEGTL_STRING( "8" )
    > {};
  
  struct cmp:
    pegtl::sor<
      TAO_PEGTL_STRING( "<=" ),
      TAO_PEGTL_STRING( "<" ),
      TAO_PEGTL_STRING( "=" )
    
    > {};

  struct label_name:
    pegtl::seq<
      pegtl::one<':'>,
      name
    > {};

  struct function_name_rule:
    pegtl::seq<
      pegtl::one<'@'>,
      name
    > {};

  struct number: // this is N
    pegtl::seq<
      pegtl::opt<
        pegtl::sor<
          pegtl::one< '-' >,
          pegtl::one< '+' >
        >
      >,
      pegtl::plus< 
        pegtl::digit
      >
    > {};
    

  struct argument_number:
    number {};

  struct local_number:
    number {} ;

  struct comment: 
    pegtl::disable< 
      TAO_PEGTL_STRING( "//" ), 
      pegtl::until< pegtl::eolf > 
    > {};
  
  // Registers Structs
  struct reg_rax : TAO_PEGTL_STRING( "rax" ) {};
  struct reg_rbx : TAO_PEGTL_STRING( "rbx" ) {};
  struct reg_rcx : TAO_PEGTL_STRING( "rcx" ) {};
  struct reg_rdx : TAO_PEGTL_STRING( "rdx" ) {};
  struct reg_rsi : TAO_PEGTL_STRING( "rsi" ) {};
  struct reg_rdi : TAO_PEGTL_STRING( "rdi" ) {};
  struct reg_rsp : TAO_PEGTL_STRING( "rsp" ) {};
  struct reg_rbp : TAO_PEGTL_STRING( "rbp" ) {};
  struct reg_r8  : TAO_PEGTL_STRING( "r8" )  {};
  struct reg_r9  : TAO_PEGTL_STRING( "r9" )  {};
  struct reg_r10 : TAO_PEGTL_STRING( "r10" ) {};
  struct reg_r11 : TAO_PEGTL_STRING( "r11" ) {};
  struct reg_r12 : TAO_PEGTL_STRING( "r12" ) {};
  struct reg_r13 : TAO_PEGTL_STRING( "r13" ) {};
  struct reg_r14 : TAO_PEGTL_STRING( "r14" ) {};
  struct reg_r15 : TAO_PEGTL_STRING( "r15" ) {};

  struct immediate_number : number {};
  struct M_rule : immediate_number {};
  struct tensor_error_arity : 
    pegtl::sor<
      TAO_PEGTL_STRING( "1" ),
      TAO_PEGTL_STRING( "3" ),
      TAO_PEGTL_STRING( "4" )
    > {};
  
  struct sx_reg: reg_rcx {};
  struct a_reg : 
    pegtl::sor<
      reg_rdi,
      reg_rsi,
      reg_rdx,
      sx_reg,
      reg_r8,
      reg_r9
    > {};
  
  struct w_reg :
    pegtl::sor<
      a_reg,
      reg_rax,
      reg_rbx,
      reg_rbp,
      reg_r10,
      reg_r11,
      reg_r12,
      reg_r13,
      reg_r14,
      reg_r15
    > {};
  struct x_reg :
    pegtl::sor<
      w_reg,
      reg_rsp
    > {};
  struct t_reg :
    pegtl::sor<
      x_reg,
      immediate_number // this is N
    > {};
  struct u_reg : // need to add l
    pegtl::sor<
      w_reg
    > {};
  struct s_value:
    pegtl::sor<
      t_reg,
      label_name,
      function_name_rule
    > {};
  struct u_value:
    pegtl::sor<
      w_reg,
      function_name_rule,
      label_name
    > {};

  struct assign_dst_reg: w_reg {};

  struct assign_src_reg: x_reg {}; 
  struct assign_src_imm: immediate_number {};
  struct assign_src_label: label_name {};
  struct assign_src_func: function_name_rule {};
  struct assign_src: pegtl::sor<assign_src_reg, assign_src_imm, assign_src_label, assign_src_func> {};

  struct aop:
    pegtl::sor<
      TAO_PEGTL_STRING( "+=" ),
      TAO_PEGTL_STRING( "-=" ),
      TAO_PEGTL_STRING( "*=" ),
      TAO_PEGTL_STRING( "&=" )
    > {};

  struct sop:
    pegtl::sor<
      TAO_PEGTL_STRING( "<<=" ),
      TAO_PEGTL_STRING( ">>=" )
    > {};
  
  // w aop t
  struct aop_dst_reg: w_reg {};
  struct aop_src_reg: x_reg {};
  struct aop_src_imm: immediate_number {};
  struct aop_value: pegtl::sor<aop_src_reg, aop_src_imm> {};

  // w sop sx
  struct sop_dst_reg: w_reg {};
  struct sop_src_reg: sx_reg {};
  struct sop_src_imm: immediate_number {};
  struct sop_value: pegtl::sor<sop_src_reg, sop_src_imm> {};

  // cmp
  struct cmp_lhs_reg : x_reg {};
  struct cmp_lhs_imm : immediate_number {};
  struct cmp_lhs : pegtl::sor<cmp_lhs_reg, cmp_lhs_imm> {};

  struct cmp_rhs_reg : x_reg {};
  struct cmp_rhs_imm : immediate_number {};
  struct cmp_rhs : pegtl::sor<cmp_rhs_reg, cmp_rhs_imm> {};

  struct cmp_assign_dst_reg : w_reg {};

  struct mem_arith_base : x_reg {};
  struct mem_arith_offset : M_rule {};

  struct mem_arith_op :
    pegtl::sor<
      TAO_PEGTL_STRING("+="),
      TAO_PEGTL_STRING("-=")
    > {};

  struct mem_arith_src_reg : x_reg {};
  struct mem_arith_src_imm : immediate_number {};
  struct mem_arith_src : pegtl::sor<mem_arith_src_reg, mem_arith_src_imm> {};

  struct arith_mem_op :
  pegtl::sor<
    TAO_PEGTL_STRING("+="),
    TAO_PEGTL_STRING("-=")
  > {};

  struct arith_mem_dst : w_reg {};
  struct arith_mem_base : x_reg {};
  struct arith_mem_offset : M_rule {};

  struct inc_reg : w_reg {};
  struct dec_reg : w_reg {};

  struct lea_dst : w_reg {};
  struct lea_base : w_reg {};
  struct lea_index : w_reg {};
  struct lea_scale : E_rule {};

  /*
   * Separators.
   */
  struct spaces :
    pegtl::star< 
      pegtl::sor<
        pegtl::one< ' ' >,
        pegtl::one< '\t'>
      >
    > { };

  struct seps : 
    pegtl::star<
      pegtl::seq<
        spaces,
        pegtl::eol
      >
    > { };
  struct seps_with_comments : 
    pegtl::star< 
      pegtl::seq<
        spaces,
        pegtl::sor<
          pegtl::eol,
          comment
        >
      >
    > { };


  struct call_callee_reg : w_reg {};
  struct call_callee_func : function_name_rule {};
  struct call_callee_label : label_name {};
  struct call_callee : pegtl::sor<call_callee_reg, call_callee_func, call_callee_label> {};
  struct call_arity : number {};

  // mem
  struct mem_offset : immediate_number {}; // later enforce that this is a multiple of 8

  struct Instruction_call_print :
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      str_print,
      spaces,
      TAO_PEGTL_STRING("1"),
      spaces
    > {};
  
  struct Instruction_call_input :
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      str_input,
      spaces,
      TAO_PEGTL_STRING("0"),
      spaces
    > {};
  
  struct Instruction_call_allocate :
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      str_allocate,
      spaces,
      TAO_PEGTL_STRING("2"),
      spaces
    > {};

  struct Instruction_call_tuple_error :
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      str_tuple_error,
      spaces,
      TAO_PEGTL_STRING("3"),
      spaces
    > {};
  
  struct Instruction_call_tensor_error :
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      str_tensor_error,
      spaces,
      tensor_error_arity,
      spaces
    > {};

  struct Instruction_return_rule:
    pegtl::seq<
      str_return
    > { };
  
  struct Instruction_assignment_rule:
    pegtl::seq<
      spaces,
      assign_dst_reg,
      spaces,
      str_arrow,
      spaces,
      assign_src,
      spaces
    > {};
  
  struct Instruction_aop_rule:
    pegtl::seq<
      spaces,
      aop_dst_reg,
      spaces,
      aop,
      spaces,
      aop_value,
      spaces
    > {};
  struct Instruction_sop_rule:
    pegtl::seq<
      spaces,
      sop_dst_reg,
      spaces,
      sop,
      spaces,
      sop_value,
      spaces
    > {};

  struct Instruction_label_rule:
    pegtl::seq<
      spaces,
      label_name,
      spaces
    > {};
    
  struct Instruction_goto_rule:
    pegtl::seq<
      spaces,
      str_goto,
      spaces,
      label_name,
      spaces
    > {};

  struct Instruction_cmp_assign_rule :
    pegtl::seq<
      spaces,
      cmp_assign_dst_reg,
      spaces,
      str_arrow,
      spaces,
      cmp_lhs,
      spaces,
      cmp,
      spaces,
      cmp_rhs,
      spaces
    > {};

    struct cjump_target : label_name {};
    
    struct Instruction_cjump_rule :
      pegtl::seq<
        spaces,
        str_cjump,
        spaces,
        cmp_lhs,
        spaces,
        cmp,
        spaces,
        cmp_rhs,
        spaces,
        cjump_target,
        spaces
      > {};

  struct load_dst_reg : w_reg {};
  struct load_mem_base : x_reg {};
  struct load_mem_offset : M_rule {};

  struct store_mem_base : x_reg {};
  struct store_mem_offset : M_rule {};
  struct store_src : assign_src {};

  struct Instruction_load_rule :
    pegtl::seq<
      spaces,
      load_dst_reg,
      spaces,
      str_arrow,
      spaces,
      str_mem,
      spaces,
      load_mem_base,
      spaces,
      load_mem_offset,
      spaces
    > {};
  
  struct Instruction_store_rule :
    pegtl::seq<
      spaces,
      str_mem,
      spaces,
      store_mem_base,
      spaces,
      store_mem_offset,
      spaces,
      str_arrow,
      spaces,
      store_src,
      spaces
    > {};
  
  struct Instruction_call_rule:
    pegtl::seq<
      spaces,
      str_call,
      spaces,
      call_callee,
      spaces,
      call_arity,
      spaces
    > {};

  struct Instruction_mem_arith_rule :
    pegtl::seq<
      spaces,
      str_mem,
      spaces,
      mem_arith_base,
      spaces,
      mem_arith_offset,
      spaces,
      mem_arith_op,
      spaces,
      mem_arith_src,
      spaces
    > {};

  struct Instruction_arith_mem_rule :
    pegtl::seq<
      spaces,
      arith_mem_dst,
      spaces,
      arith_mem_op,
      spaces,
      str_mem,
      spaces,
      arith_mem_base,
      spaces,
      arith_mem_offset,
      spaces
    > {};

  struct Instruction_inc_rule :
    pegtl::seq<
      spaces, 
      inc_reg, 
      spaces,
      str_inc, 
      spaces
    > {};
  
  struct Instruction_dec_rule :
    pegtl::seq<
      spaces, 
      dec_reg,
      spaces,
      str_dec,
      spaces
    > {};

  struct Instruction_lea_rule :
    pegtl::seq<
      spaces,
      lea_dst,
      spaces,
      str_at,
      spaces,
      lea_base,
      spaces,
      lea_index,
      spaces,
      lea_scale,
      spaces
    > {};
  

  struct Instruction_rule:
    pegtl::sor<
      pegtl::seq< pegtl::at<Instruction_return_rule>            , Instruction_return_rule             >,
      pegtl::seq< pegtl::at<Instruction_lea_rule>               , Instruction_lea_rule                >,
      pegtl::seq< pegtl::at<Instruction_cmp_assign_rule>        , Instruction_cmp_assign_rule         >,
      pegtl::seq< pegtl::at<Instruction_load_rule>              , Instruction_load_rule               >,
      pegtl::seq< pegtl::at<Instruction_store_rule>             , Instruction_store_rule              >,
      pegtl::seq< pegtl::at<Instruction_mem_arith_rule>         , Instruction_mem_arith_rule          >,
      pegtl::seq< pegtl::at<Instruction_arith_mem_rule>         , Instruction_arith_mem_rule          >,
      pegtl::seq< pegtl::at<Instruction_assignment_rule>        , Instruction_assignment_rule         >,
      pegtl::seq< pegtl::at<Instruction_aop_rule>               , Instruction_aop_rule                >,
      pegtl::seq< pegtl::at<Instruction_sop_rule>               , Instruction_sop_rule                >,
      pegtl::seq< pegtl::at<Instruction_label_rule>             , Instruction_label_rule              >,
      pegtl::seq< pegtl::at<Instruction_goto_rule>              , Instruction_goto_rule               >,
      pegtl::seq< pegtl::at<Instruction_cjump_rule>             , Instruction_cjump_rule              >,
      pegtl::seq< pegtl::at<Instruction_call_print>             , Instruction_call_print              >,
      pegtl::seq< pegtl::at<Instruction_call_input>             , Instruction_call_input              >,
      pegtl::seq< pegtl::at<Instruction_call_allocate>          , Instruction_call_allocate           >,
      pegtl::seq< pegtl::at<Instruction_call_tuple_error>       , Instruction_call_tuple_error        >,
      pegtl::seq< pegtl::at<Instruction_call_tensor_error>      , Instruction_call_tensor_error       >,
      pegtl::seq< pegtl::at<Instruction_call_rule>              , Instruction_call_rule               >,
      pegtl::seq< pegtl::at<Instruction_inc_rule>               , Instruction_inc_rule                >,
      pegtl::seq< pegtl::at<Instruction_dec_rule>               , Instruction_dec_rule                >,
      pegtl::seq< pegtl::at<comment>                            , comment                             >
    > { };

  struct Instructions_rule:
    pegtl::plus<
      pegtl::seq<
        seps,
        pegtl::bol,
        spaces,
        Instruction_rule,
        seps
      >
    > { };

  struct Function_rule:
    pegtl::seq<
      pegtl::seq<spaces, pegtl::one< '(' >>,
      seps_with_comments,
      pegtl::seq<spaces, function_name_rule>,
      seps_with_comments,
      pegtl::seq<spaces, argument_number>,
      seps_with_comments,
      pegtl::seq<spaces, local_number>,
      seps_with_comments,
      Instructions_rule,
      seps_with_comments,
      pegtl::seq<spaces, pegtl::one< ')' >>
    > {};

  struct Functions_rule:
    pegtl::plus<
      pegtl::seq<
        seps_with_comments,
        Function_rule,
        seps_with_comments
      >
    > {};

  struct entry_point_rule:
    pegtl::seq<
      seps_with_comments,
      pegtl::seq<spaces, pegtl::one< '(' >>,
      seps_with_comments,
      function_name_rule,
      seps_with_comments,
      Functions_rule,
      seps_with_comments,
      pegtl::seq<spaces, pegtl::one< ')' >>,
      seps
    > { };

  struct grammar : 
    pegtl::must< 
      entry_point_rule
    > {};

  /* 
   * Actions attached to grammar rules.
   */
  template< typename Rule >
  struct action : pegtl::nothing< Rule > {};

  template<> struct action < function_name_rule > {
    template< typename Input >	  static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      if (p.entryFunctionName.empty()){
        p.entryFunctionName = in.string();
      } else {
        Function f;
        f.name = in.string();
        f.args = 0;
        f.locals = 0;
        p.functions.push_back(f);
      }
    }
  };

  template<> struct action < label_name > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_label = in.string().substr(1); // remove the ':
    }
  };

  template<> struct action < Instruction_label_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(Label{s.current_label});
    }
  };

  template<> struct action < argument_number > {
    template< typename Input >
	  static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().args = std::stoull(in.string());
    }
  };

  template<> struct action < local_number > {
    template< typename Input >
	  static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().locals = std::stoull(in.string());
    }
  };

  template<> struct action < str_return > {
    template< typename Input >
	  static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(Return{});
    }
  };

  template<> struct action < assign_dst_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < assign_src_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_src = parse_register_name(in.string());
    }
  };

  template<> struct action < assign_src_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_src = std::stoll(in.string());
    }
  };

  template<> struct action < assign_src_label > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_src = LabelReference{in.string().substr(1)}; // remove the ':'
    }
  };

  template<> struct action < assign_src_func > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_src = FunctionName{in.string().substr(1)}; // remove the '@'
    }
  };

  template<> struct action < Instruction_assignment_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Assign{s.current_assign_dst, s.current_assign_src}
      );

    }
  };

  template<> struct action < aop_dst_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < aop > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_op = parse_operator(in.string());
    }
  };

  template<> struct action < aop_src_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = parse_register_name(in.string());
    }
  };

  template<> struct action < aop_src_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = std::stoll(in.string());
    }
  };

  template<> struct action < Instruction_aop_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Arithmetic{s.current_arithmetic_dst, s.current_arithmetic_op, s.current_arithmetic_src}
      );
    }
  };

  template<> struct action < sop_dst_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < sop > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_op = parse_operator(in.string());
    }
  };

  template<> struct action < sop_src_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = parse_register_name(in.string());
    }
  };

  template<> struct action < sop_src_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = std::stoll(in.string());
    }
  };

  template<> struct action < Instruction_sop_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Arithmetic{s.current_arithmetic_dst, s.current_arithmetic_op, s.current_arithmetic_src}
      );
    }
  };

  template<> struct action < Instruction_goto_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Goto{s.current_label}
      );
    } 
  };

  template<> struct action < cmp_assign_dst_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < cmp_lhs_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_lhs = parse_register_name(in.string());
    }
  };

  template<> struct action < cmp_lhs_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_lhs = std::stoll(in.string());
    }
  };

  template<> struct action < cmp > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_op = parse_compare_operator(in.string());
    }
  };

  template<> struct action < cmp_rhs_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_rhs = parse_register_name(in.string());
    }
  };

  template<> struct action < cmp_rhs_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cmp_rhs = std::stoll(in.string());
    }
  };

  template<> struct action < Instruction_cmp_assign_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        CompareAssign{s.current_cmp_dst, s.current_cmp_lhs, s.current_cmp_op, s.current_cmp_rhs}
      );
    }
  };

  template<> struct action < cjump_target > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_cjump_target = in.string().substr(1); // remove the ':'
    }
  };

  template<> struct action < Instruction_cjump_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        CJump{s.current_cmp_lhs, s.current_cmp_op, s.current_cmp_rhs, s.current_cjump_target}
      );
    }
  };

  template<> struct action < load_dst_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_assign_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < load_mem_base > {
    template< typename Input >
    static void apply( const Input &in, ParserState &s){
      s.current_mem_base = parse_register_name(in.string());
    }
  };

  template<> struct action < load_mem_offset > {
    template< typename Input >
    static void apply( const Input &in, ParserState &s){
      long long value = std::stoll(in.string());
      if (value % 8 != 0) {
        throw pegtl::parse_error("Memory offset must be a multiple of 8", in);
      }
      s.current_mem_offset = value;
    }
  };

  template<> struct action < Instruction_load_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Load{s.current_assign_dst, MemoryReference{s.current_mem_base, s.current_mem_offset}}
      );
    }
  };

  template<> struct action < store_mem_base > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_mem_base = parse_register_name(in.string());
    }
  };

  template<> struct action < store_mem_offset > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      long long value = std::stoll(in.string());
      if (value % 8 != 0) {
        throw pegtl::parse_error("Memory offset must be a multiple of 8", in);
      }
      s.current_mem_offset = value;
    }
  };

  template<> struct action< store_src > {
    template< typename Input >
    static void apply (const Input &in, ParserState &s){
      s.current_store_src = s.current_assign_src;
    }
  };

  template<> struct action < Instruction_store_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Store{MemoryReference{s.current_mem_base, s.current_mem_offset}, s.current_store_src}
      );
    }
  };

  template<> struct action < Instruction_call_print > {
    template< typename Input >
    static void apply(const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        RuntimeCall{RuntimeCallKind::print}
      );
    }
  };

  template<> struct action < Instruction_call_input > {
    template< typename Input >
    static void apply(const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        RuntimeCall{RuntimeCallKind::input}
      );
    }
  };

  template<> struct action < Instruction_call_allocate > {
    template< typename Input >
    static void apply(const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        RuntimeCall{RuntimeCallKind::allocate}
      );
    }
  };

  template<> struct action < Instruction_call_tuple_error > {
    template< typename Input >
    static void apply(const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        RuntimeCall{RuntimeCallKind::tuple_error}
      );
    }
  };

  template<> struct action < tensor_error_arity > {
    template< typename Input >
    static void apply(const Input & in, ParserState & s) {
      s.current_tensor_error_arity = std::stoull(in.string());
    }
  };

  template<> struct action < Instruction_call_tensor_error > {
    template< typename Input >
    static void apply(const Input & in, ParserState &s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        RuntimeCall{RuntimeCallKind::tensor_error, s.current_tensor_error_arity}
      );
    }
  };

  template<> struct action < call_callee_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s) {
      s.current_call_callee = parse_register_name(in.string());
    }
  };

  template<> struct action < call_callee_func > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s) {
      s.current_call_callee = FunctionName{in.string().substr(1)};
    }
  };

  template <> struct action < call_callee_label > {
    template < typename Input >
    static void apply ( const Input & in, ParserState & s) {
      s.current_call_callee = LabelReference{in.string().substr(1)};
    }
  };

  template<> struct action < call_arity > {
    template< typename Input >
    static void apply( const Input & in, ParserState &s) {
      s.current_call_arity = std::stoull(in.string());
    }
  };

  template<> struct action < Instruction_call_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s) {
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        Call{s.current_call_callee, static_cast<std::int64_t>(s.current_call_arity)}
      );
    }
  };

  template<> struct action < mem_arith_base > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_mem_base = parse_register_name(in.string());
    }
  };

  template<> struct action < mem_arith_offset > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      long long value = std::stoll(in.string());
      if (value % 8 != 0) {
        throw pegtl::parse_error("Memory offset must be a multiple of 8", in);
      }
      s.current_mem_offset = value;
    }
  };

  template<> struct action < mem_arith_op > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_op = parse_operator(in.string());
    }
  };

  template<> struct action < mem_arith_src_reg > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = parse_register_name(in.string());
    }
  };

  template<> struct action < mem_arith_src_imm > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_src = std::stoll(in.string());
    }
  };

  template<> struct action < Instruction_mem_arith_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        MemoryArithmetic{
          MemoryReference{s.current_mem_base, s.current_mem_offset},
          s.current_arithmetic_op,
          s.current_arithmetic_src
        }
      );
    }
  };

  template<> struct action < arith_mem_dst > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < arith_mem_op > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_op = parse_operator(in.string());
    }
  };

  template<> struct action < arith_mem_base > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_mem_base = parse_register_name(in.string());
    }
  };

  template<> struct action < arith_mem_offset > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      long long value = std::stoll(in.string());
      if (value % 8 != 0) {
        throw pegtl::parse_error("Memory offset must be a multiple of 8", in);
      }
      s.current_mem_offset = value;
    }
  };

  template<> struct action < Instruction_arith_mem_rule > {
    template< typename Input >
    static void apply( const Input& in, ParserState &s){
      Program &p = s.program;
      assert(!p.functions.empty());
      p.functions.back().instructions.push_back(
        ArithmeticWithMemory{
          s.current_arithmetic_dst,
          s.current_arithmetic_op,
          MemoryReference{
            s.current_mem_base, s.current_mem_offset
          }
        }
      );
    }
  };

  template<> struct action < inc_reg >{
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < dec_reg >{
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_arithmetic_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < Instruction_inc_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      p.functions.back().instructions.push_back(
        Inc{s.current_arithmetic_dst}
      );
    }
  };

  template<> struct action < Instruction_dec_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      p.functions.back().instructions.push_back(
        Dec{s.current_arithmetic_dst}
      );
    }
  };

  template<> struct action < lea_dst > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_lea_dst = parse_register_name(in.string());
    }
  };

  template<> struct action < lea_base > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_lea_base = parse_register_name(in.string());
    }
  };

  template<> struct action < lea_index > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_lea_index = parse_register_name(in.string());
    }
  };

  template<> struct action < lea_scale > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      s.current_lea_scale = std::stoll(in.string());
    }
  };

  template<> struct action < Instruction_lea_rule > {
    template< typename Input >
    static void apply( const Input & in, ParserState & s){
      Program &p = s.program;
      p.functions.back().instructions.push_back(
        LEA{
          s.current_lea_dst,
          s.current_lea_base,
          s.current_lea_index,
          s.current_lea_scale
        }
      );
    }
  };

  Program parse_file (char *fileName){
    /* 
     * Check the grammar for some possible issues.
     */
    if (pegtl::analyze< grammar >() != 0){
      std::cerr << "There are problems with the grammar" << std::endl;
      exit(1);
    }

    /*
     * Parse.
     */
    file_input< > fileInput(fileName);
    ParserState state;
    parse< grammar, action >(fileInput, state);

    return state.program;
  }

}
