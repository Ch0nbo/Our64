/* Our64 player: per-game options (gameopt.h). */
#include "gameopt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define GAMEOPT_MAX 512
static struct { char file[128]; int lines; int pic[GAMEOPT_PICTURE_KEYS]; int kept; char fixes[8]; } g_opt[GAMEOPT_MAX];
static int g_n;
static const char *const g_key[GAMEOPT_PICTURE_KEYS] = { "mode=", "shape=", "speed=", "filter=" };
static const int g_key_max[GAMEOPT_PICTURE_KEYS] = { 2, GAMEOPT_SHAPE_CHEAT, 1, 3 };
#define KEPT_NONE (-2)
static int kept_ok(int v) { return v >= -1 && v <= 1; }

/* A game code: 4 letters or digits ("NZLE"), or "none" (fixes.h's FIXES_NONE). */
static int fixes_code_ok(const char *code)
{
	if (!strcmp(code, "none"))
		return 1;
	int n = 0;
	while ((code[n] >= 'A' && code[n] <= 'Z') || (code[n] >= '0' && code[n] <= '9'))
		n++;
	return n == 4 && !code[4];
}

static int find(const char *file)
{
	for (int i = 0; i < g_n; i++)
		if (!strcmp(g_opt[i].file, file))
			return i;
	return -1;
}

/* A game's own: 480, 720, native, or none (GAMEOPT_DEFAULT) */
static int norm_lines(int lines) { return lines == 480 || lines == 720 || lines == GAMEOPT_NATIVE ? lines : GAMEOPT_DEFAULT; }

int gameopt_norm_lines(int lines) { return lines == 720 || lines == GAMEOPT_NATIVE ? lines : 480; }

static int is_default(int i)
{
	if (g_opt[i].lines != GAMEOPT_DEFAULT || g_opt[i].fixes[0] || g_opt[i].kept != KEPT_NONE)
		return 0;
	for (int k = 0; k < GAMEOPT_PICTURE_KEYS; k++)
		if (g_opt[i].pic[k] >= 0)
			return 0;
	return 1;
}

static int add(const char *file)
{
	if (g_n >= GAMEOPT_MAX || !file[0] || strlen(file) >= sizeof(g_opt[0].file) || strchr(file, '\t') || strchr(file, '\n'))
		return -1;
	snprintf(g_opt[g_n].file, sizeof(g_opt[g_n].file), "%s", file);
	g_opt[g_n].lines = GAMEOPT_DEFAULT;
	g_opt[g_n].fixes[0] = 0;
	g_opt[g_n].kept = KEPT_NONE;
	for (int k = 0; k < GAMEOPT_PICTURE_KEYS; k++)
		g_opt[g_n].pic[k] = -1;
	return g_n++;
}

void gameopt_parse(const char *text)
{
	g_n = 0;
	char line[512];
	while (text && *text) {
		size_t n = strcspn(text, "\n");
		snprintf(line, sizeof(line), "%.*s", (int)(n < sizeof(line) - 1 ? n : sizeof(line) - 1), text);
		text += n + (text[n] == '\n');
		size_t len = strlen(line);
		while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == ' '))
			line[--len] = 0;
		char *tab = strchr(line, '\t');
		if (!tab || tab == line)
			continue;
		*tab = 0;
		if (find(line) >= 0)
			continue;
		const int i = add(line);
		if (i < 0)
			continue;
		for (char *w = tab + 1; w && *w;) {
			char *next = strchr(w, '\t');
			if (next)
				*next++ = 0;
			if (!strcmp(w, "720p"))
				g_opt[i].lines = 720;
			else if (!strcmp(w, "480p"))
				g_opt[i].lines = 480;
			else if (!strcmp(w, "native"))
				g_opt[i].lines = GAMEOPT_NATIVE;
			if (!strcmp(w, "shapekept=-1") || !strcmp(w, "shapekept=0") || !strcmp(w, "shapekept=1"))
				g_opt[i].kept = atoi(w + 10);
			if (!strncmp(w, "fixes=", 6) && fixes_code_ok(w + 6))
				snprintf(g_opt[i].fixes, sizeof(g_opt[i].fixes), "%s", w + 6);
			for (int k = 0; k < GAMEOPT_PICTURE_KEYS; k++) {
				const size_t kl = strlen(g_key[k]);
				if (!strncmp(w, g_key[k], kl) && w[kl] >= '0' && w[kl] <= '9' && !w[kl + 1] && w[kl] - '0' <= g_key_max[k])
					g_opt[i].pic[k] = w[kl] - '0';
			}
			w = next;
		}
		if (is_default(i))
			g_n--; /* nothing this Our64 knows was set on the line */
	}
}

int gameopt_read(const char *path)
{
	static char text[GAMEOPT_MAX * 192]; /* every line at its longest: 191 bytes with its newline (shapekept=-1); 96 KB */
	FILE *f = fopen(path, "rb");
	size_t n = 0;
	if (f) {
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}
	text[n] = 0;
	gameopt_parse(text);
	return g_n;
}

