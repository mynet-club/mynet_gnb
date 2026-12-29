/* Exercise production forwarding with independent, observable loopback exits. */
#include "gnb.h"
#include "gnb_utc.h"
#include "gnb_node.h"
#include "gnb_address.h"
#include "gnb_hash32.h"
#include "gnb_pf.h"
#include "gnb_route_frame.h"
#include "gnb_unified_forwarding.h"
#include <assert.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef NDEBUG
#error This test needs assertions
#endif

void gnb_send_ur0_frame(gnb_core_t *, gnb_node_t *, gnb_payload16_t *);
enum { DIRECT, RELAY, EXPORT, UR0, NEXIT, NONE = -1 };
static struct pollfd receivers[NEXIT];
static struct sockaddr_in addr[NEXIT];
static gnb_core_t core;
static gnb_conf_t conf;
static gnb_node_t local, via;
static gnb_ctl_block_t ctl;
static gnb_uf_window_t window;
#define dst (ctl.node_zone->node[0])
static gnb_utc_table_t table;
static unsigned char data[256];
static gnb_payload16_t *const packet = (void *)data;

static void setup(void) {
    for (int i = 0; i < NEXIT; i++) {
        socklen_t len = sizeof(addr[i]);
        addr[i].sin_family = AF_INET;
        addr[i].sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        assert(fd >= 0 && !bind(fd, (struct sockaddr *)&addr[i], len));
        assert(!getsockname(fd, (struct sockaddr *)&addr[i], &len));
        receivers[i] = (struct pollfd){fd, POLLIN, 0};
    }
    core.conf = &conf;
    ctl.node_zone = calloc(1, sizeof(*ctl.node_zone) + sizeof(gnb_node_t));
    assert(ctl.node_zone);
    core.ctl_block = &ctl;
    core.node_nums = ctl.node_zone->node_num = 1;
    core.uf_windows = &window;
    assert(!pthread_mutex_init(&core.uf_receive_lock, NULL));
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4;
    conf.udp4_socket_num = 2;
    conf.payload_block_size = 2048;
    for (int i = 0; i < 2; ++i) {
        core.udp_ipv4_sockets[i] = socket(AF_INET, SOCK_DGRAM, 0);
        assert(core.udp_ipv4_sockets[i] >= 0);
    }
    core.local_node = &local;
    local.uuid64 = 1; dst.uuid64 = 7; via.uuid64 = 9;
    dst.udp_sockaddr4 = addr[DIRECT]; via.udp_sockaddr4 = addr[RELAY];
    dst.socket4_idx = via.socket4_idx = 1;
    dst.udp_addr_status = via.udp_addr_status = GNB_NODE_STATUS_IPV4_PONG;
    core.heap = gnb_heap_create(256);
    assert(core.heap);
    core.uuid_node_map = gnb_hash32_create(core.heap, 32);
    assert(core.uuid_node_map);
    GNB_HASH32_UINT64_SET(core.uuid_node_map, dst.uuid64, &dst);
    GNB_HASH32_UINT64_SET(core.uuid_node_map, via.uuid64, &via);
    GNB_HASH32_UINT64_SET(core.uuid_node_map, local.uuid64, &local);
    gnb_address_list_t *list = calloc(1, sizeof(*list) + sizeof(gnb_address_t));
    assert(list);
    core.fwdu0_address_ring.address_list = list;
    list->num = list->size = 1;
    list->array[0].type = AF_INET;
    list->array[0].port = addr[UR0].sin_port;
    memcpy(list->array[0].m_address4, &addr[UR0].sin_addr, 4);
    packet->type = GNB_PAYLOAD_TYPE_IPFRAME;
    gnb_payload16_set_size(packet, 48);
    data[47] = 0x57;
    assert(!gnb_utc_init(&table));
}

