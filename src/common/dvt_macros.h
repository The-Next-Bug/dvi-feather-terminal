#ifndef DVT_MACROS_H
#define DVT_MACROS_H

// Small macros every library uses: one definition here, not one in each
// file. Header only (dvt_common's include directory).

// The elements of an array (not a pointer).
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

// A function kept in SRAM inside an object on the cold code list (ld/):
// the pico-sdk's __not_in_flash_func, for portable libraries, which do not
// include its headers. On the device the same section as the SDK's, under
// the same guard, so whichever header comes first the result is the same
// (never an empty one, which would leave the function in flash); on the
// host nothing, written as the SDK's host platform.h has it.
#ifndef __not_in_flash_func
#ifdef DVT_TESTING
#define __not_in_flash_func(func) func
#else
#define __not_in_flash_func(func_name) __attribute__((section(".time_critical." #func_name))) func_name
#endif
#endif

// A static variable in the PSRAM on the boards with one (PSRAM_BANKS), in
// SRAM elsewhere and on the host. Not zeroed by the boot: extram_clear
// (extram.h) does it, after nvflash_retime. For core 0's cold code only:
// never core 1, an interrupt handler, the start-up before extram_clear,
// or while the flash is written (check_sram_only.py looks for its
// addresses there). A PSRAM build without the chip stops at start-up
// (system_need_psram), as the SDK makes these addresses fault then.
#if PSRAM_BANKS && !defined(DVT_TESTING)
#define DVT_PSRAM_BSS(group) __attribute__((section(".psram_uninitialised." #group)))
#else
#define DVT_PSRAM_BSS(group)
#endif

#endif