int gameopt_text(char *out, unsigned size)
{
	int at = 0;
	char line[256];
	for (int i = 0; i < g_n; i++) {
		if (is_default(i))
			continue;
		int n = snprintf(line, sizeof(line), "%s", g_opt[i].file);
		if (g_opt[i].lines == 720)
			n += snprintf(line + n, sizeof(line) - (size_t)n, "\t720p");
		else if (g_opt[i].lines == 480)
			n += snprintf(line + n, sizeof(line) - (size_t)n, "\t480p");
		else if (g_opt[i].lines == GAMEOPT_NATIVE)
			n += snprintf(line + n, sizeof(line) - (size_t)n, "\tnative");
		for (int k = 0; k < GAMEOPT_PICTURE_KEYS; k++)
			if (g_opt[i].pic[k] >= 0)
				n += snprintf(line + n, sizeof(line) - (size_t)n, "\t%s%d", g_key[k], g_opt[i].pic[k]);
		if (g_opt[i].kept != KEPT_NONE)
			n += snprintf(line + n, sizeof(line) - (size_t)n, "\tshapekept=%d", g_opt[i].kept);
		if (g_opt[i].fixes[0])
			n += snprintf(line + n, sizeof(line) - (size_t)n, "\tfixes=%s", g_opt[i].fixes);
		n += snprintf(line + n, sizeof(line) - (size_t)n, "\n");
		if (out && (unsigned)(at + n) < size)
			memcpy(out + at, line, (size_t)n + 1);
		at += n;
	}
	if (out && size > 0 && at == 0)
		out[0] = 0;
	return at;
}

int gameopt_lines(const char *file)
{
	const int i = file ? find(file) : -1;
	return i >= 0 ? norm_lines(g_opt[i].lines) : GAMEOPT_DEFAULT;
}

int gameopt_draw_lines(const char *file, int fallback)
{
	const int own = gameopt_lines(file);
	return gameopt_norm_lines(own != GAMEOPT_DEFAULT ? own : fallback);
}

int gameopt_set_lines(const char *file, int lines)
{
	int i = find(file);
	if (i < 0) {
		if (norm_lines(lines) == GAMEOPT_DEFAULT)
			return 0;
		if ((i = add(file)) < 0)
			return -1;
	}
	g_opt[i].lines = norm_lines(lines);
	return 0;
}

int gameopt_picture(const char *file, int key)
{
	const int i = file ? find(file) : -1;
	return i >= 0 && key >= 0 && key < GAMEOPT_PICTURE_KEYS ? g_opt[i].pic[key] : -1;
}

int gameopt_set_picture(const char *file, int key, int value)
{
	if (key < 0 || key >= GAMEOPT_PICTURE_KEYS)
		return -1;
	int i = find(file);
	if (i < 0) {
		if (value < 0)
			return 0;
		if ((i = add(file)) < 0)
			return -1;
	}
	g_opt[i].pic[key] = value < 0 || value > g_key_max[key] ? -1 : value;
	return 0;
}

int gameopt_shape_kept(const char *file)
{
	const int i = file ? find(file) : -1;
	return i >= 0 ? g_opt[i].kept : KEPT_NONE;
}

int gameopt_set_shape_kept(const char *file, int value)
{
	if (!kept_ok(value))
		value = KEPT_NONE;
	int i = find(file);
	if (i < 0) {
		if (value == KEPT_NONE)
			return 0;
		if ((i = add(file)) < 0)
			return -1;
	}
	g_opt[i].kept = value;
	return 0;
}

int gameopt_shape_next(int shape, int *kept, int to)
{
	if (to == GAMEOPT_SHAPE_CHEAT) {
		if (shape != GAMEOPT_SHAPE_CHEAT)
			*kept = kept_ok(shape) ? shape : -1;
		return GAMEOPT_SHAPE_CHEAT;
	}
	const int back = kept_ok(*kept) ? *kept : -1;
	*kept = KEPT_NONE;
	if (to == GAMEOPT_SHAPE_KEPT)
		return shape == GAMEOPT_SHAPE_CHEAT ? back : shape;
	return kept_ok(to) ? to : -1;
}

int gameopt_shape_drawn(const char *file, int wide_cheat)
{
	const int shape = gameopt_picture(file, GAMEOPT_SHAPE);
	return shape == GAMEOPT_SHAPE_CHEAT ? (wide_cheat ? 1 : -1) : shape;
}

const char *gameopt_fixes(const char *file)
{
	const int i = file ? find(file) : -1;
	return i >= 0 && g_opt[i].fixes[0] ? g_opt[i].fixes : NULL;
}

int gameopt_set_fixes(const char *file, const char *code)
{
	if (code && !fixes_code_ok(code))
		return -1;
	int i = find(file);
	if (i < 0) {
		if (!code)
			return 0;
		if ((i = add(file)) < 0)
			return -1;
	}
	snprintf(g_opt[i].fixes, sizeof(g_opt[i].fixes), "%s", code ? code : "");
	return 0;
}

static int find_any_case(const char *file)
{
	for (int i = 0; i < g_n; i++)
		if (!strcasecmp(g_opt[i].file, file))
			return i;
	return -1;
}

int gameopt_renamed(const char *from, const char *to)
{
	/* names ignoring case, as FAT does; to's own line (another line) stays */
	const int i = find_any_case(from);
	const int j = find_any_case(to);
	if (i >= 0 && strlen(to) < sizeof(g_opt[0].file) && (j < 0 || j == i)) {
		snprintf(g_opt[i].file, sizeof(g_opt[i].file), "%s", to);
		return 1;
	}
	return 0;
}
