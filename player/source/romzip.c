/* Our64 player: N64 ROMs kept in .zip files (see romzip.h). */
#include "romzip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int romzip_is_zip_name(const char *file)
{
	const char *dot = strrchr(file, '.');
	return dot && !strcasecmp(dot, ".zip");
}

/* name's len bytes, as a zip's directory holds them (no NUL at the end; one
 * inside means it is not a ROM). */
static int is_rom_name(const char *name, uint32_t len)
{
	if (memchr(name, 0, len))
		return 0;
	uint32_t base = len;
	while (base > 0 && name[base - 1] != '/')
		base--;
	if ((len - base >= 2 && !memcmp(name + base, "._", 2)) || (len >= 9 && !memcmp(name, "__MACOSX/", 9)))
		return 0; /* a Mac's copies of a file's details */
	if (len - base < 4 || name[len - 4] != '.')
		return 0;
	const char *ext = name + len - 3;
	return !strncasecmp(ext, "z64", 3) || !strncasecmp(ext, "n64", 3) || !strncasecmp(ext, "v64", 3);
}

int romzip_is_rom_name(const char *file)
{
	return is_rom_name(file, (uint32_t)strlen(file));
}

/* The end record (22 bytes, then a comment of up to 65535): its offset, or -1.
 * The last 1 KB first, where it is unless the zip has a long comment. */
static int64_t find_end(romzip_read_fn rd, void *ctx, uint32_t zip_size, uint8_t end[22])
{
	static const uint32_t windows[2] = { 1024 + 22, 65535 + 22 };
	for (int w = 0; w < 2; w++) {
		const uint32_t n = zip_size < windows[w] ? zip_size : windows[w];
		uint8_t *tail = malloc(n);
		if (!tail)
			return -1;
		int64_t at = -1;
		if (rd(ctx, zip_size - n, tail, n) == (int)n)
			for (int64_t i = (int64_t)n - 22; i >= 0 && at < 0; i--)
				if (le32(tail + i) == 0x06054b50 && i + 22 + le16(tail + i + 20) == (int64_t)n) {
					/* its comment reaches the end: not the bytes PK\5\6 inside a comment */
					memcpy(end, tail + i, 22);
					at = (int64_t)(zip_size - n) + i;
				}
		free(tail);
		if (at >= 0 || n == zip_size)
			return at;
	}
	return -1;
}

static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }

/* The zip64 values of a directory entry whose size, packed size or local
 * header offset is 0xFFFFFFFF (some tools write them so even for small
 * files): its extra fields (xlen bytes at x) hold a zip64 one (id 0x0001)
 * with 8 bytes for each of those, in that order. ROMZIP_OK, or DAMAGED when
 * there is none or it is cut short. */
static int zip64_values(const uint8_t *x, uint32_t xlen, uint64_t *size, uint64_t *packed, uint64_t *local)
{
	const uint8_t *q = x, *end = x + xlen;
	while (end - q >= 4) {
		const uint32_t id = le16(q), len = le16(q + 2);
		q += 4;
		if (len > (uint32_t)(end - q))
			return ROMZIP_DAMAGED; /* a field running past the entry's extra */
		if (id == 0x0001) {
			uint64_t *const v[3] = { size, packed, local };
			uint32_t at = 0;
			for (int k = 0; k < 3; k++)
				if (*v[k] == 0xFFFFFFFFu) {
					if (at + 8 > len)
						return ROMZIP_DAMAGED;
					*v[k] = le64(q + at);
					at += 8;
				}
			return ROMZIP_OK;
		}
		q += len;
	}
	return ROMZIP_DAMAGED;
}

/* The end record at end_at says its values are in a zip64 end record (0xFFFF
 * or 0xFFFFFFFF; Info-ZIP's zip -fz writes one for any size): the locator
 * (PK\6\7, 20 bytes) right before it gives that record's offset (PK\6\6, 56
 * bytes), which must lie before the locator. Its count, directory size and
 * offset are used when they fit in 32 bits. ROMZIP_OK; NOT_ZIP with no
 * locator (the 0xFFFF and 0xFFFFFFFF were meant as they are) or a value past
 * 32 bits (a zip of 4 GB or more); DAMAGED when the locator points outside
 * the file or not at a zip64 end record; READ. */
