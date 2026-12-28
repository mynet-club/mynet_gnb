# 作者代码同步与集成

本地使用 Git 2.38+、Python 3.9+ 和 GNU Make。在 mynet_gnb 根目录运行。作者正式仓库的远程名是 upstream，MyNet 仓库的远程名是 github。新克隆如缺少 upstream，用 `git remote add upstream https://github.com/opengnb/opengnb.git` 添加。已有远端开发线时用 `git branch --no-track vendor/dev github/vendor/dev` 恢复本地引用。不要从 main 创建作者线。

## 收到开发包

```sh
make upstream-import FILE="$HOME/Downloads/opengnb.zip"
make upstream-diff
```

只导入自己确认来自同一开发线、按时间顺序交付的完整 ZIP。支持根目录直接放源码或套一层目录。去除 macOS 的 __MACOSX 和 .DS_Store，保留源码字节和 ZIP 的执行位。导入在临时索引运行仓库 guard，按文件树去重，用条件更新推进 vendor/dev，不切换当前分支。提交记录压缩包文件名和 SHA-256，原始 ZIP 自行保存在仓库外。分支未检出时才能导入。

缺文件时默认中止。核对作者确实删除了这些文件后才加 `ALLOW_DELETE=1` 重试。缺核心目录、链接、危险路径、历史树回退或疑似混入产品代码时拒绝导入。ZIP 没有 Git 父提交，脚本无法判断一个未见过的包是否来自早期分叉。先检查来源，特别是第一次从正式线转入私下开发包时。不要把补丁包当完整快照。

## 选择集成时机

`make upstream-diff` 显示尚未吸收的提交、从共同祖先开始的变化、两边都改动的路径，并用 git merge-tree 试合并。冲突返回非零，不更改工作区。需要解决冲突时仍可执行下一步。

```sh
git switch main
make upstream-merge
# 已切到 integration/opengnb-<提交前12位>，保留未提交的合并现场
git status
git diff --cached --stat
# 审查源码及构建脚本，解决冲突并 git add 对应文件
make upstream-verify
```

验证运行隔离仓库流程测试、冲突与空白检查、Makefile.guard 的 guard、lint 和 test。涉及平台驱动或网络行为时另做对应平台构建和实测。通过审查和验证后在同一终端执行：

```sh
integration=$(git branch --show-current)
git commit --no-edit
git switch main
git merge --ff-only "$integration"
git branch -d "$integration"
```

如果 main 已前进，快进会失败。保留集成分支，重新合入最新 main 并验证。未提交时取消用 `git merge --abort`，再 `git switch main`。没有独立提交的同名集成分支可以复用。所有入口均不自动推送、打标签或修改发行锁定。合并会把作者的开发提交带入 main 历史，外发前核实作者授权范围。

## 作者正式发布

```sh
make upstream-fetch
make upstream-compare
make upstream-diff SOURCE=upstream/master
```

compare 比较正式版和开发快照两棵树。diff 预演正式线合入 main。若确定需要正式版，使用 `make upstream-merge SOURCE=upstream/master`，沿用上面的验证流程。不要将正式版强行覆盖 vendor/dev。开发 ZIP 与正式 Git 提交可能内容相同而提交不同，仍需核对差异。

## 首次校准依据

旧主线 03fe6fc 与作者没有共同祖先。历史导入 6d882dc 的 src 和 libs 与作者 e6f876e 同路径文件完全一致，另有 11 个 MyNet 文件。以 e6f876e 为三方比较基准，复核随后 b6eaa21、4948ca6 两个提交。重叠处保留 UTC 热重启保护和队列注释，补入遗漏的 LRU 宏修复并同步节点文件空行。校准合并 d23ddd0 的第二父提交及 vendor/dev 初始点均为 4948ca6。可用 Git 2.54 复核两条命令输出的树 ID 一致：

```sh
git merge-tree --write-tree --merge-base=e6f876e -Xours 03fe6fc 4948ca6
git rev-parse 'd23ddd0^{tree}'
```

该冲突选择仅用于上述已逐处核对的历史校准。日常集成不自动偏向任一方。

## 按上游版本提供扩展的边界

