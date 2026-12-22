#include "poll_loop.h"
#include "rs485.h"
#include "sim_nodes.h"

#include "combus/combus.h"

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FW_VERSION "0.1.0"

static int hex_nibble(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return 10 + (c - 'a');
	}
	if (c >= 'A' && c <= 'F') {
		return 10 + (c - 'A');
	}
	return -1;
}

static int parse_hex_bytes(const char *hex, uint8_t *out, size_t out_cap, size_t *out_len)
{
	size_t n = 0;
	const char *p = hex;

	while (*p) {
		int hi;
		int lo;

		if (isspace((unsigned char)*p)) {
			p++;
			continue;
		}
		hi = hex_nibble(*p++);
		if (hi < 0 || *p == '\0') {
			return -EINVAL;
		}
		lo = hex_nibble(*p++);
		if (lo < 0) {
			return -EINVAL;
		}
		if (n >= out_cap) {
			return -ENOMEM;
		}
		out[n++] = (uint8_t)((hi << 4) | lo);
	}
	*out_len = n;
	return 0;
}

static void print_frame(const struct shell *sh, const combus_frame_t *f)
{
	size_t i;

	shell_print(sh, "  ADDR=%u CMD=0x%02X LEN=%u", f->addr, f->cmd, f->len);
	if (f->len == 0u) {
		return;
	}
	shell_fprintf(sh, SHELL_NORMAL, "  DATA:");
	for (i = 0; i < f->len; i++) {
		shell_fprintf(sh, SHELL_NORMAL, " %02X", f->data[i]);
	}
	shell_print(sh, "");
}

static int cmd_sentinel_info(const struct shell *sh, size_t argc, char **argv)
{
	uint32_t tx, rx, crc, to;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	rs485_get_counters(&tx, &rx, &crc, &to);
	shell_print(sh, "board:      JC-ESP32P4-M3-DEV");
	shell_print(sh, "soc:        ESP32-P4 (HP dual-core RISC-V)");
	shell_print(sh, "firmware:   Sentinel Master %s", FW_VERSION);
	shell_print(sh, "uptime_ms:  %lld", (long long)k_uptime_get());
	shell_print(sh, "bus:        38400 8N1, reply_timeout=%u ms", COMBUS_REPLY_TIMEOUT_MS);
	shell_print(sh, "poll:       %s", poll_loop_is_paused() ? "paused" : "running");
	shell_print(sh, "sim:        %s", sim_nodes_enabled() ? "on" : "off");
	shell_print(sh, "enrolled:   %u", (unsigned)poll_loop_master()->table.count);
	return 0;
}

static int cmd_combus_status(const struct shell *sh, size_t argc, char **argv)
{
	uint32_t tx, rx, crc, to;
	combus_master_t *m = poll_loop_master();

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	rs485_get_counters(&tx, &rx, &crc, &to);
	shell_print(sh, "tx_frames=%u rx_frames=%u crc_errors=%u timeouts=%u",
		    tx, rx, crc, to);
	shell_print(sh, "master_nacks=%u enrolled=%u poll=%s sim=%s",
		    m->stats.nacks, (unsigned)m->table.count,
		    m->poll_paused ? "paused" : "running",
		    sim_nodes_enabled() ? "on" : "off");
	return 0;
}

static int cmd_combus_nodes(const struct shell *sh, size_t argc, char **argv)
{
	combus_master_t *m = poll_loop_master();
	size_t i;
	unsigned shown = 0;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "ADDR  PRODUCT  LINK     ST FA  UID96");
	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		const combus_enrolled_node_t *n = &m->table.nodes[i];
		char hex[25];
		const char *link;

		if (!n->in_use) {
			continue;
		}
		combus_uid_to_hex(&n->uid, hex);
		switch (n->link) {
		case COMBUS_LINK_ONLINE:
			link = "online";
			break;
		case COMBUS_LINK_OFFLINE:
			link = "offline";
			break;
		default:
			link = "unknown";
			break;
		}
		shell_print(sh, "%-4u  %-7u  %-8s %02X %02X  %s",
			    n->addr, n->product_id, link, n->last_status, n->last_fault, hex);
		shown++;
	}
	if (shown == 0u) {
		shell_print(sh, "(none enrolled)");
	}
	return 0;
}

static int cmd_combus_discover(const struct shell *sh, size_t argc, char **argv)
{
	combus_frame_t req;
	combus_frame_t reply;
	combus_identify_info_t id;
	char hex[25];
	int rc;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	combus_req_discover(&req);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_error(sh, "no unenrolled node on address 3 (rc=%d)", rc);
		return rc;
	}
	if (combus_parse_identify_reply(&reply, &id) != COMBUS_OK) {
		shell_error(sh, "bad IDENTIFY reply");
		print_frame(sh, &reply);
		return -EIO;
	}
	combus_uid_to_hex(&id.uid, hex);
	shell_print(sh, "discovered product=%u fw=%u.%u.%u hw=%u uid=%s",
		    id.product_id, id.fw_major, id.fw_minor, id.fw_patch, id.hw_rev, hex);
	return 0;
}

