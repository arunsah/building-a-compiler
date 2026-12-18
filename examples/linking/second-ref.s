# A second object refers to adjust through the same GOT slot as indirect.o.
.text
.globl another
another:
    subq $8, %rsp
    call *adjust@GOTPCREL(%rip)
    addq $8, %rsp
    ret
.section .note.GNU-stack,"",@progbits
