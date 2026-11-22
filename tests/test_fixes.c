/* Game options > Fixes' games (fixes.c): A to Z, each code unique and well formed, and the
 * header fixes are found by: the ROM's own, the picked game's, or Auto's guess for a hack.
 * Headers are made up here from a name, the CRCs and the game code (no ROM data). */
#include "fixes.h"
#include "covertitles.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static unsigned char g_h[64];

static const unsigned char *hdr(const char *name, uint32_t crc1, uint32_t crc2, const char *code)
{
	memset(g_h, 0, sizeof(g_h));
	g_h[0] = 0x80; g_h[1] = 0x37; g_h[2] = 0x12; g_h[3] = 0x40;
	for (int k = 0; k < 4; k++) {
		g_h[0x10 + k] = (unsigned char)(crc1 >> (24 - 8 * k));
		g_h[0x14 + k] = (unsigned char)(crc2 >> (24 - 8 * k));
	}
	memset(g_h + 0x20, ' ', 20);
	memcpy(g_h + 0x20, name, strlen(name));
	memcpy(g_h + 0x3B, code, 4);
	return g_h;
}

#define ID(a, b) ((uint16_t)((a) << 8 | (b)))

int main(void){
	const int n = fixes_count();
	assert(n > 0 && n <= 30); /* Auto, None plus these fit a choice page (CHOICES_MAX 32) */
	for (int i = 0; i < n; i++) {
		const fixes_game *g = fixes_at(i);
		assert(g && g->title[0] && strlen(g->name) <= 20 && (g->crc1 || g->crc2));
		assert(strlen(g->code) == 4 && g->code[0] == 'N' && g->code[3] == 'E');
		if (i) assert(strcasecmp(fixes_at(i - 1)->title, g->title) < 0); /* A to Z */
		assert(fixes_find(g->code) == i);
		assert(fixes_known_release(g->crc1, g->crc2)); /* the table's own headers are releases */
		/* and each keeps its own header under Auto */
		fixes_start(hdr(g->name, g->crc1, g->crc2, g->code), NULL);
		assert(fixes_now()->how == FIXES_OWN && fixes_now()->game == -1 && fixes_now()->crc1 == g->crc1);
	}
	assert(!fixes_at(-1) && !fixes_at(n) && fixes_find(NULL) == -1 && fixes_find("NXXE") == -1 && fixes_find(FIXES_NONE) == -1);
	const fixes_header *h = fixes_now();

	/* Picked: the game's whole header, CRCs too, even where gamedb lists the ROM's own. */
	fixes_start(hdr("REMIX EXTRA", 0x61751D6A, 0x771B9888, "NALE"), "NZLE");
	assert(h->how == FIXES_PICKED && h->game == fixes_find("NZLE"));
	assert(!memcmp(h->name, "THE LEGEND OF ZELDA ", 20) && strlen(h->name) == 20);
	assert(h->crc1 == 0x693BA2AE && h->crc2 == 0xB7F14E9F && h->cart_id == ID('Z', 'L') && h->country == 'E');
	assert(h->own_crc1 == 0x61751D6A && fixes_patch_crc1() == 0x693BA2AE && fixes_patch_crc2() == 0xB7F14E9F);
	assert(!strcmp(h->own_code, "NALE"));

	/* Auto, a known hack by name: GoldenEye X (a Perfect Dark mod, NX7E). mupen64plus.ini lists
	 * its CRCs (Perfect Dark's Paks), so the CRC-keyed fixes stay its own. */
	fixes_start(hdr("GoldenEye X", 0xBE0052C3, 0x2CA8CFB2, "NX7E"), NULL);
	assert(h->how == FIXES_KNOWN_HACK && h->game == fixes_find("NPDE"));
	assert(!memcmp(h->name, "Perfect Dark        ", 20) && h->cart_id == ID('P', 'D') && h->country == 'E');
	assert(h->crc1 == 0xBE0052C3 && h->crc2 == 0x2CA8CFB2 && !strcmp(h->own_code, "NX7E"));
	assert(fixes_patch_crc1() == 0xBE0052C3 && fixes_patch_crc2() == 0x2CA8CFB2);
	/* Goldfinger 64 (NGFE): GoldenEye 007's name and cart id; its own Rumble Pak and factor 1. */
	fixes_start(hdr("GOLDFINGER", 0xB2242748, 0xFFBD61DA, "NGFE"), NULL);
	assert(h->how == FIXES_KNOWN_HACK && h->game == fixes_find("NGEE"));
	assert(!memcmp(h->name, "GOLDENEYE           ", 20) && h->cart_id == ID('G', 'E'));
	assert(h->crc1 == 0xB2242748 && h->crc2 == 0xFFBD61DA);

	/* Auto by the cart id: Star Fox 64 Survival, an Ocarina of Time hack (CZLE). Its CRCs are
	 * in no list, so Ocarina's come with the name; the boot patches still go by its own. */
	fixes_start(hdr("STARFOX 64 SURVIVAL", 0x7FBF0DAA, 0xCE2D7D1B, "CZLE"), NULL);
	assert(h->how == FIXES_GAME_CODE && h->game == fixes_find("NZLE"));
	assert(!memcmp(h->name, "THE LEGEND OF ZELDA ", 20) && h->crc1 == 0x693BA2AE && h->crc2 == 0xB7F14E9F);
	assert(h->cart_id == ID('Z', 'L') && h->own_crc1 == 0x7FBF0DAA);
	assert(fixes_patch_crc1() == 0x7FBF0DAA && fixes_patch_crc2() == 0xCE2D7D1B);
	/* A code this Our64 doesn't know: Auto. */
	fixes_start(hdr("STARFOX 64 SURVIVAL", 0x7FBF0DAA, 0xCE2D7D1B, "CZLE"), "NQQE");
	assert(h->how == FIXES_GAME_CODE && h->game == fixes_find("NZLE"));
	/* None: the ROM's own header alone. */
	fixes_start(hdr("STARFOX 64 SURVIVAL", 0x7FBF0DAA, 0xCE2D7D1B, "CZLE"), FIXES_NONE);
	assert(h->how == FIXES_NONE_PICKED && h->game == -1);
	assert(!memcmp(h->name, "STARFOX 64 SURVIVAL ", 20) && h->crc1 == 0x7FBF0DAA && h->cart_id == ID('Z', 'L'));
	fixes_start(hdr("GoldenEye X", 0xBE0052C3, 0x2CA8CFB2, "NX7E"), FIXES_NONE);
	assert(h->how == FIXES_NONE_PICKED && h->game == -1 && !memcmp(h->name, "GoldenEye X         ", 20));

	/* No match: a cart id no Fixes game has, or one that is not letters. */
	fixes_start(hdr("SUPER MARIO 74 N64", 0x5FF00164, 0xC89EEB55, "NSME"), NULL);
	assert(h->how == FIXES_OWN && h->game == -1 && h->crc1 == 0x5FF00164);
	fixes_start(hdr("Homebrew", 0, 0, "N\0\0\0"), NULL);
	assert(h->how == FIXES_OWN && h->game == -1 && !strcmp(h->own_code, "N???"));

	/* Retail dumps never change, other regions included: GoldenEye 007 (Europe), Paper Mario
	 * (Europe, which No-Intro's list joins to no mupen64plus.ini entry), and every release in
	 * covertitles.c with any Fixes game's name and cart id, or a known hack's name. */
	fixes_start(hdr("GOLDENEYE", 0x0414CA61, 0x2E57B8AA, "NGEP"), NULL);
	assert(h->how == FIXES_OWN && h->game == -1 && h->crc1 == 0x0414CA61 && h->country == 'P');
	fixes_start(hdr("PAPER MARIO", 0x19AB29AF, 0xC71BCD28, "NMQP"), NULL);
	assert(h->how == FIXES_OWN && h->crc1 == 0x19AB29AF);
	for (unsigned r = 0; r < covertitles_count; r++) {
		const covertitle *t = &covertitles[r];
		for (int i = 0; i < n; i++) {
			fixes_start(hdr(fixes_at(i)->name, t->crc1, t->crc2, fixes_at(i)->code), NULL);
			assert(h->how == FIXES_OWN && h->game == -1 && h->crc1 == t->crc1 && h->crc2 == t->crc2);
		}
		fixes_start(hdr("GoldenEye X", t->crc1, t->crc2, "NX7E"), NULL);
		assert(h->how == FIXES_OWN);
		fixes_start(hdr("GOLDFINGER", t->crc1, t->crc2, "NGFE"), NULL);
		assert(h->how == FIXES_OWN);
	}
	/* The player's own pick still wins on a release. */
	fixes_start(hdr("GOLDENEYE", 0x0414CA61, 0x2E57B8AA, "NGEP"), "NPDE");
	assert(h->how == FIXES_PICKED && h->game == fixes_find("NPDE"));
	puts("fixes ok"); return 0; }
