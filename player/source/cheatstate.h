/* Our64 player: which cheats are on, per game (2026-12-16). Kept in
 * config/cheats.txt, one game a line, by ROM file name as game-options.txt
 * is, then the cheats that are on, tabs between:
 *   <file name><TAB>Infinite Lives<TAB>Laps Of Race=2
 * Only cheats that are on are written; a game with none on has no line. A
 * cheat with variants is written name=<index> (its chosen variant, counted
 * from 0 in the list's order); a cheat without variants as its bare name.
 * Cheats are kept by name, so a list that changes keeps what still matches.
 * Reading an entry back against the game's list (cheatstate_get):
 * - a cheat without variants whose name is the whole entry takes it (a plain
 *   cheat named "Level=2" works);
 * - otherwise, when the entry ends in "=" and digits only, the part before
 *   that last "=" is matched against cheats with variants and the digits are
 *   the index ("Speed=Max=1": "Speed=Max", variant 1). An index outside
 *   0..nvars-1 leaves the cheat Off, as does a cheat with variants written
 *   without an index;
 * - two cheats of one name in the list both take the entry (the bundled list
 *   rarely repeats a name in one game);
 * - an entry no cheat takes is dropped silently from the result (it stays
 *   held, and written, until the player changes that game's cheats).
 * A cheat's entry, for cheatstate_set, is its name alone or its name, "="
 * and digits; so a variant cheat "X" and a plain cheat "X=2" in one game
 * share one entry (a list never seen to have both).
 * Plain C: tests/ runs it. */
#ifndef OUR64_CHEATSTATE_H
#define OUR64_CHEATSTATE_H
#include "cheats.h"
#ifdef __cplusplus
extern "C" {
#endif

void cheatstate_parse(const char *text);              /* replaces what is held */
int  cheatstate_text(char *out, unsigned size);       /* the file's text; its length (out NULL: only that) */
/* out[i] for l->c[i]: every cheat Off ({0, 0}) unless the game's entries
 * turn it on (var: the variant index, 0 for a cheat without variants). */
void cheatstate_get(const char *file, const cheat_list *l, cheat_state *out);
/* on: the cheat's entry is written (name, or name=var when var >= 0; var < 0:
 * no variant), replacing its old entry in place, the others keeping their
 * order; off: its entry is removed, and the game's line with the last one.
 * 0; -1 when no room is left (or file can't be a line's name); -2 refused,
 * nothing changed: a name empty, over 95 bytes, or with a tab, "\r" or "\n". */
int  cheatstate_set(const char *file, const char *name, int on, int var);
int  cheatstate_count_on(const char *file);           /* entries held for the game ("Cheats (2 on)") */
int  cheatstate_renamed(const char *from, const char *to); /* as gameopt_renamed: the line follows; 1 when it moved */

#ifdef __cplusplus
}
#endif
#endif
