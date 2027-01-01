/*
   Copyright (C) gnbdev

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define _POSIX
#define __USE_MINGW_ALARM
#endif

#include <time.h>
#include <sys/time.h>
#include <signal.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>

#include "gnb.h"
#include "gnb_utc.h"
#include "gnb_probe_hooks.h"
#include "gnb_proxy.h"
#include "gnb_time.h"
#include "gnb_keys.h"
#include "gnb_node.h"
#include "gnb_worker.h"
#include "gnb_ring_buffer_fixed.h"
#include "gnb_worker_queue_data.h"
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
#include "gnb_dual_index.h"
#endif
#include "gnb_pingpong_frame_type.h"
#include "gnb_uf_node_frame_type.h"
#include "gnb_unified_forwarding.h"
#include "ed25519/ed25519.h"

#include "gnb_lan.h"

//节点同步检测的时间间隔
#define GNB_NODE_SYNC_INTERVAL_TIME_SEC   10
//对一个node的ping时间间隔
#define GNB_NODE_PING_INTERVAL_SEC        37
//对于一个节点必须收到的 ping 或 pong 的时间间隔
#define GNB_NODE_UPDATE_INTERVAL_SEC      (GNB_NODE_PING_INTERVAL_SEC * 2 + 1)

#define GNB_UF_NODES_NOTIFY_INTERVAL_SEC  35

typedef struct _node_worker_ctx_t {
    lan_state *lan;
    gnb_core_t *gnb_core;
    gnb_payload16_t   *node_frame_payload;
    uint64_t now_time_usec;
    uint64_t now_time_sec;
    uint64_t last_sync_ts_sec;
#if defined(__ANDROID__) && !defined(GNB_NO_PROBE)
    struct sockaddr_in lan_dst;
    uint64_t lan_peer, lan_stamp;
    int lan_verified;
    uint64_t lan_next;
    int lan_beacon_seen;
#endif
    uint64_t last_exit_scan_sec;
    pthread_t thread_worker;
} node_worker_ctx_t;

#ifdef GNB_IOS_BUILD
/* Called while the bridge holds the lifetime lock of this core. */
uint64_t gnb_ios_lan_verified_at(gnb_core_t *c, size_t i) {
    if (!c || !c->node_worker || !c->node_worker->ctx || i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s || !s->marks) return 0;
    pthread_mutex_lock(&ios_display_lock);
    uint64_t stamp=s->marks[i].confirmed;
    pthread_mutex_unlock(&ios_display_lock);
    return stamp;
}

uint64_t gnb_ios_endpoint_session(gnb_core_t *c, size_t i, struct sockaddr_in endpoint, int *session, int *gateway_status) {
    *session=0;
    *gateway_status=-4;
    if (!c || !c->node_worker || !c->node_worker->ctx || i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s || !s->marks || !lan_allowed(c,&c->ctl_block->node_zone->node[i])) return 0;
    pthread_mutex_lock(&ios_display_lock);
    *gateway_status=__atomic_load_n(&s->gateway_status,__ATOMIC_RELAXED);
    struct sockaddr_in verified=s->marks[i].endpoint;
    uint64_t stamp=s->marks[i].confirmed;
#ifdef GNB_LAN_SESSION
    uint64_t current=lan_session_at(s->peers[i].session,ntohl(endpoint.sin_addr.s_addr),
        ntohs(endpoint.sin_port),gnb_timestamp_usec(),GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL);
    lan_session evidence=s->peers[i].session;
    if (evidence.match<0) stamp=0;
    *session=evidence.match<0 ? -1 : evidence.received ?
        (evidence.peer!=ntohl(endpoint.sin_addr.s_addr) ? -7 :
         !lan_session_at(evidence,evidence.peer,ntohs(endpoint.sin_port),evidence.received,0) ? -2 : -8) :
        evidence.match ? -3 : evidence.registered ?
        (evidence.source==ntohl(endpoint.sin_addr.s_addr) ? -4 : -5) : -6;
    if (current) {
        *session=1;
        pthread_mutex_unlock(&ios_display_lock);
        return current/1000000;
    }
#endif
    pthread_mutex_unlock(&ios_display_lock);
    if (!lan_fresh(stamp,c->now_time_sec,6)) return 0;
    return verified.sin_addr.s_addr==endpoint.sin_addr.s_addr && verified.sin_port==endpoint.sin_port ? stamp : 0;
}

uint64_t gnb_ios_endpoint_verified_at(gnb_core_t *c, size_t i, struct sockaddr_in endpoint) {
    int session,status;
    return gnb_ios_endpoint_session(c,i,endpoint,&session,&status);
}
#endif

#ifdef __ANDROID__
int gnb_android_lan_discovered(gnb_core_t *c,size_t i,int connected) {
#ifdef GNB_LAN_HINTS
    if (!c || !c->node_worker || !c->node_worker->ctx ||
        i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s) return 0;
    gnb_node_t *n=&c->ctl_block->node_zone->node[i];
    uint64_t id=lan_allowed(c,n)?n->uuid64:0;
    pthread_mutex_lock(&wifi_proof_lock);
    int seen=!s->network_changed && s->network_handle && s->wifi_local && s->wifi_gateway &&
        gnb_wifi_member_seen(&s->peers[i].member,id,connected);
    pthread_mutex_unlock(&wifi_proof_lock);
    return seen;
#else
    (void)c; (void)i; (void)connected; return 0;
#endif
}

int gnb_android_lan_notice(gnb_core_t *c, size_t i, uint32_t local) {
#ifdef GNB_LAN_HINTS
    if (!c || !c->node_worker || !c->node_worker->ctx ||
        i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s) return 0;
    pthread_mutex_lock(&wifi_proof_lock);
    gnb_wifi_notice notice=s->network_changed?(gnb_wifi_notice){0}:s->peers[i].notice;
    pthread_mutex_unlock(&wifi_proof_lock);
    return gnb_wifi_notice_live(notice,local,gnb_timestamp_usec());
#else
    (void)c; (void)i; (void)local;
    return 0;
#endif
}

int gnb_android_local_reply(gnb_core_t *c, size_t i, uint32_t local, uint32_t gateway) {
#ifdef GNB_LAN_HINTS
    if (!c || !c->node_worker || !c->node_worker->ctx ||
        i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s) return 0;
    pthread_mutex_lock(&wifi_proof_lock);
    int live=!s->network_changed && lan_onehop_live(&s->peers[i].onehop,local,gateway,gnb_timestamp_usec());
    pthread_mutex_unlock(&wifi_proof_lock);
    return live;
#else
    (void)c; (void)i; (void)local; (void)gateway;
    return 0;
#endif
}

/* Never send from the UI. The worker consumes only fresh Wi-Fi context. */
void gnb_android_wifi_context(gnb_core_t *c, uint32_t local, uint32_t gateway, uint64_t handle) {
#ifdef GNB_LAN_HINTS
    if (!c || !c->node_worker || !c->node_worker->ctx) return;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s) return;
    pthread_mutex_lock(&wifi_proof_lock);
    if (s->network_handle!=handle || s->wifi_local!=local || s->wifi_gateway!=gateway)
        s->network_changed=1;
    s->network_handle=handle;
    s->wifi_local=local;
    s->wifi_gateway=gateway;
    s->wifi_observed=gnb_timestamp_usec();
    pthread_mutex_unlock(&wifi_proof_lock);
#else
    (void)c; (void)local; (void)gateway; (void)handle;
#endif
}

/* Caller holds the bridge lifetime lock. Never expose the peer array. */
int gnb_android_wifi_proven(gnb_core_t *c, size_t i, uint32_t local, uint32_t gateway,
                            uint32_t peer, uint16_t port) {
#ifdef GNB_LAN_HINTS
    if (!c || !c->node_worker || !c->node_worker->ctx ||
        i>=c->ctl_block->node_zone->node_num) return 0;
    lan_state *s=((node_worker_ctx_t *)c->node_worker->ctx)->lan;
    if (!s) return 0;
    if (!lan_allowed(c,&c->ctl_block->node_zone->node[i])) return 0;
    pthread_mutex_lock(&wifi_proof_lock);
    lan_session session=s->peers[i].session;
    if (session.match<0) {
        pthread_mutex_unlock(&wifi_proof_lock);
        return 0;
    }
    if (!s->network_changed && local && local==session.local && gateway &&
        lan_session_endpoint(session,peer,gateway) &&
        lan_session_at(session,peer,port,gnb_timestamp_usec(),GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL)) {
        pthread_mutex_unlock(&wifi_proof_lock);
        return 1;
    }
    gnb_wifi_proof proof=s->network_changed?(gnb_wifi_proof){0}:s->peers[i].display;
    pthread_mutex_unlock(&wifi_proof_lock);
    uint64_t now=gnb_timestamp_usec();
#ifdef GNB_WIFI_LABEL_DIAG
    static uint64_t last[256];
    static uint16_t previous_port[256];
    gnb_node_t *node=&c->ctl_block->node_zone->node[i];
    unsigned tail=ntohl(node->tun_addr4.s_addr)&255;
    if (((tail>=181 && tail<=183) || tail==194) && (now-last[tail]>=5000000 || previous_port[tail]!=port)) {
        previous_port[tail]=port;
        __android_log_print(ANDROID_LOG_INFO,"WifiProof",
            "peer=%u udp=%u proven_udp=%u beacon_ms=%lld pong_ms=%lld",
            tail,(unsigned)port,(unsigned)proof.port,
            proof.last_beacon?(long long)((now-proof.last_beacon)/1000):-1LL,
            proof.pong?(long long)((now-proof.pong)/1000):-1LL);
        __android_log_print(ANDROID_LOG_INFO,"WifiProof",
            "peer=%u site=%d registered=%d source_match=%d entry_match=%d ports=%u",
            tail,session.match,!!session.registered,session.source==peer,
            session.entry && session.entry==session.since,session.count);
        last[tail]=now;
        WIFI_TRACE(node,!local || !gateway?"missing-wifi":!proof.first_beacon?"no-beacon":
            proof.local!=local?"local-mismatch":proof.peer!=peer?"endpoint-mismatch":
            proof.last_beacon-proof.first_beacon<3000000?"await-repeat":
            now-proof.last_beacon>14000000?"beacon-expired":!proof.pong?"no-pong":
            proof.port!=port?"port-mismatch":now-proof.pong>30000000?"pong-expired":"proof-current");
    }
#endif
    int verified=gnb_wifi_proven(&proof,local,gateway,peer,port,now);
    if (verified) {
        pthread_mutex_lock(&wifi_proof_lock);
        s->peers[i].verified_beacon=proof.last_beacon;
        pthread_mutex_unlock(&wifi_proof_lock);
    }
    return verified;
#else
    return 0;
#endif
}
#endif

void update_node_crypto_key(gnb_core_t *gnb_core, uint64_t now_sec);

/*
 * 更新目的节点 node 的统一转发候选数组（node->unified_forwarding_node_array）：
 * 当收到通知表明 uf_node 可以作为中继协助转发到 node 时，将 uf_node 写入或刷新到候选表中。
 */
static void update_unified_forwarding_node_array(gnb_core_t *gnb_core, gnb_node_t *node, gnb_node_t *uf_node) {
    node_worker_ctx_t *ctx = gnb_core->node_worker->ctx;
    gnb_uf_refresh_candidate(node, uf_node->uuid64, ctx->now_time_sec);
}

