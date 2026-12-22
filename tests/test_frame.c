#include "combus/codec.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect_true(const char *name, int cond)
{
	if (!cond) {
		fprintf(stderr, "FAIL %s\n", name);
		failures++;
	} else {
		printf("PASS %s\n", name);
	}
}

int main(void)
{
	combus_frame_t f;
	combus_frame_t out;
	uint8_t wire[COMBUS_MAX_FRAME];
	int n;
	uint8_t junk[40];

	memset(&f, 0, sizeof(f));
	f.addr = 10;
	f.cmd = COMBUS_CMD_POLL;
	f.len = 0;
	n = combus_encode(&f, wire, sizeof(wire));
	expect_true("encode empty POLL", n == 8);

	expect_true("decode POLL", combus_decode(wire, (size_t)n, &out) == COMBUS_OK);
	expect_true("addr preserved", out.addr == 10);
	expect_true("cmd preserved", out.cmd == COMBUS_CMD_POLL);

	/* Max 24-byte unencrypted payload (DEC-71) */
	memset(&f, 0, sizeof(f));
	f.addr = 10;
	f.cmd = combus_cmd_as_reply(COMBUS_CMD_GET_TELEMETRY);
	f.len = COMBUS_MAX_PAYLOAD;
	memset(f.data, 0xA5, COMBUS_MAX_PAYLOAD);
	n = combus_encode(&f, wire, sizeof(wire));
	expect_true("encode 24-byte payload", n == (int)COMBUS_MAX_FRAME);
	expect_true("decode 24-byte payload",
		    combus_decode(wire, (size_t)n, &out) == COMBUS_OK &&
		    out.len == COMBUS_MAX_PAYLOAD);

	/* Oversized payload rejected */
	f.len = 25;
	expect_true("reject len>24", combus_encode(&f, wire, sizeof(wire)) == COMBUS_ERR_LEN);

	/* Tampered CRC */
	n = combus_encode(&f, wire, sizeof(wire)); /* will fail */
	memset(&f, 0, sizeof(f));
	f.addr = 10;
	f.cmd = COMBUS_CMD_POLL;
	f.len = 0;
	n = combus_encode(&f, wire, sizeof(wire));
	wire[n - 1] ^= 0xFF;
	expect_true("CRC detect", combus_decode(wire, (size_t)n, &out) == COMBUS_ERR_CRC);

	/* Bad sync */
	memcpy(junk, wire, (size_t)n);
	junk[0] = 0x00;
	expect_true("bad sync", combus_decode(junk, (size_t)n, &out) == COMBUS_ERR_SYNC);

	/* Direction bit helpers */
	expect_true("reply bit", combus_cmd_is_reply(combus_cmd_as_reply(COMBUS_CMD_POLL)));
	expect_true("nack code", combus_cmd_as_reply(COMBUS_CMD_NACK) == 0xFFu);

	(void)n;
	return failures == 0 ? 0 : 1;
}
