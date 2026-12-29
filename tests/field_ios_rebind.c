/* Device-only XCTest fixture. Use temporary identities and loopback, never a VPN profile. */
#undef NDEBUG
#include <assert.h>
#include <poll.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include "gnb_ios_bridge.h"
#define main fixture_keygen
#include "cli/gnb_crypto.c"
#undef main

int MynetUTCPrepareV2(char *dir, char *boot, int managed, int capable,
                     char *buf, int size, unsigned long long *generation, int *state) {
    assert(!managed);
    *state = 0;
    *generation = 0;
    return 0;
}
int MynetUTCTickV2(unsigned long long generation, int running, int *stage) { return -1; }
void MynetUTCStopV2(unsigned long long generation) {}
int MynetDnsShouldProxy(char *name) { return 0; }
int MynetDnsQueryDomestic(unsigned char *req, int len, unsigned char *out, int cap) { return 0; }

static double mono(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static int local_socket(struct sockaddr_in *addr) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    assert(fd >= 0 && !bind(fd, (struct sockaddr *)addr, sizeof(*addr)));
    socklen_t len=sizeof(*addr);
    assert(!getsockname(fd,(struct sockaddr *)addr,&len));
    return fd;
}


static pthread_mutex_t field_path_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t field_path_cond = PTHREAD_COND_INITIALIZER;
static int field_path_kind = 0; /* 1=Wi-Fi, 2=cellular, 3=other */
static unsigned long field_path_generation = 0;

void fieldRoamPathUpdate(int wifi, int cellular) {
    pthread_mutex_lock(&field_path_lock);
    field_path_kind = wifi ? 1 : cellular ? 2 : 3;
    unsigned long generation = ++field_path_generation;
    pthread_cond_broadcast(&field_path_cond);
    pthread_mutex_unlock(&field_path_lock);
    printf("FIELD_PATH_SIGNAL wifi=%d cellular=%d generation=%lu\n", wifi, cellular, generation);
}

static int wait_for_roam_path(int step) {
    int target = step == 1 ? 2 : 1;
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 180;
    pthread_mutex_lock(&field_path_lock);
    unsigned long start_generation = field_path_generation;
    while (field_path_generation == start_generation || field_path_kind != target) {
        int rc = pthread_cond_timedwait(&field_path_cond, &field_path_lock, &deadline);
        if (rc == ETIMEDOUT) {
            pthread_mutex_unlock(&field_path_lock);
            printf("FIELD_ROAM_WAIT step=%d timeout=1\n", step);
            return -1;
        }
    }
    printf("FIELD_ROAM_WAIT step=%d target=%d generation=%lu\n", step, target, field_path_generation);
    pthread_mutex_unlock(&field_path_lock);
    return 0;
}

static int wait_for_network_switch(int step) { return wait_for_roam_path(step); }

int runRebind(const char *dir, int (*change)(int)) {
    char prior[PATH_MAX];
    assert(getcwd(prior,sizeof(prior)) && !chdir(dir));
    assert(!mkdir("security",0700) && !mkdir("ed25519",0700));
    create_keypair(1,"security/1.private","security/1.public");
    create_keypair(2,"security/2.private","ed25519/2.public");
    struct sockaddr_in rx = {.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    struct sockaddr_in own = {.sin_family=AF_INET};
    int listener=local_socket(&rx);
    close(local_socket(&own));
    FILE *f=fopen("node.conf","w");
    assert(f);
    fprintf(f,"nodeid 1\nlisten %u\nipv4-only on\nset-tun on\nindex-worker off\nnode-detect-worker off\nmulti-socket off\nunified-forwarding off\n",ntohs(own.sin_port));
    fclose(f);
    f=fopen("address.conf","w");
    assert(f);
    fprintf(f,"i|2|127.0.0.1|%u\n",ntohs(rx.sin_port));
    fclose(f);
    f=fopen("route.conf","w");
    assert(f);
    fputs("1|10.42.0.1|255.255.255.0\n2|10.42.0.2|255.255.255.0\n",f);
    fclose(f);
    assert(!chdir(prior));
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_DGRAM,0,pair));
    int rc=gnb_ios_start(dir,dir,pair[0],NULL,0);
    if (rc) return rc;
    for (int step=0;step<=(change ? 2 : 12);step++) {
        unsigned char buffer[2048];
        while(recv(listener,buffer,sizeof(buffer),MSG_DONTWAIT)>0) {}
        if (step && change && change(step)) {rc=-15;break;}
        double start=mono();
        if (step && gnb_ios_rebind_sockets()!=1) { rc=-11; break; }
        if (!gnb_ios_is_running()) { rc=-12; break; }
        /* IPv4 UDP packet via the borrowed PacketFlow descriptor. */
        unsigned char ip[32]={69,0,0,32,0,1,0,0,64,17,0,0,10,42,0,1,10,42,0,2,
                              0x31,0x31,0x31,0x32,0,12,0,0,1,2,3,4};
        ip[31]=step;
        if (send(pair[1],ip,sizeof ip,0)!=sizeof ip) {rc=-13;break;}
        struct pollfd p={.fd=listener,.events=POLLIN};
        rc=-14;
        int attempts=1;
        while (mono()-start<5) {
            if (poll(&p,1,200)<=0) {
                if (send(pair[1],ip,sizeof ip,0)!=sizeof ip) {rc=-13;break;}
                attempts++;
                continue;
            }
            struct sockaddr_in from;
            socklen_t len=sizeof from;
            ssize_t n=recvfrom(listener,buffer,sizeof buffer,0,(struct sockaddr *)&from,&len);
            if (n>4) printf("FIELD_FRAME kind=%d match=%d\n",buffer[2],from.sin_port==own.sin_port);
            if (n>4 && buffer[2]==4 && from.sin_port==own.sin_port) {rc=0;break;}
        }
        printf("FIELD_REBIND step=%d rc=%d attempts=%d ms=%.2f\n",step,rc,attempts,(mono()-start)*1000);
        if(rc)break;
    }
    gnb_ios_stop();
    close(pair[0]);close(pair[1]);close(listener);
    close(local_socket(&own));
    return rc;
}

int runRebindRoam(const char *dir) {
    return runRebind(dir, wait_for_network_switch);
}