static void handle_uf_node_notify_frame(gnb_core_t *gnb_core, gnb_worker_in_data_t *node_worker_in_data){
    if ( GNB_PAYLOAD16_DATA_SIZE(&node_worker_in_data->payload_st) < sizeof(uf_node_notify_frame_t) ) {
        return;
    }
    gnb_worker_t *primary_worker = gnb_core->primary_worker;
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    uf_node_notify_frame_t *uf_node_notify_frame = (uf_node_notify_frame_t *)&node_worker_in_data->payload_st.data;
    gnb_uuid_t src_uuid64    = gnb_ntohll(uf_node_notify_frame->data.src_uuid64);
    if (gnb_utc_action(gnb_core, src_uuid64) != GNB_UTC_NATIVE) return;
    gnb_uuid_t dst_uuid64    = gnb_ntohll(uf_node_notify_frame->data.dst_uuid64);
    gnb_uuid_t df_uuid64     = gnb_ntohll(uf_node_notify_frame->data.df_uuid64);
    gnb_sockaddress_t *node_addr = &node_worker_in_data->node_addr_st;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    if ( src_uuid64 == gnb_core->local_node->uuid64 || dst_uuid64 != gnb_core->local_node->uuid64 || df_uuid64 == gnb_core->local_node->uuid64 ) {
        GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_uf_node_notify_frame error local=%llu src=%llu dst=%llu\n", gnb_core->local_node->uuid64, src_uuid64, dst_uuid64);
        return;
    }
    gnb_node_t *src_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_uuid64);
    if ( NULL==src_node ) {
        GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_uf_node_notify_frame src node=%llu is miss\n", src_uuid64);
        return;
    }
    if ( 0 == gnb_core->conf->lite_mode && !ed25519_verify(uf_node_notify_frame->src_sign, (const unsigned char *)&uf_node_notify_frame->data, sizeof(struct uf_node_notify_frame_data), src_node->public_key) ) {
        GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_uf_node_notify_frame invalid signature src=%llu %s\n",
                 src_uuid64,
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
        );
        return;
    }
    gnb_node_t *df_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, df_uuid64);
    if ( NULL==df_node ) {
        GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_uf_node_notify_frame df node=%llu is miss\n", df_uuid64);
        return;
    }
    GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_uf_node_notify_frame src_uuid64=%llu dst_uuid64=%llu df_uuid64=%llu\n", src_uuid64, dst_uuid64, df_uuid64);
    update_unified_forwarding_node_array(gnb_core, df_node, src_node);
}

static void send_uf_node_notify_frame(gnb_core_t *gnb_core, gnb_node_t *dst_node, gnb_node_t *direct_forwarding_node){
    gnb_worker_t *primary_worker = gnb_core->primary_worker;
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    node_worker_ctx->node_frame_payload->sub_type = PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY;
    gnb_payload16_set_data_len(node_worker_ctx->node_frame_payload, sizeof(uf_node_notify_frame_t));
    uf_node_notify_frame_t *uf_node_notify_frame = (uf_node_notify_frame_t *)node_worker_ctx->node_frame_payload->data;
    memset(uf_node_notify_frame, 0, sizeof(uf_node_notify_frame_t));
    uf_node_notify_frame->data.src_uuid64 = gnb_htonll(gnb_core->local_node->uuid64);
    uf_node_notify_frame->data.dst_uuid64 = gnb_htonll(dst_node->uuid64);
    uf_node_notify_frame->data.df_uuid64  = gnb_htonll(direct_forwarding_node->uuid64);
    snprintf((char *)uf_node_notify_frame->data.text, 64, "UNIFIED_NOTIFY src=%llu dst=%llu df=%llu", gnb_core->local_node->uuid64, dst_node->uuid64, direct_forwarding_node->uuid64);
    if ( 0 == gnb_core->conf->lite_mode ) {
        ed25519_sign(uf_node_notify_frame->src_sign, (const unsigned char *)&uf_node_notify_frame->data, sizeof(struct uf_node_notify_frame_data), gnb_core->ed25519_public_key, gnb_core->ed25519_private_key);
    }
    gnb_p2p_forward_payload_to_node(gnb_core, dst_node, node_worker_ctx->node_frame_payload);
    GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "send_uf_node_notify_frame src=%llu notify=%llu direct_forwarding=%llu\n", gnb_core->local_node->uuid64, dst_node->uuid64, direct_forwarding_node->uuid64);
}

static void unifield_forwarding_notify(gnb_core_t *gnb_core, gnb_node_t *dst_node){
	uint64_t num = gnb_core->ctl_block->node_zone->node_num;
    if ( 0 == num ) {
        return;
    }
    int i;
    gnb_node_t *df_node;
    for ( i=0; i<num; i++ ) {
        df_node = &gnb_core->ctl_block->node_zone->node[i];
        if ( dst_node->uuid64 == df_node->uuid64 ) {
            continue;
        }
        if ( gnb_core->local_node->uuid64 == df_node->uuid64 ) {
            continue;
        }
        if ( !( (GNB_NODE_STATUS_IPV6_PONG | GNB_NODE_STATUS_IPV4_PONG) & df_node->udp_addr_status ) ) {
            continue;
        }
        send_uf_node_notify_frame(gnb_core, dst_node, df_node);
    }
}

static uint64_t prepare_signed_ping(gnb_core_t *gnb_core, gnb_node_t *node, node_worker_ctx_t *node_worker_ctx) {
    /* Keep the challenge separate from the worker's scheduling clock. */
    uint64_t stamp = gnb_timestamp_usec();
    if (!stamp) stamp = node_worker_ctx->now_time_usec;
    node_worker_ctx->node_frame_payload->sub_type = PAYLOAD_SUB_TYPE_PING;
    gnb_payload16_set_data_len(node_worker_ctx->node_frame_payload, sizeof(node_ping_frame_t));
    node_ping_frame_t *node_ping_frame = (node_ping_frame_t *)node_worker_ctx->node_frame_payload->data;
    memset(node_ping_frame, 0, sizeof(node_ping_frame_t));
    node_ping_frame->data.src_uuid64 = gnb_htonll(gnb_core->local_node->uuid64);
    node_ping_frame->data.dst_uuid64 = gnb_htonll(node->uuid64);
    node_ping_frame->data.src_ts_usec = gnb_htonll(stamp);
    if (node_worker_ctx->lan && lan_allowed(gnb_core,node))
        lan_tag(node_worker_ctx->lan,node,node_ping_frame->data.src_ts_usec,node_ping_frame->data.attachment);
    snprintf((char *)node_ping_frame->data.text, 32, "%llu --PING-> %llu", gnb_core->local_node->uuid64, node->uuid64);
    if ( 0 == gnb_core->conf->lite_mode ) {
        ed25519_sign(node_ping_frame->src_sign, (const unsigned char *)&node_ping_frame->data, sizeof(struct ping_frame_data), gnb_core->ed25519_public_key, gnb_core->ed25519_private_key);
    }
    return stamp;
}

#if defined(__ANDROID__) && !defined(GNB_NO_PROBE)
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <android/log.h>

/* Require an on-link, private unicast address, never the router's
 * broadcast address or our own address. */
static int wifi_target(const struct in_addr *peer) {
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list)) return 0;
    int ok = 0;
    for (struct ifaddrs *i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET ||
            strncmp(i->ifa_name, "wlan", 4)) continue;
        uint32_t local = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr);
        uint32_t mask = ntohl(((struct sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr);
        if ((local >> 24) != 10 && (local >> 20) != 0xac1 && (local >> 16) != 0xc0a8) continue;
        if (mask < 0xffff0000u || mask > 0xfffffffcu) continue;
        if (peer) {
            uint32_t ip = ntohl(peer->s_addr);
            if (ip == local || ((ip ^ local) & mask) || !(ip & ~mask) || (ip & ~mask) == ~mask) continue;
        }
        ok = 1;
        break;
    }
    freeifaddrs(list);
    return ok;
}

#include "gnb_lan_candidates.h"

#endif

#if (defined(__ANDROID__) || defined(GNB_LAN_HINTS)) && !defined(GNB_NO_PROBE)
static int send_candidate_ping(gnb_core_t *c, node_worker_ctx_t *ctx, gnb_node_t *node, struct sockaddr_in dst) {
#ifdef GNB_IOS_BUILD
    if (c->ctl_block->core_zone->gnb_core_flag != GNB_CORE_FLAG_START) return 0;
#endif
    uint64_t stamp = prepare_signed_ping(c,node,ctx);
    ssize_t sent = sendto(c->udp_ipv4_sockets[0],ctx->node_frame_payload,
        GNB_PAYLOAD16_FRAME_SIZE(ctx->node_frame_payload),0,(struct sockaddr *)&dst,sizeof(dst));
    if (sent < 0) return 0;
    node->ping_ts_usec = stamp;
    node->ping_ts_sec = ctx->now_time_sec;
    return 1;
}

#ifdef GNB_LAN_HINTS
#ifdef __ANDROID__
/* Called once on a measured IPv4 PONG with the path lock already held.
 * A peer that registered needs no fallback. Port churn is not a new LAN. */
static void wifi_check_local(gnb_core_t *c, node_worker_ctx_t *ctx, gnb_node_t *n) {
    lan_state *s=ctx->lan;
    if (!s || s->fd<0 || c->conf->lite_mode || !c->conf->direct_forwarding) return;
    lan_peer *p=&s->peers[n-c->ctl_block->node_zone->node];
    struct sockaddr_in dst=n->udp_sockaddr4;
    unsigned idx=n->socket4_idx;
    uint32_t ip=ntohl(dst.sin_addr.s_addr);
    uint16_t port=ntohs(dst.sin_port);
    if (!ip || !port || (p->onehop.peer==ip && p->onehop.confirmed) || idx>=c->conf->udp4_socket_num ||
        dst.sin_family!=AF_INET || !lan_allowed(c,n) ||
        gnb_determine_subnet4(dst.sin_addr,c->local_node->tun_addr4,c->local_node->tun_netmask_addr4)) return;
    uint64_t now=gnb_timestamp_usec();
    pthread_mutex_lock(&wifi_proof_lock);
    uint32_t local=s->wifi_local, gateway=s->wifi_gateway;
    int eligible=!p->member.id && !p->session.match && !s->network_changed && local && gateway &&
        now>=s->wifi_observed && now-s->wifi_observed<=15000000;
    pthread_mutex_unlock(&wifi_proof_lock);
    if (!eligible || ip==local || ip==gateway || !lan_onehop_due(&p->onehop,now)) return;
    if (s->check_second!=ctx->now_time_sec) { s->check_second=ctx->now_time_sec; s->checks=0; }
    if (s->checks>=2) return;
    for (unsigned j=0;j<s->count;j++) {
        const lan_net *net=&s->nets[j];
        if (net->ip!=local || net->mask<0xffff0000u ||
            lan_subnet_match(s,ip,net->index)!=net ||
            lan_subnet_match(s,gateway,net->index)!=net || !lan_android_source(net,ip)) continue;
        ++s->checks;
        uint64_t stamp=prepare_signed_ping(c,n,ctx);
        if (stamp && stamp!=n->ping_ts_usec && stamp!=p->refresh.stamp &&
            lan_onehop_send(c->udp_ipv4_sockets[idx],dst,local,net->index,ctx->node_frame_payload,
                GNB_PAYLOAD16_FRAME_SIZE(ctx->node_frame_payload))) {
            pthread_mutex_lock(&wifi_proof_lock);
            lan_onehop_sent(&p->onehop,local,gateway,ip,port,net->index,idx,stamp);
            pthread_mutex_unlock(&wifi_proof_lock);
            WIFI_TRACE(n,"onehop-sent");
        } else WIFI_TRACE(n,"onehop-send-failed");
        break;
    }
}

