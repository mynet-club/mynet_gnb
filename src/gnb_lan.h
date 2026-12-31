/* Discovery only. The node worker owns this state; no data-plane hooks. */
#include "gnb_discover_in_lan_frame_type.h"
#include "gnb_lan_platform.h"
#ifdef _WIN32
#include <ntsecapi.h>
#endif

#if (defined(GNB_IOS_BUILD) || defined(GNB_OPENWRT_BUILD) || defined(__ANDROID__)) && !defined(GNB_NO_PROBE)
#include "gnb_lan_hint.h"
#define GNB_LAN_HINTS 1
#endif

#ifdef __ANDROID__
#include "gnb_android_wifi_proof.h"
#ifdef GNB_WIFI_LABEL_DIAG
#include <android/log.h>
/* Private test only. No keys, addresses, user names or packet contents. */
static void wifi_trace(const gnb_node_t *n, const char *stage) {
    static unsigned emitted;
    if (!n || emitted>=320) return;
    unsigned tail=ntohl(n->tun_addr4.s_addr)&255;
    if ((tail<181 || tail>184) && tail!=189 && tail!=194) return;
    ++emitted;
    __android_log_print(ANDROID_LOG_INFO,"WifiProof","peer=%u evidence=%s",tail,stage);
}
#define WIFI_TRACE(n,x) wifi_trace((n),(x))
#else
#define WIFI_TRACE(n,x) ((void)0)
#endif
static pthread_mutex_t wifi_proof_lock=PTHREAD_MUTEX_INITIALIZER;
#endif

enum { LAN_BEACON=1, LAN_QUERY, LAN_ACK, LAN_PORT=8998 };
typedef struct {
    struct sockaddr_in dst;
    unsigned char mac[6];
    unsigned index, hits;
    uint64_t heard, confirmed, bilateral, challenge, issued, accepted, previous, notified;
    uint64_t remote_challenge, answered;
#ifdef GNB_LAN_HINTS
    lan_beacon_hint hint;
#ifdef __ANDROID__
    gnb_wifi_proof display;
#endif
#endif
} lan_peer;

typedef struct {
    int fd;
    uint64_t tick, announce, published;
    lan_net nets[32];
    unsigned count;
    int dirty;
#ifdef GNB_IOS_BUILD
    uint64_t *marks;
#endif
    lan_peer peers[];
} lan_state;

static int lan_discovery_peer(gnb_core_t *c, gnb_node_t *n) {
    return n && n!=c->local_node && !(n->type&(GNB_NODE_TYPE_SLIENCE|GNB_NODE_TYPE_STATIC_FWD)) &&
        !(n->node_relay_mode&GNB_NODE_RELAY_FORCE) && gnb_ext_probe_discovery(c,n->uuid64);
}

static int lan_allowed(gnb_core_t *c, gnb_node_t *n) {
    return lan_discovery_peer(c,n) &&
        !gnb_utc_managed_peer(c->utc_policy,n->uuid64) && gnb_utc_action(c,n->uuid64)==GNB_UTC_NATIVE;
}

#if defined(GNB_OPENWRT_BUILD) && defined(GNB_LAN_HINTS)
#include <time.h>
/* Only for an ordinary signed PING on a candidate-only bridge. Membership
 * persists even after an export is released. Use the native action and
 * the source fence together, under the same lock as policy publication.
 * The caller repeats this test while holding the lock through sendto. */
static int lan_candidate_allowed(gnb_core_t *c, gnb_node_t *n, struct sockaddr_in dst) {
    if (dst.sin_family!=AF_INET || !dst.sin_port || !lan_discovery_peer(c,n)) return 0;
    if (!c->utc_policy) return 1;
    struct timespec mono;
    time_t now=time(NULL);
    if (now<0 || clock_gettime(CLOCK_MONOTONIC,&mono)) return 0;
    gnb_utc_endpoint_t source={.family=4,.port=ntohs(dst.sin_port)};
    memcpy(source.address,&dst.sin_addr,4);
    gnb_path_lock(c->utc_policy);
    int allowed=gnb_utc_action(c,n->uuid64)==GNB_UTC_NATIVE &&
        gnb_utc_accept(c->utc_policy,n->uuid64,&source,now,mono.tv_sec);
    gnb_path_unlock(c->utc_policy);
    return allowed;
}
#endif

static int lan_private(uint32_t ip) {
    return ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8;
}