static int zip64_end(romzip_read_fn rd, void *ctx, int64_t end_at, uint32_t *count, uint32_t *cd_size, uint32_t *cd_at)
{
	uint8_t loc[20], rec[56];
	if (end_at < 20)
		return ROMZIP_NOT_ZIP;
	const int64_t loc_at = end_at - 20;
	if (rd(ctx, (uint32_t)loc_at, loc, 20) != 20)
		return ROMZIP_READ;
	if (le32(loc) != 0x07064b50)
		return ROMZIP_NOT_ZIP;
	const uint64_t rec_at = le64(loc + 8);
	if (rec_at > (uint64_t)loc_at || (uint64_t)loc_at - rec_at < 56)
		return ROMZIP_DAMAGED; /* past the locator, or the end of the file */
	if (rd(ctx, (uint32_t)rec_at, rec, 56) != 56)
		return ROMZIP_READ;
	if (le32(rec) != 0x06064b50)
		return ROMZIP_DAMAGED;
	const uint64_t n = le64(rec + 32), size = le64(rec + 40), at = le64(rec + 48);
	if (n > 0xFFFFFFFFu || size > 0xFFFFFFFFu || at > 0xFFFFFFFFu)
		return ROMZIP_NOT_ZIP;
	*count = (uint32_t)n;
	*cd_size = (uint32_t)size;
	*cd_at = (uint32_t)at;
	return ROMZIP_OK;
}

/* No end record: a file that starts with a local header (PK\3\4) is a zip
 * cut short (a download or copy stopped halfway), DAMAGED; anything else is
 * not a zip. */
static int no_end(romzip_read_fn rd, void *ctx, uint32_t zip_size)
{
	uint8_t first[4];
	return zip_size >= 4 && rd(ctx, 0, first, 4) == 4 && le32(first) == 0x04034b50 ? ROMZIP_DAMAGED : ROMZIP_NOT_ZIP;
}

int romzip_find(romzip_read_fn rd, void *ctx, uint32_t zip_size, romzip_entry *e)
{
	memset(e, 0, sizeof(*e));
	uint8_t end[22];
	if (zip_size < 22)
		return no_end(rd, ctx, zip_size);
	const int64_t end_at = find_end(rd, ctx, zip_size, end);
	if (end_at < 0)
		return no_end(rd, ctx, zip_size);
	uint32_t count = le16(end + 10), cd_size = le32(end + 12), cd_at = le32(end + 16);
	if (count == 0xFFFF || cd_size == 0xFFFFFFFFu || cd_at == 0xFFFFFFFFu) {
		const int r = zip64_end(rd, ctx, end_at, &count, &cd_size, &cd_at);
		if (r)
			return r;
	}
	if ((int64_t)cd_at + cd_size > end_at || cd_size > 4 * 1024 * 1024)
		return ROMZIP_NOT_ZIP; /* a directory that does not fit */
	uint8_t *cd = malloc(cd_size ? cd_size : 1);
	if (!cd)
		return ROMZIP_READ;
	if (rd(ctx, cd_at, cd, cd_size) != (int)cd_size) {
		free(cd);
		return ROMZIP_READ;
	}
	int r = ROMZIP_NO_ROM;
	const uint8_t *p = cd, *stop = cd + cd_size;
	for (uint32_t i = 0; i < count && r == ROMZIP_NO_ROM; i++) {
		if (p + 46 > stop || le32(p) != 0x02014b50) {
			r = ROMZIP_NOT_ZIP;
			break;
		}
		const uint32_t nlen = le16(p + 28), xlen = le16(p + 30), clen = le16(p + 32);
		if (p + 46 + nlen > stop) {
			r = ROMZIP_NOT_ZIP;
			break;
		}
		if (is_rom_name((const char *)p + 46, nlen)) {
			const uint32_t keep = nlen < sizeof(e->name) - 1 ? nlen : (uint32_t)sizeof(e->name) - 1; /* cut to 127 bytes */
			memcpy(e->name, p + 46, keep);
			e->name[keep] = 0;
			e->flags = le16(p + 8);
			e->method = le16(p + 10);
			e->crc = le32(p + 16);
			uint64_t packed = le32(p + 20), size = le32(p + 24), local64 = le32(p + 42);
			if (packed == 0xFFFFFFFFu || size == 0xFFFFFFFFu || local64 == 0xFFFFFFFFu) { /* zip64 values */
				r = p + 46 + nlen + xlen > stop ? ROMZIP_DAMAGED
				                                : zip64_values(p + 46 + nlen, xlen, &size, &packed, &local64);
				if (r)
					break;
				if (size > 0xFFFFFFFFu) {
					r = ROMZIP_TOO_BIG;
					break;
				}
				if (packed > 0xFFFFFFFFu || local64 > 0xFFFFFFFFu) {
					r = ROMZIP_DAMAGED; /* past the end of a zip under 4 GB */
					break;
				}
			}
			e->packed = (uint32_t)packed;
			e->size = (uint32_t)size;
			const uint32_t local = (uint32_t)local64;
			uint8_t lh[30];
			if ((uint64_t)local + 30 > zip_size)
				r = ROMZIP_DAMAGED; /* its local header is past the end */
			else if (rd(ctx, local, lh, 30) != 30)
				r = ROMZIP_READ;
			else if (le32(lh) != 0x04034b50)
				r = ROMZIP_NOT_ZIP;
			else {
				const uint64_t data_at = (uint64_t)local + 30 + le16(lh + 26) + le16(lh + 28);
				if (data_at > zip_size || data_at + e->packed > zip_size)
					r = ROMZIP_DAMAGED;
				else {
					e->data_at = (uint32_t)data_at;
					r = ROMZIP_OK;
				}
			}
		}
		p += 46 + nlen + xlen + clen;
	}
	free(cd);
	return r;
}

