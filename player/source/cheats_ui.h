/* Our64 player: the Cheats page, its list at the left and its panel at the
 * right (layout B, docs/plans/2026-12-16-cheats-rework-design.md; ux/flows/cheats,
 * screens cheats and variant; build rules R1-R46, R58-R84 for find_ui, in
 * docs/ux/requirements/2026-12-16-cheats.md): what is selected,
 * what each press does, where rows are for touch, and every word on them.
 * Plain C, so tests/ runs it on the PC. It owns no data and touches no file
 * and no memory: drawing is ui_draw.cpp's, the files and the running game
 * the caller's.
 *
 * The caller keeps the data:
 * - the cheat_list and the cheat_state array (s[i] for list->c[i]) it passes
 *   are read, never written: the state shown is always the caller's. An
 *   action (CUA_) says what to change (c->act); the caller writes it
 *   (cheatstate_set and config/cheats.txt, or the player's file), changes its
 *   array only when the write worked, and reports back with cheats_ui_done.
 *   So a failed write leaves the cheat as it was by itself; the page adds
 *   the red line.
 * - Delete: after CUA_DELETE the caller removes the cheat's lines from the
 *   player's file and reads the list again (a later cheat of the same name
 *   loses its " (2)": the caller moves its on/off entry), then
 *   cheats_ui_refresh(c, list, state, c->act.cheat): the row after the
 *   deleted one sits at that index and is selected. Always cheats_ui_done
 *   first (CUF_OK, or CUF_CODES when the write failed and the row stays),
 *   then any refresh: a refresh clears the action's line.
 * - Make a code saved a new cheat: the caller reads the list again
 *   and calls cheats_ui_added with its row ("Added to your codes").
 * - The row last used for this game this session is the caller's to keep
 *   (c->row when the page closes) and to pass back at the next open.
 * - gs_set, search_open and matches may change while the page is up (a
 *   controller connected): the caller passes them with cheats_ui_status.
 *
 * Rows: the cheats in list order (bundled, then the player's), then
 * "Find a new code..." only when paused (opened in a game). Up/down wrap;
 * CHEATS_SHOWN rows are in view. Each row gives its name and its tag apart
 * (cheats_ui_row), so drawing cuts a long name and never the tag (R26).
 *
 * The panel at the right (cheats_ui_panel) holds the selected row's full
 * name, the cheat's note, and its line; under them, for a cheat with choices,
 * those choices (c->pick). The page has no line under the list.
 *
 * The line (cheats_ui_line), the first that applies:
 * the red SD card line; "Can't read line N of your file"; "Set a GameShark
 * button: ..." or "Takes effect after Reset game"; "What it changed
 * stays ..." or "Added to your codes"; on the last row the path of the
 * player's file. The note is the panel's own, never the line. The red line
 * and the lines an action made belong to the row they were made on: they go
 * when the selection moves, and at the next A. The widescreen cheat (wide)
 * turned off mid-game, or from Our ROMs for a game that will resume: none
 * when it has restore codes (the game's own come back at the next VI, or
 * the resume's), "Takes effect after Reset game" when it has none
 * (cheats_wide_off_reset), never "What it changed stays". A saved variant not among the panel's choices (a stale config/
 * entry, or a choice named Off, left out) reads by its name in the list and
 * has no ring in the panel. A plain-"On" cheat (cheats_ui_plain_var) reads On
 * only when on with its On variant, else Off, and switches with A: it has no
 * choices in the panel.
 *
 * The panel's choices (c->pick, a variant_ui) are their own list here, not
 * setup.h's choice_ui: Off, then up to CHEATS_VARIANTS_MAX choices
 * (cheats_ui_choices: never a second Off), more than choice_ui's CHOICES_MAX.
 * They are the selected row's: c->pick.count is 0 when it has none (a plain
 * cheat, a plain-"On" one, one with a bad line, Find a new code...).
 * CHEATS_CHOICES_SHOWN are in view, bottom-aligned in the panel.
 * - A, or D-pad right, on a cheat with choices puts the selection in them
 *   (c->screen CUS_VARIANT), on the saved one, else the first; the list's row
 *   stays selected. Up/down move, no wrap (as choice_ui). A sets the one
 *   focused (CUA_VARIANT; nothing for the one in use, or Off for an Off
 *   cheat) and goes back to the list on the same row; B and D-pad left go back
 *   with nothing changed.
 * - Touch: a tap on a choice (cheats_ui_hit's CHEATS_HIT_CHOICE + k) sets it
 *   at once, from the list or from the choices, the selection staying on the
 *   list's row; a tap on a list row while in the choices goes back to the list
 *   and selects that row. Taps are down and up on the same target.
 * - On the list the choices show the saved one in view; they have no focus.
 *
 * The delete confirm (CUS_ASK) is pause.h's two-button question:
 * exit_ask_event's keys, pause_button_rect's places, HOME and exit_ask_legend's
 * legend without its D-pad entry; a tap selects a button and a tap on the
 * selected one acts (R4), as pause's own. HOME closes the choices and the
 * confirm, nothing changed, and is CUA_HOME.
 *
 * The legend has no D-pad entry: Wii U Menu, Back, Delete (Y, minus on a Wii
 * Remote) on the player's cheats, A naming what it does; in the choices Wii U
 * Menu, "Back to the list" and OK.
 *
 * Find a code, Matches and Make a code are find_ui (below).
 *
 * Function names are cheats_ui_, variant_ and find_ui_, so none meets
 * cheats.h's cheats_. */
