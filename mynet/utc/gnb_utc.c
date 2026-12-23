#include "gnb_utc.h"
#include "gnb_utc_service.h"
#include "gnb.h"
#include <string.h>

static int endpoint_equal(const gnb_utc_endpoint_t *a, const gnb_utc_endpoint_t *b) {
    return a->family == b->family && a->port == b->port &&
        a->scope_id == b->scope_id && !memcmp(a->address, b->address, 16);
}
static int policy_equal(const gnb_utc_policy_t *a, const gnb_utc_policy_t *b) {
    return a->peer_id == b->peer_id && a->pair_id == b->pair_id &&
        a->pair_gen == b->pair_gen && a->lease_epoch == b->lease_epoch &&
        a->placement_epoch == b->placement_epoch && a->mode == b->mode &&
        a->expires_at == b->expires_at &&
        !memcmp(a->digest, b->digest, GNB_UTC_DIGEST_SIZE) &&
        endpoint_equal(&a->endpoint, &b->endpoint);
}
/* Same-generation content changes are lease renewals: the authorization
 * watermarks and the expiry may only move forward. A normal RENEW keeps both
 * epochs and only extends expiry; advancing either epoch is also accepted. */
#define GNB_UTC_LEASE_RENEWABLE(c, p) \
    ((p)->expires_at >= (c)->expires_at && \
     (p)->lease_epoch >= (c)->lease_epoch && \
     (p)->placement_epoch >= (c)->placement_epoch)
/* A renewal may only move expiry and epochs. The authorization identity of the
 * pair stays byte-identical; an endpoint, digest or mode change needs a newer
 * pair_gen (ADR-0005). */
static int policy_identity_equal(const gnb_utc_policy_t *a, const gnb_utc_policy_t *b) {
    return a->peer_id == b->peer_id && a->pair_id == b->pair_id &&
        a->mode == b->mode &&
        !memcmp(a->digest, b->digest, GNB_UTC_DIGEST_SIZE) &&
        endpoint_equal(&a->endpoint, &b->endpoint);
}
static int valid(const gnb_utc_policy_t *p) {
    static const uint8_t zero[16] = {0};
    if (!p->peer_id || !p->pair_id || !p->pair_gen) return 0;
    if (p->mode == GNB_UTC_DIRECT)
        return !p->expires_at && !p->deadline_tick && !p->endpoint.family &&
            !p->endpoint.port && !p->endpoint.scope_id &&
            !memcmp(p->endpoint.address, zero, 16);
    if (p->mode != GNB_UTC_EXPORT || !p->expires_at || !p->deadline_tick ||
        !p->endpoint.port) return 0;
    if (p->endpoint.family == 4)
        return !p->endpoint.scope_id && memcmp(p->endpoint.address, zero, 4) &&
            !memcmp(p->endpoint.address + 4, zero, 12) &&
            p->endpoint.address[0] < 224;
    if (p->endpoint.family == 6) {
        /* Reject v4-mapped-as-v6 locally: family 6 is a real IPv6 destination,
         * not another spelling of IPv4. */
        static const uint8_t mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0,
                                           0, 0, 0xff, 0xff};
        if (!memcmp(p->endpoint.address, mapped, sizeof(mapped))) return 0;
        return memcmp(p->endpoint.address, zero, 16) && p->endpoint.address[0] != 255;
    }
    return 0;
}
static size_t find(const gnb_utc_table_t *t, uint64_t peer) {
    size_t i;
    for (i = 0; i < t->count; ++i)
        if (t->entries[i].policy.peer_id == peer) break;
    return i;
}
int gnb_utc_init(gnb_utc_table_t *t) {
    if (!t) return GNB_UTC_INVALID;
    memset(t, 0, sizeof(*t));
    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr)) return GNB_UTC_INVALID;
    int rc = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    if (!rc) rc = pthread_mutex_init(&t->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    return rc ? GNB_UTC_INVALID : GNB_UTC_OK;
}
void gnb_utc_destroy(gnb_utc_table_t *t) {
    if (t) pthread_mutex_destroy(&t->lock);
}
int gnb_utc_snapshot(gnb_utc_table_t *t, gnb_utc_policy_t *out,
                     size_t capacity, size_t *count) {
    size_t i, used = 0;
    if (!t || !out || !count) return GNB_UTC_INVALID;
    pthread_mutex_lock(&t->lock);
    for (i = 0; i < t->count; ++i) {
        if (t->entries[i].blocked) continue;
        if (used == capacity) {
            pthread_mutex_unlock(&t->lock);
            return GNB_UTC_CAPACITY;
        }
        out[used++] = t->entries[i].policy;
    }
    pthread_mutex_unlock(&t->lock);
    *count = used;
    return GNB_UTC_OK;
}

