/**
 * @file crc16.h
 * @brief CRC-16/CCITT-FALSE for COMBUS (SEN-PRO-001 Rev 0.9).
 *
 * Poly 0x1021, init 0xFFFF, no reflect, no xorout.
 * CRC covers header + payload only (not SYNC). Sent little-endian on the wire.
 *
 * Portable C11 — no Zephyr / OS headers.
 */
#ifndef COMBUS_CRC16_H
#define COMBUS_CRC16_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Compute CRC-16/CCITT-FALSE over @p data of length @p len. */
uint16_t combus_crc16(const uint8_t *data, size_t len);

/**
 * Incremental update: start with init=0xFFFF, feed header then payload.
 * Returns the updated CRC value.
 */
uint16_t combus_crc16_update(uint16_t crc, const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* COMBUS_CRC16_H */
