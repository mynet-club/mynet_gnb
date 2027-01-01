#define _GNU_SOURCE 1
#include <assert.h>
#include <net/if.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/time.h>
#include "../src/gnb_lan_onehop.h"

static int receive_ttl(int fd) {
    char buf[8]={0};
    union { struct cmsghdr align; char bytes[128]; } control;
    struct iovec v={buf,sizeof(buf)};
    struct msghdr msg={.msg_control=control.bytes,.msg_controllen=sizeof(control.bytes),.msg_iov=&v,.msg_iovlen=1};
    assert(recvmsg(fd,&msg,0)==4 && !memcmp(buf,"test",4));
    for (struct cmsghdr *h=CMSG_FIRSTHDR(&msg);h;h=CMSG_NXTHDR(&msg,h)) {
        if (h->cmsg_level==IPPROTO_IP && h->cmsg_type==IP_TTL) {
            int ttl;
            memcpy(&ttl,CMSG_DATA(h),sizeof(ttl));
            return ttl;
        }
    }
    return -1;
}
int main(void) {
    int tx=socket(AF_INET,SOCK_DGRAM,0), rx=socket(AF_INET,SOCK_DGRAM,0);
    int on=1, normal=45;
    unsigned idx=if_nametoindex("lo");
    assert(tx>=0 && rx>=0 && idx);
    struct timeval timeout={.tv_sec=1};
    assert(!setsockopt(rx,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout)));
    assert(!setsockopt(rx,IPPROTO_IP,IP_RECVTTL,&on,sizeof(on)));
    assert(!setsockopt(tx,IPPROTO_IP,IP_TTL,&normal,sizeof(normal)));
    struct sockaddr_in dst={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
    assert(!bind(rx,(void*)&dst,sizeof(dst)));
    socklen_t len=sizeof(dst);
    assert(!getsockname(rx,(void*)&dst,&len));
    assert(lan_onehop_send(tx,dst,INADDR_LOOPBACK,idx,"test",4));
    assert(receive_ttl(rx)==1);
    assert(sendto(tx,"test",4,0,(void*)&dst,sizeof(dst))==4 && receive_ttl(rx)==45);
    close(tx);close(rx);
    lan_onehop p={0};
    uint64_t t=1000000;
    assert(lan_onehop_due(&p,t));
    lan_onehop_sent(&p,1,2,3,9016,4,5,t);
    assert(!lan_onehop_due(&p,t+5999999) && lan_onehop_due(&p,t+6000000));
    assert(!lan_onehop_live(&p,1,2,t+1));
    assert(!lan_onehop_reply(&p,1,2,3,9017,4,5,t,t+1));
    assert(!lan_onehop_reply(&p,1,2,3,9016,4,6,t,t+1));
    assert(!lan_onehop_reply(&p,1,2,3,9016,9,5,t,t+1));
    assert(!lan_onehop_reply(&p,1,2,3,9016,4,5,t,t+2000000));
    assert(!lan_onehop_reply(&p,1,2,3,9016,4,5,t+1,t+2));
    assert(lan_onehop_reply(&p,1,2,3,9016,4,5,t,t+2));
    assert(!lan_onehop_reply(&p,1,2,3,9016,4,5,t,t+3));
    assert(lan_onehop_live(&p,1,2,t+14000002));
    assert(!lan_onehop_live(&p,1,2,t+14000003));
    assert(!lan_onehop_live(&p,1,4,t+3));
    lan_onehop_sent(&p,1,2,2,9016,4,5,t+6000000);
    assert(lan_onehop_ours(&p,t) && !lan_onehop_ours(&p,0));
    assert(!lan_onehop_reply(&p,1,2,2,9016,4,5,t+6000000,t+6000001));
    puts("PASS per-datagram TTL 1, unchanged next TTL 45, gateway, socket, replay, expiry");
}
