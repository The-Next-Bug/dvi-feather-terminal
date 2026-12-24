; FMTEST.COM for letni-pc's DOSTEST.IMG (bd adn.6.4): a test piece of our own
; for the AdLib's FM chip at 388h, to compare by ear with a recording: five
; voices, each a scale and a chord of three notes, some 3.5 s a voice, then the
; rhythm mode's drums one by one. Each is named as it plays; Esc ends it.
; Its time is the BIOS's (INT 15h AH=86h: an AT).

	org 100h
	cld
	mov dx, hello
	call print
	call detect
	jnc .there
	mov dx, nothing
	call print
	mov ax, 4c01h
	int 21h
.there:
	call silence
	mov si, voices
.voice:
	mov dx, [si]
	or dx, dx
	jz drums
	call print
	add si, 2
	xor bl, bl
.channel:			; the same voice for channels 0 to 2
	call load_voice
	inc bl
	cmp bl, 3
	jb .channel
	mov dh, [si + 11]	; notes higher by so many places of the table
	add si, 12

	mov di, scale
.note:
	mov al, [di]
	add al, dh
	xor bl, bl
	call note_on
	mov cx, 200
	call wait_ms
	call note_off
	mov cx, 50
	call wait_ms
	inc di
	cmp di, scale.end
	jb .note

	xor bl, bl		; the chord
	xor di, di
.chord:
	mov al, [chord + di]
	call note_on
	inc di
	inc bl
	cmp bl, 3
	jb .chord
	mov cx, 900
	call wait_ms
	xor bl, bl
.let_go:
	call note_off
	inc bl
	cmp bl, 3
	jb .let_go
	mov cx, 600
	call wait_ms
	jmp .voice

; The drums: channels 6 to 8, each struck four times.
drums:
	mov si, drum_regs
.reg:
	lodsw
	or al, al
	jz .strike
	call opl
	jmp .reg
.strike:
	mov si, drum_list
.drum:
	mov dx, [si]
	or dx, dx
	jz done
	call print
	mov di, 4
.hit:
	mov al, 0bdh
	mov ah, [si + 2]
	call opl
	mov cx, 100
	call wait_ms
	mov ax, 20bdh
	call opl
	mov cx, 200
	call wait_ms
	dec di
	jnz .hit
	add si, 3
	jmp .drum

done:
	mov dx, finished
	call print
quit:
	call silence
	mov ax, 4c00h
	int 21h

; Carry: no FM chip. Its first timer must run over, as programs look for it.
detect:
	mov ax, 6004h
	call opl
	mov ax, 8004h
	call opl
	mov dx, 388h
	in al, dx
	mov bl, al
	mov ax, 0ff02h
	call opl
	mov ax, 2104h
	call opl
	mov cx, 2
	call wait_ms
	mov dx, 388h
	in al, dx
	mov bh, al
	mov ax, 6004h
	call opl
	mov ax, 8004h
	call opl
	and bx, 0e0e0h
	cmp bx, 0c000h
	jne .none
	clc
	ret
.none:
	stc
	ret

; Every register 0, then the waveforms let.
silence:
	mov ax, 0001h
.next:
	call opl
	inc al
	cmp al, 0f6h
	jb .next
	mov ax, 2001h
	jmp opl

; The voice at si for channel bl.
load_voice:
	push si
	mov di, voice_regs
	mov cx, 10
.reg:
	mov al, [di]
	add al, bl
	mov ah, [si]
	call opl
	inc di
	inc si
	loop .reg
	mov al, 0c0h
	add al, bl
	mov ah, [si]
	call opl
	pop si
	ret

; Note al (its place in the table) on channel bl.
note_on:
	push si
	xor ah, ah
	mov si, ax
	shl si, 1
	mov cx, [notes + si]
	mov al, 0a0h
	add al, bl
	mov ah, cl
	call opl
	xor bh, bh
	mov [high_byte + bx], ch
	mov al, 0b0h
	add al, bl
	mov ah, ch
	or ah, 20h
	call opl
	pop si
	ret

; Channel bl's key up, its pitch kept.
note_off:
	xor bh, bh
	mov ah, [high_byte + bx]
	mov al, 0b0h
	add al, bl
	jmp opl

