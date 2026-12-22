#include "rs485.h"

#include "sim_nodes.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <errno.h>
#include <string.h>

LOG_MODULE_REGISTER(rs485, CONFIG_LOG_DEFAULT_LEVEL);

#define COMBUS_UART_NODE DT_ALIAS(combus_uart)
#if !DT_NODE_EXISTS(COMBUS_UART_NODE)
#error "Devicetree alias combus-uart is required (board overlay)."
#endif

static const struct device *uart_dev = DEVICE_DT_GET(COMBUS_UART_NODE);

#if DT_NODE_EXISTS(DT_ALIAS(combus_de))
static const struct gpio_dt_spec de_gpio = GPIO_DT_SPEC_GET(DT_ALIAS(combus_de), gpios);
static bool de_ready;
#else
static bool de_ready;
#endif

static combus_stream_t rx_stream;
static struct k_mutex bus_lock;
static uint32_t tx_count;
static uint32_t rx_count;
static uint32_t crc_err_count;
static uint32_t timeout_count;

static void de_set(bool tx_enable)
{
#if DT_NODE_EXISTS(DT_ALIAS(combus_de))
	if (de_ready) {
		gpio_pin_set_dt(&de_gpio, tx_enable ? 1 : 0);
	}
#else
	ARG_UNUSED(tx_enable);
#endif
}

static void drain_rx(void)
{
	uint8_t b;

	while (uart_poll_in(uart_dev, &b) == 0) {
		/* discard */
	}
	combus_stream_reset(&rx_stream);
}

int rs485_init(void)
{
	if (!device_is_ready(uart_dev)) {
		LOG_ERR("COMBUS UART not ready");
		return -ENODEV;
	}

	k_mutex_init(&bus_lock);
	combus_stream_init(&rx_stream);

#if DT_NODE_EXISTS(DT_ALIAS(combus_de))
	if (gpio_is_ready_dt(&de_gpio)) {
		int rc = gpio_pin_configure_dt(&de_gpio, GPIO_OUTPUT_INACTIVE);

		if (rc == 0) {
			de_ready = true;
		} else {
			LOG_WRN("COMBUS DE GPIO configure failed (%d)", rc);
		}
	} else {
		LOG_WRN("COMBUS DE GPIO not ready — HW auto-DE only");
	}
#endif

	de_set(false);
	drain_rx();
	LOG_INF("RS-485 ready on %s @ %u 8N1", uart_dev->name,
		DT_PROP(COMBUS_UART_NODE, current_speed));
	return 0;
}

static int uart_write_all(const uint8_t *buf, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++) {
		uart_poll_out(uart_dev, buf[i]);
	}
	/* Allow last stop bit to leave the wire before dropping DE */
	k_busy_wait(350);
	return 0;
}

int rs485_send_frame(const combus_frame_t *frame)
{
	uint8_t wire[COMBUS_MAX_FRAME];
	int n;

	if (frame == NULL) {
		return -EINVAL;
	}

	n = combus_encode(frame, wire, sizeof(wire));
	if (n < 0) {
		return n;
	}

	k_mutex_lock(&bus_lock, K_FOREVER);
	drain_rx();
	de_set(true);
	uart_write_all(wire, (size_t)n);
	de_set(false);
	tx_count++;
	k_mutex_unlock(&bus_lock);

	/* Internal virtual responders (bench without physical nodes). */
	sim_nodes_on_tx(frame);

	return 0;
}

