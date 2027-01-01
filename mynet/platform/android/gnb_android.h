#pragma once
#include <stddef.h>
#include <stdint.h>
#define GNB_ANDROID_WIFI_PROOF 1
struct _gnb_core_t;
#define GNB_ANDROID_WIFI_CONTEXT 2
int gnb_android_lan_discovered(struct _gnb_core_t *core, size_t index, int connected);
#define GNB_ANDROID_LAN_NOTICE 1
#define GNB_ANDROID_LOCAL_REPLY 1
int gnb_android_local_reply(struct _gnb_core_t *core, size_t index, uint32_t local, uint32_t gateway);
int gnb_android_lan_notice(struct _gnb_core_t *core, size_t index, uint32_t local);
void gnb_android_wifi_context(struct _gnb_core_t *core, uint32_t local, uint32_t gateway, uint64_t handle);
int gnb_android_wifi_proven(struct _gnb_core_t *core, size_t index, uint32_t local,
                            uint32_t gateway, uint32_t peer, uint16_t port);

/* One VPN per process. Install a copy before starting any workers. Call
 * set_tun_fd(-1) before stop, then join workers before replacing callbacks.
 * Buffers are borrowed for one call. Packet hooks are optional. */
typedef struct {
    int (*protect_socket)(int fd);
    void (*tun_changed)(int fd);
    void (*tun_closed)(void);
    /* May edit in place. Nonzero consumes the packet. */
    int (*consume_read)(int fd, void *packet, size_t len);
    /* Nonzero selects a same-length copy in scratch, leaving packet intact. */
    int (*rewrite_write)(const void *packet, size_t len, void *scratch, size_t capacity);
} gnb_android_ops_t;

void gnb_android_set_ops(const gnb_android_ops_t *ops);
int gnb_android_protect_socket(int fd);
void gnb_android_set_tun_fd(int fd);
