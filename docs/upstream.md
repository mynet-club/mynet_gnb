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
