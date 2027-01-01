#include <assert.h>
#include <stdio.h>
#include "../src/gnb_lan_known.h"

int main(void) {
    lan_known k={0};
    lan_identity home={0xc0a80000,0xffffff00,{0,1,2,3,4,5}}, office=home, unknown={0};
    office.gateway[5]++;
    unsigned char owner[32]={1}, peer[32]={2}, mac[6]={0,2,3,4,5,6};
    const uint64_t week=604800000000ULL;
    lan_known_save(&k,home,187,owner,181,peer,1,2,mac,100);
    assert(lan_known_sender(&k,home,187,owner,181,peer,1,2,mac,week+99));
    assert(!lan_known_sender(&k,home,187,owner,181,peer,1,2,mac,week+100));
    assert(!lan_known_sender(&k,home,187,owner,181,peer,1,2,mac,99));
    assert(!lan_known_sender(&k,office,187,owner,181,peer,1,2,mac,101));
    assert(!lan_known_sender(&k,unknown,187,owner,181,peer,1,2,mac,101));
    assert(!lan_known_sender(&k,home,187,peer,181,peer,1,2,mac,101));
    assert(!lan_known_sender(&k,home,187,owner,181,owner,1,2,mac,101));
    assert(!lan_known_sender(&k,home,187,owner,194,peer,1,2,mac,101));
    assert(!lan_known_sender(&k,home,187,owner,181,peer,1,3,mac,101));
    lan_known_save(&k,home,187,owner,181,peer,5,6,mac,102);
    assert(!lan_known_sender(&k,home,187,owner,181,peer,1,2,mac,103));
    assert(lan_known_sender(&k,home,187,owner,181,peer,5,6,mac,103));
    lan_known_save(&k,unknown,187,owner,181,peer,5,6,mac,104);
    assert(lan_known_sender(&k,unknown,187,owner,181,peer,5,6,mac,105));
    mac[5]++;
    assert(!lan_known_sender(&k,unknown,187,owner,181,peer,5,6,mac,105));
    puts("PASS known sender: LAN isolation, owner/peer, expiry, clock rollback, endpoint replacement");
}
