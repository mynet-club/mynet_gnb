#include <assert.h>
#include <stdio.h>
#include <time.h>
#include "gnb.h"
#include "gnb_extensions.h"
#include "gnb_proxy.h"
#include "gnb_utc.h"

static int loaded, checked;
void gnb_proxy_cfg_reload_if_changed(gnb_core_t *core) { assert(core->conf); ++checked; }
int gnb_proxy_cfg_load(gnb_core_t *core, const char *dir) {
    assert(dir == core->conf->conf_dir);
    ++loaded;
    return 0;
}

int main(void) {
    static gnb_core_t core;
    static gnb_conf_t conf;
    static gnb_node_t relay;
    static gnb_utc_table_t table;
    core.conf = &conf;
    assert(gnb_extensions_allow_public_index());
    assert(!gnb_extensions_attach(&core, &conf));
    gnb_extensions_log_ready(&core);
    assert(loaded == 1);
    gnb_extensions_nodes_ready(&core);
    gnb_extensions_tick(&core);
    assert(checked == 1);
    assert(!gnb_extensions_allow_relay(&core, 7));
    core.select_fwd_node = &relay;
    assert(gnb_extensions_allow_relay(&core, 7));
    assert(!gnb_utc_init(&table));
    core.utc_policy = &table;
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    gnb_utc_policy_t p = {.peer_id = 7, .pair_id = 8, .pair_gen = 1,
        .mode = GNB_UTC_EXPORT, .expires_at = time(NULL) + 60, .deadline_tick = now.tv_sec + 60,
        .endpoint = {.family = 4, .port = 9000, .address = {127, 0, 0, 1}}};
    assert(!gnb_utc_apply(&table, 1, &p, 1));
    assert(!gnb_extensions_restore_path(&core, 7));
    assert(gnb_extensions_restore_path(&core, 9));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_FORWARD);
    assert(!gnb_extensions_allow_relay(&core, 7));
    assert(!gnb_utc_block_peer(&table, 7));
    assert(gnb_utc_action(&core, 7) == GNB_UTC_BLOCK);
    assert(!gnb_extensions_allow_relay(&core, 7));
    gnb_utc_destroy(&table);
    core.utc_policy = NULL;
    gnb_extensions_detach(&core, 0);
    gnb_extensions_require_managed();
    assert(!gnb_extensions_allow_public_index());
    assert(gnb_extensions_attach(&core, &conf) != 0);
    puts("PASS extension lifecycle: managed startup and relay eligibility");
}
