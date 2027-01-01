#pragma once
/* The discovery socket is separate from all GNB transport sockets. Missing
 * interface, route or neighbour information always means "unverified". */
#if defined(_WIN32)
#include <iphlpapi.h>
#include <netioapi.h>
#include <mswsock.h>
#else
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <ifaddrs.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <linux/rtnetlink.h>
#include <net/if_arp.h>
#include <dirent.h>
#elif defined(__APPLE__) && !defined(GNB_IOS_BUILD)
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>
#include <IOKit/IOKitLib.h>
#endif

typedef struct {
    uint32_t ip, mask; /* host order */
    unsigned index;
    unsigned char mac[6];
#ifdef GNB_OPENWRT_BUILD
    unsigned char candidate_only;
#endif
} lan_net;

typedef struct {
    unsigned index;
    uint32_t destination;
#if defined(GNB_IOS_BUILD) || defined(GNB_OPENWRT_BUILD) || defined(__ANDROID__)
    unsigned char ttl;
#endif
} lan_ingress;

static int lan_mac_ok(const unsigned char *mac) {
    static const unsigned char zero[6]={0};
    static const unsigned char masked[6]={2,0,0,0,0,0};
    return !(mac[0]&1) && memcmp(mac,zero,6) && memcmp(mac,masked,6);
}

#if defined(__linux__) && !defined(__ANDROID__)
static int lan_device(const char *name) {
    char path[256];
    if (!name[0] || strlen(name)>=IF_NAMESIZE || strchr(name,'/')) return 0;
    snprintf(path,sizeof(path),"/sys/class/net/%s/device",name);
    if (!access(path,F_OK)) {
        char driver[512];
        snprintf(path,sizeof(path),"/sys/class/net/%s/device/driver",name);
        ssize_t n=readlink(path,driver,sizeof(driver)-1);
        if (n<=0 || n>=(ssize_t)sizeof(driver)-1) return 0;
        driver[n]=0;
        return !strstr(driver,"virtio") && !strstr(driver,"vmxnet") &&
               !strstr(driver,"xen") && !strstr(driver,"hv_netvsc");
    }
    return 0;
}

static int lan_ether_address(const char *name, unsigned char *mac) {
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0) return 0;
    struct ifreq req={0};
    snprintf(req.ifr_name,sizeof(req.ifr_name),"%s",name);
    int ok=!ioctl(fd,SIOCGIFHWADDR,&req) && req.ifr_hwaddr.sa_family==ARPHRD_ETHER;
    if (ok) memcpy(mac,req.ifr_hwaddr.sa_data,6);
    close(fd);
    return ok;
}

static int lan_physical(const char *name, unsigned char *mac) {
    if (!lan_device(name)) {
        /* Accept a Linux LAN bridge only if every port is physical. */
        char path[256];
        snprintf(path,sizeof(path),"/sys/class/net/%s/brif",name);
        DIR *d=opendir(path);
        if (!d) return 0;
        struct dirent *e;
        int count=0;
        while ((e=readdir(d))) {
            if (e->d_name[0]=='.') continue;
            if (!lan_device(e->d_name)) { count=0; break; }
            count++;
        }
        closedir(d);
        if (!count) return 0;
    }
    return lan_ether_address(name,mac);
}

#if defined(GNB_OPENWRT_BUILD) && !defined(GNB_NO_PROBE)
/* Only the single-port OpenWrt LAN bridge can exchange discovery hints.
 * Never grant it physical status, even if the neighbour lookup succeeds. */