int gnb_utc_managed_peer(gnb_utc_table_t *t, uint64_t peer) {
    if (!t) return 0;
    pthread_mutex_lock(&t->lock);
    int managed = find(t, peer) != t->count;
    pthread_mutex_unlock(&t->lock);
    return managed;
}

/* Keep learned native endpoints and static address records. Only the proof that the
 * current path works (including outstanding challenges) belongs to that path. */
static void reset_path(gnb_utc_table_t *t, uint64_t peer) {
    if (!t->nodes) return;
    for (size_t i = 0; i < t->nodes->node_num; ++i) {
        gnb_node_t *n = &t->nodes->node[i];
        if (n->uuid64 != peer) continue;
        n->udp_addr_status &= ~(GNB_NODE_STATUS_IPV4_PING | GNB_NODE_STATUS_IPV4_PONG |
                                GNB_NODE_STATUS_IPV6_PING | GNB_NODE_STATUS_IPV6_PONG);
        n->addr4_update_ts_sec = n->addr6_update_ts_sec = 0;
        n->addr4_ping_latency_usec = n->addr6_ping_latency_usec = 0;
        n->ping_ts_sec = n->ping_ts_usec = 0;
        t->sync_requested = 1;
        break;
    }
}

void gnb_utc_bind_nodes(gnb_utc_table_t *t, gnb_ctl_node_zone_t *nodes) {
    /* Called before starting workers. STATIC aliases PONG in the legacy map. */
    t->nodes = nodes;
    for (size_t i = 0; i < t->count; ++i)
        reset_path(t, t->entries[i].policy.peer_id);
}

void gnb_utc_block_locked(gnb_utc_table_t *t, size_t i) {
    if (!t->entries[i].blocked) {
        t->entries[i].blocked = 1;
        reset_path(t, t->entries[i].policy.peer_id);
    }
}

/* Compare against the live table, not the snapshot taken before disk I/O.
 * Same-path lease renewals must not interrupt traffic. */
static void transition(gnb_utc_table_t *t, const gnb_utc_entry_t *old,
                       gnb_utc_entry_t *next) {
    if (old && old->policy.mode == GNB_UTC_EXPORT && next->policy.mode == GNB_UTC_DIRECT)
        next->retired_export = old->policy.endpoint;
    if (!old || old->blocked != next->blocked ||
        old->policy.pair_id != next->policy.pair_id ||
        old->policy.pair_gen != next->policy.pair_gen ||
        !policy_identity_equal(&old->policy, &next->policy))
        reset_path(t, next->policy.peer_id);
}

void gnb_utc_publish_locked(gnb_utc_table_t *t, gnb_utc_table_t *candidate) {
    for (size_t i = 0; i < candidate->count; ++i) {
        gnb_utc_entry_t *next = &candidate->entries[i];
        size_t j = find(t, next->policy.peer_id);
        const gnb_utc_entry_t *old = j == t->count ? NULL : &t->entries[j];
        if (old) {
            if (old->policy.pair_id == next->policy.pair_id &&
                old->policy.pair_gen == next->policy.pair_gen && old->blocked)
                next->blocked = 1;
            next->tx_bytes = old->tx_bytes;
            next->rx_bytes = old->rx_bytes;
        }
        transition(t, old, next);
    }
    t->config_gen = candidate->config_gen;
    t->count = candidate->count;
    t->snapshot_count = candidate->snapshot_count;
    memcpy(t->entries, candidate->entries, sizeof(t->entries));
    memcpy(t->snapshot_peers, candidate->snapshot_peers, sizeof(t->snapshot_peers));
}

int gnb_utc_block_peer(gnb_utc_table_t *t, uint64_t peer_id) {
    size_t i;
    if (!t || !peer_id) return GNB_UTC_INVALID;
    pthread_mutex_lock(&t->lock);
    for (i = 0; i < t->count; ++i) {
        if (t->entries[i].policy.peer_id == peer_id) {
            gnb_utc_block_locked(t, i);
            pthread_mutex_unlock(&t->lock);
            return GNB_UTC_OK;
        }
    }
    pthread_mutex_unlock(&t->lock);
    return GNB_UTC_CONFLICT;
}

