; test386.asm's configuration (lib/test386) for test_test386.c: found before
; its own by the include path. A 128 KB ROM has the task switches too.
POST_PORT equ 0x80
LPT_PORT equ 0
LPT_STROBING equ 0
COM_PORT equ 0
COM_PORT_DIV equ 0x0001
OUT_PORT equ 0x7A ; the results POST EE prints
TEST_UNDEF equ 0  ; not the undefined flags: they are not all a 386's here
CPU_FAMILY equ 3
BOCHS equ 0
IBM_PS1 equ 0
DEBUG equ 0
ROM128 equ 1
