/* Our64 player: GameShark codes (2026-12-16). Two sources, read into one
 * cheat_list:
 * - the bundled list (third_party/mupencheat/mupencheat.txt, built in as
 *   our64_cheatdb): a game starts at "crc XXXXXXXX-XXXXXXXX-C:XX" (crc1, crc2,
 *   country in hex), then "gn <game>", then per cheat " cn <name>" ("\" between
 *   parts, shown as ": "), an optional "  cd <note>", and "  AAAAAAAA VVVV" code
 *   lines; a "????" value is picked from the variants on the same line,
 *   0001:"1 Lap",0002:"2 Laps". "//" lines are comments. The game ends at the
 *   next crc line. Read in place, never copied (1.2 MB).
 * - the player's file: a line of 8 hex digits, a space and 4 hex digits is a
 *   code of the cheat above it; a line that looks like a code but is not one
 *   (a first word of 8 or more hex digits, or of 6 or 7 with one more word of
 *   hex digits and nothing else, or a first byte below that is not known) is
 *   that cheat's bad line; "//" and "#" lines and blank lines are skipped; any
 *   other line ("100000 Coins", "Facade") names a new cheat. Codes
 *   before any name make "Code 1" (the next free number).
 * Code types by the first byte: 80/A0 write 8 bits, 81/A1 16; D0/D1 run the
 * next code if the 8/16 bits there equal the value, D2/D3 if not; 88/89 write
 * when the GameShark button is pressed; 50 repeats the next code (its address
 * and value fields hold the count, step and increment); F0/F1 write once at
 * boot; DE/FF/CC/EE are the cartridge's own and are ignored. An unknown first
 * byte is CT_IGNORED in the bundled list. Address: the low 24 bits.
 * Plain C: tests/ runs it. */
#ifndef OUR64_CHEATS_H
#define OUR64_CHEATS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { CT_W8, CT_W16, CT_IF8_EQ, CT_IF16_EQ, CT_IF8_NE, CT_IF16_NE, CT_BTN8, CT_BTN16, CT_REPEAT, CT_BOOT8, CT_BOOT16, CT_IGNORED };
/* var: the value is ????, picked from the cheat's variants (stored as 0). A
 * cheat with var codes can still have nvars 0 (a ???? with no list in the
 * file): the code that runs cheats treats it as unusable or uses 0. */
typedef struct { uint32_t addr; uint16_t value; uint8_t type; uint8_t var; } cheat_code; /* var: value is ???? */
typedef struct { uint16_t value; char name[48]; } cheat_variant;
typedef struct {
	char name[96];       /* "No Damage: Player 1" ("\" shown as ": ") */
	char note[256];      /* cd line, "" none */
	int code0, ncodes;   /* into cheat_list.codes */
	int var0, nvars;     /* into cheat_list.vars; 0 without ???? */
	int mine;            /* from the player's file */
	int bad_line;        /* the player's file: the first line of this cheat that can't be read, 0 none */
	int button, boot;    /* has an 88/89 code; has an F0/F1 code (the row's tags) */
} cheat;
typedef struct { cheat *c; int n, cap; cheat_code *codes; int ncodes, ccap; cheat_variant *vars; int nvars, vcap; } cheat_list;
/* Both append to l and return the count of cheats added. Out of memory, they
 * stop and return -1: the cheat being read is taken back (none of its codes or
 * variants stay), those read before it stay in l. */
int  cheats_db_game(cheat_list *l, const char *db, uint32_t crc1, uint32_t crc2, unsigned char country); /* the game's cheats from the bundled list */
int  cheats_user_parse(cheat_list *l, const char *text);  /* the player's file, with mine=1 */
void cheats_free(cheat_list *l);

#ifdef __cplusplus
}
#endif
#endif
