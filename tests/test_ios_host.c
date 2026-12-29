#include <assert.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <unistd.h>
#include "gnb_ios_bridge.h"

/* Drop the borrowed descriptor between core creation and driver open. */
extern void gnb_ios_set_tun_fd(int fd);
static int preparations;
int MynetUTCPrepareV2(char *dir, char *boot, int a, int b, char *buf, int size,
                      unsigned long long *generation, int *state) {
    assert(!a && !b);
    ++preparations;
    *state = 0;
    *generation = 0;
    gnb_ios_set_tun_fd(-1);
    return 0;
}
int MynetUTCTickV2(unsigned long long generation, int running, int *stage) { return -1; }
void MynetUTCStopV2(unsigned long long generation) {}

int MynetDnsShouldProxy(char *name) { return 0; }
int MynetDnsQueryDomestic(unsigned char *req, int len, unsigned char *out, int cap) {
    return 0;
}

int main(int argc, char **argv) {
    assert(!gnb_ios_is_running());
    assert(gnb_ios_start(".", ".", -1, 0, 0) == -1);
    assert(!preparations);
    assert(argc == 3);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(atoi(argv[2]))};
    for (int attempt = 1; attempt <= 2; ++attempt) {
        assert(gnb_ios_start(argv[1], argv[1], 0, 0, 0) == -5);
        assert(preparations == attempt);
        assert(!gnb_ios_is_running());
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        assert(fd >= 0);
        assert(!bind(fd, (struct sockaddr *)&addr, sizeof(addr)));
        close(fd);
    }
    gnb_ios_stop();
    assert(!gnb_ios_is_running());
    return 0;
}
