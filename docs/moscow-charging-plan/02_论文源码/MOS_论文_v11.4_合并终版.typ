#set document(title: "供需耦合与模型驱动的超大城市公共充电基础设施战略规划及实践应用", author: ("黄迤川", "陈宗彝", "范滕"), date: datetime(year: 2026, month: 10, day: 12))
#let running-header = context {
  let current = query(heading.where(level: 1)).filter(h => h.location().page() <= here().page())
  let label = if current.len() > 0 {
    let h = current.last()
    if h.numbering == none { h.body } else {
      let n = counter(heading).at(h.location()).first()
      [第 #n 章　#h.body]
    }
  } else { [] }
  set text(font: ((name: "Times New Roman", covers: "latin-in-cjk"), "SimSun"), size: 9pt, fill: black)
  set par(first-line-indent: 0pt, leading: 0pt, spacing: 0pt)
  block(width: 100%)[
    #grid(columns: (1fr, 2.6fr), align: (left, right), [北京交通大学竞赛论文], label)
    #v(2.2pt)
    #line(length: 100%, stroke: 0.6pt)
  ]
}
#let running-footer = context align(center, text(font: "Times New Roman", size: 9pt)[#counter(page).display()])
#set page(paper: "a4", margin: (top: 30mm, bottom: 27mm, left: 27mm, right: 25mm), header-ascent: 8mm, footer-descent: 12mm, header: none, footer: none, numbering: none)
// v9.2: Song 12 pt; 23.4 pt body baselines match Word SimSun 1.5 line spacing (approximately 23.33 pt).
#let body-fonts = ((name: "Times New Roman", covers: "latin-in-cjk"), "SimSun")
#let heading-fonts = ((name: "Times New Roman", covers: "latin-in-cjk"), "SimHei")
#set text(font: body-fonts, size: 12pt, weight: "regular", lang: "zh", region: "CN", top-edge: 0.88em, bottom-edge: -0.12em)
#set par(justify: true, first-line-indent: (amount: 2em, all: true), leading: 0.95em, spacing: 0.95em)
#set heading(numbering: "1.1", outlined: true)
// SimHei provides one regular face. Stroke only CJK heading glyphs to make
// the requested bold blackface, while Latin and digits use native TNR Bold.
#let heading-text(size, body) = {
  set text(font: heading-fonts, size: size, weight: "bold")
  show regex("[\\p{Han}\\u{3000}-\\u{303f}\\u{ff00}-\\u{ffef}]+"): it => text(stroke: 0.015em + black, it)
  body
}
#show heading.where(level: 1): it => {
  set par(first-line-indent: 0pt, leading: 0.5em, spacing: 0pt)
  let title = if it.numbering == none { it.body } else {
    let n = context counter(heading).display("1")
    [第 #n 章　#it.body]
  }
  block(width: 100%, above: 9pt, below: 18pt, align(center, heading-text(16pt, title)))
}
#show heading.where(level: 2): it => block(above: 0.8em, below: 0.5em, heading-text(15pt, it))
#show heading.where(level: 3): it => block(above: 0.7em, below: 0.4em, heading-text(14pt, it))
#show strong: it => {
  set text(weight: "bold")
  show regex("[\\p{Han}\\u{3000}-\\u{303f}\\u{ff00}-\\u{ffef}]+"): part => text(stroke: 0.015em + black, part)
  it.body
}
#set math.equation(numbering: n => text(font: "Times New Roman", numbering("(1)", n)))
#show math.equation: set text(font: "Cambria Math")
#set figure(gap: 0.6em)
#let chapter-image-number = n => context {
  let chapter = counter(heading).get().first()
  let chapter-images = query(figure.where(kind: image)).filter(f => counter(heading).at(f.location()).first() == chapter)
  let first-number = counter(figure.where(kind: image)).at(chapter-images.first().location()).first()
  [#(chapter)-#(n - first-number + 1)]
}
#show figure.where(kind: image): set figure(numbering: chapter-image-number)
#show figure.caption: set text(font: body-fonts, size: 12pt)
#show figure.where(kind: table): set figure.caption(position: top)
#show figure.where(kind: table): set block(breakable: false)
#show link: set text(fill: black)
#let tbl(cols, ..cells) = { set text(font: body-fonts, size: 12pt); set par(first-line-indent: 0pt, leading: 0.95em, spacing: 0.95em); table(columns: cols, inset: (x: 4pt, y: 5.7pt), stroke: none, table.hline(stroke: 0.7pt), ..cells.pos()) }
#let th(..cells) = table.header(..cells.pos(), table.hline(stroke: 0.4pt))
#let note(body) = block(above: 0.35em, below: 0.5em, text(font: body-fonts, size: 12pt, body))

#align(center)[
#v(0mm)
#image("tmp/paper_figures_v9_2/bjtu_logo.png", width: 35mm)
#v(12mm)
#heading-text(16pt)[供需耦合与模型驱动的]
#v(1.2mm)
#heading-text(16pt)[超大城市公共充电基础设施]
#v(1.2mm)
#heading-text(16pt)[战略规划及实践应用]
#v(10mm)
#heading-text(15pt)[——以莫斯科为例]
#v(12mm)
#text(size: 12pt)[指导教师　王艳辉]
#v(4mm)
#text(size: 12pt)[完成人　黄迤川　陈宗彝　范滕]
#v(24mm)
#text(size: 16pt)[北京交通大学]
#v(1fr)
#text(size: 16pt)[2026 年 10 月]
#v(5mm)
]
#pagebreak()
#set page(numbering: "i", header: running-header, footer: running-footer)
#counter(page).update(1)
#heading(numbering: none, outlined: false)[摘　要]

超大城市公共充电站的规模与布局长期依赖经验选址，容易同时出现部分站点利用率不足与部分站点排队。其根源在于车辆增长、逐时补能、空间可达和配电建设存在三类尺度错配：出行需求按日内时段波动，而变电站扩容与公共充电站建设以年为周期；私家车、出租车、公交车、市政车辆和企业运输车辆的补能地点、受电功率与服务时限不同；直线距离形成的空间邻近也不等于道路网络中的实际可达。现有研究多针对单一车辆类别或单一时间断面，难以在同一框架内贯通分类保有量、充电请求、连通分区、站址设备和上游配电约束。

针对上述问题，本文构建"分类统计—保有量预测—空间需求—选址定容—综合评价"五层模型链，按照"规模—需求—空间—配置—评价"逐级传递数据。模型不以车辆总量直接代替充电请求，而是由分类车辆活动和任务生成时空需求，再将道路可达、候选场地、整机共享功率、公共充电枪并发、配电容量与现金流纳入统一决策和评价接口。主要研究成果如下。

（1）针对多类型车辆统计与预测口径不一致的问题，提出按用途和动力类型联合分类、并分离全动力规模与电动化份额的预测方法。私家车采用参数化 Logistic/Gompertz 扩散候选模型，出租车采用新增—退出递推，公交车采用车辆任务串覆盖，市政与企业运输车辆采用作业量或运量与有效产能关系，形成分年分类规模情景和可校准参数接口。

（2）针对车辆数量不能直接转换为补能负荷的问题，提出沿活动链和运营任务逐时递推车载电量的需求生成方法。模型依据后续任务、最低储备和 SOC 上限生成包含到达电量、目标电量及截止窗口的请求，并通过渠道守恒和唯一事件去重形成分类时空需求。莫斯科条件算例中，私家车与出租车公共直流日需求分别为 41.369 MWh/d 和 50.211 MWh/d。

（3）针对空间需求的属性差异与连通要求，提出加权聚类与邻接图虚拟流约束相结合的连通分区方法。模型综合车辆密度、唯一路径活动、补能强度与驻留特征，以面积和负荷规模约束组织服务分区，同时保留区内微观请求；在基期峰时筛查口径下，私家车与出租车分别需要 30 个和 42 个六枪分类能力池。能力池是分类容量单元，不等同于物理公共充电站。

（4）针对公共充电站选址、定容与运行可行性相互耦合的问题，提出联合决定站址、整机、公共充电枪、扩容和投运期的混合整数模型。模型预先生成满足接口、服务窗口和受电功率条件的完整充电模式，并联立分类服务率、共享功率、公交发车、作业储备及配电约束。设备算例表明，两辆出租车共用一台 150 kW 双枪整机时，单次占位由独占条件下的 24.711 min 延长至 37.737 min，超过给定的 30 min 服务窗口，说明增加公共充电枪不等于增加整机功率；50 辆公交在给定夜间任务下至少需要 10 个兼容公共充电枪。

（5）针对欧氏距离不能反映单向道路、跨河绕行和出入口限制的问题，基于 OpenStreetMap 机动车道构建含 800,658 个节点、1,569,049 条有向边的道路图，计算 2,503 个规划网格至 3,305 个候选场地的静态道路网络推算路时矩阵，并采用 Rosseti 的 610 条有效容量记录建立规划级聚合电网约束。矩阵包含 3,693,824 个有限 OD，可达率为 44.6523%，有限路时中位数为 20.3217 min。18 min 主情景第一阶段的最高容量服务率为 98.19752%，求解状态为 Optimal；第二阶段在允许 0.01 个百分点服务容差后得到 199 个候选站、347 台 150 kW 双枪整机、694 个公共充电枪口和 2,082 MRUB 设备情景投资的当前最好可行解，实际容量服务率为 98.18752%，成本 gap 为 1.7291%。两套独立实现所得站数、整机数和投资完全一致，服务率仅因两阶段容差口径相差 0.010 个百分点。

（6）针对服务性能和经济性需采用一致口径评价的问题，建立事件状态、SOC、共享功率、解析排队与现金流相结合的评价方法。对同质稳态服务池在泊松到达、指数服务且共享功率不绑定的条件下采用 M/M/c—Erlang C 近似进行初步定容与等待评价；在给定邻站分流条件下，加权等待由 11.513 min 降至 2.609 min；450 kW 单元在 10% 能量利用率及既定价格、成本假设下，简单回收期为 5.058 年，8% 折现回收期为 6.745 年。简单回收期由累计未折现现金流计算，折现回收期由按 8% 折现的累计现金流计算，并以净现值评价分析期收益，属于独立的条件经济算例，不以城市级模型的 2,082 MRUB 设备情景投资为输入。

总体而言，本文给出了可交付的规划成果：一份覆盖莫斯科市域的公共充电站部署地图（199 个候选站、347 台 150 kW 双枪整机、694 个公共充电枪口、2,082 MRUB 设备情景投资），附每个站点的整机规模、服务网格数与上游变电站接入状态（绿色余量充足 152 站、黄色余量受限 47 站），可直接用于现场踏勘、接电申请与分期建设排序。道路网络实证把欧氏距离代理替换为可复算的道路拓扑与等级速度约束：在本研究构造的传统总量经验基准下，承接相同实际日需求的聚合必要下界为 334 台；本文 347 台的当前可行配置进一步给出站址、逐站设备与道路及聚合电网约束下的分配。逐枪独立计时反例表明，忽略共享整机上限可把同一双车工况的占位由 37.737 min 低估为 24.711 min。与既有欧氏 3 km 方案相比，两个不同可达范围、不同实际服务率及求解间隙的可行解之间，设备情景投资相差 480 MRUB（18.7%）；该数值为描述性差额，不构成同等服务约束下的算法节省证明。规划部门可据此识别当前参数下的设备配置、局部需求缺口与接入核查重点，再结合统一服务标准评估建设次序及预算。上述路时由道路拓扑和等级速度推算，站点与投资属规划级方案，正式实施前仍需实测流量标定、馈线潮流校核与逐站工程审查。配额敏感性分析进一步表明，容量承接率对单台日承接配额几乎不敏感，而设备投资相差可达 2.87 倍，且低投入方案在 116 个站点中有 76 个峰值等待超过 10 min，说明规划审查必须同时覆盖配额定义与运行服务水平。

#par(first-line-indent: 0pt)[*关键词：* 公共充电站；选址定容；道路网络推算路时；混合整数线性规划；变电站容量约束；投资回收期；车辆电动化预测]
#pagebreak()
#heading(numbering: none, outlined: false)[ABSTRACT]
#block[
#set text(lang: "en", font: body-fonts, size: 12pt)
#set par(first-line-indent: (amount: 2em, all: true), leading: 0.95em, spacing: 0.95em)

The scale and spatial layout of public charging stations in megacities have long depended on experience-based siting, often resulting in underutilisation at some stations and queues at others. This outcome reflects three scale mismatches among vehicle growth, hourly charging demand, spatial accessibility and distribution-system development: travel demand varies within a day, whereas substation expansion and station construction follow annual cycles; private cars, taxis, buses, municipal vehicles and corporate freight vehicles differ in charging location, accepted power and service deadline; and proximity in straight-line distance does not necessarily imply accessibility through the road network. Existing studies commonly address a single vehicle category or time slice and therefore have difficulty linking classified vehicle stocks, charging requests, contiguous zoning, station equipment and upstream distribution constraints in one framework.

To address these issues, this study develops a five-layer model chain covering classification and statistics, vehicle-stock forecasting, spatial demand, siting and sizing, and integrated evaluation. Information is passed progressively through stock, demand, space, configuration and evaluation. Rather than treating aggregate vehicle stock as charging demand, the framework generates spatio-temporal requests from class-specific activities and duties, and then integrates road accessibility, candidate sites, shared charger power, concurrent public charging points, distribution capacity and cash flow within consistent decision and evaluation interfaces. The main findings are as follows.

(1) To reconcile inconsistent statistical bases for multi-category vehicle forecasting, vehicles are jointly classified by use and powertrain, while total stock and electrification share are modelled separately. Parameterised Logistic/Gompertz diffusion candidates are used for private cars, stock-flow recursion for taxis, duty-chain coverage for buses, and workload- or freight-to-effective-capacity relationships for municipal and corporate fleets. The result is a set of annual class-specific scenarios with calibratable parameter interfaces.

(2) To avoid deriving charging demand directly from vehicle counts, onboard energy is recursively updated along activity chains and operational duties. Requests with arrival energy, target energy and deadlines are generated subject to subsequent duties, minimum reserve and SOC limits, and are then processed through channel conservation and unique-event deduplication. Under the Moscow conditional case, public DC demand from private cars and taxis is 41.369 and 50.211 MWh/day, respectively.

(3) To reconcile spatial heterogeneity with contiguity, a zoning method combining weighted clustering with an adjacency-graph virtual-flow contiguity constraint is developed. Vehicle density, unique-path activity, charging intensity and dwell features are integrated with area and load-scale bounds while micro-level requests are retained. Under the base-year peak screening basis, private cars and taxis require 30 and 42 class-specific six-point capacity pools, respectively. These pools are capacity-screening units rather than physical public charging stations.

(4) To couple siting, sizing and operational feasibility, a mixed-integer model jointly determines sites, chargers, public charging points, expansion and commissioning periods. Complete charging modes satisfying connector, service-window and accepted-power conditions are generated in advance, and class-specific service rates, shared power, bus departure requirements, operational reserves and distribution constraints are imposed jointly. A deterministic equipment case shows that when two taxis share one 150 kW dual-point charger, occupancy per session increases from 24.711 min under exclusive use to 37.737 min, exceeding the specified 30-min service window. Thus, adding public charging points is not equivalent to adding charger power. Fifty buses on the specified overnight duty require at least ten compatible public charging points.

(5) To replace Euclidean accessibility that cannot represent one-way streets, river crossings or access restrictions, an OpenStreetMap motor-vehicle graph with 800,658 nodes and 1,569,049 directed edges is used to calculate a static road-network travel-time matrix from 2,503 planning grids to 3,305 candidate sites. Planning-level aggregate grid constraints use 610 valid Rosseti capacity records. The matrix contains 3,693,824 finite OD pairs, with a reachability rate of 44.6523% and a median finite travel time of 20.3217 min. In the 18-min main scenario, Stage 1 attains a maximum capacity service rate of 98.19752% with an Optimal status. Allowing a 0.01-percentage-point service tolerance, the Stage-2 incumbent contains 199 candidate stations, 347 150 kW dual-point chargers, 694 public charging points and a scenario equipment investment of MRUB 2,082; its realised capacity service rate is 98.18752%, with a cost gap of 1.7291%. Two independent implementations produce identical station, charger and investment totals; their reported service rates differ by only 0.010 percentage points because of the two-stage tolerance convention.

(6) To evaluate service performance and economics consistently, event states, SOC, shared power, analytic queuing and cash flow are combined. Homogeneous stationary service pools under Poisson arrivals, exponential service and non-binding shared power are sized and assessed through an M/M/c-Erlang C approximation. Under a specified inter-station diversion case, weighted waiting time falls from 11.513 min to 2.609 min. For a 450 kW unit at 10% energy utilisation and under the stated price and cost assumptions, the simple payback period is 5.058 years and the payback period discounted at 8% is 6.745 years. Simple payback is calculated from cumulative undiscounted cash flows, and discounted payback from cumulative cash flows discounted at 8%; net present value evaluates returns over the analysis horizon. This separate conditional economic case does not use the MRUB 2,082 city-scale equipment scenario as its investment input.

Overall, the planning output provides station locations, equipment scales and upstream grid status for subsequent surveys. For the same realised daily service quantity and stipulated unit capacity, aggregate sizing gives a necessary bound of 334 chargers; the 347-charger incumbent additionally supplies constrained locations and allocations. The 13-charger gap is not a proven unavoidable spatial premium. A quota-sensitivity analysis further shows that the demand-acceptance rate is nearly insensitive to the per-unit daily quota while equipment investment differs by a factor of 2.87, and that the lower-investment option leaves 76 of 116 stations above a 10-minute peak wait; planning review must therefore cover both the quota definition and the operational service level. Independent-port timing understates the stated shared-cabinet occupancy from 37.737 to 24.711 min. The MRUB 480 (18.7%) Euclidean-road difference is descriptive because accessibility, service rates and solver gaps differ. Traffic calibration, feeder power-flow checks and site engineering remain necessary before implementation.
]
#par(first-line-indent: 0pt)[*Keywords:* public charging station; siting and sizing; road-network travel-time estimation; mixed-integer linear programming; substation capacity constraint; payback period; vehicle electrification forecasting]

#pagebreak()
#heading(numbering: none)[符号与缩略语]
下表列出全文主要符号。电量采用 kWh，功率采用 kW，视在功率采用 kVA，时间采用 h；运营时刻表中的分钟在计算时转换为小时。代表日权重的单位为日/年。索引在无歧义时省略。
#figure(kind: table, caption: [集合与主要输入参数])[#tbl((1.2fr, 3.7fr, 1.0fr),
th([符号], [含义], [单位]),
[$i in I$], [交通需求单元，可为交通小区或网格], [无量纲],
[$a in A$], [规划汇总分区，与电网分区独立], [无量纲],
[$j in J$], [既有站、可扩建站及候选新址], [无量纲],
[$k in K$], [充电设备类型，含整机、接口和并充参数], [无量纲],
[$g in G$], [私家车 P、出租 T、市政 M、企业 C、公交 B], [无量纲],
[$v in V, u in U$], [具体车辆 v；电池、车身及接口子类型 u], [无量纲],
[$t,d,h,omega$], [规划年、代表日、日内时段及发展情景], [无量纲],
[$q in Q_g$], [按类别分别生成的请求或同属性请求批次], [无量纲],
[$alpha in cal(P)_q$], [请求 q 的完整可行充电模式], [无量纲],
[$b,s$], [配电馈线和上级变电站索引], [无量纲],
[$N_(g t omega)$], [分类电动汽车保有量，按用途互斥登记], [辆],
[$l_g, epsilon_g, a_g$], [日里程、行驶电耗、每车日辅助耗电], [km/d 等],
[$phi_g$], [该类别由指定公共或基地渠道承担的能量比例], [0 至 1],
[$E_q,B_v$], [单次请求交付电量、车辆可用电池容量], [kWh],
[$tau_(i j h), overline(tau)_g$], [分时路网行驶时间和分类最大绕行时间], [h],
[$w_d,p_omega$], [代表日年化权重、情景概率], [日/年；1],
[$P_k,C_k,c_k$], [整机总输出功率、接口数、最大并充车辆数], [kW；个],
[$eta_k, eta_v, "pf"_j$], [设备效率、车辆净储能效率、接入点功率因数], [0 至 1],
[$overline(S)_j,overline(S)_b,overline(S)_s$], [接入点、馈线和变电站视在容量限额], [kVA],
[$r,L_k$], [折现率、设备或接电工程建设工期], [1；年],
table.hline(stroke: 0.7pt))]
#figure(kind: table, caption: [主要决策变量与缩略语])[#tbl((1.2fr, 4.7fr),
th([符号], [含义]),
[$y_(j t)$], [新站 j 在 t 年开工的二元变量],
[$m_(j k t),n_(j k t)$], [已投运设备整机数 m 与已安装可用物理公共充电枪数 n，整数；同时受电车辆数另受整机最大并充数与共享功率限制],
[$z_(c t)$], [扩容工程 c 的开工二元变量],
[$xi_(j ell t omega)$], [预编号物理整机 $ell$ 已投运的二元变量],
[$K_j^E,K_j^P$], [已投运储能能量和功率容量，分别为 kWh 与 kW],
[$x_(q alpha),u_q$], [采用充电模式 $alpha$ 的请求量、未满足请求量],
[$P_(j h)^"imp",P_(j h)^"ch",P_(j h)^"dis"$], [电网购入功率、储能充电功率及放电功率],
[$H_(j h),e_(v h)$], [储能电量和车载电池电量],
[$F_(a a')^N,F_(a a')^E$], [跨区年服务会话量与交付电量，分别为次/年和 kWh/年],
[BEV / PHEV], [纯电动车 / 插电混合动力车；\ 普通混合动力 HEV 不生成外接充电需求],
[SOC / ESS], [荷电状态 / 储能系统],
[EVCS], [公共充电站（充电设施）],
[GB/T / CCS / CHAdeMO], [车辆充电接口；兼容性由具体车型与设备确定],
table.hline(stroke: 0.7pt))]

#figure(kind: table, caption: [分区、分类服务与独立经济评价的补充符号])[#tbl((1.2fr,4.7fr),
th([符号], [含义与单位]),
[$A_i,N_(i g),f_(i g)$], [单元面积 km²、分类车辆存量 辆、去重行程流量 次/h],
[$u_(i a),r_(j a),theta_ell$], [分区归属、中心选择二元指示及规范化特征权重],
[$Q_g,lambda_(g j h)$], [分类请求集合及站点到达率，辆/h],
[$S_(q alpha),underline(S)_g$], [模式满意度和分类最低阈值，0 至 1],
[$r_(p h)^T,I_(p h)$], [出租预约保留与公共充电枪可用二元指示],
[$A_j^"site",Delta m_(j k)$], [完整站地面积 m²、新增采购整机 台],
[$m_j^"margin","CF","NPV"$], [贡献毛利 货币单位/kWh、现金流与净现值 货币单位],
table.hline(stroke: 0.7pt))]

#pagebreak()
#block[
#set text(font: body-fonts, size: 12pt)
#set par(first-line-indent: 0pt, leading: 0.95em, spacing: 0pt)
#heading(numbering: none, outlined: false)[目　录]
#outline(title: none, depth: 3)
]
#pagebreak()
#set page(numbering: "1")
#counter(page).update(1)
= 绪论
== 研究背景与问题界定
城市充电基础设施的规模与布局受到车辆电动化、出行活动、停驻机会和配电能力共同影响。保有量相近的地区可能因出行里程、住宅充电条件或运营班次不同而具有不同的公共充电需求；需求总量相同的站点也可能因到达集中度、车辆接收功率与离场时限不同而需要不同的设备配置。因此，设施规划必须建立从车辆数量到时空请求，再到站址、公共充电枪（充电端口）和逐时电力负荷的完整转换关系。

本研究以超大城市多类型车辆为对象，分别考虑私家车、出租车、公交车、市政车辆与企业运输车辆。私家车主要依托住宅、工作地和商业目的地停驻，公共网络需求与家庭充电可获得性相关；出租车的高里程和收入时间成本使快充、等待与绕行更加敏感；公交车依据线路时刻和逐车任务运行；市政车辆须保留作业及应急能量；企业运输按配送、载荷、装卸和跨域路径组织。设施共享仅表示物理端口、场地或上游电源共享，不能消除上述需求差异。

规划的直接输出是分期站址、每站整机和公共充电枪数量、已投运功率、接入与扩容工程，以及相应的分类服务和财务指标。交通特征分区用于组织需求和降低求解规模；馈线和变电站分组则遵循电网拓扑。二者通过站点映射耦合，不能相互替代。储能能够改变供电时序，却不能弥补持续的日能量缺口；本地发电的贡献也必须受可用面积、出力和并网条件约束。

== 主要挑战与研究任务
研究首先解决统计口径不一致的问题。车辆登记总量、运营车队规模、采购交付量、道路断面计数和乘客出行次数具有不同含义，不能直接相加。第二项任务是分别预测各用途车辆规模和电动化程度，防止用统一增长率掩盖运营更新和政策约束。第三项任务是将运行、耗能、驻留和补能触发机制转换为分类时空需求，并在空间连通条件下形成规划分区。

在此基础上，选址配置模型必须同时满足可达性、接口兼容、车辆尺寸、分类等待或任务截止、共享整机功率和上游配电约束。公交发车与应急任务为硬约束，不能以一般未服务罚款放松。最后，通过事件状态与现金流评价检验服务可行性和投资承受能力，并将不可行原因反馈至站址、设备、时序或接入方案。以上任务分别由第 2—6 章建模，而城市观测和数值应用统一置于第 7 章。

== 文献综述与模型定位

=== 相关研究与模型定位
相关研究形成了需求预测、设施选址、运营调度和经济评价的不同路径。国家尺度需求研究将车辆电动化规模与充电渠道连接，适于估计基础设施总量，但城市站级配置仍需活动和驻留数据。[2] 基于真实充电会话的数据驱动研究强调到达规律、服务时长及预测误差，而车队规划研究将运营能力与充电资源共同设计。[3,4] 选址综述表明，覆盖型、流量型和需求分配型模型对需求的表示不同；静态选址、动态扩建和不确定性处理应依据研究问题选择，不能以热点排序替代全部规划约束。[15]

空间区域化研究提供了属性差异与连通性的联合表达，适合组织具有不同活动结构的基本单元。[30,31] 然而，属性聚类结果不自动保证真实道路可达、站点供电或车辆任务可行。因此，本研究将分类预测与需求生成、连通分区、分类型选址配置及精细化评价分为独立模型模块，以统一的车辆、请求、设备和现金流接口串联。通用章节给出参数定义与数学关系，应用章节再代入具体城市资料，保持模型可移植性与证据边界。

=== 既有研究不足

（1）分类与时间维度不足：现有空间优化与选址研究多围绕单一用户类别或单一时间断面展开，难以同时表达私家车、出租车、公交车、市政车辆和企业运输车辆在驻留、时效与任务约束上的差异，也难以反映需求和资产的分年变化；本文以用途—动力联合分类为起点，由第 2、3 章形成互斥基数和多年分类情景，再由第 4、5 章传递到分期选址定容。

（2）纯 GIS 打分的约束表达不足：GIS 多因素打分和热点图能够辅助展示空间差异，但通常不能刻画动态需求、真实变电站容量和长期城市发展情景，属性聚类结果也不自动保证道路可达、站点供电或车辆任务可行；本文在第 4 章将需求生成与连通分区分开，在第 5 章再以具体候选站映射场地、时窗和配电约束。

（3）人工经验选址的系统性不足：现有人工经验选址多依据商业中心、交通走廊或既有停车场等直观热点，面对车辆增长、交通活动、任务时刻、设备兼容、储能与上游容量等大量相互关联变量时，难以保持全链路一致；本文以第 2—6 章的统一车辆、请求、设备、电力和现金流接口组织计算，并对不可行原因逐层回代。

（4）公交模型的城市尺度扩展不足：既有电动公交充电优化多针对单条线路，分别求得的配置难以直接扩展到城市群尺度，线路叠加后还可能出现公共场站端口冲突和共享馈线过载；本文在第 3、4 章以车辆任务串形成需求，在第 5 章联合处理多线路场站、逐车 SOC、硬发车窗口和上游容量，但实际扩展仍以取得完整车辆任务串为前提。

（5）国际经验的本地适配不足：国际经验受城市密度、电网结构、监管制度和出行模式影响，不能直接移植到俄罗斯并作为站址或设备配置依据；本文将第 2—6 章写成可替换参数的通用模型，在第 7 章分别代入莫斯科官方统计、设备规格和明确研究假设，并保留条件算例的证据边界。

（6）经济性与电网约束割裂：既有研究常把投资回收期与站址供电可行性分开评价，可能使经济上看似可取的方案违反共享整机功率、接入余量或车辆任务边界；本文在第 5 章先完成服务与物理校核，第 6 章再用同一资产、交付、购电和付款轨迹计算净现值与回收期，经济指标不替代电网安全及公交、应急硬约束。

== 研究内容与模型衔接
研究围绕五个核心环节展开。第 2 章建立车辆用途与动力联合分类，统一研究边界和统计口径，输出互斥基期规模。第 3 章分别构建私家车增长、出租运营规模与电动化、公交运力更新，以及市政和企业任务驱动的保有量预测模型。第 4 章分析各类运行与耗能特征，生成补能请求，建立交通流转换、空间需求与连通分区模型。

第 5 章以分类请求为输入，先筛选候选场地，再联合决定站址、投运年、整机、公共充电枪与逐时功率；私家车、出租车和各专用车队保留各自约束。第 6 章给出事件充电性能、邻站分流和全生命周期现金流评价，并组织求解与一致性校核。第 7 章依照同一链路开展城市应用，将原始统计、设备规格、分区计算、分类能力筛查和经济结果分别归入对应栏目。前一环节的输出是后一环节的输入，不能以总车数直接跳过请求生成与容量校核。

技术路线如图 @roadmap 所示。站级性能不满足分类标准时，返回设备与功率配置；全部候选无法满足运行窗口或电力边界时，报告不可行任务和所需资源，再调整候选场地或工程安排。经济指标用于评价已通过服务与物理校核的方案，不替代公交准点、应急保障或电网安全约束。

=== 技术路线与模型衔接

本文按“规模—需求—空间—配置—评价”五层推进。首先统一用途与动力统计口径并预测分类车辆规模，因为只有明确各类车辆数量及其情景边界，才能结合运行、驻留、电耗和补能渠道生成不重复的时空请求；随后以请求和活动特征形成连通分区，为候选站组织需求，但不以分区替代真实可达性和供电审查。在此基础上，配置层联合决定站址、整机、公共充电枪、投运年份和接入工程，评价层再使用同一资产、交付、购电与付款轨迹检验服务和经济性。前一环节的输出即为后一环节的输入，任何参数调整均沿同一接口重算。若站级性能不满足分类标准，则返回设备与功率配置；若全部候选均不能满足运行窗口或电力边界，则报告不可行任务及所需资源，并返回候选场地或工程安排环节调整。

#figure(image("tmp/paper_figures_v11/technical_roadmap.svg", width: 100%), caption: [研究技术路线图\ Fig. 1-1 Research technology roadmap]) <roadmap>

#pagebreak()

== 研究范围与证据分层

本文建立通用模型与计算接口，并给出可复算的条件算例；事件模型规定到达、排队、充电、共享功率调整与离场的状态关系，数值结果来自确定性守恒计算、解析排队与现金流计算。

数据按官方观测、厂家技术规格与研究假设三层记录：官方登记与运营数据用于确认规模和事实，技术规格用于限定设备能力，缺失的用途份额、到达规律、配电余量、报价与价格以明确情景输入。条件分析用于检验数学链路与识别瓶颈。第 8 章给出 45 项数据、参数、模型输出与验证证据的逐项登记。

#pagebreak()

= 城市车辆分类与统计口径分析
== 车辆分类与统计边界
=== 车辆用途与动力类型的联合分类
统计分析首先建立车辆用途和动力类型的联合分类。私家车、出租车、市政车辆、企业运输车辆与公交车辆在计数上互斥；共享汽车属于企业运营乘用子类，不重复计入私家车。企业轻型乘用与货运子类分别计算能耗。BEV 和 PHEV 分开建模，PHEV 仅对可外接充电且由电池承担的运行电量生成请求；普通 HEV 的数量不进入外接充电需求。
#figure(kind: table, caption: [车辆分类及对应的运行资料需求])[#tbl((0.8fr, 1.8fr, 1.9fr, 2.0fr),
th([类别], [主要需求发生地], [时段与技术特点], [关键约束]),
[私家车], [住宅、工作地、商业目的地], [驻留时间长；家庭补能可替代], [家庭充电比例、步行及车行可达性、离场 SOC],
[出租], [订单热点、交班点、机场与车队基地], [高里程；补能中断收入], [快充有效功率、等待尾概率、绕行和收入时间成本],
[市政], [作业片区、场库、应急任务节点], [固定作业与临时任务并存], [任务起始电量、车辆尺寸、应急储备],
[企业], [仓库、园区、装卸地、配送走廊], [预约、装卸驻留、运营权限], [车型接口、驻留窗口、仓库容量、配送截止时间],
[公交], [场站、线路终点、转场位置], [确定发车时刻；专用受电设备], [车辆 block、发车电量、折返及多线共享设备],
table.hline(stroke: 0.7pt))]

=== 登记、运营与跨域车辆的统计边界
登记统计回答车辆在何地、以何种动力和用途登记；运营统计回答指定日期实际可服务的车队规模；采购交付统计回答一定期间发生的设备流入。三者的统计对象、时间和净增含义不同。对同一车辆，应以匿名唯一标识、用途优先规则和基期日期消除交叉记录；无法获得逐车标识时，保留已核实的交集或上下界，不将未知交集默认为零。

设车辆集合为 $V$，用途归属指示为 $a_(v g)$，动力归属指示为 $b_(v z)$，其中 $g in {P,T,B,M,C}$，$z$ 为 BEV、PHEV 或不可外接充电类别，则
$ sum_g a_(v g)=1, quad sum_z b_(v z)=1, quad N_(g z 0)=sum_(v in V)a_(v g)b_(v z). $ <v11-category-count>
模型以用途—动力联合表作为基期输入。共享乘用车计入企业运营子类，营运出租车不重复计入私家车；本地登记货车与外来过境货运车次分开。动力仅为一般“混合动力”的记录，若不能确认可外接充电性质，不直接加入 PHEV 需求。

跨域车辆仅在实际进入研究网络并产生补能事件时形成流量需求。车辆登记地在城外不意味着每一次入口记录都是新增车辆，反之，本地车辆出城后返回也不应重复计入本地保有量。区分登记存量、唯一路径车次和补能会话，是后续守恒的基础。

