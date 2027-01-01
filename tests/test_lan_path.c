/* In-memory two-node link. Real signed beacons, challenges and LAN_PING.
 * Only packet delivery, kernel neighbour evidence and outbound PONG are fake. */
#include <assert.h>
#include <errno.h>
#include <string.h>
#include "gnb.h"
#include "gnb_node.h"
#include "gnb_lan_platform.h"
#include "gnb_log.h"
#ifdef NDEBUG
#error Assertions required
#endif

static struct {
    unsigned char bytes[2048];
    int size;
    struct sockaddr_in src,dst;
    unsigned ingress;
} wire;
#ifdef GNB_OPENWRT_BUILD
static unsigned mock_ttl=1;
#endif
static int direct=1, arp=1;
static int mock_neighbor(const lan_net *n,uint32_t ip,const unsigned char *mac) {
    return direct && arp && n->index==7 && mac[5]==(ip&255);
}
static int mock_recv(int fd,unsigned char *buf,int cap,struct sockaddr_in *a,lan_ingress *in) {
    if (!wire.size || (unsigned)fd==ntohl(wire.src.sin_addr.s_addr)%256) return -1;
    int n=wire.size;
    assert(n<=cap);
    memcpy(buf,wire.bytes,n);
    *a=wire.src;
#ifdef GNB_OPENWRT_BUILD
    in->ttl=mock_ttl;
#endif
    in->index=wire.ingress;
    in->destination=ntohl(wire.dst.sin_addr.s_addr);
    wire.size=0;
    return n;
}
static int mock_send(int fd,const void *buf,int len,int flags,const struct sockaddr *a,socklen_t alen) {
    (void)flags;(void)alen;
    assert(!wire.size && len<=(int)sizeof(wire.bytes));
    memcpy(wire.bytes,buf,len);
    wire.src.sin_family=AF_INET;
    wire.src.sin_addr.s_addr=htonl(0xc0a80100u+fd);
    wire.src.sin_port=htons(8998);
    wire.dst=*(const struct sockaddr_in*)a;
    wire.size=len;
    wire.ingress=7;
    return len;
}
#define lan_neighbor mock_neighbor
#define lan_recv mock_recv
#define sendto mock_send
#undef GNB_LOG3
#define GNB_LOG3(...) ((void)0)
#include "../src/gnb_node_worker.c"
#undef sendto
#undef lan_recv
#undef lan_neighbor

#include "../src/gnb_android_wifi_proof.h"
static int pongs;
int gnb_proxy_ingress_open(void) {return 0;}
int gnb_send_to_node(gnb_core_t *c,gnb_node_t *n,gnb_payload16_t *p,unsigned char bits) {
    assert(p->sub_type==PAYLOAD_SUB_TYPE_PONG && bits==GNB_ADDR_TYPE_IPV4);
    pongs++;
    return 0;
}

typedef struct {
    gnb_core_t c;
    gnb_conf_t conf;
    gnb_ctl_block_t ctl;
    gnb_node_t local,*peer;
    gnb_worker_t worker;
    node_worker_ctx_t ctx;
    unsigned char secret[64],payload[2048];
    lan_state *s;
} host;

