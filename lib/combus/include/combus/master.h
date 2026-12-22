/**
 * @file master.h
 * @brief COMBUS master helpers: request builders, reply parse, enrolled-only poll.
 *
 * Portable C11 — no Zephyr / OS headers.
 */
#ifndef COMBUS_MASTER_H
#define COMBUS_MASTER_H

#include "combus/addr.h"
#include "combus/codec.h"
#include "combus/frame.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Default reply timeout (DEC-106): 15 ms. */
#define COMBUS_REPLY_TIMEOUT_MS 15u

/** Max retries after the first attempt (DEC-56: at most two retries). */
#define COMBUS_MAX_RETRIES 2u

typedef struct combus_stats {
	uint32_t tx_frames;
	uint32_t rx_frames;
	uint32_t crc_errors;
	uint32_t timeouts;
	uint32_t nacks;
	uint32_t retries;
} combus_stats_t;

typedef struct combus_master {
	combus_addr_table_t table;
	combus_stats_t      stats;
	size_t              poll_index; /* round-robin cursor into enrolled slots */
	bool                poll_paused;
} combus_master_t;

void combus_master_init(combus_master_t *m);

/* --- Request builders (fill frame, return 0 or error) --- */

int combus_req_poll(combus_frame_t *f, uint16_t addr);
int combus_req_identify(combus_frame_t *f, uint16_t addr);
int combus_req_locate(combus_frame_t *f, uint16_t addr, uint8_t seconds);
int combus_req_get_telemetry(combus_frame_t *f, uint16_t addr);
int combus_req_sync_time(combus_frame_t *f, uint32_t unix_s, uint16_t ms);
/** Discovery: IDENTIFY on reserved unenrolled address 3. */
int combus_req_discover(combus_frame_t *f);
/**
 * Provisional address assignment over addr 3 (SET_CONFIG magic offset).
 * Payload: assigned_addr (u16 LE).
 */
int combus_req_assign_addr(combus_frame_t *f, uint16_t assigned_addr);

/* --- Reply helpers --- */

bool combus_reply_matches(const combus_frame_t *req, const combus_frame_t *reply);

/** Parse POLL reply: STATUS at D0, FAULT at D1 (DEC-59 / user MVP). */
int combus_parse_poll_reply(const combus_frame_t *reply, uint8_t *status, uint8_t *fault);

typedef struct combus_identify_info {
	uint8_t      product_id;
	uint16_t     caps;
	uint8_t      zone_mask;
	uint8_t      fw_major;
	uint8_t      fw_minor;
	uint8_t      fw_patch;
	uint8_t      hw_rev;
	combus_uid_t uid;
} combus_identify_info_t;

/** IDENTIFY reply is 20 octets (product…uid). */
int combus_parse_identify_reply(const combus_frame_t *reply, combus_identify_info_t *info);

bool combus_is_nack(const combus_frame_t *reply, uint8_t *reason_out);

/**
 * Advance enrolled-only poll cursor (DEC-72).
 * Writes next enrolled address into @p addr_out. Returns false if none / paused.
 */
bool combus_master_next_poll_addr(combus_master_t *m, uint16_t *addr_out);

void combus_master_note_poll_ok(combus_master_t *m, uint16_t addr,
				uint8_t status, uint8_t fault);
void combus_master_note_poll_fail(combus_master_t *m, uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif /* COMBUS_MASTER_H */
