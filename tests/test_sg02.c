/* Isolated SG02 fixture. Reuse the node map and config helpers, link the real
 * proxy implementation with its test-only source lookup enabled. */
#if !defined(GNB_TEST_SG02) || defined(NDEBUG)
#error SG02 requires the isolated test target and active assertions
#endif
#define main proxy_regression_main
#include "test_proxy_multi_exit.c"
#undef main

static uint32_t src[2], dst;
static gnb_uuid_t pin[2];

gnb_uuid_t sg02_resolve_source(uint32_t addr) {
    /* Simulate the result of a unique binding lookup. Missing or merged
     * sources cannot safely select a default exit in this managed scope. */
    if (src[0] == src[1]) return 0;
    for (int i = 0; i < 2; ++i)
        if (addr == src[i]) return pin[i];
    return 0;
}

static void expect_paths(int i, gnb_node_t *expected) {
    assert(gnb_proxy_pick_flow(&g_core, src[i], dst, IPPROTO_TCP, 40000, 443, 0, 0) == expected);
    assert(gnb_proxy_pick_flow(&g_core, src[i], dst, IPPROTO_UDP, 40000, 443, 0, 0) == expected);
    assert(gnb_proxy_pick_flow(&g_core, src[i], dst, IPPROTO_UDP, 0, 0, 71, 1) == expected);
    assert(gnb_proxy_pick_syn(&g_core, src[i], dst, 40001, 443, 42) == expected);
}

int main(int argc, char **argv) {
    if (argc != 3 ||
        !((!strcmp(argv[1], "101") && !strcmp(argv[2], "102")) ||
          (!strcmp(argv[1], "102") && !strcmp(argv[2], "101")))) {
        fprintf(stderr, "usage: test_sg02 101 102 (or 102 101)\n");
        return 2;
    }
    snprintf(g_confdir, sizeof(g_confdir), "/tmp/gnb-sg02-%d", (int)getpid());
    assert(mkdir(g_confdir, 0700) == 0);
    g_conf.memory = GNB_MEMORY_SCALE_SMALL;
    snprintf(g_conf.conf_dir, sizeof(g_conf.conf_dir), "%s", g_confdir);
    g_core.conf = &g_conf;
    g_core.uuid_node_map = (gnb_hash32_map_t *)0x1;
    nodes_reset();
    gnb_node_t *a = node_add(101, 0x0a000001);
    gnb_node_t *b = node_add(102, 0x0a000002);
    src[0] = htonl(ip4("192.0.2.11"));
    src[1] = htonl(ip4("192.0.2.12"));
    dst = htonl(ip4("203.0.113.80"));
    pin[0] = atoi(argv[1]);
    pin[1] = atoi(argv[2]);
    gnb_node_t *first = pin[0] == 101 ? a : b;
    gnb_node_t *second = first == a ? b : a;
    write_conf("role client\nproxy on\n[default]\nexit 101 w=50 order=1\nexit 102 w=50 order=1\n");
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    expect_paths(0, first);
    expect_paths(1, second);
    gnb_node_t *left = gnb_proxy_pick_flow(&g_core, src[0], dst, IPPROTO_TCP, 40000, 443, 0, 0);
    gnb_node_t *right = gnb_proxy_pick_flow(&g_core, src[1], dst, IPPROTO_TCP, 40000, 443, 0, 0);
    assert(left == first && right == second);
    printf("SG02_SELECTED %llu %llu\n", (unsigned long long)left->uuid64,
           (unsigned long long)right->uuid64);
    sleep(1); /* same SYN sequence enters real handshake retry */
    expect_paths(0, first);
    expect_paths(1, second);
    printf("PASS SG02 192.0.2.11->%s 192.0.2.12->%s dst=203.0.113.80 TCP UDP fragment SYN retry\n", argv[1], argv[2]);

    pin[0] = second->uuid64;
    pin[1] = first->uuid64;
    expect_paths(0, second);
    expect_paths(1, first);
    puts("PASS SG02 warm-flow and fragment swap");
    node_set_online(second, 0, gnb_timestamp_sec());
    expect_paths(0, NULL);
    expect_paths(1, first);
    node_set_online(second, 1, gnb_timestamp_sec());
    expect_paths(0, second);
    puts("PASS SG02 offline rejects only bound source and recovery restores it");

    uint32_t saved = src[1];
    src[1] = src[0];
    expect_paths(0, NULL);
    src[1] = saved;
    assert(!gnb_proxy_pick_syn(&g_core, htonl(ip4("192.0.2.99")), dst, 40001, 443, 42));
    puts("PASS SG02 ambiguous and unbound sources rejected");
    write_conf("role client\nproxy on\n[default]\nexit 101 w=50 order=1\n");
    assert(gnb_proxy_cfg_load(&g_core, g_confdir) == 0);
    expect_paths(0, second == a ? a : NULL);
    expect_paths(1, first == a ? a : NULL);
    puts("PASS SG02 removed candidate cannot be selected after reload");
    char path[512];
    snprintf(path, sizeof(path), "%s/proxy.conf", g_confdir);
    assert(unlink(path) == 0);
    assert(rmdir(g_confdir) == 0);
    return 0;
}
