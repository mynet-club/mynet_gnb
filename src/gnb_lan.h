/* Discovery only. The node worker owns this state; no data-plane hooks. */
#include "gnb_discover_in_lan_frame_type.h"
#include "gnb_lan_platform.h"
#include "ed25519/sha512.h"
#ifdef _WIN32
#include <ntsecapi.h>
#endif

#if (defined(GNB_IOS_BUILD) || defined(GNB_OPENWRT_BUILD) || defined(__ANDROID__)) && !defined(GNB_NO_PROBE)
#include "gnb_lan_hint.h"
#define GNB_LAN_HINTS 1
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
#include "gnb_lan_session.h"
#define GNB_LAN_SESSION 1
#endif
#endif

#ifdef __ANDROID__
#include "gnb_android_wifi_proof.h"
#include "gnb_lan_known.h"
#include "gnb_lan_onehop.h"
#ifdef GNB_LAN_HINTS
static lan_known wifi_known;
#endif
#include <net/if_arp.h>
#include <linux/sockios.h>
#ifdef GNB_WIFI_LABEL_DIAG
#include <android/log.h>
/* Private test only. No keys, addresses, user names or packet contents. */
static void wifi_trace(const gnb_node_t *n, const char *stage) {
    static unsigned emitted[256];
    if (!n) return;
    unsigned tail=ntohl(n->tun_addr4.s_addr)&255;
    if ((tail!=181 && tail!=182 && tail!=183 && tail!=194) || emitted[tail]>=320) return;
    static uint64_t last_hint[256];
    if (!strncmp(stage,"hint-",5) && strcmp(stage,"hint-charged")) {
        uint64_t now=gnb_timestamp_usec();
        if (now-last_hint[tail]<10000000) return;
        last_hint[tail]=now;
    }
    static uint64_t last_pong[256];
    if (!strcmp(stage,"pong-matched")) {
        uint64_t now=gnb_timestamp_usec();
        if (now-last_pong[tail]<1000000) return;
        last_pong[tail]=now;
    }
    ++emitted[tail];
    __android_log_print(ANDROID_LOG_INFO,"WifiProof","peer=%u evidence=%s",tail,stage);
}
#define WIFI_TRACE(n,x) wifi_trace((n),(x))
static void wifi_stage(const char *stage) {
    static unsigned events;
    if (events++<160) __android_log_print(ANDROID_LOG_INFO,"WifiProof","stage=%s",stage);
}
#else
#define WIFI_TRACE(n,x) ((void)0)
#endif
static pthread_mutex_t wifi_proof_lock=PTHREAD_MUTEX_INITIALIZER;
#endif

enum { LAN_BEACON=1, LAN_QUERY, LAN_ACK, LAN_JOIN, LAN_PRESENT, LAN_PORT=8998 };
typedef struct {
    struct sockaddr_in dst;
    unsigned char mac[6];
    unsigned index, hits;
    uint64_t heard, confirmed, bilateral, challenge, issued, accepted, previous, notified;
    uint64_t remote_challenge, answered;
#ifdef GNB_LAN_HINTS
    lan_beacon_hint hint;
#ifdef GNB_LAN_SESSION
    lan_session session;
#endif
#ifdef __ANDROID__
    gnb_wifi_notice notice;
    gnb_wifi_member member;
    lan_onehop onehop;
    gnb_wifi_proof display;
    gnb_wifi_check refresh;
    lan_retry retry;
    uint64_t verified_beacon, port_changed;
#endif
#endif
} lan_peer;

