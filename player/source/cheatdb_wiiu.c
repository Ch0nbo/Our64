/* The bundled cheat list: mupen64plus's mupencheat.txt (third_party/mupencheat,
 * GPL-2.0-or-later), built in as text and NUL-terminated. Read it as
 *   extern const char our64_cheatdb[], our64_cheatdb_end[];
 * our64_cheatdb_end - our64_cheatdb is the file's size plus the NUL.
 * OUR64_CHEATDB is the file's absolute path (player/Makefile). */
__asm__(".section .rodata\n.balign 4\n.global our64_cheatdb\nour64_cheatdb:\n.incbin \"" OUR64_CHEATDB
        "\"\n.byte 0\n.global our64_cheatdb_end\nour64_cheatdb_end:\n.previous\n");
