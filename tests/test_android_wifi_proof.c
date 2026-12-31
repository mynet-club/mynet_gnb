#include <assert.h>
#include "../src/gnb_android_wifi_proof.h"

int main(void) {
    const uint32_t local=0xc0a80010, gateway=0xc0a80001, peer=0xc0a80002;
    gnb_wifi_proof p={0}, other={0};
    const uint64_t now=20000000;
    /* A gateway address or private IP with an RTT is not a LAN proof. */
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now));
    gnb_wifi_beacon(&p,local,peer,13000000,0);
    gnb_wifi_pong(&p,peer,9016,14000000);
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now));
    gnb_wifi_beacon(&p,local,peer,19000000,1);
    assert(gnb_wifi_proven(&p,local,gateway,peer,9016,now));
    assert(!gnb_wifi_proven(&other,local,gateway,peer,9016,now));
    assert(!gnb_wifi_proven(&p,local,peer,peer,9016,now));
    assert(!gnb_wifi_proven(&p,local,0,peer,9016,now));
    assert(!gnb_wifi_proven(&p,local+1,gateway,peer,9016,now));
    assert(!gnb_wifi_proven(&p,local,gateway,peer+1,9016,now));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9017,now));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now+14000000));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,1000000));
    gnb_wifi_pong(&p,gateway,9016,now);
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now));
    gnb_wifi_beacon(&p,local,peer,now,0);
    gnb_wifi_beacon(&p,local,peer,now+6000000,1);
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now+6000000));
    gnb_wifi_pong(&p,peer,9016,now+6500000);
    assert(gnb_wifi_proven(&p,local,gateway,peer,9016,now+7000000));
    gnb_wifi_beacon(&p,local,peer,now+12000000,0);
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,now+12000000));
}