static int lan_guest_bridge(const char *name, unsigned char *mac) {
    if (strcmp(name,"br-lan")) return 0;
    DIR *d=opendir("/sys/class/net/br-lan/brif");
    if (!d) return 0;
    struct dirent *e;
    int count=0, valid=0;
    errno=0;
    while ((e=readdir(d))) {
        if (!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
        if (++count>1 || strlen(e->d_name)>=IF_NAMESIZE) { valid=0; break; }
        char path[512], driver[512];
        snprintf(path,sizeof(path),"/sys/class/net/%s/device/driver",e->d_name);
        ssize_t len=readlink(path,driver,sizeof(driver)-1);
        if (len<=0 || len>=(ssize_t)sizeof(driver)-1) break;
        driver[len]=0;
        const char *base=strrchr(driver,'/');
        valid=base && !strcmp(base+1,"virtio_net");
        errno=0;
    }
    int complete=!errno && !e;
    closedir(d);
    return complete && count==1 && valid && lan_ether_address(name,mac);
}
#endif

static int lan_direct_route(const lan_net *net, uint32_t ip) {
    struct {
        struct nlmsghdr hdr;
        struct rtmsg route;
        struct rtattr dst;
        uint32_t addr;
    } req={0};
    req.hdr.nlmsg_len=sizeof(req);
    req.hdr.nlmsg_type=RTM_GETROUTE;
    req.hdr.nlmsg_flags=NLM_F_REQUEST;
    req.hdr.nlmsg_seq=1;
    req.route.rtm_family=AF_INET;
    req.route.rtm_dst_len=32;
    req.dst.rta_type=RTA_DST;
    req.dst.rta_len=RTA_LENGTH(4);
    req.addr=htonl(ip);
    int fd=socket(AF_NETLINK,SOCK_RAW,NETLINK_ROUTE);
    if (fd<0) return 0;
    struct sockaddr_nl kernel={.nl_family=AF_NETLINK};
    struct timeval tv={0,20000};
    union { struct nlmsghdr hdr; char data[4096]; } buf;
    int size=-1;
    if (!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv)) &&
        sendto(fd,&req,sizeof(req),0,(struct sockaddr*)&kernel,sizeof(kernel))==sizeof(req))
        size=recv(fd,buf.data,sizeof(buf.data),0);
    close(fd);
    if (size<(int)NLMSG_LENGTH(sizeof(struct rtmsg)) || !NLMSG_OK(&buf.hdr,size) ||
        buf.hdr.nlmsg_type!=RTM_NEWROUTE || buf.hdr.nlmsg_seq!=1) return 0;
    struct rtmsg *rt=NLMSG_DATA(&buf.hdr);
    if (rt->rtm_type!=RTN_UNICAST || rt->rtm_family!=AF_INET) return 0;
    int len=RTM_PAYLOAD(&buf.hdr);
    unsigned index=0;
    uint32_t source=0;
    for (struct rtattr *a=RTM_RTA(rt); RTA_OK(a,len); a=RTA_NEXT(a,len)) {
        if (a->rta_type==RTA_GATEWAY || a->rta_type==RTA_MULTIPATH ||
            a->rta_type==RTA_VIA || a->rta_type==RTA_ENCAP) return 0;
        if (RTA_PAYLOAD(a)!=4) continue;
        if (a->rta_type==RTA_OIF) memcpy(&index,RTA_DATA(a),4);
        if (a->rta_type==RTA_PREFSRC) memcpy(&source,RTA_DATA(a),4);
    }
    return !len && index==net->index && ntohl(source)==net->ip;
}

static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) {
    struct arpreq req={0};
    if (!lan_direct_route(net,ip) || !if_indextoname(net->index,req.arp_dev)) return 0;
    struct sockaddr_in *a=(void*)&req.arp_pa;
    a->sin_family=AF_INET;
    a->sin_addr.s_addr=htonl(ip);
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0) return 0;
    int ok=!ioctl(fd,SIOCGARP,&req) && (req.arp_flags&ATF_COM) &&
        !(req.arp_flags&(ATF_PUBL|ATF_PERM)) && req.arp_ha.sa_family==ARPHRD_ETHER &&
        !memcmp(mac,req.arp_ha.sa_data,6);
    close(fd);
    return ok;
}
#elif defined(__APPLE__) && !defined(GNB_IOS_BUILD)
static int lan_physical(const char *name, unsigned char *mac) {
    if (strncmp(name,"en",2) || !name[2] || strspn(name+2,"0123456789")!=strlen(name+2)) return 0;
    io_object_t dev=IOServiceGetMatchingService(kIOMainPortDefault,IOBSDNameMatching(kIOMainPortDefault,0,name));
    int hardware=0;
    while (dev) {
        io_object_t parent=0;
        if (IOObjectConformsTo(dev,"IOPCIDevice") || IOObjectConformsTo(dev,"IOUSBHostDevice") ||
            IOObjectConformsTo(dev,"AppleARMIODevice")) hardware=1;
        if (!hardware) IORegistryEntryGetParentEntry(dev,kIOServicePlane,&parent);
        IOObjectRelease(dev);
        dev=parent;
    }
    (void)mac; /* AF_LINK supplies the current address, including private Wi-Fi MACs. */
    return hardware;
}