/* Reuse the signed wire format and the already selected socket. Never
 * replace ping_ts_usec, the native heartbeat deadline or an address. */
static void wifi_refresh_locked(gnb_core_t *c, gnb_node_t *n, lan_peer *p, uint64_t now, int moved) {
    node_worker_ctx_t *ctx=c->node_worker->ctx;
    struct sockaddr_in dst=n->udp_sockaddr4;
    unsigned idx=n->socket4_idx;
    uint32_t ip=ntohl(dst.sin_addr.s_addr);
    uint16_t port=ntohs(dst.sin_port);
    if (lan_session_at(p->session,ip,port,now,GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL)) return;
    if (idx<c->conf->udp4_socket_num && !c->conf->lite_mode && lan_allowed(c,n) &&
        (n->udp_addr_status&GNB_NODE_STATUS_IPV4_PONG) && n->addr4_ping_latency_usec &&
        lan_fresh(n->addr4_update_ts_sec,ctx->now_time_sec,GNB_NODE_UPDATE_INTERVAL_SEC) &&
        (moved ? gnb_wifi_port_due(&p->display,&p->refresh,ip,port,now)
               : gnb_wifi_due(&p->display,&p->refresh,ip,port,now))) {
        uint64_t stamp=prepare_signed_ping(c,n,ctx);
        size_t len=GNB_PAYLOAD16_FRAME_SIZE(ctx->node_frame_payload);
        if (stamp && stamp!=n->ping_ts_usec &&
            sendto(c->udp_ipv4_sockets[idx],ctx->node_frame_payload,len,0,
                   (struct sockaddr *)&dst,sizeof(dst))==(ssize_t)len) {
            p->refresh=(gnb_wifi_check){stamp,p->display.local,ip,port,idx};
            WIFI_TRACE(n,moved?"port-refresh-ping":"refresh-ping");
#ifdef GNB_WIFI_LABEL_DIAG
            unsigned tail=ntohl(n->tun_addr4.s_addr)&255;
            if (moved && ((tail>=181 && tail<=183) || tail==194))
                __android_log_print(ANDROID_LOG_INFO,"WifiProof","peer=%u stage=challenge udp=%u",
                                    tail,(unsigned)port);
#endif
        }
    }
}
static void wifi_refresh(gnb_core_t *c, gnb_node_t *n, lan_peer *p, uint64_t now) {
    gnb_path_lock(c->utc_policy);
    wifi_refresh_locked(c,n,p,now,0);
    gnb_path_unlock(c->utc_policy);
}
#endif

static int lan_probe_beacon(gnb_core_t *c, gnb_node_t *n, struct sockaddr_in dst) {
    node_worker_ctx_t *ctx=c->node_worker->ctx;
#ifdef GNB_IOS_BUILD
    if (!c->conf->safe_index || !c->probe) return 0;
#elif defined(__ANDROID__)
    if (!ctx->lan_beacon_seen) {
        ctx->lan_beacon_seen=1;
        __android_log_print(ANDROID_LOG_INFO,"GnbLan","verified Wi-Fi beacon pair");
    }
#endif
    /* Android and OpenWrt support native LAN discovery independently of
     * optional managed Probe. lan_allowed still enforces configured policy. */
    if (!c->conf->direct_forwarding || c->conf->lite_mode || !c->conf->udp4_socket_num ||
        (c->local_node->type & GNB_NODE_TYPE_SLIENCE)) return 0;
    gnb_path_lock(c->utc_policy);
    /* GNB can legitimately answer from another bound UDP port. Do not
     * keep challenging a live peer just because that port differs. */
    int current=n->udp_sockaddr4.sin_addr.s_addr==dst.sin_addr.s_addr &&
        (n->udp_addr_status&GNB_NODE_STATUS_IPV4_PONG) &&
        lan_fresh(n->addr4_update_ts_sec,ctx->now_time_sec,GNB_NODE_UPDATE_INTERVAL_SEC);
#ifdef GNB_LAN_SESSION
    if (current && ctx->lan) {
        lan_peer *p=&ctx->lan->peers[n-c->ctl_block->node_zone->node];
        if (lan_session_needs_ping(&p->session,ntohl(dst.sin_addr.s_addr))) current=0;
    }
#endif
    int result=current ? -1 : 0;
#ifdef GNB_OPENWRT_BUILD
    if (!current && lan_candidate_allowed(c,n,dst)) {
#else
    if (!current && lan_allowed(c,n)) {
#endif
        int sent=send_candidate_ping(c,ctx,n,dst);
        result=sent;
#ifdef __ANDROID__
        if (sent) __android_log_print(ANDROID_LOG_INFO,"GnbLan","signed beacon challenge");
#else
        (void)sent;
#endif
    }
    gnb_path_unlock(c->utc_policy);
    return result;
}
#endif

#endif

#if (defined(__ANDROID__) || defined(GNB_IOS_BUILD)) && !defined(GNB_NO_PROBE)
static int challenge_candidate(gnb_core_t *c, node_worker_ctx_t *ctx, uint64_t peer,
                                uint64_t ticket, struct sockaddr_in dst, int local) {
    gnb_node_t *node = GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map,peer);
    if (!node || ((node->type | c->local_node->type) & GNB_NODE_TYPE_SLIENCE) ||
        (node->node_relay_mode & GNB_NODE_RELAY_FORCE)) return 0;
    int charged=0;
    gnb_path_lock(c->utc_policy);
    if (gnb_utc_action(c,peer) == GNB_UTC_NATIVE &&
        (local ? gnb_ext_probe_charge_lan(c,peer,ticket) : gnb_ext_probe_charge_ping(c,peer,ticket))) {
        charged=1;
        int sent = send_candidate_ping(c,ctx,node,dst);
#ifdef __ANDROID__
        if (sent && local) {
            ctx->lan_next = ctx->now_time_sec + 5;
            ctx->lan_peer = peer;
            ctx->lan_dst = dst;
            ctx->lan_stamp = node->ping_ts_usec;
            ctx->lan_verified = 0;
        }
        if (sent) __android_log_print(ANDROID_LOG_INFO,"GnbLan","%s challenge peer=%u",
                                      local ? "wifi":"public",(unsigned)(peer%100000));
#else
        (void)sent;
#endif
    }
    gnb_path_unlock(c->utc_policy);
    return charged;
}

#ifdef __ANDROID__
static int try_local_hint(void *arg, uint64_t peer, struct in_addr addr) {
    node_worker_ctx_t *ctx=arg;
    gnb_core_t *c=ctx->gnb_core;
    gnb_node_t *n=GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map,peer);
    if (!n || gnb_utc_action(c,peer)!=GNB_UTC_NATIVE) return 0;
    uint64_t ticket=gnb_ext_probe_ticket(c,c->local_node->uuid64,peer);
    if (!ticket) { WIFI_TRACE(n,"hint-no-ticket"); return 0; }
    if (!wifi_target(&addr)) { WIFI_TRACE(n,"hint-off-link"); return 0; }
    struct sockaddr_in dst={.sin_family=AF_INET,.sin_port=htons(9016),.sin_addr=addr};
    int charged=challenge_candidate(c,ctx,peer,ticket,dst,1);
    WIFI_TRACE(n,charged?"hint-charged":"hint-deferred");
    return charged;
}

static void try_local_hints(gnb_core_t *c, node_worker_ctx_t *ctx) {
    char path[PATH_MAX];
    uint64_t self=c->local_node->uuid64;
    int len=snprintf(path,sizeof(path),"%s/../.lan-%llu",c->conf->conf_dir,(unsigned long long)self);
    if (len<0 || len>=(int)sizeof(path)) return;
    FILE *f=fopen(path,"r");
#ifdef GNB_WIFI_LABEL_DIAG
    static uint64_t last_report;
    if (!lan_fresh(last_report,ctx->now_time_sec,29)) {
        last_report=ctx->now_time_sec;
        wifi_stage(f?"hints-open":"hints-unavailable");
    }
#endif
    if (!f) return;
    lan_try_hints(f,self,time(NULL),try_local_hint,ctx);
    fclose(f);
}
#endif

static void try_candidate_ping(gnb_core_t *c, node_worker_ctx_t *ctx) {
#ifdef __ANDROID__
    /* Reconfirm only a matching signed LAN response after the 2.5s
     * index burst. Do not pin a route or suppress other candidates. */
    if (ctx->lan_stamp && ctx->now_time_usec - ctx->lan_stamp >= 3000000) {
        gnb_node_t *n = GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map,ctx->lan_peer);
        if (ctx->lan_verified && n && ctx->now_time_usec - ctx->lan_stamp < 5000000 &&
            wifi_target(&ctx->lan_dst.sin_addr)) {
            gnb_path_lock(c->utc_policy);
            if (gnb_utc_action(c,n->uuid64) == GNB_UTC_NATIVE &&
                send_candidate_ping(c,ctx,n,ctx->lan_dst))
                __android_log_print(ANDROID_LOG_INFO,"GnbLan","confirmed peer ping");
            gnb_path_unlock(c->utc_policy);
        }
        ctx->lan_stamp = 0;
    }
#endif
    if (!c->local_node || c->conf->lite_mode || !c->conf->safe_index ||
        !c->conf->udp4_socket_num || !c->probe) return;
#ifdef __ANDROID__
    if (!ctx->lan_stamp && ctx->now_time_sec >= ctx->lan_next)
        try_local_hints(c,ctx);
#endif
    struct sockaddr_in dst = { .sin_family = AF_INET };
    uint64_t ticket = 0;
    uint64_t peer = gnb_ext_probe_ping_candidate(c,&dst,&ticket);
    if (peer) challenge_candidate(c,ctx,peer,ticket,dst,0);
}
#endif

