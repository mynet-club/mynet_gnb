/* Host-only socket pairs stand in for a VpnService TUN. No product libraries. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "gnb.h"
#include "gnb_android.h"

extern gnb_tun_drv_t gnb_tun_drv_android;
extern void bind_socket_if(gnb_core_t *);
static int changes, closed, protected_count, current = -1;
static int protect(int fd) { assert(fd >= 0); ++protected_count; return 1; }
static void changed(int fd) { ++changes; current = fd; }
static void on_close(void) { ++closed; }
static int consume(int fd, void *packet, size_t n) {
    assert(fd == current && n == 1);
    return *(char *)packet == 'x';
}
static int rewrite(const void *packet, size_t n, void *scratch, size_t cap) {
    assert(n <= cap && n == 1 && *(const char *)packet == 'a');
    *(char *)scratch = 'b';
    return 1;
}
int main(void) {
    static gnb_core_t core;
    static gnb_conf_t conf;
    int pair[2];
    char c;
    gnb_tun_drv_t *drv = &gnb_tun_drv_android;
    alarm(5);
    assert(!socketpair(AF_UNIX, SOCK_DGRAM, 0, pair));
    core.conf = &conf;
    conf.udp_socket_type = GNB_ADDR_TYPE_IPV4 | GNB_ADDR_TYPE_IPV6;
    conf.udp4_socket_num = conf.udp6_socket_num = 1;
    core.udp_ipv4_sockets[0] = pair[0];
    core.udp_ipv6_sockets[0] = pair[1];
    for (int enabled = 0; enabled <= 1; ++enabled) {
        gnb_android_ops_t ops = {.protect_socket = protect, .tun_changed = changed,
            .tun_closed = on_close, .consume_read = enabled ? consume : NULL,
            .rewrite_write = enabled ? rewrite : NULL};
        gnb_android_set_ops(&ops);
        memset(&ops, 0, sizeof(ops));
        gnb_android_set_tun_fd(pair[0]);
        assert(!drv->init_tun(&core) && !drv->open_tun(&core));
        bind_socket_if(&core);
        assert(write(pair[1], "x", 1) == 1);
        assert(drv->read_tun(&core, &c, 1) == (enabled ? 0 : 1));
        c = 'a';
        assert(drv->write_tun(&core, &c, 1) == 1 && c == 'a');
        assert(read(pair[1], &c, 1) == 1 && c == (enabled ? 'b' : 'a'));
        gnb_android_set_tun_fd(-1);
        assert(!drv->close_tun(&core) && core.tun_fd == -1);
    }
    assert(current == -1 && changes == 4 && closed == 2 && protected_count == 4);
    assert(!gnb_android_protect_socket(-1));
    assert(gnb_android_protect_socket(pair[0]) && protected_count==5);
    gnb_android_set_ops(NULL);
    assert(!gnb_android_protect_socket(pair[0]));
    close(pair[0]); close(pair[1]);
    puts("PASS standalone Android driver: callback ownership, protect, optional filters and reconnect");
}
