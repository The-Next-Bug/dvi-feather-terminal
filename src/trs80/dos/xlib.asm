; What XDIR, XCOPY, XBACKUP and XREMOVE/XKILL share (bd k3o.39): files between
; an LDOS 5.3 or LS-DOS 6.3 disk and the folder /XFER of the SD card or a USB
; stick, by FreHD's file commands (ports C2h-C5h; src/trs80/trs80_frehd.h).
; One program for both systems. For tools/mras.py; *GET it after the program.
;
; A program starts with CALL SETUP, HL as the DOS gives it (SETUP0: it needs no
; FreHD), and leaves by DONE or one of the errors.
;
; The ports' use, the exact length written at a file's end and telling the
; systems apart follow FreHD's import2.z80 and export2.z80 (Copyright (c)
; 1997, Timothy Mann; changed by Frederic Vecoven) and xtrs's import.z80 (the
; same author, docs/licenses/xtrs.txt) in what they do; the code is ours.
;
ETX	EQU	3
TAB	EQU	9
LF	EQU	10
FF	EQU	12
CR	EQU	13
;
DATA2	EQU	0C2H		; FreHD's ports
SIZE2	EQU	0C3H
CMD2	EQU	0C4H
ERR2	EQU	0C5H
STATUS	EQU	0CFH
XVER	EQU	0		; Its commands
XOPEN	EQU	3
XREAD	EQU	4
XWRITE	EQU	5
XCLOSE	EQU	6
XDIROP	EQU	8
XDIRRD	EQU	9
XSEEK	EQU	11
XERASE	EQU	40H		; Ours, not FreHD's
FMREAD	EQU	1		; Open to read; to write, a new one
FMNEW	EQU	0AH
;
SDCARD	EQU	80H		; Drives: 0-7, and these
STICK	EQU	81H
NODRV	EQU	0FFH
;
; A file's name as given (a "spec")
SDRIVE	EQU	0		; Its drive
SNOT	EQU	1		; Not 0: after a -, all others
SQUOTE	EQU	2		; Not 0: the PC's name, in quotes
SNAME	EQU	3		; 8 and 3, blanks after them
SPASS	EQU	14		; A password, 8
SPC	EQU	22		; The PC's name, 12 and a 0
SPECL	EQU	35
;
; ---- the start and the end
;
SETUP	LD	A,1
	JR	SET0
SETUP0	XOR	A
SET0	LD	(CARDP),A
	POP	DE
	LD	(OLDSP),SP
	PUSH	DE
	LD	DE,LINE		; The command, in capitals
	LD	B,80
SET1	LD	A,(HL)
	CP	' '
	JR	C,SET3
	CP	'a'
	JR	C,SET2
	CP	'z'+1
	JR	NC,SET2
	SUB	20H
SET2	LD	(DE),A
	INC	HL
	INC	DE
	DJNZ	SET1
SET3	XOR	A
	LD	(DE),A
	LD	HL,LINE
	LD	(LP),HL
	LD	A,(000AH)	; Which system?
	CP	40H
	JR	NZ,SET6
	LD	HL,4210H	; The ports on, as FreHD needs it
	SET	4,(HL)
	LD	A,(HL)
	JR	SETP
SET6	LD	A,1
	LD	(SIX),A
	LD	A,101		; @FLAGS
	RST	40
	SET	4,(IY+12)
	LD	A,(IY+12)
SETP	OUT	(0ECH),A
	LD	A,(CARDP)
	OR	A
	RET	Z
	LD	A,XVER		; Is it there?
	OUT	(CMD2),A
	LD	B,0
SETW	IN	A,(STATUS)
	RLCA
	JR	NC,SETV
	DJNZ	SETW
	JR	NOHD
SETV	IN	A,(SIZE2)
	CP	6
	RET	Z
NOHD	LD	HL,MNOHD
	JR	FAIL
;
USAGE	LD	HL,MUSAGE	; The program's
FAIL	CALL	PUTS
ABORT	LD	SP,(OLDSP)
	LD	HL,-1
	LD	A,(SIX)
	OR	A
	RET	NZ
	JP	4030H
DONE	LD	SP,(OLDSP)
	LD	HL,0
	LD	A,(SIX)
	OR	A
	RET	NZ
	JP	402DH