== 统计口径校核与基期数据接口
=== 统计口径转换与数据一致性校核
对不同资料定义的统计单元 $k$，采用已核验的口径转换权重 $H_(g z,k)$，将原始观测 $n_k$ 转换到目标用途—动力类别：
$ N_(g z 0)=sum_k H_(g z,k)n_k, quad H_(g z,k)>=0, quad sum_(g,z)H_(g z,k)<=1. $ <v11-stat-crosswalk>
权重来自逐车核对或公开分项定义；保留总和小于 1 的未分类部分。不能为使表格闭合而自行构造用途比例。若来源之间已经重叠，应先去重再转换，转换矩阵本身不消除重复观测。完整、互斥分类下还须满足
$ R^"stock"=abs(sum_(g,z)N_(g z 0)-N_0^"classified")=0. $ <v11-stock-check>
无完整交叉表时，记录 $N_(g z 0) in [underline(N)_(g z 0),overline(N)_(g z 0)]$。误差或区间随后进入预测情景，而非被误称为准确的用途登记结果。观测日期、发布日期和检索日期分别记录，跨年资料不合并为同一时点。

=== 基期规模表与预测模型的输入接口
本章输出每类全动力规模、电动化比例或电动车规模、车型子类、地理边界、统计日期、数据来源及缺失状态。第 3 章接收这些规模数据并预测车辆数量；第 4 章另接收里程、作业、驻留、电池和渠道资料生成用电需求。两组输入分别校核，不能用会话数倒推未经验证的登记车辆数量，也不能将未知值填为零。零表示已经确认的零数量，缺失表示需要补充资料或设置研究区间。

#pagebreak()

== 本章小结

本章建立了用途与动力类型联合分类，明确登记、运营、采购交付和跨域车辆的统计边界，并形成互斥、可校核且保留缺失状态的基期数据接口。该接口把各类全动力规模、电动化比例或电动汽车规模及其来源交给第 3 章预测，同时把里程、作业、驻留、电池和渠道资料另行交给第 4 章，避免由会话数反推登记存量。莫斯科应用在 §7.1.1 核对市域边界、车辆现状和资料日期，并在 §7.1.3 以明确假设形成分类规模情景，验证了统计口径与应用数据分层衔接的方法。

= 多类型车辆保有量分析与预测模型
// 第3章独立正文；由主稿插入一级章标题。仅通用模型，不含城市算例。

== 分类预测口径与共同台账关系
=== 全动力规模、电动化比例与预测输出
保有量预测只回答规划年度内“各用途、各车辆子类有多少辆”，不在本章计算道路车流、空间分布、耗电量或充电会话。设用途类别为 $g in {P,T,M,C,B}$，分别表示私家车、出租车、市政车辆、企业运输车辆与公交车；$u$ 为同一用途中的车辆子类。企业乘用、轻型配送与重型货运分别列项，市政按作业类型列项。全动力车辆数为 $V_(g u t omega)$，可外接充电的电动车数为 $N_(g u t omega)$，均以辆计；$t$ 为规划年，$omega$ 为共同发展情景。电动化渗透率记为 $pi_(g u t omega)^"EV"$，与后文的空间分配权重区别。统一关系为

$ N_(g u t omega)=V_(g u t omega)pi_(g u t omega)^"EV", quad 0<=pi_(g u t omega)^"EV"<=1. $ <stock>

纯电与插电混合动力分别保留：

$ pi^"EV"=pi^"BEV"+pi^"PHEV", quad N^"BEV"=V pi^"BEV", quad N^"PHEV"=V pi^"PHEV". $ <v11-stock-powertrain>

本式略去相同的用途、子类、年份与情景索引，且 $pi^"BEV"+pi^"PHEV"<=1$。普通混合动力与燃油车辆属于其余全动力存量，不生成外接充电需求。后文将 PHEV 的电池承担里程与电耗单列，不能将其全行程一律视为纯电运行。

各子类与用途总量按 $N_(g t omega)=sum_u N_(g u t omega)$、$V_(g t omega)=sum_u V_(g u t omega)$ 汇总。登记用途、营运用途与运营车队台账须先完成互斥归属；共享运营乘用车归入企业用途，不能同时归入私家车。用途未知的登记电动车应保留“用途未分配”标志或明确分配假设，不能从全市登记总量直接推断真实出租或私家车存量。车辆调入、调出和用途转换在来源类别与目标类别采用同一唯一车辆记录，避免跨类净增重复。

本章输出每一 $(g,u,t,omega)$ 的 $V$、$N^"BEV"$、$N^"PHEV"$、车辆子类占比及预测依据。连续预测值首先解释为规模期望；生成逐车任务前再统一整数化，并核对各子类之和、$N<=V$ 与新增退出台账。固定某类数量仅表示给定情景假设，不能解释为该类真实规模不再增长。

=== 运营电动车新增退出与用途转换
电动车更新在相同台账边界内表达。对出租、市政、企业与公交用途，可复用

$ N_(g,t+1,omega)=N_(g t omega)+A_(g t omega)^"EV"-R_(g t omega)^"EV", quad g in {T,M,C,B}. $ <fleet>

其中 $A^"EV"$、$R^"EV"$ 包含电动车的实际投运、退出及跨用途转入转出；分子类时在式中增加 $u$。采购合同数量是交付计划，必须按实际交付、验收投运及退出年份进入更新量。燃油车被一辆电动车替换时，全动力台账的新增与退出相抵，而电动车台账只增加实际新投运电动车，不能再将“替换量”重复加一次。

== 私家车规模与电动化扩散预测
=== 全动力规模增长关系
私家车预测将全动力规模变化与电动化扩散分开。设基期为 $t_0$，一步为一个规划年，$n=t-t_0$ 为经过的年度步数。有限规划期内可采用

$ V_(P u t omega)=V_(P u t_0)(1+gamma_(P u omega)^V)^n, quad gamma_(P u omega)^V>-1. $ <v11-private-total>

其中 $gamma^V$ 是无量纲的年度规模变化比例。该式是有限期增长情景，并非已经由数据识别的长期趋势。具备连续历史规模时，可估计年度增长率及其区间，并与不变规模、线性趋势等基准比较；人口和收入等因素只在资料支持、样本长度足够时作为解释变量引入，不以未经估计的相关关系直接替代车辆登记序列。

=== 有界电动化扩散与动力类型分解
对于电动化渗透率，先预测可外接充电的总份额，再在该份额内区分 BEV 与 PHEV。令 $p_0=pi_(P u t_0)^"EV"$，长期份额上限为 $K_(P u omega)$，满足 $0<p_0<K<=1$；$k>0$ 为每规划年的扩散速率。Logistic 与 Gompertz 两个候选模型分别为

$ pi_(P u t omega)^"EV"=K/(1+(K/p_0-1)exp(-k n)), $ <v11-private-logistic>

$ pi_(P u t omega)^"EV"=K exp[-ln(K/p_0)exp(-k n)]. $ <v11-private-gompertz>

两式在基期均等于 $p_0$，并保持份额不超过 $K$。若以连续时间计量，$n$ 换成经过年数，$k$ 的单位为 $"年"^(-1)$；不将月份序号直接代入年度参数。上限、速率与基期份额可由历史训练集估计，也可作为研究情景参数给定，两种来源必须明确区别。若基期份额为零、序列过短或缺少全动力车辆分母，则不能直接使用上述参数化形式进行可辨识拟合，应改用新增车辆计划或有限增长区间。Logistic 与 Gompertz 的选择依据后述样本外回测，不依据样本内曲线是否平滑。

令 $zeta_(P u t omega)^"BEV" in [0,1]$ 为可外接充电存量中的纯电比例，则 $pi^"BEV"=zeta^"BEV"pi^"EV"$、$pi^"PHEV"=(1-zeta^"BEV")pi^"EV"$。只有真实动力类型资料才能校准该比例；缺测时应保留分裂区间，而不把全部电动车自动视为 BEV。

=== 仅有基期电动车数时的替代情景
若只有可核查的基期电动车规模，无法识别全动力规模和渗透率，可在有限规划期单独采用

$ N_(P u t omega)=N_(P u t_0)(1+gamma_(P u omega)^N)^n, quad gamma_(P u omega)^N>-1. $ <v11-private-finite>

这是电动车数量的条件增长情景，$gamma^N$ 不等于全动力增长率，也不等于渗透率增长率。它与“全动力规模乘扩散份额”是替代预测口径，不同时叠乘。获得 $V$ 后须检查 $N<=V$；发生冲突时调整原情景及其依据，不用任意截断掩盖不一致。新增住房、就业和家庭补能条件不在本章转换为空间充电需求，而作为后续交通与空间需求模型的独立输入。

== 出租车营运规模与电动车队独立更新
=== 营运台账与许可规模
出租车全动力营运规模由运营许可、实际在营车辆与新增退出计划共同确定，不能沿用私家车增长率。设 $A_(T u t omega)^"all"$ 与 $R_(T u t omega)^"all"$ 为年度内新增纳入和退出出租营运台账的全动力车辆，单位辆/年度步，其中包含经核查的调入、调出与用途转换，则

$ V_(T u,t+1,omega)=V_(T u t omega)+A_(T u t omega)^"all"-R_(T u t omega)^"all". $ <v11-taxi-total-update>

有许可上限时增加 $V_(T u t omega)<=overline(V)_(T u t)^"permit"$。许可数量与实际在营数量分别记录，停运或长期维修车辆不能按正常生产车辆计算后续里程。没有真实新增退出计划时，对营运规模设置独立区间；“运营规模固定”只能作为其中一个对照情景。

=== 电动车新增退出与渗透率递推
若全动力新增计划和新增车辆电动化比例 $pi_(T u t omega)^"new"$ 已知，可取 $A_(T u t omega)^"EV"=pi_(T u t omega)^"new" A_(T u t omega)^"all"$；已有电动车退出量仍由车龄与运营台账分别估计。更新后

$ pi_(T u,t+1,omega)^"EV"=N_(T u,t+1,omega)/V_(T u,t+1,omega), quad V_(T u,t+1,omega)>0. $ <v11-taxi-penetration-update>

同时要求 $0<=R^"all"<=V+A^"all"$、$0<=R^"EV"<=N+A^"EV"$ 以及更新后的 $N<=V$。BEV 与 PHEV 新增退出采用各自台账。若缺少退出构成，则以可核查区间表达，不能只给全动力退出总数却自动按同一电动比例退出。

=== 缺少更新台账时的替代预测
另一种数据条件是具备历年营运规模和电动渗透率、缺少完整新增退出台账。此时可独立预测 $V_T$ 与 $pi_T^"EV"$，再用统一乘积关系生成 $N_T$；份额预测可以采用前述有界扩散形式或政策实施区间。该方案与完整车辆更新台账是替代口径；只有各年度规模变化已与新增退出计划核对一致时才同时使用。出租订单、载客率、空驶、班次和充电时间对营运需求的影响留至交通与运行模型，不把订单次数直接当作出租车保有量。

== 公交运行规模与车队更新预测
=== 车辆任务串覆盖与运营规模
公交保有量预测同时核对登记车队、实际运营车辆与备用车辆。公交服务计划给出必须执行的发车任务；车辆任务串，即 block，将同一车辆可以连续承担的线路运行、转场及休息组织起来。设 $cal(R)_t^"bus"$ 为年度服务计划中的任务集合，$cal(B)_t^"duty"$ 为在既定运行时间与转场时间下可行的完整任务串集合；$w_beta^"duty"$ 为是否采用任务串 $beta$ 的二元指示。计划所需运营车数可由

$ V_(B t)^"op"=min sum_(beta in cal(B)_t^"duty")w_beta^"duty", $ <v11-bus-block-count>

$ sum_(beta:r in beta)w_beta^"duty"=1, quad r in cal(R)_t^"bus", quad w_beta^"duty" in {0,1}. $ <v11-bus-block-cover>

任务串中的相邻任务 $r,s$ 应满足 $a_s>=b_r+tau_(r s)^"transfer"$，其中 $a_s,b_r$ 分别为下一任务开始与上一任务结束时刻，单位 h；$tau^"transfer"$ 为必要转场时间。任务集合和周转资料属于外部公交服务计划输入，本节不从居民人口或道路断面流量直接推算发车。多线路共用车辆时允许形成跨线路任务串，不能把各线路重复登记的同一车辆分别计数。

=== 线路周转条件下的规模筛查
尚无完整车辆任务串时，可按线路计划周转作必要的规模筛查。设 $f_(ell t)^"peak"$ 为线路高峰计划发车率，单位次/h，$T_(ell t)^"cycle"$ 为同一车辆回到下一次可发车状态的计划周转时间，单位 h，则

$ V_(B t)^"screen"=sum_ell ceil(f_(ell t)^"peak" T_(ell t)^"cycle"). $ <v11-bus-turnover>

该式对应各线路分别配置、周转稳定的计划条件；跨线路互用、高峰错位及复杂任务链会改变结果，所以不能把它宣称为全网最少车辆数。时间窗、能耗与充电窗口在后续逐车模型中校核；若充电改变周转或任务串不可行，应明确返回车辆计划调整，而不是在充电模型中删去发车任务。

=== 备用规模与采购退出核对
令 $R_(B t)^"spare"$ 为运营方规定的备用车辆数，则需求规模为 $V_(B t)^"req"=V_(B t)^"op"+R_(B t)^"spare"$。用备用比例 $rho_B$ 替代时，可设 $R^"spare"=ceil(rho_B V^"op")$，$rho_B$ 为明确的计划参数。全动力车队按实际采购投运及退出更新，电动车队按电动车新增退出更新，并核对

$ V_(B t)>=V_(B t)^"req", quad N_(B t)<=V_(B t), quad N_(B t)^"service"+N_(B t)^"spare"=N_(B t). $ <v11-bus-stock-plan>

新增电动公交可能替换已有燃油车辆，也可能扩大服务或备用规模；不能仅依据合同交付量推断净增。上述车队规模预测不等于每辆车均全天运营，后续任务生成使用实际运营车辆和备用启用情景。只有完整任务串与充电约束共同可行，才可声称电动车配置覆盖相应运营计划。

== 市政作业与企业运输的分类规模预测
=== 市政作业产能与备用规模
市政与企业车队按用途及生产任务分别预测，不借用乘用车增长率。对市政子类 $u$，设年度作业量为 $W_(M u t omega)$，单车有效年度产能为 $q_(M u t omega)^"eff"$。两者采用同一作业单位，例如清扫面积、垃圾质量或设备作业小时；$q^"eff"$ 的单位为对应作业单位/(辆·年)。基础作业车数及含储备的规模为

$ V_(M u t omega)^"work"=ceil(W_(M u t omega)/q_(M u t omega)^"eff"), quad V_(M u t omega)^"req"=V_(M u t omega)^"work"+R_(M u t omega)^"spare". $ <v11-municipal-productivity>

有效产能可写为 $q^"eff"=q^"nom"a^"tech"r^"use"$，其中技术可用比例与实际生产比例均在 $(0,1]$ 内，且只能扣除尚未包含在名义产能中的停机与非生产时间。同一维修或休息损失不能重复扣减。年作业量除年产能提供规模计划，不能保证各时段应急任务可完成；同时任务、响应半径和应急备用要求在后续任务与选址模型中核验。预测得到的全动力规模与电动化计划相乘生成电动车数，具体投运仍受采购退出台账限制。

=== 企业服务量、运量与车辆周转
企业乘用及轻型配送按运营服务量或订单工作量使用同类生产率关系，必要时分别采用车辆工作小时与有效车辆工作小时。共享运营乘用车仍属于企业子类，其规模不得再计入私家车或出租车。重型及大宗货物运输须保留货物质量、载荷和周转参数：设年运输质量为 $W_(C H t omega)^"ton"$，每满载车次可承载质量为 $M_(H t)^"payload"$，单位 t/车次；平均载荷率为 $zeta_(H t)^"load" in (0,1]$，单车年有效车次为 $n_(H t)^"trip"$，单位车次/(辆·年)，则

$ V_(C H t omega)^"ton"=ceil(frac(W_(C H t omega)^"ton",M_(H t)^"payload"zeta_(H t)^"load" n_(H t)^"trip")). $ <v11-heavy-tonnage-stock>

若实际运量以吨公里给出，设 $W^"tkm"$ 的单位为 t·km/年，$L_(H t)^"loaded"$ 为单车年有效载货行驶里程，单位 km/(辆·年)，可采用

$ V_(C H t omega)^"tkm"=ceil(frac(W_(C H t omega)^"tkm",M_(H t)^"payload"zeta_(H t)^"load"L_(H t)^"loaded")). $ <v11-heavy-tkm-stock>

吨位与吨公里是同一运输活动的两种规模口径，不将两者推得车辆数相加。若两项均作为必须满足的独立服务要求，可取二者的较大值再加规定备用量，并核对其任务构成是否一致。有效车次与有效载货里程由企业计划和历史周转校准，不把所有里程均当作载货里程；空驶、装卸和停机将在交通运行模型中显式处理。企业各子类规模进一步分别乘以其电动化渗透率，不能以轻型车的电池、耗电或接收功率代替重型车。

=== 本地规模与外部运输任务边界
上述关系对应市内登记或运营的本地车队。外部跨域及过境运输是单独的运输任务或入口 OD 规模预测，不进入市域车辆保有量。可先预测外部运量及动力结构，在下一章用去重车次、路径、入口 SOC 和补能触发条件转换为外部请求，并排除本地车返回城市的重复记录。年度产能法提供规模需要量，登记保有量是观测事实；若二者不一致，应分析外包、临时调配、未利用车辆或任务缺口，不能覆盖原登记值。

== 预测校准、回测与情景输出
=== 分类参数来源与校准条件
各类模型保存基期、空间边界、动力与用途定义、观测日期、历史长度和参数来源。私家车校准规模变化与扩散参数；出租校准营运规模、新增电动占比及分类退出；公交校准运营及备用规模和实际投运；市政与企业校准作业量、运量、有效产能及电动化计划。只有已完成真实参数估计与检验的模型才能称为拟合结果；本研究给出的可校准函数、台账关系与给定情景不能自动成为实测预测。

=== 滚动回测与分类误差指标
具备时间序列时采用滚动起点回测：在起点 $t_c$ 仅使用 $t<=t_c$ 的资料估计参数，预测后续已观测年度，并用相同起点比较不同模型。令 $cal(T)^"test"$ 为测试年度集合，预测与观测分别为 $hat(N)_t,N_t^"obs"$，则

$ "MAE"=frac(sum_(t in cal(T)^"test")abs(hat(N)_t-N_t^"obs"),abs(cal(T)^"test")), $ <v11-stock-mae>

$ "WAPE"=frac(sum_(t in cal(T)^"test")abs(hat(N)_t-N_t^"obs"),sum_(t in cal(T)^"test")N_t^"obs"). $ <v11-stock-wape>

MAE 的单位为辆，WAPE 为无量纲比例；WAPE 分母须为正。全动力规模和电动渗透率也分别回测，份额误差以百分点报告，不能仅看电动车乘积误差而忽略两因素的相互抵消。按用途与子类分别报告误差，不用全市总量误差掩盖出租或重型货运的偏差。三个观测点拟合三个自由参数只提供样本内插值，不能作为样本外有效性的证据；未来合同和政策信息须按其当时公开时间进入回测，避免使用后来信息预测过去。

=== 情景不确定性与需求模型接口
观测不足时，使用有依据的参数区间和低、基准、高等共同情景。令 $Theta_omega$ 包含规模变化、份额、采购退出、服务计划和生产率，各情景由同一组年度参数产生完整分类预测序列。情景范围属于压力测试区间，只有经过统计校准的预测区间才能宣称具有给定覆盖概率。设情景概率 $p_omega$ 时须满足 $p_omega>=0$、$sum_omega p_omega=1$，并说明概率依据；没有依据时采用并列情景或稳健约束，不把等概率当作观测事实。

预测接口交付 $N_(g u t omega)^"BEV"$、$N_(g u t omega)^"PHEV"$、运营与备用车辆规模及参数来源。下一章依据同年、同情景的交通、停驻、电耗与渠道输入生成分类请求，选址沿用该需求版本。若运行或充电核验要求调整车队，应记录理由并重算预测与需求，评价不得另设增长序列或静默改变输入。

#pagebreak()

== 本章小结

本章分别构建私家车规模与电动化扩散、出租车新增—退出、公交任务覆盖以及市政和企业产能驱动的分类预测关系，并规定回测、误差和共同情景的输出口径。各用途、子类、年份和情景下的纯电与插电混合动力规模及参数依据，作为第 4 章生成运行、停驻、耗能和渠道请求的规模输入，选址阶段继续沿用同一需求版本。§7.1.3 给出莫斯科分类保有量与政策情景，§7.3.3 进一步展示分年公共直流需求和能力池变化，但这些结果仍属于条件情景而非历史拟合预测。

= 分类型交通特征分区与空间充电需求模型
== 车辆能量状态与需求计量
=== 分类运行状态与充电请求的能量边界
车辆按私家车 $P$、出租车 $T$、市政车辆 $M$、企业运输车辆 $C$ 和公交车 $B$ 分类。分类决定车辆如何运行、在哪里停驻、何时需要补能以及何种服务约束不可放松；共享设施只在物理资源约束中叠加负荷。本文不以五类车辆的平均电池、平均功率或平均等待阈值替代分类需求。私家车与出租车可使用共同公共候选站集 $J^"pub"$，其请求集合 $Q_P$、$Q_T$、车型接口、目标 SOC、时间价值及服务指标仍分别设置。市政、企业及公交使用各自场库、任务与访问权限；开放站只有在接口、车位及运营许可均满足时才可纳入其可行站集。

本节 $v$ 表示一辆具体车辆，$g(v)$ 为其用途类别，$q$ 表示一个可追踪的充电请求或补能任务。$B_v$ 是给定温度及健康状态下的有效电池容量，单位 kWh；$e_(v h)$ 是车载储能，单位 kWh；$s_(v h)=e_(v h)/B_v$ 为 SOC。$P_(q p h)^"dc"$ 是物理充电枪 $p$（充电端口）向车辆交付的功率，单位 kW；$Delta h$ 的单位为 h。车辆侧效率 $eta_v$ 表示 DC 交付电量转化为可用车载电量的比例，设备效率 $eta_(ell h)$ 表示整机 DC 输出与 AC 输入的比值。两种效率分别处理，避免将设备损耗与车辆电池损耗混为一项。

对固定代表日、年份及情景，暂略这三个索引。车辆能量按运行与补能递推：

$ e_(v,h+1)=e_(v h)+eta_v sum_p P_(v p h)^"dc" Delta h-E_(v h)^"run", quad B_v s_v^"min"<=e_(v h)<=B_v s_v^"max". $ <v10-vehicle-energy>

其中 $E_(v h)^"run"$ 是该时段由电池承担的行驶、作业及辅助用电，单位 kWh；已经计入行驶电耗的空调、供暖或预热不得重复添加。若 $B_v$ 随温度变化，则首先以电量 $e$ 保持守恒，再用对应时段的有效容量换算 SOC，不能通过改变容量参数凭空增加储能。车辆处于行驶或作业状态时，固定式充电端口的功率必须为零。

请求以车辆编号、日期及补能事件编号组成唯一键。其到达时刻 $a_q$、最迟离站时刻 $b_q$、到达电量 $e_q^"arr"$、目标电量 $e_q^"tar"$、接口集合与访问权限均作为模式生成输入。所需 DC 交付电量为

$ E_q^"dc"=max(0,e_q^"tar"-e_q^"arr")/eta_v, quad e_q^"tar"<=B_v s_v^"max". $ <v10-request-energy>

只有正需求生成充电任务。各类实际请求频率由连续任务与 SOC 递推得到，设观察期长度为 $T^"days"$，$Q_v$ 为该期车辆 $v$ 产生的正需求集合，则 $nu_v=|Q_v|/T^"days"$，分类平均频率为 $nu_g=(sum_(v in V_g)|Q_v|)/(|V_g|T^"days")$，单位次/(辆·日)。该计数适用于市政回场、企业配送与公交夜间或途中补能，不能预先将各类车辆均规定为每天一次；未服务任务也应保留在生成需求计数中。

若充电地点需要额外绕行，应以到达该地点后的电量重新生成模式，即 $e_(q j)^"arr"=e_q^"origin"-E_(q j)^"detour"$；其所需电量可随地点变化。不得同时保留固定到达 SOC 又忽略绕行耗电。模式结束时刻加上至下一目的地的行驶时间必须不晚于下一任务截止时刻。接口兼容参数 $chi_(v p)$ 与访问许可参数 $A_(v j)$ 均为零或一；不满足者不生成可行模式。

=== 日电量、会话数量与充电渠道的守恒关系
BEV 的电池承担全部相应行驶能量，PHEV 仅计由电池承担的运行部分。令 $z_v^"electric" in [0,1]$ 为电驱里程比例，则 $L_v^"electric"=z_v^"electric"L_v$；以下 PHEV 里程 $l$ 采用电驱里程，电耗采用电池侧对应工况，辅助项仅含电池供电部分。若已有电池侧实测综合耗能，直接采用该测量而不再重复乘电驱比例。

对非公交类别，代表日公共补能需求为
$ E_(g t d omega)^"pub" = N_(g t omega) phi_(g t d omega) (l_(g t d omega) epsilon_(g t d omega) + a_(g t d omega))/eta_v. $ <energy>
辅助用电 $a$ 的单位为 kWh/(辆·日)，必须与车辆数量相乘。若行驶电耗已含供暖、空调和电池预热，则不得再重复添加相同辅助能量。$phi$ 为由所研究网络承担的电量比例，可按家庭、工作地、公共、场库等渠道拆分且总和为 1。市政、企业与公交的专用充电不应被遗漏，也不能同时出现在公共渠道与专用渠道中。

设单次交付电量的期望值为 $overline(E)_g$，则会话需求的期望为
$ D_(g t d omega) = E_(g t d omega)^"pub" / overline(E)_(g t d omega), quad E_(g t d omega)^"yr" = sum_d w_d E_(g t d omega)^"pub". $ <sessions>
会话次数可以大于车辆数，也可以小于车辆数；按电量除均值得到的结果是期望量，不能解释为逐车整数任务。服务约束应同时覆盖会话和交付电量，防止模型只接受小电量请求以提高表面服务率。

== 需求时间组织与共用车型参数
=== 代表日类型与年化权重
规划应区分工作日、周末、寒冷工作日与高需求峰日，代表日权重合计为 365 或相应年度实际天数。

=== 温度、电耗、有效容量与接收功率
温度分别影响 $epsilon$、$a$、$B_v$ 和 $P_v^"acc"$，从而同时改变请求量与单次占用时间。温度作用应在耗能、可用容量与接收功率三个接口分别表达。令基准温度为 $theta_0$，有
$ epsilon_v(theta)=epsilon_v(theta_0)k_v^E(theta), quad B_v(theta)=B_v(theta_0)k_v^B(theta), quad P_v^"acc"(s,theta)=P_v^"acc"(s,theta_0)k_v^P(s,theta). $ <v11-temperature>
$k^E$、$k^B$ 与 $k^P$ 为分别校准的无量纲函数，不默认三者采用同一系数。辅助用电未包含在行驶电耗时另计，已有综合电耗包含温控时不得重复添加。低温系数可来自实测、可靠技术资料或注明的压力情景，具体城市取值在应用章给出。

== 分类型运行任务与充电请求生成
=== 私家车活动链与跨日充电需求
私家车的基本运行单元是住宅、工作地及商业目的地构成的活动链。车辆 $v$ 的第 $r$ 个运行区段长度为 $L_(v r)$，单位 km；单位里程电耗为 $epsilon_(v r)$，单位 kWh/km；额外辅助及温控能量为 $E_(v r)^"aux"$，单位 kWh。该区段的电池耗能为

$ E_(v r)^"run"=L_(v r)epsilon_(v r)+E_(v r)^"aux". $ <v10-private-trip>

私家车请求的产生取决于 SOC 与后续运行需求，而不是规定每辆车每天必充一次。设触发 SOC 为 $s_v^"trig"$，至下一次可获得补能机会的预测电池耗能为 $E_v^"next"$，最低储备为 $R_v$。当 $s_v<=s_v^"trig"$，或当前电量低于 $E_v^"next"+R_v$ 时，生成补能请求。目标电量须满足

$ e_v^"tar">=E_v^"next"+R_v, quad e_v^"tar"<=B_v s_v^"max". $ <v10-private-target>

当后续区段加储备超过可用电池上限时，应改变补能机会、路线或车辆，不能用截断目标值掩盖不可行。目标 SOC 由用车计划和允许上限决定，长期驻留也不自动意味着需要充至 100%。

在稳定重复工况下，若每次补能的车载增量为 $B_v dot (s_v^"tar"-s_v^"trig")$，日均电池耗能为 $overline(E)_v^"run"$，则全部渠道的平均补能频率与平均周期为

$ nu_v^P=overline(E)_v^"run"/(B_v dot (s_v^"tar"-s_v^"trig")), quad T_v^"cycle"=1/nu_v^P. $ <v10-private-frequency>

$nu$ 的单位为次/(辆·日)，$T^"cycle"$ 的单位为日。该式是长期平均守恒关系；逐日请求应通过活动链与 SOC 递推生成，保留“数日一次”的离散性和各车不同的触发日期。设渠道 $c$ 属于住宅、工作地、公共目的地等集合，其承担的电池能量比例为 $phi_(v c)$，满足 $sum_c phi_(v c)=1$。若该渠道单次平均 DC 交付电量为 $overline(E)_(v c)^"dc"$，则

$ D_c^P=sum_(v in V_P)(phi_(v c)overline(E)_v^"run")/(eta_v overline(E)_(v c)^"dc"). $ <v10-private-channel>

公共网络只接收其对应渠道需求，不将住宅已承担的能量重复分配到公共站。居民车辆数量、家庭设施可获得性、工作地车位和未来住房交付是私家车需求分区的输入；缺乏用途登记时，人口只能作为代理权重。

=== 出租车班次、空驶与快充请求
出租车的运行区段由载客里程、空驶里程、候客时间及交班计划组成。每班由电池承担的能量为

$ E_(v r)^T=epsilon_v dot (L_(v r)^"occupied"+L_(v r)^"empty")+P_v^"aux" H_(v r)^"duty". $ <v10-taxi-energy>

里程单位为 km，$P_v^"aux"$ 为不含在行驶电耗中的辅助功率，单位 kW，班次时间 $H^"duty"$ 为 h。订单次数或乘客人数不直接等于补能会话；请求由班次 SOC、车队基地回场及交班窗口生成。设至下一计划补能机会的运行能量为 $E_(v r)^"until-charge"$，应保证

$ e_(v r)^"dep">=E_(v r)^"until-charge"+R_v^T. $ <v10-taxi-departure>

出租车长期平均补能频率由分类电量守恒得到 $nu_v^T=overline(E)_v^T/(eta_v overline(E)_v^"dc")$，单位次/(辆·日)；逐班实际次数仍由任务链与 SOC 触发。快充端口的有效功率取端口额定、车辆接收及整机分配的共同上界，不能用设备铭牌功率直接计算可运营时间。

=== 市政车辆作业过程与用电特征
市政车辆按照清扫、垃圾收运、维修及应急用途再分子类。其电池耗能不仅与行驶有关，还包括作业设备和停站工作：

$ E_(v r)^M=epsilon_v L_(v r)+P_v^"work" H_(v r)^"work"+P_v^"aux" H_(v r)^"aux". $ <v10-municipal-energy>

各项功率为 kW、时间为 h。已经包含在综合单位里程电耗中的作业负荷不得再加一次。任务链给出作业片区、基地回场、垃圾转运或维修驻留窗口；充电候选点须满足车辆长度、转弯空间、接口及准入条件。外出作业期间没有停车补能条件时，充电功率固定为零。

=== 本地企业配送任务与充电需求
本地企业车队 $V_C^"loc"$ 的需求由仓库、配送点、装卸驻留、订单截止及回场时间形成。轻型配送、企业乘用、冷链和重型货运分别配置电池、载荷与接口参数。对本地配送车辆，

$ E_(v r)^"loc"=epsilon_v (M_(v r),theta_r)L_(v r)+P_v^"refrig" H_(v r)^"refrig"+E_(v r)^"aux". $ <v10-local-delivery>

载荷 $M$ 与温度 $theta$ 可影响行驶电耗。仓库夜间充电和装卸间隙补能分别生成模式；车辆离仓时应满足至下一可靠补能点的能量与储备。若第 $r$ 个订单须在 $b_r^"delivery"$ 前完成，则包含补能的任务计划满足

$ t_(v r)^"arrival"+H_(v r)^"service"<=b_r^"delivery", quad e_(v r)^"dep">=E_(v r)^"until-charge"+R_v^C. $ <v10-delivery-deadline>

=== 公交线路任务与发车能量需求
公交以逐车任务串而非城市总日电量作为运行可行性对象。线路时刻表给出必须执行的发车任务；车辆任务串给出每辆车依次承担的线路区段、转场、折返及休息。车辆 $v$ 的第 $r$ 次发车时刻为 $b_(v r)^"dep"$，对应运行耗能 $E_(v r)^B$ 包含线路行驶、转场空驶、车内辅助及温控。允许充电窗口只在该车已到达并具备受电条件的场站生成。

发车前的硬约束为

$ e_(v,b_(v r)^"dep")>=E_(v r)^"until-next-charge"+B_v s_v^"min", quad e_(v,b_(v r)^"dep")<=B_v s_v^"max". $ <v10-bus-ready>

“快速充满”解释为在截止时刻前达到经过任务校核的目标电量。若夜间结束后至下一可靠补能机会需要电池能量 $E_v^"morning"$，则目标满足

$ e_v^"night,tar">=E_v^"morning"+B_v s_v^"min", quad e_v^"night,tar"<=B_v s_v^"max". $ <v10-bus-night>

运营方还可给出不超过 $s_v^"max"$ 的明确发车目标 SOC。没有此规定时，不任意设为 100%；若所需能量超过 SOC 上限，需增加途中补能、调整排班、车型或上游能力。车辆接收曲线在高 SOC 区间变缓，应进入占用时长，不能按额定功率将所有夜间任务视为等长。

== 交通流去重与需求时空映射
=== 外部货运唯一路径与充电事件去重
跨市、跨区或过境货运采用去重车次流量，不将过境车辆数添加到市域保有量。设 $f_(o d h)^"ext"$ 为已经排除本地车队重复记录的外部 OD 车次流，单位车次/h；$pi_(o d rho h)$ 为路径 $rho$ 的使用比例，满足 $sum_rho pi_(o d rho h)=1$；$delta_(e rho)$ 表示路径是否经过有向路段 $e$。路段流量与唯一路径车次分别为

$ f_(e h)^"ext"=sum_(o,d,rho)delta_(e rho)pi_(o d rho h)f_(o d h)^"ext", quad F_h^"ext"=sum_(o,d,rho)pi_(o d rho h)f_(o d h)^"ext". $ <v10-path-flow>

