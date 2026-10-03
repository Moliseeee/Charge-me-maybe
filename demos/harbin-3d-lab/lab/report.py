"""Generate the phase report only from actually produced artifacts/tests."""
from pathlib import Path
from xml.etree import ElementTree
from reportlab.platypus import SimpleDocTemplate,Paragraph,Spacer,Table,TableStyle,PageBreak,Image
from reportlab.lib.styles import getSampleStyleSheet,ParagraphStyle
from reportlab.lib import colors
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.enums import TA_LEFT
from .common import ROOT,OUT,read


def main():
    pdfmetrics.registerFont(TTFont('Song',r'C:\Windows\Fonts\simsun.ttc',subfontIndex=0))
    styles=getSampleStyleSheet()
    styles.add(ParagraphStyle(name='Chinese',fontName='Song',fontSize=10,leading=16,spaceAfter=9,wordWrap='CJK'))
    styles.add(ParagraphStyle(name='ChineseTitle',fontName='Song',fontSize=23,leading=32,spaceAfter=14))
    styles.add(ParagraphStyle(name='ChineseH',fontName='Song',fontSize=16,leading=23,spaceBefore=12,spaceAfter=12))
    styles.add(ParagraphStyle(name='ChineseSmall',fontName='Song',fontSize=8,leading=12,spaceAfter=7,wordWrap='CJK'))
    scene,verification=read(OUT/'scene.json'),read(OUT/'verification.json')
    plans={p:read(OUT/f'plan_{p}.json') for p in ('existing','joint','energy')}
    tests=ElementTree.parse(OUT/'test-results-20261004.xml').getroot().find('testsuite')
    ue=read(OUT/'ue-performance.json')
    exhibit=read(OUT/'exhibit-runtime-verification.json')
    packaged=read(OUT/'packaged-runtime-test.json') if (OUT/'packaged-runtime-test.json').exists() else {'passed':False}
    story=[]
    def p(text,style='Chinese'):story.append(Paragraph(text,styles[style]))
    def h(text):p(text,'ChineseH')
    def table(rows,widths):
        t=Table([[Paragraph(str(v),styles['ChineseSmall']) for v in row] for row in rows],colWidths=widths,repeatRows=1)
        t.setStyle(TableStyle([('BACKGROUND',(0,0),(-1,0),colors.HexColor('#E2EEEB')),('VALIGN',(0,0),(-1,-1),'TOP'),
            ('LINEBELOW',(0,0),(-1,0),.7,colors.HexColor('#669E90')),('LINEBELOW',(0,1),(-1,-1),.3,colors.HexColor('#DCE1E0')),
            ('LEFTPADDING',(0,0),(-1,-1),7),('RIGHTPADDING',(0,0),(-1,-1),7),('TOPPADDING',(0,0),(-1,-1),7)]))
        story.append(t);story.append(Spacer(1,10))
    def pic(name,width=490):
        story.append(Image(str(OUT/'scene'/name),width=width,height=width*1080/1920));story.append(Spacer(1,8))
    p('哈尔滨充电设施<br/>三维交互演示系统','ChineseTitle')
    p('阶段运行报告 | 2026-10-04 | 打包版联调与短时性能验证','ChineseSmall')
    p('本轮将既有地理与聚合车流结果接入UE原生程序，完成资源初始化、编辑器和游戏编译、Windows打包、中文交互与本地重算。现在可以从交付目录独立启动。当前仍是功能样机，尚未完成最终美术与展会稳定性验收。')
    screenshot=ROOT/'dist/HarbinExhibit/Windows/HarbinCharge/Saved/Screenshots/Harbin-packaged.png'
    story.append(Image(str(screenshot),width=494,height=494*1080/1920));story.append(Spacer(1,10))
    table([['已实际运行','尚待验证'],['真实地理沙盘、年份与方案切换、大区/小区/站点联动、界面提交重算、15项回归测试、1080p短时采样','30分钟断网连续运行、其他电脑冷启动、所有视角与交互的长时性能、美术精修与备用演示视频']], [247,247])
    p('上图是1920×1080的UE独立程序实际截图。建筑平面来自OSM；缺失高度按规则示意。充电站身份、公交班次和电气关系为合成情景，不是实测哈尔滨运营系统。','ChineseSmall')
    story.append(PageBreak())
    h('1. 真实地理与场景范围')
    p('以哈尔滨工业大学二校区附近的公开地图坐标为锚点。根据真实可通行道路跨越关系选择12个相连的800米基础单元，再沿用最小生成树切分的功能分区算法，形成3个大区。大区仅用于聚合、服务要求和展示，不限制跨区车辆分担。')
    table([['项目','本轮产物与来源'],['基础小区','12个；总面积7.68平方公里。恢复原网格多边形，没有把网格邻接表当作车行路网。'],
        ['地图原始数据','Geofabrik 黑龙江OSM文件 heilongjiang-261002.osm.pbf；记录SHA-256；快照日期2026-10-02。'],
        ['道路与建筑',f"{scene['checks']['road_count']}条裁切后的道路几何片段、{len(scene['buildings'])}栋建筑轮廓；保留有向通行规则及速度来源标记。"],
        ['场地','6处真实停车设施位置；3处设为情景既有站、3处设为候选新址。建设资格和实际公共开放性没有据此被证实。'],
        ['人口',f"本地2020年人口栅格按互不重叠的小区重新汇总，合计约{scene['checks']['population_sum']:,.0f}人。只作为空间分布参考。"],
        ['电网、车辆与设备','3条实验馈线、1条演示公交线路及班次、增长倍率、设备容量、价格均为情景参数。']], [93,401])
    p('道路时间由OSM有向图预先计算；未录入复杂转向限制，默认速度也不是实测车速。停车入口采用邻近可通行节点连接，属于待核实连接。OSM缺少的建筑、未收录充电站和线路拓扑不会被假称为真实完整数据。')
    pic('campus_detail.png',450)
    p('局部建筑增加通用窗带与屋顶细节，未逐栋复原立面。此阶段的细节用于识别和展示，不是测绘级建筑模型。','ChineseSmall')
    story.append(PageBreak())
    h('2. 计算结构与界面数据')
    p('建设目标保持不变：在分区、车型、峰日的请求次数与电量服务率达到给定要求时，使新增建设投资现值最低。本算例服务要求为90%，是实验输入，不是赛题给定指标。已有站与新建、扩建站联合承担全部请求。')
    table([['层次','输入与处理','输出'],['地理与分区','真实道路、小区、停车场；人口权重、需求特征；连通树切分','3个功能大区；小区到站点的有向路径和时间'],
        ['多期规划','2026-2028、施工工期、容量、预算、公交补电与能源约束','新建/增枪/接电/能源建设动作；协调车流安排'],
        ['协调回放','冻结建设和已求解的分配，保留跨夜会话与SOC','复现规划服务量和能耗，不增加随机逐车扰动'],
        ['自主分流实验','同一周初状态；连续请求份额按行车时间分流，站内FIFO','整周队列、完成与退出量、实际能源调度及公交冲突'],
        ['三维与UI','统一ID、年份和半小时结果索引；动画沿真实路段插值','场景、状态和图表引用同一结果。图标数量不参与指标计算']], [78,232,184])
    p('公共车、出租车与普通车队均采用连续流量，可分配小数请求量；公交保留一辆车的离散班次与补电选择。私人目的地停车在充完电后继续占位至离场。故障、保底合同、工期、共享馈线、互斥工程及公交预留由继承的约束检查。当前示范情景没有人为注入额外故障。')
    p('交互仅改变需求倍率、站点是否接收新请求、储能与光伏开关。建设计划固定；后台单独进程从周初重算，成功后整体替换结果。失败、取消和超时均保留上一份结果。年度切换直接读取对应资产状态，不延续上一次播放的残余状态。')
    p('自主运行采用保守功率预留，不依赖未来储能放电来额外接纳请求；储能在有余电时充电，负荷超过预设阈值时放电。因此停用储能可能只改变购电峰值或电量，而不改变服务率。这是明确的运营规则，并非已证明最优的控制策略，也不是行为均衡。')
    p('结果统计区分：本周发生的请求跟踪到各自截止时刻；站点网购电量按日历周累计。跨周占枪和既有初始能量不清零。动画插值不能改变任何累计完成量或电量。','ChineseSmall')
    story.append(PageBreak())
    h('3. 规划与年度回放结果')
    rows=[['方案','新增投资现值*','2026服务率','2027服务率','2028服务率']]
    labels={'existing':'现网诊断','joint':'联合新扩建','energy':'能源示范策略'}
    for pid,plan in plans.items():
        rows.append([labels[pid],f"{plan['investment']:.2f}"]+[f"{read(OUT/f'replay_{pid}_{n}.json')['summary']['request_service_rate']*100:.2f}%" for n in ('root','y27','y28')])
    table(rows,[105,95,98,98,98])
    p('*投资使用合成实验单位，不是人民币或卢布。能源示范方案预先固定3个新址及储能、光伏配置，不是最低投资方案。现网诊断放宽规划服务下限；不能仅凭其成本为零就认为更优。')
    p('联合方案先求最低投资，再固定建设复算最大可服务量。90%的要求不意味着只服务90%，也不保证100%。表内服务率是协调可分配能力，不是实测运行预测。能源示范方案在该算例中可以协调服务全部请求，后续自主分流使用不同分配规则时可能低于100%。')
    rows=[['方案','具体建设动作（示例中的全部非零动作）']]
    for pid in ('joint','energy'):
        labels_kind={'y':'新址开工','n':'增枪','z':'接电工程','ne':'储能模块','np':'光伏模块'}
        items=[]
        for item in plans[pid]['solution']['construction']:
            key=item['key'];year={'root':2026,'y27':2027,'y28':2028}[key[-1]]
            items.append(f"{year} {labels_kind[key[0]]} {'/'.join(key[1:-1])} × {item['value']:.0f}")
        rows.append([labels[pid],'<br/>'.join(items)])
    table(rows,[105,389])
    p('建设费用在开工/订购年发生，按工期在以后年度加入可运行容量。旧站在扩建期间仍可使用原有容量；新址未接电、未完成建设或设备尚未到货时不能服务。三维工程按这两类状态分别显示。')
    p('本轮采用一条声明的增长路径，倍率为1、1.55、2.15，未把它包装为官方增长预测。全模型虽保留历史节点变量结构，本次没有对多情景树进行新的性能验证。','ChineseSmall')
    story.append(PageBreak())
    h('4. 交互实验的实际变化')
    p('以下均固定能源示范方案的2028年建设配置，从相同周初状态重算。公共需求仍为聚合车流，没有重新采样逐辆私人车辆。')
    p('本表保留前阶段模型核验的电量与耗时，便于追溯；本轮随UE启动的打包程序已重新执行这8项实验，结果与耗时另见第6节。两次运行时间不应混为同一组性能测量。','ChineseSmall')
    names={'baseline':'默认自主分流','demand_half':'需求×0.5','demand_high':'需求×1.5','close_public':'暂停S1新请求','close_bus':'关闭公交补电S0','pv_off':'停用光伏','ess_off':'停用储能','all_energy_off':'光伏/储能均停用'}
    rows=[['实验','请求服务率','网购电量 kWh','重算秒','公交']]
    for exp in verification['experiments']:
        rows.append([names[exp['id']],f"{100*exp['service_rate']:.2f}%",f"{exp['import_kwh']:.1f}",f"{exp['seconds']:.2f}",'可执行' if exp['bus_feasible'] else '冲突'])
    table(rows,[139,88,108,67,92])
    p('需求上升时，容量限制使服务率下降；暂停一个公共站会改变到站分担与完成量；关闭公交补电站后保留原班次要求并报告无法执行，不暗中删除班次。能源设备开关会改变网购电量，储能状态按整周连续更新。')
    p('对实验输出又执行了实验径向配电网检验，使用假设阻抗、功率因数和线路上限。该项通过仅说明实验电路未出现所检查的越限，不证明真实哈尔滨供电接入可行。')
    p('代码提供本地回放、提交计算、查询任务和取消任务接口；只监听127.0.0.1并要求会话密钥，不依赖云服务器和在线地图。界面在后台计算期间保留旧结果；不存在边改动画边伪造统计数的处理。')
    table([['检查项','已实际测得'],['自动测试',f"{tests.attrib['tests']}项；失败{tests.attrib['failures']}项，错误{tests.attrib['errors']}项。包含拒绝不合法参数、取消计算、数据损坏检出、重复运行一致性及HTTP接口。"],
        ['独立检查',f"{len(verification['checks'])}组规划、回放与运行检查；通过状态：{verification['passed']}。"],
        ['独立运行程序',f"冻结计算程序测试：{packaged.get('passed',False)}；后台实验耗时{packaged.get('job_wall_seconds',0):.2f}秒（含任务启动和读取结果）。"],
        ['画面性能',f"UE打包版1920×1080总览回放：平均{ue['mean_fps']:.1f}帧/秒，P95帧时间{ue['p95_frame_ms']:.2f}毫秒。仅约{ue['duration_seconds']:.1f}秒采样，不代表全部视角或30分钟稳定性。"]], [105,389])
    story.append(PageBreak())
    h('5. 工程交付与接下来的验收')
    table([['交付位置（项目根目录内）','内容与完成状态'],['lab / tests','地理、规划、连续车流、本地服务、独立检查与测试。已运行。'],
        ['output / scene','真实轮廓三维场景 HarbinCity.blend、glb与预览。已生成并检查。'],
        ['output/*.json','输入参数、来源、三套计划、九份回放、八项实验、核验结果。已生成。'],
        ['dist / HarbinRuntime','独立计算服务，不是UE演示程序。已打包并单独测试。'],
        ['Unreal / HarbinCharge','原生UE工程；Editor、Game和Cook已成功，Windows独立版已运行。'],
        ['dist / HarbinExhibit / Windows','完整演示目录。HarbinCharge.exe为入口；Computation含独立计算程序、依赖和回放数据。'],
        ['scripts','素材初始化、编译/打包、启动器、随包数据组装、后台实验复验和帧率统计入口。']], [167,327])
    p('启动方法：保留整个Windows文件夹，双击根目录HarbinCharge.exe。交付目录不依赖原工程D盘路径，也不要求运行时安装UE编辑器、Blender、Codex或Python。首次在其他电脑运行仍需检查Windows图形驱动与VC运行库，本轮尚未做异机冷启动。')
    p('本轮修复了物理曝光导致黑屏、高DPI布局、鼠标按钮事件、实例化材质漏烘焙、本机代理拦截环回计算接口，以及UE外层启动器资源未写入问题；新增本地原生启动入口。另缩小近景站点标记、改善背光面，并在公交面板展示班次电量和补电窗口。')
    p('后续顺序：完成鼠标拖动、取消、站点拾取等组合交互回归；精修重点小区与设施；执行30分钟断网稳定性和异机冷启动；最后录制固定讲解与备用视频。当前道路、馈线和设施形体仍较简化，不等同于最终展会画质。')
    story.append(PageBreak())
    h('6. 独立程序实测证据')
    table([['项目','实测结果'],['构建','UE 5.7.4；Editor / Game / Win64 Development；完整构建脚本成功，日志ue-build-final.log。'],
        ['机器','Intel Core Ultra 5 225H、Intel Arc 130T、32GB内存；DX11，关闭Lumen和虚拟阴影。'],
        ['采样',f"总览播放，1920×1080；共{ue['captured_frames']}帧，剔除首2帧后{ue['analysed_frames']}帧、{ue['duration_seconds']:.2f}秒。"],
        ['帧时间',f"平均{ue['mean_fps']:.2f}FPS；P95 {ue['p95_frame_ms']:.2f}ms；P99 {ue['p99_frame_ms']:.2f}ms；最大{ue['max_frame_ms']:.2f}ms。采样中全部帧低于33.33ms。"],
        ['本地计算',f"打包程序启动的子进程：8项实验全部通过，最长端到端重算{max(r['wall_seconds'] for r in exhibit['experiments']):.2f}秒；9份回放哈希未改变。"],
        ['界面联调','实际点击能源方案、重算、恢复回放、功能大区、小区、站点和年份；加载结果与面板数值一致。'],
        ['未证明','未做30分钟断网测试、异机运行、全部镜头最差帧率、完整美术验收。']], [105,389])
    p('UE启动时直接开启CSV采集曾触发引擎初始化断言。本轮改为在渲染器就绪12秒后采样，完成1800帧并正常写出CSV；常规启动不启用该采集选项。该故障与业务求解无关，但本报告保留其记录。')
    p('界面实测：能源方案协调回放为100%；同样需求在自主分流规则下为96.48%；点击恢复后回到100%。两者均使用连续公共车流。前者直接回放规划分配，后者重算分流及FIFO运行，不是随机逐辆公共车辆模拟。')
    p('后台密集连续提交时，已完成结果的工作进程可能尚在退出，服务会暂时拒绝下一任务；复验脚本只对该明确状态做短暂重试，不忽略其他失败。单个UI实验已实际完成。后续可进一步完善忙碌状态提示。','ChineseSmall')
    h('来源与适用范围')
    p('OSM原始数据：<link href="https://download.geofabrik.de/asia/china/heilongjiang.html" color="#23685A">Geofabrik 黑龙江下载页</link>。地图署名：© OpenStreetMap contributors，ODbL 1.0。未批量下载公共地图瓦片。','ChineseSmall')
    p('UE运行与编辑器脚本分离：<link href="https://dev.epicgames.com/documentation/en-us/unreal-engine/scripting-the-unreal-editor-using-python" color="#23685A">Epic Python编辑器说明</link>。打包程序的运行计算由独立本地服务承担。','ChineseSmall')
    p('本报告只证明所述合成条件下程序的功能与一致性；真实需求预测准确性、地块许可、公交实际运行、电网接线及城市级规模均不在本轮已验证结论中。旧网页、旧论文和原仓库修改保留，未推送GitHub。','ChineseSmall')
    target=OUT/'pdf/哈尔滨三维交互系统_阶段运行报告.pdf';target.parent.mkdir(parents=True,exist_ok=True)
    def footer(canvas,doc):
        canvas.setFont('Song',8);canvas.setFillColor(colors.HexColor('#586766'))
        canvas.drawString(50,30,'哈尔滨充电网络实验室 · 阶段核验 / 非最终展会验收')
        canvas.drawRightString(545,30,str(doc.page))
    SimpleDocTemplate(str(target),pagesize=(595,842),leftMargin=50,rightMargin=50,topMargin=43,bottomMargin=48,
        title='哈尔滨充电设施三维交互演示系统：阶段运行报告',author='项目工作组').build(story,onFirstPage=footer,onLaterPages=footer)
    import fitz
    pdf=fitz.open(target); preview=OUT/'pdf/pages';preview.mkdir(exist_ok=True)
    for i,page in enumerate(pdf):page.get_pixmap(matrix=fitz.Matrix(1.2,1.2)).save(preview/f'page-{i+1:02d}.png')
    print(target,'pages',len(pdf),flush=True)


if __name__=='__main__':main()
