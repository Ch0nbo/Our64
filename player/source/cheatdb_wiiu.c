/* The bundled cheat list: mupen64plus's mupencheat.txt (third_party/mupencheat,
 * GPL-2.0-or-later), built in as text and NUL-terminated. Read it as
 *   extern const char our64_cheatdb[], our64_cheatdb_end[];
 * our64_cheatdb_end - our64_cheatdb is the file's size plus the NUL.
 * Our64's own list, our64cheat.txt (same folder and format, codes from
 * Project64's enhancement files, GPL-2.0), the same way as
 *   extern const char our64_owncheats[], our64_owncheats_end[];
 * OUR64_CHEATDB and OUR64_OWNCHEATS are the files' absolute paths (player/Makefile). */
__asm__(".section .rodata\n.balign 4\n.global our64_cheatdb\nour64_cheatdb:\n.incbin \"" OUR64_CHEATDB
        "\"\n.byte 0\n.global our64_cheatdb_end\nour64_cheatdb_end:\n.previous\n");
__asm__(".section .rodata\n.balign 4\n.global our64_owncheats\nour64_owncheats:\n.incbin \"" OUR64_OWNCHEATS
        "\"\n.byte 0\n.global our64_owncheats_end\nour64_owncheats_end:\n.previous\n");