同一车次通过多个路段仍只在 $F_h^"ext"$ 中计数一次，不能将所有路段流量相加后直接转为充电需求。仅有道路计数时，应利用入口、出口、车牌匿名标识或 OD/路径流分解获得车次；欠缺数据时给出外部需求区间，不能宣称已得到真实站级车流。

若入口流量包含全部动力车辆，先乘对应货运类别电动化比例 $pi_(o d h)^"EV"$。在一段研究走廊内“每个需补能车次至多产生一次请求”的初步筛查条件下，设 $psi_(o d rho h)^"need"$ 为产生补能请求的概率，$a_(o d rho i h)$ 为条件空间单元归属比例，且 $sum_i a_(o d rho i h)=1$，则长度为 $Delta h$ 的入口时段生成

$ D_(i h)^"ext"=Delta h sum_(o,d,rho) f_(o d h)^"ext" pi_(o d rho h) pi_(o d h)^"EV" psi_(o d rho h)^"need" a_(o d rho i h). $ <v10-external-requests>

该式单位为次，尚需按路径行驶时间将入口时段平移到相应空间单元的活动时段；实际站点选择和到站时间由下一章候选模式确定。请求概率由入口 SOC、路径能耗、可用下游站与最低储备生成，不应再与已经代表充电车次的统计流量相乘。停站点的选择需满足绕行、重型车位及司机允许休息窗口；“经过充电站”与“需要且选择充电”是不同事件。

跨域长行程允许多次补能时，应为同一车辆建立顺序请求 $q_1,q_2,...$ 及连续 SOC，替代上述一次请求近似。每一次实际补能可计一次会话，但不能将各路段对同一补能事件的观测计成多次。企业需求合计为

$ E_C^"dc"=sum_(q in Q_C^"loc")E_q^"dc"+sum_(q in Q_C^"ext")E_q^"dc", quad Q_C^"loc" inter Q_C^"ext"=emptyset. $ <v10-corporate-dedup>

集合互斥以车辆—日期—补能事件的唯一键确认；本地登记车返回城市可能出现在外部入口计数中，故“起点在城外”本身不足以证明记录属于外部新增需求。在无法逐车匹配时，应显式给出本地与入口流量的重叠比例，并在敏感性情景中扣除，不能同时全额计入本地存量法和外部流量法。

=== 分类时空分配与交通流转换
将需求分配到空间单元与到达时段时，使用类别相关的权重：
$ D_(i g h t d omega) = D_(g t d omega) pi_(i g t d omega) psi_(h | i g t d omega), quad sum_i pi_(i g t d omega)=1, quad sum_h psi_(h | i g t d omega)=1. $ <spacetime>
私家车权重应综合居民、就业、家庭充电可用性和目的地驻留；出租权重应综合订单与交班活动；企业、市政与公交分别采用物流、作业和路线资料。人口分配是缺少用途登记时的代理基线，不能称为实际车辆热力或真实流量。

道路交通量 $f_(e h)$ 可用于识别沿线补能需求，但交通量中的车辆可能在多条路段重复出现。采用行程或唯一车辆口径时，可将纯电占比、补能触发概率与路线经过概率相乘；若使用路段计数，则需通过 OD 或路径流分解去重。出租乘客人次、共享租用次数、公交乘次与充电请求也分别具有不同单位。分时路网行驶时间 $tau_(i j h)$ 应采用拥堵状态，不能用单一走廊的速度代替全城速度。

== 交通分区对象与特征构造
=== 交通分区对象与公共、专用服务边界
空间分区的作用是将车辆规模、活动规律和补能要求转换为可管理的规划单元，并为后续站址、设备和建设时序提供分类需求输入。分区应揭示区域之间的差异，同时保留区内的微观请求；它不能代替具体站点的可达性、端口占用与接电审查。因此，本研究区分行政统计层、公共交通特征分区层和专用车队服务层。行政区用于汇总真实人口、车辆和发展计划；交通小区或网格用于生成私家车和出租请求、构造连通区域及候选场地；公交、市政与企业车辆则按照基地、线路、作业区和运输任务组织服务范围。

私家车和出租车辆可共同使用开放公共充电站，但分别保留保有量、补能渠道、到达分布、驻留窗口、接口和服务门槛。住宅与工作地的私家车需求并不具有出租车的高里程与时间价值，出租请求也不能通过私家车用户的等待标准获得放松。共同选址与共享整机属于设施层面的资源协调，分类需求与分类性能属于需求及运行层面的必要区分。当共同设施无法满足出租车时效时，模型可配置出租专用或优先服务池，其端口、功率和访问时间均单独记录。

公交专网围绕车辆任务链与线路终点布置，市政专网围绕场库、作业与应急任务布置，企业专网围绕仓库、装卸、配送与跨城走廊布置。上述服务层不采用居民人口权重强制分区，也不与私家车、出租请求合并成同一平均车辆。确有对外开放条件的专用站，应在指定端口和时段设置访问许可；没有此类许可时，私家车不能占用公交补能资源。各网络可以共享同一上游馈线或变电站，电力耦合由真实供电映射表达。

=== 分类车辆密度与唯一行程特征
设基本空间单元为 $i in I$，其有效研究面积为 $A_i>0$，单位为 km²。基期与各规划年采用同一边界版本，或保存边界转换权重。用途类别 $g$ 的登记电动车数量为 $N_(i g t)$，分类保有量密度与公共交付能量密度分别定义为
$ d_(i g t)^N=N_(i g t)/A_i, quad d_(i g t d)^E=E_(i g t d)^"pub"/A_i. $ <zone-density>
二者单位分别为辆/km²与 kWh/(km²·日)。保有量密度刻画车辆归属地的规模，能量密度还取决于里程、电耗、家庭补能条件和公共渠道比例。两个面积不同的单元即使保有量相同，也不应被认定具有同一需求密度；人口或道路节点数量更不能直接替代登记车辆数量。

对具备轨迹或 OD 的类别，首先构造唯一行程集合 $cal(U)_(g d)$，采用局部行程索引 $nu$，与车型子类型及分区归属变量分开。同一车辆、日期与行程序号对应一条记录；同一轨迹被不同来源或采样记录重复保存时只保留一条。令 $ell_(nu i)$ 为行程 $nu$ 在单元 $i$ 内的实际路径长度，$H_d$ 为该代表日观测时长，则
$ d_(i g d)^L=frac(sum_(nu in cal(U)_(g d))ell_(nu i),A_i H_d), $ <zone-tripdensity>
$ F_(i g d)^"uniq"=sum_(nu in cal(U)_(g d))bold(1)_(ell_(nu i)>0). $ <zone-uniqueflow>
指示函数在对应条件成立时为 1，否则为 0。路径长度密度的单位为车·km/(km²·h)，唯一经过行程数的单位为次/观测期。路径长度保留合法行程中的实际绕行和重复通行，只去除重复记录；每条唯一行程在同一单元的经过数最多计为一次。行程经过不同单元时可以进入各单元的活动特征，因此空间单元的经过数之和不能当作全城唯一行程总数。仅有断面计数时，应先通过 OD、路径流或可核验的重复率处理获得一致口径，不能把各路段车流直接相加后再乘电动汽车保有量。

补能需求还需区别“经过”与“在此充电”。令 $b_(nu i)$ 为唯一行程在单元 $i$ 触发一次所研究公共补能的概率权重，$e_nu$ 为触发后单次直流交付电量，则
$ b_(nu i)>=0, quad sum_i b_(nu i)<=1, $ <zone-trigger>
$ E_(i g d)^"path"=sum_(nu in cal(U)_(g d))e_nu b_(nu i). $ <zone-pathenergy>
该式以一次潜在补能事件为单位；长途行程可能产生多次补能时，应先拆分为具有唯一编号的补能事件，再对每个事件归一化空间权重。基于本地保有量得到的交付能量与基于本地行程得到的能量是同一需求的两种估计，应校准或择一使用，不应直接相加。跨域运输的外来行程集合与本地登记车辆行程分开去重，并归入企业运输或相应用途层。乘客人次、出租订单、道路车辆计数和充电会话的单位不同，转换时保留各自分母及触发概率。

=== 充电需求、驻留与城市活动的分区特征
私家车、出租公共分区分别包含车辆规模、道路活动、补能强度与时间性能。设 $lambda_(i g h)$ 为分时到达率，$T_(i g)^"dwell"$ 为驻留时间分布，$tau_g^"short"$ 为短驻留阈值，则峰值系数与短驻留比例定义为
$ kappa_(i g)=frac(max_h lambda_(i g h),sum_h lambda_(i g h)Delta h/H_d), $ <zone-peak>
$ p_(i g)^"short"=Pr(T_(i g)^"dwell"<tau_g^"short"). $ <zone-dwell>
没有请求的单元不计算峰均比，而以缺测或无需求标志处理；其值不能被任意置为一个大的异常值。短驻留阈值应根据车型、所需电量与备选设备的有效功率确定，不能以统一的快充比例代替实际时间窗口。

公共网络的特征向量写为
$ bold(x)_i^"pub"=(bold(x)_i^"vehicle",bold(x)_i^"time",bold(x)_i^"urban"), $ <zone-vector>
$ bold(x)_i^"vehicle"=(d_(i P)^N,d_(i T)^N,d_(i P)^L,d_(i T)^L,d_(i P)^E,d_(i T)^E), $
$ bold(x)_i^"time"=(phi_(i P),phi_(i T),kappa_(i P),kappa_(i T),p_(i P)^"short",p_(i T)^"short"), $
$ bold(x)_i^"urban"=(R_i/A_i,W_i/A_i,C_i/A_i,L_i/A_i). $
其中 $phi$ 为由开放网络承担的能量比例；$R_i,W_i,C_i,L_i$ 分别为居住、就业、公商业及物流活动指标。指标可以采用经核查的建筑楼面面积、岗位、营业活动或装卸任务，但应统一其定义并保存单位。住宅建筑面积并不等于家庭充电可用性，公建面积也不等于真实就业岗位，工业面积不能直接当作物流车流；这些资料只在缺少直接观测时作为明确的代理分量。私家车可家庭补能、出租订单和交班活动应分别进入公共渠道与时段参数。

车队专用层采用另一组特征：基地车辆与车型、任务里程、首末发车或作业时刻、可停驻窗口、装卸或折返时间、目标 SOC、车辆尺寸与受电接口。公交按跨线路的车辆任务链建立基地服务集合；市政与企业按任务及访问权限建立集合。专网分组可以沿真实运营联系跨越行政区，不能仅为保持图上紧凑而拆散不可分的运营任务。

由于特征包含不同量纲，先对偏态的非负密度作 $y_(i ell)=ln(1+x_(i ell)/s_ell)$ 变换，其中 $s_ell$ 是具有相同单位的参考尺度；比例分量可以保持原值。对所有有效观测采用同一基期均值与标准差：
$ z_(i ell)=(y_(i ell)-mu_ell)/sigma_ell, quad sigma_ell>0. $ <zone-standardize>
基期 $mu_ell$、$sigma_ell$ 和参考尺度在未来情景中固定，便于识别真实强度变化。常量分量删除，不以零标准差参与除法。强相关的保有量、交付量和道路代理按特征组分配总权重，避免重复放大相同信息。设 $m_(i ell)$ 为可观测指示，$theta_ell>=0$ 且 $sum_ell theta_ell=1$，单元间加权差异为
$ delta_(i j)^2=frac(sum_ell theta_ell m_(i ell)m_(j ell)(z_(i ell)-z_(j ell))^2,sum_ell theta_ell m_(i ell)m_(j ell)). $ <zone-distance>
只有分母大于零时才能比较。缺失的真实车流、就业或驻留数据不以虚构的均值补齐；在条件算例中应明确采用的降维特征集，并在补入新数据后重新划分。私家车和出租分量的权重分别保留，使少量但高时效的出租需求不会因私家车保有量较大而消失。

== 空间连通分区优化与规划接口
=== 加权聚类与空间连通分区模型
由空间单元构造无向邻接图 $cal(G)=(I,cal(E))$。具有实质公共边界或经验证通道的单元可建立邻接，跨河、铁路、封闭场地等障碍须依据实际联系修正。空间连续区域化与树划分的基本思想已有相关研究支持。[30] 单纯无约束聚类可能将距离很远、属性相似的单元归入同一组，因而不能直接作为交通规划分区。

设候选分区集合为 $cal(A)=1,...,K$，$u_(i a)$ 表示单元 $i$ 属于分区 $a$，$r_(j a)$ 表示该区选取单元 $j$ 为代表单元。归属与代表单元满足
$ sum_a u_(i a)=1, quad u_(i a) in {0,1}, $ <zone-membership>
$ sum_j r_(j a)=1, quad r_(j a)<=u_(j a), quad r_(j a) in {0,1}. $ <zone-medoid>
令 $zeta_(i j a)$ 表示单元 $i$ 被分配给分区 $a$ 内的代表单元 $j$，采用线性乘积约束
$ 0<=zeta_(i j a)<=u_(i a), quad zeta_(i j a)<=r_(j a), $
$ zeta_(i j a)>=u_(i a)+r_(j a)-1. $ <zone-product>
在给定特征与距离的条件下，以区内差异、空间尺度和不必要的边界切割构成目标：
$ min sum_(a,i,j)w_i [delta_(i j)^2+beta_S dot (d_(i j)^"geo"/R_0)^2]zeta_(i j a)+beta_B B(u). $ <zone-objective>
其中 $w_i$ 为归一化的面积或分类需求权重，$d^"geo"$ 为明确口径的空间距离，$R_0$ 为尺度参数，$B(u)$ 为被分区边界切开的邻接权重比例。若用欧氏距离，只称几何紧凑性；获得真实路网旅行时间后，可用其替换几何尺度项。切边项可以按边长或观测 OD 联系加权，未知 OD 不参与实际联系惩罚。上述目标不等价于最小绕行或最佳站址，服务可达性仍在下一章校核。

为确保每个分区整体连通，将每条无向邻接边展开为两个方向的弧，得到 $cal(E)^"dir"$。引入沿邻接弧的非负虚拟流 $f_(i j a)$ 与仅从代表单元注入的流 $s_(i a)$：
$ sum_(j:(j,i) in cal(E)^"dir")f_(j i a)-sum_(j:(i,j) in cal(E)^"dir")f_(i j a)+s_(i a)=u_(i a), $ <zone-flowbalance>
$ 0<=s_(i a)<=abs(I)r_(i a), quad sum_i s_(i a)=sum_i u_(i a), $
$ 0<=f_(i j a)<=(abs(I)-1)u_(i a), quad f_(i j a)<=(abs(I)-1)u_(j a). $ <zone-flowcapacity>
虚拟流没有交通流或电流单位。区内每个单元消耗一个单位流，全部注入来自同一个代表单元；与代表单元不连通的子集不能满足其流平衡。这比“每个单元至少有一个区内邻居”更强，后者仍可能留下多个互不连接的环或小团块。连通流约束的区域划分思想可参见相关整数规划研究。[31]

每区面积、分类会话和交付能量同时汇总：
$ A_a=sum_i A_i u_(i a), quad D_(a g)=sum_i D_(i g)u_(i a), quad E_(a g)=sum_i E_(i g)u_(i a). $ <zone-totals>
$ underline(A)_a<=A_a<=overline(A)_a, quad underline(n)_a<=sum_i u_(i a)<=overline(n)_a, $
$ D_(a g)<=overline(D)_(a g), quad E_(a g)<=overline(E)_(a g), quad g in {P,T}. $ <zone-limits>
面积和单元数上限控制求解规模，分类负荷上限来自可核查的规划预算或候选资源包络，不是把设备额定功率直接当作日会话能力。若没有资源资料，只启用可验证的空间尺度限制，并把负荷及容量判定留给站点模型。已知候选接入余量时，可以增加必要的区域能量筛查，但仍须逐站、逐时检查共享整机、馈线和变电站。面积是几何规模，$D$、$E$ 是绝对负荷，三者分别约束，不通过总车辆数或总人口的对数差代替密度分析。

交通分区与供电分组采用独立映射。$u_(i a)$ 组织空间需求；站点—馈线、馈线—变电站关系由电网资料给定。同一馈线可服务多个交通区，一个交通区也可涉及多个馈线。跨区充电请求继续遵循守恒、权限、接口和最大绕行条件，分区边界不构成用户必须留在本区的物理限制。

=== 分区数量选择与未来空间分布更新
分区数量先由连通成分和面积、单元数及分类负荷边界得到可行范围。对统一面积上下限，一项必要条件为
$ max(c(cal(G)),ceil(sum_i A_i/overline(A)))<=K<=floor(sum_i A_i/underline(A)), $ <zone-kbounds>
其中 $c(cal(G))$ 为邻接图连通成分数；单元数和各类负荷可产生同类必要边界。这些总量条件并不充分，每个连通成分仍须单独检查是否能够满足规模约束。孤立的小成分不能通过虚构跨越障碍的邻接边合并，也不能被静默删除；应作为单独服务单元、披露的规模例外，或返回数据/模型不可行诊断。

在可行候选 $K$ 上，比较区内差异、几何尺度、真实服务校核和边界稳定性。对有足够出行观测的数据，采用按日期划分的验证集，报告未参与分区拟合的分类绕行、等待与覆盖指标；优先选择满足服务标准、误差接近最优而复杂度较低的划分。轮廓系数仅衡量属性分离，不证明空间连通或工程可行。缺少真实行程时，可以采用可复算的聚合误差折衷，但必须称为条件尺度选择。

令 $L_K$ 为满足约束的区内平方差，以可行端点对其与 $K$ 归一化，则一种明确的折衷规则为
$ x_K=(K-K_"min")/(K_"max"-K_"min"), $
$ y_K=(L_K-L_(K_"max"))/(L_(K_"min")-L_(K_"max")), $
$ K^star=arg max_(K in cal(K)^"feas")[(1-x_K)-y_K]. $ <zone-kselection>
该规则选择相对于端点连线具有最大误差改善的分区数，并报告候选区间、规模上下限和权重敏感性。端点损失相同或不足三个可行尺度时，不使用此规则强行选值，而依据外部服务标准或保留多个尺度。它是可审计的组织尺度规则，并不提供城市充电站最优数量。

未来分区以同一分类预测链更新：
$ N_(i g t)=N_(g t)pi_(i g t), quad sum_i pi_(i g t)=1, quad pi_(i g t)>=0. $ <v10-zone-future>
私家车空间权重随住房、就业、家庭补能条件与目的地变化；出租随订单、交班与车队基地变化；专网随新增场站、作业区、仓库和任务计划变化。新开发地区的权重允许从零变为正，不以所有区等比例增长代替城市发展。每年同时更新公共渠道、时段分布与道路活动，检查分类能量和会话总量守恒。

为减少无实质必要的边界频繁变化，可在分区目标中增加相邻年份的重分配惩罚。比较前先匹配区域编号，避免把区域重命名当作变化；输出按最大重叠匹配后的单元改属比例。既有站点和建设资产继续随物理位置累计，分区调整不能删除已建资产、取消跨区需求或自动改变馈线归属。若新需求已超过区域的规模或资源上限，应允许真实的分区细化，并重新校核相邻站点与供电联系。

=== 分类请求与规划分区的输出接口
分区输出同时保留基本单元编号、边界版本、分区归属、类别保有量与密度、逐时会话和交付电量、特征来源、规范化参数、邻接证据、规模限制与缺测标记。公共层向私家车/出租选址定容模型提供分类请求和区域组织索引；专用层向车辆任务模型提供基地、任务与访问许可；两层均通过具体站点进入实际供电映射。区域汇总不会删除未覆盖单元，也不改变原始请求的完整时间占用。

分区输出以基本单元和唯一请求为键，保留 $Q_g$、$E_q$、$a_q$、$b_q$、车型、初始和目标电量，以及分区归属。第 5 章根据候选位置重新计算到达时间和绕行耗能，并生成可行设备模式；第 6 章接收实际模式、功率与付款安排进行评价。取得新的用途登记、轨迹和驻留资料后，应替换代理分量并重新比较分类服务与分区稳定性，不能只更新保有量总数而保留旧请求。

#pagebreak()

== 本章小结

本章将分类车辆规模转化为逐车或分类充电请求，统一车辆能量状态、渠道守恒与唯一事件去重，并以分类密度、唯一路径活动、驻留和城市用途特征形成具有空间连通约束的规划分区。输出保留请求电量、到达与截止时刻、车型、初始和目标电量、分区归属及缺测标记，作为第 5 章候选站可行模式和选址定容的直接输入。§7.2 以莫斯科行政特征和局部道路几何检验连通分区过程，§7.3.1—§7.3.3 对私家车、出租车的渠道守恒、公共直流需求和分年容量进行条件计算。

= 分类型公共充电站选址与容量配置模型
== 充电模式生成与候选可行性
=== 分类需求输入与可行充电模式生成
每个请求记录到达时刻 $a_q$、最晚完成时刻 $b_q$、初始 SOC、目标 SOC、所需电量、车辆接口、车位尺寸与访问权限。初始电量和目标电量须落在车辆有效容量范围内。先对 DC 模式定义。一个充电模式 $alpha$ 包含站点、设备、端口、开始时刻以及整个服务过程的功率曲线 $p_(q alpha h)$，满足
$ sum_h p_(q alpha h) Delta h = E_(q alpha)^"dc", quad 0 <= p_(q alpha h) <= min(P_k^"port", P_v^"acc" (s_(v h),theta_h)). $ <profile>
全文固定 $E$ 与 $E_q$ 为设备直流交付电量，$eta_v$ 将电池运行消耗折算为所需交付量。模式生成执行 $s_(v,h+1)=s_(v h)+eta_v p_(q alpha h)Delta h/B_v$，固定初始 SOC 并保证目标不超过上限。$E_(q alpha)^"dc"=B_v dot (s_q^"target"-s_(q,j(alpha))^"arr")/eta_v$，不同效率车型先分子类计算。充电过程中占用端口的时段指标 $o_(q alpha h)$ 在完整窗口均为 1，跨时段服务不能只占开始槽。缓慢充电尾段、进出位及插拔时间应进入占用长度。

可行模式仅在车辆能及时到达、接口兼容、停驻窗口足够、场地允许访问且车位适配时生成。由此得到 $cal(P)_q$。模式生成前删除不可达边，可降低模型规模；没有可行模式的请求仍保留为显式未覆盖需求，不得从需求总量中消失。

本章区分基准需求与地点相关的实际交付量。$E_q$ 为运行需求章按原始事件定义的基准 DC 电量，分类覆盖指标按此同一分母计算；候选地点的额外绕行改变到达电量，因此实际模式所需交付为
$ E_(q alpha)^"dc"=max(0,e_q^"tar"-e_(q,j(alpha))^"arr")/eta_v, quad E_(q alpha)^"dc"=sum_h p_(q alpha h)Delta h. $ <v11-mode-delivered-energy>
模式只在达到同一任务目标且不超过电池上限时生成。服务率按基准需求 $E_q$ 评价，不把多绕行导致的额外交付当作覆盖改善；站内供电、实际售电与购电现金流则按所选模式的 $E_(q alpha)^"dc"$ 和功率轨迹核算。若存在 AC 模式，按车载转换效率换算等效车载增量，并单列送车 AC 负荷。

=== 交流充电模式及车载转换口径
设 $P_(v p h)^"ac"$ 为送到车辆的 AC 功率，$eta_v^"onboard"$ 为车载 AC/DC 效率。

对于 AC 模式，$E_(q alpha)^"ac"=max(0,e_q^"tar"-e_(q,j(alpha))^"arr")/(eta_v eta_v^"onboard")$ 为送至车辆的 AC 电量，模式积分为 $sum_h p_(q alpha h)^"ac"Delta h=E_(q alpha)^"ac"$。AC、DC 模式组成不相交集合，模式系数 $p$ 按设备类型分别表示送车 AC 或交付 DC 功率；端口占位仍使用同一物理资源规则。AC 模式的车载电量增量采用 $eta_v eta_v^"onboard"p^"ac"Delta h$，DC 模式采用 $eta_v p^"dc"Delta h$，并由同一目标电量生成可行窗口。

按设备类型汇总 $P_(j k h)^"dc"$ 与送车 $P_(j k h)^"ac"$；普通 AC 桩的车载转换损耗已在车辆请求中处理，站内线路及桩体损耗若另有测量，以 $eta_k^"ac,delivery"$ 单独折算。以下记有效 AC 输入 $P_(j k h)^"ac,in"=P_(j k h)^"ac"/eta_k^"ac,delivery"$，忽略该小量损耗的情景明确取 $eta_k^"ac,delivery"=1$，不套用 DC 整流效率。所有上游容量、无功与财务均接收两类设备的交流侧输入。

=== 访问许可、车型适配与最大绕行
公交、市政和企业运输的运行能量、发车 SOC 与停驻窗口已经生成逐车任务，本节进一步明确这些任务如何决定站址、设备及建设年份。设 $J_g^"fleet"$ 为类别 $g$ 经场地与运营许可筛选后的既有及候选站集。公交包括场库、线路终点和许可转场点；市政包括场库、作业与应急节点；企业包括仓库、装卸节点、物流园区和经许可的运输走廊站。候选点必须由真实可访问场地构成，不能仅凭交通热点生成可建设站址。

公共站点的设施共享不改变车辆类别。对私家车和出租车辆分别构造 $Q_P$ 与 $Q_T$，市政、企业和公交任务进入第 5 章的专用模型。设 $A_(g j)$ 为类别访问许可，$chi_(v k)$ 为车型与设备兼容指示，$F_(v j)$ 为车位及通行条件可行指示；均取零或一。可行模式满足
$ A_(g(q),j(alpha)) chi_(v(q),k(alpha)) F_(v(q),j(alpha))=1, quad d_(q alpha)<=overline(d)_(g(q)). $ <v10-access>
通过删除不满足上述条件的模式，禁止私家车占用公交受电位置，也禁止仅因功率相同就将重型货运分配到小型车位。@v10-access 的 $d$ 为额外绕行时间，按起点至站再至下一目的地的时间减去原起点至下一目的地时间计算，并取非负。道路通行时间使用候选入口之间的分时最短可行路径；最大绕行以原活动链为参照，不将起点至站点的所有路程都算作额外绕行。

== 多期建设决策与选址优化目标
=== 站址、设备与工程投运关系
规划变量分为站址开工、设备投运、端口配置、扩容工程、储能与本地发电容量，以及各代表日的请求分配和运行功率。既有公共充电站作为基期资产输入，新建和扩建变量仅表示增量。每年实际可用能力为
$ m_(j k t omega)=m_(j k 0)+sum_(tau <= t-L_k) Delta m_(j k tau omega), quad n_(j k t omega) <= C_k m_(j k t omega). $ <commission>
端口数不等于设备数，二者通过单机接口数量约束。若端口安装与设备建设的工期不同，分别设置投运条件。对新址，设备必须在站址投运后可用；每个新址至多开工一次，端口数不得超过可用车位数。第三方站按协议可用容量进入存量，不将其设备数量当成可自由调度的资产。

对新址 $j$，$y_(j t omega)$ 为年度开工指示，$Y_(j t omega)$ 为累计已投运站址；$L_j^"site"$ 为建设工期。$Delta m_(j k tau omega)$ 为新增采购设备数，$L_k$ 为设备工期，$m_(j k t omega)$ 为已投运整机数，则

$ Y_(j t omega)=sum_(tau<=t-L_j^"site")y_(j tau omega), quad sum_t y_(j t omega)<=1, $ <v11-fleet-site-commission>

$ m_(j k t omega)=m_(j k 0)+sum_(tau<=t-L_k)Delta m_(j k tau omega), $ <v11-fleet-device-commission>

$ m_(j k t omega)<=overline(m)_(j k)Y_(j t omega), quad n_(j k t omega)<=C_k m_(j k t omega). $ <v11-fleet-site-device-link>

既有站取 $Y=1$；新增设备、端口、接电与场地均按其实际投运时间可用。$C_k$ 为每整机物理接口数，$n$ 为已安装可用端口数；不以设备数代替端口数，也不以安装接口数代替最大同时受电车辆数。设备类型可包括公交专用受电设施与重型车充电设备，技术兼容由具体车型决定。车队专用充电站与公共充电站进入同一资本支出、工期及预算口径，不能为车队单独赋予无成本的容量。

设新址建设工期为 $L_j^"site"$，累计可用站址为 $Y_(j t omega)$。新址只开工一次，设备、端口与场地的联动为
$ sum_t y_(j t omega)<=1, quad Y_(j t omega)=sum_(tau<=t-L_j^"site")y_(j tau omega), quad m_(j k t omega)<=overline(m)_(j k)Y_(j t omega). $ <v10-site-timing>

=== 全生命周期成本目标与年度预算
规划目标为全寿命基础设施成本与用户时间损失的折现和：
$ min sum_t sum_omega p_omega [C_(t omega)^"cap"+C_(t omega)^"op"+C_(t omega)^"time"+C_(t omega)^"risk"]/(1+r)^(t-t_0). $ <objective>
资本成本包括场地、设备、并网扩容、储能和本地发电；运行成本包括购电、维护、通信与储能寿命损耗。其中时间价值采用 $V_g^"time"$ 表示，与具体车辆索引 $v$ 分开。用户时间损失由绕行、等待和充电不可移用的时间构成，并按用户类别设置时间价值。公交和应急任务的硬约束不得通过罚款放松。市场收入和补贴用于经营评价；若采用社会总成本目标，服务费属于主体间转移，不再作为社会成本重复计入。

既有站址取 $Y=1$，其扩建仍受设备工期、土地权限和接电工程约束。年度开工支出按实际付款时点分摊，设 $b_(a t)$ 为工程 $a$（资产类型及开工年份的联合编号）在年份 $t$ 的付款比例，$z_a$ 为对应决策，则
$ C_(t omega)^"cap"=sum_a b_(a t)c_a z_(a omega), quad sum_t b_(a t)=1, quad C_(t omega)^"cap"<=B_t. $ <v10-budget>
工程索引包括站址、设备、并网、储能及发电；现金流与目标采用同一付款表。投运能力只能使用已经完成的工程，不因提前付款而提前形成可用容量。

=== 情景信息与非预见性决策
不同情景在作出某一建设决策时只能使用当时已观察的信息。因此，对历史节点相同的情景施加非预见性约束，使近期投资相同，而未来追加容量可随实际增长调整。若采用一次性稳健规划，则全部建设变量对情景共同，逐时调度变量可随情景变化。

#block(breakable: false)[
若情景 $omega$ 与 $omega'$ 在决策年 $t$ 之前具有相同已知历史 $cal(H)_t$，则相应建设决策相同：
$ cal(H)_t (omega)=cal(H)_t (omega') => (y,Delta m,z)_(t omega)=(y,Delta m,z)_(t omega'). $ <v10-nonanticipativity>
]
未来需求、购电价格或设备故障不能提前泄露给近期建设变量。需求、交通时间、接电余量和冬季能耗共用情景编号；运营调整可在信息出现后发生。寿命届满的退役量需从累计设备及可用端口中同时扣除，迁移还应计入停机及搬迁成本。

== 私家车与出租车分类服务保障
=== 私家车驻留窗口与交流补能约束
住宅充电窗口从到家至下一次出发；工作地窗口从到岗至离岗；商业目的地窗口由实际停驻时长给出。设停驻窗口为 $[a_(v r),b_(v r)]$，可达且允许访问的充电站集为 $J_(v r)^P$。充电模式需满足

$ j(alpha) in J_(v r)^P, quad a_(v r)<=t_(q alpha)^"start", quad t_(q alpha)^"finish"<=b_(v r). $ <v10-private-window>

住宅或工作地长驻留优先比较 AC 驻留补能模式，公共目的地同时比较 AC 与 DC 模式。AC 桩将交流电送至车辆，由车载充电机完成 AC/DC 转换，不能把普通 AC 桩解释为 DC 变换设备。AC 模式在@v10-vehicle-energy 中的车载增量替换为 $eta_v eta_v^"onboard"P_(v p h)^"ac" Delta h$，并满足

$ 0<=P_(v p h)^"ac"<=min(P_p^"ac,rated",P_v^"onboard,ac")z_(v p h). $ <v10-private-ac>

车载机额定功率 $P_v^"onboard,ac"$ 按 AC 输入侧口径给出；公共 DC 端口的交付功率则位于车辆 DC 输入侧。车型是否具备三相 AC 接收能力、车载充电机功率以及 DC 接收曲线均应显式输入。满足日能量约束不能代替离场 SOC 约束；低功率设备只有在窗口足够时才可替代快充。

=== 出租车等待门槛与预约资源
出租车可在住宅或商业区的公共站补能，也可使用机场、交班点和车队基地的专用站。共享站的私家车和出租需求分别记为 $lambda_(P j h)$ 与 $lambda_(T j h)$，单位辆/h；不以两者平均电池和平均服务率建立同质排队模型。按用途分别设置等待平均值与尾概率阈值：

$ "E"[W_(T j h)]<=overline(W)_T, quad "Pr"(W_(T j h)>w_T)<=alpha_T. $ <v10-taxi-wait>

私家车请求采用自己的 $overline(W)_P,w_P,alpha_P$，也可主要按离场准时率评价。出租车补能的时间损失包括额外绕行、排队、插拔和不可同时载客的充电时间。车辆在停车位尚未完成离场操作时，即使输出功率为零，仍应计为端口占用。

设 $z_j^T$ 表示出租专用站址投运，$r_(j p h)^T$ 表示公共端口为出租预约保留的容量指示，$n_(j h)^T$、$n_(j h)^P$ 为正在占用的分类车辆数。预约与开放容量不得分别使用同一端口的全部能力；例如独立端口的占用分配满足

$ n_(j h)^T+n_(j h)^P<=n_j^"public", quad 0<=sum_p r_(j p h)^T<=n_j^"public". $ <v10-taxi-reserved>

预约变量与逐端口占位联动：
$ sum_(q in Q_P) o_(q p h)<=I_(p h)-r_(p h)^T, quad sum_(q in Q_P union Q_T)o_(q p h)<=I_(p h), quad r_(p h)^T<=I_(p h). $ <v10-taxi-reservation-link>
其中 $r$ 为二元保留指示，$I$ 为端口可用指示；私家车不能占用已保留端口，出租可以使用预约口及许可开放口，所有车辆仍受同一物理容量限制。

专用点可在共享设施无法满足出租服务阈值时成为候选增量方案；其功率、设备与场地成本进入相同投资预算。出租专用端口不自动向私家车开放，公共站的预约政策也须保留私家车需求的最低服务约束。是否需要专用点由分类等待、绕行及投资比较决定，而不是预先将全部出租车剥离公共网络。