static int lan_valid_subnet(const lan_net *n) {
    uint32_t host=~n->mask;
    return n->index && lan_private(n->ip) && host>=3 &&
        host<=0xffffff && !(host&(host+1)) && (n->ip&host) && (n->ip&host)!=host;
}

static int lan_valid_net(const lan_net *n) {
#ifdef GNB_OPENWRT_BUILD
    if (n->candidate_only) return 0;
#endif
    return lan_valid_subnet(n) && lan_mac_ok(n->mac);
}

/* Reject overlap even if the kernel happened to pick one of the NICs. */
static const lan_net *lan_subnet_match(const lan_state *s, uint32_t ip, unsigned index) {
    const lan_net *found=NULL;
    if (!lan_private(ip)) return NULL;
    for (unsigned i=0;i<s->count;i++) {
        const lan_net *n=&s->nets[i];
        if ((ip^n->ip)&n->mask) continue;
        if (found || n->index!=index || !lan_valid_subnet(n) || ip==n->ip ||
            !(ip&~n->mask) || (ip&~n->mask)==~n->mask) return NULL;
        found=n;
    }
    return found;
}

static const lan_net *lan_match(const lan_state *s, uint32_t ip, unsigned index) {
    const lan_net *n=lan_subnet_match(s,ip,index);
    return n && lan_valid_net(n) ? n : NULL;
}

#ifdef GNB_OPENWRT_BUILD
static int lan_can_announce(const lan_state *s, const lan_net *net) {
    if (lan_valid_net(net)) return 1;
    if (!net->candidate_only || !lan_valid_subnet(net) || !lan_mac_ok(net->mac)) return 0;
    for (unsigned i=0;i<s->count;i++) {
        const lan_net *other=&s->nets[i];
        if (other!=net && !((other->ip^net->ip)&other->mask&net->mask)) return 0;
    }
    return 1;
}
#endif

static int lan_fresh(uint64_t ts, uint64_t now, unsigned ttl) {
    return ts && now>=ts && now-ts<=ttl;
}

static int lan_ready(const lan_peer *p, uint64_t now) {
    return p->hits==3 && lan_fresh(p->answered,now,4) && lan_fresh(p->heard,now,14) && lan_fresh(p->confirmed,now,4) &&
        lan_fresh(p->bilateral,now,4);
}

static void lan_close(lan_state *s) {
    if (s->fd < 0) return;
#ifdef _WIN32
    closesocket(s->fd);
#else
    close(s->fd);
#endif
    s->fd = -1;
}

static int lan_open(lan_state *s, uint16_t port) {
    int on=1;
    struct sockaddr_in a = { .sin_family=AF_INET, .sin_port=htons(port) };
    s->fd = socket(AF_INET,SOCK_DGRAM,0);
    if (s->fd<0) return 0;
#if defined(__APPLE__) && defined(GNB_IOS_BUILD)
    unsigned wifi=if_nametoindex("en0");
    if (!wifi || setsockopt(s->fd,IPPROTO_IP,IP_RECVTTL,&on,sizeof(on)) ||
        setsockopt(s->fd,IPPROTO_IP,IP_BOUND_IF,&wifi,sizeof(wifi))) {
        lan_close(s);
        return 0;
    }
#endif
#ifdef IP_PKTINFO
#ifdef __ANDROID__
    if (!gnb_android_protect_socket(s->fd)) {
        lan_close(s);
        return 0;
    }
#endif
#if defined(GNB_OPENWRT_BUILD) || defined(__ANDROID__)
    if (setsockopt(s->fd,IPPROTO_IP,IP_RECVTTL,&on,sizeof(on))) {
        lan_close(s);
        return 0;
    }
#endif
    if (setsockopt(s->fd,SOL_SOCKET,SO_BROADCAST,(void*)&on,sizeof(on)) ||
        setsockopt(s->fd,IPPROTO_IP,IP_PKTINFO,(void*)&on,sizeof(on)) ||
        setsockopt(s->fd,IPPROTO_IP,IP_TTL,(void*)&on,sizeof(on))) {
        lan_close(s);
        return 0;
    }
#else
    lan_close(s);
    return 0;
#endif
#ifdef _WIN32
    u_long nb=1;
    int rc=ioctlsocket(s->fd,FIONBIO,&nb);
#else
    int rc=fcntl(s->fd,F_SETFL,O_NONBLOCK);
    fcntl(s->fd,F_SETFD,FD_CLOEXEC);
#endif
    if (rc || bind(s->fd,(struct sockaddr*)&a,sizeof(a))) {
        lan_close(s);
        return 0;
    }
    return 1;
}

