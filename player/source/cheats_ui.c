/* Our64 player: the Cheats page and its variant picker (see cheats_ui.h). */
#include "cheats_ui.h"
#include "input.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "cheatsearch.h"

#define FIND_NAME "Find a new code..."
#define ROW_X 40
#define ROW_Y 120 /* under the headline and the warning line */
#define ROW_W 774
#define ROW_H 62  /* R4: a GamePad row is at least 62 px tall; 4 end at 368, the line under them fits two lines above the legend's bar (412) */

/* text's [*b, *e): spaces and tabs at either end left out. */
static void find_trim(const char *text, const char **b, const char **e)
{
	*b = text;
	*e = text + strlen(text);
	while (**b == ' ' || **b == '\t')
		(*b)++;
	while (*e > *b && ((*e)[-1] == ' ' || (*e)[-1] == '\t'))
		(*e)--;
}

static int inside(int x, int y, const int r[4]) { return x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]; }

/* A tap selects; a tap on the selected thing acts (setup.c's). Returns the event to run, -2 to select, -1 nothing. */
static int tap(int *touched, int event, int target, int selected_now)
{
	if (event == PEV_TOUCH_DOWN) {
		*touched = target;
		return -1;
	}
	int was = *touched;
	*touched = -1;
	if (was < 0 || was != target)
		return -1;
	return selected_now ? PEV_OK : -2;
}

static void keys_add(pause_key *keys, int *n, int max, int glyph, const char *label, int dim)
{
	if (*n < max)
		keys[(*n)++] = (pause_key){ glyph, label, dim };
}

/* top so that row is in view, given count rows */
static void scroll(int row, int count, int *top)
{
	if (row < *top)
		*top = row;
	if (row >= *top + CHEATS_SHOWN)
		*top = row - CHEATS_SHOWN + 1;
	if (*top > count - CHEATS_SHOWN)
		*top = count - CHEATS_SHOWN;
	if (*top < 0)
		*top = 0;
}

/* Opening on a row: it in view, as near the middle as it goes (choice_open's). */
static void centre(int row, int count, int *top)
{
	*top = row - CHEATS_SHOWN / 2;
	scroll(row, count, top);
}

/* Every change of screen: a touch begun on one is not a tap on the next. */
static void set_screen(cheats_ui *c, int screen)
{
	c->screen = screen;
	c->touched = c->pick.touched = -1;
}

static const cheat *cheat_at(const cheats_ui *c, int row)
{
	return c->list && row >= 0 && row < c->list->n ? &c->list->c[row] : NULL;
}

static int has_variants(const cheat *ch) { return ch && ch->nvars > 0; }

/* On and running: a cheat with a bad line never runs, so it reads Off. */
static int is_on(const cheats_ui *c, int i)
{
	const cheat *ch = cheat_at(c, i);
	return ch && !ch->bad_line && c->state && c->state[i].on;
}

/* A plain-"On" cheat's On variant (cheats_ui_plain_var), -1 for any other. */
static int plain_var(const cheats_ui *c, int i)
{
	return has_variants(cheat_at(c, i)) ? cheats_ui_plain_var(c->list, i) : -1;
}

/* A plain-"On" cheat is On only on its On variant: one saved on another (the
 * dropped Off, a stale entry) does not read On, and A turns it On. */
static int plain_on(const cheats_ui *c, int i)
{
	const int plain = plain_var(c, i);
	return plain >= 0 && is_on(c, i) && c->state[i].var == plain;
}

/* ---- the list ---- */

void cheats_ui_status(cheats_ui *c, int gs_set, int search_open, uint32_t matches)
{
	c->gs_set = gs_set;
	c->search_open = c->paused && search_open; /* a search runs only in a game */
	c->matches = matches;
}

int cheats_ui_rows(const cheats_ui *c) { return (c->list ? c->list->n : 0) + (c->paused ? 1 : 0); }

int cheats_ui_find_row(const cheats_ui *c) { return c->paused ? (c->list ? c->list->n : 0) : -1; }

static void forget_lines(cheats_ui *c)
{
	c->fail = CUF_OK;
	c->said = CUL_NONE;
	c->act_kind = CUA_NONE;
}


void cheats_ui_open(cheats_ui *c, const cheats_ui_from *f)
{
	memset(c, 0, sizeof(*c));
	c->list = f->list;
	c->state = f->state;
	snprintf(c->file, sizeof(c->file), "%s", f->file ? f->file : "");
	snprintf(c->dir, sizeof(c->dir), "%s", f->codes_dir ? f->codes_dir : "sd:/wiiu/our64/cheats/");
	c->paused = f->paused;
	c->search_open = f->paused && f->search_open; /* a search runs only in a game */
	c->matches = f->matches;
	c->gs_set = f->gs_set;
	c->resumes = f->resumes;
	c->touched = c->pick.touched = -1;
	/* cheats D8: Find a new code... while a search is open, else the row last used, else the first */
	int row = c->search_open ? cheats_ui_find_row(c) : f->row;
	c->row = row >= 0 && row < cheats_ui_rows(c) ? row : 0;
	centre(c->row, cheats_ui_rows(c), &c->top); /* opened on it: in view, near the middle */
}

void cheats_ui_refresh(cheats_ui *c, const cheat_list *list, const cheat_state *state, int select_row)
{
	c->list = list;
	c->state = state;
	set_screen(c, CUS_LIST);
	forget_lines(c);
	const int rows = cheats_ui_rows(c);
	c->row = select_row >= rows ? rows - 1 : select_row;
	if (c->row < 0)
		c->row = 0;
	scroll(c->row, rows, &c->top); /* the list stays where it was, moved only as far as the selection needs */
}

void cheats_ui_added(cheats_ui *c, const cheat_list *list, const cheat_state *state, int row)
{
	cheats_ui_refresh(c, list, state, row);
	c->said = CUL_ADDED;
}