static void setup(host *h, int id) {
    unsigned char seed[32]={0};
    seed[0]=id;
    h->local.uuid64=id;
    h->local.tun_addr4.s_addr=htonl(0x0a000001u+id);
    h->local.tun_netmask_addr4.s_addr=htonl(0xffffff00);
    h->c.local_node=&h->local;
    h->c.conf=&h->conf;
    h->conf.udp4_ports[0]=9000+id;
    h->c.ed25519_private_key=h->secret;
    h->c.ed25519_public_key=h->local.public_key;
    ed25519_create_keypair(h->local.public_key,h->secret,seed);
    h->c.ctl_block=&h->ctl;
    h->ctl.node_zone=calloc(1,sizeof(*h->ctl.node_zone)+sizeof(gnb_node_t));
    h->ctl.node_zone->node_num=1;
    h->peer=h->ctl.node_zone->node;
    h->peer->uuid64=3-id;
    h->c.heap=gnb_heap_create(256);
    h->c.uuid_node_map=gnb_hash32_create(h->c.heap,32);
    GNB_HASH32_UINT64_SET(h->c.uuid_node_map,h->peer->uuid64,h->peer);
    h->s=calloc(1,sizeof(lan_state)+sizeof(lan_peer));
    h->worker.ctx=&h->ctx;
    h->c.node_worker=&h->worker;
    h->ctx.node_frame_payload=(void*)h->payload;
    h->ctx.lan=h->s;
    h->ctx.now_time_sec=h->s->tick=100;
    h->s->fd=id;
    h->s->count=1;
    h->s->nets[0]=(lan_net){0xc0a80100u+id,0xffffff00,7,{2,1,2,3,4,id}};
}
static void beacon(host *h) {
    assert(lan_emit(&h->c,h->s,h->s->nets,NULL,NULL,LAN_BEACON,0));
}
static void query(host *a,host *b) {
    lan_peer *p=a->s->peers;
    p->challenge=lan_nonce();
    p->issued=a->s->tick;
    assert(p->challenge && lan_emit(&a->c,a->s,a->s->nets,a->peer,p,LAN_QUERY,p->challenge));
    lan_receive(&b->c,b->s);
    lan_receive(&a->c,a->s);
    assert(!wire.size);
}
static void native_ping(host *b) {
    gnb_worker_in_data_t *in=calloc(1,sizeof(*in)+wire.size);
    in->node_addr_st.addr_type=AF_INET;
    in->node_addr_st.addr.in=wire.src;
    memcpy(&in->payload_st,wire.bytes,wire.size);
    assert(in->payload_st.sub_type==PAYLOAD_SUB_TYPE_LAN_PING);
    handle_ping_frame(&b->c,in);
    free(in);
}
/* Run the real wire encoder, signature check and notice clock for two
 * ordinary and two masked interfaces. No device data or trusted clocks. */
static void mobile_registration(void) {
    static host senders[4];
    gnb_wifi_notice seen[4]={0};
    uint64_t sent[4]={0};
    uint32_t local=0xc0a80107;
    for (int i=0;i<4;i++) {
        host *h=&senders[i];
        h->s=calloc(1,sizeof(lan_state));
        assert(h->s);
        h->s->fd=i+1;
        h->s->nets[0]=(lan_net){0xc0a80101u+i,0xffffff00,7,{2,1,2,3,4,1+i}};
        h->local.uuid64=181+i;
        h->c.local_node=&h->local;
        h->c.conf=&h->conf;
        h->conf.udp4_ports[0]=9016;
        unsigned char seed[32]={0};
        seed[0]=i+1;
        h->c.ed25519_private_key=h->secret;
        h->c.ed25519_public_key=h->local.public_key;
        ed25519_create_keypair(h->local.public_key,h->secret,seed);
        if (i>=2) memset(senders[i].s->nets[0].mac,0,6);
    }
    for (unsigned sec=100;sec<=280;sec++) {
        for (int i=0;i<4;i++) {
            host *h=&senders[i];
            uint64_t now=(uint64_t)sec*1000000;
            /* Legacy six-second senders must still interoperate. */
            int kind=!sent[i]?LAN_JOIN:sec-sent[i]>=6?LAN_PRESENT:0;
            if (kind) {
                assert(kind==(sec==100 ? LAN_JOIN : LAN_PRESENT));
                if (i<2) kind=LAN_BEACON;
                assert(lan_emit(&h->c,h->s,h->s->nets,NULL,NULL,kind,0));
                sent[i]=sec;
                gnb_payload16_t *header=(void*)wire.bytes;
                discover_lan_in_frame_t *f=(void*)header->data;
                lan_proof proof;
                memcpy(&proof,f->data.attachment,sizeof(proof));
                assert(proof.kind==kind && !proof.target && !proof.nonce && !proof.ready);
                assert((!!lan_mac_ok(proof.mac))==(i<2));
                assert(ed25519_verify(f->src_sign,(void *)&f->data,sizeof(f->data),h->local.public_key));
                wire.size=0;
                /* One dropped renewal for each sender. */
                if (sec!=112+6u*(unsigned)i)
                    assert(gnb_wifi_notice_update(&seen[i],local,now,now));
            }
            assert(gnb_wifi_notice_live(seen[i],local,now));
            assert(!gnb_wifi_notice_live(seen[i],local+1,now));
        }
    }
    for (int i=0;i<4;i++) {
        assert(!gnb_wifi_notice_live(seen[i],local,295000000));
        free(senders[i].s);
    }
    assert(!lan_mobile_due(100,99));
    uint64_t first=0;
    unsigned attempts=0;
    for (unsigned t=100;t<3700;t++) {
        if (!lan_mobile_due(first,t)) continue;
        assert(t==100 || t==102);
        first=first?UINT64_MAX:t;
        attempts++;
    }
    assert(attempts==2);
    puts("PASS mobile: two entry attempts, no periodic renewals for one hour");
    puts("PASS four senders: 180s notice lifetime, lost renewal, local IP change and expiry");
}