static void lan_report(gnb_core_t *c, lan_state *s, const char *path) {
#ifdef __ANDROID__
    (void)c; (void)s; (void)path;
#elif defined(GNB_IOS_BUILD)
    (void)path;
    for (size_t i=0;i<c->ctl_block->node_zone->node_num;i++) {
        const lan_peer *p=&s->peers[i];
        __atomic_store_n(&s->marks[i],lan_ready(p,s->tick)?p->confirmed:0,__ATOMIC_RELEASE);
    }
#else
    char tmp[PATH_MAX];
    if (snprintf(tmp,sizeof(tmp),"%s.XXXXXX",path)>=(int)sizeof(tmp)) return;
#ifdef _WIN32
    if (_mktemp_s(tmp,sizeof(tmp))) return;
    FILE *out=fopen(tmp,"wx");
#else
    int fd=mkstemp(tmp);
    if (fd<0) return;
    FILE *out=fdopen(fd,"w");
    if (!out) { close(fd); unlink(tmp); return; }
#endif
    if (!out) return;
    fprintf(out,"lan2 %d %llu %llu\n",(int)getpid(),(unsigned long long)c->local_node->uuid64,(unsigned long long)s->tick);
    for (size_t i=0;i<c->ctl_block->node_zone->node_num;i++) {
        const lan_peer *p=&s->peers[i];
        if (!lan_ready(p,s->tick)) continue;
        fprintf(out,"%llu %u %u %u %llu\n",
                (unsigned long long)c->ctl_block->node_zone->node[i].uuid64,
                ntohl(p->dst.sin_addr.s_addr),ntohs(p->dst.sin_port),p->index,
                (unsigned long long)p->confirmed);
    }
    int failed=ferror(out);
    if (fclose(out) || failed) { remove(tmp); return; }
#ifdef _WIN32
    if (!MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING)) remove(tmp);
#else
    if (rename(tmp,path)) remove(tmp);
#endif
#endif
}

/* Signed fields in the existing discovery attachment. All scalar wire
 * fields are network order. A beacon is never itself a reachability proof. */
typedef struct {
    uint64_t target, nonce;
    unsigned char mac[6], kind, ready;
} lan_proof;

static uint64_t lan_nonce(void) {
    uint64_t value=0;
#ifdef _WIN32
    if (!RtlGenRandom(&value,sizeof(value))) return 0;
#else
    FILE *f=fopen("/dev/urandom","rb");
    if (!f) return 0;
    if (fread(&value,1,sizeof(value),f)!=sizeof(value)) value=0;
    fclose(f);
#endif
    return value;
}

static int lan_emit(gnb_core_t *c, lan_state *s, const lan_net *net, gnb_node_t *n,
                    lan_peer *p, unsigned kind, uint64_t nonce) {
#ifdef GNB_OPENWRT_BUILD
    if (net->candidate_only && (kind!=LAN_BEACON || p || n || nonce)) return 0;
#endif
    unsigned char buf[PAYLOAD_DISCOVER_LAN_IN_FRAME_PAYLOAD_SIZE]={0};
    gnb_payload16_t *h=(void*)buf;
    h->type=GNB_PAYLOAD_TYPE_LAN_DISCOVER;
    gnb_payload16_set_data_len(h,sizeof(discover_lan_in_frame_t));
    discover_lan_in_frame_t *f=(void*)h->data;
    f->data.src_uuid64=gnb_htonll(c->local_node->uuid64);
    f->data.src_ts_usec=gnb_htonll(gnb_timestamp_usec());
    memcpy(f->data.src_key512,c->local_node->key512,64);
    uint32_t ip=htonl(net->ip);
    memcpy(f->data.src_addr4,&ip,4);
    f->data.src_port4=htons(c->conf->udp4_ports[0]);
    memcpy(f->data.text,"LAN2",4);
    lan_proof proof={0};
    proof.kind=kind;
    proof.nonce=gnb_htonll(nonce);
    proof.target=n ? gnb_htonll(n->uuid64) : 0;
    proof.ready=p && p->hits==3 && lan_fresh(p->confirmed,s->tick,4);
    memcpy(proof.mac,net->mac,6);
    memcpy(f->data.attachment,&proof,sizeof(proof));
    ed25519_sign(f->src_sign,(void*)&f->data,sizeof(f->data),c->ed25519_public_key,c->ed25519_private_key);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(LAN_PORT)};
    a.sin_addr.s_addr=p ? p->dst.sin_addr.s_addr : htonl(net->ip|~net->mask);
    return sendto(s->fd,(void*)buf,sizeof(buf),0,(struct sockaddr*)&a,sizeof(a))==sizeof(buf);
}

