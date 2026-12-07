# GNB 多路径择优与钉住（Best Path）需求与设计分析

- **基线版本**：gnb 1.6.9
- **触发场景**：CGNAT / 多出口 NAT 环境下，开启 `multi-socket` 后节点间直连路径抖动、偶发完全不通
- **核心目标**：在保留 `multi-socket` 穿透能力的前提下，将“谁后到就切向谁”的被动路径漂移，升级为“按三元组独立测距 + 择优滞回 + 钉住当前路径”的主动选路机制（默认 `off`）。

---

## 一、前因后果：现场症状与根因定位

### 1.1 现场症状
在 **节点 A（手机热点，运营商 CGNAT，公网 `123.138.183.221`）↔ 节点 B（OpenWrt，多出口 NAT 池）** 之间：
- **间歇性全断**：无任何配置或网络拓扑变更，`ping overlay` 在 30 秒内 0 丢包（RTT 44–318ms 抖动），随后会突然整段 100% 丢包，数分钟后自行恢复。
- **丢包期特征**：B 侧 `iptables` 统计来自 A 公网 IP 的 UDP 入包增量为 0、`gnb_tun` rx 增量为 0，说明 A 发出的包未能通过运营商 NAT 映射进入 B。
- **恢复期特征**：B 侧命中 `SRC=<A公网>:20163 DPT=9016` 后，`gnb_tun` rx 恢复正常增长。
- **地址簿与抓包特征**：开启 `multi-socket`（监听 `9016` + 4 个随机 UDP 端口）时，A 同时从多个本端端口发包，B 侧地址簿中 A 也同时存在 `9016` 与多个随机端口候选（`p|`/`d|`）；`/etc/init.d/firewall reload` 对照实验排除了本地防火墙问题。

### 1.2 根因结论
流量链路本身可达，故障卡在**“多条候选路径之间无序漂移”**：某一时刻通信正在使用一条健康的 `(对端IP, 对端端口, 本端socket)` 映射，但后续另一条映射已老化或劣化的候选路径上偶然收到一个控制帧，直接覆盖了当前发送路径，导致业务流量切入黑洞，直到数分钟后下一轮探测重新覆盖回来才恢复。

---

## 二、现有代码机制分析（1.6.9 基线）

对照 `src/` 源码，当前路径选择与维护机制存在以下 4 个核心现状：

1. **探测全 socket 齐发，但目标单一**：
   - `send_ping_frame`（`src/gnb_node_worker.c:188-211`）调用 `gnb_send_to_node`（`src/gnb_node.c:548-559`），对当前记录的 `node->udp_sockaddr4` 遍历全部 `udp4_socket_num` 个 socket 各发一遍。
2. **“当前发送路径”有 3 处无条件覆盖入口**：
   - `handle_ping_frame`（`src/gnb_node_worker.c:289-299`）
   - `handle_pong_frame`（`src/gnb_node_worker.c:440-442`）
   - `handle_detect_addr_frame`（`src/gnb_secure_index_worker.c:659-662`）
   - 上述三处均在收到控制帧时直接改写 `src_node->udp_sockaddr4` 和 `src_node->socket4_idx`。**只要任意一个非当前路径收到包，当前发送路径就会被立刻覆盖。**
3. **延迟只有 node 级单值，选路只看“新”不看“快”**：
   - `addr4_ping_latency_usec`（`src/gnb_node_worker.c:446`）仅记录最近一次匹配 `ping_ts_usec` 的探测延迟，没有 per-candidate 指标。
   - `gnb_select_available_address4`（`src/gnb_node.c:461`）按 `push → dynamic → resolv → static` 顺序及 `ts_sec` 最新选址；`latency_usec` 仅在 `gnb_p2p_forward_payload_to_node`（`src/gnb_node.c:563-585`）中用于 IPv4 与 IPv6 二选一。
4. **保活与中继回落周期较长**：
   - `GNB_NODE_PING_INTERVAL_SEC = 37s`、`GNB_NODE_UPDATE_INTERVAL_SEC = 75s`（`src/gnb_node_worker.c:42-44`）。
   - `gnb_std_uf_forward_payload_to_node`（`src/gnb_node.c:607`）依赖 `GNB_NODE_STATUS_IPV4_PONG` 状态位决定是否回落到 `standard / unified forwarding` 中继。

---

## 三、设计思路与关键工程要点

### 3.1 路径的完整身份定义
一条候选路径必须定义为三元组：
$$\text{Candidate} = (\text{对端公网 IP},\ \text{对端端口},\ \text{本端 socket\_idx})$$
只固定对端 IP 而不锁定对端端口和本端 `socket_idx`，在 CGNAT + `multi-socket` 下仍会发生端口与 NAT 映射漂移。

### 3.2 核心模块设计

1. **独立候选路径表（挂载于 `gnb_node_t`）**
   - 考虑到 `multi-socket`（5 个 socket）× 对端多端口（2–4 个）的组合数，建议每 peer 维护 **16 或 32 条**候选（8 条在多出口场景下偏小，易淘汰有效路径）。
   - 字段包含：三元组、EWMA RTT（微秒）、最近成功时间戳、连续探测失败计数、路径状态（active / probing / dead），沿用 120s 过期淘汰。

