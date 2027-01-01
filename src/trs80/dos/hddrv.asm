; The hard disks' driver, for LDOS 5.3 and LS-DOS 6.3: what puts it in memory
; (hd.asm, from the system) and starts a system from the hard disk (hdboot.asm)
; has it by *GET. With it: what moves it to where it is to be.
;
; What its relocation and the functions of a driver do follows xtrs's
; xtrshard.z80 (Copyright (c) 1998-2008, Timothy P. Mann, MIT-style license:
; docs/licenses/xtrs.txt); the disks' side is ours.
;
; The ports
WPROT	EQU	0C0H
DATA2	EQU	0C2H
CMD2	EQU	0C4H
DATA	EQU	0C8H
ERRREG	EQU	0C9H
SECREG	EQU	0CBH
CYLLO	EQU	0CCH
CYLHI	EQU	0CDH
SDH	EQU	0CEH
STATUS	EQU	0CFH
;
INFO	EQU	0CH		; FreHD: the disks, 19 bytes each
HEADER	EQU	0EH		; FreHD: an image's header
INFOLEN	EQU	19
MAXCYL	EQU	203
MAXCY3	EQU	202		; LDOS's FORMAT locks out all of a disk of 203
;
;	Its addresses moved with it
;
MOVE	LD	HL,(NEWEND)
	LD	DE,DRVEND-1
	OR	A
	SBC	HL,DE
	LD	B,H
	LD	C,L
	LD	IX,RELTAB
RELOC	LD	L,(IX+0)
	LD	H,(IX+1)
	LD	A,H
	OR	L
	JR	Z,MOVED
	LD	E,(HL)
	INC	HL
	LD	D,(HL)
	EX	DE,HL
	ADD	HL,BC
	EX	DE,HL
	LD	(HL),D
	DEC	HL
	LD	(HL),E
	INC	IX
	INC	IX
	JR	RELOC
MOVED	LD	DE,(NEWEND)
	LD	HL,DRVEND-1
	LD	BC,LENGTH
	LDDR
	EX	DE,HL
	INC	HL
	RET
NEWEND	DW	0
RELTAB	DW	RX1,RX2,RX3,RX4,RX5,RX6,RX7,RX8,RX9,RX10,RX11,RX12,RX13,RX14,0
;
;	The driver. B: what to do, D: cylinder, E: sector on it, HL: buffer,
;	IY: the drive's table, C: the drive
;
ENTRY	JR	BEGIN
	DW	DRVEND-1	; A module's header
RX1	EQU	$-2
MODNAM	DB	5,'FREHD'
NAMEND	EQU	$
	DW	0,0
RESTOR	DB	0		; The last seek or reset: 4, a restore
;
BEGIN	PUSH	HL
	PUSH	DE
	PUSH	BC
	CALL	DRIVER
RX2	EQU	$-2
	POP	BC
	POP	DE
	POP	HL
	RET
;
DRIVER	LD	A,B
	CP	7
	JP	Z,RESEL
RX11	EQU	$-2
	JR	C,SEEKS
	CP	12
	JR	Z,FORMAT
	CP	9
	JR	Z,ACCESS
	CP	10
	JR	Z,ACCESS
	CP	13
	JR	Z,ACCESS
	CP	14
	JR	Z,ACCESS
	LD	A,32		; "Illegal drive number": not for hard disks
	OR	A
	RET
FORMAT	CALL	SELECT		; Its size, also of a blank one
RX8	EQU	$-2
	LD	(IY+9),0FFH	; No directory on it now
GOOD	XOR	A
	RET
;
;	A blank image is as a floppy disk that is not formatted: the DOS, which
;	asks for the drive before it uses it, is told that there is none. But
;	FORMAT, which restores it first, that it is there
;
RESEL	LD	HL,RESTOR
RX12	EQU	$-2
	LD	A,(HL)
	LD	(HL),B		; Not any more
	PUSH	AF
	CALL	SELECT
RX13	EQU	$-2
	POP	HL
	RET	Z
	CP	9
	JR	NZ,ABSENT
	LD	A,H
	SUB	4
	RET	Z
ABSENT	LD	A,8		; "Device not available"
	OR	A
	RET
SEEKS	LD	A,B
	LD	(RESTOR),A
RX14	EQU	$-2
	JR	GOOD
;
;	Sector E of cylinder D: where the controller has it
;
ACCESS	LD	A,D		; Not (IY+6): LDOS's is one less on LS-DOS's disk
	CP	MAXCYL
	LD	A,5		; "Data record not found"
	JR	NC,FAILED
	LD	A,(IY+4)
	AND	3
	RLCA
	RLCA
	RLCA
	LD	C,A
	LD	A,E
	RLCA
	RLCA
	RLCA
	AND	7
	OR	C
	OUT	(SDH),A
	LD	A,E
	AND	1FH
	OUT	(SECREG),A
	LD	A,D
	OUT	(CYLLO),A
	XOR	A
	OUT	(CYLHI),A
	BIT	2,B
	JR	NZ,WRITE
	BIT	0,B
	JR	Z,VERIFY
	LD	A,20H
	CALL	DO
