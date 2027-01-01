; Starts LDOS 5.3.1 or LS-DOS 6.3.1 from hard disk 0 (bd k3o.20.5): what their
; own boot sectors do, which only know a floppy disk, and the driver put where
; HD/DCT would have it. The hard disk is then drive 0, the floppy drive 0 is
; drive 4, and the other hard disks are 5 to 7. hdboot1.asm fetches it.
;
; What a start from a hard disk has to change in the two systems was learned
; from FreHD's ldos531.asm and ldos631.asm (Frederic Vecoven, GPL-3.0:
; docs/licenses/FreHD-GPL-3.0.txt) and LS-DOS's source (lib/lsdos-src): none
; of FreHD's code is here. For tools/mras.py and boot_gen.py.
;
BOOT	EQU	4300H		; Both systems' boot sector
BUF	EQU	7800H		; A page
DCT3	EQU	4700H		; LDOS's drive tables
HIGH3	EQU	4411H
PHIGH3	EQU	4415H
DIRCYL	EQU	4B64H		; LDOS: D, the directory's cylinder
DCT6	EQU	0470H		; LS-DOS's
DVRHI6	EQU	0206H		; Where its low drivers go on
CRTC6	EQU	02DDH		; Sets the video chip
;
	ORG	7000H
START	DI
	LD	SP,START
	LD	IY,TABLE
	LD	HL,BOOT
	LD	DE,1
	CALL	SECTOR
	LD	A,(BOOT+4)	; Which system? LS-DOS's BACKUP puts its boot
	CP	3EH		; sector there, LDOS's does not
	JP	Z,LSDOS
;
;	LDOS: SYS0 is all of it there is to load. It is changed on the way
;
	LD	A,MAXCY3
	LD	(LIMIT1+1),A
	LD	(MANY+1),A
	CALL	LOOKAT
	CALL	LOAD
	PUSH	HL
	LD	HL,(4E44H)	; Is it the one known?
	LD	DE,HIGH3
	CALL	SAME
	LD	HL,(4FD1H)
	LD	DE,0B0EDH
	CALL	SAME
	LD	HL,(4E78H)
	LD	DE,4395H
	CALL	SAME
	LD	A,0CDH		; It stores HIGH$ in both places: HIGH53
	LD	(4E43H),A
	LD	HL,TOP53
	LD	(4E44H),HL
	LD	HL,0
	LD	(4E46H),HL
	LD	(4E47H),HL
	LD	HL,1718H	; JR over what it does to a floppy's table
	LD	(4E77H),HL
	LD	A,0CDH		; The other drives' tables, from the disk
	LD	(4FD1H),A
	LD	HL,DRIV53
	LD	(4FD2H),HL
	LD	HL,0
	LD	(4FD4H),HL
	LD	A,0C3H		; The NMI's jump; SYS0 has where to
	LD	(4049H),A
	RET			; To SYS0
;
SAME	OR	A
	SBC	HL,DE
	RET	Z
	JP	FAIL
;
;	In SYS0, HL: the last byte of memory
;
TOP53	LD	(PHIGH3),HL
	LD	(NEWEND),HL
	LD	DE,LENGTH
	OR	A
	SBC	HL,DE
	LD	(HIGH3),HL
	LD	HL,DCT3
	JP	PLACE
;
DRIV53	LDIR
	PUSH	HL
	PUSH	BC
	LD	HL,DCT3
	CALL	OTHERS
	POP	BC
	POP	HL
	JP	DIRCYL
;
;	LS-DOS: the 16 sectors of BOOT/SYS, then SYS0
;
LSDOS	LD	A,86H		; All of it RAM, 80 columns
	OUT	(84H),A
	LD	(0078H),A
	LD	HL,0F800H
	LD	DE,0F801H
	LD	BC,77FH
	LD	(HL),' '
	LDIR
	LD	A,0C3H		; The NMI's
	LD	(0066H),A
	LD	A,0C9H
	LD	(0038H),A
	LD	HL,0200H
	LD	DE,0
LOW	CALL	SECTOR
	INC	H
	INC	E
	LD	A,16
	CP	E
	JR	NZ,LOW
	CALL	CRTC6
	LD	HL,(DVRHI6)	; Is it the one known?
	LD	DE,0FF4H
	CALL	SAME
	CALL	LOOKAT
	LD	A,4		; Tries
	LD	(007BH),A
	XOR	A		; No step rate of the boot sector's
	LD	(BOOT+9DH),A
	CALL	LOAD
	PUSH	HL
	LD	A,0FBH		; EI in the floppy disks' driver
	LD	(0F95H),A
	LD	HL,(DVRHI6)
	LD	DE,LENGTH
	ADD	HL,DE
	LD	(DVRHI6),HL
	DEC	HL
	LD	(NEWEND),HL
	LD	HL,DCT6
	PUSH	HL
	CALL	PLACE
	POP	HL
	JP	OTHERS		; And to SYS0
;
;	The driver to where it ends at NEWEND; the first table, at HL, its,
;	and the floppy drive's that was there kept
;
PLACE	PUSH	HL
	LD	DE,FLOPPY
	LD	BC,10
	LDIR
	LD	A,0FFH		; Where its head is, is not known
	LD	(FLOPPY+5),A
	CALL	MOVE
	LD	(TABLE+1),HL
	POP	DE
	LD	HL,TABLE
	LD	BC,10
	LDIR
	RET
