#include "combus/codec.h"
#include "combus/crc16.h"

#include <string.h>

int combus_encode(const combus_frame_t *frame, uint8_t *out, size_t out_cap)
{
	size_t wire;
	uint16_t crc;
	uint8_t hdr[COMBUS_HDR_LEN];

	if (frame == NULL || out == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (frame->len > COMBUS_MAX_PAYLOAD) {
		return COMBUS_ERR_LEN;
	}

	wire = combus_frame_wire_len(frame->len);
	if (out_cap < wire) {
		return COMBUS_ERR_OVERFLOW;
	}

	out[0] = COMBUS_SYNC0;
	out[1] = COMBUS_SYNC1;
	out[2] = (uint8_t)(frame->addr & 0xFFu);
	out[3] = (uint8_t)((frame->addr >> 8) & 0xFFu);
	out[4] = frame->cmd;
	out[5] = frame->len;

	if (frame->len > 0u) {
		memcpy(&out[6], frame->data, frame->len);
	}

	hdr[0] = out[2];
	hdr[1] = out[3];
	hdr[2] = out[4];
	hdr[3] = out[5];
	crc = combus_crc16_update(0xFFFFu, hdr, COMBUS_HDR_LEN);
	crc = combus_crc16_update(crc, frame->data, frame->len);

	out[6u + frame->len] = (uint8_t)(crc & 0xFFu);
	out[7u + frame->len] = (uint8_t)((crc >> 8) & 0xFFu);

	return (int)wire;
}

int combus_decode(const uint8_t *in, size_t in_len, combus_frame_t *frame)
{
	uint8_t len;
	size_t wire;
	uint16_t crc_calc;
	uint16_t crc_wire;
	uint8_t hdr[COMBUS_HDR_LEN];

	if (in == NULL || frame == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (in_len < COMBUS_OVERHEAD) {
		return COMBUS_ERR_SHORT;
	}
	if (in[0] != COMBUS_SYNC0 || in[1] != COMBUS_SYNC1) {
		return COMBUS_ERR_SYNC;
	}

	len = in[5];
	if (len > COMBUS_MAX_PAYLOAD) {
		return COMBUS_ERR_LEN;
	}

	wire = combus_frame_wire_len(len);
	if (in_len < wire) {
		return COMBUS_ERR_SHORT;
	}

	hdr[0] = in[2];
	hdr[1] = in[3];
	hdr[2] = in[4];
	hdr[3] = in[5];
	crc_calc = combus_crc16_update(0xFFFFu, hdr, COMBUS_HDR_LEN);
	crc_calc = combus_crc16_update(crc_calc, &in[6], len);
	crc_wire = (uint16_t)in[6u + len] | ((uint16_t)in[7u + len] << 8);

	if (crc_calc != crc_wire) {
		return COMBUS_ERR_CRC;
	}

	memset(frame, 0, sizeof(*frame));
	frame->addr = (uint16_t)in[2] | ((uint16_t)in[3] << 8);
	frame->cmd = in[4];
	frame->len = len;
	if (len > 0u) {
		memcpy(frame->data, &in[6], len);
	}
	return COMBUS_OK;
}

void combus_stream_init(combus_stream_t *s)
{
	if (s == NULL) {
		return;
	}
	memset(s, 0, sizeof(*s));
	s->syncing = true;
}

void combus_stream_reset(combus_stream_t *s)
{
	combus_stream_init(s);
}

static void stream_start_frame(combus_stream_t *s)
{
	s->buf[0] = COMBUS_SYNC0;
	s->buf[1] = COMBUS_SYNC1;
	s->len = 2u;
	s->syncing = false;
	s->have_a5 = false;
	s->frame_ready = false;
}

int combus_stream_feed(combus_stream_t *s, uint8_t byte)
{
	size_t need;

	if (s == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (s->frame_ready) {
		return COMBUS_OK;
	}

	if (s->syncing) {
		if (!s->have_a5) {
			if (byte == COMBUS_SYNC0) {
				s->have_a5 = true;
			}
			return COMBUS_OK;
		}
		if (byte == COMBUS_SYNC1) {
			stream_start_frame(s);
			return COMBUS_OK;
		}
		/* A5 followed by non-58: if that byte is A5, stay armed */
		s->have_a5 = (byte == COMBUS_SYNC0);
		return COMBUS_OK;
	}

	if (s->len >= COMBUS_MAX_FRAME) {
		combus_stream_reset(s);
		if (byte == COMBUS_SYNC0) {
			s->have_a5 = true;
		}
		return COMBUS_ERR_OVERFLOW;
	}

	s->buf[s->len++] = byte;

	if (s->len < 6u) {
		return COMBUS_OK;
	}

	need = combus_frame_wire_len(s->buf[5]);
	if (s->buf[5] > COMBUS_MAX_PAYLOAD) {
		combus_stream_reset(s);
		if (byte == COMBUS_SYNC0) {
			s->have_a5 = true;
		}
		return COMBUS_ERR_LEN;
	}

	if (s->len < need) {
		return COMBUS_OK;
	}

	/* Candidate complete — verify CRC without allocating a frame */
	{
		combus_frame_t tmp;
		int rc = combus_decode(s->buf, s->len, &tmp);

		if (rc == COMBUS_OK) {
			s->frame_ready = true;
			return COMBUS_OK;
		}
		if (rc == COMBUS_ERR_CRC) {
			combus_stream_reset(s);
			return COMBUS_ERR_CRC;
		}
		combus_stream_reset(s);
		return rc;
	}
}

int combus_stream_take(combus_stream_t *s, combus_frame_t *frame)
{
	int rc;

	if (s == NULL || frame == NULL) {
		return COMBUS_ERR_ARG;
	}
	if (!s->frame_ready) {
		return COMBUS_ERR_SHORT;
	}

	rc = combus_decode(s->buf, s->len, frame);
	combus_stream_reset(s);
	return rc;
}
