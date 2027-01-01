#pragma once
#include <stdint.h>
#include <stdio.h>
#include <arpa/inet.h>

/* The private snapshot is a list of suggestions. Only the caller can
 * authorize a send. A valid ticket can still be cooling down. */
typedef int (*lan_try_hint_fn)(void *, uint64_t, struct in_addr);

static inline int lan_try_hints(FILE *f, uint64_t self, uint64_t now,
                                lan_try_hint_fn try_one, void *arg) {
    unsigned long long owner, expires, id;
    char line[128], ip[16], extra;
    if (!self || !fgets(line,sizeof(line),f) ||
        sscanf(line,"%llu %llu %c",&owner,&expires,&extra)!=2 ||
        owner!=self || expires<=now || expires-now>600) return 0;
    while (fgets(line,sizeof(line),f)) {
        struct in_addr addr;
        if (sscanf(line,"%llu %15s %c",&id,ip,&extra)!=2 || !id || id==self ||
            inet_pton(AF_INET,ip,&addr)!=1) continue;
        /* Return only when this cycle's budget was actually consumed. */
        if (try_one(arg,id,addr)) return 1;
    }
    return 0;
}
