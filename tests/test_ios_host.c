#include <assert.h>
#include "gnb_ios_bridge.h"

/* Only the Go DNS provider is absent from the native link test. */
int MynetDnsShouldProxy(char *name) { return 0; }
int MynetDnsQueryDomestic(unsigned char *req, int len, unsigned char *out, int cap) {
    return 0;
}

int main(void) {
    assert(!gnb_ios_is_running());
    assert(gnb_ios_start(".", ".", -1, NULL, 0) == -1);
    gnb_ios_stop();
    assert(!gnb_ios_is_running());
    return 0;
}