/* Darwin exposes the resolved, directly attached host route and ARP entry
 * together. A gateway, proxy, static entry or unresolved link cannot pass. */
static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) {
    struct { struct rt_msghdr h; struct sockaddr_in dst; } req={0};
    req.h.rtm_msglen=sizeof(req);
    req.h.rtm_version=RTM_VERSION;
    req.h.rtm_type=RTM_GET;
    req.h.rtm_seq=1;
    req.h.rtm_addrs=RTA_DST;
    req.dst.sin_len=sizeof(req.dst);
    req.dst.sin_family=AF_INET;
    req.dst.sin_addr.s_addr=htonl(ip);
    int fd=socket(PF_ROUTE,SOCK_RAW,AF_INET);
    if (fd<0) return 0;
    struct timeval tv={0,20000};
    union { struct rt_msghdr h; unsigned char data[4096]; } buf;
    ssize_t size=-1;
    if (!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv)) &&
        write(fd,&req,sizeof(req))==sizeof(req)) size=read(fd,buf.data,sizeof(buf.data));
    close(fd);
    struct rt_msghdr *h=&buf.h;
    int required=RTF_UP|RTF_HOST|RTF_LLINFO;
    if (size<(ssize_t)sizeof(*h) || h->rtm_msglen!=size || h->rtm_pid!=getpid() ||
        h->rtm_type!=RTM_GET || h->rtm_seq!=1 || h->rtm_errno || h->rtm_index!=net->index ||
        (h->rtm_flags&required)!=required || (h->rtm_flags&(RTF_GATEWAY|RTF_REJECT|RTF_BLACKHOLE|RTF_STATIC)) ||
        (h->rtm_addrs&(RTA_DST|RTA_GATEWAY))!=(RTA_DST|RTA_GATEWAY)) return 0;
    if (size<(ssize_t)(sizeof(*h)+sizeof(struct sockaddr_in)+8)) return 0;
    struct sockaddr_in *dst=(void*)(h+1);
    if (dst->sin_family!=AF_INET || dst->sin_len!=sizeof(*dst) || dst->sin_addr.s_addr!=htonl(ip)) return 0;
    struct sockaddr_dl *dl=(void*)(dst+1);
    return dl->sdl_family==AF_LINK && dl->sdl_index==net->index && dl->sdl_alen==6 &&
        dl->sdl_len>=8+dl->sdl_nlen+6 && (unsigned char*)dl+dl->sdl_len<=buf.data+size &&
        !memcmp(LLADDR(dl),mac,6);
}
#elif defined(__ANDROID__)
#include "../mynet/platform/android/gnb_android.h"

/* Wi-Fi discovery is receive-only. Reject virtual/P2P/hotspot/cellular/USB
 * interfaces; never grant a neighbour verdict or rely on wlan* alone. */
