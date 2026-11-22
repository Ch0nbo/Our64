/* Our64 player: how long an SI DMA takes on the hardware, after ares
 * (ares-emulator/ares cb01795, "n64: initial estimation of PIF timings",
 * timed with rasky's n64-systembench). Not64 ends every SI DMA 0x900 Count
 * ticks after it starts (gc_memory/dma.c), as ares did before that commit;
 * Bomberman 64: The Second Attack! then loses the stick's left and right
 * about 10 minutes in, and ares's issue 941 closed with these times (GitHub
 * issue 38). Only that game gets them (plugins.c player_si_timing). Plain C,
 * header only: tests/test_si_timing.c checks it. */
#pragma once
#include <stdint.h>

/* A DMA write into the PIF's RAM, in RCP cycles (62.5 MHz). */
enum { SI_TIMING_WRITE_RCP = 4065 };

/* A DMA read: the PIF answers the packet in its RAM first. ares's
 * PIF::estimateTiming, in RCP cycles: 13,600, a command to a port with a
 * controller 22,000, to an empty port 18,000, to a cartridge's EEPROM or
 * clock (the fifth channel) 20,000, and 1,420 for each skip, reset, padding
 * or end byte. `present`: which of the four ports have a controller. */
static inline uint32_t si_timing_read_rcp(const uint8_t ram[64], const int present[4])
{
	uint32_t cycles = 13600, short_cmds = 0;
	unsigned offset = 0, channel = 0;
	while (offset < 64 && channel < 5) {
		uint8_t send = ram[offset++];
		if (send == 0xFE) { /* end of the packet */
			short_cmds++;
			break;
		}
		if (send == 0x00 || send == 0xFD) { /* skip the channel, or reset it */
			short_cmds++;
			channel++;
			continue;
		}
		if (send == 0xFF) { /* padding */
			short_cmds++;
			continue;
		}
		if (offset >= 64)
			break;
		uint8_t recv = ram[offset++];
		offset += (send & 0x3F) + (recv & 0x3F); /* the flags off both lengths */
		cycles += channel < 4 ? (present[channel] ? 22000 : 18000) : 20000;
		channel++;
	}
	return cycles + 1420 * short_cmds;
}

/* RCP cycles to Count ticks (46.875 MHz: Not64's NTSC VI is 787,500 of them). */
static inline uint32_t si_timing_count(uint32_t rcp) { return rcp * 3 / 4; }
