#pragma once
#include <stdint.h>
#include <string.h>

/* Worker-owned scheduling data only. Never supplies a destination or proof. */
typedef struct {
    uint32_t subnet, mask;
    unsigned char gateway[6];
} lan_identity;

typedef struct {
    lan_identity network;
    uint64_t node, seen;
    uint32_t ip;
    uint16_t port;
    unsigned char mac[6];
    unsigned failures;
} lan_memory_entry;

typedef struct { lan_memory_entry entries[64]; } lan_memory;
typedef struct {
    lan_identity network;
    uint64_t sent;
    unsigned attempts;
} lan_retry;

static inline int lan_identity_equal(lan_identity a, lan_identity b) {
    return a.subnet==b.subnet && a.mask==b.mask && !memcmp(a.gateway,b.gateway,6);
}

/* Zero mask means unknown. Never share history on a subnet alone. */
static inline lan_memory_entry *lan_remember(lan_memory *m, lan_identity id,
        uint64_t node, uint32_t ip, uint16_t port, const unsigned char *mac, uint64_t now) {
    lan_memory_entry *slot=NULL, *match=NULL;
    for (unsigned i=0;i<64;i++) {
        lan_memory_entry *e=&m->entries[i];
        if (e->seen && (now<e->seen || now-e->seen>=3600000000ULL))
            *e=(lan_memory_entry){0};
        if (!slot || e->seen<slot->seen) slot=e;
        if (e->seen && e->node==node && lan_identity_equal(e->network,id)) match=e;
    }
    if (!id.mask) return NULL;
    if (match) slot=match;
    if (!match || slot->ip!=ip || slot->port!=port || memcmp(slot->mac,mac,6)) {
        *slot=(lan_memory_entry){.network=id,.node=node,.ip=ip,.port=port};
        memcpy(slot->mac,mac,6);
    }
    slot->seen=now;
    return slot;
}

static inline int lan_retry_due(lan_retry *r, lan_identity id, uint64_t now) {
    if (!lan_identity_equal(r->network,id) || now<r->sent)
        *r=(lan_retry){.network=id};
    if (!r->sent) return 1;
    unsigned seconds=r->attempts>=5 ? 120 : 10u<<(r->attempts-1);
    return now-r->sent>=seconds*1000000ULL;
}

static inline void lan_retry_sent(lan_retry *r, lan_memory_entry *e, uint64_t now) {
    r->sent=now;
    if (e && e->failures>r->attempts) r->attempts=e->failures;
    if (r->attempts<5) ++r->attempts;
    if (e) e->failures=r->attempts;
}
