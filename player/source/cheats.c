/* Our64 player: GameShark code lists (cheats.h). */
#include "cheats.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hexval(char ch)
{
	if (ch >= '0' && ch <= '9') return ch - '0';
	if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
	if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
	return -1;
}

/* n (up to 8) hex digits at s into *out: 0, or -1 when they are not hex (out kept) */
static int hexn(const char *s, int n, uint32_t *out)
{
	uint32_t v = 0;
	for (int i = 0; i < n; i++) {
		int d = hexval(s[i]);
		if (d < 0)
			return -1;
		v = v << 4 | (uint32_t)d;
	}
	*out = v;
	return 0;
}

/* the type of a code by its first byte; -1 unknown */
static int code_type(unsigned b)
{
	switch (b) {
	case 0x80: case 0xA0: return CT_W8;
	case 0x81: case 0xA1: return CT_W16;
	case 0xD0: return CT_IF8_EQ;
	case 0xD1: return CT_IF16_EQ;
	case 0xD2: return CT_IF8_NE;
	case 0xD3: return CT_IF16_NE;
	case 0x88: return CT_BTN8;
	case 0x89: return CT_BTN16;
	case 0x50: return CT_REPEAT;
	case 0xF0: return CT_BOOT8;
	case 0xF1: return CT_BOOT16;
	case 0xDE: case 0xFF: case 0xCC: case 0xEE: return CT_IGNORED;
	}
	return -1;
}

static int grow(void **p, int *cap, int need, size_t size)
{
	if (need <= *cap)
		return 0;
	if (*cap > INT_MAX / 2)
		return -1;
	int n = *cap ? *cap * 2 : 16;
	while (n < need)
		n *= 2;
	if ((size_t)n > SIZE_MAX / size)
		return -1;
	void *q = realloc(*p, (size_t)n * size);
	if (!q)
		return -1;
	*p = q;
	*cap = n;
	return 0;
}

/* copies len bytes of s into out (size bytes), cut so no UTF-8 character is split */
static void copy_cut(char *out, size_t size, const char *s, size_t len)
{
	if (len >= size) {
		len = size - 1;
		while (len > 0 && ((unsigned char)s[len] & 0xC0) == 0x80)
			len--;
	}
	memcpy(out, s, len);
	out[len] = 0;
}

static cheat *add_cheat(cheat_list *l, const char *name, size_t len, int mine)
{
	if (grow((void **)&l->c, &l->cap, l->n + 1, sizeof(cheat)))
		return NULL;
	cheat *c = &l->c[l->n++];
	memset(c, 0, sizeof(*c));
	/* the bundled list's "\" between a name's parts shows as ": "; the player's names are kept as typed */
	size_t o = 0;
	char tmp[sizeof(c->name) * 2];
	for (size_t i = 0; i < len && o + 2 < sizeof(tmp); i++) {
		if (name[i] == '\\' && !mine) {
			tmp[o++] = ':';
			tmp[o++] = ' ';
		} else {
			tmp[o++] = name[i];
		}
	}
	copy_cut(c->name, sizeof(c->name), tmp, o);
	c->code0 = l->ncodes;
	c->var0 = l->nvars;
	c->mine = mine;
	return c;
}

static int add_code(cheat_list *l, cheat *c, uint32_t word, uint16_t value, int type, int var)
{
	if (grow((void **)&l->codes, &l->ccap, l->ncodes + 1, sizeof(cheat_code)))
		return -1;
	cheat_code *k = &l->codes[l->ncodes++];
	k->addr = word & 0xFFFFFF;
	k->value = value;
	k->type = (uint8_t)type;
	k->var = (uint8_t)var;
	c->ncodes++;
	if (type == CT_BTN8 || type == CT_BTN16)
		c->button = 1;
	if (type == CT_BOOT8 || type == CT_BOOT16)
		c->boot = 1;
	return 0;
}

/* the variants after a ???? value: 0001:"1 Lap",0002:"2 Laps" (split on the quotes: a name may hold a comma or \") */
static int add_vars(cheat_list *l, cheat *c, const char *s, const char *end)
{
	uint32_t v;
	while (s < end) {
		while (s < end && (*s == ' ' || *s == ','))
			s++;
		if (end - s < 6 || hexn(s, 4, &v) || s[4] != ':' || s[5] != '"')
			return 0;
		/* the name, to its closing quote; \" inside it is a quote ("07 Floor 2 \"electromagnet chamber\"") */
		char name[256];
		size_t o = 0;
		const char *e = s + 6;
		for (; e < end && *e != '"'; e++) {
			if (*e == '\\' && e + 1 < end && e[1] == '"')
				e++;
			if (o < sizeof(name))
				name[o++] = *e;
		}
		if (grow((void **)&l->vars, &l->vcap, l->nvars + 1, sizeof(cheat_variant)))
			return -1;
		cheat_variant *cv = &l->vars[l->nvars++];
		cv->value = (uint16_t)v;
		copy_cut(cv->name, sizeof(cv->name), name, o);
		c->nvars++;
		s = e < end ? e + 1 : end;
	}
	return 0;
}

/* out of memory: the cheat in progress (c, NULL none) is taken back; -1 */
static int out_of_memory(cheat_list *l, cheat *c)
{
	if (c) {
		l->n = (int)(c - l->c);
		l->ncodes = c->code0;
		l->nvars = c->var0;
	}
	return -1;
}