当前 MyNet 通过源码编译集成 Proxy 与 UTC，公共源码清单为 `mynet/extensions.list`。二者有独立目录，仍共用核心初始化、节点结构和路由决策点。直接导出目录差异会漏掉这些调用点，整条 main 的差异又会带入其他功能及产品文件。

将来按版本交付源码补丁时，基准应固定为作者允许分发的精确提交。若两个补丁需要同一处挂接，先单独维护最小公共适配，再让 Proxy 和 UTC 分别依赖它。每个独立补丁包都应附带它需要的公共适配及应用顺序，组合安装只应用一次。对授权、租约和受管历史的检查必须随 UTC 完整保留。安装 UTC 的环境不能通过移除模块自动回退到原生转发。

验收需从干净的对应上游树分别验证原版、仅 Proxy、仅 UTC、两者共存，逐组检查应用、构建、实际功能和回退。UTC 的 GNB 补丁还要注明配套端点及控制面版本。上述四组验证和独立导出尚未实现。私下开发快照的分发范围须与作者核对。

## 前一版 Dev 尚未合入 main 时继续同步

在已验证的上一版 integration/opengnb-<作者提交前12位> 干净工作树执行。先核对作者包完整性和上一版提交。保留独立分支，不在 vendor/dev 上做产品适配。

```sh
previous=$(git branch --show-current)
make upstream-import FILE="$HOME/Downloads/opengnb.zip"
make upstream-diff FROM_INTEGRATION=1
# 看完预演再继续。确认确有新快照，且冲突范围符合预期。
make upstream-merge FROM_INTEGRATION=1
# 逐处核对冲突与自动合并的调用点，解决后 git add 对应文件。
make upstream-verify
# 验证通过且仍有 MERGE_HEAD 时提交，保留两位父提交。
git commit --no-edit
git merge-base HEAD vendor/dev
```

显式指定 FROM_INTEGRATION=1 时从当前集成分支另建新版分支，核对共同祖先与上次分支名。默认入口仍以 main 为准。此次增量不包含 main 后来的独立提交，正式回主线前另行核对。中止未提交合并可执行 `git merge --abort` 和 `git switch "$previous"`。预演没有新提交时直接结束。

### 首次融合记录

作者 db5c54b，集成分支 integration/opengnb-db5c54bf4055，合并提交 4ae0a4d。可用 `git show --remerge-diff 4ae0a4d` 回看冲突处理。Git 本机已记录本次冲突解法，未开启全局自动套用。后续以合并历史为准。

- 采用作者 CIDR 选路，未命中才进入已有 Proxy 选择。保留实际 TTL 长度拷贝。Windows 采用 Wintun 事件循环，Android 继续走独立 poll 和停止唤醒。保留扩展启停和受管热重启约束。
- 统一转发和 UR0 按新版互斥。原生来源验证上一跳 IP，受管来源匹配有效策略的端点和端口。两者共用单次入口策略判断，受管流量不写入原生回程中继。未改变中继出口的目标策略。未增加旧探测帧兼容。作者配置向导中 9 处行尾双空格改用显式 Markdown 换行标记。
- 快查用 `make -C tests check-forwarding`。完整验证还使用历史 Proxy 用例直接编译当前源码，和原有历史补丁重放分别验证。macOS 强制重建用 `make -B -j4 -f Makefile.Darwin all`，再核对 `./gnb --version`。平台实机和新旧混组要单独验证。
- 首次归档的准备工具单独保存在 maintenance/dev-20261225，限定 25 日原包摘要。不得用于补齐未知版本的缺失文件。产品发行锁未随融合变更。

### 将 main 的单项产品修复同步到当前 Dev

从已验证的 Dev 提交新建临时分支。先检查目标提交的依赖和改动范围。此流程用于同一作者快照上的产品修复，保持 vendor/dev 和 main 不动。

```sh
# dev 是当前 integration 分支名，base 是已验收的 Dev 提交，fix 是待同步的 main 提交
git merge-base --is-ancestor "$dev" "$base" &&
git merge-base --is-ancestor "$fix" main &&
git switch -c "sync/$fix" "$base" &&
git cherry-pick -x "$fix"
```

发生冲突时逐块保留已有测试、追加新目标，核对后执行 `git cherry-pick --continue`。放弃本次摘取可用 `git cherry-pick --abort`。用 `git diff "$base" HEAD --stat` 核对增量。对预期原样导入的文件，用 `git diff --exit-code "$fix" HEAD -- 文件路径` 验证。

