; letni-pc's CPU benchmark (bd adn.13): the 16-bit part, at 1000:0000.
; It runs bench_run (work.c built -m16) in real mode between POST codes
; B1 and B2, prints its time in BIOS ticks and its checksum, and goes on
; to the 32-bit part in protected mode (flat, at 20000h).
bits 16
section .text.entry
global _start16
extern bench_run, __bss_start, __bss_end
_start16:
	cli
	mov ax, cs
	mov ds, ax
	mov es, ax
	mov ss, ax
	mov esp, 0xfff0
	sti
	cld
	mov di, __bss_start
	mov cx, __bss_end
	sub cx, di
	xor al, al
	rep stosb
	mov si, title
	call puts
	call ticks
	mov [t0], eax
	mov al, 0xb1
	out 0x80, al
	call dword bench_run
	mov [sum], eax
	mov al, 0xb2
	out 0x80, al
	call ticks
	sub eax, [t0]
	push dword [sum]
	push eax
	mov si, real_mode
	call puts
	pop eax
	call hex
	mov si, checksum
	call puts
	pop eax
	call hex
	mov si, crlf
	call puts
	cli
	lgdt [gdtr]
	mov eax, cr0
	or al, 1
	mov cr0, eax
	jmp dword 0x08:0x20000

ticks: ; the BIOS's tick count (18.2 a second)
	push ds
	xor ax, ax
	mov ds, ax
	mov eax, [0x46c]
	pop ds
	ret

puts:
	lodsb
	or al, al
	jz .done
	mov ah, 0x0e
	mov bx, 7
	int 0x10
	jmp puts
.done:
	ret

hex: ; eax in hex
	mov cx, 8
.digit:
	rol eax, 4
	push eax
	and al, 15
	add al, '0'
	cmp al, '9'
	jbe .out
	add al, 'A' - '9' - 1
.out:
	mov ah, 0x0e
	mov bx, 7
	int 0x10
	pop eax
	loop .digit
	ret

section .data
title: db "letni-pc CPU benchmark", 13, 10, 0
real_mode: db "16-bit real mode: ticks ", 0
checksum: db " sum ", 0
crlf: db 13, 10, 0
align 8
gdt: dq 0
	dq 0x00cf9a000000ffff ; 08: code, flat, 32-bit
	dq 0x00cf92000000ffff ; 10: data, flat
gdtr: dw 23
	dd gdt + 0x10000
t0: dd 0
sum: dd 0
