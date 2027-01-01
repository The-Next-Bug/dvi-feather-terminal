/*
 * z80pack configuration for the TRS-80 (trs80.c), in place of a z80pack
 * machine's sim.h. Based on picosim's (z80pack, Copyright (C) 2024-2025 by
 * Udo Munk & Thomas Eberhardt, MIT license).
 */

#ifndef SIM_INC
#define SIM_INC

#define DEF_CPU Z80
#define EXCLUDE_I8080
#define CPU_SPEED 0	/* unlimited: the runner's speed is used */
#define UNDOC_INST	/* undocumented instructions */
#define NO_BUS_DMA	/* no device takes the bus (the disk controller does raise NMIs) */
#define INT_LEVEL	/* int_int stays up until trs80.c drops it */
#define HALT_WAITS	/* HALT is trs80_halt_wait, with interrupts off too */

#ifndef PRIu64
#define PRIu64 "llu"
#endif

#endif /* !SIM_INC */