#ifndef OUR64_CHEATS_UI_H
#define OUR64_CHEATS_UI_H
#include <stdint.h>
#include "cheats.h"
#include "pause.h"
#ifdef __cplusplus
extern "C" {
#endif

#define CHEATS_SHOWN 7           /* list rows on screen at once */
#define CHEATS_CHOICES_SHOWN 4   /* the panel's choices on screen at once */
#define CHEATS_VARIANTS_MAX 140  /* the panel's choices: Off and at most this many variants */
#define CHEATS_HIT_CHOICE 0x40000000 /* cheats_ui_hit: CHEATS_HIT_CHOICE + k, the panel's choice row k (0 Off) */
#define CHEATS_NAME_MAX 96       /* cheats_ui_row's name: cheat.name's size */
#define CHEATS_NOTE_MAX 256      /* cheats_ui_panel's note: cheat.note's size */
#define CHEATS_TAG_MAX 40        /* its tag: "(GameShark button) (at game start)" and the NUL */
#define CHEATS_VALUE_MAX 48      /* its value: a variant's name (cheat_variant.name) or "4,294,967,295 matches" */
#define CHEATS_ASK_MAX 104       /* cheats_ui_ask's out: "Delete ", a 95-byte name, "?" and the NUL */
#define CHEATS_LINE_MAX 512      /* cheats_ui_line's out: the longer lead (37), a full dir (191), a 255-byte file name and ".txt": 487 and the NUL */

enum { CUS_LIST, CUS_ASK, CUS_VARIANT };
/* What the caller must do. TOGGLE: act.cheat to act.on (a cheat without
 * variants). VARIANT: act.cheat to act.on with variant act.var (on 0: Off
 * from the panel's choices; var is the variant it had, so it stays the saved one).
 * DELETE: act.cheat, a player's, after the confirm. FIND: open Find a code. */
enum { CUA_NONE, CUA_BACK, CUA_HOME, CUA_TOGGLE, CUA_VARIANT, CUA_DELETE, CUA_FIND };
/* cheats_ui_done's result. CONFIG: a config/ write failed (OUR-0203). CODES:
 * the player's file could not be written (OUR-0207). FULL: cheatstate_set
 * returned -1: the on/off table is full (512 cheats on across all games),
 * or the ROM file name can't be a line's name. */
enum { CUF_OK, CUF_CONFIG, CUF_CODES, CUF_FULL };
/* cheats_ui_line's kinds, in the order they win. */
enum { CUL_NONE, CUL_RED, CUL_BAD_LINE, CUL_SET_GS, CUL_RESET, CUL_STAYS, CUL_ADDED, CUL_PATH, CUL_EMPTY };

typedef struct {
	const cheat_list *list;  /* the game's cheats */
	const cheat_state *state; /* the caller's array, state[i] for list->c[i] */
	const char *file;        /* the ROM file name ("Mario Kart 64 (USA).z64") */
	const char *codes_dir;   /* where the player's file is, "/" at the end; NULL: "sd:/wiiu/our64/cheats/" */
	int paused;              /* opened in a game (pause menu, This Game's Settings): Find a new code... is there */
	int search_open;         /* a Find a code search is open (paused only) */
	uint32_t matches;        /* its count, for Find a new code...'s value */
	int gs_set;              /* a connected controller has a GameShark button in the mapping in use */
	int resumes;             /* from Our ROMs, for a game that will resume from its autosave */
	int row;                 /* the row last used for this game this session, -1 none */
} cheats_ui_from;

typedef struct { int cheat, on, var; } cheats_ui_act;

typedef struct {
	const cheat_list *list;
	const cheat_state *state; /* the caller's array: the ring follows it */
	int cheat;               /* the cheat whose choices these are, -1 none */
	int count;               /* rows: Off, then map's choices (at most CHEATS_VARIANTS_MAX); 0 none */
	int map[CHEATS_VARIANTS_MAX]; /* row r > 0 is variant map[r - 1] (cheats_ui_choices) */
	int row;                 /* the focused choice in CUS_VARIANT; on the list, the saved one (else the first) */
	int top;                 /* the first in view (CHEATS_CHOICES_SHOWN at most) */
} variant_ui;

typedef struct {
	const cheat_list *list;
	const cheat_state *state;
	char file[256];
	char dir[192];
	int paused, search_open, gs_set, resumes;
	uint32_t matches;
	int screen;              /* CUS_ */
	int row, top;
	int touched;             /* cheats_ui_hit's target a touch began on, -1 none */
	int focus;               /* the confirm: 0 Cancel (where it opens), 1 Delete */
	int refused;             /* A that does nothing (a bad line, an empty list), counted: the row may flash it */
	cheats_ui_act act;       /* the last action's cheat and what it asks */
	int act_kind;            /* CUA_ waiting for cheats_ui_done, CUA_NONE */
	int was_on, was_var;     /* that cheat before the action */
	int fail;                /* CUF_ of the red line, CUF_OK none */
	int said;                /* CUL_RESET, CUL_STAYS or CUL_ADDED: a line an action made, CUL_NONE;
	                          * it and fail are the selected row's: any change of row clears both */
	variant_ui pick;         /* the panel's choices, the selected row's */
} cheats_ui;

void cheats_ui_open(cheats_ui *c, const cheats_ui_from *f);
/* The list was read again (after Delete, or a change on the SD card): the
 * page shows it with select_row selected (the last row when past it), the
 * red line and any action's line gone. */
void cheats_ui_refresh(cheats_ui *c, const cheat_list *list, const cheat_state *state, int select_row);
/* Make a code saved a cheat at row: refresh, that row selected, "Added to your codes". */
void cheats_ui_added(cheats_ui *c, const cheat_list *list, const cheat_state *state, int row);
/* What the caller learns while the page is up (a controller connected, a
 * search step): gs_set, search_open (kept only when paused) and its matches. */
void cheats_ui_status(cheats_ui *c, int gs_set, int search_open, uint32_t matches);
int  cheats_ui_rows(const cheats_ui *c);
int  cheats_ui_find_row(const cheats_ui *c);   /* Find a new code...'s row, -1 when not paused */
/* target: for touches, cheats_ui_hit at the touch, -1 none. A tap selects; a
 * tap on the selected row is A (on release, on the same row). */
int  cheats_ui_event(cheats_ui *c, int event, int target);
/* After CUA_TOGGLE, CUA_VARIANT or CUA_DELETE: fail CUF_; before any refresh. */
void cheats_ui_done(cheats_ui *c, int fail);

/* ---- words ---- */
#define CHEATS_WARNING "Warning: Cheats can crash the game or corrupt its saves"
const char *cheats_ui_warning(void);     /* the line beside the headline, in every state */
/* Row row: its name ("No Damage: Player 1", "Find a new code..."), its tag
 * ("(GameShark button)", "(at game start)", "" none) and its value at the
 * right ("On", "Off", "5 Laps", "2,314 matches", ""). Any out may be NULL;
 * CHEATS_NAME_MAX, CHEATS_TAG_MAX and CHEATS_VALUE_MAX bytes hold them whole. */
void cheats_ui_row(const cheats_ui *c, int row, char *name, unsigned name_size, char *tag, unsigned tag_size,
                   char *value, unsigned value_size);
/* The line for the selected row: its CUL_ kind (CUL_RED is
 * drawn red), its words in out ("" for CUL_NONE). wrap_at: for the path
 * lines (CUL_PATH, CUL_EMPTY), the byte where the path starts, where drawing
 * breaks the line when it is too long, so the file name is never cut (R35);
 * 0 for the others. wrap_at may be NULL. */
int  cheats_ui_line(const cheats_ui *c, char *out, unsigned size, int *wrap_at);
/* The panel's words for the selected row, in every state: title its full
 * name ("Find a new code..."; "" on an empty list), note the cheat's note
 * (its cd line, "" none), line and *line_kind cheats_ui_line's.
 * wrap_at: as cheats_ui_line's, where the path starts in line (CUL_PATH,
 * CUL_EMPTY), so the panel breaks the line there and never cuts the file name
 * (R35); 0 for the others. Any out may be NULL; CHEATS_NAME_MAX,
 * CHEATS_NOTE_MAX and CHEATS_LINE_MAX bytes hold them whole. */
void cheats_ui_panel(const cheats_ui *c, char *title, unsigned title_size, char *note, unsigned note_size,
                     char *line, unsigned line_size, int *line_kind, int *wrap_at);
/* "2,314 matches", "1 match", "No matches". */
void cheats_ui_matches(char *out, unsigned size, uint32_t matches);
/* The confirm's question, "Delete Moon Jump?" (CHEATS_ASK_MAX bytes hold it); its buttons are Cancel and "Delete". */
void cheats_ui_ask(const cheats_ui *c, char *out, unsigned size);
#define CHEATS_DELETE_BUTTON "Delete"

/* ---- layout, on the 854x480 canvas (layout B) ----
 * List rows x 40, 450 wide, 44 high, 4 px apart, CHEATS_SHOWN from y 80 (the
 * last ends at y 412, the legend's bar); its scroll bar x 498, 6 wide, y 80-412;
 * the panel x 516, y 80, 298 by 332; its choices x 532, 266 wide, 40 high,
 * 6 px apart, the last ending at y 398. Find a code's pages use the list's. */
void cheats_ui_row_rect(int shown, int r[4]);  /* the shown-th list row on screen */
void cheats_ui_scrollbar_rect(int r[4]);     /* the list's scroll bar: x 498, 6 wide, y 80-412 */
void cheats_ui_panel_rect(int r[4]);
/* The shown-th choice row in view when count_shown (1 to CHEATS_CHOICES_SHOWN) are. */
void cheats_ui_choice_rect(int shown, int count_shown, int r[4]);
/* The list's row; CHEATS_HIT_CHOICE + k for the panel's choice row k while
 * the selected row's choices are shown; the confirm's button; -1. */
int  cheats_ui_hit(const cheats_ui *c, int x, int y);
int  cheats_ui_legend(const cheats_ui *c, int type, pause_key *keys, int max);

/* ---- a cheat's choices ----
 * The choices the page shows for cheat (l->c[cheat]): map gets their indices
 * into its variants (0-based from var0), in list order, at most max; returns
 * their count. A variant named "Off" (spaces at either end ignored, any case)
 * is left out, since the panel's choices have their own Off, unless that would leave none.
 * map NULL: the count only. 0 for a cheat without variants or not in l. */
int  cheats_ui_choices(const cheat_list *l, int cheat, int *map, int max);
/* A cheat whose choices shown are exactly one, named "On" (as above): that
 * variant's index; else -1. Such a cheat is a plain cheat on the page: it
 * reads On only when on with this variant (else Off), A switches it with
 * CUA_VARIANT (on = !(on with this variant), var = this index), and it has no
 * choices in the panel. */
int  cheats_ui_plain_var(const cheat_list *l, int cheat);

/* ---- the panel's choices (c->pick) ---- */
const char *variant_name(const variant_ui *v, int row);  /* "Off", "5 Laps" */
int  variant_ring(const variant_ui *v, int row);         /* 1: the filled ring */

/* ==== Find a code, Matches, Make a code (screens find-code, matches,
 * make-code; build rules R58-R84) ====
 *
 * One find_ui holds the three pages (f->screen FS_). Like the Cheats page it
 * owns no memory and no search: the caller keeps the csearch (cheatsearch.h)
 * and tells the page what to show with a find_search (find_ui_open,
 * find_ui_status); the page returns an action (FUA_) the caller carries out,
 * then reports back with find_ui_status (the search changed) or find_ui_done
 * (it failed). The caller lists the matches once per step (csearch_list scans
 * the RAM), and again on FUA_MATCHES (the values now may have changed since
 * the step: the game ran) and after FUA_SET.
 *
 * The caller's side of each action:
 * - FUA_TYPE: run the Wii U keyboard on find_ui_prefill's text, then
 *   find_ui_typed(f, text) on OK, find_ui_typed(f, NULL) on Cancel or B. It
 *   returns the next action: FUA_TYPE again when the text was refused (the
 *   panel's line says why, "Small numbers: 0-255" or "Can't use that
 *   name": open the keyboard again on the text typed, R11), FUA_START,
 *   FUA_STEP or FUA_SET, or FUA_NONE (closed: Cancel, an empty text, or Make a
 *   code's Value or Name set on the page).
 * - FUA_START: csearch_init if needed, csearch_start(act.wide, act.known,
 *   act.value), then find_ui_status; csearch_init failing:
 *   find_ui_done(f, CUF_MEMORY) ("Not enough memory to search", a spec
 *   addition: the page stays as before a search).
 * - FUA_STEP: csearch_step(act.how, act.value), list, find_ui_status: the
 *   count blinks once (R60), also when it stays the same.
 * - FUA_UNDO: csearch_undo, list, find_ui_status. FUA_START_OVER: drop the
 *   search (csearch_free), find_ui_status with started 0: the rows before a
 *   search, Size selected (R68).
 * - FUA_SET: csearch_set(act.addr, act.value), list, find_ui_status: the row
 *   reads "99 (was 3)" and the line "Set: resume to see it" (R74).
 * - FUA_SAVE: cheats_user_append(file, act.name, act.line); failed:
 *   find_ui_done(f, CUF_CODES), the page stays with its values and the red
 *   OUR-0207 line (R84); worked: find_ui_done(f, CUF_OK), read the list again,
 *   turn the new cheat On, open Cheats and cheats_ui_added on its row (R79).
 *   A second A on Save code before find_ui_done does nothing (R81).
 * - FUA_RESUME: as the pause menu's Resume; the search stays open.
 *   FUA_BACK: Cheats with Find a new code... selected. FUA_HOME: as HOME on
 *   Cheats (the page keeps its state: Make a code's values are not asked
 *   about). FUA_MATCHES: list again, find_ui_status.
 *
 * Kept for the session by the caller, passed back on open: Size (f->size,
 * Small at a session's first search, R59) and the row last used during a
 * search (f->used, R66): the last row A acted on (a step, It is now...,
 * Undo, Show matches, Start over), never Resume or B, so after Resume the
 * page reopens on the round's step, in view; a start sets It is now.... Pass
 * f->used as find_ui_from.used. Before a search the page opens on
 * Size. The Start over question names the count, except at 0 and while
 * every place matches ("Start over?").
 *
 * Layout B, as Cheats: the rows at the left, the panel at the right
 * (find_ui_panel) holding, top to bottom, Find a code's count and its line.
 * Words: the count (find_ui_count): "2,314 matches", "1 match"
 * (cheats_ui_matches, the number Cheats shows too, R61); "Every place
 * matches: change the value in the game, then come back" while
 * find_search.every (R64); at 0 the hint by csearch_hint (R65). One line
 * (find_ui_line); like the Cheats page's, a line belongs to the selected row
 * and goes when the selection moves or at the next A.
 *
 * Number entry (find_ui_number): digits only, spaces at either end ignored,
 * leading zeros fine; no sign, no space inside, nothing but 0-9. A number
 * over the limit (255 Small, 65535 Large: Size before a search, the search's
 * wide during it) or any other character is refused with the limit's line
 * (FIND_SMALL_LINE, FIND_LARGE_LINE). An empty text changes nothing (R12).
 *
 * Matches: a match's two items Set it now and Make a code are a two-row
 * list in the list's place (FS_ITEMS, opening on Set it now), the panel's
 * line naming the match ("80123456: 12 (was 13)"); B closes it with the same
 * match selected (R72). Addresses read as 8 hex digits in KSEG0
 * (0x80000000 | addr, as GameShark codes write them).
 *
 * Make a code: opens on Value (the match's value now), Name the next free
 * "New code N" in the player's file (cheats_user_next_name on the list
 * passed to find_ui_open), Runs Always every time (R76). OK on an empty Name
 * keeps the name shown (R78); a name cheats_user_append refuses (starts with
 * // or #, reads as a code line, over 95 bytes) is refused with "Can't use
 * that name" (a spec addition). B asks "Discard changes?" only when Value,
 * Name or Runs differs from what the page opened with (R83).
 *
 * Lists scroll CHEATS_SHOWN rows in view (cheats_ui_row_rect's places; Find
 * a code's 9 rows by 2) and wrap, as Cheats'. The legend has no D-pad entry:
 * Wii U Menu, Back, and OK where A acts. The two confirms (Start over,
 * Discard changes) are the Delete confirm's: pause.h's keys and places,
 * exit_ask_legend's legend without its D-pad entry, Cancel focused, a tap
 * selects a button and a tap on the selected one acts (R4, R10). */
#define FIND_MATCHES_MAX 50     /* Show matches opens at 1 to 50 (R62) */
#define FIND_COUNT_MAX 80       /* find_ui_count's out: the R64 line is 66 bytes */
#define FIND_LINE_MAX 112       /* find_ui_line's out: the OUR-0207 line is 66 bytes */
#define FIND_ASK_MAX 64         /* "Start over? The 4,294,967,295 matches are dropped" */
#define FIND_NUMBER_MAX 12      /* a number as text ("65535"); find_ui_prefill's out is CHEATS_NAME_MAX */
#define FIND_TEXT_MAX 24        /* a match's row text, "65535 (was 65535)", and its address, "80123456" */
#define FIND_VALUE_MAX CHEATS_NAME_MAX /* a row's value: Make a code's Name, up to 95 bytes */
#define FIND_SMALL_LINE "Small numbers: 0-255"
#define FIND_LARGE_LINE "Large numbers: 0-65535"
#define FIND_START_OVER_BUTTON "Start over"
#define FIND_DISCARD_BUTTON "Discard"
#define FIND_BLINK_FRAMES 16    /* the count's blink, in drawn frames */

enum { FS_FIND, FS_ASK, FS_MATCHES, FS_ITEMS, FS_MAKE, FS_DISCARD };
/* Find a code's rows: before a search, and during one. */
enum { FR_SIZE, FR_KNOWN, FR_UNKNOWN, FR_BEFORE };
enum { FR_NOW, FR_UP, FR_DOWN, FR_CHANGED, FR_SAME, FR_UNDO, FR_SHOW, FR_OVER, FR_RESUME, FR_DURING };
enum { IR_SET, IR_MAKE, IR_ROWS };                 /* a match's two items */
enum { MR_VALUE, MR_NAME, MR_RUNS, MR_SAVE, MR_ROWS }; /* Make a code's rows */
/* What the keyboard is for (f->typing). */
enum { FT_NONE, FT_START, FT_NOW, FT_SET, FT_VALUE, FT_NAME };
/* What the caller must do (see above). */
enum { FUA_NONE, FUA_BACK, FUA_HOME, FUA_RESUME, FUA_TYPE, FUA_START, FUA_STEP, FUA_UNDO, FUA_START_OVER,
       FUA_MATCHES, FUA_SET, FUA_SAVE };
/* find_ui_done's failure: CUF_CODES (OUR-0207, Save code) or this (csearch_init failed, FUA_START). */
#define CUF_MEMORY (CUF_FULL + 1)
/* find_ui_line's kinds. RED is drawn red. */
enum { FUL_NONE, FUL_RED, FUL_REFUSED, FUL_MEMORY, FUL_NARROW, FUL_SET, FUL_MATCH, FUL_KEYBOARD };

/* One match: {addr, now, was}, addr in RDRAM. csearch_list gives three
 * arrays; the glue copies them into these. */
typedef struct { uint32_t addr, now, was; } find_match;
/* The search as the caller has it (csearch's fields). every: no step yet in a
 * search started without a value, so every place still matches: the caller
 * passes csearch_every(s) (also true after Undo back to the start). match:
 * the list when 1 <= count <= FIND_MATCHES_MAX (nmatch rows, by address), else
 * nmatch 0; copied by the page. */
typedef struct {
	int started, wide, known, can_undo, every;
	int hint;                /* csearch_hint, read when count is 0 */
	uint32_t count;
	int nmatch;
	const find_match *match;
} find_search;

typedef struct {
	const cheat_list *list;  /* the game's cheats: Make a code's next free "New code N" */
	int size;                /* Size kept for the session: 0 Small numbers, 1 Large */
	int used;                /* the row last used during a search this session (f->used), -1 none */
	const find_search *search; /* NULL: none */
} find_ui_from;

typedef struct {
	int how;                 /* FUA_STEP: CS_ */
	int known, wide;         /* FUA_START */
	uint32_t value;          /* FUA_START (known), FUA_STEP (CS_NOW), FUA_SET */
	uint32_t addr;           /* FUA_SET */
	char name[CHEATS_NAME_MAX]; /* FUA_SAVE: the name line, trimmed */
	char line[16];           /* FUA_SAVE: cheats_code_line's "80123456 000C" */
} find_ui_act;

typedef struct {
	const cheat_list *list;
	int screen;              /* FS_ */
	int size;                /* Size: 0 Small, 1 Large; the caller keeps it for the session */
	int row, top;            /* Find a code's selection */
	int used;                /* the row last used during a search: the last row A acted on (R66) */
	int mrow, mtop;          /* Matches' */
	int irow;                /* the match's two items' */
	int krow;                /* Make a code's */
	int touched, focus;      /* a touch begun on this screen's row or button; a confirm's button, 0 Cancel */
	/* the search, as last told */
	int started, wide, known, can_undo, every, hint, nmatch;
	uint32_t count;
	find_match match[FIND_MATCHES_MAX];
	int blink;               /* frames of the count's blink left (find_ui_blink) */
	/* Make a code */
	uint32_t addr, value, value0;
	char name[CHEATS_NAME_MAX], name0[CHEATS_NAME_MAX];
	int runs;                /* 0 Always, 1 While the GameShark button is held */
	int typing;              /* FT_ the keyboard is open for, FT_NONE */
	int act_kind;            /* FUA_ waiting for the caller, FUA_NONE */
	find_ui_act act;
	int fail;                /* CUF_CODES or CUF_MEMORY: the line's, CUF_OK none */
	const char *refusal;     /* the line of a refused text, NULL none */
	char typed[CHEATS_NAME_MAX]; /* that text, which find_ui_prefill gives while the refusal stands */
	int said;                /* FUL_SET after a set, FUL_NONE */
	int refused;             /* A that does nothing (a dimmed row), counted */
} find_ui;

void find_ui_open(find_ui *f, const find_ui_from *from);
/* The search changed. Call it after the FUA_ action that changed it
 * (FUA_START, STEP, UNDO, START_OVER, MATCHES, SET), so each status answers
 * one action (a status after FUA_STEP blinks the count). A start selects It
 * is now..., an end Size (R68). The selected match stays selected by its
 * address; when it went, a match's open items close (Matches, the nearest
 * row), and when no list is left Matches goes back to Find a code on Show
 * matches. */
void find_ui_status(find_ui *f, const find_search *s);
/* After FUA_START (CUF_MEMORY) or FUA_SAVE (CUF_OK, CUF_CODES). */
void find_ui_done(find_ui *f, int fail);
/* target: find_ui_hit at the touch, -1 none. A tap selects; a tap on the selected row is A. */
int  find_ui_event(find_ui *f, int event, int target);
/* The keyboard's text after FUA_TYPE (NULL: Cancel or B). */
int  find_ui_typed(find_ui *f, const char *text);
/* Save code's name refused by the file (cheats_wiiu_append -2, after
 * find_ui_done): Name selected, "Can't use that name" on the line and FUA_TYPE,
 * the keyboard to open again on the name (R11), as a refused name typed. */
int  find_ui_name_refused(find_ui *f);
/* After FUA_TYPE, the keyboard could not be shown: nothing typed, the line
 * "Couldn't open the keyboard." (Rename's) until the next A or move. */
void find_ui_keyboard_failed(find_ui *f);
/* The text the keyboard opens with: "" to start or for It is now..., the
 * match's value now for Set it now (R73), Make a code's Value or Name; after
 * a refusal, the text refused (R11), which can be long or not a number.
 * out: always CHEATS_NAME_MAX bytes. */
void find_ui_prefill(const find_ui *f, char *out, unsigned size);
/* Each drawn frame: 1 while the count is drawn blinked (dimmed), counting down. */
int  find_ui_blink(find_ui *f);

/* ---- words ---- */
const char *find_ui_headline(const find_ui *f);         /* "FIND A CODE", "MATCHES", "MAKE A CODE" */
int  find_ui_rows(const find_ui *f);                    /* the list's rows on this screen (a confirm: its page's) */
/* Row row of the list on this screen (a confirm: its page's): its name and its
 * value at the right ("Small numbers 0-255", "12", "New code 1", "Always").
 * Returns 1 when the row is dimmed (A does nothing). Outs may be NULL. */
int  find_ui_row(const find_ui *f, int row, char *name, unsigned name_size, char *value, unsigned value_size);
/* Matches' row i: "12 (was 13)" and its address "80123456" (FIND_TEXT_MAX each). */
void find_ui_match(const find_ui *f, int i, char *text, unsigned text_size, char *addr, unsigned addr_size);
/* Find a code's count, the panel's first words; 0 (out "") before a search. */
int  find_ui_count(const find_ui *f, char *out, unsigned size);
int  find_ui_line(const find_ui *f, char *out, unsigned size);   /* FUL_ */
/* The panel's words, top to bottom: count, Find a code's count (find_ui_count's:
 * the count, the every line or the no-match hint; "" before a search and on
 * Matches and Make a code), then line, find_ui_line's; returns its FUL_. Outs
 * may be NULL; FIND_COUNT_MAX and FIND_LINE_MAX bytes hold them whole. */
int  find_ui_panel(const find_ui *f, char *count, unsigned count_size, char *line, unsigned line_size);
/* A confirm's question and its right button ("Start over", "Discard"). */
void find_ui_ask(const find_ui *f, char *out, unsigned size);
const char *find_ui_ask_button(const find_ui *f);
/* 1: a number within limit in *value; 0: empty (nothing changes); -1: refused. */
int  find_ui_number(const char *text, uint32_t limit, uint32_t *value);

/* ---- layout ---- */
int  find_ui_hit(const find_ui *f, int x, int y);      /* the row on this screen, a confirm's button; -1 */
int  find_ui_legend(const find_ui *f, int type, pause_key *keys, int max);

#ifdef __cplusplus
}
#endif
#endif