static int cmd_combus_enroll(const struct shell *sh, size_t argc, char **argv)
{
	combus_master_t *m = poll_loop_master();
	combus_uid_t uid;
	uint16_t prefer = 0;
	uint16_t assigned;
	uint8_t product = 0;
	combus_frame_t req;
	combus_frame_t reply;
	int rc;

	if (argc < 2) {
		shell_error(sh, "usage: combus enroll <uid96_hex> [addr]");
		return -EINVAL;
	}
	if (combus_uid_from_hex(argv[1], &uid) != 0) {
		shell_error(sh, "invalid 96-bit UID hex");
		return -EINVAL;
	}
	if (argc >= 3) {
		prefer = (uint16_t)strtoul(argv[2], NULL, 0);
	}

	/* Try to learn product via discover if sim/node answers */
	combus_req_discover(&req);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc == COMBUS_OK) {
		combus_identify_info_t id;

		if (combus_parse_identify_reply(&reply, &id) == COMBUS_OK &&
		    combus_uid_equal(&id.uid, &uid)) {
			product = id.product_id;
		}
	}

	assigned = combus_enrol(&m->table, &uid, product, prefer);
	if (assigned == 0u) {
		shell_error(sh, "enrol failed (addr in use or table full)");
		return -EEXIST;
	}

	combus_req_assign_addr(&req, assigned);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_warn(sh, "assigned locally to %u but node did not ACK (rc=%d)",
			   assigned, rc);
	} else {
		shell_print(sh, "enrolled uid -> addr %u", assigned);
	}
	return 0;
}

static int do_poll_one(const struct shell *sh, uint16_t addr)
{
	combus_frame_t req;
	combus_frame_t reply;
	uint8_t status;
	uint8_t fault;
	int rc;

	combus_req_poll(&req, addr);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_error(sh, "poll %u failed rc=%d", addr, rc);
		combus_master_note_poll_fail(poll_loop_master(), addr);
		return rc;
	}
	if (combus_parse_poll_reply(&reply, &status, &fault) == COMBUS_OK) {
		shell_print(sh, "addr %u STATUS=0x%02X FAULT=0x%02X", addr, status, fault);
		combus_master_note_poll_ok(poll_loop_master(), addr, status, fault);
	} else {
		print_frame(sh, &reply);
	}
	return 0;
}

static int cmd_combus_poll(const struct shell *sh, size_t argc, char **argv)
{
	uint16_t addr;

	if (argc < 2) {
		shell_error(sh, "usage: combus poll <addr>");
		return -EINVAL;
	}
	addr = (uint16_t)strtoul(argv[1], NULL, 0);
	return do_poll_one(sh, addr);
}

static int cmd_combus_poll_all(const struct shell *sh, size_t argc, char **argv)
{
	combus_master_t *m = poll_loop_master();
	size_t i;
	unsigned n = 0;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		if (!m->table.nodes[i].in_use) {
			continue;
		}
		(void)do_poll_one(sh, m->table.nodes[i].addr);
		n++;
	}
	if (n == 0u) {
		shell_print(sh, "no enrolled nodes");
	}
	return 0;
}

static int cmd_combus_identify(const struct shell *sh, size_t argc, char **argv)
{
	combus_frame_t req;
	combus_frame_t reply;
	combus_identify_info_t id;
	char hex[25];
	uint16_t addr;
	int rc;

	if (argc < 2) {
		shell_error(sh, "usage: combus identify <addr>");
		return -EINVAL;
	}
	addr = (uint16_t)strtoul(argv[1], NULL, 0);
	combus_req_identify(&req, addr);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_error(sh, "identify failed rc=%d", rc);
		return rc;
	}
	if (combus_parse_identify_reply(&reply, &id) != COMBUS_OK) {
		print_frame(sh, &reply);
		return -EIO;
	}
	combus_uid_to_hex(&id.uid, hex);
	shell_print(sh, "product=%u caps=0x%04X zone=0x%02X fw=%u.%u.%u hw=%u uid=%s",
		    id.product_id, id.caps, id.zone_mask,
		    id.fw_major, id.fw_minor, id.fw_patch, id.hw_rev, hex);
	return 0;
}

static int cmd_combus_locate(const struct shell *sh, size_t argc, char **argv)
{
	combus_frame_t req;
	combus_frame_t reply;
	uint16_t addr;
	uint8_t seconds = 5;
	int rc;

	if (argc < 2) {
		shell_error(sh, "usage: combus locate <addr> [seconds]");
		return -EINVAL;
	}
	addr = (uint16_t)strtoul(argv[1], NULL, 0);
	if (argc >= 3) {
		seconds = (uint8_t)strtoul(argv[2], NULL, 0);
	}
	combus_req_locate(&req, addr, seconds);
	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_error(sh, "locate failed rc=%d", rc);
		return rc;
	}
	shell_print(sh, "locate ACK from %u", reply.addr);
	return 0;
}

static int cmd_combus_loopback(const struct shell *sh, size_t argc, char **argv)
{
	int rc;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	rc = rs485_loopback_test();
	if (rc == 0) {
		shell_print(sh, "loopback OK (echoed COMBUS POLL frame)");
	} else {
		shell_error(sh, "loopback failed rc=%d (tie TX-RX or use onboard echo)", rc);
	}
	return rc;
}

