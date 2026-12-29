#include "gnb.h"
#include "gnb_probe_hooks.h"
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define MAX_PAIRS 1024
struct pair { uint64_t a, b, ticket; };
#define MAX_JOBS 32
struct job {
    gnb_node_t *node;
    gnb_address_t candidate;
    uint64_t ticket, due, end, forget;
    unsigned remaining, packets, confirm, late, reserve;
    uint64_t first_target, latest_target;
    uint64_t last_reply, confirm_until;
};
struct demand { uint64_t peer, last; };
static void publish_need(gnb_core_t *, uint64_t);
struct mapping {
    uint64_t start, ids[4];
    uint32_t server[4], external;
    unsigned local, ports[4], conflict, denied;
};
struct path_check {
    gnb_node_t *node;
    uint64_t traffic, next, acknowledged;
    unsigned attempts, retries;
    uint64_t retry_at;
};
struct gnb_probe {
    struct path_check checks[MAX_JOBS];
    unsigned cursor;
    uint64_t next_recovery;
    int additive;
    struct { uint64_t peer, ticket, until, retry; } requested[MAX_JOBS];
    struct mapping current, previous;
    uint64_t denied_pair, last_sample;
    char path[PATH_MAX], need_path[PATH_MAX];
    struct job jobs[MAX_JOBS];
    struct demand needs[MAX_JOBS];
    uint64_t next_report;
    struct pair pairs[MAX_PAIRS];
    unsigned count;
    uint64_t refresh, deadline, refill, credit;
};
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

/* Explicit opt-in. The core heap owns the state until workers stop. */
void gnb_ext_probe_init(gnb_core_t *c, const char *dir) {
    const char *path = getenv("MYNET_PROBE_POLICY");
    char local[PATH_MAX];
    int additive = 0;
    if (!path || !*path) {
        if (!dir || !*dir) return;
        path = "";
        int len = snprintf(local, sizeof(local), "%s/probe.enabled", dir);
        if (len > 0 && len < (int)sizeof(local)) {
            FILE *marker = fopen(local, "r");
            if (!marker && errno == ENOENT) return;
            if (marker) {
                char mode[32];
                size_t len_read = fread(mode, 1, sizeof(mode), marker);
                additive = !ferror(marker) && len_read == sizeof("probe-v1+native\n") - 1 &&
                           !memcmp(mode, "probe-v1+native\n", len_read);
                fclose(marker);
                snprintf(local, sizeof(local), "%s/probe.policy", dir);
                path = local;
            }
        }
    }
    struct gnb_probe *p = gnb_heap_alloc(c->heap, sizeof(*p));
    memset(p, 0, sizeof(*p));
    c->probe = p;
    p->additive = additive;
    if (!*path || strlen(path) >= sizeof(p->path)) {
        fprintf(stderr, "Probe: inaccessible marker or invalid policy path; discovery paused\n");
        return;
    }
    if (path == local) snprintf(p->need_path, sizeof(p->need_path), "%s/probe.need", dir);
    strcpy(p->path, path);
    gnb_ext_probe_tick(c);
}

/* Consume one short-lived HTTPS-issued pair on the primary worker.
 * The gateway never sends UDP replies. Do not retry a consumed file. */