;
; ---- the DOS: CALL DOS, its service's number on LS-DOS, its address on LDOS
;
DOS	LD	(DOSHL),HL
	POP	HL
	LD	A,(SIX)
	OR	A
	JR	Z,DOS3
	LD	A,(HL)
	INC	HL
	INC	HL
	INC	HL
	PUSH	HL
	LD	HL,(DOSHL)
	RST	40
	RET
DOS3	INC	HL
	LD	A,(HL)
	LD	(DOSJP+1),A
	INC	HL
	LD	A,(HL)
	LD	(DOSJP+2),A
	INC	HL
	PUSH	HL
	LD	HL,(DOSHL)
DOSJP	JP	0
;
; Show A; the text at HL, to CR or ETX. All registers kept.
;
PUTC	PUSH	AF
	PUSH	BC
	PUSH	DE
	PUSH	HL
	PUSH	IX
	PUSH	IY
	LD	C,A
	LD	A,(SIX)
	OR	A
	LD	A,C
	JR	Z,PUTC3
	LD	A,2		; @DSP
	RST	40
	JR	PUTC6
PUTC3	CALL	0033H
PUTC6	POP	IY
	POP	IX
	POP	HL
	POP	DE
	POP	BC
	POP	AF
	RET
PUTS	PUSH	AF
	PUSH	HL
PUTS1	LD	A,(HL)
	INC	HL
	CP	ETX
	JR	Z,PUTS2
	CALL	PUTC
	CP	CR
	JR	NZ,PUTS1
PUTS2	POP	HL
	POP	AF
	RET
NEWLN	PUSH	AF
	LD	A,CR
	CALL	PUTC
	POP	AF
	RET
;
; The DOS's message for its error A
;
DOSERR	OR	0C0H		; Short, and back here
	LD	C,A
	PUSH	AF
	LD	A,(SIX)
	OR	A
	JR	Z,DOSE3
	POP	AF
	LD	A,26
	RST	40
	RET
DOSE3	POP	AF
	JP	4409H
;
; NZ: BREAK was pressed
;
BREAK	LD	A,(SIX)
	OR	A
	JR	Z,BRK3
	LD	A,106		; @CKBRKC
	RST	40
	RET
BRK3	PUSH	HL
	LD	HL,429FH	; KFLAG$
	LD	A,(HL)
	RES	0,(HL)
	POP	HL
	AND	1
	RET
;
; A key, waited for, in capitals; BREAK stops the program
;
KEY	CALL	DOS
	DB	1
	DW	0049H
	CP	80H
	JR	Z,STOP
	CP	1
	JR	Z,STOP
	CP	'a'
	RET	C
	CP	'z'+1
	RET	NC
	SUB	20H
	RET
STOP	CALL	NEWLN
	LD	HL,MBREAK
	JP	FAIL
;
; ---- numbers
;
; Show the 32 bits at HL, blanks before them to B characters
;
PUTNUM	PUSH	BC
	LD	DE,NUM
	LD	BC,4
	LDIR
	POP	BC
	LD	A,10		; Places; those before the first digit blank
	SUB	B
	LD	(SKIPN),A
	LD	HL,TENS
	LD	B,10
	LD	C,0		; A digit was shown
PNUM1	PUSH	BC
	LD	C,'0'-1
PNUM2	INC	C
	PUSH	HL		; NUM less the power, till it is less than 0
	LD	DE,NUM
	LD	B,4
	OR	A
PNUM3	LD	A,(DE)
	SBC	A,(HL)
	LD	(DE),A
	INC	HL
	INC	DE
	DJNZ	PNUM3
	POP	HL
	JR	NC,PNUM2
	PUSH	HL
	LD	DE,NUM
	LD	B,4
	OR	A
PNUM4	LD	A,(DE)
	ADC	A,(HL)
	LD	(DE),A
	INC	HL
	INC	DE
	DJNZ	PNUM4
	POP	AF		; HL: the next power
	LD	A,C
	POP	BC
	CP	'0'
	JR	NZ,PNUM5
	LD	A,B
	CP	1		; The last digit always
	JR	Z,PNUM0
	LD	A,C
	OR	A
	JR	NZ,PNUM0
	LD	A,(SKIPN)	; A blank, if it has room
	OR	A
	JR	Z,PNUMB
	JP	M,PNUMB
	DEC	A
	LD	(SKIPN),A
	JR	PNUM6
PNUMB	LD	A,' '
	CALL	PUTC
	JR	PNUM6
