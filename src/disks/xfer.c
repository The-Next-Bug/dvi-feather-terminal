#include "xfer.h"

#include <stdbool.h>
#include <string.h>

#include "machine.h"
#include "xferfile.h"

#define CPM_EOF 0x1a
#define TEXT_NAME (XFER_NAME + 2) // NAME.EXT

static uint8_t pattern[XFER_NAME]; // the listing's
static bool writing;               // the open file

static uint8_t status_of(FRESULT r) {
	switch (r) {
	case FR_OK:
		return XFER_ST_OK;
	case FR_NO_FILE:
	case FR_NO_PATH:
		return XFER_ST_NOT_FOUND;
	case FR_EXIST:
		return XFER_ST_EXISTS;
	case FR_NOT_ENABLED:
	case FR_NOT_READY:
	case FR_INVALID_DRIVE:
	case FR_NO_FILESYSTEM:
		return XFER_ST_NO_VOLUME;
	case FR_INVALID_NAME:
		return XFER_ST_BAD;
	default:
		return XFER_ST_IO_ERROR;
	}
}

// A character CP/M takes in a name (and FAT in a short one): letters,
// digits and !#$%&'()-@^`{}~, as bit masks (strchr on the list compiles to
// over a kilobyte of compares once inlined into the name loops).
static bool name_char(uint8_t c) {
	if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
		return true;
	}
	if (c >= 0x20 && c < 0x40) {
		return 0x23fau >> (c - 0x20) & 1; // ! # $ % & ' ( ) -
	}
	if (c >= 0x40 && c < 0x80) {
		return 0x6800000140000001ull >> (c - 0x40) & 1; // @ ^ ` { } ~
	}
	return false;
}

// An FCB name (or pattern, with ?) from the Z80, upper-cased and without
// CP/M's attribute bits; false if it is not one.
static bool fcb_name(const uint8_t *in, uint8_t out[XFER_NAME], bool wild) {
	for (unsigned i = 0; i < XFER_NAME; ++i) {
		uint8_t c = in[i] & 0x7f;
		if (c >= 'a' && c <= 'z') {
			c = (uint8_t)(c - 'a' + 'A');
		}
		if (!(name_char(c) || c == ' ' || (wild && c == '?'))) {
			return false;
		}
		out[i] = c;
	}
	// Blanks only pad: none inside the name or the type.
	for (unsigned i = 1; i < XFER_NAME; ++i) {
		if (i != 8 && out[i] != ' ' && out[i - 1] == ' ') {
			return false;
		}
	}
	return out[0] != ' ';
}

// The FAT's NAME.EXT of an FCB name.
static void text_name(char text[TEXT_NAME], const uint8_t name[XFER_NAME]) {
	char *p = text;
	for (unsigned i = 0; i < 8 && name[i] != ' '; ++i) {
		*p++ = (char)name[i];
	}
	if (name[8] != ' ') {
		*p++ = '.';
		for (unsigned i = 8; i < XFER_NAME && name[i] != ' '; ++i) {
			*p++ = (char)name[i];
		}
	}
	*p = '\0';
}

// A FAT short name as an FCB name; false if CP/M could not take it.
static bool fat_name(const char *in, uint8_t out[XFER_NAME]) {
	memset(out, ' ', XFER_NAME);
	unsigned n = 0, end = 8; // where the next character goes, and the part's end
	for (const char *p = in; *p; ++p) {
		if (*p == '.' && end == 8) {
			n = 8;
			end = XFER_NAME;
			continue;
		}
		if (n >= end || !name_char((uint8_t)*p)) {
			return false;
		}
		out[n++] = (uint8_t)*p;
	}
	return out[0] != ' ';
}

static bool matches(const uint8_t name[XFER_NAME]) {
	for (unsigned i = 0; i < XFER_NAME; ++i) {
		if (pattern[i] != '?' && pattern[i] != name[i]) {
			return false;
		}
	}
	return true;
}

