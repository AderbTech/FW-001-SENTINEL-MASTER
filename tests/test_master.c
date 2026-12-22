#include "combus/master.h"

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
	combus_master_t m;
	combus_frame_t req;
	combus_frame_t reply;
	combus_uid_t uid;
	uint16_t addr;
	uint8_t status;
	uint8_t fault;
	uint8_t reason;
	combus_identify_info_t id;

	combus_master_init(&m);

	/* Enrolled-only polling: empty table yields nothing */
	expect_true("no poll when empty", !combus_master_next_poll_addr(&m, &addr));

	memset(uid.bytes, 0x11, COMBUS_UID_LEN);
	addr = combus_enrol(&m.table, &uid, COMBUS_PRODUCT_SH008, 0);
	expect_true("enrol >=10", addr >= COMBUS_ADDR_FIRST_DEVICE);

	{
		combus_uid_t uid2;
		uint16_t a2;

		memset(uid2.bytes, 0x22, COMBUS_UID_LEN);
		a2 = combus_enrol(&m.table, &uid2, COMBUS_PRODUCT_SH009, 0);
		expect_true("second addr next", a2 == (uint16_t)(addr + 1u));
	}

	expect_true("poll returns enrolled", combus_master_next_poll_addr(&m, &addr));
	expect_true("poll not addr3", addr != COMBUS_ADDR_UNENROLLED);

	combus_req_poll(&req, addr);
	memset(&reply, 0, sizeof(reply));
	reply.addr = addr;
	reply.cmd = combus_cmd_as_reply(COMBUS_CMD_POLL);
	reply.len = 2;
	reply.data[0] = COMBUS_STATUS_ENROLLED;
	reply.data[1] = 0x00;
	expect_true("reply matches", combus_reply_matches(&req, &reply));
	expect_true("parse poll",
		    combus_parse_poll_reply(&reply, &status, &fault) == COMBUS_OK &&
		    status == COMBUS_STATUS_ENROLLED && fault == 0);

	/* NACK */
	reply.cmd = combus_cmd_as_reply(COMBUS_CMD_NACK);
	reply.len = 1;
	reply.data[0] = COMBUS_NACK_BAD_CMD;
	expect_true("is nack", combus_is_nack(&reply, &reason) && reason == COMBUS_NACK_BAD_CMD);

	/* Discover uses addr 3 */
	combus_req_discover(&req);
	expect_true("discover addr3", req.addr == COMBUS_ADDR_UNENROLLED &&
		    combus_cmd_code(req.cmd) == COMBUS_CMD_IDENTIFY);

	/* Build fake IDENTIFY reply */
	memset(&reply, 0, sizeof(reply));
	reply.addr = COMBUS_ADDR_UNENROLLED;
	reply.cmd = combus_cmd_as_reply(COMBUS_CMD_IDENTIFY);
	reply.len = 20;
	reply.data[0] = COMBUS_PRODUCT_SH009;
	reply.data[1] = 0x80; /* caps lo CLIMATE */
	reply.data[2] = 0x02; /* caps hi TELEMETRY */
	reply.data[3] = 0xFF;
	reply.data[4] = 1;
	reply.data[5] = 0;
	reply.data[6] = 0;
	reply.data[7] = 1;
	memset(&reply.data[8], 0xAB, COMBUS_UID_LEN);
	expect_true("parse identify",
		    combus_parse_identify_reply(&reply, &id) == COMBUS_OK &&
		    id.product_id == COMBUS_PRODUCT_SH009);

	/* Pause stops polling */
	m.poll_paused = true;
	expect_true("paused", !combus_master_next_poll_addr(&m, &addr));

	return failures == 0 ? 0 : 1;
}