int romzip_file_read(void *file, uint32_t at, void *buf, uint32_t n)
{
	FILE *f = file;
	if (fseek(f, (long)at, SEEK_SET))
		return -1;
	return (int)fread(buf, 1, n, f);
}

int romzip_open(const char *path, romzip_entry *e, unsigned char first64[64], uint32_t *zip_size)
{
	struct stat st;
	memset(e, 0, sizeof(*e));
	if (zip_size)
		*zip_size = 0;
	if (stat(path, &st))
		return ROMZIP_READ;
	if (zip_size && st.st_size >= 0 && (uint64_t)st.st_size <= 0xFFFFFFFFu)
		*zip_size = (uint32_t)st.st_size; /* 0 when it does not fit in 32 bits */
	if (st.st_size > 0x7FFFFFFF)
		return ROMZIP_NOT_ZIP; /* it would overflow fseek's long */
	FILE *f = fopen(path, "rb");
	if (!f)
		return ROMZIP_READ;
	int r = romzip_find(romzip_file_read, f, (uint32_t)st.st_size, e);
	if (!r && first64)
		r = romzip_peek(romzip_file_read, f, e, first64);
	fclose(f);
	return r;
}

const char *romzip_reason(int r)
{
	switch (r) {
	case ROMZIP_NOT_ZIP: return "it is not a zip file Our64 can read";
	case ROMZIP_NO_ROM: return "it has no .z64, .n64 or .v64 file inside";
	case ROMZIP_METHOD: return "it is packed in a way Our64 can't unpack (only Deflate or Store)";
	case ROMZIP_PASSWORD: return "it has a password";
	case ROMZIP_TOO_BIG: return "the game inside is larger than the N64's 252 MB cartridge space";
	case ROMZIP_DAMAGED: return "the file is damaged";
	case ROMZIP_READ: return "the file could not be read";
	default: return "";
	}
}

int romzip_cant_open(int r)
{
	return r != ROMZIP_OK && r != ROMZIP_READ && r != ROMZIP_DAMAGED;
}

int romzip_check(const romzip_entry *e)
{
	if (e->flags & 1)
		return ROMZIP_PASSWORD;
	if (e->method != 0 && e->method != 8)
		return ROMZIP_METHOD;
	if (e->size > ROMZIP_MAX)
		return ROMZIP_TOO_BIG;
	if (e->method == 0 && e->packed != e->size)
		return ROMZIP_DAMAGED;
	return ROMZIP_OK;
}

