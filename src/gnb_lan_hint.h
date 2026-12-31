#pragma once
/* A candidate is not a LAN verdict. A signed, fresh directed broadcast can
 * seed ordinary GNB discovery even without a trusted local physical interface.
 * No MAC substitution, ARP exception, LAN_PING or route mutation here. */
typedef struct {
    uint32_t ip;
    uint16_t port;
    unsigned char mac[6];
    uint64_t stamp, last_probe;
} lan_beacon_hint;

static int lan_beacon_observe(lan_beacon_hint *hint, uint32_t ip, uint16_t port,
                           const unsigned char *mac, uint64_t stamp, uint64_t now) {
    if (!stamp || !port || !lan_mac_ok(mac) ||
        (stamp>now ? stamp-now : now-stamp)>5000000 || stamp<=hint->stamp) return 0;
    int repeat=hint->ip==ip && hint->port==port && !memcmp(hint->mac,mac,6) &&
        stamp-hint->stamp>=3000000 && stamp-hint->stamp<=14000000;
    hint->stamp=stamp;
    hint->ip=ip;
    hint->port=port;
    memcpy(hint->mac,mac,6);
    if (!repeat || (hint->last_probe && now-hint->last_probe<10000000)) return 0;
    hint->last_probe=now;
    return 1;
}
