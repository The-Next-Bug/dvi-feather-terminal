#ifndef M68KCONF__HEADER
#define M68KCONF__HEADER

// Musashi's configuration for our machines (upstream's file of this name is
// its defaults with their descriptions). MIT, as Musashi.

#include <stdint.h>

#define M68K_OPT_OFF 0
#define M68K_OPT_ON 1
#define M68K_OPT_SPECIFY_HANDLER 2

#define M68K_COMPILE_FOR_MAME M68K_OPT_OFF

// The 68000 and the 68020: the 68010 comes with the latter. The 030's and
// 040's own instructions need their MMU and FPU, which are not here.
#define M68K_EMULATE_010 M68K_OPT_ON
#define M68K_EMULATE_EC020 M68K_OPT_ON
#define M68K_EMULATE_020 M68K_OPT_ON
#define M68K_EMULATE_030 M68K_OPT_OFF
#define M68K_EMULATE_040 M68K_OPT_OFF

#define M68K_SEPARATE_READS M68K_OPT_OFF
#define M68K_SIMULATE_PD_WRITES M68K_OPT_OFF
// The interrupt stays until the machine takes it away (m68k_set_irq).
#define M68K_EMULATE_INT_ACK M68K_OPT_SPECIFY_HANDLER
#define M68K_INT_ACK_CALLBACK(A) M68K_INT_ACK_AUTOVECTOR
#define M68K_EMULATE_BKPT_ACK M68K_OPT_OFF
#define M68K_EMULATE_TRACE M68K_OPT_OFF
#define M68K_EMULATE_RESET M68K_OPT_OFF
#define M68K_CMPILD_HAS_CALLBACK M68K_OPT_OFF
#define M68K_RTE_HAS_CALLBACK M68K_OPT_OFF
#define M68K_TAS_HAS_CALLBACK M68K_OPT_OFF
#define M68K_ILLG_HAS_CALLBACK M68K_OPT_OFF
#define M68K_TRAP_HAS_CALLBACK M68K_OPT_OFF
#define M68K_EMULATE_FC M68K_OPT_OFF
#define M68K_MONITOR_PC M68K_OPT_OFF
#define M68K_INSTRUCTION_HOOK M68K_OPT_OFF
#define M68K_EMULATE_PREFETCH M68K_OPT_OFF
#define M68K_EMULATE_ADDRESS_ERROR M68K_OPT_OFF
#define M68K_LOG_ENABLE M68K_OPT_OFF
#define M68K_LOG_1010_1111 M68K_OPT_OFF
#define M68K_LOG_TRAP M68K_OPT_OFF
#define M68K_EMULATE_PMMU M68K_OPT_OFF
#define M68K_USE_64_BIT M68K_OPT_ON

// Ours (UPSTREAM.md).

// Every register kept before each instruction, for a bus error to put back.
#ifndef M68K_SAVE_REGISTERS
#define M68K_SAVE_REGISTERS M68K_OPT_OFF
#endif
// m68ki_instructions counts them.
#ifndef M68K_COUNT_INSTRUCTIONS
#define M68K_COUNT_INSTRUCTIONS M68K_OPT_ON
#endif
// Where the opcodes' 128 KB table is: SRAM, or the PSRAM.
#include "dvt_macros.h"
#if M68K_OPCODES_IN_PSRAM
#define M68K_OPCODE_INDEX_ATTR DVT_PSRAM_BSS(musashi)
#else
#define M68K_OPCODE_INDEX_ATTR
#endif

extern unsigned int m68ki_instructions;

// From the machine's memory functions, in an access: a bus error. It does not
// return: the instruction is left where it is.
void m68k_bus_error(unsigned int address, int write, int bytes);
// Whether the CPU waits for an interrupt (STOP), or has halted for good.
int m68k_stopped(void);
int m68k_halted(void);

#include "m68kmem.h"

#endif