static void send_ping_frame(gnb_core_t *gnb_core, gnb_node_t *node) {
    int ret;
    gnb_worker_t *primary_worker = gnb_core->primary_worker;
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    char address_string2[GNB_IP6_PORT_STRING_SIZE];
    gnb_utc_action_t action = gnb_utc_action(gnb_core, node->uuid64);
    if (action == GNB_UTC_BLOCK) return;
    if (action == GNB_UTC_NATIVE) {
        /* Keep live paths and infrastructure heartbeats. A stale endpoint
         * alone must not restart discovery after its grant has expired. */
        if (!(node->type & (GNB_NODE_TYPE_IDX | GNB_NODE_TYPE_FWD | GNB_NODE_TYPE_RELAY)) &&
            /* STATIC aliases PONG in 1.7.0; require a measured round trip. */
            !((node->udp_addr_status & GNB_NODE_STATUS_IPV4_PONG) && node->addr4_ping_latency_usec > 0) &&
            !((node->udp_addr_status & GNB_NODE_STATUS_IPV6_PONG) && node->addr6_ping_latency_usec > 0) &&
            !gnb_utc_managed_peer(gnb_core->utc_policy, node->uuid64) &&
            !gnb_ext_probe_discovery(gnb_core, node->uuid64)) return;
        if (INADDR_ANY == node->udp_sockaddr4.sin_addr.s_addr &&
            !memcmp(&node->udp_sockaddr6.sin6_addr, &in6addr_any, sizeof(struct in6_addr))) return;
        if ((node->udp_addr_status & ~GNB_NODE_PROXY_FLAGS) == GNB_NODE_STATUS_UNREACHABL &&
            !(node->type & (GNB_NODE_TYPE_IDX | GNB_NODE_TYPE_FWD | GNB_NODE_TYPE_RELAY |
                            GNB_NODE_TYPE_STATIC_ADDR)) &&
            !gnb_utc_managed_peer(gnb_core->utc_policy, node->uuid64)) return;
    }
    uint64_t stamp = prepare_signed_ping(gnb_core, node, node_worker_ctx);
    //PING frame 尽可能 ipv4 和 ipv6 都发送
    gnb_send_to_node(gnb_core, node, node_worker_ctx->node_frame_payload, GNB_ADDR_TYPE_IPV6|GNB_ADDR_TYPE_IPV4);
    if (gnb_utc_action(gnb_core, node->uuid64) == GNB_UTC_BLOCK) return;
    //更新 node 的ping 时间戳
    node->ping_ts_sec  = node_worker_ctx->now_time_sec;
    node->ping_ts_usec = stamp;
    node->udp_addr_status &= ~GNB_NODE_PONG_SEEN;
    GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "ping src[%llu]->dst[%llu] %s %s ping_ts=%llu\n",
            gnb_core->local_node->uuid64, node->uuid64,
            gnb_sockaddr_in6_port_str(&node->udp_sockaddr6,address_string1,gnb_core->conf->addr_secure),
            gnb_sockaddr_in4_port_str(&node->udp_sockaddr4,address_string2,gnb_core->conf->addr_secure),
            (gnb_uint64_t)node->ping_ts_usec
    );
}

#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
/* sync_node records ping_ts_sec even when no address was available.
 * Do not defer the first real signed PING for a full heartbeat interval.
 * The ordinary partition is immutable after index worker init. */
static void confirm_new_ordinary(gnb_core_t *c) {
    if (!c->conf->safe_index || c->conf->lite_mode || !c->index_worker ||
        !c->local_node || (c->local_node->type & GNB_NODE_TYPE_SLIENCE)) return;
    index_worker_ctx_t *idx = c->index_worker->ctx;
    if (!idx || !idx->ordinary) return;
    for (size_t i=0;i<idx->peer_count;i++) {
        gnb_node_t *n = GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map,idx->peers[i]);
        if (!n || n->ping_ts_usec || (n->type & GNB_NODE_TYPE_SLIENCE) ||
            (n->node_relay_mode & GNB_NODE_RELAY_FORCE) ||
            !(n->udp_addr_status & (GNB_NODE_STATUS_IPV4_PONG|GNB_NODE_STATUS_IPV4_PING)) ||
            !n->udp_sockaddr4.sin_port || !n->udp_sockaddr4.sin_addr.s_addr) continue;
        gnb_path_lock(c->utc_policy);
        if (gnb_utc_action(c,n->uuid64) == GNB_UTC_NATIVE)
            send_ping_frame(c,n);
        gnb_path_unlock(c->utc_policy);
        if (n->ping_ts_usec) break;
    }
}
#endif

#ifdef GNB_LAN_SESSION
static void wifi_peer_event(gnb_core_t *c,lan_state *s,gnb_node_t *n,const unsigned char *attachment,uint64_t sent) {
    if (!s || c->conf->lite_mode) return;
    uint64_t since=lan_change(attachment,gnb_ntohll(sent),gnb_timestamp_usec());
    if (!since || !lan_allowed(c,n)) return;
    unsigned char site[16];
    int same=0;
    if (!memcmp(attachment+140,"NET1",4) && lan_site(s,n,sent,site))
        same=memcmp(site,attachment+144,16) ? -1 : 1;
    lan_peer *p=&s->peers[n-c->ctl_block->node_zone->node];
    pthread_mutex_lock(&LAN_SESSION_LOCK);
    lan_session_event(&p->session,since,gnb_ntohll(sent),same);
#ifdef __ANDROID__
    if (gnb_wifi_moved(&p->member,since)) {
        p->notice=(gnb_wifi_notice){0};
        p->display=(gnb_wifi_proof){0};
        p->hint=(lan_beacon_hint){0};
        p->onehop.peer=0;
        p->onehop.confirmed=0;
        p->verified_beacon=0;
        WIFI_TRACE(n,"peer-network-change");
    }
    if (same==1 && !s->network_changed && s->network_handle && s->wifi_gateway &&
        s->wifi_local==s->nets[0].ip && since==p->member.since &&
        gnb_ntohll(sent)>p->member.stamp) {
        if (!p->member.id) WIFI_TRACE(n,"signed-site-match");
        gnb_wifi_register(&p->member,n->uuid64,gnb_ntohll(sent));
    }
#endif
    pthread_mutex_unlock(&LAN_SESSION_LOCK);
}
#endif

static void handle_ping_frame(gnb_core_t *gnb_core, gnb_worker_in_data_t *node_worker_in_data) {
    if ( GNB_PAYLOAD16_DATA_SIZE(&node_worker_in_data->payload_st) < sizeof(node_ping_frame_t) ) {
        return;
    }
    gnb_worker_t *primary_worker = gnb_core->primary_worker;
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    node_ping_frame_t *node_ping_frame = (node_ping_frame_t *)&node_worker_in_data->payload_st.data;
    gnb_uuid_t src_uuid64 = gnb_ntohll(node_ping_frame->data.src_uuid64);
    gnb_uuid_t dst_uuid64 = gnb_ntohll(node_ping_frame->data.dst_uuid64);
    //收到ping frame，需要更新node的addr
    gnb_sockaddress_t *node_addr = &node_worker_in_data->node_addr_st;
    uint8_t addr_update = 0;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    if ( src_uuid64 == gnb_core->local_node->uuid64 ) {
        //目标节点和当前节点在同一个子网里，当前节点发 ping frame 经过路由的nat又转回给了当前节点
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_ping_frame local_node[%llu] src[%llu]=>dst[%llu]\n", gnb_core->local_node->uuid64, src_uuid64, dst_uuid64);
        return;
    }
    /* 设计定论：校验 dst_uuid64 == local_node->uuid64 防止跨节点重放；
     * 为兼容未部署 NTP 同步的嵌入式设备时钟偏差，有意不对 src_ts_usec 做严格单调或时间窗口拦截。 */
    if ( dst_uuid64 != gnb_core->local_node->uuid64 ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_ping_frame invalid dst local_node[%llu] src[%llu]=>dst[%llu]\n",
                 gnb_core->local_node->uuid64, src_uuid64, dst_uuid64);
        return;
    }
    gnb_node_t *src_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_uuid64);
    if ( NULL==src_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_ping_frame error node=%llu is miss\n", src_uuid64);
        return;
    }
    if (!gnb_utc_receive_sized(gnb_core, src_uuid64, &node_worker_in_data->node_addr_st, gnb_payload16_size(&node_worker_in_data->payload_st))) return;
    if ( src_node->type & GNB_NODE_TYPE_SLIENCE ) {
        return;
    }
    //本地节点如果有 GNB_NODE_TYPE_SLIENCE 属性 将只响应 带有 GNB_NODE_TYPE_FWD 属性的节点
    if ( (gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE) && !(src_node->type & GNB_NODE_TYPE_FWD) ) {
        return;
    }
    if ( 0 == gnb_core->conf->lite_mode && !ed25519_verify(node_ping_frame->src_sign, (const unsigned char *)&node_ping_frame->data, sizeof(struct ping_frame_data), src_node->public_key) ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_ping_frame error invalid signature src=%llu text[%.*s] %s\n", src_uuid64, 32,
                 node_ping_frame->data.text,
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
        );
        return;
    }
#ifdef GNB_LAN_SESSION
    if (node_worker_in_data->payload_st.sub_type==PAYLOAD_SUB_TYPE_PING)
        wifi_peer_event(gnb_core,node_worker_ctx->lan,src_node,node_ping_frame->data.attachment,
            node_ping_frame->data.src_ts_usec);
