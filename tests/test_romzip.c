/* PC tests for player/source/romzip.c: ROMs in .zip files. The zips are
 * built here with zlib, entry by entry. */
#include "romzip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

static int g_failed, g_run;
#define CHECK(cond) do { if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failed++; return; } } while (0)
#define RUN(t) do { g_run++; printf("%s\n", #t); t(); } while (0)

/* ---- a zip built in memory ---- */
typedef struct { uint8_t *p; uint32_t n, cap; } buf;
static void put(buf *b, const void *d, uint32_t n)
{
	if (b->n + n > b->cap) { b->cap = (b->n + n) * 2 + 1024; b->p = realloc(b->p, b->cap); }
	memcpy(b->p + b->n, d, n); b->n += n;
}
static void put16(buf *b, uint32_t v) { uint8_t x[2] = { v, v >> 8 }; put(b, x, 2); }
static void put32(buf *b, uint32_t v) { uint8_t x[4] = { v, v >> 8, v >> 16, v >> 24 }; put(b, x, 4); }

typedef struct {
	const char *name; const uint8_t *data; uint32_t size;
	int method;         /* 0 stored, 8 deflate, else written as is with the data stored */
	int flags;          /* 1: encrypted, 8: sizes in a data descriptor (local header's are 0) */
	int flip;           /* flip a byte of the packed data after the CRC is taken: 1 the middle one, 2 the first */
	uint32_t name_len;  /* 0: strlen(name); else this many bytes (a name with a NUL in it) */
} zentry;

/* The central directory's zip64 sizes (some tools write them even for small
 * files): bits of g_zip64 are the fields written as 0xFFFFFFFF with their
 * value in a zip64 extra field (id 0x0001), in the spec's order: 1 the size,
 * 2 the packed size, 4 the local header's offset. 8: a timestamp field
 * (0x5455) before it. 16: the zip64 field cut 8 bytes short. 32: no zip64
 * field at all. 64: the size written in it as more than 4 GB. 128: a zip64
 * end record and its locator (PK\6\6, PK\6\7) hold the count, directory size
 * and offset, the end record 0xFFFF and 0xFFFFFFFF. With 128, the locator
 * points: 256 past itself, 512 at the directory (not PK\6\6); 1024: the zip64
 * record's directory offset past 4 GB. */
static int g_zip64;

