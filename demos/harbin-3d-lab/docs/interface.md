# 本地计算接口与结果约定

服务监听 `127.0.0.1:8766`，原生客户端每次请求带 `X-Lab-Key`。密钥由启动方通过参数传入；独立启动服务则写入本机 `output/runtime_session.json`。拒绝带浏览器 Origin 的请求，不启用宽泛CORS。

| 接口 | 方法 | 含义 |
|---|---|---|
| `/health` | GET | 进程/模型类型检查 |
| `/scene` | GET | 实际道路、建筑、分区、站点、真实路径与来源 |
| `/catalog` | GET | 方案、年份、建设事件和场地参数 |
| `/replay?plan=energy&node=y28` | GET | 不变的已求解回放 |
| `/experiments` | POST | 提交后台整周运行；返回任务ID |
| `/jobs/<id>` | GET | running/completed/cancelled/failed |
| `/cancel/<id>` | POST | 请求取消 |

实验请求示例：

```json
{"plan":"energy","nid":"y28","multiplier":1.2,"closed":"s1","pv_on":true,"ess_on":true}
```

建设策略 `existing/joint/energy`；年度 `root/y27/y28` 对应2026/2027/2028。只允许一个实验同时运行。超过15秒终止任务；10秒是性能目标，不是已保证的任意情景上界。成功前界面保留原结果；失败不覆盖磁盘回放。

## 结果单位

- `summary`: 本周产生的请求及其最终完成量、枪输出kWh。跟踪至请求截止时间，最后一天跨夜请求不在午夜清零。
- `sites.<id>`: 336个半小时；`ev/grid/pv/charge/discharge` 为该槽平均kW；`peak`为站内实际充电瞬时峰值kW；`soc`是槽初储能kWh。
- `public_occupied/bus_reserved/waiting`：等效枪位或流量存量。公共部分不表示实测逐辆车。
- `completed/arrivals`：该槽累计等效请求次数，不是每小时率。
- `sessions`: 连续批次的起止、占位释放时刻与份额，单位分钟/请求量；从周初起计，可大于10080。
- `flows`: 需求点到场地的出发/到达时刻、路线ID及请求份额。动画样本数须独立限流。
- `zones`: 本周需求、完成量、目的站份额；336 槽的 `arrivals/demand_kwh/served_requests/unserved_requests/unserved_kwh` 按需求发生时刻归集。后两项表示该时刻产生的需求最终未被服务的量，不是当时站内排队存量。
- `cross_region`: `[来源区,服务站所在区,本周服务次数]`，不含公交班次。
- `bus`: 班次、补电窗口、SOC、实际执行冲突。公交失败不是物理约束被允许突破。
- `construction_state`: 候选未建/建设中/既有站/扩建中/已投运新站；需与正在充电/空闲分开显示。
- 场景坐标为局部米、X东Y北。UE换为厘米、X东Y南；地理和结果ID保持原样。

`import_kwh`按完整日历周统计，与“本周请求的完整补电量”不必数值相等：跨周遗留、公交、效率损失、储能与光伏分别计入。动画只能插值位置，指标从结果读取。

## 来源标记

场景快照保留OSM ID、文件SHA-256、原始坐标/来源、建筑高度来源与停车准入原始标签。当前建筑高度可为OSM数值、楼层×3米推算或示意高度。默认速度、站点经营身份和电气拓扑全部明示为情景，不根据地图最近变电站猜实际供电关系。
