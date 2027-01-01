# GNB 1.7 单端口索引

同一 GNB 实例可以通过一个 UDP 服务端口处理普通和安全索引请求。普通客户端沿用已有地址和报文，安全客户端仍需索引节点身份和公钥。自动识别只处理索引登记和查询，不改变对端授权、直连报文或 Probe 开关。

## 服务端

在完整安全索引节点的 `node.conf` 中设置以下字段。示例只列出与索引有关的部分。

```text
listen 9016
multi-socket off
safe-index on
index-service-worker auto
index-worker off
node-worker off
node-detect-worker off
set-tun off
```

使用 `gnb -c <配置目录>`。保留索引身份、成员主机行和成员公钥文件。独立公共索引的 `-P` 启动路径不加载这套身份，不能用于自动模式。原来的 `index-service-worker on` 仍遵循 `safe-index` 选择单一模式。仅在允许提供公共发现的服务器上启用 `auto`。

一个线程处理两种请求。普通请求必须具有标准长度、普通操作字段、全零外层标识和签名。签名请求仅进入安全处理器，未知身份、错误签名或不完整标识不能转入普通处理器。两类地址分别存放在独立 LRU 中，容量各等于原有单个缓存容量。两者共享收包队列和 CPU，尚无独立吞吐保障。

普通客户端无需加入安全成员表。安全索引的 Probe 授权只约束签名路径。只有主动发送普通登记的节点才会将地址加入公共发现缓存。混合客户端会主动做这项登记，必须确认对其允许公共发现。

## 混合客户端

仅使用普通发现或仅使用签名发现的客户端不需要启用混合模式。需要同时发现两组对端的节点，应先升级支持同端口分流的 GNB 和 Agent，再在 API 安全索引配置中显式设置 `shared_endpoint` 为布尔值 `true`。普通服务记录和签名索引地址必须指向同一 IPv4 地址和端口。API 仅对有普通对端且实际复用该地址的配置下发此标记。

普通 PUSH 只对 `ordinary.conf` 明确列出的来源和对端生效。带安全标识或签名的 PUSH 走验签路径。原来只有版本号 1.7.0 的二进制不一定包含以上变更，应核对构建提交。旧版混合客户端仍要求两个不同端点，切换前须升级或保留原入口。

## 回归测试

从已构建 `gnb` 和 `gnb_crypto` 的目录运行。Linux 抓包测试需要独立网络命名空间及回环接口，禁止在生产网卡上运行。

```sh
python3 -B tests/index_auto.py
python3 -B tests/index_auto.py /path/to/legacy/gnb
unshare -n sh -c 'ip link set lo up && python3 -B tests/index_auto_clients.py'
unshare -n sh -c 'ip link set lo up && python3 -B tests/probe_dual.py --auto'
unshare -n sh -c 'ip link set lo up && python3 -B tests/probe_pool.py pool --auto'
unshare -n sh -c 'ip link set lo up && python3 -B tests/probe_pool.py revoked --auto'
```
