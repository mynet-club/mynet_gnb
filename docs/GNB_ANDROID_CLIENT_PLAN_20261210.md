# MyNet Android 客户端（基于 `mynet_gnb`）分阶段规划方案

- **日期**：2026-12-10
- **状态**：规划定稿（待启动第一阶段）
- **适用仓库**：`mynet_gnb`（数据面）、`mynet_android`（新建 Android 工程）、`mynet_agent`（第二阶段控制面）、`mynet_gui`（第二阶段 UI）、`mynet_utc`（第三阶段加速面）
- **核心路线**：免 Root Android `VpnService` + 独立 `:vpn` 进程 + JNI 加载 `libgnb.so`

## 1. 目标与分阶段总览

为 MyNet 体系补齐 Android 移动端能力，采取**风险隔离、逐层叠加**的三阶段推进策略：

| 阶段 | 代号 / 主题 | 核心目标 | 交付形态 |
| :--- | :--- | :--- | :--- |
| **Phase 1** | `gnb_android`（数据面 PoC） | 跑通 `mynet_gnb` 在 Android `VpnService` 下的编译、运行、P2P 互通、防环路与网络切换恢复 | 极简调试 APK（无业务 UI，通过 USB / `adb push` 写入配置文件） |
| **Phase 2** | `mynet_agent` + `mynet_gui`（控制面与 UI） | 接入 MyNet 网关登录、自动配置下发、心跳与节点监控，摆脱手动写配置 | 可日常使用的 MyNet Android MVP（Go `gomobile` SDK + WebView 承载 `mynet_gui`） |
| **Phase 3** | `Proxy` + `UTC`（加速与分流） | 落地 Proxy Exit 客户端分流（含域名加速 DNS 接管、分应用代理）及 `utcd` 加密中继加速与 Fail-Open | 完整版 MyNet Android 客户端 |

## 2. `mynet_gnb` 源码级可行性与架构约束

### 2.1 天然适配优势（源码实证）

1. **零外部动态库依赖**：`Makefile.inc` 与 `libs/` 已将 `ed25519`、`zlib`、`murmurhash`、`miniupnpc`、`libnatpmp` 全部 vendored，编译为 Android NDK 共享库仅需 Bionic libc 内置的 `pthread`。
2. **TUN 驱动抽象极简**：`src/gnb_tun_drv.h` 仅包含 6 个函数指针（`init_tun`、`open_tun`、`read_tun`、`write_tun`、`close_tun`、`release_tun`），且 `src/linux/gnb_drv_linux.c` 使用 `IFF_TUN | IFF_NO_PI`（无 4 字节协议头），与 Android `VpnService.Builder.establish()` 返回的 `tun_fd` 数据帧格式 100% 一致。
3. **无 Bionic 禁用 API**：全库 **0 处 `pthread_cancel`**；`src/gnb_primary_worker.c` 主循环采用 `select()`（1.01s 超时）+ `thread_worker_flag` 退出，停止时不会卡死在阻塞 `read(tun_fd)` 上。
4. **共享内存无需 `/dev/shm`**：`src/gnb_mmap.c` 使用普通文件 `open() + ftruncate() + mmap(MAP_SHARED)`，放于 App 内部私有目录即可免 Root 运行。
5. **用户态策略引擎**：`src/gnb_utc_service.c` 与 `src/gnb_proxy.c`（客户端选路）均为纯用户态 C 实现，不依赖 Linux 内核 `iptables`/`ipset`/`nftables`。
6. **已有构建宏预留**：`src/unix/unix_platform.c` 已存在 `GNB_ANDROID_BUILD` 条件编译分支。

### 2.2 必须遵守的架构约束

- **对 `mynet_gnb` 主干最小侵入**：不改动 Linux / OpenWrt / macOS / Windows 既有核心逻辑，所有 Android 专属代码隔离在 `src/android/` 与 `#if defined(__ANDROID__)` / `#if defined(GNB_ANDROID_BUILD)` 条件编译块内。
- **双进程强制隔离（处理 `exit()` 风险）**：`gnb_conf_file.c`、`gnb_keys.c`、`gnb_core.c`、`gnb_primary_worker.c` 等存在 50+ 处 `exit(1)` / `exit(0)`。因此必须将 `VpnService` 运行在独立进程 `android:process=":vpn"` 中，在该进程内通过 JNI 加载 `libgnb.so`：
  - 彻底隔离 native crash 或 `exit()`，绝不拖垮主 UI 进程；
  - 零 IPC 传递 `tun_fd` 与调用 `VpnService.protect(fd)`（省去 Unix Socket `SCM_RIGHTS`）；
  - 绕开 Android 10+（API 29+）SELinux 禁止 App 从私有目录 `exec()` 二进制的限制。
