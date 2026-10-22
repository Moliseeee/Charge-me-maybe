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
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowVisual.exe') -Force
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowInteractive.exe') -Force
    @'
莫斯科充电规划 · 五按钮纯画面版
完整解压后双击 MoscowVisual.exe。保留整个Windows文件夹，无需UE或Python。
画面仅五个主按钮，无右侧说明、字幕、数字卡片或文字标签。默认连续播放约152秒，随后继续已有运行事件。
需求热力10秒 → 大区划分14秒 → 可达候选16秒 → 需求汇聚/电网容量/设备展开36秒 → 站内运行76秒。
暖色表示需求分配，冷蓝色表示容量预算关联。电网圆环以实际装机占用比例增长，同组站点共用同一份预算。
点热区、大区、候选或电网节点查看关联；点站点进入站内；点车/枪通过镜头、轮廓、SOC条和功率弧显示状态。
点击空白处返回被中断的主线；也可用五个主按钮重新播放相应步骤。重复点当前选中的车/枪或电网节点同样返回。
站内车辆连续经过入口、队列、入位、连接、充电、占位、收枪与出口；关键事件和功率/SOC来自同一合成记录。
固定199站347柜694枪；分配为LP重构，电网为规划容量代理，关联线不代表真实馈线，需求线不代表道路驾驶轨迹。
本片解释既有规划与高峰原站peak_fixed压力事件，不声称实时联合求解；日规划与2倍高峰运行是不同口径。
容量预算不人为画满，不虚构逐轮淘汰；无公交、多年规划、真实潮流或实测站内几何。
历史有说明区模式可用 -LabExploreLegacy 启动；历史五按钮分段模式为 -LabFiveLegacy。
'@ | Set-Content -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Encoding utf8
    Copy-Item -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Destination (Join-Path $PackageRoot '展会演示说明.txt') -Force
}
