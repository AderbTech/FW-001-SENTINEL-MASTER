#include "combus/master.h"

#include <string.h>

void combus_master_init(combus_master_t *m)
{
	if (m == NULL) {
		return;
	}
	memset(m, 0, sizeof(*m));
	combus_addr_table_init(&m->table);
}

static void fill_req(combus_frame_t *f, uint16_t addr, uint8_t code)
{
	memset(f, 0, sizeof(*f));
	f->addr = addr;
	f->cmd = combus_cmd_as_request(code);
	f->len = 0;
}

int combus_req_poll(combus_frame_t *f, uint16_t addr)
{
	if (f == NULL) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, addr, COMBUS_CMD_POLL);
	return COMBUS_OK;
}

int combus_req_identify(combus_frame_t *f, uint16_t addr)
{
	if (f == NULL) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, addr, COMBUS_CMD_IDENTIFY);
	return COMBUS_OK;
}

int combus_req_locate(combus_frame_t *f, uint16_t addr, uint8_t seconds)
{
	if (f == NULL) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, addr, COMBUS_CMD_LOCATE);
	f->len = 1;
	f->data[0] = seconds;
	return COMBUS_OK;
}

int combus_req_get_telemetry(combus_frame_t *f, uint16_t addr)
{
	if (f == NULL) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, addr, COMBUS_CMD_GET_TELEMETRY);
	return COMBUS_OK;
}

int combus_req_sync_time(combus_frame_t *f, uint32_t unix_s, uint16_t ms)
{
	if (f == NULL) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, COMBUS_ADDR_GENERAL_CALL, COMBUS_CMD_SYNC_TIME);
	f->len = 6;
	f->data[0] = (uint8_t)(unix_s & 0xFFu);
	f->data[1] = (uint8_t)((unix_s >> 8) & 0xFFu);
	f->data[2] = (uint8_t)((unix_s >> 16) & 0xFFu);
	f->data[3] = (uint8_t)((unix_s >> 24) & 0xFFu);
	f->data[4] = (uint8_t)(ms & 0xFFu);
	f->data[5] = (uint8_t)((ms >> 8) & 0xFFu);
	return COMBUS_OK;
}

int combus_req_discover(combus_frame_t *f)
{
	return combus_req_identify(f, COMBUS_ADDR_UNENROLLED);
}

int combus_req_assign_addr(combus_frame_t *f, uint16_t assigned_addr)
{
	if (f == NULL || assigned_addr < COMBUS_ADDR_FIRST_DEVICE) {
		return COMBUS_ERR_ARG;
	}
	fill_req(f, COMBUS_ADDR_UNENROLLED, COMBUS_CMD_SET_CONFIG);
	f->len = 4;
	f->data[0] = (uint8_t)(COMBUS_CFG_OFFSET_ASSIGN_ADDR & 0xFFu);
	f->data[1] = (uint8_t)((COMBUS_CFG_OFFSET_ASSIGN_ADDR >> 8) & 0xFFu);
	f->data[2] = (uint8_t)(assigned_addr & 0xFFu);
	f->data[3] = (uint8_t)((assigned_addr >> 8) & 0xFFu);
	return COMBUS_OK;
}

bool combus_reply_matches(const combus_frame_t *req, const combus_frame_t *reply)
{
	if (req == NULL || reply == NULL) {
		return false;
	}
	if (!combus_cmd_is_reply(reply->cmd)) {
		return false;
	}
	if (combus_cmd_code(reply->cmd) != combus_cmd_code(req->cmd) &&
	    combus_cmd_code(reply->cmd) != COMBUS_CMD_NACK) {
		return false;
	}
	/* ADDR is always the node address (DEC-51) */
	if (req->addr == COMBUS_ADDR_UNENROLLED) {
		/* Unenrolled may reply with addr 3 or (after assign) its new addr */
		return true;
	}
	return reply->addr == req->addr;
}

int combus_parse_poll_reply(const combus_frame_t *reply, uint8_t *status, uint8_t *fault)
{
	if (reply == NULL || status == NULL || fault == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (combus_cmd_code(reply->cmd) != COMBUS_CMD_POLL || !combus_cmd_is_reply(reply->cmd)) {
		return COMBUS_ERR_ARG;
	}
	if (reply->len < 2u) {
		return COMBUS_ERR_LEN;
	}
	*status = reply->data[0];
	*fault = reply->data[1];
	return COMBUS_OK;
}

int combus_parse_identify_reply(const combus_frame_t *reply, combus_identify_info_t *info)
{
	if (reply == NULL || info == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (combus_cmd_code(reply->cmd) != COMBUS_CMD_IDENTIFY ||
	    !combus_cmd_is_reply(reply->cmd)) {
		return COMBUS_ERR_ARG;
	}
	if (reply->len < 20u) {
		return COMBUS_ERR_LEN;
	}

	memset(info, 0, sizeof(*info));
	info->product_id = reply->data[0];
	info->caps = (uint16_t)reply->data[1] | ((uint16_t)reply->data[2] << 8);
	info->zone_mask = reply->data[3];
	info->fw_major = reply->data[4];
	info->fw_minor = reply->data[5];
	info->fw_patch = reply->data[6];
	info->hw_rev = reply->data[7];
	memcpy(info->uid.bytes, &reply->data[8], COMBUS_UID_LEN);
	return COMBUS_OK;
}

bool combus_is_nack(const combus_frame_t *reply, uint8_t *reason_out)
{
	if (reply == NULL || !combus_cmd_is_reply(reply->cmd) ||
	    combus_cmd_code(reply->cmd) != COMBUS_CMD_NACK) {
		return false;
	}
	if (reason_out != NULL) {
		*reason_out = (reply->len > 0u) ? reply->data[0] : 0u;
	}
	return true;
}

bool combus_master_next_poll_addr(combus_master_t *m, uint16_t *addr_out)
{
	size_t scanned;

	if (m == NULL || addr_out == NULL || m->poll_paused || m->table.count == 0u) {
		return false;
	}

	for (scanned = 0; scanned < COMBUS_ADDR_MAX_DEVICES; scanned++) {
		size_t idx = (m->poll_index + scanned) % COMBUS_ADDR_MAX_DEVICES;

		if (m->table.nodes[idx].in_use) {
			*addr_out = m->table.nodes[idx].addr;
			m->poll_index = (idx + 1u) % COMBUS_ADDR_MAX_DEVICES;
			return true;
		}
	}
	return false;
}

void combus_master_note_poll_ok(combus_master_t *m, uint16_t addr,
				uint8_t status, uint8_t fault)
{
	combus_enrolled_node_t *n;

	if (m == NULL) {
		return;
	}
	n = combus_find_by_addr(&m->table, addr);
	if (n == NULL) {
		return;
	}
	n->last_status = status;
	n->last_fault = fault;
	n->link = COMBUS_LINK_ONLINE;
	n->miss_count = 0;
}

void combus_master_note_poll_fail(combus_master_t *m, uint16_t addr)
{
	combus_enrolled_node_t *n;

	if (m == NULL) {
		return;
	}
	n = combus_find_by_addr(&m->table, addr);
	if (n == NULL) {
		return;
	}
	if (n->miss_count < 255u) {
		n->miss_count++;
	}
	if (n->miss_count >= 3u) {
		n->link = COMBUS_LINK_OFFLINE;
	}
}