int main(void) {
    mobile_registration();
    static host a,b;
    setup(&a,1);setup(&b,2);
    assert(lan_registration_only(LAN_BEACON,128));
    assert(!lan_registration_only(LAN_BEACON,127));
    assert(!lan_registration_only(LAN_JOIN,128));
    assert(!lan_registration_only(LAN_BEACON,0));
    unsigned char tag[16],other[16];
    assert(!lan_site(a.s,a.peer,1,tag));
    memset(a.peer->shared_secret,7,32);
    memset(b.peer->shared_secret,7,32);
    assert(!lan_site(a.s,a.peer,1,tag));
    memcpy(a.s->gateway_mac,a.s->nets[0].mac,6);
    memcpy(b.s->gateway_mac,a.s->gateway_mac,6);
    assert(lan_site(a.s,a.peer,1,tag) && lan_site(b.s,b.peer,1,other) && !memcmp(tag,other,16));
    assert(lan_site(b.s,b.peer,2,other) && memcmp(tag,other,16));
    b.s->gateway_mac[5]++;
    assert(lan_site(b.s,b.peer,1,other) && memcmp(tag,other,16));
    b.s->gateway_mac[5]--;
    b.s->nets[0].ip^=256;
    assert(lan_site(b.s,b.peer,1,other) && memcmp(tag,other,16));
    b.s->nets[0].ip^=256;
    b.peer->shared_secret[0]++;
    assert(lan_site(b.s,b.peer,1,other) && memcmp(tag,other,16));
    puts("PASS LAN identity: gateway, subnet, peer, message, unknown and registration-only TTL");
    a.s->network_since=gnb_timestamp_usec()-1;
    uint64_t stamp=prepare_signed_ping(&a.c,a.peer,&a.ctx);
    node_ping_frame_t *ping=(void*)a.ctx.node_frame_payload->data;
    assert(ed25519_verify(ping->src_sign,(void*)&ping->data,sizeof(ping->data),a.local.public_key));
    assert(lan_change(ping->data.attachment,stamp,stamp)==a.s->network_since);
    assert(!memcmp(ping->data.attachment+140,"NET1",4));
    assert(!lan_change(ping->data.attachment,stamp,stamp+5000001));
    assert(!lan_change(ping->data.attachment,a.s->network_since-1,a.s->network_since));
    ping->data.attachment[133]^=1;
    assert(!ed25519_verify(ping->src_sign,(void*)&ping->data,sizeof(ping->data),a.local.public_key));
    a.s->network_since=0;
    prepare_signed_ping(&a.c,a.peer,&a.ctx);
    assert(!lan_change(ping->data.attachment,stamp,stamp));
    puts("PASS signed network change: tamper, stale, future and legacy");
    memcpy(a.peer->public_key,b.local.public_key,32);
    memcpy(b.peer->public_key,a.local.public_key,32);
    lan_state *s=b.s;
    lan_peer *p=s->peers;
    assert(!lan_match(s,0xc0a80102,7) && !lan_match(s,0xc0a801ff,7));
    assert(!lan_match(s,0xc0a80100,7) && !lan_match(s,0x08080808,7));
    assert(!lan_match(s,0xc0a80201,7) && !lan_match(s,0xc0a80101,8));
    s->nets[1]=s->nets[0];s->nets[1].index=8;s->count=2;
    assert(!lan_match(s,0xc0a80101,7)); /* ambiguous overlapping networks */
    assert(!lan_subnet_match(s,0xc0a80101,7));
    s->count=1;
    /* Cold start with no shared history. A MAC-less mobile JOIN can
     * solicit a beacon, never create a peer entry or cause a reply loop. */
    lan_net mobile=a.s->nets[0];
    memset(mobile.mac,0,6);
    assert(lan_emit(&a.c,a.s,&mobile,NULL,NULL,LAN_JOIN,0));
    wire.bytes[wire.size-1]^=1;
    lan_receive(&b.c,s);
    assert(!wire.size && !p->index && !s->replied[0]);
    assert(lan_emit(&a.c,a.s,&mobile,NULL,NULL,LAN_JOIN,0));
    wire.dst.sin_addr.s_addr=htonl(s->nets[0].ip);
    lan_receive(&b.c,s);
    assert(!wire.size && !s->replied[0]);
    assert(lan_emit(&a.c,a.s,&mobile,NULL,NULL,LAN_JOIN,0));
    lan_receive(&b.c,s);
    assert(wire.size && !p->index && s->followup[0]==100);
    lan_receive(&a.c,a.s);
    assert(!wire.size && a.s->peers[0].index && !lan_ready(a.s->peers,100));
    assert(lan_emit(&a.c,a.s,&mobile,NULL,NULL,LAN_JOIN,0));
    lan_receive(&b.c,s);
    assert(!wire.size && !p->index);
    s->replied[0]=0;
    a.s->entering=1;
    beacon(&a);
    a.s->entering=0;
    lan_receive(&b.c,s);
    assert(wire.size && p->index && !lan_ready(p,100));
    lan_receive(&a.c,a.s);
    assert(!wire.size);
    memset(p,0,sizeof(*p));
    memset(a.s->peers,0,sizeof(*p));
    puts("PASS signed LAN entry: mobile and wired, invalid signature, unicast, coalescing, no loop or verdict");
    lan_net saved=s->nets[0];
#if defined(GNB_OPENWRT_BUILD) && !defined(GNB_NO_PROBE)
    /* A guest bridge may supply signed hints, never a LAN verdict. */
    s->nets[0].candidate_only=1;
    assert(!lan_match(s,0xc0a80101,7) && lan_can_announce(s,s->nets));
    s->count=2;
    assert(!lan_can_announce(s,s->nets));
    s->count=1;
    assert(!lan_emit(&b.c,s,s->nets,b.peer,p,LAN_QUERY,17));
    assert(!lan_emit(&b.c,s,s->nets,b.peer,p,LAN_ACK,17));
    gnb_utc_table_t table;
    assert(gnb_utc_init(&table)==GNB_UTC_OK);
    b.c.utc_policy=&table;
    struct sockaddr_in candidate={.sin_family=AF_INET,.sin_port=htons(9001)};
    candidate.sin_addr.s_addr=htonl(0xc0a80101u);
    assert(lan_candidate_allowed(&b.c,b.peer,candidate));
    gnb_utc_policy_t export={.peer_id=1,.pair_id=17,.pair_gen=1,.mode=GNB_UTC_EXPORT,
        .expires_at=time(NULL)+120,.endpoint={.family=4,.port=9002,.address={192,168,1,1}}};
    struct timespec tick;
    assert(!clock_gettime(CLOCK_MONOTONIC,&tick));
    export.deadline_tick=tick.tv_sec+120;
    assert(!gnb_utc_apply(&table,1,&export,1));
    assert(!lan_candidate_allowed(&b.c,b.peer,candidate));
    beacon(&a);lan_receive(&b.c,s);assert(!p->hint.stamp);
    gnb_utc_policy_t native={.peer_id=1,.pair_id=17,.pair_gen=2,.mode=GNB_UTC_DIRECT};
    assert(!gnb_utc_apply(&table,2,&native,1));
    assert(gnb_utc_managed_peer(&table,1) && gnb_utc_action(&b.c,1)==GNB_UTC_NATIVE);
    assert(!lan_allowed(&b.c,b.peer)); /* no strict LAN promotion */
    struct sockaddr_in retired=candidate;
    retired.sin_port=htons(9002);
    assert(!lan_candidate_allowed(&b.c,b.peer,retired));
    assert(lan_candidate_allowed(&b.c,b.peer,candidate));
    b.peer->node_relay_mode=GNB_NODE_RELAY_FORCE;
    assert(!lan_candidate_allowed(&b.c,b.peer,candidate));
    b.peer->node_relay_mode=0;
    b.peer->type=GNB_NODE_TYPE_STATIC_FWD;
    assert(!lan_candidate_allowed(&b.c,b.peer,candidate));
    b.peer->type=0;
    mock_ttl=2;
    beacon(&a);lan_receive(&b.c,s);assert(!p->hint.stamp);
    mock_ttl=1;arp=0;
    beacon(&a);lan_receive(&b.c,s);assert(!p->hint.stamp);
    arp=1;direct=0;
    beacon(&a);lan_receive(&b.c,s);assert(!p->hint.stamp);
    direct=1;
    beacon(&a);wire.bytes[wire.size-1]^=1;lan_receive(&b.c,s);assert(!p->hint.stamp);
    beacon(&a);lan_receive(&b.c,s);
    assert(p->hint.stamp && !p->index && !lan_ready(p,100) && !wire.size);
    b.conf.direct_forwarding=1;
    b.conf.udp4_socket_num=1;
    b.c.udp_ipv4_sockets[0]=2;
    b.ctx.node_frame_payload->type=GNB_PAYLOAD_TYPE_NODE;
    p->hint.stamp-=5000000; /* simulate the preceding beacon, without sleeping */
    beacon(&a);lan_receive(&b.c,s);
    assert(wire.size && wire.dst.sin_port==htons(9001));
    assert(((gnb_payload16_t*)wire.bytes)->sub_type==PAYLOAD_SUB_TYPE_PING);
    assert(!p->index && !p->hits && !lan_ready(p,100) && !b.peer->udp_sockaddr4.sin_port);
    wire.size=0;
    p->hint.stamp-=5000000;
    beacon(&a);lan_receive(&b.c,s);assert(!wire.size); /* probe cooldown */
    assert(!gnb_utc_block_peer(&table,1));
    assert(!lan_candidate_allowed(&b.c,b.peer,candidate));
    lan_probe_beacon(&b.c,b.peer,candidate);
    assert(!wire.size && !lan_ready(p,100));
    b.c.utc_policy=NULL;
    gnb_utc_destroy(&table);
    memset(p,0,sizeof(*p));
    s->nets[0]=saved;
#endif
    memset(s->nets[0].mac,0,6);
    s->nets[0].mac[0]=2; /* Apple redaction, never a verified neighbour */
    assert(lan_subnet_match(s,0xc0a80101,7));
    assert(!lan_match(s,0xc0a80101,7));
    beacon(&a);lan_receive(&b.c,s);assert(!p->index && !lan_ready(p,s->tick));
    s->nets[0]=saved;
    beacon(&a);wire.ingress=8;lan_receive(&b.c,s);assert(!p->index);
    beacon(&a);wire.dst.sin_addr.s_addr=htonl(s->nets[0].ip);lan_receive(&b.c,s);assert(!p->index);
    beacon(&a);wire.bytes[wire.size-1]^=1;lan_receive(&b.c,s);assert(!p->index);
    beacon(&a);wire.src.sin_addr.s_addr=htonl(0xc0a80103);lan_receive(&b.c,s);assert(!p->index);
    b.peer->node_relay_mode=GNB_NODE_RELAY_FORCE;
    beacon(&a);lan_receive(&b.c,s);assert(!p->index);
    b.peer->node_relay_mode=0;
    beacon(&a);lan_receive(&b.c,s);assert(p->index && !lan_ready(p,100));
    beacon(&b);lan_receive(&a.c,a.s);
    direct=0;query(&a,&b);assert(!a.s->peers[0].hits); /* routed VLAN */
    direct=1;arp=0;query(&b,&a);assert(!p->hits); /* no ARP */
    arp=1;p->mac[5]=99;query(&a,&b);assert(!a.s->peers[0].hits); /* proxy ARP */
    p->mac[5]=1;
    for (int i=0;i<3;i++) query(&a,&b);
    assert(!lan_ready(a.s->peers,100) && !lan_ready(p,100)); /* asymmetric */
    for (int i=0;i<3;i++) query(&b,&a);
    query(&a,&b);
    assert(lan_ready(a.s->peers,100) && lan_ready(p,100));
    assert(!lan_ack(p,p->accepted,1,100)); /* replay */
    assert(!lan_ready(p,105) && !lan_ready(p,99));
    assert(!b.peer->udp_addr_status && !b.peer->udp_sockaddr4.sin_port);
    lan_notify(&a.c,a.s,a.peer,a.s->peers);
    wire.bytes[wire.size-1]^=1;native_ping(&b);wire.bytes[wire.size-1]^=1;
    assert(!pongs);
    direct=0;native_ping(&b);direct=1;
    assert(!pongs);
    native_ping(&b);
    assert(pongs==1 && b.peer->udp_addr_status==GNB_NODE_STATUS_IPV4_PING);
    assert(b.peer->udp_sockaddr4.sin_port==htons(9001) && b.peer->udp_sockaddr4.sin_addr.s_addr==htonl(0xc0a80101));
    native_ping(&b);assert(pongs==1);
    lan_state control={.fd=-1};
    assert(lan_open(&control,0));
    int ttl=0; socklen_t len=sizeof(ttl);
    assert(!getsockopt(control.fd,IPPROTO_IP,IP_TTL,&ttl,&len) && ttl==1);
    /* Exercise kernel metadata on an ephemeral loopback port. No packet
     * leaves the machine. A real local datagram cannot qualify as LAN. */
    struct sockaddr_in local={0},src={0};
    len=sizeof(local);
    assert(!getsockname(control.fd,(struct sockaddr*)&local,&len));
    local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    char marker=1;
    assert(sendto(control.fd,&marker,1,0,(struct sockaddr*)&local,sizeof(local))==1);
    lan_ingress ingress={0};
    unsigned char received[4];
    fd_set readset;
    FD_ZERO(&readset);
    FD_SET(control.fd,&readset);
    struct timeval timeout={1,0};
    assert(select(control.fd+1,&readset,NULL,NULL,&timeout)==1);
    assert(lan_recv(control.fd,received,sizeof(received),&src,&ingress)==1);
    assert(ingress.index && ingress.destination==INADDR_LOOPBACK);
    assert(!lan_match(s,ingress.destination,ingress.index));
    char ifname[IF_NAMESIZE];
    unsigned char mac[6]={0};
    assert(if_indextoname(ingress.index,ifname) && !lan_physical(ifname,mac));
    lan_close(&control);
    /* Discovery may go away; the learned endpoint belongs to GNB. */
    char dir[]="/tmp/gnb-lan-XXXXXX",path[256];
    assert(mkdtemp(dir));
    snprintf(b.conf.conf_dir,sizeof(b.conf.conf_dir),"%s",dir);
    snprintf(path,sizeof(path),"%s/lan.disabled",dir);
    FILE *off=fopen(path,"w"); assert(off); fclose(off);
    s->fd=-1;
    s->announce=100;
    lan_tick(&b.c,s,101);
    assert(!s->count && !p->index && !lan_ready(p,101));
    assert(b.peer->udp_sockaddr4.sin_port==htons(9001));
    unlink(path);
    snprintf(path,sizeof(path),"%s/lan.status",dir);
    unlink(path);
    assert(!rmdir(dir));
    free(a.s);free(b.s);free(a.ctl.node_zone);free(b.ctl.node_zone);
    gnb_heap_release(a.c.heap);gnb_heap_release(b.c.heap);
    puts("Strict LAN: signed bilateral discovery, false LAN rejection and native LAN_PING passed");
}