=== 分类需求覆盖与服务满意度
私家车及出租请求分别满足守恒与分类服务水平；经许可进入开放站的其他车队预约任务同时扣除物理资源，其运行与规划约束见第 4、5 章：
以下请求集合 $Q$、模式集合和 $x$ 固定于一个 $(t,d,omega)$，省略该组三个索引；服务率按代表日分别约束。年度及跨区指标只对同一 $(t,omega)$ 下的各代表日年化。
$ sum_(alpha in cal(P)_q) x_(q alpha)+u_q=D_q, quad x_(q alpha)>=0, quad u_q>=0. $ <requestbalance>
$ sum_(q in Q_g)u_q <= (1-theta_g^N)sum_(q in Q_g)D_q, quad sum_(q in Q_g)E_q u_q <= (1-theta_g^E)sum_(q in Q_g)E_q D_q. $ <service>
其中批次请求共享单次电量 $E_q$；异质电量必须先细分批次。逐车建模时 $x$ 为二元变量；大规模同质流模型中可采用非负流量，但涉及不可拆分任务的车队仍保留整数约束。峰日服务率和时间窗单独设置，以防年度平均值掩盖短时拥堵。

将会话服务率与电量服务率保留为硬约束后，再以分类满意度评价便捷程度。设 $d_(q alpha)$、$w_(q alpha)$、$h_(q alpha)^"lost"$ 和 $c_(q alpha)^"fee"$ 分别为额外绕行、预计等待、不可与原活动重叠的时间及支付费用；时间单位统一为 h。采用有界的可替换评分
$ S_(q alpha)=exp[-beta_(g(q))^d d_(q alpha)-beta_(g(q))^w w_(q alpha)-beta_(g(q))^h h_(q alpha)^"lost"-beta_(g(q))^c c_(q alpha)^"fee"]. $ <v10-satisfaction>
各项负担与系数均非负，故 $0<S_(q alpha)<=1$，分类下限满足 $0<=underline(S)_g<=1$。时间系数单位为 $"h"^(-1)$，费用系数为 $"货币单位"^(-1)$。系数需由调查或已估计偏好校准；没有调查时仅用于设定情景，不称为实测满意度。私家车在工作或夜间驻留内完成补能时，充电时间未必全部构成损失；出租车不能载客的时间应计入其机会成本。
$ sum_(q in Q_g)sum_alpha S_(q alpha)x_(q alpha)>=underline(S)_g sum_(q in Q_g)D_q, quad g in {P,T}. $ <v10-satisfaction-floor>
分母采用原始需求量，未服务请求的满意度记零，防止只服务少量便利用户获得高分。分类等待阈值、尾概率、离场截止及最大绕行仍分别检查。平均满意度不允许抵消公交或应急任务的延误。

== 专用车队任务与充电资源协调
=== 必服务任务与连续车辆状态联动
固定一个年度、代表日及情景，设 $Q_g^"hard"$ 为必须执行的逐车任务，$cal(P)_q$ 为其完整可行充电模式集。一个模式明确站点、已编号整机、物理端口、开始与释放时刻、供电轨迹，以及达到下一任务所需电量的条件。逐车选择变量 $x_(q alpha)$ 为二元变量，未服务量为 $u_q$。必服务任务满足

$ sum_(alpha in cal(P)_q)x_(q alpha)+u_q=1, quad u_q=0, quad x_(q alpha) in {0,1}, quad q in Q_g^"hard". $ <v11-fleet-hard-request>

本式只用于必须完成且具有正交付电量的补能任务；不把每次发车或每个订单都等同一次必充。公交计划发车、规定市政作业、应急任务与企业订单本身由连续 SOC、任务时间及相应硬截止约束保障；经营性公共服务的分类允许未覆盖比例不适用于这些硬任务。若某必服务任务没有可行模式，应报告任务与缺失资源导致的不可行，不能把它从分母中删除。模式选择与连续车辆电量共同校核，早期补能改变后续 SOC 时不能将每个请求孤立重置初始电量。模式库按给定到达状态生成时，保留状态衔接约束或沿完整车辆任务串生成联合模式。

=== 公交逐车充电安排与硬发车约束
设 $z_(v p h)$ 表示公交占用物理端口 $p$，$chi_(v p)$ 为技术兼容指示，$w_(v p h)$ 为经任务串确定的可用窗口指示，均为二元参数或变量。公交受电弓与公共直流充电枪不能默认互换。对每车、每端口及所属整机 $ell$，

$ sum_p z_(v p h)<=1, quad sum_v z_(v p h)<=1, quad z_(v p h)<=chi_(v p)w_(v p h), $ <v10-bus-port>

$ 0<=P_(v p h)^"dc"<=P_p^"port"z_(v p h), quad P_(v p h)^"dc"<=P_v^"acc" (s_(v h),theta_h)z_(v p h), $ <v10-bus-power>

$ sum_(p in P_ell)sum_v P_(v p h)^"dc"<=P_ell^"unit"I_(ell h), quad sum_(p in P_ell)sum_v z_(v p h)<=c_ell I_(ell h). $ <v10-bus-cabinet>

$I_(ell h)$ 表示该整机已经投运且可用。公交功率与公共、预约市政及企业功率按物理设备及接入点汇总后进入电网约束；共享上游电源不能分别给每条线路使用全部接入容量。上述随 SOC 变化的接收功率是物理模型；采用完整模式枚举时，应预先计算其可行功率轨迹与占位时间，主规划模型使用模式常数系数，不能把含状态依赖乘积的原式未经处理称为线性模型。

夜间补能任务 $q$ 的最早可占位时刻、最迟释放时刻分别为 $a_q,b_q$。设其实际占位区间为 $[t_q,f_q)$，物理端口分配变量 $y_(q p)$ 满足 $sum_p y_(q p)=1$。对不允许充电中断或更换充电枪的任务，同端口的两个区间不得交叠。其数学条件为

$ a_q<=t_q<f_q<=b_q, quad y_(q p)=y_(r p)=1 => (f_q<=t_r) or (f_r<=t_q). $ <v10-bus-order>

求解时可用两任务先后顺序二元变量与经窗口上界确定的有限常数线性化这一析取，或枚举完整占位模式。$f_q-t_q$ 由功率共享、SOC 接收曲线及插拔时间决定，不能在共享功率下降时仍沿用无共享条件下的固定时长。

调度展示可采用最早截止或最小松弛度作为优先规则。时刻 $t$ 的任务松弛度定义为

$ L_q (t)=b_q-t-H_q^"remain,min" (t), $ <v10-bus-laxity>

其中 $H_q^"remain,min"$ 是在车辆可接收及端口额定功率上界下完成剩余交付电量并释放车位的最短时间，单位 h。考虑 SOC 接收曲线时应积分计算，而不是只除整机功率。最小松弛度规则只提供排序候选，不能证明共享设备下所有发车都可行；最终仍逐车核验截止 SOC、占位冲突和上游负荷。

固定初始电量后，重复代表日使用 $e_(v,"end")=e_(v,"start")$，或将真实连续日期的末电量连接至次日初电量。周期闭合时，由@v10-vehicle-energy 得到

$ eta_v sum_(h,p)P_(v p h)^"dc"Delta h=sum_h E_(v h)^"run". $ <v10-bus-closure>

因此每天不能免费重置为满电。事件记录也不能仅显示每次发车前电量合格而忽略该电量从何时、何处补入。市政与企业预约任务可复用同一结构，替换各自作业窗口、储备与截止条件。

=== 多线路场站共享与可靠性校核
设 $b_(v j h)$ 表示车辆 $v$ 在站点 $j$ 占用专用充电位置，则
$ sum_v b_(v j h)<=n_j^"bus", quad 0<=P_(v j h)^"bus"<=overline(P)_v^"acc" b_(v j h). $ <busports>
其中 $b$ 为二元变量，且 $sum_j b_(v j h)<=1$。公交总充电功率 $P_(v h)^"bus"=sum_j P_(v j h)^"bus"$；设备限制 $sum_v P_(v j h)^"bus"<=P_j^"bus,installed"$ 仅采用已投运功率。接入点 DC 总负荷为 $P_(j h)^"dc"=sum_(q in.not Q_B,alpha in cal(P)_q^"dc":j(alpha)=j)p_(q alpha h)x_(q alpha)+sum_v P_(v j h)^"bus"$，代入@powerbalance；专网公交不重复生成普通请求。

设 $P_j^"bus"$ 为站点兼容的公交端口集合。站级变量不是另一套独立负荷，必须满足
$ P_(v j h)^"bus"=sum_(p in P_j^"bus")P_(v p h)^"dc", quad b_(v j h)=sum_(p in P_j^"bus")z_(v p h). $ <v11-bus-level-link>
$ n_j^"bus"=sum_(k in K_j^"bus")n_(j k t omega), quad P_j^"bus,installed"=sum_(k in K_j^"bus")P_k m_(j k t omega). $ <v11-bus-installed-capacity>
$K_j^"bus"$ 为已通过公交接口及并充条件筛选的设备类型，逐机共享约束继续有效。使用独立公交功率时，公共模式求和排除公交请求；使用完整公交模式时，全部公交负荷由模式计算，不再另加独立公交功率。

公交固定初始电量 $e_(v,"start")=B_v s_v^"init"$，重复代表日周期闭合满足 $e_(v,"end")=e_(v,"start")$，或显式连接连续日期。不能每天免费重置满电，也不能让同一车在多个站并充。
充电变量只在经时刻表与车辆 block 确认的窗口生成，且所有线路车辆共享该场站端口与功率容量。由线路扩展到城市网络的关键，是跨线路同时占用和共享上游配电约束。单条线路分别最优的结果叠加，可能产生设备冲突或馈线过载。

车辆故障、设备停机或寒冷日能耗上升，应通过可靠性情景检查发车任务是否仍可完成。若备用端口或功率不足，报告违约任务与最低扩容资源；不能用“公交服务率 90%”允许若干发车被省略。公交准点和应急保障优先于公共网络中的可延期请求。

=== 市政作业保障与应急储备约束
对下一作业任务 $r$，设常规最低车载储备为 $B_v s_v^"min"$，为应急任务保留的附加能量为 $R_(v r)^"emg"$，则

$ e_(v r)^"dep">=E_(v r)^M+B_v s_v^"min"+R_(v r)^"emg", quad e_(v h)>=B_v s_v^"min"+R_(v h)^"emg". $ <v10-municipal-reserve>

附加应急储备指尚未启动的后续应急任务。当前应急一旦启动，其耗能进入运行项，相应下调待保留应急量，允许车辆使用该储备；不把已经启动的同一任务再次保留一份能量。附加应急储备按最大可信应急任务或规定响应范围估计，不能与最低 SOC 储备重复计价。市政基地可用夜间长窗口补能，临时补能只在许可节点生成；需要应急优先时，约束相应保留端口与可用电量。应急发车任务的覆盖与截止时刻为硬约束，不允许通过较小未服务罚款放松。应急储备高于有效容量的情景应明确报告资源不足。

=== 大宗与重型货运任务及补能可行性
重型货运分为本地运输任务与排除本地重复后的外部过境任务，不将两种规模直接相加为本地保有量。设任务 $r$ 的货物质量为 $M_r^"cargo"$，车辆有效承载上限为 $M_v^"payload"$，单位 t；$L_(v r)$ 为实际载荷、道路与温度工况下的运行里程。承运及补能需满足

$ M_r^"cargo"<=M_v^"payload", quad e_(v r)^"dep">=E_(v r)^"until-charge"+R_v^C. $ <v11-heavy-task-feasibility>

货物可分批运输时先生成满足车辆承载上限的车次，不用一个超载任务配给多辆车后仍称为单车任务。货运耗能包括载荷相关行驶、空驶、冷链或作业辅助，已计入单位里程电耗的部分不再重复扣除。外部长途多次补能采用顺序请求和连续 SOC；入口统计中已标为充电车次的流量不再乘一次补能触发概率。

对请求 $q$ 与候选点 $j$，设 $A_(g(q),j)$ 为访问许可，$F_(v(q),j)$ 为车身、转弯、承载路面及进出通行条件指示，$chi_(v(q),k)$ 为接口和电压电流兼容指示。只保留三项均为 1 的模式，并满足额外绕行、司机停车或休息窗口及订单截止。端口额定功率、车辆 SOC 接收曲线和整机功率分配共同决定实际供电轨迹；不能把轻型配送的接口、车位或接收功率沿用于大宗货运。

=== 车队预约与公共设施的资源协调
市政和企业车队可在具备访问权限的情况下使用公共站，但预约容量应从同一设备可用能力中扣除。模型可以为开放用户保留部分能力，同时为预约任务设置硬窗口。公交设备通常保持专用，公交与公共网络的主要耦合来自同场地电源和共享馈线，而不是任意跨车型充电枪位替换。

对于弹性私家车请求，调度可在离场前移动开始时刻；出租请求的容忍度较小，需要限制延迟。将弹性与刚性任务放在同一功率平衡中，可以量化移峰对扩容投资的节约，同时确保刚性任务不被挤出。

== 站级设备容量与物理资源校核
=== 充电枪占位与整机共享功率配置
每一时段所有尚在服务中的请求共同占用端口：
$ sum_(q,alpha: j(alpha)=j,k(alpha)=k) o_(q alpha h)x_(q alpha) <= n_(j k t omega). $ <occupancy>
最大并充数和整机功率分别限制。对单机 $ell$，
$ sum_(q,alpha:ell(alpha)=ell)o_(q alpha h)x_(q alpha) <= c_k xi_(j ell t omega), $ <concurrency>
$ sum_(q,alpha:ell(alpha)=ell)p_(q alpha h)x_(q alpha) <= P_k xi_(j ell t omega). $ <shared>
预编号物理设备 $ell$ 的投运指示 $xi$ 为二元变量，且 $sum_(ell:k(ell)=k)xi_(j ell t omega)=m_(j k t omega)$。新址设备满足 $xi_(j ell t omega)<=Y_(j t omega)$，$Y$ 为累计已投运站址。模式指定物理端口 $p$，每端口逐时满足 $sum_(q,alpha:p(alpha)=p)o_(q alpha h)x_(q alpha)<=xi_(j ell t omega)$；未安装端口的右侧改为其安装指示。端口数为安装指示之和，接口不兼容模式不生成，最大并充数与物理接口总数分别限制。
若采用相同设备池聚合，可先以 $c_k m_(j k)$ 与 $P_k m_(j k)$ 约束总量，再对具体设备执行模式分配校核；聚合可行并不自动保证每台设备接口和端口分配可行。接口类型、功率共享策略及不可同时使用的接口组合应在逐机模式中处理。

这一表达保留多接口设备的共享总功率，避免以接口数倍乘整机额定能力。充电需求是否必须采用快充，由停驻窗口、接收曲线和服务要求内生决定；高功率设施比例只有在政策或项目要求明确时才作为外生约束，不应以任意比例替代实际快充需求。

// 插入分车型选址配置章，位于车队运行需求之后；复用通用设备、电网与成本约束。

=== 逐机并充、物理端口与可用状态
对于物理整机 $ell$，投运指示为 $xi_(j ell t omega)$，且 $sum_(ell:k(ell)=k)xi_(j ell t omega)=m_(j k t omega)$。模式指定整机 $ell(alpha)$ 与物理端口 $p(alpha)$，则每时段

$ sum_(q,alpha:p(alpha)=p)o_(q alpha h)x_(q alpha)<=I_(p t h omega), $ <v11-fleet-physical-port>

$ sum_(q,alpha:ell(alpha)=ell)o_(q alpha h)x_(q alpha)<=c_(k(ell))xi_(j ell t omega), $ <v11-fleet-unit-concurrency>

$ sum_(q,alpha:ell(alpha)=ell)p_(q alpha h)x_(q alpha)<=P_(k(ell))xi_(j ell t omega). $ <v11-fleet-unit-power>

$I_(p t h omega)$ 是该端口已经安装、整机已投运且当时可用的二元指示。设安装指示为 $i_(p t omega)^"inst"$，外生技术可用指示为 $a_(p h omega)^"avail"$，所属整机投运指示为 $xi$，则可用状态的逻辑联动为

$ I<=i^"inst", quad I<=xi, quad I<=a^"avail", quad I>=i^"inst"+xi+a^"avail"-2. $ <v11-fleet-port-availability>

本式略去相同索引，所有指示均为二元量。$c_k$ 为单机最大并充数，$P_k$ 为单机总 DC 输出，$o$ 覆盖整个占位过程。同一站址或整机许可同时服务多个用途时，上述求和包含全部实际使用该物理资源的请求，不能分别为公交、市政或货运重复使用整机全功率。单车每时段最多占用一个受电端口，完整模式同时满足该条件；已通过逐车功率模型记录的同一任务不再以模式负荷重复加入。

=== 从站址到端口数量与功率配置的校核
站址确定后，对候选设备规格生成满足车辆接收曲线与停驻窗口的完整模式。对连续独占 DC 充电，供电与占位时间分别为
$ H_q^"power"=B_v/eta_v integral_(s_q^"init")^(s_q^"tar") 1/(P_v^"dc" (s)) dif s, quad H_q^"occ"=H_q^"power"+H_q^"setup"+H_q^"release". $ <v10-case-duration>
其中功率函数采用车辆与端口共同允许的交付功率；多车共享时，应由事件功率轨迹积分重新计算，而非继续沿用独占时间。操作及离场期间即使功率为零也可能占用车位。若任一请求的最短占位时间大于可用窗口，应调整补能机会或车型任务，不用无穷大设备功率掩盖不兼容条件。

长度为 $H_j$ 的同质可用窗口中，配置所需的占位与能量下界为
$ n_j^"port">=ceil(frac(sum_(q in Q_j)H_q^"occ",H_j)), quad P_j^"dc,installed">=frac(sum_(q in Q_j)E_(q,alpha(q))^"dc",H_j). $ <v11-configuration-bounds>
上述 $Q_j$ 对应已选定的 DC 请求与模式；电量采用实际模式交付 $E_(q,alpha(q))^"dc"$。若未选模式而采用基准电量，只形成较弱筛查下界，不能作为最终配置。AC 单独用其输出侧电量与功率构造同类必要条件。这些是必要条件。不同到达和截止窗口、接口、共享整机及上游负荷可能使下界配置仍不可行。最终配置在模式分配或事件模型中逐时校核，按“候选规格—请求分配—共享功率—窗口和电网检查—增量配置”的顺序迭代；第 6 章给出评价状态和一致性判据，应用章给出确定性配置对照。

== 场地与供电工程约束
=== 分类车位与完整场地适配
重型站址的完整场地要求进入同一用地约束。令 $n_(u j)^"bay"$ 为逐车型可用车位数，$A_(u j)^"bay"$ 为对应车位面积，$A_j^"cabinet"$、$A_j^"access"$、$A_j^"electric"$ 和 $A_j^"safety"$ 分别为充电机柜、通行、其他配电设备和必要安全区域，则

$ A_j^"site">=A_j^"cabinet"+sum_u A_(u j)^"bay" n_(u j)^"bay"+A_j^"access"+A_j^"electric"+A_j^"safety". $ <v11-heavy-site-area>

这些区域按不重叠分区定义；可共享通道按区域并集计一次。

仅有机柜底面积不能用于判定重型货运场站可建。

场地面积 $A_j^"site"$ 采用核验后的可用地块面积参数；若以可租购面积作为决策，还须满足 $A_j^"site"<=overline(A)_j^"available"$。各区域并集包含机柜占地，不允许通过无限扩大面积使候选点可行。对物理端口预先指定车位 $beta(p)$，仅为车辆与该车位适配的模式生成访问边；端口安装还需该车位已建且可用。多个端口可对应同一车位时，增加
$ sum_(q,alpha:beta(alpha)=beta)o_(q alpha h)x_(q alpha)<=I_(beta t h)^"bay". $ <v11-physical-bay>
$I^"bay"$ 为该物理车位已建、许可及当时可用的二元指示。重型任务不能因场地总车位充足而占用不适配的小车车位。

=== 分类负荷汇总与交流侧电力平衡
公交、市政及企业模式的直流输出按整机汇总后，与公共车辆负荷一起进入站级功率平衡。记 $cal(P)_q^"dc"$ 为 DC 模式集，$cal(L)_j^"dc"$ 为站点 DC 整机集；使用完整模式时，对每台物理整机仅求和一次：

$ P_(j ell h)^"dc"=sum_(q,alpha in cal(P)_q^"dc":j(alpha)=j,ell(alpha)=ell)p_(q alpha h)x_(q alpha). $ <v11-fleet-grid-load>

$ P_(j h)^"imp"+P_(j h)^"gen"+P_(j h)^"dis" &=sum_(ell in cal(L)_j^"dc") P_(j ell h)^"dc"/eta_ell \
&quad+P_(j h)^"ac,in"+P_(j h)^"aux"+P_(j h)^"ch". $ <v11-fleet-grid-interface>

其中 $P_(j h)^"ac,in"=sum_(k in K^"ac")P_(j k h)^"ac,in"$，每类 AC 设备的输入按其送车电量与线路效率单独计算，不加入 DC 整机求和。

设备效率按 AC/DC 口径输入，车载效率已用于任务所需 DC 电量，不能在此再次折算同一车辆损耗。采用独立的公交逐车调度变量时，其功率替代对应公交模式求和项，两种表达选其一。允许 AC 补能的设施另列送车 AC 负荷，不用 DC 效率误折算普通 AC 桩。所有站点按实际接入点、馈线、变电站与节点归属汇总，并沿用有功、无功、视在容量、电压和线路限额；公交和重型货运的大功率需求不能仅以日电量除工作小时校核。

设站点直流输出负荷为 $P_(j h)^"dc"$、站内辅助负荷为 $P_(j h)^"aux"$，本地发电为 $P_(j h)^"gen"$，则在不向电网反送电的条件下
$ P_(j h)^"imp" + P_(j h)^"gen" + P_(j h)^"dis" &=sum_(k in K^"dc")P_(j k h)^"dc"/eta_k \
&quad+sum_(k in K^"ac")P_(j k h)^"ac,in"+P_(j h)^"aux"+P_(j h)^"ch", quad P_(j h)^"imp">=0. $ <powerbalance>

=== 接入点、馈线与变电站容量
#block(breakable: false)[
当不同设备效率不同，应先逐设备折算再求和。视在容量校核为
$ (P_(j h)^0+P_(j h)^"imp")^2+(Q_(j h)^0+Q_(j h)^"imp")^2 <= (overline(S)_(j t omega))^2. $ <sitegrid>
]
其中 $overline(S)$ 为已投运接入容量总限额，$P^0$ 与 $Q^0$ 为接入点其他背景负荷。按 $overline(S)_(j t omega)=overline(S)_(j 0)+sum_c sum_(tau<=t-L_c) Delta S_(j c)z_(c tau omega)$ 累计扩容，上游工程采用同样工期规则。固定功率因数近似为 $P_(j h)^0+P_(j h)^"imp" <= "pf"_j overline(S)_(j t omega)$。输入已是保守有功余量时，直接限制新增购电而不重复扣背景。厂家输入 kVA 不等于有功 kW，不能直接推导效率。

同馈线与同变电站必须叠加既有背景负荷：
$ (P_(b h)^0+sum_(j in J_b)P_(j h)^"imp")^2+(Q_(b h)^0+sum_(j in J_b)Q_(j h)^"imp")^2 <= (overline(S)_b)^2. $ <feeder>
$ (P_(s h)^0+sum_(b in B_s)P_(b h)^"EV")^2+(Q_(s h)^0+sum_(b in B_s)Q_(b h)^"EV")^2 <= (overline(S)_s)^2. $ <transformer>
背景容量已扣除得到“可用余量”时，不能再重复扣除背景负荷。站点扩容不自动增加馈线及变电站容量，只有明确对应的工程投运后才能改变上游限额。多个交通分区可能共享同一馈线，模型应通过 $J_b$ 与 $B_s$ 保留这一空间耦合。

=== 站点无功来源与节点负荷口径
对于获得拓扑、阻抗与节点负荷的径向配电网，可进一步建立有功、无功节点平衡和电压、线路电流约束。以下为忽略线路损耗的线性化潮流及电流限额模型，略去相同的年份、代表日及情景索引；站级功率与已有容量约束共用同一负荷输入。电气节点记为 $zeta,upsilon,psi in cal(N)^"grid"$，支路从父节点 $zeta$ 指向子节点 $upsilon$，避免与具体车辆 $v$、车型子类 $u$ 混用。

首先确定充电负荷的无功来源。$Q_(j h)^"imp"$ 是研究充电设施在接入点形成的净无功需求，单位 kvar，正值表示从电网吸收；它不包含前文的其他背景无功 $Q_(j h)^0$。设 $P_(j k h)^"dc"$ 为站点第 $k$ 类已投运设备的总 DC 输出，$eta_k$ 为其 AC/DC 效率；设备交流输入侧的功率因数为 $"pf"_(j k h) in (0,1]$，$kappa_(j k h)=sigma_(j k h)tan(arccos("pf"_(j k h)))$，其中 $sigma=1$ 表示感性吸收，$sigma=-1$ 表示容性注入。功率因数必须采用交流输入侧的实测值或保证规格，不能由额定 kVA 与额定 DC kW 的比值直接推定。站点无功平衡为

$ Q_(j h)^"imp" &=sum_(k in K^"dc") kappa_(j k h)P_(j k h)^"dc"/eta_k \
&quad+sum_(k in K^"ac")kappa_(j k h)P_(j k h)^"ac,in"+Q_(j h)^"aux" \
&quad -Q_(j h)^"gen"-Q_(j h)^"ess". $ <v10-station-reactive>

$Q^"aux"$ 是站内辅助设备无功，$Q^"gen"$ 与 $Q^"ess"$ 分别为发电和储能逆变器向交流侧注入的有符号无功，正值表示注入；储能充、放电的有功仍沿用前文 $P^"ch",P^"dis"$。没有经技术条件确认的无功调节能力时，基线取 $Q^"gen"=Q^"ess"=0$，$Q^"aux"$ 按实测值或辅助设备固定功率因数计算，不能作为自由变量任意抵消背景无功。允许逆变器提供无功支撑时，需同时设置其已投运视在容量和实际控制限额，例如 $(P^"gen")^2+(Q^"gen")^2<=(overline(S)^"gen")^2$ 与 $(P^"dis"-P^"ch")^2+(Q^"ess")^2<=(overline(S)^"ess")^2$，并限制未投运设备的有功与无功均为零。视在容量由实际已投运设备额定 kVA 与建设变量确定，不是可无成本无限增加的自由参数。

对没有本地发电、储能有功抵消及可调无功补偿，且已确认整体接入点功率因数保持固定的简化站点，也可用下式替代上式：

$ Q_(j h)^"imp"=kappa_j P_(j h)^"imp", quad kappa_j=sigma_j tan(arccos("pf"_j)). $ <v10-fixed-site-pf>

此时 $"pf"_j$ 是所研究充电设施整体交流侧功率因数。存在本地发电或储能抵消购电有功时，设备输入功率因数一般不等于净购电功率因数，应采用逐设备无功平衡，避免购电有功趋零时错误地把设备无功也设为零。前文以 $P^0+P^"imp"<="pf"_j overline(S)$ 进行筛查的简式，仅在 $"pf"_j$ 是整个接入点总负荷的功率因数或有效保证下界时成立；否则仍使用有功、无功共同决定的视在容量约束。

若已有设施具有可信的分时净无功测量，可将存量充电设施的无功作为外生参数，新增设备按保证功率因数计算。例如在存量运行轨迹已知、且发电与储能基线无功为零的条件下，

$ Q_(j h)^"imp"=overline(Q)_(j h)^"existing,EV"+sum_(k in K^"dc") kappa_(j k h)P_(j k h)^"new,dc"/eta_k+sum_(k in K^"ac")kappa_(j k h)P_(j k h)^"new,ac,in"+Q_(j h)^"new,aux". $ <v10-measured-site-q>

其中实测参数只覆盖已经包含的存量设施，不能同时再加一遍其设备无功；新增部分不包含在该参数中。若测量包含其他建筑背景负荷，须先分离背景；若未来调度改变存量运行轨迹，则重新生成无功响应参数或使用逐设备模型，不能将历史固定时序当作随任意调度仍成立的常数。上述三种站点无功表达按数据口径选择其一，不叠加使用。

每个充电接入点只映射到一个电气节点。设 $J_upsilon^"node"$ 为节点 $upsilon$ 所属站点集合，$P_(upsilon h)^"0,node"$、$Q_(upsilon h)^"0,node"$ 为该节点不包含模型所研究充电设施的背景负荷。取三相一致的功率基值 $S^"base"$，将 kW、kvar 和 kVA 按一致的数值基准换算为标幺值，节点净负荷为

$ p_(upsilon h)^"pu"=(P_(upsilon h)^"0,node"+sum_(j in J_upsilon^"node")P_(j h)^"imp")/S^"base", $ <v10-grid-node-p>

$ q_(upsilon h)^"pu"=(Q_(upsilon h)^"0,node"+sum_(j in J_upsilon^"node")Q_(j h)^"imp")/S^"base". $ <v10-grid-node-q>

站点已包含的车辆充电、辅助、储能及本地发电均通过净接入功率进入节点；不得再把这些设备在同一节点负荷中分别加一次。无有功反送场景沿用 $P_(j h)^"imp">=0$，本地发电与储能输出用于站内消纳，必要时限制发电输出；无功符号仍由实际吸收或注入决定，不额外强制为正。若基准节点测量已经包含模型中的既有充电站，应先扣除其基准负荷，再将统一调度所得的站点净功率加入。

=== 径向潮流与电压电流限额
支路有功、无功潮流分别为 $P_(zeta upsilon h)^"pu"$、$Q_(zeta upsilon h)^"pu"$；$cal(C)(upsilon)$ 为子节点集合。两类节点平衡均需满足：

$ P_(zeta upsilon h)^"pu"=sum_(psi in cal(C)(upsilon))P_(upsilon psi h)^"pu"+p_(upsilon h)^"pu", $ <distflow>

$ Q_(zeta upsilon h)^"pu"=sum_(psi in cal(C)(upsilon))Q_(upsilon psi h)^"pu"+q_(upsilon h)^"pu". $ <v10-grid-reactive-balance>

定义 $U_(upsilon h)$ 为电压幅值的标幺平方，支路电阻、电抗分别为 $r_(zeta upsilon)^"pu"$、$x_(zeta upsilon)^"pu"$。电压降近似为

$ U_(upsilon h)=U_(zeta h)-2 dot (r_(zeta upsilon)^"pu"P_(zeta upsilon h)^"pu"+x_(zeta upsilon)^"pu"Q_(zeta upsilon h)^"pu"). $ <v10-grid-voltage-drop>

上级供电节点 $zeta_0$ 的电压平方 $U_(zeta_0 h)$ 固定为其给定运行值。允许的电压幅值下、上界为 $underline(V)^"pu",overline(V)^"pu"$，则

$ (underline(V)^"pu")^2<=U_(upsilon h)<=(overline(V)^"pu")^2. $ <voltage>

若已知支路允许电流标幺值 $overline(I)_(zeta upsilon)^"pu"$，线路电流限额为

$ (P_(zeta upsilon h)^"pu")^2+(Q_(zeta upsilon h)^"pu")^2<=U_(zeta h) dot (overline(I)_(zeta upsilon)^"pu")^2. $ <v10-grid-thermal>

右侧电流上限是给定参数，电压平方是变量，因此该约束可写为旋转二阶锥；这里的线性化功率平衡忽略了线路损耗，仍须在获得完整参数后进行交流潮流回代。支路电流、阻抗、电压和功率采用同一三相标幺体系，不能把原始 kW 与标幺阻抗直接相乘。

节点模型与前文馈线、变电站容量筛查使用一致汇总。定义

$ P_(b h)^"EV"=sum_(j in J_b)P_(j h)^"imp", quad Q_(b h)^"EV"=sum_(j in J_b)Q_(j h)^"imp". $ <v10-grid-feeder-aggregate>

$J_b$ 为馈线实际供电站点，$B_s$ 为变电站所属馈线；径向归属下，同层集合不重复包含一个接入点。馈线背景 $P_(b h)^0,Q_(b h)^0$ 从其下游节点背景汇总，变电站背景 $P_(s h)^0,Q_(s h)^0$ 从其所属范围的背景汇总。变电站约束使用 $P_s^0+sum_(b in B_s)P_b^"EV"$，不再另加已经进入 $P_s^0$ 的馈线背景；无功同理。节点潮流已逐站加入负荷时，不将馈线或变电站汇总再次作为节点负荷。容量筛查是同一负荷的不同层级约束，不是将同一负荷多次叠加。

该模型需要节点归属、背景时序、输入侧功率因数或可信无功测量、支路阻抗、上级电压及电流限额。参数欠缺时只报告容量条件筛查，不以此宣称实际电压、保护配合或故障可靠性已经验证。

=== 储能与本地发电协同约束
储能电量按时段递推：
$ H_(j,h+1)=H_(j h)+eta^"ch" P_(j h)^"ch" Delta h-P_(j h)^"dis" (Delta h)/eta^"dis". $ <ess>
$ H_j^min<=H_(j h)<=H_j^max, quad 0<=P_(j h)^"ch"<=overline(P)_j^"ch" beta_(j h), quad 0<=P_(j h)^"dis"<=overline(P)_j^"dis" dot (1-beta_(j h)). $ <essbounds>
$beta$ 为二元变量，避免同时充放电。代表日采用周期终端条件 $H_(j,"end")=H_(j,"start")$，或将季节间电量传递明确建模，不能凭空使用起始储能。电池衰减成本按吞吐量或循环寿命折算，容量与功率投资分别计价。
储能上、下限分别为 $s^"max"K_j^E$ 和 $s^"min"K_j^E$，充放电功率不超过已投运 $K_j^P$。储能与发电容量按建设工期累计，并受站址、场地及预算限制；资本成本包含每 kWh 能量容量和每 kW 功率容量，避免使用未建设储能。基线不考虑退役，引入退役须同步更新累计资产与残值。

本地光伏等发电满足
$ 0<=P_(j h)^"gen"<=K_j^"gen" gamma_(j h), quad K_j^"gen"<=overline(K)_j^"site". $ <generation>
其中 $gamma$ 是地点和季节相关的发电曲线，场地限额由屋顶、遮挡、土地和工程许可确定。冬季高需求与光伏低出力可构成相关情景，不能假设发电峰与充电峰始终重合。允许反送电时需另设出口容量、购售电互斥及并网条件；应急发电也需满足实际可用性和成本。

建设结果应输出各年站址、整机、端口、各类可用车位、接入扩容、储能发电及任务完成证据。性能核验检查逐车发车或作业截止、连续 SOC、端口冲突、功率共享和上游负荷；经济评价用同一资产、实际交付与购电轨迹计算。未知电网参数时只报告条件容量筛查，不称为真实电压或可靠性验证。上述模型可由后续事件评价程序执行，但本节不生成或宣称已经开展的随机仿真结果。

