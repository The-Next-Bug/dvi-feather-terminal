// textcells' memory for a program that defines no textcells_memory of its
// own: in an object by itself, so the linker leaves this one out then.
#include "textcells.h"

textcells_memory_t *textcells_memory(void) {
	static textcells_memory_t memory;
	return &memory;
}