int gnb_utc_apply(gnb_utc_table_t *t, uint64_t gen,
                  const gnb_utc_policy_t *p, size_t count) {
    size_t i, j, additions = 0;
    int result = GNB_UTC_OK;
    if (!t || !gen || count > GNB_UTC_MAX_PEERS || (count && !p))
        return GNB_UTC_INVALID;
    for (i = 0; i < count; ++i) {
        if (!valid(p + i)) return GNB_UTC_INVALID;
        for (j = 0; j < i; ++j)
            if (p[i].peer_id == p[j].peer_id || p[i].pair_id == p[j].pair_id)
                return GNB_UTC_CONFLICT;
    }
    pthread_mutex_lock(&t->lock);
    if (gen < t->config_gen) { result = GNB_UTC_REWIND; goto done; }
    /* Validate the entire transaction before mutating any peer. */
    for (i = 0; i < count; ++i) {
        for (j = 0; j < t->count; ++j) {
            if (t->entries[j].policy.pair_id == p[i].pair_id &&
                t->entries[j].policy.peer_id != p[i].peer_id) {
                result = GNB_UTC_CONFLICT; goto done;
            }
        }
        j = find(t, p[i].peer_id);
        if (j == t->count) {
            if (gen == t->config_gen) { result = GNB_UTC_CONFLICT; goto done; }
            ++additions;
            continue;
        }
        if (p[i].pair_id != t->entries[j].policy.pair_id) {
            /* A revoked/disconnected pair_id is an immutable tombstone; reconnecting
             * the same peer allocates a fresh pair_id. Allow the transition on a
             * strictly newer config_gen only after the old pair is fenced
             * (DIRECT or blocked), preserving fence-first isolation. */
            if (gen == t->config_gen ||
                (t->entries[j].policy.mode != GNB_UTC_DIRECT && !t->entries[j].blocked)) {
                result = GNB_UTC_CONFLICT; goto done;
            }
            continue;
        }
        if (p[i].pair_gen < t->entries[j].policy.pair_gen) {
            result = GNB_UTC_REWIND; goto done;
        }
        if (gen == t->config_gen && !policy_equal(p + i, &t->entries[j].policy)) {
            result = GNB_UTC_CONFLICT; goto done;
        }
        if (p[i].pair_gen == t->entries[j].policy.pair_gen &&
            !policy_equal(p + i, &t->entries[j].policy)) {
            /* utc-v1 and state-v1 records carry no epochs (lease 0); the
             * same-generation renewal path is a state-v2 feature and must not
             * relax their original conflict semantics (ADR-0005). */
            if (!t->entries[j].policy.lease_epoch ||
                !policy_identity_equal(p + i, &t->entries[j].policy)) {
                result = GNB_UTC_CONFLICT; goto done;
            }
            if (!GNB_UTC_LEASE_RENEWABLE(&t->entries[j].policy, p + i)) {
                /* Identity already matched, so only a watermark regression
                 * remains: expiry or an epoch moved backwards. */
                result = GNB_UTC_REWIND; goto done;
            }
        }
    }
    if (t->count + additions > GNB_UTC_MAX_PEERS) {
        result = GNB_UTC_CAPACITY; goto done;
    }
    if (gen == t->config_gen) {
        if (count != t->snapshot_count) { result = GNB_UTC_CONFLICT; goto done; }
        for (j = 0; j < t->snapshot_count; ++j) {
            for (i = 0; i < count; ++i)
                if (p[i].peer_id == t->snapshot_peers[j]) break;
            if (i == count) { result = GNB_UTC_CONFLICT; goto done; }
        }
        goto done;
    }
    for (j = 0; j < t->count; ++j) {
        for (i = 0; i < count; ++i)
            if (p[i].peer_id == t->entries[j].policy.peer_id) break;
        if (i == count && t->entries[j].policy.mode == GNB_UTC_EXPORT)
            gnb_utc_block_locked(t, j);
    }
    for (i = 0; i < count; ++i) {
        j = find(t, p[i].peer_id);
        gnb_utc_entry_t old = t->entries[j];
        if (j == t->count) {
            ++t->count;
            t->entries[j].blocked = 0;
        } else if (p[i].pair_id != t->entries[j].policy.pair_id ||
                   p[i].pair_gen > t->entries[j].policy.pair_gen) {
            t->entries[j].blocked = 0;
        }
        /* A renewal updates the policy but never clears a latched block; only
         * a newer pair_gen revives an export. */
        t->entries[j].policy = p[i];
        transition(t, old.policy.peer_id ? &old : NULL, &t->entries[j]);
    }
    t->snapshot_count = count;
    for (i = 0; i < count; ++i) t->snapshot_peers[i] = p[i].peer_id;
    t->config_gen = gen;
done:
    pthread_mutex_unlock(&t->lock);
    return result;
}
static gnb_utc_action_t route_for_source(gnb_utc_table_t *t, uint64_t peer,
                              uint64_t now, uint64_t tick,
                              gnb_utc_endpoint_t *endpoint,
                              const gnb_utc_endpoint_t *source) {
    size_t i;
    gnb_utc_action_t action = GNB_UTC_BLOCK;
    if (endpoint) memset(endpoint, 0, sizeof(*endpoint));
    if (!t || !peer || !endpoint) return action;
    pthread_mutex_lock(&t->lock);
    i = find(t, peer);
    if (i < t->count && t->entries[i].blocked) {
        action = GNB_UTC_BLOCK;
    } else if (i == t->count || t->entries[i].policy.mode == GNB_UTC_DIRECT) {
        if (!source || i == t->count || !t->entries[i].retired_export.family ||
            !endpoint_equal(source, &t->entries[i].retired_export))
            action = GNB_UTC_NATIVE;
    } else {
        gnb_utc_entry_t *e = &t->entries[i];
        if (now >= e->policy.expires_at || tick >= e->policy.deadline_tick)
            gnb_utc_block_locked(t, i);
        if (!e->blocked && (!source || endpoint_equal(source, &e->policy.endpoint))) {
            *endpoint = e->policy.endpoint;
            action = GNB_UTC_FORWARD;
        }
    }
    pthread_mutex_unlock(&t->lock);
    return action;
}

