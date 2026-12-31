#ifndef GNB_FRIEND_LAN_H
#define GNB_FRIEND_LAN_H

/* Optional per-instance admission rules. No wire format or shared gnb.map change.
 * Host-order addresses. Rules are immutable after the workers start. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define GNB_FL_MAX 4096

typedef struct {
    uint64_t peer;
    uint32_t address, mask;
    char kind;
} gnb_fl_rule;

/* Shared by TUN and network workers. Bounded, four-way set associative,
 * exact-match only. Contention or eviction can never authorize a different flow. */
typedef struct {
    uint64_t peer;
    uint32_t remote;
    uint16_t port, service;
    unsigned char protocol;
    time_t until;
} gnb_fl_flow;

typedef struct {
    unsigned char lock;
    gnb_fl_flow entries[4];
} gnb_fl_bucket;

typedef struct gnb_fl_policy {
    char stamp[65];
    unsigned int count;
    int complete;
    gnb_fl_rule rule[GNB_FL_MAX];
    gnb_fl_bucket flows[256];
} gnb_fl_policy;

static inline int gnb_fl_private(uint32_t ip) {
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8;
}

static inline int gnb_fl_public(uint32_t ip) {
    return !gnb_fl_private(ip) && (ip >> 24) != 0 && (ip >> 24) != 127 &&
           (ip >> 16) != 0xa9fe && (ip >> 22) != 0x191 && (ip >> 24) < 224;
}

static inline int gnb_fl_parse(gnb_fl_policy *p, const char *line) {
    if (p->complete) return -1;
    if (!strncmp(line, "#fl1:", 5)) {
        if (p->stamp[0] || strlen(line + 5) != 64 ||
            strspn(line + 5, "0123456789abcdef") != 64) return -1;
        memcpy(p->stamp, line + 5, 65);
        return 0;
    }
    if (!p->stamp[0]) return -1;
    char extra, kind;
    unsigned int bits, a, b, c, d;
    unsigned long long peer;
    if (sscanf(line, "#fl1end:%u%c", &bits, &extra) == 1) {
        if (!bits || bits != p->count) return -1;
        p->complete = 1;
        return 0;
    }
    if (p->count >= GNB_FL_MAX ||
        sscanf(line, "#fl1p:%llu:%c:%3u.%3u.%3u.%3u/%2u%c",
               &peer, &kind, &a, &b, &c, &d, &bits, &extra) != 7 ||
        !peer || (a|b|c|d) > 255) return -1;
    uint32_t ip = (a << 24) | (b << 16) | (c << 8) | d;
    if (kind == 'h') {
        if (bits != 32) return -1;
        for (unsigned i = 0; i < p->count; ++i)
            if (p->rule[i].peer == peer) return -1;
    } else {
        if ((kind != 'a' && kind != 'r') || !p->count ||
            p->rule[p->count-1].peer != peer ||
            (bits != 8 && bits != 16 && bits != 24 && bits != 32) || !gnb_fl_private(ip)) return -1;
    }
    uint32_t mask = UINT32_MAX << (32 - bits);
    if ((ip & mask) != ip || (bits == 8 && (ip >> 24) != 10)) return -1;
    p->rule[p->count++] = (gnb_fl_rule){ peer, ip, mask, kind };
    return 0;
}

/* Only a complete policy loaded by the running driver may be acknowledged.
 * Never expose a partly written stamp to the Agent. */
