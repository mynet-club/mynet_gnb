#pragma once
#include "gnb_lan_memory.h"

/* The Android VPN process owns one worker at a time. No core pointers,
 * challenges, timestamps of live proofs or route verdicts survive restart. */
typedef struct {
    lan_identity network;
    uint64_t owner, node, seen;
    unsigned char owner_key[32], node_key[32], mac[6];
    uint32_t ip;
    uint16_t port; /* signed beacon port, in network order */
} lan_known_peer;

typedef struct { lan_known_peer entries[64]; } lan_known;

static inline int lan_known_live(const lan_known_peer *e, uint64_t now) {
    return e->seen && now>=e->seen && now-e->seen<604800000000ULL;
}

static inline int lan_known_matches(const lan_known_peer *e, uint64_t owner,
        const unsigned char *owner_key, uint64_t node, const unsigned char *node_key) {
    return e->owner==owner && e->node==node && !memcmp(e->owner_key,owner_key,32) &&
        !memcmp(e->node_key,node_key,32);
}

static inline void lan_known_save(lan_known *k, lan_identity network, uint64_t owner,
        const unsigned char *owner_key, uint64_t node, const unsigned char *node_key,
        uint32_t ip, uint16_t port, const unsigned char *mac, uint64_t now) {
    lan_known_peer *slot=k->entries;
    for (unsigned i=0;i<64;i++) {
        lan_known_peer *e=&k->entries[i];
        if (!lan_known_live(e,now)) *e=(lan_known_peer){0};
        if (e->seen && lan_identity_equal(e->network,network) &&
            lan_known_matches(e,owner,owner_key,node,node_key)) { slot=e; break; }
        if (e->seen<slot->seen) slot=e;
    }
    *slot=(lan_known_peer){.network=network,.owner=owner,.node=node,.seen=now,.ip=ip,.port=port};
    memcpy(slot->owner_key,owner_key,32);
    memcpy(slot->node_key,node_key,32);
    memcpy(slot->mac,mac,6);
}

/* With no gateway identity we can recognise a fresh signed sender, never
 * the LAN. In that case the incoming packet is the only address source. */
static inline int lan_known_sender(const lan_known *k, lan_identity network,
        uint64_t owner, const unsigned char *owner_key, uint64_t node,
        const unsigned char *node_key, uint32_t ip, uint16_t port,
        const unsigned char *mac, uint64_t now) {
    for (unsigned i=0;i<64;i++) {
        const lan_known_peer *e=&k->entries[i];
        if (lan_known_live(e,now) && lan_identity_equal(e->network,network) &&
            lan_known_matches(e,owner,owner_key,node,node_key) &&
            e->ip==ip && e->port==port && !memcmp(e->mac,mac,6)) return 1;
    }
    return 0;
}
