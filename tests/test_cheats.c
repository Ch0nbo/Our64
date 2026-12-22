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

/* a file read whole, NUL-terminated (tests/Makefile: OUR64_CHEATDB_TXT, OUR64_OWNCHEATS_TXT) */
static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	assert(f);
	assert(!fseek(f, 0, SEEK_END));
	const long n = ftell(f);
	assert(n > 0 && !fseek(f, 0, SEEK_SET));
	char *t = malloc((size_t)n + 1);
	assert(t && fread(t, 1, (size_t)n, f) == (size_t)n);
	t[n] = 0;
	fclose(f);
	return t;
}

/* Our64's own list (our64cheat.txt): the game's "Widescreen 16:9", read after
 * the bundled list's cheats for the same game, as cheats_wiiu.c's load does:
 * exactly one, marked ws (cheats_wide gives it), its note naming Picture >
 * Shape, n codes and none of them ????. code and value, when not NULL, are
 * its codes as Project64's enhancement file has them. nrs restore codes (the
 * game's own values, Task 7), in pairs: a condition on an address the cheat
 * writes, equal to a value the cheat writes there, then the write of the
 * game's own value at that address, so a restore writes only where the
 * cheat's value still is; no restored value is a later pair's condition at
 * the same address (it would run that pair too); every address the cheat
 * writes is restored but a no-op one (the cheat writing the game's own value,
 * noop[]). rcode and rvalue, when not NULL, are those restore codes. */
static void own_widescreen(const char *mupen, const char *own, uint32_t crc1, uint32_t crc2, unsigned char country,
                           const uint32_t *code, const uint16_t *value, int n,
                           const uint32_t *rcode, const uint16_t *rvalue, int nrs, const char *note_has)
{
	cheat_list l = {0};
	const int nb = cheats_db_game(&l, mupen, crc1, crc2, country);
	assert(nb >= 0 && find(&l, "Widescreen 16:9") < 0); /* the bundled list has none of its own */
	assert(cheats_db_game(&l, own, crc1, crc2, country) == 1 && l.n == nb + 1);
	int found = 0;
	for (int i = 0; i < l.n; i++)
		found += !strncmp(l.c[i].name, "Widescreen 16:9", 15);
	assert(found == 1 && cheats_wide(&l) == nb);
	const cheat *c = &l.c[nb];
	assert(!strcmp(c->name, "Widescreen 16:9") && c->wide && !c->mine && !c->bad_line && !c->nvars && !c->button && !c->boot);
	assert(strstr(c->note, "Draws the game wider, in 16:9. Also in This Game's Settings > Picture > Shape.") == c->note);
	assert(!note_has || strstr(c->note, note_has));
	assert(c->ncodes == n && c->nrcodes == nrs && c->rcode0 == c->code0 + n);
	for (int i = 0; i < n; i++) {
		const cheat_code *k = &l.codes[c->code0 + i];
		assert(!k->var && (k->type == CT_W16 || k->type == CT_IF16_EQ));
		if (code)
			assert(k->addr == (code[i] & 0xFFFFFF) && k->value == value[i] &&
			       k->type == ((code[i] >> 24) == 0x81 ? CT_W16 : CT_IF16_EQ));
	}
	for (int i = 0; rcode && i < nrs; i++) {
		const cheat_code *k = &l.codes[c->rcode0 + i];
		assert(k->addr == (rcode[i] & 0xFFFFFF) && k->value == rvalue[i] &&
		       k->type == ((rcode[i] >> 24) == 0x81 ? CT_W16 : CT_IF16_EQ));
	}
	static const struct { uint32_t crc1, addr; } noop[] = {
		{ 0xB30ED978, 0x0D48BA }, /* F-ZERO X (U): the cheat writes 0000, the game's own */
	};
	const cheat_code *cc = &l.codes[c->code0], *rc = &l.codes[c->rcode0];
	assert(nrs % 2 == 0);
	for (int p = 0; p < nrs; p += 2) {
		const cheat_code *g = &rc[p], *w = &rc[p + 1];
		assert(!g->var && !w->var && g->type == CT_IF16_EQ && w->type == CT_W16 && g->addr == w->addr && g->value != w->value);
		int cheat_writes = 0;
		for (int i = 0; i < n; i++)
			cheat_writes += cc[i].type == CT_W16 && cc[i].addr == g->addr && cc[i].value == g->value;
		assert(cheat_writes);
		for (int q = p + 2; q < nrs; q += 2)
			assert(rc[q].addr != w->addr || rc[q].value != w->value);
	}
	for (int i = 0; nrs && i < n; i++) {
		if (cc[i].type != CT_W16)
			continue;
		int restored = 0, skip = 0;
		for (int p = 0; p < nrs; p += 2)
			restored += rc[p].addr == cc[i].addr;
		for (unsigned j = 0; j < sizeof noop / sizeof noop[0]; j++)
			skip += noop[j].crc1 == crc1 && noop[j].addr == cc[i].addr;
		assert(skip ? !restored : restored);
	}
	cheats_free(&l);
}


/* cheats_run: a 64 KB RDRAM and the bytes reported changed */
static uint8_t ram[0x10000];
static uint32_t chg[64];
static int nchg;
static void on_changed(uint32_t phys, void *ctx)
{
	assert(ctx == ram);
	if (nchg < 64)
		chg[nchg] = phys;
	nchg++;
}
static const cheat_mem M = { ram, sizeof ram, on_changed, ram };

/* runs l with every cheat on at variant var (none past 16) */
static void run_list(const cheat_list *l, int var, int when, int gs)
{
	cheat_state s[16];
	assert(l->n <= 16);
	for (int i = 0; i < l->n; i++)
		s[i].on = 1, s[i].var = var;
	nchg = 0;
	cheats_run(l, s, &M, when, gs);
}

/* the player's file text, every cheat on */
static void run(const char *text, int when, int gs)
{
	cheat_list l = {0};
	assert(cheats_user_parse(&l, text) > 0);
	run_list(&l, 0, when, gs);
	cheats_free(&l);
}