Proxy 修复先跑 `make -C tests check-proxy`，再跑 `make -C tests check-extension-matrix` 和 `make upstream-verify`。宿主复验见 [平台与宿主复验](extension-boundaries.md#平台与宿主复验)。工作树干净且回归通过后，在临时分支记录 `tip=$(git rev-parse HEAD)`，执行 `git switch "$dev" && git merge --ff-only "$tip"`。无法快进时重新核对集成基线。

首次记录：以 ae3b269 为基线摘取 2949608，得到 f22832c。冲突仅涉及 tests/Makefile 的测试清单及构建规则。Proxy 实现和多出口测试与来源提交一致。GCC 对原有组名拷贝的截断警告仅在多出口测试的产品对象上保留为警告，测试本身仍启用 -Werror。

### 2026-12-29 Frame 增量验收

在独立工作树 `integration/opengnb-19201a4c2879` 完成。上一版 Frame 为 `cf0b87e`，作者线从 `db5c54b` 到 `19201a4`。原包 SHA-256 为 `0b497baecdfd7656afeefa5dc2b5ff65a04e6f4bf51d15ec6a981b8b28c510f6`。沿用前次来源处理方式，过滤 conf、Xcode 个人状态与 macOS 元数据，继承 19 个非核心文件。原包和整理包摘要见作者线提交。无需从 Beta 工作区复制文件。

- `88eb3e9` 保留双亲。README 保留本方构建说明，ctl 保留接收时间字段，节点发送保留 UTC 锁和出口判断，队列沿用 640 B。热重启仅在允许恢复路径时继承接收时间与延迟。
- `12c86e8` 从 cf0b87e 至 6e119c2 的已提交历史移植 Probe、双索引、DETECT 兼容及对应测试，满足当前移动共享代码的接口要求。未引入发行锁或未提交开发。
- `9990ae5` 统一桌面冷启动和热重启 TUN 打开失败的清理，更新宿主测试，增加 IPv6-only、候选过期、混组与启动失败用例。

已通过 macOS 的 `make upstream-verify`、`make -C tests check-forwarding check-proxy`、`make -C tests check-extension-matrix`（八组合）和 Darwin 构建。编译机完成 Linux、MinGW x86_64、OpenWrt 24.10.8 ARM64 构建，Android NDK 27.2 的八组 JNI arm64 和 16 KB 对齐检查通过。iOS 测试使用真实 native 桥和模拟 Go 入口。独立桥默认不链接嵌入式 UTC，另以 `MYNET_EMBED_UTCD=1 MYNET_UTC_ROOT=<含两个目标库的目录> make -C tests check-ios-host` 验证嵌入版。host、iphoneos、iphonesimulator 链接与宿主用例均通过。

Linux 隔离网络中每个用例单独运行，工作目录含 gnb 和 gnb_crypto。用 `unshare -n sh -c 'ip link set lo up && python3 tests/probe_mixed.py ../old/gnb'` 比较旧 Frame 与新 Frame。普通、安全索引分别由新旧节点承担，四组均捕获两端互发的 PONG。其余通过的用例为 probe_start_failure.py（两次均退出 1 且无残留 PID）、probe_dual.py、probe_pool.py pool/revoked、probe_stagger.py stagger/expired、probe_linux.py 75。40 秒初测未覆盖 60 秒 POST 周期，75 秒复测每组一次 POST 和一次 PING。未做长稳或流量降幅结论。

边界与后续核对：

- 混组只验证控制报文，未验真实 TUN 业务、真机网络切换或升级。当前外部 Android JNI、iOS bridge 仍忽略 gnb_core_start 返回值，宿主升级时须核对启动失败处理。
- 旧五项转发报告中，回归验证了 IPv6-only 不走 IPv4、连续发送不刷新中继时间。接收窗口使用 sync_node 周期淘汰，未跑长时回拨。多路径返回中继计数，SUPER 非 TCP 直发回退仍返回原选路值，不能据此判断 UDP 投递成功。未改变作者发送语义。
- 无新业务入口、AI 工具或授权变动。未推进 Beta、Stable 或产品锁。撤回本次试验可直接使用原 Frame 工作树。
