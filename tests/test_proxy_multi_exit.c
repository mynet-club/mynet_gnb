/* test_proxy_multi_exit.c — 多出口权重分布、阶梯容灾、流表/分片失效切换与并发热更新稳定性测试 */
#include <arpa/inet.h>
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "gnb.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#include "gnb_time.h"

/* 最小节点表替身（链接真实 mynet/proxy/gnb_proxy.c） */
#define MAX_STUB_NODES 16

typedef struct {
    uint32_t size;
    unsigned char data[sizeof(void *)];
} stub_block_t;

typedef struct {
    stub_block_t key;
    stub_block_t val;
    gnb_kv32_t kv;
} stub_kv_slot_t;

static gnb_node_t g_nodes[MAX_STUB_NODES];
static stub_kv_slot_t g_kvs[MAX_STUB_NODES];
static int g_node_count;
static int g_allow_relay_uuid;

uint64_t gnb_timestamp_sec(void) {
    return (uint64_t)time(NULL);
}

int gnb_extensions_allow_relay(struct _gnb_core_t *core, uint64_t peer_id) {
    (void)core;
    return g_allow_relay_uuid != 0 && (uint64_t)g_allow_relay_uuid == peer_id;
}

void gnb_logf(gnb_log_ctx_t *log, uint8_t log_type, uint8_t log_id, uint8_t level, const char *format, ...) {
    (void)log;
    (void)log_type;
    (void)log_id;
    (void)level;
    (void)format;
}

gnb_kv32_t *gnb_hash32_get(gnb_hash32_map_t *hash32_map, unsigned char *key, uint32_t key_len) {
    (void)hash32_map;
    if (!key || key_len != sizeof(gnb_uuid_t)) {
        return NULL;
    }
    gnb_uuid_t id = 0;
    memcpy(&id, key, sizeof(id));
    for (int i = 0; i < g_node_count; i++) {
        if (g_nodes[i].uuid64 == id) {
            void *p = &g_nodes[i];
            g_kvs[i].key.size = sizeof(uint64_t);
            memcpy(g_kvs[i].key.data, key, sizeof(uint64_t));
            g_kvs[i].val.size = 0;
            memcpy(g_kvs[i].val.data, &p, sizeof(void *));
            g_kvs[i].kv.key = (gnb_block32_t *)&g_kvs[i].key;
            g_kvs[i].kv.value = (gnb_block32_t *)&g_kvs[i].val;
            g_kvs[i].kv.nex = NULL;
            return &g_kvs[i].kv;
        }
    }
    return NULL;
}

static void nodes_reset(void) {
    memset(g_nodes, 0, sizeof(g_nodes));
    memset(g_kvs, 0, sizeof(g_kvs));
    g_node_count = 0;
    g_allow_relay_uuid = 0;
}

static gnb_node_t *node_add(gnb_uuid_t id, uint32_t tun_ip_hostorder) {
    assert(g_node_count < MAX_STUB_NODES);
    gnb_node_t *n = &g_nodes[g_node_count++];
    memset(n, 0, sizeof(*n));
    n->uuid64 = id;
    n->tun_addr4.s_addr = htonl(tun_ip_hostorder);
    n->udp_addr_status = GNB_NODE_STATUS_IPV4_PONG;
    n->addr4_update_ts_sec = (uint64_t)time(NULL);
    return n;
}

static void node_set_online(gnb_node_t *n, int online, uint64_t ts_sec) {
    if (online) {
        n->udp_addr_status |= GNB_NODE_STATUS_IPV4_PONG;
        n->addr4_update_ts_sec = ts_sec;
    } else {
        n->udp_addr_status &= ~(GNB_NODE_STATUS_IPV4_PONG | GNB_NODE_STATUS_IPV6_PONG);
        n->addr4_update_ts_sec = ts_sec;
    }
}

static char g_confdir[256];
static gnb_core_t g_core;
static gnb_conf_t g_conf;

static void write_conf(const char *body) {
    char path[512];
    snprintf(path, sizeof(path), "%s/proxy.conf", g_confdir);
    FILE *f = fopen(path, "w");
    assert(f != NULL);
    fputs(body, f);
    fclose(f);
}