#endif
    /* A LAN hint may reach the native address update only after a local
     * bilateral proof. Ordinary PING, PONG and all forwarding stay native. */
    if (node_worker_in_data->payload_st.sub_type==PAYLOAD_SUB_TYPE_LAN_PING &&
        (node_addr->addr_type!=AF_INET || !lan_accept(gnb_core,node_worker_ctx->lan,src_node,
            &node_addr->addr.in,node_ping_frame,node_worker_ctx->now_time_sec))) return;
    uint64_t src_ts_usec = gnb_ntohll(node_ping_frame->data.src_ts_usec);
    int64_t latency_usec = node_worker_ctx->now_time_usec - src_ts_usec;
    if (gnb_utc_action(gnb_core, src_uuid64) == GNB_UTC_NATIVE && AF_INET6 == node_addr->addr_type) {
        if ( 0 != gnb_determine_subnet6_prefixlen96(node_addr->addr.in6.sin6_addr, gnb_core->local_node->tun_ipv6_addr ) ) {
            GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_ping_frame IPV6 Warning src[%llu]->dst[%llu] idx=%u %s\n",
                    src_node->uuid64, dst_uuid64,
                    node_worker_in_data->socket_idx,
                    gnb_in6_addr_str(&node_addr->addr.in6.sin6_addr,address_string1,gnb_core->conf->addr_secure)
            );
            return;
        }
        //只在发生改变的时候才更新
        if ( 0 != gnb_cmp_sockaddr_in6(&src_node->udp_sockaddr6, &node_addr->addr.in6) || node_worker_in_data->socket_idx != src_node->socket6_idx ) {
            src_node->udp_sockaddr6 = node_addr->addr.in6;
            src_node->socket6_idx   = node_worker_in_data->socket_idx;
            addr_update = 1;        
        }
        src_node->udp_addr_status |= GNB_NODE_STATUS_IPV6_PING;
        src_node->addr6_update_ts_sec = node_worker_ctx->now_time_sec;
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_ping_frame IPV6 src[%llu]->dst[%llu] idx=%u %s now=%llu src_ts=%llu up=%u different=%"PRId64"\n",
                src_node->uuid64, dst_uuid64,
                node_worker_in_data->socket_idx,
                gnb_sockaddr_in6_port_str(&src_node->udp_sockaddr6,address_string1,gnb_core->conf->addr_secure),
                (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)src_ts_usec, addr_update, latency_usec
        );
    }
    char address_string_buffer1[GNB_IP6_PORT_STRING_SIZE];
    //char address_string_buffer2[GNB_IP6_PORT_STRING_SIZE];

    if (gnb_utc_action(gnb_core, src_uuid64) == GNB_UTC_NATIVE && AF_INET == node_addr->addr_type) {
        if ( 0 != gnb_determine_subnet4(node_addr->addr.in.sin_addr,  gnb_core->local_node->tun_addr4, gnb_core->local_node->tun_netmask_addr4) ) {
            GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_ping_frame IPV4 Warning src[%llu]->dst[%llu] idx=%u %s\n",
                    src_node->uuid64, dst_uuid64,
                    node_worker_in_data->socket_idx,
                    gnb_in4_addr_str(&node_addr->addr.in.sin_addr,address_string_buffer1,gnb_core->conf->addr_secure)
            );
            return;
        }
        //只在发生改变的时候才更新
        if ( PAYLOAD_SUB_TYPE_PING == node_worker_in_data->payload_st.sub_type && (0 != gnb_cmp_sockaddr_in(&src_node->udp_sockaddr4, &node_addr->addr.in) || node_worker_in_data->socket_idx != src_node->socket4_idx) ) {
            src_node->udp_sockaddr4 = node_addr->addr.in;
            src_node->socket4_idx   = node_worker_in_data->socket_idx;
            addr_update = 1;
        }
        //处理来自 LAN 的 ping frame
        if ( PAYLOAD_SUB_TYPE_LAN_PING == node_worker_in_data->payload_st.sub_type ) {
            src_node->udp_sockaddr4 = node_addr->addr.in;
            //LAN ping 的端口存放在 attachment 中
            memcpy(&src_node->udp_sockaddr4.sin_port, node_ping_frame->data.attachment, sizeof(uint16_t));
            src_node->socket4_idx   = node_worker_in_data->socket_idx;
            addr_update = 1;
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_ping_frame IPV4 LAN src[%llu]->dst[%llu] idx=%u %s now=%llu src_ts=%llu up=%u different=%"PRId64"\n",
                    src_node->uuid64, dst_uuid64,
                    node_worker_in_data->socket_idx,
                    gnb_sockaddr_in4_port_str(&src_node->udp_sockaddr4,address_string1,gnb_core->conf->addr_secure),
                    (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)src_ts_usec, addr_update, latency_usec);
        }
        src_node->udp_addr_status |= GNB_NODE_STATUS_IPV4_PING;
        src_node->addr4_update_ts_sec = node_worker_ctx->now_time_sec;
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_ping_frame IPV4 src[%llu]->dst[%llu] idx=%u %s now=%llu src_ts=%llu up=%u different=%"PRId64"\n",
                src_node->uuid64, dst_uuid64,
                node_worker_in_data->socket_idx,
                gnb_sockaddr_in4_port_str(&src_node->udp_sockaddr4,address_string1,gnb_core->conf->addr_secure),
                (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)src_ts_usec, addr_update, latency_usec
        );
    }
    node_worker_ctx->node_frame_payload->sub_type = PAYLOAD_SUB_TYPE_PONG;
    gnb_payload16_set_data_len(node_worker_ctx->node_frame_payload, sizeof(node_pong_frame_t));
    node_pong_frame_t *node_pong_frame = (node_pong_frame_t *)node_worker_ctx->node_frame_payload->data;
    memset(node_pong_frame, 0, sizeof(node_pong_frame_t));
    node_pong_frame->data.src_uuid64 = gnb_htonll(gnb_core->local_node->uuid64);
    node_pong_frame->data.dst_uuid64 = gnb_htonll(src_node->uuid64);
    node_pong_frame->data.src_ts_usec = gnb_htonll(node_worker_ctx->now_time_usec);
    node_pong_frame->data.dst_ts_usec = node_ping_frame->data.src_ts_usec;
    //把本节点的 upd 端口 发送给对端，这个端口在节点连通的情况下用虚拟ip访问到
    gnb_payload16_t *payload_attachment = (gnb_payload16_t *)node_pong_frame->data.attachment;
    gnb_payload16_set_data_len(payload_attachment, sizeof(node_attachment_tun_sockaddress_t));
    payload_attachment->type = GNB_NODE_ATTACHMENT_TYPE_TUN_SOCKADDRESS;
    payload_attachment->sub_type = gnb_proxy_ingress_open() ? GNB_PROXY_INGRESS_OPEN : GNB_PROXY_INGRESS_CLOSED;
    node_attachment_tun_sockaddress_t *attachment_tun_sockaddress = (node_attachment_tun_sockaddress_t *)payload_attachment->data;
    memcpy(&attachment_tun_sockaddress->tun_addr4, &gnb_core->local_node->tun_addr4.s_addr, 4);
    attachment_tun_sockaddress->tun_sin_port4 = gnb_core->local_node->tun_sin_port4;
    if (node_worker_ctx->lan && lan_allowed(gnb_core,src_node))
        lan_tag(node_worker_ctx->lan,src_node,node_pong_frame->data.src_ts_usec,node_pong_frame->data.attachment);
    snprintf((char *)node_pong_frame->data.text,32,"%llu --PONG-> %llu",gnb_core->local_node->uuid64,src_node->uuid64);
    if ( 0 == gnb_core->conf->lite_mode ) {
        ed25519_sign(node_pong_frame->src_sign, (const unsigned char *)&node_pong_frame->data, sizeof(struct pong_frame_data), gnb_core->ed25519_public_key, gnb_core->ed25519_private_key);
    }
    unsigned char addr_type_bits;
    //根据源地址选择发送的类型
    if ( AF_INET == node_addr->addr_type ) {
        addr_type_bits = GNB_ADDR_TYPE_IPV4;
    }
    if ( AF_INET6 == node_addr->addr_type ) {
        addr_type_bits = GNB_ADDR_TYPE_IPV6;
    }
    gnb_send_to_node(gnb_core, src_node, node_worker_ctx->node_frame_payload, addr_type_bits);
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
    /* A single heartbeat may arrive on several bound ports. Schedule
     * one check after the receive queue settles, never pin the first. */
    if (addr_update && node_worker_ctx->lan && node_addr->addr_type==AF_INET &&
        node_worker_in_data->payload_st.sub_type==PAYLOAD_SUB_TYPE_PING) {
        lan_peer *p=&node_worker_ctx->lan->peers[src_node-gnb_core->ctl_block->node_zone->node];
        if (p->display.pong) {
            p->port_changed=gnb_timestamp_usec();
            node_worker_ctx->lan->ports_pending=1;
        }
    }
#endif
}

static void handle_pong_frame(gnb_core_t *gnb_core, gnb_worker_in_data_t *node_worker_in_data) {
    if ( GNB_PAYLOAD16_DATA_SIZE(&node_worker_in_data->payload_st) < sizeof(node_pong_frame_t) ) {
        return;
    }
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    node_pong_frame_t *node_pong_frame = (node_pong_frame_t *)&node_worker_in_data->payload_st.data;
    gnb_uuid_t src_uuid64 = gnb_ntohll(node_pong_frame->data.src_uuid64);
    gnb_uuid_t dst_uuid64 = gnb_ntohll(node_pong_frame->data.dst_uuid64);
    uint64_t dst_ts_usec = gnb_ntohll(node_pong_frame->data.dst_ts_usec);
    //收到pong frame，需要更新node的addr
    gnb_sockaddress_t *node_addr = &node_worker_in_data->node_addr_st;
    gnb_address_t address_st;
    gnb_address_list_t *address_list3;
    uint8_t addr_update = 0;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    if ( dst_uuid64 != gnb_core->local_node->uuid64 ) {
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_pong_frame dst_uuid64[%llu] != local_node[%llu] addr_type=%d\n", dst_uuid64, gnb_core->local_node->uuid64, node_worker_in_data->node_addr_st.addr_type);
        return;
    }
    gnb_node_t *src_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_uuid64);
    if ( NULL==src_node ) {
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_pong_frame error node=%llu is miss\n", src_uuid64);
        return;
    }
    if (!gnb_utc_receive_sized(gnb_core, src_uuid64, &node_worker_in_data->node_addr_st, gnb_payload16_size(&node_worker_in_data->payload_st))) return;
    if ( src_node->type & GNB_NODE_TYPE_SLIENCE ) {
        return;
    }
    //本地节点如果有 GNB_NODE_TYPE_SLIENCE 属性 将只响应 带有 GNB_NODE_TYPE_FWD 属性的节点
    if ( (gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE) && !(src_node->type & GNB_NODE_TYPE_FWD) ) {
        return;
    }
    if ( 0 == gnb_core->conf->lite_mode && !ed25519_verify(node_pong_frame->src_sign, (const unsigned char *)&node_pong_frame->data, sizeof(struct pong_frame_data), src_node->public_key) ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_pong_frame error node=%llu invalid signature text[%.*s] %s\n", src_uuid64, 32,
                 node_pong_frame->data.text,
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
        );
        return;
    }
    gnb_utc_action_t action = gnb_utc_action(gnb_core, src_uuid64);
    if (action == GNB_UTC_BLOCK) return;
#ifdef GNB_LAN_SESSION
    if (node_worker_in_data->payload_st.sub_type==PAYLOAD_SUB_TYPE_PONG)
        wifi_peer_event(gnb_core,node_worker_ctx->lan,src_node,node_pong_frame->data.attachment,
            node_pong_frame->data.src_ts_usec);
#endif
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
    /* Only consume our own signed evidence replies. They do not feed the
     * ordinary endpoint, RTT, or reachability updates below. */
    if (node_worker_ctx->lan && dst_ts_usec &&
        node_worker_in_data->payload_st.sub_type==PAYLOAD_SUB_TYPE_PONG) {
        lan_peer *p=&node_worker_ctx->lan->peers[src_node-gnb_core->ctl_block->node_zone->node];
        if (lan_onehop_ours(&p->onehop,dst_ts_usec)) {
            lan_state *s=node_worker_ctx->lan;
            uint64_t rx=node_worker_in_data->received_usec;
            if (rx && s->fd>=0 && !gnb_core->conf->lite_mode && action==GNB_UTC_NATIVE &&
                lan_allowed(gnb_core,src_node) && node_addr->addr_type==AF_INET &&
                src_node->socket4_idx==node_worker_in_data->socket_idx &&
                !gnb_cmp_sockaddr_in(&src_node->udp_sockaddr4,&node_addr->addr.in)) {
                uint32_t ip=ntohl(node_addr->addr.in.sin_addr.s_addr);
                const lan_net *net=lan_subnet_match(s,ip,p->onehop.index);
                uint64_t now=gnb_timestamp_usec();
                pthread_mutex_lock(&wifi_proof_lock);
                int ok=net && net->ip==s->wifi_local && now>=s->wifi_observed &&
                    now-s->wifi_observed<=15000000 && now>=rx && now-rx<2000000 &&
                    lan_onehop_reply(&p->onehop,s->wifi_local,s->wifi_gateway,ip,
                        ntohs(node_addr->addr.in.sin_port),net->index,node_worker_in_data->socket_idx,
                        dst_ts_usec,rx);
                if (ok && !s->network_changed && !p->session.match) {
                    uint64_t sent=gnb_ntohll(node_pong_frame->data.src_ts_usec);
                    gnb_wifi_register(&p->member,src_node->uuid64,sent);
                    /* The TTL-one challenge reached this exact selected socket.
                     * Only the authenticated reply can bind it to the session. */
                    if (!p->session.registered && sent && (sent>rx?sent-rx:rx-sent)<=5000000) {
                        lan_session_register(&p->session,sent,ip,p->onehop.port,0,0);
                        lan_session_pong(&p->session,sent,dst_ts_usec,rx,net->ip,ip,p->onehop.port,
                            GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL);
                    }
                }
                pthread_mutex_unlock(&wifi_proof_lock);
                if (ok) WIFI_TRACE(src_node,"onehop-verified");
            }
            return;
        }
        if (dst_ts_usec==p->refresh.stamp && dst_ts_usec!=src_node->ping_ts_usec) {
            uint64_t rx=node_worker_in_data->received_usec;
            if (!rx) rx=node_worker_ctx->now_time_usec;
            if (!gnb_core->conf->lite_mode && action==GNB_UTC_NATIVE &&
                lan_allowed(gnb_core,src_node) && node_addr->addr_type==AF_INET &&
                src_node->socket4_idx==node_worker_in_data->socket_idx &&
                !gnb_cmp_sockaddr_in(&src_node->udp_sockaddr4,&node_addr->addr.in) &&
                gnb_wifi_accept(&p->display,&p->refresh,dst_ts_usec,rx,
                    ntohl(node_addr->addr.in.sin_addr.s_addr),ntohs(node_addr->addr.in.sin_port),
                    node_worker_in_data->socket_idx)) {
                pthread_mutex_lock(&wifi_proof_lock);
                gnb_wifi_pong(&p->display,p->refresh.peer,p->refresh.port,rx);
                lan_session_pong(&p->session,gnb_ntohll(node_pong_frame->data.src_ts_usec),
                    dst_ts_usec,rx,p->refresh.local,p->refresh.peer,p->refresh.port,
                    GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL);
                pthread_mutex_unlock(&wifi_proof_lock);
                WIFI_TRACE(src_node,"refresh-pong");
            }
            return;
        }
    }
