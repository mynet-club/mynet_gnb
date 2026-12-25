# GNB 平台与扩展的依赖边界

> [长期约束与 P5–P9 规划](../../mynet_ctl/docs/knowledge-base/spec/opengnb-extension-architecture.md)。平台独立、扩展独立、承载可替换。公共 UTC 范围仅限客户端，MyNet 受管策略继续生效。

## 代码归属

| 模块 | 负责 | 调用边界 |
|---|---|---|
| `mynet/platform/android` | TUN 收发、socket 保护、poll、eventfd 和线程唤醒 | 使用 GNB 核心头文件、系统 API 和宿主传入的回调。编译时只提供平台、src、libs 的头文件目录 |
| `mynet/integration` | 组织扩展的启停顺序、受管约束、热重启恢复和中继候选判断 | 静态接口见 `gnb_extensions.h`。桌面与 Android 共用策略更新入口 |
| `mynet/proxy` | 代理配置、出口匹配、流固定 | 直连不可用时请求接入层判断中继候选。不能自行改变 UTC 判定 |
| `mynet/utc` | 受管状态、路径策略、租约和收发限制 | 策略表由核心持有不透明指针。实际收发检查仍在对应数据路径执行 |
| `mynet_android` | VpnService、JNI、智能 DNS、Go Bridge | JNI 注册宿主回调。异步查询由应用负责，GNB 平台代码不链接 Go 导出函数 |

## 生命周期

1. 调用方解析受管启动要求。核心创建时先调用 `gnb_extensions_attach`，失败立即终止创建。受管实例不得转成公共索引服务。
2. 日志就绪后加载 Proxy 配置，节点表就绪后绑定 UTC 状态。主循环调用 `gnb_extensions_tick`。Android 把该函数作为参数传给 poll，空闲超时与持续收包都能推进更新。
3. 移动端中继候选需要原生路径以及可用中继。转发或阻断状态均不能触发该回退。热重启时，受管节点必须重新探测。候选判断不替代最终发送、接收和授权检查。
4. 停止所有工作线程后再 detach。桌面热重启保留受管历史，正常释放沿用原有清理语义。

## Android 回调契约

进程内同时运行一个 VPN。JNI 在启动工作线程之前调用 `gnb_android_set_ops`，驱动复制回调表。替换回调前先停止并等待旧实例退出。宿主负责 TUN 文件描述符的所有权及最终关闭，驱动只借用。VPN 宿主须提供 socket 保护回调。

- `tun_changed` 通知宿主当前文件描述符。停止时先传 -1，使旧异步任务失效。应用按连接代次及文件描述符再次检查后才写回 DNS 响应。`tun_closed` 通知宿主完成关闭。
- `consume_read` 可以原地改包。返回非零表示已接收处理，此时驱动立即返回 poll，避免等待下一包而耽误停止。异步任务自行复制所需字节。
- `rewrite_write` 只可在给定容量内生成等长副本，返回非零时由驱动发送副本。回调不能留存临时缓冲区地址。未注册报文回调时按原始内容收发。

## 独立编译与组合验证

Make 默认启用两项。以 macOS 为例，执行 `make -f Makefile.Darwin WITH_PROXY=1 WITH_UTC=0 gnb` 仅启用 Proxy。两个开关各取 0 或 1，切换组合后直接重编即可。Android 的 `gnb_core` CMake 目标使用同名选项，取 ON 或 OFF。宿主另有功能要求时仍需满足宿主契约。

关闭扩展后保留接口头文件，接入层提供核心所需的最小实现。关闭 Proxy 时忽略 proxy.conf，禁止代理准入和出口选择。关闭 UTC 时普通节点走原生路径。显式要求受管、指定 UTC 状态目录、发现受管标记或检查标记出错时，拒绝创建节点。该检查只在启动时执行。

在 macOS 或 Linux 执行 `make -C tests check-extension-matrix`。脚本在临时副本里连续构建双关、仅 Proxy、仅 UTC 和默认双开，检查链接清单、版本声明、配置加载、出口选择、UTC 路径判定和受管启动限制。测试进程复用产品对象文件，无需账号、TUN 或外部节点。涉及扩展清单或上游接入点变更时，连同下方回归一起执行。

## 回归

在 GNB 仓库执行 `make upstream-verify`。平台测试不添加业务模块头文件或链接业务库，使用本地管道和 socket pair。接入层测试使用真实 UTC 策略表及模拟的配置加载。Android 仓库的 `make test-smart-dns` 在 Linux 上使用模拟解析器验证重连。最后构建 ARM64 调试版并校验 16 KB 对齐。设备上的 VpnService 授权、真实网络切换和进程重启另行验证。

## 平台与宿主复验

宿主检查独立于日常 `check`。同步上游或变更宿主接口时，记录 GNB 与宿主各自的提交。下列命令在 GNB 仓库根目录执行。

| 环境 | 入口 | 检查内容 |
|---|---|---|
| macOS / Linux | `make -C tests check-extension-matrix` | 四种组合的编译、启动与路径策略 |
| Linux 编译机 | `NDK_HOME=/opt/android-sdk/ndk/27.2.12479018 make -C tests check-android-host` | ARM64 API 26，四组合的源文件选择、JNI 链接、启动与停止符号、ELF LOAD 段 16 KB 对齐 |
| macOS + Xcode | `make -C tests check-ios-host` | 默认双开，macOS、iPhoneOS、模拟器静态库全量链接，macOS 执行无效 FD、停止、DNS、索引停止和 Swift 包桥接检查 |

Android 需要 CMake、Ninja 和 readelf。将本机的 src、libs、mynet、tests 以及 Android 宿主 cpp 目录同步到编译机独立目录，排除旧对象。默认读取同级 mynet_android 下的 JNI 工程，也可用 ANDROID_CPP 指定 cpp 目录。另在 Linux 执行 `make -C ../mynet_android test-smart-dns`。JNI 检查不嵌入 utcd，不验证 VpnService 授权或设备网络。

iOS 默认使用同级 mynet_ios，也可用 IOS_ROOT 指定宿主根目录。检查脚本把当前 GNB 工作树作为 MYNET_GNB_ROOT 传给未经修改的宿主脚本，在临时目录构建。正式宿主读取扩展清单，仅为 gnb_core.c 映射 iOS 驱动符号。每个静态库须引用 iOS 驱动、包含扩展入口且不引用 Darwin 驱动。链接探针模拟 Go DNS 接口。完整 App 和 PacketTunnel 另用真实 Go 静态库做无签名构建。以上检查均未覆盖设备授权、真机启动和网络切换。

### 首轮基线

GNB `045f09c` 对接 Android `3aec6da` 和 iOS `915de1b`。以上宿主检查通过。Windows x64 与 OpenWrt 24.10.8 ARM64 另在编译机两个干净源码副本中完成默认构建，仅检查文件格式和架构。复验命令如下。

```sh
# Windows x64
make -f Makefile.mingw_x86_64 CC=x86_64-w64-mingw32-gcc-posix WINDRES=x86_64-w64-mingw32-windres gnb.exe
file gnb.exe

# OpenWrt ARM64
export STAGING_DIR=/opt/openwrt-sdk/24.10.8/armsr-armv8/staging_dir
z=/opt/openwrt-sdk/zlib/24.10.8/aarch64_generic/usr
make -f Makefile.openwrt CC="$(echo "$STAGING_DIR"/toolchain-*/bin/aarch64-openwrt-linux-musl-gcc)" CFLAGS="-I$z/include" LDFLAGS="-L$z/lib" gnb
file gnb
```
