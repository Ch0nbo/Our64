/* Our64 player: This Game's Settings > Fixes (2026-11-13). Our64 finds a game's fixes
 * by its ROM header: the name (GLideN64's per-game hacks and
 * GLideN64.custom.ini, Our64's shader and CPU choices), the CRCs (gamedb.c's
 * Paks and counter factor, the boot patches) and the game code (Not64's
 * EEPROM size). A ROM hack has a header of its own, so it often misses the
 * fixes of the game it is made from. The game whose fixes a ROM gets:
 *   Auto (the default): a known hack's base game (by its header name), else
 *     the Fixes game with the ROM's cart id (0x3C-0x3D), else the ROM's own.
 *     Never for a ROM whose CRCs are a known release (covertitles.c and a few
 *     more): a retail dump keeps its own header, other regions included.
 *   None: the ROM's own header, for a hack a guess breaks.
 *   A game picked in Fixes.
 * That game's header then stands in for the ROM's own wherever a fix is looked
 * up. Saves, save states, shader files and the name shown stay the ROM's own.
 * Kept in game-options.txt as fixes=<game code> or fixes=none (Auto: no key).
 * Plain C: tests/ runs it. */
#ifndef OUR64_FIXES_H
#define OUR64_FIXES_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FIXES_NONE "none" /* game-options.txt's fixes=none */

typedef struct {
	const char *title; /* as the Fixes page lists it, A to Z */
	const char *code;  /* the game code at 0x3B-0x3E ("NZLE"): what game-options.txt keeps */
	const char *name;  /* the header's name at 0x20, as the fixes compare it */
	uint32_t crc1, crc2;
} fixes_game;

int fixes_count(void);
const fixes_game *fixes_at(int i);      /* NULL past the end */
int fixes_find(const char *code);       /* the game's index, -1 for none */

/* Whose fixes a game gets, and why. */
enum { FIXES_OWN, FIXES_NONE_PICKED, FIXES_PICKED, FIXES_KNOWN_HACK, FIXES_GAME_CODE };

/* The header the fixes of the game being started are looked up by. */
typedef struct {
	char name[21];     /* 20 bytes as in a header, spaces after the name; 0 at the end */
	uint32_t crc1, crc2; /* for the CRC-keyed fixes; an automatic match keeps the ROM's own when gamedb.c lists them */
	uint16_t cart_id;  /* 0x3C-0x3D, big-endian as Not64's ROM_HEADER.Cartridge_ID */
	uint8_t country;   /* 0x3E */
	int game;          /* the index of the game whose fixes these are, -1: the ROM's own */
	int how;           /* FIXES_ */
	char own_code[5];  /* the ROM's own game code (0x3B-0x3E), for the log; '?' for a byte that is not a letter or digit */
	uint32_t own_crc1, own_crc2; /* the ROM's own CRCs */
} fixes_header;

/* 1 when these header CRCs are a known release (No-Intro's list in
 * covertitles.c, or one of a few mupen64plus.ini lists that No-Intro's
 * misses): never matched to another game. */
int fixes_known_release(uint32_t crc1, uint32_t crc2);

/* header: the ROM's first 64 bytes, in .z64 (big-endian) order. choice: the
 * game picked in Fixes (a game code), FIXES_NONE, or NULL for Auto. A code
 * this Our64 doesn't know counts as Auto. */
void fixes_start(const unsigned char *header, const char *choice);
const fixes_header *fixes_now(void);
/* The CRCs the boot patches (fixed addresses in the game's memory) go by:
 * the picked game's, else always the ROM's own, so a guess never patches a
 * hack's memory. */
uint32_t fixes_patch_crc1(void);
uint32_t fixes_patch_crc2(void);

#ifdef __cplusplus
}
#endif
#endif
