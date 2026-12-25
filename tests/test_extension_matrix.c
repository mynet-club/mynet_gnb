#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gnb.h"
#include "gnb_hash32.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#include "gnb_utc.h"

int main(void) {
    static gnb_core_t core;
    static gnb_conf_t conf;
    gnb_utc_startup_t startup;
    core.conf = &conf;
    conf.local_uuid = 7;
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4;
    strcpy(conf.conf_dir, ".");
    assert(!gnb_extensions_attach(&core, &conf));
    gnb_extensions_log_ready(&core);
#ifdef GNB_NO_PROXY
    assert(!gnb_proxy_enabled() && !gnb_proxy_is_client());
    assert(!gnb_proxy_ingress_open());
#else
    assert(gnb_proxy_enabled() && gnb_proxy_is_client());
#endif
    assert(gnb_utc_action(&core, 42) == GNB_UTC_NATIVE);
    assert(!gnb_utc_send(&core, 42, "x", 1));
#ifdef GNB_NO_UTC
    assert(!core.utc_policy && !core.utc_service);
    assert(gnb_extensions_utc_startup(&core, 1, &startup) < 0);
#else
    assert(core.utc_policy && core.utc_service);
    assert(!gnb_extensions_utc_startup(&core, 0, &startup));
    assert(!startup.managed);
#endif
    static gnb_node_t candidate;
    candidate.uuid64 = 1001;
    candidate.tun_addr4.s_addr = htonl(0x0a000001);
    candidate.udp_addr_status = GNB_NODE_STATUS_IPV4_PONG;
    core.heap = gnb_heap_create(256);
    core.uuid_node_map = gnb_hash32_create(core.heap, 32);
    assert(core.uuid_node_map);
    GNB_HASH32_UINT64_SET(core.uuid_node_map, candidate.uuid64, &candidate);
    gnb_node_t *exit_node = gnb_proxy_pick_flow(&core, 1, 0xc0000201, 17, 1234, 53, 0, 0);
#ifdef GNB_NO_PROXY
    assert(!exit_node);
#else
    assert(exit_node == &candidate);
#endif
#ifndef GNB_NO_UTC
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    gnb_utc_policy_t policy = {.peer_id = candidate.uuid64, .pair_id = 8, .pair_gen = 1,
        .mode = GNB_UTC_EXPORT, .expires_at = time(NULL) + 60, .deadline_tick = now.tv_sec + 60,
        .endpoint = {.family = 4, .port = 9000, .address = {127, 0, 0, 1}}};
    assert(!gnb_utc_apply(core.utc_policy, 1, &policy, 1));
    assert(gnb_utc_action(&core, candidate.uuid64) == GNB_UTC_FORWARD);
    assert(!gnb_utc_block_peer(core.utc_policy, candidate.uuid64));
    assert(gnb_utc_action(&core, candidate.uuid64) == GNB_UTC_BLOCK);
    assert(gnb_utc_send(&core, candidate.uuid64, "x", 1) != 0);
    assert(!gnb_extensions_restore_path(&core, candidate.uuid64));
#endif
    gnb_extensions_tick(&core);
    gnb_extensions_detach(&core, 0);
    gnb_heap_release(core.heap);
#ifdef GNB_NO_UTC
    const char *markers[] = {"utc.conf", "utc.managed", "utc.state.0", "utc.state.1", "utc.state.2"};
    for (size_t i = 0; i < sizeof(markers)/sizeof(*markers); ++i) {
        FILE *f = fopen(markers[i], "w");
        assert(f && !fclose(f));
        assert(gnb_extensions_attach(&core, &conf) < 0);
        assert(!remove(markers[i]));
    }
    strcpy(conf.utc_state_dir, "/unused");
    assert(gnb_extensions_attach(&core, &conf) < 0);
    conf.utc_state_dir[0] = 0;
#endif
    conf.conf_dir[0] = 0;
    gnb_extensions_require_managed();
    assert(!gnb_extensions_allow_public_index());
    assert(gnb_extensions_attach(&core, &conf) < 0);
    return 0;
}
