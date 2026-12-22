/* Our64 player: GameShark codes (2026-12-16). Three sources, read into one
 * cheat_list:
 * - the bundled list (third_party/mupencheat/mupencheat.txt, built in as
 *   our64_cheatdb): a game starts at "crc XXXXXXXX-XXXXXXXX-C:XX" (crc1, crc2,
 *   country in hex), then "gn <game>", then per cheat " cn <name>" ("\" between
 *   parts, shown as ": "), an optional "  cd <note>", and "  AAAAAAAA VVVV" code
 *   lines; a "????" value is picked from the variants on the same line,
 *   0001:"1 Lap",0002:"2 Laps". "//" lines are comments. The game ends at the
 *   next crc line. Read in place, never copied (1.2 MB).
 * - Our64's own list (third_party/mupencheat/our64cheat.txt, built in as
 *   our64_owncheats): the same format, read the same way, after the bundled
 *   list's cheats for the game.
 * - Two Our64 lines in a cheat, read in either list (mupencheat.txt has none):
 *   "  ws" marks the game's widescreen cheat (wide); "  rs AAAAAAAA VVVV" is a
 *   restore code: the game's own value, run once by cheats_restore, never by
 *   cheats_run, not counted in ncodes and never shown. An rs line is exactly
 *   that (one that is not, a "????" or 5-digit value too, is skipped, as a
 *   code line with a bad value is); an rs of a type not run at CHEATS_VI (88/89, F0/F1) or of an unknown
 *   first byte is CT_IGNORED, kept in its place. ws and rs lines before any
 *   cn are skipped, as a cd is. The player's file has no such lines: "ws"
 *   there names a cheat.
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
 * file): cheats_run skips such a code (that code only), as it does when the
 * chosen variant is not one of the cheat's. */
typedef struct { uint32_t addr; uint16_t value; uint8_t type; uint8_t var; } cheat_code; /* var: value is ???? */
typedef struct { uint16_t value; char name[48]; } cheat_variant;
typedef struct {
	char name[96];       /* "No Damage: Player 1" ("\" shown as ": "; a longer bundled one "start...end"); no space at the end */
	char note[256];      /* cd line, "" none */
	int code0, ncodes;   /* into cheat_list.codes */
	int var0, nvars;     /* into cheat_list.vars; 0 without ???? */
	int mine;            /* from the player's file */
	int bad_line;        /* the player's file: the first line of this cheat that can't be read, 0 none */
	int button, boot;    /* has an 88/89 code; has an F0/F1 code (the row's tags) */
	int wide;            /* a "ws" line: the game's widescreen cheat */
	int rcode0, nrcodes; /* "rs" lines: restore codes, into cheat_list.codes right after the cheat's own (rcode0 = code0 + ncodes) */
} cheat;
typedef struct { cheat *c; int n, cap; cheat_code *codes; int ncodes, ccap; cheat_variant *vars; int nvars, vcap; } cheat_list;
/* Both append to l and return the count of cheats added. Names are unique in
 * a list (cheatstate.h keeps on/off by name): an added cheat named as one
 * earlier in l, bundled or the player's, shows " (2)", " (3)"... after its
 * name, the lowest number no other cheat in l is named, its name cut as a
 * long one is so the whole stays within 95 bytes. Only the list shows it: the
 * player's file keeps the name as typed. Out of memory, they
 * stop and return -1: the cheat being read is taken back (none of its codes or
 * variants stay), those read before it stay in l. */
int  cheats_db_game(cheat_list *l, const char *db, uint32_t crc1, uint32_t crc2, unsigned char country); /* the game's cheats from the bundled list */
int  cheats_user_parse(cheat_list *l, const char *text);  /* the player's file, with mine=1 */
void cheats_free(cheat_list *l);

/* Editing the player's file (sd:/wiiu/our64/cheats/<ROM file name>.txt), by
 * the same line rules as cheats_user_parse. Each writes the new text to out
 * (not overlapping text); size counts the NUL. -1: out has no room, and is
 * left "" (size > 0). text NULL is "".
 * - delete: removes the nth cheat (0-based) as cheats_user_parse counts them
 *   in text (a "Code N" made from codes before any name included): its name
 *   line and the code and bad lines read as its own; every other line, comments
 *   and blank lines between its lines too, is kept byte for byte (CRLF too).
 *   0 done; -2 no nth cheat (out ""). */
