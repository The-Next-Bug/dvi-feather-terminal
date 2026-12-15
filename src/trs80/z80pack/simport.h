/*
 * z80pack platform functions for the TRS-80 (trs80.c). z80pack reads the
 * clock once a run's T-states are over (tmax), and around port I/O and HALT;
 * only the first matters here, to end the run. The time it would measure is
 * the runner's business (runner.h), so it is always 0: no read of the
 * platform's clock for every IN and OUT.
 */

#ifndef SIMPORT_INC
#define SIMPORT_INC

#include <stdint.h>

#include "sim.h"
#include "simdefs.h"

extern void trs80_check_end(void);
extern void trs80_halt_wait(void);

static inline uint64_t get_clock_us(void) { trs80_check_end(); return 0; }
static inline void sleep_for_us(unsigned long time) { UNUSED(time); } /* the speed limit's */
/* Only HALT waits in milliseconds (without a front panel). */
static inline void sleep_for_ms(unsigned time) { UNUSED(time); trs80_halt_wait(); }

#endif /* !SIMPORT_INC */
