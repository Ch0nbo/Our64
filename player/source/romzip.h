/* Our64 player: N64 ROMs kept in .zip files (design 2026-12-10). One game
 * per zip: the first entry named .z64, .n64 or .v64. Stored or deflated
 * entries; zip64 sizes and end records, but no zip of 4 GB or more; no
 * passwords. Plain C and zlib, so tests/ runs it on the PC. */
#ifndef OUR64_ROMZIP_H
#define OUR64_ROMZIP_H
#include <stdint.h>
#include <zlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#define ROMZIP_MAX 0x0FC00000u /* 252 MB, the N64's cartridge space (PI domain 0x10000000-0x1FBFFFFF): no ROM is larger. ROM hacks pass 64 MB (B3313: 96 MB) */

enum {
	ROMZIP_OK,
	ROMZIP_READ,     /* the file could not be read, or no memory */
	ROMZIP_NOT_ZIP,  /* no zip directory at its end (or one past 4 GB), and it does not start like a zip */
	ROMZIP_NO_ROM,   /* no .z64, .n64 or .v64 inside */
	ROMZIP_METHOD,   /* packed some way other than stored or deflate */
	ROMZIP_PASSWORD, /* encrypted */
	ROMZIP_TOO_BIG,  /* larger than ROMZIP_MAX */
	ROMZIP_DAMAGED,  /* its data does not unpack to its size, or its CRC32 differs */
};

/* Reads n bytes at offset at; the number read. ctx is the caller's. */
typedef int (*romzip_read_fn)(void *ctx, uint32_t at, void *buf, uint32_t n);

typedef struct {
	char name[128];       /* as stored, folders included, cut to 127 bytes */
	uint16_t method, flags;
	uint32_t crc, packed, size;
	uint32_t data_at;     /* where its packed data starts in the zip */
} romzip_entry;

int romzip_is_zip_name(const char *file); /* ends in .zip, any case */
int romzip_is_rom_name(const char *file); /* ends in .z64, .n64 or .v64; not a Mac's ._ file */

/* The game's entry in a zip of zip_size bytes: ROMZIP_OK, READ, NOT_ZIP, NO_ROM,
 * TOO_BIG (a zip64 size past 4 GB) or DAMAGED (its directory points past the
 * end, its zip64 field is missing or cut short, or it starts like a zip,
 * PK\3\4, but has no end record: cut short). The entry's sizes and offset
 * may be zip64 ones (its directory's 0xFFFFFFFF, the values in its zip64
 * extra field), and its directory's in a zip64 end record when they fit in
 * 32 bits (else NOT_ZIP; a locator pointing wrong is DAMAGED). */
int romzip_find(romzip_read_fn rd, void *ctx, uint32_t zip_size, romzip_entry *e);
/* ROMZIP_OK when e can be unpacked, else why not: PASSWORD, METHOD, TOO_BIG, DAMAGED. */
int romzip_check(const romzip_entry *e);
/* e's first 64 bytes unpacked (the header): ROMZIP_OK or why not. */
int romzip_peek(romzip_read_fn rd, void *ctx, const romzip_entry *e, unsigned char first64[64]);

/* Unpacking in pieces: begin, feed the packed bytes in order in any sizes, end.
 * Feed exactly e->packed bytes in all: input past e->size is DAMAGED for a
 * stored entry and ignored after a deflate stream's end. in must not point
 * into dest (stored data is copied there). Once begin or a feed fails, every
 * later feed and end returns that same error and touches nothing; call end
 * on every path all the same (it releases zlib's state). */
typedef struct {
	z_stream z;
	const romzip_entry *e;
	uint8_t *dest;   /* e->size bytes */
	uint32_t out;    /* bytes unpacked so far */
	uint32_t crc;
	int check_crc, ended;
	int failed;      /* the first error from begin or a feed, then returned by all */
} romzip_unpack;
int romzip_unpack_begin(romzip_unpack *u, const romzip_entry *e, uint8_t *dest, int check_crc);
int romzip_unpack_feed(romzip_unpack *u, const void *in, uint32_t n);
int romzip_unpack_end(romzip_unpack *u); /* ROMZIP_OK when all of it came out (with its CRC32) */

/* stdio: ctx is a FILE *. */
int romzip_file_read(void *file, uint32_t at, void *buf, uint32_t n);
/* path's entry and, with first64, its header: opens, finds, peeks, closes.
 * The entry is checked (romzip_check) only when first64 is given: callers
 * that pass NULL and then unpack must call romzip_check themselves.
 * *zip_size (may be NULL): the file's size, written on every path; 0 when
 * stat fails or the file is 4 GB or more. */
int romzip_open(const char *path, romzip_entry *e, unsigned char first64[64], uint32_t *zip_size);

/* For people, after "Our64 could not open <file>: " (OUR-0107). */
const char *romzip_reason(int r);
/* 1 when r means the zip can't be opened (OUR-0107: NOT_ZIP, NO_ROM, METHOD,
 * PASSWORD, TOO_BIG); 0 for OK and for a file that could not be read or is
 * damaged (READ, DAMAGED: OUR-0104, copy it again). */
int romzip_cant_open(int r);

#ifdef __cplusplus
}
#endif
#endif