- **双层目录分离（避开 FUSE / 权限坑）**：
  - **配置目录（`conf_dir`）**：`/sdcard/Android/data/<pkg>/files/conf/`（`context.getExternalFilesDir(null)`），供第一阶段免 Root 直接 `adb push` 写入 `node.conf`、`route.conf`、`address.conf`、`security/`。
  - **运行目录（`map_file`、`pid_file`、`node_cache_file`、`utc_state_dir`、`log_path`）**：`/data/user/0/<pkg>/files/run/`（`context.filesDir`），确保 `mmap(MAP_SHARED)`、`flock` 和 `0600` 权限校验正常工作（`/sdcard` 的 FUSE 挂载不支持这些语义）。

## 3. 第一阶段：`gnb_android`（数据面 PoC）

### 3.1 范围与非目标

- **本阶段要做**：
  - 将 `mynet_gnb` 交叉编译为 `libgnb.so`（`arm64-v8a` 为主，兼顾 `armeabi-v7a`）。
  - 实现 `VpnService` 注入 `tun_fd` 与 `VpnService.protect(fd)` 防路由环路回调。
  - 实现单页极简调试外壳（启停按钮 + 实时滚动日志 + `adb` 广播控制）。
  - 验证 P2P 互通、中继转发、Wi-Fi/蜂窝网络切换重连与多次启停稳定性。
- **本阶段不做**：不开发业务 UI、不集成 `mynet_agent` / 登录、不集成 `utcd`、不做 Proxy 域名分流。

### 3.2 `mynet_gnb` 最小改造清单

| 文件路径 | 改动性质 | 改动内容说明 |
| :--- | :--- | :--- |
| `src/gnb_tun_drv.h` | 增量（约 4 行） | 在 `#if defined(__ANDROID__)` 下声明 `extern gnb_tun_drv_t gnb_tun_drv_android;` |
| `src/gnb.h` | 增量（约 6 行） | 定义 `typedef int (*gnb_protect_socket_fn)(int fd, void *ctx);`，复用现有 `void *platform_ctx` 或在 `gnb_core_t` 增加 Android 平台回调结构 |
| `src/gnb_core.c` | 增量（约 20 行） | 1. `#if defined(__ANDROID__)` 下绑定 `gnb_core->drv = &gnb_tun_drv_android;`<br>2. 在 4 处 UDP `socket()` 创建后（`udp_ipv6_sockets[i]` 与 `udp_ipv4_sockets[i]`）若注册了 `protect_socket` 回调，则立即调用 `protect_socket(fd, ctx)` |
| `src/gnb_log.c` | 增量（约 6 行） | 可选：日志 UDP socket 创建后执行 protect，或 Android 构建默认关闭 UDP 日志、定向到文件与 `logcat` |
| `src/gnb_primary_worker.c` | 增量（约 15 行） | Android 构建下在 `:vpn` 进程内以 `pipe()`/`eventfd` 替代 `pthread_kill(..., SIGALRM)` 打断 `select()`，避免与 ART 虚拟机信号处理冲突 |
| `src/android/gnb_drv_android.c` | **新增**（约 80 行） | 实现 `gnb_tun_drv_android`：`init_tun`、`open_tun`（直接接管上层传入的 `tun_fd`，不做 `/dev/net/tun` 和 `ioctl`）、`read_tun`/`write_tun`（标准 `read`/`write`）、`close_tun`（仅置位，fd 生命周期交由 Kotlin `ParcelFileDescriptor.close()` 统一管理） |
| `src/android/gnb_android_jni.c` | **新增**（约 180 行） | 封装 JNI 接口：`nativeStart(confDir, runDir, tunFd, protectCallback)`、`nativeStop()`、`nativeIsRunning()`、`nativeDumpStats()`；负责构造 `gnb_conf_t`（强制 `daemon=0`、指定 `map_file`/`log_path` 到 `runDir`）、执行 `gnb_core_create`/`start`/`stop`/`release` |

### 3.3 `mynet_android` 工程结构（Phase 1）

```text
mynet_android/
├── app/
│   ├── build.gradle.kts              # NDK / CMake / ABI (arm64-v8a, armeabi-v7a) / 16KB page alignment
│   └── src/main/
│       ├── AndroidManifest.xml       # FOREGROUND_SERVICE, BIND_VPN_SERVICE, :vpn 独立进程声明
│       ├── cpp/
│       │   └── CMakeLists.txt        # 引用 ../../mynet_gnb/src 与 libs 编译 libgnb.so
│       └── java/club/mynet/android/
│           ├── MainActivity.kt       # 极简壳：VPN 授权弹窗、启动/停止按钮、实时日志展示
│           ├── GnbConfigParser.kt    # 读取 conf/node.conf & route.conf，提取本机虚拟 IP/掩码/MTU/路由供 VpnService.Builder 使用
│           ├── GnbVpnService.kt      # 运行于 :vpn 进程：建立 TUN、JNI 启动 libgnb.so、响应 protect(fd)、监听网络切换
│           ├── GnbNative.kt          # JNI external 方法声明与 protectSocket 回调桥
│           └── AdbControlReceiver.kt # 支持 adb shell am broadcast 启停与查看状态
```