gnb_utc_action_t gnb_utc_route(gnb_utc_table_t *t, uint64_t peer,
                              uint64_t now, uint64_t tick, gnb_utc_endpoint_t *endpoint) {
    return route_for_source(t, peer, now, tick, endpoint, NULL);
}

int gnb_utc_accept(gnb_utc_table_t *t, uint64_t peer,
                   const gnb_utc_endpoint_t *source, uint64_t now, uint64_t tick) {
    gnb_utc_endpoint_t endpoint;
    return source && route_for_source(t, peer, now, tick, &endpoint, source) != GNB_UTC_BLOCK;
}

/* GNB socket/worker integration: routing policy stays in this module. */
#include <time.h>

static void count_tx(gnb_core_t *core, uint64_t peer, size_t size, int blocked,
                     int error) {
    size_t i;
    pthread_mutex_lock(&core->utc_policy->lock);
    if (blocked) {
        ++core->utc_policy->tx_blocked;
    } else if (error) {
        ++core->utc_policy->tx_errors;
    } else {
        ++core->utc_policy->tx_packets;
        for (i = 0; i < core->utc_policy->count; ++i) {
            gnb_utc_entry_t *entry = &core->utc_policy->entries[i];
            if (entry->policy.peer_id != peer) continue;
            if (size > UINT64_MAX - entry->tx_bytes)
                entry->tx_bytes = UINT64_MAX;
            else
                entry->tx_bytes += size;
            break;
        }
    }
    pthread_mutex_unlock(&core->utc_policy->lock);
}
static int count_rx(gnb_core_t *core, uint64_t peer, uint64_t size,
                    int accepted) {
    size_t i;
    if (!accepted) {
        pthread_mutex_lock(&core->utc_policy->lock);
        ++core->utc_policy->rx_dropped;
        pthread_mutex_unlock(&core->utc_policy->lock);
        return accepted;
    }
    if (size == 0U) return accepted;
    pthread_mutex_lock(&core->utc_policy->lock);
    for (i = 0; i < core->utc_policy->count; ++i) {
        gnb_utc_entry_t *entry = &core->utc_policy->entries[i];
        if (entry->policy.peer_id != peer) continue;
        if (size > UINT64_MAX - entry->rx_bytes)
            entry->rx_bytes = UINT64_MAX;
        else
            entry->rx_bytes += size;
        break;
    }
    pthread_mutex_unlock(&core->utc_policy->lock);
    return accepted;
}
int gnb_utc_send(gnb_core_t *core, uint64_t peer, const void *bytes, size_t size) {
    gnb_utc_endpoint_t endpoint;
    gnb_utc_action_t action;
    uint64_t tick;
    int fd;
    ssize_t sent = -1;
    if (!core || !peer || !bytes || !size) return 1;
    if (!core->utc_policy) return 0;
#ifdef _WIN32
    tick = GetTickCount64() / 1000;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 1;
    tick = (uint64_t)ts.tv_sec;
#endif
    action = gnb_utc_route(core->utc_policy, peer, (uint64_t)time(NULL), tick, &endpoint);
    if (action == GNB_UTC_NATIVE) return 0;
    if (action == GNB_UTC_BLOCK || !core->conf) { count_tx(core, peer, size, 1, 0); return 1; }
    /* Select by export family, never by a learned peer socket index. A failed
     * send is handled: callers must not fall back to a direct candidate. */
    if (endpoint.family == 4 && (core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4)
        && core->conf->udp4_socket_num > 0) {
        struct sockaddr_in address;
        memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET; address.sin_port = htons(endpoint.port);
        memcpy(&address.sin_addr, endpoint.address, 4);
        fd = core->udp_ipv4_sockets[0];
        sent = sendto(fd, bytes, size, 0, (struct sockaddr *)&address, sizeof(address));
    } else if (endpoint.family == 6 && (core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6)
               && core->conf->udp6_socket_num > 0) {
        struct sockaddr_in6 address;
        memset(&address, 0, sizeof(address));
        address.sin6_family = AF_INET6; address.sin6_port = htons(endpoint.port);
        address.sin6_scope_id = endpoint.scope_id;
        memcpy(&address.sin6_addr, endpoint.address, 16);
        fd = core->udp_ipv6_sockets[0];
        sent = sendto(fd, bytes, size, 0, (struct sockaddr *)&address, sizeof(address));
    }
    count_tx(core, peer, size, 0, sent != (ssize_t)size);
    return 1;
}