static int lan_physical(const char *name, unsigned char *mac) {
    (void)mac;
    if (!name || !name[0]) return 0;
    if (!strncmp(name,"p2p-",4) || !strncmp(name,"ap",2) ||
        !strncmp(name,"swlan",5) || !strncmp(name,"softap",6) ||
        !strncmp(name,"tun",3) || !strncmp(name,"tap",3) ||
        !strncmp(name,"ppp",3) || !strncmp(name,"rmnet",5) ||
        !strncmp(name,"wwan",4) || !strncmp(name,"ccmni",5) ||
        !strncmp(name,"ncm",3) || !strncmp(name,"rndis",5) ||
        !strncmp(name,"usb",3) || !strncmp(name,"dummy",5) ||
        !strcmp(name,"lo")) return 0;
    return 1;
}
static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) {
    (void)net; (void)ip; (void)mac;
    return 0;
}
static int lan_android_source(const lan_net *net, uint32_t ip) {
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if (fd<0) return 0;
    struct sockaddr_in to={.sin_family=AF_INET,.sin_port=htons(8998)};
    to.sin_addr.s_addr=htonl(ip);
    struct sockaddr_in local={0};
    socklen_t len=sizeof(local);
    int ok=gnb_android_protect_socket(fd) && !connect(fd,(struct sockaddr*)&to,sizeof(to)) &&
        !getsockname(fd,(struct sockaddr*)&local,&len) && local.sin_addr.s_addr==htonl(net->ip);
    close(fd);
    return ok;
}
#elif defined(__APPLE__) && defined(GNB_IOS_BUILD)
#include "gnb_lan_ios.h"
#elif defined(_WIN32)
static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) {
    SOCKADDR_INET dst={0},source={0};
    MIB_IPFORWARD_ROW2 route={0};
    dst.Ipv4.sin_family=AF_INET;
    dst.Ipv4.sin_addr.s_addr=htonl(ip);
    if (GetBestRoute2(NULL,0,NULL,&dst,0,&route,&source) ||
        route.InterfaceIndex!=net->index || route.NextHop.Ipv4.sin_addr.s_addr ||
        source.Ipv4.sin_addr.s_addr!=htonl(net->ip)) return 0;
    MIB_IPNET_ROW2 row={0};
    row.InterfaceIndex=net->index;
    row.Address=dst;
    return !GetIpNetEntry2(&row) && row.State==NlnsReachable &&
        row.PhysicalAddressLength==6 && !memcmp(row.PhysicalAddress,mac,6);
}
#else
static int lan_neighbor(const lan_net *net, uint32_t ip, const unsigned char *mac) { return 0; }
static int lan_physical(const char *name, unsigned char *mac) { return 0; }
#endif

/* Read only existing IPv4 route and neighbour records on entry. A missing
 * or ambiguous gateway leaves the network unknown. Never solicit ARP. */
#ifdef _WIN32
static void lan_gateway_mac(const lan_net *net,unsigned char out[6]) {
    PMIB_IPFORWARD_TABLE2 table=NULL;
    if (GetIpForwardTable2(AF_INET,&table)) return;
    MIB_IPNET_ROW2 row={0};
    row.InterfaceIndex=net->index;
    for (ULONG i=0;i<table->NumEntries;i++) {
        MIB_IPFORWARD_ROW2 *r=&table->Table[i];
        if (r->InterfaceIndex!=net->index || r->DestinationPrefix.PrefixLength ||
            !r->NextHop.Ipv4.sin_addr.s_addr) continue;
        if (row.Address.Ipv4.sin_addr.s_addr &&
            row.Address.Ipv4.sin_addr.s_addr!=r->NextHop.Ipv4.sin_addr.s_addr) {
            FreeMibTable(table);
            return;
        }
        row.Address=r->NextHop;
    }
    FreeMibTable(table);
    uint32_t gateway=ntohl(row.Address.Ipv4.sin_addr.s_addr);
    if (gateway && gateway!=net->ip && !((gateway^net->ip)&net->mask) &&
        !GetIpNetEntry2(&row) && row.State==NlnsReachable &&
        row.PhysicalAddressLength==6 && lan_mac_ok(row.PhysicalAddress))
        memcpy(out,row.PhysicalAddress,6);
}
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <errno.h>
/* Darwin IPv4 route dump, version 5. Use only the default route on the
 * selected interface and an exact AF_LINK host record on that interface. */
