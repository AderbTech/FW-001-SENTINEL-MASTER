#include "poll_loop.h"

#include "rs485.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(poll_loop, CONFIG_LOG_DEFAULT_LEVEL);

static combus_master_t *g_master;
static struct k_thread poll_thread;
static K_THREAD_STACK_DEFINE(poll_stack, 4096);
static k_tid_t poll_tid;

static void poll_thread_fn(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	while (1) {
		uint16_t addr;
		combus_frame_t req;
		combus_frame_t reply;
		uint8_t status;
		uint8_t fault;
		int rc;

		if (g_master == NULL || g_master->poll_paused) {
			k_sleep(K_MSEC(50));
			continue;
		}

		if (!combus_master_next_poll_addr(g_master, &addr)) {
			k_sleep(K_MSEC(20));
			continue;
		}

		combus_req_poll(&req, addr);
		rc = rs485_transact(&req, &reply, COMBUS_REPLY_TIMEOUT_MS);
		if (rc == COMBUS_OK) {
			uint8_t reason;

			g_master->stats.rx_frames++;
			if (combus_is_nack(&reply, &reason)) {
				g_master->stats.nacks++;
				combus_master_note_poll_fail(g_master, addr);
			} else if (combus_parse_poll_reply(&reply, &status, &fault) == COMBUS_OK) {
				combus_master_note_poll_ok(g_master, addr, status, fault);
			}
		} else {
			g_master->stats.timeouts++;
			combus_master_note_poll_fail(g_master, addr);
		}
		g_master->stats.tx_frames++;

		/* Small gap between enrolled polls */
		k_sleep(K_MSEC(5));
	}
}

void poll_loop_init(combus_master_t *master)
{
	g_master = master;
}

void poll_loop_start(void)
{
	poll_tid = k_thread_create(&poll_thread, poll_stack,
				   K_THREAD_STACK_SIZEOF(poll_stack),
				   poll_thread_fn, NULL, NULL, NULL,
				   K_PRIO_PREEMPT(8), 0, K_NO_WAIT);
	k_thread_name_set(poll_tid, "combus_poll");
}

void poll_loop_set_paused(bool paused)
{
	if (g_master != NULL) {
		g_master->poll_paused = paused;
	}
}

bool poll_loop_is_paused(void)
{
	return g_master != NULL && g_master->poll_paused;
}

combus_master_t *poll_loop_master(void)
{
	return g_master;
}
