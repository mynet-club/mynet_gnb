#pragma once
#include "gnb_probe_hooks.h"
#include <stdint.h>

struct _gnb_core_t;
struct _gnb_conf_t;

/* Statically linked product integration. Failure to attach aborts startup.
 * Tick runs only on the primary loop. Stop all workers before detach. */
void gnb_extensions_require_managed(void);
int gnb_extensions_allow_public_index(void);
int gnb_extensions_restore_path(struct _gnb_core_t *core, uint64_t peer);
int gnb_extensions_attach(struct _gnb_core_t *core, struct _gnb_conf_t *conf);
void gnb_extensions_log_ready(struct _gnb_core_t *core);
void gnb_extensions_nodes_ready(struct _gnb_core_t *core);
void gnb_extensions_tick(struct _gnb_core_t *core);
void gnb_extensions_detach(struct _gnb_core_t *core, int restarting);

/* Native relay eligibility is only a candidate check, never a send permit. */
int gnb_extensions_allow_relay(struct _gnb_core_t *core, uint64_t peer);

/* Before worker startup only. Strings borrowed until detach. */
typedef struct {
    const char *directory, *boot_id, *reason;
    int managed, applied;
} gnb_utc_startup_t;
int gnb_extensions_utc_startup(struct _gnb_core_t *core, int require_export,
                               gnb_utc_startup_t *out);
#if defined(GNB_ANDROID_BUILD) && !defined(GNB_NO_UTC)
/* Host confirmed explicit pause before workers start. Valid for this core only. */
int gnb_extensions_utc_pause(struct _gnb_core_t *core);
#endif
/* Caller owns the live core. Safe while workers update the policy. */
int gnb_extensions_utc_usage(struct _gnb_core_t *core, uint64_t *tx, uint64_t *rx);
