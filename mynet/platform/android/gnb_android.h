#pragma once
#include <stddef.h>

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
void gnb_android_set_tun_fd(int fd);
