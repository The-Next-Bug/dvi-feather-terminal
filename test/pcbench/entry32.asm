; letni-pc's CPU benchmark (bd adn.13): the 32-bit part, flat at 20000h.
; With the timer's interrupt counted (the PICs as the BIOS left them:
; IRQ 0 is vector 8), it runs bench_run (work.c built -m32) between POST
; codes B3 and B4, writes its time in ticks and its checksum on the
; screen's eighth row. Then the memory (bd adn.30.3), between B5 and B6: 256 KB,
; far more than the RP2350's 16 KB cache, filled and copied 128 times (REP
; STOSD, REP MOVSD) and read a million times here and there; each one's
; ticks and a checksum on the ninth row. Then it sends BF and waits.
bits 32
section .text.entry
global _start32
extern bench_run, __bss_start, __bss_end
_start32:
	mov ax, 0x10
	mov ds, ax
	mov es, ax
	mov fs, ax
	mov gs, ax
	mov ss, ax
	mov esp, 0x90000
	cld
	mov edi, __bss_start
	mov ecx, __bss_end
	sub ecx, edi
	xor al, al
	rep stosb
	mov edi, idt ; every vector: an EOI; vector 8: the tick
	mov ecx, 256
.gate:
	mov eax, other
	mov [edi], ax
	mov word [edi + 2], 0x08
	mov word [edi + 4], 0x8e00
	shr eax, 16
	mov [edi + 6], ax
	add edi, 8
	loop .gate
	mov eax, tick
	mov [idt + 8 * 8], ax
	shr eax, 16
	mov [idt + 8 * 8 + 6], ax
	lidt [idtr]
	sti
	mov eax, [ticks]
	mov [t0], eax
	mov al, 0xb3
	out 0x80, al
	call bench_run
	mov [sum], eax
	mov al, 0xb4
	out 0x80, al
	mov edx, [ticks]
	sub edx, [t0]
	mov edi, 0xb8000 + 160 * 7
	mov esi, pm
	call puts
	mov eax, edx
	call hex
	mov esi, checksum
	call puts
	mov eax, [sum]
	call hex
	call memory
	mov al, 0xbf
	out 0x80, al
.wait:
	hlt
	jmp .wait

%define FROM 0x100000
%define TO 0x180000
%define WORDS 0x10000 ; 256 KB
%define TIMES 128
%define PIECE 0x100 ; words a REP: an emulator may take no interrupt inside one
memory:
	mov dword [screen], 0xb8000 + 160 * 8
	mov al, 0xb5
	out 0x80, al
	mov esi, fill
	call start
	mov ebp, TIMES
.fill:
	mov eax, ebp
	mov edi, FROM
.piece:
	mov ecx, PIECE
	rep stosd
	cmp edi, FROM + WORDS * 4
	jb .piece
	dec ebp
	jnz .fill
	call stop
	mov edi, FROM ; something to read
	mov ecx, WORDS
	mov eax, 1
.numbers:
	imul eax, eax, 1103515245
	add eax, 12345
	stosd
	loop .numbers
	mov esi, copy
	call start
	mov ebp, TIMES
.copy:
	mov esi, FROM
	mov edi, TO
.part:
	mov ecx, PIECE
	rep movsd
	cmp edi, TO + WORDS * 4
	jb .part
	dec ebp
	jnz .copy
	call stop
	mov esi, scattered
	call start
	mov ecx, 0x100000
	mov eax, 1
	xor ebx, ebx
.read:
	imul eax, eax, 1103515245
	add eax, 12345
	mov edx, eax
	shr edx, 16
	add ebx, [TO + edx * 4]
	dec ecx
	jnz .read
	mov [sum], ebx
	call stop
	mov al, 0xb6
	out 0x80, al
	mov edi, [screen]
	mov esi, checksum
	call puts
	mov eax, [sum]
	jmp hex

start: ; a measurement, its name at esi
	mov edi, [screen]
	call puts
	mov [screen], edi
	mov eax, [ticks]
	mov [t0], eax
	ret
stop:
	mov eax, [ticks]
	sub eax, [t0]
	mov edi, [screen]
	call hex
	mov [screen], edi
	ret

tick:
	push eax
	inc dword [ticks]
	mov al, 0x20
	out 0x20, al
	pop eax
	iret
other:
	push eax
	mov al, 0x20
	out 0xa0, al
	out 0x20, al
	pop eax
	iret

puts: ; esi to the screen at edi
	lodsb
	or al, al
	jz .done
	mov ah, 7
	stosw
	jmp puts
.done:
	ret

hex: ; eax in hex at edi
	mov ecx, 8
.digit:
	rol eax, 4
	push eax
	and al, 15
	add al, '0'
	cmp al, '9'
	jbe .out
	add al, 'A' - '9' - 1
.out:
	mov ah, 7
	stosw
	pop eax
	loop .digit
	ret

section .data
pm: db "32-bit protected mode: ticks ", 0
checksum: db " sum ", 0
fill: db "256 KB: fill ", 0
copy: db " copy ", 0
scattered: db " read ", 0
idtr: dw 256 * 8 - 1
	dd idt
ticks: dd 0
t0: dd 0
screen: dd 0
sum: dd 0
section .bss
alignb 8
idt: resb 256 * 8
