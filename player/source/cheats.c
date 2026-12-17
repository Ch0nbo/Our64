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

/* A cheat's name in out (size bytes), with no space at its end. One too long
 * (the bundled list's, after "\\" became ": ") keeps its start and its end:
 * the start cut to fit, "...", then its last 32 bytes from the first word in
 * them, spaces at both seams trimmed, so "Player 1" and "Player 2" cheats
 * keep apart. The player's are cut at the end (cheats_user_append refuses
 * names over 95 bytes). */
static void copy_name(char *out, size_t size, const char *s, size_t len, int keep_end)
{
	while (len > 0 && s[len - 1] == ' ')
		len--;
	if (len < size || !keep_end || size < 40) {
		copy_cut(out, size, s, len);
		size_t n = strlen(out);
		while (n > 0 && out[n - 1] == ' ')
			out[--n] = 0;
		return;
	}
	size_t t = len - 32;
	while (t < len && ((unsigned char)s[t] & 0xC0) == 0x80)
		t++;
	const char *sp = memchr(s + t, ' ', len - t);
	if (sp)
		t = (size_t)(sp - s) + 1;
	while (t < len && s[t] == ' ')
		t++;
	const size_t tl = len - t; /* 1..32: s ends in no space */
	size_t h = size - 1 - 3 - tl;
	while (h > 0 && ((unsigned char)s[h] & 0xC0) == 0x80)
		h--;
	while (h > 0 && s[h - 1] == ' ')
		h--;
	memcpy(out, s, h);
	memcpy(out + h, "...", 3);
	memcpy(out + h + 3, s + t, tl);
	out[h + 3 + tl] = 0;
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
	copy_name(c->name, sizeof(c->name), tmp, o, !mine);
	c->code0 = c->rcode0 = l->ncodes;
	c->var0 = l->nvars;
	c->mine = mine;
	return c;
}