static uint8_t find_next(uint8_t *buf) {
	FILINFO info;
	for (;;) {
		const FRESULT r = xferfile_next(&info);
		if (r != FR_OK || !info.fname[0]) {
			return r == FR_OK ? XFER_ST_NOT_FOUND : status_of(r);
		}
		uint8_t name[XFER_NAME];
		if (!fat_name(info.fname, name) || !matches(name)) {
			continue;
		}
		memcpy(buf, name, XFER_NAME);
		uint32_t size = (uint32_t)info.fsize;
		for (unsigned i = 0; i < 4; ++i) {
			buf[XFER_NAME + i] = (uint8_t)(size >> 8 * i);
		}
		return XFER_ST_OK;
	}
}

// Cut the file being written at the first ^Z of its last record.
static uint8_t cut_at_eof(FIL *file, uint8_t *buf) {
	FSIZE_t size = f_size(file);
	if (!size) {
		return XFER_ST_OK;
	}
	FSIZE_t start = (size - 1) / XFER_RECORD * XFER_RECORD;
	UINT got;
	FRESULT r = f_lseek(file, start);
	if (r == FR_OK) {
		r = f_read(file, buf, (UINT)(size - start), &got);
	}
	if (r != FR_OK) {
		return status_of(r);
	}
	for (UINT i = 0; i < got; ++i) {
		if (buf[i] == CPM_EOF) {
			r = f_lseek(file, start + i);
			if (r == FR_OK) {
				r = f_truncate(file);
			}
			return status_of(r);
		}
	}
	return XFER_ST_OK;
}

uint8_t xfer_command(uint8_t cmd, uint8_t volume, uint8_t *buf) {
	uint8_t name[XFER_NAME];
	char text[TEXT_NAME];
	FIL *file = xferfile_file();
	FRESULT r;
	switch (cmd) {
	case XFER_RESET:
		xfer_reset();
		return XFER_ST_OK;
	case XFER_FIND_FIRST:
		xferfile_list_close();
		if (!fcb_name(buf, pattern, true)) {
			return XFER_ST_BAD;
		}
		r = xferfile_list(volume, NULL);
		return r == FR_OK ? find_next(buf) : status_of(r);
	case XFER_FIND_NEXT:
		return find_next(buf);
	case XFER_OPEN:
	case XFER_CREATE:
		if (!fcb_name(buf, name, false)) {
			return XFER_ST_BAD;
		}
		text_name(text, name);
		writing = cmd == XFER_CREATE;
		return status_of(xferfile_open(volume, text, writing ? FA_CREATE_NEW | FA_WRITE | FA_READ : FA_READ));
	case XFER_READ: {
		if (!file || writing) {
			return XFER_ST_BAD;
		}
		UINT got;
		r = f_read(file, buf, XFER_RECORD, &got);
		if (r != FR_OK) {
			return status_of(r);
		}
		if (!got) {
			return XFER_ST_EOF;
		}
		memset(buf + got, CPM_EOF, XFER_RECORD - got);
		return XFER_ST_OK;
	}
	case XFER_WRITE: {
		if (!file || !writing) {
			return XFER_ST_BAD;
		}
		UINT put;
		r = f_write(file, buf, XFER_RECORD, &put);
		if (r != FR_OK) {
			return status_of(r);
		}
		return put == XFER_RECORD ? XFER_ST_OK : XFER_ST_IO_ERROR; // the volume is full
	}
	case XFER_CLOSE:
		return status_of(xferfile_close());
	case XFER_CLOSE_TEXT: {
		uint8_t st = file && writing ? cut_at_eof(file, buf) : XFER_ST_OK;
		uint8_t closed = status_of(xferfile_close());
		return st != XFER_ST_OK ? st : closed;
	}
	case XFER_DELETE:
		if (!fcb_name(buf, name, false)) {
			return XFER_ST_BAD;
		}
		text_name(text, name);
		return status_of(xferfile_remove(volume, text));
	default:
		return XFER_ST_BAD;
	}
}
