# agy 接手 GNB 管理工具与 Beta 首项任务

维护工作树为 mynet_gnb_status，分支 tooling/gnb-status，首版代码 0aa492a。先读 skills/gnb-manager/SKILL.md 和 docs/gnb-management.md。通用 Skill 及其 scripts 是唯一实现，仓库 scripts/gnb_status.py 仅作入口。本机 agy 和 Codex 通过目录链接复用，保留此工作树。保持 Python 标准库、只读查询、JSON v1。暂缓 UI、数据库和自动发布。变更后运行以下命令。

```sh
python3 tests/test_gnb_status.py
python3 scripts/gnb_status.py --repo ../mynet_gnb --channel stable
python3 scripts/gnb_status.py --repo ../mynet_gnb_frame --channel beta --json
```

## F1　优先验证 1.7.0 Beta 的两项收益

1.6.9.x 继续留在 Stable。交接时 main 为 2949608，含未提交改动，不能用它直接构建稳定对照。先查验已发行二进制的版本和摘要。缺失时，用 packages/RELEASE-SOURCES 中 1.6.9.2 锁定的 f5cbfff33a618a14ab3da7ab270768a4a808858f 隔离重建并标注重建。候选是 ../mynet_gnb_frame 的 integration/opengnb-db5c54bf4055，交接时 d56f220。若引用已变化，先说明差异，固定本次试验的两个提交和二进制摘要。

起点是隔离 Linux 环境的最小可复现对照。先核实环境与两个版本的探测报文分类，交付一组同条件空闲期双版本实测，附命令、节点数、采样时长、原始包数、字节数和每节点每分钟统计。区分控制探测与业务流量。短采样先标为冒烟，完整结论须覆盖探测周期、冷启动、失联、恢复和连通耗时。不得预设改进幅度。

复用同一拓扑验证真实 route.conf 的 CIDR 最长前缀、边界、未命中、旧配置及双向混合互通。以实际接收端证据判定。check-forwarding 和 check-proxy 已通过，只是基础回归。证据不全时逐项报告缺口，不给出可发布结论。

只使用临时测试身份和隔离节点，保留原工作树。需要补脚本时在独立测试分支只加必要夹具。不得操作生产节点、读取真实凭据、修改核心或发行锁、合并 main、推送、打标签或发布。遵循工作区 AGENTS.md。回执只列来源、复现入口、结果及证据位置、阻断项和下一步。