### 3.4 关键运行机制设计

1. **配置预解析与 TUN 建立顺序**：
   - Kotlin 层 `GnbConfigParser` 先读取 `conf/node.conf`（获取 `nodeid`、`mtu`，默认建议 `1280` 适配蜂窝网 IPv6/464XLAT）和 `conf/route.conf`（获取本机虚拟 IPv4/IPv6 地址、掩码以及需要路由进 TUN 的对端网段）。
   - 调用 `VpnService.Builder` 完成 `.addAddress(...)`、`.setMtu(...)`、`.addRoute(...)`、`.establish()` 拿到 `ParcelFileDescriptor`。
   - 将 `pfd.fd`（保留所有权由 `VpnService` 在 `stop` 时统一关闭）与 `confDir`/`runDir` 传入 `GnbNative.nativeStart(...)`。
2. **网络切换恢复（Wi-Fi ↔ 4G/5G）**：
   - 在 `GnbVpnService` 中注册 `ConnectivityManager.registerDefaultNetworkCallback`。
   - 当默认底层网络切换时，调用 `setUnderlyingNetworks(arrayOf(network))`，并通过 JNI 触发 GNB 重建/重绑 UDP socket（重新 `protect(fd)`）或触发一次热重启（复用 `gnb_core.c` 既有 `gnb_hot_restart_prepare` 思路），加速 P2P 路径收敛。
3. **USB 手动调试工作流**：
   ```bash
   # 1. 推送节点配置与密钥（免 Root）
   adb push ./test_node_conf/. /sdcard/Android/data/club.mynet.android/files/conf/

   # 2. 通过广播启停 VPN（首次需在手机点一次系统授权）
   adb shell am broadcast -a club.mynet.android.ACTION_START -n club.mynet.android/.AdbControlReceiver
   adb shell am broadcast -a club.mynet.android.ACTION_STOP  -n club.mynet.android/.AdbControlReceiver

   # 3. 查看原生日志
   adb logcat -s GnbVpn:D GnbNative:D
   ```

### 3.5 第一阶段验收标准（DoD）

- [ ] NDK 顺利编出 `arm64-v8a`（及可选 `armeabi-v7a`）`libgnb.so`，零未定义符号警告，且不破坏 `mynet_gnb` 在 Linux/macOS/OpenWrt 的既有编译。
- [ ] 通过 `adb push` 放入测试节点配置，手机启动 VPN 后可与局域网/公网的现有 Mac 或 OpenWrt 节点（如 `n182`）双向 `ping` 与 TCP 访问正常。
- [ ] Wi-Fi 切 4G/5G 以及 4G/5G 切 Wi-Fi 后，10 秒内自动恢复互通，无需手动重启 App。
- [ ] 连续启停 VPN 10 次无闪退、无 fd 泄漏、无僵尸线程；强杀 `:vpn` 进程后主 UI 进程不受影响且可重新拉起。
- [ ] 验证 `VpnService.protect(fd)` 生效（即使临时在 `VpnService.Builder` 添加 `0.0.0.0/0` 路由，GNB 自身 UDP 报文也不会产生路由环路）。

## 4. 第二阶段：`mynet_agent` + `mynet_gui`（控制面与完整 UX）

### 4.1 控制面复用（Go → `gomobile`）

- 在 `mynet_agent` 中抽象 `PlatformAdapter` 接口，将平台相关的系统操作（写系统路由、`ifconfig`/`ip`、拉起外部 `gnb` 进程）与纯业务逻辑（网关登录、配置拉取与校验、`node/route/address/proxy/utc.conf` 生成、轻量心跳、本地 HTTP API `127.0.0.1:8096`）解耦。
- 使用 `gomobile bind -target=android` 将 `mynet_agent` 移动端入口编译为 `mynet-agent.aar` 嵌入 `:vpn` 进程：
  - 配置变更时由 Go 回调 Kotlin（`onConfigUpdated(tunSpecJson)`），由 `GnbVpnService` 决定热重载或重建 TUN。
  - 遵循现有 `mynetd` 原则：启动报全量设备信息，后续轻量心跳，不阻塞心跳循环。

### 4.2 UI 层复用（`mynet_gui`）