/* A zip of the entries, with an optional comment; *size its length. */
static uint8_t *make_zip(const zentry *es, int k, const char *comment, uint32_t *size)
{
	buf z = { 0 }, cd = { 0 };
	for (int i = 0; i < k; i++) {
		const zentry *e = &es[i];
		uint32_t crc = crc32(0, e->data, e->size), packed = e->size;
		uint8_t *data = (uint8_t *)e->data, *owned = NULL;
		if (e->method == 8) {
			z_stream s = { 0 };
			deflateInit2(&s, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
			owned = malloc(deflateBound(&s, e->size));
			s.next_in = (uint8_t *)e->data; s.avail_in = e->size;
			s.next_out = owned; s.avail_out = deflateBound(&s, e->size);
			deflate(&s, Z_FINISH);
			packed = s.total_out; deflateEnd(&s); data = owned;
		}
		if (e->flip) { if (!owned) { owned = malloc(packed); memcpy(owned, data, packed); data = owned; } data[e->flip == 2 ? 0 : packed / 2] ^= 0x5A; }
		const uint32_t local = z.n, nlen = e->name_len ? e->name_len : (uint32_t)strlen(e->name);
		const int dd = e->flags & 8;
		put32(&z, 0x04034b50); put16(&z, 20); put16(&z, e->flags); put16(&z, e->method);
		put16(&z, 0); put16(&z, 0);
		put32(&z, dd ? 0 : crc); put32(&z, dd ? 0 : packed); put32(&z, dd ? 0 : e->size);
		put16(&z, nlen); put16(&z, 0); put(&z, e->name, nlen);
		put(&z, data, packed);
		if (dd) { put32(&z, 0x08074b50); put32(&z, crc); put32(&z, packed); put32(&z, e->size); }
		const int z64 = g_zip64 & 7;
		buf x = { 0 }; /* the directory entry's extra fields */
		if (g_zip64 & 8) { put16(&x, 0x5455); put16(&x, 5); uint8_t t[5] = { 1, 2, 3, 4, 5 }; put(&x, t, 5); }
		if (z64 && !(g_zip64 & 32)) {
			buf f = { 0 };
			if (z64 & 1) { put32(&f, e->size); put32(&f, g_zip64 & 64 ? 1 : 0); }
			if (z64 & 2) { put32(&f, packed); put32(&f, 0); }
			if (z64 & 4) { put32(&f, local); put32(&f, 0); }
			if (g_zip64 & 16) f.n -= 8;
			put16(&x, 1); put16(&x, f.n); put(&x, f.p, f.n);
			free(f.p);
		}
		put32(&cd, 0x02014b50); put16(&cd, 45); put16(&cd, z64 ? 45 : 20); put16(&cd, e->flags); put16(&cd, e->method);
		put16(&cd, 0); put16(&cd, 0); put32(&cd, crc); put32(&cd, z64 & 2 ? 0xFFFFFFFFu : packed);
		put32(&cd, z64 & 1 ? 0xFFFFFFFFu : e->size);
		put16(&cd, nlen); put16(&cd, x.n); put16(&cd, 0); put16(&cd, 0); put16(&cd, 0); put32(&cd, 0);
		put32(&cd, z64 & 4 ? 0xFFFFFFFFu : local); put(&cd, e->name, nlen); put(&cd, x.p, x.n);
		free(x.p);
		free(owned);
	}
	const uint32_t cd_at = z.n, clen = comment ? (uint32_t)strlen(comment) : 0;
	put(&z, cd.p, cd.n);
	const int e64 = g_zip64 & 128;
	if (e64) {
		const uint32_t rec = z.n;
		put32(&z, 0x06064b50); put32(&z, 44); put32(&z, 0); /* size of the rest (8 bytes), made by 45, needs 45 */
		put16(&z, 45); put16(&z, 45); put32(&z, 0); put32(&z, 0); /* versions; disk, disk of the directory */
		put32(&z, k); put32(&z, 0); put32(&z, k); put32(&z, 0);   /* entries here, entries in all */
		put32(&z, cd.n); put32(&z, 0); put32(&z, cd_at); put32(&z, g_zip64 & 1024 ? 1 : 0);
		const uint32_t loc = z.n;
		put32(&z, 0x07064b50); put32(&z, 0);
		put32(&z, g_zip64 & 256 ? loc + 4 : g_zip64 & 512 ? cd_at : rec); put32(&z, 0); put32(&z, 1);
	}
	put32(&z, 0x06054b50); put16(&z, 0); put16(&z, 0); put16(&z, e64 ? 0xFFFF : k); put16(&z, e64 ? 0xFFFF : k);
	put32(&z, e64 ? 0xFFFFFFFFu : cd.n); put32(&z, e64 ? 0xFFFFFFFFu : cd_at); put16(&z, clen); if (clen) put(&z, comment, clen);
	free(cd.p);
	*size = z.n;
	return z.p;
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

typedef struct { const uint8_t *p; uint32_t n; } mem;
static int mem_read(void *ctx, uint32_t at, void *b, uint32_t n)
{
	const mem *m = ctx;
	if (at >= m->n) return 0;
	if (n > m->n - at) n = m->n - at;
	memcpy(b, m->p + at, n);
	return (int)n;
}

/* A ROM: an N64 header in byte order order (0 .z64, 1 .v64, 2 .n64), then bytes that compress. */
static uint8_t *make_rom(uint32_t size, int order)
{
	uint8_t *r = malloc(size);
	for (uint32_t i = 0; i < size; i++) r[i] = (uint8_t)((i * 7) ^ (i >> 9));
	static const uint8_t magic[3][4] = { { 0x80, 0x37, 0x12, 0x40 }, { 0x37, 0x80, 0x40, 0x12 }, { 0x40, 0x12, 0x37, 0x80 } };
	memcpy(r, magic[order], 4);
	return r;
}

static const uint8_t readme[] = "Thanks for downloading.\n";

static void names(void)
{
	CHECK(romzip_is_zip_name("Game (USA).zip") && romzip_is_zip_name("a.ZIP"));
	CHECK(!romzip_is_zip_name("Game.z64") && !romzip_is_zip_name("zip") && !romzip_is_zip_name("a.zip.txt"));
	CHECK(romzip_is_rom_name("Game.z64") && romzip_is_rom_name("dir/Game.N64") && romzip_is_rom_name("g.v64"));
	CHECK(!romzip_is_rom_name("readme.txt") && !romzip_is_rom_name("__MACOSX/._Game.z64") && !romzip_is_rom_name("._Game.z64"));
}

static void finds_the_rom_after_a_readme_and_in_a_folder(void)
{
	uint8_t *rom = make_rom(2 * 1024 * 1024, 0);
	zentry es[] = { { "readme.txt", readme, sizeof(readme), 0, 0, 0, 0 }, { "roms/Game (USA).z64", rom, 2 * 1024 * 1024, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	CHECK(!strcmp(e.name, "roms/Game (USA).z64") && e.method == 8 && e.size == 2 * 1024 * 1024);
	CHECK(e.crc == crc32(0, rom, 2 * 1024 * 1024));
	CHECK(e.data_at > 30 + sizeof(readme)); /* after the readme and the ROM's own local header */
	free(z); free(rom);
}

static void a_comment_at_the_end_is_skipped(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 20, 0, 0, 0, 0 } };
	char comment[3000]; memset(comment, 'c', sizeof(comment) - 1); comment[sizeof(comment) - 1] = 0;
	uint32_t n; uint8_t *z = make_zip(es, 1, comment, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && e.size == 1 << 20);
	free(z); free(rom);
}

static void sizes_only_in_the_directory_are_used(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 20, 8, 8, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && e.size == 1 << 20 && e.packed > 0);
	free(z); free(rom);
}

static void no_rom_and_not_a_zip(void)
{
	zentry es[] = { { "readme.txt", readme, sizeof(readme), 0, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_NO_ROM);
	static const uint8_t junk[4096] = { 1, 2, 3 };
	mem j = { junk, sizeof(junk) };
	CHECK(romzip_find(mem_read, &j, sizeof(junk), &e) == ROMZIP_NOT_ZIP);
	mem tiny = { junk, 10 };
	CHECK(romzip_find(mem_read, &tiny, 10, &e) == ROMZIP_NOT_ZIP);
	free(z);
}

/* A download stopped halfway: it starts like a zip (a local header, PK\3\4)
 * but its directory and end record never came. Damaged (copy it again), not
 * "not a zip". */
static void a_zip_cut_short_is_damaged(void)
{
	uint8_t *rom = make_rom(1 << 18, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 18, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	romzip_entry e;
	mem m = { z, n };
	CHECK(romzip_find(mem_read, &m, n - 30, &e) == ROMZIP_DAMAGED); /* its end record is gone */
	CHECK(romzip_find(mem_read, &m, n / 2, &e) == ROMZIP_DAMAGED);  /* half of it */
	CHECK(romzip_find(mem_read, &m, 10, &e) == ROMZIP_DAMAGED);     /* under an end record's 22 bytes */
	static const uint8_t pk12[64] = { 'P', 'K', 1, 2 };             /* a directory entry's signature first: not a zip's start */
	mem d = { pk12, sizeof(pk12) };
	CHECK(romzip_find(mem_read, &d, sizeof(pk12), &e) == ROMZIP_NOT_ZIP);
	char path[] = "/tmp/our64-romzip-XXXXXX"; /* romzip_open: the same, a 10-byte file too */
	const int fd = mkstemp(path);
	CHECK(fd >= 0);
	const int wrote = write(fd, z, n / 2) == (ssize_t)(n / 2);
	close(fd);
	const int r = wrote ? romzip_open(path, &e, NULL, NULL) : -1;
	const int t = wrote && !truncate(path, 10) ? romzip_open(path, &e, NULL, NULL) : -1;
	unlink(path);
	CHECK(r == ROMZIP_DAMAGED && t == ROMZIP_DAMAGED);
	free(z); free(rom);
}

static void a_comment_holding_the_end_records_bytes(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 8, 0, 0, 0 } };
	const char *comment = "ripped by PK\x05\x06 and friends, with thirty more bytes after it";
	uint32_t n; uint8_t *z = make_zip(es, 1, comment, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && !strcmp(e.name, "Game.z64"));
	free(z); free(rom);
}

static void n64_and_v64_found_and_a_macs_copy_skipped(void)
{
	uint8_t *rom = make_rom(1 << 16, 2);
	static const char *const names[] = { "Game.n64", "Game.V64" };
	for (int i = 0; i < 2; i++) {
		zentry es[] = { { names[i], rom, 1 << 16, 0, 0, 0, 0 } };
		uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
		mem m = { z, n };
		romzip_entry e;
		const int r = romzip_find(mem_read, &m, n, &e);
		free(z);
		CHECK(r == ROMZIP_OK && !strcmp(e.name, names[i]));
	}
	static const uint8_t details[] = "Mac file details";
	zentry es[] = { { "__MACOSX/._Game.z64", details, sizeof(details), 0, 0, 0, 0 }, { "Game.z64", rom, 1 << 16, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && !strcmp(e.name, "Game.z64") && e.size == 1 << 16);
	free(z); free(rom);
}

static void a_rom_name_over_255_bytes(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	romzip_entry e;
	char longrom[301]; memset(longrom, 'g', 296); memcpy(longrom + 296, ".z64", 5); /* 300 bytes */
	zentry es[] = { { longrom, rom, 1 << 16, 0, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && strlen(e.name) == 127 && !strncmp(e.name, longrom, 127));
	free(z); free(rom);
}

static void a_long_folder_whose_first_255_end_in_z64(void)
{
	romzip_entry e;
	char folder[400]; memset(folder, 'f', 251); memcpy(folder + 251, ".z64", 4); /* its first 255 end in .z64 */
	memset(folder + 255, 'f', 45); strcpy(folder + 300, "/readme.txt");
	zentry es[] = { { folder, readme, sizeof(readme), 0, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_NO_ROM);
	free(z);
}

static void a_nul_in_a_name(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	romzip_entry e;
	zentry es[] = { { "game.z64\0.txt", rom, 1 << 16, 0, 0, 0, 13 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_NO_ROM);
	free(z); free(rom);
}

static void a_directory_pointing_past_the_end_is_damaged(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 0, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	uint8_t *cd = z + rd32(z + n - 22 + 16); /* the one directory entry */
	const uint32_t local = rd32(cd + 42), packed = rd32(cd + 20);
	wr32(cd + 42, n - 10); /* its local header past the end */
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_DAMAGED);
	wr32(cd + 42, 0xFFFFFFF0u);
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_DAMAGED);
	wr32(cd + 42, local);
	wr32(cd + 20, n); /* its packed data running past the end */
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_DAMAGED);
	wr32(cd + 20, packed);
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	free(z); free(rom);
}

static void romzip_open_reads_a_file(void)
{
	uint8_t *rom = make_rom(1 << 18, 0);
	zentry es[] = { { "readme.txt", readme, sizeof(readme), 0, 0, 0, 0 }, { "Game (USA).z64", rom, 1 << 18, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
	char path[] = "/tmp/our64-romzip-XXXXXX";
	const int fd = mkstemp(path);
	CHECK(fd >= 0);
	const int wrote = write(fd, z, n) == (ssize_t)n;
	close(fd);
	romzip_entry e;
	uint32_t size = 0;
	unsigned char h[64];
	const int r = wrote ? romzip_open(path, &e, h, &size) : -1;
	unlink(path);
	CHECK(wrote && r == ROMZIP_OK && size == n && !memcmp(h, rom, 64));
	CHECK(!strcmp(e.name, "Game (USA).z64") && e.method == 8 && e.size == 1 << 18 && e.crc == crc32(0, rom, 1 << 18));
	size = 12345;
	CHECK(romzip_open("/tmp/our64-romzip-no-such-file.zip", &e, NULL, &size) == ROMZIP_READ && size == 0);
	char tiny[] = "/tmp/our64-romzip-XXXXXX"; /* a 2-byte file: not a zip, its size still given */
	const int tfd = mkstemp(tiny);
	CHECK(tfd >= 0);
	const int wrote2 = write(tfd, "PK", 2) == 2;
	close(tfd);
	size = 12345;
	const int r2 = wrote2 ? romzip_open(tiny, &e, NULL, &size) : -1;
	unlink(tiny);
	CHECK(wrote2 && r2 == ROMZIP_NOT_ZIP && size == 2);
	free(z); free(rom);
}

static void what_cannot_be_unpacked_says_why(void)
{
	romzip_entry e = { .method = 8, .size = 1 << 20, .packed = 1000 };
	CHECK(romzip_check(&e) == ROMZIP_OK);
	e.flags = 1; CHECK(romzip_check(&e) == ROMZIP_PASSWORD); e.flags = 0;
	e.method = 9; CHECK(romzip_check(&e) == ROMZIP_METHOD);   /* deflate64 */
	e.method = 14; CHECK(romzip_check(&e) == ROMZIP_METHOD);  /* LZMA */
	e.method = 8; e.size = ROMZIP_MAX + 1; CHECK(romzip_check(&e) == ROMZIP_TOO_BIG);
	e.method = 0; e.size = 1 << 20; e.packed = 1000; CHECK(romzip_check(&e) == ROMZIP_DAMAGED); /* stored: the two must agree */
	CHECK(romzip_reason(ROMZIP_PASSWORD)[0] && romzip_reason(ROMZIP_METHOD)[0] && romzip_reason(ROMZIP_OK)[0] == 0);
}

static void the_header_comes_out_in_each_byte_order(void)
{
	for (int order = 0; order < 3; order++)
		for (int method = 0; method <= 8; method += 8) {
			uint8_t *rom = make_rom(1 << 20, order);
			zentry es[] = { { "Game.z64", rom, 1 << 20, method, 0, 0, 0 } };
			uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
			mem m = { z, n };
			romzip_entry e; unsigned char h[64];
			CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
			CHECK(romzip_peek(mem_read, &m, &e, h) == ROMZIP_OK && !memcmp(h, rom, 64));
			free(z); free(rom);
		}
}

static void a_password_zip_has_no_header(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 20, 0, 1, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e; unsigned char h[64];
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	CHECK(romzip_peek(mem_read, &m, &e, h) == ROMZIP_PASSWORD);
	free(z); free(rom);
}

static void bad_deflate_data_peeks_as_damaged(void)
{
	romzip_entry e; unsigned char h[64];
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry flipped[] = { { "Game.z64", rom, 1 << 20, 8, 0, 2, 0 } }; /* the middle byte is past the 64 bytes' input */
	uint32_t n; uint8_t *z = make_zip(flipped, 1, NULL, &n);
	mem m = { z, n };
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	CHECK(romzip_peek(mem_read, &m, &e, h) == ROMZIP_DAMAGED);
	free(z);

	zentry shortrom[] = { { "Game.z64", rom, 10, 8, 0, 0, 0 } };
	z = make_zip(shortrom, 1, NULL, &n);
	m = (mem){ z, n };
	uint8_t *cd = z + rd32(z + n - 22 + 16);
	wr32(cd + 24, 1 << 20); /* the directory says 1 MB: the stream ends after 10 bytes */
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && e.size == 1 << 20);
	CHECK(romzip_peek(mem_read, &m, &e, h) == ROMZIP_DAMAGED);
	free(z);

	zentry whole[] = { { "Game.z64", rom, 1 << 20, 8, 0, 0, 0 } };
	z = make_zip(whole, 1, NULL, &n);
	m = (mem){ z, n };
	cd = z + rd32(z + n - 22 + 16);
	wr32(cd + 20, 0); /* no packed data */
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK && e.packed == 0);
	CHECK(romzip_peek(mem_read, &m, &e, h) == ROMZIP_DAMAGED);
	free(z); free(rom);
}

/* Unpacks the zip's game feeding piece bytes at a time; ROMZIP_ result, *out the ROM (free it). */
static int unpack_all(const uint8_t *z, uint32_t n, uint32_t piece, uint8_t **out, int check_crc)
{
	mem m = { z, n };
	romzip_entry e;
	*out = NULL;
	int r = romzip_find(mem_read, &m, n, &e);
	if (r) return r;
	uint8_t *dest = malloc(e.size), *in = malloc(piece);
	romzip_unpack u;
	r = romzip_unpack_begin(&u, &e, dest, check_crc);
	for (uint32_t at = 0; !r && at < e.packed; at += piece) {
		const uint32_t k = e.packed - at < piece ? e.packed - at : piece;
		mem_read(&m, e.data_at + at, in, k);
		r = romzip_unpack_feed(&u, in, k);
	}
	const int end = romzip_unpack_end(&u);
	free(in);
	*out = dest;
	return r ? r : end;
}

static void odd_pieces_unpack_the_same_rom(void)
{
	const uint32_t size = 3 * 1024 * 1024 + 123;
	uint8_t *rom = make_rom(size, 1);
	for (int method = 0; method <= 8; method += 8) {
		zentry es[] = { { "Game.v64", rom, size, method, 0, 0, 0 } };
		uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
		static const uint32_t pieces[] = { 1, 7, 4096, 1024 * 1024, 64 * 1024 * 1024 };
		for (unsigned p = 0; p < sizeof(pieces) / sizeof(pieces[0]); p++) {
			if (pieces[p] == 1 && method == 0) continue; /* a byte at a time through memcpy: slow, proves nothing new */
			uint8_t *out;
			CHECK(unpack_all(z, n, pieces[p], &out, 1) == ROMZIP_OK);
			CHECK(!memcmp(out, rom, size));
			free(out);
		}
		free(z);
	}
	free(rom);
}

static void flipped_bytes_are_damage(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	for (int method = 0; method <= 8; method += 8) {
		zentry es[] = { { "Game.z64", rom, 1 << 20, method, 0, 1, 0 } };
		uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
		uint8_t *out;
		CHECK(unpack_all(z, n, 65536, &out, 1) == ROMZIP_DAMAGED);
		free(out); free(z);
	}
	free(rom);
}

static void without_the_crc_a_stored_flip_passes(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 20, 0, 0, 1, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	uint8_t *out;
	CHECK(unpack_all(z, n, 65536, &out, 0) == ROMZIP_OK); /* the check is what catches it */
	free(out); free(z); free(rom);
}

static void a_short_stream_is_damage(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 20, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	uint8_t *dest = malloc(e.size);
	romzip_unpack u;
	CHECK(romzip_unpack_begin(&u, &e, dest, 1) == ROMZIP_OK);
	CHECK(romzip_unpack_feed(&u, z + e.data_at, e.packed / 2) == ROMZIP_OK); /* half of it, then the end */
	CHECK(romzip_unpack_end(&u) == ROMZIP_DAMAGED);
	free(dest); free(z); free(rom);
}

static void a_failed_begin_fails_feed_and_end_too(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 0, 1, 0, 0 } }; /* stored, with the password flag */
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	uint8_t *dest = malloc(e.size);
	memset(dest, 0xA5, e.size);
	romzip_unpack u;
	CHECK(romzip_unpack_begin(&u, &e, dest, 1) == ROMZIP_PASSWORD);
	CHECK(romzip_unpack_feed(&u, z + e.data_at, e.packed) == ROMZIP_PASSWORD);
	CHECK(romzip_unpack_end(&u) == ROMZIP_PASSWORD);
	int untouched = 1;
	for (uint32_t i = 0; i < e.size; i++) untouched &= dest[i] == 0xA5;
	CHECK(untouched);
	free(dest); free(z); free(rom);
}

