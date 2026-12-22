/* Our64 player: which cheats are on, per game (cheatstate.h). */
#include "cheatstate.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define CS_GAMES   CHEATSTATE_GAMES
#define CS_ENTRIES CHEATSTATE_ENTRIES
#define CS_NAME    96                   /* a cheat's name, as cheat.name: 95 bytes and the NUL */
#define CS_ENTRY   CHEATSTATE_ENTRY_MAX /* a name, "=" and an index, and the NUL */
#define CS_INDEX_STOP 100000            /* see read_index */
static struct { char file[128]; } g_game[CS_GAMES];
static int g_ng;
/* Entries in the order they were turned on; a game's are those with its index. */
static struct { int game; char e[CS_ENTRY]; } g_ent[CS_ENTRIES];
static int g_ne;

static int find(const char *file)
{
	for (int i = 0; file && i < g_ng; i++)
		if (!strcmp(g_game[i].file, file))
			return i;
	return -1;
}

static int find_any_case(const char *file)
{
	for (int i = 0; i < g_ng; i++)
		if (!strcasecmp(g_game[i].file, file))
			return i;
	return -1;
}

static int add_game(const char *file, size_t len)
{
	if (g_ng >= CS_GAMES || !len || len >= sizeof(g_game[0].file) || memchr(file, '\t', len) || memchr(file, '\n', len))
		return -1;
	memcpy(g_game[g_ng].file, file, len);
	g_game[g_ng].file[len] = 0;
	return g_ng++;
}

/* g has no entries left */
static void remove_game(int g)
{
	memmove(&g_game[g], &g_game[g + 1], sizeof(g_game[0]) * (size_t)(g_ng - g - 1));
	g_ng--;
	for (int k = 0; k < g_ne; k++)
		if (g_ent[k].game > g)
			g_ent[k].game--;
}

static void remove_entry(int k)
{
	memmove(&g_ent[k], &g_ent[k + 1], sizeof(g_ent[0]) * (size_t)(g_ne - k - 1));
	g_ne--;
}

static int count(int g)
{
	int n = 0;
	for (int k = 0; k < g_ne; k++)
		n += g_ent[k].game == g;
	return n;
}

static int digits_only(const char *s)
{
	if (!*s)
		return 0;
	for (; *s; s++)
		if (*s < '0' || *s > '9')
			return 0;
	return 1;
}

/* An index's digits: read until CS_INDEX_STOP is reached, which no cheat's
 * variants come near (each takes a part of one line), so any larger index is
 * as out of range as CS_INDEX_STOP; idx stays below CS_INDEX_STOP * 10 + 10,
 * far inside a 32-bit long. */
static long read_index(const char *d)
{
	long idx = 0;
	for (; *d && idx < CS_INDEX_STOP; d++)
		idx = idx * 10 + (*d - '0');
	return idx;
}

/* The length of e's name: before a trailing "=" and digits, else all of e. */
static size_t name_len(const char *e)
{
	const char *eq = strrchr(e, '=');
	return eq && digits_only(eq + 1) ? (size_t)(eq - e) : strlen(e);
}

/* e is name's entry: the name alone, or the name, "=" and digits */
static int belongs(const char *e, const char *name)
{
	const size_t nl = strlen(name);
	return !strncmp(e, name, nl) && (!e[nl] || (e[nl] == '=' && digits_only(e + nl + 1)));
}

void cheatstate_parse(const char *text)
{
	g_ng = g_ne = 0;
	while (text && *text) {
		size_t n = strcspn(text, "\n");
		const char *s = text, *end = text + n;
		text += n + (text[n] == '\n');
		while (end > s && (end[-1] == '\r' || end[-1] == ' '))
			end--;
		const char *tab = memchr(s, '\t', (size_t)(end - s));
		if (!tab || tab == s)
			continue;
		char file[sizeof(g_game[0].file)];
		if ((size_t)(tab - s) >= sizeof(file))
			continue;
		memcpy(file, s, (size_t)(tab - s));
		file[tab - s] = 0;
		if (find(file) >= 0)
			continue; /* the first line of a game holds */
		const int g = add_game(file, strlen(file));
		if (g < 0)
			continue;
		for (const char *w = tab + 1; w < end;) {
			const char *we = memchr(w, '\t', (size_t)(end - w));
			if (!we)
				we = end;
			const size_t wl = (size_t)(we - w);
			if (wl && wl < CS_ENTRY && g_ne < CS_ENTRIES) {
				memcpy(g_ent[g_ne].e, w, wl);
				g_ent[g_ne].e[wl] = 0;
				int drop = name_len(g_ent[g_ne].e) >= CS_NAME; /* set could never turn it off */
				for (int k = 0; k < g_ne && !drop; k++)
					drop = g_ent[k].game == g && !strcmp(g_ent[k].e, g_ent[g_ne].e);
				if (!drop)
					g_ent[g_ne++].game = g;
			}
			w = we + 1;
		}
		if (!count(g))
			g_ng--; /* nothing on: no line */
	}
}

