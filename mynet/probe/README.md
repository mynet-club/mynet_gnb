# Probe

Build with `WITH_PROBE=1` (default) or omit the implementation with
`WITH_PROBE=0`. Check for `probe-v1` on the `Features:` line. Without a
marker or an explicit policy path, discovery follows upstream behavior.

## Ready pool (V1)

New clients use the exact local marker `probe-v1+native` followed by LF.
Normal index requests, exact endpoint detection and native PING remain
available independently of acceleration. Index authorization, UTC routing,
forced relays, disabled ports and the shared send budget still apply.
An explicit policy override or legacy marker retains restricted discovery.
A managed index still needs its own authorized roster. Pool membership
never authorizes an arbitrary node or replaces an index ACL.

The client publishes readiness with a fresh signed heartbeat even without
local demand. The gateway intersects current ready members with the API
peer graph in the same tenant and network. Tickets only schedule bounded
work. A peer need not issue a simultaneous request. After the active burst,
allow up to two replies to fresh signed DETECTs from the exact candidate
under the same live ticket and original budget. No new burst or lease extension.
This preserves the staggered arrival property tested in UTC 1965c0d.

Run each case in its own Linux network namespace with loopback up:
`tests/probe_pool.py baseline|plain|secure|pool|revoked` and
`tests/probe_stagger.py stagger|single|expired` with python3.

## Restricted discovery and lease format

* A managed index reads the absolute path in `MYNET_PROBE_POLICY`. Each
  instance must share its policy only with its own trusted gateway process.
* A managed endpoint reads `probe.policy` in the GNB configuration directory
  when `probe.enabled` exists at startup. The environment override takes
  precedence. The local MyNet client manages the marker. Restart the driver
  to change modes. Do not use a process-wide override on multi-node clients.
* The producer atomically renames a private snapshot into place. Its header
  is `probe-v1 <unix-expiration-seconds> <pair-count>`, then one pair of
  decimal node IDs per line. An empty set, missing file, invalid snapshot,
  or expiry denies new discovery in managed mode. The maximum horizon is
  45 seconds and each index snapshot can contain up to 1024 pairs.
* The gateway requires recent GNB heartbeats, verified local connections
  and explicit time-limited pair grants. Endpoint leases arrive via HTTPS
  heartbeat responses. The gateway can generate grants from authorized demand or read manual
  grants. Presence and STUN samples alone never create grants.

## Packet behavior

The two index services check both cached UUIDs before sending either push.
The endpoint gates requests, disables sequential and neighboring port sweeps,
and charges each DETECT send against a per-core 20/s bucket with burst two.
Existing measured paths, infrastructure and UTC retain their heartbeat logic.
This plugin does not choose exits or change Proxy weights.

## Local verification

Run `tests/check_extension_matrix.sh` for the eight feature combinations.
The following fixtures require an isolated Linux network, loopback capture
permissions and freshly built `./gnb` and `./gnb_crypto`. They do not use TUN.

* `python3 tests/probe_linux.py 1800` compares one vs ten cold offline peers.
* `python3 tests/probe_transition.py` checks deny, grant, revoke and direct PONG.
* `python3 tests/probe_resume.py` checks process suspension, lease expiry and
  restricted peer roles across the 145-second window.
* Set `MYNET_TEST_PROBE_LINUX` to the absolute path of `tests/probe_delivery.py`
  when running the Linux MyNet gateway test binary with
  `-test.run '^TestProbeHeartbeatDelivery$'` in this directory. It uses a
  fixture backend and registered connections with the real TLS relay, node
  HTTP client and both native index services.

## Automatic scheduling (probe-v2)

Require `probe-v2` on both endpoints and the secure index, and enable
`MYNET_PROBE_AUTO=1` on the gateway. The gateway writes its index snapshot to
`MYNET_PROBE_POLICY`. Manual grants are optional. A snapshot with scheduled
pairs uses `probe-v2 <expires> <count>` followed by `<a> <b> <ticket>` rows.
A zero ticket is a manual v1 pair. Do not mix old index binaries into this setup.

On managed secure clients, outbound TUN traffic records a bounded set of
non-direct peers. The primary worker publishes `probe.need` alongside the
marker for the next signed heartbeat. The backend intersects demand with its
own peer graph. Both endpoints must be present and opted in. Link tickets
are bound to network generations and expire after at most 80 seconds.

The secure index authenticates the ticket and rendezvous timestamp in the
existing signed PUSH fields. The recipient checks the index signature, peer
key and current ticket before queuing the most recent exact IPv4 endpoint
(or IPv6 when IPv4 is absent). No address or port range is accepted from
the heartbeat. The secure index worker owns the frame buffer and drains
the queue. The target is 500 ms after the push, with a bounded clock-skew
window. At most six attempts fit in 2.5 seconds. The per-ticket ceiling
is 30 sends including echoes, subject to the shared 20/s bucket. The node
worker confirms the first successful exchange with one immediate PING.

For the Linux integration test set `MYNET_TEST_PROBE_AUTO` to the absolute
path of `tests/probe_auto.py` and select `^TestProbeAutoDelivery$` in the Go
gateway test binary. It uses synthetic demand and backend responses,
the real HTTPS relay, and three native GNB processes on isolated loopback.
