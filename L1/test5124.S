.text
.globl go
go:
  pushq %rbx
  pushq %rbp
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  callq _myTest3
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %rbp
  popq %rbx
  retq

_myTest3:
  subq $40, %rsp
  movq $5, 0(%rsp)
  movq $10, 8(%rsp)
  movq $15, 16(%rsp)
  movq $5, %rdi
  movq $3, %rsi
  movq %rdi, 24(%rsp)
  movq $20, 32(%rsp)
  movq $_myTest3_retMyTest3, -8(%rsp)
  subq $8, %rsp
  jmp _myTest3Helper
_myTest3_retMyTest3:
  cmpq $0, %rax
  je _myTest3_elseCase
  movq $_myTest3_retFun, %rax
  jmp _myTest3_endIf
_myTest3_elseCase:
  movq $_altRetFun, %rax
_myTest3_endIf:
  movq 0(%rsp), %rdi
  addq 8(%rsp), %rdi
  subq 16(%rsp), %rdi
  addq 32(%rsp), %rdi
  movq $_myTest3_retPos, -8(%rsp)
  subq $8, %rsp
  jmp *%rax
_myTest3_retPos:
  salq $1, %rax
  addq $1, %rax
  movq %rax, %rdi
  call print
  addq $40, %rsp
  retq

_myTest3Helper:
  cmpq %rsi, %rdi
  setl %al
  movzbq %al, %rax
  retq

_retFun:
  addq $10, %rdi
  movq %rdi, %rax
  retq

_altRetFun:
  subq $10, %rdi
  movq %rdi, %rax
  retq