typedef struct {
    int fd;
    uint64_t tick, announce, published, network_since;
    unsigned char gateway_mac[6];
#ifdef __APPLE__
    uint32_t router;
    int gateway_status;
#endif
    uint64_t replied[32], followup[32];
    uint64_t mobile_sent[32];
    lan_net nets[32];
    unsigned count;
    int dirty, entering;
#ifdef GNB_IOS_BUILD
    struct { uint64_t confirmed; struct sockaddr_in endpoint; } *marks;
#endif
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
    lan_memory memory;
    uint32_t wifi_local, wifi_gateway;
    uint64_t wifi_observed, network_handle;
    int network_changed;
    int ports_pending;
    uint64_t check_second;
    unsigned checks;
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

#ifdef GNB_IOS_BUILD
static pthread_mutex_t ios_display_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

#ifdef GNB_LAN_SESSION
#ifdef __ANDROID__
#define LAN_SESSION_LOCK wifi_proof_lock
#else
#define LAN_SESSION_LOCK ios_display_lock
#endif
#endif

static void lan_report(gnb_core_t *c, lan_state *s, const char *path) {
#ifdef __ANDROID__
    (void)c; (void)s; (void)path;
#elif defined(GNB_IOS_BUILD)
    (void)path;
    for (size_t i=0;i<c->ctl_block->node_zone->node_num;i++) {
        const lan_peer *p=&s->peers[i];
        pthread_mutex_lock(&ios_display_lock);
        s->marks[i].confirmed=lan_ready(p,s->tick)?p->confirmed:0;
        s->marks[i].endpoint=p->dst;
        pthread_mutex_unlock(&ios_display_lock);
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
    /* Existing receivers ignore the ready byte on beacons. Replies use 0. */
    if (kind==LAN_BEACON && s->entering) proof.ready=2;
    /* An unavailable or masked MAC is never transmitted as evidence. */
    if (kind!=LAN_JOIN && kind!=LAN_PRESENT) memcpy(proof.mac,net->mac,6);
    memcpy(f->data.attachment,&proof,sizeof(proof));
#ifdef GNB_LAN_SESSION
    /* Same signed network epoch as LNE1 on the ordinary heartbeat. */
    if ((kind==LAN_JOIN || kind==LAN_PRESENT) && s->network_since) {
        uint64_t entry=gnb_htonll(s->network_since);
        memcpy(f->data.attachment+32,"LNE1",4);
        memcpy(f->data.attachment+36,&entry,sizeof(entry));
    }
#endif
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
    if (!net || in.index!=net->index) return 0;
    if (proof->kind==LAN_JOIN || proof->kind==LAN_PRESENT) {
        static const unsigned char zero[6]={0};
#if (defined(__ANDROID__) || defined(GNB_IOS_BUILD)) && defined(GNB_LAN_HINTS)
        int eligible=in.ttl==1 && lan_valid_subnet(net) && net->mask>=0xffff0000u &&
            (proof->kind==LAN_JOIN || !lan_valid_net(net));
#else
        int eligible=proof->kind==LAN_JOIN && lan_valid_net(net);
#endif
        return eligible && !proof->target && !proof->nonce && !proof->ready &&
            !memcmp(proof->mac,zero,6) && in.destination==(net->ip|~net->mask);
    }
    if (!lan_mac_ok(proof->mac) || !memcmp(proof->mac,net->mac,6)) return 0;
    if (proof->kind==LAN_BEACON)
        return !proof->target && !proof->nonce && in.destination==(net->ip|~net->mask);
    return (proof->kind==LAN_QUERY || proof->kind==LAN_ACK) && proof->nonce &&
        gnb_ntohll(proof->target)==local && in.destination==net->ip;
}

#ifdef GNB_LAN_HINTS
#ifdef __ANDROID__
/* Only consult the existing neighbour table. No ARP traffic or permissions. */
static int wifi_arp(lan_state *s, const lan_net *net, uint32_t ip, unsigned char mac[6]) {
    struct arpreq req={0};
    if (!if_indextoname(net->index,req.arp_dev)) return 0;
    struct sockaddr_in *addr=(struct sockaddr_in *)&req.arp_pa;
    addr->sin_family=AF_INET;
    addr->sin_addr.s_addr=htonl(ip);
    int fd=s->fd>=0?s->fd:socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if (fd<0) return 0;
    int result=ioctl(fd,SIOCGARP,&req);
#ifdef GNB_WIFI_LABEL_DIAG
    int error=result?errno:0;
#endif
    if (s->fd<0) close(fd);
    int ok=!result && (req.arp_flags&ATF_COM) && req.arp_ha.sa_family==ARPHRD_ETHER &&
        lan_mac_ok((const unsigned char *)req.arp_ha.sa_data);
#ifdef GNB_WIFI_LABEL_DIAG
    static int previous=-1;
    int state=ok?0:error?error:1000;
    if (state!=previous) {
        __android_log_print(ANDROID_LOG_INFO,"WifiProof","gateway_arp=%s errno=%d",
            ok?"available":result?"ioctl-failed":"incomplete-or-masked",error);
        previous=state;
    }
#endif
    if (!ok) return 0;
    memcpy(mac,req.arp_ha.sa_data,6);
    return 1;
}
static lan_identity wifi_identity(lan_state *s, const lan_net *net, uint64_t now) {
    pthread_mutex_lock(&wifi_proof_lock);
    uint32_t local=s->wifi_local, gateway=s->wifi_gateway;
    uint64_t observed=s->wifi_observed;
    pthread_mutex_unlock(&wifi_proof_lock);
    lan_identity unknown={0};
    if (!gateway || gateway==local || local!=net->ip || now<observed ||
        now-observed>15000000 || ((local^gateway)&net->mask)) return unknown;
    lan_identity id={.subnet=local&net->mask,.mask=net->mask};
    return wifi_arp(s,net,gateway,id.gateway) ? id : unknown;
}
static void wifi_refresh(gnb_core_t *, gnb_node_t *, lan_peer *, uint64_t);
#endif
static int lan_probe_beacon(gnb_core_t *, gnb_node_t *, struct sockaddr_in);
#endif

/* One entry, one retry. A reply is never another invitation. */
static inline int lan_mobile_due(uint64_t sent, uint64_t now) {
    return !sent || (sent!=UINT64_MAX && now>=sent && now-sent>=2);
}

/* Reuse the signed heartbeat. No additional packet is needed. */
/* A per-peer comparison value for one signed message. Never publish the
 * gateway MAC, subnet or a reusable network identifier. */
static inline int lan_site(const lan_state *s,const gnb_node_t *peer,uint64_t stamp,
                           unsigned char out[16]) {
    static const unsigned char zero[32]={0};
    if (!s || s->count!=1 || !lan_valid_subnet(s->nets) || !lan_mac_ok(s->gateway_mac) ||
        !peer || !memcmp(peer->shared_secret,zero,32)) return 0;
    const lan_net *net=s->nets;
    uint32_t prefix[2]={htonl(net->ip&net->mask),htonl(net->mask)};
    unsigned char digest[64];
    sha512_context ctx;
    sha512_init(&ctx);
    sha512_update(&ctx,(const unsigned char*)"MyNet LAN2 site v1",18);
    sha512_update(&ctx,peer->shared_secret,32);
    sha512_update(&ctx,(const unsigned char*)&stamp,sizeof(stamp));
    sha512_update(&ctx,(const unsigned char*)prefix,sizeof(prefix));
    sha512_update(&ctx,s->gateway_mac,6);
    sha512_final(&ctx,digest);
    memcpy(out,digest,16);
    return 1;
}

static inline void lan_tag(const lan_state *s, const gnb_node_t *peer, uint64_t stamp,
                           unsigned char *attachment) {
    if (!s || !s->network_since) return;
    uint64_t since=gnb_htonll(s->network_since);
    memcpy(attachment+128,"LNE1",4);
    memcpy(attachment+132,&since,sizeof(since));
    if (lan_site(s,peer,stamp,attachment+144)) memcpy(attachment+140,"NET1",4);
}
static inline uint64_t lan_change(const unsigned char *attachment,uint64_t sent,uint64_t now) {
    if (memcmp(attachment+128,"LNE1",4) || (sent>now?sent-now:now-sent)>5000000) return 0;
    uint64_t since;
    memcpy(&since,attachment+132,sizeof(since));
    since=gnb_ntohll(since);
    return since<=sent?since:0;
}

#if (defined(__ANDROID__) || defined(GNB_IOS_BUILD)) && defined(GNB_LAN_HINTS)
static void lan_mobile_tick(gnb_core_t *c, lan_state *s) {
#ifdef __ANDROID__
    pthread_mutex_lock(&wifi_proof_lock);
    uint32_t local=s->wifi_local, gateway=s->wifi_gateway;
    uint64_t observed=s->wifi_observed;
    pthread_mutex_unlock(&wifi_proof_lock);
    uint64_t now=gnb_timestamp_usec();
    if (!gateway || !local || now<observed || now-observed>15000000) return;
#endif
    for (unsigned i=0;i<s->count;i++) {
        const lan_net *net=&s->nets[i];
        if (!lan_mobile_due(s->mobile_sent[i],s->tick) || lan_valid_net(net) || !lan_valid_subnet(net) || net->mask<0xffff0000u) continue;
        struct in_addr addr={.s_addr=htonl(net->ip)};
        if (gnb_determine_subnet4(addr,c->local_node->tun_addr4,c->local_node->tun_netmask_addr4)) continue;
#ifdef __ANDROID__
        if (net->ip!=local || lan_subnet_match(s,gateway,net->index)!=net ||
            !lan_android_source(net,gateway)) continue;
#else
        /* lan_open binds this socket to en0. Never advertise an ambiguous
         * address or fall back to another interface. */
        if (net->index!=if_nametoindex("en0") || s->count!=1) continue;
#endif
        /* Account for failed sends too (e.g. a platform blocks broadcast). */
        int retry=s->mobile_sent[i]!=0;
        /* Reuse the existing join retry if the neighbour cache was cold. */
        if (retry && s->count==1 && !lan_mac_ok(s->gateway_mac)) {
#ifdef __ANDROID__
            lan_identity identity=wifi_identity(s,net,gnb_timestamp_usec());
            if (identity.mask) memcpy(s->gateway_mac,identity.gateway,6);
#elif defined(__APPLE__)
            __atomic_store_n(&s->gateway_status,lan_gateway_mac(net,s->gateway_mac,&s->router),__ATOMIC_RELAXED);
#endif
        }
        s->mobile_sent[i]=retry?UINT64_MAX:s->tick;
        int sent=lan_emit(c,s,net,NULL,NULL,LAN_JOIN,0);
#if defined(__ANDROID__) && defined(GNB_WIFI_LABEL_DIAG)
        wifi_stage(!sent?"join-failed":retry?"join-retry":"join-sent");
#else
        (void)sent;
#endif
    }
}
#endif

/* Winsock broadcasts observed with its default TTL are registration only.
 * Do not turn these messages into probes, endpoint hints or L evidence. */
static inline int lan_registration_only(unsigned kind,unsigned ttl) {
    return kind==LAN_BEACON && ttl==128;
}

static void lan_receive(gnb_core_t *c, lan_state *s) {
    unsigned char buf[PAYLOAD_DISCOVER_LAN_IN_FRAME_PAYLOAD_SIZE+1];
    gnb_payload16_t *h=(void*)buf;
    discover_lan_in_frame_t *f=(void*)h->data;
    for (int i=0;i<32;i++) {
        struct sockaddr_in a={0};
        lan_ingress in={0};
        int size=lan_recv(s->fd,buf,sizeof(buf),&a,&in);
        if (size<0) break;
#if defined(__ANDROID__) && defined(GNB_WIFI_LABEL_DIAG)
        wifi_stage("datagram");
#endif
        if (size!=sizeof(*h)+sizeof(*f) || h->type!=GNB_PAYLOAD_TYPE_LAN_DISCOVER ||
            GNB_PAYLOAD16_FRAME_SIZE(h)!=size || h->sub_type || a.sin_port!=htons(LAN_PORT) ||
            !f->data.src_port4 || memcmp(f->data.text,"LAN2",4) ||
            memcmp(&a.sin_addr,f->data.src_addr4,4)) continue;
        uint32_t ip=ntohl(a.sin_addr.s_addr);
        const lan_net *net=lan_subnet_match(s,ip,in.index);
        lan_proof proof;
        memcpy(&proof,f->data.attachment,sizeof(proof));
#if defined(__ANDROID__) && defined(GNB_WIFI_LABEL_DIAG)
        wifi_stage(!net?"no-interface-match":!lan_ingress_ok(net,in,&proof,c->local_node->uuid64) ?
            "invalid-ingress":lan_registration_only(proof.kind,in.ttl)?"notice-only":in.ttl!=1?"invalid-ttl":"ingress-ok");
#endif
        if (!lan_ingress_ok(net,in,&proof,c->local_node->uuid64) ||
            gnb_determine_subnet4(a.sin_addr,c->local_node->tun_addr4,c->local_node->tun_netmask_addr4)) continue;
        int strict=lan_valid_net(net);
#ifdef GNB_LAN_HINTS
        if (!strict && (proof.kind!=LAN_BEACON || in.ttl!=1)) {
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
            if (proof.kind!=LAN_JOIN && proof.kind!=LAN_PRESENT
#ifdef __ANDROID__
                && !lan_registration_only(proof.kind,in.ttl)
#endif
            ) continue;
#else
            continue;
#endif
        }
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
            !ed25519_verify(f->src_sign,(void*)&f->data,sizeof(f->data),n->public_key)) {
#ifdef __ANDROID__
            WIFI_TRACE(n,"signature-rejected");
#endif
            continue;
        }
        /* A join is only a request for our normal signed broadcast. It
         * cannot create a candidate, proof, peer record or route. */
        if (strict && (proof.kind==LAN_JOIN || (proof.kind==LAN_BEACON && proof.ready==2))) {
            uint64_t stamp=gnb_ntohll(f->data.src_ts_usec), t=gnb_timestamp_usec();
            unsigned slot=(unsigned)(net-s->nets);
            if (stamp && (t>stamp?t-stamp:stamp-t)<=5000000 &&
                !lan_fresh(s->replied[slot],s->tick,9)) {
                s->replied[slot]=s->tick;
                if (lan_emit(c,s,net,NULL,NULL,LAN_BEACON,0)) s->followup[slot]=s->tick;
            }
            if (proof.kind==LAN_JOIN) continue;
        }
        lan_peer *p=&s->peers[n-c->ctl_block->node_zone->node];
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
        if (gnb_ntohll(f->data.src_ts_usec)<p->member.since) continue;
#endif
#ifdef GNB_LAN_HINTS
        if (!strict) {
#ifdef GNB_LAN_SESSION
            uint64_t announced=gnb_ntohll(f->data.src_ts_usec), t=gnb_timestamp_usec();
            if (!announced || (announced>t?announced-t:t-announced)>5000000 ||
                net->mask<0xffff0000u) continue;
#ifdef __ANDROID__
            if (!lan_android_source(net,ip)) { WIFI_TRACE(n,"route-mismatch"); continue; }
#else
            if (!lan_ios_source(net,ip)) continue;
#endif
            if (in.ttl==1 && (proof.kind==LAN_JOIN || proof.kind==LAN_PRESENT || proof.kind==LAN_BEACON)) {
                uint64_t entry=0;
                if (proof.kind!=LAN_BEACON && !memcmp(f->data.attachment+32,"LNE1",4))
                    memcpy(&entry,f->data.attachment+36,sizeof(entry));
                pthread_mutex_lock(&LAN_SESSION_LOCK);
                int entered=lan_session_register(&p->session,announced,ip,ntohs(a.sin_port),
                    proof.kind==LAN_BEACON,gnb_ntohll(entry));
                pthread_mutex_unlock(&LAN_SESSION_LOCK);
                /* A mobile never sends BEACON. Submit its authenticated
                 * entry once to the same native candidate path. */
                if (entered && (proof.kind==LAN_JOIN || proof.kind==LAN_PRESENT))
                    (void)lan_probe_beacon(c,n,a);
            }
#endif
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
            /* MAC-less mobile announcements never reach the beacon proof
             * path. Reply only to a fresh JOIN on the active Wi-Fi. */
            if (proof.kind==LAN_JOIN || proof.kind==LAN_PRESENT
#ifdef __ANDROID__
                || lan_registration_only(proof.kind,in.ttl)
#endif
            ) {
#ifdef __ANDROID__
                uint64_t now=t;
                pthread_mutex_lock(&wifi_proof_lock);
                int fresh=!s->network_changed && s->wifi_gateway && s->wifi_local==net->ip && now>=s->wifi_observed &&
                    now-s->wifi_observed<=15000000 && gnb_wifi_notice_update(&p->notice,
                        net->ip,gnb_ntohll(f->data.src_ts_usec),now);
                if (fresh && !s->network_changed) gnb_wifi_register(&p->member,id,p->notice.stamp);
                pthread_mutex_unlock(&wifi_proof_lock);
                if (!fresh) continue;
                if (proof.kind==LAN_BEACON) {
                    WIFI_TRACE(n,"signed-registration");
                    continue;
                }
                WIFI_TRACE(n,proof.kind==LAN_JOIN?"signed-join":"signed-present");
#else
                if (proof.kind!=LAN_JOIN) continue;
#endif
                unsigned slot=(unsigned)(net-s->nets);
                if (proof.kind==LAN_JOIN && !lan_fresh(s->replied[slot],s->tick,1)) {
                    s->replied[slot]=s->tick;
                    (void)lan_emit(c,s,net,NULL,NULL,LAN_PRESENT,0);
                }
                continue;
            }
#endif
#ifdef GNB_OPENWRT_BUILD
            if (!net->candidate_only || !lan_mac_ok(net->mac) || !lan_neighbor(net,ip,proof.mac)) continue;
#endif
            uint64_t stamp=gnb_ntohll(f->data.src_ts_usec), observed=gnb_timestamp_usec();
#ifdef __ANDROID__
            lan_beacon_hint prev=p->hint;
#endif
#if defined(__ANDROID__) || defined(GNB_IOS_BUILD)
            if (proof.ready==2 && stamp && (stamp>observed?stamp-observed:observed-stamp)<=5000000) {
                unsigned slot=(unsigned)(net-s->nets);
                if (!lan_fresh(s->replied[slot],s->tick,1)) {
                    s->replied[slot]=s->tick;
                    (void)lan_emit(c,s,net,NULL,NULL,LAN_PRESENT,0);
                }
            }
#endif
            int probe=lan_beacon_observe(&p->hint,ip,a.sin_port,proof.mac,stamp,observed);
#ifdef __ANDROID__
            /* A signed, non-replayed directed Wi-Fi broadcast can refresh the
             * UI independently of the probe cooldown. No LAN_PING or mark. */
            if (p->hint.stamp==prev.stamp) { WIFI_TRACE(n,"stale-beacon"); continue; }
            WIFI_TRACE(n,"signed-beacon");
            int same=prev.ip==ip && prev.port==a.sin_port && !memcmp(prev.mac,proof.mac,6);
            pthread_mutex_lock(&wifi_proof_lock);
            if (gnb_wifi_notice_update(&p->notice,net->ip,stamp,observed) &&
                !s->network_changed && s->wifi_local==net->ip && s->wifi_gateway)
                gnb_wifi_register(&p->member,id,p->notice.stamp);
            /* An authenticated on-link router can announce its own MAC
             * when the OS hides ARP. Use it only for discovery matching. */
            if (!s->network_changed && ip==s->wifi_gateway && s->wifi_local==net->ip &&
                !lan_mac_ok(s->gateway_mac)) memcpy(s->gateway_mac,proof.mac,6);
            int trusted=same && p->verified_beacon && p->verified_beacon==p->display.last_beacon &&
                p->display.local==net->ip && observed>=p->verified_beacon &&
                observed-p->verified_beacon<=14000000;
            gnb_wifi_beacon(&p->display,net->ip,ip,observed,same);
            pthread_mutex_unlock(&wifi_proof_lock);
            wifi_refresh(c,n,p,observed);
            int first=!same || stamp-prev.stamp>14000000;
            lan_identity network={0};
            if (first || probe || trusted) network=wifi_identity(s,net,observed);
            if (network.mask && !lan_mac_ok(s->gateway_mac)) memcpy(s->gateway_mac,network.gateway,6);
            if (trusted && !first) lan_known_save(&wifi_known,network,c->local_node->uuid64,
                c->local_node->public_key,id,n->public_key,ip,a.sin_port,proof.mac,observed);
            if (first) {
                p->retry=(lan_retry){0};
                p->hint.last_probe=0;
                if (!prev.stamp && lan_known_sender(&wifi_known,network,
                    c->local_node->uuid64,c->local_node->public_key,id,n->public_key,
                    ip,a.sin_port,proof.mac,observed)) {
                    probe=1;
                    p->hint.last_probe=observed;
                    WIFI_TRACE(n,"known-signed-sender");
                }
            }
            if (probe) {
                lan_memory_entry *entry=lan_remember(&s->memory,network,id,ip,a.sin_port,proof.mac,observed);
                if (trusted) WIFI_TRACE(n,"known-peer-saved");
                WIFI_TRACE(n,network.mask?"network-keyed":"network-unknown");
                if (p->retry.sent && p->display.pong>=p->retry.sent) {
                    p->retry=(lan_retry){0};
                    if (entry) entry->failures=0;
                }
                /* Only an actual send consumes a retry. */
                if (lan_retry_due(&p->retry,network,observed)) {
                    int result=lan_probe_beacon(c,n,a);
                    if (result>0) {
                        lan_retry_sent(&p->retry,entry,observed);
                        WIFI_TRACE(n,"candidate-sent");
                    }
                    else if (result<0) {
                        p->retry=(lan_retry){0};
                        if (entry) entry->failures=0;
                    }
                } else WIFI_TRACE(n,"candidate-backoff");
            }
#else
            if (probe) lan_probe_beacon(c,n,a);
#endif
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
    int changed=disabled || count!=s->count || memcmp(nets,s->nets,count*sizeof(*nets));
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
    pthread_mutex_lock(&wifi_proof_lock);
    changed=changed || s->network_changed;
    pthread_mutex_unlock(&wifi_proof_lock);
#endif
    if (changed) {
        s->network_since=disabled?0:gnb_timestamp_usec();
    }
    if (resume || changed) {
        memset(s->gateway_mac,0,sizeof(s->gateway_mac));
        lan_close(s);
#ifdef __ANDROID__
        pthread_mutex_lock(&wifi_proof_lock);
#endif
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
        /* Scheduling pauses invalidate proofs, not the network session. */
        for (size_t j=0;j<c->ctl_block->node_zone->node_num;j++) {
            gnb_wifi_member member=s->peers[j].member;
            memset(&s->peers[j],0,sizeof(lan_peer));
            if (!changed && !s->network_changed) s->peers[j].member=member;
        }
        if (s->network_changed && !changed) {
            changed=1;
            s->network_since=gnb_timestamp_usec();
            memset(s->gateway_mac,0,sizeof(s->gateway_mac));
        }
        s->network_changed=0;
#else
#ifdef GNB_IOS_BUILD
        pthread_mutex_lock(&ios_display_lock);
#endif
        memset(s->peers,0,c->ctl_block->node_zone->node_num*sizeof(lan_peer));
#ifdef GNB_IOS_BUILD
        pthread_mutex_unlock(&ios_display_lock);
#endif
#endif
#ifdef __ANDROID__
        pthread_mutex_unlock(&wifi_proof_lock);
#endif
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
        s->checks=0;
        if (disabled) {
            memset(&s->memory,0,sizeof(s->memory));
            memset(&wifi_known,0,sizeof(wifi_known));
        }
#endif
        memcpy(s->nets,nets,sizeof(nets));
        s->count=count;
        s->announce=0;
        memset(s->replied,0,sizeof(s->replied));
        memset(s->followup,0,sizeof(s->followup));
        if (changed) memset(s->mobile_sent,0,sizeof(s->mobile_sent));
        s->dirty=1;
    }
#if defined(__ANDROID__) && defined(GNB_WIFI_LABEL_DIAG)
    if (resume || !(now%10)) wifi_stage(disabled?"disabled":!count?"no-interface":
        s->fd<0?"opening":"listening");
#endif
    if (count==1 && (changed || resume) && lan_valid_subnet(s->nets)) {
#if defined(__ANDROID__) && defined(GNB_LAN_HINTS)
        lan_identity identity=wifi_identity(s,s->nets,gnb_timestamp_usec());
        if (identity.mask) memcpy(s->gateway_mac,identity.gateway,6);
#elif defined(__APPLE__)
        s->router=0;
        __atomic_store_n(&s->gateway_status,lan_gateway_mac(s->nets,s->gateway_mac,&s->router),__ATOMIC_RELAXED);
#elif defined(_WIN32)
        lan_gateway_mac(s->nets,s->gateway_mac);
#endif
    }
    if (disabled || !count || (s->fd<0 && !lan_open(s,LAN_PORT))) {
        if (s->dirty) lan_report(c,s,path);
        s->dirty=0;
        return;
    }
    int regular=!lan_fresh(s->announce,now,5);
    s->entering=!s->announce;
    for (unsigned i=0;i<count;i++) {
            if (s->followup[i]) {
                if (lan_fresh(s->followup[i],now,3)) continue;
                s->followup[i]=0;
            } else if (!regular) continue;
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
    s->entering=0;
    if (regular) s->announce=now;
#if (defined(__ANDROID__) || defined(GNB_IOS_BUILD)) && defined(GNB_LAN_HINTS)
    lan_mobile_tick(c,s);
#endif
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
