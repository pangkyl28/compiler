.text
.globl go
go:
  pushq %rbx
  pushq %rbp
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  callq _main
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %rbp
  popq %rbx
  retq

_main:
_main_call_label0:
  movq $_main_myOtherF, %rdi
  retq

_myOtherF:
  retq