#endif
    uint64_t previous_rx = src_node->addr4_update_ts_sec > src_node->addr6_update_ts_sec ?
                           src_node->addr4_update_ts_sec : src_node->addr6_update_ts_sec;
    /* A PONG2 echoes the sender's own clock, not our outstanding PING.
     * On managed paths only our current challenge can establish reachability. */
    if (gnb_utc_managed_peer(gnb_core->utc_policy, src_uuid64) &&
        (node_worker_in_data->payload_st.sub_type != PAYLOAD_SUB_TYPE_PONG ||
         !src_node->ping_ts_usec || dst_ts_usec != src_node->ping_ts_usec ||
         dst_ts_usec > node_worker_ctx->now_time_usec)) return;
#if defined(__ANDROID__) && !defined(GNB_NO_PROBE)
    if (action == GNB_UTC_NATIVE && node_worker_ctx->lan_stamp &&
        node_worker_in_data->payload_st.sub_type == PAYLOAD_SUB_TYPE_PONG &&
        src_uuid64 == node_worker_ctx->lan_peer && dst_ts_usec == node_worker_ctx->lan_stamp &&
        node_worker_ctx->now_time_usec - dst_ts_usec < 2000000 &&
        node_addr->addr_type == AF_INET && node_worker_in_data->socket_idx == 0 &&
        !node_worker_ctx->lan_verified &&
        !gnb_cmp_sockaddr_in(&node_worker_ctx->lan_dst,&node_addr->addr.in) &&
        wifi_target(&node_addr->addr.in.sin_addr)) {
        node_worker_ctx->lan_dst = node_addr->addr.in;
        node_worker_ctx->lan_verified = 1;
        __android_log_print(ANDROID_LOG_INFO,"GnbLan","matched signed pong");
    }
#endif
    /* Queue residence is local scheduling delay, not network RTT. */
    uint64_t arrival = node_worker_in_data->received_usec;
    if (!arrival) arrival = node_worker_ctx->now_time_usec;
    address_st.latency_usec = arrival > dst_ts_usec ? arrival - dst_ts_usec : 1;
    if (AF_INET6 == node_addr->addr_type) {
        if (action == GNB_UTC_NATIVE) {
            if ( 0 != gnb_determine_subnet6_prefixlen96(node_addr->addr.in6.sin6_addr, gnb_core->local_node->tun_ipv6_addr ) ) {
                GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_pong_frame IPV6 Warning src[%llu]->dst[%llu] idx=%u %s\n",
                        src_node->uuid64, dst_uuid64,
                        node_worker_in_data->socket_idx,
                        gnb_in6_addr_str(&node_addr->addr.in6.sin6_addr, address_string1, gnb_core->conf->addr_secure)
                );
                return;
            }
            gnb_address6_set(&address_st, &node_addr->addr.in6);
            address_st.ts_sec = node_worker_ctx->now_time_sec;
            address_list3 = (gnb_address_list_t *)src_node->available_address6_list3_block;
            gnb_address_list3_fifo(address_list3, &address_st);
            //只在发生改变的时候才更新
            if ( 0 != gnb_cmp_sockaddr_in6(&src_node->udp_sockaddr6, &node_addr->addr.in6) || node_worker_in_data->socket_idx != src_node->socket6_idx ) {
                src_node->udp_sockaddr6 = node_addr->addr.in6;
                src_node->socket6_idx   = node_worker_in_data->socket_idx;
                addr_update = 1;
            }
        }
        src_node->udp_addr_status |= GNB_NODE_STATUS_IPV6_PONG;
        src_node->addr6_update_ts_sec = node_worker_ctx->now_time_sec;
        if (dst_ts_usec && dst_ts_usec == src_node->ping_ts_usec && arrival >= dst_ts_usec &&
            node_worker_in_data->payload_st.sub_type == PAYLOAD_SUB_TYPE_PONG) {
            src_node->addr6_ping_latency_usec = address_st.latency_usec;
            if ( 0 == src_node->addr6_ping_latency_usec ) {
                GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "addr6_ping_latency_usec==0 now=%llu dst_ts=%llu\n", (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)dst_ts_usec);
            }
        }
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_pong_frame IPV6 src[%llu]->dst[%llu] idx=%u %s now=%llu dst_ts=%llu up=%u latency=%"PRId64"\n",
                src_node->uuid64, dst_uuid64,
                node_worker_in_data->socket_idx,
                gnb_sockaddr_in6_port_str(&src_node->udp_sockaddr6,address_string1,gnb_core->conf->addr_secure),
                (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)dst_ts_usec, addr_update, src_node->addr6_ping_latency_usec
        );
    }

    if (AF_INET == node_addr->addr_type) {
        if (action == GNB_UTC_NATIVE) {
            if ( 0 != gnb_determine_subnet4(node_addr->addr.in.sin_addr,  gnb_core->local_node->tun_addr4, gnb_core->local_node->tun_netmask_addr4) ) {
                GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_pong_frame IPV4 Warning src[%llu]->dst[%llu] idx=%u %s\n",
                        src_node->uuid64, dst_uuid64,
                        node_worker_in_data->socket_idx,
                        gnb_in4_addr_str(&node_addr->addr.in.sin_addr,address_string1,gnb_core->conf->addr_secure)
                );
                return;
            }
            gnb_address4_set(&address_st, &node_addr->addr.in);
            address_st.ts_sec = node_worker_ctx->now_time_sec;
            address_list3 = (gnb_address_list_t *)src_node->available_address4_list3_block;
            gnb_address_list3_fifo(address_list3, &address_st);
            //只在发生改变的时候才更新
            if ( 0 != gnb_cmp_sockaddr_in(&src_node->udp_sockaddr4, &node_addr->addr.in) || node_worker_in_data->socket_idx != src_node->socket4_idx ) {
                src_node->udp_sockaddr4 = node_addr->addr.in;
                src_node->socket4_idx   = node_worker_in_data->socket_idx;
                addr_update = 1;
            }
        }
        src_node->udp_addr_status |= GNB_NODE_STATUS_IPV4_PONG;
        src_node->addr4_update_ts_sec = node_worker_ctx->now_time_sec;
        if (dst_ts_usec && dst_ts_usec == src_node->ping_ts_usec && arrival >= dst_ts_usec &&
            node_worker_in_data->payload_st.sub_type == PAYLOAD_SUB_TYPE_PONG) {
#ifdef GNB_LAN_SESSION
            lan_state *ls=node_worker_ctx->lan;
            uint32_t ip=ntohl(node_addr->addr.in.sin_addr.s_addr);
            if (ls && ls->count==1 && !gnb_core->conf->lite_mode && lan_allowed(gnb_core,src_node) &&
#if defined(__APPLE__) && defined(GNB_IOS_BUILD)
                lan_session_endpoint(ls->peers[src_node-gnb_core->ctl_block->node_zone->node].session,ip,ls->router) &&
#endif
                dst_ts_usec>=ls->network_since && lan_subnet_match(ls,ip,ls->nets[0].index) &&
                !gnb_cmp_sockaddr_in(&src_node->udp_sockaddr4,&node_addr->addr.in)) {
                lan_peer *lp=&ls->peers[src_node-gnb_core->ctl_block->node_zone->node];
                pthread_mutex_lock(&LAN_SESSION_LOCK);
                lan_session_pong(&lp->session,gnb_ntohll(node_pong_frame->data.src_ts_usec),
                    dst_ts_usec,arrival,ls->nets[0].ip,ip,ntohs(node_addr->addr.in.sin_port),
                    GNB_NODE_UPDATE_INTERVAL_SEC*1000000ULL);
                pthread_mutex_unlock(&LAN_SESSION_LOCK);
            }
#endif
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
            if (action==GNB_UTC_NATIVE && !gnb_core->conf->lite_mode && node_worker_ctx->lan &&
                arrival-dst_ts_usec<2000000) {
                size_t i=src_node-gnb_core->ctl_block->node_zone->node;
                pthread_mutex_lock(&wifi_proof_lock);
                WIFI_TRACE(src_node,node_worker_ctx->lan->peers[i].display.peer==ntohl(node_addr->addr.in.sin_addr.s_addr)
                    ? "pong-matched" : "pong-without-matching-beacon");
                gnb_wifi_pong(&node_worker_ctx->lan->peers[i].display,
                    ntohl(node_addr->addr.in.sin_addr.s_addr),ntohs(node_addr->addr.in.sin_port),arrival);
                pthread_mutex_unlock(&wifi_proof_lock);
            }
#endif
            src_node->addr4_ping_latency_usec = address_st.latency_usec;
            if ( 0 == src_node->addr4_ping_latency_usec ) {
                GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "addr4_ping_latency_usec=0 now=%llu dst_ts=%llu\n", (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)dst_ts_usec);
            }
        }
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_pong_frame IPV4 src[%llu]->dst[%llu] idx=%u %s now=%llu dst_ts=%llu up=%u latency=%"PRId64"\n",
                src_node->uuid64, dst_uuid64,
                node_worker_in_data->socket_idx,
                gnb_sockaddr_in4_port_str(&src_node->udp_sockaddr4,address_string1,gnb_core->conf->addr_secure),
                (gnb_uint64_t)node_worker_ctx->now_time_usec, (gnb_uint64_t)dst_ts_usec, addr_update, src_node->addr4_ping_latency_usec
        );
    }

    if (action == GNB_UTC_NATIVE && !gnb_core->conf->lite_mode &&
        node_worker_in_data->payload_st.sub_type == PAYLOAD_SUB_TYPE_PONG &&
        dst_ts_usec && dst_ts_usec == src_node->ping_ts_usec &&
        dst_ts_usec <= node_worker_ctx->now_time_usec)
        gnb_ext_probe_pong(gnb_core, src_node, dst_ts_usec);
    //处理附件
    gnb_payload16_t *payload_attachment = (gnb_payload16_t *)node_pong_frame->data.attachment;
    node_attachment_tun_sockaddress_t *attachment_tun_sockaddress;
    if ( GNB_NODE_ATTACHMENT_TYPE_TUN_SOCKADDRESS == payload_attachment->type ) {
        if (node_worker_in_data->payload_st.sub_type == PAYLOAD_SUB_TYPE_PONG &&
            src_node->ping_ts_usec && dst_ts_usec == src_node->ping_ts_usec &&
            !(src_node->udp_addr_status & GNB_NODE_PONG_SEEN)) {
            unsigned int flags = 0;
            if (payload_attachment->sub_type == GNB_PROXY_INGRESS_OPEN)
                flags = GNB_NODE_INGRESS_KNOWN;
            else if (payload_attachment->sub_type == GNB_PROXY_INGRESS_CLOSED)
                flags = GNB_NODE_INGRESS_MASK;
            /* Count one response per challenge, even on dual stack. A recovered
             * peer yields to stable alternatives for one heartbeat. */
            if (!(flags & GNB_NODE_INGRESS_CLOSED) &&
                (GNB_NODE_PROXY_STALE(src_node->udp_addr_status) ||
                 (src_node->udp_addr_status & GNB_NODE_INGRESS_CLOSED) ||
                 (previous_rx && previous_rx + GNB_PROXY_PONG_TTL_SEC < node_worker_ctx->now_time_sec)))
                flags |= GNB_NODE_RECOVERING;
            src_node->udp_addr_status = (src_node->udp_addr_status & ~GNB_NODE_PROXY_FLAGS) | flags | GNB_NODE_PONG_SEEN;
        }
        attachment_tun_sockaddress = (node_attachment_tun_sockaddress_t *)payload_attachment->data;
        if ( src_node->tun_sin_port4 != attachment_tun_sockaddress->tun_sin_port4 ) {
            src_node->tun_sin_port4 = attachment_tun_sockaddress->tun_sin_port4;
        }
    }
    if ( PAYLOAD_SUB_TYPE_PONG2 == node_worker_in_data->payload_st.sub_type ) {
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_NODE_WORKER, "handle_pong2_frame  src[%llu]->dst[%llu] idx=%u\n",
                src_node->uuid64, dst_uuid64,
                node_worker_in_data->socket_idx
        );
        return;
    }
    node_worker_ctx->node_frame_payload->sub_type = PAYLOAD_SUB_TYPE_PONG2;
    gnb_payload16_set_data_len(node_worker_ctx->node_frame_payload, sizeof(node_pong_frame_t));
    node_pong_frame_t *node_pong2_frame = (node_pong_frame_t *)node_worker_ctx->node_frame_payload->data;
    memset(node_pong2_frame,0,sizeof(node_pong_frame_t));
    node_pong2_frame->data.src_uuid64 = gnb_htonll(gnb_core->local_node->uuid64);
    node_pong2_frame->data.dst_uuid64 = gnb_htonll(src_node->uuid64);
    node_pong2_frame->data.src_ts_usec = gnb_htonll(node_worker_ctx->now_time_usec);
    node_pong2_frame->data.dst_ts_usec = node_pong2_frame->data.src_ts_usec;

    gnb_payload16_t *payload_attachment2 = (gnb_payload16_t *)node_pong2_frame->data.attachment;
    gnb_payload16_set_data_len(payload_attachment2, 0);
    payload_attachment2->type = GNB_NODE_ATTACHMENT_TYPE_TUN_EMPTY;
    snprintf((char *)node_pong2_frame->data.text,32,"%llu --PONG2-> %llu", gnb_core->local_node->uuid64, src_node->uuid64);
    if ( 0 == gnb_core->conf->lite_mode ) {
        ed25519_sign(node_pong2_frame->src_sign, (const unsigned char *)&node_pong2_frame->data, sizeof(struct pong_frame_data), gnb_core->ed25519_public_key, gnb_core->ed25519_private_key);
    }
    unsigned char addr_type_bits;
    //根据源地址选择发送的类型
    if ( AF_INET == node_addr->addr_type ) {
        addr_type_bits = GNB_ADDR_TYPE_IPV4;
    }
    if ( AF_INET6 == node_addr->addr_type ) {
        addr_type_bits = GNB_ADDR_TYPE_IPV6;
    }
    gnb_send_to_node(gnb_core, src_node, node_worker_ctx->node_frame_payload, addr_type_bits);
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
    if (action==GNB_UTC_NATIVE && node_addr->addr_type==AF_INET &&
        dst_ts_usec && dst_ts_usec==src_node->ping_ts_usec && arrival>=dst_ts_usec &&
        arrival-dst_ts_usec<2000000 && src_node->addr4_ping_latency_usec &&
        (src_node->udp_addr_status&GNB_NODE_STATUS_IPV4_PONG))
        wifi_check_local(gnb_core,node_worker_ctx,src_node);
