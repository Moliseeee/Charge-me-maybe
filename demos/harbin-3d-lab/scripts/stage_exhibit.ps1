param([string]$PackageRoot)
$ErrorActionPreference = 'Stop'
$labRoot = Split-Path -Parent $PSScriptRoot
if (!$PackageRoot) { $PackageRoot = Join-Path $labRoot 'dist\HarbinExhibit\Windows' }
$program = Join-Path $PackageRoot 'HarbinCharge.exe'
$runtime = Join-Path $labRoot 'dist\HarbinRuntime'
foreach ($required in @($program, (Join-Path $runtime 'HarbinRuntime.exe'), (Join-Path $runtime '_internal'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Required package component is missing: $required" }
}
# UE's generated bootstrap can retain the generic engine stub after resource patching.
# Use a reproducible native launcher; the actual game binary and cooked data stay unchanged.
& (Join-Path $PSScriptRoot 'build_launcher.cmd')
if ($LASTEXITCODE -ne 0) { throw 'Portable launcher compilation failed.' }
Copy-Item -LiteralPath (Join-Path $labRoot 'output\build\HarbinLauncher.exe') -Destination $program -Force
$dest = Join-Path $PackageRoot 'Computation'
New-Item -ItemType Directory -Path (Join-Path $dest 'output') -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $runtime 'HarbinRuntime.exe') -Destination $dest -Force
Copy-Item -LiteralPath (Join-Path $runtime '_internal') -Destination $dest -Recurse -Force
# Only immutable model inputs/replays are distributed. Never copy local session keys or jobs.
foreach ($data in Get-ChildItem -LiteralPath (Join-Path $labRoot 'output') -Filter '*.json') {
    if ($data.Name -match '^(scene|case|plan_|replay_|planning_summary|planning_regions\.json$|planning_chain\.json$|five_step_story\.json$|explore_context\.json$|station_demo_|station_placements\.json$)') {
        Copy-Item -LiteralPath $data.FullName -Destination (Join-Path $dest ('output\' + $data.Name)) -Force
    }
}
Copy-Item -LiteralPath (Join-Path $labRoot 'docs\展会演示说明.txt') -Destination $PackageRoot -Force
if (Test-Path -LiteralPath (Join-Path $labRoot 'output\explore_reach.bin')) { Copy-Item -LiteralPath (Join-Path $labRoot 'output\explore_reach.bin') -Destination (Join-Path $dest 'output\explore_reach.bin') -Force }
Write-Output "Portable components staged at $PackageRoot. Launch HarbinCharge.exe; no source-tree paths are required."

if (Test-Path -LiteralPath (Join-Path $labRoot 'output\adapter-provenance.json')) {
    foreach ($file in @('mos_case.json','adapter-provenance.json','engine-source.py')) {
        Copy-Item -LiteralPath (Join-Path $labRoot ('output\'+$file)) -Destination (Join-Path $dest ('output\'+$file)) -Force
    }
    '莫斯科199站 UE5 仿真。完整解压后双击 HarbinCharge.exe。内含本地计算，无需安装 UE/Python。四情景：基准、高峰原站、邻站引导、故障引导。点击站点进入站内，桩/车可点；右键旋转、滚轮缩放，底部回放。站址与装机来自199站方案，需求和SOC为合成条件。两枪共享150kW，显示终端布局示意。OD直线是来流示意，不是真实行车轨迹。地理为OSM；建筑高度和场地布局未实测。30小时回放包括24小时到站请求与排空尾段。' | Set-Content -LiteralPath (Join-Path $PackageRoot '展会演示说明.txt') -Encoding utf8
}
if (Test-Path -LiteralPath (Join-Path $dest 'output\planning_regions.json')) {
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowPlanning.exe') -Force
    @'
莫斯科充电规划全链条 原生UE5演示
完整解压后双击 MoscowPlanning.exe。无需安装UE5、Python或联网。
默认自动展开，底部支持暂停、正放、倒放、从头和进度拖动。
点地图或左侧目录选择大区，再点“重播所选”：仅该区域重播，其他区域保持最终状态。
“全域结果”取消局部模式并显示最终结果。“地图复位”恢复总览。
右键拖动旋转，滚轮缩放，左键拖动平移。右上角可切换中英文和F11全屏。
“站内运行”进入既有199站四情景；左侧“规划”返回本演示。
2503单元、5个主连通大区及4单元独立分量。需求按人口权重分摊，非实测。
属性MST和连通树均衡切分为启发式，不声称全局最优。边界为泰森展示边界，非行政区。
归属展开属于解释性BFS，不是实时求解进度。演示进度独立于车辆仿真时间。
顶部切换热力分区、可达候选、需求分配、选址定容、运行反馈和输入依据。
“讲解全流程”自动展开至运行反馈；每段可暂停倒放，选择单元/候选/站点可追查。
分配页可比较全天与三个时段；采用声明的时段分摊，底图保持每日热力尺度。
容量页选择站点后进入同一站内；反馈页可比较高峰原站与引导、定位问题时刻。
分配是固定站级吞吐的LP重构，非原始MILP逐边解。连线仅为服务关系，不是行驶路径。
输入依据页列明公交、多年、道路路径和规划重算接口缺口；不伪造缺失结果。
'@ | Set-Content -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Encoding utf8
}

if (Test-Path -LiteralPath (Join-Path $dest 'output\five_step_story.json')) {
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowFiveSteps.exe') -Force
    @'
莫斯科充电规划 五步原生UE5演示
完整解压后双击 MoscowFiveSteps.exe。无需安装UE5或Python。
界面仅五个步骤按钮；点击后自动播放该步骤，结束后保持。再次点击可重播，也可直接跳至任一步。
需求热力25秒 → 大区划分35秒 → 可达候选40秒 → 选址定容60秒 → 站点运行60秒。
远景、中景、站内特写由镜头脚本自动完成，无需操作镜头或时间轴。
示范需求源TAZ627；去向MOS136和MOS147；代表站MOS147为5台双枪柜、10枪，单柜共享150kW。
动态汇聚用于解释已有分配结果，不是实时重新求解。连线为需求服务关系，不是车辆道路路径。
候选以筛选合格且道路路时不超过18分钟表示，与重构分配一致；不冒充原模型最近8候选解。
区域表示需求聚合关系，并非新增的区域内服务硬约束；代表站同时接纳A、C区来源。
站内运行用高峰原站peak_fixed的同一事件记录；代表车V03838来自TAZ627。
装机为既有199站/347台/694枪方案；需求、排队与SOC是合成条件。站内场地与设备布局为示意。
本版本不含公交规划结果、多年方案和实时重算，未把缺失的数据伪装为已完成计算。
'@ | Set-Content -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Encoding utf8
    Copy-Item -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Destination (Join-Path $PackageRoot '展会演示说明.txt') -Force
}
if (Test-Path -LiteralPath (Join-Path $dest 'output\explore_context.json')) {
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowInteractive.exe') -Force
    @'
莫斯科充电规划 · 连续交互预览版
完整解压后双击 MoscowInteractive.exe。保留整个Windows文件夹。
默认自动衔接五步：需求热力10秒、大区划分12秒、可达候选12秒、需求汇聚/设备展开26秒、站内运行40秒。
前四步合计60秒；进入站内后继续运行事件回放。五个主按钮可随时跳到相应步骤。
点地图热区/需求单元、大区、候选图标、需求连线或已选站查看关联；右侧对象列表同样可点击。
点选后主镜头让出控制，右侧解释当前对象。返回连续演示从中断处继续，不重置整个过程。
站内充电接口和车辆可点，右侧可追查来源单元、关联接口、同柜另一把枪和等待队列。
演示默认TAZ627：199.4kWh/日分到MOS136约80.0、MOS147约119.4。MOS147全体19个来源共1350kWh/日，5台双枪柜、10枪。
全部2503单元可读取其实际可达/分配关系；可达集合使用初筛合格且道路路时不超过18分钟的完整集合。8个突出点只是示范对比。
热力地面是原始单元需求的平滑显示；流线为服务关系，不是实际道路车辆轨迹。
数据为固定装机、LP重构分配及合成高峰原站事件；没有重新求解规划，不编造逐轮淘汰原因。站内布局为示意。
原五按钮分段版本保留在旧交付目录；本程序可用 -LabFiveLegacy 启动历史模式。
'@ | Set-Content -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Encoding utf8
    Copy-Item -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Destination (Join-Path $PackageRoot '展会演示说明.txt') -Force
}
