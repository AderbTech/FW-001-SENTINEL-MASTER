#include "combus/crc16.h"
#include "combus/codec.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect_eq_u16(const char *name, uint16_t got, uint16_t want)
{
	if (got != want) {
		fprintf(stderr, "FAIL %s: got 0x%04X want 0x%04X\n", name, got, want);
		failures++;
	} else {
		printf("PASS %s\n", name);
	}
}

int main(void)
{
	/* SEN-PRO-001 §4: POLL to 269 header 0D 01 01 00 → CRC 0xB947 */
	{
		const uint8_t hdr[] = {0x0D, 0x01, 0x01, 0x00};
		uint16_t crc = combus_crc16(hdr, sizeof(hdr));

		expect_eq_u16("POLL req CRC", crc, 0xB947u);
	}

	/* Reply payload 00 20 00 with header 0D 01 81 03 → CRC 0x4BDF */
	{
		const uint8_t hdr[] = {0x0D, 0x01, 0x81, 0x03};
		const uint8_t payload[] = {0x00, 0x20, 0x00};
		uint16_t crc = combus_crc16_update(0xFFFF, hdr, sizeof(hdr));

		crc = combus_crc16_update(crc, payload, sizeof(payload));
		expect_eq_u16("POLL reply CRC", crc, 0x4BDFu);
	}

	/* Full encode round-trip of the POLL request example */
	{
		combus_frame_t f;
		uint8_t wire[32];
		int n;
		const uint8_t expect[] = {
			0xA5, 0x58, 0x0D, 0x01, 0x01, 0x00, 0x47, 0xB9
		};

		memset(&f, 0, sizeof(f));
		f.addr = 269;
		f.cmd = 0x01;
		f.len = 0;
		n = combus_encode(&f, wire, sizeof(wire));
		if (n != 8 || memcmp(wire, expect, 8) != 0) {
			fprintf(stderr, "FAIL encode POLL example (n=%d)\n", n);
			failures++;
		} else {
			printf("PASS encode POLL example\n");
		}
	}

	/* Full encode of POLL reply example */
	{
		combus_frame_t f;
		uint8_t wire[32];
		int n;
		const uint8_t expect[] = {
			0xA5, 0x58, 0x0D, 0x01, 0x81, 0x03,
			0x00, 0x20, 0x00, 0xDF, 0x4B
		};

		memset(&f, 0, sizeof(f));
		f.addr = 269;
		f.cmd = 0x81;
		f.len = 3;
		f.data[0] = 0x00;
		f.data[1] = 0x20;
		f.data[2] = 0x00;
		n = combus_encode(&f, wire, sizeof(wire));
		if (n != 11 || memcmp(wire, expect, 11) != 0) {
			fprintf(stderr, "FAIL encode POLL reply example (n=%d)\n", n);
			failures++;
		} else {
			printf("PASS encode POLL reply example\n");
		}
	}

	return failures == 0 ? 0 : 1;
}