static int cmd_combus_raw(const struct shell *sh, size_t argc, char **argv)
{
	uint8_t wire[COMBUS_MAX_FRAME];
	size_t wire_len = 0;
	combus_frame_t req;
	combus_frame_t reply;
	int rc;
	size_t i;

	if (argc < 2) {
		shell_error(sh, "usage: combus raw <hex bytes of full frame or header+payload>");
		return -EINVAL;
	}
	rc = parse_hex_bytes(argv[1], wire, sizeof(wire), &wire_len);
	if (rc != 0) {
		shell_error(sh, "bad hex");
		return rc;
	}

	if (wire_len >= 2 && wire[0] == COMBUS_SYNC0 && wire[1] == COMBUS_SYNC1) {
		rc = combus_decode(wire, wire_len, &req);
		if (rc != COMBUS_OK) {
			shell_error(sh, "decode failed %d", rc);
			return rc;
		}
	} else {
		/* Treat as ADDR_lo ADDR_hi CMD LEN [DATA...] and encode */
		if (wire_len < 4) {
			shell_error(sh, "need at least ADDR CMD LEN");
			return -EINVAL;
		}
		memset(&req, 0, sizeof(req));
		req.addr = (uint16_t)wire[0] | ((uint16_t)wire[1] << 8);
		req.cmd = wire[2];
		req.len = wire[3];
		if ((size_t)req.len + 4u != wire_len) {
			shell_error(sh, "LEN mismatch");
			return -EINVAL;
		}
		memcpy(req.data, &wire[4], req.len);
	}

	rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
	if (rc != COMBUS_OK) {
		shell_error(sh, "no reply rc=%d", rc);
		return rc;
	}
	shell_print(sh, "reply:");
	print_frame(sh, &reply);
	{
		uint8_t out[COMBUS_MAX_FRAME];
		int n = combus_encode(&reply, out, sizeof(out));

		shell_fprintf(sh, SHELL_NORMAL, "hex:");
		for (i = 0; i < (size_t)n; i++) {
			shell_fprintf(sh, SHELL_NORMAL, " %02X", out[i]);
		}
		shell_print(sh, "");
	}
	return 0;
}

static int cmd_combus_sim(const struct shell *sh, size_t argc, char **argv)
{
	if (argc < 2) {
		shell_print(sh, "sim is %s", sim_nodes_enabled() ? "on" : "off");
		return 0;
	}
	if (strcmp(argv[1], "on") == 0) {
		sim_nodes_set_enabled(true);
		shell_print(sh, "sim on — virtual SH008@10, SH009@11, unenrolled@3");
		shell_print(sh, "tip: enroll the sim nodes or poll 10/11 after combus enroll");
	} else if (strcmp(argv[1], "off") == 0) {
		sim_nodes_set_enabled(false);
		shell_print(sh, "sim off");
	} else {
		shell_error(sh, "usage: combus sim <on|off>");
		return -EINVAL;
	}
	return 0;
}

static int cmd_combus_pause(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	poll_loop_set_paused(true);
	shell_print(sh, "background poll paused");
	return 0;
}

static int cmd_combus_resume(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	poll_loop_set_paused(false);
	shell_print(sh, "background poll resumed");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(sub_sentinel,
	SHELL_CMD(info, NULL, "Board / firmware / bus info", cmd_sentinel_info),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(sentinel, &sub_sentinel, "Sentinel master commands", NULL);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_combus,
	SHELL_CMD(status, NULL, "TX/RX counters and enrol count", cmd_combus_status),
	SHELL_CMD(nodes, NULL, "List enrolled UID -> addr", cmd_combus_nodes),
	SHELL_CMD(discover, NULL, "Query unenrolled address 3", cmd_combus_discover),
	SHELL_CMD_ARG(enroll, NULL, "Enrol <uid96_hex> [addr]", cmd_combus_enroll, 2, 1),
	SHELL_CMD_ARG(poll, NULL, "Poll one address", cmd_combus_poll, 2, 0),
	SHELL_CMD(poll_all, NULL, "Poll all enrolled nodes", cmd_combus_poll_all),
	SHELL_CMD_ARG(identify, NULL, "IDENTIFY <addr>", cmd_combus_identify, 2, 0),
	SHELL_CMD_ARG(locate, NULL, "LOCATE <addr> [seconds]", cmd_combus_locate, 2, 1),
	SHELL_CMD(loopback, NULL, "RS-485 TX-RX loopback self-test", cmd_combus_loopback),
	SHELL_CMD_ARG(raw, NULL, "Send raw hex frame / inspect reply", cmd_combus_raw, 2, 0),
	SHELL_CMD_ARG(sim, NULL, "Toggle virtual responder nodes", cmd_combus_sim, 1, 1),
	SHELL_CMD(pause, NULL, "Pause background enrolled poll loop", cmd_combus_pause),
	SHELL_CMD(resume, NULL, "Resume background enrolled poll loop", cmd_combus_resume),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(combus, &sub_combus, "COMBUS master / RS-485 commands", NULL);