PNUM0	LD	A,'0'
PNUM5	LD	C,1
	CALL	PUTC
PNUM6	DJNZ	PNUM1
	RET
; HL as a number, no blanks
PUTHL	LD	(NUM2),HL
	LD	HL,0
	LD	(NUM2+2),HL
	LD	HL,NUM2
	LD	B,0
	JR	PUTNUM
; A as two digits
PUT2	LD	B,'0'-1
PUT2A	INC	B
	SUB	10
	JR	NC,PUT2A
	ADD	A,10+'0'
	LD	C,A
	LD	A,B
	CALL	PUTC
	LD	A,C
	JP	PUTC
TENS	DW	0CA00H,3B9AH,0E100H,05F5H,9680H,0098H,4240H,000FH
	DW	86A0H,0001H,10000,0,1000,0,100,0,10,0,1,0
;
; ---- the command line
;
; HL: its next character that is no blank, in A; Z: the end
;
NEXT	LD	HL,(LP)
NEXT1	LD	A,(HL)
	CP	' '
	JR	NZ,NEXT2
	INC	HL
	JR	NEXT1
NEXT2	LD	(LP),HL
	OR	A
	RET
;
; The name after that into the spec at IX. Carry: there is none (the end, or
; the options). What is wrong in it ends the program.
;
SPEC	PUSH	IX		; Nothing in it
	POP	HL
	LD	(HL),NODRV
	INC	HL
	LD	(HL),0
	INC	HL
	LD	(HL),0
	INC	HL
	LD	B,19
SPEC1	LD	(HL),' '
	INC	HL
	DJNZ	SPEC1
	LD	(HL),0
	CALL	NEXT
	SCF
	RET	Z
	CP	'('
	SCF
	RET	Z
	CP	'-'
	JR	NZ,SPEC2
	LD	(IX+SNOT),A
	INC	HL
	LD	A,(HL)
SPEC2	CP	'"'
	JR	Z,QUOTED
	LD	BC,8<8+SNAME
	CALL	PART
	LD	A,(HL)
	CP	'/'
	JR	NZ,SPEC3
	INC	HL
	LD	BC,3<8+SNAME+8
	CALL	PART
	LD	A,(HL)
SPEC3	CP	'.'		; A password; on the card the PC's own dot
	JR	NZ,SPEC4
	INC	HL
	LD	BC,8<8+SPASS
	CALL	PART
	LD	A,(HL)
SPEC4	CALL	DRIVE
	LD	A,(IX+SDRIVE)
	CP	NODRV
	JR	Z,SPEC5
	RLCA
	JR	NC,SPEC5
	LD	A,(IX+SPASS)	; NAME.EXT:SD
	CP	' '
	JR	Z,SPEC5
	LD	A,(IX+SNAME+8)
	CP	' '
	JR	NZ,BADSPC
	LD	A,(IX+SPASS+3)
	CP	' '
	JR	NZ,BADSPC
	LD	A,(IX+SPASS)
	LD	(IX+SNAME+8),A
	LD	A,(IX+SPASS+1)
	LD	(IX+SNAME+9),A
	LD	A,(IX+SPASS+2)
	LD	(IX+SNAME+10),A
SPEC5	CALL	TOPC		; The PC's form of it
	OR	A
	RET
;
QUOTED	LD	(IX+SQUOTE),A
	INC	HL
	PUSH	IX
	POP	DE
	EX	DE,HL
	LD	BC,SPC
	ADD	HL,BC
	EX	DE,HL
	LD	B,13
QUOT1	LD	A,(HL)
	OR	A
	JR	Z,BADSPC
	INC	HL
	CP	'"'
	JR	Z,QUOT2
	LD	(DE),A
	INC	DE
	DJNZ	QUOT1
	JR	BADSPC
QUOT2	XOR	A
	LD	(DE),A
	LD	A,(IX+SPC)
	OR	A
	JR	Z,BADSPC
	CALL	DRIVE
	LD	A,(IX+SDRIVE)	; Only the card has such names
	RLCA
	JR	NC,BADSPC
	CP	0FFH
	JR	Z,BADSPC
	CALL	TODOS		; And the DOS's form, if it has one
	OR	A
	RET
BADSPC	LD	HL,MSPEC
	JP	FAIL
