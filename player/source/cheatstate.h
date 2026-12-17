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
 * - two cheats of one name in the list both take the entry (a list from
 *   cheats.c has none: it numbers repeated names);
 * - an entry no cheat takes (a name not in the list, an index outside the
 *   variants) is left out of the result and of cheatstate_count_on, but stays
 *   held and written: it comes back when a codes file that was briefly broken
 *   or being edited reads right again. Our64 removes a cheat's entry itself
 *   (cheatstate_set(file, name, 0, -1)) when the player deletes that cheat.
 * A cheat's entry, for cheatstate_set, is its name alone or its name, "="
 * and digits, whatever the list holds. So a plain cheat "Level=2" and a cheat
 * "Level" in one game share one entry: "Level=2" on, then "Level" on, leaves
 * only "Level". Only the player's file can do that: the bundled list has no
 * name ending in "=" and digits.
 * Limits, totals across all games: CHEATSTATE_GAMES lines and
 * CHEATSTATE_ENTRIES entries (gameopt keeps 512 games too; 512 games with
 * one cheat on each fill the entries as well). Reading, a line
 * past the games limit, an entry past the entries limit, an entry of
 * CHEATSTATE_ENTRY_MAX bytes or more, and one whose name (the part before a
 * trailing "=" and digits) is over 95 bytes are dropped: no cheat could take
 * them, and cheatstate_set could not turn them off.
 * Plain C: tests/ runs it. */
#ifndef OUR64_CHEATSTATE_H
#define OUR64_CHEATSTATE_H
#include "cheats.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { CHEATSTATE_GAMES = 512, CHEATSTATE_ENTRIES = 512, CHEATSTATE_ENTRY_MAX = 112 };

void cheatstate_parse(const char *text);              /* replaces what is held */
int  cheatstate_text(char *out, unsigned size);       /* the file's text; its length (out NULL: only that) */
/* out[i] for l->c[i]: every cheat Off ({0, 0}) unless the game's entries
 * turn it on (var: the variant index, 0 for a cheat without variants). */
void cheatstate_get(const char *file, const cheat_list *l, cheat_state *out);
/* on: the cheat's entry is written (name, or name=var when var >= 0; var < 0:
 * no variant), replacing its old entry in place, the others keeping their
 * order; off: its entry is removed, and the game's line with the last one.
 * 0; -1 when no room is left (the game is new and the games are full, or the
 * entry is new and the entries are full) or file can't be a line's name; -2 refused,
 * nothing changed: a name empty, over 95 bytes, with a tab, "\r" or "\n",
 * or with a space at either end (the file's lines are read trimmed). */
int  cheatstate_set(const char *file, const char *name, int on, int var);
/* The list's cheats cheatstate_get turns on; 0 with l NULL. Used by the
 * tests only: the player counts its own on/off array (cheats_wiiu.c
 * count_on, which also counts an On cheat with a bad line). */
int  cheatstate_count_on(const char *file, const cheat_list *l);
int  cheatstate_renamed(const char *from, const char *to); /* as gameopt_renamed: the line follows; 1 when it moved */
/* The player deleted before->c[deleted] (one of their own) and after is the
 * game's list read again: before's cheats past it sit one row up, and a later
 * one's shown name may have changed (" (3)" now " (2)", "X (2)" now "X").
 * s: on/off for before (s[i] for before->c[i]). The entries follow: the
 * deleted cheat's goes, as does a cheat's whose name changed; then each such
 * cheat that was on is written under its new name with its variant. All go
 * before any is written, so a name moving onto one that went (the deleted
 * cheat's) takes it, and there is always room: no more are written than
 * went. Other entries, the game's held ones and other games' stay. 1 when an
 * entry changed (write the file); 0 none, or deleted not a row of before. */
int  cheatstate_deleted(const char *file, const cheat_list *before, const cheat_state *s, int deleted, const cheat_list *after);

#ifdef __cplusplus
}
#endif
#endif
