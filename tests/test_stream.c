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
	combus_frame_t got;
	uint8_t wire[32];
	int n;
	combus_stream_t s;
	size_t i;

	memset(&f, 0, sizeof(f));
	f.addr = 42;
	f.cmd = COMBUS_CMD_IDENTIFY;
	f.len = 0;
	n = combus_encode(&f, wire, sizeof(wire));

	/* Noise then frame */
	combus_stream_init(&s);
	combus_stream_feed(&s, 0x00);
	combus_stream_feed(&s, 0xFF);
	combus_stream_feed(&s, 0xA5); /* lone A5 then wrong */
	combus_stream_feed(&s, 0x00);
	for (i = 0; i < (size_t)n; i++) {
		combus_stream_feed(&s, wire[i]);
	}
	expect_true("frame ready after noise", s.frame_ready);
	expect_true("take ok", combus_stream_take(&s, &got) == COMBUS_OK);
	expect_true("addr 42", got.addr == 42);

	/* A5 A5 58 should not false-sync on first pair (A5A5 rejected by design) */
	combus_stream_init(&s);
	combus_stream_feed(&s, 0xA5);
	combus_stream_feed(&s, 0xA5);
	combus_stream_feed(&s, 0x58);
	/* Now we should be collecting a frame starting at second A5 58 */
	expect_true("sync after A5A558", !s.syncing && s.len == 2);

	/* Feed rest of a valid frame after the sync we just started */
	{
		uint8_t rest[32];
		int rn;
		combus_frame_t f2;

		memset(&f2, 0, sizeof(f2));
		f2.addr = 10;
		f2.cmd = COMBUS_CMD_POLL;
		f2.len = 0;
		rn = combus_encode(&f2, rest, sizeof(rest));
		for (i = 2; i < (size_t)rn; i++) {
			combus_stream_feed(&s, rest[i]);
		}
		expect_true("resync frame", s.frame_ready &&
			    combus_stream_take(&s, &got) == COMBUS_OK &&
			    got.addr == 10);
	}

	return failures == 0 ? 0 : 1;
}