2. **独立测距与回包归因（关键协议细节）**
   - 现网 `handle_ping_frame` 回复 `PONG` 时调用的是 `gnb_send_to_node`（发往对端 `udp_sockaddr4` 并遍历全 socket），这会导致两个问题：**本端用非当前 socket 发出的探测收不到原路回包**，以及**全候选 × 全 socket 探测引发控制面流量放大**。
   - 因此开启 `best-path` 后，需要让探测包按候选指定的 `local_socket_idx` 单 socket 定向发送，且对端回 `PONG` 时尽量按来包源地址/收包 socket 原路返回（或在 `PONG` 中仅针对收包路径回包），收包端按 `(源IP, 源端口, 收包 socket_idx)` 精准归因并做 EWMA 平滑。

3. **择优器与防抖（滞回 + 最小驻留）**
   - 独立封装选择器函数，仅在“新鲜且 RTT 有效”的候选中择优。
   - **切换条件**：当前钉住路径失效（连续 N 次无 `PONG`），**或** 新候选 EWMA RTT 显著优于当前路径（如优 20% 以上）**且**满足最小驻留时间（`best-path-dwell-sec`，或连续 K 个周期更优），避免单次抖动引发乒乓切换。

4. **统一写入闸门（覆盖 `node_worker` 与 `index_worker`）**
   - 开启 `best-path` 后，**只有选择器**允许修改 `node->udp_sockaddr4` 与 `node->socket4_idx`。
   - `gnb_node_worker.c` 的 `handle_ping_frame` / `handle_pong_frame` **以及** `gnb_secure_index_worker.c` 的 `handle_detect_addr_frame` 都必须加开关判断：开启时只更新候选表/地址簿，不再直接覆盖发送路径（LAN ping 等既有特判可按需保留）。
   - **跨线程写安全**：`primary_worker` 读取 `udp_sockaddr4` 和 `socket4_idx` 发数据，`node_worker` 写入。切换时需注意写入顺序或快照一致性，避免主线程读到“新 IP + 旧 socket_idx”的错配组合；同时同步将选中候选的 EWMA RTT 写入 `addr4_ping_latency_usec`，确保与 IPv6 选路逻辑协同。

5. **快速失效检测与中继回落**
   - 37s 的默认 ping 间隔下，连续 N 次失败需要 1–2 分钟才能感知断流，建议为当前钉住路径提供更短的保活/探测节奏（或可配置探测周期）。
   - 当所有直连候选均不可用时，选择器应**立即清除 `GNB_NODE_STATUS_IPV4_PONG` 标志位**，让 `gnb_std_uf_forward_payload_to_node` 即时回落到 `standard / unified forwarding` 中继，无需干等 75s 超时。

6. **默认关闭与可观测性**
   - 配置项：`node.conf` 新增 `best-path latency on|off`（默认 `off`），可选 `best-path-switch-ratio`、`best-path-dwell-sec`。**`off` 时代码路径与现有 1.6.9 行为完全等价。**
   - 观测：`gnb_ctl -a` 标记当前选中路径（如 `*`）并展示各候选 RTT 与新鲜度；`gnb_ctl -s` 展示当前钉住三元组；路径切换时打印一条 INFO 日志（旧三元组 → 新三元组、触发原因、RTT 对比）。
   - 升级注意：`gnb_node_t` 结构体布局变化会影响共享内存映射（`gnb_block_node`），`gnb` 与 `gnb_ctl` 需同版本构建升级，不涉及线上通信协议变更。

---

## 四、明确边界（非目标）

- **不关闭 `multi-socket`**：多 socket 是复杂 NAT 下维持穿透成功率的基础，不能因路径漂移而削弱穿透能力。
- **不强制静态公网 IP**：违背 P2P 穿透的适用场景。
- **不在 gnb 内核内置运营商策略**：如“同运营商优先”等策略属于上层运维语义，gnb 内核只依赖客观可测的网络指标（RTT、丢包、稳定性）；未来如有需要，可预留外部权重/标签注入接口，内核不感知运营商概念。
- **不改变 `standard / unified forwarding` 语义**，首期聚焦 IPv4 直连候选优化。

---

## 五、验收标准

| 编号 | 验收项 | 判据 |
|---|---|---|
| A1 | 默认等价性 | `best-path off` 时，行为、日志与 1.6.9 基线完全一致 |
| A2 | 择优正确性 | 对特定端口注入丢包或 `tc` 延迟劣化后，自动切换至更优候选 |
| A3 | 抗震荡能力 | 模拟高抖动输入下，滞回与驻留生效，无频繁往返切换 |
| A4 | 失效快切 | 钉住路径断流后，在预期周期内切走，不长期卡死 |
| A5 | 中继安全回落 | 全部直连候选不可用时，立即清除直连状态并回落中继 |
| A6 | 现网改善 | 手机热点 ↔ 多出口 OpenWrt 连续运行对比：丢包率、P95 延迟与断流次数显著低于基线 |