#pagebreak()

== 本章小结

本章建立多期站址、投运年份、整机、公共充电枪、接入扩容、储能和本地发电的一体化配置模型，并把分类服务门槛、专用车队硬任务、整机共享功率、场地和上游电力边界纳入同一可行性校核。模型向第 6 章输出可实施的资产、逐时交付与购电轨迹；若任务窗口或电力边界不可满足，则输出不可行任务及所需资源，而非以惩罚项掩盖。§7.3 的分类能力池与建设时序筛查、§7.4 的共享功率、公交端口和工程条件算例展示了这些约束的应用，

= 充电服务性能与全生命周期经济评价模型
== 充电服务与运行过程评价
=== 分类服务效率与充电枪、能量利用率
站点性能至少包含完成会话率、交付电量率、平均及分位等待时间、充电完成时长、技术可用率、充电枪占用率和能量利用率。端口占用率为
$ U_j^"port"=sum_(d,h,q,alpha:j(alpha)=j)w_d o_(q alpha h)x_(q alpha)Delta h/(n_j H_j^"avail"). $ <portutil>
其中 $H_j^"avail"$ 为年度每端口允许服务小时数；不同端口可用时间不同则在分母逐端口求和。能量利用率为 $U_j^E=E_j^"sold"/(sum_k P_k m_(j k)H_(j k)^"avail")$。设备停机对技术可用率单独报告，不能通过缩小可用时间分母掩盖设备故障。端口占用包含插拔和停留，能量利用率仅计算交付电量，两者不应混用。

平均输出功率与充电效率分别表示 $E^"sold"/H^"charging"$ 和设备直流交付电量/设备 AC 输入电量，二者也不等于利用率。全网利用率按能力加权汇总；将低利用率站的请求转移到高利用率站可能改善局部收入，却恶化可达性，不能将单站指标优化等同于网络改善。

=== 站级排队指标与模型适用条件
当一个服务池具有相同接口、近似同质服务率，且满足独立泊松到达、指数服务时间、稳态和共享功率不绑定条件时，可用 #box[M/M/c] 近似进行初步定容。设到达率 $lambda$、单端口服务率 $mu$、可并行端口数 $c$，利用强度为 $rho=lambda/(c mu)<1$。Erlang C 公式为
$ C(c,a)=frac(a^c/(c!(1-rho)),sum_(ell=0)^(c-1)a^ell/ell!+a^c/(c!(1-rho))), quad a=lambda/mu. $ <erlang>
$ E[W_q]=C(c,a)/(c mu-lambda), quad Pr(W_q>w)=C(c,a)exp[-(c mu-lambda)w]. $ <wait>
尾概率约束能够表达“等待超过十分钟的比例”，比只限制平均等待更能反映出租用户体验。服务率必须由实际接收功率、单次补能电量和占用时间得到，不能由整机铭牌功率直接推导。

对于非平稳到达、混合车型、预约、公交同步补能、共享功率下降或离队行为， #box[M/M/c] 的假设不成立，应使用非平稳或一般服务分布模型，并进行逐事件验证。本文的解析案例仅检验负荷均衡机制，不声称替代真实站级性能仿真。完整性能验证所需的输入、事件与输出见附录。

=== 邻站分流与跨区需求守恒
用户对邻站的选择受到行驶时间、预期等待、费用、接口与可靠性的影响，可用广义成本
$ c_(q j)^"user"=V_g^"time" dot (tau_(q j)+E[W_(q j)])+p_j E_(q j)^"meter"+V_g^"charge" t_(q j)^"charge". $ <usercost>
其中 $V_g^"time"$ 为绕行及等待的时间价值，$V_g^"charge"$ 为充电时间中无法同时开展原定活动的机会成本系数，均为 货币单位/h；$p_j$ 为 货币单位/kWh，时间统一为 h。$E_(q j)^"meter"$ 为候选地点及模式对应的实际计费电量，DC 与 AC 按各自交付口径；绕行导致的新增交付同样计入费用。长驻留私家车与出租车分别取值，不将全部驻留时间计作额外损失。概率选择或最小成本分配必须与站点排队结果迭代：分配改变到达率，到达率改变等待，新的等待再影响选择。用固定等待一次分配后即结束，会忽略站间反馈。需要保持请求守恒及最大绕行条件，并在收敛后重新检查容量和接口。

跨区年服务量分别定义为
$ F_(a a')^N=sum_d w_d sum_(q in Q_a,alpha:j(alpha) in J_(a'))x_(q alpha), $ <crossn>
$ F_(a a')^E=sum_d w_d sum_(q in Q_a,alpha:j(alpha) in J_(a'))E_(q alpha)^"dc" x_(q alpha). $ <crosse>
两者单位分别为次/年与 kWh/年；电量式按 DC 模式统计，AC 交付采用对应 $E_(q alpha)^"ac"$ 单列，不用基准电量替代实际交付。区际需求联系不等同于新增配电联络线，电力跨站耦合仍由实际馈线拓扑决定。一个站关闭时，邻站可承接量、额外绕行和新的等待尾概率可用于评估网络冗余。

=== 充电事件状态、受电功率与里程评价
本研究给出可执行的微观评价模型及输入输出规范，评价对象是已经生成的分类请求与站点配置。它为后续平台提供事件和状态更新规则，本节不报告未开展的随机仿真结果。事件时间记为 $tau_n$，相邻事件间隔 $Delta tau_n=tau_(n+1)-tau_n$，单位 h。事件至少包括车辆到达、进入队列、预约确认、占位、开始供电、接收曲线分段切换、功率再分配、充电完成、释放端口、超时放弃、任务发车、故障及恢复。

车辆状态取行驶、等待、占位准备、供电、供电结束待释放、离场或放弃之一；端口状态取可用、占位、故障之一。记 $o_(q p n)$ 为占位指示，$u_(q p n)$ 为供电指示，则

$ u_(q p n)<=o_(q p n), quad u_(q p n)<=I_(p n)^"supply", quad sum_q o_(q p n)<=I_(p n)^"on", quad sum_p o_(q p n)<=1. $ <v10-event-occupancy>

端口投运指示 $I_(p n)^"on"$ 限制物理占位，正常供电指示 $I_(p n)^"supply"$ 同时包含投运与故障状态。插拔和操作期间可以有 $o=1,u=0$，故障也不自动释放停车位；车位需在实际脱离设备后释放。因此零输出并不等于端口空闲。不同车型的兼容与访问权限仍限制 $o$。

给定当前状态，车辆单口功率上界为 $r_(q p n)=min(P_p^"port",P_v^"acc" (s_(v n),theta_n))u_(q p n)$。对每台整机的有源请求，分配满足

$ 0<=P_(q p n)^"dc"<=r_(q p n), quad sum_(p in P_ell)sum_q P_(q p n)^"dc"<=P_ell^"unit"I_(ell n). $ <v10-event-sharing>

在整机内部无额外组间限制时，一种可复算的加权共享规则为

$ P_(q p n)^"dc"=min(r_(q p n),omega_q kappa_(ell n)), $ <v10-waterfill>

其中非负标量 $kappa_(ell n)$ 选择为使该机总输出等于可接受功率总和与可用整机功率二者的较小值；$omega_q>0$ 是明示的调度优先权重。同一接入点还需按设备 AC 输入、辅助负荷与储能状态校核上游限额；若接入点约束绑定，进一步调整整机输出，不能先分别分配全部额定功率后忽略总站超限。

在两事件之间，若分配功率保持常数，则交付与 SOC 更新为

$ E_(q,n+1)^"del"=E_(q n)^"del"+sum_p P_(q p n)^"dc"Delta tau_n, quad s_(v,n+1)=s_(v n)+eta_v sum_p P_(q p n)^"dc"Delta tau_n/B_v. $ <v10-event-update>

本式假设停车中的车载辅助耗能已包含在净车辆效率中；若另有未计入的车载辅助耗能，应从车载电量递推中另减 $E_(v n)^"aux,bat"$，不得同时重复扣除。此式只在车辆停车供电的事件区间使用；行驶区间按运行耗能更新。下一事件时刻取已知外生事件与最早目标能量完成、接收曲线切换或截止时刻的最小值，因此不得用过长步长越过目标 SOC 后继续交付。剩余电量为 $R_(q n)^"dc"=max(0,e_q^"tar"-B_v s_(v n))/eta_v$；常功率区间的候选完成间隔为 $R_(q n)^"dc"/(sum_p P_(q p n)^"dc")$，零功率时不生成该完成事件。剩余量基于该站实际到达后连续更新的储能和同一任务目标，不以原始基准需求提前终止；AC 事件将储能增量改为 $eta_v eta_v^"onboard"P^"ac"Delta tau$，其剩余送车电量再除车载转换效率。

同一时刻的事件批量更新资源：先累计上一事件区间能量，处理停止供电、故障状态及已经到期的实际释放，再登记到达和预约任务，随后选择可行占位及重新分配功率。公共请求可采用先到先服务；出租专用池按其规定排队；公交、应急及预约任务按硬截止和许可资源处理。调度优先权重不能替代发车硬约束。

设站点分类队列车辆数为 $Q_(g j n)$，新进入服务系统的到达数为 $A_(g j n)$（含零等待立即服务），本事件获准占位者为 $S_(g j n)$，放弃或转移出队者为 $L_(g j n)$，则

$ Q_(g j,n+1)=Q_(g j n)+A_(g j n)-S_(g j n)-L_(g j n), quad Q_(g j n)>=0. $ <v10-event-queue>

绕行转移应保留车辆唯一键与剩余电量，按新的行驶时间和耗能生成到达事件，不能在两站各生成一辆新车。到达另一站后，原来的分类服务阈值不变。排队、占位与任务服务分别统计，不能将私家车长驻留时间解释为出租车可容忍的等待。

若到站、开始占位、开始供电、停止供电及释放车位时刻分别为 $a_q,t_q^"occ",t_q^"power",f_q^"power",f_q^"release"$，则

$ W_q=t_q^"occ"-a_q, quad H_q^"power"=f_q^"power"-t_q^"power", quad H_q^"occ"=f_q^"release"-t_q^"occ". $ <v10-event-times>

@v10-event-times 的供电起止差表示首供电到末供电的历时；只有连续供电时才等于有效供电时长。暂停或故障情形采用
$ H_q^"power,active"=sum_n bb(1)(sum_p (P_(q p n)^"dc"+P_(q p n)^"ac")>0)Delta tau_n. $ <v10-active-charge-time>
每类分别报告等待均值、分位数和超过阈值比例，并报告放弃与未按期完成请求。只对已获服务车辆计算等待均值可能掩盖长等待放弃，应同时给出按原始到达样本计的成功服务率和超时比例。设备效率与车载储能效率按 AC、DC 分别计算，分别为 $(sum_q E_q^"del")/E^"AC,device"$ 和 $(sum_q E_q^"stored")/(sum_q E_q^"del")$；$E_q^"stored"$ 是由该次充电形成的车载储能增量，须剔除同期辅助消耗，不能用全日末、初储能净差替代。站内辅助电量另外进入购电。

“补充多少公里”由新增可用车载能量而非 DC 交付电量直接推导。在给定下一运行区段有效电耗 $epsilon_v$ 下，

$ Delta R_q=E_q^"stored"/epsilon_v. $ <v10-added-range>

不含同期辅助消耗时，DC 模式有 $E_q^"stored"=eta_v E_q^"del,dc"$，AC 模式有 $E_q^"stored"=eta_v eta_v^"onboard" E_q^"del,ac"$，车载转换损耗按模式计一次。$Delta R_q$ 单位为 km。若供暖、制冷或作业耗能需要单独扣除，则先从新增车载能量中扣除对应预测能量，再除以行驶电耗，并将结果限制为非负。该值为指定工况下的等效里程，不能解释为车型官方续航。公交及冷链车辆通常应同时展示下一任务能量余量，而不只显示公里数。

== 全生命周期经济评价
=== 全生命周期投资与场地成本边界
经济评价接收已经满足服务与运营约束的部署方案、逐年售电量、购电量和扩建付款表，独立生成运营商现金流。私家车、出租的服务费收入与专用车队的内部成本分别核算；公交的节约或运营保障不能直接虚构为售电收入。社会评价可另外加入用户时间和排放价值，但不能把同一收费同时计为社会成本和运营收入而重复求和。

一座站的资本支出按物理资产分解：
$ C_j^"cap" &= C_j^"land,buy"+sum_k c_k^"unit"Delta m_(j k)+C_j^"civil"+C_j^"connection" \
&quad +c^E K_j^E+c^P K_j^P+c^"gen"K_j^"gen". $ <v10-capex>
土地购买与同一地块的租赁现金流不能同时作为两套完整成本加入。已有场地资产可按增量成本或机会成本口径处理，但须在比较方案中一致。端口若已包含在整机采购价内，不再另付一次整机价；增设模块、通信、保护、计量和消防成本按合同边界分别计入。接电投资以项目报价和技术条件为依据，不用公众装机功率反推某站报价。

场地面积须考虑车辆及维护空间，不能只取柜体底面积。按不重复占用的几何区域计算
$ A_j^"site">=A_j^"cabinet"+sum_u A_(u j)^"bay"n_(u j)^"bay"+A_j^"access"+A_j^"electric"+A_j^"safety", quad n_j^"port"<=sum_u n_(u j)^"bay". $ <v10-land>
@v10-capex 的 $Delta m$ 为新增采购数量，存量设备不重复计采购费；@v10-land 的 $u$ 为车型子类，逐车型可用车位与模式同时匹配，不能仅以总车位判断重车可行。车位尺寸、转弯半径、出入口、变压器及安全间距须按具体车型与当地设计条件输入。若通道与检修空间允许共享，应计算区域并集面积，而不是机械累加重复地块。重型公交、市政和货运场站与小型乘用车采用不同车位和通行参数。

=== 每度电边际收益与盈亏平衡
#block(breakable: false)[
在设备效率、购售电价和单位变动成本近似恒定、无储能套利的简化条件下，单位 DC 售电的贡献毛利为
$ m_j^"margin"=p_j^"sell"-p_j^"buy"/eta_j-c_j^"var", quad "CF"_j^"op"=m_j^"margin" E_j^"sold"-p_j^"buy"E_j^"aux"-C_j^"fixed". $ <v10-margin>
]
价格按同一币种、基年及含税或未税口径输入。$m^"margin"$ 单位为 货币单位/kWh，$E$ 为 kWh/年，固定成本为 货币单位/年。$m^"margin"$ 是扣除变换损耗后的贡献毛利，未扣全部固定成本、资本回收与税费，不能称为每度电净利润。存在分时电价、储能或本地发电时，直接使用逐时购电现金流，不以一个平均效率替代实际损耗。

若 $m_j^"margin">0$，经营现金流非负所需年售电量和能量利用率下界为
$ E_j^"BE,op"=(p_j^"buy"E_j^"aux"+C_j^"fixed")/m_j^"margin", quad U_j^"BE,op"=E_j^"BE,op"/(P_j^"installed"H_j^"avail"). $ <v10-operating-break-even>
若 $m_j^"margin"<=0$，增加售电量不能弥补这一口径下的亏损，须改变价格、能源成本或配置。对于初始投资 $I_0$、寿命 $T$、无残值和无补贴的恒定年经营现金流，设年金现值系数为
$ "AF"(r,T)=sum_(t=1)^T (1+r)^(-t), quad E_j^"BE,NPV"=(p_j^"buy"E_j^"aux"+C_j^"fixed"+I_0/"AF"(r,T))/m_j^"margin". $ <v10-capital-break-even>
投资净现值为零的阈值高于仅覆盖经营成本的阈值。逐年负荷、换机、需量费和融资结构改变时应回到完整现金流，不能继续套用恒定年金式。

=== 全生命周期现金流与净现值
#block(breakable: false)[
按实际售电和购电量建立现金流：
$ "CF"_t &=sum_(c in {"AC","DC"})p_(t c)^"sell"E_(t c)^"sold"-p_t^"buy"E_t^"imp" \
&quad-C_t^"om"-C_t^"rent"-C_t^"maint"-C_t^"deg"+S_t-C_t^"cap". $ <cash>
]
$ "NPV"=sum_(t=0)^T "CF"_t/(1+r)^t+V_T/(1+r)^T. $ <npv>
收入依据实际交付电量，不能同时乘“等效满功率小时”和另一个代表相同负荷程度的利用率。购电包括变换损耗、辅助负荷与储能损耗。维护、通信、租金、税费、设备更新及残值应按同一价格年度和货币口径处理。

简单回收期为累计未折现净现金流首次覆盖初始投资的时点；折现回收期为累计折现现金流首次非负的时点。若分析期内不回收，应报告未回收，不截断为某个年限。接电补贴受适用地区的场地、资格、投运时间和分批支付条件影响，模型以资格指示参数限制补贴，并在实际支付年份计入，按实际规则核准各项补贴。

=== 回收期、补贴资格与分类成本
定义累计现金流 $V_n=sum_(t=0)^n "CF"_t$ 和累计折现现金流 $V_n^r=sum_(t=0)^n "CF"_t/(1+r)^t$。回收年份分别为
$ T^"pay"=min{n:V_n>=0}, quad T^"pay,disc"=min{n:V_n^r>=0}. $ <v10-payback>
集合为空时报告分析期内未回收。需要年内近似时，以首次转正年度的前一年缺口除以当年现金流线性插值，并明示近似。更长寿命并不自动改善项目，设备替换与残值必须同步处理。

#block(breakable: false)[
对符合项目资格的接电补贴，令 $a_j^"elig"$ 为资格指示，$C_j^"eligible"$ 为核准成本，$gamma_s$ 为补贴比例，$S^"max"$ 为单站上限，支付份额为 $delta_(j t)$：
$ S_(j t)=delta_(j t)a_j^"elig"min(gamma_s C_j^"eligible",S^"max"), quad sum_t delta_(j t)=1. $ <v10-subsidy>
]
实际资格、核准额与支付年份须由适用地区的申报规则和批复更新。 未取得资格时取 $a^"elig"=0$；补贴只进入实际到账年度，不从每个方案的初始投资中一概减半。

专用车队按年度服务任务分摊充电资产与电费。若 $E_g$ 为该类别 DC 交付量，其成本指标为 $L_g^"charge"=C_g^"annual"/E_g$，单位 货币单位/kWh；还应报告每车年成本及每班任务成本。共同场地的固定成本可按峰值预约容量或可归因增量分摊，并同时给出分摊规则敏感性。不同规则改变分类利润，不改变站点总现金流。

=== 参数区间、情景稳健性与同条件对比
参数接口覆盖分类规模、公共补能比例、里程、电耗、充电频率、接收曲线、交通时间、车位及访问许可、设备报价、分时电价、场地成本、接电余量和建设工期。未知参数应保留可追踪的区间，不能以具体城市名义掩盖研究假设。对连续参数 $theta_k$，可报告局部弹性
$ "Elas"_k=(theta_k/Y)(partial Y)/(partial theta_k). $ <v10-elasticity>
当站数、设备数或任务可行性跳变时，使用单侧差分及阈值表，不能用平滑弹性掩盖整数跃迁。私家车公共比例、出租电动化比例、冬季接收功率与馈线余量宜进行联合压力测试，而不只逐个改变参数。

服务保障采用在各规定情景下均可行的建设配置，经济稳健性可用最差净现值或期望净现值及下行风险评价：
$ max_z min_(omega in Omega) "NPV"(z,omega), quad z in cal(Z)^"service-feasible". $ <v10-robust-economic>
此式为可选风险偏好，不替代前文全寿命成本目标；实际使用时只选一个清楚的主目标，并保留其他指标为约束或对照。经验热点布局、分类规划及邻站分流在相同需求、候选地、能力、价格和服务门槛下比较，报告等待、绕行、投资和上游峰值，避免用不同输入制造优势。

== 方案比较、分层求解与一致性校核
=== 对比方案与评价逻辑
经验式基准应在相同候选场地、需求、存量资产、服务约束、预算和价格假设下建立，可采用按交通热点顺序扩建的规则。对比至少报告总投资、全寿命成本、服务率、可达性、站间利用率离散度、等待尾概率、公交任务完成与上游峰值功率。容量或服务不同的方案不能仅凭单站回收期进行优劣判断。

“提高利用率、降低基础设施成本并改善可达性”是一项需要数据证明的联合结果，不能预先保证。应通过服务约束、预算比较和 Pareto 权衡检查是否成立；若只有等待与均衡改善，则结论限定为该两项。固定总能力且服务电量不变时，全网平均能量利用率不会因邻站分流自动上升。

=== 传统基准的定义与公平比较口径
为使对照方法可复核，本文分别构造总量经验定容、逐枪独立功率计时和距离阈值覆盖三类简化基准。总量估算的日能量、功率及假设利用率思路可见官方实施手册[35]；阈值覆盖模型可追溯至经典最大覆盖选址问题[36]。下列简化规则用于识别具体假设的作用，不代表全部既有研究方法，也不等同于某城市实际采用的历史建设方案。

（1）总量经验定容。设 $D^"agg"=sum_i E_i^"dc"$ 为研究范围内的公共直流日需求，$P_0$ 为整机总输出 kW，$H_0$ 为日可用时段 h/d，$u_0$ 为该时段内的有效能力折算系数，$c_0$ 为单台设备情景价格。仅保留全域日能量平衡而不决定站址时，有
$ q_0=P_0 H_0 u_0/1000, quad N_0(gamma)=ceil(gamma D^"agg"/q_0), quad C_0(gamma)=c_0 N_0(gamma). $ <v113-aggregate-baseline>
其中 $q_0$ 的单位为 MWh/(台·d)，$gamma$ 为容量服务目标。固定相同 $q_0$ 后，任何满足目标的配置均应满足
$ gamma D^"agg"<=sum_(i j) f_(i j)<=q_0 sum_j m_j, quad sum_j m_j>=N_0(gamma). $ <v113-aggregate-bound>
这里 $f_(i j)$ 表示由站点 $j$ 承接的单元 $i$ 日需求。因该基准省略道路可达、逐站规模、设备空间分布、电网容量、并发和任务窗口，$N_0$ 只是给定日承接能力假设下的必要下界，不提供空间可行配置。$u_0$ 与统计全年 8,760 h 的能量利用率具有不同时间基准，不能直接混用。

（2）逐枪独立功率计时。对接入同一整机的请求 $q$，简化规则按端口额定和车辆接收上限的较小值独立计算占位：
$ p_q^"ind"=min(P_q^"port",P_q^"veh"), quad H_q^"ind"=E_q^"dc"/p_q^"ind"+H_q^"aux". $ <v113-independent-port>
本文方法在相同车辆、窗口和设备条件下另要求 $sum_q p_q(h)<=P^"cab"$，并沿实际共享功率积分交付电量。若独立计时所隐含的并发功率超过整机上限，则应判为该假设不可行，不能把其较短计时当作更高服务性能；反之，满足共享上限的其他控制策略不属于此反例所否定的对象。

（3）距离阈值覆盖。设 $a_(i j)^0=bb(1)(d_(i j)<=R)$，$w_i$ 为需求权重，$y_j,z_i$ 分别为选址和覆盖指示，$p^"site"$ 为设施数量预算。基本覆盖结构为
$ max sum_i w_i z_i, quad z_i<=sum_j a_(i j)^0 y_j, quad sum_j y_j<=p^"site", quad y_j,z_i in {0,1}. $ <v113-covering-baseline>
经典模型中的 $d_(i j)$ 可以采用路网最短距离或时间，并非必然使用欧氏距离。[36] 本文历史对照中的欧氏 3 km 只是其中一种可达性代理；第 7 章比较的是两种可达性表示下已有容量规划结果，未重新求解上式，也不把经典模型误写成没有道路或电网扩展能力的方法。

同预算算法对照应固定需求向量、候选及分配边、电网和设备约束，再比较可承接量、未服务量与运行时间；同服务目标对照则比较设备费用及求解间隙。总量下界、设备守恒反例和不同可达阈值的结果差额分别回答规模、物理与空间问题，不能合并成一个“综合提升率”。

=== 分层求解与情景处理
大规模模型可采用可达边筛选、需求批次聚合与时间分辨率分层。主问题决定区域和年度投资，子问题检查站级功率及运营可行性。连续子问题可以生成标准对偶割；包含整数设备和公交任务的子问题需采用逻辑型分解或保留整数联合求解，不能未经有效割构造就宣称具备最优性收敛保证。

情景筛选可保留对建设最不利的高需求寒冷日、上游低余量与设备停机组合。建设前对关键年份加密时段，避免粗时间步掩盖公交折返冲突和同时峰值。若采用启发式或时限解，应报告可行目标、有效下界、终止状态及最优性间隙；代理算例的算术或解析结果不称为求解器全局最优。

=== 物理与经济回代校核
每一个方案先检查需求守恒与端口并发，再检查设备共享功率、车载 SOC、发车时刻、储能周期、电力平衡和上游容量。能量上界要求
$ E_j^"sold"<=sum_k P_k m_(j k) H_(j k)^"avail". $ <energybound>
电量服务目标大于全部设备理论交付能力时，方案必然不可行，即使数值求解器未报告约束违反也不能接受。建设表必须满足期末总量等于上期存量加投运增量减退役量。现金流由同一售电结果生成，不使用另一套假定利用率替换运营模型结果。

最后检查数据来源、时间口径、价格年度、币种与单位，确保图表、摘要和结论使用一致结果。实际电网余量与车辆 block 不可用时，只能报告条件规划及待校准参数，并明确这些参数对结论的方向与幅度。

=== 可替换参数接口与分类完整性
参数替换以同一记录版本为单位：先校核单位与覆盖边界，再生成分类请求、空间权重和可行模式，最后重新求建设和运行。将第三方输入的总车数直接覆盖某个类别、将路段计数当唯一车辆、或将电池容量与接口不匹配的平均车型送入模式，都会破坏分类链路。不能只替换摘要中的总能量而保留旧容量图表。

#figure(kind: table, caption: [分类需求与运行输入的最小字段])[#tbl((1.1fr,2.2fr,2.5fr),
th([输入组], [字段及单位], [核验与生成用途]),
[登记及规模], [用途、动力、车型、年份；辆], [用途计数互斥；全动力规模与 BEV/PHEV 渗透分开],
[私家车活动], [起终点、里程 km、驻留 h、家庭渠道比例], [SOC 与跨日请求、住宅/工作/商业模式],
[出租班次], [载客/空驶 km、交班 h、接口、时间价值], [分类快充、公共或专用点、等待尾概率],
[市政任务], [作业片区、作业功率 kW、窗口、应急 kWh], [作业与应急储备、基地及许可节点],
[企业运输], [本地任务、外部 OD/path、唯一事件、载荷], [配送截止及跨域去重，不重复计本地存量],
[公交运行], [方向、日类型、站点时刻、逐车 block、SOC], [服务班次与充电停留分开、硬发车及日终闭合],
table.hline(stroke: 0.7pt))]

#figure(kind: table, caption: [空间、设备、电力及经济参数的最小字段])[#tbl((1.1fr,2.2fr,2.5fr),
th([输入组], [字段及单位], [核验与决策用途]),
[分区], [边界、面积 km²、邻接、分类密度、行程/h], [空间连通、尺度上限及未来特征；与馈线分组分开],
[设备及车型], [整机 kW、端口、兼容、受电曲线、效率], [整机共享功率与端口占位、充电时长和补充里程],
[场地], [许可、车位子类、面积 m²、入口与路时 h], [车型适配、绕行及土地成本],
[电力工程], [kVA/kW、功率因数、背景/余量、工期], [单位区分，上游不得重复扣背景或叠负荷],
[储能及发电], [kWh/kW、效率、SOC、季节出力、报价], [周期闭合、已投运容量与相关冬季情景],
[财务], [报价 货币单位、购售价 货币单位/kWh、税、租金、补贴], [现金流与运营售电一致，未知值用区间],
table.hline(stroke: 0.7pt))]

需求侧允许新增车型与渠道；接口扩展必须同时带入车辆功率曲线、车位及设备访问条件。输入未知时记录缺失状态或情景区间，而非补零；零表示实测或明确设定的零需求，不能代替缺失数据。可采用唯一键、版本号、数据来源、观测日期和单位五项元数据，确保输入更新后能追溯每个变化影响的公式和图表。

=== 一致性残差与求解状态报告
可按预定绝对或相对容差核验以下残差：
$ R^N=max_q abs(sum_alpha x_(q alpha)+u_q-D_q), $ <v10-count-residual>
$ R^E=max_(j h) abs(
P_(j h)^"imp"+P_(j h)^"gen"+P_(j h)^"dis"
-sum_(k in K^"dc")P_(j k h)^"dc"/eta_k \
-sum_(k in K^"ac")P_(j k h)^"ac,in"-P_(j h)^"aux"-P_(j h)^"ch"). $ <v10-power-residual>
$ R^"asset"=max_(j k t)abs(m_(j k t)-m_(j k,t-1)-Delta m_(j k t)^"commission"+m_(j k t)^"retired"). $ <v10-asset-residual>
需求残差单位为次，功率残差为 kW，资产残差为台，三者不能未经归一化求一个数值平均。另逐车检查发车能量与窗口，逐物理端口检查并发，逐电池检查日终闭合；经济评价只接收通过上述检查的能量与付款数据。残差与规划电力平衡采用相同的 AC、DC 设备集合和效率，不将两类输出重复计入。

报告求解状态、时限、可行目标、有效下界与最优性间隙；没有运行完整求解器时，确定性计算只能标为计算核验。空间代理或局部筛查不能替代实测分时路时、全城工程审查或配电安全校核；本文第 7.6 节已完成基于 OpenStreetMap 机动车路网的可达性校核与规划尺度全城选址—定容求解，但仍未完成实测路时标定、馈线潮流与逐站工程审查。本研究提供通用模型及可复算示例，并为后续平台列出事件更新和输出规范，未将软件演示画面作为数学结果证明。

#pagebreak()

== 本章小结

本章统一了分类服务效率、排队与邻站分流、事件状态和共享功率更新、全生命周期现金流以及物理—经济一致性残差的评价口径。该评价链接收第 5 章同一资产、交付、购电和付款轨迹，在同条件下比较服务可行性、负荷影响与投资承受能力，并区分解析近似、确定性核验和随机仿真的证据等级。§7.5.1 以同质出租服务池比较邻站分流和增设充电枪，§7.5.2 以卢布现金流给出利用率、净现值与回收期的条件敏感性结果。

= 莫斯科公共充电站规划模型应用
== 城市数据基础与分类规模情景
=== 城市边界、车辆现状与统计证据
本章以莫斯科市为统计边界，莫斯科州与机场等外部需求通过跨域行程进入，不把都市圈车辆全部登记为市内存量。2025 年初市域常住人口为 1,327.43 万，12 区圆整行值合计为 1,327.44 万。[6] 2024 年初面积、人口和建筑用途数据用于本章的历史特征分析，2025 年车辆登记作为分类需求的参考基期；两者分别保留日期。不同年份的空间代理可用于条件计算，但不能称为严格同期实测需求。

#figure(kind: table, caption: [莫斯科真实人口与车辆资料的分离口径])[#tbl((1.1fr,1.1fr,1.8fr,2.3fr),
th([数据项], [时间], [公开数值], [模型口径]),
[人口与区界], [2025 年初], [13,274.3 千人、12 区], [人口可作私家车空间代理，非实测 EV 车流 [6]],
[登记电动车], [2025 年初], [约 17,500 辆；乘用 91.3%、货运 0.3%], [约 15,978 乘用、53 货运为推算 [7]],
[出租全动力], [2025 年末], [近 87,000 辆], [市域统计，纯电用途表未知 [8]],
[共享全动力], [2025 年 7 月], [约 40,000 辆], [企业运营子类，非私家车电动车 [9]],
[电动公交], [2026-08-21], [超过 3,100 辆], [运营方规模下界，与登记统计分开 [34]],
table.hline(stroke: 0.7pt))]


全动力出租车近 87,000 辆和共享汽车约 40,000 辆均不等于纯电车数量。乘用电动车约 15,978 辆由圆整登记总量与比例推算，既含私家车用途也含经营用途。[7–9] 市域电动出租渗透率和用途联合登记没有可核验完整表，因此下文用途分割明确属于研究情景。混合动力车未区分 HEV/PHEV，不能全部加入外接补能量。

电动公交的实际规模持续变化：运营方 2024 年 2 月报道 1,470 辆，2025 年 1 月报道超过 2,300 辆，2026 年 8 月报道超过 3,100 辆。[24,33,34] 这些是不同发布日期的规模陈述或下界，不用两个下界计算精确增长率。交通局在 2025 年 3 月 4 日也公布电动公交超过 2,300 辆，保留该发布日期口径。[10] 2025—2027 合同下截至 2026 年 6 月累计交付 590 辆，不等于 2026 上半年净新增；同篇报道列出 2026 年已新增 30 个电动公交方向。[25] 公交固定系数只能用于指定基期近似，实际多期规划须更新车辆与线路计划。

=== 现有公共充电站与交通、场地资料
Rosseti 官方资料披露，自 2011 年起共安装 85 座 ЭЗС，其中莫斯科市 21 座、莫斯科州的出城干线公路沿线 64 座快速充电站；另在 M-11「涅瓦」公路布置 13 座。该企业口径不能与「Энергия Москвы」项目超过 450 站或全市宽口径超过 7,000 站直接相加，也不能据此推算公共充电枪数量。电网侧整理 Rosseti 公开的 610 条有效变电站容量记录（另有 15 行为 PDF 重复列序号表头，已作为解析噪音剔除），字段包括允许接入容量及绿、黄、红状态；有效记录中绿色 344 条、黄色 193 条、红色 73 条。莫斯科市范围内共有 138 条记录，其中绿色 90 条、黄色 39 条、红色 9 条，供电中心装机容量合计 31,765 MVA、允许接入容量合计 4,904.3 MVA。容量记录与空间节点名称匹配后，101 个节点进入城市级混合整数模型。上述允许接入容量用于规划级聚合约束，不代表本项目已经获得接入额度。2025 年初公众 EV 充电名义装机为 14.78 MW、公交充电为 81.89 MW；装机不等于馈线允许新增的余量。[11] 2026 年 8 月“Энергия Москвы”项目超过 450 站，其中当年新增 72 站；2025 年 9 月较宽口径的全市已装充电站超过 7,000。[12,14] 项目、站点、整机、端口及装机功率的覆盖范围不同，不能相互直接相减。2024 年批准清单的 1,584 条 EV 配置记录与 141 条公交地址也不全部代表已投运能力。[13]