static void expect(int path) {
    unsigned char buf[512];
    if (path != NONE) {
        size_t n = GNB_PAYLOAD16_FRAME_SIZE(packet);
        size_t offset = path == UR0 ? 14 : 0;
        assert(poll(receivers, NEXIT, 1000) == 1);
        assert(receivers[path].revents == POLLIN);
        assert(recv(receivers[path].fd, buf, sizeof(buf), 0) == (ssize_t)(n + offset));
        if (offset) assert(buf[2] == GNB_PAYLOAD_TYPE_UR0);
        assert(!memcmp(buf + offset, data, n));
    }
    /* Also reject a second copy, including one on a different exit. */
    assert(poll(receivers, NEXIT, 25) == 0);
}

static void apply(uint64_t gen, uint64_t peer, int expired) {
    struct timespec tick;
    assert(!clock_gettime(CLOCK_MONOTONIC, &tick));
    gnb_utc_policy_t p = {0};
    p.peer_id = peer; p.pair_id = peer + 10; p.pair_gen = gen;
    p.mode = GNB_UTC_EXPORT;
    p.expires_at = time(NULL) + (expired == 1 ? -1 : 120);
    p.deadline_tick = tick.tv_sec + (expired == 2 ? -1 : 120);
    p.endpoint.family = 4;
    p.endpoint.port = ntohs(addr[EXPORT].sin_port);
    memcpy(p.endpoint.address, &addr[EXPORT].sin_addr, 4);
    assert(!gnb_utc_apply(&table, gen, &p, 1));
}

static void paths(int path) {
    assert((gnb_p2p_forward_payload_to_node(&core, &dst, packet) == 0) == (path != NONE));
    expect(path);
    gnb_std_uf_forward_payload_to_node(&core, &dst, packet);
    expect(path);
    gnb_forward_via(&core, &dst, &via, packet);
    expect(path == DIRECT ? RELAY : NONE);
    gnb_send_ur0_frame(&core, &dst, packet);
    expect(path == DIRECT ? UR0 : NONE);
}

/* A learned relay remains usable throughout. A managed destination must not
 * acquire a native UF footer or emit a copy through that candidate. */
static void check_uf_send(int native) {
    gnb_pf_ctx_t ctx = {0};
    ctx.dst_node = &dst;
    ctx.fwd_payload = packet;
    ctx.ipproto = IPPROTO_TCP;
    core.now_time_sec = 100;
    dst.unified_forwarding_node_array[0].uuid64 = via.uuid64;
    dst.unified_forwarding_node_array[0].last_ts_sec = 100;
    int rc = gnb_unified_forwarding_tun(&core, &ctx);
    if (native) {
        assert(rc == 1);
        expect(RELAY);
        packet->sub_type = 0;
        gnb_payload16_set_size(packet, 48);
        return;
    }
    assert(rc < 0);
    assert(gnb_unified_forwarding_with_multi_path_tun(&core, &ctx) < 0);
    assert(packet->sub_type == 0 && GNB_PAYLOAD16_FRAME_SIZE(packet) == 48);
    expect(NONE);
}

/* Node 7 is the original sender here. Inject at the UF handler boundary,
 * before TUN delivery. Both paths must enforce the same source policy. */
static void incoming(int multi, int source, unsigned seq, int accepted) {
    gnb_sockaddress_t from = {0};
    from.addr_type = AF_INET;
    from.addr.in = addr[source];
    gnb_unified_forwarding_frame_foot_t foot = {0};
    foot.src_nodeid = gnb_htonll(dst.uuid64);
    foot.dst_nodeid = gnb_htonll(local.uuid64);
    foot.unified_forwarding_nodeid = gnb_htonll(via.uuid64);
    foot.unified_forwarding_seq = gnb_htonll(seq);
    memcpy(data + 48, &foot, sizeof foot);
    packet->sub_type = multi ? GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED_MULTI_PATH :
                              GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED;
    gnb_payload16_set_size(packet, 48 + sizeof foot);
    int result = multi ? gnb_unified_forwarding_multi_path_inet(&core, packet, &from)
                       : gnb_unified_forwarding_inet(&core, packet, &from);
    assert(result == (accepted ? UNIFIED_FORWARDING_TO_TUN : UNIFIED_FORWARDING_DROP));
    assert(GNB_PAYLOAD16_FRAME_SIZE(packet) == (accepted ? 48 : 48 + sizeof foot));
    expect(NONE);
    packet->sub_type = 0;
    gnb_payload16_set_size(packet, 48);
}