/* the line at s: its end (without "\r" and trailing spaces) and the next line's start */
static const char *line_end(const char *s, const char **next)
{
	const char *e = strchr(s, '\n');
	if (!e)
		e = s + strlen(s);
	*next = *e ? e + 1 : e;
	while (e > s && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t'))
		e--;
	return e;
}

/* "crc XXXXXXXX-XXXXXXXX-C:XX" at s matches */
static int crc_match(const char *s, const char *e, uint32_t crc1, uint32_t crc2, unsigned char country)
{
	if (e - s < 26 || s[12] != '-' || s[21] != '-' || s[22] != 'C' || s[23] != ':')
		return 0;
	uint32_t a, b, k;
	return !hexn(s + 4, 8, &a) && !hexn(s + 13, 8, &b) && !hexn(s + 24, 2, &k) && a == crc1 && b == crc2 && k == country;
}

int cheats_db_game(cheat_list *l, const char *db, uint32_t crc1, uint32_t crc2, unsigned char country)
{
	const char *s = db, *next, *e;
	if (!db)
		return 0;
	/* the game's crc line */
	for (;;) {
		if (!strncmp(s, "crc ", 4)) {
			e = line_end(s, &next);
			if (crc_match(s, e, crc1, crc2, country))
				break;
		}
		s = strstr(s, "\ncrc ");
		if (!s)
			return 0;
		s++;
	}
	int n0 = l->n;
	cheat *c = NULL;
	uint32_t w;
	for (s = next; *s; s = next) {
		e = line_end(s, &next);
		if (!strncmp(s, "crc ", 4))
			break;
		const char *p = s;
		while (p < e && *p == ' ')
			p++;
		if (e - p >= 3 && !strncmp(p, "cn ", 3)) {
			c = add_cheat(l, p + 3, (size_t)(e - p - 3), 0);
			if (!c)
				return out_of_memory(l, NULL);
		} else if (c && e - p >= 3 && !strncmp(p, "cd ", 3)) {
			copy_cut(c->note, sizeof(c->note), p + 3, (size_t)(e - p - 3));
		} else if (c && e - p >= 13 && p[8] == ' ' && !hexn(p, 8, &w)) {
			int t = code_type(w >> 24);
			if (t < 0)
				t = CT_IGNORED;
			int var = !strncmp(p + 9, "????", 4);
			uint32_t v = 0;
			if (!var && hexn(p + 9, 4, &v))
				continue;
			if (add_code(l, c, w, (uint16_t)v, t, var) || (var && add_vars(l, c, p + 13, e)))
				return out_of_memory(l, c);
		}
	}
	return l->n - n0;
}

/* the length of the word at s (to a space, a tab or e) when it is all hex digits, else 0 */
static int hex_word(const char *s, const char *e)
{
	int n = 0;
	while (s + n < e && s[n] != ' ' && s[n] != '\t') {
		if (hexval(s[n]) < 0)
			return 0;
		n++;
	}
	return n;
}

int cheats_user_parse(cheat_list *l, const char *text)
{
	int n0 = l->n, lineno = 0;
	cheat *c = NULL;
	const char *next, *e;
	for (const char *s = text; s && *s; s = next) {
		e = line_end(s, &next);
		lineno++;
		const char *p = s;
		while (p < e && (*p == ' ' || *p == '\t'))
			p++;
		if (p == e || *p == '#' || (e - p >= 2 && p[0] == '/' && p[1] == '/'))
			continue;
		/* a code, or a try at one: a first word of 8 or more hex digits, or of 6 or 7
		 * with one more word of hex digits and nothing else ("8123456 0001");
		 * "100000 Coins" and "Facade" are names */
		int h = hex_word(p, e);
		const char *q = p + h;
		while (q < e && (*q == ' ' || *q == '\t'))
			q++;
		int h2 = hex_word(q, e);
		if (h >= 8 || (h >= 6 && h2 > 0 && q + h2 == e)) {
			if (!c) { /* codes before any name: "Code N", the next free number */
				char name[32];
				for (int k = 1;; k++) {
					int len = snprintf(name, sizeof(name), "Code %d", k), used = 0;
					for (int i = 0; i < l->n && !used; i++)
						used = !strcmp(l->c[i].name, name);
					if (!used) {
						c = add_cheat(l, name, (size_t)len, 1);
						break;
					}
				}
				if (!c)
					return out_of_memory(l, NULL);
			}
			uint32_t w = 0, v;
			if (h >= 8)
				hexn(p, 8, &w);
			int t = code_type(w >> 24);
			if (h == 8 && e - p == 13 && p[8] == ' ' && !hexn(p + 9, 4, &v) && t >= 0) {
				if (add_code(l, c, w, (uint16_t)v, t, 0))
					return out_of_memory(l, c);
			} else if (!c->bad_line) {
				c->bad_line = lineno;
			}
			continue;
		}
		c = add_cheat(l, p, (size_t)(e - p), 1);
		if (!c)
			return out_of_memory(l, NULL);
	}
	return l->n - n0;
}

void cheats_free(cheat_list *l)
{
	free(l->c);
	free(l->codes);
	free(l->vars);
	memset(l, 0, sizeof(*l));
}