莫斯科高速直径走廊公开的工作日高峰为 07:00—11:00、16:00—20:00，2025 年初高峰均速约 48 km/h。[16] 它是具体走廊的背景，不能充当全市速度、私家车电动车比例或站级到达率。出租乘客人次、共享租用次数及公交乘次也不能直接换为电动车流；分区需求按各类独立车辆、活动或去重行程生成。

候选场地应结合既有停车、商业目的地、住宅公共停车、车队基地及公交终点，并检查产权、入口、车型尺寸与供电条件。莫斯科官方租用土地布置规则不允许设施占用或妨碍公共交通停靠点、行人过街和自行车道等。[27] 公交终点可设置符合运营及工程条件的专用设备，不意味着可以把公共充电柜布置在乘客上下客站位。2026 年小型 EZK 的 6—12 个 DC 端口与最低 400 kW、大型 13 个以上端口与最低 1 MW，只用于相应项目范围。[17]

官方批准清单提供地址、用途和规划期限，作为候选场地来源之一。[13]

=== 分类保有量预测与政策情景
本节以有限增长情景检验预测输出与配置输入的接口，将私家车年增长设为低 10%、基准 25%、高 40%；出租、市政和本地企业在演示基准取电动车规模系数 1。以2025年为基期，设置私家车年增长10%、25%、40%三档情景并固定其他演示车队规模，逐年整数化后生成分类需求。每年从 2025 基期外推私家车数量再四舍五入，统一生成需求。

私家车基期 14,678 辆为后文分类用途分割情景，非官方私家车登记分项。以下仅计算数量；里程、渠道和每池服务参数在后续需求及容量栏目给出。

#figure(kind: table, caption: [私家车数量的独立增长情景（基期用途分割为假设）])[#tbl((1fr,1fr,1fr,1fr),
th([规划年],[低增长 10%],[基准 25%],[高增长 40%]),
[2025], [14,678], [14,678], [14,678],
[2026], [16,146], [18,348], [20,549],
[2027], [17,760], [22,934], [28,769],
[2028], [19,536], [28,668], [40,276],
[2029], [21,490], [35,835], [56,387],
[2030], [23,639], [44,794], [78,942],
table.hline(stroke: 0.7pt))]

莫斯科官方能源文件的 2030 年 EV 在用规模 32 万、2035 年约 79.75 万属于政策预测，独立于有限增长演示。[11] 不把该预测称为已实现登记；也不把全部预测车辆归为私家车。规划应给出私家车、出租、各类运营车队及 PHEV/BEV 的一致分割后重新计算，保留远期场地与电缆预留能力。当前条件表不能证明已满足官方跃迁情景。

== 空间特征与连通分区应用
=== 人口与建筑特征的行政单元类型分析
莫斯科政府公开的供热规划批准文本于 2025 年出版，更新目标年为 2026 年。其表 1.2 与表 1.3 同以 2024 年 1 月 1 日为统计时点，提供十二个行政区的面积、人口及住宅、公建、工业建筑楼面面积。[23] 本研究据此构造基于同期官方观测的行政单元类型实例。它用于识别密度与城市活动结构差异；没有用途登记、轨迹和驻留观测的条件下，不能将其称为真实电动车或真实车流分区。

以人口 $P_a$、住宅建筑楼面面积 $H_a$、公建楼面面积 $B_a$ 与工业楼面面积 $M_a$ 构造四维特征：
$ bold(x)_a^"macro"=(ln(P_a/A_a),ln(H_a/A_a),B_a/(H_a+B_a+M_a),M_a/(H_a+B_a+M_a)). $ <zone-macrofeatures>
对正密度采用自然对数；统一单位后按十二区的均值和总体标准差规范化。住宅建筑密度用全部住宅建筑的楼面面积除土地面积，并非建筑占地率或住宅房间面积。公建包括多种公共和商业用途，工业包括生产建筑，二者只表示建筑功能结构，不直接转换为就业、出租订单或物流车流。

#figure(kind: table, caption: [莫斯科同年人口与建筑特征输入（2024 年 1 月 1 日）])[#tbl((1.4fr,.65fr,.85fr,1fr,.85fr,.85fr,.85fr),
th([行政区],[面积\ km²],[人口\ 千人],[人口密度\ 人/km²],[住宅楼面\ /土地],[公建\ %],[工业\ %]),
[中心],[66],[774.4],[11733.33],[0.3739],[53.90],[8.39],
[北],[102],[1217.9],[11940.20],[0.2609],[26.44],[16.68],
[东北],[102],[1455.8],[14272.55],[0.2680],[25.41],[13.58],
[东],[155],[1508.7],[9733.55],[0.1927],[24.46],[15.24],
[东南],[123],[1515.8],[12323.58],[0.2322],[24.10],[16.51],
[南],[131],[1768.8],[13502.29],[0.2435],[28.91],[13.14],
[西南],[112],[1435.6],[12817.86],[0.2894],[23.90],[6.62],
[西],[194],[1425.1],[7345.88],[0.1707],[25.28],[13.18],
[西北],[93],[1039.6],[11178.49],[0.2315],[21.73],[10.48],
[泽列诺格勒],[37],[270.5],[7310.81],[0.1417],[21.31],[19.36],
[新莫斯科],[360],[541.2],[1503.33],[0.0750],[12.69],[10.63],
[特罗伊茨克],[1087],[196.4],[180.68],[0.0108],[6.18],[9.91],
table.hline(stroke: .7pt))] <zone-macro-inputs>
#note[来源：[23]，原 PDF 物理页 23—25。人口与面积行值合计为 13149.8 千人和 2562 km²。建筑类别采用同表各区整类楼面面积；其合计为 499910.3 千 m²，与表中全市 499910 千 m² 相差 0.3 千 m²，按行值复算，视为圆整差异。表中“住宅楼面/土地”为 m²/m²，公建与工业为各区三类建筑总楼面中的份额；不与 2025 年人口混称同年实测密度。]

四个分量的研究权重设为 0.35、0.25、0.25、0.15，并给出等权、密度较高权重与建筑用途较高权重的敏感性。十二区样本较小，本研究枚举候选代表单元，分别在 $K=2,...,6$ 上求得加权 k-medoids 的最小区内距离；以平均轮廓系数比较属性类型。单元素类型的轮廓系数按零处理，避免人为增加孤立类型获得无穷优势。候选上限取样本数的一半，是本实例的分辨率设置，不是城市交通分区的固定要求。

#figure(kind: table, caption: [宏观类型数量的枚举比较])[#tbl((1fr,1.5fr,1.5fr),
th([$K$],[区内距离总和],[平均轮廓系数]),
[2],[5.6821],[0.5948],
[3],[3.4023],[0.4396],
[4],[1.9161],[0.4283],
[5],[0.8909],[0.3222],
[6],[0.6251],[0.2564],
table.hline(stroke: .7pt))] <zone-macro-k>

在上述规则下，最优平均轮廓系数对应 $K=2$：特罗伊茨克与其余十一个区形成两个粗类型。这反映其人口及住宅建筑密度远低于其他行政区。中心区人口密度约为 11733 人/km²、公建份额 53.90%；特罗伊茨克约为 181 人/km²、公建份额 6.18%。十一个区属于同一粗类型并不意味着其用车或补能同质，连续特征仍全部保留于需求模型。三组替代权重也选择 $K=2$，对应平均轮廓系数为 0.5467、0.6442 与 0.5141。

作为较细分辨率的敏感性结果，$K=4$ 时依次分出中心区、旧城其余九区、新莫斯科及特罗伊茨克，其轮廓系数降为 0.4283。中心区的公建集中、新莫斯科的扩展建设与特罗伊茨克的低密度可以据此分别讨论，但四类不被宣称为由轮廓规则自动选出的最佳分类，也不代替公共请求和专网运营的逐类参数。行政区之间的邻接未纳入本次类型枚举，因此它是观测特征的类型划分，不能冒充满足空间连通约束的交通分区。

#figure(image("tmp/paper_figures_v10/moscow_district_types.png", width: 100%), caption: [十二行政区的观测特征及宏观粗类型。密度先取对数，四个分量再规范化；颜色表示标准化值，并非电动车或交通流量热力。[23]]) <zone-macro-figure>

=== 局部道路几何条件下的连通分区
微观层使用 2,503 个约 800 m 的莫斯科道路节点聚合网格。该规则网格是研究构造的规划单元，并非官方交通小区；原数据以约 800 m 网格构造，范围为纬度 55.55—55.95、经度 37.30—37.90，坐标是网格内道路节点的平均位置；该矩形不等于完整莫斯科市界。现已将 GHSL 250 m 人口栅格逐格汇总至全部 2,503 个规划网格，覆盖率为 2,503/2,503，汇总人口与控制总量的对账系数为 0.986，因而可以在当前条件情景中形成逐格人口权重；仍缺用途登记、就业吸引、OD、出租车订单与驻留字段，因而不能将全市车辆数无说明地分配到此范围，也不能以道路节点数量当作车辆密度。本实例仅检验降维道路属性与邻接约束的可复算分区过程。

保留三个观测加工分量：有向路段按起点归属的长度代理密度、道路节点密度及平均车道数。前两项采用 $ln(1+x)$ 变换并规范化，属性权重设为 0.45、0.35、0.20。位置的经纬度转换为局部平面坐标后，分别规范化，几何紧凑项总权重为 0.35。$A_i=0.64$ km² 仅作为名义网格面积，2503 格合计名义面积为 1601.92 km²，不作为市界面积。道路长度未按格内线段严格裁剪，且双向路段可能分别计入，因此这里只称“道路长度代理密度”。

相邻关系采用原始八邻域网格关系，先将 37644 条存储行去重，得到 18822 条唯一有向邻接，即 9411 条无向邻接。独立连通检查识别 2499 格的主成分与 4 格孤立成分。该关系表示名义网格邻接，未验证跨河、铁路与实际道路通行，不能用于报告真实绕行时间；该八邻域关系仅用于分区连通约束，站址可达性另由 OpenStreetMap 有向机动车路网推算路时校核。四格成分单独保留并标注规模例外，既不删去也不人为添加连接边。

计算采用空间约束 Ward 层次合并，每次仅合并当前相邻区域并选择最小区内平方差增量；它是上述区域化目标的启发式实现，不声称求得完整整数模型的全局最优。对原始候选 $K=3,...,16$，将主成分内不足 50 格的区域合并到相邻、合并后不超过 1000 格且增量最小的区域；每次修复后记录实际分区数量，而不沿用修复前的 $K$。主成分的 50—1000 格上下限是求解组织尺度设置，分别对应 32—640 km² 名义面积，不能解释为充电可达服务半径或电网容量。

修复后的可行尺度为全图 6—12 区，其中包含单独的四格成分。按@zone-kselection 的端点折衷规则，选择全图 9 区：主成分 8 区，每区 107—449 格，另有四格独立区。该解的区内平方差占规范化总离差的 0.5171；端点连线改善量为 0.1764。输入、邻接去重、合并顺序、规模修复和最终归属均保存为可复算记录。结果在给定道路代理与名义邻接上形成明确的连通组织单元。

#figure(kind: table, caption: [局部网格条件分区的规模与道路属性])[#tbl((1fr,1fr,1.2fr,1.8fr),
th([分区],[网格数],[名义面积\ km²],[道路长度代理密度\ km/km²]),
[1],[180],[115.20],[8.61],
[2],[342],[218.88],[14.58],
[3],[424],[271.36],[31.86],
[4],[449],[287.36],[36.85],
[5],[107],[68.48],[35.70],
[6],[418],[267.52],[15.27],
[7],[400],[256.00],[27.71],
[8],[179],[114.56],[10.38],
[9（独立）],[4],[2.56],[1.16],
table.hline(stroke: .7pt))] <zone-grid-summary>
#note[各行合计 2503 格、1601.92 km² 名义面积。四格独立成分公开作为最小规模例外；表中长度是原道路数据的代理指标，没有车辆流量单位。人口权重已由 GHSL 250 m 数据覆盖全部 2,503 格，总量对账系数为 0.986。站址可达性已采用 OpenStreetMap 机动车路网进行独立校核：可路由图含 800,658 个节点和 1,569,049 条有向边，2,503×3,305 路时矩阵含 3,693,824 个有限 OD；18 min 内原始候选覆盖 2,459/2,503 个网格。该路时由道路等级速度静态推算，不是实测拥堵路时；规划网格质心与候选坐标吸附至最近路网节点，尚未计入离网接驳、停车场内部行驶、信号、转向惩罚和分时拥堵。电网仅完成公开容量下的节点聚合校核，未完成馈线与潮流安全审查。]

#figure(image("tmp/paper_figures_v11/grid_proxy_zones.png", width: 100%), caption: [基于道路属性与八邻域邻接的局部条件连通分区。编号为计算归属；图中不包含未经官方复核的历史充电坐标。非完整市界、非真实车流分区、非新增部署地图。]) <zone-grid-figure>

== 分类充电需求与分期公共容量筛查
=== 分类充电渠道与基期需求计算
私家车、出租、市政、企业乘用与企业货运分别设独立输入。乘用用途情景为出租 1,000 辆、市政乘用 100、企业乘用 200、私家车 14,678；货运约 53 辆来自官方圆整推算。[7] 市政乘用样本不代表所有清扫或垃圾运输车型；重型市政车须按第 4、5 章作业与规划模型另行输入。本案例不将未知用途份额标为真实统计。

#figure(kind: table, caption: [各类车辆基期研究参数（运行及用途分割为假设）])[#tbl((1.6fr,0.8fr,0.8fr,0.9fr,0.9fr,0.9fr,1.0fr),
th([类别], [N 辆], [l km/d], [ε kWh/km], [a kWh/d], [φ 公共], [次均 DC kWh]),
[私家车乘用], [14,678], [35], [0.19], [1], [0.35], [30],
[出租乘用], [1,000], [250], [0.20], [3], [0.90], [40],
[市政乘用样本], [100], [80], [0.25], [2], [0.30], [30],
[企业乘用], [200], [80], [0.22], [2], [0.40], [35],
[企业货运], [53], [120], [0.35], [3], [0.25], [45],
[公交历史情景], [2,300], [200], [1.30], [30], [专网], [100],
table.hline(stroke: 0.7pt))] <parameters>


#figure(kind: table, caption: [按车辆效率 0.95 计算的分类能量与公共会话])[#tbl((1.7fr,1.4fr,1.4fr,1.4fr),
th([类别], [电池耗能 kWh/d], [公共 DC kWh/d], [公共会话 次/d]),
[私家车乘用], [112,286.70], [41,368.784], [1,378.959],
[出租乘用], [53,000.00], [50,210.526], [1,255.263],
[市政乘用样本], [2,200.00], [694.737], [23.158],
[企业乘用], [3,920.00], [1,650.526], [47.158],
[企业货运], [2,385.00], [627.632], [13.947],
[公交历史情景], [667,000.00], [专网单列], [按 block],
[非公交公共合计], [不混为平均车], [94,552.205], [2,718.486],
table.hline(stroke: 0.7pt))]


宏观车辆效率统一取 $eta_v=0.95$，全部运行参数与平均会话交付量为研究假设。私家车家庭、工作地等非公共渠道占 65%，出租基地等占 10%，市政基地占 70%，企业乘用基地占 60%、货运基地占 75%；各类渠道总量均守恒。公交专用网络独立计算，不占用私家车或出租公共池。DC 交付量与电池消耗相差车辆侧损耗，设备 AC/DC 损耗再按设备效率计算，不能重复或遗漏。

私家车日公共交付 41,368.784 kWh、期望会话 1,378.959 次，出租分别为 50,210.526 kWh、1,255.263 次。两类数量、频率、停驻窗口与服务阈值均分开；公共场地可以共享，能力不能用平均车型配置。包括市政和企业公共补能在内的公共渠道合计 94,552.205 kWh/d、2,718.486 次/d，只是守恒汇总，不用于建立混合单服务率排队模型。

私家车 30 kWh DC 会话对应车载增量 28.5 kWh，按每车日耗 7.65 kWh 得全部渠道平均补能周期约 3.725 日；仅公共渠道平均频率约 0.094 次/(辆·日)。出租 40 kWh DC 会话对应 38 kWh 车载增量，日耗 53 kWh 对应全部渠道约 1.395 次/(辆·日)，公共约 1.255 次/(辆·日)。这是稳定平均工况，不表示每车每天按小数充电，也不替代活动链与 SOC 的逐次请求。

市政公共部分 694.737 kWh/d 与基地部分 1,621.053 kWh/d 分开规划；企业乘用及货运分别保留装卸窗口、车型功率和基地电量。跨区域企业运输另以去重路径流计算，本例没有真实流量观测，因此不给它虚构一个“全市过境车辆数”。其增量应通过@v10-corporate-dedup 接入相应走廊或许可站，而非按私家车人口份额分配。

=== 私家车与出租车公共容量需求筛查
本节用公开资料构造可复算的分类空间代理：私家车按 2025 年初人口份额分配，出租按 2024 年公建楼面面积份额分配。公建包括多种公共建筑，不能直接等同订单量；它只提供不同于居民分布的活动规模代理。实际应用应由订单热点、交班与机场行程替换。市政按作业任务、企业按仓库及路径、公交按线路和场站生成需求，本表不将三类专用车队混入公共 DC 同质池。

$ pi_a^P=P_a/(sum_b P_b), quad pi_a^T=F_a^"public-building"/(sum_b F_b^"public-building"), quad D_a^g=pi_a^g D_g. $ <v10-case-class-weights>
分区服务能力的筛查分别采用同质私家车 DC 池与出租 DC 池。每池为 3 台总功率 150 kW 的双端口设备，共 6 个服务位置。私家车单车有效交付 60 kW、平均交付 30 kWh、操作占位 3 min，平均占位为 0.55 h；出租分别为 75 kW、40 kWh、3 min，平均占位 0.5833 h。私家车两个同时服务最大 120 kW，出租两个为 150 kW，均未突破整机共享总功率。[18] 本节只考察公共 DC 方案；住宅、工作地 AC 驻留方案仍须按第 4、5 章比较，不能据此认定私家车全部需要快充。

研究设私家车峰小时占日会话 12%、出租 15%。私家车平均等待不超过 5 min，出租不超过 3 min；等待超过 10 min 的概率分别不超过 10%、5%。在同质指数服务近似下，由 @erlang 和 @wait 二分计算得到每池到达率上限：私家车 6.618 次/h，出租 5.333 次/h。需要的分类六端口能力池为
$ S_a^P=ceil(0.12 D_a^P/overline(lambda)_P), quad S_a^T=ceil(0.15 D_a^T/overline(lambda)_T). $ <v10-class-capacity>
本筛查假设区内到达均衡、指数占位及六端口兼容，非实测到达率。仅借用设备总功率边界；厂家标准 CCS2、GB/T 各一的组合须按真实车型接口重新分池。混合类别或变功率按第 6 章事件模型计算。

#figure(kind: table, caption: [分类空间代理及公共 DC 六端口能力池（条件筛查）])[#tbl((1.65fr,1.25fr,1.25fr,0.9fr,0.9fr),
th([行政区], [私家车份额 %], [出租份额 %], [私家车池], [出租池]),
[中央], [5.902], [25.653], [2], [10],
[北], [9.340], [8.999], [3], [4],
[西北], [7.884], [5.017], [2], [2],
[东北], [11.049], [8.278], [3], [3],
[南], [13.300], [11.570], [4], [5],
[西南], [10.669], [8.110], [3], [3],
[东南], [11.533], [8.431], [3], [3],
[西], [10.698], [9.893], [3], [4],
[东], [11.445], [8.806], [3], [4],
[泽列诺格勒], [2.081], [1.369], [1], [1],
[新莫斯科], [4.390], [3.247], [2], [2],
[特罗伊茨克], [1.711], [0.627], [1], [1],
[合计], [100.000], [100.000], [30], [42],
table.hline(stroke: 0.7pt))] <v10-capacity-table>


基期私家车需要 30 个分类能力池、出租需要 42 个，分别对应 180 与 252 个端口。两类可以在符合 12 端口/900 kW 场地条件的同址设施中设置各自服务池，也可以采用专用出租点；在没有候选地、开工与存量资产清单前，能力池数不能写成新增站址数。同址只是合并地块，不能将两类会话与服务率合并。需通过第 5 章的 $Y_j$、设备数和分类模式确定真实站址及每站配置。

上述 2025—2030 年能力池表继续用于分类峰时容量压力测试。城市级物理站址与设备配置另在第 7.6 节采用道路网络推算路时、候选场地和聚合电网容量联合求解；其中 2025 年的 30 个私家车能力池与 42 个出租车能力池不能合并解释为 72 个物理公共充电站，也不能直接与 199 个候选站作同比增减。

理想持续输出的能量下界与上述峰时服务筛查不同。私家车 DC 总交付量除以 24 h 为 1,723.699 kW，出租为 2,092.105 kW；这一总量下界不保证地点、车位、接收功率及分类等待。所有能力均为期末总需求，不能从中减去统计口径不同的“450 站”得到新增量。

=== 分年需求、能力池与建设时序分析
#figure(kind: table, caption: [私家车基准增长与独立出租能力（固定其他车队的演示情景）])[#tbl((0.8fr,1.1fr,1.25fr,1.25fr,0.9fr,0.9fr),
th([年], [私家车 辆], [私家车 MWh/d], [出租 MWh/d], [私家车池], [出租池]),
[2025], [14,678], [41.369], [50.211], [30], [42],
[2026], [18,348], [51.712], [50.211], [37], [42],
[2027], [22,934], [64.638], [50.211], [46], [42],
[2028], [28,668], [80.798], [50.211], [55], [42],
[2029], [35,835], [100.998], [50.211], [67], [42],
[2030], [44,794], [126.248], [50.211], [84], [42],
table.hline(stroke: 0.7pt))]


#figure(image("tmp/paper_figures_v11/classified_growth.png", width: 95%), caption: [分类增长情景的公共 DC 需求。私家车增长率与出租固定规模均为研究条件，未合并平均车型。])

增长应同时改变分区人口、活动与补能可获得性。上表为隔离私家车规模效应而固定分类空间权重的压力测试，不代表 2030 年实际空间结构。正式多期规划使用@v10-zone-future 将未来住宅、就业、线路与去重行程带入分区，并允许新开发片区新增候选点。分年能力表给的是总能力，具体开工须按站址、设备和接电工期提前安排。

== 充电工况、车队配置与工程校核
=== 低温运行条件与模型参数的工程解释
莫斯科交通部门公开资料涉及电动公交电池温控、受电弓加热及冬季设备防护。[1,32] 这些工程措施说明，低温影响应分别进入车辆耗能、可用容量和接收功率，不能只把总日需求乘一个统一系数。官方材料未提供本文各用途车辆的完整温度—能耗曲线，以下寒冷日增加 30% 的任务耗能仅为压力测试，不写成全城实测冬季增幅。

本章官方车型、设备运行温度与研究压力参数分别记录。采用任一压力系数时，重新计算车辆任务 SOC、服务占位和逐时接入负荷；夏季可行的端口配置未必足以保证冬季硬发车。具体低温任务算例在公交配置栏目说明，判定依赖该栏目给定的车辆容量和任务，而非莫斯科全部公交的统一参数。

=== 公交运营规模与 е10 官方时刻输入
历史 2,300 辆公交情景、每车 200 km/d、1.30 kWh/km 与辅助 30 kWh/d 给出电池日耗 667 MWh，按车辆效率 0.95 折为 702.105 MWh/d DC 交付。若采用 3,100 辆作为 2026 下界规模条件，其余假设不变，得到 946.316 MWh/d；两者是不同基期的条件计算，不拼接成同期官方需求。

设专用端口额定 300 kW、实际供电期平均 200 kW、日可用 16 h、生产性占用率 60%，每端口日能力 1,920 kWh，则必要能量端口下界分别为 366 与 493 个。公交同时回场、发车截止、受电兼容及馈线约束可能进一步增加配置；这个下界不能称为完整排班最优值。额定总功率与基期官方装机也不能直接相减形成新增容量。

为补充公交运行的可核验细节，本研究转录莫斯科交通门户 е10 线路页面中“地铁 Саларьево → 地铁 Китай-город”方向的两个端点分钟表。[19] 所取得资料为 2026 年 10 月 9 日检索所得的官方页面索引快照，检索结果标记约三周前抓取；页面正文未给出可核验的时刻表发布或更新日期，工作日、周末和节假日日类型也未显示。官网直连和浏览器访问均未成功确认选择项，故表中序列具有明确来源，但不能称为当日现行工作日时刻表。

首站名称在页面中出现两次，本研究采用第一个“Метро Саларьево”表；另一同名表不作为反方向或另一日类型处理。两端序列均属于上述同一方向，其中 Саларьево 表提供首端计划事件，Китай-город 表提供末端计划事件。完整逐小时分钟序列列于附录 D，每端 109 条，不能把末站事件误称为该站反方向发车。时间均为莫斯科当地时间。


详细分钟表列于附录 D；每端 109 条，分别为 05:06—次日 00:47、05:57—次日 01:38，相邻计划事件 7—22 min，运行日跨午夜延伸处理。[19] 2025 年 е10 曾试运行近 19 m 的 КАМАЗ-6292，报道补电后续航 135 km，不是当前全部班次或冬季实测续航。[29]


为将真实线路时刻与模型衔接，先按附录 D 保存的站点发车事件建立任务集合，再通过车辆分配资料生成逐车 block，并把到站、下一发车和可充电场站交给第 5 章。对外表内的站点计划事件不能直接当作终点充电停留；两端序列的相同偏移也不证明同一车的实际单程时间。本研究据实补入逐小时分钟序列，仍不伪造日类型、单车排班或实测准点率。

本章分车型计算栏目的两车排序工况证明：同样一个端口和同样总电量，按硬截止排序可以改变任务可行性；50 辆回场示例的通用约束则通过每车目标 SOC、窗口和专用端口处理。只有完成整个日内任务链并满足日终闭合，才可认定公交部署方案保障下一运行日，不以单次充满代替全日能量校核。

=== 分车型受电、占位及共享功率计算
下列为校核公式和设备边界的工程假设，用于本章工程压力对照，均不是莫斯科实测车辆参数、真实到达样本或仿真输出。所有车辆侧 DC 交付至车载储能效率统一设为 $eta_v=0.95$，站内 DC 设备 AC/DC 效率设为 0.96；前者为研究参数，后者按正文引用的设备规格口径取值。站内辅助负荷未计入下表充电时间，应另计购电。连接器名称只表示本示例允许的兼容关系，不代表某一量产车型必然具备该接口。

六个车辆工况分别设为：私家车 $B=60$ kWh、SOC 0.30 至 0.80、使用低功率 DC 研究设备，恒定交付 7 kW；出租车 $B=75$ kWh、SOC 0.20 至 0.75、兼容 GB/T DC、交付 120 kW；市政车 $B=120$ kWh、SOC 0.25 至 0.80、兼容 GB/T DC、交付 80 kW；本地配送车 $B=100$ kWh、SOC 0.30 至 0.85、兼容 CCS2、0.80 前交付 60 kW、其后交付 30 kW；外部货运车 $B=350$ kWh、SOC 0.15 至 0.65、使用假设已兼容的重型 DC 接口、交付 300 kW；公交 $B=300$ kWh、SOC 0.20 至 0.90、使用专用受电装置、0.80 前交付 200 kW、其后交付 80 kW。所列功率均为本示例车辆接收与端口共同允许的 DC 交付功率。私家车示例只用于保持六类守恒计算的 DC 计量口径；真实住宅 AC 模式按@v10-private-ac 另计车载转换效率。整机独占且上游容量足够是本表计算条件，多车共享时必须重新求功率轨迹。

充电时间与车位占用时间按 @v10-case-duration 计算。

私家车、出租、市政、本地配送、外部货运、公交的插拔与操作时间合计分别假设为 4、3、5、5、6、5 min；可用停驻窗口分别为 8 h、30 min、90 min、90 min、45 min、120 min；对应行驶电耗分别为 0.18、0.20、0.30、0.28、1.20、1.30 kWh/km。由@v10-request-energy、@v10-case-duration 和 @v10-added-range 直接得到以下结果。

#figure(kind: table, caption: [分类充电工况的守恒计算，全部为工程假设])[
#tbl((1.2fr,1.2fr,1.2fr,1.2fr,1.3fr),
  th([车辆类别], [新增车载电量 / kWh], [DC 交付电量 / kWh], [占位时间 / min], [等效补充里程 / km]),
  [私家车驻留], [30.000], [31.579], [274.677], [166.667],
  [出租快充], [41.250], [43.421], [24.711], [206.250],
  [市政基地], [66.000], [69.474], [57.105], [220.000],
  [本地配送], [55.000], [57.895], [68.158], [196.429],
  [外部货运], [175.000], [184.211], [42.842], [145.833],
  [公交场站], [210.000], [221.053], [85.526], [161.538],
  table.hline(stroke: 0.7pt),
)
]

六种工况均在各自给定窗口内完成；这一判断只检验单车时间与能量，不保证同站多车并发或真实接入可行。私家车若日均电池耗能假设为 7 kWh，上述 30 kWh 补能对应长期频率 0.233 次/(辆·日)，平均周期约 4.286 日；出租车若日均电池耗能为 53 kWh，上述补能对应 1.285 次/(辆·日)。二者不能平均成一个频率再分配到共同站点。

功率共享另设两辆出租车同时占用一台总 DC 功率 150 kW、可并充两车且各单口允许 120 kW 的设备，车辆初始及目标 SOC 同表。等权共享时每车先分到 75 kW；两车需求相等且均未触及接收尾段，故每车供电时间为 $43.4210526/75=0.5789474$ h，即 34.737 min。加 3 min 操作后占位为 37.737 min，超过原 30 min 窗口。若每端口误按 120 kW 独立计算则得到 24.711 min，虽看似满足时间窗，却违反整机 150 kW 约束。

公交排序另设两辆车各需交付 50 kWh、端口有效交付 300 kW、操作合计 2 min，独占时间均为 12 min。任务 A 的窗口为 22:00—22:30，任务 B 的窗口为 22:00—22:15，只有一个兼容端口且不允许中断。按先 A 后 B，B 最早 22:24 释放，违反截止；按先 B 后 A，分别在 22:12、22:24 释放，均满足窗口。两车电池均假设为 200 kWh、起始电量 50 kWh、车辆侧效率 0.95，充后电量为 97.5 kWh；若下一任务耗能为 55 kWh、最低储备为 40 kWh，则发车条件 97.5 kWh 不低于 95 kWh，成立。该示例只证明排序会改变确定性可行性，未构造整日公交任务串，也不据此声称已完成日终电量闭合或真实公交运营验证。

=== 公交夜间端口配置与寒冷日任务校核
为对应批量回场与“先充谁”的实际规划问题，设置 50 辆同质公交的确定性夜间例。车辆有效容量 300 kWh、回场 SOC 25%、目标 90%、车辆效率 0.95，每车次日任务耗能 195 kWh，并保留 75 kWh最低电量；出车 270 kWh、完成任务回到 75 kWh，形成该设定下的日能量闭合。所有车夜间 22:00 已到场，次日 06:00 发车，设备独占输出在 SOC 80% 前为 200 kW、其后为 80 kW，操作占位 5 min。接口和车位均假设兼容。

$ E_q^"dc"=300(0.90-0.25)/0.95=205.263 " kWh", $ <v10-50bus-energy>
$ H_q^"occ"=60[(300(0.80-0.25))/(0.95 times 200)+(300(0.90-0.80))/(0.95 times 80)]+5=80.789 " min". $ <v10-50bus-time>
8 h 窗口内，每端口至多完成 $floor(480/80.789)=5$ 辆，因此至少需 $ceil(50/5)=10$ 个专用端口。将车辆按已到场且发车截止顺序分成 5 批，每批 10 辆，最后一批约在 04:44 释放，满足 06:00 截止。在不同回场或发车时刻下，不能继续套用相同批次结果，必须逐车重排。这里不规定所有车辆满电，而以 90%目标满足下一任务及储备；要求 100%时需重新计算末段功率和时间。

若每口额定 300 kW，名义总输出为 3 MW；本例实际同时最高输出为 2 MW。专用设备 AC/DC 效率假设 0.95、场内辅助 20 kW，则供电有功峰值为 #box[$2000/0.95+20=2125.263$ kW]。每夜 DC 交付为 10,263.158 kWh；按同一效率和辅助时长，购电约 10,963.324 kWh。该公交设备效率是研究条件，不套用公共车型设备规格作公交采购证据。

寒冷日若任务耗能提高 30%、回场和最低电量仍为 75 kWh，则次日所需发车电量为 $195 times 1.30+75=328.5$ kWh，超过电池容量，夜间增加端口也不能解决。需途中机会充电、缩短单次连续任务、换用可用容量更大的车型或调整任务串。本例是给定车辆与任务条件的守恒和排序校核，未使用莫斯科真实车辆 block。

=== 官方设备规格与站级工程条件
Парус электро 的 ЭСЭМ-37М-150К-2（货号 АПСМ.436629.002-05.02）采用以下厂家正式规格。[26]
#figure(kind: table, caption: [实际 150 kW 双接口设备的技术参数与模型边界])[#tbl((1.15fr,2.45fr,2.55fr),
th([参数], [制造商公开规格], [在模型中的使用方式]),
[整机与端口], [总直流输出最高 150 kW；两把公共充电枪，最多两车并充], [端口数量取 2，站内各车辆输出功率合计不超过 150 kW],
[接口与输出], [CCS Combo 2、GB/T；150—1,000 V DC；分别最高 350 A、250 A], [依据车辆接口和允许电压/电流筛选兼容设备，并限制车辆可受电功率],
[输入侧], [最高 157 kVA、265 A AC；380/400 V AC，三相], [157 kVA 为视在功率，不能直接作为 157 kW 有功接入容量],
[转换效率], [96%], [可作为指定设备的额定效率参考；不同工况及全链路损耗仍需校准],
[电缆与环境], [标准电缆 5 m；IP54；运行温度 −35—+40 ℃], [检验接入口与停车布局、冬季设备运行条件；不代替车辆冬季能耗系数],
[柜体尺寸], [宽×深×高 1,100×526×1,641 mm；净重 320 kg], [柜体底面约 0.579 m²，为尺寸推算，不包含停车位、通道与检修退距],
table.hline(stroke: 0.7pt))]



采用厂家96%额定转换效率、157 kVA视在输入和−35至+40 ℃运行范围，两车并充共享150 kW总输出。两辆出租车分到同一整机时必须共享 150 kW，不能按两把公共充电枪各 150 kW 定容；本章分车型计算栏目给出了独占与共享导致占用时长不同的计算。

