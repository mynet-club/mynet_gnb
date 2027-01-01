#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
#else
#include <arpa/inet.h>
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../src/gnb_friend_lan.h"

static uint32_t ip4(const char *text) {
    struct in_addr addr;
    assert(inet_pton(AF_INET, text, &addr) == 1);
    return ntohl(addr.s_addr);
}

static void packet(unsigned char *frame, int size, const char *src, const char *dst) {
    memset(frame, 0, (size_t)size);
    frame[0] = 0x45;
    frame[2] = (unsigned char)(size >> 8);
    frame[3] = (unsigned char)size;
    struct in_addr addr;
    assert(inet_pton(AF_INET, src, &addr) == 1);
    memcpy(frame + 12, &addr.s_addr, 4);
    assert(inet_pton(AF_INET, dst, &addr) == 1);
    memcpy(frame + 16, &addr.s_addr, 4);
}

static void load_policy(gnb_fl_policy *p, const char *stamp) {
    char line[160];
    memset(p, 0, sizeof(*p));
    snprintf(line, sizeof(line), "#fl1:%s", stamp);
    assert(gnb_fl_parse(p, line) == 0);
    assert(gnb_fl_parse(p, "#fl1p:7002:h:10.92.0.2/32") == 0);
    assert(gnb_fl_parse(p, "#fl1p:7002:a:192.168.41.0/24") == 0);
    assert(gnb_fl_parse(p, "#fl1p:7002:r:192.168.99.0/24") == 0);
    assert(gnb_fl_parse(p, "#fl1end:3") == 0);
}

static void lease(const char *dir, const char *stamp, long long until) {
    char path[4096];
    assert(snprintf(path, sizeof(path), "%s/friend-lan.lease", dir) < (int)sizeof(path));
    FILE *f = fopen(path, "w");
    assert(f != NULL);
    assert(fprintf(f, "%s %lld\n", stamp, until) > 0);
    assert(fclose(f) == 0);
}

/* Optional replay of the Agent renderer's sanitized API fixtures. */
static void replay(const char *dir, const char *stage, int expected) {
    const char *fixtures = getenv("MYNET_FRIEND_LAN_POLICY_DIR");
    if (!fixtures || !*fixtures) return;
    char path[4096], line[1024];
    int n = snprintf(path, sizeof(path), "%s/host-%s-2000000000000201.conf", fixtures, stage);
    assert(n > 0 && (size_t)n < sizeof(path));
    FILE *f = fopen(path, "r");
    assert(f);
    static gnb_fl_policy policy;
    memset(&policy, 0, sizeof(policy));
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#') assert(!gnb_fl_parse(&policy, line));
    }
    assert(!ferror(f) && fclose(f) == 0 && policy.complete);
    lease(dir, policy.stamp, (long long)time(NULL) + 90);
    unsigned char frame[28];
    packet(frame, 28, "10.92.0.2", "192.168.41.53");
    assert(gnb_fl_check(&policy, dir, 2000000000000202ULL, ip4("10.92.0.1"), frame, 28, 0) == expected);
    packet(frame, 28, "10.92.0.2", "192.168.41.54");
    assert(gnb_fl_check(&policy, dir, 2000000000000202ULL, ip4("10.92.0.1"), frame, 28, 1) == -1);
    puts("friend LAN API and Agent policy replay passed");
}

