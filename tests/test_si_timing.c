/* How long an SI DMA takes (player/source/si_timing.h), against the numbers
 * ares's PIF::estimateTiming gives the same packets. */
#include "si_timing.h"
#include <stdio.h>
#include <string.h>

static int g_failed, g_run;
#define CHECK(x) do { if (!(x)) { g_failed++; printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#define RUN(fn) do { g_run++; int before = g_failed; fn(); if (g_failed == before) printf("  ok   %s\n", #fn); } while (0)

/* libultra's osContStartReadData packet: per port a padding byte, then
 * "send 1, take 4, read the buttons" and 4 bytes for the answer; 0xFE after
 * the last port; 1 in the PIF's control byte. */
static void read_packet(uint8_t ram[64], int ports)
{
	memset(ram, 0, 64);
	int o = 0;
	for (int i = 0; i < ports; i++) {
		static const uint8_t cmd[8] = { 0xFF, 0x01, 0x04, 0x01, 0xFF, 0xFF, 0xFF, 0xFF };
		memcpy(ram + o, cmd, 8);
		o += 8;
	}
	ram[o] = 0xFE;
	ram[63] = 0x01;
}

static void four_ports_one_controller(void)
{
	uint8_t ram[64];
	read_packet(ram, 4);
	const int present[4] = { 1, 0, 0, 0 };
	/* 13,600 + 22,000 + 3 x 18,000 + 5 x 1,420 (four paddings, the end) */
	CHECK(si_timing_read_rcp(ram, present) == 96700);
	CHECK(si_timing_count(96700) == 72525); /* 9% of a VI, against Not64's 2,304 */
}

static void every_controller_adds_4000(void)
{
	uint8_t ram[64];
	read_packet(ram, 4);
	const int present[4] = { 1, 1, 1, 1 };
	CHECK(si_timing_read_rcp(ram, present) == 96700 + 3 * 4000);
}

static void the_answer_flags_do_not_change_the_lengths(void)
{
	uint8_t ram[64];
	read_packet(ram, 4);
	ram[2] |= 0x80; /* port 1: no answer */
	ram[10] |= 0x40;
	const int present[4] = { 1, 0, 0, 0 };
	CHECK(si_timing_read_rcp(ram, present) == 96700);
}

static void skipped_ports_and_the_eeprom(void)
{
	/* ports 1-4 skipped, then the cartridge's EEPROM read: send 2, take 8 */
	uint8_t ram[64];
	memset(ram, 0, 64);
	static const uint8_t p[] = { 0x00, 0x00, 0x00, 0x00, 0x02, 0x08, 0x04, 0x00 };
	memcpy(ram, p, sizeof(p));
	ram[sizeof(p) + 8] = 0xFE;
	const int present[4] = { 1, 1, 1, 1 };
	/* 13,600 + 20,000 + 4 x 1,420: the fifth channel stops the walk before the 0xFE */
	CHECK(si_timing_read_rcp(ram, present) == 13600 + 20000 + 4 * 1420);
}

static void an_empty_packet_is_the_base_and_one_end_byte(void)
{
	uint8_t ram[64];
	memset(ram, 0, 64);
	ram[0] = 0xFE;
	const int present[4] = { 0 };
	CHECK(si_timing_read_rcp(ram, present) == 13600 + 1420);
}

static void a_packet_of_padding_stops_at_the_end_of_ram(void)
{
	uint8_t ram[64];
	memset(ram, 0xFF, 64);
	const int present[4] = { 0 };
	CHECK(si_timing_read_rcp(ram, present) == 13600 + 64 * 1420);
	/* a length byte as the last one: no answer length to read */
	ram[63] = 0x01;
	CHECK(si_timing_read_rcp(ram, present) == 13600 + 63 * 1420);
}

static void a_write_takes_4065_cycles(void)
{
	CHECK(si_timing_count(SI_TIMING_WRITE_RCP) == 3048);
}

int main(void)
{
	RUN(four_ports_one_controller);
	RUN(every_controller_adds_4000);
	RUN(the_answer_flags_do_not_change_the_lengths);
	RUN(skipped_ports_and_the_eeprom);
	RUN(an_empty_packet_is_the_base_and_one_end_byte);
	RUN(a_packet_of_padding_stops_at_the_end_of_ram);
	RUN(a_write_takes_4065_cycles);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
