; letni-pc's video tests (bd adn.18): the boot sector. It reads the
; program (LBA 1-64) to 1000:0000 with the BIOS's extended reads and jumps
; to it.
bits 16
org 0x7c00
	cli
	xor ax, ax
	mov ds, ax
	mov ss, ax
	mov sp, 0x7c00
	sti
	mov si, dap
	mov ah, 0x42
	int 0x13
	jc .fail
	jmp 0x1000:0
.fail:
	mov si, failed
.next:
	lodsb
	or al, al
	jz .stop
	mov ah, 0x0e
	mov bx, 7
	int 0x10
	jmp .next
.stop:
	hlt
	jmp .stop
failed: db "VIDTEST: cannot read the disk", 0
dap: db 16, 0
	dw 64, 0, 0x1000
	dq 1
	times 510 - ($ - $$) db 0
	dw 0xaa55
