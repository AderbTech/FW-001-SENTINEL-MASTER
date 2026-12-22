/**
 * @file codec.h
 * @brief Encode / decode / stream-resync COMBUS frames (SEN-PRO-001 Rev 0.9).
 *
 * Portable C11 — no Zephyr / OS headers.
 */
#ifndef COMBUS_CODEC_H
#define COMBUS_CODEC_H

#include "combus/frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum combus_codec_status {
	COMBUS_OK = 0,
	COMBUS_ERR_ARG = -1,
	COMBUS_ERR_LEN = -2,
	COMBUS_ERR_CRC = -3,
	COMBUS_ERR_SYNC = -4,
	COMBUS_ERR_SHORT = -5,
	COMBUS_ERR_OVERFLOW = -6,
} combus_codec_status_t;

/**
 * Encode @p frame into @p out (capacity @p out_cap).
 * On success returns wire length (>0). On error returns negative combus_codec_status_t.
 */
int combus_encode(const combus_frame_t *frame, uint8_t *out, size_t out_cap);

/**
 * Decode a complete frame from @p in of length @p in_len into @p frame.
 * Expects sync at offset 0. Verifies CRC.
 */
int combus_decode(const uint8_t *in, size_t in_len, combus_frame_t *frame);

/**
 * Byte-stream receiver with resync on A5 58.
 * Feed bytes with combus_stream_feed(); when a full valid frame is ready,
 * combus_stream_take() copies it out.
 */
typedef struct combus_stream {
	uint8_t buf[COMBUS_MAX_FRAME];
	size_t  len;
	bool    syncing; /* true while hunting for A5 */
	bool    have_a5; /* saw A5, waiting for 58 */
	bool    frame_ready;
} combus_stream_t;

void combus_stream_init(combus_stream_t *s);

/**
 * Feed one byte. Returns COMBUS_OK normally, COMBUS_OK with frame_ready set
 * when a complete CRC-valid frame is buffered, or COMBUS_ERR_CRC if a
 * candidate frame failed CRC (stream resets to hunt).
 */
int combus_stream_feed(combus_stream_t *s, uint8_t byte);

/** If a frame is ready, decode into @p frame and clear ready. Else COMBUS_ERR_SHORT. */
int combus_stream_take(combus_stream_t *s, combus_frame_t *frame);

/** Reset stream state (e.g. after idle gap). */
void combus_stream_reset(combus_stream_t *s);

#ifdef __cplusplus
}
#endif

#endif /* COMBUS_CODEC_H */