- 主进程保持轻量 Kotlin 外壳（负责 VPN 权限申请、前台服务通知栏、系统快捷开关 Tile），内容区使用 WebView 加载本地打包的 `mynet_gui` 静态资源，对接 `:vpn` 进程暴露的 `127.0.0.1:8096` 本地接口。
- 复用现有单域登录心智（`<slug>.mynet.club`）与三分组 Cloud IA，仅针对手机竖屏补充响应式布局与抽屉式导航。

### 4.3 第二阶段验收标准（DoD）

- [ ] 脱离 USB，App 内直接输入网关地址登录并自动注册/绑定 Android 设备节点。
- [ ] 云端修改路由或节点列表后，手机端自动同步配置并在不重启 App 的情况下生效。
- [ ] 页面正常展示在线状态、虚拟 IP、直连/中继类型与实时收发流量。

## 5. 第三阶段：`Proxy Exit` + `UTC` 加速

### 5.1 Proxy 客户端与域名加速

- **客户端角色限定**：Android 端仅支持 `role client`（不做 Proxy Exit 服务端），完全免 Root。
- **DNS 拦截与分流**：由于 Android 无 `dnsmasq`/`ipset`，在 `VpnService.Builder` 中配置虚拟 DNS（如 `10.182.0.53`），在 `:vpn` 进程内运行轻量 DNS 代理：
  - 命中「AI 与开发加速」等域名规则时，返回 FakeIP 网段或动态记录目标 IP 映射，并将对应路由导入 TUN，由 `mynet_gnb` 的 `gnb_proxy` 选路发往出口节点。
  - 未命中规则的国内/普通流量直连，不进 TUN。
- **Android 专属增强——分应用代理**：利用 `VpnService.Builder.addAllowedApplication` / `addDisallowedApplication` 实现按 App 白名单/黑名单分流（同时务必将 MyNet 自身加入 `addDisallowedApplication` 作为双重防环路保险）。

### 5.2 UTC 加速面接入（`utcd`）

- 交叉编译 `mynet_utc` 的 `utcd` 与 OpenSSL 3 静态库（`libssl.a` / `libcrypto.a`）至 `arm64-v8a` / `armeabi-v7a`，编译为 `libutcd.so` 嵌入 `:vpn` 进程。
- 为 `utcd` 所有出站 TCP/TLS socket（连向 `ctrl-edge` 与 `data-relay`）统一注入 `VpnService.protect(fd)` 回调。
- 复用 `mynetd` 现有的 `utc-v2` loopback TCP + Fail-Open 自动回退（`mode=2` ↔ `mode=0`）机制。

### 5.3 第三阶段验收标准（DoD）

- [ ] 开启「AI 与开发加速」后，指定 App 访问海外 AI/开发域名稳定走 Proxy Exit 出口，普通国内 App 保持直连。
- [ ] 启用 UTC 加速后，手机端经 `utcd` 转发延迟与吞吐符合预期；模拟 `utcd` 异常或租约过期时，可平滑 Fail-Open 回退至 GNB 直连/中继，不造成断网。

## 6. 风险与前置环境清单

| 风险项 | 影响 | 应对措施 |
| :--- | :--- | :--- |
| **Android 14+ 前台服务限制** | 未声明合法类型会在后台启动 VPN 时崩溃 | 清单声明 `FOREGROUND_SERVICE_TYPE_SYSTEM_EXEMPTED`（VPN 豁免场景）并绑定常驻通知 |
| **Android 15+ 16KB Page Size 要求** | 未对齐的 `.so` 在新机型或商店审核失败 | NDK 选用 r27+，在 `CMakeLists.txt` 显式加 `-Wl,-z,max-page-size=16384` |
| **Doze 省电冻结心跳** | 熄屏后 GNB 心跳暂停导致 NAT 映射超时 | 引导用户豁免电池优化（`REQUEST_IGNORE_BATTERY_OPTIMIZATIONS`），并优化后台探测间隔 |
| **蜂窝网 MTU 分片丢包** | 部分运营商 IPv6/464XLAT 链路 MTU < 1400 | Android 端默认 MTU 设为 `1280` |
| **C 层 `exit()` 误触发** | 配置格式错误时终止 `:vpn` 进程 | Kotlin 侧提前校验配置完整性；`:vpn` 异常退出时捕获并回传可读错误给 UI |

### 启动第一阶段前的本地环境检查项

1. Android SDK（建议 API 34/35）与 Android NDK（建议 r27+）。
2. `adb` 工具及一台开启 USB 调试的 Android 真机（推荐 Android 11+，`arm64-v8a`）。
3. 准备一组测试用 `mynet_gnb` 节点配置文件（`node.conf`、`route.conf`、`address.conf`、`security/`）用于 USB 推送联调。