int main(void) {
#ifdef _WIN32
    char dir[MAX_PATH];
    assert(GetTempPathA(sizeof(dir), dir) > 0);
    char temp[MAX_PATH];
    assert(GetTempFileNameA(dir, "gfl", 0, temp));
    assert(DeleteFileA(temp) && CreateDirectoryA(temp, NULL));
    strcpy(dir, temp);
#else
    char dir[] = "/tmp/gnb-friend-lan-XXXXXX";
    assert(mkdtemp(dir) != NULL);
#endif
    const char *stamp = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    gnb_fl_policy p;
    load_policy(&p, stamp);
    unsigned char frame[28];
    uint32_t local = ip4("10.92.0.1");

    replay(dir, "ready", 1);
    replay(dir, "ended", -1);
    static gnb_fl_policy single;
    assert(!gnb_fl_parse(&single, "#fl1:eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"));
    assert(!gnb_fl_parse(&single, "#fl1p:7002:h:10.92.0.2/32"));
    assert(!gnb_fl_parse(&single, "#fl1p:7002:a:192.168.41.53/32"));
    assert(!gnb_fl_parse(&single, "#fl1end:2"));
    lease(dir, single.stamp, (long long)time(NULL) + 90);
    packet(frame, 28, "10.92.0.2", "192.168.41.53");
    assert(gnb_fl_check(&single, dir, 7002, local, frame, 28, 0) == 1);
    packet(frame, 28, "10.92.0.2", "192.168.41.54");
    assert(gnb_fl_check(&single, dir, 7002, local, frame, 28, 1) == -1);

    /* Two different overlay prefixes: a host grant must not expose the gateway LAN. */
    static gnb_fl_policy gateway;
    assert(gnb_fl_parse(&gateway, "#fl1:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") == 0);
    assert(gnb_fl_parse(&gateway, "#fl1p:3764021915150630:h:10.182.236.181/32") == 0);
    assert(gnb_fl_parse(&gateway, "#fl1p:3764021915150630:h:10.182.236.182/32") == -1);
    assert(gnb_fl_parse(&gateway, "#fl1end:1") == 0);
    uint64_t friend_id = UINT64_C(3764021915150630);
    uint32_t router = ip4("10.150.14.227");
    packet(frame, 28, "10.182.236.181", "10.150.14.227");
    assert(gnb_fl_check(&gateway, dir, friend_id, router, frame, 28, 0) == 1);
    packet(frame, 28, "10.182.236.181", "192.168.0.251");
    assert(gnb_fl_check(&gateway, dir, friend_id, router, frame, 28, 1) == -1);
    packet(frame, 28, "10.182.236.182", "10.150.14.227");
    assert(gnb_fl_check(&gateway, dir, friend_id, router, frame, 28, 0) == -1);
    packet(frame, 28, "10.150.14.226", "10.150.14.227");
    assert(gnb_fl_check(&gateway, dir, UINT64_C(2392493679188343), router, frame, 28, 0) == 0);

    /* No valid lease means no new LAN path. */
    packet(frame, (int)sizeof(frame), "10.92.0.2", "192.168.41.7");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, (int)sizeof(frame), 0) == -1);

    /* Driver acknowledgement is bound to the exact policy stamp and expires. */
    lease(dir, stamp, (long long)time(NULL) + 60);
    p.stamp[0] = 'b';
    const char *live_stamp = "baaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    lease(dir, live_stamp, (long long)time(NULL) + 60);
    memcpy(p.stamp, live_stamp, 65);
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 0) == 1);
    packet(frame, (int)sizeof(frame), "10.92.0.2", "10.92.0.1");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, (int)sizeof(frame), 0) == 1);
    /* A gateway-side LAN address outside its explicit allow list stays denied. */
    packet(frame, (int)sizeof(frame), "10.92.0.2", "192.168.42.1");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, (int)sizeof(frame), 0) == -1);
    /* Return LAN packets are admitted only for an exact tracked UDP flow. */
    packet(frame, 20, "192.168.99.8", "10.92.0.1");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, 20, 0) == -1);
    packet(frame, 28, "10.92.0.1", "192.168.99.8");
    frame[9] = 17; /* UDP */
    frame[20] = 0x1f; frame[21] = 0x90; /* source port 8080 */
    frame[22] = 0x13; frame[23] = 0x89; /* destination port 5001 */
    gnb_fl_track(&p, 7002, local, frame, sizeof(frame));
    packet(frame, 28, "192.168.99.8", "10.92.0.1");
    frame[9] = 17;
    frame[20] = 0x13; frame[21] = 0x89;
    frame[22] = 0x1f; frame[23] = 0x90;
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 0) == 1);
    frame[22] = 0x13; frame[23] = 0x88;
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    frame[22] = 0x1f; frame[23] = 0x90;
    assert(gnb_fl_check(&p, dir, 7003, local, frame, sizeof(frame), 0) == 0);

    /* Wrong peer/source, unapproved subnet, and truncated input fail closed. */
    packet(frame, 28, "10.92.0.3", "192.168.41.7");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    packet(frame, 28, "10.92.0.2", "192.168.42.7");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    assert(gnb_fl_check(&p, dir, 7002, local, frame, 19, 0) == -1);

    /* A non-friend/self identity keeps the normal native route checks. */
    packet(frame, 28, "10.92.0.3", "192.168.41.7");
    assert(gnb_fl_check(&p, dir, 7003, local, frame, sizeof(frame), 0) == 0);
    assert(gnb_fl_check(&p, dir, 1001, local, frame, sizeof(frame), 0) == 0);

    /* Proxy permission remains independent and cannot turn an unapproved LAN into WAN. */
    packet(frame, 28, "10.92.0.2", "192.168.42.7");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 1) == -1);
    packet(frame, 28, "10.92.0.2", "8.8.8.8");
    assert(gnb_fl_check(&p, dir, 7002, local, frame, sizeof(frame), 1) == 0);

    /* Expired, wrong-stamp, incomplete and malformed policies never create a grant. */
    gnb_fl_policy expired;
    load_policy(&expired, "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc");
    lease(dir, expired.stamp, (long long)time(NULL) - 1);
    packet(frame, 28, "10.92.0.2", "192.168.41.7");
    assert(gnb_fl_check(&expired, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    /* A slow client must use the Agent's local deadline. A raw server
     * timestamp beyond the local limit must never extend this lease. */
    static gnb_fl_policy skew;
    load_policy(&skew, "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff");
    lease(dir, skew.stamp, (long long)time(NULL) + 240);
    assert(gnb_fl_check(&skew, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    skew.stamp[0] = 'a';
    lease(dir, skew.stamp, (long long)time(NULL) + 179);
    assert(gnb_fl_check(&skew, dir, 7002, local, frame, sizeof(frame), 0) == 1);
    gnb_fl_policy incomplete = {0};
    assert(gnb_fl_parse(&incomplete, "#fl1:dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd") == 0);
    assert(gnb_fl_check(&incomplete, dir, 7002, local, frame, sizeof(frame), 0) == -1);
    gnb_fl_policy malformed = {0};
    assert(gnb_fl_parse(&malformed, "#fl1:dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd") == 0);
    assert(gnb_fl_parse(&malformed, "#fl1p:7002:a:192.168.41.0/24") == -1);
    assert(gnb_fl_parse(&malformed, "#fl1p:7002:h:10.92.0.2/32") == 0);
    assert(gnb_fl_parse(&malformed, "#fl1p:7002:a:192.168.41.1/24") == -1);

    char path[4096];
    snprintf(path, sizeof(path), "%s/friend-lan.lease", dir);
    unlink(path);
    assert(!gnb_fl_publish_ready(&incomplete, dir));
    assert(gnb_fl_publish_ready(&gateway, dir));
    assert(gnb_fl_publish_ready(&p, dir));
    snprintf(path, sizeof(path), "%s/friend-lan.ready", dir);
    FILE *ready = fopen(path, "rb");
    char ack[66];
    assert(ready && fgets(ack, sizeof(ack), ready));
    assert(!memcmp(ack, p.stamp, 64) && ack[64] == '\n');
    assert(fclose(ready) == 0);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/friend-lan.host-ready", dir);
    assert(unlink(path) == 0);
    assert(rmdir(dir) == 0);
    puts("friend LAN admission checks passed");
    return 0;
}
