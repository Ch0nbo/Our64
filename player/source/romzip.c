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

int romzip_is_rom_name(const char *file)
{
	const char *slash = strrchr(file, '/');
	const char *base = slash ? slash + 1 : file;
	const char *dot = strrchr(base, '.');
	if (!strncmp(base, "._", 2) || !strncmp(file, "__MACOSX/", 9)) /* a Mac's copies of a file's details */
		return 0;
	return dot && (!strcasecmp(dot, ".z64") || !strcasecmp(dot, ".n64") || !strcasecmp(dot, ".v64"));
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
				if (le32(tail + i) == 0x06054b50) {
					memcpy(end, tail + i, 22);
					at = (int64_t)(zip_size - n) + i;
				}
		free(tail);
		if (at >= 0 || n == zip_size)
			return at;
	}
	return -1;
}

int romzip_find(romzip_read_fn rd, void *ctx, uint32_t zip_size, romzip_entry *e)
{
	memset(e, 0, sizeof(*e));
	uint8_t end[22];
	if (zip_size < 22)
		return ROMZIP_NOT_ZIP;
	const int64_t end_at = find_end(rd, ctx, zip_size, end);
	if (end_at < 0)
		return ROMZIP_NOT_ZIP;
	const uint32_t count = le16(end + 10), cd_size = le32(end + 12), cd_at = le32(end + 16);
	if (cd_at == 0xFFFFFFFFu || count == 0xFFFF || (int64_t)cd_at + cd_size > end_at || cd_size > 4 * 1024 * 1024)
		return ROMZIP_NOT_ZIP; /* zip64, or a directory that does not fit */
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
		char name[256];
		snprintf(name, sizeof(name), "%.*s", (int)nlen, (const char *)p + 46);
		if (romzip_is_rom_name(name)) {
			snprintf(e->name, sizeof(e->name), "%.*s", (int)sizeof(e->name) - 1, name); /* cut to 127 bytes */
			e->flags = le16(p + 8);
			e->method = le16(p + 10);
			e->crc = le32(p + 16);
			e->packed = le32(p + 20);
			e->size = le32(p + 24);
			const uint32_t local = le32(p + 42);
			uint8_t lh[30];
			if (rd(ctx, local, lh, 30) != 30)
				r = ROMZIP_READ;
			else if (le32(lh) != 0x04034b50)
				r = ROMZIP_NOT_ZIP;
			else {
				e->data_at = local + 30 + le16(lh + 26) + le16(lh + 28);
				r = (uint64_t)e->data_at + e->packed > (uint64_t)zip_size ? ROMZIP_DAMAGED : ROMZIP_OK;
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
	if (stat(path, &st))
		return ROMZIP_READ;
	if (zip_size)
		*zip_size = (uint32_t)st.st_size;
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
	case ROMZIP_TOO_BIG: return "the game inside is larger than 64 MB";
	case ROMZIP_DAMAGED: return "the file is damaged";
	case ROMZIP_READ: return "the file could not be read";
	default: return "";
	}
}

int romzip_check(const romzip_entry *e) { (void)e; return ROMZIP_OK; }
int romzip_peek(romzip_read_fn rd, void *ctx, const romzip_entry *e, unsigned char first64[64])
{ (void)rd; (void)ctx; (void)e; (void)first64; return ROMZIP_DAMAGED; }