/* Only notify the stock node worker. Its original LAN_PING handling reads
 * the business port from the first two attachment bytes and replies PONG. */
static void lan_notify(gnb_core_t *c, lan_state *s, gnb_node_t *n, lan_peer *p) {
    unsigned char buf[NODE_PING_FRAME_PAYLOAD_SIZE]={0};
    gnb_payload16_t *h=(void*)buf;
    h->type=GNB_PAYLOAD_TYPE_NODE;
    h->sub_type=PAYLOAD_SUB_TYPE_LAN_PING;
    gnb_payload16_set_data_len(h,sizeof(node_ping_frame_t));
    node_ping_frame_t *f=(void*)h->data;
    f->data.src_ts_usec=gnb_htonll(gnb_timestamp_usec());
    f->data.src_uuid64=gnb_htonll(c->local_node->uuid64);
    f->data.dst_uuid64=gnb_htonll(n->uuid64);
    uint16_t port=htons(c->conf->udp4_ports[0]);
    memcpy(f->data.attachment,&port,2);
    memcpy(f->data.attachment+2,&p->remote_challenge,8);
    memcpy(f->data.text,"LAN2",4);
    ed25519_sign(f->src_sign,(void*)&f->data,sizeof(f->data),c->ed25519_public_key,c->ed25519_private_key);
    if (sendto(s->fd,(void*)buf,sizeof(buf),0,(struct sockaddr*)&p->dst,sizeof(p->dst))==sizeof(buf))
        p->notified=s->tick;
}

/* Called after native node signature and identity verification. */
static int lan_accept(gnb_core_t *c, lan_state *s, gnb_node_t *n, struct sockaddr_in *src,
                      node_ping_frame_t *f, uint64_t now) {
    if (!s || !lan_allowed(c,n) || src->sin_port!=htons(LAN_PORT) || memcmp(f->data.text,"LAN2",4)) return 0;
    lan_peer *p=&s->peers[n-c->ctl_block->node_zone->node];
    uint64_t token;
    memcpy(&token,f->data.attachment+2,8);
    token=gnb_ntohll(token);
    if (!lan_ready(p,now) || src->sin_addr.s_addr!=p->dst.sin_addr.s_addr ||
        memcmp(&p->dst.sin_port,f->data.attachment,2) || !token ||
        (token!=p->accepted && token!=p->previous)) return 0;
    const lan_net *net=lan_match(s,ntohl(src->sin_addr.s_addr),p->index);
    if (!net || !lan_neighbor(net,ntohl(src->sin_addr.s_addr),p->mac)) return 0;
    if (token==p->accepted) p->accepted=0;
    else p->previous=0;
    return 1;
}

static int lan_ack(lan_peer *p, uint64_t nonce, int ready, uint64_t now) {
    if (!nonce || nonce!=p->challenge || !lan_fresh(p->issued,now,2)) return 0;
    p->previous=p->accepted;
    p->accepted=nonce;
    p->challenge=0;
    if (!lan_fresh(p->confirmed,now,3)) p->hits=0;
    p->confirmed=now;
    if (p->hits<3) p->hits++;
    p->bilateral=ready && p->hits==3 ? now : 0;
    return 1;
}

static int lan_ingress_ok(const lan_net *net, lan_ingress in, const lan_proof *proof, uint64_t local) {
    if (!net || in.index!=net->index || !lan_mac_ok(proof->mac) || !memcmp(proof->mac,net->mac,6)) return 0;
    if (proof->kind==LAN_BEACON)
        return !proof->target && !proof->nonce && in.destination==(net->ip|~net->mask);
    return (proof->kind==LAN_QUERY || proof->kind==LAN_ACK) && proof->nonce &&
        gnb_ntohll(proof->target)==local && in.destination==net->ip;
}

#ifdef GNB_LAN_HINTS
static void lan_probe_beacon(gnb_core_t *, gnb_node_t *, struct sockaddr_in);
#endif

