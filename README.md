# Charge-me-maybe

> 俄罗斯交通运输设计竞赛 · 赛题三：特大城市电动汽车充电
> International Transport Design Contest — Problem #3: EV Charging in Megacities

**出题方**：ROSATOM CHARGEPOINT NETWORK LLC (RCSN)
**选题城市**：莫斯科 / 叶卡捷琳堡 / 索契

---

## 📌 项目状态（先看这里）

| 项 | 状态 |
|---|---|
| 参赛身份 | **直邀决赛队**（学校推荐 → 欧亚协会 → 决赛） |
| 决赛时间 | **2026-10-28 ~ 10-30，莫斯科 РУТ（МИИТ）** |
| 当前阻塞 | ⏳ **等待欧亚协会欧洲方负责人回复**（① 账号 ② 流程） |
| 阶段任务 | ⚠️ 直邀队是否需提交阶段任务（1.1/1.2/1.3），**规则无明确条款，待确认** |
| 工作策略 | 优先做**与交付形式无关**的通用内容（情境分析、利益相关方、原型） |

> **阶段任务是"保险"**：做了不亏，但需先确认是否需要。
> 官方模板原文允许「合理假设」：
> *"If some information cannot be determined, you may make a reasonable assumption
> — but please clearly indicate where assumptions have been made."*

---

## 一句话说明

为俄罗斯特大城市构建**带电网约束的电动汽车充电站选址优化模型**——
用真实 OSM 路网做骨架，交通需求与电网容量做输入，输出空间优化的建站方案。

**两层定位（重要）**：

| 层 | 城市 | 作用 |
|---|---|---|
| **方法验证层** | 哈尔滨（国内数据可得） | 跑通建模链路，验证方法 |
| **应用目标层** | 莫斯科 / 叶卡捷琳堡 / 索契 | 赛题最终交付对象 |

> 用哈尔滨是因为国内交通/电网/人口数据可得；
> 但**交付主体仍是俄罗斯城市**，哈尔滨仅作方法论验证场。

---

## 赛题要什么（原文摘录）

> 核心挑战在于：尚缺乏一个能够**同时兼顾交通需求、电动出行增长、电网约束与长期市场发展情景**的充电基础设施最优部署通用模型。

**必须同时满足三目标**（赛题原文）：

| 目标 | 说明 |
|---|---|
| 利用率 ↑ | 站点不闲置（underutilized 是赛题点名的失败状态） |
| 基础设施成本 ↓ | 避免无效投资、拉长 payback period |
| 用户可达性 ↑ | 减少排队、提升充电可达性 |

**赛题明确点名的"不适宜做法"**（避开这些才不会扣分）：

- ❌ 单纯增加充电站数量 →「只推高资本支出，不保证网络效率」
- ❌ 仅依赖交通需求数据 →「从出行角度看有吸引力，技术上可能不适合」
- ❌ 纯 GIS 多因素打分地图 →「无法刻画动态需求、实际变电站容量、长期发展情景」
- ❌ e-bus 单线路学术模型直接套用 →「无法扩展到城市群尺度」
- ❌ 国际经验直接移植 →「城市密度、电网结构、监管框架不同」

---

## 官方工具轨道（三选一）

赛事提供三套工具轨道，贯穿**全部四个阶段**。**须选一条，并删除其他两条的幻灯片。**

| 轨道 | 特点 | Stage 1 页面 |
|---|---|---|
| **Basic** | 官方自用轨道 | CUSTOMER + **ENGAGEMENT MAP**（利益相关方影响-重要性二维图） |
| **Design Thinking** | 基于设计思维原则 | CUSTOMER + **STAKEHOLDERS 表**（Who / What they do / Goal） |
| **SMD** | 结构化图式化技能 | **ANALYSIS** |

模板文件：`1.1.pptx`（Basic）/ `1.2.pptx`（Design Thinking）/ `1.3.pptx`（SMD）

> 官方提示：*"It is perfectly fine if you do not initially have all the necessary
> information. You are encouraged to use any available resources to search for
> missing data."*

---


## 数据来源与可得性（实测）