/* The selection moved: the red line and an action's line go (R39). This is
 * the only rule that ties them to their row: every other change of row
 * (open, refresh) clears them too, so a line is always the selected row's. */
static void move_to(cheats_ui *c, int row)
{
	if (row != c->row) {
		c->fail = CUF_OK;
		c->said = CUL_NONE;
	}
	c->row = row;
	scroll(c->row, cheats_ui_rows(c), &c->top);
}

static void open_picker(cheats_ui *c, int i)
{
	variant_ui *v = &c->pick;
	const int var = c->state ? c->state[i].var : 0;
	v->list = c->list;
	v->cheat = i;
	v->count = 1 + cheats_ui_choices(c->list, i, v->map, CHEATS_VARIANTS_MAX);
	int saved = 0;
	for (int r = 1; r < v->count && !saved; r++)
		if (v->map[r - 1] == var)
			saved = r;
	/* A saved variant not among the picker's rows (a stale config/ entry, one
	 * past CHEATS_VARIANTS_MAX, or a choice named Off, left out) reads by its
	 * name in the list but has no ring here. */
	v->ring = is_on(c, i) ? saved : 0;
	if (is_on(c, i) && !saved)
		v->ring = -1;
	v->row = saved ? saved : 1;                   /* R46: the saved one, else the first variant */
	centre(v->row, v->count, &v->top);
	set_screen(c, CUS_VARIANT);
}

/* An action on cheat i to on/var: the caller writes it, then cheats_ui_done. */
static int act(cheats_ui *c, int kind, int i, int on, int var)
{
	c->act = (cheats_ui_act){ i, on, var };
	c->act_kind = kind;
	c->was_on = is_on(c, i);
	c->was_var = c->state ? c->state[i].var : 0;
	return kind;
}

/* What A does on the selected row: the legend names it, list_ok does it. */
enum { A_NOTHING, A_FIND, A_PICK, A_TOGGLE, A_PLAIN };
static int a_does(const cheats_ui *c)
{
	if (c->row == cheats_ui_find_row(c))
		return A_FIND;
	const cheat *ch = cheat_at(c, c->row);
	if (!ch || ch->bad_line) /* an empty list; cheats D5: a code that can't be read can't be turned on */
		return A_NOTHING;
	if (!has_variants(ch))
		return A_TOGGLE;
	return plain_var(c, c->row) >= 0 ? A_PLAIN : A_PICK;
}

static int list_ok(cheats_ui *c)
{
	c->fail = CUF_OK; /* R39: the red line goes at the next A */
	c->said = CUL_NONE;
	switch (a_does(c)) {
	case A_FIND: return CUA_FIND;
	case A_PICK: open_picker(c, c->row); return CUA_NONE;
	case A_TOGGLE: return act(c, CUA_TOGGLE, c->row, !is_on(c, c->row), 0);
	case A_PLAIN: return act(c, CUA_VARIANT, c->row, !plain_on(c, c->row), plain_var(c, c->row));
	}
	c->refused++;
	return CUA_NONE;
}

static int list_event(cheats_ui *c, int event)
{
	const int rows = cheats_ui_rows(c);
	switch (event) {
	/* R29: the list wraps, as Edit buttons' */
	case PEV_UP:
		if (rows)
			move_to(c, c->row > 0 ? c->row - 1 : rows - 1);
		break;
	case PEV_DOWN:
		if (rows)
			move_to(c, c->row < rows - 1 ? c->row + 1 : 0);
		break;
	case PEV_OK: return list_ok(c);
	case PEV_DELETE: {
		const cheat *ch = cheat_at(c, c->row);
		if (ch && ch->mine) { /* only the player's own codes can go */
			set_screen(c, CUS_ASK);
			c->focus = 0;
		}
		break;
	}
	case PEV_BACK: return CUA_BACK;
	case PEV_HOME: return CUA_HOME;
	}
	return CUA_NONE;
}

/* A two-button confirm (Delete, Start over, Discard changes): exit_ask_event's
 * keys, Cancel 0 and the action 1. R4: a tap selects a button, a tap on the
 * selected one acts (pause's own confirm); exit_ask_event alone would act on
 * the first tap. 1: the action; -1: closed with nothing done; 0: still asking. */
static int confirm_event(int *focus, int *touched, int event, int target)
{
	if (event == PEV_TOUCH_DOWN || event == PEV_TOUCH_UP) {
		int e = tap(touched, event, target, target == *focus);
		if (e == -2) {
			if (target == 0 || target == 1)
				*focus = target;
			return 0;
		}
		if (e < 0)
			return 0;
		event = e;
	}
	return exit_ask_event(focus, event, -1);
}

static int ask_event(cheats_ui *c, int event, int target)
{
	if (event == PEV_HOME) {
		set_screen(c, CUS_LIST);
		return CUA_HOME;
	}
	const int r = confirm_event(&c->focus, &c->touched, event, target);
	if (r == 0)
		return CUA_NONE;
	set_screen(c, CUS_LIST);
	if (r < 0)
		return CUA_NONE;
	c->fail = CUF_OK;
	c->said = CUL_NONE;
	return act(c, CUA_DELETE, c->row, 0, 0);
}