int  cheats_user_delete(const char *text, int nth, char *out, unsigned size);
/* - append: text, a "\n" when it has none at its end, then "name\n" (name
 *   trimmed of spaces and tabs at both ends, as the parser reads it) and
 *   "code_line\n" (trimmed the same). 0 done; -2 (out "") when the name would
 *   not read back as this cheat's name line (empty, holds "\r" or "\n", starts
 *   with "//" or "#", over 95 bytes, or read as a code or bad line), or
 *   code_line would not read back as one code. */
int  cheats_user_append(const char *text, const char *name, const char *code_line, char *out, unsigned size);
/* 1: cheats_user_append takes name (its rules above; spaces and tabs at the
 * ends ignored); 0: it would refuse it, or name is NULL. */
int  cheats_name_ok(const char *name);
/* "New code N": the lowest N from 1 that no cheat of the player's (mine=1)
 * is named, exactly. */
void cheats_user_next_name(const cheat_list *l, char *out, unsigned size);
/* "80XXXXXX 00YY", the parser's input format: the address's low 24 bits after
 * 80 (8-bit), 81 (wide), 88 (button) or 89 (wide button); the value as 4
 * uppercase hex digits (8-bit: its low byte). */
void cheats_code_line(char *out, unsigned size, uint32_t addr, uint32_t value, int wide, int button);

/* Running the codes. */
typedef struct { int on; int var; } cheat_state;           /* s[i] for l->c[i]; var: index into its variants */
typedef struct {
	uint8_t *mem; uint32_t size;                           /* RDRAM in N64 byte order (big-endian); size a power of two */
	void (*changed)(uint32_t phys, void *ctx); void *ctx;  /* a write changed the byte at phys; may be NULL */
} cheat_mem;
enum { CHEATS_VI, CHEATS_BOOT };
/* One pass over every cheat that is on and has no bad_line, in list order,
 * its codes in order. Nothing runs when size is 0 or not a power of two. A
 * byte is written only when its value differs, and reported through changed
 * each time a write in this pass changes it; two cheats on one byte report it
 * every pass. An address (each repeated one too) is used as it is: a 16-bit
 * one is made even (high byte first), and one whose bytes are not all below
 * size is dropped, not wrapped (RDRAM without the Expansion Pak ignores writes
 * past 4 MB). 8-bit codes use the value's low byte.
 * - W8/W16 write; BTN8/16 write only when gs_held; BOOT8/16 write only at
 *   CHEATS_BOOT; every other type runs only at CHEATS_VI.
 * - IF8/16 EQ/NE compare; when false, the next code is skipped (a REPEAT and
 *   the code it repeats count as one). One whose address is not below size is
 *   false, EQ or NE. A conditional as the last code does nothing; at
 *   CHEATS_BOOT a conditional skips nothing.
 * - REPEAT 5000AACC VVVV applies the next code AA times, its address + CC and
 *   its value + VVVV each time (wrapping in 8 or 16 bits), by that code's own
 *   type (W, BTN, BOOT as above); any other next code (IF, REPEAT, IGNORED) is
 *   taken with the REPEAT and does nothing. A REPEAT as the last code does
 *   nothing.
 * - A var code takes the value of the cheat's variant var. */
void cheats_run(const cheat_list *l, const cheat_state *s, const cheat_mem *m, int when, int gs_held);
/* The first cheat with wide ("ws"), -1 none. */
int  cheats_wide(const cheat_list *l);
/* Runs cheat i's restore codes ("rs") once, by cheats_run's rules at
 * CHEATS_VI (conditionals; a byte written and reported through changed only
 * when it changes), the cheat on or off. Nothing for an i not in l, a cheat
 * with none, or a size cheats_run refuses. Returns the write codes that
 * changed RAM (0: the game's own were there already, or nothing ran). */
int  cheats_restore(const cheat_list *l, int i, const cheat_mem *m);
/* The widescreen cheat turned from was_on to on: 1 when only Reset game
 * undoes it ("Takes effect after Reset game"): turned off, no restore codes
 * (nrcodes), and the game running or one that will resume from its autosave
 * (resumes), whose RAM holds the patched code. */
int  cheats_wide_off_reset(int was_on, int on, int nrcodes, int running, int resumes);

#ifdef __cplusplus
}
#endif
#endif
