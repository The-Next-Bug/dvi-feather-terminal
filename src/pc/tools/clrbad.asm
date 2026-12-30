; CLRBAD.COM, on letni-pc's TOOLS disk: clears the "bad" marks in a drive's FAT, which ScanDisk sets and
; never takes back. CLRBAD C: counts them, CLRBAD C: /W clears them. Only the
; marks change. MS-DOS 4 and later, FAT12 and FAT16; not under Windows.
; The FAT is read and written with INT 25h and 26h, its place is DOS's own
; (INT 21h AH=32h). A file that leads into a marked cluster stops it: that is
; for ScanDisk to mend first.

	org 100h
	cpu 386
	cld
	mov si, 81h		; the drive, then /W
.arg:
	lodsb
	cmp al, 13
	je .parsed
	cmp al, ' '
	jbe .arg
	cmp al, '/'
	je .switch
	and al, 0dfh
	cmp al, 'A'
	jb usage
	cmp al, 'Z'
	ja usage
	sub al, 'A'
	cmp byte [drive], 0ffh
	jne usage
	mov [drive], al
	lodsb
	cmp al, ':'
	jne usage
	jmp .arg
.switch:
	lodsb
	and al, 0dfh
	cmp al, 'W'
	jne usage
	mov byte [write], 1
	jmp .arg
.parsed:
	cmp byte [drive], 0ffh
	je usage

	mov ax, 3000h
	int 21h
	cmp al, 4
	mov dx, old_dos
	jb fail
	mov ax, 1600h		; Windows in 386 enhanced mode
	int 2fh
	test al, 7fh
	mov dx, windows
	jnz fail

	mov ah, 0dh		; what DOS still holds goes to the disk first
	int 21h
	push ds
	mov dl, [drive]
	inc dl
	mov ah, 32h
	int 21h
	mov cx, ds
	pop ds
	cmp al, 0
	mov dx, no_drive
	jne fail
	mov [dpb], bx
	mov [dpb + 2], cx
	mov es, cx
	mov dx, unknown
	cmp word [es:bx + 2], 512
	jne fail
	mov al, [es:bx + 8]
	mov [fats], al
	mov ax, [es:bx + 6]
	mov [first], ax
	mov ax, [es:bx + 0fh]	; 0: FAT32
	mov [size], ax
	or ax, ax
	jz fail
	mov ax, [es:bx + 0dh]	; the highest cluster
	mov [last], ax
	mov byte [fat12], 0
	cmp ax, 0ff6h
	ja .fat16
	mov byte [fat12], 1
.fat16:
	push ds
	pop es

	mov ax, cs		; 64 KB behind the program: a table of a bit
	add ah, 10h		; a cluster (8 KB) and the FAT's sectors
	mov [table], ax
	add ax, 200h
	mov [buffer], ax
	add ax, 200h
	cmp ax, [2]
	mov dx, no_memory
	ja fail
	mov es, [table]
	xor di, di
	xor ax, ax
	mov cx, 4096
	rep stosw

	mov bp, mark		; which are marked, in any copy
	call each
	mov bp, follow		; and whether a file leads there
	call each
	mov ax, [count]
	call number
	mov dx, marked
	call print
	cmp word [count], 0
	je done
	cmp byte [linked], 0
	mov dx, in_file
	jne fail
	cmp byte [write], 0
	mov dx, how
	je say

	mov bp, clear
	mov byte [store], 1
	call each
	mov ah, 0dh
	int 21h
	les bx, [dpb]		; DOS is to look at the drive anew
	mov byte [es:bx + 18h], 0ffh
	mov word [es:bx + 1fh], 0ffffh
	mov dx, cleared
say:
	call print
done:
	mov ax, 4c00h
	int 21h
usage:
	mov dx, help
fail:
	call print
	mov ax, 4c01h
	int 21h

print:
	mov ah, 9
	int 21h
	ret

number:				; AX in decimal
	mov bx, 10
	xor cx, cx
.digit:
	xor dx, dx
	div bx
	push dx
	inc cx
	or ax, ax
	jnz .digit
.show:
	pop dx
	add dl, '0'
	mov ah, 2
	int 21h
	loop .show
	ret

; Call BP for each cluster of each copy of the FAT: BX the cluster, AX its
; entry, which it returns, changed or not. Then with [store] what has changed
; is written. A piece is 12 sectors, all of a FAT12.
each:
	mov ax, [first]
	mov [sector], ax
	mov al, [fats]
	mov [copy], al
.copy:
	mov ax, [size]
	mov [left], ax
	mov ax, [sector]
	mov [next], ax
	mov word [cluster], 0
.piece:
	mov ax, [left]
	cmp ax, 12
	jbe .fits
	mov ax, 12