static int picker_event(cheats_ui *c, int event, int target)
{
	variant_ui *v = &c->pick;
	if (event == PEV_TOUCH_DOWN || event == PEV_TOUCH_UP) {
		int e = tap(&v->touched, event, target, target == v->row);
		if (e == -2) {
			if (target >= 0 && target < v->count) {
				v->row = target;
				scroll(v->row, v->count, &v->top);
			}
			return CUA_NONE;
		}
		if (e < 0)
			return CUA_NONE;
		event = e;
	}
	switch (event) {
	case PEV_UP:
	case PEV_DOWN: { /* no wrap, as choice_ui */
		int row = v->row + (event == PEV_UP ? -1 : 1);
		if (row >= 0 && row < v->count) {
			v->row = row;
			scroll(v->row, v->count, &v->top);
		}
		break;
	}
	case PEV_OK: {
		set_screen(c, CUS_LIST);
		const int i = v->cheat, on = is_on(c, i), var = c->state ? c->state[i].var : 0;
		if (v->row == 0) /* Off: for an Off cheat nothing changes and no line shows */
			return on ? act(c, CUA_VARIANT, i, 0, var) : CUA_NONE;
		const int chosen = v->map[v->row - 1];
		if (on && var == chosen) /* the one in use: nothing changes */
			return CUA_NONE;
		return act(c, CUA_VARIANT, i, 1, chosen);
	}
	case PEV_BACK: set_screen(c, CUS_LIST); break;
	case PEV_HOME: /* as on the list and the confirm: closed, nothing changed */
		set_screen(c, CUS_LIST);
		return CUA_HOME;
	}
	return CUA_NONE;
}

int cheats_ui_event(cheats_ui *c, int event, int target)
{
	switch (c->screen) {
	case CUS_ASK: return ask_event(c, event, target);
	case CUS_VARIANT: return picker_event(c, event, target);
	}
	if (event == PEV_TOUCH_DOWN || event == PEV_TOUCH_UP) {
		int e = tap(&c->touched, event, target, target == c->row);
		if (e == -2) {
			if (target >= 0 && target < cheats_ui_rows(c))
				move_to(c, target);
			return CUA_NONE;
		}
		if (e < 0)
			return CUA_NONE;
		event = e;
	}
	return list_event(c, event);
}

void cheats_ui_done(cheats_ui *c, int fail)
{
	const int kind = c->act_kind;
	c->act_kind = CUA_NONE;
	c->said = CUL_NONE;
	if (fail != CUF_OK) {
		c->fail = fail;
		return;
	}
	c->fail = CUF_OK;
	if (kind != CUA_TOGGLE && kind != CUA_VARIANT)
		return;
	const cheat *ch = cheat_at(c, c->act.cheat);
	if (!ch)
		return;
	if (c->act.on) {
		/* a game-start code runs at the next game start: mid-game, or a resume from Our ROMs, is not one */
		if (ch->boot && (c->paused || c->resumes) && (!c->was_on || c->was_var != c->act.var))
			c->said = CUL_RESET;
	} else if (c->was_on && c->paused) {
		c->said = CUL_STAYS; /* its writes stop, what they did stays */
	}
}

/* ---- words ---- */

const char *cheats_ui_warning(void) { return CHEATS_WARNING; }

void cheats_ui_matches(char *out, unsigned size, uint32_t matches)
{
	if (!size)
		return;
	if (matches == 0) {
		snprintf(out, size, "No matches");
		return;
	}
	char digits[16], grouped[24];
	int n = snprintf(digits, sizeof digits, "%u", (unsigned)matches), g = 0;
	for (int i = 0; i < n; i++) {
		if (i && (n - i) % 3 == 0)
			grouped[g++] = ',';
		grouped[g++] = digits[i];
	}
	grouped[g] = 0;
	snprintf(out, size, "%s %s", grouped, matches == 1 ? "match" : "matches");
}

void cheats_ui_row(const cheats_ui *c, int row, char *name, unsigned name_size, char *tag, unsigned tag_size,
                   char *value, unsigned value_size)
{
	char n[96] = "", t[48] = "", v[64] = "";
	const cheat *ch = cheat_at(c, row);
	if (ch) {
		snprintf(n, sizeof n, "%s", ch->name);
		snprintf(t, sizeof t, "%s%s%s", ch->button ? "(GameShark button)" : "", ch->button && ch->boot ? " " : "",
		         ch->boot ? "(at game start)" : "");
		if (!is_on(c, row))
			snprintf(v, sizeof v, "Off");
		else if (plain_on(c, row))
			snprintf(v, sizeof v, "On");
		else if (has_variants(ch) && c->state[row].var >= 0 && c->state[row].var < ch->nvars)
			snprintf(v, sizeof v, "%s", c->list->vars[ch->var0 + c->state[row].var].name);
		else
			snprintf(v, sizeof v, plain_var(c, row) >= 0 ? "Off" : "On"); /* a plain cheat on no variant writes nothing */
	} else if (row == cheats_ui_find_row(c)) {
		snprintf(n, sizeof n, FIND_NAME);
		if (c->search_open)
			cheats_ui_matches(v, sizeof v, c->matches);
	}
	if (name && name_size)
		snprintf(name, name_size, "%s", n);
	if (tag && tag_size)
		snprintf(tag, tag_size, "%s", t);
	if (value && value_size)
		snprintf(value, value_size, "%s", v);
}

static int say(char *out, unsigned size, int kind, const char *words)
{
	if (size)
		snprintf(out, size, "%s", words);
	return kind;
}

int cheats_ui_line(const cheats_ui *c, char *out, unsigned size, int *wrap_at)
{
	if (wrap_at)
		*wrap_at = 0;
	if (size)
		out[0] = 0;
	if (c->fail != CUF_OK)
		return say(out, size, CUL_RED,
		           c->fail == CUF_CODES ? "Couldn't save to the SD card (full, locked or removed?). OUR-0207"
		           : c->fail == CUF_FULL ? "Too many cheats on: turn some off in other games"
		                                 : "Couldn't save to the SD card (full, locked or removed?). OUR-0203");
	const cheat *ch = cheat_at(c, c->row);
	if (ch && ch->bad_line) {
		if (size)
			snprintf(out, size, "Can't read line %d of your file", ch->bad_line);
		return CUL_BAD_LINE;
	}
	if (ch && ch->button && !c->gs_set)
		return say(out, size, CUL_SET_GS, "Set a GameShark button: Settings > Controllers > Edit buttons");
	if (c->said == CUL_RESET)
		return say(out, size, CUL_RESET, "Takes effect after Reset game");
	if (c->said == CUL_STAYS)
		return say(out, size, CUL_STAYS, "What it changed stays until the game changes it back, or Reset game");
	if (c->said == CUL_ADDED)
		return say(out, size, CUL_ADDED, "Added to your codes");
	if (ch && ch->note[0])
		return say(out, size, CUL_NOTE, ch->note);
	const int empty = !c->list || c->list->n == 0;
	if (!empty && c->row != cheats_ui_rows(c) - 1)
		return CUL_NONE;
	const char *lead = empty ? "No cheats for this game. Your codes: " : "Your codes: ";
	if (size)
		snprintf(out, size, "%s%s%s.txt", lead, c->dir, c->file);
	if (wrap_at)
		*wrap_at = (int)strlen(lead);
	return empty ? CUL_EMPTY : CUL_PATH;
}