static void check_sources(void) {
    apply(6, 7, 0);
    dst.unified_forwarding_nodeid = 0;
    dst.unified_forwarding_node_ts_sec = 0;
    for (int multi = 0; multi <= 1; ++multi) {
        /* A rejected source must not consume the following valid sequence. */
        incoming(multi, DIRECT, 41, 0);
        incoming(multi, EXPORT, 41, 1);
        assert(!dst.unified_forwarding_nodeid && !dst.unified_forwarding_node_ts_sec);
    }
    incoming(1, EXPORT, 41, 0);
    assert(!gnb_utc_block_peer(&table, 7));
    incoming(0, EXPORT, 42, 0);
    incoming(1, EXPORT, 42, 0);
    paths(NONE);
    apply(7, 7, 0);
    incoming(1, EXPORT, 42, 1);
    gnb_utc_policy_t direct = {0};
    direct.peer_id = 7; direct.pair_id = 17; direct.pair_gen = 8;
    direct.mode = GNB_UTC_DIRECT;
    assert(!gnb_utc_apply(&table, 8, &direct, 1));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_NATIVE);
    incoming(0, EXPORT, 43, 0);
    incoming(1, EXPORT, 43, 0);
    /* A native relay must have a verified IP. Rejected input must not
     * reserve the sequence. Never send to the synthetic mismatched IP. */
    struct in_addr saved_ip = via.udp_sockaddr4.sin_addr;
    via.udp_sockaddr4.sin_addr.s_addr = htonl(0x7f000002);
    incoming(0, RELAY, 43, 0);
    incoming(1, RELAY, 43, 0);
    via.udp_sockaddr4.sin_addr = saved_ip;
    via.udp_addr_status = 0;
    incoming(1, RELAY, 43, 0);
    via.udp_addr_status = GNB_NODE_STATUS_IPV4_PONG;
    incoming(0, RELAY, 43, 1);
    incoming(1, RELAY, 43, 1);
    paths(DIRECT);
    puts("PASS UF source binding, duplicate, block, generation recovery, late export");
}

/* Check the native lookup that precedes Proxy selection. */
static void check_cidr(void) {
    gnb_temp_cidr_table_stack_t temp = {0};
    temp.list.size = GNB_CIDR_MAX_PREFIX_LEN + 1;
    core.ipv4_node_map = gnb_hash32_create(core.heap, 32);
    assert(core.ipv4_node_map);
    gnb_add_temp_cidr_routenode_ring(&core, &temp.list, 25, inet_addr("10.0.1.128"), &via);
    gnb_add_temp_cidr_routenode_ring(&core, &temp.list, 8, inet_addr("10.0.0.0"), &dst);
    gnb_commit_cidr_route_table_list(&core, &temp.list);
    assert(gnb_select_route4_node(&core, inet_addr("10.0.1.127")) == &dst);
    assert(gnb_select_route4_node(&core, inet_addr("10.0.1.128")) == &via);
    assert(!gnb_select_route4_node(&core, inet_addr("192.0.2.1")));
    puts("PASS native CIDR longest prefix and route miss");
}

