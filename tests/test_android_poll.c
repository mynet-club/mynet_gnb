/* Exercise the Android polling loop without a JVM or a privileged TUN. */
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include "gnb_android_poll.h"

static int ticks, packets, stop_writer, idle;
static gnb_utc_service_t service;

int gnb_utc_service_poll(gnb_utc_service_t *s) {
    assert(s == &service);
    ++ticks;
    if (idle && ticks == 2) assert(write(stop_writer, "x", 1) == 1);
    return 0;
}

void gnb_logf(gnb_log_ctx_t *log, uint8_t type, uint8_t id, uint8_t level, const char *fmt, ...) {
    (void)log; (void)type; (void)id; (void)level; (void)fmt;
}

static void consume(int fd) {
    char c;
    assert(ticks > 0 && read(fd, &c, 1) == 1 && c == 'x');
    if (++packets == 3) assert(write(stop_writer, "x", 1) == 1);
}

static ssize_t tun(gnb_core_t *core, gnb_pf_core_t *pf) {
    (void)pf;
    consume(core->tun_fd);
    return 1;
}

static void udp(gnb_core_t *core, gnb_pf_core_t *pf, uint8_t idx, int family) {
    (void)pf;
    assert(idx == 0 && (family == AF_INET6 || family == AF_INET));
    consume(family == AF_INET6 ? core->udp_ipv6_sockets[idx] : core->udp_ipv4_sockets[idx]);
}

int main(void) {
    static gnb_conf_t conf;
    static gnb_core_t core;
    gnb_worker_t worker = {0};
    int stop[2], t[2], v4[2], v6[2];
    alarm(5);
    assert(!pipe(stop) && !pipe(t) && !pipe(v4) && !pipe(v6));
    stop_writer = stop[1];
    core.utc_service = &service;
    core.conf = &conf;
    conf.activate_tun = 1;
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4 | GNB_ADDR_TYPE_IPV6;
    conf.udp4_socket_num = conf.udp6_socket_num = 1;
    core.tun_fd = t[0];
    core.udp_ipv4_sockets[0] = v4[0];
    core.udp_ipv6_sockets[0] = v6[0];
    worker.thread_worker_flag = 1;
    assert(write(t[1], "x", 1) == 1 && write(v4[1], "x", 1) == 1 && write(v6[1], "x", 1) == 1);
    gnb_android_poll(&worker, &core, NULL, stop[0], udp, tun);
    assert(ticks >= 2 && packets == 3 && !worker.thread_worker_run_flag);
    /* A queued stop wins over a packet ready at the same time. */
    assert(write(t[1], "x", 1) == 1);
    gnb_android_poll(&worker, &core, NULL, stop[0], udp, tun);
    assert(packets == 3 && !worker.thread_worker_run_flag);
    char c;
    assert(read(stop[0], &c, 1) == 1 && read(t[0], &c, 1) == 1);
    idle = 1;
    ticks = 0;
    gnb_android_poll(&worker, &core, NULL, stop[0], udp, tun);
    assert(ticks == 2 && packets == 3 && !worker.thread_worker_run_flag);
    puts("PASS Android poll: UTC tick on traffic and idle, TUN, UDP4/6, stop priority");
    return 0;
}
