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

It holds "Widescreen 16:9" for Mario Kart 64 (U), Star Fox 64 (U) V1.0 and V1.1, and Super
Mario 64 (U), each with a note to set Picture > Shape to 16:9. The codes come from Project64's
enhancement files (`Config/Enhancements/*.enh`, https://github.com/project64/project64), GPL-2.0:

- Mario Kart 64 (U) and Super Mario 64 (U): "16:9 Widescreen", by Will Fowler, Project64 PR
  #2459 (commit 59cdea9db9, 2025-02-21).
- Star Fox 64 (U) V1.0 and V1.1: "Widescreen", by icup321, Project64 commit 429ee3a647
  (2021-07-08).

The file's header names each code's source and whether it is confirmed on a Wii U.
