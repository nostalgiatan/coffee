# Multiboot 1 with explicit load addresses for a flat image.
.section .boot,"ax"
.code32
header:
    .long 0x1badb002, 0x10000, -(0x1badb002 + 0x10000)
    .long header, header, image_end, stack_top, start32

start32:
    cli
    cld
    mov %eax, %edi              # Preserve the loader's magic.
    lgdt gdt_ptr
    mov $0x20, %eax             # CR4.PAE
    mov %eax, %cr4
    mov $pml4, %eax
    mov %eax, %cr3
    mov $0xc0000080, %ecx       # EFER.LME
    rdmsr
    or $0x100, %eax
    wrmsr
    mov %cr0, %eax
    or $0x80000000, %eax        # CR0.PG
    mov %eax, %cr0
    ljmp $8, $start64

.balign 8
gdt:
    .quad 0, 0x00af9a000000ffff, 0x00cf92000000ffff
gdt_ptr:
    .word gdt_ptr - gdt - 1
    .long gdt

.code64
start64:
    mov $16, %eax
    mov %ax, %ss
    mov %ax, %ds
    mov %ax, %es
    mov $stack_top, %esp
    mov $0x3fb, %dx             # COM1: 8N1, divisor latch off.
    mov $3, %al
    out %al, %dx
    mov %edi, %edi              # Zero-extend the 32-bit Multiboot value.
    movabs $0x0000000600000007, %rsi
    call bare_main
    outl %eax, $0xf4            # isa-debug-exit consumes Coffee's result.
1:  hlt
    jmp 1b

.global serial_byte
serial_byte:
    mov $0x3fd, %dx
1:  in %dx, %al
    test $0x20, %al             # Wait for the transmit register to empty.
    jz 1b
    mov $0x3f8, %dx
    mov %dil, %al
    out %al, %dx
    ret
