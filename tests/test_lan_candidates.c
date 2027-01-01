#include <assert.h>
#include "../src/gnb_lan_candidates.h"

typedef struct { unsigned visits, charged; uint64_t last; } fixture;
static int check(void *arg, uint64_t peer, struct in_addr addr) {
    fixture *f=arg;
    f->visits++;
    /* First grant is on cooldown. Second has no usable address. */
    if (peer==181 || ntohl(addr.s_addr)==0x0a000001) return 0;
    f->last=peer;
    f->charged++;
    return 1;
}
static int run(const char *text,fixture *f) {
    FILE *list=tmpfile();
    assert(list && fputs(text,list)>=0);
    rewind(list);
    int result=lan_try_hints(list,187,100,check,f);
    assert(!fclose(list));
    return result;
}
int main(void) {
    fixture f={0};
    assert(!run("188 101\n183 10.0.0.3\n",&f));
    assert(!run("187 100\n183 10.0.0.3\n",&f));
    assert(!run("187 701\n183 10.0.0.3\n",&f));
    assert(!run("187 110\n187 10.0.0.7\n0 10.0.0.1\n183 bad\n",&f));
    assert(!f.visits);
    assert(run("187 700\n181 10.0.0.2\n182 10.0.0.1\n183 10.0.0.3\n194 10.0.0.4\n",&f));
    assert(f.visits==3 && f.charged==1 && f.last==183);
    f=(fixture){0};
    assert(run("187 700\n181 10.0.0.2\n194 10.0.0.4\n",&f));
    assert(f.visits==2 && f.charged==1 && f.last==194);
    puts("PASS candidate fairness, identity, expiry, cooldown, one charge per cycle");
}
