#ifndef DRIVES_H
#define DRIVES_H

// Disk drives for an emulated machine: image files on the FatFs volume,
// mounted by name. What the disks are is the firmware's (bd c0e.8): it
// gives drives_init a description once (the directory on the card, the
// images' extension, the formats, the drives and what each takes). The CP/M machine's is cpmdisks.c.
//
// An image is flat: sectors of one size, in order (track, side, sector),
// the format told by the file's size. Callers ask for a sector by its
// track, side and number and get its data with its attributes
// (drives_sector_t), never a place in the file: an image that keeps more
// (a TRS-80's deleted-data marks, mixed densities) can come in behind the
// same calls.
//
// The image files stay open while mounted; drives_poll flushes written
// data a quarter of a second after the first unflushed write, drives_flush
// at once. The assignments are kept in DRIVES.CFG in the directory.
// Portable C (FatFs), host-tested. drives.c has the sector I/O, which runs
// from SRAM; drivemount.c (mounting, creating) and drivecfg.c (the image
// list, the configuration, the sets) are cold code, in flash.
//
// The RAM disk (bd 1ls.20): on boards with PSRAM, memory the platform
// gives (drives_set_ramdisk) is a drive image named RAMDISK, mounted,
// listed and saved in DRIVES.CFG and the sets like the card's (an image
// file of that name is never used: the name is the RAM disk's).
// Its format is the largest that fits; it starts blank and
// keeps its contents while the board runs (unmounts and the machine's
// reset too), not over a power-off or reboot. FatFs is not involved.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DRIVES 8          // the most drives a firmware can have
#define DRIVES_NAME_MAX 8 // 8.3 base names
#define DRIVES_LIST_MAX 64 // images drives_list returns at most
#define DRIVES_PATH_MAX 40 // any path drives_image_path and the sets make

// A format: its place in the firmware's table, from 1.
typedef uint8_t drives_format_t;
#define DRIVES_NONE 0 // nothing mounted (or not an image)

typedef struct {
	const char *name;       // "8\" floppy", "4 MB disk"
	const char *short_name; // "FD", "4MB"
	uint16_t tracks, sides, sectors; // sectors: on one side of a track
	uint16_t sector_size;   // 128, 256 or 512 bytes
	uint8_t first_sector;   // the first sector's number, 0 or 1
	bool mfm;               // double density (an attribute, no more)
	uint32_t size;          // the image's: tracks x sides x sectors x sector_size
} drives_geometry_t;

// A drives_geometry_t, its size worked out.
#define DRIVES_GEOMETRY(name, short_name, tracks, sides, sectors, sector_size, first_sector, mfm) \
	{name, short_name, tracks, sides, sectors, sector_size, first_sector, mfm, \
		(uint32_t)(tracks) * (sides) * (sectors) * (sector_size)}

// A drive (bd c0e.10.1). They are numbered from 0 here, in the order of the
// description; what the machine calls them is in unit, so its disk
// controller or BIOS finds its drive with drives_of_unit. A machine with
// different kinds of drives gives each the formats it takes, e.g. a PC
//   {"A", DRIVES_TAKES(PC_360) | DRIVES_TAKES(PC_1440), .unit = 0x00},
//   {"HD0", DRIVES_TAKES(PC_HD), .unit = 0x80, .fixed = true},
#define DRIVES_LABEL_MAX 3
typedef struct {
	const char *label; // capitals and digits: "A", "HD0"; "A:" on the screen,
	                   // "A=" in DRIVES.CFG and the sets, so never changed
	uint32_t formats;  // DRIVES_TAKES of each format it takes
	uint8_t unit;      // the machine's own number for it
	bool fixed;        // the machine cannot have the disk changed under it:
	                   // after a change the program restarts the machine
	const char *image; // mounted when there is no DRIVES.CFG, or NULL
} drives_slot_t;

#define DRIVES_TAKES(format) (1u << (format)) // formats 1 to 31
#define DRIVES_TAKES_ANY (~0u)

