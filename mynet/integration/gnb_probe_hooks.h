#pragma once
#include <stdint.h>
struct _gnb_core_t;
#ifdef GNB_NO_PROBE
#define gnb_ext_probe_ordinary(c,ids,n) ((void)0)
#define gnb_ext_probe_init(c,d) ((void)0)
#define gnb_ext_probe_tick(c) ((void)0)
#define gnb_ext_probe_discovery(c,p) 1
#define gnb_ext_probe_first_request(c,p) 0
#define gnb_ext_probe_pair(c,a,b) 1
#define gnb_ext_probe_allow_full_detect(c) 1
#define gnb_ext_probe_consume_budget(c,p) 1
#else
void gnb_ext_probe_ordinary(struct _gnb_core_t *, const uint64_t *, unsigned);
void gnb_ext_probe_init(struct _gnb_core_t *, const char *);
void gnb_ext_probe_tick(struct _gnb_core_t *);
int gnb_ext_probe_discovery(struct _gnb_core_t *, uint64_t);
int gnb_ext_probe_first_request(struct _gnb_core_t *, uint64_t);
int gnb_ext_probe_pair(struct _gnb_core_t *, uint64_t, uint64_t);
int gnb_ext_probe_allow_full_detect(struct _gnb_core_t *);
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
struct sockaddr_in;
uint64_t gnb_ext_probe_ping_candidate(struct _gnb_core_t *, struct sockaddr_in *, uint64_t *);
int gnb_ext_probe_charge_lan(struct _gnb_core_t *, uint64_t, uint64_t);
int gnb_ext_probe_charge_ping(struct _gnb_core_t *, uint64_t, uint64_t);
#endif
int gnb_ext_probe_consume_budget(struct _gnb_core_t *, uint64_t);
#endif

struct _gnb_node_t;
struct _gnb_address_t;
#ifdef GNB_NO_PROBE
#define gnb_ext_probe_reply(c,p,a,s,w) 1
#define gnb_ext_probe_pong(c,n,t) ((void)0)
#define gnb_ext_probe_use_fwd(c,n,f) 0
#define gnb_ext_probe_denied(c,id) ((void)0)
#define gnb_ext_probe_round(c,now) ((void)0)
#define gnb_ext_probe_echo(c,id,ip,addr,port,ts,now) ((void)0)
#define gnb_ext_probe_need(c,n) ((void)0)
#define gnb_ext_probe_ticket(c,a,b) 0
#define gnb_ext_probe_enqueue(c,n,id,ts,now,addr) ((void)0)
#define gnb_ext_probe_due(c,addr) 0
#define gnb_ext_probe_confirm(c) 0
#else
int gnb_ext_probe_reply(struct _gnb_core_t *, uint64_t, const struct _gnb_address_t *, uint64_t, uint64_t);
void gnb_ext_probe_pong(struct _gnb_core_t *, struct _gnb_node_t *, uint64_t);
int gnb_ext_probe_use_fwd(struct _gnb_core_t *, struct _gnb_node_t *, struct _gnb_node_t *);
void gnb_ext_probe_denied(struct _gnb_core_t *, uint64_t);
void gnb_ext_probe_round(struct _gnb_core_t *, uint64_t);
void gnb_ext_probe_echo(struct _gnb_core_t *, uint64_t, uint32_t, const void *, uint16_t, uint64_t, uint64_t);
void gnb_ext_probe_need(struct _gnb_core_t *, struct _gnb_node_t *);
uint64_t gnb_ext_probe_ticket(struct _gnb_core_t *, uint64_t, uint64_t);
void gnb_ext_probe_enqueue(struct _gnb_core_t *, struct _gnb_node_t *, uint64_t, uint64_t,
                           uint64_t, const struct _gnb_address_t *);
struct _gnb_node_t *gnb_ext_probe_confirm(struct _gnb_core_t *);
uint64_t gnb_ext_probe_due(struct _gnb_core_t *, struct _gnb_address_t *);
#endif
