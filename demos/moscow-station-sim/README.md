# 莫斯科199站 UE5 仿真接入

[下载完整 UE5 Windows 运行包](https://github.com/Moliseeee/Charge-me-maybe/releases/tag/moscow-ue5-energyfix-20261016)

运行界面使用现有 **Unreal Engine 5.7 原生工程**，位置为 `../harbin-3d-lab/Unreal/HarbinCharge/HarbinCharge.uproject`。界面恢复顶部控制、左侧目录、右侧详情、底部时间轴四周常驻布局，采用参考 Apple Liquid Glass 的深色玻璃近似材质：实际背景采样、边缘折射、柔化背景、定向高光及悬停缓动。普通列表项仅在选中/悬停时显现玻璃层，避免密集亮框。保留地图进站连续缩放、原生桩车模型与点选标签。远景底图改用不参与延迟遮挡剔除的平面背景。

本版 UE5 界面增加 MiSans 字重层次、中英文即时切换与记忆、地图充电桩矢量图标；站内保留桩车点选和原有四周玻璃布局。运行与验收见 [UE5接入与验收](docs/UE5接入与验收.md)。

本版修复能源页缺失馈线导致的闪退，仅显示已有功率数据并声明未提供的能源项。计算路时与归档矩阵一致；地图当前仍是OD直线示意，没有沿路驾驶动画。

本目录是199站事件计算和UE数据适配器。浏览器页面仅保留为计算调试工具；Windows交付物是UE5程序。

以下为本次程序的原生运行截图：

![能源页修复：已有功率及未提供数据说明](docs/images/energy-network.png)

![UE5地图充电图标与中文界面](docs/images/bilingual-overview.png)

![UE5站内英文界面](docs/images/bilingual-station.png)

![UE5充电枪模型与实际点击详情](docs/images/bilingual-charger.png)

- 固定199站、347台双枪整机、694枪。保留每站原始OSM编号；每两枪共享150kW。
- 四情景：基准、高峰原站、高峰邻站引导、站点故障邻站引导。
- 同一事件记录驱动全网指标、站内队列、逐枪功率、车辆SOC；包含放弃、未分配和排空尾段。
- 需求/SOC/接口比例为声明的合成条件；不是实测运行或重新求解规划。
- 道路为OSM主路及站周边支路，建筑为站周边OSM轮廓，缺高度用声明假设；站内布局示意。来流连线是OD示意，未声称真实行车路径。未虚构公交、光伏、储能和多年建设。

## 从源码运行原生工程

先恢复到一个新的、独立的数据目录：

```powershell
python restore_ue_inputs.py D:/MoscowUEInputs
```

用UE5.7打开原工程，或运行已编译程序并指定 `-LabMoscow -LabData=D:/MoscowUEInputs`。完整运行包已内置数据和计算程序，双击顶层 `HarbinCharge.exe` 即可；名称沿用现有工程。

本地计算：`ue_server.py --data D:/MoscowUEInputs --port 8766 --token <临时随机密钥>`。原生程序自动启动打包的计算辅助进程，支持真正重算和取消；四情景离线回放无需计算服务。构建与验证见 `docs/UE5接入与验收.md`。

计算假设、复现和数值验证详见 [计算说明](docs/backend_notes.md)。