static int lan_gateway_mac(const lan_net *net,unsigned char out[6],uint32_t *router) {
    int mib[]={CTL_NET,PF_ROUTE,0,AF_INET,NET_RT_DUMP,0};
    size_t len=0;
    if (sysctl(mib,6,NULL,&len,NULL,0)) return errno;
    if (!len || len>1024*1024) return -3;
    unsigned char *data=malloc(len);
    if (!data) return ENOMEM;
    if (sysctl(mib,6,data,&len,NULL,0)) { int e=errno; free(data); return e; }
    uint32_t gateway=0;
    unsigned char mac[6]={0};
    for (int pass=0;pass<2;pass++) {
        for (size_t pos=0;pos<len;) {
            const unsigned char *h=data+pos;
            uint16_t size,index;
            uint32_t flags,addrs;
            if (len-pos<92) goto done;
            memcpy(&size,h,2);
            if (size<92 || size>len-pos || h[2]!=5) goto done;
            pos+=size;
            memcpy(&index,h+4,2);
            memcpy(&flags,h+8,4);
            memcpy(&addrs,h+12,4);
            if (index!=net->index || (addrs&3)!=3 || !(flags&1) || (flags&0x1008) || size<116) continue;
            const unsigned char *dst=h+92,*next=dst+16;
            if (dst[0]!=16 || dst[1]!=AF_INET || next[0]>size-108) continue;
            uint32_t ip;
            memcpy(&ip,dst+4,4);
            if (!pass && !ip && (flags&2) && next[0]==16 && next[1]==AF_INET) {
                uint32_t via;
                memcpy(&via,next+4,4);
                if (gateway && gateway!=via) goto done;
                gateway=via;
            } else if (pass && gateway && ip==gateway && (flags&0x406)==0x404 &&
                       next[1]==AF_LINK && next[6]==6 && next[0]>=14+next[5]) {
                uint16_t link;
                memcpy(&link,next+2,2);
                if (link!=index || lan_mac_ok(mac)) goto done;
                memcpy(mac,next+8+next[5],6);
            }
        }
    }
    *router=ntohl(gateway);
    if (lan_mac_ok(mac) && ntohl(gateway)!=net->ip && !((ntohl(gateway)^net->ip)&net->mask))
        memcpy(out,mac,6);
done:
    free(data);
    return lan_mac_ok(out)?0:*router?-2:-1;
}
#endif

