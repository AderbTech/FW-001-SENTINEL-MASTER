#ifndef SENTINEL_POLL_LOOP_H
#define SENTINEL_POLL_LOOP_H

#include "combus/master.h"

#ifdef __cplusplus
extern "C" {
#endif

void poll_loop_init(combus_master_t *master);
void poll_loop_start(void);
void poll_loop_set_paused(bool paused);
bool poll_loop_is_paused(void);
combus_master_t *poll_loop_master(void);

#ifdef __cplusplus
}
#endif

#endif /* SENTINEL_POLL_LOOP_H */