int gnb_utc_receive(gnb_core_t *core, uint64_t peer,
                    const gnb_sockaddress_t *source) {
    return gnb_utc_receive_sized(core, peer, source, 0);
}

int gnb_utc_receive_sized(gnb_core_t *core, uint64_t peer,
                          const gnb_sockaddress_t *source, uint64_t size) {
    gnb_utc_endpoint_t endpoint;
    gnb_utc_endpoint_t incoming;
    uint64_t tick;
    if (!core || !source) return 0;
    if (!core->utc_policy) return 1;
#ifdef _WIN32
    tick = GetTickCount64() / 1000;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    tick = (uint64_t)ts.tv_sec;
#endif
    memset(&incoming, 0, sizeof(incoming));
    if (source->addr_type == AF_INET) {
        incoming.family = 4; incoming.port = ntohs(source->addr.in.sin_port);
        memcpy(incoming.address, &source->addr.in.sin_addr, 4);
    } else if (source->addr_type == AF_INET6) {
        incoming.family = 6; incoming.port = ntohs(source->addr.in6.sin6_port);
        incoming.scope_id = source->addr.in6.sin6_scope_id;
        memcpy(incoming.address, &source->addr.in6.sin6_addr, 16);
    } else return count_rx(core, peer, 0, 0);
    gnb_utc_action_t action = route_for_source(core->utc_policy, peer, time(NULL), tick,
                                               &endpoint, &incoming);
    return count_rx(core, peer, action == GNB_UTC_FORWARD ? size : 0, action != GNB_UTC_BLOCK);
}

gnb_utc_action_t gnb_utc_action(gnb_core_t *core, uint64_t peer) {
    gnb_utc_endpoint_t endpoint;
    uint64_t tick;
    if (!core) return GNB_UTC_BLOCK;
    if (!core->utc_policy) return GNB_UTC_NATIVE;
#ifdef _WIN32
    tick = GetTickCount64() / 1000;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return GNB_UTC_BLOCK;
    tick = ts.tv_sec;
#endif
    return gnb_utc_route(core->utc_policy, peer, time(NULL), tick, &endpoint);
}

