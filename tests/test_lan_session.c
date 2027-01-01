#include <assert.h>
#include <stdio.h>
#include "../src/gnb_lan_session.h"
int main(void) {
    lan_session p={0};
    lan_session_event(&p,1,10,1);
    assert(!lan_session_at(p,2,3,10,75));
    lan_session_pong(&p,10,9,11,1,2,3,75);
    assert(lan_session_at(p,2,3,86,75)==11);
    assert(!lan_session_at(p,2,3,87,75));
    assert(!lan_session_at(p,2,4,12,75));
    assert(!lan_session_at(p,3,3,12,75));
    lan_session_pong(&p,10,9,40,1,2,3,75);
    assert(p.received==11);
    lan_session_event(&p,1,50,-1);
    lan_session_event(&p,1,49,1);
    assert(!lan_session_at(p,2,3,51,75));
    lan_session_event(&p,52,53,0);
    lan_session_pong(&p,53,52,54,1,2,3,75);
    assert(!p.received);
    assert(lan_session_register(&p,54,2,3,0,0));
    assert(!lan_session_register(&p,54,2,3,0,0));
    lan_session_event(&p,52,55,0);
    lan_session_pong(&p,55,54,56,1,2,4,75);
    assert(!p.received);
    lan_session_pong(&p,55,54,56,1,2,3,75);
    assert(p.received==56);
    lan_session_event(&p,52,150,0);
    lan_session_pong(&p,150,149,151,1,2,3,75);
    assert(!lan_session_at(p,2,3,151,75));
    lan_session_event(&p,152,153,1);
    assert(!p.received && !p.registered);
    lan_session router={0};
    assert(!lan_session_endpoint(router,2,2));
    assert(lan_session_register(&router,100,2,3,1,0));
    assert(!lan_session_register(&router,101,2,3,1,0));
    assert(!lan_session_at(router,2,4,102,75));
    lan_session_pong(&router,102,101,103,1,2,4,75);
    assert(lan_session_endpoint(router,2,2) && lan_session_at(router,2,4,104,75)==103);
    assert(!lan_session_at(router,2,3,104,75));
    assert(!lan_session_endpoint(router,3,3));
    lan_session mobile={0};
    assert(lan_session_register(&mobile,100,2,3,0,90));
    lan_session_event(&mobile,90,105,0);
    for (unsigned port=4;port<20;port++) {
        lan_session_pong(&mobile,105,104,106+port,1,2,port,75);
        assert(lan_session_at(mobile,2,port,130,75)==110);
    }
    assert(!lan_session_at(mobile,2,3,130,75));
    lan_session_pong(&mobile,105,104,135,1,2,20,75);
    assert(!lan_session_at(mobile,2,20,135,75));
    assert(!lan_session_register(&mobile,150,2,3,0,89));
    assert(lan_session_register(&mobile,155,2,3,0,154));
    assert(!lan_session_at(mobile,2,4,156,75));
    assert(lan_session_needs_ping(&mobile,2) && !lan_session_needs_ping(&mobile,3));
    assert(!lan_session_register(&mobile,156,2,3,0,154));
    lan_session_event(&mobile,154,158,0);
    lan_session_pong(&mobile,158,157,159,1,2,4,75);
    assert(!lan_session_needs_ping(&mobile,2) && lan_session_at(mobile,2,4,160,75)==159);
    puts("PASS same-IP rejoin: one fresh challenge despite live native path");
    puts("PASS signed entry epoch, 16 response ports, replay and unobserved port rejection");
    puts("PASS authenticated router, legacy signed PONG, duplicate join and NAT rejection");
    puts("PASS site match, heartbeat boundary, replay, endpoint, mismatch, move, registration");
}