static void observe_gateway(gnb_core_t *c) {
    struct gnb_probe *p = c->probe;
    if (!p->need_path[0] || !c->conf || !c->conf->safe_index ||
        !c->conf->udp4_socket_num) return;
    char path[PATH_MAX+16], claim[PATH_MAX+16];
    snprintf(path, sizeof(path), "%s.udp", p->need_path);
    snprintf(claim, sizeof(claim), "%s.read", p->need_path);
    if (rename(path, claim)) return;
    FILE *f = fopen(claim, "rb");
    if (!f) return;
    uint64_t ts;
    uint32_t ip;
    unsigned char ids[24];
    int ok = fscanf(f, "%" SCNu64 " %" SCNu32 " ", &ts, &ip) == 2;
    for (unsigned i = 0; ok && i < sizeof(ids); i++)
        ok = fscanf(f, "%2hhx", &ids[i]) == 1;
    fclose(f);
    remove(claim);
    uint64_t now = time(NULL);
    if (!ok || !ip || ip >= 0xe0000000 || ts > now + 1 || now > ts + 20 ||
        ts < p->last_sample + 5) return;
    p->last_sample = ts;
    struct sockaddr_in dst = {0};
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(ip);
    int denied = 0;
    for (unsigned i = 0; i < 2; i++) {
        unsigned char packet[20] = {0,0x11,0,0,0x21,0x12,0xa4,0x42};
        memcpy(packet + 8, ids + i * 12, 12);
        dst.sin_port = htons(9101 + i);
        if (sendto(c->udp_ipv4_sockets[0], (const char *)packet, sizeof(packet), 0,
                   (struct sockaddr *)&dst, sizeof(dst)) < 0) {
#ifdef _WIN32
            denied += WSAGetLastError() == WSAEACCES;
#else
            denied += errno == EPERM || errno == EACCES;
#endif
        }
    }
    p->denied_pair = denied == 2 ? now : 0;
    pthread_mutex_lock(&lock);
    p->next_report = 0;
    pthread_mutex_unlock(&lock);
}

/* Atomic local snapshots. No file operations on packet workers. */
void gnb_ext_probe_tick(gnb_core_t *c) {
    struct gnb_probe *p = c->probe;
    if (!p || !p->path[0]) return;
    uint64_t now = now_us();
    if (now < p->refresh) return;
    p->refresh = now + 500000;
    observe_gateway(c);
    publish_need(c, now);
    struct pair *next = calloc(MAX_PAIRS, sizeof(*next));
    FILE *f = fopen(p->path, "rb");
    uint64_t expires = 0, wall = time(NULL);
    unsigned n = 0;
    unsigned version = 0;
    int valid = next && f && fscanf(f, "probe-v%u %" SCNu64 " %u", &version, &expires, &n) == 3
                && (version == 1 || version == 2)
                && expires > wall && expires - wall <= 45 && n <= MAX_PAIRS;
    for (unsigned i = 0; valid && i < n; ++i) {
        valid = fscanf(f, "%" SCNu64 " %" SCNu64, &next[i].a, &next[i].b) == 2
                && next[i].a && next[i].b && next[i].a != next[i].b;
        if (valid && version == 2) valid = fscanf(f, "%" SCNu64, &next[i].ticket) == 1;
    }
    char extra;
    valid = valid && fscanf(f, " %c", &extra) == EOF && !ferror(f);
    if (f) fclose(f);
    pthread_mutex_lock(&lock);
    p->count = valid ? n : 0;
    if (valid) memcpy(p->pairs, next, n * sizeof(*next));
    p->deadline = valid ? now + (expires - wall) * 1000000 : 0;
    pthread_mutex_unlock(&lock);
    free(next);
}

static struct pair *lookup(struct gnb_probe *p, uint64_t a, uint64_t b, uint64_t now) {
    if (now >= p->deadline) return 0;
    for (unsigned i = 0; i < p->count; i++) {
        struct pair x = p->pairs[i];
        if ((a == x.a && b == x.b) || (a == x.b && b == x.a)) return &p->pairs[i];
    }
    return 0;
}

int gnb_ext_probe_pair(gnb_core_t *c, uint64_t a, uint64_t b) {
    if (!c->probe) return 1;
    pthread_mutex_lock(&lock);
    int ok = lookup(c->probe, a, b, now_us()) != NULL;
    pthread_mutex_unlock(&lock);
    return ok;
}

/* Endpoint selection only. Index workers must still enforce their own ACL. */
int gnb_ext_probe_discovery(gnb_core_t *c, uint64_t peer) {
    return !c->probe || c->probe->additive ||
           gnb_ext_probe_pair(c, c->local_node->uuid64, peer);
}

