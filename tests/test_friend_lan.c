#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <arpa/inet.h>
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

int main(void) {
    char dir[] = "/tmp/gnb-friend-lan-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    const char *stamp = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    gnb_fl_policy p;
    load_policy(&p, stamp);
    unsigned char frame[28];
    uint32_t local = ip4("10.92.0.1");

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
    rmdir(dir);
    puts("friend LAN admission checks passed");
    return 0;
}
