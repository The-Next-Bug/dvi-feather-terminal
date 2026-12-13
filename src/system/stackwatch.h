#ifndef STACKWATCH_H
#define STACKWATCH_H

// How much of core 0's stack was ever used: painted at the start, looked at
// from time to time. It is 2 KB, and 4 KB down to anything else (scratch Y
// below it is empty).

// First thing in main().
void stackwatch_paint(void);

// In bytes, since then; of how many there are.
unsigned stackwatch_used(void);
unsigned stackwatch_size(void);

#endif
