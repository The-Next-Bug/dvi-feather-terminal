#ifndef SDCARD_INTERNAL_H
#define SDCARD_INTERNAL_H

// What sdcard.c (the reads and writes, in SRAM) and sdinit.c (the card's
// start-up, cold code in flash: bd jey.20) share. Not for other users.

#include <stdbool.h>
#include <stdint.h>

#include "sdcard.h"

#define SD_SPI BOARD_SD_SPI_INST
#define INIT_HZ 400000     // the spec's limit until initialized
#define RUN_HZ 25000000    // default-speed cards
#define BLOCK 512

#define CMD0 0    // GO_IDLE_STATE
#define CMD8 8    // SEND_IF_COND
#define CMD9 9    // SEND_CSD
#define CMD16 16  // SET_BLOCKLEN
#define CMD12 12  // STOP_TRANSMISSION
#define CMD17 17  // READ_SINGLE_BLOCK
#define CMD18 18  // READ_MULTIPLE_BLOCK
#define CMD24 24  // WRITE_BLOCK
#define CMD25 25  // WRITE_MULTIPLE_BLOCK
#define CMD55 55  // APP_CMD
#define CMD58 58  // READ_OCR
#define ACMD41 41 // SD_SEND_OP_COND

#define R1_IDLE 0x01
#define R1_ILLEGAL 0x04
#define TOKEN_START 0xfe       // a block read, or written by CMD24
#define TOKEN_START_MULTI 0xfc // each block written by CMD25
#define TOKEN_STOP 0xfd        // ends CMD25

// One byte each way.
uint8_t sd_xfer(uint8_t out);
// Wait until the card stops holding DO low (busy), up to ms.
bool sd_wait_ready(uint32_t ms);
void sd_deselect(void);
bool sd_select_card(void);
// Send a command (selecting the card) and return its R1 response, 0xff on
// a timeout. The card stays selected for the rest of the transaction.
uint8_t sd_command(uint8_t cmd, uint32_t arg);
// A data block's token and len bytes, within ms.
bool sd_read_data(uint8_t *buf, unsigned len, uint32_t ms);

// sdinit.c: set the pins up (once) and start the card in SPI mode at the
// running speed; *blocks its size in 512-byte blocks (0: none).
sdcard_type_t sd_card_init(uint32_t *blocks);

#endif
