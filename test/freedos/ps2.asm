; PS2.COM for test_pc's test_mouse_packets (bd adn.7): the PS/2 mouse's own
; packets, taken from the keyboard controller at interrupt 12 as Windows'
; driver does, with the wheel (an IntelliMouse: 200, 100 and 80 samples a
; second set in turn, then four bytes a packet; the BIOS's own handler
; knows three only). The BIOS (INT 15h C2h) sets the mouse up. Added up at
; 0:4F0h until Enter is pressed:
;
;   4F0 packets                       4F8 X
;   4F2 those out of step (bit 3 of   4FA Y (up is positive)
;       the first byte is always 1)   4FC changes of the buttons
;   4F4 the buttons held              4FE the wheel
;   4F6 the mouse's type (3: a wheel)

	org 100h
	xor ax, ax
	mov es, ax
	mov di, 4f0h
	mov cx, 8
	cld
	rep stosw
	mov ax, 0c205h		; reset, three bytes a packet
	mov bh, 3
	int 15h
	jc fail
	mov ax, 0c202h
	mov bh, 6		; 200 a second
	int 15h
	mov ax, 0c202h
	mov bh, 5		; 100
	int 15h
	mov ax, 0c202h
	mov bh, 4		; 80
	int 15h
	mov ax, 0c204h		; its type
	int 15h
	jc fail
	mov [es:4f6h], bh
	mov ax, 0c202h
	mov bh, 2		; 40 a second, as Windows 3.1 asks for
	int 15h
	push cs
	pop es
	mov bx, nothing
	mov ax, 0c207h		; the BIOS turns the mouse on only with a handler
	int 15h
	jc fail
	mov ax, 0c200h
	mov bh, 1
	int 15h
	jc fail
	mov ax, 3574h		; interrupt 12 is INT 74h
	int 21h
	mov [old], bx
	mov [old+2], es
	mov dx, irq12
	mov ax, 2574h
	int 21h
	mov dx, hello
	call say
again:	xor ah, ah
	int 16h
	cmp al, 13
	jne again
	push ds
	lds dx, [old]
	mov ax, 2574h
	int 21h
	pop ds
	mov ax, 0c200h		; off
	mov bh, 0
	int 15h
	mov dx, bye
	jmp done
fail:	mov dx, failed
done:	call say
	mov ax, 4c00h
	int 21h
say:	mov ah, 9
	int 21h
	ret
nothing:
	retf

; A byte of a packet, taken after a while, as by a driver under Windows (a
; key may come before it is). Whose it is, port 64h could tell; it is not asked:
; interrupt 12 says that it is the mouse's.
irq12:	push ax
	push bx
	push ds
	push es
	push cs
	pop ds
	xor ax, ax
	mov es, ax
	push cx
	mov cx, 3000		; more than the machine runs between looks at its devices
	loop $
	pop cx
	in al, 60h
	mov bx, [count]
	mov [bytes+bx], al
	inc bx
	and bx, 3
	mov [count], bx
	jnz .end
	inc word [es:4f0h]
	mov al, [bytes]
	xor ah, ah
	test al, 8
	jnz .step
	inc word [es:4f2h]
.step:	and al, 7
	cmp ax, [es:4f4h]
	je .same
	inc word [es:4fch]
	mov [es:4f4h], ax
.same:	mov al, [bytes+1]
	cbw
	add [es:4f8h], ax
	mov al, [bytes+2]
	cbw
	add [es:4fah], ax
	mov al, [bytes+3]
	cbw
	add [es:4feh], ax
.end:	mov al, 20h
	out 0a0h, al
	out 20h, al
	pop es
	pop ds
	pop bx
	pop ax
	iret

old:	dw 0, 0
count:	dw 0
bytes:	db 0, 0, 0, 0
hello:	db "Packets", 13, 10, "$"
bye:	db "Bye", 13, 10, "$"
failed:	db "No mouse", 13, 10, "$"
