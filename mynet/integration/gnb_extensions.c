#include <string.h>
#include "gnb.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#include "gnb_utc_service.h"

void gnb_extensions_require_managed(void) {
    gnb_utc_require_managed();
}

int gnb_extensions_allow_public_index(void) {
    return gnb_utc_index_allowed();
}

int gnb_extensions_restore_path(gnb_core_t *core, uint64_t peer) {
    /* Managed peers must be probed again after a hot restart. */
    return !gnb_utc_managed_peer(core->utc_policy, peer);
}

int gnb_extensions_attach(gnb_core_t *core, gnb_conf_t *conf) {
    return gnb_utc_attach(core, conf);
}

void gnb_extensions_log_ready(gnb_core_t *core) {
    gnb_proxy_cfg_load(core, core->conf->conf_dir);
}

void gnb_extensions_nodes_ready(gnb_core_t *core) {
    if (core->utc_policy)
        gnb_utc_bind_nodes(core->utc_policy, core->ctl_block->node_zone);
}

void gnb_extensions_tick(gnb_core_t *core) {
    /* Receive-only gateways must refresh ingress even with an idle TUN. */
    gnb_proxy_cfg_reload_if_changed(core);
    if (core->utc_service) gnb_utc_service_poll(core->utc_service);
}

void gnb_extensions_detach(gnb_core_t *core, int restarting) {
    gnb_utc_detach(core, restarting);
}

int gnb_extensions_allow_relay(gnb_core_t *core, uint64_t peer) {
#ifdef GNB_ANDROID_BUILD
    /* Mobile NAT can suppress direct PONG. Only native paths may fall back. */
    if (!core || gnb_utc_action(core, peer) != GNB_UTC_NATIVE) return 0;
    return core->select_fwd_node ||
           (core->fwdu0_address_ring.address_list && core->fwdu0_address_ring.address_list->num);
#else
    (void)core;
    (void)peer;
    return 0;
#endif
}

int gnb_extensions_utc_startup(gnb_core_t *core, int require_export,
                               gnb_utc_startup_t *out) {
    gnb_utc_service_t *svc = core ? core->utc_service : NULL;
    if (!svc || !out) return -1;
    if (require_export) svc->require_local_export = 1;
    out->directory = svc->directory;
    out->boot_id = svc->boot_id;
    out->reason = svc->reason;
    out->managed = svc->managed;
    out->applied = svc->managed && !svc->fault && !strcmp(svc->reason, "APPLIED");
    return 0;
}

int gnb_extensions_utc_usage(gnb_core_t *core, uint64_t *tx, uint64_t *rx) {
    gnb_utc_table_t *table = core ? core->utc_policy : NULL;
    if (!table || !tx || !rx) return -1;
    *tx = *rx = 0;
    pthread_mutex_lock(&table->lock);
    for (size_t i = 0; i < table->count; ++i) {
        *tx += table->entries[i].tx_bytes;
        *rx += table->entries[i].rx_bytes;
    }
    pthread_mutex_unlock(&table->lock);
    return 0;
}