/* A normal REQUEST must never delay the first signed request for a new ticket. */
int gnb_ext_probe_first_request(gnb_core_t *c, uint64_t peer) {
    struct gnb_probe *p = c->probe;
    if (!p) return 0;
    pthread_mutex_lock(&lock);
    uint64_t now = now_us();
    struct pair *pair = lookup(p, c->local_node->uuid64, peer, now);
    unsigned free_slot = MAX_JOBS;
    int retry = 0;
    if (pair && pair->ticket) {
        for (unsigned i = 0; i < MAX_JOBS; i++) {
            if (p->requested[i].peer == peer) {
                free_slot = MAX_JOBS;
                if (p->requested[i].ticket != pair->ticket) {
                    free_slot = i;
                } else if (p->requested[i].retry && now >= p->requested[i].retry) {
                    /* UDP REQUEST may precede POST. One repair before the
                     * normal 39s interval, only while still authorized and
                     * without a verified PUSH. Never restart a job. */
                    p->requested[i].retry = 0;
                    retry = 1;
                    for (unsigned j = 0; j < MAX_JOBS; j++)
                        if (p->jobs[j].ticket == pair->ticket) retry = 0;
                }
                break;
            }
            if (now >= p->requested[i].until) free_slot = i;
        }
        if (free_slot < MAX_JOBS) {
            p->requested[free_slot].peer = peer;
            p->requested[free_slot].ticket = pair->ticket;
            p->requested[free_slot].until = now + 90000000;
            p->requested[free_slot].retry = now + 2000000;
        }
    }
    pthread_mutex_unlock(&lock);
    return retry || free_slot < MAX_JOBS;
}

int gnb_ext_probe_allow_full_detect(gnb_core_t *c) { return !c->probe; }

/* One bucket per core. Charge each socket send. 20/s, burst two. */
static int charge(gnb_core_t *c, uint64_t peer, const gnb_address_t *reply, uint64_t stamp, uint64_t wall) {
    struct gnb_probe *p = c->probe;
    if (!p) return 1;
    pthread_mutex_lock(&lock);
    uint64_t now = now_us();
    p->credit += now - p->refill;
    p->refill = now;
    if (p->credit > 100000) p->credit = 100000;
    struct pair *pair = c->local_node ? lookup(p, c->local_node->uuid64, peer, now) : NULL;
    int ok = p->credit >= 50000 && (pair || p->additive);
    if (ok && pair && pair->ticket) {
        ok = 0;
        for (unsigned i = 0; i < MAX_JOBS; i++) {
            struct job *j = &p->jobs[i];
            if (j->ticket == pair->ticket && j->node && j->node->uuid64 == peer &&
                j->packets < 30) {
                if (now >= j->end) {
                    /* Late authenticated requests can earn a bounded echo,
                     * never another active burst. Bind to the signed candidate. */
                    const gnb_address_t *a = &j->candidate;
                    if (!reply || j->late >= 2 || now >= j->forget ||
                        stamp <= j->last_reply || (stamp > wall ? stamp-wall : wall-stamp) > 1500000 ||
                        a->type != reply->type || a->port != reply->port ||
                        memcmp(&a->address, &reply->address, a->type == AF_INET ? 4 : 16)) continue;
                    if (!j->late++) j->confirm_until = now + 2500000;
                }
                if (reply && stamp > j->last_reply) j->last_reply = stamp;
                ++j->packets;
                ok = 1;
                break;
            }
        }
    }
    if (ok) p->credit -= 50000;
    pthread_mutex_unlock(&lock);
    return ok;
}

int gnb_ext_probe_consume_budget(gnb_core_t *c, uint64_t peer) {
    return charge(c, peer, NULL, 0, 0);
}