void cheats_ui_ask(const cheats_ui *c, char *out, unsigned size)
{
	const cheat *ch = cheat_at(c, c->row);
	if (size)
		snprintf(out, size, "Delete %s?", ch ? ch->name : "");
}

/* ---- layout ---- */

void cheats_ui_row_rect(int shown, int r[4])
{
	r[0] = ROW_X;
	r[1] = ROW_Y + shown * ROW_H;
	r[2] = ROW_W;
	r[3] = ROW_H;
}

int cheats_ui_hit(const cheats_ui *c, int x, int y)
{
	int r[4];
	if (c->screen == CUS_ASK)
		return exit_ask_hit(x, y);
	const int top = c->screen == CUS_VARIANT ? c->pick.top : c->top;
	const int count = c->screen == CUS_VARIANT ? c->pick.count : cheats_ui_rows(c);
	for (int i = 0; i < CHEATS_SHOWN && top + i < count; i++) {
		cheats_ui_row_rect(i, r);
		if (inside(x, y, r))
			return top + i;
	}
	return -1;
}

int cheats_ui_legend(const cheats_ui *c, int type, pause_key *keys, int max)
{
	if (c->screen == CUS_ASK) { /* HOME acts there, so it is named, as in pause's confirm */
		int n = 0;
		keys_add(keys, &n, max, GLYPH_HOME, "Wii U Menu", 0);
		return n + exit_ask_legend(type, keys + n, max - n);
	}
	const int wii = type == INPUT_WIIMOTE || type == INPUT_NUNCHUK;
	const int ok = type == INPUT_WIIMOTE ? GLYPH_2 : GLYPH_A, back = type == INPUT_WIIMOTE ? GLYPH_1 : GLYPH_B;
	int n = 0;
	keys_add(keys, &n, max, GLYPH_HOME, "Wii U Menu", 0);
	keys_add(keys, &n, max, back, "Back", 0);
	if (c->screen == CUS_VARIANT) {
		keys_add(keys, &n, max, GLYPH_DPAD, "Choose", 0);
		keys_add(keys, &n, max, ok, "OK", 0);
		return n;
	}
	if (cheats_ui_rows(c) > 1)
		keys_add(keys, &n, max, GLYPH_DPAD, "Choose", 0);
	const cheat *ch = cheat_at(c, c->row);
	if (ch && ch->mine)
		keys_add(keys, &n, max, wii ? GLYPH_MINUS : GLYPH_Y, "Delete", 0);
	/* (A) only where A acts: not on an empty list, nor on a code that can't be read */
	const int a = a_does(c);
	if (a == A_FIND || a == A_PICK)
		keys_add(keys, &n, max, ok, "OK", 0);
	else if (a == A_TOGGLE)
		keys_add(keys, &n, max, ok, is_on(c, c->row) ? "Turn off" : "Turn on", 0);
	else if (a == A_PLAIN)
		keys_add(keys, &n, max, ok, plain_on(c, c->row) ? "Turn off" : "Turn on", 0);
	return n;
}

/* ---- a cheat's choices ---- */

/* 1: name, spaces and tabs at either end left out, is word in any case. */
static int named(const char *name, const char *word)
{
	const char *b, *e;
	find_trim(name, &b, &e);
	const size_t n = strlen(word);
	return (size_t)(e - b) == n && !strncasecmp(b, word, n);
}

int cheats_ui_choices(const cheat_list *l, int which, int *map, int max)
{
	if (!l || which < 0 || which >= l->n || max <= 0)
		return 0;
	const cheat *ch = &l->c[which];
	int keep = 0;
	for (int i = 0; i < ch->nvars; i++)
		if (!named(l->vars[ch->var0 + i].name, "off"))
			keep++;
	const int drop_off = keep > 0; /* only Off choices: they stay */
	int n = 0;
	for (int i = 0; i < ch->nvars && n < max; i++) {
		if (drop_off && named(l->vars[ch->var0 + i].name, "off"))
			continue;
		if (map)
			map[n] = i;
		n++;
	}
	return n;
}

int cheats_ui_plain_var(const cheat_list *l, int which)
{
	int map[2];
	if (cheats_ui_choices(l, which, map, 2) != 1)
		return -1;
	return named(l->vars[l->c[which].var0 + map[0]].name, "on") ? map[0] : -1;
}

/* ---- the variant picker ---- */

const char *variant_title(const variant_ui *v)
{
	return v->list && v->cheat >= 0 && v->cheat < v->list->n ? v->list->c[v->cheat].name : "";
}

const char *variant_name(const variant_ui *v, int row)
{
	if (row == 0)
		return "Off";
	if (!v->list || v->cheat < 0 || v->cheat >= v->list->n || row < 0 || row >= v->count)
		return "";
	return v->list->vars[v->list->c[v->cheat].var0 + v->map[row - 1]].name;
}

int variant_ring(const variant_ui *v, int row) { return row == v->ring; }

/* ==== Find a code, Matches, Make a code (see cheats_ui.h) ==== */

#define FIND_EVERY "Every place matches: change the value in the game, then come back"
#define FIND_RED "Couldn't save to the SD card (full, locked or removed?). OUR-0207"
#define FIND_NAME_REFUSED "Can't use that name"