#endif
}

/* Only configured exits get fast challenges. Incoming PING and PONG2 do
 * not acknowledge them. Three consecutive misses expire the proxy path
 * without changing the peer's general online or management status. */
static void probe_exits(node_worker_ctx_t *ctx) {
    gnb_core_t *core = ctx->gnb_core;
    gnb_uuid_t ids[GNB_PROXY_PROBE_CAP];
    int count = gnb_proxy_probe_ids(ids);
    for (int i = 0; i < count; ++i) {
        gnb_node_t *node = GNB_HASH32_UINT64_GET_PTR(core->uuid_node_map, ids[i]);
        if (!node || node == core->local_node || (node->type & GNB_NODE_TYPE_SLIENCE) ||
            ((core->local_node->type & GNB_NODE_TYPE_SLIENCE) && !(node->type & GNB_NODE_TYPE_FWD)))
            continue;
        if (ctx->now_time_sec - node->ping_ts_sec < GNB_PROXY_PROBE_INTERVAL) continue;
        gnb_path_lock(core->utc_policy);
        unsigned int status = node->udp_addr_status;
        if ((status & GNB_NODE_PROBING) && !(status & GNB_NODE_PONG_SEEN) &&
            !GNB_NODE_PROXY_STALE(status))
            node->udp_addr_status += GNB_NODE_MISS_STEP;
        node->udp_addr_status |= GNB_NODE_PROBING;
        send_ping_frame(core, node);
        gnb_path_unlock(core->utc_policy);
    }
}

static void sync_node(gnb_worker_t *gnb_node_worker) {
    node_worker_ctx_t *node_worker_ctx = gnb_node_worker->ctx;
    gnb_core_t *gnb_core = node_worker_ctx->gnb_core;
	gnb_uint64_t num = gnb_core->ctl_block->node_zone->node_num;
    if ( 0 == num ) {
        return;
    }
	gnb_uint64_t i;
    gnb_node_t *node;
    for ( i=0; i<num; i++ ) {
        node = &gnb_core->ctl_block->node_zone->node[i];
        if ( gnb_core->local_node->uuid64 == node->uuid64 ) {
            continue;
        }
        if ( node->type & GNB_NODE_TYPE_SLIENCE ) {
            continue;
        }
        //如果本地节点带有 GNB_NODE_TYPE_SLIENCE 属性 将只请求带有 GNB_NODE_TYPE_FWD 属性的节点的地址
        if ( (gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE) && !(node->type & GNB_NODE_TYPE_FWD) ) {
            continue;
        }
        gnb_path_lock(gnb_core->utc_policy);
        gnb_utc_action_t action = gnb_utc_action(gnb_core, node->uuid64);
        if (action == GNB_UTC_BLOCK) {
            gnb_path_unlock(gnb_core->utc_policy);
            continue;
        }
        if (action == GNB_UTC_NATIVE && INADDR_ANY == node->udp_sockaddr4.sin_addr.s_addr &&
            !memcmp(&node->udp_sockaddr6.sin6_addr, &in6addr_any, sizeof(struct in6_addr)) &&
            gnb_core->index_address_ring.address_list->num > 0) {
            if (node_worker_ctx->now_time_sec - node->ping_ts_sec >= GNB_NODE_PING_INTERVAL_SEC) {
                node->udp_addr_status = GNB_NODE_STATUS_UNREACHABL;
                node->ping_ts_sec = node_worker_ctx->now_time_sec;
            }
            gnb_path_unlock(gnb_core->utc_policy);
            continue;
        }
        /* The other end may start later. Retry on the next sync until a
         * challenge succeeds, then resume the normal heartbeat interval. */
        uint64_t interval = GNB_NODE_PING_INTERVAL_SEC;
        /* A normal 37 s heartbeat is quantized by the sync loop. Two
         * intervals can exceed the 75 s expiry. Retry a missed heartbeat
         * on the next sync while the last measured path is still live.
         * After expiry, the persistent static flag permits normal probes. */
        if (action == GNB_UTC_NATIVE && (node->type & GNB_NODE_TYPE_STATIC_ADDR) &&
            !(node->type & (GNB_NODE_TYPE_IDX | GNB_NODE_TYPE_FWD | GNB_NODE_TYPE_RELAY)) &&
            !(node->node_relay_mode & GNB_NODE_RELAY_FORCE) &&
            ((node->udp_addr_status & GNB_NODE_STATUS_IPV4_PONG) ||
             (node->udp_addr_status & GNB_NODE_STATUS_IPV6_PONG)) &&
            (node->addr4_update_ts_sec || node->addr6_update_ts_sec) &&
            node->ping_ts_sec > node->addr4_update_ts_sec &&
            node->ping_ts_sec > node->addr6_update_ts_sec)
            interval = GNB_NODE_SYNC_INTERVAL_TIME_SEC;
        if (!(node->udp_addr_status & (GNB_NODE_STATUS_IPV4_PONG | GNB_NODE_STATUS_IPV6_PONG)) &&
            gnb_utc_managed_peer(gnb_core->utc_policy, node->uuid64))
            interval = GNB_NODE_SYNC_INTERVAL_TIME_SEC;
        /* A peer may have answered normally before its own grant arrived.
         * DETECT/PONG2 alone does not measure our outbound RTT. */
        if (action == GNB_UTC_NATIVE && !gnb_core->conf->lite_mode &&
            !(node->node_relay_mode & GNB_NODE_RELAY_FORCE) &&
            !node->addr4_ping_latency_usec && !node->addr6_ping_latency_usec &&
            gnb_ext_probe_ticket(gnb_core, gnb_core->local_node->uuid64, node->uuid64))
            interval = GNB_NODE_SYNC_INTERVAL_TIME_SEC;
        if (node_worker_ctx->now_time_sec - node->ping_ts_sec >= interval)
            send_ping_frame(gnb_core, node);
#ifdef GNB_LAN_SESSION
        int had_path=node->udp_addr_status&(GNB_NODE_STATUS_IPV4_PONG|GNB_NODE_STATUS_IPV6_PONG);
#endif
        if ( (node_worker_ctx->now_time_sec - node->addr4_update_ts_sec) > GNB_NODE_UPDATE_INTERVAL_SEC ) {
            //节点状态超时，且不是idx node, 可能目标node已经下线或者更换了ip
            //IPV4 需要向 idx node 发送 PAYLOAD_SUB_TYPE_ADDR_QUERY
            if ( !(node->type & GNB_NODE_TYPE_IDX) ) {
                node->udp_addr_status &= ~(GNB_NODE_STATUS_IPV4_PONG | GNB_NODE_STATUS_IPV4_PING);
            }

        }
        if ( (node_worker_ctx->now_time_sec - node->addr6_update_ts_sec) > GNB_NODE_UPDATE_INTERVAL_SEC ) {
            //节点状态超时，且不是idx node, 可能目标node已经下线或者更换了ip
            if ( !(node->type & GNB_NODE_TYPE_IDX) ) {
                node->udp_addr_status &= ~(GNB_NODE_STATUS_IPV6_PONG | GNB_NODE_STATUS_IPV6_PING);
            }
        }
#ifdef GNB_LAN_SESSION
        if (had_path && node_worker_ctx->lan &&
            !(node->udp_addr_status&(GNB_NODE_STATUS_IPV4_PONG|GNB_NODE_STATUS_IPV6_PONG))) {
            lan_peer *p=&node_worker_ctx->lan->peers[node-gnb_core->ctl_block->node_zone->node];
            pthread_mutex_lock(&LAN_SESSION_LOCK);
            p->session=(lan_session){.since=p->session.since,.sent=p->session.sent,
                .challenge=p->session.challenge};
#ifdef __ANDROID__
            p->display=(gnb_wifi_proof){0};
            p->member.id=0;
            p->member.linked=0;
            p->onehop.peer=0;
            p->onehop.confirmed=0;
#endif
            pthread_mutex_unlock(&LAN_SESSION_LOCK);
        }
#endif
        gnb_path_unlock(gnb_core->utc_policy);
        if (  GNB_UNIFIED_FORWARDING_OFF != gnb_core->conf->unified_forwarding && (node_worker_ctx->now_time_sec - node->last_notify_uf_nodes_ts_sec) >= GNB_UF_NODES_NOTIFY_INTERVAL_SEC ) {
            if ( !( (GNB_NODE_STATUS_IPV6_PONG | GNB_NODE_STATUS_IPV4_PONG) & node->udp_addr_status ) ) {
                continue;
            }
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "unifield_forwarding_notify nodeid=%llu\n", node->uuid64);
            unifield_forwarding_notify(gnb_core, node);
            node->last_notify_uf_nodes_ts_sec = node_worker_ctx->now_time_sec;
        }
    }
}

