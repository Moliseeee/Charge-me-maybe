# 哈尔滨充电网络实验室

真实 OSM 地理、连续公共车流、公交班次与能源运行的本地三维演示工程。

## 下载可直接运行的 Windows 版

[**下载 Luminous 完整运行包（约 352 MB）**](https://github.com/Moliseeee/Charge-me-maybe/releases/tag/harbin-demo-20261004-luminous)

在发布页 Assets 下载 `HarbinCharge-Luminous-20261004-Windows-x64.zip`，完整解压后双击 `Windows/HarbinCharge.exe`。包含三维程序、本地计算、地理及回放数据、可选微软运行库安装程序和许可声明；不需要安装 UE 或 Python。私有仓库需要访问权限。不要下载自动生成的 Source code 来代替运行包。

[中文下载与操作说明](docs/下载与运行.md)。这是 Development 演示预发布版，不代表已完成异机兼容及长期稳定性验收。

## 当前状态

### 2026-10-04 强化呼吸与地图拖拽（当前版本）

当前入口：`dist/HarbinExhibitLuminous/Windows/HarbinCharge.exe`。启动脚本优先选择此版；历史程序保留。地图空白处按住左键拖动，右键旋转，滚轮缩放；面板操作与地图拖拽分离。

选中区域、站点及公交采用高对比描边、宽光晕与三秒慢呼吸。车流在暂停时仍有明暗呼吸，播放时沿路缓慢移动；两类动画不改变需求量。按钮改为立体渐变底面、切角光线、按压位移与亮色选中面；小区导航改为两列。热力图数值颜色不受选中呼吸干扰。

本轮仅修改展示、交互与检查脚本，模型结果和论文不变。验证记录见 [强化呼吸与拖拽交互](docs/20261004_强化呼吸与拖拽交互.md)。

### 2026-10-04 深色控制台与动态选中（上一版）

该历史版本入口：`dist/HarbinExhibitStudio/Windows/HarbinCharge.exe`。目前启动脚本优先选择上方的 Luminous 版，Studio 与此前的 `HarbinExhibitVisual` 保留。

统一近黑蓝灰背景、建筑材质与青白色交互高亮；按钮增加细边、轻渐变和悬停过渡。全片区指标移至顶部，右侧显示选中对象的卡片和曲线；候选未建站改为显示三年建设状态，不再画全零运行图。大区、小区、公交和站点提供三秒周期的选中呼吸提示，车辆与流线播放暂停独立于该提示。道路流线改为连续移动的短尾迹，相机平滑过渡。公共需求仍为聚合车流，统计量不随动画粒子数量变化。

模型源码和回放输入保持不变；新版已通过完整 UE 编译打包、26 项回归测试、10 个地图视图的数据核对及新增动画/空状态检查。实际渲染截图和验收范围见 [深色版记录](docs/20261004_深色控制台与动态交互.md)。

### 2026-10-04 全屏与界面修复（上一版）

修复高 DPI 全屏重复缩放、按钮文字裁切和地图点击坐标问题；左右面板、时间轴按可用宽高适配。缩小普通站牌，展开选中站点，加入标签避让、两列站点导航、独立时间刻度及明确的选中状态。返回总览会重置相机方向，来源图跟随大区／小区选择。模型结果未变。

新版仍从 `dist/HarbinExhibitVisual/Windows/HarbinCharge.exe` 启动。F11／Alt+Enter 切换全屏；实际打包程序已做窗口、宽屏和全屏检查。验证范围与限制见 [全屏修复记录](docs/20261004_全屏与界面修复.md)。

### 2026-10-04 分区、需求热力与公交改版

本轮在原地图界面上加入深色功能大区、按小时/日切换的需求热力、站点到站量、分标签曲线和完整部件公交模型。顶部贴边，左右面板自适应窗口高度。公共需求仍是聚合车流，动画小车不是逐辆实测车辆。

- 热力显示**需求发生地**的请求次数或枪输出 kWh；可切换最终未满足需求。采用当前结果整周统一色标，改变年份/情景时须读色标数值。
- 站点卡片显示当前小时/日到站量、即时充电负荷、等待存量和等效占枪。道路流线按请求次数计量，不随热力单位切换而改变线宽。
- 公交含车身、车窗、双门、车轮、后视镜、灯光、车顶设备与线路牌，提供跟随视角。线路与停场状态仍由同一份班次结果驱动。
- 每日原有请求批次按明确的合成小时曲线展开；保持基础小区、车型、日总次数、电量及停留时间不变。已经重新求解全部三种方案与九份年度回放，没有只修改动画。

**结果变化必须保留：**当前合成数据下，90% 服务门槛的联合新扩建方案最优新增投资为 0，现网即可满足；“能源示范方案”是固定建设的可行策略，用于展示投运、储能及光伏，不能称作最低投资结果。两者在界面中分别命名。

26 项回归测试通过。地图展示的 10 个视图逐字段与回放核对，模型守恒及 8 种交互实验通过。详细证据和仍未完成的验收见 [改版报告](docs/20261004_分区热力与公交改版验收.md)。建筑仍为简化沙盘；短时帧率测试不等于 30 分钟断网验收。

![分区及站点](docs/images/overview.png)

![公交近景](docs/images/bus-model.png)

### 从 GitHub 复现此版本

这个 Git 目录包含源代码、许可和压缩结果包；完整 Windows 二进制在上方 Releases 单独发布，不写入 Git 历史。仓库不包含 UE 编辑器或工具缓存。源码内的结果包约 9.6 MB，内含 15 份带 SHA-256 校验的场景、算例、方案和回放；地理来自 OSM，运行条件为合成情景。

```powershell
python -m venv .venv
& .\.venv\Scripts\python.exe -m pip install -r requirements.txt
& .\.venv\Scripts\python.exe scripts/demo_bundle.py restore
& .\.venv\Scripts\python.exe -m pytest -q
& .\.venv\Scripts\python.exe -m lab.verify
```

回放和有限重算不需要再次下载原始地图。重新生成地理需要原始 PBF 及上级仓库数据，见下文。重新求规划运行 `python -m lab.planning`，随后 `python -m lab.flow`；结果不会自动覆盖已提交的版本包。

完整打包需 Windows、UE 5.7 与 MSVC 工具链。使用不含中文的工程路径，先执行 `scripts/build_runtime.ps1`，再执行 `scripts/build_unreal.ps1 -EngineRoot <UE目录> -PackageName HarbinExhibitLuminous`；本机路径可参考下文，启动器构建脚本中的 VS 安装路径需与目标电脑一致。复制整个打包的 `Windows` 目录即可运行，不要求展会电脑安装 Python 或 UE 编辑器。

### 2026-10-04 首轮地图与界面改版（历史记录，数据已被上方版本替代）

新版入口：`dist/HarbinExhibitVisual/Windows/HarbinCharge.exe`。`scripts/launch_demo.ps1` 优先打开此版本。旧 `HarbinExhibit` 窗口仍被使用，因此没有强行终止或覆盖正在运行的旧程序；不要同时启动两个默认端口实例。

- 以原生 Slate 控件替换旧 Canvas 按钮，统一中文字体、缩放、对齐、圆角和交互反馈。实验面板折叠，地图保留更大空间。
- 地图叠加实际道路上的聚合充电请求流：按来源大区着色，当前半小时请求量决定线宽，动画箭头只表达方向。它不是全社会交通拥堵结果。
- 场地图标、编号、新旧身份与当前状态常显；点击地图站牌定位。状态区分未投运、空闲、充电、排队、充毕占位及暂停新请求。
- 情景供电连接用独立的金色虚线表达，显示馈线负荷/容量；选中能源站显示同一时刻的光伏、储能和能量方向。虚线不是实际电缆走向。
- 统一大区底色、边界和来流配色，基础小区保留编号。区域外边界与内部小区边界分层显示。

本轮完成完整编译打包、15项回归测试、5组实际 UE 地图数据与源结果逐字段核对，以及原生界面的暂停、地图点选、图层开关、实验展开和重算操作。通过界面暂停 S5 的实验在约1.5秒内返回结果，代表周请求服务率为92.8678%；这是合成情景的界面联调，不是实际哈尔滨运营预测。

核验：`output/test-results-visual-20261004.xml`、`output/map-display-verification.json`；真实渲染截图在新版 `HarbinCharge/Saved/VisualQA`。重现地图核验：先用 `-LabVisualQA` 启动新版，至少等待35秒，再运行 `scripts/verify_map_display.py`。工具读取真实 C++ 展示层导出的状态，而不是用另一套 Python 结果代替渲染检查。

新版1080p打包程序在地图车流、电网图层开启且时间轴持续播放下采集1800帧：剔除首2帧后平均60.99 FPS，P95帧时间17.13 ms，样本内100%帧低于33.33 ms。有效样本29.48秒；旧演示仍在后台。见 `output/ue-visual-performance.json` 与 `output/build/ue-visual-performance.log`。这只证明该短样本达标，不替代长时、异机和所有视角的验收。

建筑仍是简化轮廓沙盘，未完成精细立面、异机测试及30分钟断网验收。此次只改展示层、启动/测试脚本及使用说明，计算模型和论文不变。

### 此前的功能样机记录

**2026-10-04 已完成 UE 5.7.4 素材初始化、Editor/Game 编译、Windows 独立打包及首轮界面联调。** 双击 `dist/HarbinExhibit/Windows/HarbinCharge.exe`，保留整个 Windows 文件夹。当前是可运行的功能样机，尚未通过最终美术、异机运行和30分钟断网稳定性验收。

1080p总览回放采集1800帧，剔除首2帧后平均61.00FPS、P95帧时间16.79ms（约29.5秒短时样本）。15项自动回归测试通过；随UE启动的打包计算进程完成8项实验，最长端到端2.25秒。数据见 `output/ue-performance.json`、`output/exhibit-runtime-verification.json` 和本轮更新的PDF报告。

现有论文、旧网页和 `Charge-me-maybe` 原仓库未在本轮修改；未推送 GitHub。

## 已实现的计算与资产

- 哈工大二校区附近 12 个相连的 800 米基础小区，3 个连通功能大区。
- OSM 真实道路和 2,071 个建筑轮廓；道路单行和车辆准入检查；停车场点/面。
- 6 个真实停车设施位置上的**情景**站点，不能称作真实在营公共充电站。
- 2026、2027、2028 三个合成年；连续代表周和跨午夜占枪。
- 私人车、出租车及普通车队均为连续请求流；公交保留离散班次和补电菜单。
- 3 条情景馈线、光伏、储能、共享容量、场地和设备投运期。
- 现网诊断、最低投资的联合新扩建、固定建设的能源示范策略。
- 协调回放与自主分流结果分开，不通过随机逐辆公共车辆再次解释规划结果。
- 本地后台实验可取消；失败保留原结果；参数不改变既定建设计划。
- 可编辑 Blender 场景和 GLB，以及 UE 原生交互源码。

## 快速查看

| 文件 | 用途 |
|---|---|
| `output/pdf/哈尔滨三维交互系统_阶段运行报告.pdf` | 实际结果、测试和未完成项 |
| `output/scene/HarbinCity.blend` | 可编辑三维场景 |
| `output/scene/HarbinCity.glb` | 可导入其他三维工具的资产 |
| `output/scene/overview.png` | 真实轮廓场景总览，不是UE运行截图 |
| `output/planning_summary.json` | 规划求解状态 |
| `output/verification.json` | 核验与8个交互实验 |
| `output/test-results.xml` | 自动测试结果 |
| `Unreal/HarbinCharge/HarbinCharge.uproject` | 已完成编译、打包和首轮联调的 UE 工程 |
| `dist/HarbinExhibit/Windows/HarbinCharge.exe` | 独立演示入口；同目录 Computation 为计算服务和数据 |
| `output/build/ue-build-final.log` | 本轮完整构建成功日志 |
| `output/build/ue-final-smoke.log` | 打包程序加载和性能采集日志 |
| `output/build/ue-editor-first-build-20261003.log` | 首次成功编译的原始日志 |
| `output/build/ue-editor-incremental-20261003.log` | 增量复验的原始日志 |

## 重现计算

在项目目录的 PowerShell 中运行：

```powershell
& .\.venv\Scripts\python.exe -m lab.geography
& .\.venv\Scripts\python.exe -m lab.planning
& .\.venv\Scripts\python.exe -m lab.flow
& .\.venv\Scripts\python.exe -m lab.verify
& .\.venv\Scripts\python.exe -m pytest tests -q --junitxml=output/test-results.xml
& .\tools\blender-4.5.3-windows-x64\blender.exe --background --python .\scripts\build_scene.py
& .\scripts\build_runtime.ps1
& .\.venv\Scripts\python.exe .\scripts\test_packaged_runtime.py
& .\.venv\Scripts\python.exe -m lab.report
```

地图生成需要 `data/raw/heilongjiang-261002.osm.pbf` 与原仓库的哈尔滨小区和人口数据；已经生成的结果回放和计算服务不再依赖它们。重新生成地理数据会重置场景中的渲染索引，因此应按上面的次序运行。

`lab/kernel` 是原项目算法的本地固定副本。改动仅包括：车队整数检查遵从 `integer` 属性；显式记录目标种类；在建设和分配固定后增加能源调度目标及其独立复算。原始模型代码仍保留在原仓库。旧 `simulation.py` 内的随机逐車检查**不在本工程的运行路径中**，只调用其合成径向电网检查函数。

## 构建与运行

本机已核验 UE 5.7.4（`D:\UE_5.7`）、Visual Studio Build Tools 2022（`D:\BuildToolsVS2022`）、MSVC 14.44.35229、Windows SDK 10.0.26100.0 和 .NET Framework 4.8 SDK。安装状态完整且不要求重启。

两个目标文件已采用 UE 5.7 的 V6 构建设置和头文件顺序。MSVC 首次编译时无法正确读取生成响应文件内的中文工程路径，因此本机建立 `D:\Harbin3DLab` 目录联接，指向原项目，**不移动或复制源码和数据**。后续构建须通过这一英文入口执行。旧中文路径的 `Makefile.bin` 仅改名保留为 `Makefile.pre-ascii-20261003.bin.bak`，已生成新的构建缓存。

```powershell
# 已实际验证：只编译编辑器目标，不启动素材初始化或打包。
& 'D:\Harbin3DLab\scripts\build_unreal.ps1' -EngineRoot 'D:\UE_5.7' -EditorOnly

# 已验证完整制作命令：初始化、打包并组装独立计算组件。
& 'D:\Harbin3DLab\scripts\build_unreal.ps1' -EngineRoot 'D:\UE_5.7'
& .\scripts\launch_demo.ps1
```

`build_unreal.ps1` 依次构建编辑器目标、运行编辑器内的素材初始化、Cook/Package。`bootstrap_editor.py` **只生成编辑器资源**；打包后的业务逻辑由 C++ 和独立计算进程执行，不需要编辑器 Python 插件。

首次编译与增量复验日志保留。本轮额外完成Game目标、Cook、Stage与Archive；字体旧接口已替换，中文显示已实际检查。修复曝光、DPI、按钮事件、实例化材质和环回HTTP代理问题。UE生成的外层启动器曾未写入目标路径；现在由 `Unreal/ExhibitLauncher.cpp` 构建可复现的原生启动器，只使用相对位置启动内部游戏，不改变引擎安装或系统设置。`build_launcher.cmd` 当前使用本机VS安装路径，换构建电脑时需调整。

初版渲染策略为 DX11、关闭 Lumen/虚拟阴影、合并建筑网格、道路和流量图标实例化。性能好坏以打包后实测为准。UE 场景按统一 JSON 生成；Blender 的细节场景可进一步导入 UE 做美术完善，目前并非所有窗带细节已在原生程序中复现。

## 交互功能与已验证范围

- 左侧：3个大区、12个小区与6个站点；点击聚焦，小区显示需求曲线和服务去向。
- 中央：真实道路建筑、建设/运行状态独立显示、沿真实路线的流量图标、公交。
- 右侧：请求和电量服务率、等效占枪、等待、网购负荷、储能与光伏、馈线。
- 底部：年份、星期、时刻、连续拖动时间条、播放暂停、速率；恢复协调回放。
- 选中大区：显示来源大区到服务大区的整周分担矩阵。
- 参数：需求0.5-1.5倍、暂停当前站新请求、PV/ESS开关；后台任务提交和取消。
- 一键讲解：高峰、区域、建设年、能源投运年四段演示。

实际点击已验证：方案切换、界面提交重算及恢复、大区分担矩阵、小区曲线、站点选择和年度状态。运行截图位于交付目录 `HarbinCharge/Saved/Screenshots/Harbin-packaged.png`。连续拖拽、取消、场景拾取及一键讲解的完整组合回归仍待做；短时帧率不等于全部视角或长期稳定性。

重算复验：运行界面保持打开时执行 `.venv/Scripts/python.exe scripts/verify_exhibit_runtime.py`，输出8项实验核验。性能复验：用 `-LabAutoplay -LabCapture` 启动，渲染器就绪12秒后采集1800帧；结束后运行 `scripts/summarize_ue_profile.py`。不要用启动期 `-csvCaptureFrames` 替代，本机UE该入口曾触发初始化断言。直接双击启动不启用采集。

## 数据和模型限制

1. 人口是2020年栅格参考；需求强度、增长、设备、费用及电网参数为可重现的实验设置。投资单位不能当作实际货币。
2. OSM入口连接是最近可通行节点近似；不包含复杂转向限制，速度缺失时采用假设。每个小区的出发代表点投影到路网，不含小区内部绕行。
3. 划区是固定三分区的树切分，分区不冒充官方行政区，也不是全局所有分区的最优解。
4. 首轮计算使用固定区划后的全城联合MILP。本轮没有重新证明分层算法性能，区域配置由建设结果汇总，不预先强制各区配额。
5. 自主运行采用行车时间权重分流和流体FIFO。公交预留先占容量；保守准入不预支未来ESS/PV。因此没有行为均衡或最优实时调度保证。
6. 站点暂停后不再接纳新公共请求，既有跨周会话保留。公交固定菜单若失去补电点，会报告原班次执行冲突。
7. 同一周初状态用于参数比较；自主实验期末储能状态可以不同，不冒充周期稳态。协调方案则按模型的周期条件回放。
8. 基础资产能表现真实道路位置，但不是建筑立面测绘或完整城市数字孪生。

## 交付前剩余门槛

- 运行素材初始化，完成 Game 目标与离线打包验证。
- 中文字体/界面联调、场景拾取和连续时间拖拽。
- 接入精细场地资产，核对图标与资产状态，增加展示级镜头过渡。
- 笔记本1080p、30帧实测；重算超时/取消实测；断网30分钟压力测试。
- 完成后再制作展会安装包与备用讲解视频。

## 许可与署名

地图 © OpenStreetMap contributors，ODbL 1.0。来源和原始文件哈希见 `output/scene.json`；没有下载公共瓦片。Noto Sans SC 字体随工程附带 SIL OFL 许可。Blender按官方发行许可使用，其源码/插件不被混称为本项目原创。
