/*
 * Android VpnService TUN driver for MyNet GNB
 *
 * Replaces Linux /dev/net/tun + ioctl setup with a pre-configured tun_fd
 * created by Android VpnService.Builder.establish(), and hooks bind_socket_if()
 * to call VpnService.protect(fd) on all GNB UDP sockets to prevent routing loops.
 */

#include <unistd.h>
#include <stdint.h>
#if defined(__ANDROID__)
#include <android/log.h>
#define GNB_DRV_LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, "GnbDrv", __VA_ARGS__)
#define GNB_DRV_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GnbDrv", __VA_ARGS__)
#define GNB_DRV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GnbDrv", __VA_ARGS__)
#else
#include <stdio.h>
#define GNB_DRV_LOGD(...) do { } while (0)
#define GNB_DRV_LOGI(...) do { printf(__VA_ARGS__); printf("\n"); } while (0)
#define GNB_DRV_LOGE(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#endif

#include "gnb.h"
#include "gnb_tun_drv.h"

#include "gnb_android.h"

static int g_android_tun_fd = -1;
static gnb_android_ops_t hooks;

void gnb_android_set_ops(const gnb_android_ops_t *ops) {
    hooks = ops ? *ops : (gnb_android_ops_t){0};
}

int gnb_android_protect_socket(int fd) {
    return fd >= 0 && hooks.protect_socket && hooks.protect_socket(fd);
}

void gnb_android_set_tun_fd(int fd) {
    g_android_tun_fd = fd;
    if (hooks.tun_changed) hooks.tun_changed(fd);
}

/*
 * Called by gnb_core_create() right after all UDPv4/UDPv6 sockets are created
 * and bound. On Android we protect every socket via VpnService.protect(fd) so
 * GNB transport packets bypass the TUN interface even under 0.0.0.0/0 routes.
 */
void bind_socket_if(gnb_core_t *gnb_core) {
    int i;
    if (NULL == gnb_core || NULL == gnb_core->conf) {
        return;
    }
    if (NULL == hooks.protect_socket) {
        GNB_DRV_LOGE("protect callback is not registered; sockets will NOT be protected");
        return;
    }
    if (gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6) {
        for (i = 0; i < gnb_core->conf->udp6_socket_num; i++) {
            int fd = gnb_core->udp_ipv6_sockets[i];
            if (fd >= 0) {
                int ok = hooks.protect_socket(fd);
                GNB_DRV_LOGI("protect udp6 socket[%d] fd=%d -> %s", i, fd, ok ? "ok" : "FAIL");
            }
        }
    }
    if (gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4) {
        for (i = 0; i < gnb_core->conf->udp4_socket_num; i++) {
            int fd = gnb_core->udp_ipv4_sockets[i];
            if (fd >= 0) {
                int ok = hooks.protect_socket(fd);
                GNB_DRV_LOGI("protect udp4 socket[%d] fd=%d -> %s", i, fd, ok ? "ok" : "FAIL");
            }
        }
    }
}

static int init_tun_android(gnb_core_t *gnb_core) {
    gnb_core->tun_fd = -1;
    return 0;
}

static int open_tun_android(gnb_core_t *gnb_core) {
    int fd = g_android_tun_fd;
    if (fd < 0) {
        GNB_DRV_LOGE("open_tun_android failed: invalid tun_fd=%d", fd);
        return -2;
    }
    if (-1 != gnb_core->tun_fd) {
        return -1;
    }
    gnb_core->tun_fd = fd;
    GNB_DRV_LOGI("open_tun_android attached tun_fd=%d", fd);
    return 0;
}

static int read_tun_android(gnb_core_t *core, void *buf, size_t size) {
    if (core->tun_fd < 0) return -1;
    ssize_t n = read(core->tun_fd, buf, size);
    if (n > 0 && hooks.consume_read && hooks.consume_read(core->tun_fd, buf, (size_t)n))
        return 0; /* Return to poll so stop and other ready FDs cannot starve. */
    return (int)n;
}

static int write_tun_android(gnb_core_t *core, void *buf, size_t size) {
    if (core->tun_fd < 0) return -1;
    _Alignas(uint32_t) unsigned char scratch[2048];
    if (hooks.rewrite_write && size <= sizeof(scratch) &&
        hooks.rewrite_write(buf, size, scratch, sizeof(scratch)))
        buf = scratch;
    return (int)write(core->tun_fd, buf, size);
}

static int close_tun_android(gnb_core_t *gnb_core) {
    if (hooks.tun_closed) hooks.tun_closed();
    GNB_DRV_LOGI("close_tun_android detached tun_fd=%d", gnb_core->tun_fd);
    gnb_core->tun_fd = -1;
    return 0;
}

static int release_tun_android(gnb_core_t *gnb_core) {
    (void)gnb_core;
    return 0;
}

gnb_tun_drv_t gnb_tun_drv_android = {
    init_tun_android,
    open_tun_android,
    read_tun_android,
    write_tun_android,
    close_tun_android,
    release_tun_android
};