static uint32_t ip4(const char *s) {
    struct in_addr a;
    assert(inet_pton(AF_INET, s, &a) == 1);
    return ntohl(a.s_addr);
}

static void test_weight_distribution(void) {
    nodes_reset();
    gnb_node_t *n1 = node_add(1001, 0x0a000001);
    gnb_node_t *n2 = node_add(1002, 0x0a000002);
    gnb_node_t *n3 = node_add(1003, 0x0a000003);

    /* 70 : 20 : 10 权重分布验证（20,000 次采样，误差需 < 2.0%） */
    write_conf(
        "role client\nproxy on\n"
        "[default]\n"
        "exit 1001 w=70 order=1\n"
        "exit 1002 w=20 order=1\n"
        "exit 1003 w=10 order=1\n"
    );
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);

    int c1 = 0, c2 = 0, c3 = 0;
    const int N = 20000;
    for (int i = 0; i < N; i++) {
        gnb_node_t *p = gnb_proxy_pick_exit(&g_core, ip4("8.8.8.8"));
        assert(p != NULL);
        if (p == n1) c1++;
        else if (p == n2) c2++;
        else if (p == n3) c3++;
        else assert(0);
    }
    double r1 = (double)c1 / N;
    double r2 = (double)c2 / N;
    double r3 = (double)c3 / N;
    assert(fabs(r1 - 0.70) < 0.02);
    assert(fabs(r2 - 0.20) < 0.02);
    assert(fabs(r3 - 0.10) < 0.02);

    /* 99 : 1 极端权重验证 */
    write_conf(
        "role client\nproxy on\n"
        "[default]\n"
        "exit 1001 w=99\n"
        "exit 1002 w=1\n"
    );
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    c1 = c2 = 0;
    for (int i = 0; i < N; i++) {
        gnb_node_t *p = gnb_proxy_pick_exit(&g_core, ip4("1.1.1.1"));
        if (p == n1) c1++;
        else if (p == n2) c2++;
        else assert(0);
    }
    assert(fabs((double)c1 / N - 0.99) < 0.01);
    assert(fabs((double)c2 / N - 0.01) < 0.01);

    printf("PASS weight distribution: 70/20/10=(%.3f/%.3f/%.3f) 99/1=(%.3f/%.3f)\n",
           r1, r2, r3, (double)c1 / N, (double)c2 / N);
}

static void test_pc_priority(void) {
    nodes_reset();
    uint64_t now = gnb_timestamp_sec();
    gnb_node_t *one = node_add(1101, 0x0a000001);
    gnb_node_t *two = node_add(1102, 0x0a000002);
    gnb_node_t *three = node_add(1103, 0x0a000003);
    write_conf("role client\nproxy on\n[default]\n"
               "exit 1103 w=90 order=3\nexit 1101 w=1 order=1\nexit 1102 w=10 order=2\n");
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    uint32_t dst = ip4("9.9.9.9");
    assert(gnb_proxy_pick_exit(&g_core, dst) == one);
    node_set_online(one, 0, now);
    assert(gnb_proxy_pick_exit(&g_core, dst) == two);
    node_set_online(two, 0, now);
    assert(gnb_proxy_pick_exit(&g_core, dst) == three);
    node_set_online(three, 0, now);
    assert(gnb_proxy_pick_exit(&g_core, dst) == NULL);
    node_set_online(two, 1, now);
    node_set_online(one, 1, now);
    one->udp_addr_status |= GNB_NODE_RECOVERING;
    assert(gnb_proxy_pick_exit(&g_core, dst) == two);
    one->udp_addr_status &= ~GNB_NODE_RECOVERING;
    assert(gnb_proxy_pick_exit(&g_core, dst) == one);
    puts("PASS PC 1 -> 2 -> 3 -> none -> recovery");
}

