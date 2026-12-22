/**
 * @file frame.h
 * @brief COMBUS frame constants and structures (SEN-PRO-001 Rev 0.9).
 *
 * Frame (max 32 octets):
 *   SYNC(2) A5 58 | ADDR_lo ADDR_hi | CMD | LEN | DATA(0..24) | CRC_lo CRC_hi
 *
 * DEC-68/71: no seal; up to 24 unencrypted payload octets.
 * Portable C11 — no Zephyr / OS headers.
 */
#ifndef COMBUS_FRAME_H
#define COMBUS_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COMBUS_SYNC0              0xA5u
#define COMBUS_SYNC1              0x58u
#define COMBUS_MAX_FRAME          32u
#define COMBUS_OVERHEAD           8u   /* sync(2)+hdr(4)+crc(2) */
#define COMBUS_MAX_PAYLOAD        24u  /* DEC-71 */
#define COMBUS_HDR_LEN            4u   /* ADDR(2)+CMD+LEN */

#define COMBUS_CMD_DIR_MASK       0x80u
#define COMBUS_CMD_CODE_MASK      0x7Fu

/* Special addresses (DEC-51 / DEC-61) */
#define COMBUS_ADDR_GENERAL_CALL  0u
#define COMBUS_ADDR_BROADCAST     1u
#define COMBUS_ADDR_CONTROLLER    2u
#define COMBUS_ADDR_UNENROLLED    3u
#define COMBUS_ADDR_FIRST_DEVICE  10u
#define COMBUS_ADDR_MAX_DEVICES   256u

/* Command codes (DEC-73) */
#define COMBUS_CMD_POLL           0x01u
#define COMBUS_CMD_IDENTIFY       0x02u
#define COMBUS_CMD_GET_TELEMETRY  0x03u
#define COMBUS_CMD_GET_EVENTS     0x04u
#define COMBUS_CMD_SET_CONFIG     0x05u
#define COMBUS_CMD_GET_CONFIG     0x06u
#define COMBUS_CMD_LOCATE         0x07u
#define COMBUS_CMD_GET_DIAG       0x08u
#define COMBUS_CMD_RESET          0x09u
#define COMBUS_CMD_FW_BEGIN       0x10u
#define COMBUS_CMD_FW_BLOCK       0x11u
#define COMBUS_CMD_FW_END         0x12u
#define COMBUS_CMD_FW_ACTIVATE    0x13u
#define COMBUS_CMD_SYNC_TIME      0x20u
#define COMBUS_CMD_NACK           0x7Fu

/* NACK reasons */
#define COMBUS_NACK_BAD_CMD       1u
#define COMBUS_NACK_BAD_LEN       2u
#define COMBUS_NACK_BAD_PARAM     3u
#define COMBUS_NACK_BUSY          4u
#define COMBUS_NACK_STATE         5u
#define COMBUS_NACK_AUTH          6u

/* POLL / common STATUS bits (DEC-59) — D0 */
#define COMBUS_STATUS_TAMPER      (1u << 0)
#define COMBUS_STATUS_FAULT       (1u << 1)
#define COMBUS_STATUS_EVT_PEND    (1u << 2)
#define COMBUS_STATUS_ALARM       (1u << 3)
#define COMBUS_STATUS_CFG_REQ     (1u << 4)
#define COMBUS_STATUS_BOOT        (1u << 5)
#define COMBUS_STATUS_ENROLLED    (1u << 6)

/* Product IDs (SEN-PRO-001 §5.3) */
#define COMBUS_PRODUCT_SH008      8u
#define COMBUS_PRODUCT_SH009      9u

/** Provisional SET_CONFIG magic offset for address assignment over addr 3. */
#define COMBUS_CFG_OFFSET_ASSIGN_ADDR  0xFF00u

typedef struct combus_frame {
	uint16_t addr;
	uint8_t  cmd;      /* includes direction bit 7 */
	uint8_t  len;
	uint8_t  data[COMBUS_MAX_PAYLOAD];
} combus_frame_t;

static inline uint8_t combus_cmd_code(uint8_t cmd)
{
	return (uint8_t)(cmd & COMBUS_CMD_CODE_MASK);
}

static inline bool combus_cmd_is_reply(uint8_t cmd)
{
	return (cmd & COMBUS_CMD_DIR_MASK) != 0u;
}

static inline uint8_t combus_cmd_as_reply(uint8_t code)
{
	return (uint8_t)((code & COMBUS_CMD_CODE_MASK) | COMBUS_CMD_DIR_MASK);
}

static inline uint8_t combus_cmd_as_request(uint8_t code)
{
	return (uint8_t)(code & COMBUS_CMD_CODE_MASK);
}

/** Wire length of a fully encoded frame with the given payload length. */
static inline size_t combus_frame_wire_len(uint8_t payload_len)
{
	return (size_t)COMBUS_OVERHEAD + (size_t)payload_len;
}

#ifdef __cplusplus
}
#endif

#endif /* COMBUS_FRAME_H */
