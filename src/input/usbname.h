#ifndef USBNAME_H
#define USBNAME_H

// Names of USB HID keyboard usages (page 07h): keyview's event lines, the
// TRS-80's keyboard page. Portable C. Cold code (ld/): call only after
// nvflash_retime, never on core 1.

#include <stddef.h>
#include <stdint.h>

// The key's name ("A", "Enter", "F12", "LShift", ...), or "" for a usage
// without one.
const char *usbname_key(uint8_t usage);

// The modifier bits (key_event_t.modifiers) as names separated by spaces
// into out ("" for none).
void usbname_modifiers(uint8_t modifiers, char *out, size_t size);

#endif