/* c is the list's last cheat: its own codes, then its restore codes, end the list */
static int add_code(cheat_list *l, cheat *c, uint32_t word, uint16_t value, int type, int var)
{
	if (grow((void **)&l->codes, &l->ccap, l->ncodes + 1, sizeof(cheat_code)))
		return -1;
	/* after the cheat's own codes: its restore codes, read before this line, move up one */
	cheat_code *k = &l->codes[c->rcode0];
	memmove(k + 1, k, (size_t)c->nrcodes * sizeof(*k));
	l->ncodes++;
	c->rcode0++;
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

/* an "rs" line's code, at the end of codes (c is the list's last cheat). A
 * type cheats_restore never writes (88/89, F0/F1) or an unknown first byte is
 * CT_IGNORED, kept in its place so a conditional before it skips it as
 * written. */
static int add_restore(cheat_list *l, cheat *c, uint32_t word, uint16_t value)
{
	if (grow((void **)&l->codes, &l->ccap, l->ncodes + 1, sizeof(cheat_code)))
		return -1;
	int t = code_type(word >> 24);
	if (t < 0 || t == CT_BTN8 || t == CT_BTN16 || t == CT_BOOT8 || t == CT_BOOT16)
		t = CT_IGNORED;
	cheat_code *k = &l->codes[l->ncodes++];
	k->addr = word & 0xFFFFFF;
	k->value = value;
	k->type = (uint8_t)t;
	k->var = 0;
	c->nrcodes++;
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

static int name_used(const cheat_list *l, int self, const char *name)
{
	for (int j = 0; j < l->n; j++)
		if (j != self && !strcmp(l->c[j].name, name))
			return 1;
	return 0;
}

/* Names unique in the list: a cheat from n0 on named as an earlier one takes
 * " (N)", the lowest N from 2 no other cheat in the list is named, its name
 * cut as copy_name cuts so the whole stays within 95 bytes. */
static void unique_names(cheat_list *l, int n0)
{
	for (int i = n0; i < l->n; i++) {
		cheat *c = &l->c[i];
		int earlier = 0;
		for (int j = 0; j < i && !earlier; j++)
			earlier = !strcmp(l->c[j].name, c->name);
		if (!earlier)
			continue;
		char base[sizeof(c->name)], name[sizeof(c->name)], suf[16];
		memcpy(base, c->name, sizeof(base));
		for (int n = 2;; n++) {
			const int sl = snprintf(suf, sizeof(suf), " (%d)", n);
			copy_name(name, sizeof(name) - (size_t)sl, base, strlen(base), !c->mine);
			strcat(name, suf);
			if (!name_used(l, i, name))
				break;
		}
		memcpy(c->name, name, sizeof(name));
	}
}

/* out of memory: the cheat in progress (c, NULL none) is taken back, those
 * before it kept with names unique; -1 */
static int out_of_memory(cheat_list *l, cheat *c, int n0)
{
	if (c) {
		l->n = (int)(c - l->c);
		l->ncodes = c->code0;
		l->nvars = c->var0;
	}
	unique_names(l, n0);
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
				return out_of_memory(l, NULL, n0);
		} else if (c && e - p >= 3 && !strncmp(p, "cd ", 3)) {
			copy_cut(c->note, sizeof(c->note), p + 3, (size_t)(e - p - 3));
		} else if (c && e - p == 2 && !strncmp(p, "ws", 2)) {
			c->wide = 1;
		} else if (c && e - p >= 3 && !strncmp(p, "rs ", 3)) {
			/* a restore code, "rs AAAAAAAA VVVV" exactly: any other (a value not 4 hex
			 * digits, ???? or 3FAAB too) is skipped, as a code line with a bad value is */
			uint32_t v;
			if (e - p != 16 || p[11] != ' ' || hexn(p + 3, 8, &w) || hexn(p + 12, 4, &v))
				continue;
			if (add_restore(l, c, w, (uint16_t)v))
				return out_of_memory(l, c, n0);
		} else if (c && e - p >= 13 && p[8] == ' ' && !hexn(p, 8, &w)) {
			int t = code_type(w >> 24);
			if (t < 0)
				t = CT_IGNORED;
			int var = !strncmp(p + 9, "????", 4);
			uint32_t v = 0;
			if (!var && hexn(p + 9, 4, &v))
				continue;
			if (add_code(l, c, w, (uint16_t)v, t, var) || (var && add_vars(l, c, p + 13, e)))
				return out_of_memory(l, c, n0);
		}
	}
	unique_names(l, n0);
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

/* what a line of the player's file is: every reader and editor of the file goes by this */
enum { UL_SKIP, UL_NAME, UL_CODE, UL_BAD };

/* the line s to e (line_end's: no "\r" or trailing blanks). UL_NAME: *p is
 * where the name starts (leading blanks skipped). UL_CODE: *w is the code's
 * first word, *v its value and *t its type. */
static int user_line(const char *s, const char *e, const char **p, uint32_t *w, uint32_t *v, int *t)
{
	while (s < e && (*s == ' ' || *s == '\t'))
		s++;
	*p = s;
	if (s == e || *s == '#' || (e - s >= 2 && s[0] == '/' && s[1] == '/'))
		return UL_SKIP;
	/* a code, or a try at one: a first word of 8 or more hex digits, or of 6 or 7
	 * with one more word of hex digits and nothing else ("8123456 0001");
	 * "100000 Coins" and "Facade" are names */
	int h = hex_word(s, e);
	const char *q = s + h;
	while (q < e && (*q == ' ' || *q == '\t'))
		q++;
	int h2 = hex_word(q, e);
	if (!(h >= 8 || (h >= 6 && h2 > 0 && q + h2 == e)))
		return UL_NAME;
	*w = 0;
	if (h >= 8)
		hexn(s, 8, w);
	*t = code_type(*w >> 24);
	if (h == 8 && e - s == 13 && s[8] == ' ' && !hexn(s + 9, 4, v) && *t >= 0)
		return UL_CODE;
	return UL_BAD;
}

int cheats_user_parse(cheat_list *l, const char *text)
{
	int n0 = l->n, lineno = 0;
	cheat *c = NULL;
	const char *next, *e, *p;
	for (const char *s = text; s && *s; s = next) {
		e = line_end(s, &next);
		lineno++;
		uint32_t w, v;
		int t, k = user_line(s, e, &p, &w, &v, &t);
		if (k == UL_SKIP)
			continue;
		if (k == UL_NAME) {
			c = add_cheat(l, p, (size_t)(e - p), 1);
			if (!c)
				return out_of_memory(l, NULL, n0);
			continue;
		}
		if (!c) { /* codes before any name: "Code N", the next free number */
			char name[32];
			for (int n = 1;; n++) {
				int len = snprintf(name, sizeof(name), "Code %d", n), used = 0;
				for (int i = 0; i < l->n && !used; i++)
					used = !strcmp(l->c[i].name, name);
				if (!used) {
					c = add_cheat(l, name, (size_t)len, 1);
					break;
				}
			}
			if (!c)
				return out_of_memory(l, NULL, n0);
		}
		if (k == UL_CODE) {
			if (add_code(l, c, w, (uint16_t)v, t, 0))
				return out_of_memory(l, c, n0);
		} else if (!c->bad_line) {
			c->bad_line = lineno;
		}
	}
	unique_names(l, n0);
	return l->n - n0;
}

/* out (size bytes, NUL counted) is built at *o: n bytes of s are added when they fit; *o counts them all */
static void put(char *out, unsigned size, size_t *o, const char *s, size_t n)
{
	if (*o + n < size)
		memcpy(out + *o, s, n);
	*o += n;
}

/* ends out at o: 0, or -1 when it did not fit (out "") */
static int put_end(char *out, unsigned size, size_t o)
{
	if (o < size) {
		out[o] = 0;
		return 0;
	}
	if (size)
		out[0] = 0;
	return -1;
}

int cheats_user_delete(const char *text, int nth, char *out, unsigned size)
{
	/* cheats are counted as cheats_user_parse makes them: one per name line, and
	 * one ("Code N") for code or bad lines before any name */
	int cur = -1, found = 0;
	size_t o = 0;
	const char *next, *e, *p;
	for (const char *s = text; s && *s; s = next) {
		e = line_end(s, &next);
		uint32_t w, v;
		int t, k = user_line(s, e, &p, &w, &v, &t), mine = 0;
		if (k == UL_NAME || (k != UL_SKIP && cur < 0))
			cur++;
		if (k != UL_SKIP && cur == nth)
			mine = found = 1;
		if (!mine)
			put(out, size, &o, s, (size_t)(next - s));
	}
	if (!found) {
		if (size)
			out[0] = 0;
		return -2;
	}
	return put_end(out, size, o);
}

/* a line holds no "\r" or "\n"; its length */
static int one_line(const char *s, size_t *len)
{
	*len = strcspn(s, "\r\n");
	return !s[*len];
}

/* The name, trimmed as the parser reads it, comes back as a name line: 1,
 * with where it starts and its length; 0 not. */
static int name_span(const char *name, const char **start, size_t *len)
{
	size_t nl;
	uint32_t w, v;
	int t;
	if (!name || !one_line(name, &nl))
		return 0;
	while (nl > 0 && (name[nl - 1] == ' ' || name[nl - 1] == '\t'))
		nl--;
	if (user_line(name, name + nl, start, &w, &v, &t) != UL_NAME)
		return 0;
	*len = nl - (size_t)(*start - name);
	return *len < sizeof(((cheat *)0)->name);
}

int cheats_name_ok(const char *name)
{
	const char *p;
	size_t nl;
	return name_span(name, &p, &nl);
}

int cheats_user_append(const char *text, const char *name, const char *code_line, char *out, unsigned size)
{
	size_t nl, cl, o = 0;
	const char *p;
	uint32_t w, v;
	int t;
	if (!text)
		text = "";
	if (size)
		out[0] = 0;
	/* the name must come back as a name line; the code line as one code */
	if (!code_line || !name_span(name, &p, &nl) || !one_line(code_line, &cl))
		return -2;
	const char *ce = code_line + cl;
	while (ce > code_line && (ce[-1] == ' ' || ce[-1] == '\t'))
		ce--;
	if (user_line(code_line, ce, &code_line, &w, &v, &t) != UL_CODE)
		return -2;
	size_t tl = strlen(text);
	put(out, size, &o, text, tl);
	if (tl && text[tl - 1] != '\n')
		put(out, size, &o, "\n", 1);
	put(out, size, &o, p, nl);
	put(out, size, &o, "\n", 1);
	put(out, size, &o, code_line, (size_t)(ce - code_line));
	put(out, size, &o, "\n", 1);
	return put_end(out, size, o);
}

void cheats_user_next_name(const cheat_list *l, char *out, unsigned size)
{
	char name[32];
	for (int n = 1;; n++) {
		snprintf(name, sizeof(name), "New code %d", n);
		int used = 0;
		for (int i = 0; i < l->n && !used; i++)
			used = l->c[i].mine && !strcmp(l->c[i].name, name);
		if (!used)
			break;
	}
	if (size)
		snprintf(out, size, "%s", name);
}

void cheats_code_line(char *out, unsigned size, uint32_t addr, uint32_t value, int wide, int button)
{
	unsigned first = (button ? 0x88u : 0x80u) | (wide ? 1u : 0u);
	unsigned v = (unsigned)(value & (wide ? 0xFFFFu : 0xFFu));
	if (size)
		snprintf(out, size, "%02X%06X %04X", first, (unsigned)(addr & 0xFFFFFF), v);
}

void cheats_free(cheat_list *l)
{
	free(l->c);
	free(l->codes);
	free(l->vars);
	memset(l, 0, sizeof(*l));
}

/* one byte, written and reported only when it changes */
static int put8(const cheat_mem *m, uint32_t a, uint8_t v) /* 1 when it changed the byte */
{
	if (m->mem[a] == v)
		return 0;
	m->mem[a] = v;
	if (m->changed)
		m->changed(a, m->ctx);
	return 1;
}

/* a write code (W, BTN, BOOT) runs at this pass */
static int write_runs(int type, int when, int gs_held)
{
	switch (type) {
	case CT_W8: case CT_W16: return when == CHEATS_VI;
	case CT_BTN8: case CT_BTN16: return when == CHEATS_VI && gs_held;
	case CT_BOOT8: case CT_BOOT16: return when == CHEATS_BOOT;
	}
	return 0;
}

/* the address of an 8- or 16-bit access (16: made even), or -1 when it does not fit below size */
static int64_t place(const cheat_mem *m, uint32_t addr, int w16)
{
	if (w16)
		addr &= ~(uint32_t)1;
	if (addr >= m->size || m->size - addr < (uint32_t)(w16 ? 2 : 1))
		return -1;
	return addr;
}

/* a write code that runs at this pass (write_runs) at addr with value; 1 when it changed RAM */
static int write_code(const cheat_mem *m, int type, uint32_t addr, uint16_t value)
{
	int w16 = type == CT_W16 || type == CT_BTN16 || type == CT_BOOT16;
	int64_t a = place(m, addr, w16);
	if (a < 0)
		return 0;
	if (!w16)
		return put8(m, (uint32_t)a, (uint8_t)value);
	int c = put8(m, (uint32_t)a, (uint8_t)(value >> 8)); /* the high byte first */
	c |= put8(m, (uint32_t)a + 1, (uint8_t)value);
	return c;
}

/* a conditional's test; false when its address does not fit below size */
static int cond_true(const cheat_mem *m, const cheat_code *k)
{
	int w16 = k->type == CT_IF16_EQ || k->type == CT_IF16_NE;
	int64_t a = place(m, k->addr, w16);
	if (a < 0)
		return 0;
	int eq = w16 ? (uint16_t)(m->mem[a] << 8 | m->mem[a + 1]) == k->value : m->mem[a] == (uint8_t)k->value;
	return (k->type == CT_IF8_EQ || k->type == CT_IF16_EQ) ? eq : !eq;
}

/* the value of code k of cheat c at variant var; 0 when it has none (a ???? with no usable variant) */
static int code_value(const cheat_list *l, const cheat *c, const cheat_code *k, int var, uint16_t *out)
{
	if (!k->var) {
		*out = k->value;
		return 1;
	}
	if (var < 0 || var >= c->nvars)
		return 0;
	*out = l->vars[c->var0 + var].value;
	return 1;
}

/* the number of codes from k that a skip passes: a REPEAT and the code it repeats are one */
static int code_span(const cheat_code *k, const cheat_code *end)
{
	return k->type == CT_REPEAT && k + 1 < end ? 2 : 1;
}

/* codes k to end of cheat c (its own or its restore codes), at variant var;
 * the write codes (each repeated one too) that changed RAM */
static int run_codes(const cheat_list *l, const cheat *c, const cheat_code *k, const cheat_code *end,
                      int var, const cheat_mem *m, int when, int gs_held)
{
	int changed = 0;
	while (k < end) {
		uint16_t v;
		switch (k->type) {
		case CT_IF8_EQ: case CT_IF16_EQ: case CT_IF8_NE: case CT_IF16_NE:
			if (when != CHEATS_VI || k + 1 >= end) {
				k++;
				break;
			}
			if (cond_true(m, k++))
				break;
			k += code_span(k, end);
			break;
		case CT_REPEAT:
			if (k + 1 >= end) {
				k++;
				break;
			}
			{
				const cheat_code *n = k + 1;
				uint32_t count = k->addr >> 8 & 0xFF, step = k->addr & 0xFF;
				uint16_t inc = k->value;
				if (write_runs(n->type, when, gs_held) && code_value(l, c, n, var, &v))
					for (uint32_t i = 0; i < count; i++)
						changed += write_code(m, n->type, n->addr + i * step, (uint16_t)(v + i * inc));
				k += 2;
			}
			break;
		default:
			if (write_runs(k->type, when, gs_held) && code_value(l, c, k, var, &v))
				changed += write_code(m, k->type, k->addr, v);
			k++;
			break;
		}
	}
	return changed;
}

void cheats_run(const cheat_list *l, const cheat_state *s, const cheat_mem *m, int when, int gs_held)
{
	if (!m->size || (m->size & (m->size - 1)))
		return;
	for (int ci = 0; ci < l->n; ci++) {
		const cheat *c = &l->c[ci];
		if (!s[ci].on || c->bad_line)
			continue;
		const cheat_code *k = &l->codes[c->code0];
		run_codes(l, c, k, k + c->ncodes, s[ci].var, m, when, gs_held);
	}
}

int cheats_wide(const cheat_list *l)
{
	for (int i = 0; i < l->n; i++)
		if (l->c[i].wide)
			return i;
	return -1;
}

int cheats_restore(const cheat_list *l, int i, const cheat_mem *m)
{
	if (i < 0 || i >= l->n || !m->size || (m->size & (m->size - 1)))
		return 0;
	const cheat *c = &l->c[i];
	const cheat_code *k = &l->codes[c->rcode0];
	return run_codes(l, c, k, k + c->nrcodes, 0, m, CHEATS_VI, 0);
}

int cheats_wide_off_reset(int was_on, int on, int nrcodes, int running, int resumes)
{
	return was_on && !on && nrcodes <= 0 && (running || resumes);
}