int gnb_ext_probe_reply(gnb_core_t *c, uint64_t peer, const gnb_address_t *addr,
                        uint64_t stamp, uint64_t wall) {
    return charge(c, peer, addr, stamp, wall);
}

uint64_t gnb_ext_probe_ticket(gnb_core_t *c, uint64_t a, uint64_t b) {
    if (!c->probe) return 0;
    pthread_mutex_lock(&lock);
    struct pair *pair = lookup(c->probe, a, b, now_us());
    uint64_t id = pair ? pair->ticket : 0;
    pthread_mutex_unlock(&lock);
    return id;
}

/* STATIC aliases PONG. Require evidence of an actual exchange. */
static int direct(gnb_node_t *n) {
    return ((n->udp_addr_status & GNB_NODE_STATUS_IPV4_PONG) && n->addr4_update_ts_sec) ||
           ((n->udp_addr_status & GNB_NODE_STATUS_IPV6_PONG) && n->addr6_update_ts_sec);
}

/* Only prefer an already warm native FWD. UTC decisions precede this
 * hook and forced routes still run through the normal relay handler. */
static int measured(gnb_node_t *n, uint64_t now) {
    return ((n->udp_addr_status & GNB_NODE_STATUS_IPV4_PONG) &&
            n->addr4_ping_latency_usec > 0 && n->addr4_update_ts_sec &&
            now <= n->addr4_update_ts_sec + 75) ||
           ((n->udp_addr_status & GNB_NODE_STATUS_IPV6_PONG) &&
            n->addr6_ping_latency_usec > 0 && n->addr6_update_ts_sec &&
            now <= n->addr6_update_ts_sec + 75);
}

/* The native address lifetime is 75 s. With a warm alternate, verify
 * active paths sooner. Never schedule checks for idle or unknown peers. */
int gnb_ext_probe_use_fwd(gnb_core_t *c, gnb_node_t *dst, gnb_node_t *fwd) {
    if (!c->probe || !c->conf->safe_index || !dst || !fwd || dst == fwd ||
        !measured(fwd, c->now_time_sec)) return 0;
    if (!measured(dst, c->now_time_sec)) return 1;
    if (c->conf->lite_mode || (dst->node_relay_mode & GNB_NODE_RELAY_FORCE)) return 0;
    int fallback = 0;
    pthread_mutex_lock(&lock);
    uint64_t now = now_us();
    struct path_check *slot = NULL;
    for (unsigned i = 0; i < MAX_JOBS; i++) {
        struct path_check *w = &c->probe->checks[i];
        if (w->node == dst) { slot = w; break; }
        if (!w->node || now > w->traffic + 75000000) {
            if (!slot || slot->node) slot = w;
        } else if (now > w->traffic + 3000000 && (!slot ||
                   (slot->node && w->traffic < slot->traffic))) slot = w;
    }
    if (slot) {
        if (slot->node != dst) *slot = (struct path_check){.node = dst, .next = now};
        slot->traffic = now;
        fallback = slot->attempts == 2 && now >= slot->next;
    }
    pthread_mutex_unlock(&lock);
    return fallback;
}

/* Called only for the signed response to our current native PING. */
void gnb_ext_probe_pong(gnb_core_t *c, gnb_node_t *node, uint64_t challenge) {
    if (!c->probe) return;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < MAX_JOBS; i++) {
        struct path_check *w = &c->probe->checks[i];
        if (w->node != node || challenge <= w->acknowledged) continue;
        w->acknowledged = challenge;
        w->attempts = w->retries = 0;
        w->retry_at = 0;
        w->next = now_us() + 3000000;
        break;
    }
    pthread_mutex_unlock(&lock);
}

