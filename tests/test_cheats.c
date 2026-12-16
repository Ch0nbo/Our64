/* cheats.c: the bundled list (mupencheat.txt's format) and the player's codes file. */
#include "cheats.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* mupencheat.txt lines 40-76: AeroGauge (J) and the start of the next game */
static const char db[] =
	"crc 80F41131-384645F6-C:4A\n"
	"gn AeroGauge (J) (V1.1)\n"
	"//----\n"
	" cn No Damage\\Player 1\n"
	"  50000402 0000\n"
	"  8113D058 0000\n"
	" cn No Damage\\Player 2\n"
	"  50000402 0000\n"
	"  8113F0E8 0000\n"
	" cn Unlock All Tracks and Vehicles\n"
	"  8008D1FC 0001\n"
	" cn Freeze All Lap Timers\n"
	"  8013CD21 0001\n"
	"  8013CD25 0001\n"
	"  8013CD29 0001\n"
	" cn Freeze Overall Timer\n"
	"  cd All of the Freeze All Lap Timers must be on. These codes will Stop the others from racing against you in Grand Prix mode. To win a race in Grand Prix you must finish at least one lap in the qualify round, then complete all laps in race for first.\n"
	"  8013CD15 0001\n"
	" cn Laps Of Race\n"
	"  8013CD0E ???? 0001:\"1 Lap\",0002:\"2 Laps\",0003:\"3 Laps\",0004:\"4 Laps\",0005:\"5 Laps\",0006:\"Never Ending Laps\"\n"
	" cn Play As\\Player 1\n"
	"  8013D015 ???? 0000:\"N64 Control Pad\",0001:\"Interceptor\",0002:\"Hornet\",0003:\"Avenger\",0004:\"Shredder\",0005:\"Black Lightning\",0006:\"Vengeance\",0007:\"Prowler\",0008:\"Reaper\",0009:\"Dominator\"\n"
	" cn Level Select\n"
	"  cd For this cheat to work,as soon as you put the cheat on you must turn it back off,if not you wont beable to quit a Race or even finish one.\n"
	"  8013D01B ???? 0000:\"Canyon Rush\",0001:\"Bikini Island\",0002:\"China Town\",0003:\"Neo Arena\",0004:\"China Town Jam\",0005:\"Neo Speed Way\"\n"
	" cn Play As\\Player 2\n"
	"  8013D016 ???? 0000:\"N64 Control Pad\",0001:\"Interceptor\",0002:\"Hornet\",0003:\"Avenger\",0004:\"Shredder\",0005:\"Black Lightning\",0006:\"Vengeance\",0007:\"Prowler\",0008:\"Reaper\",0009:\"Dominator\"\n"
	" cn Always 1st\n"
	"  8013CD60 0001\n"
	" cn Music Modifier\n"
	"  80106CCC ???? 00FF:\"Music On\",0000:\"Music Off\"\n"
	"\n"
	"crc B00903C9-3916C146-C:4A\n"
	"gn AeroGauge - Kiosk (J) (V1.0)\n"
	" cn No Damage\\Player 1\n"
	"  50000402 0000\n"
	"  8113CF08 0000\n"
	;

/* cheats.c's realloc (tests/Makefile: -Drealloc=test_realloc): call fail_at fails */
static int calls, fail_at;
void *test_realloc(void *p, size_t n);
void *test_realloc(void *p, size_t n)
{
	if (fail_at && ++calls == fail_at)
		return NULL;
	return realloc(p, n);
}

static int find(const cheat_list *l, const char *name)
{
	for (int i = 0; i < l->n; i++)
		if (!strcmp(l->c[i].name, name))
			return i;
	return -1;
}

