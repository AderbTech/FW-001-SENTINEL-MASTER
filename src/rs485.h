/**
 * @file rs485.h
 * @brief Half-duplex RS-485 UART transport for COMBUS.
 */
#ifndef SENTINEL_RS485_H
#define SENTINEL_RS485_H

#include "combus/codec.h"
#include "combus/frame.h"
#include "combus/master.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int rs485_init(void);

/** Transmit one COMBUS frame (asserts DE, sends, deasserts DE). */
int rs485_send_frame(const combus_frame_t *frame);

/**
 * Wait up to @p timeout_ms for a complete CRC-valid frame.
 * Returns COMBUS_OK or a combus_codec_status_t / -ETIMEDOUT.
 */
int rs485_recv_frame(combus_frame_t *frame, int32_t timeout_ms);

/** Request/response helper with DEC-106 default timeout. */
int rs485_transact(const combus_frame_t *req, combus_frame_t *reply,
		   int32_t timeout_ms);

void rs485_get_counters(uint32_t *tx, uint32_t *rx, uint32_t *crc_err,
			uint32_t *timeouts);

/** UART TX→RX loopback self-test using a valid COMBUS POLL frame. */
int rs485_loopback_test(void);

#ifdef __cplusplus
}
#endif

#endif /* SENTINEL_RS485_H */