static void stored_input_past_its_size_fails_the_end_too(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 0, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	uint8_t *dest = malloc(e.size);
	romzip_unpack u;
	CHECK(romzip_unpack_begin(&u, &e, dest, 1) == ROMZIP_OK);
	CHECK(romzip_unpack_feed(&u, z + e.data_at, e.packed) == ROMZIP_OK);
	CHECK(romzip_unpack_feed(&u, z, 1) == ROMZIP_DAMAGED); /* one byte more than its size */
	CHECK(romzip_unpack_end(&u) == ROMZIP_DAMAGED);
	free(dest); free(z); free(rom);
}

static void a_stream_one_byte_longer_than_its_size_is_damage(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	uint8_t *cd = z + rd32(z + n - 22 + 16);
	wr32(cd + 24, (1 << 16) - 1); /* the directory says one byte less */
	uint8_t *out;
	CHECK(unpack_all(z, n, 4096, &out, 0) == ROMZIP_DAMAGED);
	free(out);
	CHECK(unpack_all(z, n, 1 << 20, &out, 0) == ROMZIP_DAMAGED);
	free(out); free(z); free(rom);
}

static void bytes_after_a_deflate_streams_end_are_ignored(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	zentry es[] = { { "Game.z64", rom, 1 << 16, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	uint8_t *in = malloc(e.packed + 16), *dest = malloc(e.size);
	memcpy(in, z + e.data_at, e.packed);
	memset(in + e.packed, 0x77, 16);
	romzip_unpack u;
	CHECK(romzip_unpack_begin(&u, &e, dest, 1) == ROMZIP_OK);
	CHECK(romzip_unpack_feed(&u, in, e.packed + 16) == ROMZIP_OK);
	CHECK(romzip_unpack_end(&u) == ROMZIP_OK && !memcmp(dest, rom, 1 << 16));
	free(in); free(dest); free(z); free(rom);
}

static void feeding_nothing_mid_stream_changes_nothing(void)
{
	uint8_t *rom = make_rom(1 << 16, 0);
	for (int method = 0; method <= 8; method += 8) {
		zentry es[] = { { "Game.z64", rom, 1 << 16, method, 0, 0, 0 } };
		uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
		mem m = { z, n };
		romzip_entry e;
		CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
		uint8_t *dest = malloc(e.size);
		romzip_unpack u;
		const uint32_t half = e.packed / 2;
		CHECK(romzip_unpack_begin(&u, &e, dest, 1) == ROMZIP_OK);
		CHECK(romzip_unpack_feed(&u, z + e.data_at, half) == ROMZIP_OK);
		const uint32_t out = u.out, crc = u.crc;
		CHECK(romzip_unpack_feed(&u, z + e.data_at + half, 0) == ROMZIP_OK);
		CHECK(u.out == out && u.crc == crc && !u.ended);
		CHECK(romzip_unpack_feed(&u, z + e.data_at + half, e.packed - half) == ROMZIP_OK);
		CHECK(romzip_unpack_end(&u) == ROMZIP_OK && !memcmp(dest, rom, 1 << 16));
		free(dest); free(z);
	}
	free(rom);
}

static void every_two_piece_split_unpacks_the_same_rom(void)
{
	const uint32_t size = 20000;
	uint8_t *rom = make_rom(size, 0);
	zentry es[] = { { "Game.z64", rom, size, 8, 0, 0, 0 } };
	uint32_t n; uint8_t *z = make_zip(es, 1, NULL, &n);
	mem m = { z, n };
	romzip_entry e;
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_OK);
	uint8_t *dest = malloc(size);
	for (uint32_t split = 0; split <= e.packed; split++) {
		memset(dest, 0, size);
		romzip_unpack u;
		int r = romzip_unpack_begin(&u, &e, dest, 1);
		if (!r) r = romzip_unpack_feed(&u, z + e.data_at, split);
		if (!r) r = romzip_unpack_feed(&u, z + e.data_at + split, e.packed - split);
		const int end = romzip_unpack_end(&u);
		if (r || end || memcmp(dest, rom, size)) printf("  split at %u of %u\n", split, e.packed);
		CHECK(!r && end == ROMZIP_OK && !memcmp(dest, rom, size));
	}
	free(dest); free(z); free(rom);
}

/* Sizes and the local header's offset in a zip64 extra field: found, peeked
 * and unpacked as in a plain zip; a field cut short or missing is damage; a
 * size past 4 GB is too big. */
static void zip64_sizes_in_the_directory_are_read(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "readme.txt", readme, sizeof(readme), 0, 0, 0, 0 }, { "Game.z64", rom, 1 << 20, 8, 0, 0, 0 } };
	static const int ok[] = { 1, 2, 4, 3, 5, 6, 7, 7 | 8 };
	for (unsigned i = 0; i < sizeof(ok) / sizeof(ok[0]); i++) {
		g_zip64 = ok[i];
		uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
		mem m = { z, n };
		romzip_entry e;
		unsigned char h[64];
		uint8_t *out = NULL;
		const int found = romzip_find(mem_read, &m, n, &e);
		const int peeked = found ? -1 : romzip_peek(mem_read, &m, &e, h);
		const int unpacked = unpack_all(z, n, 65536, &out, 1);
		if (found || peeked || unpacked) printf("  zip64 %d: find %d peek %d unpack %d\n", g_zip64, found, peeked, unpacked);
		const int same = out && !memcmp(out, rom, 1 << 20);
		free(out); free(z);
		g_zip64 = 0;
		CHECK(found == ROMZIP_OK && e.size == 1 << 20 && e.packed > 0 && e.packed < 1 << 20 && !strcmp(e.name, "Game.z64"));
		CHECK(peeked == ROMZIP_OK && !memcmp(h, rom, 64));
		CHECK(unpacked == ROMZIP_OK && same);
	}
	static const int bad[][2] = { { 7 | 16, ROMZIP_DAMAGED }, { 1 | 16, ROMZIP_DAMAGED }, { 4 | 8 | 16, ROMZIP_DAMAGED },
	                              { 7 | 32, ROMZIP_DAMAGED }, { 1 | 64, ROMZIP_TOO_BIG }, { 7 | 64, ROMZIP_TOO_BIG } };
	for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		g_zip64 = bad[i][0];
		uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
		g_zip64 = 0;
		mem m = { z, n };
		romzip_entry e;
		const int r = romzip_find(mem_read, &m, n, &e);
		if (r != bad[i][1]) printf("  zip64 %d: find %d, not %d\n", bad[i][0], r, bad[i][1]);
		free(z);
		CHECK(r == bad[i][1]);
	}
	/* an extra field's length running past the directory entry's extra */
	g_zip64 = 7;
	uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
	g_zip64 = 0;
	mem m = { z, n };
	romzip_entry e;
	const uint32_t cd_at = rd32(z + n - 22 + 16);
	uint8_t *cd = z + cd_at;
	CHECK(rd32(cd) == 0x02014b50);
	const uint32_t first = 46 /* the readme's entry first */ + (cd[28] | cd[29] << 8) + (cd[30] | cd[31] << 8);
	uint8_t *game = cd + first;
	CHECK(rd32(game) == 0x02014b50);
	uint8_t *x = game + 46 + (game[28] | game[29] << 8);
	x[2] = 24 + 4; /* the zip64 field claims 28 bytes; the entry's extra holds 4 + 24 */
	CHECK(romzip_find(mem_read, &m, n, &e) == ROMZIP_DAMAGED);
	free(z); free(rom);
}