| 数据 | 来源 | 状态 |
|---|---|---|
| 路网 | Geofabrik OSM（按联邦区下载） | ✅ **已获取** |
| 交通流量 | `data.mtp.mos.ru`（交通部仪表盘） | ⚠️ 平台存在，需 СУДИР 政府认证 |
| 交通统计 | `mtp.mos.ru`（交通门户） | ✅ 公开可访问 |
| 变电站容量 | 公开源 | ⚠️ 全球稀缺，需代理建模 |
| 现状充电站 | OSM + RCSN 公开信息 | ⚠️ 部分 |
| 人口/就业 | OSM buildings + 公开统计 | ✅ 可用 |

**数据获取实测记录**（2026-09-20）：

| 数据源 | 直连 | 走代理 | 结论 |
|---|---|---|---|
| Geofabrik | ❌ | ✅ | 可下载 |
| **data.mtp.mos.ru**（交通部仪表盘） | ✅ 200 | ❌ | **可达，需 СУДИР 登录** |
| **mtp.mos.ru**（交通门户） | ✅ 200 | ❌ | **公开可访问** |
| data.mos.ru（旧开放数据门户） | ❌ | ❌ | **已失效/境外不可达** |
| openinframap.org | — | ✅ | 可访问，但不提供变电站容量 |
| Overpass API（两个镜像） | ❌ | ❌ | 不通 |
| GitHub | ❌ | ✅ | 可用 |

★ **关键发现**：`data.mtp.mos.ru` 是**俄罗斯交通部 Superset 数据平台**（Apache Superset 5.0.0），
含仪表盘与 API（`/api/v1/` 返回 401 需认证），认证走 **СУДИР**（俄罗斯统一身份认证系统）。
平台客观存在但需政府/机构账号 —— 这印证了公开实测数据稀缺的现状。
详见 `docs/02_数据与方法.md`。

---

## 技术路线：三层建图架构

```
第①层  路段级有向图（OSM 直接提取）
        节点 = 路口，边 = 有向路段
        属性 = 长度 / 车道数 / 限速 / 单行道 / 道路等级
        用途 = 可达性计算、路径分析、地图可视化
              ↓ 按网格聚合
第②层  交通小区图（TAZ，800m 网格）
        节点 = 交通小区，边 = 小区间相邻连接
        属性 = 节点数 / 路网长度 / 车道均值 / 道路构成
        用途 = 选址优化（规模可控）
              ↓ 优化
第③层  选址方案 + 性能仿真 + 经济性模型
        站点位置 / 利用率预测 / 站点间负荷分配 / payback period
```

**为什么分层**：路段级图（莫斯科 77 万节点）直接做选址优化规模爆炸；
小区级图（2503 节点）规模可控。可达性等精细计算再用路段级图做。

---

## 当前进度

### ✅ 已完成

| 项目 | 莫斯科 | 叶卡捷琳堡 | 索契 |
|---|---|---|---|
| ① 路段级有向图 | 777,431 节点 / 1,509,411 边 | 116,075 / 232,545 | 169,975 / 335,509 |
| ② 交通小区图 | 2,503 小区 / 37,644 边 | 724 小区 / 9,900 边 | 1,285 小区 / 15,428 边 |
| ③ 选址优化 | ⏳ | ⏳ | ⏳ |

**路网统计**：

| 城市 | 路网总长 | 主干道占比 | 特征 |
|---|---|---|---|
| 莫斯科 | 38,234 km | 1.1% | 毛细血管密（service 占 73%） |
| 叶卡捷琳堡 | 7,489 km | 2.9% | 路网层级扁平 |
| 索契 | 7,378 km | 5.8% | 沿海岸线狭长布局，trunk 占比高 |

### ⏳ 进行中

- 索契路网下载（南部联邦区）
- 交通需求生成模型
- 电网约束代理建模

### 📋 待办

- [ ] 交通需求生成（四阶段法 / 重力模型）
- [ ] 变电站容量代理模型 + 敏感性分析
- [ ] 选址优化模型（带电网约束）
- [ ] 站点利用率仿真
- [ ] 经济性模型（payback period）
- [ ] 多年情景分析
- [ ] 地图可视化

