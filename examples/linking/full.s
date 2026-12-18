.intel_syntax noprefix
.section .rodata
.balign 16
table:
    .long 5, 21, 2, 77

.text
.balign 16
.globl add_external
.type add_external, @function
add_external:
    mov eax, edi
    and esi, 3
    # Reserve eight bytes for the address of the same table as in table.c.
    movabs rcx, offset table
    add eax, dword ptr [rcx + 4*rsi]
    ret
.size add_external, .-add_external
.section .note.GNU-stack,"",@progbits