int cheatstate_text(char *out, unsigned size)
{
	unsigned at = 0;
	if (out && size > 0)
		out[0] = 0;
	for (int g = 0; g < g_ng; g++) {
		if (!count(g))
			continue;
		unsigned n = (unsigned)strlen(g_game[g].file) + 1;
		for (int k = 0; k < g_ne; k++)
			if (g_ent[k].game == g)
				n += 1 + (unsigned)strlen(g_ent[k].e);
		if (out && at + n < size) {
			char *p = out + at;
			p += sprintf(p, "%s", g_game[g].file);
			for (int k = 0; k < g_ne; k++)
				if (g_ent[k].game == g)
					p += sprintf(p, "\t%s", g_ent[k].e);
			sprintf(p, "\n");
		}
		at += n;
	}
	return (int)at;
}

/* The variant entry e gives cheat i (cheatstate.h's rules), -1 none. */
static int takes(const cheat_list *l, int i, const char *e)
{
	if (!l->c[i].nvars)
		return strcmp(l->c[i].name, e) ? -1 : 0;
	const char *eq = strrchr(e, '=');
	const size_t bl = eq ? (size_t)(eq - e) : 0;
	if (!eq || !digits_only(eq + 1) || strlen(l->c[i].name) != bl || strncmp(l->c[i].name, e, bl))
		return -1;
	const long idx = read_index(eq + 1);
	if (idx >= l->c[i].nvars)
		return -1;
	for (int j = 0; j < l->n; j++)
		if (!l->c[j].nvars && !strcmp(l->c[j].name, e))
			return -1; /* a plain cheat named as the whole entry takes it first */
	return (int)idx;
}

void cheatstate_get(const char *file, const cheat_list *l, cheat_state *out)
{
	if (!l || !out)
		return;
	for (int i = 0; i < l->n; i++)
		out[i].on = out[i].var = 0;
	const int g = find(file);
	for (int k = 0; g >= 0 && k < g_ne; k++)
		for (int i = 0; g_ent[k].game == g && i < l->n; i++) {
			const int v = takes(l, i, g_ent[k].e);
			if (v >= 0) {
				out[i].on = 1;
				out[i].var = v;
			}
		}
}

int cheatstate_set(const char *file, const char *name, int on, int var)
{
	const size_t nl = name ? strlen(name) : 0;
	if (!nl || nl >= CS_NAME || strpbrk(name, "\t\r\n") || name[0] == ' ' || name[nl - 1] == ' ')
		return -2;
	int g = find(file);
	if (!on) {
		if (g < 0)
			return 0;
		for (int k = g_ne - 1; k >= 0; k--)
			if (g_ent[k].game == g && belongs(g_ent[k].e, name))
				remove_entry(k);
		if (!count(g))
			remove_game(g);
		return 0;
	}
	char e[CS_ENTRY];
	if (var >= 0)
		snprintf(e, sizeof(e), "%s=%d", name, var);
	else
		snprintf(e, sizeof(e), "%s", name);
	if (g < 0 && (!file || (g = add_game(file, strlen(file))) < 0))
		return -1;
	int at = -1;
	for (int k = 0; k < g_ne; k++)
		if (g_ent[k].game == g && belongs(g_ent[k].e, name)) {
			if (at < 0)
				at = k;
			else
				remove_entry(k--); /* one entry a cheat */
		}
	if (at < 0) {
		if (g_ne >= CS_ENTRIES) {
			if (!count(g))
				remove_game(g);
			return -1;
		}
		at = g_ne++;
		g_ent[at].game = g;
	}
	snprintf(g_ent[at].e, sizeof(g_ent[at].e), "%s", e);
	return 0;
}

int cheatstate_count_on(const char *file, const cheat_list *l)
{
	const int g = find(file);
	int n = 0;
	for (int i = 0; g >= 0 && l && i < l->n; i++) {
		int on = 0;
		for (int k = 0; k < g_ne && !on; k++)
			on = g_ent[k].game == g && takes(l, i, g_ent[k].e) >= 0;
		n += on;
	}
	return n;
}

int cheatstate_renamed(const char *from, const char *to)
{
	/* names ignoring case, as FAT does; to's own line (another line) stays */
	if (!from || !to)
		return 0;
	const int i = find_any_case(from);
	const int j = find_any_case(to);
	const size_t tl = strlen(to);
	if (i >= 0 && tl && tl < sizeof(g_game[0].file) && !strpbrk(to, "\t\n") && (j < 0 || j == i)) {
		memcpy(g_game[i].file, to, tl + 1);
		return 1;
	}
	return 0;
}

int cheatstate_deleted(const char *file, const cheat_list *before, const cheat_state *s, int deleted, const cheat_list *after)
{
	if (!before || !s || !after || deleted < 0 || deleted >= before->n)
		return 0;
	/* after->c[j] was before->c[j] before the deleted row, before->c[j + 1] from it on */
	int changed = 0;
	for (int k = 0; k < before->n; k++) {
		const int j = k < deleted ? k : k - 1;
		const int same = k != deleted && j < after->n && !strcmp(after->c[j].name, before->c[k].name);
		if (s[k].on && !same) {
			cheatstate_set(file, before->c[k].name, 0, -1);
			changed = 1;
		}
	}
	for (int j = 0; j < after->n; j++) {
		const int k = j < deleted ? j : j + 1;
		if (k < before->n && s[k].on && strcmp(after->c[j].name, before->c[k].name))
			cheatstate_set(file, after->c[j].name, 1, after->c[j].nvars ? s[k].var : -1);
	}
	return changed;
}
