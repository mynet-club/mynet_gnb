# OpenGNB

[Chinese](/README_CN.md) | [English](/README.md)

## 1. OpenGNB 简介

[OpenGNB](https://github.com/opengnb/opengnb "OpenGNB") 是一个开源的去中心化软件定义虚拟网络（Software Defined Virtual Network）。

OpenGNB 采用 C 语言编写，源码工程内建所需基础组件，易于在各平台编译构建与部署配置。通过综合运用多种内网穿透与多路径分组转发策略，OpenGNB 具备很高的内网穿透与建链成功率，可协助用户将处于不同地域的主机或局域网组建为直接互通的虚拟局域网。

---

## 2. 内网穿透与数据转发机制

### 2.1 内网穿透能力

OpenGNB 的设计理念是不去探测和区分 NAT 的类型，而是依靠一整套相互配合的穿透策略，在各类复杂的网络环境中直接打通节点间的点对点连接：

- **多索引节点地址交换（`multi-index`）**：支持同时与多个公网 `index` 节点交换地址信息，充分发现在复杂网关映射下节点的多个公网地址与端口；
- **分级端口探测（`port-detect`）**：对尚未建立直连的对端节点发起小范围端口探测，并由专门的 `detect_worker` 线程定期执行大范围端口探测；
- **网关自动端口映射与多端口并发（`upnp` / `multi-socket`）**：通过 `gnb_es` 在本地网关自动建立 UPnP / NAT-PMP 端口映射，并支持同时监听多个 UDP 端口以提升穿透成功率；
- **节点地址扩散与缓存（`--notify-address` / `--node-cache-file`）**：将已建立连接的节点公网地址扩散给网内其他节点，并支持将有效地址缓存至文件以便重启后快速恢复连接；
- **局域网自动发现（`Discover in LAN`）与统一转发（`Unified Forwarding`）**：自动发现在同一局域网内的节点并建立直连，同时可借助同网内已建链的其他节点通过 `Unified Forwarding` 协同转发数据。

部分穿透策略（如大范围端口探测、多节点并发重传等）会产生额外的系统与网络资源开销，用户可根据实际网络环境按需配置。

### 2.2 数据转发模式

OpenGNB 支持点对点直连与多种数据转发模式，可根据网络连通状况自动切换或按用户配置策略转发 IP 分组：

- **点对点直连与标准转发（`Direct Forwarding` / `Standard Forwarding`）**：节点通过位于公网的 `index` 节点交换地址信息并建立点对点（P2P）直连通信；在绝大多数情况下，`index` 节点仅提供地址索引，不中转数据分组。当极端网络环境下无法建立点对点直连时，节点可通过用户指定的公网 `forward` 节点中继 IP 分组。
- **统一转发（`Unified Forwarding`）**：当两个节点无法直接建立点对点连接时，自动通过网内已经与双方建立点对点通信的其他在线节点转发 IP 分组，并支持多节点重传。网络中在线的节点越多，可供协同中转的路径就越多，内网穿透与互通的成功率越高。
- **中继转发（`Relay Forwarding`）**：支持用户自定义多跳中继路由，IP 分组在发往下一个中继节点前均会作加密处理。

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

### 2.3 完全支持 IPv6

- **虚拟网络层双栈**：虚拟网卡原生支持 IPv4 与 IPv6 地址分配，虚拟局域网内节点可通过虚拟 IPv4 或虚拟 IPv6 地址直接通信；
- **物理传输层双栈**：外网 UDP 套接字同时支持通过 IPv4 与 IPv6 链路进行地址索引、节点探测与数据分组传输，并可根据链路延迟择优发送数据分组。

---

## 3. 易用性与常见应用场景

### 3.1 核心组件分工

OpenGNB 编译构建完成后生成 4 个职责清晰的可执行文件：

- **`gnb`**：核心服务程序。负责虚拟网卡（TUN）初始化与读写、节点地址探测与维护、数据包过滤流水线（路由、压缩、加密）及数据分组转发。
- **`gnb_crypto`**：密钥工具。用于生成节点的 Ed25519 私钥与公钥文件，为标准模式下的节点身份验证和通信加密提供密钥基础。
- **`gnb_ctl`**：运行控制与状态诊断工具。通过访问 `gnb` 暴露的共享内存映射文件（如 `gnb.map`），查询节点运行状态、地址列表与延迟信息，并支持在线修改运行参数（如动态调整日志等级、触发日志轮转、执行核心热重启）。
- **`gnb_es`**：环境服务程序（Environment Service）。作为 `gnb` 的辅助进程，通过访问共享内存控制块，提供 UPnP / NAT-PMP 自动端口映射、域名动态解析（`resolv`）、局域网节点广播发现（`discover-in-lan`）及公网 IPv6 地址检测等功能。

此外，源码仓库内另附带配套配置向导目录 **`gnb_config/`**：基于纯 Bash（3.2+）直接输出终端控制序列绘制的零第三方依赖 TUI 配置界面（不依赖 `ncurses`/`dialog`/`whiptail`/`python`），支持键盘与鼠标操作及多语言切换，可在数分钟内面向 2～254 个节点完成网段规划、`route.conf` / `address.conf` / `node.conf` 生成、Ed25519 密钥创建与扩容补齐、独立节点配置包打包及部署手册（`OpenGNB_DEPLOY.md`）输出；同时提供无头命令行脚本 `gnb_node_generator.sh`。在工程根目录编译安装后，可执行 `make -f Makefile.<平台> conf` 或直接运行 `./gnb_config/gnb_config.sh` 启动（详见 [gnb_config/README.md](gnb_config/README.md)）。

### 3.2 部署与配置模式

OpenGNB 提供两种运行配置方式：

1. **标准配置模式**：通过配置目录（包含 `node.conf`、`address.conf`、`route.conf` 及各节点的 Ed25519 密钥）定义虚拟网络拓扑、路由规则与中继策略，适用于正式部署及多节点组网。除手工编写外，也可通过上述 `gnb_config` 向导快速生成全套节点配置包与密钥。
2. **`Lite` 模式（免配置文件模式）**：仅需在命令行指定节点 ID（`-n`）、`index` 地址（`-I`）与 `passcode`（`-p`）即可启动节点。**需明确注意：`Lite` 模式主要用于临时连通性测试与故障调试，该模式下未启用非对称加密保护，安全性较低，正式使用场景请采用标准配置模式。**

### 3.3 常见应用场景

- **异地局域网互联**：将位于不同物理位置的家庭局域网与办公室局域网连接为一个虚拟局域网，实现主机到网络（`host-to-net`）或网络到网络（`net-to-net`）的直接互访；
- **异地文件与内部服务共享**：无需将内部存储设备（如 NAS、文件服务器）或内部业务系统的端口暴露在公网上，即可在异地节点间安全访问内部服务与共享文件；
- **跨地域主机远程运维**：为分布在不同网络环境下的服务器或嵌入式设备建立稳定的虚拟管理内网，通过虚拟 IP 进行 SSH 等日常维护操作。

---

## 4. 安全机制

### 4.1 身份验证与数据加密

- **基于椭圆曲线数字签名的身份验证**：节点间以及安全索引模式（`safe-index`）下采用 Ed25519 数字签名验证节点身份，防止未授权节点伪造身份接入；
- **基于时间同步更新通信密钥**：各节点通过双方的公私钥协商基础密钥，并结合时间种子（`time_seed`）定时同步更新对称通信密钥；
- **端到端与逐跳加密保护**：数据分组支持 XOR 或 ARC4 加密传输；即使数据分组经过公网 `forward` 节点或中继节点转发，中转节点也无法解密和窥探载荷内容。

### 4.2 日志敏感信息隐藏

默认配置下启用地址安全选项（`addr_secure`），在控制台输出、日志文件及状态诊断信息中自动对公网 IP 地址等敏感字段做隐藏处理，降低日志外泄带来的网络暴露风险。

### 4.3 部署要求与网络安全风险提示

OpenGNB 所处的位置离操作系统底层较近、离应用层较远，部署与维护对使用者自身的网络技术有一定要求；同时出于安全性考虑，密钥生成、公钥交换与路由规划等部署步骤无法过度简化。

从网络安全角度而言，运行 OpenGNB 会改变主机自身的网络结构，在配置子网路由（`host-to-net` 或 `net-to-net`）时还会改变主机所在局域网的网络拓扑结构。如果使用者缺乏必要的网络安全经验与访问控制措施，可能会将安全风险引入所在的局域网。用户在决定部署前应充分评估自身的技术条件与网络安全管理能力。

---

## 5. 软件架构：模块化、在线热重启与高性能设计

### 5.1 模块化架构设计

OpenGNB 在工程实现上将平台网卡驱动、数据包处理工序与并发业务线程解耦为三类标准模块接口：

1. **跨平台虚拟网卡驱动模块（`gnb_tun_drv_t`）**
   将不同操作系统的虚拟网卡操作抽象为统一的接口结构体（包含 `init_tun`、`open_tun`、`read_tun`、`write_tun`、`close_tun`、`release_tun`），分别针对 Linux、macOS（Darwin）、FreeBSD、OpenBSD、NetBSD 以及 Windows（Wintun）提供独立实现，使核心逻辑与操作系统底层虚拟网卡接口隔离。
2. **数据包过滤流水线模块（`gnb_pf_t`）**
   对虚拟网卡方向（`pf_tun_frame` → `pf_tun_route` → `pf_tun_fwd`）与外网套接字方向（`pf_inet_frame` → `pf_inet_route` → `pf_inet_fwd`）的数据分组采用双向多阶段流水线处理。各功能模块通过注册表（`gnb_pf_mods`）挂载，按序完成报文调试输出（`gnb_pf_dump`）、虚拟路由寻址与转发决策（`gnb_pf_route`）、Zlib 数据压缩与解压（`gnb_pf_zip`）以及数据加密与解密（`gnb_pf_crypto_xor`、`gnb_pf_crypto_arc4`）。
3. **多线程 Worker 模块体系（`gnb_worker_t`）**
   核心运行时业务封装为统一的 `gnb_worker_t` 接口模块，各 Worker 职责独立并可按配置启用：
   - `primary_worker`：负责虚拟网卡读写、UDP 套接字主事件循环及向其他 Worker 分发负载；
   - `node_worker`：负责节点间控制帧通信、Ping/Pong 延迟测速、状态维护与 `Unified Forwarding` 节点同步；
   - `index_worker`（及 `secure_index_worker`）：负责向 `index` 节点注册本地地址并查询对端节点地址；
   - `index_service_worker`（及 `secure_index_service_worker`）：作为 `index` 节点提供地址索引服务，处理节点注册与地址查询；
   - `detect_worker`：负责端口范围探测（`port-detect`），辅助打通内网连接；
   - `pf_worker`（`pf_worker_ring`）：多线程并发执行数据包过滤（`gnb_pf`）流水线。

### 5.2 共享内存控制块（`gnb_ctl_block`）与在线热重启

OpenGNB 将配置区（`conf_zone`）、核心运行数据区（`core_zone`）、状态区（`status_zone`）与节点表（`node_zone`）保存在基于 `mmap` 的共享内存映射文件中。`gnb` 主进程、`gnb_ctl` 控制工具与 `gnb_es` 环境服务直接通过该共享内存区域交换状态与控制指令。

依托共享内存控制块设计，用户无需终止（kill）正在运行的 `gnb` 进程，即可通过 `gnb_ctl` 工具在线完成以下操作：

- **在线热重启（Hot Restart）**：通过 `gnb_ctl -b gnb.map --restart`（或向进程发送 `SIGHUP` 信号）触发核心热重启，重新加载配置文件与节点路由表；
- **动态日志控制与轮转**：在进程运行期间实时修改控制台、文件或 UDP 日志的输出级别，细粒度调整各子模块（如 `core`、`pf`、`node`、`index` 等）的日志等级，或主动触发日志文件归档轮转（`log.trigger=rotate`）。

### 5.3 高性能设计

- **无锁环形缓冲区（`gnb_ring_buffer_fixed`）**：各 `gnb_worker` 线程之间采用固定分块大小、基于位掩码（`block_num_mask`）运算的环形缓冲区传递数据，整个工程内部无锁运行，避免多线程锁竞争与系统上下文切换开销；
- **多核 CPU 并行加速（`pf-worker`）**：支持通过 `--pf-worker` 参数开启多个数据包处理工作线程组成 `pf_worker_ring`，利用多核 CPU 并行处理数据分组的加密/解密与压缩/解压（Zlib）；
- **预留帧首部偏移（`tun_payload_offset`）**：从虚拟网卡读入原始 IP 分组时预先在缓冲区留出协议帧首部空间，在后续 `gnb_pf` 流水线封装与转发过程中直接原位构建报文，尽量避免内存拷贝。

---

## 6. 高度可移植、多平台支持与技术规格说明

### 6.1 高度可移植与多平台支持

OpenGNB 使用标准 C 语言开发，项目源码已内建所需的加密、哈希、压缩及端口映射库代码（`ed25519`、`murmurhash`、`zlib`、`miniupnpc`、`libnatpmp`），编译时不依赖外部第三方库文件，可方便地移植到各类操作系统与硬件架构上。

目前已支持的操作系统及硬件平台包括：**Linux、Windows、macOS、FreeBSD、OpenBSD、NetBSD、树莓派（Raspberry Pi）、OpenWRT**。从服务器环境、桌面系统，到仅有 32MB 内存的 OpenWRT 嵌入式路由器，均可稳定运行 OpenGNB。

### 6.2 技术规格与局限说明

用户在评估是否采用 OpenGNB 前，请知悉项目当前的以下技术限制：

1. **仅支持三层（TUN）虚拟网卡**：OpenGNB 的虚拟网卡工作在 TUN 模式下实现网络层（第三层）IP 分组交换，不支持 TAP 模式，即不支持数据链路层（第二层）以太网帧交换；
2. **支持 CIDR 子网路由**：OpenGNB 已支持无类别域间路由（Classless Inter-Domain Routing，CIDR，`/1`～`/32` 最长前缀匹配），支持按实际前缀长度配置子网路由，并兼容点分十进制掩码、三列前缀数字及两列 `IP/prefix` 三种写法；
3. **不转发默认路由（Default Route）**：OpenGNB 不转发默认路由的 IP 帧（`/0` 默认掩码会被跳过不建表），在 `host-to-net` 和 `net-to-net` 模式下可以为特定配置子网的数据做转发，但不支持全流量代理转发；
4. **Windows 平台 IPv6 限制**：在 Windows 平台下，OpenGNB 虚拟网卡的 IPv6 功能目前暂无法正常工作。

---

[致谢名单](docs/THANKS_CN.md) | [免责声明](docs/disclaimer_cn.md)

## 7. 版权与许可声明

OpenGNB 是开源项目，采用 GNU General Public License v3.0 or later（GPLv3 及更高版本）许可证发布：

任何个人或商业机构均可在遵循 GPLv3 or later 许可的前提下，免费、自由地使用、修改和分发 OpenGNB 的源码；如果想闭源使用 OpenGNB 的源码，需取得开发团队的额外授权。