typedef struct {
	const char *dir; // on the card, one level, 8 characters at most: "/DISKS80"
	const char *ext; // the images' extension: "DSK"
	uint8_t drives;  // how many in slots, 1 to DRIVES
	uint8_t formats; // how many in geometry
	uint8_t blank;   // what a new disk (and the RAM disk) is filled with
	// The formats, number 1 first. No two of one size: it tells them apart.
	const drives_geometry_t *geometry;
	const drives_slot_t *slots;
} drives_config_t;

// The firmware's disks; config stays in use. Before all else here (until
// then there are no drives: every call is safe and finds nothing).
// Unmounts what another description left mounted, and drops the RAM disk.
void drives_init(const drives_config_t *config);

unsigned drives_count(void);  // the firmware's drives
const drives_slot_t *drives_slot(unsigned drive); // NULL past them
// The drive the machine calls unit, DRIVES if none.
unsigned drives_of_unit(unsigned unit);
// Whether drive takes images of format f.
bool drives_takes(unsigned drive, drives_format_t f);
const char *drives_dir(void); // its directory on the card
const char *drives_ext(void); // its images' extension
// Make the directory if it is not there.
bool drives_make_dir(void);
// The path of the image upper (as from drives_normalize).
void drives_image_path(char path[DRIVES_PATH_MAX], const char *upper);

// The geometry of format f, NULL for DRIVES_NONE or one not in the table.
const drives_geometry_t *drives_geometry(drives_format_t f);

// The largest format whose image fits in size bytes, DRIVES_NONE if none.
drives_format_t drives_format_fit(size_t size);

typedef enum {
	DRIVES_OK,
	DRIVES_NOT_FOUND,  // no such image
	DRIVES_BAD_IMAGE,  // not one of the image sizes
	DRIVES_IN_USE,     // mounted on another drive
	DRIVES_WRONG_KIND, // of a format the drive does not take
	DRIVES_EXISTS,     // drives_create, drives_rename: the name is taken
	DRIVES_IO_ERROR,
	DRIVES_RESERVED,   // drives_remove, drives_rename: RAMDISK is no card file
} drives_result_t;

// Mount the image name (case-insensitive, without the extension), or the
// RAM disk for RAMDISK, on drive (from 0), unmounting what was there.
drives_result_t drives_mount(unsigned drive, const char *name);
void drives_unmount(unsigned drive);
void drives_unmount_all(void);

// Mount the description's default images on the drives that are empty.
// Returns false if none of those drives was.
bool drives_mount_defaults(void);

// The mounted image's name (upper case), or NULL; its format.
const char *drives_name(unsigned drive);
drives_format_t drives_format(unsigned drive);

// How many images have been mounted on drive (mod 256): it changes with
// every mount, so a system can tell another image from the one it logged
// in, even of the same format (port 8).
uint8_t drives_mounts(unsigned drive);

// Progress of a long write: done of total bytes.
typedef void (*drives_progress_t)(void *ctx, uint32_t done, uint32_t total);

// Create the image name as a blank (formatted, empty) disk of format f
// (RAMDISK: DRIVES_EXISTS), writing buf_size bytes at a time from buf (scratch; a multiple of 512
// bytes and at least 512: bigger is faster, FatFs passes whole sectors on
// to the card). progress, if not NULL, is called after each write.
drives_result_t drives_create(const char *name, drives_format_t f, uint8_t *buf, size_t buf_size,
	drives_progress_t progress, void *ctx);

// The format of image name on the card (by its size), DRIVES_NONE if it is
// not there or not an image.
drives_format_t drives_image_format(const char *name);

// name (an image's, without extension) in upper case; false if it cannot be
// one (empty, over 8 characters, or . / \\ : * ? or a blank in it).
bool drives_normalize(const char *name, char upper[DRIVES_NAME_MAX + 1]);

// The images in the directory and the RAM disk (base names, sorted), up to max
// (drivecfg.c, as the configuration and sets below).
unsigned drives_list(char names[][DRIVES_NAME_MAX + 1], unsigned max);

#define DRIVES_RAMDISK "RAMDISK"

// Delete the image name, unmounted first where it is mounted
// (DRIVES.CFG saved then). The sets naming it are left as they are: a set
// leaves out a disk that is not on the card. (bd ajr)
drives_result_t drives_remove(const char *name);