;
; At most B characters of a name from HL into the spec from C
;
PART	PUSH	IX
	POP	DE
	LD	A,C
	ADD	A,E
	LD	E,A
	JR	NC,PART1
	INC	D
PART1	LD	A,(HL)
	CP	'$'		; For any one
	JR	Z,PART2
	CP	'('
	RET	C
	CP	')'+1
	JR	C,PARTX
	CP	','
	RET	Z
	CP	'.'
	RET	Z
	CP	'/'
	RET	Z
	CP	':'
	RET	Z
	CP	7FH
	JR	NC,BADSPC
PART2	LD	(DE),A
	INC	HL
	INC	DE
	DJNZ	PART1
	LD	A,(HL)		; The next one must end it
	OR	A
	RET	Z
	CP	' '
	RET	Z
	CP	','
	RET	Z
	CP	'.'
	RET	Z
	CP	'/'
	RET	Z
	CP	':'
	RET	Z
PARTX	CP	'('
	RET	Z
	JR	BADSPC
;
; :n, :SD or :USB at HL, if it is there; then the end of a name
;
DRIVE	LD	A,(HL)
	CP	':'
	JR	NZ,DRIVEX
	INC	HL
	LD	A,(HL)
	INC	HL
	CP	'S'
	JR	Z,DRIVES
	CP	'U'
	JR	Z,DRIVEU
	SUB	'0'
	CP	8
	JR	NC,BADDRV
DRIVE1	LD	(IX+SDRIVE),A
DRIVEX	LD	A,(HL)
	LD	(LP),HL
	OR	A
	RET	Z
	CP	' '
	RET	Z
	CP	'('
	RET	Z
	CP	','
	JP	NZ,BADSPC
	LD	(HL),' '
	RET
DRIVES	LD	A,(HL)
	INC	HL
	CP	'D'
	LD	A,SDCARD
	JR	Z,DRIVE1
BADDRV	LD	HL,MDRIVE
	JP	FAIL
DRIVEU	LD	A,(HL)
	INC	HL
	CP	'S'
	JR	NZ,BADDRV
	LD	A,(HL)
	INC	HL
	CP	'B'
	LD	A,STICK
	JR	Z,DRIVE1
	JR	BADDRV
;
; The options after the names, by the program's table OPTS: each
; its name, of which the first letters do, 0, and where its 0 or 1, or its
; number to 255, goes. A 0 ends it.
;
OPTION	CALL	NEXT
	RET	Z
	CP	'('
	JP	NZ,USAGE
	INC	HL
OPT1	LD	(LP),HL
	CALL	NEXT
	RET	Z
	CP	')'
	RET	Z
	LD	DE,OPTS
OPT2	LD	A,(DE)		; This one?
	OR	A
	JP	Z,BADOPT
	LD	HL,(LP)
	LD	C,0
OPT3	LD	A,(HL)
	CP	'A'
	JR	C,OPT4
	CP	'Z'+1
	JR	NC,OPT4
	LD	B,A
	LD	A,(DE)
	CP	B
	JR	NZ,OPT5
	INC	HL
	INC	DE
	INC	C
	JR	OPT3
OPT4	LD	A,C		; Its name's first letters
	OR	A
	JR	Z,BADOPT
	CALL	OPTEND
	LD	B,1
	LD	A,(HL)
	CP	'='
	JR	NZ,OPT7
	INC	HL
	LD	A,(HL)		; =N, =NO, =OFF, or =Y, =YES, =ON
	SUB	'0'
	CP	10
	JR	C,OPTNUM
	LD	A,(HL)
	CP	'N'
	JR	Z,OPTNO
	CP	'O'
	JR	NZ,OPT6
	INC	HL
	LD	A,(HL)
	CP	'F'
	JR	NZ,OPT6
OPTNO	LD	B,0
OPT6	LD	A,(HL)
	CP	'A'
	JR	C,OPT7
	INC	HL
	JR	OPT6
OPT7	LD	A,B
	LD	(DE),A
	LD	A,(HL)
	CP	','
	JR	NZ,OPT8
	INC	HL
OPT8	JR	OPT1
OPT5	CALL	OPTEND		; The next in the table
	LD	DE,(OPTAT)
	INC	DE
	INC	DE
	JR	OPT2