/* A zip64 end record (Info-ZIP's zip -fz writes one for any size): its
 * count, directory size and offset are used when they fit in 32 bits; a
 * locator pointing past itself or not at a zip64 end record is damage; a
 * directory past 4 GB is not a zip Our64 can read. */
static void a_zip64_end_record_is_followed(void)
{
	uint8_t *rom = make_rom(1 << 20, 0);
	zentry es[] = { { "readme.txt", readme, sizeof(readme), 0, 0, 0, 0 }, { "Game.z64", rom, 1 << 20, 8, 0, 0, 0 } };
	static const int ok[] = { 128, 128 | 7 };
	for (unsigned i = 0; i < sizeof(ok) / sizeof(ok[0]); i++) {
		g_zip64 = ok[i];
		uint32_t n; uint8_t *z = make_zip(es, 2, i ? "a comment" : NULL, &n);
		g_zip64 = 0;
		mem m = { z, n };
		romzip_entry e;
		unsigned char h[64];
		uint8_t *out = NULL;
		const int found = romzip_find(mem_read, &m, n, &e);
		const int peeked = found ? -1 : romzip_peek(mem_read, &m, &e, h);
		const int unpacked = unpack_all(z, n, 65536, &out, 1);
		if (found || peeked || unpacked) printf("  zip64 end %d: find %d peek %d unpack %d\n", ok[i], found, peeked, unpacked);
		const int same = out && !memcmp(out, rom, 1 << 20);
		free(out); free(z);
		CHECK(found == ROMZIP_OK && e.size == 1 << 20 && !strcmp(e.name, "Game.z64"));
		CHECK(peeked == ROMZIP_OK && !memcmp(h, rom, 64));
		CHECK(unpacked == ROMZIP_OK && same);
	}
	static const int bad[][2] = { { 128 | 256, ROMZIP_DAMAGED }, { 128 | 512, ROMZIP_DAMAGED }, { 128 | 1024, ROMZIP_NOT_ZIP } };
	for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		g_zip64 = bad[i][0];
		uint32_t n; uint8_t *z = make_zip(es, 2, NULL, &n);
		g_zip64 = 0;
		mem m = { z, n };
		romzip_entry e;
		const int r = romzip_find(mem_read, &m, n, &e);
		if (r != bad[i][1]) printf("  zip64 end %d: find %d, not %d\n", bad[i][0], r, bad[i][1]);
		/* the locator's offset past the end of the file, and the locator gone */
		uint8_t *loc = z + n - 22 - 20;
		wr32(loc + 8, n + 100);
		const int past = romzip_find(mem_read, &m, n, &e);
		wr32(loc, 0);
		const int none = romzip_find(mem_read, &m, n, &e);
		free(z);
		CHECK(r == bad[i][1] && past == ROMZIP_DAMAGED && none == ROMZIP_NOT_ZIP);
	}
	free(rom);
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	RUN(names);
	RUN(finds_the_rom_after_a_readme_and_in_a_folder);
	RUN(a_comment_at_the_end_is_skipped);
	RUN(sizes_only_in_the_directory_are_used);
	RUN(no_rom_and_not_a_zip);
	RUN(a_zip_cut_short_is_damaged);
	RUN(a_comment_holding_the_end_records_bytes);
	RUN(n64_and_v64_found_and_a_macs_copy_skipped);
	RUN(a_rom_name_over_255_bytes);
	RUN(a_long_folder_whose_first_255_end_in_z64);
	RUN(a_nul_in_a_name);
	RUN(a_directory_pointing_past_the_end_is_damaged);
	RUN(romzip_open_reads_a_file);
	RUN(zip64_sizes_in_the_directory_are_read);
	RUN(a_zip64_end_record_is_followed);
	RUN(what_cannot_be_unpacked_says_why);
	RUN(the_header_comes_out_in_each_byte_order);
	RUN(a_password_zip_has_no_header);
	RUN(bad_deflate_data_peeks_as_damaged);
	RUN(odd_pieces_unpack_the_same_rom);
	RUN(flipped_bytes_are_damage);
	RUN(without_the_crc_a_stored_flip_passes);
	RUN(a_short_stream_is_damage);
	RUN(a_failed_begin_fails_feed_and_end_too);
	RUN(stored_input_past_its_size_fails_the_end_too);
	RUN(a_stream_one_byte_longer_than_its_size_is_damage);
	RUN(bytes_after_a_deflate_streams_end_are_ignored);
	RUN(feeding_nothing_mid_stream_changes_nothing);
	RUN(every_two_piece_split_unpacks_the_same_rom);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