static void lan_receive(gnb_core_t *c, lan_state *s) {
    unsigned char buf[PAYLOAD_DISCOVER_LAN_IN_FRAME_PAYLOAD_SIZE+1];
    gnb_payload16_t *h=(void*)buf;
    discover_lan_in_frame_t *f=(void*)h->data;
    for (int i=0;i<32;i++) {
        struct sockaddr_in a={0};
        lan_ingress in={0};
        int size=lan_recv(s->fd,buf,sizeof(buf),&a,&in);
        if (size<0) break;
        if (size!=sizeof(*h)+sizeof(*f) || h->type!=GNB_PAYLOAD_TYPE_LAN_DISCOVER ||
            GNB_PAYLOAD16_FRAME_SIZE(h)!=size || h->sub_type || a.sin_port!=htons(LAN_PORT) ||
            !f->data.src_port4 || memcmp(f->data.text,"LAN2",4) ||
            memcmp(&a.sin_addr,f->data.src_addr4,4)) continue;
        uint32_t ip=ntohl(a.sin_addr.s_addr);
        const lan_net *net=lan_subnet_match(s,ip,in.index);
        lan_proof proof;
        memcpy(&proof,f->data.attachment,sizeof(proof));
        if (!lan_ingress_ok(net,in,&proof,c->local_node->uuid64) ||
            gnb_determine_subnet4(a.sin_addr,c->local_node->tun_addr4,c->local_node->tun_netmask_addr4)) continue;
        int strict=lan_valid_net(net);
#ifdef GNB_LAN_HINTS
        if (!strict && (proof.kind!=LAN_BEACON || in.ttl!=1)) continue;
#else
        if (!strict) continue;
#endif
        uint64_t id=gnb_ntohll(f->data.src_uuid64);
        gnb_node_t *n=GNB_HASH32_UINT64_GET_PTR(c->uuid_node_map,id);
        a.sin_port=f->data.src_port4;
#if defined(GNB_OPENWRT_BUILD) && defined(GNB_LAN_HINTS)
        if (net->candidate_only) {
            if (!lan_candidate_allowed(c,n,a)) continue;
        } else
#endif
        if (!lan_allowed(c,n)) {
#ifdef __ANDROID__
            WIFI_TRACE(n,"policy-rejected");
#endif
            continue;
        }
        if (memcmp(n->key512,f->data.src_key512,64) ||
            !ed25519_verify(f->src_sign,(void*)&f->data,sizeof(f->data),n->public_key)) continue;
        lan_peer *p=&s->peers[n-c->ctl_block->node_zone->node];
#ifdef GNB_LAN_HINTS
        if (!strict) {
#ifdef GNB_OPENWRT_BUILD
            if (!net->candidate_only || !lan_mac_ok(net->mac) || !lan_neighbor(net,ip,proof.mac)) continue;
#elif defined(__ANDROID__)
            if (net->mask<0xffff0000u) continue;
#else
            if (!lan_ios_source(net,ip)) continue;
#endif
            uint64_t stamp=gnb_ntohll(f->data.src_ts_usec), observed=gnb_timestamp_usec();
#ifdef __ANDROID__
            lan_beacon_hint prev=p->hint;
#endif
            int probe=lan_beacon_observe(&p->hint,ip,a.sin_port,proof.mac,stamp,observed);
#ifdef __ANDROID__
            /* A signed, non-replayed directed Wi-Fi broadcast can refresh the
             * UI independently of the probe cooldown. No LAN_PING or mark. */
            if (p->hint.stamp==prev.stamp) { WIFI_TRACE(n,"stale-beacon"); continue; }
            if (!lan_android_source(net,ip)) { WIFI_TRACE(n,"route-mismatch"); continue; }
            WIFI_TRACE(n,"signed-beacon");
            int same=prev.ip==ip && prev.port==a.sin_port && !memcmp(prev.mac,proof.mac,6);
            pthread_mutex_lock(&wifi_proof_lock);
            gnb_wifi_beacon(&p->display,net->ip,ip,observed,same);
            pthread_mutex_unlock(&wifi_proof_lock);
#endif
            if (probe) lan_probe_beacon(c,n,a);
            continue;
        }
#endif
        int same=p->index==net->index && !gnb_cmp_sockaddr_in(&p->dst,&a) && !memcmp(p->mac,proof.mac,6);
        if (proof.kind==LAN_BEACON) {
            if (!same) {
                memset(p,0,sizeof(*p));
                p->index=net->index;
                p->dst=a;
                memcpy(p->mac,proof.mac,6);
                s->dirty=1;
            }
            p->heard=s->tick;
            continue;
        }
        if (!same || !lan_fresh(p->heard,s->tick,14)) continue;
        if (proof.kind==LAN_QUERY) {
            if (proof.nonce==p->remote_challenge || !lan_neighbor(net,ip,p->mac)) continue;
            p->remote_challenge=proof.nonce;
            if (lan_emit(c,s,net,n,p,LAN_ACK,gnb_ntohll(proof.nonce))) p->answered=s->tick;
        } else {
            if (gnb_ntohll(proof.nonce)!=p->challenge || !lan_neighbor(net,ip,p->mac)) continue;
            int was=lan_ready(p,s->tick);
            if (!lan_ack(p,gnb_ntohll(proof.nonce),proof.ready==1,s->tick)) continue;
            if (was!=lan_ready(p,s->tick)) s->dirty=1;
        }
    }
}

