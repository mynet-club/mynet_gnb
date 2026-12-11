# MyNet iOS 客户端（`mynet_ios`）分阶段规划方案

- **日期**：2026-12-10
- **状态**：规划定稿（已初始化第一阶段 `gnb_ios`）
- **适用仓库**：`mynet_ios`（新建 iOS 工程）、`mynet_gnb`（第二/三阶段数据面）、`mynet_agent`（第二阶段控制面）、`mynet_gui`（第二阶段 UI）、`mynet_utc`（第三阶段加速面）
- **核心路线**：iOS `NEPacketTunnelProvider` + App Group（`group.club.mynet.ios`）+ 方案 A（`NEPacketTunnelFlow` + `socketpair(AF_UNIX, SOCK_DGRAM)` 桥接）+ 静态链接 `libgnb_ios.a`

## 1. 目标与分阶段总览

与 `mynet_android` 保持对称的三阶段推进节奏，风险隔离、逐层叠加：

| 阶段 | 代号 / 主题 | 基线与核心目标 | 交付形态 |
| :--- | :--- | :--- | :--- |
| **Phase 1** | `gnb_ios`（数据面 PoC） | 基于上游 `opengnb/opengnb@4948ca6`（v1.6.9 最新提交，已含 `b6eaa21` 640B 队列修复与 `S` 标志静态转发），跑通 `NEPacketTunnelProvider` + `libgnb_ios.a` 在真机上的编译、连通、Wi-Fi ↔ 5G 切换、息屏保活与 50 MB Jetsam 稳定性；同时形成纯净上游 PR patch | 极简 SwiftUI 调试 App（支持 USB / iOS「文件」App 导入 `conf/`） |
| **Phase 2** | `mynet_agent` + `mynet_gui`（控制面与 UI） | 数据面切换指向 `mynet_gnb`（复用同一份 ~12 行 iOS 驱动宏）；集成 Go `gomobile` XCFramework 与 `WKWebView` 承载 `mynet_gui`，实现单域登录与配置自动同步 | 可日常使用的 MyNet iOS MVP |
| **Phase 3** | `Proxy` + `UTC`（加速与分流） | 落地 Proxy Exit 客户端分流（虚拟 DNS + FakeIP）与 `utcd` 加密中继加速（含 Fail-Open 自动回退） | 完整版 MyNet iOS 客户端 |

## 2. 第一阶段技术基线与架构决策

### 2.1 基线策略：Phase 1 对齐上游 `opengnb@4948ca6`，Phase 2/3 无缝切回 `mynet_gnb`

- 上游 `opengnb/opengnb` 最新提交 `4948ca6`（`ver1.6.9 节点地址增加静态地址转发属性,bugfix`）已完整包含 640B 队列块与 `S` 标志静态转发。
- 第一阶段将上游 `4948ca6` 置于 `mynet_ios/third_party/opengnb/`，仅在 `src/gnb_tun_drv.h` 与 `src/gnb_core.c` 中新增 `#if defined(GNB_IOS_BUILD) || (defined(__APPLE__) && TARGET_OS_IPHONE)` 条件编译分支，确保 `git diff` 可直接导出为面向作者的纯净 PR patch。
- 第二阶段切回 `mynet_gnb` 时，仅需将同一份 ~12 行驱动宏合入 `mynet_gnb`，并将构建脚本源码路径切换为 `../mynet_gnb`。

### 2.2 `NEPacketTunnelProvider` 50 MB Jetsam 内存红线与强制裁剪参数

实测 `arm64` LP64 下核心结构尺寸：`gnb_core_t = 2,600 B`、`gnb_conf_t = 8,744 B`、`gnb_node_t = 3,480 B`、`gnb_ctl_core_zone_t = 147,584 B`。为将总物理内存（`phys_footprint`）控制在 **12–18 MB**（留出 >30 MB 余量），C 桥接层硬编码强制以下参数：

| 参数 | 默认值 | iOS 强制值 | 内存收益与原因 |
| :--- | :--- | :--- | :--- |
| `--index-service-worker` | `on` | **`off`** | 省 2.5 MB 队列 + ~0.4 MB LRU + 1 条线程（手机不做索引服务端） |
| `--pf-worker` | `0` | **`0`（锁死）** | 开启 1 个即分配 64.4 MB 队列，直接触发 Jetsam OOM |
| `--node-worker-queue` | `0xFFF` (4096) | **`255` (`0xFF`)** | 从 2.50 MB 降至 160 KB |
| `--index-worker-queue` | `0xFFF` (4096) | **`255` (`0xFF`)** | 从 2.50 MB 降至 160 KB |
| `--memory` | `tiny` | **`tiny`** | `payload_block_size = 8 KB`、`max_heap_fragment = 8192` |
| `--zip-level` | `0` | **`0`** | 省 ~290 KB zlib 缓存与移动端 CPU/电量开销 |
| `--multi-socket` | `off` | **`off`（默认）** | 仅开 1×UDPv4 + 1×UDPv6，降低 NAT 端口保活唤醒频率 |

