.intel_syntax noprefix
.text
.global clobber

# The caller must tolerate changes to every caller-saved integer register.
clobber:
    mov edi, 91
    mov esi, 92
    mov edx, 93
    mov ecx, 94
    mov r8d, 95
    mov r9d, 96
    mov r10d, 97
    mov r11d, 98
    mov eax, 23
    ret

.section .note.GNU-stack,"",@progbits