static const char *const find_before[FR_BEFORE] = { "Size", "Start: I know the value", "Start: I don't know the value" };
static const char *const find_during[FR_DURING] = { "It is now...", "It went up", "It went down", "It changed",
	                                            "It stayed the same", "Undo last step", "Show matches",
	                                            "Start over", "Resume" };
static const char *const find_items[IR_ROWS] = { "Set it now", "Make a code" };
static const char *const find_make[MR_ROWS] = { "Value", "Name", "Runs", "Save code" };

/* A line belongs to its row and its screen: it goes when either changes, and at the next A. */
static void find_forget(find_ui *f)
{
	f->refusal = NULL;
	f->typed[0] = 0;
	f->fail = CUF_OK;
	f->said = FUL_NONE;
}

/* Every change of screen: a touch begun on one is not a tap on the next. */
static void find_screen(find_ui *f, int screen)
{
	f->screen = screen;
	f->touched = -1;
	find_forget(f);
}

/* The page a confirm sits on. */
static int find_page(const find_ui *f)
{
	return f->screen == FS_ASK ? FS_FIND : f->screen == FS_DISCARD ? FS_MAKE : f->screen;
}

static int find_rows_of(const find_ui *f, int screen)
{
	switch (screen) {
	case FS_FIND: return f->started ? FR_DURING : FR_BEFORE;
	case FS_MATCHES: return f->nmatch;
	case FS_ITEMS: return IR_ROWS;
	case FS_MAKE: return MR_ROWS;
	}
	return 0;
}

int find_ui_rows(const find_ui *f) { return find_rows_of(f, find_page(f)); }

/* 255 or 65535: Size before a search, the search's own during it. */
static uint32_t find_limit(const find_ui *f) { return (f->started ? f->wide : f->size) ? 65535u : 255u; }

/* Find a code's row is dimmed: A on it does nothing (R62, R63). */
static int find_dimmed(const find_ui *f, int row)
{
	if (!f->started)
		return 0;
	if (row == FR_UNDO)
		return !f->can_undo;
	if (row == FR_SHOW)
		return f->count == 0 || f->count > FIND_MATCHES_MAX || f->nmatch == 0;
	return 0;
}

/* Back to Matches with the match selected, or to Find a code on Show matches
 * when no list is left to show. */
static void find_to_matches(find_ui *f)
{
	f->typing = FT_NONE; /* a keyboard open for the old screen sets nothing on the new one */
	if (f->nmatch) {
		find_screen(f, FS_MATCHES);
		return;
	}
	find_screen(f, FS_FIND);
	f->row = FR_SHOW;
	scroll(f->row, find_rows_of(f, FS_FIND), &f->top);
}

static void find_take(find_ui *f, const find_search *s)
{
	f->started = s && s->started;
	f->wide = f->started && s->wide;
	f->known = f->started && s->known;
	f->can_undo = f->started && s->can_undo;
	f->every = f->started && s->every;
	f->hint = f->started ? s->hint : 0;
	f->count = f->started ? s->count : 0;
	int n = f->started && s->match ? s->nmatch : 0;
	if (n < 0)
		n = 0;
	if (n > FIND_MATCHES_MAX)
		n = FIND_MATCHES_MAX;
	f->nmatch = n;
	if (n)
		memcpy(f->match, s->match, (size_t)n * sizeof(f->match[0]));
}

void find_ui_open(find_ui *f, const find_ui_from *from)
{
	memset(f, 0, sizeof(*f));
	f->list = from->list;
	f->size = from->size ? 1 : 0;
	f->touched = -1;
	find_take(f, from->search);
	/* R66: during a search the row last used; before one, Size */
	const int rows = find_rows_of(f, FS_FIND);
	f->row = f->started && from->used >= 0 && from->used < rows ? from->used : 0;
	f->used = f->row;
	centre(f->row, rows, &f->top);
}

void find_ui_status(find_ui *f, const find_search *s)
{
	const int was = f->started, kind = f->act_kind;
	const int had = f->mrow < f->nmatch;
	const uint32_t addr = had ? f->match[f->mrow].addr : 0;
	find_take(f, s);
	f->act_kind = FUA_NONE;
	if (kind == FUA_STEP) /* R60: every step blinks the count, the same number too */
		f->blink = FIND_BLINK_FRAMES;
	if (was != f->started) { /* R68: a start selects It is now..., an end Size */
		find_screen(f, FS_FIND);
		f->typing = FT_NONE;
		f->row = f->top = f->used = 0;
		return;
	}
	/* the selected match stays selected by its address */
	int found = -1;
	for (int i = 0; had && i < f->nmatch && found < 0; i++)
		if (f->match[i].addr == addr)
			found = i;
	if (found >= 0)
		f->mrow = found;
	else if (f->mrow >= f->nmatch)
		f->mrow = f->nmatch ? f->nmatch - 1 : 0;
	scroll(f->mrow, f->nmatch, &f->mtop);
	/* its items are for a place that went, or nothing is left to show */
	if ((f->screen == FS_ITEMS && found < 0) || (f->screen == FS_MATCHES && !f->nmatch))
		find_to_matches(f);
}

void find_ui_done(find_ui *f, int fail)
{
	f->act_kind = FUA_NONE;
	f->fail = fail == CUF_CODES || fail == CUF_MEMORY ? fail : CUF_OK;
}

/* The selection of the list on this screen, and its top when it scrolls. */
static int *find_sel(find_ui *f, int **top)
{
	*top = NULL;
	switch (f->screen) {
	case FS_FIND: *top = &f->top; return &f->row;
	case FS_MATCHES: *top = &f->mtop; return &f->mrow;
	case FS_ITEMS: return &f->irow;
	case FS_MAKE: return &f->krow;
	}
	return NULL;
}

