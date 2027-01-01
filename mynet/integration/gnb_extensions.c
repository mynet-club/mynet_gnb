#include <string.h>
#include "gnb.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#ifdef GNB_NO_UTC
#include "gnb_utc.h"
#include "gnb_managed_state.h"
#else
#include "gnb_utc_service.h"
#endif

#ifndef GNB_NO_PROXY
void gnb_extensions_log_ready(gnb_core_t *core) {
    gnb_proxy_cfg_load(core, core->conf->conf_dir);
}
#else
void gnb_extensions_log_ready(gnb_core_t *core) { (void)core; }
void gnb_proxy_cfg_reload_if_changed(gnb_core_t *core) { (void)core; }
gnb_proxy_cfg_t *gnb_proxy_cfg_active(void) { return NULL; }
int gnb_proxy_enabled(void) { return 0; }
int gnb_proxy_is_client(void) { return 0; }
int gnb_proxy_exit_ready(gnb_core_t *core, gnb_uuid_t id) { (void)core; (void)id; return 0; }
int gnb_proxy_ingress_open(void) { return 0; }
int gnb_proxy_probe_ids(gnb_uuid_t ids[GNB_PROXY_PROBE_CAP]) { (void)ids; return 0; }
gnb_node_t *gnb_proxy_pick_syn(gnb_core_t *core, uint32_t src, uint32_t dst,
                               uint16_t sport, uint16_t dport, uint32_t sequence) {
    (void)core; (void)src; (void)dst; (void)sport; (void)dport; (void)sequence;
    return NULL;
}
gnb_node_t *gnb_proxy_pick_flow(gnb_core_t *core, uint32_t src, uint32_t dst,
                                uint8_t proto, uint16_t sport, uint16_t dport,
                                uint16_t id, int fragment) {
    (void)core; (void)src; (void)dst; (void)proto;
    (void)sport; (void)dport; (void)id; (void)fragment;
    return NULL;
}
#endif

int gnb_extensions_allow_relay(gnb_core_t *core, uint64_t peer) {
#if defined(GNB_ANDROID_BUILD) || defined(GNB_IOS_BUILD)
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

#ifndef GNB_NO_UTC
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

void gnb_extensions_nodes_ready(gnb_core_t *core) {
    if (core->utc_policy)
        gnb_utc_bind_nodes(core->utc_policy, core->ctl_block->node_zone);
}

void gnb_extensions_tick(gnb_core_t *core) {
    /* Receive-only gateways must refresh ingress even with an idle TUN. */
    gnb_proxy_cfg_reload_if_changed(core);
    gnb_ext_probe_tick(core);
    if (core->utc_service && core->utc_policy) gnb_utc_service_poll(core->utc_service);
}

void gnb_extensions_detach(gnb_core_t *core, int restarting) {
    gnb_utc_detach(core, restarting);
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

#ifdef GNB_ANDROID_BUILD
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
int gnb_extensions_utc_pause(gnb_core_t *core) {
    gnb_utc_service_t *svc = core ? core->utc_service : NULL;
    if (!svc || svc->require_local_export || !core->utc_policy) return -1;
    /* Retain the instance lock and persistent history. Retire only the
     * previous runtime snapshot so it cannot suppress native discovery. */
    char path[4096];
    int n = snprintf(path, sizeof(path), "%s/utc.status", svc->directory);
    if (n < 0 || (size_t)n >= sizeof(path)) return -1;
    if (unlink(path) && errno != ENOENT) return -1;
    core->utc_policy = NULL;
    return 0;
}
#endif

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
#else
static int managed_required;
void gnb_extensions_require_managed(void) { managed_required = 1; }
int gnb_extensions_allow_public_index(void) { return !managed_required; }

int gnb_extensions_attach(gnb_core_t *core, gnb_conf_t *conf) {
    if (!core || !conf || core->utc_policy || core->utc_service) return -1;
    if (managed_required || conf->utc_state_dir[0] ||
        (conf->conf_dir[0] && gnb_managed_state_present(conf->conf_dir) != 0)) {
        fprintf(stderr, "UTC UNSUPPORTED: managed state requires a capable driver\n");
        return -1;
    }
    return 0;
}

void gnb_extensions_nodes_ready(gnb_core_t *core) { (void)core; }
void gnb_extensions_tick(gnb_core_t *core) {
    gnb_ext_probe_tick(core);
    gnb_proxy_cfg_reload_if_changed(core);
}
void gnb_extensions_detach(gnb_core_t *core, int restarting) {
    (void)core; (void)restarting;
}
int gnb_extensions_utc_startup(gnb_core_t *core, int required, gnb_utc_startup_t *out) {
    (void)core; (void)required; (void)out;
    return -1;
}
int gnb_extensions_utc_usage(gnb_core_t *core, uint64_t *tx, uint64_t *rx) {
    (void)core; (void)tx; (void)rx;
    return -1;
}

int gnb_utc_managed_peer(gnb_utc_table_t *table, uint64_t peer) {
    (void)peer;
    return table != NULL;
}
gnb_utc_action_t gnb_utc_action(gnb_core_t *core, uint64_t peer) {
    (void)peer;
    if (!core || core->utc_policy || managed_required) return GNB_UTC_BLOCK;
    return GNB_UTC_NATIVE;
}
int gnb_extensions_restore_path(gnb_core_t *core, uint64_t peer) {
    return gnb_utc_action(core, peer) == GNB_UTC_NATIVE;
}
int gnb_utc_send_result(gnb_core_t *core, uint64_t peer, const void *bytes, size_t size) {
    return gnb_utc_send(core, peer, bytes, size) ? -1 : 0;
}
int gnb_utc_send(gnb_core_t *core, uint64_t peer, const void *bytes, size_t size) {
    return !peer || !bytes || !size || gnb_utc_action(core, peer) != GNB_UTC_NATIVE;
}
gnb_utc_action_t gnb_utc_receive_path(gnb_core_t *core, uint64_t peer,
                                      const gnb_sockaddress_t *source, uint64_t size) {
    (void)size;
    if (!source) return GNB_UTC_BLOCK;
    return gnb_utc_action(core, peer);
}
int gnb_utc_receive_sized(gnb_core_t *core, uint64_t peer,
                          const gnb_sockaddress_t *source, uint64_t size) {
    return gnb_utc_receive_path(core, peer, source, size) != GNB_UTC_BLOCK;
}
#endif