=== 接入、储能与本地发电的条件校核
以一座 450 kW 公共 DC 单元为条件工程例，满载时 DC 输出 450 kW、设备效率 0.96、辅助负荷 2 kW，有功购电为 470.750 kW。若新增允许有功余量为 400 kW、峰长 1 h，则无本地发电时储能 AC 放电下界 70.750 kW；放电效率 0.95、可用 SOC 区间 80%，额定能量下界 93.092 kWh。有可靠 20 kW 同时发电时，下界降为 50.750 kW 与 66.776 kWh。

400 kW 余量、1 h 峰长与 20 kW 同时发电是研究条件，不是某个莫斯科地址的实测输入。储能必须在峰前充入并在代表日末恢复电量；全年供电不足时储能只能改变时序，不能创造能量。冬季需求上升而光伏低出力的相关情景，应按最不利时窗检查。

Rosseti 的 150—670 kW 接电公开流程要求技术条件、分期投运与场地等资料，工程复杂度会影响工期。[20] 因此交通热点即使有充电请求，也须经入口、土地、电力余量与接电工程联合筛选；公众装机、历史站址或申请流程均不能替代实际节点电压和保护审查。

== 邻站服务与卢布经济评价
=== 官方地址下的出租车邻站分流对照
选取官方批准清单中的 Большая Полянка 28 к.1 与 Гоголевский бульвар 17 作为地址 A、B；两条记录分别位于清单第 2 页的编号 4 和 6。[13] 地址只证明清单收录，不证明两站当前投运或实际路时。本节不使用非官方镜像坐标，不保留历史直线间距；5 min 额外绕行和站级到达均为研究条件。这里仅研究出租同质服务池，各站初始 4 端口、单口 2 次/h，到达率分别 6 与 2 次/h；分类不混入私家车长驻留或公交任务。

#figure(kind: table, caption: [两邻站解析性能与经验扩容对比])[#tbl((1.5fr,1.1fr,1.1fr,1.1fr,1.4fr,1.4fr),
th([方案], [A/B 端口], [A/B 到达率], [全网占用 %], [加权等待 min], [等待大于 10 min %]),
[原配置], [4 / 4], [6 / 2], [50.00], [11.513], [27.565],
[邻站分流], [4 / 4], [4 / 4], [50.00], [2.609], [8.929],
[热点直接增枪], [5 / 4], [6 / 2], [44.44], [2.708], [9.281],
table.hline(stroke: 0.7pt))]

固定 4+4 端口，将 2 次/h 从 A 引导到 B，加权等待由 11.513 降至 2.609 min。热点加枪为 5+4 时，加权等待为 2.708 min。每站平均等待不超过 4 min、超过 10 min 的比例不超过 15% 时，两种方案均满足给定门槛；分流少一个端口，代价为额外绕行、引导或预约系统费用。

电力对照另设单口 DC 80 kW、独立可用整机能力足以支持端口、平均会话 40 kWh；它不是本章 150 kW 双枪设备的配置。按 0.96 设备效率、每站辅助 2 kW、350 kW 有功余量，4 端口满载需 335.333 kW、5 端口需 418.667 kW，后一方案超出 68.667 kW。若实际上受共享功率限制，不能沿用单口 2 次/h 服务率。分流方案在给定余量内满足同一分类门槛，仍需核查共同馈线背景。

#figure(image("tmp/paper_figures_v9_1/queue.png", width: 98%), caption: [同质出租服务池的到达率与端口敏感性。服务率为每口 2 次/h，未采用实测站流；不混入私家车或公交。])

条件到达每日持续 12 h、全年 365 日，用户时间价值 300 RUB/(车·h)，分流减少等待约 5,200.28 车·h/年；转移者每次额外绕行 5 min，增加 730 车·h，净节约约 4,470.28 车·h，折为约 134.11 万 RUB/年用户时间价值。它不是运营商利润。固定总能力和同样售电量时，网络平均能量利用率不因重分配自动提高。

=== 卢布现金流、占地与经济敏感性分析
Parus ЭСЭМ-37М-150К-2 厂家公布柜体宽、深、高为 1,100、526、1,641 mm，因此柜体底面积为 $1.100 times 0.526=0.5786$ m²。[18] 该面积既不含两辆车的停车空间，也不含交通和配电设施。厂家网页以询价方式提供价格，没有公开固定 RUB 采购价；本文的投资数字因此属于工程情景，不能标注为真实厂家报价。

对一座 450 kW/6 端口单元设置投资 1,800 万 RUB，其中接电 400 万、其他设备与土建等 1,400 万；年度固定维护、租金与管理 90 万。以上均为研究条件，厂家没有公开确定采购单价。[18] 柜体真实底面积 0.5786 m²/台，三台合计 1.7358 m²；完整场地还应按@v10-land 加入六车位、通道、配电及安全空间，不能用这个合计作土地租金面积。

售电 20 RUB/kWh 取 2024 年官方试点推荐值作参考，购电 8 RUB/kWh 为研究假设，设备效率采用规格 0.96，辅助负荷 2 kW 全天运行。[21] 每度 DC 电贡献毛利为 $20-8/0.96=11.667$ RUB/kWh，未扣固定费用、投资和税费。该价格不代表 2026 年全市统一收费；运营方真实分时收费的证据另见本节说明。

#figure(kind: table, caption: [450 kW 单元的现金流与回收（投资、负荷及购电价为条件）])[#tbl((0.7fr,1.2fr,1.0fr,1.15fr,1.15fr,1.3fr),
th([U %], [净 CF 万 RUB/年], [简单回收 年], [8% 回收 年], [14% 回收 年], [8% NPV 万 RUB]),
[5], [125.934], [14.293], [15 年未回收], [15 年未回收], [-722.071],
[10], [355.884], [5.058], [6.745], [9.413], [1,246.182],
[15], [585.834], [3.073], [3.674], [4.306], [3,214.434],
[20], [815.784], [2.206], [2.533], [2.829], [5,182.686],
table.hline(stroke: 0.7pt))]


#figure(image("tmp/paper_figures_v10/economics.png", width: 95%), caption: [同一成本及效率口径下的利用率与净现值。])

上表分析期 15 年，折现率 8%、14% 为敏感性参数，不将央行关键利率直接等同项目资本成本。经营盈亏平衡利用率为 2.262%，15 年 NPV 为零的利用率阈值在 8%、14% 下分别为 6.834%、8.634%。利用率 10% 时简单回收约 5.058 年、8% 折现回收约 6.745 年。完整项目还需加入税费、需量费、融资、设备更换及残值；表内未计项不得解释为已取得真实收益。



符合资格的 400 万接电成本，在 50% 且单站最多 200 万 RUB 的补贴条件下，本例设前 3 年等额到账。[5] 8% 折现下增加 NPV 约 171.806 万 RUB；到账安排需由实际批复替换，不预先从初始成本统一减半。

2026 年 6 月停车管理机构公告，两处特定充电综合体（停车场 9211、9131）从 6 月 8 日起在 22:00—08:00 将公布收费数值从 20 降至 14，降幅 30%。[28] 新闻原文计价单位写作 RUB/kW，缺少能量时长；本研究保留时间窗与降价事实，不将未核定单位的数值直接充当 kWh 售电合同。更不能用零售充电收费代替站点工业购电价。

私家车公共比例由 0.35 提高到 0.50，其公共交付量增加 42.86%；出租电动车数由 1,000 提高到 2,000 且等量减少私家车、保持乘用总量，日公共 DC 需求增加 47.392 MWh。两类空间代理和功率约束也会分别变化，不能只给总量乘一个统一增长系数。真实报价、车队用途登记、当前端口清单、站级会话、车辆 block 与配电余量更新后，可保持同一参数接口重算站址、设备和现金流。

== 基于道路网络的城市级选址—定容实证

=== 数据、可达性与模型口径

在第 7.2 节空间数据和第 7.3 节分类需求基础上，进一步建立单期公共充电站选址—定容—需求分配 MILP。需求侧采用 2,503 个约 800 m 规划网格，并以 GHSL 250 m 人口汇总值构造权重；候选侧采用 3,305 个去重场地。电网侧读取 Rosseti 公开的 610 条有效容量记录和状态字段（另有 15 行为 PDF 重复列序号表头，已作为解析噪音剔除），其中绿色 344 条、黄色 193 条、红色 73 条；莫斯科市共有 138 条记录，分为绿色 90 条、黄色 39 条、红色 9 条，供电中心装机容量合计为 31,765 MVA、允许接入容量合计为 4,904.3 MVA；名称匹配后 101 个节点进入模型。模型排除红色状态候选，并对映射至同一节点的设备施加聚合视在功率上限。电网侧按公开容量和绿黄红状态实施规划级节点聚合容量筛查。

道路侧使用 OpenStreetMap 机动车道构建可路由有向图，共含 800,658 个节点和 1,569,049 条有向边。依据道路长度与道路等级速度，以最短路算法计算 2,503 个规划网格至 3,305 个候选场地的静态道路网络推算路时。矩阵共含 3,693,824 个有限 OD，可达率为 44.6523%，有限路时中位数为 20.3217 min。超过 30 min 或在当前有向图中不可达的组合记为无穷；路时未使用浮动车或导航平台分时观测，因此不能称为实测路时。经 18 min 可达、电网资格与 1 km 候选稀疏化（每网格至多保留最近 K=8 个候选）筛选后，进入模型的活跃候选为 1,108 个，分配边 18,370 条，模型规模为 23,089 个变量、5,917 条约束、64,261 个非零元，固定随机种子为 20261014。每一台 150 kW 双枪整机的日承接能力按 150 kW × 12 h × 15% 折算为 0.270 MWh/d；固定站点成本暂设为 0、单台设备投资为 6 MRUB。求解器为 HiGHS：第一阶段以最大化服务量为主目标，求解状态 Optimal、耗时 0.097 s、gap 为 0；第二阶段在允许服务量下降总需求 0.01% 的容差下最小化设备情景投资，达到 60 s 时限而给出当前最好可行解（gap 1.7291%）。求解后逐网格核验需求守恒（残差 2.6×10⁻⁷）、站容量（4.4×10⁻¹⁶）、电网聚合容量（0）与整数性（0），并确认实际使用的最大分配边路时为 17.755 min，未越过 18 min 阈值。

模型采用词典序两阶段求解：第一阶段最大化可由候选场地、设备日容量和聚合电网容量共同承接的加权日需求；第二阶段在允许服务量下降总需求 0.01%（等价于服务率下降 0.01 个百分点）的容差条件下，最小化设备情景投资。需求总量为第 7.3 节两类公共直流需求之和 91.580 MWh/d（私家车 41.369 与出租车 50.211），不含公交车、市政车辆和企业运输车辆的任务型补能。#par(first-line-indent: 2em)[规划参数按公开参考或明确基准取值：设备预算参考俄罗斯市场 150 kW 级设备公开标价，基准取 6 MRUB/台；按每日 1.8 个等效满功率小时计取单台日承接量 0.270 MWh；以 10、18、30 min 敏感性结果确定 18 min 路网到站阈值；私家车日均里程参考俄罗斯电动车年均行驶量取 35 km，电耗按规划工况取 0.19 kWh/km；售电按莫斯科公开快充参考收费 20 RUB/kWh，购电折合成本取 8 RUB/kWh 并检验 6—10 RUB/kWh 变化，折现率取 8% 并以 14% 作敏感性对照；车队用途在乘用电动车总量约束下设置 1,000 辆出租、100 辆市政乘用及 200 辆企业乘用基准。]

#figure(image("tmp/paper_figures_v11/roadtime_accessibility.png", width: 100%), caption: [道路网络路时可达性分布与每网格可达候选数]) <fig-roadtime>

=== 18 min 主情景

第一阶段最高容量服务率为 98.19752%，服务量为 89.929287 MWh/d，求解状态为 Optimal、gap 为 0。此处"Optimal"仅指当前需求权重、候选筛选、道路路时、设备容量和聚合电网约束下的第一阶段服务量目标。第二阶段在限时内获得 199 个候选站、347 台 150 kW 双枪整机和 694 个公共充电枪口，设备情景投资为 2,082 MRUB；其实际容量服务率为 98.18752%，已服务 89.920129 MWh/d、未服务 1.659871 MWh/d，成本 gap 为 1.7291%。因此第二阶段结果应称为当前最好可行解，不称为已证明的全局最低成本方案。

#figure(kind: table, caption: [18 min 道路网络路时主情景结果])[#tbl((2.6fr, 1.4fr),
th([指标], [结果]),
[第一阶段最高容量服务率], [98.19752%],
[第一阶段服务量], [89.929287 MWh/d],
[第一阶段状态], [Optimal，gap=0],
[第二阶段实际容量服务率], [98.18752%],
[第二阶段已服务 / 未服务需求], [89.920129 / 1.659871 MWh/d],
[候选站数], [199],
[150 kW 双枪整机数], [347],
[公共充电枪口数], [694],
[设备情景投资], [2,082 MRUB],
[第二阶段成本 gap], [1.7291%],
)]

两套独立实现采用相同输入、候选筛选、容量、成本、电网约束和词典序目标，得到完全一致的站数、整机数和投资。两者报告的服务率仅相差 0.010 个百分点，对应第一阶段 98.19752% 的服务上界和二阶段容差下 98.18752% 的实际配置，不是配置矛盾。

#figure(image("tmp/paper_figures_v11/deployment_map.png", width: 100%), caption: [莫斯科公共充电站规划部署地图（18 min 道路网络推算路时主情景）]) <fig-deployment>

上图给出主情景的规划部署方案：左图为 13,592 个候选场地（浅灰）与 199 个选中站点（红点，面积正比于整机数）；右图按上游变电站的聚合接入状态着色，绿色表示余量充足（152 站）、黄色表示余量受限（47 站）。规划部门可据此图直接定位每个拟建站点、其设备规模与所需电网接入条件，作为后续现场踏勘、接电申请与分期建设的空间依据。

=== 路时阈值敏感性

10、18 和 30 min 三档阈值的二阶段限时可行解如下。10 min 情景服务率为 98.13207%，需 195 个候选站和 351 台整机，设备情景投资为 2,106 MRUB；18 min 与 30 min 情景的实际服务率、整机数和投资相同，均为 98.18752%、347 台和 2,082 MRUB，仅候选站数由 199 变为 200。由 18 min 放宽至 30 min 后容量服务率、整机数和投资不再改善，表明在当前数据、筛选和容量口径下，18 min 已进入服务平台；这不等于所有需求均已在 18 min 内覆盖，剩余孤立及无边网格不能仅靠放宽阈值解决。

#figure(kind: table, caption: [道路路时阈值敏感性（二阶段限时可行解）])[#tbl((1.1fr, 1.5fr, 1.0fr, 0.9fr, 1.3fr, 1.4fr, 1.1fr),
th([阈值], [二阶段实际服务率], [候选站数], [整机数], [公共充电枪口数], [设备情景投资], [成本 gap]),
[10 min], [98.13207%], [195], [351], [702], [2,106 MRUB], [2.8490%],
[18 min], [98.18752%], [199], [347], [694], [2,082 MRUB], [1.7291%],
[30 min], [98.18752%], [200], [347], [694], [2,082 MRUB], [1.8835%],
)]

三个二阶段结果均有非零成本 gap，且限时可行解质量不同，不能仅凭 10 min 投资高于 18 min 推导真实成本随阈值非单调。严格的服务能力比较应使用各自第一阶段上界；二阶段设备与投资比较必须同时给出 gap。

#figure(image("tmp/paper_figures_v11/threshold_sensitivity.png", width: 88%), caption: [路时阈值敏感性：服务率、候选站数与整机数]) <fig-threshold>

=== 传统简化方法与本文方法的定量对比

为在同一参数口径下解释模型的作用，本节先复算第 6.3 节定义的总量与设备简化基准，再保留欧氏代理与道路路时的城市级描述性对照。前两类使用相同能量、设备能力和价格；第三类的可达边集与实际服务率不同，单独报告其比较边界。

*（1）总量经验定容与共同服务量下的必要容量。* 采用城市级模型相同的 $D^"agg"=91.580$ MWh/d、$q_0=150 times 12 times 0.15/1000=0.270$ MWh/(台·d)、$c_0=6$ MRUB/台，固定站点成本仍为 0。12 h 是日承接窗口，15% 是该窗口的能力折算假设，不是对真实站级利用率的观测。按 @v113-aggregate-baseline 计算：

#figure(kind: table, caption: [总量经验定容下界与城市级空间可行配置的对照])[#tbl((1.8fr,1.3fr,0.9fr,1.2fr,1.8fr),
th([目标或方案], [目标交付 MWh/d], [整机数 / 台], [设备情景费用 / MRUB], [可行性含义]),
[100% 总量经验基准], [91.580000], [340], [2,040], [聚合必要下界，未给出站址],
[98% 总量经验基准], [89.748400], [333], [1,998], [聚合必要下界，未给出站址],
[与本文相同实际服务量的总量基准], [89.920129], [334], [2,004], [聚合必要下界，未校核道路和电网],
[本文 18 min 当前可行配置], [89.920129], [347], [2,082], [199 站；当前模型内通过容量及聚合电网约束],
)]

共同实际交付量取导出结果的 89.920129 MWh/d，98.18752% 是其已舍入的展示值。在该共同目标下，总量下界为 334 台、2,004 MRUB；当前配置为 347 台、2,082 MRUB，相差 13 台和 78 MRUB。此差额可能同时包含需求空间分布、道路可达、聚合电网、整机分布整数性和限时可行解尚未收敛的部分；不能认定 13 台全部不可避免，也不能认定某个 334 台城市方案已经被证明不可行。满额需求的 340 台与当前 347 台所对应的服务目标不同，不直接作为同服务成本比较。

当前 347 台的给定日承接能力合计为 93.690 MWh/d，实际服务后仍有 3.769871 MWh/d 聚合剩余能力，同时存在 1.659871 MWh/d 未服务需求。这一现有配置说明，总量上尚有余量时仍可能存在不可由当前站点承接的局部需求；聚合容量条件本身没有给出需求到合格站点的分配保证。本文方法的附加输出是站址、逐站设备和受约束分配，而非以更大的整机数宣称效率提高。

*（2）独立端口计时与整机共享功率。* 复用第 7.4.3 节同一确定性双出租车工况：两车同时提出请求，每车新增车载电量 41.25 kWh，车辆效率 0.95，故每车 DC 交付量 $E^"dc"=41.25/0.95=43.421053$ kWh；该交付量已包含车辆侧损耗，计时不再重复除效率。端口和车辆独占上限均取 120 kW，双枪整机总上限 150 kW，每车操作占位 3 min，要求共同到达后 30 min 内完成并释放。

#figure(kind: table, caption: [相同车辆和设备条件下独立端口计时与共享功率校核])[#tbl((1.7fr,0.9fr,1.0fr,1.1fr,1.8fr),
th([计算方法], [每车功率 / kW], [同时总功率 / kW], [每车占位 / min], [功率与截止判定]),
[构造的逐枪独立基准], [120], [240], [24.711], [计时看似小于 30 min，但超过整机上限 90 kW],
[本文等额共享条件计算], [75], [150], [37.737], [满足整机上限，但超过 30 min 截止],
)]

独立规则低估占位 13.026 min；37.737 min 是两枪各 75 kW 的等额共享结果，不代表所有充电策略的统一耗时。进一步，即使完全忽略操作时间，同一整机在共同 30 min 窗口内也有
$ 2 E^"dc"=86.842105 " kWh">150 times (30/60)=75 " kWh". $ <v113-window-energy-counterexample>
因此这两个请求在该整机、共同到达和共同截止条件下不能同时完成，该判断来自能量守恒，不依赖选择何种共享顺序。应增加可兼容整机功率、调整窗口或改变任务安排；增加同一柜体上的接口数本身不能消除不足。本对照是本文构造的简化假设反例，不是莫斯科历史车队统计或随机排队仿真。

#figure(image("tmp/paper_figures_v11/traditional_method_comparison.svg", width: 100%), caption: [传统简化基准与本文方法的两层对照。左图为共同实际服务量下的聚合必要容量下界与当前空间可行配置，不表示最优空间溢价；右图检验同一整机内两车共同 30 min 截止条件。]) <fig-traditional-comparison>

*（3）欧氏 3 km 与道路 18 min 的可达性口径对照。* 原欧氏代理结果为服务率 99.95541%、273 个站、427 台整机、854 个枪口、2,562 MRUB 设备情景投资，成本 gap 为 20.14%；当前道路方案的对应结果为 98.18752%、199 个站、347 台整机、694 个枪口、2,082 MRUB 和 1.7291%。描述性差额为服务率下降 1.76789 个百分点、站点减少 74 个、整机减少 80 台、设备投资减少 480 MRUB（18.7%）。

两者的边集、实际服务量及限时求解间隙均不同，该差额不证明同等服务约束下本文算法降低最低成本 18.7%，也不代表已经实现的财政节支或完整项目投资节省。欧氏结果沿用本论文既有历史对照，道路结果读取本次交付的城市级结果表；本节未重新运行原欧氏优化，也未将较小 gap 解释为运行速度或真实模型精度提高。

#figure(image("tmp/paper_figures_v11/euclid_vs_roadtime.png", width: 96%), caption: [欧氏距离代理与道路网络路时的已有结果对照；服务范围、服务率和求解间隙不同]) <fig-euclid-roadtime>

#figure(kind: table, caption: [不同可达性口径的城市级结果及描述性差额])[#tbl((1.5fr, 1.2fr, 1.3fr, 1.6fr),
th([可达性方案], [服务率], [站数 / 整机数 / 枪口数], [设备情景投资 / 成本 gap]),
[欧氏 3 km 代理], [99.95541%], [273 / 427 / 854], [2,562 MRUB / 20.14%],
[道路路时 18 min], [98.18752%], [199 / 347 / 694], [2,082 MRUB / 1.7291%],
[道路减欧氏], [$-1.76789$ pp], [$-74$ / $-80$ / $-160$], [$-480$ MRUB（$-18.7%$） / $-18.4109$ pp],
)]

*（4）复算范围。* 总量基准及共享功率反例已由同一参数脚本复算，结果及输入摘要随论文保存。当前交付的路时矩阵只含路时及吸附道路节点号，未包含完整逐格需求、候选列序唯一标识、筛选后的 18,370 条分配边、全部候选电网归属和节点额度；旧版参数表仍采用欧氏 3 km 与 K=3，不能替代当前 18 min、K=8 的配置。现有材料不足以独立重跑相同约束下的城市贪心基准，因此本节不报告该实验的服务率、费用或耗时。补齐完整模型输入后，才可按第 6.3 节开展固定 347 台预算或共同服务目标的算法比较。

=== 孤立网格、未服务需求与能力池关系

路时矩阵中有 43 个规划网格在 30 min 截断矩阵内对全部 3,305 个候选均不存在有限路时（其成因可能是所有路径超过 30 min，也可能是道路图拓扑不连通，二者在当前截断口径下不可区分），其中 37 个具有正需求，合计 0.814576 MWh/d。加入 18 min 阈值、电网资格、1 km 候选稀疏化和每个网格最多保留 8 个候选的规则后，共有 66 个网格在模型中没有可用分配边，对应需求 1.650712 MWh/d。模型未删除或重新归一化这些需求，而是将其保留为未服务量。43 个"矩阵孤立网格"反映道路图与吸附结果，66 个"模型无边网格"还包含阈值、电网资格和候选筛选影响，二者不能混用。

第 7.3 节的 30 个私家车能力池与 42 个出租车能力池用于分类峰时服务能力筛查，合计 72 个能力池；城市级 MILP 的 199 个候选站和 347 台整机则来自日能量分配、道路可达、候选筛选及聚合电网容量约束。两套结果回答的问题不同：前者是分类容量单元，后者是具体候选点上的设备配置，不能用 199 站替换 72 个能力池，也不能将两者解释为同一模型优化前后的增减。

=== 容量配额口径的敏感性及其运行含义

设备容量参数 $q$ 定义为单台 150 kW 双枪整机在规划口径下每日可承接的能量。本文基准取 $q=0.27$ MWh/d/台，对应 150 kW 满功率 12 h 与 15% 能量利用率的组合，即每台每日等效满功率工作 1.8 h。该取值是保守的规划配额，不是设备的物理日供能上限。

为识别该配额对结果的影响，本文在相同需求、相同候选集、相同可达边集合和相同电网聚合约束下重解了四组配额，结果见表 7-9。四组可行解的服务率差异不超过 0.003 个百分点，均接近当前分配边集合下的结构上界 98.19752%（由 66 个无可达边的规划网格对应的 1.650712 MWh/d 需求决定）；但站数在 116 至 199 之间，整机在 121 至 347 之间，设备投资在 726 至 2,082 MRUB 之间，最大差异达 2.87 倍。可见容量承接率对配额参数并不敏感，投资规模却高度敏感。

#figure(kind: table, caption: [容量配额口径敏感性（同需求、同候选、同可达边、同电网约束）])[#tbl((1.3fr, 0.9fr, 0.9fr, 0.7fr, 0.7fr, 0.9fr, 0.9fr),
  th([口径], [$q$ (MWh/d/台)], [等效满功率 h/d], [站数], [整机], [投资 (MRUB)], [成本 gap]),
  [基准 150×12×0.15], [0.270], [1.8], [199], [347], [2\,082], [1.7291%],
  [150×24×0.15], [0.540], [3.6], [187], [240], [1\,440], [24.5833%],
  [150×24×0.30], [1.080], [7.2], [116], [121], [726], [6.6116%],
  [150×12×0.50], [0.900], [6.0], [128], [131], [786], [6.8702%],
)] <tab-qunit>

配额口径不仅改变投资规模，还改变运行服务水平。本文按共享功率口径（150 kW 为整机总功率，双枪并充时每枪按 75 kW 计）对两个情景逐站做 $M/M/c$ 排队近似，结果见图 7-9。基准 199 站情景下，各站峰值等待时间的站点间中位数为 1.04 min、最大值为 1.59 min，无站点等待超过 10 min；而 116 站情景在相同需求与相同到达曲线下，116 个站点中有 76 个在峰值时段等待超过 10 min，其站点间中位数为 18.87 min、最大值为 42.10 min。

#figure(image("tmp/paper_figures_v11/qunit_service_tradeoff.png", width: 100%), caption: [容量配额对投资规模与运行服务的双重影响]) <fig-qunit-tradeoff>

这一比较表明，仅以容量承接率评价规划方案并不充分：两个情景的容量承接率几乎相同，但设备投资相差 2.87 倍（2,082 与 726 MRUB），且峰值等待的站点间中位数由 1.04 min 升至 18.87 min、超过 10 min 的站点数由 0 个增至 76 个。因此，容量配额的定义与运行服务检验应作为规划审查的必查环节，而不是可以事后补记的假设。本文保留 $q=0.27$ MWh/d/台 的 199 站配置作为在当前到达与服务时长假设下通过峰时等待筛查的保守基准，把较高吞吐假设下的 116 站配置列为待运行验证的效率情景；后者能否实施取决于逐站实测到达率、服务时长和共享功率分配曲线。

=== 结果边界

本节"道路路时"专指依据 OpenStreetMap 道路拓扑和道路等级速度得到的静态推算值，不包括分时拥堵、信号延误、转向惩罚、施工、天气及停车场内部接驳。规划网格质心和候选坐标吸附到最近道路节点，离网距离未计入时间，43 个矩阵孤立网格仍需核验断图、访问权限、边界瓦片和吸附误差。2,503 个约 800 m 规则网格并非正式交通小区，出租车空间需求尚未由订单或轨迹校准。

模型的 98.19752% 是规划口径下的最高容量服务率，不是实测订单完成率、即到即充率或满意度；第二阶段成本 gap 为 1.7291%，故 199 站、347 台和 2,082 MRUB 不能称为全局最优。2,082 MRUB 仅按 6 MRUB/台计取设备情景成本，固定站点成本为 0，不含土地、土建、接电、储能、运维、税费和融资，也不得直接代入第 7.5 节 450 kW 单元的 5.058 年简单回收期和 6.745 年折现回收期。候选点尚未逐站完成产权、入口、消防、施工、馈线、潮流及接入审批，199 个候选站不能表述为已具备施工条件的建设清单。

== 赛题验收项对照

按赛题列出的五类证据逐项核对如下。

#figure(kind: table, caption: [赛题验收证据与本文对应内容])[#tbl((1.5fr, 2.0fr, 0.8fr, 2.4fr),
  th([赛题要求的证据], [本文对应内容], [完成程度], [说明]),
  [部署地图（map-based visualization）], [§7.6.2 主情景部署地图], [已完成规划可视化], [@fig-deployment 的 199 站双面板部署图：左图为候选场地与选中站点（点面积正比于整机数），右图按上游变电站聚合接入状态着色；展示站点真实经纬度、整机数与电网接入条件，可直接用于现场踏勘、接电申请与分期建设排序。],
  [站级性能仿真（simulation of station performance）], [§7.4.3 分车型受电及共享功率计算、§7.5.1 同质出租服务池解析排队表；第 6 章事件模型], [未完成], [已有确定性守恒计算与 M/M/c 解析近似，非随机排队实验，事件模型尚未实施；需真实站级到达、服务、功率共享、故障与离队样本。],
  [利用率预测（projected station utilization）], [§7.5.2 利用率与净现值条件敏感性表], [条件算例], [已比较给定利用率下的净现值与回收期，但利用率为敏感性输入，非由真实站级需求与部署方案预测得到。],
  [相邻站点负荷分配影响（load distribution between stations）], [§7.5.1 同质出租服务池到达率与端口敏感性表，A/B 两站分流对照], [条件算例], [已计算在假设绕行与到达率下把 2 次/h 由 A 引导至 B 的等待变化及接入余量影响，不证明真实可达或共同馈线安全。],
  [多年情景分析（scenario analysis over several years）], [§7.3.3 分类增长情景公共直流需求图及 2025—2030 年需求、能力池表], [条件算例], [已给出私家车增长与出租固定规模下的分年需求与能力池筛查，参数未经历史校准，未形成逐年真实站址建设方案。])]

== 本章小结

本章贯通分类需求、连通分区、设备与任务校核、邻站分流和卢布现金流评价，并完成 18 min 道路可达情景下 199 站、347 台整机的规划部署及地图表达，实现 98.18752% 容量服务率、2,082 MRUB 设备投资和 1.7291% 成本 gap。该结果反向检验了第 2—6 章从分类统计、需求生成和连通分区到配置、服务及经济评价的衔接关系，说明五个模块的接口可以闭合。

= 结论与展望

== 主要研究结论
本文建立了“统计口径—分类预测—交通与空间需求—选址配置—精细评价”的通用模型链。私家车采用全动力规模与电动化渗透率分立预测；出租车保留运营规模、更新及电动化路径；公交、市政和企业运输以运力或任务产能与更新计划形成规模约束。运行耗能、补能触发和空间归属在需求章统一生成，站址与设备决策随后接收同一请求版本，从章节结构和数学接口上区分车辆数量、交通活动与充电配置。

分区模型以分类车辆密度、唯一路径活动、驻留及城市用途特征构造加权距离，并通过连通流与规模边界保证空间组织的可审计性。莫斯科同期人口和建筑资料支持行政单元的活动类型比较；局部道路几何条件例检验区域化过程，但不替代实际电动车与交通分区。模型的迁移依赖当地统计、活动和配电资料替换，不依赖城市名称或固定经验比例。

在本章明确的用途和运行假设下，私家车与出租车公共 DC 交付量分别为 41.369、50.211 MWh/d，分类六端口能力池筛查为 30、42 个。该结果是容量需求，不是已选出的新增站址。公交 е10 两端各 109 条公开事件为时刻输入提供可追溯资料，但缺少日类型和逐车任务串，不能据此直接给出运营排班或当前班次准点率。

确定性设备对照显示，两个端口受 150 kW 共享总功率限制时，出租车占位由独占的 24.711 min 延至 37.737 min，超过给定 30 min 窗口；增加接口并不等于增加整机功率。50 辆公交给定夜间任务需要 10 个兼容端口，低温任务耗能超过电池容量时，单纯增加充电枪无法解决。邻站分流条件例将加权等待由 11.513 min 降至 2.609 min，收益受可达、接口和同一上游负荷限制。

450 kW 经济条件例在 10% 能量利用率、明确价格和成本假设下，简单回收期为 5.058 年，8% 折现回收期为 6.745 年。贡献毛利、经营盈亏与资本回收采用不同指标，柜体底面积与完整场地成本也分别核算。

在城市级实证中，本文以包含 800,658 个节点和 1,569,049 条有向边的 OpenStreetMap 机动车路网，构建 2,503 个规划网格至 3,305 个候选场地的静态道路网络推算路时矩阵。18 min 主情景第一阶段最高容量服务率为 98.19752%，求解状态为 Optimal；第二阶段在 0.01 个百分点服务容差下取得 199 个候选站、347 台 150 kW 双枪整机、694 个公共充电枪口和 2,082 MRUB 设备情景投资的当前最好可行解，实际容量服务率为 98.18752%，成本 gap 为 1.7291%。10、18、30 min 情景的二阶段实际服务率分别为 98.13207%、98.18752% 和 98.18752%；18 min 放宽至 30 min 后服务率、整机数和投资不再变化。两套独立实现所得站数、整机数和投资完全一致，服务率仅因两阶段容差口径相差 0.010 个百分点。

相对于欧氏 3 km 代理方案，道路路时 18 min 方案仍保持 98% 以上容量服务率，同时候选站由 273 个降为 199 个、整机由 427 台降为 347 台、设备情景投资由 2,562 MRUB 降为 2,082 MRUB，减少 480 MRUB、降幅 18.7%，成本 gap 由 20.14% 降至 1.7291%。上述差额同时受到可达边集、实际服务率及非零求解间隙影响，只是两套既有可行解的描述性比较，不证明共同服务约束下的算法投资优势，也不代表已经实现的财政节支。矩阵中 43 个网格完全孤立，其中 37 个有正需求、合计 0.814576 MWh/d；候选与电网筛选后 66 个模型无边网格对应 1.650712 MWh/d，说明剩余缺口不能通过放宽路时阈值完全消除。

传统简化基准对照补充了两项机制解释：在与本文相同的实际服务量和日承接能力下，总量经验规则仅给出 334 台的聚合必要下界，未给出可行站址；在两车共用 150 kW 整机的工况中，逐枪独立计时隐含的 240 kW 并发功率违反整机上限。本文方法由道路、电网与共享功率约束补充这些基准没有提供的可行性条件；当前配置相对总量下界的 13 台差额不被解释为已证明必需的空间成本。

第 7.6 节完成的规划尺度求解为后续工程级验证提供了统一的参数接口：补入用途联合登记、唯一行程、当前端口、车辆任务串、接入余量与真实合同后，可在同一接口下更新站址、设备与现金流结果。