static void find_move_to(find_ui *f, int row)
{
	int *top, *sel = find_sel(f, &top);
	if (!sel)
		return;
	if (row != *sel)
		find_forget(f);
	*sel = row;
	if (top)
		scroll(row, find_ui_rows(f), top);
}

static int find_type(find_ui *f, int what)
{
	f->typing = what;
	return FUA_TYPE;
}

static int find_act(find_ui *f, int kind)
{
	f->act_kind = kind;
	return kind;
}

static int find_start(find_ui *f, int known, uint32_t value)
{
	f->act.known = known;
	f->act.wide = f->size;
	f->act.value = value;
	return find_act(f, FUA_START);
}

static int find_page_ok(find_ui *f)
{
	if (!f->started) {
		switch (f->row) {
		case FR_SIZE: f->size = !f->size; return FUA_NONE; /* R58 */
		case FR_KNOWN: return find_type(f, FT_START);
		case FR_UNKNOWN: return find_start(f, 0, 0);
		}
		return FUA_NONE;
	}
	if (find_dimmed(f, f->row)) {
		f->refused++;
		return FUA_NONE;
	}
	if (f->row != FR_RESUME) /* R66: the row a round comes back to, never Resume */
		f->used = f->row;
	static const int how[] = { [FR_UP] = CS_UP, [FR_DOWN] = CS_DOWN, [FR_CHANGED] = CS_CHANGED, [FR_SAME] = CS_SAME };
	switch (f->row) {
	case FR_NOW: return find_type(f, FT_NOW);
	case FR_UP:
	case FR_DOWN:
	case FR_CHANGED:
	case FR_SAME:
		f->act.how = how[f->row];
		f->act.value = 0;
		return find_act(f, FUA_STEP);
	case FR_UNDO: return find_act(f, FUA_UNDO);
	case FR_SHOW:
		find_screen(f, FS_MATCHES);
		f->mrow = f->mtop = 0;
		return FUA_MATCHES;
	case FR_OVER:
		find_screen(f, FS_ASK);
		f->focus = 0; /* R10: Cancel focused */
		return FUA_NONE;
	case FR_RESUME: return FUA_RESUME;
	}
	return FUA_NONE;
}

static void find_open_make(find_ui *f)
{
	const find_match *m = &f->match[f->mrow];
	f->addr = m->addr;
	f->value = f->value0 = m->now; /* R75 */
	if (f->list)
		cheats_user_next_name(f->list, f->name, sizeof(f->name));
	else
		snprintf(f->name, sizeof(f->name), "New code 1");
	memcpy(f->name0, f->name, sizeof(f->name0));
	f->runs = 0; /* R76: Always every time */
	f->krow = MR_VALUE;
	find_screen(f, FS_MAKE);
}

static int find_make_changed(const find_ui *f)
{
	return f->value != f->value0 || strcmp(f->name, f->name0) != 0 || f->runs;
}

static int find_ok(find_ui *f)
{
	find_forget(f); /* a line goes at the next A */
	switch (f->screen) {
	case FS_FIND: return find_page_ok(f);
	case FS_MATCHES:
		if (f->nmatch) {
			find_screen(f, FS_ITEMS);
			f->irow = IR_SET;
		}
		return FUA_NONE;
	case FS_ITEMS:
		if (f->irow == IR_SET)
			return find_type(f, FT_SET);
		find_open_make(f);
		return FUA_NONE;
	case FS_MAKE:
		switch (f->krow) {
		case MR_VALUE: return find_type(f, FT_VALUE);
		case MR_NAME: return find_type(f, FT_NAME);
		case MR_RUNS: f->runs = !f->runs; return FUA_NONE;
		}
		if (f->act_kind == FUA_SAVE) /* R81: one code for two quick presses */
			return FUA_NONE;
		snprintf(f->act.name, sizeof(f->act.name), "%s", f->name);
		cheats_code_line(f->act.line, sizeof(f->act.line), f->addr, f->value, f->wide, f->runs);
		return find_act(f, FUA_SAVE);
	}
	return FUA_NONE;
}

static int find_back(find_ui *f)
{
	switch (f->screen) {
	case FS_FIND: return FUA_BACK;
	case FS_MATCHES: /* R3: Show matches selected */
		find_screen(f, FS_FIND);
		f->row = FR_SHOW;
		scroll(f->row, FR_DURING, &f->top);
		break;
	case FS_ITEMS: find_screen(f, FS_MATCHES); break; /* R72: the same match */
	case FS_MAKE:
		if (find_make_changed(f)) { /* R83: asked only after a change */
			find_screen(f, FS_DISCARD);
			f->focus = 0;
		} else {
			find_to_matches(f);
		}
		break;
	}
	return FUA_NONE;
}

int find_ui_event(find_ui *f, int event, int target)
{
	if (f->screen == FS_ASK || f->screen == FS_DISCARD) {
		const int page = find_page(f);
		if (event == PEV_HOME) {
			find_screen(f, page);
			return FUA_HOME;
		}
		const int r = confirm_event(&f->focus, &f->touched, event, target);
		if (r == 0)
			return FUA_NONE;
		find_screen(f, page);
		if (r < 0)
			return FUA_NONE;
		if (page == FS_FIND)
			return find_act(f, FUA_START_OVER);
		find_to_matches(f); /* Discard: the match still selected */
		return FUA_NONE;
	}
	if (event == PEV_HOME) {
		if (f->screen == FS_ITEMS) /* closed, nothing done, as the picker */
			find_screen(f, FS_MATCHES);
		return FUA_HOME;
	}
	int *top, *sel = find_sel(f, &top);
	const int rows = find_ui_rows(f);
	if (!sel)
		return FUA_NONE;
	if (event == PEV_TOUCH_DOWN || event == PEV_TOUCH_UP) {
		int e = tap(&f->touched, event, target, target == *sel);
		if (e == -2) {
			if (target >= 0 && target < rows)
				find_move_to(f, target);
			return FUA_NONE;
		}
		if (e < 0)
			return FUA_NONE;
		event = e;
	}
	switch (event) {
	case PEV_UP:
		if (rows)
			find_move_to(f, *sel > 0 ? *sel - 1 : rows - 1);
		break;
	case PEV_DOWN:
		if (rows)
			find_move_to(f, *sel < rows - 1 ? *sel + 1 : 0);
		break;
	case PEV_OK: return find_ok(f);
	case PEV_BACK: return find_back(f);
	}
	return FUA_NONE;
}

