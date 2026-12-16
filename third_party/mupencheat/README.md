# mupencheat.txt, vendored for Our64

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
