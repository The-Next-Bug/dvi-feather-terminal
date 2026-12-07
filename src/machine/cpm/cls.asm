;
;	CLS: clear the screen (VT100: home, erase the display), as
;	z80pack picosim's CLS.COM did, whose source is not published
;	(bd y6u.13: the OS disks are made from sources).
;
	ORG	0100H

BDOS	EQU	5
PRINT	EQU	9		;print a $-terminated string

	MVI	C,PRINT
	LXI	D,CLEAR
	CALL	BDOS
	RET

CLEAR:	DB	1BH,'[H',1BH,'[2J$'

	END