/* text without the spaces and tabs at its ends: [*b, *e) */
int find_ui_number(const char *text, uint32_t limit, uint32_t *value)
{
	if (!text)
		return 0;
	const char *b, *e;
	find_trim(text, &b, &e);
	if (b == e)
		return 0;
	uint64_t v = 0;
	for (const char *p = b; p < e; p++) {
		if (*p < '0' || *p > '9')
			return -1;
		v = v * 10 + (uint64_t)(*p - '0');
		if (v > limit)
			return -1;
	}
	*value = (uint32_t)v;
	return 1;
}

/* A refused text: the line says why and the keyboard opens again on it (R11). */
static int find_refuse(find_ui *f, const char *why, const char *text)
{
	f->refusal = why;
	size_t n = strlen(text);
	if (n >= sizeof(f->typed)) { /* cut whole characters */
		n = sizeof(f->typed) - 1;
		while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80)
			n--;
	}
	memcpy(f->typed, text, n);
	f->typed[n] = 0;
	return FUA_TYPE;
}

int find_ui_typed(find_ui *f, const char *text)
{
	const int what = f->typing;
	if (what == FT_NONE)
		return FUA_NONE;
	f->refusal = NULL;
	f->typed[0] = 0;
	if (!text) { /* R12: Cancel or B, nothing changed */
		f->typing = FT_NONE;
		return FUA_NONE;
	}
	if (what == FT_NAME) {
		const char *b, *e;
		find_trim(text, &b, &e);
		if (b == e) { /* R78: the name shown stays */
			f->typing = FT_NONE;
			return FUA_NONE;
		}
		/* the same rules as the file's (cheats_user_append): a name that reads back as itself */
		if ((size_t)(e - b) >= sizeof(f->name) || !cheats_name_ok(text))
			return find_refuse(f, FIND_NAME_REFUSED, text);
		memcpy(f->name, b, (size_t)(e - b));
		f->name[e - b] = 0;
		f->typing = FT_NONE;
		return FUA_NONE;
	}
	const uint32_t limit = find_limit(f);
	uint32_t v = 0;
	const int r = find_ui_number(text, limit, &v);
	if (r < 0) /* R11: the keyboard stays open on the text */
		return find_refuse(f, limit > 255 ? FIND_LARGE_LINE : FIND_SMALL_LINE, text);
	f->typing = FT_NONE;
	if (r == 0)
		return FUA_NONE;
	switch (what) {
	case FT_START: return find_start(f, 1, v);
	case FT_NOW:
		f->act.how = CS_NOW;
		f->act.value = v;
		return find_act(f, FUA_STEP);
	case FT_SET:
		if (f->mrow >= f->nmatch)
			return FUA_NONE;
		f->act.addr = f->match[f->mrow].addr;
		f->act.value = v;
		find_screen(f, FS_MATCHES);
		f->said = FUL_SET; /* R74 */
		return find_act(f, FUA_SET);
	case FT_VALUE: f->value = v; return FUA_NONE;
	}
	return FUA_NONE;
}

int find_ui_name_refused(find_ui *f)
{
	if (f->screen != FS_MAKE)
		return FUA_NONE;
	f->act_kind = FUA_NONE;
	f->krow = MR_NAME;
	f->typing = FT_NAME;
	return find_refuse(f, FIND_NAME_REFUSED, f->name);
}

void find_ui_keyboard_failed(find_ui *f)
{
	f->typing = FT_NONE;
	f->refusal = NULL;
	f->typed[0] = 0;
	f->said = FUL_KEYBOARD;
}

void find_ui_prefill(const find_ui *f, char *out, unsigned size)
{
	if (!size)
		return;
	out[0] = 0;
	if (f->refusal) { /* R11: the text refused, to correct */
		snprintf(out, size, "%s", f->typed);
		return;
	}
	switch (f->typing) {
	case FT_SET:
		if (f->mrow < f->nmatch)
			snprintf(out, size, "%u", (unsigned)f->match[f->mrow].now); /* R73 */
		break;
	case FT_VALUE: snprintf(out, size, "%u", (unsigned)f->value); break;
	case FT_NAME: snprintf(out, size, "%s", f->name); break;
	}
}

int find_ui_blink(find_ui *f)
{
	if (f->blink <= 0)
		return 0;
	f->blink--;
	return 1;
}

/* ---- words ---- */

const char *find_ui_headline(const find_ui *f)
{
	switch (find_page(f)) {
	case FS_MATCHES:
	case FS_ITEMS: return "MATCHES";
	case FS_MAKE: return "MAKE A CODE";
	}
	return "FIND A CODE";
}

void find_ui_match(const find_ui *f, int i, char *text, unsigned text_size, char *addr, unsigned addr_size)
{
	const int ok = i >= 0 && i < f->nmatch;
	if (text && text_size) {
		if (ok)
			snprintf(text, text_size, "%u (was %u)", (unsigned)f->match[i].now, (unsigned)f->match[i].was);
		else
			text[0] = 0;
	}
	if (addr && addr_size) {
		if (ok) /* KSEG0, as GameShark codes write addresses */
			snprintf(addr, addr_size, "%08X", (unsigned)(0x80000000u | f->match[i].addr));
		else
			addr[0] = 0;
	}
}