.fits:
	mov [packet + 4], ax
	mov ax, [next]
	mov [packet], ax
	mov ax, [buffer]
	mov [packet + 8], ax
	mov byte [changed], 0
	mov al, 25h
	call disk
	mov es, [buffer]
	xor si, si
.entry:
	mov bx, [cluster]
	cmp bx, [last]
	ja .end
	cmp byte [fat12], 0
	jne .three
	mov ax, [packet + 4]
	xchg ah, al
	shl ax, 1		; x 512
	cmp si, ax
	jae .end
	mov ax, [es:si]
	mov dx, ax
	call visit
	cmp ax, dx
	je .same
	mov [es:si], ax
	mov byte [changed], 1
.same:
	add si, 2
	jmp .on
.three:				; FAT12: 1.5 bytes each
	mov si, bx
	shr si, 1
	add si, bx
	mov ax, [es:si]
	test bl, 1
	jz .even
	shr ax, 4
.even:
	and ah, 0fh
	cmp ax, 0ff7h		; as FAT16 has it
	jne .is
	mov ah, 0ffh
.is:
	mov dx, ax
	call visit
	cmp ax, dx
	je .on
	mov byte [changed], 1	; only ever to 0
	mov ax, 0f000h
	test bl, 1
	jz .keep
	mov ax, 000fh
.keep:
	and [es:si], ax
.on:
	inc word [cluster]
	jnz .entry
.end:
	mov al, [store]
	and al, [changed]
	jz .kept
	mov al, 26h
	call disk
.kept:
	mov ax, [packet + 4]
	add [next], ax
	sub [left], ax
	jnz .piece
	mov ax, [size]
	add [sector], ax
	dec byte [copy]
	jnz .copy
	ret

visit:
	cmp bx, 2
	jb .none
	jmp bp
.none:
	ret

mark:
	cmp ax, 0fff7h
	jne .no
	push es
	push ax
	push bx
	mov es, [table]
	mov cx, bx
	and cx, 15
	shr bx, 4
	shl bx, 1
	mov ax, 1
	shl ax, cl
	test [es:bx], ax	; in the other copy already?
	jnz .had
	or [es:bx], ax
	inc word [count]
.had:
	pop bx
	pop ax
	pop es
.no:
	ret

follow:
	cmp ax, 2
	jb .no
	cmp ax, [last]
	ja .no
	push es
	push ax
	push bx
	mov es, [table]
	mov cx, ax
	and cx, 15
	mov bx, ax
	shr bx, 4
	shl bx, 1
	mov ax, [es:bx]
	shr ax, cl
	test al, 1
	pop bx
	pop ax
	pop es
	jz .no
	mov byte [linked], 1
.no:
	ret

clear:
	cmp ax, 0fff7h
	jne .no
	xor ax, ax
.no:
	ret

disk:				; INT 25h or 26h (AL) with the packet
	mov [.int + 1], al
	jmp short .go		; the changed byte is fetched anew
.go:
	pusha
	push es
	push ds
	mov al, [drive]
	mov bx, packet
	mov cx, 0ffffh
	xor dx, dx
.int:
	int 25h
	pop dx			; the flags it leaves on the stack
	pop ds
	pop es
	popa			; (the flags stay)
	jc .bad
	ret
.bad:
	mov dx, disk_error
	jmp fail

help:		db 'Clears the bad-cluster marks of a drive (FAT12, FAT16).', 13, 10
		db '  CLRBAD C:      count them', 13, 10
		db '  CLRBAD C: /W   clear them', 13, 10, '$'
old_dos:	db 'It needs DOS 4 or later.', 13, 10, '$'
windows:	db 'Not under Windows: leave it first.', 13, 10, '$'
no_drive:	db 'There is no such drive, or no disk in it.', 13, 10, '$'
unknown:	db 'Not a FAT12 or FAT16 drive.', 13, 10, '$'
no_memory:	db 'Not enough memory.', 13, 10, '$'
disk_error:	db 'The FAT could not be read or written.', 13, 10, '$'
marked:		db ' clusters are marked bad.', 13, 10, '$'
in_file:	db 'A file leads into one: run SCANDISK first. Nothing changed.', 13, 10, '$'
how:		db 'Nothing changed. Add /W to clear the marks.', 13, 10, '$'
cleared:	db 'Cleared. Restart the PC now (Ctrl+Alt+Del).', 13, 10, '$'

drive:		db 0ffh
write:		db 0
store:		db 0
linked:		db 0
count:		dw 0
packet:		dd 0		; first sector
		dw 0		; how many
		dw 0, 0		; to or from

section .bss
dpb:		resw 2
fats:		resb 1
fat12:		resb 1
copy:		resb 1
changed:	resb 1
first:		resw 1
size:		resw 1
last:		resw 1
sector:		resw 1
next:		resw 1
left:		resw 1
cluster:	resw 1
table:		resw 1
buffer:		resw 1