static void test_order_failover_and_recovery(void) {
    nodes_reset();
    uint64_t now = (uint64_t)time(NULL);
    gnb_node_t *p1 = node_add(2001, 0x0a000011);
    gnb_node_t *p2 = node_add(2002, 0x0a000012);
    gnb_node_t *b1 = node_add(2003, 0x0a000013);
    gnb_node_t *b2 = node_add(2004, 0x0a000014);

    write_conf(
        "role client\nproxy on\n"
        "[default]\n"
        "exit 2001 w=50 order=1\n"
        "exit 2002 w=50 order=1\n"
        "exit 2003 w=80 order=2\n"
        "exit 2004 w=20 order=2\n"
    );
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);

    /* 1) order=1 健康时只选 p1/p2 */
    for (int i = 0; i < 200; i++) {
        gnb_node_t *e = gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9"));
        assert(e == p1 || e == p2);
    }

    p1->udp_addr_status |= GNB_NODE_INGRESS_MASK;
    p2->udp_addr_status |= GNB_NODE_INGRESS_MASK;
    g_allow_relay_uuid = 2001;
    gnb_node_t *backup = gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9"));
    assert(backup == b1 || backup == b2);
    p2->udp_addr_status &= ~GNB_NODE_INGRESS_CLOSED;
    assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == p2);
    p2->udp_addr_status |= GNB_NODE_RECOVERING;
    backup = gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9"));
    assert(backup == b1 || backup == b2);
    node_set_online(b1, 0, now);
    node_set_online(b2, 0, now);
    assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == p2);
    p2->udp_addr_status |= GNB_NODE_INGRESS_CLOSED;
    assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == NULL);
    node_set_online(b1, 1, now);
    node_set_online(b2, 1, now);
    p2->udp_addr_status &= ~GNB_NODE_PROXY_FLAGS;
    p1->udp_addr_status &= ~GNB_NODE_INGRESS_MASK;
    g_allow_relay_uuid = 0;

    gnb_uuid_t probes[GNB_PROXY_PROBE_CAP];
    assert(gnb_proxy_probe_ids(probes) == 4);
    p1->udp_addr_status |= GNB_NODE_MISS_MASK;
    for (int i = 0; i < 100; i++)
        assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == p2);
    p1->udp_addr_status &= ~GNB_NODE_MISS_MASK;

    /* 2) p1 过期（PONG 超时 >60s），仍只选 p2 */
    p1->addr4_update_ts_sec = now - GNB_PROXY_PONG_TTL_SEC - 5;
    for (int i = 0; i < 100; i++) {
        assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == p2);
    }

    /* 3) p2 也离线，自动降级到 order=2 并按 80/20 加权 */
    node_set_online(p2, 0, now);
    int cb1 = 0, cb2 = 0;
    for (int i = 0; i < 5000; i++) {
        gnb_node_t *e = gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9"));
        if (e == b1) cb1++;
        else if (e == b2) cb2++;
        else assert(0);
    }
    assert(fabs((double)cb1 / 5000.0 - 0.80) < 0.03);
    assert(fabs((double)cb2 / 5000.0 - 0.20) < 0.03);

    /* 4) p1 恢复后立刻切回 order=1 */
    node_set_online(p1, 1, now);
    for (int i = 0; i < 50; i++) {
        assert(gnb_proxy_pick_exit(&g_core, ip4("9.9.9.9")) == p1);
    }

    puts("PASS order-tier failover and recovery");
}