int find_ui_row(const find_ui *f, int row, char *name, unsigned name_size, char *value, unsigned value_size)
{
	const char *n = "";
	char v[CHEATS_NAME_MAX] = "", text[FIND_TEXT_MAX];
	int dim = 0;
	const int page = find_page(f);
	if (row >= 0 && row < find_rows_of(f, page)) {
		switch (page) {
		case FS_FIND:
			if (!f->started) {
				n = find_before[row];
				if (row == FR_SIZE)
					snprintf(v, sizeof v, "%s", f->size ? "Large numbers 0-65535" : "Small numbers 0-255");
			} else {
				n = find_during[row];
				dim = find_dimmed(f, row);
			}
			break;
		case FS_MATCHES:
			find_ui_match(f, row, text, sizeof text, v, sizeof v);
			n = text;
			break;
		case FS_ITEMS: n = find_items[row]; break;
		case FS_MAKE:
			n = find_make[row];
			if (row == MR_VALUE)
				snprintf(v, sizeof v, "%u", (unsigned)f->value);
			else if (row == MR_NAME)
				snprintf(v, sizeof v, "%s", f->name);
			else if (row == MR_RUNS)
				snprintf(v, sizeof v, "%s", f->runs ? "While the GameShark button is held" : "Always");
			break;
		}
	}
	if (name && name_size)
		snprintf(name, name_size, "%s", n);
	if (value && value_size)
		snprintf(value, value_size, "%s", v);
	return dim;
}

int find_ui_count(const find_ui *f, char *out, unsigned size)
{
	if (size)
		out[0] = 0;
	if (!f->started)
		return 0;
	if (!size)
		return 1;
	if (f->every) /* R64 */
		snprintf(out, size, "%s", FIND_EVERY);
	else if (f->count == 0) /* R65, by how the search started (csearch_hint) */
		snprintf(out, size, "%s",
		         f->hint == CSH_LARGE     ? "No matches: try Large numbers"
		         : f->hint == CSH_UNKNOWN ? "No matches: try I don't know the value"
		                                  : "No matches: Start over");
	else
		cheats_ui_matches(out, size, f->count); /* R61: the number Cheats shows */
	return 1;
}

int find_ui_line(const find_ui *f, char *out, unsigned size)
{
	if (size)
		out[0] = 0;
	if (f->fail == CUF_CODES)
		return say(out, size, FUL_RED, FIND_RED);
	if (f->fail == CUF_MEMORY)
		return say(out, size, FUL_MEMORY, "Not enough memory to search");
	if (f->refusal)
		return say(out, size, FUL_REFUSED, f->refusal);
	if (f->said == FUL_KEYBOARD)
		return say(out, size, FUL_KEYBOARD, "Couldn't open the keyboard.");
	switch (f->screen) {
	case FS_FIND:
		if (f->started && f->row == FR_SHOW && f->count > FIND_MATCHES_MAX)
			return say(out, size, FUL_NARROW, "Narrow it to 50 to see them"); /* R62 */
		break;
	case FS_MATCHES:
		if (f->said == FUL_SET)
			return say(out, size, FUL_SET, "Set: resume to see it"); /* R74 */
		break;
	case FS_ITEMS: { /* which match the two items are for */
		char text[FIND_TEXT_MAX], addr[FIND_TEXT_MAX];
		find_ui_match(f, f->mrow, text, sizeof text, addr, sizeof addr);
		if (size)
			snprintf(out, size, "%s: %s", addr, text);
		return FUL_MATCH;
	}
	}
	return FUL_NONE;
}

void find_ui_ask(const find_ui *f, char *out, unsigned size)
{
	if (!size)
		return;
	out[0] = 0;
	if (f->screen == FS_DISCARD) {
		snprintf(out, size, "Discard changes?");
	} else if (f->screen == FS_ASK) {
		char n[CHEATS_VALUE_MAX];
		if (f->count == 0 || f->every) { /* nothing a player counted: not the size of memory */
			snprintf(out, size, "Start over?");
			return;
		}
		cheats_ui_matches(n, sizeof n, f->count); /* R10: the count it drops */
		snprintf(out, size, "Start over? The %s %s dropped", n, f->count == 1 ? "is" : "are");
	}
}

const char *find_ui_ask_button(const find_ui *f)
{
	return f->screen == FS_DISCARD ? FIND_DISCARD_BUTTON : FIND_START_OVER_BUTTON;
}

/* ---- layout ---- */

int find_ui_hit(const find_ui *f, int x, int y)
{
	if (f->screen == FS_ASK || f->screen == FS_DISCARD)
		return exit_ask_hit(x, y);
	const int top = f->screen == FS_FIND ? f->top : f->screen == FS_MATCHES ? f->mtop : 0;
	const int count = find_ui_rows(f);
	int r[4];
	for (int i = 0; i < CHEATS_SHOWN && top + i < count; i++) {
		cheats_ui_row_rect(i, r);
		if (inside(x, y, r))
			return top + i;
	}
	return -1;
}

int find_ui_legend(const find_ui *f, int type, pause_key *keys, int max)
{
	int n = 0;
	keys_add(keys, &n, max, GLYPH_HOME, "Wii U Menu", 0);
	if (f->screen == FS_ASK || f->screen == FS_DISCARD)
		return n + exit_ask_legend(type, keys + n, max - n);
	const int ok = type == INPUT_WIIMOTE ? GLYPH_2 : GLYPH_A, back = type == INPUT_WIIMOTE ? GLYPH_1 : GLYPH_B;
	keys_add(keys, &n, max, back, "Back", 0);
	if (find_ui_rows(f) > 1)
		keys_add(keys, &n, max, GLYPH_DPAD, "Choose", 0);
	/* (A) only where A acts: not on a dimmed row, nor on an empty Matches */
	const int a = f->screen == FS_FIND ? !find_dimmed(f, f->row) : find_ui_rows(f) > 0;
	if (a)
		keys_add(keys, &n, max, ok, "OK", 0);
	return n;
}
