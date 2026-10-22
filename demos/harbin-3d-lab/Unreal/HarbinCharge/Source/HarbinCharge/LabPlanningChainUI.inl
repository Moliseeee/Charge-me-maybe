// Same native canvas, camera, fonts and four glass panels as the region slice.
if(L->ChainData&&L->ChainChapter>0){
    const int Chapter=L->ChainChapter;const auto Data=L->ChainData;
    const auto Scope=L->ChainEvidence();const int SelectedCell=L->ChainCell,Station=L->ChainStation,Candidate=L->ChainCandidate;
    const auto Scenario=Data->GetArrayField(TEXT("scenarios"))[L->ChainScenario]->AsObject();
    const auto Summary=Scenario->GetObjectField(TEXT("summary"));
    double HourFactor=1.;if(L->ChainHour>=0){double Sum=0;for(const auto&V:Data->GetArrayField(TEXT("profile")))Sum+=V->AsNumber();HourFactor=Data->GetArrayField(TEXT("profile"))[L->ChainHour]->AsNumber()/Sum;}
    const FString Unit=L->ChainHour<0?TEXT(" kWh / d"):TEXT(" kWh / h");
    Text(PlanningText(TEXT("汇总大区"),TEXT("REGION FILTER")),{33,111},11,Muted);
    for(int R=0;R<L->PlanningRegions.Num();R++)Button(FString::Printf(TEXT("chain:region:%d"),R),PlanningText(TEXT("大区 "),TEXT("Region "))+FString::Printf(TEXT("%c   %d"),'A'+R,L->PlanningRegions[R].Count),{32,140+R*29.f},{204,24},L->PlanningSelected==R);
    Button(TEXT("chain:clear"),PlanningText(TEXT("全域 / 清除选择"),TEXT("All / clear selection")),{32,322},{204,28});
    if(Chapter==1){Button(TEXT("chain:candidates"),L->ChainShowAllCandidates?PlanningText(TEXT("显示全部原始候选"),TEXT("All raw candidates")):PlanningText(TEXT("显示筛后候选"),TEXT("Screened candidates")),{32,365},{204,28},L->ChainShowAllCandidates);
        Text(TEXT("3305 → 1128 → 1108"),{33,411},14,Mint);
        Text(PlanningText(TEXT("原始 → 1km筛选 → 有可达边"),TEXT("Raw → 1km screen → reachable")),{33,440},9,Muted);
        Text(PlanningText(TEXT("路时 ≤ 18 min · 最近 K=8"),TEXT("Road time ≤18 min · nearest K=8")),{33,465},10,Muted);
    }else if(Chapter==2){Text(PlanningText(TEXT("分配电量观察窗口"),TEXT("ALLOCATION WINDOW")),{33,371},10,Muted);
        const int Hours[]={-1,8,12,18};const TCHAR* Z[]={TEXT("全天"),TEXT("08–09"),TEXT("12–13"),TEXT("18–19")};
        for(int I=0;I<4;I++)Button(FString::Printf(TEXT("chain:hour:%d"),Hours[I]),PlanningText(Z[I],I==0?TEXT("Daily"):Z[I]),{32+(I%2)*106.f,399+(I/2)*34.f},{98,28},L->ChainHour==Hours[I]);
        Text(PlanningText(TEXT("时段按声明曲线分摊"),TEXT("Hourly shares use the declared profile")),{33,486},9,Muted);
        Text(PlanningText(TEXT("底图保留每日热力尺度"),TEXT("Heat retains the daily demand scale")),{33,510},9,Muted);
    }else if(Chapter==3){Text(PlanningText(TEXT("固定归档可行方案"),TEXT("ARCHIVED FEASIBLE PLAN")),{33,375},11,Mint);
        Text(TEXT("199 / 347 / 694"),{33,406},17);
        Text(PlanningText(TEXT("站点 / 整机 / 接口"),TEXT("Sites / cabinets / ports")),{33,439},10,Muted);
        Text(PlanningText(TEXT("150 kW / 整机 · 双枪共享"),TEXT("150 kW / cabinet · two shared ports")),{33,466},9,Muted);
        Text(PlanningText(TEXT("容量柱展示台数，不是即时功率"),TEXT("Columns show cabinet count, not live kW")),{33,493},9,Muted);
    }else if(Chapter==4){const TCHAR* Z[]={TEXT("基准"),TEXT("高峰原站"),TEXT("高峰引导"),TEXT("故障引导")};const TCHAR* E[]={TEXT("Baseline"),TEXT("Peak fixed"),TEXT("Peak guided"),TEXT("Outage")};
        for(int I=0;I<4;I++)Button(FString::Printf(TEXT("chain:scenario:%d"),I),PlanningText(Z[I],E[I]),{32,365+I*35.f},{204,28},L->ChainScenario==I);
    }
    Button(TEXT("chain:guide"),PlanningText(TEXT("讲解全流程"),TEXT("Guided tour")),{32,554},{100,25},L->ChainGuide);
    if(Chapter<=3)Button(TEXT("chain:pickcells"),L->ChainPickCells?PlanningText(TEXT("点选：需求单元"),TEXT("Pick: demand cell")):PlanningText(TEXT("点选：站点 / 候选"),TEXT("Pick: station / candidate")),{32,520},{204,25},L->ChainPickCells);
    Button(TEXT("chain:next"),PlanningText(TEXT("下一环节"),TEXT("Next")),{138,554},{98,25},false,Chapter<4);
    Text(PlanningText(TEXT("条件与结果"),TEXT("CONDITIONS & RESULT")),{W-263,109},11,Muted);
    Text(FString::Printf(TEXT("%.2f MWh / d"),Data->GetNumberField(TEXT("total_kwh"))/1000),{W-263,135},22,Mint);
    Text(PlanningText(TEXT("人口代理需求 · 私家车与出租车"),TEXT("Population proxy · private / taxi")),{W-263,171},9,Muted);
    FString Object=PlanningText(TEXT("全域汇总"),TEXT("All regions"));
    if(Station>=0)Object=L->ChainStations[Station].Label;
    else if(SelectedCell>=0)Object=FString::Printf(TEXT("TAZ %d"),L->PlanningCells[SelectedCell].Id);
    else if(Candidate>=0)Object=PlanningText(TEXT("候选 "),TEXT("Candidate "))+FString::FromInt(Candidate+1);
    else if(L->PlanningSelected>=0)Object=PlanningText(TEXT("大区 "),TEXT("Region "))+FString::Printf(TEXT("%c"),'A'+L->PlanningSelected);
    Text(Object,{W-263,207},17);
    if(L->ChainEdge>=0){const auto&E=(Chapter==1?L->ChainReach:L->ChainAllocation)[L->ChainEdge];
        Text(FString::Printf(TEXT("TAZ %d → "),L->PlanningCells[E.Cell].Id)+(Station>=0?L->ChainStations[Station].Label:PlanningText(TEXT("候选 "),TEXT("Candidate "))+FString::FromInt(E.Dest+1)),{W-263,244},11,Mint);
        Text(PlanningText(TEXT("道路路时  "),TEXT("Road travel time  "))+FString::Printf(TEXT("%.2f min"),E.Travel),{W-263,278},12);
        if(Chapter!=1){Text(FString::Printf(TEXT("%.2f"),E.Amount*HourFactor)+Unit,{W-263,315},17,Mint);Text(PlanningText(TEXT("占来源需求  "),TEXT("Source demand share  "))+FString::Printf(TEXT("%.2f %%"),100*E.Amount/FMath::Max(.0001f,L->PlanningCells[E.Cell].Demand)),{W-263,351},11,Muted);}
        Text(PlanningText(TEXT("这是一条服务联系，非行驶路径"),TEXT("Service relation, not a driving path")),{W-263,392},9,Muted);
        Button(FString::Printf(TEXT("chain:cell:%d"),E.Cell),PlanningText(TEXT("返回来源单元"),TEXT("Inspect source cell")),{W-263,433},{230,30});
        if(Station>=0)Button(TEXT("chain:enter"),PlanningText(TEXT("进入目的站运行"),TEXT("Enter destination")),{W-263,475},{230,30});
    }else if(Station>=0){const auto&S=L->ChainStations[Station];
        Text(S.Uid,{W-263,236},9,Muted);
        Text(FString::Printf(TEXT("%d "),S.Units)+PlanningText(TEXT("台整机 / "),TEXT("cabinets / "))+FString::Printf(TEXT("%d "),S.Ports)+PlanningText(TEXT("接口"),TEXT("ports")),{W-263,259},13,Mint);
        Text(PlanningText(TEXT("分配  "),TEXT("Allocated  "))+FString::Printf(TEXT("%.2f kWh / d"),S.Allocated),{W-263,288},11);
        Text(PlanningText(TEXT("日能力  "),TEXT("Daily capacity  "))+FString::Printf(TEXT("%.0f kWh / d"),S.Capacity),{W-263,312},10,Muted);
        if(Chapter==4){const auto M=Scenario->GetArrayField(TEXT("stations"))[Station]->AsObject();Text(PlanningText(TEXT("未完成  "),TEXT("Failed  "))+FString::Printf(TEXT("%.0f / %.0f"),M->GetNumberField(TEXT("failed")),M->GetNumberField(TEXT("requests"))),{W-263,341},12,Gold);Text(PlanningText(TEXT("最长等待  "),TEXT("Worst wait  "))+FString::Printf(TEXT("%.1f min"),M->GetNumberField(TEXT("worst_wait"))),{W-263,365},11,Muted);}
        else{Text(PlanningText(TEXT("共用接电预算  "),TEXT("Shared grid budget  "))+FString::Printf(TEXT("%.2f MVA"),S.AllowedMVA),{W-263,341},10,Muted);Text(PlanningText(TEXT("最近变电站代理，非接入批复"),TEXT("Nearest-grid proxy, not connection approval")),{W-263,366},9,Muted);}
        Button(FString::Printf(TEXT("chain:station:%d"),(Station+198)%199),TEXT("‹"),{W-263,393},{36,26});Button(FString::Printf(TEXT("chain:station:%d"),(Station+1)%199),TEXT("›"),{W-218,393},{36,26});
        Button(TEXT("chain:enter"),PlanningText(TEXT("进入本站运行"),TEXT("Enter station")),{W-263,433},{230,30});
        if(Chapter==4)Button(TEXT("chain:issue"),PlanningText(TEXT("定位问题时刻"),TEXT("Inspect issue time")),{W-263,475},{230,30});
        else if(Chapter==2){int Row=0;for(const auto&E:L->ChainAllocation)if(E.Dest==Station&&Row<2){Button(FString::Printf(TEXT("chain:cell:%d"),E.Cell),FString::Printf(TEXT("TAZ %d  %.1f kWh/d"),L->PlanningCells[E.Cell].Id,E.Amount),{W-263,475+Row*26.f},{230,22});Row++;}}
    }else if(Candidate>=0){const auto&C=L->ChainCandidates[Candidate];const auto J=Data->GetArrayField(TEXT("candidates"))[Candidate]->AsObject();const auto Grid=Data->GetArrayField(TEXT("grids"))[C.Grid]->AsObject();
        Text(C.Uid,{W-263,237},9,Muted);
        Text(C.Eligible?PlanningText(TEXT("供电代理资格通过"),TEXT("Grid proxy eligible")):PlanningText(TEXT("供电代理资格不通过"),TEXT("Grid proxy ineligible")),{W-263,270},12,C.Eligible?Mint:Gold);
        Text(C.Screened?PlanningText(TEXT("1km筛选保留"),TEXT("Retained by 1km screen")):PlanningText(TEXT("未进入1km筛选集合"),TEXT("Outside 1km screened set")),{W-263,304},11,Muted);
        Text(C.Active?PlanningText(TEXT("具有最近8可达边"),TEXT("Has nearest8 reachable edges")):PlanningText(TEXT("未进入当前可达变量集合"),TEXT("Not in current reachable variable set")),{W-263,336},10,Muted);
        Text(PlanningText(TEXT("本方案未选择，原因非唯一"),TEXT("Not selected; no unique rejection reason")),{W-263,372},9,Muted);
        Text(FString::Printf(TEXT("%.2f MVA / %.2f km"),Grid->GetNumberField(TEXT("allowed")),J->GetNumberField(TEXT("grid_km"))),{W-263,405},12);
    }else{
        const double Demand=Scope->GetNumberField(TEXT("scope_kwh")),Assigned=Scope->GetNumberField(TEXT("scope_allocated_kwh")),Missing=Scope->GetNumberField(TEXT("scope_unassigned_kwh"));
        Text(PlanningText(TEXT("需求  "),TEXT("Demand  "))+FString::Printf(TEXT("%.2f"),Demand*HourFactor)+Unit,{W-263,250},12);
        Text(PlanningText(TEXT("已分配  "),TEXT("Allocated  "))+FString::Printf(TEXT("%.2f"),Assigned*HourFactor)+Unit,{W-263,284},12,Mint);
        Text(PlanningText(TEXT("未分配  "),TEXT("Unassigned  "))+FString::Printf(TEXT("%.2f"),Missing*HourFactor)+Unit,{W-263,318},12,Gold);
        if(SelectedCell>=0){const auto J=Data->GetArrayField(TEXT("cells"))[SelectedCell]->AsObject();Text(PlanningText(TEXT("人口邻域权重  "),TEXT("Population proxy  "))+FString::Printf(TEXT("%.1f"),J->GetNumberField(TEXT("population_proxy"))),{W-263,361},10,Muted);Text(PlanningText(TEXT("私家 / 出租  "),TEXT("Private / taxi  "))+FString::Printf(TEXT("%.1f / %.1f kWh"),J->GetNumberField(TEXT("private_kwh"))*HourFactor,J->GetNumberField(TEXT("taxi_kwh"))*HourFactor),{W-263,390},10,Muted);}
        if(SelectedCell>=0&&(Chapter==1||Chapter==2)){
            const auto&Links=Chapter==1?L->ChainReach:L->ChainAllocation;int Row=0;
            Text(PlanningText(TEXT("点击联系查路时与分配量"),TEXT("Inspect travel time and assigned energy")),{W-263,420},9,Muted);
            for(int I=0;I<Links.Num()&&Row<3;I++)if(Links[I].Cell==SelectedCell){const auto&E=Links[I];const FString Dest=Chapter==1?FString::Printf(TEXT("C%04d"),E.Dest+1):L->ChainStations[E.Dest].Label;
                Button(FString::Printf(TEXT("chain:edge:%d"),I),Dest+FString::Printf(TEXT("  %.1f min"),E.Travel),{W-263,443+Row*25.f},{230,22});Row++;}
        }else Text(PlanningText(TEXT("点单元查看去向，点站反查来源"),TEXT("Cell: destinations; station: sources")),{W-263,435},9,Muted);
    }
    Text(Chapter==1?PlanningText(TEXT("虚线 = 候选关系，不是车流"),TEXT("Dashed = candidate relation, not traffic")):PlanningText(TEXT("LP重构分配，非原MILP逐边解"),TEXT("LP reconstruction, not archived MILP edges")),{W-263,535},9,Muted);
    Text(PlanningText(TEXT("可行解 · 成本阶段到时 · gap 1.73%"),TEXT("Feasible · cost time limit · gap 1.73%")),{W-263,556},9,Gold);
    auto* PC=L->GetWorld()->GetFirstPlayerController();int VW,VH;PC->GetViewportSize(VW,VH);
    auto Project=[&](FVector V,FVector2D&P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P.X*=W/VW;P.Y*=H/VH;return !P.ContainsNaN();};
    const auto TL=G.LocalToAbsolute({Map.Left,Map.Top}),BR=G.LocalToAbsolute({Map.Right,Map.Bottom});O.PushClip(FSlateClippingZone(FSlateRect(TL.X,TL.Y,BR.X,BR.Y)));
    if(Chapter<=2)Surface(O,Layer+1,G,{Map.Left,Map.Top},{Map.Right-Map.Left,Map.Bottom-Map.Top},C(0x08131C).CopyWithNewOpacity(.38f),FLinearColor::Transparent,0,0);
    for(int I=0;I<L->PlanningRegions.Num();I++)for(const auto&Ring:L->PlanningRegions[I].Rings){TArray<FVector2D>P;for(const auto&V:Ring){FVector2D Q;if(Project(V,Q))P.Add(Q);}Stroke(O,Layer+2,G,P,PlanningColor(I).CopyWithNewOpacity(L->PlanningSelected<0||L->PlanningSelected==I?.45f:.08f),1);}
    int Drawn=0,Available=0;const int Limit=SelectedCell>=0?100:Station>=0?240:380;
    const auto&Edges=Chapter==1?L->ChainReach:L->ChainAllocation;
    if(Chapter==1||Chapter==2||Chapter==3)for(int I=0;I<Edges.Num();I++){
        const auto&E=Edges[I];if(!L->ChainInScope(E.Cell))continue;if(Station>=0&&(Chapter==1?L->ChainCandidates[E.Dest].Station:E.Dest)!=Station)continue;
        if(Candidate>=0&&Station<0&&Chapter==1&&E.Dest!=Candidate)continue;Available++;
        const float Reveal=L->ChainReveal(E.Cell,float(I)/Edges.Num());if(Reveal<=0||Drawn>=Limit)continue;
        FVector2D P,Q;if(!Project(L->PlanningCells[E.Cell].Position,P)||!Project(Chapter==1?L->ChainCandidates[E.Dest].Position:L->ChainStations[E.Dest].Position,Q))continue;
        const auto D=Q-P;const float Width=Chapter==1?.8f:FMath::Clamp(float(E.Amount*HourFactor/150),SelectedCell>=0||Station>=0?1.6f:.9f,3.5f);const auto Color=Chapter==1?Muted.CopyWithNewOpacity(.40f*Reveal):PlanningColor(L->PlanningCells[E.Cell].Region).CopyWithNewOpacity((SelectedCell>=0||Station>=0?.95f:.55f)*Reveal);
        if(Chapter==1){for(int K=0;K<12;K+=2)Stroke(O,Layer+3,G,{P+D*(K/12.f)*Reveal,P+D*((K+.75f)/12.f)*Reveal},Color,Width);}
        else{Stroke(O,Layer+3,G,{P,P+D*Reveal},Color,Width);const float U=FMath::Fmod(L->PlanningProgress*3.f+I*.071f,1.f)*Reveal;Surface(O,Layer+4,G,P+D*U-FVector2D(1.2,1.2),{2.4,2.4},Color,Color,2,0);}
        Drawn++;
    }
    if(SelectedCell>=0){FVector2D P;if(Project(L->PlanningCells[SelectedCell].Position,P)){Surface(O,Layer+7,G,P-FVector2D(7,7),{14,14},FLinearColor::Transparent,Ink,7,1.5);Text(FString::Printf(TEXT("TAZ %d"),L->PlanningCells[SelectedCell].Id),P+FVector2D(12,-16),11,Ink);}}
    if(Chapter==1)for(int I=0;I<L->ChainCandidates.Num();I++){
        const auto&Cand=L->ChainCandidates[I];if(!L->ChainShowAllCandidates&&!Cand.Screened)continue;FVector2D P;if(!Project(Cand.Position,P)||!Map.ContainsPoint(P))continue;
        const float Reveal=FMath::Clamp((L->PlanningProgress-float(I)/L->ChainCandidates.Num()*.6f)*4.f,0.f,1.f);const auto Col=I==Candidate?Ink:Cand.Station>=0?Mint:Cand.Eligible?C(0x94A4B0):Gold;
        Surface(O,Layer+5,G,P-FVector2D(2,2),{4,4},Col.CopyWithNewOpacity(.7f*Reveal),Col.CopyWithNewOpacity(.7f*Reveal),2,0);
        HitBoxes.Add(FString::Printf(TEXT("chain:candidate:%d"),I),FSlateRect(P.X-4,P.Y-4,P.X+4,P.Y+4));
    }
    const auto Metrics=Scenario->GetArrayField(TEXT("stations"));
    for(int I=0;I<L->ChainStations.Num();I++)if(Chapter>=2&&Chapter<=4){const auto&S=L->ChainStations[I];FVector2D P;if(!Project(S.Position,P)||!Map.ContainsPoint(P))continue;auto Col=Mint;
        if(Chapter==4){const auto M=Metrics[I]->AsObject();Col=M->GetNumberField(TEXT("failed"))>0?Gold:M->GetNumberField(TEXT("wait_over10"))>0?C(0xE29D99):Mint;}
        if(I==Station)ChargingIcon(O,Layer+5,G,P-FVector2D(14,16),Col,true,false);
        else{Surface(O,Layer+5,G,P-FVector2D(4,5),{8,10},C(0x172B30),Col.CopyWithNewOpacity(.8f),2,.7);Stroke(O,Layer+6,G,{P+FVector2D(1,-3),P+FVector2D(-1,0),P+FVector2D(1,0),P+FVector2D(-1,3)},Col,.7);}
        HitBoxes.Add(FString::Printf(TEXT("chain:station:%d"),I),FSlateRect(P.X-5,P.Y-6,P.X+5,P.Y+6));
        if(I==Station){Text(S.Label+FString::Printf(TEXT(" · %d × 150kW"),S.Units),P+FVector2D(24,-10),11,Ink);HitBoxes.Add(TEXT("chain:mapstation"),FSlateRect(P.X-2,P.Y-2,P.X+2,P.Y+2));}
    }
    if(Chapter==2)for(int I=0;I<L->ChainUnassigned.Num();I++)if(L->ChainUnassigned[I]>0.01&&L->ChainInScope(I)){FVector2D P;if(Project(L->PlanningCells[I].Position,P)&&Map.ContainsPoint(P)){Stroke(O,Layer+5,G,{P-FVector2D(3,3),P+FVector2D(3,3)},Gold,1.2f);Stroke(O,Layer+5,G,{P+FVector2D(-3,3),P+FVector2D(3,-3)},Gold,1.2f);}}
    // Stable screen targets for actual Slate pointer acceptance; no action shortcut.
    double BestDemand=-1;FVector2D Target;int TargetIndex=-1;
    for(int I=0;I<L->PlanningCells.Num();I++){FVector2D P;if(Project(L->PlanningCells[I].Position,P)&&Map.ContainsPoint(P)&&L->PlanningCells[I].Demand>BestDemand){BestDemand=L->PlanningCells[I].Demand;Target=P;TargetIndex=I;}}
    if(TargetIndex>=0)HitBoxes.Add(TEXT("chain:mapcell"),FSlateRect(Target.X-2,Target.Y-2,Target.X+2,Target.Y+2));
    if(!HitBoxes.Contains(TEXT("chain:mapstation")))for(int I=0;I<L->ChainStations.Num();I++){FVector2D P;if(Project(L->ChainStations[I].Position,P)&&Map.ContainsPoint(P)&&P.Y>Map.Top+180){HitBoxes.Add(TEXT("chain:mapstation"),FSlateRect(P.X-1,P.Y-1,P.X+1,P.Y+1));break;}}
    if(Chapter==4){const auto Fixed=Data->GetArrayField(TEXT("scenarios"))[1]->AsObject()->GetObjectField(TEXT("summary"));const auto Balanced=Data->GetArrayField(TEXT("scenarios"))[2]->AsObject()->GetObjectField(TEXT("summary"));
        const FVector2D P(Map.Left+12,Map.Top+10);Surface(O,Layer+7,G,P,{420,166},C(0x15232C).CopyWithNewOpacity(.96),C(0x4F646E),8,.8);
        Text(PlanningText(TEXT("同一高峰请求 · 固定347台 · 仅改变引导"),TEXT("Paired peak requests · 347 cabinets · dispatch change")),P+FVector2D(12,11),10,Mint);
        Text(PlanningText(TEXT("指标                       原站             邻站引导"),TEXT("Metric                     Fixed           Guided")),P+FVector2D(12,40),10,Muted);
        Text(PlanningText(TEXT("完成请求  "),TEXT("Completed  "))+FString::Printf(TEXT("                 %.0f               %.0f"),Fixed->GetNumberField(TEXT("completed")),Balanced->GetNumberField(TEXT("completed"))),P+FVector2D(12,67),11);
        Text(PlanningText(TEXT("未服务 kWh  "),TEXT("Unserved kWh  "))+FString::Printf(TEXT("             %.1f             %.1f"),Fixed->GetNumberField(TEXT("unserved_kwh")),Balanced->GetNumberField(TEXT("unserved_kwh"))),P+FVector2D(12,94),11,Gold);
        Text(PlanningText(TEXT("平均等待 min  "),TEXT("Mean wait min  "))+FString::Printf(TEXT("             %.2f              %.2f"),Fixed->GetNumberField(TEXT("wait_mean_min")),Balanced->GetNumberField(TEXT("wait_mean_min"))),P+FVector2D(12,121),11);
        Text(PlanningText(TEXT("改道会改变行驶耗电；未重选站或增配设备"),TEXT("Detours alter energy; no new sites or equipment")),P+FVector2D(12,145),8,Muted);
    }
    if(Chapter==5){const FVector2D P(Map.Left+12,Map.Top+10);Surface(O,Layer+7,G,P,{Map.Right-Map.Left-24,310},C(0x15232C).CopyWithNewOpacity(.97),C(0x4F646E),8,.8);
        Text(PlanningText(TEXT("本次演示的数据链与计算边界"),TEXT("DATA CHAIN & COMPUTATION SCOPE")),P+FVector2D(14,15),15,Mint);
        const TCHAR* Z[]={TEXT("需求：91.58 MWh/d，人口代理，私家与出租共用空间权重"),TEXT("大区：真实邻接MST切分；仅汇总，不参与原规划约束"),TEXT("候选：3305 → 1128 → 1108；18分钟、最近8边"),TEXT("配置：199站347台；成本阶段到时，gap 1.73%"),TEXT("分配：LP重构；原MILP逐边分配未归档"),TEXT("运行：四种匹配预设；合成请求、同一事件驱动桩车"),TEXT("缺少：公交任务、多年资产、同源道路路径、规划重算接口"),TEXT("输入不可任意改写：避免新参数继续使用旧结果")};
        const TCHAR* E[]={TEXT("Demand: 91.58 MWh/d, population proxy shared by private/taxi"),TEXT("Regions: adjacency MST cuts; aggregation only, not planning constraints"),TEXT("Candidates: 3305 →1128 →1108; 18 minutes, nearest8 edges"),TEXT("Assets: 199 sites /347 cabinets; cost time limit, gap 1.73%"),TEXT("Allocation: LP reconstruction; archived MILP edges unavailable"),TEXT("Operations: four matching presets; synthetic requests, shared events"),TEXT("Missing: bus duties, yearly assets, road paths, planning solver API"),TEXT("Input fields stay read-only until matching result generation exists")};
        for(int I=0;I<8;I++)Text(PlanningText(Z[I],E[I]),P+FVector2D(14,53+I*29.f),10,I>=6?Gold:Ink);
    }
    O.PopClip();
    const FString Caption=Chapter==1?PlanningText(TEXT("候选可达关系"),TEXT("Candidate reachability")):Chapter==2?PlanningText(TEXT("已分配需求 · ×为未分配"),TEXT("Allocated demand · × unassigned")):Chapter==3?PlanningText(TEXT("归档配置展开 · 柱高对应整机数"),TEXT("Archived assets · height shows cabinets")):Chapter==4?PlanningText(TEXT("问题站点与同条件运行对照"),TEXT("Issue sites & paired operating comparison")):PlanningText(TEXT("只读输入与缺失数据"),TEXT("Read-only inputs and missing data"));
    Text(Caption,{Map.Left+8,100},10,Mint);
    if(Chapter<=3)Text(PlanningText(TEXT("绘制 / 相关联系  "),TEXT("Drawn / relevant links  "))+FString::Printf(TEXT("%d / %d"),Drawn,Available),{Map.Left+10,Map.Bottom-19},9,Muted);
    Text(PlanningText(TEXT("关系展开进度"),TEXT("RELATIONSHIP REVEAL")),{35,H-113},12,Mint);
    Button(TEXT("planning:play"),L->PlanningRunning?PlanningText(TEXT("暂停"),TEXT("Pause")):PlanningText(TEXT("播放"),TEXT("Play")),{196,H-120},{66,30});
    Button(TEXT("planning:reverse"),PlanningText(TEXT("倒放"),TEXT("Reverse")),{270,H-120},{70,30},L->PlanningDirection<0&&L->PlanningRunning);
    Button(TEXT("planning:forward"),PlanningText(TEXT("正放"),TEXT("Forward")),{348,H-120},{70,30});
    Button(TEXT("planning:restart"),PlanningText(TEXT("从头"),TEXT("Restart")),{426,H-120},{70,30});
    Button(TEXT("chain:local"),PlanningText(TEXT("重播所选"),TEXT("Replay selected")),{504,H-120},{110,30},L->PlanningLocal,L->PlanningSelected>=0||Station>=0||SelectedCell>=0);
    Button(TEXT("chain:clear"),PlanningText(TEXT("全域结果"),TEXT("All results")),{622,H-120},{100,30});
    Button(TEXT("planning:overview"),PlanningText(TEXT("地图复位"),TEXT("Reset map")),{730,H-120},{100,30});
    Text(FString::Printf(TEXT("%03.0f %%"),L->PlanningProgress*100),{W-108,H-112},14);
    SeekRect=FSlateRect(38,H-74,W-38,H-52);HitBoxes.Add(TEXT("planning:seek"),SeekRect);
    Surface(O,Layer+8,G,{38,H-66},{W-76,3},C(0x53606A),FLinearColor::Transparent,2,0);Surface(O,Layer+9,G,{38,H-66},{(W-76)*L->PlanningProgress,3},Mint,FLinearColor::Transparent,2,0);Surface(O,Layer+10,G,{34+(W-76)*L->PlanningProgress,H-69},{9,9},Ink,FLinearColor::Transparent,5,0);
    Text(PlanningText(TEXT("关系连线为OD示意，不是车辆路径；播放不触发规划重算"),TEXT("Links are schematic OD relations, not driving paths; playback does not replan")),{38,H-39},10,Muted);
    Text(PlanningText(TEXT("右键旋转 · 滚轮缩放 · 拖地图平移 · 点单元/候选/站点追查"),TEXT("Right drag: orbit · wheel: zoom · left drag: pan · click to inspect")),{23,H-15},9,Muted);
    Text(TEXT("© OpenStreetMap / ODbL"),{W-204,H-15},9,Muted);
    auto Evidence=L->PlanningEvidence();TArray<TSharedPtr<FJsonValue>>Hits;for(const auto&Pair:HitBoxes){auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("key"),Pair.Key);TArray<TSharedPtr<FJsonValue>>Values;for(float N:{Pair.Value.Left,Pair.Value.Top,Pair.Value.Right,Pair.Value.Bottom})Values.Add(MakeShared<FJsonValueNumber>(N));J->SetArrayField(TEXT("rect"),Values);Hits.Add(MakeShared<FJsonValueObject>(J));}
    Evidence->SetArrayField(TEXT("controls"),Hits);Evidence->SetStringField(TEXT("language"),LabEnglish()?TEXT("en"):TEXT("zh"));Evidence->SetNumberField(TEXT("drawn_links"),Drawn);Evidence->SetNumberField(TEXT("relevant_links"),Available);L->LayoutEvidence=Evidence;
    return Layer+12;
}
