; MOUSE.COM for test_pc's test_mouse (bd adn.7): what the mouse driver says
; (INT 33h), kept at 0:4F0h, the BIOS data area's bytes for programs, until
; Enter is pressed:
;
;   4F0 FFFFh if there is a driver    4F8 the motion across, added up
;   4F2 the buttons held              4FA the motion down
;   4F4 the pointer's x               4FC, 4FD (bytes) the left button's
;   4F6 the pointer's y                   presses and releases
;                                     4FE the wheel, added up

	org 100h
	xor ax, ax
	mov es, ax
	mov di, 4f0h
	mov cx, 8
	cld
	rep stosw
	int 33h			; reset: AX 0 still
	mov [es:4f0h], ax
	mov ah, 9
	mov dx, hello
	int 21h
again:	hlt			; until the mouse, the timer or a key
	mov ax, 3		; buttons and place; BH: the wheel's turns
	int 33h
	mov [es:4f4h], cx
	mov [es:4f6h], dx
	mov al, bh
	cbw
	add [es:4feh], ax
	xor bh, bh
	mov [es:4f2h], bx
	mov ax, 0bh		; the motion since the last call
	int 33h
	add [es:4f8h], cx
	add [es:4fah], dx
	mov ax, 5		; the left button's presses
	xor bx, bx
	int 33h
	add [es:4fch], bl
	mov ax, 6		; and releases
	xor bx, bx
	int 33h
	add [es:4fdh], bl
	mov ah, 1
	int 16h
	jz again
	xor ah, ah
	int 16h
	cmp al, 13
	jne again
	mov ah, 9
	mov dx, bye
	int 21h
	mov ax, 4c00h
	int 21h

hello:	db "Mouse test", 13, 10, "$"
bye:	db "Bye", 13, 10, "$"
