; letni-pc's video tests (bd adn.18): the entry, at 1000:0000. One segment
; for code, data and stack, as video.c (gcc -m16) wants.
bits 16
section .text.entry
global _start
extern video_main, __bss_start, __bss_end
_start:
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
	call dword video_main
.stop:
	hlt
	jmp .stop