static void test_flow_and_frag_failover_stability(void) {
    nodes_reset();
    uint64_t now = (uint64_t)time(NULL);
    gnb_node_t *a = node_add(3001, 0x0a000021);
    gnb_node_t *b = node_add(3002, 0x0a000022);

    write_conf(
        "role client\nproxy on\n"
        "[default]\n"
        "exit 3001 w=10 order=1\n"
        "exit 3002 w=10 order=2\n"
    );
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);

    uint32_t src = htonl(ip4("10.0.0.100"));
    uint32_t dst = htonl(ip4("1.1.1.1"));

    /* 1) 健康时同一 5 元组稳定粘在出口 A */
    for (int i = 0; i < 50; i++) {
        gnb_node_t *e = gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 41000, 443, 1, 0);
        assert(e == a);
    }

    /* 2) 出口 A 掉线：下一包必须立刻切换到健康出口 B（不再黑洞 300s） */
    node_set_online(a, 0, now);
    gnb_node_t *switched = gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 41000, 443, 2, 0);
    assert(switched == b);

    /* 3) 分片表同样验证：先绑 B，B 掉线且 A 恢复后立刻切到 A */
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_UDP, 0, 0, 777, 1) == b);
    node_set_online(a, 1, now);
    node_set_online(b, 0, now);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_UDP, 0, 0, 777, 1) == a);

    /* 4) proxy.conf 热更新移除当前出口 A 后，已有流立刻重选到 B */
    node_set_online(b, 1, now);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 42000, 443, 3, 0) == a);
    write_conf(
        "role client\nproxy on\n"
        "[default]\n"
        "exit 3002 w=10 order=1\n"
    );
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 42000, 443, 4, 0) == b);

    /* A healthy tunnel can still black-hole new TCP connections. Only a
     * retransmitted SYN on the same flow can switch to the other exit. */
    assert(gnb_proxy_pick_syn(&g_core, src, dst, 42010, 443, 10) == b);
    sleep(1);
    assert(gnb_proxy_pick_syn(&g_core, src, dst, 42010, 443, 10) == b);
    write_conf("role client\nproxy on\n[default]\nexit 3001 w=10 order=1\nexit 3002 w=10 order=1\n");
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    gnb_node_t *first = gnb_proxy_pick_syn(&g_core, src, dst, 42011, 443, 42);
    assert(first == a || first == b);
    gnb_node_t *est = gnb_proxy_pick_syn(&g_core, src, dst, 42012, 443, 43);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 42012, 443, 9, 0) == est);
    gnb_node_t *reuse = gnb_proxy_pick_syn(&g_core, src, dst, 42013, 443, 44);
    sleep(1);
    gnb_node_t *retry = gnb_proxy_pick_syn(&g_core, src, dst, 42011, 443, 42);
    assert(retry == (first == a ? b : a));
    assert(gnb_proxy_pick_syn(&g_core, src, dst, 42012, 443, 43) == est);
    assert(gnb_proxy_pick_syn(&g_core, src, dst, 42013, 443, 45) == reuse);
    sleep(1);
    assert(gnb_proxy_pick_syn(&g_core, src, dst, 42011, 443, 42) == retry);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 42011, 443, 8, 0) == retry);

    /* 5) proxy off 热更新后，已有流立刻返回 NULL */
    write_conf("role client\nproxy off\n[default]\nexit 3002 w=10\n");
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    assert(gnb_proxy_pick_flow(&g_core, src, dst, IPPROTO_TCP, 42000, 443, 5, 0) == NULL);

    puts("PASS flow and fragment failover + hot-reload invalidation");
}

static volatile int g_stress_stop;

static void *stress_reader(void *arg) {
    int tid = *(int *)arg;
    uint32_t src = htonl(ip4("10.0.0.200"));
    uint32_t dst = htonl(ip4("8.8.4.4"));
    for (int i = 0; !g_stress_stop && i < 20000; i++) {
        gnb_node_t *e = gnb_proxy_pick_flow(
            &g_core, src, dst, IPPROTO_TCP, (uint16_t)(30000 + tid * 100 + (i % 64)), 443, (uint16_t)i, 0
        );
        if (e != NULL) {
            assert(e->uuid64 == 4001 || e->uuid64 == 4002);
        }
    }
    return NULL;
}

static void test_concurrent_hot_reload_stability(void) {
    nodes_reset();
    node_add(4001, 0x0a000031);
    node_add(4002, 0x0a000032);

    const char *c1 = "role client\nproxy on\n[default]\nexit 4001 w=70\nexit 4002 w=30\n";
    const char *c2 = "role client\nproxy on\n[default]\nexit 4001 w=30\nexit 4002 w=70\n";
    write_conf(c1);
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);

    g_stress_stop = 0;
    pthread_t th[4];
    int ids[4] = {0, 1, 2, 3};
    for (int i = 0; i < 4; i++) {
        assert(pthread_create(&th[i], NULL, stress_reader, &ids[i]) == 0);
    }
    for (int r = 0; r < 100; r++) {
        write_conf((r % 2 == 0) ? c2 : c1);
        assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    }
    g_stress_stop = 1;
    for (int i = 0; i < 4; i++) {
        pthread_join(th[i], NULL);
    }
    puts("PASS concurrent multi-exit hot-reload stability");
}

