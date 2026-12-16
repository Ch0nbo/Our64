/* Our64 player: the Cheats page and its variant picker (see cheats_ui.h). */
#include "cheats_ui.h"
#include "input.h"

#include <stdio.h>
#include <string.h>

#define FIND_NAME "Find a new code..."
#define ROW_X 40
#define ROW_Y 120 /* under the headline and the warning line */
#define ROW_W 774
#define ROW_H 62  /* R4: a GamePad row is at least 62 px tall; 4 end at 368, the line under them fits two lines above the legend's bar (412) */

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

static int variant_rows(const cheat *ch)
{
	return 1 + (ch->nvars > CHEATS_VARIANTS_MAX ? CHEATS_VARIANTS_MAX : ch->nvars);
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
	const cheat *ch = &c->list->c[i];
	variant_ui *v = &c->pick;
	const int count = variant_rows(ch);
	const int var = c->state ? c->state[i].var : 0;
	const int saved = var >= 0 && var + 1 < count ? var + 1 : 0;
	v->list = c->list;
	v->cheat = i;
	v->count = count;
	/* A saved variant past the picker's rows (a stale config/ entry, or one past
	 * CHEATS_VARIANTS_MAX) reads by its name in the list but has no ring here. */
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
enum { A_NOTHING, A_FIND, A_PICK, A_TOGGLE };
static int a_does(const cheats_ui *c)
{
	if (c->row == cheats_ui_find_row(c))
		return A_FIND;
	const cheat *ch = cheat_at(c, c->row);
	if (!ch || ch->bad_line) /* an empty list; cheats D5: a code that can't be read can't be turned on */
		return A_NOTHING;
	return has_variants(ch) ? A_PICK : A_TOGGLE;
}

static int list_ok(cheats_ui *c)
{
	c->fail = CUF_OK; /* R39: the red line goes at the next A */
	c->said = CUL_NONE;
	switch (a_does(c)) {
	case A_FIND: return CUA_FIND;
	case A_PICK: open_picker(c, c->row); return CUA_NONE;
	case A_TOGGLE: return act(c, CUA_TOGGLE, c->row, !is_on(c, c->row), 0);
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

static int ask_event(cheats_ui *c, int event, int target)
{
	if (event == PEV_HOME) {
		set_screen(c, CUS_LIST);
		return CUA_HOME;
	}
	/* R4: a tap selects a button, a tap on the selected one acts (pause's own confirm);
	 * exit_ask_event alone would act on the first tap */
	if (event == PEV_TOUCH_DOWN || event == PEV_TOUCH_UP) {
		int e = tap(&c->touched, event, target, target == c->focus);
		if (e == -2) {
			if (target == 0 || target == 1)
				c->focus = target;
			return CUA_NONE;
		}
		if (e < 0)
			return CUA_NONE;
		event = e;
	}
	const int r = exit_ask_event(&c->focus, event, -1);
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
		if (on && var == v->row - 1) /* the one in use: nothing changes */
			return CUA_NONE;
		return act(c, CUA_VARIANT, i, 1, v->row - 1);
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
		else if (has_variants(ch) && c->state[row].var >= 0 && c->state[row].var < ch->nvars)
			snprintf(v, sizeof v, "%s", c->list->vars[ch->var0 + c->state[row].var].name);
		else
			snprintf(v, sizeof v, "On");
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
		keys_add(keys, &n, max, ok, "Choose", 0);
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
		keys_add(keys, &n, max, ok, "Choose", 0);
	else if (a == A_TOGGLE)
		keys_add(keys, &n, max, ok, is_on(c, c->row) ? "Turn off" : "Turn on", 0);
	return n;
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
	return v->list->vars[v->list->c[v->cheat].var0 + row - 1].name;
}

int variant_ring(const variant_ui *v, int row) { return row == v->ring; }
