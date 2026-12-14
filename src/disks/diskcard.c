#include "diskcard.h"

#include <stdio.h>

#include "diskio.h"
#include "drives.h"
#include "scratch.h"
#include "sdformat.h"

// Until diskcard_init: no card.
static const char *no_info(void) {
	return NULL;
}
static const diskcard_config_t no_config = {.info = no_info, .no_card = "No SD card"};
static const diskcard_config_t *config = &no_config;
static FATFS fs;
static FRESULT result = FR_NOT_READY;

void diskcard_init(const diskcard_config_t *c) {
	config = c;
	result = FR_NOT_READY;
}

void diskcard_unmount(void) {
	if (config->closing) {
		config->closing();
	}
	drives_flush();
	drives_unmount_all();
	f_unmount("");
	result = FR_NOT_READY;
}

bool diskcard_mount(void) {
	diskcard_unmount();
	result = f_mount(&fs, "", 1);
	if (result == FR_OK) {
		drives_load_config();
	}
	return result == FR_OK;
}

bool diskcard_mounted(void) {
	return result == FR_OK;
}

FRESULT diskcard_error(void) {
	return result;
}

const char *diskcard_problem(void) {
	return !config->info() ? config->no_card
		: result != FR_OK ? "No FAT file system on the card: F formats it"
		: NULL;
}

static const char *fs_name(void) {
	switch (fs.fs_type) {
	case FS_FAT12:
		return "FAT12";
	case FS_FAT16:
		return "FAT16";
	case FS_FAT32:
		return "FAT32";
	default:
		return "FAT";
	}
}

void diskcard_found(char *text, size_t n) {
	const char *info = config->info();
	if (info) {
		snprintf(text, n, "%s, %s", info, diskcard_mounted() ? fs_name() : "no FAT file system on it");
	} else if (config->card_pins) {
		snprintf(text, n, "none found (%s)", config->card_pins);
	} else {
		snprintf(text, n, "none found");
	}
}

static bool card_sectors(uint32_t *sectors) {
	LBA_t n = 0;
	if (disk_ioctl(0, GET_SECTOR_COUNT, &n) != RES_OK) {
		return false;
	}
	*sectors = (uint32_t)n;
	return n != 0;
}

bool diskcard_text(char *text, size_t n) {
	uint32_t sectors;
	const char *info = config->info();
	if (!info || !card_sectors(&sectors)) {
		return false;
	}
	sdformat_t f;
	sdformat_choose(sectors, &f);
	snprintf(text, n, "%s, as %s", info, f.name);
	return true;
}

bool diskcard_format(uint8_t *buf) {
	uint32_t sectors;
	if (!card_sectors(&sectors)) {
		return false;
	}
	sdformat_t f;
	sdformat_choose(sectors, &f);
	diskcard_unmount();
	FRESULT r = sdformat_run("", &f, buf, SCRATCH_SIZE); // 8 sectors a write
	return diskcard_mount() && r == FR_OK;
}

FATFS *diskcard_fs(void) {
	return &fs;
}
