# 作者代码同步与集成

本地使用 Git 2.38+、Python 3.9+ 和 GNU Make。在 mynet_gnb 根目录运行。作者正式仓库的远程名是 upstream，MyNet 仓库的远程名是 github。新克隆如缺少 upstream，用 `git remote add upstream https://github.com/opengnb/opengnb.git` 添加。已有远端开发线时用 `git branch --no-track vendor/dev github/vendor/dev` 恢复本地引用。不要从 main 创建作者线。

## 收到开发包

```sh
make upstream-import FILE="$HOME/Downloads/opengnb.zip"
make upstream-diff
```

只导入自己确认来自同一开发线、按时间顺序交付的完整 ZIP。支持根目录直接放源码或套一层目录。去除 macOS 的 __MACOSX 和 .DS_Store，保留源码字节和 ZIP 的执行位。导入在临时索引运行仓库 guard，按文件树去重，用条件更新推进 vendor/dev，不切换当前分支。提交记录压缩包文件名和 SHA-256，原始 ZIP 自行保存在仓库外。分支未检出时才能导入。

缺文件时默认中止。核对作者确实删除了这些文件后才加 `ALLOW_DELETE=1` 重试。缺核心目录、链接、危险路径、历史树回退或疑似混入产品代码时拒绝导入。ZIP 没有 Git 父提交，脚本无法判断一个未见过的包是否来自早期分叉。先检查来源，特别是第一次从正式线转入私下开发包时。不要把补丁包当完整快照。

## 双线集成

执行前核对工作树与发行锁。详见 [MynetGNB 首版与双线维护规划](../../mynet_ctl/docs/knowledge-base/spec/mynetgnb-release-plan.md)。下列跟踪关系只决定 GNB 代码基线。受管 1.7.0 双线均要求 Probe，独立开源 MynetGNB 不编入 Probe。

- **Beta 跟踪作者 Dev**。导入只更新纯源码 `vendor/dev`。用上次确认的 Beta 集成提交与新快照预演，保留提交级差异和冲突处理。旧脚本默认以 main 为起点，`make upstream-diff` 的默认输出只能作参考。禁止把 Dev 集成分支快进到 Stable 主线。
- **Stable 跟踪作者正式 Release**。唯一例外为受管 1.7.0.1 内部过渡候选，基于固定的 12 月 25 日 Dev，1.6.9 仅作历史回滚。记录正式发布证据、标签解析值或正式源码包摘要。开发快照和正式版即使同名同树也需独立固定来源、集成与验收。只逐项移植本方必要改动，不把整个 Beta 合入 Stable。

```sh
# 获取作者公开主线，与开发快照做只读差异比较。此入口不取正式标签。
make upstream-fetch
make upstream-compare
make upstream-diff SOURCE=upstream/master
```

作者 master 用于观察，单独的分支头不能证明正式发布。现有 `make upstream-merge` 只支持有限的来源和起点，无法证明正确组合时不要直接套用。隔离候选应先核对固定提交，再审查冲突、来源与构建脚本，使用 `make upstream-verify` 加对应平台和业务验证。发布权限和发行锁独立管理。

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