;
;	The tables from HL on: 4 the floppy drive's, 5 to 7 hard disks 1 to 3
;
OTHERS	LD	DE,40
	ADD	HL,DE
	EX	DE,HL
	LD	HL,FLOPPY
	LD	BC,10
	LDIR
	LD	A,1
OTHER1	PUSH	DE
	LD	HL,TABLE
	LD	BC,10
	LDIR
	POP	IY
	PUSH	AF
	PUSH	DE
	OR	10H
	LD	(IY+4),A
	LD	B,7		; Look at its disk, if there is one
	LD	HL,BACK
	PUSH	HL
	LD	HL,(TABLE+1)
	JP	(HL)
BACK	POP	DE
	POP	AF
	INC	A
	CP	4
	JR	NZ,OTHER1
	RET
;
LOOKAT	LD	B,7
	CALL	ENTRY
	RET	Z
	JP	FAIL
;
;	Sector E of cylinder D to HL
;
SECTOR	LD	B,9
	CALL	ENTRY
	RET	Z
	CP	6		; The directory's
	RET	Z
	JP	FAIL
;
;	SYS0/SYS into memory. HL: where it starts
;
LOAD	LD	A,(IY+8)
	AND	1FH
	INC	A
	LD	(SPG),A
	LD	C,A
	LD	A,(IY+8)
	RLCA
	RLCA
	RLCA
	AND	7
	INC	A
	LD	B,A
	XOR	A
LOAD1	ADD	A,C
	DJNZ	LOAD1
	LD	(SPC),A		; 0: 256
	LD	D,(IY+9)
	LD	E,4		; Its directory entry
	LD	HL,BUF
	CALL	SECTOR
	LD	A,(HL)
	AND	50H
	CP	50H		; A system file?
	JP	NZ,FAIL
	LD	HL,BUF+22
	LD	DE,EXTS
	LD	BC,8
	LDIR
	LD	HL,EXTS
	LD	(EXTP),HL
	LD	HL,0
	LD	(LEFT),HL
	LD	HL,BUF+255
	LD	(PTR),HL
RECORD	CALL	GETB
	LD	C,A
	CALL	GETB
	LD	B,A
	DEC	C
	JR	Z,CODE
	DEC	C
	JR	Z,ADDR
SKIP	CALL	GETB
	DJNZ	SKIP
	JR	RECORD
CODE	CALL	ADDR
	DEC	B
	DEC	B
CODE1	CALL	GETB
	LD	(HL),A
	INC	HL
	DJNZ	CODE1
	JR	RECORD
ADDR	CALL	GETB
	LD	L,A
	CALL	GETB
	LD	H,A
	RET
;
;	Its next byte
;
GETB	PUSH	HL
	LD	HL,(PTR)
	INC	L
	LD	(PTR),HL
	CALL	Z,MORE
	LD	HL,(PTR)
	LD	A,(HL)
	POP	HL
	RET
MORE	PUSH	BC
	PUSH	DE
	LD	HL,(LEFT)
	LD	A,H
	OR	L
	CALL	Z,EXTENT
	DEC	HL
	LD	(LEFT),HL
	LD	DE,(AT)
	LD	HL,BUF
	CALL	SECTOR
	INC	E
	LD	A,(SPC)
	CP	E
	JR	NZ,MORE1
	LD	E,0
	INC	D
MORE1	LD	(AT),DE
	POP	DE
	POP	BC
	RET
EXTENT	LD	HL,(EXTP)
	LD	D,(HL)
	INC	HL
	LD	C,(HL)
	INC	HL
	LD	(EXTP),HL
	LD	A,C
	RLCA
	RLCA
	RLCA
	AND	7
	LD	B,A
	INC	B
	LD	A,(SPG)
	LD	E,A
	XOR	A
	JR	EXT2
EXT1	ADD	A,E
EXT2	DJNZ	EXT1
	PUSH	DE
	LD	E,A
	LD	(AT),DE
	POP	DE
	LD	A,C		; Granules
	AND	1FH
	INC	A
	LD	B,A
	LD	D,0
	LD	HL,0
EXT3	ADD	HL,DE
	DJNZ	EXT3
	RET
;
FAIL	LD	DE,3C00H	; On either system's screen
	CALL	SAY
	LD	DE,0F800H
	CALL	SAY
	JR	$
SAY	LD	HL,CANNOT
	LD	BC,CANEND-CANNOT
	LDIR
	RET
CANNOT	DB	'The system on the hard disk does not start: '
	DB	'a disk in drive 0 does.'
CANEND	EQU	$
;
;	Hard disk 0's table
;
TABLE	JP	ENTRY
	DB	0CH,10H,0,MAXCYL-1,7FH,0EFH,0FFH
FLOPPY	DS	10
EXTS	DS	8
EXTP	DW	0
LEFT	DW	0
PTR	DW	0
AT	DW	0
SPG	DB	0
SPC	DB	0
;
*GET HDDRV
;
	END	START
