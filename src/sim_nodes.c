#include "sim_nodes.h"

#include "combus/master.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <string.h>

/*
 * Virtual nodes (always present when sim is on):
 *  - Unenrolled Address-3 node (SH009-like) for discovery / enrolment
 *  - Enrolled SH008 expander at addr 10 (after soft pre-enrol in sim table? no —
 *    master enrol table is separate; sim answers by its own assigned addr)
 *  - Enrolled SH009 atmo at addr 11
 *
 * The sim keeps its own enrolled map so it can answer POLL on 10/11 and
 * IDENTIFY on 3 for the unenrolled unit.
 */

#define SIM_REPLY_DEPTH 4

typedef struct {
	bool         present;
	bool         enrolled;
	uint16_t     addr;
	uint8_t      product_id;
	combus_uid_t uid;
	uint8_t      status;
	uint8_t      fault;
} sim_node_t;

static bool sim_on;
static sim_node_t unenrolled;
static sim_node_t sh008;
static sim_node_t sh009;

static combus_frame_t reply_q[SIM_REPLY_DEPTH];
static uint8_t q_head;
static uint8_t q_tail;
static uint8_t q_count;
static struct k_mutex q_lock;

static void q_push(const combus_frame_t *f)
{
	k_mutex_lock(&q_lock, K_FOREVER);
	if (q_count < SIM_REPLY_DEPTH) {
		reply_q[q_tail] = *f;
		q_tail = (uint8_t)((q_tail + 1u) % SIM_REPLY_DEPTH);
		q_count++;
	}
	k_mutex_unlock(&q_lock);
}

static void fill_identify(combus_frame_t *r, const sim_node_t *n)
{
	memset(r, 0, sizeof(*r));
	r->addr = n->enrolled ? n->addr : COMBUS_ADDR_UNENROLLED;
	r->cmd = combus_cmd_as_reply(COMBUS_CMD_IDENTIFY);
	r->len = 20;
	r->data[0] = n->product_id;
	r->data[1] = 0x00;
	r->data[2] = (n->product_id == COMBUS_PRODUCT_SH009) ? 0x02 : 0x04; /* TELEMETRY / ZONES */
	r->data[3] = 0xFF;
	r->data[4] = 0;
	r->data[5] = 1;
	r->data[6] = 0;
	r->data[7] = 1;
	memcpy(&r->data[8], n->uid.bytes, COMBUS_UID_LEN);
}

static void fill_poll(combus_frame_t *r, const sim_node_t *n)
{
	memset(r, 0, sizeof(*r));
	r->addr = n->addr;
	r->cmd = combus_cmd_as_reply(COMBUS_CMD_POLL);
	r->len = 2;
	r->data[0] = n->status;
	r->data[1] = n->fault;
}

static void fill_nack(combus_frame_t *r, uint16_t addr, uint8_t reason)
{
	memset(r, 0, sizeof(*r));
	r->addr = addr;
	r->cmd = combus_cmd_as_reply(COMBUS_CMD_NACK);
	r->len = 1;
	r->data[0] = reason;
}

static void fill_ok_status(combus_frame_t *r, uint16_t addr, uint8_t code)
{
	memset(r, 0, sizeof(*r));
	r->addr = addr;
	r->cmd = combus_cmd_as_reply(code);
	r->len = 1;
	r->data[0] = 0; /* status OK */
}

static sim_node_t *find_enrolled(uint16_t addr)
{
	if (sh008.present && sh008.enrolled && sh008.addr == addr) {
		return &sh008;
	}
	if (sh009.present && sh009.enrolled && sh009.addr == addr) {
		return &sh009;
	}
	return NULL;
}

void sim_nodes_init(void)
{
	k_mutex_init(&q_lock);
	sim_on = false;
	q_head = q_tail = q_count = 0;

	memset(&unenrolled, 0, sizeof(unenrolled));
	unenrolled.present = true;
	unenrolled.enrolled = false;
	unenrolled.addr = COMBUS_ADDR_UNENROLLED;
	unenrolled.product_id = COMBUS_PRODUCT_SH009;
	unenrolled.status = COMBUS_STATUS_BOOT; /* not enrolled */
	memset(unenrolled.uid.bytes, 0x9A, COMBUS_UID_LEN);
	unenrolled.uid.bytes[0] = 0xD3;
	unenrolled.uid.bytes[11] = 0x01;

	memset(&sh008, 0, sizeof(sh008));
	sh008.present = true;
	sh008.enrolled = true;
	sh008.addr = 10;
	sh008.product_id = COMBUS_PRODUCT_SH008;
	sh008.status = COMBUS_STATUS_ENROLLED;
	memset(sh008.uid.bytes, 0x08, COMBUS_UID_LEN);
	sh008.uid.bytes[11] = 0x08;

	memset(&sh009, 0, sizeof(sh009));
	sh009.present = true;
	sh009.enrolled = true;
	sh009.addr = 11;
	sh009.product_id = COMBUS_PRODUCT_SH009;
	sh009.status = COMBUS_STATUS_ENROLLED | COMBUS_STATUS_BOOT;
	memset(sh009.uid.bytes, 0x09, COMBUS_UID_LEN);
	sh009.uid.bytes[11] = 0x09;
}