static unsigned lan_interfaces(lan_net *nets, unsigned cap) {
    unsigned count=0;
#ifdef _WIN32
    ULONG len=0;
    if (GetAdaptersAddresses(AF_INET,0,NULL,NULL,&len)!=ERROR_BUFFER_OVERFLOW) return 0;
    IP_ADAPTER_ADDRESSES *list=malloc(len);
    if (!list) return 0;
    if (GetAdaptersAddresses(AF_INET,0,NULL,list,&len)) { free(list); return 0; }
    for (IP_ADAPTER_ADDRESSES *i=list;i;i=i->Next) {
        MIB_IF_ROW2 row={0};
        row.InterfaceIndex=i->IfIndex;
        if (GetIfEntry2(&row) || !row.InterfaceAndOperStatusFlags.HardwareInterface ||
            row.InterfaceAndOperStatusFlags.FilterInterface || i->OperStatus!=IfOperStatusUp ||
            (i->IfType!=6 && i->IfType!=71) || row.PhysicalAddressLength!=6) continue;
        for (IP_ADAPTER_UNICAST_ADDRESS *a=i->FirstUnicastAddress;a;a=a->Next) {
            if (!a->Address.lpSockaddr || !a->OnLinkPrefixLength || a->OnLinkPrefixLength>30) continue;
            if (count==cap) { free(list); return 0; }
            lan_net *n=&nets[count++];
            n->index=i->IfIndex;
            n->ip=ntohl(((struct sockaddr_in*)a->Address.lpSockaddr)->sin_addr.s_addr);
            n->mask=0xffffffffu<<(32-a->OnLinkPrefixLength);
            memcpy(n->mac,row.PhysicalAddress,6);
        }
    }
    free(list);
#else
    struct ifaddrs *list=NULL;
    if (getifaddrs(&list)) return 0;
    for (struct ifaddrs *i=list;i;i=i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family!=AF_INET ||
            !(i->ifa_flags&IFF_UP) || !(i->ifa_flags&IFF_RUNNING) ||
            !(i->ifa_flags&IFF_BROADCAST) || (i->ifa_flags&(IFF_LOOPBACK|IFF_POINTOPOINT))) continue;
        lan_net n={0};
        if (!lan_physical(i->ifa_name,n.mac)) {
#if defined(GNB_OPENWRT_BUILD) && !defined(GNB_NO_PROBE)
            if (!lan_guest_bridge(i->ifa_name,n.mac)) continue;
            n.candidate_only=1;
#else
            continue;
#endif
        }
        n.index=if_nametoindex(i->ifa_name);
        n.ip=ntohl(((struct sockaddr_in*)i->ifa_addr)->sin_addr.s_addr);
        n.mask=ntohl(((struct sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr);
#if defined(__APPLE__)
        for (struct ifaddrs *j=list;j;j=j->ifa_next) {
            if (!j->ifa_addr || j->ifa_addr->sa_family!=AF_LINK || strcmp(i->ifa_name,j->ifa_name)) continue;
            struct sockaddr_dl *dl=(void*)j->ifa_addr;
            if (dl->sdl_type==IFT_ETHER && dl->sdl_alen==6) memcpy(n.mac,LLADDR(dl),6);
        }
#endif
        if (count==cap) { count=0; break; }
        nets[count++]=n;
    }
    freeifaddrs(list);
#endif
    return count;
}

/* IP_PKTINFO is mandatory: a unicast copy of a beacon is not a broadcast. */
static int lan_recv(int fd, unsigned char *buf, int capacity, struct sockaddr_in *a, lan_ingress *in) {
#ifdef _WIN32
    GUID guid=WSAID_WSARECVMSG;
    LPFN_WSARECVMSG fn=NULL;
    DWORD len=0;
    if (WSAIoctl(fd,SIO_GET_EXTENSION_FUNCTION_POINTER,&guid,sizeof(guid),&fn,sizeof(fn),&len,NULL,NULL)) return -1;
    WSABUF v={(ULONG)capacity,(char*)buf};
    WSAMSG m={0};
    char control[256];
    m.name=(struct sockaddr*)a;
    m.namelen=sizeof(*a);
    m.lpBuffers=&v;
    m.dwBufferCount=1;
    m.Control.buf=control;
    m.Control.len=sizeof(control);
    if (fn(fd,&m,&len,NULL,NULL) || (m.dwFlags&(MSG_TRUNC|MSG_CTRUNC))) return -1;
    for (WSACMSGHDR *h=WSA_CMSG_FIRSTHDR(&m);h;h=WSA_CMSG_NXTHDR(&m,h)) {
        if (h->cmsg_level!=IPPROTO_IP || h->cmsg_type!=IP_PKTINFO || h->cmsg_len<WSA_CMSG_LEN(sizeof(IN_PKTINFO))) continue;
        IN_PKTINFO info;
        memcpy(&info,WSA_CMSG_DATA(h),sizeof(info));
        in->index=info.ipi_ifindex;
        in->destination=ntohl(info.ipi_addr.s_addr);
    }
    return (int)len;
#elif defined(IP_PKTINFO)
    union { struct cmsghdr h; unsigned char buf[256]; } ctrl;
    struct iovec v={buf,(size_t)capacity};
    struct msghdr m={0};
    m.msg_name=a;
    m.msg_namelen=sizeof(*a);
    m.msg_iov=&v;
    m.msg_iovlen=1;
    m.msg_control=ctrl.buf;
    m.msg_controllen=sizeof(ctrl.buf);
    int len=recvmsg(fd,&m,0);
    if (len<0 || (m.msg_flags&(MSG_TRUNC|MSG_CTRUNC))) return -1;
    for (struct cmsghdr *h=CMSG_FIRSTHDR(&m);h;h=CMSG_NXTHDR(&m,h)) {
#if defined(GNB_OPENWRT_BUILD) || defined(__ANDROID__)
        if (h->cmsg_level==IPPROTO_IP && h->cmsg_type==IP_TTL && h->cmsg_len>=CMSG_LEN(sizeof(int))) {
            int ttl;
            memcpy(&ttl,CMSG_DATA(h),sizeof(ttl));
            in->ttl=ttl>0 && ttl<=255 ? (unsigned char)ttl : 0;
        }
#elif defined(__APPLE__) && defined(GNB_IOS_BUILD)
        if (h->cmsg_level==IPPROTO_IP && h->cmsg_type==IP_RECVTTL && h->cmsg_len>=CMSG_LEN(1))
            memcpy(&in->ttl,CMSG_DATA(h),1);
#endif
        if (h->cmsg_level!=IPPROTO_IP || h->cmsg_type!=IP_PKTINFO || h->cmsg_len<CMSG_LEN(sizeof(struct in_pktinfo))) continue;
        struct in_pktinfo info;
        memcpy(&info,CMSG_DATA(h),sizeof(info));
        in->index=info.ipi_ifindex;
        in->destination=ntohl(info.ipi_addr.s_addr);
    }
    return len;
#else
    return -1;
#endif
}