/* Only local TUN traffic can request a grant. Packet workers never do file I/O. */
void gnb_ext_probe_need(gnb_core_t *c, gnb_node_t *node) {
    struct gnb_probe *p = c->probe;
    if (!p || !p->need_path[0] || !c->conf->safe_index || !node || measured(node, c->now_time_sec)) return;
    uint64_t now = now_us();
    pthread_mutex_lock(&lock);
    struct demand *slot = NULL;
    for (unsigned i = 0; i < MAX_JOBS; ++i) {
        struct demand *d = &p->needs[i];
        if (d->peer == node->uuid64) { slot = d; break; }
        if (!slot && (!d->peer || now - d->last > 65000000)) slot = d;
    }
    if (slot) {
        if (slot->peer != node->uuid64) p->next_report = 0;
        slot->peer = node->uuid64;
        slot->last = now;
    }
    pthread_mutex_unlock(&lock);
}

/* Raw evidence stays in the local control file. */
/* Secure POST order, not reply arrival order. Only socket zero contributes.
 * Never combine different upstream addresses or reuse samples after a gap. */
void gnb_ext_probe_round(gnb_core_t *c, uint64_t now) {
    struct gnb_probe *p = c->probe;
    if (!p || !p->need_path[0]) return;
    struct sockaddr_in local;
    socklen_t len = sizeof(local);
    if (getsockname(c->udp_ipv4_sockets[0], (struct sockaddr *)&local, &len) ||
        local.sin_family != AF_INET) return;
    pthread_mutex_lock(&lock);
    p->previous = p->current;
    p->current = (struct mapping){.start = now, .local = ntohs(local.sin_port)};
    for (unsigned i = 0; i < 4 && i < c->index_node_ring.num; i++)
        p->current.ids[i] = c->index_node_ring.nodes[i]->uuid64;
    pthread_mutex_unlock(&lock);
}

void gnb_ext_probe_denied(gnb_core_t *c, uint64_t id) {
    if (!c->probe) return;
    pthread_mutex_lock(&lock);
    struct mapping *m = &c->probe->current;
    for (unsigned i = 0; i < 4; i++)
        if (id && m->ids[i] == id) m->denied |= 1u << i;
    c->probe->next_report = 0;
    pthread_mutex_unlock(&lock);
}

void gnb_ext_probe_echo(gnb_core_t *c, uint64_t id, uint32_t server, const void *addr,
                        uint16_t port, uint64_t stamp, uint64_t now) {
    struct gnb_probe *p = c->probe;
    if (!p || !port || !server || !id) return;
    uint32_t ip;
    memcpy(&ip, addr, sizeof(ip));
    pthread_mutex_lock(&lock);
    struct mapping *m = &p->current;
    uint64_t ts = stamp / 1000000;
    if (m->start && now >= m->start && now <= m->start + 8 && ts + 2 >= m->start && ts <= now + 2) {
        for (unsigned i = 0; i < 4; i++) {
            if (m->ids[i] != id) continue;
            if ((m->external && m->external != ip) ||
                (m->ports[i] && (m->ports[i] != port || m->server[i] != server)))
                m->conflict = 1;
            m->external = ip;
            m->server[i] = server;
            m->ports[i] = port;
            p->next_report = 0;
        }
    }
    pthread_mutex_unlock(&lock);
}

static void write_mapping(FILE *f, const struct mapping *a, const struct mapping *b) {
    if (!a->start || b->start < a->start + 10 || b->start > a->start + 80 ||
        a->conflict || b->conflict || !a->external || a->external != b->external ||
        !a->local || a->local != b->local) return;
    unsigned n = 0;
    for (; n < 4 && b->ids[n]; n++) {
        if (!a->ports[n] || !b->ports[n] || a->ids[n] != b->ids[n] ||
            a->server[n] != b->server[n]) return;
        for (unsigned j = 0; j < n; j++)
            if (b->server[j] == b->server[n]) return;
    }
    if (n == 1) {
        if (a->ports[0] == b->ports[0])
            fprintf(f, " @single,%" PRIu64 ",%u,%u,%u", b->start,
                    (unsigned)ntohl(b->external), b->local, b->ports[0]);
        return;
    }
    if (!n) return;
    fprintf(f, " @%" PRIu64 ",%u,%u", b->start, (unsigned)ntohl(b->external), b->local);
    for (unsigned i = 0; i < n; i++) fprintf(f, ",%u,%u", a->ports[i], b->ports[i]);
}

