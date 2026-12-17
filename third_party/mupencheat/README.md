# mupencheat.txt and our64cheat.txt, for Our64

`mupencheat.txt` is mupen64plus's cheat list (GameShark codes by game), unchanged from
mupen64plus 2.6.0 (`/usr/share/mupen64plus/mupencheat.txt` of Arch Linux's mupen64plus 2.6.0-1,
from https://github.com/mupen64plus/mupen64plus-core, `data/mupencheat.txt`), taken 2026-12-16.
Size 1,272,116 bytes, SHA-256
d3206c3f5cf57a8ebcc29729837fb9f5c1645a6c571e68aa08a178db2e950b36.

License: GPL-2.0-or-later. Its header reads "Copyright (C) 2008 Gent" with the GPL-2 notice, and
"Used and relicensed GPL with permission from Gent": the codes are Gent's Project64 1.7 cheat
database (Project64.cht, Official Beta Version 1.7.0.13), converted to mupen64plus's format.

Our64 builds it into the player as the bundled cheat list (`player/source/cheatdb_wiiu.c`,
symbols `our64_cheatdb` to `our64_cheatdb_end`, NUL-terminated).

To renew it: copy the file from a newer mupen64plus, and change the version, size and SHA-256
above.

## our64cheat.txt

`our64cheat.txt` is Our64's own cheat list, in mupencheat.txt's format: codes Our64 lists for a
game after mupencheat.txt's and before the player's own file. Our64 builds it into the player
beside mupencheat.txt (`player/source/cheatdb_wiiu.c`, symbols `our64_owncheats` to
`our64_owncheats_end`, NUL-terminated).

It holds "Widescreen 16:9" for 54 ROM versions: every 16:9 entry ("Widescreen", "16:9 Widescreen"
or "Widescreen (16:9)"; the 21:9 and ultra-wide ones left out) of Project64's enhancement files,
`Config/Enhancements/*.enh` of Project64 develop 0cb25d1130
(https://github.com/project64/project64), GPL-2.0. Each is one game block: the file's key and
name, the codes as they are, a `ws` line, and a note saying it is also in This Game's Settings >
Picture > Shape, plus the problem Project64's file notes for the entry, if any. Where the game's
own values were found on a PC (2026-12-16, from the ROM or a mupen64plus run), the block also has
`rs` lines in pairs: `rs D1AAAAAA YYYY` (the cheat's own value there) then `rs 81AAAAAA XXXX`
(the game's own value), so each restore write runs only where the cheat's own value is still
there. A block without them has its Off take effect after Reset game. The files name one author,
Darkludx, for four Ocarina of Time versions; the file's header lists the credits.

To renew it: copy `Config/Enhancements` from a newer Project64, take its 16:9 entries the same
way, change the commit above and in the header and README's License, and update the table of keys
and code counts in `tests/test_cheats.c` (`pj64[]`) and its count of 54; an entry whose codes
changed loses its `rs` lines until its values are found again (`pj64[]` holds their counts).

The file's header names the source and whether each entry is confirmed on a Wii U.
