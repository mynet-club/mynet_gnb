# OpenGNB

[Chinese](/README_CN.md) | [English](/README.md)

## 1. Introduction

[OpenGNB](https://github.com/opengnb/opengnb "OpenGNB") is an open-source, decentralized Software Defined Virtual Network.

Written in C with all required core dependencies bundled inside the source tree, OpenGNB is easy to build, configure, and deploy across platforms. By combining multiple NAT traversal techniques with multi-path packet forwarding strategies, OpenGNB achieves a high rate of direct peer-to-peer connectivity, allowing you to connect hosts or local area networks across different locations into a directly reachable virtual LAN.

---

## 2. NAT Traversal and Data Forwarding

### 2.1 NAT Traversal Capabilities

OpenGNB is designed not to probe or classify NAT types. Instead, it relies on a coordinated set of traversal mechanisms to establish direct peer-to-peer connections across complex network environments:

- **Multi-index address exchange (`multi-index`)**: Exchanges address information with multiple public `index` nodes simultaneously to discover multiple external addresses and ports under complex gateway mappings.
- **Two-tier port detection (`port-detect`)**: Performs narrow-range port probing for peers that have not yet established a direct link, paired with periodic wide-range port scanning handled by a dedicated `detect_worker` thread.
- **Automatic gateway port mapping and multi-socket concurrency (`upnp` / `multi-socket`)**: Automatically creates UPnP / NAT-PMP port mappings on the local gateway via `gnb_es`, and listens on multiple UDP sockets simultaneously to improve traversal success.
- **Peer address propagation and caching (`--notify-address` / `--node-cache-file`)**: Shares verified external addresses of connected peers with other nodes in the network, and caches valid addresses to a local file for faster reconnection after restart.
- **LAN auto-discovery (`Discover in LAN`) and Unified Forwarding (`Unified Forwarding`)**: Automatically discovers peers within the same LAN for direct communication, and leverages other already-connected nodes in the network to forward traffic collaboratively via `Unified Forwarding`.

Some traversal strategies (such as wide-range port scanning and multi-node redundant forwarding) incur additional CPU and network overhead and can be configured as needed for your environment.

### 2.2 Data Forwarding Modes

OpenGNB supports direct peer-to-peer transmission alongside multiple forwarding modes, automatically switching based on connectivity or following user-defined policies:

- **Direct Forwarding and Standard Forwarding (`Direct Forwarding` / `Standard Forwarding`)**: Nodes exchange address information through public `index` nodes and establish direct peer-to-peer (P2P) connections. In most cases, `index` nodes only provide address indexing and do not relay data packets. In restrictive network environments where direct P2P cannot be established, traffic can be relayed through user-designated public `forward` nodes.
- **Unified Forwarding (`Unified Forwarding`)**: When two nodes cannot connect directly, IP packets are automatically relayed through other online nodes in the same network that already have direct P2P links to both endpoints, with optional multi-node redundant transmission. The more online nodes in the network, the more relay paths are available, increasing overall connectivity.
- **Relay Forwarding (`Relay Forwarding`)**: Supports user-defined multi-hop relay routes. IP packets are encrypted before being sent to each hop.

#### Standard VPN payload forwarding

```mermaid
flowchart LR

subgraph LAN A
nodea[VPN clientA]
end

subgraph Internet
nodef[VPN server]
end

subgraph LAN B
nodeb[VPN clientB]
end

nodea <-- payload ---> nodef <-- payload ---> nodeb
```

#### GNB payload standard forwarding

NAT Traversal point to point

```mermaid
flowchart LR

subgraph LAN A
nodeA[gnb nodeA]
end

subgraph Internet
index[gnb public index node]
end

subgraph LAN B
nodeB[gnb nodeB]
end

nodeA -. nodeB address .-  index -. nodeA address.- nodeB
nodeA <-- payload --> nodeB
```

#### GNB payload unified forwarding

```mermaid
flowchart LR

subgraph LAN A
nodeA[gnb nodeA]
end

subgraph LAN C
nodeC[gnb nodeC]
end

subgraph LAN D
nodeD[gnb nodeD]
end

subgraph LAN E
nodeE[gnb nodeE]
end

subgraph LAN B
nodeB[gnb nodeB]
end

nodeA ---- nodeC & nodeD & nodeE ---- nodeB
```

#### GNB payload relay forwarding

```mermaid
flowchart LR

subgraph LAN A
nodeA[gnb nodeA]
end

subgraph Internet

nodeC[nodeC]
nodeD[nodeD]
nodeE[nodeE]
nodeF[nodeF]
nodeJ[nodeJ]
nodeK[nodeK]

nodeG[nodeG]
nodeH[nodeH]
nodeI[nodeI]

end

subgraph LAN B
nodeB[gnb nodeB]
end

nodeA[nodeA] ---- nodeC[nodeC] ---- nodeD[nodeD] ---- nodeE[nodeE] ---- nodeF[nodeF] ---- nodeB[nodeB]
nodeA[nodeA] ---- nodeG[nodeG] ---- nodeH[nodeH] ---- nodeI[nodeI] ---- nodeB[nodeB]
nodeA[nodeA] ---- nodeJ[nodeJ] ---- nodeK[nodeK] ---- nodeB[nodeB]
```

### 2.3 Full IPv6 Support

- **Dual-stack virtual network layer**: The virtual network interface natively supports both IPv4 and IPv6 addresses, allowing nodes to communicate over virtual IPv4 or virtual IPv6 directly.
- **Dual-stack physical transport layer**: External UDP sockets support address indexing, peer probing, and payload transport over both IPv4 and IPv6, automatically preferring the lower-latency path.

---

## 3. Usability and Common Use Cases

### 3.1 Core Binaries

Building OpenGNB produces four binaries with distinct responsibilities:

- **`gnb`**: The core daemon. Manages TUN interface initialization and I/O, peer address probing and state maintenance, the packet filtering pipeline (routing, compression, encryption), and packet forwarding.
- **`gnb_crypto`**: Key generation utility. Generates Ed25519 private and public key pairs for node authentication and encrypted communication in standard mode.
- **`gnb_ctl`**: Runtime control and diagnostics tool. Reads and writes the shared-memory control block exposed by `gnb` (such as `gnb.map`) to inspect peer status, address lists, and latencies, and to apply online runtime changes (dynamic log levels, log rotation, and core hot restart).
- **`gnb_es`**: Environment Service helper daemon. Accesses the shared-memory control block alongside `gnb` to provide automatic UPnP / NAT-PMP port mapping, dynamic DNS resolution (`resolv`), LAN peer broadcast discovery (`discover-in-lan`), and public IPv6 address detection.

In addition, the source repository includes the **`gnb_config/`** configuration wizard: a pure Bash (3.2+) zero-dependency interactive TUI rendered directly with terminal escape sequences (no `ncurses`, `dialog`, `whiptail`, or `python` required), supporting keyboard and mouse navigation as well as multi-language switching. For networks of 2–254 nodes, it handles subnet planning, generating `route.conf` / `address.conf` / `node.conf`, creating and non-destructively expanding Ed25519 key pairs, assembling per-node configuration packages, and writing a deployment guide (`OpenGNB_DEPLOY.md`), alongside a headless CLI generator (`gnb_node_generator.sh`). After building and installing in the repository root, launch it with `make -f Makefile.<platform> conf` or `./gnb_config/gnb_config.sh` (see [gnb_config/README.md](gnb_config/README.md)).

### 3.2 Deployment and Configuration Modes

OpenGNB supports two configuration modes:

1. **Standard Configuration Mode**: Uses a configuration directory (`node.conf`, `address.conf`, `route.conf`, and per-node Ed25519 keys) to define virtual network topology, routing rules, and relay policies. Recommended for production and multi-node deployments. Configuration packages and keys can be authored manually or generated with the `gnb_config` wizard.
2. **`Lite` Mode (Config-Free Mode)**: Starts a node using only CLI options for node ID (`-n`), `index` address (`-I`), and `passcode` (`-p`). **Important: `Lite` mode is intended solely for temporary connectivity testing and troubleshooting. It does not enable asymmetric key authentication and provides lower security; always use Standard Configuration Mode for production.**

### 3.3 Common Use Cases

- **Cross-site LAN interconnection**: Connects physically separated home and office LANs into a single virtual LAN, enabling direct `host-to-net` or `net-to-net` access.
- **Remote file and internal service access**: Accesses internal storage (such as NAS or file servers) and internal services securely across sites without exposing ports to the public Internet.
- **Remote host administration**: Establishes a stable virtual management network for servers or embedded devices across heterogeneous networks for SSH and routine maintenance over virtual IPs.

---

## 4. Security Architecture

### 4.1 Authentication and Encryption

- **Elliptic-curve digital signature authentication**: Uses Ed25519 signatures between peers and under `safe-index` mode to verify node identities and prevent unauthorized impersonation.
- **Time-synchronized key rotation**: Derives shared secrets from peer public/private key pairs and periodically updates symmetric session keys using a time seed (`time_seed`).
- **End-to-end and hop-by-hop encryption**: Supports XOR and ARC4 payload encryption. Even when packets are relayed through public `forward` nodes or intermediate peers, transit nodes cannot decrypt or inspect the payload.

### 4.2 Sensitive Information Masking in Logs

Address masking (`addr_secure`) is enabled by default, automatically obscuring sensitive fields such as external IP addresses in console output, log files, and diagnostic views to reduce network exposure risk if logs are shared.

### 4.3 Deployment Requirements and Network Security Notice

OpenGNB operates close to the operating system network stack rather than the application layer, so deploying and maintaining it requires solid networking knowledge. For security reasons, essential steps such as key generation, public key distribution, and route planning cannot be oversimplified.

From a network security perspective, running OpenGNB modifies a host's network configuration, and enabling subnet routing (`host-to-net` or `net-to-net`) alters the topology of the surrounding LAN. Without proper network security experience and access controls, this may introduce security risks to your local network. Evaluate your technical readiness and network security controls carefully before deploying.

---

## 5. Software Architecture: Modularity, Hot Restart, and Performance

### 5.1 Modular Architecture

OpenGNB decouples platform drivers, packet processing stages, and concurrent worker threads into three standard module interfaces:

1. **Cross-platform TUN driver interface (`gnb_tun_drv_t`)**
   Abstracts OS-specific virtual interface operations (`init_tun`, `open_tun`, `read_tun`, `write_tun`, `close_tun`, `release_tun`) with independent implementations for Linux, macOS (Darwin), FreeBSD, OpenBSD, NetBSD, and Windows (Wintun), isolating core logic from OS-specific details.
2. **Packet filtering pipeline (`gnb_pf_t`)**
   Processes packets through a bidirectional multi-stage pipeline on both the TUN side (`pf_tun_frame` -> `pf_tun_route` -> `pf_tun_fwd`) and the external socket side (`pf_inet_frame` -> `pf_inet_route` -> `pf_inet_fwd`). Registered modules (`gnb_pf_mods`) handle packet dumping (`gnb_pf_dump`), virtual routing and forwarding decisions (`gnb_pf_route`), Zlib compression/decompression (`gnb_pf_zip`), and encryption/decryption (`gnb_pf_crypto_xor`, `gnb_pf_crypto_arc4`).
3. **Multi-threaded Worker subsystem (`gnb_worker_t`)**
   Encapsulates core runtime tasks behind a unified `gnb_worker_t` interface, with each worker enabled as configured:
   - `primary_worker`: Handles TUN I/O, the main UDP socket event loop, and dispatching work to other workers.
   - `node_worker`: Handles peer control frames, Ping/Pong latency measurement, state maintenance, and `Unified Forwarding` peer synchronization.
   - `index_worker` (and `secure_index_worker`): Registers local addresses with `index` nodes and queries peer addresses.
   - `index_service_worker` (and `secure_index_service_worker`): Runs on `index` nodes to serve address registration and lookup requests.
   - `detect_worker`: Performs range-based port probing (`port-detect`) to assist NAT traversal.
   - `pf_worker` (`pf_worker_ring`): Executes the `gnb_pf` packet filtering pipeline concurrently across multiple threads.

### 5.2 Shared-Memory Control Block (`gnb_ctl_block`) and Hot Restart

OpenGNB stores configuration (`conf_zone`), core runtime data (`core_zone`), status (`status_zone`), and the peer table (`node_zone`) in an `mmap`-backed shared-memory file. `gnb`, `gnb_ctl`, and `gnb_es` exchange state and control commands directly through this shared region.

With this shared-memory design, you can perform live maintenance via `gnb_ctl` without terminating (`kill`) the running `gnb` process:

- **Online Hot Restart**: Trigger a core hot restart via `gnb_ctl -b gnb.map --restart` (or by sending `SIGHUP`) to reload configuration files and routing tables while preserving existing UDP sockets and NAT mappings.
- **Dynamic log control and rotation**: Adjust console, file, or UDP log verbosity at runtime, tune per-module log levels (`core`, `pf`, `node`, `index`, etc.), or trigger immediate log file rotation (`log.trigger=rotate`).

### 5.3 High-Performance Design

- **Lock-free ring buffers (`gnb_ring_buffer_fixed`)**: Worker threads exchange packets through fixed-block ring buffers indexed with bitmasks (`block_num_mask`), running lock-free internally to avoid lock contention and unnecessary context switches.
- **Multi-core parallel packet processing (`pf-worker`)**: Supports launching multiple packet-filtering threads (`pf_worker_ring`) via `--pf-worker` to parallelize encryption/decryption and Zlib compression/decompression across CPU cores.
- **Pre-reserved frame header offset (`tun_payload_offset`)**: Reserves protocol header space ahead of the IP packet buffer when reading from TUN, allowing in-place header construction during `gnb_pf` encapsulation and minimizing memory copies.

---

## 6. Portability, Platform Support, and Technical Specifications

### 6.1 Portability and Supported Platforms

OpenGNB is written in standard C and bundles all required cryptography, hashing, compression, and port-mapping libraries (`ed25519`, `murmurhash`, `zlib`, `miniupnpc`, `libnatpmp`). Building requires no external third-party libraries, making it straightforward to port across operating systems and hardware architectures.

Supported platforms include: **Linux, Windows, macOS, FreeBSD, OpenBSD, NetBSD, Raspberry Pi, and OpenWRT**. OpenGNB runs reliably from servers and desktops down to OpenWRT embedded routers with as little as 32 MB of RAM.

### 6.2 Technical Specifications and Limitations

Before adopting OpenGNB, please note the following current technical limitations:

1. **Layer 3 (TUN) only**: OpenGNB operates in TUN mode for Layer 3 IP packet switching and does not support TAP mode (Layer 2 Ethernet frame switching).
2. **CIDR subnet routing**: OpenGNB supports Classless Inter-Domain Routing (CIDR) with `/1`–`/32` longest-prefix matching, accepting dotted-decimal netmasks, three-column prefix lengths, and two-column `IP/prefix` notation.
3. **No default route forwarding**: OpenGNB does not forward default-route IP frames (`/0` default masks are skipped and not indexed). In `host-to-net` and `net-to-net` modes, it forwards traffic for explicitly configured subnets, not full-tunnel default-gateway proxying.
4. **IPv6 limitation on Windows**: Virtual interface IPv6 support is currently not functional on Windows.

---

[Thanks](THANKS.md) | [Disclaimer](docs/disclaimer.md)

## 7. Copyright and License

OpenGNB is open-source software released under the GNU General Public License v3.0 or later (GPLv3+):

Any individual or commercial organization may freely use, modify, and distribute OpenGNB's source code under the terms of GPLv3 or later. If you wish to use OpenGNB source code in a closed-source product, please obtain a separate commercial license from the development team.