static void publish_need(gnb_core_t *c, uint64_t now) {
    struct gnb_probe *p = c->probe;
    if (!p->need_path[0] || !c->conf || !c->conf->safe_index || !c->local_node) return;
    struct demand copy[MAX_JOBS];
    pthread_mutex_lock(&lock);
    if (now < p->next_report) { pthread_mutex_unlock(&lock); return; }
    p->next_report = now + 15000000;
    struct mapping previous = p->previous, current = p->current;
    memcpy(copy, p->needs, sizeof(copy));
    pthread_mutex_unlock(&lock);
    char tmp[PATH_MAX + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", p->need_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fprintf(f, "need-v1 %lld", (long long)time(NULL));
    unsigned count = 0;
    while (count < 4 && current.ids[count]) count++;
    uint64_t wall = time(NULL);
    if (count && count == c->index_node_ring.num && !current.external &&
        current.denied == (1u << count) - 1 && wall <= current.start + 75 &&
        p->denied_pair && wall <= p->denied_pair + 45)
        fprintf(f, " @denied,%" PRIu64, p->denied_pair < current.start ? p->denied_pair : current.start);
    else
        write_mapping(f, &previous, &current);
    for (unsigned i = 0; i < MAX_JOBS; i++) {
        if (!copy[i].peer || now < copy[i].last || now - copy[i].last > 65000000) continue;
        gnb_node_t *node = GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map, copy[i].peer);
        if (node) fprintf(f, " %s%" PRIu64, measured(node, c->now_time_sec) ? "+" : "", copy[i].peer);
    }
    int failed = ferror(f);
    if (fclose(f) || failed || rename(tmp, p->need_path)) remove(tmp);
}

/* Called only after the secure index signature, node key and local grant
 * have been verified. Use the exact observed endpoint, never a port range. */
void gnb_ext_probe_enqueue(gnb_core_t *c, gnb_node_t *node, uint64_t id, uint64_t target,
                           uint64_t wall, const gnb_address_t *addr) {
    struct gnb_probe *p = c->probe;
    if (!p || !id || !node || !addr || !addr->port || direct(node) ||
        target > wall + 2000000 || wall > target + 1000000) return;
    pthread_mutex_lock(&lock);
    uint64_t now = now_us();
    struct pair *pair = lookup(p, c->local_node->uuid64, node->uuid64, now);
    struct job *slot = NULL;
    if (pair && pair->ticket == id) {
        for (unsigned i = 0; i < MAX_JOBS; i++) {
            struct job *j = &p->jobs[i];
            if (j->ticket == id) {
                /* A one-way initiator may get its grant a heartbeat before
                 * the listener. Spend the reserved sends only on a later
                 * signed PUSH, never renew the ticket or its packet budget. */
                if (j->node == node && j->reserve && now < j->forget &&
                    target > j->latest_target) {
                    /* Remember PUSHes seen during the first burst too. */
                    j->latest_target = target;
                    if (j->remaining || target <= j->first_target + 1000000) {
                        slot = NULL;
                        break;
                    }
                    j->candidate = *addr;
                    j->due = now + (target > wall ? target - wall : 0);
                    j->end = j->due + 2500000;
                    j->remaining = j->reserve;
                    j->reserve = 0;
                }
                slot = NULL;
                break;
            }
            if (!slot && now >= j->forget) slot = j;
        }
    }
    if (slot) {
        memset(slot, 0, sizeof(*slot));
        slot->ticket = id;
        slot->node = node;
        slot->candidate = *addr;
        slot->due = now + (target > wall ? target - wall : 0);
        slot->end = slot->due + 2500000;
        slot->forget = now + 90000000;
        /* Odd tickets retain W3 simultaneous sends. Even tickets encode
         * the initiator in bit 1 (0 = smaller node, 1 = larger node).
         * The listener still has a job to budget authenticated replies. */
        int larger = c->local_node->uuid64 > node->uuid64;
        slot->first_target = slot->latest_target = target;
        if (id & 1) {
            slot->remaining = 6;
        } else if (larger == !!(id & 2)) {
            slot->remaining = 4;
            slot->reserve = 2;
        }
    }
    pthread_mutex_unlock(&lock);
}