OPTNUM	LD	B,0		; B * 10 and the digit
OPTN1	LD	A,(HL)
	SUB	'0'
	CP	10
	JR	NC,OPT7
	LD	C,A
	LD	A,B
	CP	26
	JR	NC,BADOPT
	ADD	A,A
	LD	B,A
	ADD	A,A
	ADD	A,A
	ADD	A,B
	ADD	A,C
	JR	C,BADOPT
	LD	B,A
	INC	HL
	JR	OPTN1
BADOPT	LD	HL,MOPT
	JP	FAIL
; DE: on to where the option's value goes, and (OPTAT) to the table's word
OPTEND	LD	A,(DE)
	INC	DE
	OR	A
	JR	NZ,OPTEND
	LD	(OPTAT),DE
	PUSH	HL
	EX	DE,HL
	LD	E,(HL)
	INC	HL
	LD	D,(HL)
	POP	HL
	RET
;
; ---- names
;
; The spec at IX: its PC name from the DOS's, NAME.EXT
;
TOPC	PUSH	HL
	PUSH	IX
	POP	HL
	PUSH	HL
	LD	BC,SPC
	ADD	HL,BC
	EX	DE,HL
	POP	HL
	LD	BC,SNAME
	ADD	HL,BC
	CALL	PCNAME
	POP	HL
	RET
; The 11 characters at HL as NAME.EXT and a 0 at DE
PCNAME	LD	B,8
	CALL	PCN1
	LD	A,(HL)
	CP	' '
	JR	Z,PCN3
	LD	A,'.'
	LD	(DE),A
	INC	DE
	LD	B,3
	CALL	PCN1
PCN3	XOR	A
	LD	(DE),A
	RET
PCN1	LD	A,(HL)
	INC	HL
	CP	' '
	JR	Z,PCN2
	LD	(DE),A
	INC	DE
PCN2	DJNZ	PCN1
	RET
;
; The DOS's name from the PC's in the spec at IX
;
TODOS	PUSH	IX
	POP	HL
	PUSH	HL
	LD	BC,SNAME
	ADD	HL,BC
	EX	DE,HL
	POP	HL
	LD	BC,SPC
	ADD	HL,BC
; The name NAME.EXT, 0 at HL as 11 characters at DE. Carry: the DOS cannot
; have it (NAME/EXT of letters and digits, a letter first in both); they are
; then as they come
DOSNAM	LD	(DOSN),DE
	PUSH	HL
	LD	H,D
	LD	L,E
	LD	B,11
DN1	LD	(HL),' '
	INC	HL
	DJNZ	DN1
	POP	HL
	LD	C,0		; Nothing wrong
	LD	B,8
	CALL	DNPART
	LD	A,(HL)
	CP	'.'
	JR	NZ,DN2
	INC	HL
	PUSH	HL
	LD	HL,(DOSN)
	LD	DE,8
	ADD	HL,DE
	EX	DE,HL
	POP	HL
	LD	B,3
	CALL	DNPART
	LD	A,(HL)
DN2	OR	C
	RET	Z
	SCF
	RET
DNPART	LD	A,(HL)		; The first: a letter
	CALL	LETTER
	JR	NC,DNP2
	LD	C,1
DNP2	LD	A,(HL)
	OR	A
	RET	Z
	CP	'.'
	RET	Z
	CALL	LETTER
	JR	NC,DNP3
	CP	'0'
	JR	C,DNP4
	CP	'9'+1
	JR	C,DNP3
DNP4	LD	C,1
DNP3	LD	(DE),A
	INC	HL
	INC	DE
	DJNZ	DNP2
	RET
; Carry: A is no letter
LETTER	CP	'A'
	RET	C
	CP	'Z'+1
	CCF
	RET
;
; Show the 11 characters at HL as NAME/EXT
;
SHOW11	PUSH	BC
	PUSH	HL
	LD	B,8
	CALL	SHOWP
	LD	A,(HL)
	CP	' '
	JR	Z,SHOW1
	LD	A,'/'
	CALL	PUTC
	LD	B,3
	CALL	SHOWP
SHOW1	POP	HL
	POP	BC
	RET
SHOWP	LD	A,(HL)
	INC	HL
	CP	' '
	CALL	NZ,PUTC
	DJNZ	SHOWP
	RET
; Show the text at HL to its 0
SHOWZ	LD	A,(HL)
	OR	A
	RET	Z
	CALL	PUTC
	INC	HL
	JR	SHOWZ
