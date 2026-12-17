/* Our64 player: per-game options (This Game's Settings: X on a game in Our ROMs, or
 * the pause menu; 2026-11-11). Kept in config/game-options.txt, one game a
 * line, by ROM file name as favorites are, then what is set for it, tabs
 * between:
 *   <file name><TAB>720p<TAB>mode=2<TAB>shape=1<TAB>speed=1
 * Only what the player set is written; a game with nothing set has no line.
 * native: the game draws at its own resolution, most often 320x240 (GLideN64's
 * native resolution factor; 2026-11-13: Automobili Lamborghini's letters and
 * F-1 World Grand Prix's menu line are right with it, as on the N64), and the
 * picture is enlarged after. 720p: the game draws at 720 lines, 480p at 480.
 * Without one of the three (2026-11-22) the game follows Settings > Games >
 * Resolution (480p unless the player picked another); an Our64 from before
 * wrote no "480p", so its games follow it too, and those with 720p or native
 * keep it. 720p is never chosen
 * for the player: 5 of 16 games tested held their speed with it
 * (results/res720-2026-11-11, light-2026-11-11). mode, shape, speed: this
 * game's own Screen mode (MODE_), Shape (PICTURE_) and Speed display (0 off,
 * 1 on) in place of Settings > Picture's; left out, Settings' apply.
 * shape=2 (GAMEOPT_SHAPE_CHEAT, 2026-12-17): the game's widescreen cheat, for a
 * game that has one (cheats_wide); Settings > Picture never offers it.
 * shapekept: the game's Shape from before the cheat was turned on in Cheats
 * (-1 Default, 0, 1), put back when it is turned off there.
 * fixes: the game code of the game whose fixes this ROM gets (This Game's Settings >
 * Fixes, fixes.h, 2026-11-13), or none for the ROM's own header alone; left
 * out, Auto (fixes.h).
 * Plain C: tests/ runs it. */
#ifndef OUR64_GAMEOPT_H
#define OUR64_GAMEOPT_H
#ifdef __cplusplus
extern "C" {
#endif

enum { GAMEOPT_DEFAULT = 0, GAMEOPT_NATIVE = 240 }; /* gameopt_lines: Settings' applies; the game's own resolution */
enum { GAMEOPT_MODE, GAMEOPT_SHAPE, GAMEOPT_SPEED, GAMEOPT_FILTER, GAMEOPT_PICTURE_KEYS };
enum { GAMEOPT_SHAPE_CHEAT = 2 }; /* a game's own Shape after PICTURE_43 and PICTURE_WIDE: its widescreen cheat */

void gameopt_parse(const char *text);                 /* replaces what is held */
int  gameopt_read(const char *path);                  /* games with options, 0 without a file */
int  gameopt_text(char *out, unsigned size);          /* the file's text; its length (out NULL: only that) */
int  gameopt_lines(const char *file);                 /* the game's own: 480, 720, GAMEOPT_NATIVE; GAMEOPT_DEFAULT: none */
int  gameopt_set_lines(const char *file, int lines);  /* GAMEOPT_DEFAULT clears it; 0, or -1 when no room is left */
/* What the game draws at: its own, else fallback (Settings > Games >
 * Resolution: 480, 720 or GAMEOPT_NATIVE; anything else is 480). */
int  gameopt_draw_lines(const char *file, int fallback);
int  gameopt_norm_lines(int lines);                   /* 480, 720 or GAMEOPT_NATIVE: anything else is 480 */
int  gameopt_picture(const char *file, int key);      /* the game's own value, -1: Settings' applies */
int  gameopt_set_picture(const char *file, int key, int value); /* value -1 clears it; 0, or -1 when no room is left */
int  gameopt_shape_kept(const char *file);            /* the Shape kept: -1 Default, 0, 1; -2 none kept */
int  gameopt_set_shape_kept(const char *file, int value); /* -2 (or anything outside -1..1) clears it; 0, or -1 when no room is left */
/* A Shape change on a game with a widescreen cheat, which is on exactly when
 * the Shape is GAMEOPT_SHAPE_CHEAT: the new Shape, and *kept updated. to
 * GAMEOPT_SHAPE_CHEAT (on) keeps shape in *kept (Default when it is not 0 or
 * 1; on already, both stay); GAMEOPT_SHAPE_KEPT (Off in Cheats) puts *kept
 * back (Default when none is kept; a shape that is not the cheat's stays);
 * any other to (-1 Default, 0, 1: picked on the Picture page) is the Shape.
 * Both of those clear *kept. Plain: the caller stores what it returns. */
enum { GAMEOPT_SHAPE_KEPT = -3 };
int  gameopt_shape_next(int shape, int *kept, int to);
/* The game's own Shape as drawn: PICTURE_43 0, PICTURE_WIDE 1, -1 Settings'
 * applies. GAMEOPT_SHAPE_CHEAT is 16:9 for a game with its widescreen cheat
 * (wide_cheat), Default for one without (the page shows it as Default). */
int  gameopt_shape_drawn(const char *file, int wide_cheat);
const char *gameopt_fixes(const char *file);          /* the game code picked in Fixes, "none", or NULL: Auto */
int  gameopt_set_fixes(const char *file, const char *code); /* code NULL clears it; 0, or -1 when no room is left */
int  gameopt_renamed(const char *from, const char *to); /* the ROM file was renamed (or replaced by a zip of its name): its line follows; 1 when it moved */

#ifdef __cplusplus
}
#endif
#endif