/* Observe the kernel result separately from remote reachability. */
static void check_send_status(void) {
    gnb_pf_ctx_t ctx = {0};
    ctx.dst_node = &dst;
    ctx.fwd_payload = packet;
    conf.unified_forwarding = GNB_UNIFIED_FORWARDING_SUPER;
    core.now_time_sec = 100;
    int direct = core.udp_ipv4_sockets[1], relay = core.udp_ipv4_sockets[0];
    via.socket4_idx = 0;
    for (int tcp = 0; tcp <= 1; ++tcp) {
        ctx.ipproto = tcp ? IPPROTO_TCP : IPPROTO_UDP;
        for (int candidate = 0; candidate <= 1; ++candidate) {
            for (int mask = 0; mask < 4; ++mask) {
                dst.unified_forwarding_nodeid = 0;
                dst.unified_forwarding_node_array[0].uuid64 = candidate ? via.uuid64 : 0;
                dst.unified_forwarding_node_array[0].last_ts_sec = 100;
                core.udp_ipv4_sockets[1] = mask & 1 ? direct : -1;
                core.udp_ipv4_sockets[0] = mask & 2 ? relay : -1;
                int rc = gnb_unified_forwarding_with_multi_path_tun(&core, &ctx);
                int sent_direct = (tcp || !candidate) && (mask & 1);
                int sent_relay = candidate && (mask & 2);
                if (sent_direct && sent_relay) {
                    unsigned char buf[256];
                    assert(rc == 2);
                    assert(poll(receivers, NEXIT, 1000) > 0);
                    assert(recv(receivers[DIRECT].fd, buf, sizeof(buf), MSG_DONTWAIT) ==
                           (ssize_t)GNB_PAYLOAD16_FRAME_SIZE(packet));
                    expect(RELAY);
                } else {
                    assert((rc > 0) == (sent_direct || sent_relay));
                    if (sent_direct && candidate) {
                        /* The shared send buffer now contains the last attempted relay. */
                        gnb_unified_forwarding_frame_foot_t *foot = (void *)(data + 48);
                        foot->unified_forwarding_nodeid = 0;
                    }
                    expect(sent_direct ? DIRECT : sent_relay ? RELAY : NONE);
                }
                packet->sub_type = 0;
                gnb_payload16_set_size(packet, 48);
            }
        }
    }
    core.udp_ipv4_sockets[1] = direct;
    core.udp_ipv4_sockets[0] = relay;
    via.socket4_idx = 1;
    dst.unified_forwarding_nodeid = 0;
    dst.unified_forwarding_node_array[0].uuid64 = 0;
    conf.unified_forwarding = GNB_UNIFIED_FORWARDING_OFF;
    puts("PASS SUPER TCP/UDP local acceptance, no relay, partial and total failure");
}

static void check_receive_window(void) {
    uint64_t slots[32] = {0};
    gnb_uf_window_t rx = {0};
    assert(!gnb_uf_accept(&rx, slots, 0, 1));
    for (unsigned i = 0; i < 32; ++i)
        assert(gnb_uf_accept(&rx, slots, 1000 + i, 10));
    /* Duplicates and rejected packets never postpone recovery. */
    assert(!gnb_uf_accept(&rx, slots, 1031, 19));
    assert(!gnb_uf_accept(&rx, slots, 1, 19));
    assert(!gnb_uf_accept(&rx, slots, 1031, 20));
    assert(gnb_uf_accept(&rx, slots, 1, 20));
    assert(!gnb_uf_accept(&rx, slots, 1, 20));
    assert(!gnb_uf_accept(&rx, slots, 1031, 20));
    for (unsigned i = 2; i <= 32; ++i)
        assert(gnb_uf_accept(&rx, slots, i, 20));
    assert(!rx.retired);
    assert(gnb_uf_accept(&rx, slots, 34, 21));
    assert(gnb_uf_accept(&rx, slots, 33, 21));
    assert(!gnb_uf_accept(&rx, slots, 1, 21));
    puts("PASS receive-only rollback, retained duplicates and reordering");
}