;
; Whether the 11 characters at HL are some of the spec's at IX: as far as it
; goes, $ for any one; after a -, if they are not. Z: yes
;
MATCH	PUSH	IX
	POP	DE
	INC	DE
	INC	DE
	INC	DE
	LD	B,11
MAT1	LD	A,(DE)
	CP	' '
	JR	Z,MAT2
	CP	'$'
	JR	Z,MAT2
	CP	(HL)
	JR	NZ,MAT3
MAT2	INC	HL
	INC	DE
	DJNZ	MAT1
	LD	A,(IX+SNOT)
	OR	A
	RET
MAT3	LD	A,(IX+SNOT)
	CP	'-'
	RET
;
; ---- the card and the stick
;
; Command A, and wait. Carry: an error, in A
;
XDO	OUT	(CMD2),A
XWAIT	IN	A,(STATUS)
	RLCA
	JR	C,XWAIT
	IN	A,(STATUS)
	LD	(XSTAT),A
	RRCA
	RET	NC
	IN	A,(ERR2)
	SCF
	RET
;
; Command A with the path of the name at HL (0: of the folder) on drive C; B:
; the byte before it, if that is not 0
;
XPATH	PUSH	AF
	LD	DE,PATH
	LD	A,B
	OR	A
	JR	Z,XP1
	LD	(DE),A
	INC	DE
XP1	LD	A,C
	CP	STICK
	JR	NZ,XP2
	LD	A,'1'
	LD	(DE),A
	INC	DE
	LD	A,':'
	LD	(DE),A
	INC	DE
XP2	PUSH	HL
	LD	HL,FOLDER
	LD	BC,5
	LDIR
	POP	HL
	LD	A,H
	OR	L
	JR	Z,XP4
	LD	A,'/'
	LD	(DE),A
	INC	DE
XP3	LD	A,(HL)
	LD	(DE),A
	INC	HL
	INC	DE
	OR	A
	JR	NZ,XP3
	DEC	DE
XP4	XOR	A
	LD	(DE),A
	INC	DE
	LD	HL,PATH
	EX	DE,HL
	OR	A
	SBC	HL,DE
	LD	B,L		; The bytes of it
	POP	AF
	CALL	XDO
	RET	C
	LD	A,B
	OUT	(SIZE2),A
	LD	C,DATA2
	LD	HL,PATH
	OTIR
	JR	XWAIT
;
; The next file of the listing into INFO: Z: there is none. Carry: an error
;
XNEXT	LD	A,XDIRRD
	CALL	XDO
	RET	C
	LD	A,(XSTAT)
	AND	8
	RET	Z
	LD	B,22
	LD	C,DATA2
	LD	HL,INFO
	INIR
	XOR	A
	LD	(INFO+22),A
	INC	A
	RET
;
; The card's error A, with the line's end
;
XERROR	LD	HL,XERRS
XERR1	LD	B,(HL)
	INC	HL
	INC	B
	JR	Z,XERR3
	DEC	B
	CP	B
	JR	Z,XERR2
XERR4	BIT	7,(HL)		; On to the next
	INC	HL
	JR	Z,XERR4
	JR	XERR1
XERR2	LD	A,(HL)
	AND	7FH
	CALL	PUTC
	BIT	7,(HL)
	INC	HL
	JR	Z,XERR2
	JP	NEWLN
XERR3	LD	HL,MXERR
	CALL	PUTS
	LD	L,A
	LD	H,0
	CALL	PUTHL
	JP	NEWLN
XERRS	DB	4,'File not foun','d'!80H
	DB	5,'No files there ye','t'!80H
	DB	6,'Not a name for the car','d'!80H
	DB	7,'Access denied, or no roo','m'!80H
	DB	10,'The card is write protecte','d'!80H
	DB	3,'No card or stick ther','e'!80H
	DB	11,'No card or stick ther','e'!80H
	DB	12,'No card or stick ther','e'!80H
	DB	13,'No card or stick ther','e'!80H
	DB	20,'The card is ful','l'!80H
	DB	0FFH
MXERR	DB	'Card error ',ETX
;
FOLDER	DB	'/XFER'
MNOHD	DB	'No FreHD, or a machine without its commands',CR
MSPEC	DB	'Not a file name',CR
MDRIVE	DB	'Not a drive: 0 to 7, SD or USB',CR
MOPT	DB	'No such option, or too large a number',CR
MBREAK	DB	'Stopped',CR
SIX	DB	0		; LS-DOS
