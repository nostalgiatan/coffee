; Win64 function pointer probe. Preserve the caller's own registers even
; when the tested code breaks its contract. Bits 0..1 are RSI and RDI,
; bits 2..11 are the full 128-bit XMM6..XMM15 values.
option casemap:none
.code

; A deliberately incorrect callee checks the detector itself.
clobber PROC
    xor esi, esi
    pxor xmm8, xmm8
    ret
clobber ENDP

probe PROC FRAME
    push rsi
    .pushreg rsi
    push rdi
    .pushreg rdi
    ; Shadow space, four stack arguments, ten XMM slots and 8 bytes of padding.
    sub rsp, 232
    .allocstack 232
    pos = 64
    IRP reg, <xmm6,xmm7,xmm8,xmm9,xmm10,xmm11,xmm12,xmm13,xmm14,xmm15>
        movdqu xmmword ptr [rsp+pos], reg
        .savexmm128 reg, pos
        pos = pos + 16
    ENDM
    .endprolog
    mov rax, rcx
    mov rsi, 111
    mov rdi, 222
    IRP reg, <xmm6,xmm7,xmm8,xmm9,xmm10,xmm11,xmm12,xmm13,xmm14,xmm15>
        pcmpeqd reg, reg
    ENDM
    ; A nonzero token tests the public scope call with four arguments.
    test rdx, rdx
    jz direct
    mov rcx, rdx
    mov rdx, r8
    mov r8, 4
    jmp invoke_entry
direct:
    mov ecx, 1
    mov edx, 2
    mov r8d, 3
    mov r9d, 4
    mov qword ptr [rsp+32], 5
    mov qword ptr [rsp+40], 6
    mov qword ptr [rsp+48], 7
    mov qword ptr [rsp+56], 8
    cvtsi2sd xmm0, ecx
    cvtsi2sd xmm1, edx
    cvtsi2sd xmm2, r8d
    cvtsi2sd xmm3, r9d
invoke_entry:
    call rax
    xor eax, eax
    cmp rsi, 111
    setne al
    xor edx, edx
    cmp rdi, 222
    setne dl
    lea eax, [rax+rdx*2]
    pos = 64
    flagbit = 2
    IRP reg, <xmm6,xmm7,xmm8,xmm9,xmm10,xmm11,xmm12,xmm13,xmm14,xmm15>
        pcmpeqd xmm0, xmm0
        pcmpeqb xmm0, reg
        pmovmskb ecx, xmm0
        cmp ecx, 65535
        setne dl
        movzx edx, dl
        shl edx, flagbit
        or eax, edx
        movdqu reg, xmmword ptr [rsp+pos]
        pos = pos + 16
        flagbit = flagbit + 1
    ENDM
    add rsp, 232
    pop rdi
    pop rsi
    ret
probe ENDP
END
