// Included inside LabUI: shares native fonts, drawing helpers and glass panels.
FLinearColor PlanningColor(int R){const uint32 Colors[]={0x73C9B6,0x82B3EA,0xC6A4E6,0xD9B679,0xE29D99,0x9EAEB8};return C(Colors[FMath::Clamp(R,0,5)]);}
FString PlanningText(const TCHAR* ZH,const TCHAR* EN){return LabEnglish()?FString(EN):FString(ZH);}
class SPlanningCanvas : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SPlanningCanvas){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments& A){World=A._World;}
    virtual FVector2D ComputeDesiredSize(float)const override{return {1280,720};}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override{
        auto* L=Find(World.Get());if(!L||!L->PlanningView)return Layer;
        const FVector2D Size=G.GetLocalSize();const float W=Size.X,H=Size.Y;
        const FSlateRect Map(268,126,W-296,H-136);MapRect=Map;HitBoxes.Reset();
        L->MapPointerNormalized=FVector4(Map.Left/W,Map.Top/H,Map.Right/W,Map.Bottom/H);
        auto Text=[&](FString T,FVector2D P,float S=11,FLinearColor Color=Ink){Label(O,Layer+10,G,T,P,S,Color);};
        auto Button=[&](const FString& Key,FString T,FVector2D P,FVector2D Ext,bool Active=false,bool Enabled=true){
            Surface(O,Layer+8,G,P,Ext,Active?C(0x294C48):C(0x252D33),Active?Mint:C(0x45525B),7,.8f);
            const float FontSize=11;const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T,Font(FontSize));
            Text(T,P+FVector2D((Ext.X-Measure.X)*.5f,(Ext.Y-Measure.Y)*.5f),FontSize,Enabled?(Active?Mint:Ink):Muted.CopyWithNewOpacity(.35));
            if(Enabled)HitBoxes.Add(Key,FSlateRect(P.X,P.Y,P.X+Ext.X,P.Y+Ext.Y));};
        Text(TEXT("MOSCOW / ")+PlanningText(TEXT("规划推演"),TEXT("Planning")),{22,17},19);
        Text(PlanningText(TEXT("可追查 · 可暂停 · 可倒放"),TEXT("Inspect · pause · reverse")),{23,48},10,Muted);
        if(L->ChainData){const TCHAR* Z[]={TEXT("热力分区"),TEXT("可达候选"),TEXT("需求分配"),TEXT("选址定容"),TEXT("运行反馈"),TEXT("输入依据")};const TCHAR* E[]={TEXT("Regions"),TEXT("Reach"),TEXT("Allocation"),TEXT("Capacity"),TEXT("Feedback"),TEXT("Inputs")};
            for(int I=0;I<6;I++)Button(FString::Printf(TEXT("chain:chapter:%d"),I),PlanningText(Z[I],E[I]),{270+I*112.f,22},{104,30},L->ChainChapter==I);
        }
        Button(TEXT("planning:close"),PlanningText(TEXT("站内运行"),TEXT("Operations")),{W-270,21},{105,32});
        Button(TEXT("planning:language"),LabEnglish()?TEXT("中文"):TEXT("EN"),{W-155,21},{60,32});
        Button(TEXT("planning:fullscreen"),TEXT("F11"),{W-85,21},{60,32});
        #include "LabPlanningChainUI.inl"
        Text(PlanningText(TEXT("模型关系"),TEXT("MODEL RELATIONSHIP")),{33,111},11,Muted);
        const TCHAR* ZH[]={TEXT("需求显现"),TEXT("邻接与切分"),TEXT("单元归属"),TEXT("边界形成"),TEXT("区域汇总")};
        const TCHAR* EN[]={TEXT("Demand"),TEXT("Adjacency & cuts"),TEXT("Membership"),TEXT("Boundaries"),TEXT("Regional totals")};
        const float Stops[]={0,.22f,.48f,.76f,1};
        const int Stage=L->PlanningProgress<.18?0:L->PlanningProgress<.38?1:L->PlanningProgress<.72?2:L->PlanningProgress<.95?3:4;
        for(int I=0;I<5;I++)Button(FString::Printf(TEXT("planning:stage:%d"),I),FString::Printf(TEXT("%02d  "),I+1)+PlanningText(ZH[I],EN[I]),{32,139+I*36.f},{204,29},I==Stage);
        Text(PlanningText(TEXT("计算大区"),TEXT("COMPUTED REGIONS")),{33,339},11,Muted);
        for(int R=0;R<L->PlanningRegions.Num();R++){
            const auto& A=L->PlanningRegions[R];FString Name=PlanningText(TEXT("大区 "),TEXT("Region "))+FString::Printf(TEXT("%c"),'A'+R);
            Button(FString::Printf(TEXT("planning:select:%d"),R),Name+FString::Printf(TEXT("   %d"),A.Count),{32,367+R*29.f},{204,24},L->PlanningSelected==R);
        }
        Text(PlanningText(TEXT("全网日电量"),TEXT("DAILY DEMAND")),{W-263,109},11,Muted);
        Text(FString::Printf(TEXT("%.2f MWh"),L->PlanningTotal/1000),{W-263,132},24,Mint);
        Text(PlanningText(TEXT("2503 单元 · 5大区 + 独立分量"),TEXT("2503 cells · 5 regions + isolated component")),{W-263,171},10,Muted);
        const int R=L->PlanningSelected;const bool Selected=L->PlanningRegions.IsValidIndex(R);
        Text(Selected?PlanningText(TEXT("大区 "),TEXT("Region "))+FString::Printf(TEXT("%c"),'A'+R):PlanningText(TEXT("选择大区查看依据"),TEXT("Select a region")),{W-263,212},18,Selected?PlanningColor(R):Ink);
        if(Selected){const auto& A=L->PlanningRegions[R];
            Text(FString::Printf(TEXT("%d "),A.Count)+PlanningText(TEXT("个基础单元"),TEXT("cells")),{W-263,247},12);
            Text(FString::Printf(TEXT("%.2f MWh / d"),A.Demand/1000),{W-263,273},18,PlanningColor(R));
            int N=0;double Amount=0;for(const auto& C:L->PlanningCells)if(C.Region==R&&L->PlanningReveal(C)>.999){N++;Amount+=C.Demand;}
            Text(PlanningText(TEXT("已展开归属  "),TEXT("Revealed  "))+FString::Printf(TEXT("%d / %d"),N,A.Count),{W-263,309},11,Muted);
            Text(PlanningText(TEXT("已归集  "),TEXT("Revealed  "))+FString::Printf(TEXT("%.2f MWh"),Amount/1000),{W-263,332},11,Muted);
            if(A.Isolated)Text(PlanningText(TEXT("独立连通分量 · 零需求保留"),TEXT("Isolated component · zero demand retained")),{W-263,357},9,Gold);
        }else{Text(PlanningText(TEXT("点地图或左侧目录"),TEXT("Click the map or directory")),{W-263,250},12,Muted);Text(PlanningText(TEXT("原始热度保持，归属逐步展开"),TEXT("Heat stays; membership is revealed")),{W-263,278},10,Muted);}
        Text(PlanningText(TEXT("分区依据"),TEXT("PARTITION BASIS")),{W-263,393},11,Muted);
        Text(PlanningText(TEXT("需求 · 道路长度 · 车道属性"),TEXT("Demand · road length · lanes")),{W-263,419},10);
        Text(PlanningText(TEXT("属性MST + 连通树均衡切分"),TEXT("Attribute MST + balanced tree cuts")),{W-263,443},10);
        Text(PlanningText(TEXT("说明性展开，不是求解进度"),TEXT("Explanatory reveal, not solver progress")),{W-263,467},9,Muted);
        Text(PlanningText(TEXT("人口权重假设 · 非实测需求"),TEXT("Population proxy, not observed demand")),{W-263,489},9,Muted);
        Text(PlanningText(TEXT("泰森展示边界 · 非行政区"),TEXT("Voronoi display, not administrative borders")),{W-263,511},9,Muted);
        Text(L->PlanningLocal?PlanningText(TEXT("已选区域独立重播，其余保持最终状态"),TEXT("Replay selected region; retain other regions")):PlanningText(TEXT("保留原始热力，逐步展开计算大区"),TEXT("Retain demand heat; reveal computed regions")),{Map.Left+8,100},10,Muted);
        if(L->ChainData){Button(TEXT("chain:guide"),PlanningText(TEXT("讲解全流程"),TEXT("Guided tour")),{32,554},{100,25},L->ChainGuide);Button(TEXT("chain:next"),PlanningText(TEXT("下一环节"),TEXT("Next")),{138,554},{98,25});}
        // Geometry is projected from the same UE5 world/camera as the 3D heat columns.
        auto* PC=L->GetWorld()->GetFirstPlayerController();int VW,VH;PC->GetViewportSize(VW,VH);
        auto Project=[&](FVector V,FVector2D& P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P.X*=W/VW;P.Y*=H/VH;return !P.ContainsNaN();};
        const auto TL=G.LocalToAbsolute({Map.Left,Map.Top}),BR=G.LocalToAbsolute({Map.Right,Map.Bottom});O.PushClip(FSlateClippingZone(FSlateRect(TL.X,TL.Y,BR.X,BR.Y)));
        for(int I=0;I<L->PlanningTree.Num();I++){
            const auto E=L->PlanningTree[I];const auto& A=L->PlanningCells[E.Key];const auto& B=L->PlanningCells[E.Value];
            const float T=L->PlanningCellProgress(A);if(T<.17||T>.83||I%3)continue;
            FVector2D P,Q;if(Project(A.Position,P)&&Project(B.Position,Q)){float Alpha=.1f*FMath::Clamp((T-.17f)/.1f,0.f,1.f);Stroke(O,Layer+2,G,{P,Q},C(0xBCCDD7).CopyWithNewOpacity(Alpha),.65f);}}
        for(const auto& E:L->PlanningCuts){const auto& A=L->PlanningCells[E.Key];const auto& B=L->PlanningCells[E.Value];const float T=L->PlanningCellProgress(A);
            if(T<.28||T>.65)continue;FVector2D P,Q;if(Project(A.Position,P)&&Project(B.Position,Q)){Stroke(O,Layer+3,G,{P,Q},C(0xF29E80).CopyWithNewOpacity(.7),2);const auto Mid=(P+Q)*.5;Stroke(O,Layer+3,G,{Mid-FVector2D(3,3),Mid+FVector2D(3,3)},Gold,2);}}
        for(const auto& C:L->PlanningCells){const float Reveal=L->PlanningReveal(C);if(Reveal<=0)continue;FVector2D P;
            if(!Project(C.Position+FVector(0,0,2000),P)||!Map.ContainsPoint(P))continue;
            const float A=(R<0||R==C.Region?1.f:.18f)*Reveal;const auto Col=PlanningColor(C.Region).CopyWithNewOpacity(A);
            Surface(O,Layer+3,G,P-FVector2D(3.2,3.2),{6.4,6.4},FLinearColor::Transparent,Col,2,.7f);}
        for(int I=0;I<L->PlanningRegions.Num();I++){
            const auto& A=L->PlanningRegions[I];const float T=L->PlanningLocal&&I!=R?1:L->PlanningProgress;
            const float Reveal=FMath::Clamp((T-.68f)/.30f,0.f,1.f);const float Opacity=R<0||R==I?.85f:.2f;
            for(const auto& Ring:A.Rings){const int End=FMath::FloorToInt((Ring.Num()-1)*Reveal);TArray<FVector2D> Points;for(int J=0;J<=End&&J<Ring.Num();J++){FVector2D P;if(Project(Ring[J],P))Points.Add(P);}Stroke(O,Layer+4,G,Points,PlanningColor(I).CopyWithNewOpacity(Opacity),R==I?2.4f:1.3f);}
            FVector2D P;if(Project(A.Centre,P)&&Map.ContainsPoint(P)&&T>.80){
                const FVector2D Ext(106,44),Pos=P-Ext*.5;
                Surface(O,Layer+5,G,Pos,Ext,C(0x16242D).CopyWithNewOpacity(.93),PlanningColor(I).CopyWithNewOpacity(Opacity),7,1);
                Label(O,Layer+6,G,PlanningText(TEXT("大区 "),TEXT("Region "))+FString::Printf(TEXT("%c"),'A'+I),Pos+FVector2D(9,5),11,PlanningColor(I));
                Label(O,Layer+6,G,FString::Printf(TEXT("%.2f MWh"),A.Demand/1000),Pos+FVector2D(9,24),10,Ink);
                HitBoxes.Add(FString::Printf(TEXT("planning:label:%d"),I),FSlateRect(Pos.X,Pos.Y,Pos.X+Ext.X,Pos.Y+Ext.Y));}
            const FLabPlanningCell* Target=nullptr;for(const auto& C:L->PlanningCells)if(C.Region==I&&(!Target||C.Demand>Target->Demand)){FVector2D Candidate;if(Project(C.Position,Candidate)&&Map.ContainsPoint(Candidate))Target=&C;}
            if(Target&&Project(Target->Position,P)&&Map.ContainsPoint(P))HitBoxes.Add(FString::Printf(TEXT("planning:map:%d"),I),FSlateRect(P.X-3,P.Y-3,P.X+3,P.Y+3));
        }
        O.PopClip();
        Surface(O,Layer+6,G,{Map.Left+8,Map.Bottom-28},{226,22},C(0x17232D),C(0x36434C),4,.6);
        Text(PlanningText(TEXT("需求强度（对数）  低 → 高"),TEXT("Demand (log scale)  low → high")),{Map.Left+16,Map.Bottom-23},9,Muted);
        Text(L->PlanningLocal?PlanningText(TEXT("局部重播"),TEXT("LOCAL REPLAY")):PlanningText(TEXT("关系展开进度"),TEXT("RELATIONSHIP REVEAL")),{35,H-113},12,Mint);
        Button(TEXT("planning:play"),L->PlanningRunning?PlanningText(TEXT("暂停"),TEXT("Pause")):PlanningText(TEXT("播放"),TEXT("Play")),{196,H-120},{66,30});
        Button(TEXT("planning:reverse"),PlanningText(TEXT("倒放"),TEXT("Reverse")),{270,H-120},{70,30},L->PlanningDirection<0&&L->PlanningRunning);
        Button(TEXT("planning:forward"),PlanningText(TEXT("正放"),TEXT("Forward")),{348,H-120},{70,30},L->PlanningDirection>0&&L->PlanningRunning);
        Button(TEXT("planning:restart"),PlanningText(TEXT("从头"),TEXT("Restart")),{426,H-120},{70,30});
        Button(TEXT("planning:local"),PlanningText(TEXT("重播所选"),TEXT("Replay region")),{504,H-120},{110,30},L->PlanningLocal,Selected);
        Button(TEXT("planning:all"),PlanningText(TEXT("全域结果"),TEXT("All regions")),{622,H-120},{100,30});
        Button(TEXT("planning:overview"),PlanningText(TEXT("地图复位"),TEXT("Reset map")),{730,H-120},{100,30});
        Text(FString::Printf(TEXT("%03.0f %%"),L->PlanningProgress*100),{W-108,H-112},14);
        SeekRect=FSlateRect(38,H-74,W-38,H-52);HitBoxes.Add(TEXT("planning:seek"),SeekRect);
        Surface(O,Layer+8,G,{38,H-66},{W-76,3},C(0x53606A),FLinearColor::Transparent,2,0);
        Surface(O,Layer+9,G,{38,H-66},{(W-76)*L->PlanningProgress,3},Mint,FLinearColor::Transparent,2,0);
        Surface(O,Layer+10,G,{34+(W-76)*L->PlanningProgress,H-69},{9,9},Ink,FLinearColor::Transparent,5,0);
        for(int I=0;I<5;I++)Text(PlanningText(ZH[I],EN[I]),{38+(W-130)*Stops[I],H-42},9,Muted);
        Text(PlanningText(TEXT("右键旋转 · 滚轮缩放 · 拖地图平移 · 拖进度可倒看"),TEXT("Right drag: orbit · wheel: zoom · left drag: pan · drag progress to seek")),{23,H-15},9,Muted);
        Text(TEXT("© OpenStreetMap / ODbL"),{W-204,H-15},9,Muted);
        auto Evidence=L->PlanningEvidence();TArray<TSharedPtr<FJsonValue>> Hits;
        for(const auto& Pair:HitBoxes){auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("key"),Pair.Key);TArray<TSharedPtr<FJsonValue>> Values;for(float N:{Pair.Value.Left,Pair.Value.Top,Pair.Value.Right,Pair.Value.Bottom})Values.Add(MakeShared<FJsonValueNumber>(N));J->SetArrayField(TEXT("rect"),Values);Hits.Add(MakeShared<FJsonValueObject>(J));}
        Evidence->SetArrayField(TEXT("controls"),Hits);Evidence->SetStringField(TEXT("language"),LabEnglish()?TEXT("en"):TEXT("zh"));L->LayoutEvidence=Evidence;
        return Layer+12;
    }
    void Seek(FVector2D P){if(auto*L=Find(World.Get())){L->PlanningRunning=false;L->SetPlanningProgress((P.X-SeekRect.Left)/(SeekRect.Right-SeekRect.Left));L->LastAction=TEXT("planning:seek");}}
    void Dispatch(FString Key){auto*L=Find(World.Get());if(!L)return;
        if(Key==TEXT("planning:language")){ToggleLabLanguage();L->LastAction=Key;}
        else if(Key==TEXT("planning:fullscreen"))L->Action(TEXT("fullscreen"));
        else if(Key.StartsWith(TEXT("planning:stage:"))){const float Stops[]={0,.25,.55,.82,1};L->PlanningRunning=false;L->SetPlanningProgress(Stops[FMath::Clamp(FCString::Atoi(*Key.Mid(15)),0,4)]);L->LastAction=Key;}
        else if(Key.StartsWith(TEXT("planning:label:")))L->PlanningAction(TEXT("planning:select:")+Key.Mid(15));
        else if(Key.StartsWith(TEXT("chain:")))L->ChainAction(Key);
        else L->PlanningAction(Key);
    }
    virtual FReply OnMouseButtonDown(const FGeometry&G,const FPointerEvent&E)override{
        if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
        const auto P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        if(SeekRect.ContainsPoint(P)){Seeking=true;Seek(P);return FReply::Handled().CaptureMouse(SharedThis(this));}
        const auto* Picking=Find(World.Get());
        for(const auto& H:HitBoxes)if(!H.Key.StartsWith(TEXT("planning:map:"))&&H.Key!=TEXT("chain:mapcell")&&H.Key!=TEXT("chain:mapstation")&&!(Picking&&Picking->ChainPickCells&&(H.Key.StartsWith(TEXT("chain:station:"))||H.Key.StartsWith(TEXT("chain:candidate:"))))&&H.Value.ContainsPoint(P)){Dispatch(H.Key);return FReply::Handled();}
        if(MapRect.ContainsPoint(P)){MapDown=P;LastMap=P;MapDragging=true;return FReply::Handled().CaptureMouse(SharedThis(this));}
        return FReply::Unhandled();
    }
    virtual FReply OnMouseMove(const FGeometry&G,const FPointerEvent&E)override{
        const auto P=G.AbsoluteToLocal(E.GetScreenSpacePosition());if(Seeking){Seek(P);return FReply::Handled();}
        if(MapDragging&&(P-MapDown).Size()>5){auto*L=Find(World.Get());if(L){int W,H;L->GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);L->DragMap({LastMap.X*W/G.GetLocalSize().X,LastMap.Y*H/G.GetLocalSize().Y},{P.X*W/G.GetLocalSize().X,P.Y*H/G.GetLocalSize().Y});}LastMap=P;return FReply::Handled();}
        return FReply::Unhandled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&G,const FPointerEvent&E)override{
        if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();const auto P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        if(Seeking){Seek(P);Seeking=false;return FReply::Handled().ReleaseMouseCapture();}
        if(MapDragging){MapDragging=false;if((P-MapDown).Size()<5){auto*L=Find(World.Get());auto*PC=L->GetWorld()->GetFirstPlayerController();int W,H;PC->GetViewportSize(W,H);FVector Origin,Direction;
                if(PC->DeprojectScreenPositionToWorld(P.X*W/G.GetLocalSize().X,P.Y*H/G.GetLocalSize().Y,Origin,Direction)&&FMath::Abs(Direction.Z)>.01){const auto Q=Origin+Direction*((1000-Origin.Z)/Direction.Z);float Best=TNumericLimits<float>::Max();int Region=-1;
                    if(L->ChainChapter>0&&L->ChainData){int Pick=-1;float ScreenBest=18.f;const bool Candidate=L->ChainChapter==1;
                        if(!L->ChainPickCells)for(int I=0;I<(Candidate?L->ChainCandidates.Num():L->ChainStations.Num());I++){const auto V=Candidate?L->ChainCandidates[I].Position:L->ChainStations[I].Position;FVector2D Screen;if(!PC->ProjectWorldLocationToScreen(V,Screen))continue;Screen.X*=G.GetLocalSize().X/W;Screen.Y*=G.GetLocalSize().Y/H;const float D=(Screen-P).Size();if(D<ScreenBest){ScreenBest=D;Pick=I;}}
                        if(Pick>=0)Dispatch(Candidate?FString::Printf(TEXT("chain:candidate:%d"),Pick):FString::Printf(TEXT("chain:station:%d"),Pick));
                        else{int Cell=-1;for(int I=0;I<L->PlanningCells.Num();I++){float D=FVector::DistSquared2D(Q,L->PlanningCells[I].Position);if(D<Best){Best=D;Cell=I;}}if(Cell>=0&&Best<40000000000.f)Dispatch(FString::Printf(TEXT("chain:cell:%d"),Cell));}
                    }else{for(const auto& C:L->PlanningCells){const float D=FVector::DistSquared2D(Q,C.Position);if(D<Best){Best=D;Region=C.Region;}}if(Region>=0&&Best<40000000000.f)Dispatch(FString::Printf(TEXT("planning:select:%d"),Region));}}}
            return FReply::Handled().ReleaseMouseCapture();}
        return FReply::Handled();
    }
    bool PointerTest(const FString& Key,float Fraction=-1){
        auto*L=Find(World.Get());if(!L)return false;const auto*Rect=HitBoxes.Find(Fraction>=0?TEXT("planning:seek"):Key);if(!Rect)return false;
        const FGeometry&G=GetCachedGeometry();FVector2D Start=G.LocalToAbsolute({(Rect->Left+Rect->Right)*.5f,(Rect->Top+Rect->Bottom)*.5f});
        const FVector2D End=Fraction>=0?G.LocalToAbsolute({Rect->Left+Fraction*(Rect->Right-Rect->Left),(Rect->Top+Rect->Bottom)*.5f}):Start;
        auto&App=FSlateApplication::Get();const auto Window=App.FindWidgetWindow(SharedThis(this));if(!Window)return false;
        TSet<FKey> None,Pressed;Pressed.Add(EKeys::LeftMouseButton);const uint32 User=App.GetUserIndexForMouse(),Pointer=FSlateApplication::CursorPointerIndex;
        const FPointerEvent Move(User,Pointer,Start,Start,None,EKeys::Invalid,0,FModifierKeysState());App.ProcessMouseMoveEvent(Move,false);
        const FPointerEvent Down(User,Pointer,Start,Start,Pressed,EKeys::LeftMouseButton,0,FModifierKeysState());const bool A=App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),Down);
        if(Fraction>=0){const FPointerEvent Drag(User,Pointer,End,Start,Pressed,EKeys::Invalid,0,FModifierKeysState());App.ProcessMouseMoveEvent(Drag,false);}
        const FPointerEvent Up(User,Pointer,End,Start,None,EKeys::LeftMouseButton,0,FModifierKeysState());const bool B=App.ProcessMouseButtonUpEvent(Up);
        auto Evidence=MakeShared<FJsonObject>();Evidence->SetStringField(TEXT("key"),Key);Evidence->SetBoolField(TEXT("dispatched"),A&&B);Evidence->SetNumberField(TEXT("x"),End.X);Evidence->SetNumberField(TEXT("y"),End.Y);L->UIClickEvidence=Evidence;
        UE_LOG(LogTemp,Display,TEXT("Planning real Slate pointer: %s handled=%d action=%s"),*Key,A&&B,*L->LastAction);return A&&B;
    }
