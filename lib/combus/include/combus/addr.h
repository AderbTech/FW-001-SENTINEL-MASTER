/**
 * @file addr.h
 * @brief Serial-number addressing helpers (DEC-61/69/70/72/123).
 *
 * Portable C11 — no Zephyr / OS headers. No DIP-switch addressing.
 */
#ifndef COMBUS_ADDR_H
#define COMBUS_ADDR_H

#include "combus/frame.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COMBUS_UID_LEN 12u /* 96-bit STM32 unique ID */

typedef struct combus_uid {
	uint8_t bytes[COMBUS_UID_LEN];
} combus_uid_t;

typedef enum combus_node_link {
	COMBUS_LINK_UNKNOWN = 0,
	COMBUS_LINK_ONLINE,
	COMBUS_LINK_OFFLINE,
} combus_node_link_t;

typedef struct combus_enrolled_node {
	combus_uid_t uid;
	uint16_t     addr;      /* >= COMBUS_ADDR_FIRST_DEVICE */
	uint8_t      product_id;
	uint8_t      last_status; /* D0 */
	uint8_t      last_fault;  /* D1 */
	combus_node_link_t link;
	uint8_t      miss_count;  /* consecutive failed polls */
	bool         in_use;
} combus_enrolled_node_t;

typedef struct combus_addr_table {
	combus_enrolled_node_t nodes[COMBUS_ADDR_MAX_DEVICES];
	uint16_t next_free; /* next candidate address (>= 10) */
	size_t   count;
} combus_addr_table_t;

void combus_addr_table_init(combus_addr_table_t *t);

bool combus_uid_equal(const combus_uid_t *a, const combus_uid_t *b);

/** Parse 24 hex chars (optionally with separators) into a 96-bit UID. */
int combus_uid_from_hex(const char *hex, combus_uid_t *out);

/** Format UID as 24 lowercase hex chars into @p out (need 25 bytes). */
void combus_uid_to_hex(const combus_uid_t *uid, char out[25]);

/**
 * Allocate next free bus address from 10 upward.
 * Returns 0 on failure (table full), else the assigned address.
 */
uint16_t combus_addr_alloc(combus_addr_table_t *t);

bool combus_addr_is_free(const combus_addr_table_t *t, uint16_t addr);

/**
 * Enrol a node by UID. If @p prefer_addr is 0, allocate next free >= 10.
 * If prefer_addr != 0, use it if free and >= 10.
 * Returns assigned address, or 0 on failure.
 */
uint16_t combus_enrol(combus_addr_table_t *t, const combus_uid_t *uid,
		      uint8_t product_id, uint16_t prefer_addr);

bool combus_unenrol(combus_addr_table_t *t, uint16_t addr);

combus_enrolled_node_t *combus_find_by_addr(combus_addr_table_t *t, uint16_t addr);
combus_enrolled_node_t *combus_find_by_uid(combus_addr_table_t *t, const combus_uid_t *uid);

const combus_enrolled_node_t *combus_find_by_addr_c(const combus_addr_table_t *t,
						    uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif /* COMBUS_ADDR_H */
