#include <assert.h>
#include "../src/gnb_android_wifi_proof.h"

int main(void) {
    gnb_wifi_notice notice={0};
    assert(!gnb_wifi_notice_live(notice,1,1));
    assert(gnb_wifi_notice_update(&notice,1,10000000,10000000));
    assert(!gnb_wifi_notice_update(&notice,1,10000000,11000000));
    assert(!gnb_wifi_notice_update(&notice,1,11000000,17000000));
    assert(!gnb_wifi_notice_live(notice,2,11000000));
    gnb_wifi_member m={0};
    assert(!gnb_wifi_member_seen(&m,181,1));
    gnb_wifi_register(&m,181,notice.stamp);
    assert(gnb_wifi_member_seen(&m,181,0)); /* discovered before first direct path */
    assert(gnb_wifi_member_seen(&m,181,1));
    assert(gnb_wifi_notice_live(notice,1,24000000));
    assert(!gnb_wifi_notice_live(notice,1,24000001));
    assert(!gnb_wifi_notice_live(notice,1,9999999));
    assert(gnb_wifi_member_seen(&m,181,1)); /* notice expiry does not undo a discovery */
    assert(!gnb_wifi_moved(&m,5000000));
    assert(gnb_wifi_moved(&m,12000000));
    gnb_wifi_register(&m,181,11000000);
    assert(!gnb_wifi_member_seen(&m,181,1)); /* reordered old announcement */
    gnb_wifi_register(&m,181,13000000);
    assert(!gnb_wifi_moved(&m,12000000));
    assert(gnb_wifi_member_seen(&m,181,1));
    assert(!gnb_wifi_member_seen(&m,181,0));
    assert(!gnb_wifi_member_seen(&m,181,1));
    gnb_wifi_register(&m,181,14000000);
    assert(!gnb_wifi_member_seen(&m,182,1));
    uint64_t changed=1000000;
    for (unsigned i=0;i<5;i++) {
        changed+=1000;
        assert(!gnb_wifi_settled(&changed,changed+50000));
    }
    assert(gnb_wifi_settled(&changed,1080000));
    assert(!gnb_wifi_settled(&changed,1200000));
    changed=1000000;
    assert(!gnb_wifi_settled(&changed,999999) && !changed);
    changed=1000000;
    assert(!gnb_wifi_settled(&changed,3000001) && !changed);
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

    gnb_wifi_check q={0};
    gnb_wifi_beacon(&p,local,peer,now+18000000,1);
    gnb_wifi_pong(&p,peer,9016,now+19000000);
    gnb_wifi_beacon(&p,local,peer,now+24000000,1);
    gnb_wifi_beacon(&p,local,peer,now+30000000,1);
    assert(!gnb_wifi_due(&p,&q,peer,9016,p.last_beacon));
    uint64_t t=now+38000000;
    gnb_wifi_beacon(&p,local,peer,t,1);
    assert(gnb_wifi_due(&p,&q,peer,9017,t));
    assert(!gnb_wifi_due(&p,&q,gateway,9016,t));
    assert(gnb_wifi_due(&p,&q,peer,9016,t));
    q=(gnb_wifi_check){t+1,local,peer,9016,1};
    assert(!gnb_wifi_accept(&p,&q,t,t+2000,peer,9016,1));
    assert(!gnb_wifi_accept(&p,&q,t+1,t+2000001,peer,9016,1));
    assert(!gnb_wifi_accept(&p,&q,t+1,t+2000,peer,9017,1));
    assert(!gnb_wifi_accept(&p,&q,t+1,t+2000,gateway,9016,1));
    assert(!gnb_wifi_accept(&p,&q,t+1,t+2000,peer,9016,0));
    assert(gnb_wifi_accept(&p,&q,t+1,t+2000,peer,9016,1));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,t+12000000));
    p.pong=t+2000;
    assert(!gnb_wifi_accept(&p,&q,t+1,t+3000,peer,9016,1));
    assert(gnb_wifi_proven(&p,local,gateway,peer,9016,t+12000000));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,t+14000001));
    /* A change to the actual endpoint must never inherit the old proof. */
    uint64_t b=t+6000000;
    gnb_wifi_beacon(&p,local,peer,b,1);
    assert(!gnb_wifi_due(&p,&q,peer,9016,b));
    assert(gnb_wifi_due(&p,&q,peer,9017,b));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9017,b));
    assert(gnb_wifi_port_due(&p,&q,peer,9017,b+1000000));
    assert(!gnb_wifi_port_due(&p,&q,peer,9016,b+1000000));
    assert(!gnb_wifi_port_due(&p,&q,gateway,9017,b+1000000));
    assert(!gnb_wifi_port_due(&p,&q,peer,9017,b+14000001));
    q=(gnb_wifi_check){b+1,local,peer,9017,1};
    assert(!gnb_wifi_port_due(&p,&q,peer,9017,b+1000000));
    assert(!gnb_wifi_accept(&p,&q,b+1,b+3000,peer,9016,1));
    assert(gnb_wifi_accept(&p,&q,b+1,b+3000,peer,9017,1));
    gnb_wifi_pong(&p,peer,9017,b+3000);
    assert(gnb_wifi_proven(&p,local,gateway,peer,9017,b+4000));
    assert(!gnb_wifi_proven(&p,local,gateway,peer,9016,b+4000));
    gnb_wifi_beacon(&p,local+1,peer,t+13000000,1);
    assert(!gnb_wifi_accept(&p,&q,t+1,t+3000,peer,9016,1));
}
