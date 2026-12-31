#ifndef LINESHARE_H
#define LINESHARE_H

// One Zimodem on a serial line for a machine's RS-232 port and its printer
// (bd k3o.29). Portable C (no pico-sdk), host-tested (test_lineshare, against
// a scripted modem).
//
// The line is the port's. A print job (printjob.h) borrows it: with a
// connection open (the modem's DCD), the modem is taken out of it with +++,
// which leaves it open, asked for its echo and reply settings (ATI5), given
// the job, and put back with them and ATO. Meanwhile the connection stands
// still: what the machine sends waits (lineshare_put says no), what the other
// end sends waits in the modem, but for the packets Zimodem's command mode
// hands out ("[ 1 45 123 ]", CR LF and 45 bytes), which are the port's too.
// Its answers to us are not. A connection lost meanwhile is told the machine
// as the modem does, with NO CARRIER.
//
// The +++ is data too: the other end gets it. A program that is in command
// mode itself with a connection open (its own +++) loses the connection to a
// job, as Zimodem hangs up on +++ there. Without the DCD (io carrier NULL) an
// open connection is not known, and the job ends it (printjob.h's attention).
//
// The one line there is: its state is static, as printjob_io_t's functions
// have no context.

#include <stdbool.h>
#include <stdint.h>

#include "printjob.h"

// modem: the line. Its carrier must be the connection's, whoever opened it.
void lineshare_init(const printjob_io_t *modem);

// The printer's settings, and whether the port has the line too; false: the
// line is the printer's alone, as with a printjob_t of its own.
void lineshare_configure(const printjob_config_t *cfg, bool port);

// The port: a byte that arrived, if one has; send one, false: not now.
bool lineshare_get(uint8_t *c);
bool lineshare_put(uint8_t c);

// The printer, as printjob_ready and printjob_put.
bool lineshare_ready(void);
void lineshare_print(uint8_t c, uint64_t now_us);

// Call often; also from a wait for the printer.
void lineshare_poll(uint64_t now_us);

// The job, for what it says of itself.
const printjob_t *lineshare_job(void);

// Whether the port's connection waits for a job.
bool lineshare_paused(void);

#endif
