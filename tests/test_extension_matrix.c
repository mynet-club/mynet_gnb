#include <assert.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gnb.h"
#include "gnb_hash32.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#include "gnb_utc.h"
#ifndef GNB_NO_UTC
#include "gnb_utc_service.h"
#endif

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
    assert(gnb_ext_probe_allow_full_detect(&core));
    FILE *marker = fopen("probe.enabled", "w");
    assert(marker && !fclose(marker));
    FILE *lease = fopen("probe.policy", "w");
    assert(lease && fprintf(lease, "probe-v2 %lld 3\n7 42 0\n7 43 101\n7 44 103\n", (long long)time(NULL) + 5) > 0);
    assert(!fclose(lease));
    gnb_ext_probe_init(&core, ".");
#ifdef GNB_NO_PROBE
    assert(gnb_ext_probe_pair(&core, 7, 99));
    assert(gnb_ext_probe_allow_full_detect(&core));
#else
    assert(!gnb_ext_probe_allow_full_detect(&core));
    assert(gnb_ext_probe_pair(&core, 42, 7));
    assert(!gnb_ext_probe_pair(&core, 7, 99));
    static gnb_node_t self;
    self.uuid64 = 7;
    core.local_node = &self;
    assert(!gnb_ext_probe_consume_budget(&core, 99));
    assert(gnb_ext_probe_consume_budget(&core, 42));
    assert(gnb_ext_probe_consume_budget(&core, 42));
    assert(!gnb_ext_probe_consume_budget(&core, 42));
    /* A five-socket client must reach the last socket despite a burst
     * limit of two, with the same signed candidate on every attempt. */
    static gnb_node_t cold;
    cold.uuid64 = 43;
    gnb_address_t exact = {0}, result = {0};
    exact.type = AF_INET;
    exact.port = htons(30303);
    conf.udp4_socket_num = 5;
    gnb_ext_probe_enqueue(&core, &cold, 101, 1, 1, &exact);
    static gnb_node_t other;
    other.uuid64 = 44;
    gnb_ext_probe_enqueue(&core, &other, 103, 1, 1, &exact);
    usleep(110000);
    for (unsigned k = 0; k < 3; k++) {
        if (k) usleep(160000);
        assert(gnb_ext_probe_due(&core, &result) == 43);
        assert(result.socket_idx == k * 2 && result.port == exact.port);
        assert(gnb_ext_probe_consume_budget(&core,43));
        assert(gnb_ext_probe_consume_budget(&core,43));
        assert(!gnb_ext_probe_due(&core,&result));
        usleep(120000);
        assert(gnb_ext_probe_due(&core,&result) == 44);
        assert(result.socket_idx == k*2 && result.port == exact.port);
        assert(gnb_ext_probe_consume_budget(&core,44));
        assert(gnb_ext_probe_consume_budget(&core,44));
    }
    conf.udp4_socket_num = 0;
    core.local_node = NULL;
#endif
    assert(!remove("probe.enabled") && !remove("probe.policy"));
    core.uuid_node_map = gnb_hash32_create(core.heap, 32);
    assert(core.uuid_node_map);
    GNB_HASH32_UINT64_SET(core.uuid_node_map, candidate.uuid64, &candidate);
#ifndef GNB_NO_PROBE
    conf.safe_index = 1;
    core.local_node = &self;
    static gnb_node_t warm;
    warm.udp_addr_status = GNB_NODE_STATUS_IPV4_PONG;
    warm.addr4_update_ts_sec = core.now_time_sec = 100;
    warm.addr4_ping_latency_usec = 20000;
    assert(gnb_ext_probe_use_fwd(&core, &candidate, &warm));
    candidate.addr4_update_ts_sec = 100;
    candidate.addr4_ping_latency_usec = 15000;
    assert(!gnb_ext_probe_use_fwd(&core, &candidate, &warm));
    warm.addr4_update_ts_sec = core.now_time_sec = 176;
    assert(gnb_ext_probe_use_fwd(&core, &candidate, &warm));
    assert(!gnb_ext_probe_use_fwd(&core, &warm, &warm));
    candidate.addr4_update_ts_sec = candidate.addr4_ping_latency_usec = 0;
    /* Reverse arrival order must not reverse the observed port delta. */
    core.udp_ipv4_sockets[0] = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    assert(!bind(core.udp_ipv4_sockets[0], (struct sockaddr *)&local, sizeof(local)));
    warm.uuid64 = 1002;
    static gnb_node_t ordinary;
    ordinary.uuid64 = 43;
    uint64_t ordinary_ids[] = {43};
    gnb_ext_probe_ordinary(&core, ordinary_ids, 1);
    assert(!gnb_ext_probe_ticket(&core,7,43));
    assert(!gnb_ext_probe_use_fwd(&core,&ordinary,&warm));
    gnb_ext_probe_need(&core,&ordinary);
    core.index_node_ring.num = 2;
    core.index_node_ring.nodes[0] = &candidate;
    core.index_node_ring.nodes[1] = &warm;
    uint32_t ip = htonl(0x08080808);
    for (uint64_t t = 100; t <= 161; t += 61) {
        gnb_ext_probe_round(&core, t);
        gnb_ext_probe_echo(&core, 1002, 2, &ip, 4002, t * 1000000, t);
        gnb_ext_probe_echo(&core, 1001, 1, &ip, 4000, t * 1000000, t);
    }
    close(core.udp_ipv4_sockets[0]);
    core.index_node_ring.num = 0;
    gnb_ext_probe_need(&core, &candidate);
    struct timespec pause = {0, 550000000};
    nanosleep(&pause, NULL);
    gnb_ext_probe_tick(&core);
    FILE *need = fopen("probe.need", "r");
    unsigned long long requested = 0;
    long long stamp = 0;
    assert(need && fscanf(need, "need-v1 %lld @161,134744072,%*u,4000,4000,4002,4002 %llu", &stamp, &requested) == 2);
    assert(requested == 1001 && stamp > 0);
    assert(!fclose(need) && !remove("probe.need"));
    assert(!gnb_ext_probe_pair(&core, 7, 42));
    conf.safe_index = 0;
    core.local_node = NULL;
#endif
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
#ifndef GNB_NO_UTC
    /* Simulate a previously managed service losing its files at restart. */
    core.utc_service->managed = 1;
    gnb_extensions_detach(&core, 1);
    assert(!core.utc_policy && !core.utc_service);
    assert(!gnb_extensions_allow_public_index());
    assert(gnb_extensions_attach(&core, &conf) < 0);
    assert(!core.utc_policy && !core.utc_service);
#else
    gnb_extensions_detach(&core, 0);
#endif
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
