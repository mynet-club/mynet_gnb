# MyNet GNB 本地管理规划

## 当前目标　1.7.0 Beta

1.6.9.x 留在 stable，继续接收必要修复。现有 1.7.0 Dev 作为 Beta 验收起点，不重复建立 Dev 线，不等待作者正式版。以明确版本的 1.6.9.x 二进制为对照，记录来源及摘要。main 的 HEAD 不能代替实装稳定包。首轮并行验证探测流量与 CIDR，使用同一隔离拓扑顺带跑新旧双向互通。核对 Proxy、UTC 防回退和升级恢复后再提出 Beta 发版任务。无实测数据暂不承诺降幅，不更改 stable。

用通用 Skill + 脚本交给 agy 维护。优先复用现有测试，暂缓界面、数据库和自动调度。Skill 的唯一维护目录是 skills/gnb-manager。CLI 和其他 Agent 通过目录链接共用该目录。请保留该工具工作树。更换位置时重建链接。

给 agy 的下一项任务

> 使用 gnb-manager，读取工具仓库 docs/gnb-management.md。以 1.6.9.x 为稳定对照和 1.7.0 Dev 为候选，确认实际版本、来源提交、二进制摘要。先在隔离环境同条件比较探测流量和恢复耗时，再验证实际 route.conf 的 CIDR 最长前缀、边界及未命中，并验证两版本双向互通。复用现有脚本，缺失时仅补最小测试。回执提供可复现命令、原始计数、结论、未测项及影响 Beta 的阻断项。不要动线上节点、修改核心、合并 main、改锁、打标签或发布。

## M1　只读检查

在要检查的 GNB 工作树根目录执行。默认检查脚本所在工作树。使用 --repo 指定其他工作树，例如从独立工具分支查看 Dev 集成线。

```sh
python3 scripts/gnb_status.py
python3 scripts/gnb_status.py --repo ../mynet_gnb_frame --channel beta
python3 scripts/gnb_status.py --channel stable --json
```

| 事实 | 读取位置 | 解读 |
|---|---|---|
| 作者开发快照、正式线 | vendor/dev、upstream/master | 本地可见引用，不自动 fetch |
| 产品开发与集成 | main、当前 HEAD、version、工作树状态 | 未提交变更不能由 HEAD 复现 |
| GNB 发行源码 | packages/RELEASE-SOURCES 的 main 行 | 锁定提交可落后于 main |
| 桌面、Android | 同级 mynet_desktop/release-lock.json、mynet_android/gnb.revision | 各宿主可独立选版，差异供核对 |
| iOS | 同级 mynet_ios/scripts/build_gnb_ios.sh | 只能判断共享源码入口，实际版本要查构建记录 |
| 设备渠道 | mynet_ctl 的 PackageIndexService::allowedCandidateChannels | stable 只接收 stable，beta 可选 stable 和 beta，dev 可选全部三种 |

本地渠道选择只改变检查视角。stable 还须排除预发布版本。源码锁、在线索引、设备实装是三种证据。缺失信息显示未知，不能据此宣布可发布。脚本不联网、不改锁、不运行构建或发布。JSON 为后续界面与 Skill 的共用输入，禁止再维护平行版本表。

## M2　收集实际验证结果

先接入 [增量融合](upstream.md) 和 [扩展、宿主测试](extension-boundaries.md) 的现有命令。只在显式运行测试时记录结果，查询保持只读。记录完整提交、工作树状态、宿主提交、平台、扩展开关、命令、时间、退出码与日志相对路径。记录存放在本地忽略目录。源码或宿主变化后旧结果标为历史。未运行、失败、通过和历史结果分开展示。

优先补 F1 的 1.6.9.2 与 1.7 Dev 双向混合组网，再接入升级回滚。每次验证保留两端实际版本和路径证据。未接入的检查明确列出，禁止用构建成功代替运行验证。

## M3　生成候选计划

指定目标渠道、组件版本、平台和来源提交，输出依赖、缺项和已有测试记录。复用 V2 的版本解析、渠道规则和发行锁，先验证四段预发布版本排序及现有 Features 检查。不能由分支名、标签或 ZIP 名自动推定渠道。计划仅供审核，发布仍由现有产品流水线执行，升级和恢复沿用 Agent 的本地事务。移动端由对应宿主整体交付。

## 维护入口　通用 Skill 已接入，界面暂缓

目前 Skill 负责指导检查，脚本只汇总本地事实。历史对比依赖 M2 记录。需要跨版本查看历史时再用同一 JSON 生成本地静态 HTML 表格。不增加常驻服务、数据库、登录体系、远程执行按钮或第二套签名发布流程。

## Neon 交付边界

M1 限 scripts/gnb_status.py 与 tests/test_gnb_status.py，只用 Python 标准库。使用临时目录验证缺失仓库、损坏锁、脏树、渠道和只读性。不得修改核心、宿主、CI、发行脚本或版本锁。后续每阶段独立验收，未经单独安排不提前实现。
