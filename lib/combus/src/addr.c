#include "combus/addr.h"

#include <ctype.h>
#include <string.h>

void combus_addr_table_init(combus_addr_table_t *t)
{
	if (t == NULL) {
		return;
	}
	memset(t, 0, sizeof(*t));
	t->next_free = COMBUS_ADDR_FIRST_DEVICE;
}

bool combus_uid_equal(const combus_uid_t *a, const combus_uid_t *b)
{
	if (a == NULL || b == NULL) {
		return false;
	}
	return memcmp(a->bytes, b->bytes, COMBUS_UID_LEN) == 0;
}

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

int combus_uid_from_hex(const char *hex, combus_uid_t *out)
{
	size_t i = 0;
	const char *p;

	if (hex == NULL || out == NULL) {
		return -1;
	}

	memset(out, 0, sizeof(*out));
	p = hex;
	while (*p != '\0' && i < COMBUS_UID_LEN) {
		int hi;
		int lo;

		if (*p == ':' || *p == '-' || *p == ' ') {
			p++;
			continue;
		}
		hi = hex_nibble(*p++);
		if (hi < 0 || *p == '\0') {
			return -1;
		}
		lo = hex_nibble(*p++);
		if (lo < 0) {
			return -1;
		}
		out->bytes[i++] = (uint8_t)((hi << 4) | lo);
	}

	/* Consume trailing separators */
	while (*p == ':' || *p == '-' || *p == ' ') {
		p++;
	}

	if (i != COMBUS_UID_LEN || *p != '\0') {
		return -1;
	}
	return 0;
}

void combus_uid_to_hex(const combus_uid_t *uid, char out[25])
{
	static const char *digits = "0123456789abcdef";
	size_t i;

	if (uid == NULL || out == NULL) {
		return;
	}
	for (i = 0; i < COMBUS_UID_LEN; i++) {
		out[i * 2u] = digits[(uid->bytes[i] >> 4) & 0x0Fu];
		out[i * 2u + 1u] = digits[uid->bytes[i] & 0x0Fu];
	}
	out[24] = '\0';
}

bool combus_addr_is_free(const combus_addr_table_t *t, uint16_t addr)
{
	size_t i;

	if (t == NULL || addr < COMBUS_ADDR_FIRST_DEVICE) {
		return false;
	}
	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		if (t->nodes[i].in_use && t->nodes[i].addr == addr) {
			return false;
		}
	}
	return true;
}

uint16_t combus_addr_alloc(combus_addr_table_t *t)
{
	uint16_t start;
	uint16_t a;

	if (t == NULL) {
		return 0;
	}
	if (t->count >= COMBUS_ADDR_MAX_DEVICES) {
		return 0;
	}

	if (t->next_free < COMBUS_ADDR_FIRST_DEVICE) {
		t->next_free = COMBUS_ADDR_FIRST_DEVICE;
	}

	start = t->next_free;
	a = start;
	do {
		if (combus_addr_is_free(t, a)) {
			t->next_free = (uint16_t)(a + 1u);
			return a;
		}
		a++;
		if (a < COMBUS_ADDR_FIRST_DEVICE) {
			a = COMBUS_ADDR_FIRST_DEVICE;
		}
		/* wrap search within a practical 16-bit device range */
		if (a > (COMBUS_ADDR_FIRST_DEVICE + COMBUS_ADDR_MAX_DEVICES + 32u)) {
			a = COMBUS_ADDR_FIRST_DEVICE;
		}
	} while (a != start);

	return 0;
}

static combus_enrolled_node_t *alloc_slot(combus_addr_table_t *t)
{
	size_t i;

	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		if (!t->nodes[i].in_use) {
			return &t->nodes[i];
		}
	}
	return NULL;
}

uint16_t combus_enrol(combus_addr_table_t *t, const combus_uid_t *uid,
		      uint8_t product_id, uint16_t prefer_addr)
{
	combus_enrolled_node_t *existing;
	combus_enrolled_node_t *slot;
	uint16_t addr;

	if (t == NULL || uid == NULL) {
		return 0;
	}

	existing = combus_find_by_uid(t, uid);
	if (existing != NULL) {
		existing->product_id = product_id;
		return existing->addr;
	}

	if (prefer_addr != 0u) {
		if (prefer_addr < COMBUS_ADDR_FIRST_DEVICE ||
		    !combus_addr_is_free(t, prefer_addr)) {
			return 0;
		}
		addr = prefer_addr;
	} else {
		addr = combus_addr_alloc(t);
		if (addr == 0u) {
			return 0;
		}
	}

	slot = alloc_slot(t);
	if (slot == NULL) {
		return 0;
	}

	memset(slot, 0, sizeof(*slot));
	slot->uid = *uid;
	slot->addr = addr;
	slot->product_id = product_id;
	slot->link = COMBUS_LINK_UNKNOWN;
	slot->in_use = true;
	t->count++;
	return addr;
}

bool combus_unenrol(combus_addr_table_t *t, uint16_t addr)
{
	combus_enrolled_node_t *n = combus_find_by_addr(t, addr);

	if (n == NULL) {
		return false;
	}
	memset(n, 0, sizeof(*n));
	if (t->count > 0u) {
		t->count--;
	}
	return true;
}

combus_enrolled_node_t *combus_find_by_addr(combus_addr_table_t *t, uint16_t addr)
{
	size_t i;

	if (t == NULL) {
		return NULL;
	}
	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		if (t->nodes[i].in_use && t->nodes[i].addr == addr) {
			return &t->nodes[i];
		}
	}
	return NULL;
}

const combus_enrolled_node_t *combus_find_by_addr_c(const combus_addr_table_t *t,
						    uint16_t addr)
{
	return combus_find_by_addr((combus_addr_table_t *)t, addr);
}

combus_enrolled_node_t *combus_find_by_uid(combus_addr_table_t *t, const combus_uid_t *uid)
{
	size_t i;

	if (t == NULL || uid == NULL) {
		return NULL;
	}
	for (i = 0; i < COMBUS_ADDR_MAX_DEVICES; i++) {
		if (t->nodes[i].in_use && combus_uid_equal(&t->nodes[i].uid, uid)) {
			return &t->nodes[i];
		}
	}
	return NULL;
}
