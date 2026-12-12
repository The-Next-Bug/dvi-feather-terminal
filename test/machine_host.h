#ifndef MACHINE_HOST_H
#define MACHINE_HOST_H

// The Z80 machine on the host for the tests: the console captured in a
// buffer (optionally echoed to stdout), disks through drives.c on the FatFs
// RAM volume (diskio_ram.c), the second serial port from aux_input.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ay8910.h"
#include "machine.h"

#define HOST_SCREEN_SIZE 65536

extern const machine_platform_t host_platform;

// The console output since clear_screen, without NUL padding bytes
// (NUL-terminated; the oldest half is dropped when it fills); echoed to
// stdout while host_echo is set.
extern char screen[HOST_SCREEN_SIZE];
extern size_t screen_len;
extern bool host_echo;
// When set, the console answers a cursor position request (ESC [ 6 n) with
// this, as a terminal would.
extern const char *host_cpr_reply;
// Records 40 on ("Extra 0", ...) the port 12 device has besides its usual
// ones, for HWINFO's paging.
extern unsigned host_hwinfo_extra;
// When set, every console byte also goes here (e.g. to a terminal, whose
// replies the test types back with machine_key).
extern void (*host_console_hook)(uint8_t c);
// What the CPU sent to the second serial port (the first HOST_AUX_SIZE - 1
// bytes since aux_len was last zeroed; NUL-terminated).
#define HOST_AUX_SIZE 8192
extern char aux_sent[HOST_AUX_SIZE];
extern size_t aux_len;
// Bytes the second serial port receives, one each time the CPU asks, from
// here until the NUL (MP/M's second console; NULL: none).
extern const char *aux_input;
// After each byte sent, SIO2's status says the transmitter is busy (bit 7)
// for host_aux_busy status reads, as a full transmit queue would (0: never
// busy). host_aux_waits counts those reads, host_aux_overruns the bytes
// written while busy (lost on the board).
extern unsigned host_aux_busy, host_aux_waits, host_aux_overruns;
// SIO2's rate (port 14): host_aux_rate in use, back to SET-UP's 115200
// on a set to 0; rates below 120 refused, as the board's UART cannot go
// that slow. host_aux_rate_sets counts the calls.
extern unsigned host_aux_rate, host_aux_rate_sets;

// The printer (ports 5/6): what was printed since host_printer_clear (the
// first HOST_PRINTED_SIZE - 1 bytes, NUL-terminated); after each byte the
// status says busy for host_printer_busy reads (counted in
// host_printer_waits); host_printer_ends counts OUT 5,1.
#define HOST_PRINTED_SIZE 16384
extern char host_printed[HOST_PRINTED_SIZE];
extern size_t host_printed_len;
extern unsigned host_printer_busy, host_printer_waits, host_printer_ends;
void host_printer_clear(void);

// The wall clock (machine.h time_get/time_set): seconds since 31.12.1977
// are (host_time_offset_us + host_clock_us()) / 1000000; starts at
// 1.1.2026. time_set counts host_time_sets.
extern uint64_t host_time_offset_us;
extern unsigned host_time_sets;

// The AY-3-8910 on the sound ports: ay8910.c's chip, and its register
// writes (register, value) since host_ay_clear, the first HOST_AY_LOG.
#define HOST_AY_LOG 4096
extern ay8910_t host_ay;
extern uint8_t host_ay_log[HOST_AY_LOG][2];
extern size_t host_ay_writes;
void host_ay_clear(void);

uint64_t host_clock_us(void);
void clear_screen(void);

// Every host_* setting above back to how the program starts (bd 55t: no
// test sees another's), the screen cleared.
void host_reset(void);

// Run until the console shows text (after what was there already) or the
// machine stops; at most `seconds` (times a slack for a loaded host).
machine_state_t run_until(const char *text, double seconds);

// The same for any of texts (NULL-terminated); *which: its index.
machine_state_t run_until_any(const char *const texts[], double seconds, int *which);

// Run for ms of real time (machine_run returns early while the CPU waits),
// or until the machine stops.
machine_state_t run_ms(unsigned ms);

// Queue keys for the CPU; false if the queue was full.
bool type(const char *s);

#endif