int romzip_peek(romzip_read_fn rd, void *ctx, const romzip_entry *e, unsigned char first64[64])
{
	int r = romzip_check(e);
	if (r)
		return r;
	if (e->size < 64)
		return ROMZIP_DAMAGED;
	if (e->method == 0)
		return rd(ctx, e->data_at, first64, 64) == 64 ? ROMZIP_OK : ROMZIP_READ;
	/* deflate: the start of its data is enough for 64 bytes */
	if (e->packed == 0)
		return ROMZIP_DAMAGED;
	const uint32_t n = e->packed < 8192 ? e->packed : 8192;
	uint8_t *in = malloc(n);
	if (!in)
		return ROMZIP_READ;
	r = ROMZIP_READ;
	if (rd(ctx, e->data_at, in, n) == (int)n) {
		z_stream z;
		memset(&z, 0, sizeof(z));
		r = ROMZIP_DAMAGED;
		if (inflateInit2(&z, -MAX_WBITS) == Z_OK) {
			z.next_in = in;
			z.avail_in = n;
			z.next_out = first64;
			z.avail_out = 64;
			const int zr = inflate(&z, Z_SYNC_FLUSH);
			if ((zr == Z_OK || zr == Z_STREAM_END || zr == Z_BUF_ERROR) && z.total_out == 64)
				r = ROMZIP_OK;
			inflateEnd(&z);
		}
	}
	free(in);
	return r;
}

int romzip_unpack_begin(romzip_unpack *u, const romzip_entry *e, uint8_t *dest, int check_crc)
{
	memset(u, 0, sizeof(*u));
	u->e = e;
	u->dest = dest;
	u->check_crc = check_crc;
	u->crc = (uint32_t)crc32(0, NULL, 0);
	int r = romzip_check(e);
	if (!r && e->method == 8) {
		const int zr = inflateInit2(&u->z, -MAX_WBITS);
		if (zr == Z_OK) {
			u->z.next_out = dest;
			u->z.avail_out = e->size;
		} else
			r = zr == Z_MEM_ERROR ? ROMZIP_READ : ROMZIP_DAMAGED; /* zlib freed its state */
	}
	u->failed = r; /* zlib's state exists only when this is 0 and the entry is deflated */
	return r;
}

/* Remembers r, the first error: from here on feed and end return it. A
 * deflate stream's zlib state is released now, so end has nothing left to free. */
static int unpack_fail(romzip_unpack *u, int r)
{
	if (u->e->method == 8)
		inflateEnd(&u->z);
	u->failed = r;
	return r;
}

int romzip_unpack_feed(romzip_unpack *u, const void *in, uint32_t n)
{
	if (u->failed)
		return u->failed;
	if (u->e->method == 0) {
		if (n > u->e->size - u->out)
			return unpack_fail(u, ROMZIP_DAMAGED);
		memcpy(u->dest + u->out, in, n);
		if (u->check_crc)
			u->crc = (uint32_t)crc32(u->crc, u->dest + u->out, n);
		u->out += n;
		return ROMZIP_OK;
	}
	if (u->ended)
		return ROMZIP_OK; /* the stream is over: anything after it is not the game's */
	uint8_t *from = u->z.next_out;
	u->z.next_in = (Bytef *)in;
	u->z.avail_in = n;
	const int zr = inflate(&u->z, Z_NO_FLUSH);
	const uint32_t made = (uint32_t)(u->z.next_out - from);
	if (u->check_crc && made)
		u->crc = (uint32_t)crc32(u->crc, from, made);
	u->out += made;
	if (zr == Z_STREAM_END)
		u->ended = 1;
	else if (zr == Z_MEM_ERROR)
		return unpack_fail(u, ROMZIP_READ); /* out of memory: not a damaged file */
	else if (zr != Z_OK && !(zr == Z_BUF_ERROR && n == 0))
		return unpack_fail(u, ROMZIP_DAMAGED);
	else if (u->z.avail_out == 0 && u->z.avail_in > 0)
		return unpack_fail(u, ROMZIP_DAMAGED); /* more than its size */
	return ROMZIP_OK;
}

int romzip_unpack_end(romzip_unpack *u)
{
	if (u->failed)
		return u->failed; /* zlib's state was never made, or was released by the failed feed */
	const int deflated = u->e->method == 8;
	if (deflated)
		inflateEnd(&u->z);
	if (u->out != u->e->size || (deflated && !u->ended))
		return ROMZIP_DAMAGED;
	return !u->check_crc || u->crc == u->e->crc ? ROMZIP_OK : ROMZIP_DAMAGED;
}
