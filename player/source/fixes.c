/* Our64 player: This Game's Settings > Fixes (fixes.h). */
#include "fixes.h"
#include "covertitles.h"
#include "gamedb.h"
#include <string.h>

/* Hack bases with fixes of their own in Our64, and games whose fixes no other
 * game has (Zach, 2026-11-13: the most common and the most unique). Headers
 * read from retail USA dumps; what each carries, as of 2026-11-13:
 *   Banjo-Kazooie          Rumble Pak
 *   Banjo-Tooie            counter factor 1, 16 kbit EEPROM, Rumble Pak
 *   Battle for Naboo       TLB links, discards in place, all highp, factor 1
 *   Blast Corps            GLideN64 hack_blastCorps
 *   Castlevania            whole-function code check, all highp, 16 kbit EEPROM
 *   Conker's Bad Fur Day   GLideN64 hacks and texrect, all highp, factor 1, TLB links, 16 kbit EEPROM
 *   Diddy Kong Racing      Rumble Pak, Controller Pak
 *   Donkey Kong 64         factor 1, 16 kbit EEPROM, Rumble Pak
 *   F-Zero X               Rumble Pak
 *   GoldenEye 007          GLideN64 hack_clearAloneDepthBuffer, TLB links
 *   Kirby 64               all highp, 16 kbit EEPROM
 *   Mario Kart 64          GLideN64 hack_MK64, Controller Pak
 *   Mario Tennis           GLideN64 hacks, 16 kbit EEPROM, Rumble and Transfer Pak
 *   Paper Mario            GLideN64 hack and texrect, factor 1
 *   Perfect Dark           GLideN64 hacks and texrect, TLB links, 16 kbit EEPROM, every Pak
 *   Pokemon Snap           GLideN64 hack_Snap, factor 1
 *   Pokemon Stadium 2      Transfer Pak
 *   Quake II               GLideN64 hack, factor 1
 *   Resident Evil 2        GLideN64 hacks, factor 1
 *   Star Fox 64            Rumble Pak
 *   Star Wars Ep. I Racer  factor 1, 16 kbit EEPROM
 *   Super Smash Bros.      all highp, factor 1
 *   Yoshi's Story          GLideN64 texrect, 16 kbit EEPROM
 *   Zelda: Majora's Mask   GLideN64 hacks
 *   Zelda: Ocarina of Time GLideN64 hacks, discards in place, Rumble Pak
 * Super Mario 64 has none, so it is not here. */
static const fixes_game g_games[] = {
	{ "Banjo-Kazooie", "NBKE", "Banjo-Kazooie", 0xA4BF9306, 0xBF0CDFD1 },
	{ "Banjo-Tooie", "NB7E", "BANJO TOOIE", 0xC2E9AA9A, 0x475D70AA },
	{ "Battle for Naboo", "NNAE", "Battle for Naboo", 0x3D02989B, 0xD4A381E2 },
	{ "Blast Corps", "NBCE", "Blast Corps", 0x7C647E65, 0x1948D305 },
	{ "Castlevania", "ND3E", "CASTLEVANIA", 0x4BCDFF47, 0xAAA3AF8F },
	{ "Conker's Bad Fur Day", "NFUE", "CONKER BFD", 0x30C7AC50, 0x7704072D },
	{ "Diddy Kong Racing", "NDYE", "Diddy Kong Racing", 0x53D440E7, 0x7519B011 },
	{ "Donkey Kong 64", "NDOE", "DONKEY KONG 64", 0xEC58EABF, 0xAD7C7169 },
	{ "F-Zero X", "NFZE", "F-ZERO X", 0xB30ED978, 0x3003C9F9 },
	{ "GoldenEye 007", "NGEE", "GOLDENEYE", 0xDCBC50D1, 0x09FD1AA3 },
	{ "Kirby 64", "NK4E", "Kirby64", 0x46039FB4, 0x0337822C },
	{ "Mario Kart 64", "NKTE", "MARIOKART64", 0x3E5055B6, 0x2E92DA52 },
	{ "Mario Tennis", "NM8E", "MarioTennis", 0x5001CF4F, 0xF30CB3BD },
	{ "Paper Mario", "NMQE", "PAPER MARIO", 0x65EEE53A, 0xED7D733C },
	{ "Perfect Dark", "NPDE", "Perfect Dark", 0x41F2B98F, 0xB458B466 },
	{ "Pokemon Snap", "NPFE", "POKEMON SNAP", 0xCA12B547, 0x71FA4EE4 },
	{ "Pokemon Stadium 2", "NP3E", "POKEMON STADIUM 2", 0x03571182, 0x892FD06D },
	{ "Quake II", "NQ2E", "QUAKE II", 0xBDA8F143, 0xB1AF2D62 },
	{ "Resident Evil 2", "NREE", "Resident Evil II", 0xAA18B1A5, 0x07DB6AEB },
	{ "Star Fox 64", "NFXE", "STARFOX64", 0xBA780BA0, 0x0F21DB34 },
	{ "Star Wars Episode I: Racer", "NEPE", "STAR WARS EP1 RACER", 0x72F70398, 0x6556A98B },
	{ "Super Smash Bros.", "NALE", "SMASH BROTHERS", 0x916B8B5B, 0x780B85A4 },
	{ "Yoshi's Story", "NYSE", "YOSHI STORY", 0x2337D8E8, 0x6B8E7CEC },
	{ "Zelda: Majora's Mask", "NZSE", "ZELDA MAJORA'S MASK", 0x5354631C, 0x03A2DEF0 },
	{ "Zelda: Ocarina of Time", "NZLE", "THE LEGEND OF ZELDA", 0x693BA2AE, 0xB7F14E9F },
};