/* Drain on the secure index thread: only that worker owns its signed frame buffer. */
uint64_t gnb_ext_probe_due(gnb_core_t *c, gnb_address_t *out) {
    struct gnb_probe *p = c->probe;
    if (!p || !c->local_node) return 0;
    pthread_mutex_lock(&lock);
    uint64_t now = now_us(), peer = 0;
    for (unsigned i = 0; i < MAX_JOBS; i++) {
        struct job *j = &p->jobs[i];
        if (!j->end) continue;
        struct pair *pair = lookup(p, c->local_node->uuid64, j->node->uuid64, now);
        if (!pair || pair->ticket != j->ticket || now >= j->end) {
            j->remaining = 0;
            j->end = 0;
            continue;
        }
        if (j->packets && direct(j->node)) {
            j->confirm = 1;
            p->next_report = 0;
            j->remaining = 0;
            j->end = 0;
            continue;
        }
        if (!j->remaining || now < j->due) continue;
        *out = j->candidate;
        peer = j->node->uuid64;
        --j->remaining;
        j->due = now + 250000;
        break;
    }
    pthread_mutex_unlock(&lock);
    return peer;
}

/* The node worker owns the PING buffer. Confirm once without touching
 * UTC scheduling or advancing unrelated nodes' heartbeat timers. */
gnb_node_t *gnb_ext_probe_confirm(gnb_core_t *c) {
    struct gnb_probe *p = c->probe;
    if (!p || !c->local_node) return NULL;
    gnb_node_t *node = NULL;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < MAX_JOBS; ++i) {
        struct job *j = &p->jobs[i];
        if (!j->confirm && !(j->confirm_until > now_us() && direct(j->node))) continue;
        j->confirm_until = 0;
        j->confirm = 0;
        struct pair *pair = lookup(p, c->local_node->uuid64, j->node->uuid64, now_us());
        if (pair && pair->ticket == j->ticket && direct(j->node)) {
            node = j->node;
            break;
        }
    }
    /* Reuse the node worker's signed PING buffer, at most one per tick.
     * Two unanswered checks pin the flow to FWD until a real PONG. */
    uint64_t now = now_us();
    for (unsigned i = 0; !node && i < MAX_JOBS; i++) {
        unsigned index = (p->cursor + i) % MAX_JOBS;
        struct path_check *w = &p->checks[index];
        if (!w->node || now < w->next || now > w->traffic + 1500000 ||
            !measured(w->node, c->now_time_sec) || c->conf->lite_mode ||
            (w->node->node_relay_mode & GNB_NODE_RELAY_FORCE)) continue;
        if (w->attempts == 2) {
            /* Keep FWD selected while testing the previous direct path.
             * Only a verified PONG can clear this state. Do not restart DETECT. */
            if (w->retries >= 3 || now < w->retry_at || now < p->next_recovery) continue;
            ++w->retries;
            w->retry_at = now + (4000000ULL << w->retries);
            p->next_recovery = now + 250000;
        } else {
            ++w->attempts;
            w->next = now + 1200000;
            if (w->attempts == 2) w->retry_at = w->next + 4000000;
        }
        p->cursor = (index + 1) % MAX_JOBS;
        node = w->node;
    }
    pthread_mutex_unlock(&lock);
    return node;
}