#if defined(__linux__) && !defined(GNB_TEST_SG02) && !defined(GNB_SG_LAB)
static void test_gateway_pins(void) {
    nodes_reset();
    gnb_node_t *one = node_add(101, 0x0a000001);
    gnb_node_t *two = node_add(102, 0x0a000002);
    uint32_t a = htonl(ip4("192.0.2.11")), b = htonl(ip4("192.0.2.12"));
    uint32_t dst = htonl(ip4("203.0.113.80"));
    char path[512], ack[512];
    snprintf(path, sizeof(path), "%s/gateway.pins", g_confdir);
    snprintf(ack, sizeof(ack), "%s/gateway.pins.ack", g_confdir);
    write_conf("role client\nproxy on\n[default]\nexit 101 w=50\nexit 102 w=50\n");
    for (int i = 0; i < 2; ++i) {
        FILE *f = fopen(path, "w");
        assert(f);
        assert(!chmod(path, 0600));
        fprintf(f, "gateway-pins-v1 %032d 2\n192.0.2.11 %d\n192.0.2.12 %d\n", i+1, 101+i, 102-i);
        assert(!fclose(f));
        assert(!gnb_proxy_cfg_load(&g_core, g_confdir));
        gnb_node_t *x = i ? two : one, *y = i ? one : two;
        assert(!gnb_proxy_static_source_allowed(a));
        assert(gnb_proxy_pick_syn(&g_core,a,dst,42001,443,1) == x);
        assert(gnb_proxy_pick_flow(&g_core,b,dst,IPPROTO_UDP,0,0,71,1) == y);
        node_set_online(x, 0, gnb_timestamp_sec());
        assert(!gnb_proxy_pick_syn(&g_core,a,dst,42001,443,1));
        assert(gnb_proxy_pick_flow(&g_core,b,dst,IPPROTO_UDP,0,0,71,1) == y);
        node_set_online(x, 1, gnb_timestamp_sec());
    }
    FILE *f = fopen(path, "w");
    assert(f);
    fputs("gateway-pins-v1 00000000000000000000000000000003 2\n192.0.2.11 101\n192.0.2.11 102\n", f);
    assert(!fclose(f));
    assert(!gnb_proxy_cfg_load(&g_core, g_confdir));
    assert(!gnb_proxy_pick_syn(&g_core,a,dst,42001,443,1));
    assert(!unlink(path));
    assert(!gnb_proxy_cfg_load(&g_core, g_confdir));
    assert(!gnb_proxy_pick_syn(&g_core,a,dst,42001,443,1));
    f = fopen(path, "w");
    assert(f);
    assert(!chmod(path, 0600));
    fputs("gateway-pins-v1 00000000000000000000000000000004 0\n",f);
    assert(!fclose(f));
    assert(!gnb_proxy_cfg_load(&g_core, g_confdir));
    assert(gnb_proxy_static_source_allowed(a));
    assert(gnb_proxy_pick_syn(&g_core,a,dst,42001,443,1));
    assert(!unlink(path));
    assert(!unlink(ack));
    puts("PASS production source pins, reload, reject malformed, retire");
}
#endif

int main(void) {
    snprintf(g_confdir, sizeof(g_confdir), "/tmp/gnb-proxy-multi-%d", (int)getpid());
    assert(mkdir(g_confdir, 0700) == 0);
    memset(&g_core, 0, sizeof(g_core));
    memset(&g_conf, 0, sizeof(g_conf));
    g_conf.memory = GNB_MEMORY_SCALE_SMALL;
    snprintf(g_conf.conf_dir, sizeof(g_conf.conf_dir), "%s", g_confdir);
    g_core.conf = &g_conf;
    g_core.uuid_node_map = (gnb_hash32_map_t *)0x1;

    test_weight_distribution();
    test_pc_priority();
    test_order_failover_and_recovery();
    test_flow_and_frag_failover_stability();
    test_concurrent_hot_reload_stability();
#if defined(__linux__) && !defined(GNB_TEST_SG02) && !defined(GNB_SG_LAB)
    test_gateway_pins();
#endif

    char path[512];
    snprintf(path, sizeof(path), "%s/proxy.conf", g_confdir);
    unlink(path);
    rmdir(g_confdir);
    return 0;
}