> **Phase 2 内存预警**：集成 Go `gomobile`（`mynet_agent`）时，优先将控制面运行在主 App 进程中通过 App Group 同步配置；如必须在 Extension 内运行，须显式设置 `GOMEMLIMIT=12MiB` 与 `GOGC=20`。

### 2.3 TUN 驱动桥接（方案 A：`NEPacketTunnelFlow` + `socketpair`）

- 采用 100% App Store 审核合规的 `NEPacketTunnelFlow`（`readPackets` / `writePackets`）与 `socketpair(AF_UNIX, SOCK_DGRAM, 0, fds)` 桥接，**严禁**使用私有 KVC（`packetFlow.socket.fileDescriptor`）。
- `SOCK_DGRAM` 天然保留 L3 IP 包边界且兼容 `gnb_primary_worker.c` 的 `select(tun_fd)`；两端均设置 `SO_SNDBUF` / `SO_RCVBUF = 512 KB`。
- **无 4 字节 PI 头**：`NEPacketTunnelFlow` 收发的是纯 L3 IP 包（与 `gnb_drv_android.c` 一致），`gnb_drv_ios.c` 直接 `read()`/`write()`，不复用 `gnb_drv_darwin.c` 的 `readv`/`writev` 4 字节协议头逻辑。Swift 写回 `packetFlow` 时通过首字节高 4 位判定协议族（`6 -> AF_INET6`，其余 `AF_INET`）。

### 2.4 防路由环路、NAT64 与网络切换

- **防路由环路**：Phase 1 仅把 `route.conf` 解析出的虚拟网段与内网路由加入 `NEIPv4Settings.includedRoutes`，不配置 `0.0.0.0/0`；同时保留 `excludedRoutes` 排除 `address.conf` 中的静态公网 IP，为 Phase 3 全局/Proxy 分流打底。
- **纯 IPv6 / NAT64 蜂窝合规**：Index/Forward 节点优先配置 IPv6 双栈；当系统处于纯 IPv6 + NAT64 蜂窝网时，由 Swift/C 适配层通过系统 `getaddrinfo(..., AF_UNSPEC)` 合成 RFC 6052 NAT64 地址走 `udp_ipv6_sockets`。
- **Wi-Fi ↔ 5G 切换**：`PacketTunnelProvider` 通过 KVO 监听 `self.defaultPath`，做 400ms 防抖后调用 C 侧 `gnb_ios_rebind_sockets()`，重建 UDPv4/UDPv6 socket 并唤醒 `primary_worker` 刷新 `select` 集合。
- **息屏保活与干净退出**：
  - 在 `NEPacketTunnelProvider.wake()` 触发轻量重绑/探测检查。
  - 安装不带 `SA_RESTART` 的 `SIGALRM` 处理器并忽略 `SIGPIPE`；停止隧道时关闭 `socketpair` Swift 端，立即唤醒阻塞的 `select(tun_fd)` 返回 EOF，确保 `stopTunnel` 在 1 秒内完成释放。

## 3. 工程结构与标识符约定

- **主 App Bundle ID**：`club.mynet.gnb`
- **Tunnel Extension Bundle ID**：`club.mynet.gnb.tunnel`
- **App Group ID**：`group.club.mynet.ios`
- **App Group 目录布局**：
  - `<AppGroup>/conf/`：静态配置（`node.conf`、`route.conf`、`address.conf`、`security/`）
  - `<AppGroup>/run/`：运行时文件（`gnb.map`、`gnb.pid`、`node_cache.dump`、`logs/std.log`、`status.txt`）

## 4. 第一阶段验收标准（DoD）

- [ ] `scripts/build_gnb_ios.sh` 零警告编出 `arm64` `libgnb_ios.a`，且 `third_party/opengnb` 的 `git diff` 保持纯净、可直接生成上游 PR patch。
- [ ] 通过 Finder（USB 文件共享）或 iOS「文件」App 导入 `conf/` 后，主 App 一键同步至 App Group 并拉起 VPN，与现有 Mac/OpenWrt 节点双向 `ping` 与 TCP 访问正常。
- [ ] Wi-Fi ↔ 5G 切换后 10 秒内自动恢复互通；锁屏 15 分钟以上唤醒后连通正常。
- [ ] Xcode Instruments / 内存监控下 Extension 稳态 `phys_footprint` < 20 MB，连续启停 10 次无崩溃、无 fd 泄漏、无 `0xdead10cc`。

## 5. 前置条件提醒

1. **付费 Apple Developer 账号（\$99/年）**：`packet-tunnel-provider` 与 `App Groups` Entitlement 不支持免费 Personal Team 真机签名。
2. **本机安装精简版 Xcode**：仅勾选 iOS Platform SDK（跳过 watchOS/tvOS/visionOS 模拟器运行时），并执行 `sudo xcode-select -s /Applications/Xcode.app/Contents/Developer`。