static void check_relay_lifetime(void) {
    gnb_node_t node = {0};
    gnb_uf_refresh_candidate(&node, 11, 10);
    gnb_uf_refresh_candidate(&node, 12, 90);
    gnb_uf_refresh_candidate(&node, 12, 101);
    assert(node.unified_forwarding_node_array[0].uuid64 == 11);
    assert(node.unified_forwarding_node_array[1].last_ts_sec == 101);
    core.now_time_sec = 190;
    gnb_setup_unified_forwarding_nodeid(&core, &node);
    assert(node.unified_forwarding_nodeid == 12);
    gnb_uf_refresh_candidate(&node, 13, 191);
    core.now_time_sec = 191;
    gnb_setup_unified_forwarding_nodeid(&core, &node);
    assert(node.unified_forwarding_nodeid == 12);
    core.now_time_sec = 192;
    gnb_setup_unified_forwarding_nodeid(&core, &node);
    assert(node.unified_forwarding_nodeid == 13);
    core.now_time_sec = 282;
    gnb_setup_unified_forwarding_nodeid(&core, &node);
    assert(!node.unified_forwarding_nodeid);
    puts("PASS relay refresh uniqueness, expiry boundary and reselection");
}

int main(void) {
    setup();
    check_receive_window();
    check_relay_lifetime();
    check_cidr();
    check_send_status();
    paths(DIRECT);
    core.utc_policy = &table;
    paths(DIRECT);
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV6;
    gnb_p2p_forward_payload_to_node(&core, &dst, packet);
    expect(NONE); /* A known IPv4 address must not bypass IPv6-only mode. */
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4;
    check_uf_send(1);
    gnb_pf_ctx_t ctx = {0};
    ctx.dst_node = &dst;
    ctx.fwd_payload = packet;
    core.now_time_sec += 5;
    assert(gnb_unified_forwarding_tun(&core, &ctx) == 1);
    expect(RELAY);
    assert(dst.unified_forwarding_node_ts_sec == 100);
    packet->sub_type = 0;
    gnb_payload16_set_size(packet, 48);
    core.now_time_sec += GNB_UNIFIED_FORWARDING_NODE_ARRAY_EXPIRED_SEC + 1;
    assert(gnb_unified_forwarding_tun(&core, &ctx) < 0);
    assert(!dst.unified_forwarding_nodeid);
    expect(NONE);
    puts("PASS IPv6-only isolation and relay expiry during sends");
    apply(1, 7, 0);
    assert(gnb_utc_action(&core, 7) == GNB_UTC_FORWARD);
    paths(EXPORT);
    check_uf_send(0);
    assert(table.tx_packets == 2);
    int saved = core.udp_ipv4_sockets[0];
    core.udp_ipv4_sockets[0] = -1;
    gnb_p2p_forward_payload_to_node(&core, &via, packet);
    expect(RELAY);
    paths(NONE);
    assert(table.tx_errors == 2);
    core.udp_ipv4_sockets[0] = saved;
    paths(EXPORT);
    for (int expiry = 1; expiry <= 2; expiry++) {
        apply(1 + expiry, 7, expiry);
        assert(gnb_utc_action(&core, 7) == GNB_UTC_BLOCK);
        paths(NONE);
        check_uf_send(0);
    }
    apply(4, 7, 0);
    paths(EXPORT);
    assert(!gnb_utc_apply(&table, 5, NULL, 0));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_BLOCK);
    paths(NONE);
    check_sources();
    /* Destination stays native while policy changes for its selected hop. */
    apply(9, 9, 0);
    assert(gnb_utc_action(&core, 7) == GNB_UTC_NATIVE);
    gnb_forward_via(&core, &dst, &via, packet);
    expect(EXPORT);
    assert(!gnb_utc_block_peer(&table, 9));
    assert(gnb_forward_via(&core, &dst, &via, packet) < 0);
    expect(NONE);
    gnb_p2p_forward_payload_to_node(&core, &dst, packet);
    expect(DIRECT);
    gnb_utc_destroy(&table);
    pthread_mutex_destroy(&core.uf_receive_lock);
    free(ctl.node_zone);
    gnb_heap_release(core.heap);
    free(core.fwdu0_address_ring.address_list);
    for (int i = 0; i < NEXIT; ++i) close(receivers[i].fd);
    for (int i = 0; i < 2; ++i) close(core.udp_ipv4_sockets[i]);
    puts("PASS UTC forwarding exits, send failure, expiry and withdrawal");
}