// Rename image from to to (both case-insensitive, without extension): mounted,
// it is mounted again on its drive under the new name (DRIVES.CFG saved),
// and the sets naming it name the new one.
drives_result_t drives_rename(const char *from, const char *to);

// Make memory (at least drives_geometry(f)->size bytes) the RAM disk of
// format f, blank; NULL or DRIVES_NONE: none (unmounted where mounted).
void drives_set_ramdisk(uint8_t *memory, drives_format_t f);

// The RAM disk's format, DRIVES_NONE without one.
drives_format_t drives_ramdisk_format(void);

// Sector I/O. The status: the values are z80pack's FDC codes (sd-fdc.h),
// which the CP/M machine hands on to the Z80 as they are.
typedef enum {
	DRIVES_ST_OK = 0,
	DRIVES_ST_DRIVE = 1,   // no such drive
	DRIVES_ST_NO_DISK = 2, // nothing mounted
	DRIVES_ST_SEEK = 3,    // card errors: seeking,
	DRIVES_ST_READ = 4,    // reading,
	DRIVES_ST_WRITE = 5,   // writing
	DRIVES_ST_TRACK = 8,   // no such track (or side)
	DRIVES_ST_SECTOR = 9,  // no such sector on the track
	DRIVES_ST_ATTR = 16,   // ours: the image cannot keep a sector like this
} drives_status_t;

// A sector's attributes. A flat image has the same for all its sectors.
typedef struct {
	uint16_t size; // bytes
	bool mfm;      // double density
	bool deleted;  // a deleted-data address mark: never on a flat image
} drives_sector_t;

// Read the sector into buf, which has room for room bytes, and its
// attributes into attr (if not NULL). A sector larger than room is
// DRIVES_ST_ATTR, with attr set and buf untouched: room 0 asks for the
// attributes alone.
uint8_t drives_read_sector(unsigned drive, unsigned track, unsigned side, unsigned sector,
	uint8_t *buf, size_t room, drives_sector_t *attr);

// Write the sector. attr NULL: like the one there, buf holding its whole
// size. Attributes the image cannot keep are DRIVES_ST_ATTR and nothing is
// written, so that the caller decides what is lost.
uint8_t drives_write_sector(unsigned drive, unsigned track, unsigned side, unsigned sector,
	const uint8_t *buf, const drives_sector_t *attr);

// Flush written data once it has waited long enough (now_ms: a
// millisecond clock); drives_flush: now. Returns false on a write error.
void drives_poll(uint32_t now_ms);
bool drives_flush(void);

// The drives accessed since the last call, bit d for drive d (for activity
// lights).
uint8_t drives_activity(void);

// DRIVES.CFG in the directory: save the assignments; load them (unmounting
// all first). Without the file, load mounts the default images, if there,
// and returns false.
void drives_save_config(void);
bool drives_load_config(void);

// Named drive sets (bd f8w.6): SETS/<SET>.SET in the directory, a set of
// images for the drives in DRIVES.CFG's form (A=CPM22, a line a drive, A= for
// none), so they can be written on a PC too. SET-UP's Drives panel picks,
// saves and removes them; the monitor only knows the current mounts.
#define DRIVES_SETS_MAX 16 // sets drives_sets returns at most

// A set name: 1-8 upper-case letters and digits.
bool drives_set_name_ok(const char *set);

// The sets on the card (sorted), up to max.
unsigned drives_sets(char names[][DRIVES_NAME_MAX + 1], unsigned max);

// A set's images ("" for none; names that are not image names are left
// out), whether or not they are on the card. False if it cannot be read.
bool drives_set_read(const char *set, char images[DRIVES][DRIVES_NAME_MAX + 1]);

// Write (create or replace) a set, making the SETS folder if needed.
bool drives_set_write(const char *set, const char images[DRIVES][DRIVES_NAME_MAX + 1]);

bool drives_set_remove(const char *set);

// What installing a program's built-in images on the card did, in images
// (a drive set that could not be written counts as failed), and its
// progress: done of total bytes of image name.
typedef struct {
	unsigned written, kept, failed;
} drives_installed_t;
typedef void (*drives_step_t)(void *ctx, const char *name, uint32_t done, uint32_t total);

#endif
