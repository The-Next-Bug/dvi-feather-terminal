#include "stackwatch.h"

#include <stdint.h>

#define PAINT 0x5ac3a55au

extern uint32_t __scratch_y_end__[], __StackTop[]; // the linker's: free memory, the stack's top

void __attribute__((noinline)) stackwatch_paint(void) {
	uint32_t *end = (uint32_t *)__builtin_frame_address(0) - 32; // below this function's own use
	for (volatile uint32_t *p = __scratch_y_end__; p < end; ++p) {
		*p = PAINT;
	}
}

unsigned stackwatch_used(void) {
	const uint32_t *p = __scratch_y_end__;
	while (p < __StackTop && *p == PAINT) {
		++p;
	}
	return (unsigned)((uintptr_t)__StackTop - (uintptr_t)p);
}

unsigned stackwatch_size(void) {
	return (unsigned)((uintptr_t)__StackTop - (uintptr_t)__scratch_y_end__);
}