private:
    TWeakObjectPtr<UWorld>World;
    mutable TMap<FString,FSlateRect> HitBoxes;
    mutable FSlateRect MapRect,SeekRect;
    bool Seeking=false,MapDragging=false;
    FVector2D MapDown,LastMap;
};
class SPlanningHost : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SPlanningHost){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    TSharedPtr<SPlanningCanvas>Canvas;
    void Construct(const FArguments&A){auto Root=SNew(SConstraintCanvas);
        auto Panel=[&](){return SNew(SInstrumentPanel).Padding(FMargin(0))[SNew(SSpacer)];};
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(0,0,0,76))[Panel()];
        Root->AddSlot().Anchors(FAnchors(0,0,0,1)).Alignment(FVector2D(0,0)).Offset(FMargin(18,90,232,138))[Panel()];
        Root->AddSlot().Anchors(FAnchors(1,0,1,1)).Alignment(FVector2D(1,0)).Offset(FMargin(-18,90,264,138))[Panel()];
        Root->AddSlot().Anchors(FAnchors(0,1,1,1)).Alignment(FVector2D(0,1)).Offset(FMargin(18,-18,18,108))[Panel()];
        Root->AddSlot().Anchors(FAnchors(0,0,1,1)).Offset(FMargin(0))[SAssignNew(Canvas,SPlanningCanvas).World(A._World)];
        ChildSlot[SNew(SDPIScaler).DPIScale_Lambda([this]{return Scale;})[Root]];
    }
    virtual void Tick(const FGeometry&G,double Time,float Dt)override{SCompoundWidget::Tick(G,Time,Dt);const auto S=G.GetLocalSize();if(S.X>0&&S.Y>0)Scale=FMath::Max(.1f,FMath::Min(S.X/1280.f,S.Y/720.f));}
private:float Scale=1;
};
