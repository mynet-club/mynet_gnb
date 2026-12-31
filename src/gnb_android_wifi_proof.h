#pragma once
#include <stdint.h>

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
