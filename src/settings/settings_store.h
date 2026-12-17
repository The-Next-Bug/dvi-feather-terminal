#ifndef SETTINGS_STORE_H
#define SETTINGS_STORE_H

// The settings store (bd o62.7.1; docs/ideas/bios-setup.md 2c): one record
// every firmware on the board reads and writes, in two flash sectors used in
// turn, of tagged sections. Portable C, host-tested (test_settings_store);
// the flash is behind settings_slots_t.
//
// Record (little-endian): "DVTB", version u16 (SETTINGS_STORE_VERSION), body
// length u16 (at most SETTINGS_BODY_MAX), sequence u32, CRC-32 (crc32.h)
// over bytes 0-11 then the body, the body. Whatever follows it in its
// sector is erased (FFh).
//
// The body is items, each a tag u16 and a length u16, then length bytes of
// value: a field's, or, with SETTINGS_LIST in the tag, more items. At the
// top, sections (machine_tag.h): the platform's and the writer's machine's.
// In a section, its fields, the tag a key (01h-7FFFh) that is never reused
// or given another meaning. Tags 0000h and FFFFh are never used.
//
// Reading: the newer valid slot (both checked whole: header, CRC, every
// item's length inside its list, lists filled exactly, at most
// SETTINGS_DEPTH lists deep); the structs filled with their defaults, then
// with the fields the reader knows. It skips a section or key it does not
// know (another machine's section too), a field of the wrong length or
// kind, a choice not in its list, a text with a byte outside 20h-7Eh; of a
// tag repeated in a list, the first counts.
// Writing: every field the writer knows, sections by tag in the order of
// its table (platform sections first, its machine's last), fields by key;
// nothing it does not know, so another machine's section is dropped.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "machine_tag.h"

#define SETTINGS_STORE_VERSION 1
#define SETTINGS_HEADER_SIZE 16
#define SETTINGS_RECORD_MAX 1024 // four 256-byte flash pages
#define SETTINGS_BODY_MAX (SETTINGS_RECORD_MAX - SETTINGS_HEADER_SIZE)
#define SETTINGS_ITEM_HEADER 4
#define SETTINGS_LIST 0x8000u // in a tag: the value is items
#define SETTINGS_DEPTH 3      // lists, the body counted: the body, a section, a group in it
#define SETTINGS_STORE_SLOTS 2

typedef struct {
	uint16_t tag;    // SETTINGS_LIST: the value is items
	uint16_t length; // of the value
} settings_item_t;

typedef enum {
	SETTINGS_KIND_CHOICE,  // 1 byte: one of the field's values
	SETTINGS_KIND_TEXT,    // 0 to max bytes, 20h-7Eh; in RAM char[max + 1], NUL-padded
	SETTINGS_KIND_ADDRESS, // 4 bytes: an IPv4 address, first byte first
} settings_kind_t;

// A field of a section: where it is, offset bytes into data, or into the
// section's struct where data is NULL (a section whose fields are in
// several structs, as bios-ui's widgets sharing one have them).
typedef struct {
	uint16_t key; // 0001h-7FFFh
	uint8_t kind; // settings_kind_t
	uint8_t max;  // a text's longest
	uint16_t offset;
	const uint8_t *values; // a choice's values; NULL: any byte
	uint8_t n_values;
	void *data; // NULL: the section's
} settings_store_field_t;

// A section: its fields, its struct, its defaults (NULL: the caller
// sets them before a load).
typedef struct {
	uint16_t tag; // machine_tag.h's SETTINGS_SECTION_*
	const settings_store_field_t *fields;
	uint8_t n;
	void *data;
	void (*defaults)(void *data);
} settings_section_t;

// What a firmware reads and writes: the platform's sections, by tag, then
// its machine's.
typedef struct {
	const settings_section_t *sections;
	unsigned n;
} settings_schema_t;

// The two slots (flash sectors), as the firmware or a test has them.
typedef struct {
	// Slot i's first SETTINGS_RECORD_MAX bytes.
	const uint8_t *(*read)(void *ctx, unsigned slot);
	// Erase slot i, then write rec (SETTINGS_RECORD_MAX bytes) at its
	// start; whether it reads back the same.
	bool (*write)(void *ctx, unsigned slot, const uint8_t *rec);
	void *ctx;
} settings_slots_t;

// Whether rec (SETTINGS_RECORD_MAX bytes) holds a valid record; its
// sequence number, body and its length.
bool settings_store_valid(const uint8_t *rec, uint32_t *seq, const uint8_t **body, unsigned *len);

// The slot with the newer valid record (-1: neither), and where the next
// save goes with which sequence number.
typedef struct {
	unsigned slot;
	uint32_t seq;
} settings_store_target_t;
int settings_store_newest(const uint8_t *const slots[SETTINGS_STORE_SLOTS], settings_store_target_t *next);

// Every section's defaults, then a valid body's fields.
void settings_store_decode(const settings_schema_t *schema, const uint8_t *body, unsigned len);

// The sections the last decode (or load) found in the record: bit i for the
// schema's section i (at most 32). A section a firmware wrote before it had
// that section is missing, and its values are the defaults: the caller may
// take them from elsewhere (an older record).
extern uint32_t settings_store_found;

// A whole record of the schema's structs into rec (SETTINGS_RECORD_MAX
// bytes, erased after it); false if it does not fit.
bool settings_store_encode(const settings_schema_t *schema, uint32_t seq, uint8_t *rec);

// The structs from the newer slot; false: there was no valid record, and
// they are the defaults.
bool settings_store_load(const settings_schema_t *schema, const settings_slots_t *slots);

// The structs into the slot not holding the newer record; false: it did
// not fit or did not read back, and the other slot is as it was.
bool settings_store_save(const settings_schema_t *schema, const settings_slots_t *slots);

#endif