static inline int gnb_fl_write_ready(const gnb_fl_policy *p, const char *dir, const char *name) {
    if (!p || !p->complete) return 0;
    char path[4096], tmp[4096];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (n < 0 || (size_t)n + 5 > sizeof(tmp)) return 0;
    memcpy(tmp, path, (size_t)n);
    memcpy(tmp + n, ".tmp", 5);
    FILE *ready = fopen(tmp, "wb");
    if (!ready) return 0;
    int written = fprintf(ready, "%s\n", p->stamp) == 65;
    if (fclose(ready)) written = 0;
#ifdef _WIN32
    /* CRT rename does not replace an existing receipt. */
    if (written && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 1;
#else
    if (written && !rename(tmp, path)) return 1;
#endif
    remove(tmp);
    return 0;
}

/* Preserve the original receipt for older agents. A separate stamp lets
 * new agents distinguish exact-host support without a version comparison. */
static inline int gnb_fl_publish_ready(const gnb_fl_policy *p, const char *dir) {
    return gnb_fl_write_ready(p, dir, "friend-lan.ready") &&
           gnb_fl_write_ready(p, dir, "friend-lan.host-ready");
}

/* Read renewed leases at most once per second per packet worker. A changed
 * policy, missing file or interrupted refresh cannot extend a grant. */
static inline int gnb_fl_leased(const gnb_fl_policy *p, const char *dir) {
    static __thread const gnb_fl_policy *cached;
    static __thread char stamp[65];
    static __thread time_t checked;
    static __thread long long deadline;
    time_t now = time(NULL);
    if (cached != p || checked != now || strcmp(stamp, p->stamp)) {
        char path[4096];
        cached = p;
        checked = now;
        deadline = 0;
        memcpy(stamp, p->stamp, sizeof(stamp));
        int n = snprintf(path, sizeof(path), "%s/friend-lan.lease", dir);
        if (n < 0 || (size_t)n >= sizeof(path)) return 0;
        FILE *file = fopen(path, "r");
        if (file) {
            char actual[65];
            long long until;
            if (fscanf(file, "%64s %lld", actual, &until) == 2 &&
                !strcmp(actual, p->stamp) && until <= (long long)now + 180)
                deadline = until;
            fclose(file);
        }
    }
    return now > 0 && (long long)now < deadline;
}

static inline int gnb_fl_session(gnb_fl_policy *p, uint64_t peer, uint32_t remote,
                                 const unsigned char *ip, int size, int reply) {
    if (size < 28 || (ip[6] & 0x3f) || ip[7]) return 0;
    unsigned char proto = ip[9];
    uint16_t port, service;
    if (proto == 6 || proto == 17) {
        if (proto == 6 && (size < 40 || (reply && (ip[33] & 0x12) == 0x02))) return 0;
        port = ((uint16_t)ip[20] << 8) | ip[21];
        service = ((uint16_t)ip[22] << 8) | ip[23];
        if (reply) {
            uint16_t temp = port;
            port = service;
            service = temp;
        }
    } else if (proto == 1 && ip[20] == (reply ? 0 : 8) && ip[21] == 0) {
        port = ((uint16_t)ip[24] << 8) | ip[25];
        service = ((uint16_t)ip[26] << 8) | ip[27];
    } else {
        return 0;
    }
    gnb_fl_bucket *bucket = &p->flows[(peer ^ remote ^ port ^ service ^ proto) & 255];
    if (__atomic_test_and_set(&bucket->lock, __ATOMIC_ACQUIRE)) return 0;
    time_t now = time(NULL);
    gnb_fl_flow *slot = &bucket->entries[0];
    int matched = 0;
    for (int i = 0; i < 4; ++i) {
        gnb_fl_flow *f = &bucket->entries[i];
        if (f->peer == peer && f->remote == remote && f->port == port &&
            f->service == service && f->protocol == proto) {
            slot = f;
            matched = f->until > now;
            break;
        }
        if (f->until < slot->until) slot = f;
    }
    if (!reply || matched) {
        *slot = (gnb_fl_flow){peer, remote, port, service, proto, now + (proto == 6 ? 300 : 60)};
        if (proto == 6 && (ip[33] & 4)) slot->until = 0;
    }
    __atomic_clear(&bucket->lock, __ATOMIC_RELEASE);
    return matched;
}

/* Only a packet originating from this device creates a return path. */
static inline void gnb_fl_track(gnb_fl_policy *p, uint64_t peer, uint32_t local,
                                const void *frame, int size) {
    const unsigned char *ip = (const unsigned char *)frame;
    if (!p || !p->complete || !ip || size < 28 || ip[0] != 0x45 ||
        ((ip[2] << 8) | ip[3]) != size) return;
    uint32_t src, dst;
    memcpy(&src, ip + 12, 4);
    memcpy(&dst, ip + 16, 4);
    if (ntohl(src) != local) return;
    dst = ntohl(dst);
    for (unsigned int i = 0; i < p->count; ++i) {
        const gnb_fl_rule *r = &p->rule[i];
        if (r->peer == peer && r->kind == 'r' && (dst & r->mask) == r->address) {
            gnb_fl_session(p, peer, dst, ip, size, 0);
            return;
        }
    }
}

/* -1 deny, 0 preserve normal driver checks, 1 grant an explicit LAN path.
 * Use the peer selected by the receive pipeline, not just the inner IP. */
static inline int gnb_fl_check(gnb_fl_policy *p, const char *dir, uint64_t peer,
                               uint32_t local, const void *frame, int size, int proxy) {
    if (!p) return 0;
    if (!p->complete) return -1;
    for (unsigned int i = 0; i < p->count; ++i) {
        const gnb_fl_rule *h = &p->rule[i];
        if (h->peer != peer || h->kind != 'h') continue;
        const unsigned char *ip = (const unsigned char *)frame;
        if (!ip || size < 20 || !h->address || !local || ip[0] != 0x45 ||
            ((ip[2] << 8) | ip[3]) != size) return -1;
        uint32_t src, dst;
        memcpy(&src, ip + 12, 4);
        memcpy(&dst, ip + 16, 4);
        src = ntohl(src);
        dst = ntohl(dst);
        if (src == h->address && dst == local) return 1;
        for (++i; i < p->count && p->rule[i].peer == peer; ++i) {
            const gnb_fl_rule *r = &p->rule[i];
            if (r->kind == 'a' && src == h->address && (dst & r->mask) == r->address)
                return gnb_fl_leased(p, dir) ? 1 : -1;
            if (r->kind == 'r' && dst == local && (src & r->mask) == r->address)
                return gnb_fl_leased(p, dir) && gnb_fl_session(p, peer, src, ip, size, 1) ? 1 : -1;
        }
        /* Public egress still goes through the independent exit ACL. */
        if (proxy && src == h->address && gnb_fl_public(dst)) return 0;
        if (dst == local && gnb_fl_public(src)) return 0;
        return -1;
    }
    return 0;
}
#endif
