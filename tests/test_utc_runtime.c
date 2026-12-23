#include "gnb.h"
#include "gnb_utc.h"
#include "gnb_index_frame_type.h"
#include "gnb_pingpong_frame_type.h"
#include "gnb_uf_node_frame_type.h"
#include "gnb_ur1_frame_type.h"
#include "gnb_route_frame.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
static void frame_lengths(void) {
    struct { unsigned type, subtype; size_t body; } cases[] = {
        {GNB_PAYLOAD_TYPE_IPFRAME, 0, sizeof(gnb_route_frame_head_t)+20},
        {GNB_PAYLOAD_TYPE_IPFRAME, GNB_PAYLOAD_SUB_TYPE_IPFRAME_RELAY, sizeof(gnb_route_frame_head_t)+20+sizeof(gnb_uuid_t)},
        {GNB_PAYLOAD_TYPE_IPFRAME, GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED, sizeof(gnb_route_frame_head_t)+20+sizeof(gnb_unified_forwarding_frame_foot_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PING, sizeof(node_ping_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_LAN_PING, sizeof(node_ping_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PONG, sizeof(node_pong_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PONG2, sizeof(node_pong_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY, sizeof(uf_node_notify_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_POST_ADDR, sizeof(post_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_REQUEST_ADDR, sizeof(request_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_ECHO_ADDR, sizeof(echo_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_PUSH_ADDR, sizeof(push_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_DETECT_ADDR, sizeof(detect_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_UR1, 0, sizeof(gnb_ur1_frame_head_t) + 4}
    };
    unsigned char b[4096]; size_t i, n; uint16_t encoded;
    assert(!gnb_utc_frame_valid(NULL, 0));
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        memset(b, 0, sizeof(b)); b[2] = cases[i].type; b[3] = cases[i].subtype;
        for (n = 0; n < cases[i].body + 4; ++n) {
            encoded = htons(n); memcpy(b, &encoded, 2);
            assert(!gnb_utc_frame_valid(b, n));
        }
        encoded = htons(n); memcpy(b, &encoded, 2);
        assert(gnb_utc_frame_valid(b, n));
        assert(!gnb_utc_frame_valid(b, n+1));
    }
}
static void mark_live(gnb_node_t *node) {
    node->udp_addr_status = GNB_NODE_STATUS_IPV4_PING | GNB_NODE_STATUS_IPV6_PING |
                            GNB_NODE_STATUS_IPV4_PONG | GNB_NODE_STATUS_IPV6_PONG;
    node->ping_ts_usec = node->ping_ts_sec = 11;
    node->addr4_update_ts_sec = node->addr6_update_ts_sec = 12;
    node->addr4_ping_latency_usec = node->addr6_ping_latency_usec = 13;
}
static void check_reset(const gnb_node_t *node) {
    assert(!node->udp_addr_status && !node->ping_ts_usec && !node->ping_ts_sec);
    assert(!node->addr4_update_ts_sec && !node->addr6_update_ts_sec);
    assert(!node->addr4_ping_latency_usec && !node->addr6_ping_latency_usec);
    assert(node->udp_sockaddr4.sin_addr.s_addr == inet_addr("192.0.2.9"));
    assert(node->udp_sockaddr4.sin_port == htons(9001) && node->socket4_idx == 2);
}
static void path_changes(void) {
    gnb_utc_table_t t;
    gnb_utc_endpoint_t endpoint;
    gnb_utc_policy_t p = {0};
    gnb_core_t core = {0};
    gnb_sockaddress_t bridge = {0};
    gnb_ctl_node_zone_t *zone = calloc(1, sizeof(*zone) + 2 * sizeof(gnb_node_t));
    assert(zone && !gnb_utc_init(&t));
    core.utc_policy = &t;
    zone->node_num = 2;
    gnb_node_t *node = &zone->node[0];
    node->uuid64 = 7;
    node->udp_sockaddr4.sin_addr.s_addr = inet_addr("192.0.2.9");
    node->udp_sockaddr4.sin_port = htons(9001);
    node->socket4_idx = 2;
    zone->node[1].uuid64 = 9;
    mark_live(&zone->node[1]);
    mark_live(node);
    gnb_utc_bind_nodes(&t, zone);
    p.peer_id = 7; p.pair_id = 8; p.pair_gen = 1; p.lease_epoch = 1;
    p.mode = GNB_UTC_EXPORT; p.expires_at = 100; p.deadline_tick = 100;
    p.endpoint.family = 4; p.endpoint.port = 19100;
    bridge.addr_type = AF_INET;
    bridge.addr.in.sin_addr.s_addr = inet_addr("127.0.0.1");
    bridge.addr.in.sin_port = htons(19100);
    memcpy(p.endpoint.address, &bridge.addr.in.sin_addr, 4);
    assert(!gnb_utc_apply(&t, 1, &p, 1));
    check_reset(node);
    assert(t.sync_requested);
    t.sync_requested = 0;
    mark_live(node);
    p.expires_at = p.deadline_tick = 200;
    assert(!gnb_utc_apply(&t, 2, &p, 1));
    assert(node->addr4_ping_latency_usec == 13 && !t.sync_requested);
    p.pair_gen++; p.endpoint.port++;
    assert(!gnb_utc_apply(&t, 3, &p, 1));
    check_reset(node);
    mark_live(node);
    assert(gnb_utc_route(&t, 7, 100, 200, &endpoint) == GNB_UTC_BLOCK);
    check_reset(node);
    p.pair_gen++; p.mode = GNB_UTC_DIRECT;
    p.expires_at = p.deadline_tick = 0;
    memset(&p.endpoint, 0, sizeof(p.endpoint));
    assert(!gnb_utc_apply(&t, 4, &p, 1));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_NATIVE);
    bridge.addr.in.sin_port = htons(19101);
    assert(!gnb_utc_receive(&core, 7, &bridge));
    check_reset(node);
    mark_live(node);
    assert(!gnb_utc_block_peer(&t, 7));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_BLOCK);
    assert(gnb_utc_send(&core, 7, "x", 1) == 1);
    check_reset(node);
    assert(zone->node[1].addr4_ping_latency_usec == 13);
    gnb_utc_destroy(&t);
    free(zone);
    puts("PASS shared path reset, renewal, native address retention, late bridge and BLOCK");
}

int main(void) {
    frame_lengths();
    path_changes();
    gnb_core_t core;
    gnb_conf_t conf;
    gnb_utc_table_t table;
    gnb_utc_policy_t p;
    struct sockaddr_in address;
    struct timeval timeout = {0, 100000};
    struct timespec tick;
    socklen_t length = sizeof(address);
    char received[16];
    const char packet[] = "opaque";
    int receiver = socket(AF_INET, SOCK_DGRAM, 0);
    assert(receiver >= 0);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET; address.sin_addr.s_addr = inet_addr("127.0.0.1");
    assert(!bind(receiver, (struct sockaddr *)&address, sizeof(address)));
    assert(!getsockname(receiver, (struct sockaddr *)&address, &length));
    assert(!setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)));
    memset(&core, 0, sizeof(core)); memset(&conf, 0, sizeof(conf));
    core.conf = &conf;
    assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 0);
    assert(!gnb_utc_init(&table)); core.utc_policy = &table;
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4; conf.udp4_socket_num = 1;
    core.udp_ipv4_sockets[0] = socket(AF_INET, SOCK_DGRAM, 0);
    assert(core.udp_ipv4_sockets[0] >= 0);
    memset(&p, 0, sizeof(p)); p.peer_id = 7; p.pair_id = 8; p.pair_gen = 1;
    p.mode = GNB_UTC_EXPORT; p.expires_at = time(NULL) + 100;
    assert(!clock_gettime(CLOCK_MONOTONIC, &tick)); p.deadline_tick = tick.tv_sec + 100;
    p.endpoint.family = 4; p.endpoint.port = ntohs(address.sin_port);
    memcpy(p.endpoint.address, &address.sin_addr, 4);
    assert(!gnb_utc_apply(&table, 1, &p, 1));
    {
        gnb_sockaddress_t source;
        memset(&source, 0, sizeof(source)); source.addr_type = AF_INET;
        source.addr.in = address;
        assert(gnb_utc_action(&core, 7) == GNB_UTC_FORWARD);
        assert(gnb_utc_receive_sized(&core, 7, &source, sizeof(packet)));
        source.addr.in.sin_port = htons(ntohs(address.sin_port) + 1);
        assert(!gnb_utc_receive_sized(&core, 7, &source, sizeof(packet)));
        assert(gnb_utc_receive_sized(&core, 9, &source, sizeof(packet)));
    }
    assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 1);
    assert(recv(receiver, received, sizeof(received), 0) == sizeof(packet));
    assert(!memcmp(received, packet, sizeof(packet)));
    assert(gnb_utc_send(&core, 9, packet, sizeof(packet)) == 0);
    /* Unusable export family and send errors are handled, never native. */
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV6;
    assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 1);
    assert(recv(receiver, received, sizeof(received), 0) < 0);
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4;
    close(core.udp_ipv4_sockets[0]); core.udp_ipv4_sockets[0] = -1;
    assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 1);
    {
        struct sockaddr_in6 address6; gnb_sockaddress_t source6;
        int receiver6 = socket(AF_INET6, SOCK_DGRAM, 0);
        assert(receiver6 >= 0);
        memset(&address6, 0, sizeof(address6)); address6.sin6_family = AF_INET6;
        assert(inet_pton(AF_INET6, "::1", &address6.sin6_addr) == 1);
        assert(!bind(receiver6, (struct sockaddr *)&address6, sizeof(address6)));
        length = sizeof(address6);
        assert(!getsockname(receiver6, (struct sockaddr *)&address6, &length));
        assert(!setsockopt(receiver6, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)));
        conf.udp_socket_type = GNB_ADDR_TYPE_IPV6; conf.udp6_socket_num = 1;
        core.udp_ipv6_sockets[0] = socket(AF_INET6, SOCK_DGRAM, 0);
        assert(core.udp_ipv6_sockets[0] >= 0);
        p.pair_gen = 2; p.endpoint.family = 6; p.endpoint.port = ntohs(address6.sin6_port);
        memset(p.endpoint.address, 0, 16); p.endpoint.address[15] = 1;
        assert(!gnb_utc_apply(&table, 2, &p, 1));
        assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 1);
        assert(recv(receiver6, received, sizeof(received), 0) == sizeof(packet));
        assert(!memcmp(received, packet, sizeof(packet)));
        memset(&source6, 0, sizeof(source6)); source6.addr_type = AF_INET6; source6.addr.in6 = address6;
        assert(gnb_utc_receive_sized(&core, 7, &source6, sizeof(packet)));
        ++source6.addr.in6.sin6_scope_id; assert(!gnb_utc_receive_sized(&core, 7, &source6, sizeof(packet)));
        close(core.udp_ipv6_sockets[0]); close(receiver6);
    }
    assert(!gnb_utc_apply(&table, 3, NULL, 0));
    assert(gnb_utc_send(&core, 7, packet, sizeof(packet)) == 1);
    assert(table.tx_packets == 2);
    {
        size_t i;
        int found = 0;
        for (i = 0; i < table.count; ++i) {
            if (table.entries[i].policy.peer_id != 7) continue;
            found = 1;
            assert(table.entries[i].tx_bytes == 2U * sizeof(packet));
            assert(table.entries[i].rx_bytes == 2U * sizeof(packet));
        }
        assert(found);
    }
    assert(table.tx_errors == 2);
    assert(table.tx_blocked == 1);
    assert(table.rx_dropped == 2);
    close(receiver); gnb_utc_destroy(&table);
    puts("UTC runtime UDP export, native isolation, missing family and send error: PASS");
    return 0;
}
