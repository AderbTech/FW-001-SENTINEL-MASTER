/**
 * @file sim_nodes.h
 * @brief Internal virtual COMBUS responders for bench testing without nodes.
 */
#ifndef SENTINEL_SIM_NODES_H
#define SENTINEL_SIM_NODES_H

#include "combus/frame.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void sim_nodes_init(void);
void sim_nodes_set_enabled(bool on);
bool sim_nodes_enabled(void);

/** Called after a master TX — may enqueue a reply. */
void sim_nodes_on_tx(const combus_frame_t *req);

/** Non-blocking: pop a queued sim reply into @p out. Returns 0 if available. */
int sim_nodes_try_recv(combus_frame_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SENTINEL_SIM_NODES_H */
