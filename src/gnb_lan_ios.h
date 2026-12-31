/* PacketTunnel uses BSD IPv4 routing evidence only when iOS exposes it.
 * Never substitute a router BSSID, a synthetic MAC or the tunnel address. */
#pragma once
#include <TargetConditionals.h>
#include <sys/sysctl.h>
#include <net/if_dl.h>
#include <net/if_types.h>

static int lan_physical(const char *name, unsigned char *mac) {
    (void)mac;
    return TARGET_OS_IOS && !TARGET_OS_SIMULATOR && !strcmp(name,"en0");
}

/* Darwin NET_RT_FLAGS IPv4 messages, version 5. The iOS SDK exposes the
 * sysctl MIB but omits net/route.h. Parse only the known 92-byte header and
 * fixed IPv4 destination followed by an AF_LINK gateway. No raw sockets. */
static int lan_ios_route(const unsigned char *data, size_t left, const lan_net *net,
                         uint32_t ip, const unsigned char *mac) {
    enum { header=92, up_host_llinfo=0x405, gateway_reject_static_blackhole=0x180a };
    int matches=0;
    while (left) {
        if (left<header) return 0;
        uint16_t size,index;
        uint32_t flags,addrs;
        memcpy(&size,data,2);
        memcpy(&index,data+4,2);
        memcpy(&flags,data+8,4);
        memcpy(&addrs,data+12,4);
        if (size<header || size>left || data[2]!=5) return 0;
        if ((addrs&1) && size>=header+sizeof(struct sockaddr_in)) {
            struct sockaddr_in dst;
            memcpy(&dst,data+header,sizeof(dst));
            if (dst.sin_family==AF_INET && dst.sin_addr.s_addr==htonl(ip)) {
                if (++matches!=1 || index!=net->index || dst.sin_len!=sizeof(dst) ||
                    !(addrs&2) || (flags&up_host_llinfo)!=up_host_llinfo ||
                    (flags&gateway_reject_static_blackhole)) return 0;
                const unsigned char *dl=data+header+sizeof(dst);
                size_t room=size-header-sizeof(dst);
                uint16_t link_index;
                if (room<14 || dl[0]>room || dl[0]<14+dl[5] || dl[1]!=AF_LINK ||
                    dl[6]!=6 || memcmp(dl+8+dl[5],mac,6)) return 0;
                memcpy(&link_index,dl+2,2);
                if (link_index!=index) return 0;
            }
        }
        data+=size;
        left-=size;
    }
    return matches==1;
}

static int lan_ios_source(const lan_net *net, uint32_t ip) {
    /* Confirm the actual unscoped route source as well as the ARP entry.
     * connect on this datagram socket sends no packet. */
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0) return 0;
    struct sockaddr_in to={.sin_len=sizeof(to),.sin_family=AF_INET,.sin_port=htons(8998)};
    to.sin_addr.s_addr=htonl(ip);
    struct sockaddr_in local={0};
    socklen_t len=sizeof(local);
    int ok=!connect(fd,(struct sockaddr*)&to,sizeof(to)) &&
        !getsockname(fd,(struct sockaddr*)&local,&len) && local.sin_addr.s_addr==htonl(net->ip);
    close(fd);
    return ok;
}

static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) {
    if (!lan_ios_source(net,ip)) return 0;
    int ok;
    int mib[]={CTL_NET,PF_ROUTE,0,AF_INET,NET_RT_FLAGS,0x400};
    size_t size=0;
    if (sysctl(mib,6,NULL,&size,NULL,0) || !size || size>1024*1024) return 0;
    unsigned char *data=malloc(size);
    if (!data) return 0;
    ok=!sysctl(mib,6,data,&size,NULL,0) && lan_ios_route(data,size,net,ip,mac);
    free(data);
    return ok;
}

#include "gnb_lan_hint.h"
typedef lan_beacon_hint lan_ios_hint;
#define lan_ios_observe lan_beacon_observe
