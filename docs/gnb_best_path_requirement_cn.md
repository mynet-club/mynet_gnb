# GNB 多路径择优与钉住（Best Path）需求文档

- 状态：需求草案（未实现）
- 日期：2026-11-26
- 触发场景：CGNAT / 多出口网络下，`multi-socket` 节点间直连路径抖动、偶发完全不通
- 关联代码版本：本地 gnb 1.6.9 基线（含 MyNet 侧 index push 队列修复 9b6c9c4）

## 1. 背景与问题

### 1.1 现场症状

节点 A（手机热点，运营商 CGNAT）↔ 节点 B（OpenWrt，多出口 NAT 池）之间：

- 同一对节点、无任何配置变更，`ping overlay` 在 30 秒采样内 0 丢包（44–318ms 抖动），随后可能整段 100% 丢失，数分钟后自行恢复；
- 丢包期间 B 侧统计：来自 A 公网 IP 的 UDP 计数为 0、`gnb_tun` 收包增量为 0，即 A 的包未通过运营商 NAT 进入 B；
- 恢复期间 B 侧可见 `SRC=<A公网>:20163 DPT=9016`，`gnb_tun` 收包正常增长。
- A 侧抓包：同一时刻 A 的 gnb 数据既从监听端口 9016 发出，也从多个随机端口发出；B 侧地址簿中 A 的候选端口也随之出现多组。

结论：流量本身没问题，卡在“**多条候选路径之间来回漂移**”——某些时刻选中的路径其 NAT 映射已失效。

### 1.2 现状机制（代码事实）

1. **打洞全 socket 齐发**：发 ping 走 `gnb_send_to_node`，对全部 UDP socket 各发一遍
   （`src/gnb_node_worker.c:188-211`，`src/gnb_node.c:550` 附近的 socket 循环）。
2. **“当前路径”被任意回包覆盖**：收到 ping/pong 后直接用“源地址 + 收包 socket”改写
   `udp_sockaddr4 / socket4_idx`（`src/gnb_node_worker.c:289-299`、`:441-442`）。
   谁的包后到，后续发送就跟谁走。
3. **延迟只有 node 级单值**：`addr4_ping_latency_usec` 只对应最近一次探测
   （`src/gnb_node_worker.c:446`），无 per-socket / per-candidate 指标。
4. **候选选择按“新”不按“快”**：`gnb_select_available_address4` 按
   push → dynamic → resolv → static 的顺序、各表内取 `ts_sec` 最新
   （`src/gnb_node.c:461`）；`latency_usec` 仅用于 IPv4/IPv6 二选一
   （`src/gnb_node.c:563-585`）。
5. **候选来源与容量**：dynamic 16 条、push 6 条、static 6 条，120 秒过期
   （`src/gnb_node_type.h:71-74`、`src/gnb_address.h:23`）；`multi-socket on` 时
   监听 9016 + 4 个随机 UDP 端口（`src/gnb_conf_file.c:799`）。

一句话：**已有“多路径”和“测量动作”，缺“每条路径的指标”和“择优后禁止被覆盖的闸门”。**

## 2. 需求

> 路径（candidate）的完整身份 = `(对端公网 IP, 对端端口, 本端 socket)` 三元组。
> 三者缺一不可：只固定 IP 而端口/本端 socket 漂移，就是本次故障的成因。

- **R1 候选建模**：每个 peer 维护独立候选路径表（建议 8 条），字段至少包含
  三元组、EWMA RTT、最近成功时间、连续失败计数、状态。
- **R2 独立测量**：每条候选的 RTT 必须用该候选对应的本端 socket 测量；
  探测覆盖全部新鲜候选（可复用现有 ping 周期与全 socket 发送），pong 回来按
  “源地址 + 源端口 + 收包 socket”归因，EWMA 平滑；超时/过期（沿用 120s）
  淘汰。
- **R3 择优与滞回**：每个周期在“新鲜且 RTT 有效”的候选中取最小；
  仅当当前路径失效（连续丢探测）或新路径显著更优（默认优 20% 以上）时切换，
  防止来回震荡。
- **R4 钉住**：开启该特性后，收到的 ping/pong 不再直接改写
  `udp_sockaddr4 / socket4_idx`，只更新候选表；**只有选择器能改写当前路径**。
- **R5 失效重选与回落**：钉住的路径连续 N 个周期无 pong 时立即重选；
  无任何可用直连候选时，行为与现状一致（回落 standard / unified forwarding 中继）。
- **R6 默认关闭、行为等价**：配置缺省 off；off 时代码路径与当前实现逐字节等价。
- **R7 可观测**：`gnb_ctl -a` 标记当前选中项（如 `*`）、展示各候选 RTT 与新鲜度；
  `gnb_ctl -s` 展示当前钉住路径；切换时输出一条 INFO 日志（旧→新、原因、RTT）。