RX3	EQU	$-2
	RET	NZ
	LD	BC,DATA
	INIR
	JR	ISDIR
VERIFY	LD	A,40H
	CALL	DO
RX4	EQU	$-2
	RET	NZ
ISDIR	LD	A,D		; The directory's sectors are told so; never on
	OR	A		; cylinder 0, which a blank disk's table has
	RET	Z
	SUB	(IY+9)
	JR	NZ,GOOD
	LD	A,6
	OR	A
	RET
;
WRITE	BIT	7,(IY+3)	; SYSTEM (WP)
	JR	NZ,PROTEC
	LD	A,30H
	CALL	DO
RX5	EQU	$-2
	JR	NZ,FAILW
	LD	BC,DATA
	OTIR
	CALL	WAIT
RX6	EQU	$-2
	RET	Z
	LD	C,A
	IN	A,(WPROT)	; Why not?
	AND	2
	LD	A,C
	JR	Z,FAILW
PROTEC	LD	A,15
	OR	A
	RET
FAILED	BIT	2,B
	JR	NZ,FAILW
	OR	A
	RET
FAILW	ADD	A,8		; The same for a write
	RET
;
;	Command A done: Z, or the DOS's error for it
;
DO	OUT	(STATUS),A
WAIT	IN	A,(STATUS)
	CP	0FFH		; Nothing there
	JR	Z,GONE
	RLCA
	JR	C,WAIT
	AND	2
	RET	Z
	IN	A,(ERRREG)
	AND	10H
	LD	A,4		; "Parity error"
	JR	Z,NOTHIN
	INC	A		; "Data record not found"
NOTHIN	OR	A
	RET
GONE	LD	A,8		; "Device not available"
	OR	A
	RET
;
;	Is its image there, and what is it like? The DOS asks before it uses a
;	drive, so the table is as the image now mounted each time: FORMAT puts
;	an older one back, and LDOS takes the cylinders from the disk,
;	formatted or not. Z: A has bit 6, write protected; else 9 for a
;	blank one
;
SELECT	LD	A,INFO
	OUT	(CMD2),A
	CALL	WAIT
RX7	EQU	$-2
	JR	NZ,AWAY
	LD	A,(IY+4)
	AND	3
	LD	B,A
	INC	B
	JR	SKIP3
SKIP1	LD	C,INFOLEN
SKIP2	IN	A,(DATA2)
	DEC	C
	JR	NZ,SKIP2
SKIP3	DJNZ	SKIP1
	IN	A,(DATA2)
	OR	A
	JR	NZ,IMAGE
AWAY	LD	A,8		; "Device not available"
	OR	A
	RET
IMAGE	IN	A,(DATA2)	; Protected?
	LD	H,A
	IN	A,(DATA2)	; Cylinders, high and low
	LD	B,A
	IN	A,(DATA2)
	INC	B
	DEC	B
	JR	NZ,MANY
LIMIT1	CP	MAXCYL
	JR	C,FEW
MANY	LD	A,MAXCYL
FEW	DEC	A
	LD	(IY+6),A
	IN	A,(DATA2)	; Heads, 1 to 8
	DEC	A
	CP	8
	JR	NC,AWAY
	RRCA
	RRCA
	RRCA
	OR	1FH
	LD	(IY+7),A
	IN	A,(DATA2)	; Sectors a track
	CP	32
	JR	NZ,AWAY
	LD	A,(IY+4)	; Granules on a cylinder, in its header
	AND	3
	RLCA
	RLCA
	RLCA
	OUT	(SDH),A
	LD	A,HEADER
	OUT	(CMD2),A
	CALL	WAIT
RX9	EQU	$-2
	JR	NZ,AWAY
	LD	B,31
GRANS	IN	A,(DATA2)
	DJNZ	GRANS
	DEC	A
	CP	8
	JR	C,GRANS1
	LD	A,7
GRANS1	LD	C,A
	INC	A
	LD	E,A
	LD	A,(IY+7)	; Sectors on a cylinder, 0: 256
	INC	A
DIVIDE	INC	B
	SUB	E
	JR	NZ,DIVIDE
	LD	A,C
	RRCA
	RRCA
	RRCA
	DEC	B
	OR	B
	LD	(IY+8),A
	LD	(IY+9),0FFH	; The directory's cylinder, from its boot sector
	XOR	A
	OUT	(SECREG),A
	OUT	(CYLLO),A
	OUT	(CYLHI),A
	LD	A,20H
	CALL	DO
RX10	EQU	$-2
	JR	NZ,AWAY1
	IN	A,(DATA)
	IN	A,(DATA)
	IN	A,(DATA)
	OR	A
	JR	Z,AWAY1		; Blank
	CP	(IY+6)
	JR	NC,AWAY1
	LD	(IY+9),A
	LD	A,H
	OR	A
	JR	Z,READY
	LD	A,40H
READY	CP	A
	RET
AWAY1	LD	A,9
	OR	A
	RET
DRVEND	EQU	$
LENGTH	EQU	$-ENTRY