; Register al = ah, with the waits an AdLib needs.
opl:
	push ax
	push cx
	push dx
	mov dx, 388h
	out dx, al
	mov cx, 6
.address:
	in al, dx
	loop .address
	inc dx
	mov al, ah
	out dx, al
	dec dx
	mov cx, 35
.data:
	in al, dx
	loop .data
	pop dx
	pop cx
	pop ax
	ret

; cx ms; Esc ends the program.
wait_ms:
	push ax
	push dx
	mov ax, 1000
	mul cx
	mov cx, dx
	mov dx, ax
	mov ah, 86h
	int 15h
	mov ah, 1
	int 16h
	jz .none
	xor ah, ah
	int 16h
	cmp al, 27
	je quit
.none:
	pop dx
	pop ax
	ret

print:
	mov ah, 9
	int 21h
	ret

hello	db "FMTEST: letni-pc's test piece for the AdLib's FM chip. Esc ends it.", 13, 10, 13, 10, "$"
nothing	db "No FM chip at 388h. In set-up's Machine tab: Sound card.", 13, 10, "$"
finished db 13, 10, "The end.", 13, 10, "$"

; The registers of channel 0's two operators, a voice's bytes in this order,
; then C0h (feedback and connection) and the shift of its notes.
voice_regs db 20h, 23h, 40h, 43h, 60h, 63h, 80h, 83h, 0e0h, 0e3h
voices:
	dw name1
	db 21h, 21h, 3fh, 04h, 0f0h, 0f4h, 0fh, 26h, 0, 0, 0, 0
	dw name2
	db 21h, 21h, 16h, 04h, 0f2h, 0f3h, 46h, 36h, 0, 0, 0ah, 0
	dw name3
	db 07h, 01h, 1ch, 04h, 0f3h, 0f3h, 23h, 34h, 0, 0, 0, 5
	dw name4
	db 22h, 21h, 10h, 0ah, 0f0h, 0f0h, 07h, 07h, 0, 0, 1, 0
	dw name5
	db 61h, 61h, 1ah, 06h, 62h, 54h, 25h, 25h, 0, 1, 4, 0
	dw 0
name1	db "  a plain sine", 13, 10, "$"
name2	db "  bright: feedback", 13, 10, "$"
name3	db "  a bell, an octave higher", 13, 10, "$"
name4	db "  an organ: both operators heard", 13, 10, "$"
name5	db "  slow strings with vibrato", 13, 10, "$"

; Block and F-number of C4 D4 E4 G4 A4, then an octave higher, C6.
notes	dw 0eb2h, 0f06h, 0f65h, 1205h, 1244h, 12b2h, 1306h, 1365h, 1605h, 1644h, 16b2h
scale	db 0, 1, 2, 3, 4, 5, 4, 2
.end:
chord	db 0, 2, 3

drum_regs:			; register, value
	db 30h, 01h, 33h, 01h, 50h, 10h, 53h, 00h, 70h, 0f6h, 73h, 0f6h, 90h, 48h, 93h, 48h	; bass drum
	db 31h, 01h, 34h, 01h, 51h, 04h, 54h, 04h, 71h, 0f8h, 74h, 0f7h, 91h, 78h, 94h, 68h	; hi-hat, snare
	db 32h, 05h, 35h, 01h, 52h, 04h, 55h, 04h, 72h, 0f6h, 75h, 0f5h, 92h, 58h, 95h, 46h	; tom-tom, cymbal
	db 0c6h, 04h, 0a6h, 40h, 0b6h, 0ah, 0a7h, 00h, 0b7h, 0eh, 0a8h, 0c0h, 0b8h, 0ah
	db 0bdh, 20h, 0, 0
drum_list:
	dw drum1
	db 30h
	dw drum2
	db 28h
	dw drum3
	db 24h
	dw drum4
	db 22h
	dw drum5
	db 21h
	dw 0
drum1	db "  bass drum", 13, 10, "$"
drum2	db "  snare drum", 13, 10, "$"
drum3	db "  tom-tom", 13, 10, "$"
drum4	db "  cymbal", 13, 10, "$"
drum5	db "  hi-hat", 13, 10, "$"

high_byte times 3 db 0
