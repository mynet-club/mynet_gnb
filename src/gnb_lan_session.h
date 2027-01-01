#pragma once
#include <stdint.h>

/* Owned by the node worker. Readers use the platform snapshot lock.
 * A matching site is independent of broadcast reception. The endpoint
 * belongs to the ordinary signed challenge, never to a discovery hint. */
typedef struct {
    uint64_t since, sent, challenge, received;
    uint32_t local, peer;
    /* Native UDP fan-out can answer one challenge on up to 16 sockets. */
    uint16_t ports[16];
    unsigned count;
    int match;
    uint64_t registered, entry;
    uint32_t source;
    uint16_t advertised;
    int beacon;
} lan_session;

static inline void lan_session_event(lan_session *p, uint64_t since, uint64_t sent, int match) {
    if (!since || since>sent || since<p->since || sent<=p->sent) return;
    if (since!=p->since || match<0) {
        int keep=match>=0 && p->registered>=since;
        *p=(lan_session){.since=since,.challenge=p->challenge,
            .registered=keep?p->registered:0,.entry=keep?p->entry:0,.source=keep?p->source:0,
            .advertised=keep?p->advertised:0,.beacon=keep?p->beacon:0};
    }
    p->sent=sent;
    if (match) p->match=match;
}

/* Only authenticated TTL-one directed broadcasts on the physical interface.
 * A signed physical BEACON declares the sender's own IP. A MAC-less
 * registration can bind its signed entry epoch to the same peer heartbeat. */
static inline int lan_session_register(lan_session *p,uint64_t stamp,uint32_t ip,uint16_t port,int beacon,uint64_t entry) {
    if (entry>stamp || (entry && entry<p->since) || !stamp || stamp<p->since || stamp<=p->registered || !ip || !port || p->match<0) return 0;
    int entered=entry!=p->entry || !p->registered || ip!=p->source || port!=p->advertised ||
        stamp-p->registered>75000000;
    if (entry && entry>p->since) {
        *p=(lan_session){.since=entry,.challenge=p->challenge};
    }
    if (!p->match && (ip!=p->source || port!=p->advertised)) p->received=0;
    p->entry=entry;
    p->registered=stamp;
    p->source=ip;
    p->advertised=port;
    p->beacon=beacon;
    return entered;
}

/* A live native path can predate the peer's new signed network epoch.
 * Only the first registration of that epoch invokes the candidate path. */
static inline int lan_session_needs_ping(const lan_session *p,uint32_t ip) {
    return p->match>=0 && p->entry && p->entry==p->since && p->registered &&
        p->source==ip && !p->received;
}

static inline void lan_session_pong(lan_session *p, uint64_t sent, uint64_t challenge,
                                    uint64_t arrival, uint32_t local, uint32_t peer, uint16_t port,
                                    uint64_t lifetime) {
    if (!sent || (p->sent && sent!=p->sent) || p->match<0 || !challenge || challenge<p->challenge ||
        arrival<challenge || arrival-challenge>lifetime || !local || !peer || local==peer || !port) return;
    if (!p->match) {
        if (!p->registered || p->registered>sent || p->source!=peer ||
            (!p->beacon && !(p->entry && p->entry==p->since && p->sent) && p->advertised!=port)) return;
        if (sent-p->registered>lifetime && (!p->received || arrival<p->received ||
            arrival-p->received>lifetime)) return;
    }
    if (challenge==p->challenge) {
        /* A duplicate cannot renew the heartbeat or change its address. */
        if (!p->received || peer!=p->peer || local!=p->local || arrival<p->received ||
            arrival-challenge>=2000000 || arrival-challenge>lifetime) return;
        for (unsigned i=0;i<p->count;i++) if (p->ports[i]==port) return;
        if (p->count==sizeof(p->ports)/sizeof(p->ports[0])) return;
    } else {
        p->challenge=challenge;
        p->received=arrival;
        p->local=local;
        p->peer=peer;
        p->count=0;
    }
    p->ports[p->count++]=port;
}

/* A gateway address may be NAT reflection. Only a signed physical
 * announcement by this same node from the gateway itself distinguishes it. */
static inline int lan_session_endpoint(lan_session p,uint32_t peer,uint32_t gateway) {
    return peer!=gateway || (p.beacon && p.source==peer && p.registered);
}

static inline uint64_t lan_session_at(lan_session p,uint32_t peer,uint16_t port,
                                      uint64_t now,uint64_t lifetime) {
    if (p.match<0 || p.peer!=peer || !p.received || now<p.received || now-p.received>lifetime) return 0;
    for (unsigned i=0;i<p.count;i++) if (p.ports[i]==port) return p.received;
    return 0;
}
