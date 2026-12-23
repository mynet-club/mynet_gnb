#pragma once
#include <stdint.h>

struct _gnb_core_t;
int gnb_android_can_relay(struct _gnb_core_t *core, uint64_t peer);

typedef int (*gnb_android_protect_fn)(int fd);
void gnb_android_set_tun_fd(int tun_fd);
void gnb_android_set_protect_callback(gnb_android_protect_fn cb);
void gnb_android_set_smart_dns(int enabled, const char *overseas_dns_ip);

/* Implemented by the Android app's JNI and Go bridges. */
void gnb_android_release_stopping_fd(void);
int mynet_dns_should_proxy(const char *qname);
int mynet_dns_query_domestic(const unsigned char *req, int req_len, unsigned char *resp, int resp_cap);
