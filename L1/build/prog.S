.text
.globl go
go:
  pushq %rbx
  pushq %rbp
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  callq _testing
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %rbp
  popq %rbx
  retq

_testing:
  movq $5, %rdi
  movq $85, %rsi
  movq $_testing_myfunc_ret, -8(%rsp)
  call allocate
_testing_myfunc_ret:
  movq $5, 16(%rax)
  movq %rax, %rdi
  movq $_testing_rett, -8(%rsp)
  subq $8, %rsp
  jmp _printArray
_testing_rett:
  retq

_printArray:
  subq $24, %rsp
  movq %rdi, %rsi
  andq $1, %rsi
  cmpq $0, %rsi
  je _printArray_isarray
  jmp _printArray_notarray
_printArray_notarray:
  movq $0, %rax
  addq $24, %rsp
  retq
_printArray_isarray:
  movq $0, 16(%rsp)
  movq %rdi, 8(%rsp)
  movq 0(%rdi), %rdi
  movq %rdi, 0(%rsp)
_printArray_forloop:
  movq 0(%rsp), %rsi
  movq 16(%rsp), %rdi
  cmpq %rsi, %rdi
  jl _printArray_continue
  jmp _printArray_done
_printArray_continue:
  movq 8(%rsp), %rdi
  movq 16(%rsp), %rsi
  movq $_printArray_ret, -8(%rsp)
  subq $8, %rsp
  jmp _printArrayElement
_printArray_ret:
  movq 16(%rsp), %rdi
  incq %rdi
  movq %rdi, 16(%rsp)
  jmp _printArray_forloop
_printArray_done:
  movq $1, %rax
  addq $24, %rsp
  retq

_printArrayElement:
  subq $24, %rsp
  movq %rdi, 8(%rsp)
  movq %rsi, 16(%rsp)
  movq 16(%rsp), %rdi
  salq $1, %rdi
  addq $1, %rdi
  call print
  movq 16(%rsp), %rdi
  imulq $8, %rdi
  addq $8, %rdi
  salq $1, %rdi
  addq $1, %rdi
  movq %rdi, 0(%rsp)
  call print
  movq 0(%rsp), %rdi
  sarq $1, %rdi
  movq %rdi, 0(%rsp)
  movq 0(%rsp), %rsi
  movq 8(%rsp), %rdi
  addq %rsi, %rdi
  movq %rdi, 8(%rsp)
  movq 8(%rsp), %rdi
  movq 0(%rdi), %rdi
  movq %rdi, %rsi
  andq $1, %rsi
  movq %rdi, %rdi
  cmpq $0, %rsi
  je _printArrayElement_isarr
  jmp _printArrayElement_notarr
_printArrayElement_notarr:
  call print
  jmp _printArrayElement_fnc_ret
_printArrayElement_isarr:
  movq $_printArrayElement_fnc_ret, -8(%rsp)
  subq $8, %rsp
  jmp _printArray
_printArrayElement_fnc_ret:
  addq $24, %rsp
  retq