/* Hacks Auto finds by their header's name (trimmed), with the game each is
 * made from: those whose cart id is not their base game's. Kept short. */
static const struct { const char *name, *code; } g_hacks[] = {
	{ "GoldenEye X", "NPDE" }, /* GoldenEye X, a Perfect Dark mod (game code NX7E; GitHub issue 23) */
	{ "GOLDFINGER", "NGEE" },  /* Goldfinger 64, a GoldenEye 007 mod (NGFE) */
};

/* Releases mupen64plus.ini lists that No-Intro's list (covertitles.c) has
 * not, with a Fixes game's cart id: kept as they are, as covertitles.c's. */
static const uint32_t g_releases[][2] = {
	{ 0x19AB29AF, 0xC71BCD28 }, /* Paper Mario (E) (M4) [!] */
	{ 0x39119872, 0x07722E9F }, /* Pokemon Snap Station (U) [!] */
	{ 0x0DD4ABAB, 0xB5A2A91E }, /* Donkey Kong 64 (U) (Kiosk Demo) [!] */
	{ 0xBF799345, 0x39FF7A02 }, /* Legend of Zelda, The - Majora's Mask - Preview Demo (U) [!] */
	{ 0x2CE75AEF, 0xE16825BC }, /* Perfect Dark (U) (Debug) (2000-03-22) [!] */
	{ 0xF9864452, 0x890A5EA3 }, /* Perfect Dark (E) (Debug) (2000-04-26) [!] */
};

static fixes_header g_now = { .game = -1 };

int fixes_count(void) { return (int)(sizeof(g_games) / sizeof(g_games[0])); }

const fixes_game *fixes_at(int i) { return i >= 0 && i < fixes_count() ? &g_games[i] : NULL; }

int fixes_find(const char *code)
{
	for (int i = 0; code && i < fixes_count(); i++)
		if (!strcmp(g_games[i].code, code))
			return i;
	return -1;
}

int fixes_known_release(uint32_t crc1, uint32_t crc2)
{
	if (covertitles_find(crc1, crc2, 0))
		return 1;
	for (unsigned i = 0; i < sizeof(g_releases) / sizeof(g_releases[0]); i++)
		if (g_releases[i][0] == crc1 && g_releases[i][1] == crc2)
			return 1;
	return 0;
}

static uint32_t be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int alnum(unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

/* Auto's game for a ROM that is not a known release: -1 for none. */
static int auto_game(const unsigned char *header, int *how)
{
	char name[21];
	memcpy(name, header + 0x20, 20);
	name[20] = 0;
	for (int n = 20; n > 0 && (name[n - 1] == ' ' || name[n - 1] == 0); n--)
		name[n - 1] = 0;
	for (unsigned i = 0; i < sizeof(g_hacks) / sizeof(g_hacks[0]); i++)
		if (!strcmp(name, g_hacks[i].name)) {
			*how = FIXES_KNOWN_HACK;
			return fixes_find(g_hacks[i].code);
		}
	if (!alnum(header[0x3C]) || !alnum(header[0x3D]))
		return -1;
	for (int i = 0; i < fixes_count(); i++)
		if (g_games[i].code[1] == (char)header[0x3C] && g_games[i].code[2] == (char)header[0x3D]) {
			*how = FIXES_GAME_CODE;
			return i;
		}
	return -1;
}

void fixes_start(const unsigned char *header, const char *choice)
{
	memset(&g_now, 0, sizeof(g_now));
	memcpy(g_now.name, header + 0x20, 20);
	g_now.own_crc1 = g_now.crc1 = be32(header + 0x10);
	g_now.own_crc2 = g_now.crc2 = be32(header + 0x14);
	g_now.cart_id = (uint16_t)(header[0x3C] << 8 | header[0x3D]);
	g_now.country = header[0x3E];
	for (int k = 0; k < 4; k++)
		g_now.own_code[k] = alnum(header[0x3B + k]) ? (char)header[0x3B + k] : '?';
	g_now.game = -1;
	g_now.how = FIXES_OWN;
	if (choice && !strcmp(choice, FIXES_NONE)) {
		g_now.how = FIXES_NONE_PICKED;
		return;
	}
	int how = FIXES_PICKED, i = fixes_find(choice);
	if (i < 0 && !fixes_known_release(g_now.own_crc1, g_now.own_crc2))
		i = auto_game(header, &how);
	if (i < 0)
		return;
	const fixes_game *g = &g_games[i];
	g_now.game = i;
	g_now.how = how;
	memset(g_now.name, ' ', 20);
	memcpy(g_now.name, g->name, strlen(g->name) < 20 ? strlen(g->name) : 20);
	/* An automatic match keeps the CRC-keyed fixes mupen64plus.ini gives the
	 * ROM itself (Goldfinger 64's Rumble Pak and counter factor 1; GoldenEye
	 * X's entry is Perfect Dark's): they are its own, the base game's a guess. */
	if (how == FIXES_PICKED || (!gamedb_paks(g_now.own_crc1, g_now.own_crc2) &&
	                            !gamedb_count_per_op(g_now.own_crc1, g_now.own_crc2))) {
		g_now.crc1 = g->crc1;
		g_now.crc2 = g->crc2;
	}
	g_now.cart_id = (uint16_t)((uint8_t)g->code[1] << 8 | (uint8_t)g->code[2]);
	g_now.country = (uint8_t)g->code[3];
}

const fixes_header *fixes_now(void) { return &g_now; }

uint32_t fixes_patch_crc1(void) { return g_now.how == FIXES_PICKED ? g_now.crc1 : g_now.own_crc1; }
uint32_t fixes_patch_crc2(void) { return g_now.how == FIXES_PICKED ? g_now.crc2 : g_now.own_crc2; }
