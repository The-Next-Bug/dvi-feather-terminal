#ifndef MAC_ADB_H
#define MAC_ADB_H

// The keyboard and the mouse on the Apple Desktop Bus (mac_adb.c), for Egret.

#include "mac.h"

void mac_adb_reset(void);
// A command with its data to a device: returns the bytes it answers with, in
// data; *there: whether a device has that address.
unsigned mac_adb_command(uint8_t command, const uint8_t *in, unsigned in_n, uint8_t data[8], bool *there);
// What a device has to tell (its register 0) with the command that asked for
// it; 0: nothing.
unsigned mac_adb_poll(uint8_t *command, uint8_t data[8]);

#endif
