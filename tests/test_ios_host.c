#include <assert.h>
#include "gnb_ios_bridge.h"

/* The native link test omits Go. An invalid TUN must fail before UTC startup. */
int MynetUTCPrepareV2(char *dir, char *boot, int a, int b, char *buf, int size,
                      unsigned long long *generation, int *state) {
    assert(0 && "unexpected UTC startup");
    return -1;
}
int MynetUTCTickV2(unsigned long long generation, int running, int *stage) { return -1; }
void MynetUTCStopV2(unsigned long long generation) {}

int MynetDnsShouldProxy(char *name) { return 0; }
int MynetDnsQueryDomestic(unsigned char *req, int len, unsigned char *out, int cap) {
    return 0;
}

int main(void) {
    assert(!gnb_ios_is_running());
    assert(gnb_ios_start(".", ".", -1, 0, 0) == -1);
    gnb_ios_stop();
    assert(!gnb_ios_is_running());
    return 0;
}