/* Reject truncated control frames before a worker casts their public headers. */
#include "gnb_index_frame_type.h"
#include "gnb_pingpong_frame_type.h"
#include "gnb_uf_node_frame_type.h"
#include "gnb_ur1_frame_type.h"
#include "gnb_route_frame.h"
int gnb_utc_frame_valid(const void *bytes, size_t size) {
    const unsigned char *b = bytes;
    uint16_t encoded; size_t need = GNB_PAYLOAD16_HEAD_SIZE;
    if (!bytes || size < GNB_PAYLOAD16_HEAD_SIZE || size > GNB_MAX_PAYLOAD_SIZE) return 0;
    memcpy(&encoded, b, sizeof(encoded));
    if (ntohs(encoded) != size) return 0;
    if (b[2] == GNB_PAYLOAD_TYPE_NODE) {
        switch (b[3]) {
        case PAYLOAD_SUB_TYPE_PING: case PAYLOAD_SUB_TYPE_LAN_PING: need += sizeof(node_ping_frame_t); break;
        case PAYLOAD_SUB_TYPE_PONG: case PAYLOAD_SUB_TYPE_PONG2: need += sizeof(node_pong_frame_t); break;
        case PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY: need += sizeof(uf_node_notify_frame_t); break;
        default: return 0;
        }
    } else if (b[2] == GNB_PAYLOAD_TYPE_INDEX) {
        switch (b[3]) {
        case PAYLOAD_SUB_TYPE_POST_ADDR: need += sizeof(post_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_REQUEST_ADDR: need += sizeof(request_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_ECHO_ADDR: need += sizeof(echo_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_PUSH_ADDR: need += sizeof(push_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_DETECT_ADDR: need += sizeof(detect_addr_frame_t); break;
        default: return 0;
        }
    } else if (b[2] == GNB_PAYLOAD_TYPE_IPFRAME) {
        need += sizeof(gnb_route_frame_head_t) + 20; /* native route's minimum IPv4 header */
        if (b[3] & GNB_PAYLOAD_SUB_TYPE_IPFRAME_RELAY) need += sizeof(gnb_uuid_t);
        if (b[3] & (GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED | GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED_MULTI_PATH))
            need += sizeof(gnb_unified_forwarding_frame_foot_t);
    } else if (b[2] == GNB_PAYLOAD_TYPE_UR1) {
        need += sizeof(gnb_ur1_frame_head_t) + 4; /* verifycode reads first/last 2 */
    } else if (b[2] == GNB_PAYLOAD_TYPE_UR0) {
        /* IPv4, port, passcode, followed by one complete GNB datagram. */
        uint16_t inner;
        need += 10 + GNB_PAYLOAD16_HEAD_SIZE;
        if (size < need) return 0;
        memcpy(&inner, b + GNB_PAYLOAD16_HEAD_SIZE + 10, sizeof(inner));
        if (ntohs(inner) != size - GNB_PAYLOAD16_HEAD_SIZE - 10) return 0;
    }
    return size >= need;
}


/* Process-start/main-thread assertion; never reset by argv reparsing. */
static int managed_required;
void gnb_utc_require_managed(void) { managed_required = 1; }
int gnb_utc_index_allowed(void) { return !managed_required; }
int gnb_utc_attach(gnb_core_t *core, gnb_conf_t *conf) {
    if (!core || !conf) return -1;
    if (managed_required && (!conf->conf_dir[0] || conf->lite_mode)) {
        fprintf(stderr, "UTC RECOVERY_REQUIRED: managed instance needs its configuration\n");
        return -1;
    }
#ifndef _WIN32
    if (conf->conf_dir[0]) {
        core->utc_service = gnb_utc_service_open_split(conf->conf_dir, conf->utc_state_dir[0] ? conf->utc_state_dir : NULL, conf->local_uuid,
            conf->udp_socket_type | ((conf->universal_relay0 || conf->universal_relay1) ? GNB_UTC_UR_SERVER : 0) |
            (managed_required ? GNB_UTC_REQUIRED : 0));
        if (!core->utc_service) {
            fprintf(stderr, "UTC RECOVERY_REQUIRED: refusing unsafe instance startup\n");
            return -1;
        }
        core->utc_policy = &core->utc_service->table;
    }
#else
    if (managed_required || (conf->conf_dir[0] && gnb_utc_service_has_state(conf->conf_dir) != 0)) {
        fprintf(stderr, "UTC UNSUPPORTED: managed state requires a capable driver\n");
        return -1;
    }
#endif
    return 0;
}
void gnb_utc_detach(gnb_core_t *core, int remember_history) {
    if (!core) return;
    if (remember_history && core->utc_service && core->utc_service->managed) gnb_utc_require_managed();
    gnb_utc_service_close(core->utc_service);
    core->utc_service = NULL;
    core->utc_policy = NULL;
}
