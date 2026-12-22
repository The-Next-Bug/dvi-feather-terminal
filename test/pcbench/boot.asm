; letni-pc's CPU benchmark (bd adn.13): the boot sector. It reads the
; 16-bit part (LBA 1-64) to 1000:0000 and the 32-bit part (LBA 65-128)
; to 2000:0000 with the BIOS's extended reads, and jumps to the first.
bits 16
org 0x7c00
	cli
	xor ax, ax
	mov ds, ax
	mov ss, ax
	mov sp, 0x7c00
	sti
	mov [drive], dl
	mov si, dap16
	call read
	mov si, dap32
	call read
	jmp 0x1000:0
read:
	mov ah, 0x42
	mov dl, [drive]
	int 0x13
	jc .fail
	ret
.fail:
	mov si, failed
.next:
	lodsb
	or al, al
	jz .stop
	mov ah, 0x0e
	int 0x10
	jmp .next
.stop:
	hlt
	jmp .stop
drive: db 0
failed: db "BENCH: cannot read the disk", 0
dap16: db 16, 0
	dw 64, 0, 0x1000
	dq 1
dap32: db 16, 0
	dw 64, 0, 0x2000
	dq 65
	times 510 - ($ - $$) db 0
	dw 0xaa55