- **R8 可配置**：`node.conf` 新增 `best-path latency on|off`（默认 off），
  可选 `best-path-switch-ratio`、`best-path-dwell-sec`；argv 与示例同步。

## 3. 非目标（明确边界）

- **不做**“配静态 IP 固定端点”方案：有静态公网 IP 就无需穿透，背离产品目的。
- **不做**“关闭 multi-socket”：多 socket 是穿透成功率的来源，不能因噎废食。
- **不在 gnb 内核实现运营商策略**：
  国内跨网结算后运营商有意劣化跨网流量，多出口场景下“同运营商优先”在业务上
  更合理——但这属于**运维/策略依赖**，不是 gnb 这种网络底层该内置的知识。
  gnb 只按可测量的技术指标（RTT、丢包、稳定性）选路。
  若运维确有需要，扩展方向是在候选上支持**外部注入的偏好权重/标签**
  （由上层决定“同运营商”“同区域”等语义），内核不感知运营商概念。本期不做。
- **不改** unified / standard forwarding 的既有语义与路径选择。

## 4. 设计要点（实现建议）

1. **候选表**：新增于 `gnb_node_t`（进入 `gnb_block_node`，gnb 与 gnb_ctl 同版本
   构建即可；本地 map，不涉及线上协议）。
2. **测量**：`send_ping_frame` 目标从“当前地址”扩展为“全部新鲜候选地址”，
   保持全 socket 发送；pong 处理按三元组 upsert + EWMA；失败计数与 120s 过期。
3. **选择器**：独立函数（便于单测），输入候选表与当前路径，输出“是否切换/切到哪”；
   切换时同步写 `udp_sockaddr4 + socket4_idx`。
4. **写入闸门**：在 `handle_ping_frame` / `handle_pong_frame` 的地址写回处加
   `best-path` 开关判断；保留 LAN ping / attachment 的既有特判。
5. **配置与展示**：`gnb_conf_file.c` / `gnb_conf_type.h` / `gnb_argv.c` 增加配置；
   `ctl/gnb_ctl_dump.c` 增加标记与字段。
6. **改动面**：`gnb_node_type.h`、`gnb_node_worker.c`、`gnb_node.c`、
   `gnb_conf_file.c`、`gnb_conf_type.h`、`gnb_argv.c`、`ctl/gnb_ctl_dump.c`、
   文档与 examples。核心代码量预估 300–400 行 C。

## 5. 验收标准

| 编号 | 验收项 | 判据 |
|---|---|---|
| A1 | 默认行为等价 | `best-path off` 时，与当前版本行为/日志逐项一致 |
| A2 | 择优正确 | 人为劣化某条候选（按端口 DROP / tc 延迟）后，自动切到更优候选 |
| A3 | 不震荡 | 合成抖动输入下切换次数受限（滞回生效），无往返抖动 |
| A4 | 失效重选 | 钉住路径连续丢探测后，在 N 个周期内切走 |
| A5 | 回落安全 | 全部直连候选不可用时，回落中继，不劣于现状 |
| A6 | 现场改善 | `.181 ↔ .184` 连续 10 分钟：丢包率、P95 延迟、切换次数对比基线（44–318ms 抖动、偶发整体断） |

## 6. 风险与兼容

- 触碰 NAT 穿透核心：以 R6（默认 off + 路径隔离）为第一验收项。
- 对称 NAT 下可能无任何可用直连候选：回落中继，不改变现状上限。
- 钉住按方向独立生效：两端都要开启，才能同时稳定双向发送路径。
- `gnb_block_node` 布局变化：gnb 与 gnb_ctl 必须同版本升级（本地文件，无线路协议影响）。

## 7. 附录 A：现场证据（2026-11-26）

- 节点：`.181`（Mac，手机热点 CGNAT，公网 `123.138.183.221`）、
  `.184`（OpenWrt，出口 `222.131.68.131`/`111.206.4.199` 因目的地而异）。
- 丢包时刻：`.184` 上 `iptables -t mangle PREROUTING -s 123.138.183.221 -p udp` 计数为 0，
  `gnb_tun` rx 增量为 0；同窗本机 ping 100% 丢失。
- 恢复时刻：同计数规则命中 `SRC=123.138.183.221 SPT=20163 DPT=9016`，
  `gnb_tun` rx +19，ping 24/24。
- 抖动基线：30 秒 0 丢包，RTT 44–318ms（stddev 51ms）。
- 地址簿观察：同一 peer 同时存在 9016 与多个随机端口候选（`p|`/`d|` 行），
  与 `multi-socket`（5 个 socket）行为一致。
- 对照实验：`/etc/init.d/firewall reload` 不是诱因（reload 后反而恢复）；
  根因是候选路径漂移到已失效的 NAT 映射。