static void lan_tick(gnb_core_t *c, lan_state *s, uint64_t now) {
    if (!s) return;
    if (s->tick==now) {
        if (s->fd>=0) lan_receive(c,s);
        return;
    }
    char path[PATH_MAX];
    if (snprintf(path,sizeof(path),"%s/lan.disabled",c->conf->conf_dir)>=(int)sizeof(path)) return;
    int disabled=!access(path,F_OK) || errno!=ENOENT;
    snprintf(path,sizeof(path),"%s/lan.status",c->conf->conf_dir);
    int resume=!lan_fresh(s->tick,now,4);
    s->tick=now;
    if (disabled && !resume && !s->announce && s->fd<0) return;
    lan_net nets[32]={0};
    unsigned count=disabled ? 0 : lan_interfaces(nets,32);
    if (resume || disabled || count!=s->count || memcmp(nets,s->nets,count*sizeof(*nets))) {
        lan_close(s);
#ifdef __ANDROID__
        pthread_mutex_lock(&wifi_proof_lock);
#endif
        memset(s->peers,0,c->ctl_block->node_zone->node_num*sizeof(lan_peer));
#ifdef __ANDROID__
        pthread_mutex_unlock(&wifi_proof_lock);
#endif
        memcpy(s->nets,nets,sizeof(nets));
        s->count=count;
        s->announce=0;
        s->dirty=1;
    }
    if (disabled || !count || (s->fd<0 && !lan_open(s,LAN_PORT))) {
        if (s->dirty) lan_report(c,s,path);
        s->dirty=0;
        return;
    }
    if (!lan_fresh(s->announce,now,5)) {
        for (unsigned i=0;i<count;i++) {
            lan_net *net=&s->nets[i];
#ifdef GNB_OPENWRT_BUILD
            if (!lan_can_announce(s,net)) continue;
#else
            if (!lan_valid_net(net)) continue;
#endif
            struct in_addr local={.s_addr=htonl(net->ip)};
            if (!gnb_determine_subnet4(local,c->local_node->tun_addr4,c->local_node->tun_netmask_addr4))
                lan_emit(c,s,net,NULL,NULL,LAN_BEACON,0);
        }
        s->announce=now;
    }
    lan_receive(c,s);
    for (size_t i=0;i<c->ctl_block->node_zone->node_num;i++) {
        lan_peer *p=&s->peers[i];
        if (!p->index) continue;
        gnb_node_t *n=&c->ctl_block->node_zone->node[i];
        uint32_t ip=ntohl(p->dst.sin_addr.s_addr);
        const lan_net *net=lan_match(s,ip,p->index);
        if (!net || !lan_allowed(c,n) || !lan_fresh(p->heard,now,14) ||
            (p->hits && (!lan_fresh(p->confirmed,now,4) || !lan_neighbor(net,ip,p->mac)))) {
            memset(p,0,sizeof(*p));
            s->dirty=1;
            continue;
        }
        if (lan_ready(p,now)) {
            if (!lan_fresh(s->published,now,2)) s->dirty=1;
            if (p->remote_challenge && !lan_fresh(p->notified,now,9)) lan_notify(c,s,n,p);
        }
        if (p->challenge && lan_fresh(p->issued,now,1)) continue;
        if (p->challenge && p->hits<3) p->hits=0;
        p->challenge=lan_nonce();
        p->issued=now;
        if (p->challenge) lan_emit(c,s,net,n,p,LAN_QUERY,p->challenge);
    }
    if (s->dirty) {
        lan_report(c,s,path);
        s->published=now;
        s->dirty=0;
    }
}
