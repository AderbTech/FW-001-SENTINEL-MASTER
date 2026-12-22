#include "combus/addr.h"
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
	combus_addr_table_t t;
	combus_uid_t uid;
	combus_frame_t assign;
	char hex[25];
	uint16_t a;

	combus_addr_table_init(&t);

	expect_true("uid parse",
		    combus_uid_from_hex("00112233445566778899aabb", &uid) == 0);
	combus_uid_to_hex(&uid, hex);
	expect_true("uid hex roundtrip", strcmp(hex, "00112233445566778899aabb") == 0);

	expect_true("reject short hex", combus_uid_from_hex("aabb", &uid) != 0);

	a = combus_enrol(&t, &uid, COMBUS_PRODUCT_SH008, 0);
	expect_true("first is 10", a == 10);

	{
		combus_uid_t u2;
		uint16_t a2;

		memset(u2.bytes, 0x55, COMBUS_UID_LEN);
		a2 = combus_enrol(&t, &u2, COMBUS_PRODUCT_SH009, 15);
		expect_true("prefer 15", a2 == 15);
		expect_true("15 taken", !combus_addr_is_free(&t, 15));
	}

	/* Direct serial re-enrol same UID returns same addr */
	{
		uint16_t again = combus_enrol(&t, &uid, COMBUS_PRODUCT_SH008, 0);

		expect_true("idempotent enrol", again == 10);
		expect_true("count 2", t.count == 2);
	}

	expect_true("cannot prefer used",
		    combus_enrol(&t, &(combus_uid_t){{0}}, 8, 10) == 0);
	expect_true("cannot prefer <10",
		    combus_enrol(&t, &(combus_uid_t){{1}}, 8, 3) == 0);

	combus_req_assign_addr(&assign, 10);
	expect_true("assign on addr3", assign.addr == COMBUS_ADDR_UNENROLLED);
	expect_true("assign cmd SET_CONFIG",
		    combus_cmd_code(assign.cmd) == COMBUS_CMD_SET_CONFIG);
	expect_true("assign payload",
		    assign.len == 4 &&
		    assign.data[2] == 10 && assign.data[3] == 0);

	expect_true("unenrol", combus_unenrol(&t, 10));
	expect_true("10 free again", combus_addr_is_free(&t, 10));

	return failures == 0 ? 0 : 1;
}