void sim_nodes_set_enabled(bool on)
{
	sim_on = on;
	if (!on) {
		k_mutex_lock(&q_lock, K_FOREVER);
		q_head = q_tail = q_count = 0;
		k_mutex_unlock(&q_lock);
	}
}

bool sim_nodes_enabled(void)
{
	return sim_on;
}

void sim_nodes_on_tx(const combus_frame_t *req)
{
	combus_frame_t reply;
	uint8_t code;
	sim_node_t *n;

	if (!sim_on || req == NULL || combus_cmd_is_reply(req->cmd)) {
		return;
	}

	code = combus_cmd_code(req->cmd);

	if (req->addr == COMBUS_ADDR_GENERAL_CALL) {
		return; /* never answered */
	}

	if (req->addr == COMBUS_ADDR_UNENROLLED) {
		if (!unenrolled.present || unenrolled.enrolled) {
			return;
		}
		if (code == COMBUS_CMD_IDENTIFY || code == COMBUS_CMD_POLL) {
			if (code == COMBUS_CMD_IDENTIFY) {
				fill_identify(&reply, &unenrolled);
			} else {
				fill_poll(&reply, &unenrolled);
				reply.addr = COMBUS_ADDR_UNENROLLED;
			}
			q_push(&reply);
			return;
		}
		if (code == COMBUS_CMD_SET_CONFIG && req->len >= 4 &&
		    req->data[0] == (uint8_t)(COMBUS_CFG_OFFSET_ASSIGN_ADDR & 0xFF) &&
		    req->data[1] == (uint8_t)((COMBUS_CFG_OFFSET_ASSIGN_ADDR >> 8) & 0xFF)) {
			uint16_t assigned = (uint16_t)req->data[2] |
					    ((uint16_t)req->data[3] << 8);

			unenrolled.enrolled = true;
			unenrolled.addr = assigned;
			unenrolled.status = COMBUS_STATUS_ENROLLED;
			/* Rebind one of the product slots if address matches, else park on SH009 */
			if (assigned == sh008.addr) {
				sh008.uid = unenrolled.uid;
				sh008.enrolled = true;
			} else {
				sh009.uid = unenrolled.uid;
				sh009.addr = assigned;
				sh009.enrolled = true;
				sh009.product_id = unenrolled.product_id;
			}
			fill_ok_status(&reply, COMBUS_ADDR_UNENROLLED, COMBUS_CMD_SET_CONFIG);
			q_push(&reply);
			return;
		}
		fill_nack(&reply, COMBUS_ADDR_UNENROLLED, COMBUS_NACK_BAD_CMD);
		q_push(&reply);
		return;
	}

	n = find_enrolled(req->addr);
	if (n == NULL) {
		return; /* silence — missing node */
	}

	switch (code) {
	case COMBUS_CMD_POLL:
		fill_poll(&reply, n);
		n->status &= (uint8_t)~COMBUS_STATUS_BOOT;
		q_push(&reply);
		break;
	case COMBUS_CMD_IDENTIFY:
		fill_identify(&reply, n);
		q_push(&reply);
		break;
	case COMBUS_CMD_LOCATE:
		fill_ok_status(&reply, n->addr, COMBUS_CMD_LOCATE);
		q_push(&reply);
		break;
	case COMBUS_CMD_GET_TELEMETRY:
		memset(&reply, 0, sizeof(reply));
		reply.addr = n->addr;
		reply.cmd = combus_cmd_as_reply(COMBUS_CMD_GET_TELEMETRY);
		reply.len = 2;
		reply.data[0] = n->status;
		reply.data[1] = n->fault;
		q_push(&reply);
		break;
	default:
		fill_nack(&reply, n->addr, COMBUS_NACK_BAD_CMD);
		q_push(&reply);
		break;
	}
}

int sim_nodes_try_recv(combus_frame_t *out)
{
	if (!sim_on || out == NULL) {
		return -1;
	}

	k_mutex_lock(&q_lock, K_FOREVER);
	if (q_count == 0u) {
		k_mutex_unlock(&q_lock);
		return -1;
	}
	*out = reply_q[q_head];
	q_head = (uint8_t)((q_head + 1u) % SIM_REPLY_DEPTH);
	q_count--;
	k_mutex_unlock(&q_lock);
	return 0;
}
