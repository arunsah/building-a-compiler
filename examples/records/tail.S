# Call rotate_bytes with a guarded result buffer supplied by C in rdi.
# Byte 17 belongs to the caller. The hidden pointer must come back in rax.
.text
.globl guarded
guarded:
    sub $24, %rsp
    movabs $0x0807060504030201, %rax
    mov %rax, 0(%rsp)
    movabs $0x100f0e0d0c0b0a09, %rax
    mov %rax, 8(%rsp)
    movq $17, 16(%rsp)
    mov $25, %esi
    call rotate_bytes
    add $24, %rsp
    ret
.section .note.GNU-stack,"",@progbits
