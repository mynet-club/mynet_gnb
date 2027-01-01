#pragma once
#include <stdint.h>

/* Historical discovery in this network session only. Never a live path. */
typedef struct { uint64_t id, stamp, since; int linked; } gnb_wifi_member;
static inline void gnb_wifi_register(gnb_wifi_member *m,uint64_t id,uint64_t stamp) {
    if (!id || !stamp || stamp<m->since || stamp<m->stamp) return;
    m->id=id;
    m->stamp=stamp;
}
static inline int gnb_wifi_moved(gnb_wifi_member *m,uint64_t since) {
    if (since<=m->since) return 0;
    m->since=since;
    if (m->stamp>=since) return 0;
    m->id=0;
    m->linked=0;
    return 1;
}
static inline int gnb_wifi_member_seen(gnb_wifi_member *m,uint64_t id,int connected) {
    if (!id || m->id!=id || (m->linked && !connected)) {
        m->id=0;
        m->linked=0;
        return 0;
    }
    if (connected) m->linked=1;
    return 1;
}

/* Registration can schedule a request, never authorize a route or the L badge. */
typedef struct { uint32_t local; uint64_t stamp, received; } gnb_wifi_notice;
static inline int gnb_wifi_notice_update(gnb_wifi_notice *r, uint32_t local,
                                         uint64_t stamp, uint64_t now) {
    if (!local || !stamp || stamp<=r->stamp ||
        (stamp>now ? stamp-now : now-stamp)>5000000) return 0;
    *r=(gnb_wifi_notice){local,stamp,now};
    return 1;
}
static inline int gnb_wifi_notice_live(gnb_wifi_notice r,uint32_t local,uint64_t now) {
    return local && local==r.local && r.received && now>=r.received && now-r.received<=14000000;
}

/* Read-only evidence for a mobile badge. Neither discovery nor forwarding
 * consumes this state. All IPv4 fields are host order. */
typedef struct {
    uint32_t local, peer;
    uint64_t first_beacon, last_beacon, pong;
    uint16_t port;
} gnb_wifi_proof;

static inline void gnb_wifi_beacon(gnb_wifi_proof *p, uint32_t local, uint32_t peer,
                                   uint64_t stamp, int same_sender) {
    if (!same_sender || p->local!=local || p->peer!=peer ||
        stamp<=p->last_beacon || stamp-p->last_beacon>14000000) {
        *p=(gnb_wifi_proof){.local=local,.peer=peer,.first_beacon=stamp};
    }
    p->last_beacon=stamp;
}

static inline void gnb_wifi_pong(gnb_wifi_proof *p, uint32_t ip, uint16_t port, uint64_t arrival) {
    if (ip!=p->peer || !port) {
        *p=(gnb_wifi_proof){0};
        return;
    }
    p->port=port;
    p->pong=arrival;
}

static inline int gnb_wifi_proven(const gnb_wifi_proof *p, uint32_t local, uint32_t gateway,
                                  uint32_t peer, uint16_t port, uint64_t now) {
    return local && gateway && peer && port && peer!=gateway && peer!=local &&
        p->local==local && p->peer==peer && p->port==port &&
        p->first_beacon && p->last_beacon>=p->first_beacon &&
        p->last_beacon-p->first_beacon>=3000000 &&
        now>=p->last_beacon && now-p->last_beacon<=14000000 &&
        p->pong && now>=p->pong && now-p->pong<=30000000;
}

/* An established Wi-Fi endpoint can outlive the display proof. The stock
 * heartbeat is 37s (quantized by sync), longer than our 30s PONG limit.
 * Renew only on a fresh authenticated beacon, never on a UI poll. */
typedef struct {
    uint64_t stamp;
    uint32_t local, peer;
    uint16_t port, socket_idx;
} gnb_wifi_check;

static inline int gnb_wifi_due(const gnb_wifi_proof *p, const gnb_wifi_check *q,
                               uint32_t ip, uint16_t port, uint64_t now) {
    /* A port change invalidates the old verdict immediately. It must not
     * prevent challenging the live socket. Only its own reply can certify it. */
    return p->peer==ip && port && p->local && now>=p->pong &&
        (!p->pong || p->port!=port || now-p->pong>=18000000) && p->last_beacon==now &&
        p->first_beacon && now>=p->first_beacon && now-p->first_beacon>=3000000 &&
        (!q->stamp || (now>=q->stamp && now-q->stamp>=5000000));
}

/* Coalesce fan-out across bound sockets. Never remember a destination.
 * A delayed worker must fall back to the ordinary beacon checks. */
static inline int gnb_wifi_settled(uint64_t *changed, uint64_t now) {
    if (!*changed) return 0;
    if (now<*changed || now-*changed>2000000) {
        *changed=0;
        return 0;
    }
    if (now-*changed<75000) return 0;
    *changed=0;
    return 1;
}

/* A signed PING changed the selected port between broadcasts. Only
 * re-challenge an already proven IP with a still fresh beacon pair. */
static inline int gnb_wifi_port_due(const gnb_wifi_proof *p, const gnb_wifi_check *q,
                                    uint32_t ip, uint16_t port, uint64_t now) {
    return p->local && p->peer==ip && ip && port && p->port && port!=p->port &&
        p->first_beacon && p->last_beacon>=p->first_beacon &&
        p->last_beacon-p->first_beacon>=3000000 &&
        now>=p->last_beacon && now-p->last_beacon<=14000000 &&
        p->pong && now>=p->pong && now-p->pong<=30000000 &&
        (!q->stamp || (now>=q->stamp && now-q->stamp>=
            (q->port==port ? 5000000ULL : 1000000ULL)));
}

static inline int gnb_wifi_accept(const gnb_wifi_proof *p, const gnb_wifi_check *q,
                                  uint64_t echo, uint64_t rx, uint32_t ip,
                                  uint16_t port, unsigned socket_idx) {
    return echo && echo==q->stamp && rx>=echo && rx-echo<2000000 &&
        p->pong<echo && p->first_beacon && p->first_beacon<=echo &&
        q->local==p->local && q->peer==ip && p->peer==ip &&
        port && q->port==port && q->socket_idx==socket_idx;
}
