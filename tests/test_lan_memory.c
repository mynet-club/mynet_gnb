#include <assert.h>
#include <stdio.h>
#include "../src/gnb_lan_memory.h"

int main(void) {
    lan_memory m={0};
    lan_identity home={0xc0a80000,0xffffff00,{0,1,2,3,4,5}}, office=home, unknown={0};
    office.gateway[5]++;
    const unsigned char mac[6]={0,2,3,4,5,6};
    uint64_t start=1000000;
    lan_memory_entry *a=lan_remember(&m,home,181,1,2,mac,start);
    assert(a && !a->failures);
    lan_retry r={0};
    unsigned sends=0;
    for (unsigned i=0;i<3600;i+=10) {
        uint64_t now=start+i*1000000ULL;
        if (lan_retry_due(&r,home,now)) {
            lan_retry_sent(&r,a,now);
            sends++;
        }
    }
    assert(sends==33);
    assert(lan_retry_due(&r,office,r.sent+1));
    assert(!lan_remember(&m,unknown,181,1,2,mac,start));
    assert(!lan_remember(&m,office,181,1,2,mac,start)->failures);
    assert(!lan_remember(&m,home,194,1,2,mac,start)->failures);
    assert(lan_remember(&m,home,181,1,2,mac,start+1)->failures==5);
    assert(lan_retry_due(&r,home,start+1));
    lan_retry_sent(&r,a,start+1);
    assert(!lan_retry_due(&r,home,start+10000001));
    assert(lan_retry_due(&r,home,start));
    assert(!lan_remember(&m,home,181,1,3,mac,start+2)->failures);
    a->failures=4;
    assert(!lan_remember(&m,home,181,1,3,mac,start+2+3600000000ULL)->failures);
    for (unsigned i=0;i<65;i++)
        lan_remember(&m,office,i,1,2,mac,4000000000ULL+i)->failures=2;
    assert(!lan_remember(&m,office,0,1,2,mac,4000000100ULL)->failures);
    puts("PASS LAN memory: isolation, reconnect, expiry, eviction, clock rollback, retry 360 -> 33");
}
