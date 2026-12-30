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
int main(void) {
    static host a,b;
    setup(&a,1);setup(&b,2);
    memcpy(a.peer->public_key,b.local.public_key,32);
    memcpy(b.peer->public_key,a.local.public_key,32);
    lan_state *s=b.s;
    lan_peer *p=s->peers;
    assert(!lan_match(s,0xc0a80102,7) && !lan_match(s,0xc0a801ff,7));
    assert(!lan_match(s,0xc0a80100,7) && !lan_match(s,0x08080808,7));
    assert(!lan_match(s,0xc0a80201,7) && !lan_match(s,0xc0a80101,8));
    s->nets[1]=s->nets[0];s->nets[1].index=8;s->count=2;
    assert(!lan_match(s,0xc0a80101,7)); /* ambiguous overlapping networks */
    s->count=1;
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
