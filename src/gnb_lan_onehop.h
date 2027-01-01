#pragma once
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>

/* Registration for an already selected IPv4 peer without LAN2 BEACON.
 * No broadcast, endpoint search, persistent socket option or route update. */
typedef struct {
    uint32_t local, gateway, peer;
    unsigned index, socket_idx;
    uint16_t port;
    uint64_t issued, confirmed;
    uint64_t history[8];
    unsigned cursor;
} lan_onehop;

static inline int lan_onehop_live(const lan_onehop *p, uint32_t local,
                                  uint32_t gateway, uint64_t now) {
    return local && gateway && local==p->local && gateway==p->gateway &&
        p->peer && p->peer!=gateway && p->peer!=local && p->confirmed &&
        now>=p->confirmed && now-p->confirmed<=14000000;
}

static inline int lan_onehop_due(const lan_onehop *p,uint64_t now) {
    return !p->issued || (now>=p->issued && now-p->issued>=6000000);
}

static inline void lan_onehop_sent(lan_onehop *p,uint32_t local,uint32_t gateway,
                                    uint32_t peer,uint16_t port,unsigned index,
                                    unsigned socket_idx,uint64_t stamp) {
    if (p->local!=local || p->gateway!=gateway || p->peer!=peer || p->index!=index)
        p->confirmed=0;
    p->local=local; p->gateway=gateway; p->peer=peer; p->port=port;
    p->index=index; p->socket_idx=socket_idx; p->issued=stamp;
    p->history[p->cursor++ % 8]=stamp;
}
static inline int lan_onehop_ours(const lan_onehop *p,uint64_t echo) {
    if (!echo) return 0;
    for (unsigned i=0;i<8;i++) if (p->history[i]==echo) return 1;
    return 0;
}
static inline int lan_onehop_reply(lan_onehop *p,uint32_t local,uint32_t gateway,
                                    uint32_t ip,uint16_t port,unsigned index,
                                    unsigned socket_idx,uint64_t echo,uint64_t rx) {
    if (!echo || echo!=p->issued || rx<echo || rx-echo>=2000000 || p->confirmed>=echo ||
        !local || !gateway || ip==gateway || ip==local || !ip || !port || !index ||
        local!=p->local || gateway!=p->gateway || ip!=p->peer || port!=p->port ||
        index!=p->index || socket_idx!=p->socket_idx) return 0;
    p->confirmed=rx;
    return 1;
}

/* Linux and Android support per-datagram IP_TTL and IP_PKTINFO. If either
 * is unavailable the send fails closed, never retry with ordinary TTL. */
static inline int lan_onehop_send(int fd,struct sockaddr_in dst,uint32_t local,
                                   unsigned index,void *frame,size_t size) {
    union {
        struct cmsghdr align;
        unsigned char bytes[CMSG_SPACE(sizeof(int))+CMSG_SPACE(sizeof(struct in_pktinfo))];
    } control={0};
    struct iovec vec={.iov_base=frame,.iov_len=size};
    struct msghdr msg={0};
    msg.msg_name=&dst; msg.msg_namelen=sizeof(dst);
    msg.msg_iov=&vec; msg.msg_iovlen=1;
    msg.msg_control=control.bytes; msg.msg_controllen=sizeof(control.bytes);
    struct cmsghdr *ttl=CMSG_FIRSTHDR(&msg);
    ttl->cmsg_level=IPPROTO_IP; ttl->cmsg_type=IP_TTL; ttl->cmsg_len=CMSG_LEN(sizeof(int));
    int one=1;
    memcpy(CMSG_DATA(ttl),&one,sizeof(one));
    struct cmsghdr *info=CMSG_NXTHDR(&msg,ttl);
    if (!info) return 0;
    info->cmsg_level=IPPROTO_IP; info->cmsg_type=IP_PKTINFO;
    info->cmsg_len=CMSG_LEN(sizeof(struct in_pktinfo));
    struct in_pktinfo bind_info={0};
    bind_info.ipi_ifindex=index;
    bind_info.ipi_spec_dst.s_addr=htonl(local);
    memcpy(CMSG_DATA(info),&bind_info,sizeof(bind_info));
    return sendmsg(fd,&msg,0)==(ssize_t)size;
}