int rs485_recv_frame(combus_frame_t *frame, int32_t timeout_ms)
{
	int64_t deadline;
	uint8_t b;
	int rc;

	if (frame == NULL) {
		return -EINVAL;
	}

	/* Prefer a simulated reply if one is queued */
	if (sim_nodes_try_recv(frame) == 0) {
		rx_count++;
		return COMBUS_OK;
	}

	deadline = k_uptime_get() + timeout_ms;
	k_mutex_lock(&bus_lock, K_FOREVER);

	while (k_uptime_get() < deadline) {
		if (sim_nodes_try_recv(frame) == 0) {
			rx_count++;
			k_mutex_unlock(&bus_lock);
			return COMBUS_OK;
		}

		rc = uart_poll_in(uart_dev, &b);
		if (rc == 0) {
			rc = combus_stream_feed(&rx_stream, b);
			if (rc == COMBUS_ERR_CRC) {
				crc_err_count++;
			}
			if (rx_stream.frame_ready) {
				rc = combus_stream_take(&rx_stream, frame);
				if (rc == COMBUS_OK) {
					rx_count++;
					k_mutex_unlock(&bus_lock);
					return COMBUS_OK;
				}
				if (rc == COMBUS_ERR_CRC) {
					crc_err_count++;
				}
			}
		} else {
			k_sleep(K_MSEC(1));
		}
	}

	timeout_count++;
	k_mutex_unlock(&bus_lock);
	return -ETIMEDOUT;
}

int rs485_transact(const combus_frame_t *req, combus_frame_t *reply, int32_t timeout_ms)
{
	int rc;
	int attempt;

	if (timeout_ms <= 0) {
		timeout_ms = (int32_t)COMBUS_REPLY_TIMEOUT_MS;
	}

	for (attempt = 0; attempt <= (int)COMBUS_MAX_RETRIES; attempt++) {
		rc = rs485_send_frame(req);
		if (rc != 0) {
			return rc;
		}

		/* General call: no reply expected */
		if (req->addr == COMBUS_ADDR_GENERAL_CALL) {
			return COMBUS_OK;
		}

		rc = rs485_recv_frame(reply, timeout_ms);
		if (rc == COMBUS_OK) {
			if (combus_reply_matches(req, reply)) {
				return COMBUS_OK;
			}
			/* Spurious / late — keep waiting remainder once */
			continue;
		}
	}
	return rc;
}

void rs485_get_counters(uint32_t *tx, uint32_t *rx, uint32_t *crc_err, uint32_t *timeouts)
{
	if (tx) {
		*tx = tx_count;
	}
	if (rx) {
		*rx = rx_count;
	}
	if (crc_err) {
		*crc_err = crc_err_count;
	}
	if (timeouts) {
		*timeouts = timeout_count;
	}
}

int rs485_loopback_test(void)
{
	combus_frame_t req;
	combus_frame_t reply;
	uint8_t wire[COMBUS_MAX_FRAME];
	int n;
	int i;
	uint8_t b;
	combus_stream_t s;
	int64_t deadline;

	combus_req_poll(&req, 10);
	n = combus_encode(&req, wire, sizeof(wire));
	if (n < 0) {
		return n;
	}

	k_mutex_lock(&bus_lock, K_FOREVER);
	drain_rx();
	de_set(true);
	uart_write_all(wire, (size_t)n);
	de_set(false);

	/*
	 * With TX shorted to RX (or transceiver echo), read back the same
	 * frame. On boards without a loopback jumper this times out — that
	 * is reported to the CLI.
	 */
	combus_stream_init(&s);
	deadline = k_uptime_get() + 50;
	while (k_uptime_get() < deadline) {
		if (uart_poll_in(uart_dev, &b) == 0) {
			combus_stream_feed(&s, b);
			if (s.frame_ready) {
				int rc = combus_stream_take(&s, &reply);

				k_mutex_unlock(&bus_lock);
				if (rc != COMBUS_OK) {
					return rc;
				}
				if (reply.addr == req.addr &&
				    combus_cmd_code(reply.cmd) == COMBUS_CMD_POLL) {
					return 0;
				}
				return -EIO;
			}
		} else {
			k_sleep(K_MSEC(1));
		}
	}
	k_mutex_unlock(&bus_lock);
	ARG_UNUSED(i);
	return -ETIMEDOUT;
}