static void handle_node_frame(gnb_core_t *gnb_core, gnb_worker_in_data_t *node_worker_in_data) {
    gnb_payload16_t *payload = &node_worker_in_data->payload_st;
    if ( GNB_PAYLOAD_TYPE_NODE != payload->type ) {
        GNB_LOG2(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "handle_node_frame GNB_PAYLOAD_TYPE_NODE != payload->type[%x]\n", payload->type);
        return;
    }
    switch ( payload->sub_type ) {
        case PAYLOAD_SUB_TYPE_PING:
        case PAYLOAD_SUB_TYPE_LAN_PING:
            handle_ping_frame(gnb_core, node_worker_in_data);
            break;
        case PAYLOAD_SUB_TYPE_PONG  :
        case PAYLOAD_SUB_TYPE_PONG2 :
            handle_pong_frame(gnb_core, node_worker_in_data);
            break;
        case PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY:
            handle_uf_node_notify_frame(gnb_core, node_worker_in_data);
            break;
        default:
            break;
    }
    return;
}

static void handle_recv_queue(gnb_core_t *gnb_core) {
    int i;
    node_worker_ctx_t *node_worker_ctx = gnb_core->node_worker->ctx;
    gnb_worker_queue_data_t *receive_queue_data;
    int ret;
    for ( i=0; i<1024; i++ ) {
        receive_queue_data = gnb_ring_buffer_fixed_pop( gnb_core->node_worker->ring_buffer_in );
        if ( NULL == receive_queue_data) {
            break;
        }
        gnb_path_lock(gnb_core->utc_policy);
        handle_node_frame(gnb_core, &receive_queue_data->data.node_in);
        gnb_path_unlock(gnb_core->utc_policy);
        gnb_ring_buffer_fixed_pop_submit( gnb_core->node_worker->ring_buffer_in );
    }
}

static void* thread_worker_func( void *data ) {
    gnb_worker_t *gnb_node_worker = (gnb_worker_t *)data;
    node_worker_ctx_t *node_worker_ctx = gnb_node_worker->ctx;
    gnb_core_t *gnb_core = node_worker_ctx->gnb_core;
    gnb_node_worker->thread_worker_flag     = 1;
    gnb_node_worker->thread_worker_run_flag = 1;
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
    uint64_t last_local_check = 0;
#endif
    gnb_worker_wait_primary_worker_started(gnb_core);
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "start %s success!\n", gnb_node_worker->name);
    do {
        gnb_worker_sync_time(&node_worker_ctx->now_time_sec, &node_worker_ctx->now_time_usec);
        update_node_crypto_key(gnb_core, node_worker_ctx->now_time_sec);
        lan_tick(gnb_core,node_worker_ctx->lan,node_worker_ctx->now_time_sec);
        handle_recv_queue(gnb_core);
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
        lan_state *lan=node_worker_ctx->lan;
        if (lan && lan->ports_pending) {
            uint64_t now=gnb_timestamp_usec();
            lan->ports_pending=0;
            for (size_t i=0;i<gnb_core->ctl_block->node_zone->node_num;i++) {
                lan_peer *p=&lan->peers[i];
                if (gnb_wifi_settled(&p->port_changed,now)) {
                    gnb_node_t *n=&gnb_core->ctl_block->node_zone->node[i];
                    gnb_path_lock(gnb_core->utc_policy);
                    wifi_refresh_locked(gnb_core,n,p,now,1);
                    gnb_path_unlock(gnb_core->utc_policy);
                }
                if (p->port_changed) lan->ports_pending=1;
            }
        }
#endif
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
        if (node_worker_ctx->now_time_sec != last_local_check) {
            last_local_check = node_worker_ctx->now_time_sec;
            confirm_new_ordinary(gnb_core);
#ifndef GNB_NO_PROBE
            try_candidate_ping(gnb_core,node_worker_ctx);
#endif
        }
#endif
#ifndef GNB_NO_PROBE
        gnb_node_t *confirmed = gnb_ext_probe_confirm(gnb_core);
        if (confirmed) {
            gnb_path_lock(gnb_core->utc_policy);
            if (gnb_utc_action(gnb_core, confirmed->uuid64) == GNB_UTC_NATIVE)
                send_ping_frame(gnb_core, confirmed);
            gnb_path_unlock(gnb_core->utc_policy);
        }
#endif
        //每经过一个时间间隔就检查一次各节点的状态
        int requested = 0;
        if (gnb_core->utc_policy) {
            gnb_path_lock(gnb_core->utc_policy);
            requested = gnb_core->utc_policy->sync_requested;
            gnb_core->utc_policy->sync_requested = 0;
            gnb_path_unlock(gnb_core->utc_policy);
        }
        if (node_worker_ctx->now_time_sec != node_worker_ctx->last_exit_scan_sec) {
            node_worker_ctx->last_exit_scan_sec = node_worker_ctx->now_time_sec;
            probe_exits(node_worker_ctx);
        }
        if (requested || node_worker_ctx->now_time_sec - node_worker_ctx->last_sync_ts_sec > GNB_NODE_SYNC_INTERVAL_TIME_SEC) {
            sync_node(gnb_node_worker);
            node_worker_ctx->last_sync_ts_sec = node_worker_ctx->now_time_sec;
        }
        GNB_WORKER_SLEEP(gnb_node_worker, 150);
    } while(gnb_node_worker->thread_worker_flag);
    gnb_node_worker->thread_worker_run_flag = 0;
    return NULL;
}

static void init(gnb_worker_t *gnb_worker, void *ctx) {
    gnb_core_t *gnb_core = (gnb_core_t *)ctx;
    void *memory;
    size_t memory_size;
    node_worker_ctx_t *node_worker_ctx =  (node_worker_ctx_t *)gnb_heap_alloc(gnb_core->heap, sizeof(node_worker_ctx_t));
    memset(node_worker_ctx, 0, sizeof(node_worker_ctx_t));
    node_worker_ctx->gnb_core = gnb_core;
#if !defined(__ANDROID__) || defined(GNB_LAN_HINTS)
    if (gnb_core->local_node && !gnb_core->conf->lite_mode && gnb_core->conf->direct_forwarding &&
        !(gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE) && gnb_core->conf->udp4_socket_num &&
        (gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4) && gnb_core->conf->conf_dir[0]) {
        size_t count=gnb_core->ctl_block->node_zone->node_num;
        node_worker_ctx->lan=calloc(1,sizeof(lan_state)+count*sizeof(lan_peer));
        if (node_worker_ctx->lan) {
            node_worker_ctx->lan->fd=-1;
#ifdef GNB_IOS_BUILD
            node_worker_ctx->lan->marks=calloc(count,sizeof(*node_worker_ctx->lan->marks));
            if (!node_worker_ctx->lan->marks) {
                free(node_worker_ctx->lan);
                node_worker_ctx->lan=NULL;
            }
#endif
        }
    }
#endif
    node_worker_ctx->node_frame_payload =  (gnb_payload16_t *)gnb_heap_alloc(gnb_core->heap, gnb_core->conf->payload_block_size);
    node_worker_ctx->node_frame_payload->type = GNB_PAYLOAD_TYPE_NODE;
    memory_size = gnb_ring_buffer_fixed_sum_size(GNB_NODE_WORKER_QUEUE_BLOCK_SIZE, gnb_core->conf->node_woker_queue_length);
    memory = gnb_heap_alloc(gnb_core->heap, memory_size);
    gnb_worker->ring_buffer_in = gnb_ring_buffer_fixed_init(memory, GNB_NODE_WORKER_QUEUE_BLOCK_SIZE, gnb_core->conf->node_woker_queue_length);
    gnb_worker->ring_buffer_out = NULL;    
    gnb_worker->ctx = node_worker_ctx;
    GNB_LOG1(gnb_core->log,GNB_LOG_ID_NODE_WORKER,"%s init finish\n", gnb_worker->name);
}

static void release(gnb_worker_t *gnb_worker) {
    node_worker_ctx_t *node_worker_ctx =  (node_worker_ctx_t *)gnb_worker->ctx;
    if (node_worker_ctx->lan) {
        lan_close(node_worker_ctx->lan);
#ifdef GNB_IOS_BUILD
        free(node_worker_ctx->lan->marks);
#endif
        free(node_worker_ctx->lan);
    }
}

static int start(gnb_worker_t *gnb_worker) {
    node_worker_ctx_t *node_worker_ctx = gnb_worker->ctx;
    pthread_create(&node_worker_ctx->thread_worker, NULL, thread_worker_func, gnb_worker);
    pthread_detach(node_worker_ctx->thread_worker);
    return 0;
}

static int stop(gnb_worker_t *gnb_worker) {
    node_worker_ctx_t *node_worker_ctx = gnb_worker->ctx;
    gnb_core_t *gnb_core = node_worker_ctx->gnb_core;
    gnb_worker_t *node_worker = gnb_core->node_worker;
    node_worker->thread_worker_flag = 0;
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "try to stop %s ...\n", gnb_worker->name);
    return 0;
}

static int notify(gnb_worker_t *gnb_worker) {
    int ret;
    node_worker_ctx_t *node_worker_ctx = gnb_worker->ctx;
    ret = pthread_kill(node_worker_ctx->thread_worker,SIGALRM);
    return 0;
}

gnb_worker_t gnb_node_worker_mod = {
    .name      = "gnb_node_worker",
    .init      = init,
    .release   = release,
    .start     = start,
    .stop      = stop,
    .notify    = notify,
    .ctx       = NULL
};