容量配额敏感性分析给出了一项超出规模结论本身的发现：在相同需求与相同可达条件下，容量承接率对单台日承接配额几乎不敏感，而设备投资规模对同一配额高度敏感（726 至 2,082 MRUB，相差 2.87 倍）；进一步按共享功率口径做逐站排队近似时，高配额假设对应的 116 站方案出现 76 个站点峰值等待超过 10 min，而基准 199 站方案各站峰值等待的站点间中位数为 1.04 min、最大值为 1.59 min。这说明单报承接率不足以支撑建设规模判断，规划必须在同一接口下同时审查容量配额定义与运行服务水平。本文因此保留 199 站、347 台、2,082 MRUB 作为在当前到达与服务时长假设下通过峰时等待筛查的保守基准方案，并将 116 站方案列为待运行验证的效率情景。

#pagebreak()

== 主要创新与竞赛贡献

（1）多类型车辆供需耦合的统一模型链：本文在同一统计边界内组织私家车、出租车、公交车、市政车辆和企业运输车辆，从分类规模、运行任务和空间需求一直传递至站址配置及评价；与将不同用户合并为平均车型或分别孤立规划的做法相比，其差异是保留各类别的渠道、驻留、接口、服务门槛和硬任务约束，同时通过共同场地和上游电力映射实现资源耦合。

（2）渠道守恒与唯一事件去重的需求生成：本文先按家庭、工作地、公共和专用等渠道分配电量，再由车辆活动链、运营班次或任务触发请求，并对外部货运采用唯一车辆—行程—日期键去除重复观测；与把登记量、断面流量或多渠道会话直接相加的做法相比，其差异是同时保存电量守恒、会话守恒和路径事件唯一性，避免重复形成规划需求。

（3）共享功率及服务—经济一致性校核：本文区分整机总直流功率、物理充电枪数量和最大并充数，以事件状态更新多车共享时的实际功率与占位，并仅将通过车辆任务、并发和电力边界校核的交付、购电及付款轨迹送入经济评价；与按每枪铭牌功率独立计时或把回收期同物理可行性分开计算的做法相比，其差异是使服务性能、电网约束和现金流基于同一方案、同一能量轨迹。

== 适用范围与研究局限

本文适用于能够按统一接口提供车辆分类、运行活动、候选场地、设备能力、配电条件和价格成本资料的城市公共充电站规划。模型本身可通过替换当地统计、活动和配电参数迁移，但第 7 章现有结果是莫斯科条件算例：局部道路分区不是完整市域真实交通分区，分类能力池不是已选出的新增站址，官方地址也不等同于已经验证的部署地图。

数据方面，现有公开资料尚不能形成完整的用途—动力联合登记、唯一路径行程、当前公共充电枪与存量资产、站级会话、公交逐车任务串和配电接入余量。公交 е10 两端各 109 条公开事件只能作为时刻输入，因缺少日类型和逐车任务串，不能推出真实运营排班或当前班次准点率；经济计算所用报价、购售电价格和部分成本为研究条件，不得解释为已取得真实收益。

验证方面，本文已完成三项可复算的校核：需求守恒与站容量残差在 10⁻⁷ 量级、两套独立实现站数与投资完全一致、路时阈值在 10—30 min 区间进入服务平台。在这些校核之外，尚有几项工作留待数据补齐后开展：实测分时路时可用于标定推算速度，随机微观仿真可用于验证解析排队的适用性，馈线潮流与短路电流计算、以及逐站土地权属与接入审批，可把本方案从规划级推进到工程级。第 7.6 节给出的 199 个站点与 2,082 MRUB 设备投资是当前模型参数下已获得的最好可行解，其成本 gap 为 1.7291%；接入实测数据后可在同一参数接口上重算并收紧该间隙。

=== 算例数据来源与自定性总表

本节按两个维度逐项登记算例的主要数据、参数、模型输出与验证证据，避免把情景假设写成观测事实。第一个维度为#strong[对象性质]：外部数据、外部数据派生、研究构造、参数假设、模型输出、缺失；第二个维度为#strong[证据状态]：有来源分 A（官方公开事件或厂家一手规格）、B（机构或运营方公开披露）、C（开放数据及其派生）三级，另设"自定"（无外部观测、以明确情景假设给定）、"可复现派生"（由本项目规则或几何构造生成）、"可复算"（模型输出，可由脚本复算）与"缺失"（当前公开渠道无法取得）。合计登记 45 项。

#{
  // ★ V5-H2：仅对本表局部允许跨页，覆盖全局 breakable:false
  show figure.where(kind: table): set block(breakable: true)
  figure(kind: table, caption: [算例数据、参数、输出与验证证据总表])[#tbl((0.9fr, 1.9fr, 1.1fr, 1.2fr, 2.6fr),
th([类别], [数据项], [对象性质], [证据状态], [来源与依据]),
[数据基础], [规划网格数量与几何], [研究构造], [可复现派生], [由 Moscow_taz_node.csv 派生的 2,503 个规则网格；论文 §7.2 表格合计一致],
[数据基础], [网格人口权重], [外部数据+派生], [C（开放数据派生）], [GHSL 250 m 栅格逐格汇总至网格；覆盖 2,503/2,503，对账系数 0.986],
[数据基础], [莫斯科市界], [外部数据], [C（开放数据）], [GeoBoundaries ADM1 开放多边形数据],
[数据基础], [道路网络], [外部数据], [C（开放数据）], [OpenStreetMap 开放机动车道；800,658 节点 / 1,569,049 有向边],
[数据基础], [路网等级限速], [参数假设], [自定], [按道路等级默认速度（motorway 100 / trunk 80 / primary 60 km/h 等）；未用实测速度标定],
[数据基础], [候选场地清单], [外部数据+派生], [C（开放数据派生）], [OSM 停车场与商业设施去重后 3,305 个；非官方许可清单],
[数据基础], [场地产权与工程条件], [缺失], [缺失], [无土地权属、出入口、消防、施工许可数据],
[数据基础], [现状公共充电站], [外部数据], [B（机构披露）], [Rosseti 官网：85 座 ЭЗС（莫斯科市 21 座）；另 450 站 / 7,000 站为不同口径],
[数据基础], [现状站端口与功率明细], [缺失], [缺失], [无站级端口数、功率、利用率数据],
[数据基础], [变电站容量与状态], [外部数据], [B（机构披露）], [Rosseti 官方 610 条有效记录（绿 344 / 黄 193 / 红 73）；15 行 PDF 表头噪音已剔除],
[数据基础], [变电站—馈线归属], [缺失], [缺失], [无馈线追踪、潮流、短路电流、保护配合、N-1 校核],
[数据基础], [电力线拓扑背景], [外部数据], [C（开放数据）], [powerlines.one（莫大地理系，CC BY 4.0）384 条市内电力线],
[① 规模层], [私家车登记保有量与电动化份额], [外部数据], [B（统计与报道）], [B 级仅背书登记的 EV 总量、乘用与货运比例及电动化份额；论文 §7.1。本文进一步按用途拆分出的私家车、出租、市政与企业数量属研究分割，不在此来源背书范围内，见下条],
[① 规模层], [出租车运营规模], [外部数据], [B（统计与报道）], [许可与在营规模公开数据],
[① 规模层], [公交运行规模], [外部数据], [B（运营方披露）], [运营方 2024-02 报 1,470 辆 / 2025-01 超 2,300 辆 / 2026-08 超 3,100 辆],
[① 规模层], [市政与企业车辆规模], [用途分割假设], [自定], [由登记 EV 总量按用途拆分出的研究假设（市政乘用 100 辆、企业乘用 200 辆），非独立外部观测],
[① 规模层], [Logistic/Gompertz 参数], [参数假设], [自定], [论文作为可校准参数接口给出；未做历史拟合],
[① 规模层], [历史参数拟合与回测], [缺失], [缺失], [未完成样本外回测],
[② 需求层], [私家车/出租车公共直流日需求], [条件计算输出], [可复算（依赖自定参数）], [41.369 / 50.211 MWh/d，合计 91.580 MWh/d；由车辆规模、日均里程、电耗与公共比例等自定参数经第 4 章公式推出，脚本可复算],
[② 需求层], [车辆日均里程与电耗], [参数假设], [自定], [35 / 250 km/d 等参数为研究假设],
[② 需求层], [到达电量、目标电量、截止窗口], [参数假设], [自定], [按活动链与 SOC 递推生成；未用实测会话数据校准],
[② 需求层], [出租车空间权重], [外部数据缺失；当前采用自定降级代理], [缺失（订单与轨迹）；代理为自定], [缺失项：出租车订单与轨迹数据。当前第 7.3 节采用公共建筑分布代理、第 7.6 节采用 GHSL 人口权重作为降级代理，代理本身属自定],
[② 需求层], [公交 е10 时刻事件], [外部数据], [A（官方公开事件）], [两端各 109 条官方公开事件；缺日类型与逐车任务串],
[② 需求层], [分时到达率与服务时长], [参数假设], [自定], [泊松到达 + 指数服务（论文 §7.5.1 解析排队与第 6 章事件模型口径）；到达率由峰时占比参数给定，未逐时校准],
[③ 分区层], [八邻域网格邻接], [研究构造], [可复现派生], [由网格几何生成，37,644 条存储行去重得 18,822 条唯一有向邻接],
[③ 分区层], [分区特征权重], [参数假设], [自定], [道路长度代理密度 0.45 / 节点密度 0.35 / 车道 0.20；几何紧凑项 0.35],
[③ 分区层], [分区数量与尺度], [参数假设], [自定], [Ward 层次合并选全图 9 区；50–1,000 格为求解组织尺度],
[③ 分区层], [区内真实绕行/等待观测], [缺失], [缺失], [无 OD 观测数据用于分区验证],
[④ 规划层], [候选场地 1 km 稀疏化与 K=8 规则], [参数假设], [自定], [规划计算规则，非外部规定],
[④ 规划层], [150 kW 双枪整机规格], [外部数据], [A（厂家一手规格）], [Парус ЭСЭМ-37М-150К-2 厂家公开规格],
[④ 规划层], [双枪功率共享策略], [参数假设], [自定], [两车同时接入时各 75 kW 均分；论文 §7.4.3],
[④ 规划层], [每台日承接能力 0.270 MWh/d], [参数假设], [自定], [150 kW × 12 h × 15% 折算；未逐会话模拟],
[④ 规划层], [设备单价 6 MRUB/台], [参数假设], [自定], [固定站点成本暂设为 0；未含土建、接电、运维、税费、融资],
[④ 规划层], [服务率容差 0.01 个百分点], [参数假设], [自定], [词典序第二阶段的服务上界容差],
[④ 规划层], [18 min 服务窗口阈值], [参数假设], [自定], [研究设定；经 10/18/30 min 敏感性验证进入平台],
[④ 规划层], [电网聚合约束口径], [参数假设], [自定], [allowed_MVA 作为规划级聚合容量代理，非项目专属额度],
[④ 规划层], [完整项目投资报价], [缺失], [缺失], [无设备以外（土建、接电、运维、税费、融资）报价],
[⑤ 评价层], [邻站分流等待改善], [条件计算输出], [可复算（依赖自定参数）], [11.513 → 2.609 min；在给定分流参数与到达率假设下的解析排队条件算例，依赖自定参数],
[⑤ 评价层], [450 kW 单元回收期], [条件计算输出], [可复算（依赖自定参数）], [10% 利用率下简单回收期 5.058 年、8% 折现回收期 6.745 年；独立条件经济算例，依赖自定价格与成本参数],
[⑤ 评价层], [电价与购电成本], [参数假设], [自定], [情景价格，非实际购电合同],
[⑤ 评价层], [随机微观仿真], [缺失], [缺失], [未实施；M/M/c 仅用于机制核验],
[⑤ 评价层], [站级实测利用率], [缺失], [缺失], [无站级会话日志],
[⑤ 评价层], [传统简化基准与对照结果], [条件计算输出], [可复算（依赖自定参数）], [§6.3 与 §7.6.4：总量下界 340 / 333 / 334 台；独立计时 24.711 min、共享 37.737 min；欧氏与道路差额不作同条件算法优势证明],
[模型输出], [MILP 选址—定容结果], [模型输出], [可复算], [HiGHS 求解；输出 #raw("03_输出/结果/MOS_milp_v3.0.0.csv")；23,089 变量 / 5,917 约束 / 64,261 非零；第一阶段 Optimal（0.097 s, gap 0），二阶段 60 s 时限 gap 1.7291%],
[模型输出], [双实现交叉验证], [模型输出], [可复算], [MOS_step_F2_milp_realtime.py（Hermes 版）与同目录 Codex 独立实现各跑一遍，站数/整机/投资完全一致，服务率差 0.010 个百分点；两套程序的独立性由各自入口与输出分别留档],
)]
}

由表可见，本算例的#strong[外部有来源数据]主要包括三类：官方公开事件与厂家一手规格（A 级，如公交 е10 时刻事件、双枪整机规格）、机构或运营方公开披露（B 级，如 Rosseti 电网容量与充电站建设规模、车辆规模统计）、开放地理数据及其派生（C 级，如 OSM 道路与候选场地、GeoBoundaries 市界、powerlines.one 电力线、GHSL 人口栅格）。模型的#strong[核心参数]——车辆里程与电耗、到达规律、设备单价、共享功率策略、路网等级限速、候选稀疏化规则——目前多以明确情景假设给定，属自定项；这些参数均可由后续实测替换。#strong[仍缺失]的关键输入包括：场地产权与工程条件、现状站公共充电枪与功率明细、变电站—馈线归属与潮流边界、出租车订单与轨迹、站级会话日志以及完整项目投资报价。上述缺失项决定了本文结果的边界：服务率是规划口径的容量承接比例，设备投资是情景成本，均不等同于工程实施结论。

本节对应第 7 章条件算例，与第 2—6 章的方法表述一致：方法章给出参数接口与替换规则，本表登记当前实际取值及其证据状态，以便后续在同一接口下更新。

== 进一步工作与展望

后续应优先补齐用途与动力联合登记及唯一车辆标识，建立可核验的唯一行程、订单或 OD 数据，并完善现状整机、公共充电枪、并充通道、故障和投运年份清单。在专用车队方面，应取得公交和作业车辆的逐车任务串、真实到离场时间、车型电池与受电参数；在工程方面，应补充候选地入口和权属、节点背景负荷、馈线与变电站接入余量、阻抗及扩容条件。

经济评价还需以真实设备报价、接电批复、购售电合同、税费、融资、运维、设备更换和残值资料替换研究条件。上述资料可在不改变模型链的前提下接入同一车辆—请求—设备—电力—现金流接口，重新生成多年需求与候选模式，在补齐工程级数据后重新开展并更新全城站址求解与工程验证、随机事件仿真、真实电网校核和同条件方案比较，并报告可行性、求解间隙及不确定性区间。

#heading(numbering: none)[参考文献]
#set par(first-line-indent: 0pt, leading: 0.95em, spacing: 0.95em, justify: false)
#set text(font: body-fonts, size: 12pt)
[1] Департамент транспорта Москвы. #link("https://transport.mos.ru/mostrans/all_news/104856")[Электробусы надежно работают в морозы]#box[[EB/OL]]. (2021-01-20)[2026-10-12].

[2] WOOD E，BORLAUG B，MONIOT M，et al. The 2030 National Charging Network: Estimating U.S. Light-Duty Demand for Electric Vehicle Charging Infrastructure#box[[R/OL]]. NREL/TP-5400-85654，2023. DOI: #link("https://doi.org/10.2172/1988020")[10.2172/1988020].

[3] AL-DAHABREH N，SAYED M A，SARIEDDINE K，et al. A Data-Driven Framework for Improving Public EV Charging Infrastructure: Modeling and Forecasting#box[[J/OL]]. IEEE Transactions on Intelligent Transportation Systems，2024，25(6): 5935–5948. DOI: #link("https://doi.org/10.1109/TITS.2023.3337324")[10.1109/TITS.2023.3337324].

[4] VARMA S M，CASTRO F，MAGULURI S T. Electric Vehicle Fleet and Charging Infrastructure Planning#box[[J/OL]]. Management Science，2026，72(8): 7193–7210. DOI: #link("https://doi.org/10.1287/mnsc.2024.08524")[10.1287/mnsc.2024.08524].

[5] Департамент транспорта Москвы. Субсидии，компенсация затрат на технологическое присоединение#box[[EB/OL]]. 2025—2026 公开程序[2026-10-07]. #link("https://transport.mos.ru/electro/subsidy")[transport.mos.ru/electro/subsidy].

[6] Мосстат. Москва в цифрах 2024#box[[R/OL]]. 2025，表 4.1—4.2，纸页 15[2026-10-07]. #link("https://77.rosstat.gov.ru/storage/mediabank/Москва%20в%20цифрах%202024(1).pdf")[77.rosstat.gov.ru 官方统计汇编].

[7] Департамент природопользования и охраны окружающей среды города Москвы. Доклад о состоянии окружающей среды в городе Москве в 2024 году#box[[R/OL]]. 图 4.20 及续页，GIBDD 2025 年初登记口径[2026-10-07]. #link("https://www.mos.ru/upload/content/files/ce91e7d457ac339d0b3ceb1fd881298e/DokladosostoniiokryjausheisredivgorodeMokvev2024gody.pdf")[mos.ru 官方环境报告].

[8] Правительство Москвы. Дорожная карта города Москвы по содействию развитию конкуренции на 2026—2030 годы，проект 09.04.2026#box[[R/OL]]. 2026，纸页 57[2026-10-07]. #link("https://www.mos.ru/upload/documents/files/635/DorojnayakartagorodaMoskvi%28proekt09042026%29.pdf")[mos.ru 路线图草案]. 市域出租车口径，2025-12-31.

[9] Департамент транспорта Москвы. На автомобилях каршеринга в Москве#box[[EB/OL]]. 2025-07-23[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/125508")[transport.mos.ru/mostrans/all_news/125508].

[10] Департамент транспорта Москвы. Более 2300 электробусов в Москве#box[[EB/OL]]. 2025-03-04[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/123499")[transport.mos.ru/mostrans/all_news/123499].

[11] Правительство Москвы. Развитие электротранспорта города Москвы и зарядной инфраструктуры для электротранспорта#box[[R/OL]]. Вестник Москвы，2026(3)，том 1，节 1.2.4.10[2026-10-07]. #link("https://vestnikmoscow.mos.ru/wp-content/uploads/2026/01/zhurnal-vestnik-moskvy-%E2%84%96-3-tom-1.pdf")[vestnikmoscow.mos.ru 官方能源规划文件].

[12] Департамент транспорта Москвы. Уже 2 млн зарядных сессий совершили пользователи на станциях проекта Энергия Москвы#box[[EB/OL]]. 2026-08-21[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/131255")[transport.mos.ru/mostrans/all_news/131255].

[13] Департамент транспорта Москвы. Схема размещения зарядных станций для электромобилей в городе Москве#box[[EB/OL]]. 2024-11-26，приказ №61-02-680/24[2026-10-07]. #link("https://parking.mos.ru/upload/iblock/27f/gdmicqchuoiydjitk92fml55sremdl4m.pdf")[parking.mos.ru 官方批准配置清单].

[14] Департамент транспорта Москвы. Развитие зарядной инфраструктуры и аукцион на размещение ЭЗС#box[[EB/OL]]. 2025-09-19[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/126400")[transport.mos.ru/mostrans/all_news/126400].

[15] KCHAOU-BOUJELBEN M. Charging station location problem: A comprehensive review on models and solution approaches#box[[J/OL]]. Transportation Research Part C: Emerging Technologies，2021，132: 103376. DOI: #link("https://doi.org/10.1016/j.trc.2021.103376")[10.1016/j.trc.2021.103376].

[16] Департамент транспорта Москвы. Московский скоростной диаметр в часы пик#box[[EB/OL]]. 2025-01-15[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/122992")[transport.mos.ru/mostrans/all_news/122992].

[17] Департамент транспорта Москвы. Размещение электрозарядных комплексов в городе Москве#box[[EB/OL]]. Приказ №61-02-41/26，2026-02-09[2026-10-07]. #link("https://transport.mos.ru/electro/ezk")[transport.mos.ru/electro/ezk].

[18] Парус электро. Зарядные станции электромобилей，ЭСЭМ-37М-150К-2 и другие модели#box[[EB/OL]]. [2026-10-07]. #link("https://parus-electro.ru/catalog/zaryadnie_stanzii_electromobilei/")[parus-electro.ru 官方设备目录].

[19] Департамент транспорта Москвы. Расписание маршрута е10 Саларьево—Китай-город#box[[DB/OL]]. [2026-10-09]. #link("https://transport.mos.ru/transport/schedule/route/1054")[transport.mos.ru/transport/schedule/route/1054]. 官方页面索引快照；日类型及生效日期未标明，无车辆 block.

[20] Россети Московский регион. Технологическое присоединение от 150 до 670 кВт#box[[EB/OL]]. [2026-10-07]. #link("https://utp.rossetimr.ru/tp-150-670/apply-150-670")[utp.rossetimr.ru 接电申请与技术条件].

[21] Департамент транспорта Москвы. Запустили пилотный проект на 39 новых зарядных станциях#box[[EB/OL]]. 2024-12-04[2026-10-07]. #link("https://transport.mos.ru/mostrans/all_news/122471")[transport.mos.ru/mostrans/all_news/122471]. 推荐收费 20 RUB/kWh 为当时试点参考值.

[22] Банк России. Ключевая ставка Банка России#box[[DB/OL]]. 2026-10-06[2026-10-07]. #link("https://cbr.ru/hd_base/KeyRate")[cbr.ru/hd_base/KeyRate].

[23] ООО «АТЭС», Департамент жилищно-коммунального хозяйства города Москвы. Схема теплоснабжения города Москвы на период до 2035 года (актуализация на 2026 год): Том 3, Книга 3.1#box[[R/OL]]. Москва, 2025，表 1.2、1.3，纸页 23—25；数据截至 2024-01-01[2026-10-09]. #link("https://www.mos.ru/upload/documents/files/2413/Tom3Kniga31Ytvchast.pdf")[mos.ru 政府原文].

[24] ГУП «Мосгортранс». #link("https://mosgortrans.ru/press/news/s-nachala-goda-v-parki-mosgortransa-prishlo-bolee-30-elektrobusov/")[С начала года в парки Мосгортранса пришло более 30 электробусов]#box[[EB/OL]]. (2024-02-07)[2026-10-12].

[25] ГУП «Мосгортранс». С начала года на трамваях, автобусах и электробусах пассажиры совершили свыше 700 млн поездок#box[[EB/OL]]. (2026-06-29)[2026-10-09]. #link("https://mosgortrans.ru/press/news/s-nachala-goda-na-tramvayakh-avtobusakh-i-elektrobusakh-passazhiry-sovershili-svyshe-700-mln-poezdok/")[mosgortrans.ru 运营及合同交付资料].

[26] Парус электро. Зарядная станция электромобилей ЭСЭМ-37М-150К-2: описание и спецификация#box[[EB/OL]]. АПСМ.436629.002-05.02，页 1—3，无公开发布日期[2026-10-09]. #link("https://parus-electro.ru/documents/ev_charger/specification_esem37%D0%9C_150k_2.pdf")[厂家正式规格 PDF]. 整机 150 kW、两车并充、规格效率 96%.

[27] Департамент транспорта Москвы. Размещение ЭЗС на арендованной территории#box[[EB/OL]]. 无公开发布日期[2026-10-09]. #link("https://transport.mos.ru/electro/placement")[莫斯科场地布置规则].

[28] ГКУ «АМПП». На зарядных комплексах на парковках у метро «Волоколамская» и МЦК Измайлово вводится ночной тариф с 8 июня#box[[EB/OL]]. (2026-06-04)[2026-10-09]. #link("https://parking.mos.ru/news/6587/")[官方两处夜间收费公告]. 新闻原文单位为 RUB/kW，未据此代替能量计费合同.

[29] Департамент транспорта Москвы. Уже 1 месяц мы тестируем уникальный электробус-гармошку в Москве#box[[EB/OL]]. (2025-07-04)[2026-10-09]. #link("https://transport.mos.ru/mostrans/all_news/125197")[е10 试运行车型报道].

#block(breakable: false)[
[30] ASSUNÇÃO R M, NEVES M C, CÂMARA G, et al. Efficient regionalization techniques for socio-economic geographical units using minimum spanning trees#box[[J/OL]]. International Journal of Geographical Information Science, 2006, 20(7): 797–811. DOI: #link("https://doi.org/10.1080/13658810600665111")[10.1080/13658810600665111].
]

[31] DUQUE J C, CHURCH R L, MIDDLETON R S. The p-regions problem#box[[J/OL]]. Geographical Analysis, 2011, 43(1): 104–126. DOI: #link("https://doi.org/10.1111/j.1538-4632.2010.00810.x")[10.1111/j.1538-4632.2010.00810.x].




[32] Департамент транспорта Москвы. #link("https://transport.mos.ru/mostrans/all_news/108988")[Московские электробусы работают уже четвертую зиму подряд, даже в сильные морозы]#box[[EB/OL]]. (2022-01-13)[2026-10-12].

[33] ГУП «Мосгортранс». #link("https://www.mosgortrans.ru/press/news/bolshe-2300-elektrobusov-v-moskve/")[Больше 2300 электробусов в Москве]#box[[EB/OL]]. (2025-01-31)[2026-10-12].

[34] ГУП «Мосгортранс». #link("https://mosgortrans.ru/press/news/rasskazyvaem-kak-sozdayut-samye-sovremennye-elektrobusy-kamaz-dlya-moskvy/")[Рассказываем, как создают самые современные электробусы КАМАЗ для Москвы]#box[[EB/OL]]. (2026-08-21)[2026-10-12].


[35] NITI AAYOG, MINISTRY OF POWER, DEPARTMENT OF SCIENCE AND TECHNOLOGY, et al. Handbook for Electric Vehicle Charging Infrastructure Implementation: Version 1#box[[R/OL]]. 2021: 40-41[2026-10-15]. #link("https://www.niti.gov.in/sites/default/files/2023-02/EV_Handbook_Final_14Oct.pdf")[NITI Aayog 官方实施手册].

[36] CHURCH R, REVELLE C. The maximal covering location problem#box[[J/OL]]. Papers in Regional Science, 1974, 32(1): 101-118. DOI: #link("https://doi.org/10.1111/j.1435-5597.1974.tb00902.x")[10.1111/j.1435-5597.1974.tb00902.x].
#set text(size: 12pt)
#set par(first-line-indent: (amount: 2em, all: true), leading: 0.95em, spacing: 0.95em, justify: true)

#pagebreak()
#heading(numbering: none)[附录 A 数据接口与性能验证规范]
完整工程输入包括：互斥车辆用途与动力登记；逐时活动或订单/OD；真实路径、入口和交通时间；车辆电池与接口参数；现状整机、物理端口、并充通道和停机；场地权利及车位；公交逐车任务链；站点及上游额定容量、背景负荷、阻抗、允许余量与扩容工程；储能及本地发电条件；设备报价、购售电合同、税费、运维及补贴资格。每项记录保存观测时间、单位、地理边界、来源与版本。

充电性能验证以已生成的请求和部署方案为输入，事件至少包含车辆到达、排队加入/放弃、开始服务、功率共享调整、充电完成、设备故障及恢复、公交发车与储能更新。输出按车辆类别、站点、代表日和年份报告会话/能量完成率、平均和分位等待、超过阈值概率、端口占用、能量利用、邻站转移、公交缺电/延误、配电峰值与现金流。随机验证应固定随机种子、比较相同需求样本并报告重复运行区间；本文未实施该平台或完整事件验证。

部署地图应同时表达实际候选入口、存量与新增属性、每站整机及端口、功率、年期与供电归属。公共与公交专用点采用不同符号。仅有 GIS 热力不能证明模型有效，地图必须与逐时负荷、车辆任务和接入校核结果一致。第 7 章应用中的官方地址仅作场地证据，条件区域表仅作能力需求；均不解释为已验证部署地图。
#pagebreak()
#heading(numbering: none)[附录 B 计算口径与可复算记录]
全文基期规模、用途分割、充电渠道、分年能力、分区归属、充电时间、排队、储能能量和现金流采用同一输入版本。官方观测、厂家规格与研究假设分别保存来源、统计日期、单位和边界。表格中的显示精度不代表原始输入具有相同统计精度；车辆整数采用明确四舍五入规则，区域请求的期望量允许小数。

模型复核依次执行互斥分类总量、逐类会话和交付能量、区际请求守恒、整机总功率、端口并发、逐车发车与日终能量、设备累计投运及现金流一致性检查。辅助能耗只计一次；AC 与 DC 的转换效率分别处理；装机功率与接入余量分别记录；公交和应急任务不允许以一般未服务罚款放松。

保有量预测的增长率、扩散参数和任务产能均须标记估计方式。数据不足时采用情景，未实施的滚动回测不提供误差数值。预测输出、运行请求和财务年度必须采用同一情景索引；新增车型或渠道后，应同步更新接口、受电、尺寸、占位和现金流，不能只替换总日电量。

未经官方原表核验的历史坐标不用于地图或地址距离。成本、到达规律和电网条件缺少观测值时，均标为研究假设，并保留输入版本、单位与可复算边界。
#pagebreak()
#heading(numbering: none)[附录 C 研究任务与模型位置对照]
#figure(kind: table, caption: [研究逻辑与分类型模型的对应])[#tbl((1.65fr,1fr,3fr),
th([研究任务], [位置], [模型表达与输出]),
[车辆分类与统计核查], [第 2 章], [用途—动力互斥计数、口径转换与基期规模区间],
[分类保有量预测], [第 3 章], [私家车增长、出租更新与电动化、公交运力、市政与货运产能],
[运行与空间需求], [第 4 章], [活动/任务耗能、SOC请求、渠道守恒、交通流去重和分区],
[私家车与出租选址], [第 5 章], [候选场地、完整模式、分类覆盖、驻留、等待与满意度],
[公交与作业运输配置], [第 5 章], [准入站集、强制任务、设备投运、逐车SOC和端口排序],
[城市模型应用], [第 7 章；D], [观测证据、预测情景、分区、分类容量、官方时刻与条件分析],
table.hline(stroke: 0.7pt))]

#figure(kind: table, caption: [工程约束与评价环节的对应])[#tbl((1.65fr,1fr,3fr),
th([研究任务], [位置], [数学表达与校核]),
[共享设备与容量], [第 5 章], [整机、端口、窗口、已投运功率和逐时负荷],
[土地与上游电网], [第 5、6 章], [场地适配、接入、馈线、变电站、场地成本],
[储能与本地发电], [第 5 章], [出力、充放互斥、周期闭合与建设工期],
[微观充电性能], [第 6 章], [事件状态、接收曲线、共享功率、占位与补充里程],
[邻站分流与服务], [第 6 章], [分类队列、需求转移守恒、等待和可达门槛],
[经济与稳健性], [第 6 章], [成本、贡献毛利、现金流、NPV、回收与同条件比较],
[求解与一致性核验], [第 6 章；A], [请求、功率、资产残差及求解状态、可替换参数接口],
table.hline(stroke: 0.7pt))]

#pagebreak()
#heading(numbering: none)[附录 D е10 公开时刻序列及数据版本]
以下是地铁 Саларьево → 地铁 Китай-город 方向两端的完整分钟转录，每端 109 条，莫斯科当地时间。来源为 2026-10-09 所得官方网页索引快照；日类型、生效及更新日期未标明，不能称为当前工作日表。首站采用原页面第一个同名表，末站记录不作为反向发车；跨午夜归入同一运行日。[19]

#figure(kind: table, caption: [е10 同一方向两端完整分钟序列：05—14 时（官方索引快照，日类型未标明）])[#tbl((.65fr,2.5fr,2.5fr),
th([小时], [Саларьево 首端分钟], [Китай-город 末端分钟]),
[05], [06　18　30　42　54], [57],
[06], [06　16　25　34　43　51　59], [09　21　33　45　57],
[07], [08　16　25　33　41　49　56], [07　17　28　41　52],
[08], [04　11　18　25　33　41　49　57], [01　11　19　28　36　44　52　59],
[09], [07　17　29　41　53], [07　16　23　30　38　46　54],
[10], [05　17　29　41　53], [02　12　22　34　46　58],
[11], [04　15　26　36　46　55], [10　22　34　46　58],
[12], [04　13　22　31　40　49　58], [09　20　31　41　51],
[13], [07　16　25　34　43　52], [00　09　18　27　36　45　54],
[14], [01　10　19　27　35　43　52], [03　12　21　30　39　48　57],
table.hline(stroke: 0.7pt))]

#figure(kind: table, caption: [е10 同一方向两端完整分钟序列：15 时至次日 01 时（续）])[#tbl((.65fr,2.5fr,2.5fr),
th([小时], [Саларьево 首端分钟], [Китай-город 末端分钟]),
[15], [01　10　19　29　39　49　59], [06　15　24　32　40　48　57],
[16], [08　17　26　33　40　47　54], [06　15　24　34　44　54],
[17], [01　09　16　24　32　40　48　56], [04　14　24　33　40　47　54],
[18], [05　14　23　32　41　50], [01　08　16　23　31　39　47　55],
[19], [05　20　40], [03　11　20　29　38　47　56],
[20], [00　20　40], [11　26　46],
[21], [01　23　45], [06　24　41],
[22], [07　28　48], [01　23　45],
[23], [09　30　50], [07　25　41],
[次日 00], [10　29　47], [00　21　41],
[次日 01], [—], [01　20　38],
table.hline(stroke: 0.7pt))]

两个站点表分别为 05:06—次日 00:47、05:57—次日 01:38，均覆盖 1,181 min；相邻计划事件间隔为 7—22 min，计算时已将跨午夜记录延伸至 24:xx 和 25:xx。这些均为公开序列转录后的计算值，不能解读为实测准点率。总页显示的 05:05—01:38 具有不同范围，不替代两个具体站点各自的首末事件。首末事件之间的 51 min 差值只反映两端表的边界偏移；未取得共同班次编号，故不逐序匹配为同一车辆的行程时间，更不据此构造逐车任务链。

交通局于 2025 年 7 月 4 日报道，КАМАЗ-6292 铰接电动公交在 е10 线路试运行，车长近 19 m、质量 28 t，可容纳超过 130 名乘客，补电后续航为 135 km。[29] 该资料用于说明实际线路存在车型差异；试运行车型的报道参数不能扩展为 2026 年该线所有班次的统一车辆参数，也不能把 135 km 当作线路单趟距离或冬季实测续航。

在公交模型中，公开时刻序列可以限定线路服务事件与代表时段。逐车分配、返程计划、充电终站停留、电池状态和实测能耗仍需运营数据支持。若仅演示排班方法，应另标为“给定公开时间窗的条件任务链”，并逐项列明车辆分配、行驶时间、停留和能耗假设；不得与上述真实时刻表合称完整已验证公交排班。