static uint16_t rd16(uint32_t a) { return (uint16_t)(ram[a] << 8 | ram[a + 1]); }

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

	/* a bundled name over 95 bytes keeps its start and its end (mupencheat.txt lines 5331-5334, 5459-5462:
	 * Clay Fighter 63 1/3; cut at 95 they ended "Player " and Player 1 and 2 shared one name) */
	{
		static const char clay[] =
			"crc 2B6FA7C0-09A71225-C:45\n"
			"gn Clay Fighter 63 1-3 (U)\n"
			" cn Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room Stage\\Can't be Stunned\\Player 1\n"
			"  801EFD93 0000\n"
			" cn Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room Stage\\Infinite Energy\\Player 1\n"
			"  801EFD9B 00AA\n"
			" cn Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room Stage\\Can't be Stunned\\Player 2\n"
			"  801F0283 0000\n"
			" cn Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room Stage\\Infinite Energy\\Player 2\n"
			"  801F028B 00AA\n"
			" cn Boogerhenge, Tureen Toilet Stage\\No Energy\\Player 1\n"
			"  801EF1BB 0000\n";
		cheat_list k = {0};
		assert(cheats_db_game(&k, clay, 0x2B6FA7C0, 0x09A71225, 0x45) == 5);
		assert(!strcmp(k.c[0].name, "Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room St...Can't be Stunned: Player 1"));
		assert(!strcmp(k.c[3].name, "Kiln's Laboratory, Kiln's Hideout, Fiery Furnace, Research Room Sta...Infinite Energy: Player 2"));
		const char *end[4] = { "Can't be Stunned: Player 1", "Infinite Energy: Player 1", "Can't be Stunned: Player 2", "Infinite Energy: Player 2" };
		for (int a = 0; a < 4; a++) {
			const size_t n = strlen(k.c[a].name), m = strlen(end[a]);
			assert(n <= 95 && n > m && !strcmp(k.c[a].name + n - m, end[a]) && k.c[a].name[n - 1] != ' ');
			assert(!strncmp(k.c[a].name, "Kiln's Laboratory, ", 19) && strstr(k.c[a].name, "..."));
			for (int b = 0; b < a; b++)
				assert(strcmp(k.c[a].name, k.c[b].name));
		}
		assert(!strcmp(k.c[4].name, "Boogerhenge, Tureen Toilet Stage: No Energy: Player 1")); /* a short name unchanged */
		cheats_free(&k);
		/* exactly 95 bytes after "\\" to ": ": unchanged; a player's name cut at 95 ends with no space */
		char d95[256], u[256], n95[96];
		memset(n95, 'n', 92); n95[92] = 0;
		snprintf(d95, sizeof d95, "crc 2B6FA7C0-09A71225-C:45\n cn %s\\x\n  801EFD93 0000\n", n95);
		assert(cheats_db_game(&k, d95, 0x2B6FA7C0, 0x09A71225, 0x45) == 1 && strlen(k.c[0].name) == 95);
		assert(!strncmp(k.c[0].name, n95, 92) && !strcmp(k.c[0].name + 92, ": x"));
		cheats_free(&k);
		memset(n95, 'm', 94); n95[94] = 0;
		snprintf(u, sizeof u, "%s and more\n80001000 0001\n", n95);
		assert(cheats_user_parse(&k, u) == 1 && !strcmp(k.c[0].name, n95));
		cheats_free(&k);
	}

	/* names are unique in a list: a repeat takes " (2)", " (3)"... (mupencheat.txt lines 7732-7741 and 7763-7772: WWF) */
	{
		static const char wwf[] =
			"crc BDF9766D-BD068D70-C:45\n"
			" cn 1 On 2 & 2 On 1 Modes\\Player 2\\Infinite Health\n"
			"  D0296E4D 0029\n  81298270 0000\n  D0296E4D 0029\n  81298272 0000\n"
			" cn 1 On 2 & 2 On 1 Modes\\Player 2\\Infinite Health\n"
			"  D0296E4D 0029\n  81298270 00FF\n  D0296E4D 0029\n  81298272 00FF\n"
			" cn 1 On 2 & 2 On 1 Modes\\Player 2\\Infinite Health\n"
			"  D0296E4D 0029\n  81299510 0000\n  D0296E4D 0029\n  81299512 0000\n"
			" cn 1 On 2 & 2 On 1 Modes\\Player 2\\Infinite Health\n"
			"  D0296E4D 0029\n  81299510 00FF\n  D0296E4D 0029\n  81299512 00FF\n";
		cheat_list k = {0};
		assert(cheats_db_game(&k, wwf, 0xBDF9766D, 0xBD068D70, 0x45) == 4);
		assert(!strcmp(k.c[0].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health"));
		assert(!strcmp(k.c[1].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (2)"));
		assert(!strcmp(k.c[2].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (3)"));
		assert(!strcmp(k.c[3].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (4)"));
		assert(k.ncodes == 16 && k.codes[k.c[1].code0 + 1].value == 0x00FF); /* the codes stay their own */
		/* a player's cheat named as a bundled one, and as a numbered one */
		assert(cheats_user_parse(&k, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health\n80001000 0001\n"
		                             "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (2)\n80001000 0002\n") == 2);
		assert(!strcmp(k.c[4].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (5)") && k.c[4].mine);
		assert(!strcmp(k.c[5].name, "1 On 2 & 2 On 1 Modes: Player 2: Infinite Health (2) (2)") && k.c[5].mine); /* its own name, numbered */
		cheats_free(&k);
		/* "(2)" taken by a later cheat: the next number free in the whole list */
		assert(cheats_user_parse(&k, "A\n80001000 0001\nA\n80001000 0002\nA (2)\n80001000 0003\n") == 3);
		assert(!strcmp(k.c[0].name, "A") && !strcmp(k.c[1].name, "A (3)") && !strcmp(k.c[2].name, "A (2)"));
		cheats_free(&k);
		/* AeroGauge, then a player's cheat named as a bundled one */
		assert(cheats_db_game(&k, db, 0x80F41131, 0x384645F6, 0x4A) == 11);
		assert(cheats_user_parse(&k, "No Damage: Player 1\n80001000 0001\n") == 1);
		assert(!strcmp(k.c[11].name, "No Damage: Player 1 (2)") && !strcmp(k.c[0].name, "No Damage: Player 1"));
		cheats_free(&k);
		/* two "New code 1": the second shows " (2)"; the next name is "New code 2"; delete still counts by nth */
		static const char two[] = "New code 1\n80001000 0001\nNew code 1\n80001000 0002\n";
		assert(cheats_user_parse(&k, two) == 2);
		assert(!strcmp(k.c[0].name, "New code 1") && !strcmp(k.c[1].name, "New code 1 (2)"));
		char nx[32];
		cheats_user_next_name(&k, nx, sizeof nx);
		assert(!strcmp(nx, "New code 2"));
		cheats_free(&k);
		char o2[128];
		assert(cheats_user_delete(two, 1, o2, sizeof o2) == 0 && !strcmp(o2, "New code 1\n80001000 0001\n"));
		assert(cheats_user_delete(two, 0, o2, sizeof o2) == 0 && !strcmp(o2, "New code 1\n80001000 0002\n"));
		/* a 95-byte name repeated: the base cut so the whole stays within 95, no space before " (2)" */
		char d2[512], n95[96];
		memset(n95, 'w', 95); n95[95] = 0; n95[60] = ' ';
		snprintf(d2, sizeof d2, "crc 2B6FA7C0-09A71225-C:45\n cn %s\n  80001000 0001\n cn %s\n  80001000 0002\n", n95, n95);
		assert(cheats_db_game(&k, d2, 0x2B6FA7C0, 0x09A71225, 0x45) == 2 && !strcmp(k.c[0].name, n95));
		const size_t l1 = strlen(k.c[1].name);
		assert(l1 <= 95 && !strcmp(k.c[1].name + l1 - 4, " (2)") && k.c[1].name[l1 - 5] != ' ' && strstr(k.c[1].name, "..."));
		cheats_free(&k);
		snprintf(d2, sizeof d2, "%s\n80001000 0001\n%s\n80001000 0002\n", n95, n95);
		assert(cheats_user_parse(&k, d2) == 2 && !strcmp(k.c[0].name, n95));
		assert(!strncmp(k.c[1].name, n95, 91) && !strcmp(k.c[1].name + 91, " (2)"));
		cheats_free(&k);
	}

	/* wrong country or crc: nothing added */
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F6, 0x45) == 0 && l.n == 11);
	assert(cheats_db_game(&l, db, 0x80F41131, 0x384645F7, 0x4A) == 0 && l.n == 11);
	assert(cheats_db_game(&l, db, 0x80F41132, 0x384645F6, 0x4A) == 0 && l.n == 11);
	assert(cheats_db_game(&l, "", 0x80F41131, 0x384645F6, 0x4A) == 0 && l.n == 11);
	/* the next game: its block ends at the end of the text (added to the same list: a repeated name numbered) */
	assert(cheats_db_game(&l, db, 0xB00903C9, 0x3916C146, 0x4A) == 1 && l.n == 12);
	assert(!strcmp(l.c[11].name, "No Damage: Player 1 (2)") && l.c[11].ncodes == 2 && l.codes[l.c[11].code0 + 1].addr == 0x13CF08);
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


	/* cheats_run. 80 writes one byte and reports it; the same value again reports nothing */
	memset(ram, 0, sizeof ram);
	run("A\n80001000 0005\n", CHEATS_VI, 0);
	assert(ram[0x1000] == 5 && nchg == 1 && chg[0] == 0x1000);
	run("A\n80001000 0005\n", CHEATS_VI, 0);
	assert(ram[0x1000] == 5 && nchg == 0);
	run("A\n80FF1234 1299\n", CHEATS_VI, 0); /* not below size: dropped, not masked */
	assert(ram[0x1234] == 0 && nchg == 0);
	run("A\n80001234 1299\n", CHEATS_VI, 0); /* the value's low byte */
	assert(ram[0x1234] == 0x99 && nchg == 1 && chg[0] == 0x1234);
	run("A\n8000FFFF 0001\n8100FFFF 1234\n", CHEATS_VI, 0); /* the last byte; a 16-bit one made even still fits */
	assert(ram[0xFFFF] == 0x34 && ram[0xFFFE] == 0x12 && nchg == 3);
	/* 4 MB (no Expansion Pak): an 8 MB address writes nothing, and nothing in low RAM */
	{
		uint8_t *big = calloc(1, 0x400000);
		cheat_list l = {0};
		cheat_state on = { 1, 0 };
		cheat_mem m = { big, 0x400000, on_changed, ram };
		assert(big && cheats_user_parse(&l, "A\n807FCC45 0001\n817FCC46 0001\n803FCC45 0002\n") == 1);
		nchg = 0;
		cheats_run(&l, &on, &m, CHEATS_VI, 0);
		assert(big[0x3FCC45] == 2 && big[0x3FCC47] == 0 && nchg == 1 && chg[0] == 0x3FCC45);
		cheats_free(&l);
		free(big);
	}
	/* a size of 0, or not a power of two: nothing runs */
	{
		cheat_list l = {0};
		cheat_state on = { 1, 0 };
		cheat_mem m0 = { ram, 0, on_changed, ram }, m3 = { ram, 0x3000, on_changed, ram };
		assert(cheats_user_parse(&l, "A\n80000010 0001\n") == 1);
		nchg = 0;
		cheats_run(&l, &on, &m0, CHEATS_VI, 0);
		cheats_run(&l, &on, &m3, CHEATS_VI, 0);
		assert(ram[0x10] == 0 && nchg == 0);
		cheats_free(&l);
	}
	/* 81 writes two bytes, high first; a high byte that already matches is not reported */
	run("A\n81002000 1234\n", CHEATS_VI, 0);
	assert(ram[0x2000] == 0x12 && ram[0x2001] == 0x34 && nchg == 2 && chg[0] == 0x2000 && chg[1] == 0x2001);
	run("A\n81002000 12AB\n", CHEATS_VI, 0);
	assert(rd16(0x2000) == 0x12AB && nchg == 1 && chg[0] == 0x2001);
	run("A\n81002003 5678\n", CHEATS_VI, 0); /* made even */
	assert(rd16(0x2002) == 0x5678 && ram[0x2004] == 0 && nchg == 2);
	/* A0/A1 act as 80/81 */
	run("A\nA0003000 0042\nA1003002 BEEF\n", CHEATS_VI, 0);
	assert(ram[0x3000] == 0x42 && rd16(0x3002) == 0xBEEF && nchg == 3);
	/* changed may be NULL */
	{
		cheat_list l = {0};
		cheat_state on = { 1, 0 };
		cheat_mem m = { ram, sizeof ram, NULL, NULL };
		assert(cheats_user_parse(&l, "A\n80003100 0007\n") == 1);
		cheats_run(&l, &on, &m, CHEATS_VI, 0);
		assert(ram[0x3100] == 7);
		cheats_free(&l);
	}
	/* two cheats on one byte: list order, the later wins; an off cheat does nothing */
	run("A\n80003200 0001\nB\n80003200 0002\n", CHEATS_VI, 0);
	assert(ram[0x3200] == 2 && nchg == 2);
	/* two cheats on one byte report it every pass (each write that changes it) */
	{
		cheat_list l = {0};
		assert(cheats_user_parse(&l, "A\n80002000 0001\nB\n80002000 0002\n") == 2);
		run_list(&l, 0, CHEATS_VI, 0);
		run_list(&l, 0, CHEATS_VI, 0);
		assert(ram[0x2000] == 2 && nchg == 2 && chg[0] == 0x2000 && chg[1] == 0x2000);
		cheats_free(&l);
	}
	{
		cheat_list l = {0};
		cheat_state st[2] = { { 0, 0 }, { 1, 0 } };
		assert(cheats_user_parse(&l, "Off\n80003300 0001\nOn\n80003301 0001\n") == 2);
		nchg = 0;
		cheats_run(&l, st, &M, CHEATS_VI, 0);
		assert(ram[0x3300] == 0 && ram[0x3301] == 1 && nchg == 1);
		cheats_free(&l);
	}

	/* D0 true runs the next code, false skips it; D2 the inverse; D1/D3 16-bit */
	memset(ram, 0, sizeof ram);
	ram[0x4000] = 0x20;
	ram[0x4010] = 0x12, ram[0x4011] = 0x34;
	run("A\nD0004000 0020\n80004001 0001\n", CHEATS_VI, 0);
	assert(ram[0x4001] == 1);
	run("A\nD0004000 0021\n80004002 0001\n", CHEATS_VI, 0);
	assert(ram[0x4002] == 0 && nchg == 0);
	run("A\nD0004000 0120\n80004003 0001\n", CHEATS_VI, 0); /* the value's low byte */
	assert(ram[0x4003] == 1);
	run("A\nD2004000 0020\n80004004 0001\n", CHEATS_VI, 0);
	assert(ram[0x4004] == 0);
	run("A\nD2004000 0021\n80004005 0001\n", CHEATS_VI, 0);
	assert(ram[0x4005] == 1);
	run("A\nD1004010 1234\n80004020 0001\n", CHEATS_VI, 0);
	assert(ram[0x4020] == 1);
	run("A\nD1004011 1234\n80004021 0001\n", CHEATS_VI, 0); /* made even */
	assert(ram[0x4021] == 1);
	run("A\nD1004010 1235\n80004022 0001\n", CHEATS_VI, 0);
	assert(ram[0x4022] == 0);
	run("A\nD3004010 1234\n80004023 0001\n", CHEATS_VI, 0);
	assert(ram[0x4023] == 0);
	run("A\nD3004010 1235\n80004024 0001\n", CHEATS_VI, 0);
	assert(ram[0x4024] == 1);
	/* false skips only the next code; a conditional as the last code does nothing */
	run("A\nD0004000 0021\n80004030 0001\n80004031 0001\n", CHEATS_VI, 0);
	assert(ram[0x4030] == 0 && ram[0x4031] == 1);
	run("A\nD0004000 0020\n", CHEATS_VI, 0);
	assert(nchg == 0);
	/* a conditional past the end is false (even D2); a conditional at the boot pass skips nothing */
	run("A\nD0010000 0000\n80004033 0001\nD2010000 0001\n80004034 0001\n", CHEATS_VI, 0);
	assert(ram[0x4033] == 0 && ram[0x4034] == 0 && nchg == 0);
	run("A\nD0004000 0099\nF0004035 0001\n", CHEATS_BOOT, 0);
	assert(ram[0x4035] == 1);
	/* a false conditional skips an ignored code like any other */
	run("A\nD0004000 0021\nDE000000 0000\n80004032 0001\n", CHEATS_VI, 0);
	assert(ram[0x4032] == 1);

	/* D0 then a 50 repeater: false skips the repeater and its code together */
	run("A\nD0004000 0021\n50000202 0001\n80005000 0001\n80005010 0009\n", CHEATS_VI, 0);
	assert(ram[0x5000] == 0 && ram[0x5002] == 0 && ram[0x5010] == 9);
	run("A\nD0004000 0020\n50000202 0001\n80005000 0001\n80005011 0009\n", CHEATS_VI, 0);
	assert(ram[0x5000] == 1 && ram[0x5002] == 2 && ram[0x5011] == 9 && nchg == 3);

	/* 50000302 0001 + 80001000 0005 writes 5, 6, 7 at 0x1000, 0x1002, 0x1004 */
	memset(ram, 0, sizeof ram);
	run("A\n50000302 0001\n80001000 0005\n", CHEATS_VI, 0);
	assert(ram[0x1000] == 5 && ram[0x1002] == 6 && ram[0x1004] == 7 && ram[0x1001] == 0 && ram[0x1006] == 0);
	assert(nchg == 3 && chg[0] == 0x1000 && chg[1] == 0x1002 && chg[2] == 0x1004);
	/* values wrap in 16 and 8 bits (0000 over 0000 is no change) */
	run("A\n50000204 0001\n81006000 FFFF\n", CHEATS_VI, 0);
	assert(rd16(0x6000) == 0xFFFF && rd16(0x6004) == 0 && nchg == 2);
	run("A\n50000201 0002\n800060F0 00FF\n", CHEATS_VI, 0);
	assert(ram[0x60F0] == 0xFF && ram[0x60F1] == 0x01);
	/* a repeater running past the end stops writing there: no wrap to low RAM */
	run("A\n50000280 0000\n8000FFC0 0001\n", CHEATS_VI, 0);
	assert(ram[0xFFC0] == 1 && ram[0x0040] == 0 && nchg == 1);
	/* a count of 00 writes nothing (the code after runs); a repeater before a repeater takes it, no effect */
	run("A\n50000002 0001\n80007100 0001\n80007101 0001\n", CHEATS_VI, 0);
	assert(ram[0x7100] == 0 && ram[0x7101] == 1 && nchg == 1);
	run("A\n50000202 0001\n50000202 0001\n80007200 0001\n", CHEATS_VI, 0);
	assert(ram[0x7200] == 1 && ram[0x7202] == 0 && nchg == 1);
	/* a repeater as the last code does nothing; one before a D0 takes it, and the code after runs */
	run("A\n80007001 0003\n50000202 0001\n", CHEATS_VI, 0);
	assert(ram[0x7001] == 3 && nchg == 1);
	run("A\n50000202 0001\nD0004000 0099\n80007000 0001\n", CHEATS_VI, 0);
	assert(ram[0x7000] == 1 && nchg == 1);

	/* 88 writes only with gs_held; 89 16 bits; repeated by the same rule */
	run("A\n88008000 0001\n", CHEATS_VI, 0);
	assert(ram[0x8000] == 0 && nchg == 0);
	run("A\n88008000 0001\n", CHEATS_VI, 1);
	assert(ram[0x8000] == 1 && nchg == 1);
	run("A\n89008002 1234\n", CHEATS_VI, 1);
	assert(rd16(0x8002) == 0x1234);
	run("A\n50000202 0001\n88008010 0001\n", CHEATS_VI, 0);
	assert(ram[0x8010] == 0 && ram[0x8012] == 0);
	run("A\n50000202 0001\n88008010 0001\n", CHEATS_VI, 1);
	assert(ram[0x8010] == 1 && ram[0x8012] == 2);

	/* F1 writes only at CHEATS_BOOT, and 80 never at BOOT; F0 8 bits; a repeated F0 at BOOT only */
	run("A\nF1009000 2400\n", CHEATS_VI, 0);
	assert(rd16(0x9000) == 0 && nchg == 0);
	run("A\nF1009000 2400\nF0009004 0011\n80009010 0001\n", CHEATS_BOOT, 1);
	assert(rd16(0x9000) == 0x2400 && ram[0x9004] == 0x11 && ram[0x9010] == 0 && nchg == 2);
	run("A\n50000202 0001\nF0009020 0001\n", CHEATS_VI, 0);
	assert(ram[0x9020] == 0 && ram[0x9022] == 0);
	run("A\n50000202 0001\nF0009020 0001\n", CHEATS_BOOT, 0);
	assert(ram[0x9020] == 1 && ram[0x9022] == 2);

	/* a ???? cheat with var 2 writes the third variant's value; a variant not in the list, or a
	 * ???? cheat with no list, skips that code only */
	static const char db3[] =
		"crc 12345678-9ABCDEF0-C:45\n"
		"gn Test\n"
		" cn Pick\n"
		"  8000A100 ???? 0001:\"One\",0002:\"Two\",0007:\"Seven\"\n"
		"  8100A102 ????\n"
		"  8000A104 0001\n"
		" cn No list\n"
		"  8000A200 ????\n"
		"  8000A201 0001\n";
	memset(ram, 0, sizeof ram);
	assert(cheats_db_game(&l, db3, 0x12345678, 0x9ABCDEF0, 0x45) == 2 && l.c[0].nvars == 3 && l.c[1].nvars == 0);
	run_list(&l, 3, CHEATS_VI, 0);
	assert(ram[0xA100] == 0 && rd16(0xA102) == 0 && ram[0xA104] == 1 && ram[0xA200] == 0 && ram[0xA201] == 1 && nchg == 2);
	run_list(&l, -1, CHEATS_VI, 0);
	assert(ram[0xA100] == 0 && rd16(0xA102) == 0 && nchg == 0);
	run_list(&l, 2, CHEATS_VI, 0);
	assert(ram[0xA100] == 7 && rd16(0xA102) == 7 && ram[0xA200] == 0 && nchg == 2);
	cheats_free(&l);
	/* a repeated ???? code adds to the variant's value */
	static const char db4[] =
		"crc 12345678-9ABCDEF0-C:45\n"
		"gn Test\n"
		" cn Pick\n"
		"  50000302 0010\n"
		"  8000A300 ???? 0001:\"One\",0002:\"Two\"\n";
	assert(cheats_db_game(&l, db4, 0x12345678, 0x9ABCDEF0, 0x45) == 1);
	run_list(&l, 1, CHEATS_VI, 0);
	assert(ram[0xA300] == 0x02 && ram[0xA302] == 0x12 && ram[0xA304] == 0x22);
	cheats_free(&l);

	/* a cheat with a bad line never runs, even when on */
	assert(cheats_user_parse(&l, "Broken\n8000B000 0001\n8123456 0001\n") == 1 && l.c[0].bad_line == 3);
	run_list(&l, 0, CHEATS_VI, 1);
	run_list(&l, 0, CHEATS_BOOT, 1);
	assert(ram[0xB000] == 0 && nchg == 0);
	cheats_free(&l);

	/* the player's file: deleting the nth cheat removes its name, code and bad lines only */
	static const char three[] =
		"// my codes\r\n"
		"\n"
		"First\n"
		"80001000 0001\n"
		"8123456 0001  \n"    /* First's bad line: kept */
		"\n"
		"  Second \r\n"
		"81002000 0002\r\n"
		"# about Second\n"   /* between Second's lines: kept */
		"8123456 0002\n"     /* Second's bad line: goes with it */
		"\n"
		"Third\n"
		"80003000 0003";     /* no final newline */
	char out[512];
	assert(cheats_user_delete(three, 1, out, sizeof out) == 0);
	assert(!strcmp(out, "// my codes\r\n\nFirst\n80001000 0001\n8123456 0001  \n\n# about Second\n\nThird\n80003000 0003"));
	assert(cheats_user_parse(&l, out) == 2 && !strcmp(l.c[0].name, "First") && l.c[0].bad_line == 5 && !strcmp(l.c[1].name, "Third"));
	cheats_free(&l);
	assert(cheats_user_delete(three, 2, out, sizeof out) == 0);
	assert(!strcmp(out, "// my codes\r\n\nFirst\n80001000 0001\n8123456 0001  \n\n  Second \r\n81002000 0002\r\n# about Second\n8123456 0002\n\n"));
	assert(cheats_user_delete(three, 0, out, sizeof out) == 0);
	assert(!strcmp(out, "// my codes\r\n\n\n  Second \r\n81002000 0002\r\n# about Second\n8123456 0002\n\nThird\n80003000 0003"));
	/* no nth cheat: -2, out empty */
	strcpy(out, "x");
	assert(cheats_user_delete(three, 3, out, sizeof out) == -2 && !out[0]);
	strcpy(out, "x");
	assert(cheats_user_delete(three, -1, out, sizeof out) == -2 && !out[0]);
	assert(cheats_user_delete("", 0, out, sizeof out) == -2 && cheats_user_delete("# x\n\n", 0, out, sizeof out) == -2);
	assert(cheats_user_delete(NULL, 0, out, sizeof out) == -2);
	/* no room: size counts the NUL; -1 leaves out empty */
	size_t need = strlen("// my codes\r\n\nFirst\n80001000 0001\n8123456 0001  \n\n# about Second\n\nThird\n80003000 0003") + 1;
	strcpy(out, "x");
	assert(cheats_user_delete(three, 1, out, (unsigned)need - 1) == -1 && !out[0]);
	assert(cheats_user_delete(three, 1, out, (unsigned)need) == 0 && strlen(out) == need - 1);
	assert(cheats_user_delete(three, 1, out, 0) == -1);
	/* a "Code 1" made from codes before any name is cheat 0: its code and bad lines go, the comment stays */
	static const char unnamed[] = "80001000 0001\n// c\n8123456 0001\nNamed\n80002000 0002\n";
	assert(cheats_user_delete(unnamed, 0, out, sizeof out) == 0 && !strcmp(out, "// c\nNamed\n80002000 0002\n"));
	assert(cheats_user_delete(unnamed, 1, out, sizeof out) == 0 && !strcmp(out, "80001000 0001\n// c\n8123456 0001\n"));
	assert(cheats_user_delete(unnamed, 2, out, sizeof out) == -2);
	/* names that look like codes but are not ("100000 Coins", "Facade") are cheats of their own */
	assert(cheats_user_delete("100000 Coins\n80000000 0001\nFacade\n", 1, out, sizeof out) == 0 && !strcmp(out, "100000 Coins\n80000000 0001\n"));

	/* appending a cheat: "\n"-ended lines at the end, a "\n" first when the text has none */
	assert(cheats_user_append("A\n80001000 0001", "B", "81002000 0002", out, sizeof out) == 0);
	assert(!strcmp(out, "A\n80001000 0001\nB\n81002000 0002\n"));
	assert(cheats_user_append("A\r\n", "B", "81002000 0002", out, sizeof out) == 0 && !strcmp(out, "A\r\nB\n81002000 0002\n"));
	assert(cheats_user_append("", "B", "81002000 0002", out, sizeof out) == 0 && !strcmp(out, "B\n81002000 0002\n"));
	assert(cheats_user_append(NULL, "B", "81002000 0002", out, sizeof out) == 0 && !strcmp(out, "B\n81002000 0002\n"));
	assert(cheats_user_append("", "  Moon jump\t ", "81002000 0002", out, sizeof out) == 0 && !strcmp(out, "Moon jump\n81002000 0002\n"));
	/* the round trip: that name and that one code */
	assert(cheats_user_append(three, "Max health", "8112ABCD 03E7", out, sizeof out) == 0);
	assert(cheats_user_parse(&l, out) == 4 && !strcmp(l.c[3].name, "Max health") && l.c[3].mine && !l.c[3].bad_line && l.c[3].ncodes == 1);
	assert(l.codes[l.c[3].code0].type == CT_W16 && l.codes[l.c[3].code0].addr == 0x12ABCD && l.codes[l.c[3].code0].value == 0x3E7);
	assert(l.c[2].ncodes == 1 && !strcmp(l.c[2].name, "Third"));
	cheats_free(&l);
	assert(cheats_user_append("", "Facade", "80000000 0001", out, sizeof out) == 0 && cheats_user_parse(&l, out) == 1 && !strcmp(l.c[0].name, "Facade"));
	cheats_free(&l);
	assert(cheats_user_append("", "100000 Coins", "80000000 0001", out, sizeof out) == 0 && cheats_user_parse(&l, out) == 1 && !strcmp(l.c[0].name, "100000 Coins"));
	cheats_free(&l);
	/* a name that would not read back: -2, out empty */
	static const char *const unnamable[] = { "", "  \t", "a\nb", "a\rb", "a\n", "// x", "  # x", "#", "81234567 0001", "8123456 0001", "123456 00", "812345678 0001" };
	for (i = 0; i < (int)(sizeof unnamable / sizeof *unnamable); i++) {
		strcpy(out, "x");
		assert(cheats_user_append("A\n", unnamable[i], "80000000 0001", out, sizeof out) == -2 && !out[0]);
		assert(!cheats_name_ok(unnamable[i])); /* the same rules */
	}
	assert(cheats_name_ok("Facade") && cheats_name_ok("100000 Coins") && cheats_name_ok("  Moon jump\t "));
	assert(!cheats_name_ok(NULL));
	memset(longname, 'n', 96);
	longname[96] = 0;
	assert(cheats_user_append("", longname, "80000000 0001", out, sizeof out) == -2 && !cheats_name_ok(longname));
	longname[95] = 0;
	assert(cheats_name_ok(longname));
	assert(cheats_user_append("", longname, "80000000 0001", out, sizeof out) == 0 && cheats_user_parse(&l, out) == 1 && !strcmp(l.c[0].name, longname));
	cheats_free(&l);
	/* a code line that is not one code: -2 */
	assert(cheats_user_append("", "B", "8123456 0001", out, sizeof out) == -2);
	assert(cheats_user_append("", "B", "12345678 0001", out, sizeof out) == -2);
	assert(cheats_user_append("", "B", "Facade", out, sizeof out) == -2);
	assert(cheats_user_append("", "B", "80000000 0001\n80000001 0001", out, sizeof out) == -2);
	/* no room */
	strcpy(out, "x");
	assert(cheats_user_append("A", "B", "80000000 0001", out, 18) == -1 && !out[0]); /* "A\nB\n80000000 0001\n" is 18 + NUL */
	assert(cheats_user_append("A", "B", "80000000 0001", out, 19) == 0 && !strcmp(out, "A\nB\n80000000 0001\n"));

	/* the next free "New code N", among the player's cheats only */
	char nm[32];
	assert(cheats_user_parse(&l, "New code 1\n80000000 0001\n") == 1);
	cheats_user_next_name(&l, nm, sizeof nm);
	assert(!strcmp(nm, "New code 2"));
	cheats_free(&l);
	assert(cheats_user_parse(&l, "New code 2\n80000000 0001\n") == 1);
	cheats_user_next_name(&l, nm, sizeof nm);
	assert(!strcmp(nm, "New code 1"));
	cheats_free(&l);
	assert(cheats_user_parse(&l, "New code 2\nNew code 1\nnew code 3\nNew code 3 \n") == 4);
	cheats_user_next_name(&l, nm, sizeof nm);
	assert(!strcmp(nm, "New code 4")); /* "New code 3 " is read trimmed */
	l.c[1].mine = 0; /* "New code 1" not the player's */
	cheats_user_next_name(&l, nm, sizeof nm);
	assert(!strcmp(nm, "New code 1"));
	cheats_free(&l);
	cheats_user_next_name(&l, nm, sizeof nm);
	assert(!strcmp(nm, "New code 1"));

	/* a code line: 80/81, 88/89 by width and button, the address's low 24 bits, 4 uppercase hex digits */
	cheats_code_line(nm, sizeof nm, 0x80123456, 99, 0, 0);
	assert(!strcmp(nm, "80123456 0063"));
	cheats_code_line(nm, sizeof nm, 0x80123456, 0x1FF, 0, 0);
	assert(!strcmp(nm, "80123456 00FF")); /* 8-bit: the low byte */
	cheats_code_line(nm, sizeof nm, 0x00ABCDEF, 0xBEEF, 1, 0);
	assert(!strcmp(nm, "81ABCDEF BEEF"));
	cheats_code_line(nm, sizeof nm, 0xA0123456, 0xABC, 0, 1);
	assert(!strcmp(nm, "88123456 00BC"));
	cheats_code_line(nm, sizeof nm, 0x80123456, 0x1234, 1, 1);
	assert(!strcmp(nm, "89123456 1234"));
	cheats_code_line(nm, sizeof nm, 0x80123456, 0x12345, 1, 0);
	assert(!strcmp(nm, "81123456 2345"));
	/* it reads back as that code */
	cheats_code_line(nm, sizeof nm, 0x80123456, 0x1234, 1, 1);
	assert(cheats_user_append("", "Pressed", nm, out, sizeof out) == 0 && cheats_user_parse(&l, out) == 1 && l.c[0].button);
	assert(l.codes[0].type == CT_BTN16 && l.codes[0].addr == 0x123456 && l.codes[0].value == 0x1234);
	cheats_free(&l);

	/* Our64's lines in the bundled format: "ws" marks the game's widescreen cheat; "rs" lines are its
	 * restore codes, after its own in codes and not counted in ncodes; a code line after an rs line is
	 * still the cheat's own; an rs of a type not run at CHEATS_VI (F1) is CT_IGNORED, kept in its place;
	 * an rs with a value that is not hex, or ????, is skipped as a code line's is; ws and rs before any
	 * cn are skipped as a cd is */
	{
		static const char ws[] =
			"crc 3E5055B6-2E92DA52-C:45\n"
			"gn Mario Kart 64 (U)\n"
			"  ws\n"
			"  rs 80001000 0000\n"
			" cn Other\n"
			"  80001000 0001\n"
			" cn Widescreen 16:9\n"
			"  cd Draws the game wider.\n"
			"  81002000 3FE3\n"
			"  ws\n"
			"  rs 81002000 3FAA\n"
			"  rs D1003000 0002\n"
			"  81002010 4063\n"
			"  rs 81002010 402A\n"
			"  rs F1002020 0001\n"
			"  rs 8900202A 0001\n"
			"  rs 81002030 00G1\n"
			"  rs 81002030 ????\n"
			"  rs 81002030 3FAAB\n"
			"  rs 81002030  3FA\n"
			"  rs  81002030 3FAA\n"
			" cn After\n"
			"  80001001 0001\n";
		cheat_list w = {0};
		assert(cheats_db_game(&w, ws, 0x3E5055B6, 0x2E92DA52, 0x45) == 3 && w.n == 3);
		assert(cheats_wide(&w) == 1 && !w.c[0].wide && w.c[1].wide && !w.c[2].wide);
		assert(w.c[0].ncodes == 1 && !w.c[0].nrcodes && w.c[0].code0 == 0);
		const cheat *c1 = &w.c[1];
		assert(!strcmp(c1->note, "Draws the game wider.") && !c1->button && !c1->boot && !c1->nvars);
		assert(c1->code0 == 1 && c1->ncodes == 2 && c1->rcode0 == 3 && c1->nrcodes == 5);
		const cheat_code *o = &w.codes[c1->code0], *r = &w.codes[c1->rcode0];
		assert(o[0].type == CT_W16 && o[0].addr == 0x2000 && o[0].value == 0x3FE3);
		assert(o[1].type == CT_W16 && o[1].addr == 0x2010 && o[1].value == 0x4063);
		assert(r[0].type == CT_W16 && r[0].addr == 0x2000 && r[0].value == 0x3FAA && !r[0].var);
		assert(r[1].type == CT_IF16_EQ && r[1].addr == 0x3000 && r[1].value == 0x0002);
		assert(r[2].type == CT_W16 && r[2].addr == 0x2010 && r[2].value == 0x402A);
		assert(r[3].type == CT_IGNORED && r[4].type == CT_IGNORED);
		assert(w.c[2].code0 == 8 && w.c[2].ncodes == 1 && w.codes[8].addr == 0x1001 && w.ncodes == 9);

		/* cheats_restore runs the restore codes once at CHEATS_VI, the cheat off: a byte written and
		 * reported only when it changes; a false D1 skips the next code; F1 and 89 write nothing */
		memset(ram, 0, sizeof ram);
		ram[0x2000] = 0x3F, ram[0x2001] = 0xE3, ram[0x2010] = 0x40, ram[0x2011] = 0x63, ram[0x3001] = 0x01;
		nchg = 0;
		assert(cheats_restore(&w, 1, &M) == 1); /* the write codes that changed RAM */
		assert(rd16(0x2000) == 0x3FAA && rd16(0x2010) == 0x4063 && nchg == 1 && chg[0] == 0x2001);
		assert(!ram[0x2020] && !ram[0x2021] && !ram[0x202A] && !ram[0x202B] && !ram[0x2030] && !ram[0x2031]);
		ram[0x3001] = 0x02; /* D1 true: the next code runs */
		nchg = 0;
		assert(cheats_restore(&w, 1, &M) == 1);
		assert(rd16(0x2000) == 0x3FAA && rd16(0x2010) == 0x402A && nchg == 1 && chg[0] == 0x2011);
		nchg = 0;
		assert(cheats_restore(&w, 1, &M) == 0); /* nothing left to change */
		assert(nchg == 0);
		/* a cheat with no restore codes, no such cheat, or a size not a power of two: nothing */
		ram[0x1000] = 0x55;
		assert(cheats_restore(&w, 0, &M) == 0 && cheats_restore(&w, -1, &M) == 0 && cheats_restore(&w, 3, &M) == 0);
		ram[0x2001] = 0xE3;
		const cheat_mem m3 = { ram, 3 * 0x4000, on_changed, ram };
		assert(cheats_restore(&w, 1, &m3) == 0);
		assert(ram[0x1000] == 0x55 && ram[0x2001] == 0xE3 && nchg == 0);

		/* cheats_run never runs restore codes, the cheat on or off */
		memset(ram, 0, sizeof ram);
		ram[0x3001] = 0x02;
		run_list(&w, 0, CHEATS_VI, 1);
		assert(rd16(0x2000) == 0x3FE3 && rd16(0x2010) == 0x4063 && ram[0x1000] == 1 && ram[0x1001] == 1 && nchg == 6);
		assert(!ram[0x2020] && !ram[0x2021] && !ram[0x202A] && !ram[0x202B]);
		cheat_state st[3] = { { 1, 0 }, { 0, 0 }, { 1, 0 } };
		memset(ram, 0, sizeof ram);
		ram[0x3001] = 0x02;
		cheats_run(&w, st, &M, CHEATS_VI, 1);
		assert(!rd16(0x2000) && !rd16(0x2010) && ram[0x1000] == 1 && ram[0x1001] == 1);
		run_list(&w, 0, CHEATS_BOOT, 1); /* the restore's F1 never runs at boot either */
		assert(!rd16(0x2000) && !ram[0x2021] && nchg == 0);
		cheats_free(&w);

		/* no ws: -1 */
		assert(cheats_db_game(&w, db, 0x80F41131, 0x384645F6, 0x4A) == 11 && cheats_wide(&w) == -1);
		cheats_free(&w);
		/* the player's file has no keyword lines: "ws" and "rs ..." name cheats */
		assert(cheats_user_parse(&w, "ws\nrs 80001000 0001\n") == 2 && !strcmp(w.c[0].name, "ws"));
		assert(!strcmp(w.c[1].name, "rs 80001000 0001") && cheats_wide(&w) == -1 && !w.ncodes);
		cheats_free(&w);

		/* out of memory at an rs line: as at a code line, the cheat is taken back, those before it stay */
		calls = 0, fail_at = 2; /* the cheats, the codes (A's rs) */
		assert(cheats_db_game(&w, "crc 3E5055B6-2E92DA52-C:45\n cn Z\n cn A\n  ws\n  rs 80001000 0000\n",
		                      0x3E5055B6, 0x2E92DA52, 0x45) == -1 && w.n == 1 && !strcmp(w.c[0].name, "Z") && !w.ncodes);
		fail_at = 0;
		cheats_free(&w);
		/* a false D0/D1 as a cheat's last rs line skips nothing of the next cheat's, in cheats_run or
		 * cheats_restore; nor does a false one as a cheat's last code line skip its restore codes */
		{
			static const char last[] =
				"crc 3E5055B6-2E92DA52-C:45\n"
				" cn A\n"
				"  80001000 0001\n"
				"  D0003000 0099\n"
				"  rs 80001010 0001\n"
				"  rs D0003000 0099\n"
				" cn B\n"
				"  80001020 0002\n"
				"  rs 80001030 0003\n"
				"  rs D1003000 0099\n"
				" cn C\n"
				"  80001040 0004\n"
				"  rs 80001050 0005\n";
			assert(cheats_db_game(&w, last, 0x3E5055B6, 0x2E92DA52, 0x45) == 3);
			assert(w.c[0].nrcodes == 2 && w.c[1].nrcodes == 2 && w.c[2].nrcodes == 1);
			memset(ram, 0, sizeof ram);
			run_list(&w, 0, CHEATS_VI, 0);
			assert(ram[0x1000] == 1 && ram[0x1020] == 2 && ram[0x1040] == 4 && nchg == 3);
			assert(!ram[0x1010] && !ram[0x1030] && !ram[0x1050]);
			memset(ram, 0, sizeof ram);
			nchg = 0;
			cheats_restore(&w, 0, &M);
			assert(ram[0x1010] == 1 && nchg == 1);
			cheats_restore(&w, 1, &M);
			assert(ram[0x1030] == 3 && nchg == 2);
			cheats_restore(&w, 2, &M);
			assert(ram[0x1050] == 5 && nchg == 3 && !ram[0x1000] && !ram[0x1020] && !ram[0x1040]);
			cheats_free(&w);
		}

		/* a code line that grows codes after rs lines: the restore codes move up whole */
		char many[2048] = "crc 3E5055B6-2E92DA52-C:45\n cn A\n  ws\n  rs 81000000 0001\n  rs 81000002 0002\n";
		for (i = 0; i < 20; i++)
			snprintf(many + strlen(many), sizeof many - strlen(many), "  810001%02X %04X\n", i * 2, i);
		assert(cheats_db_game(&w, many, 0x3E5055B6, 0x2E92DA52, 0x45) == 1);
		assert(w.c[0].ncodes == 20 && w.c[0].rcode0 == 20 && w.c[0].nrcodes == 2 && w.ncodes == 22);
		for (i = 0; i < 20; i++)
			assert(w.codes[i].addr == 0x100u + (uint32_t)i * 2 && w.codes[i].value == i);
		assert(w.codes[20].addr == 0 && w.codes[20].value == 1 && w.codes[21].addr == 2 && w.codes[21].value == 2);
		cheats_free(&w);
	}

	/* Our64's own list: each game's widescreen code by its key, after mupencheat.txt's cheats */
	{
		char *mupen = slurp(OUR64_CHEATDB_TXT), *own = slurp(OUR64_OWNCHEATS_TXT);
		static const uint32_t mk_c[] = { 0x81150146, 0x81150148, 0xD10DC532, 0x81150148, 0xD10DC532, 0x81150148, 0x810946BA, 0x810947EE };
		static const uint16_t mk_v[] = { 0x8E39, 0x3FE3, 0x0001, 0x4063, 0x0002, 0x3F63, 0x3FE3, 0x3FE3 };
		/* the design's restore table (game's own values read on the PC, 2026-12-16), each write
		 * guarded by the cheat's value there: mode 2's 3F2A is worked out from the cheat's own ratio */
		static const uint32_t mk_rc[] = { 0xD1150146, 0x81150146, 0xD1150148, 0x81150148, 0xD1150148, 0x81150148,
		                                  0xD1150148, 0x81150148, 0xD10946BA, 0x810946BA, 0xD10947EE, 0x810947EE };
		static const uint16_t mk_rv[] = { 0x8E39, 0x0000, 0x3FE3, 0x3FAA, 0x4063, 0x402A,
		                                  0x3F63, 0x3F2A, 0x3FE3, 0x3FAA, 0x3FE3, 0x3FAA };
		own_widescreen(mupen, own, 0x3E5055B6, 0x2E92DA52, 0x45, mk_c, mk_v, 8, mk_rc, mk_rv, 12, NULL); /* Mario Kart 64 (U) */
		static const uint32_t sf_c[] = { 0x810031A2 };
		static const uint16_t sf_v[] = { 0x3FE3 };
		static const uint32_t sf_rc[] = { 0xD10031A2, 0x810031A2 };
		static const uint16_t sf_rv[] = { 0x3FE3, 0x3FAA };
		own_widescreen(mupen, own, 0xA7D015F8, 0x2289AA43, 0x45, sf_c, sf_v, 1, NULL, NULL, 0, NULL); /* Star Fox 64 (U) V1.0: no ROM, no values */
		own_widescreen(mupen, own, 0xBA780BA0, 0x0F21DB34, 0x45, sf_c, sf_v, 1, sf_rc, sf_rv, 2, NULL); /* Star Fox 64 (U) V1.1 */
		static const uint32_t sm_c[] = { 0x81325034, 0x81325036, 0x8127D6A0, 0x8127D6D4 };
		static const uint16_t sm_v[] = { 0x3C07, 0x3FE3, 0x1000, 0x1000 };
		static const uint32_t sm_rc[] = { 0xD1325034, 0x81325034, 0xD1325036, 0x81325036, 0xD127D6A0, 0x8127D6A0, 0xD127D6D4, 0x8127D6D4 };
		static const uint16_t sm_rv[] = { 0x3C07, 0x4407, 0x3FE3, 0x7000, 0x1000, 0x4500, 0x1000, 0x4500 };
		own_widescreen(mupen, own, 0x635A2BFF, 0x8B022326, 0x45, sm_c, sm_v, 4, sm_rc, sm_rv, 8, "Menus sit out of place."); /* Super Mario 64 (U) */
		/* every 16:9 entry of Project64's Config/Enhancements (develop 0cb25d1130): the
		 * ROM version's key, its code count, its restore code count (Task 7: 0 for a version with
		 * no ROM on the PC or a value not found; Our64/results/widescreen-values-2026-12-16/values.md)
		 * and, where Project64's file notes a problem, part of the note */
		static const struct { uint32_t crc1, crc2; unsigned char country; int n, nrs; const char *note; } pj64[] = {
		{ 0x1FBAF161, 0x2C1C54F1, 0x41, 2, 0, NULL }, /* 1080 Snowboarding (JU) (M2) */
		{ 0xA4BF9306, 0xBF0CDFD1, 0x45, 3, 6, NULL }, /* Banjo-Kazooie (U) (V1.0) */
		{ 0xCD7559AC, 0xB26CF5AE, 0x45, 3, 6, NULL }, /* Banjo-Kazooie (U) (V1.1) */
		{ 0xEDF419A8, 0xBF1904CC, 0x45, 4, 4, NULL }, /* Beetle Adventure Racing! (U) (M3) */
		{ 0xF568D51E, 0x7E49BA1E, 0x45, 70, 0, NULL }, /* Bomberman 64 (U) */
		{ 0x4446FDD6, 0xE3788208, 0x45, 2, 4, NULL }, /* Bomberman Hero (U) */
		{ 0x67FF12CC, 0x76BF0212, 0x4A, 2, 0, NULL }, /* Bomberman Hero - Mirian Oujo wo Sukue! (J) */
		{ 0xFD73F775, 0x9724755A, 0x50, 4, 0, NULL }, /* Diddy Kong Racing (E) (M3) (V1.0) */
		{ 0x596E145B, 0xF7D9879F, 0x50, 5, 0, NULL }, /* Diddy Kong Racing (E) (M3) (V1.1) */
		{ 0x7435C9BB, 0x39763CF4, 0x4A, 4, 0, NULL }, /* Diddy Kong Racing (J) */
		{ 0x53D440E7, 0x7519B011, 0x45, 4, 8, NULL }, /* Diddy Kong Racing (U) (M2) (V1.0) */
		{ 0xE402430D, 0xD2FCFC9D, 0x45, 5, 10, NULL }, /* Diddy Kong Racing (U) (M2) (V1.1) */
		{ 0x906C3F77, 0xCE495EA1, 0x45, 2, 0, NULL }, /* Dinosaur Planet (U) (Beta) (Unreleased) */
		{ 0xC16C421B, 0xA21580F7, 0x45, 8, 16, NULL }, /* Disney's Donald Duck - Goin' Quackers (U) (M4) */
		{ 0xBD8E206D, 0x98C35E1C, 0x4A, 2, 0, NULL }, /* Doubutsu no Mori (J) */
		{ 0xB30ED978, 0x3003C9F9, 0x45, 14, 24, NULL }, /* F-ZERO X (U) */
		{ 0x46039FB4, 0x0337822C, 0x45, 10, 20, NULL }, /* Kirby 64 - The Crystal Shards (U) */
		{ 0x664BA3D4, 0x678A80B7, 0x45, 3, 4, NULL }, /* Mario Golf (U) */
		{ 0x3E5055B6, 0x2E92DA52, 0x45, 8, 12, NULL }, /* Mario Kart 64 (U) */
		{ 0x9C663069, 0x80F24A80, 0x50, 43, 0, NULL }, /* Mario Party (E) */
		{ 0xADA815BE, 0x6028622F, 0x4A, 43, 0, NULL }, /* Mario Party (J) */
		{ 0x2829657E, 0xA0621877, 0x45, 43, 84, NULL }, /* Mario Party (U) */
		{ 0x82380387, 0xDFC744D9, 0x50, 14, 0, NULL }, /* Mario Party 2 (E) (M5) */
		{ 0xED567D0F, 0x38B08915, 0x4A, 14, 0, NULL }, /* Mario Party 2 (J) */
		{ 0x9EA95858, 0xAF72B618, 0x45, 15, 30, "Game boards stay 4:3." }, /* Mario Party 2 (U) */
		{ 0x3BA7CDDC, 0x464E52A0, 0x4A, 2, 0, NULL }, /* Mario Story (J) */
		{ 0x5001CF4F, 0xF30CB3BD, 0x45, 1, 2, NULL }, /* Mario Tennis (U) */
		{ 0xC34304AC, 0x2D79C021, 0x45, 56, 0, NULL }, /* Mortal Kombat Mythologies - Sub-Zero (U) */
		{ 0xFCBCCB21, 0x72903C6B, 0x45, 1, 2, NULL }, /* Mystical Ninja Starring Goemon (U) */
		{ 0x67D20729, 0xF696774C, 0x4A, 5, 0, NULL }, /* Nintendo All-Star! Dairantou Smash Brothers (J) */
		{ 0x65EEE53A, 0xED7D733C, 0x45, 2, 4, NULL }, /* Paper Mario (U) */
		{ 0xCA12B547, 0x71FA4EE4, 0x45, 12, 22, NULL }, /* Pokemon Snap (U) */
		{ 0x90F5D9B3, 0x9D0EDCF0, 0x45, 4, 0, NULL }, /* Pokemon Stadium (U) (V1.0) */
		{ 0xF3C5BF9B, 0x160F33E2, 0x45, 8, 16, NULL }, /* Rayman 2 - The Great Escape (U) (M5) */
		{ 0x0C02B3C5, 0x9E2511B8, 0x45, 2, 0, NULL }, /* Rugrats - Scavenger Hunt (U) */
		{ 0xB73AB6F6, 0x296267DD, 0x45, 1, 0, NULL }, /* Sin & Punishment (J) [T] */
		{ 0xA7D015F8, 0x2289AA43, 0x45, 1, 0, NULL }, /* Star Fox 64 (U) (V1.0) */
		{ 0xBA780BA0, 0x0F21DB34, 0x45, 1, 2, NULL }, /* Star Fox 64 (U) (V1.1) */
		{ 0xDDD93C85, 0xDAE381E8, 0x45, 1, 0, NULL }, /* Star Soldier - Vanishing Earth (U) */
		{ 0x66A24BEC, 0x2EADD94F, 0x45, 6, 0, "things far away appear later." }, /* Star Wars - Rogue Squadron (U) (V1.0) */
		{ 0x72F70398, 0x6556A98B, 0x45, 45, 90, NULL }, /* Star Wars Episode I - Racer (U) */
		{ 0x635A2BFF, 0x8B022326, 0x45, 4, 8, NULL }, /* Super Mario 64 (U) */
		{ 0x916B8B5B, 0x780B85A4, 0x45, 5, 10, NULL }, /* Super Smash Bros. (U) */
		{ 0xA2E8F35B, 0xC9DC87D9, 0x45, 24, 48, NULL }, /* Superman (U) (M3) */
		{ 0x5354631C, 0x03A2DEF0, 0x45, 2, 4, NULL }, /* The Legend of Zelda - Majora's Mask (U) */
		{ 0xB044B569, 0x373C1985, 0x50, 4, 0, NULL }, /* The Legend of Zelda - Ocarina of Time (E) (M3) (V1.0) */
		{ 0xB2055FBD, 0x0BAB4E0C, 0x50, 4, 0, NULL }, /* The Legend of Zelda - Ocarina of Time (E) (M3) (V1.1) */
		{ 0xF3DD35BA, 0x4152E075, 0x45, 3, 0, NULL }, /* The Legend of Zelda - Ocarina of Time (U) (GC) */
		{ 0xEC7011B7, 0x7616D72B, 0x45, 4, 8, NULL }, /* The Legend of Zelda - Ocarina of Time (U) (V1.0) */
		{ 0xD43DA81F, 0x021E1E19, 0x45, 4, 0, NULL }, /* The Legend of Zelda - Ocarina of Time (U) (V1.1) */
		{ 0x693BA2AE, 0xB7F14E9F, 0x45, 3, 0, NULL }, /* The Legend of Zelda - Ocarina of Time (U) (V1.2) */
		{ 0x2F70F10D, 0x5C4187FF, 0x45, 1, 0, NULL }, /* Turok - Dinosaur Hunter (U) (V1.0) */
		{ 0x7DE11F53, 0x74872F9D, 0x45, 10, 0, NULL }, /* Wave Race 64 (U) (V1.0) */
		{ 0x8473D0C1, 0x23120666, 0x4A, 2, 0, NULL }, /* Zelda no Densetsu - Mujura no Kamen - Zelda Collection Version (J) (GC) */
		};
		const int npj64 = (int)(sizeof pj64 / sizeof pj64[0]);
		assert(npj64 == 54);
		for (int i = 0; i < npj64; i++)
			own_widescreen(mupen, own, pj64[i].crc1, pj64[i].crc2, pj64[i].country, NULL, NULL, pj64[i].n,
			               NULL, NULL, pj64[i].nrs, pj64[i].note);
		/* nothing else: one game block and one ws line per key, no ???? */
		int games = 0, wides = 0;
		for (const char *s = own; (s = strstr(s, "\ncrc ")); s++)
			games++;
		for (const char *s = own; (s = strstr(s, "\n  ws\n")); s++)
			wides++;
		assert(games == npj64 && wides == npj64 && !strstr(own, "????"));
		/* every rs line is read as a restore code (a bad one would be skipped): the file's count is
		 * the table's */
		int rsl = 0, nrs = 0, withrs = 0;
		for (const char *s = own; (s = strstr(s, "\n  rs ")); s++)
			rsl++;
		for (int i = 0; i < npj64; i++)
			nrs += pj64[i].nrs, withrs += pj64[i].nrs > 0;
		assert(rsl == nrs && nrs == 444 && withrs == 25);
		/* another region's key has none */
		cheat_list k = {0};
		assert(cheats_db_game(&k, own, 0x635A2BFF, 0x8B022326, 0x50) == 0 && k.n == 0);
		cheats_free(&k);
		free(mupen);
		free(own);
	}

	puts("test_cheats: all passed");
	return 0;
}