---

## 目录结构

```
.
├── README.md                    # 本文件（含项目状态）
├── LICENSE
├── docs/
│   ├── 01_赛题解读.md            # 赛题要求逐条拆解
│   ├── 02_数据与方法.md          # 数据来源、建图方法
│   ├── 03_进度日志.md            # 时间线 + 赛程身份背景
│   ├── 04_数据生态调研.md        # 数据持有方、平台分析、机构路径
│   ├── 05_待决事项与行动清单.md  # 团队必读：待决项 + 优先级 + 评分要点
│   └── 06_因素目标约束与模型.md  # ★ Stage 1 核心：因素排序/目标/约束/模型
├── scripts/
│   ├── download_osm.ps1         # Geofabrik 下载（含断点续传）
│   ├── 02_probe_boundaries.py   # 扫描行政区边界 relation
│   ├── 05_bbox_extract.py       # 按 bbox 裁剪联邦区 pbf
│   ├── 08_build_graph.py        # pbf → 有向图（node/link 表）
│   └── 09_build_taz.py          # 有向图 → 交通小区图
└── data/
    ├── taz/                     # 交通小区图（小文件）
    └── graph_sample/            # 路段级图样例（前 N 行）
```

**大文件说明**：完整路网文件（`Moscow_link.csv` 84MB）未入库，
仓库只保留**样例数据**（前 5000 行）供格式参考。
完整数据可通过 `scripts/download_osm.ps1` 自行生成。

---

## 复现步骤

### 1. 环境准备

```powershell
# 注意：cykhash 在 Windows 上无预编译包，直接装 osmnx 新版会失败
pip install "osmnx==1.9.3" -i https://pypi.tuna.tsinghua.edu.cn/simple
pip install osmium geopandas shapely folium -i https://pypi.tuna.tsinghua.edu.cn/simple
```

### 2. 下载 OSM 数据

```powershell
# 莫斯科（中央联邦区，877MB）
curl.exe -L --retry 8 -C - --max-time 7200 -o central-fed-district.osm.pbf `
  https://download.geofabrik.de/russia/central-fed-district-latest.osm.pbf
```

### 3. 裁剪 + 建图

```powershell
python scripts/05_bbox_extract.py    # 联邦区 → 城市范围
python scripts/08_build_graph.py     # pbf → 有向图
python scripts/09_build_taz.py       # 有向图 → 交通小区
```

---

## 数据格式（对齐 GMNS 标准）

采用 [GMNS](https://github.com/zephyr-data-specs/GMNS)（General Modeling Network Specification）
标准字段命名，便于与其他城市网络做对比分析。

**`*_node.csv`**（路段级）
| 字段 | 说明 |
|---|---|
| node_id | 节点 ID |
| x | 经度 |
| y | 纬度 |

**`*_link.csv`**（路段级，有向）
| 字段 | 说明 |
|---|---|
| link_id | 边 ID |
| from_node_id / to_node_id | 起终点 |
| length_m | 长度（米） |
| lanes | 车道数 |
| free_speed_kmh | 自由流速度 |
| link_type_name | 道路等级 |
| name | 道路名称 |

**`*_taz_node.csv`**（小区级）
| 字段 | 说明 |
|---|---|
| taz_id | 小区 ID |
| x / y | 小区中心 |
| n_nodes / n_links | 路网规模 |
| total_length_m | 小区内路网总长 |
| avg_lanes | 平均车道数 |
| road_type_mix | 道路等级构成 |

---

## 参考

- 数据集格式：[GMNS Plus Dataset](https://github.com/HanZhengIntelliTransport/GMNS_Plus_Dataset)（含 Berlin/Chicago 等 42 个网络，可作方法验证参照）
- 路网数据：[Geofabrik](https://download.geofabrik.de/russia.html)
- 赛题原文：`docs/01_赛题解读.md`

---

## 说明

本研究为参赛作品，处于进行中状态。
文档中明确区分**实测数据**与**建模生成数据**——
交通流量、变电站容量等在缺乏公开实测源时采用建模方法生成，
并在相应文档中说明生成方法与不确定性。