int main(void)
{
	cheat_list l = {0};

	/* the bundled list: AeroGauge (J) on crc1, crc2 and country */
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F6, 0x4A) == 11 && l.n == 11);
	cheat *c = &l.c[0];
	assert(!strcmp(c->name, "No Damage: Player 1") && c->ncodes == 2 && !c->mine && !c->bad_line && !c->nvars);
	assert(l.codes[c->code0].type == CT_REPEAT && l.codes[c->code0].addr == 0x000402 && l.codes[c->code0].value == 0);
	assert(l.codes[c->code0 + 1].type == CT_W16 && l.codes[c->code0 + 1].addr == 0x13D058 && !l.codes[c->code0 + 1].var);
	assert(!strcmp(l.c[1].name, "No Damage: Player 2") && l.c[1].code0 == 2 && l.c[1].ncodes == 2);
	int i = find(&l, "Freeze Overall Timer");
	assert(i >= 0 && !strncmp(l.c[i].note, "All of the Freeze All Lap Timers must be on.", 44) && l.c[i].ncodes == 1);
	assert(l.codes[l.c[i].code0].type == CT_W8 && l.codes[l.c[i].code0].addr == 0x13CD15 && l.codes[l.c[i].code0].value == 1);
	assert(l.c[find(&l, "Freeze All Lap Timers")].note[0] == 0 && l.c[find(&l, "Freeze All Lap Timers")].ncodes == 3);
	i = find(&l, "Laps Of Race");
	assert(i >= 0 && l.c[i].nvars == 6 && l.c[i].ncodes == 1);
	assert(l.vars[l.c[i].var0 + 5].value == 6 && !strcmp(l.vars[l.c[i].var0 + 5].name, "Never Ending Laps"));
	assert(l.vars[l.c[i].var0].value == 1 && !strcmp(l.vars[l.c[i].var0].name, "1 Lap"));
	assert(l.codes[l.c[i].code0].var == 1 && l.codes[l.c[i].code0].value == 0 && l.codes[l.c[i].code0].addr == 0x13CD0E);
	i = find(&l, "Play As: Player 1");
	assert(i >= 0 && l.c[i].nvars == 10 && !strcmp(l.vars[l.c[i].var0 + 9].name, "Dominator"));
	i = find(&l, "Music Modifier");
	assert(i == 10 && l.c[i].nvars == 2 && l.vars[l.c[i].var0].value == 0x00FF && !strcmp(l.vars[l.c[i].var0].name, "Music On"));
	assert(l.nvars == 6 + 10 + 6 + 10 + 2);
	for (i = 0; i < l.ncodes; i++)
		assert(l.codes[i].addr != 0x13CF08); /* the next game's code */
	for (i = 0; i < l.n; i++)
		assert(!l.c[i].button && !l.c[i].boot && !l.c[i].mine);

	/* wrong country or crc: nothing added */
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F6, 0x45) == 0 && l.n == 11);
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F7, 0x4A) == 0 && l.n == 11);
	assert(cheats_db_game(&l, db, 0x80F41132, 0x384645F6, 0x4A) == 0 && l.n == 11);
	assert(cheats_db_game(&l, "", 0x80F41131, 0x384645F6, 0x4A) == 0 && l.n == 11);
	/* the next game: its block ends at the end of the text */
	assert(cheats_db_game(&l, db, 0xB00903C9, 0x3916C146, 0x4A) == 1 && l.n == 12);
	assert(!strcmp(l.c[11].name, "No Damage: Player 1") && l.c[11].ncodes == 2 && l.codes[l.c[11].code0 + 1].addr == 0x13CF08);
	cheats_free(&l);
	assert(!l.c && !l.n && !l.codes && !l.ncodes && !l.vars && !l.nvars);

	/* several ???? codes share the cheat's one list; a name with a comma in its quotes; a long name cut;
	 * 88/89, F1, unknown first byte (CT_IGNORED) in the bundled list */
	static const char db2[] =
		"crc 6BFF4758-E5FF5D5E-C:4A\n"
		"gn Mario Kart 64 (J) (1.0)\n"
		" cn Have Bonus Mode and All Gold Cups\n"
		"  8018C728 ???? \n"
		"  8018C729 ???? \n"
		"  8018C72B ???? 0000:\"Off\",00FF:\"On\"\n"
		" cn Colors\n"
		"  8018C72C ???? 2804:\"Orange,2804 Orange\",0001:\"Countryside Where Carrie's Mom Is Buried.(Fall Through Ground)\",0002:\"07 Floor 2 \\\"electromagnet chamber\\\"\",0003:\"08 Floor 3\"\n"
		" cn Press GS\\For Full Debug Menu\n"
		"  cd Press GS at the Press Start Menu\n"
		"  8818C80F 0002\n"
		" cn Boot\n"
		"  F107D9B0 0000\n"
		"  FF1E0000 0000\n"
		"  12345678 0000\n"
		" cn GS 16\n"
		"  8918C80F 0002\n"
		"  D216C556 FFFF\n"
		"  D312FC40 FD70\n"
		"  D1000000 0001\n"
		"  A0000001 0001\n"
		"  A1000002 0001\n"
		"  F0000004 0001\n";
	assert(cheats_db_game(&l, db2, 0x6BFF4758, 0xE5FF5D5E, 0x4A) == 5);
	assert(l.c[0].ncodes == 3 && l.c[0].nvars == 2 && l.codes[0].var && l.codes[1].var && l.codes[2].var);
	assert(l.vars[l.c[0].var0 + 1].value == 0xFF && !strcmp(l.vars[l.c[0].var0 + 1].name, "On"));
	assert(l.c[1].nvars == 4 && !strcmp(l.vars[l.c[1].var0 + 2].name, "07 Floor 2 \"electromagnet chamber\"") && l.vars[l.c[1].var0 + 3].value == 3);
	assert(l.vars[l.c[1].var0].value == 0x2804 && !strcmp(l.vars[l.c[1].var0].name, "Orange,2804 Orange"));
	assert(strlen(l.vars[l.c[1].var0 + 1].name) == 47 && !strncmp(l.vars[l.c[1].var0 + 1].name, "Countryside Where Carrie's Mom Is Buried.(Fall ", 47));
	assert(!strcmp(l.c[2].name, "Press GS: For Full Debug Menu") && !strcmp(l.c[2].note, "Press GS at the Press Start Menu"));
	assert(l.c[2].button && !l.c[2].boot && l.codes[l.c[2].code0].type == CT_BTN8 && l.codes[l.c[2].code0].addr == 0x18C80F);
	assert(l.c[3].boot && !l.c[3].button && l.c[3].ncodes == 3 && !l.c[3].bad_line);
	assert(l.codes[l.c[3].code0].type == CT_BOOT16 && l.codes[l.c[3].code0 + 1].type == CT_IGNORED && l.codes[l.c[3].code0 + 2].type == CT_IGNORED);
	cheat_code *k = &l.codes[l.c[4].code0];
	assert(l.c[4].button && l.c[4].ncodes == 7 && k[0].type == CT_BTN16 && k[1].type == CT_IF8_NE && k[2].type == CT_IF16_NE && k[2].value == 0xFD70);
	assert(k[3].type == CT_IF16_EQ && k[4].type == CT_W8 && k[5].type == CT_W16 && k[6].type == CT_BOOT8 && l.c[4].boot);
	cheats_free(&l);

	/* the player's file */
	assert(cheats_user_parse(&l, "Infinite lives\n81234567 0063\n# kept\n\nBroken\n8123456 0001\n80001000 0001\n") == 2 && l.n == 2);
	assert(!strcmp(l.c[0].name, "Infinite lives") && l.c[0].mine && !l.c[0].bad_line && l.c[0].ncodes == 1);
	assert(l.codes[l.c[0].code0].type == CT_W16 && l.codes[l.c[0].code0].addr == 0x234567 && l.codes[l.c[0].code0].value == 0x63);
	assert(!strcmp(l.c[1].name, "Broken") && l.c[1].mine && l.c[1].bad_line == 6 && l.c[1].ncodes == 1);
	assert(l.codes[l.c[1].code0].type == CT_W8 && l.codes[l.c[1].code0].addr == 0x001000);
	assert(!l.c[0].note[0] && !l.c[0].nvars && !l.c[0].button && !l.c[0].boot);
	/* appends; a leading code line makes "Code 1", the next free number */
	assert(cheats_user_parse(&l, "80001000 0001\nNamed\n81000000 0001\n") == 2 && l.n == 4);
	assert(!strcmp(l.c[2].name, "Code 1") && l.c[2].ncodes == 1 && l.c[2].mine && !strcmp(l.c[3].name, "Named"));
	assert(cheats_user_parse(&l, "// a comment\r\n80001000 0001\r\n") == 1 && !strcmp(l.c[4].name, "Code 2") && !l.c[4].bad_line);
	cheats_free(&l);

	/* CRLF, trimmed names, lowercase hex, bad lines (first one only), names that start with digits */
	assert(cheats_user_parse(&l,
		"  Moon jump \r\n"                 /* 1 */
		"d0123456 0020\r\n"                /* 2 */
		"81234567 01\r\n"                  /* 3: bad */
		"81234567 GGGG\r\n"                /* 4 */
		"100 Lives\r\n"                    /* 5: a name */
		"81234567 0063 \r\n"               /* 6 */
		"12345678 0001\r\n"                /* 7: bad first byte */
		"\r\n") == 2);
	assert(!strcmp(l.c[0].name, "Moon jump") && l.c[0].ncodes == 1 && l.c[0].bad_line == 3);
	assert(l.codes[l.c[0].code0].type == CT_IF8_EQ && l.codes[l.c[0].code0].addr == 0x123456 && l.codes[l.c[0].code0].value == 0x20);
	assert(!strcmp(l.c[1].name, "100 Lives") && l.c[1].ncodes == 1 && l.c[1].bad_line == 7);
	cheats_free(&l);
	assert(cheats_user_parse(&l, "A\n81234567 GGGG\n") == 1 && l.c[0].bad_line == 2 && !l.c[0].ncodes);
	/* names that start with 6 or 7 hex digits; 6 or 7 then one hex token is a broken code */
	cheats_free(&l);
	assert(cheats_user_parse(&l, "100000 Coins\n80000000 0001\nFacade\nABCDEF 1st place\n8123456 0001\n123456 00\n") == 3);
	assert(!strcmp(l.c[0].name, "100000 Coins") && l.c[0].ncodes == 1 && !l.c[0].bad_line);
	assert(!strcmp(l.c[1].name, "Facade") && !l.c[1].ncodes && !l.c[1].bad_line);
	assert(!strcmp(l.c[2].name, "ABCDEF 1st place") && !l.c[2].ncodes && l.c[2].bad_line == 5);
	cheats_free(&l);
	assert(cheats_user_parse(&l, "A\n") == 1);
	assert(cheats_user_parse(&l, "Mine\\Kept\n") == 1 && !strcmp(l.c[1].name, "Mine\\Kept")); /* the player's "\" stays */
	cheats_free(&l);
	assert(cheats_user_parse(&l, "A\n812345678 0001\n81234567  0001\n81234567 00011\n") == 1 && l.c[0].bad_line == 2 && !l.c[0].ncodes);
	cheats_free(&l);

	/* 88/89 set button, F1 sets boot; DE is CT_IGNORED and not bad */
	assert(cheats_user_parse(&l, "Btn\n88123456 0001\nBtn16\n89123456 0001\nBoot\nF1000400 2400\nIgn\nDE000400 0000\nAll\n50000402 0000\nA0000001 0001\nA1000002 0001\nD1000002 0001\nD2000002 0001\nD3000002 0001\nF0000002 0001\nFF000000 0000\nCC000000 0000\nEE000000 0000\n") == 5);
	assert(l.c[0].button && !l.c[0].boot && l.codes[l.c[0].code0].type == CT_BTN8);
	assert(l.c[1].button && l.codes[l.c[1].code0].type == CT_BTN16);
	assert(l.c[2].boot && !l.c[2].button && l.codes[l.c[2].code0].type == CT_BOOT16 && l.codes[l.c[2].code0].addr == 0x000400 && l.codes[l.c[2].code0].value == 0x2400);
	assert(!l.c[3].bad_line && l.c[3].ncodes == 1 && l.codes[l.c[3].code0].type == CT_IGNORED && !l.c[3].button && !l.c[3].boot);
	k = &l.codes[l.c[4].code0];
	assert(!l.c[4].bad_line && l.c[4].ncodes == 10 && l.c[4].boot && k[0].type == CT_REPEAT && k[1].type == CT_W8 && k[2].type == CT_W16);
	assert(k[3].type == CT_IF16_EQ && k[4].type == CT_IF8_NE && k[5].type == CT_IF16_NE && k[6].type == CT_BOOT8);
	assert(k[7].type == CT_IGNORED && k[8].type == CT_IGNORED && k[9].type == CT_IGNORED);
	cheats_free(&l);

	/* a long name is cut to 95 bytes; nothing at all adds nothing */
	char longname[200];
	memset(longname, 'x', 150);
	strcpy(longname + 150, "\n80000000 0001\n");
	assert(cheats_user_parse(&l, longname) == 1 && strlen(l.c[0].name) == 95 && l.c[0].ncodes == 1);
	assert(cheats_user_parse(&l, "") == 0 && cheats_user_parse(&l, "\n# x\n\n") == 0 && l.n == 1);
	cheats_free(&l);
	cheats_free(&l);

	/* a failed realloc: the cheat in progress is taken back, those before it stay, -1 */
	char big[512] = "A\n80000000 0001\nB\n";
	for (i = 0; i < 20; i++)
		strcat(big, "81000010 0002\n");
	calls = 0, fail_at = 3; /* the cheats, A's code, B's 16th code */
	assert(cheats_user_parse(&l, big) == -1 && l.n == 1 && !strcmp(l.c[0].name, "A") && l.ncodes == 1 && !l.nvars);
	fail_at = 0;
	assert(cheats_user_parse(&l, big) == 2 && l.n == 3 && l.c[2].ncodes == 20 && l.c[2].code0 == 2 && !l.c[2].bad_line);
	cheats_free(&l);
	calls = 0, fail_at = 3; /* the cheats, the codes, Laps Of Race's variants */
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F6, 0x4A) == -1 && l.n == 5 && l.ncodes == 9 && !l.nvars);
	fail_at = 0;
	cheats_free(&l);
	char names[256] = "";
	for (i = 0; i < 17; i++)
		strcat(names, "Name\n");
	calls = 0, fail_at = 2; /* the 17th cheat */
	assert(cheats_user_parse(&l, names) == -1 && l.n == 16);
	fail_at = 0;
	cheats_free(&l);

	puts("test_cheats: all passed");
	return 0;
}
