/* cheatstate.c: which cheats are on, per game (config/cheats.txt). */
#include "cheatstate.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int tabs(const char *t)
{
	int n = 0;
	for (; *t; t++)
		n += *t == '\t';
	return n;
}

static int lines(const char *t)
{
	int n = 0;
	for (; *t; t++)
		n += *t == '\n';
	return n;
}

static char g_big[65536];

static cheat g_c[8];
static cheat_list g_l = { g_c, 0, 8, NULL, 0, 0, NULL, 0, 0 };
static void add(const char *name, int nvars)
{
	memset(&g_c[g_l.n], 0, sizeof(g_c[0]));
	snprintf(g_c[g_l.n].name, sizeof(g_c[0].name), "%s", name);
	g_c[g_l.n++].nvars = nvars;
}

int main(void)
{
	char t[1024];
	cheat_state s[8];
	add("Infinite Lives", 0);  /* 0 */
	add("Laps Of Race", 6);    /* 1 */
	add("Speed=Max", 3);       /* 2: "=" in a variant cheat's name */
	add("Level=2", 0);         /* 3: a plain cheat that looks like a variant */
	add("Never On", 0);        /* 4 */

	/* round trip: the text read is the text written; unknown and empty lines dropped */
	const char *file = "Mario.z64\tInfinite Lives\tLaps Of Race=2\nKart.z64\tLevel=2\n";
	cheatstate_parse("Mario.z64\tInfinite Lives\tLaps Of Race=2\r\nno tab\n\tNoFile\nEmpty.z64\t\nKart.z64\tLevel=2\n");
	int n = cheatstate_text(t, sizeof t);
	assert(n == (int)strlen(file) && !strcmp(t, file));
	assert(cheatstate_text(NULL, 0) == n);
	assert(cheatstate_count_on("Mario.z64", &g_l) == 2 && cheatstate_count_on("Kart.z64", &g_l) == 1);
	assert(cheatstate_count_on("Empty.z64", &g_l) == 0 && cheatstate_count_on("nope", &g_l) == 0 && cheatstate_count_on(NULL, &g_l) == 0);
	/* too small: whole lines only */
	n = cheatstate_text(t, 41); /* the first line and its NUL */
	assert(n == (int)strlen(file) && !strcmp(t, "Mario.z64\tInfinite Lives\tLaps Of Race=2\n"));
	n = cheatstate_text(t, 40);
	assert(n == (int)strlen(file) && t[0] == 0);

	/* a variant index survives; extra list entries Off; names not in the list dropped */
	cheatstate_parse("Mario.z64\tGone Cheat\tLaps Of Race=2\tInfinite Lives\n");
	cheatstate_get("Mario.z64", &g_l, s);
	assert(s[0].on == 1 && s[0].var == 0);
	assert(s[1].on == 1 && s[1].var == 2);
	assert(!s[2].on && !s[3].on && !s[4].on);
	cheatstate_get("Other.z64", &g_l, s);
	for (int i = 0; i < g_l.n; i++)
		assert(!s[i].on && !s[i].var);
	/* counted as get turns them on: the stale entry doesn't count, and stays held and written */
	assert(cheatstate_count_on("Mario.z64", &g_l) == 2);
	assert(cheatstate_set("Mario.z64", "Infinite Lives", 0, -1) == 0 && cheatstate_set("Mario.z64", "Laps Of Race", 0, -1) == 0);
	assert(cheatstate_count_on("Mario.z64", &g_l) == 0);
	assert(cheatstate_set("Mario.z64", "Infinite Lives", 1, -1) == 0 && cheatstate_count_on("Mario.z64", &g_l) == 1);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "Mario.z64\tGone Cheat\tInfinite Lives\n"));
	assert(cheatstate_count_on("Mario.z64", NULL) == 0);
	/* an index outside the variants doesn't count */
	cheatstate_parse("X.z64\tSpeed=Max=9\n");
	assert(cheatstate_count_on("X.z64", &g_l) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "X.z64\tSpeed=Max=9\n"));
	/* a new variant replaces the entry in place, the others keep their order */
	cheatstate_parse("Mario.z64\tGone Cheat\tLaps Of Race=2\tInfinite Lives\n");
	assert(cheatstate_set("Mario.z64", "Laps Of Race", 1, 5) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "Mario.z64\tGone Cheat\tLaps Of Race=5\tInfinite Lives\n"));
	cheatstate_parse(t);
	cheatstate_get("Mario.z64", &g_l, s);
	assert(s[1].on && s[1].var == 5);
	/* an index outside the variants, or none for a variant cheat: Off */
	cheatstate_parse("A.z64\tLaps Of Race=6\nB.z64\tLaps Of Race\nC.z64\tInfinite Lives=1\nD.z64\tLaps Of Race=99999999999\n");
	cheatstate_get("A.z64", &g_l, s); assert(!s[1].on);
	cheatstate_get("B.z64", &g_l, s); assert(!s[1].on);
	cheatstate_get("C.z64", &g_l, s); assert(!s[0].on); /* a plain cheat with an index: not that cheat */
	cheatstate_get("D.z64", &g_l, s); assert(!s[1].on);

	/* turning the last one off removes the line; off with nothing on changes nothing */
	cheatstate_parse("Mario.z64\tInfinite Lives\tLaps Of Race=2\nKart.z64\tLevel=2\n");
	assert(cheatstate_set("Mario.z64", "Infinite Lives", 0, -1) == 0 && cheatstate_count_on("Mario.z64", &g_l) == 1);
	assert(cheatstate_set("Mario.z64", "Laps Of Race", 0, -1) == 0 && cheatstate_count_on("Mario.z64", &g_l) == 0);
	assert(cheatstate_set("Nope.z64", "Infinite Lives", 0, -1) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "Kart.z64\tLevel=2\n"));
	assert(cheatstate_set("Kart.z64", "Level=2", 0, -1) == 0);
	assert(cheatstate_text(t, sizeof t) == 0 && t[0] == 0);
	/* on adds to the end of a new or held line; on twice keeps one entry */
	assert(cheatstate_set("New.z64", "Infinite Lives", 1, -1) == 0);
	assert(cheatstate_set("New.z64", "Infinite Lives", 1, -1) == 0);
	assert(cheatstate_set("New.z64", "Never On", 1, -1) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "New.z64\tInfinite Lives\tNever On\n") && cheatstate_count_on("New.z64", &g_l) == 2);

	/* refused: -2, nothing changed; a file that can't be a line's name: -1 */
	assert(cheatstate_set("New.z64", "a\tb", 1, -1) == -2);
	assert(cheatstate_set("New.z64", "a\rb", 1, -1) == -2);
	assert(cheatstate_set("New.z64", "a\nb", 1, -1) == -2);
	assert(cheatstate_set("New.z64", "", 1, -1) == -2);
	assert(cheatstate_set("New.z64", NULL, 1, -1) == -2);
	char longname[97];
	memset(longname, 'x', 96); longname[96] = 0;
	assert(cheatstate_set("New.z64", longname, 1, -1) == -2);
	longname[95] = 0;
	assert(cheatstate_set("New.z64", longname, 1, -1) == 0 && cheatstate_set("New.z64", longname, 0, -1) == 0);
	assert(cheatstate_set("a\tb.z64", "Infinite Lives", 1, -1) == -1);
	assert(cheatstate_set("", "Infinite Lives", 1, -1) == -1);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "New.z64\tInfinite Lives\tNever On\n"));

	/* a name with "=" in it round-trips: the variant is the last "=" and digits only */
	cheatstate_parse("");
	assert(cheatstate_set("F.z64", "Speed=Max", 1, 1) == 0);
	assert(cheatstate_set("F.z64", "Level=2", 1, -1) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "F.z64\tSpeed=Max=1\tLevel=2\n"));
	cheatstate_parse(t);
	cheatstate_get("F.z64", &g_l, s);
	assert(s[2].on && s[2].var == 1 && s[3].on && s[3].var == 0 && !s[0].on && !s[1].on);
	assert(cheatstate_set("F.z64", "Speed=Max", 1, 2) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "F.z64\tSpeed=Max=2\tLevel=2\n"));
	assert(cheatstate_set("F.z64", "Speed=Max", 0, -1) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "F.z64\tLevel=2\n"));

	/* two cheats of one name both take the entry */
	cheat_state s2[8];
	add("Infinite Lives", 0); /* 5 */
	cheatstate_parse("G.z64\tInfinite Lives\n");
	cheatstate_get("G.z64", &g_l, s2);
	assert(s2[0].on && s2[5].on && cheatstate_count_on("G.z64", &g_l) == 2);
	g_l.n--;

	/* the known collision (player's file only): "Level=2" on, then "Level" on, leaves only "Level" */
	cheatstate_parse("");
	assert(cheatstate_set("H.z64", "Level=2", 1, -1) == 0 && cheatstate_set("H.z64", "Level", 1, -1) == 0);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "H.z64\tLevel\n"));

	/* rename follows, as gameopt_renamed: any case; to's own line stays */
	cheatstate_parse("Conker.z64\tInfinite Lives\n");
	assert(cheatstate_renamed("Conker.z64", "Conker.zip") == 1);
	assert(cheatstate_count_on("Conker.zip", &g_l) == 1 && cheatstate_count_on("Conker.z64", &g_l) == 0);
	assert(cheatstate_renamed("Nope.z64", "Nope.zip") == 0);
	cheatstate_parse("Conker.Z64\tInfinite Lives\n");
	assert(cheatstate_renamed("Conker.z64", "Conker.zip") == 1 && cheatstate_count_on("Conker.zip", &g_l) == 1);
	cheatstate_parse("Conker.z64\tInfinite Lives\nconker.ZIP\tNever On\tLevel=2\n");
	assert(cheatstate_renamed("Conker.z64", "Conker.zip") == 0 && cheatstate_count_on("Conker.z64", &g_l) == 1);
	cheatstate_parse("conker.z64\tInfinite Lives\n");
	assert(cheatstate_renamed("conker.z64", "Conker.z64") == 1 && cheatstate_count_on("Conker.z64", &g_l) == 1);
	cheatstate_text(t, sizeof t);
	assert(!strcmp(t, "Conker.z64\tInfinite Lives\n"));

	/* a space at either end of a name: refused, as the file's lines are read trimmed */
	assert(cheatstate_set("S.z64", " Lead", 1, -1) == -2);
	assert(cheatstate_set("S.z64", "Trail ", 1, -1) == -2);
	assert(cheatstate_set("S.z64", "  Both  ", 1, -1) == -2);
	assert(cheatstate_set("S.z64", "Trail: Player ", 1, -1) == -2);
	assert(cheatstate_set("S.z64", "In side", 1, -1) == 0);

	/* the longest entry kept and the first dropped; a name part over 95 bytes dropped */
	char n95[96], n96[97], e111[128], e112[128], e98[128];
	memset(n95, 'x', 95); n95[95] = 0;
	memset(n96, 'y', 96); n96[96] = 0;
	snprintf(e111, sizeof e111, "%s=%s", n95, "123456789012345");  /* 111 bytes */
	snprintf(e112, sizeof e112, "%s=%s", n95, "1234567890123456"); /* 112 bytes */
	snprintf(e98, sizeof e98, "%s=1", n96);                       /* name part 96 */
	assert(strlen(e111) == CHEATSTATE_ENTRY_MAX - 1 && strlen(e112) == CHEATSTATE_ENTRY_MAX);
	snprintf(g_big, sizeof g_big, "L.z64\t%s\t%s\t%s\t%s\t%s\n", e111, e112, e98, n95, n96);
	cheatstate_parse(g_big);
	cheatstate_text(t, sizeof t);
	snprintf(g_big, sizeof g_big, "L.z64\t%s\t%s\n", e111, n95);
	assert(!strcmp(t, g_big));

	/* one game with one entry past the limit keeps the limit (a total across games) */
	int at = snprintf(g_big, sizeof g_big, "Big.z64");
	for (int i = 0; i <= CHEATSTATE_ENTRIES; i++)
		at += snprintf(g_big + at, sizeof g_big - (size_t)at, "\tC%d", i);
	snprintf(g_big + at, sizeof g_big - (size_t)at, "\n");
	cheatstate_parse(g_big);
	n = cheatstate_text(g_big, sizeof g_big);
	assert(n == (int)strlen(g_big) && tabs(g_big) == CHEATSTATE_ENTRIES && lines(g_big) == 1);
	assert(strstr(g_big, "\tC511\n") && !strstr(g_big, "C512"));
	/* entries full: a new game -1 and not written; replacing an entry 0; a new entry -1 */
	assert(cheatstate_set("New.z64", "C0", 1, -1) == -1);
	assert(cheatstate_set("Big.z64", "C5", 1, 3) == 0);
	assert(cheatstate_set("Big.z64", "Other", 1, -1) == -1);
	cheatstate_text(g_big, sizeof g_big);
	assert(!strstr(g_big, "New.z64") && !strstr(g_big, "Other") && strstr(g_big, "\tC5=3\tC6\t") && tabs(g_big) == CHEATSTATE_ENTRIES);
	/* one off makes room again */
	assert(cheatstate_set("Big.z64", "C0", 0, -1) == 0 && cheatstate_set("New.z64", "C0", 1, -1) == 0);

	/* one game line past the limit: the limit kept; a new game -1 and not written */
	at = 0;
	for (int i = 0; i <= CHEATSTATE_GAMES; i++)
		at += snprintf(g_big + at, sizeof g_big - (size_t)at, "G%d.z64\tX\n", i);
	cheatstate_parse(g_big);
	n = cheatstate_text(g_big, sizeof g_big);
	assert(n == (int)strlen(g_big) && lines(g_big) == CHEATSTATE_GAMES);
	assert(strstr(g_big, "\nG511.z64\tX\n") && !strstr(g_big, "G512.z64"));
	assert(cheatstate_set("Not.z64", "X", 1, -1) == -1 && cheatstate_set("G0.z64", "X", 1, 2) == 0);
	cheatstate_text(g_big, sizeof g_big);
	assert(!strstr(g_big, "Not.z64") && strstr(g_big, "G0.z64\tX=2\n"));
	/* (512 one-entry games fill the entries too) a game's last one off makes room */
	assert(cheatstate_set("G1.z64", "X", 0, -1) == 0 && cheatstate_set("Not.z64", "X", 1, -1) == 0);
	cheatstate_text(g_big, sizeof g_big);
	assert(lines(g_big) == CHEATSTATE_GAMES && !strstr(g_big, "G1.z64") && strstr(g_big, "\nNot.z64\tX\n"));

	puts("cheatstate ok");
	return 0;
}
