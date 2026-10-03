#include "LabInterface.h"
#include "LabWorld.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"

namespace LabUI {
FLinearColor C(uint32 H) {return FLinearColor::FromSRGBColor(FColor((H>>16)&255,(H>>8)&255,H&255));}
const FLinearColor Ink=C(0xE8F0F4),Muted=C(0x96ADBA),Mint=C(0x40D9B3),Gold=C(0xE9B460);
FLinearColor Region(int R){const uint32 Colors[]={0x27C5A9,0x479CE5,0xAE83D9};return C(Colors[FMath::Clamp(R,0,2)]);}
FSlateFontInfo Font(float Size) {
    static TSharedPtr<FCompositeFont> Face;
    if(!Face) {
        Face=MakeShared<FCompositeFont>();FTypefaceEntry Entry;Entry.Name=TEXT("Regular");
        Entry.Font=FFontData(FPaths::ProjectContentDir()/TEXT("Fonts/NotoSansSC-Regular.otf"),EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
        Face->DefaultTypeface.Fonts.Add(Entry);
    }
    return FSlateFontInfo(Face,Size,TEXT("Regular"));
}
ALabWorld* Find(UWorld* W){if(W)for(TActorIterator<ALabWorld>I(W);I;++I)return *I;return nullptr;}
FString Clock(float M){return FString::Printf(TEXT("%02d:%02d"),(int)M%1440/60,(int)M%60);}
FVector Vec(const TSharedPtr<FJsonValue>& V,float Z=0){const auto&A=V->AsArray();return FVector(A[0]->AsNumber()*100,-A[1]->AsNumber()*100,Z);}
FString Num(float V,int Digits=1){return FString::Printf(TEXT("%.*f"),Digits,V);}
FText Txt(const FString& T){return FText::FromString(T);}
float At(const TArray<TSharedPtr<FJsonValue>>& A,int I){return A.IsValidIndex(I)?A[I]->AsNumber():0;}

// Width-scaled native controls fill the viewport; vertical anchors follow its actual height.
class SMapLayer : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SMapLayer){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;SetCanTick(true);}
    virtual FVector2D ComputeDesiredSize(float) const override{return FVector2D(1920,1080);}
    virtual void Tick(const FGeometry&G,double Time,float Dt) override {SLeafWidget::Tick(G,Time,Dt);auto* L=Find(World.Get());if(L && L->Playing && !L->Busy)Phase+=Dt;}
    virtual FReply OnMouseButtonDown(const FGeometry&G,const FPointerEvent&E) override {
        auto* L=Find(World.Get());if(!L || E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
        FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        for(const auto& M:Hits)if(M.Value.ContainsPoint(P)){L->SelectSite(M.Key);return FReply::Handled();}
        return FReply::Unhandled();
    }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&Out,int32 Layer,const FWidgetStyle&,bool) const override {
        auto* L=Find(World.Get());if(!L || !L->Scene || !L->Result)return Layer;
        auto* PC=World->GetFirstPlayerController();int VW=0,VH=0;PC->GetViewportSize(VW,VH);
        const float S=VW/1920.f;if(S<=0)return Layer;
        const FVector2D Pad(0,0);const float DesignHeight=VH/S;
        auto Project=[&](FVector V,FVector2D&P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P=(P-Pad)/S;return !P.ContainsNaN();};
        const FSlateRect MapRect(300,244,1554,DesignHeight-(L->ExperimentOpen?334:152));
        auto Visible=[&](FVector2D P){return MapRect.ContainsPoint(P);};
        int32 PaintLevel=Layer;
        auto Line=[&](const TArray<FVector2D>& P,FLinearColor Col,float W=1.f){if(P.Num()>1)FSlateDrawElement::MakeLines(Out,PaintLevel+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Col,true,W);};
        auto Box=[&](FVector2D P,FVector2D Size,FLinearColor Col,float Radius=5.f){FSlateRoundedBoxBrush Brush(FLinearColor::White,Radius);FSlateDrawElement::MakeBox(Out,PaintLevel+2,G.ToPaintGeometry(Size,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,Col);};
        auto Text=[&](FString T,FVector2D P,float Size,FLinearColor Col){FSlateDrawElement::MakeText(Out,PaintLevel+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(Size),ESlateDrawEffect::None,Col);};
        auto Arrow=[&](FVector2D P,FVector2D D,FLinearColor Col,float Size=7.f){D.Normalize();FVector2D N(-D.Y,D.X);Line({P-D*Size+N*Size*.48,P,P-D*Size-N*Size*.48},Col,2.f);};
        const FVector2D TL=G.LocalToAbsolute(FVector2D(MapRect.Left,MapRect.Top)),BR=G.LocalToAbsolute(FVector2D(MapRect.Right,MapRect.Bottom));
        Out.PushClip(FSlateClippingZone(FSlateRect(TL.X,TL.Y,BR.X,BR.Y)));

        // A shared cell edge is internal; only the union perimeter gets the strong region line.
        struct FEdge { FVector A,B; int Region=0,Count=0; };
        TMap<FString,FEdge> RegionEdges;
        auto PointKey=[](FVector P){return FString::Printf(TEXT("%d,%d"),FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y));};
        if(L->BoundariesVisible)for(const auto& V:L->Scene->GetArrayField(TEXT("zones"))) {
            auto Z=V->AsObject();int R=Z->GetIntegerField(TEXT("region")),Id=Z->GetIntegerField(TEXT("id"));
            bool Focus=L->Region==R || L->Cell==Id;TArray<FVector2D>P;
            TArray<FVector> Polygon;for(const auto& Q:Z->GetArrayField(TEXT("polygon"))){auto Vertex=Vec(Q,110);Polygon.Add(Vertex);FVector2D Pos;if(Project(Vertex,Pos))P.Add(Pos);}
            if(Polygon.Num()>2 && Polygon[0].Equals(Polygon.Last(),.1))Polygon.Pop();
            for(int E=0;E<Polygon.Num();E++){
                FVector A=Polygon[E],B=Polygon[(E+1)%Polygon.Num()];FString KA=PointKey(A),KB=PointKey(B);
                FString Key=FString::FromInt(R)+TEXT(":")+(KA<KB?KA+TEXT(":")+KB:KB+TEXT(":")+KA);
                auto& Edge=RegionEdges.FindOrAdd(Key);Edge.A=A;Edge.B=B;Edge.Region=R;Edge.Count++;
            }
            if(P.Num()>2){const FVector2D First=P[0];P.Add(First);FLinearColor Col=Region(R);Col.A=Focus?.8:.38;Line(P,Col,Focus?2.5f:1.f);}
            FVector2D Centre;if(Project(Vec(Z->GetField<EJson::Array>(TEXT("centre")),160),Centre)&&Visible(Centre)) {
                if(L->SelectionKind!=TEXT("site")) {
                    bool Heat=L->MapMode!=TEXT("region");FVector2D Size=Heat?FVector2D(108,49):FVector2D(77,27);
                    Box(Centre-Size*.5,Size,C(0x102734),6);
                    Text(FString::Printf(TEXT("小区 %02d"),Id),Centre-Size*.5+FVector2D(10,3),10,Ink);
                    if(Heat)Text(Num(L->HeatValue(Id),2)+(L->HeatEnergy?TEXT(" kWh"):TEXT(" 次")),Centre-Size*.5+FVector2D(10,24),11,Gold);
                }
            }
        }
        for(const auto& Pair:RegionEdges)if(Pair.Value.Count==1){FVector2D A,B;if(Project(Pair.Value.A,A)&&Project(Pair.Value.B,B)){
            FLinearColor Color=Region(Pair.Value.Region);Color.A=L->Region<0||L->Region==Pair.Value.Region?1:.35;Line({A,B},C(0x122E38),7);Line({A,B},Color,3.5);
        }}
        if(L->BoundariesVisible&&L->ViewDistance()>180000)for(int R=0;R<3;R++) {
            FVector Sum(0);int N=0;for(const auto&Z:L->Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("region"))==R){Sum+=Vec(Z->AsObject()->GetField<EJson::Array>(TEXT("centre")),200);N++;}
            FVector2D P;if(N&&Project(Sum/N,P)&&Visible(P)){Box(P+FVector2D(-65,-62),FVector2D(130,32),C(0x122B39),8);Text(FString::Printf(TEXT("功能大区 %02d"),R+1),P+FVector2D(-53,-59),12,Region(R));}
        }
        // Measured road names anchor the sandtable. Do not invent building identities.
        if(L->ViewDistance()>150000) {
            TSet<FString> Names;int Labels=0;
            for(const auto& V:L->Scene->GetArrayField(TEXT("roads"))) {
                auto R=V->AsObject();FString N=R->GetStringField(TEXT("name"));
                if(N.IsEmpty()||Names.Contains(N)||N.Len()>9||Labels>=5)continue;
                const auto&P=R->GetArrayField(TEXT("points"));if(P.Num()<4)continue;
                FVector2D Q;if(Project(Vec(P[P.Num()/2],300),Q)&&Visible(Q)){
                    Names.Add(N);Labels++;Text(N,Q,10,C(0x4E6267));
                }
            }
        }
        // One trace per route over the selected hour/day. Absolute counts stay on the cards.
        if(L->TrafficVisible)for(const FLabMapFlow& F:L->MapFlows()) {
            const auto* Route=L->MapRoutes().Find(F.Route);if(!Route||Route->Num()<2||F.Amount<=0)continue;
            bool Focus=L->SelectionKind==TEXT("overview") || (L->SelectionKind==TEXT("site")&&F.Site==L->Selected)
                || (L->SelectionKind==TEXT("region")&&F.Region==L->Region)||(L->SelectionKind==TEXT("cell")&&F.Origin==L->Cell);
            FLinearColor Col=Region(F.Region);Col.A=Focus?.95:.15;
            const float Width=FMath::Clamp(1.8f+7.f*FMath::Sqrt(F.Amount/FMath::Max(.001f,L->HeatMaximum(true))),1.8f,9.f);TArray<FVector2D>P;
            for(const FVector& V:*Route){FVector2D Q;if(Project(V+FVector(0,0,120),Q))P.Add(Q);}
            if(P.Num()<2)continue;FLinearColor Halo=C(0xFFFFFF);Halo.A=Focus?.62:.08;
            Line(P,Halo,Width+3);Line(P,Col,Width);
            // Direction symbols travel in screen space. Their speed/count never changes model demand.
            float Length=0;for(int I=1;I<P.Num();I++)Length+=FVector2D::Distance(P[I-1],P[I]);
            const float Offset=FMath::Fmod(Phase*34.f,75.f);
            float Walk=0,Next=Offset;
            for(int I=1;I<P.Num();I++){
                float D=FVector2D::Distance(P[I-1],P[I]);
                while(D>.001 && Next<Walk+D){if(Next>=Walk){auto Q=FMath::Lerp(P[I-1],P[I],(Next-Walk)/D);if(Visible(Q))Arrow(Q,P[I]-P[I-1],Focus?C(0xFFFFFF):Col,6);}Next+=75;}
                Walk+=D;
            }
        }
        // Grid topology is intentionally schematic and uses a distinct dashed amber grammar.
        if(L->GridVisible)for(const auto& Pair:L->SiteFeeders()) {
            const auto* Hub=L->GridHubs().Find(Pair.Value);if(!Hub)continue;
            FVector2D A,B;if(!Project(*Hub,A)||!Project(L->SitePosition(Pair.Key)+FVector(0,0,450),B))continue;
            const float Load=L->Sample(Pair.Key,TEXT("grid")),Cap=L->FeederCapacity(Pair.Value),Ratio=L->FeederLoad(Pair.Value)/FMath::Max(1.f,Cap);
            FLinearColor Col=Ratio>1?C(0xED655D):Ratio>.85?C(0xEF9751):Gold;
            if(L->SelectionKind==TEXT("site")&&Pair.Key!=L->Selected)Col.A=.3;
            FVector2D D=B-A;float Len=D.Size();D.Normalize();
            for(float P=0;P<Len;P+=18)Line({A+D*P,A+D*FMath::Min(P+9,Len)},Col,1.8);
            if(Load>.01)for(float P=FMath::Fmod(Phase*26,105.f);P<Len;P+=105)if(Visible(A+D*P))Arrow(A+D*P,D,Col,8);
        }
        TArray<FSlateRect> Occupied;
        Occupied.Add(FSlateRect(300,164,1554,244));
        PaintLevel=Layer+5;
        if(L->GridVisible)for(int F=0;F<3;F++) {
            FString Id=FString::Printf(TEXT("f%d"),F);const auto* Hub=L->GridHubs().Find(Id);if(!Hub)continue;FVector2D P;
            if(!Project(*Hub,P)||!Visible(P))continue;
            P.X=FMath::Clamp(P.X,400.f,1450.f);P.Y=FMath::Clamp(P.Y,MapRect.Top+75,MapRect.Bottom-10);
            float Load=L->FeederLoad(Id),Cap=L->FeederCapacity(Id),U=Load/FMath::Max(1.f,Cap);
            Box(P-FVector2D(6,6),FVector2D(12,12),Gold,2);
            Box(P+FVector2D(-90,-70),FVector2D(180,60),C(0x152A38),8);
            Text(Id.ToUpper()+TEXT("  情景馈线"),P+FVector2D(-78,-66),10,Gold);
            Text(Num(Load)+TEXT(" / ")+Num(Cap,0)+TEXT(" kW"),P+FVector2D(-78,-45),12,Ink);
            Box(P+FVector2D(-78,-19),FVector2D(156,3),C(0x314553),1);
            Box(P+FVector2D(-78,-19),FVector2D(156*FMath::Clamp(U,0.f,1.f),3),U>.85?C(0xED655D):Gold,1);
            Occupied.Add(FSlateRect(P.X-94,P.Y-74,P.X+94,P.Y-6));
        }
        if(L->BusIsVisible()) {
            FVector2D P;if(Project(L->BusPosition()+FVector(0,0,250),P)&&Visible(P)) {
                Box(P+FVector2D(-85,-70),FVector2D(170,46),C(0x173D59),7);Text(TEXT("H01 电动公交"),P+FVector2D(-73,-67),12,Ink);Text(L->BusState,P+FVector2D(-73,-44),10,Mint);
            }
        }
        Hits.Reset();
        // Sorted identifiers and deterministic placement avoid jitter when replay rows change order.
        for(int I=0;I<6;I++) {
            FString Id=FString::Printf(TEXT("s%d"),I);FVector2D Anchor;if(!Project(L->SitePosition(Id)+FVector(0,0,550),Anchor)||!Visible(Anchor))continue;
            bool Selected=L->SelectionKind==TEXT("site")&&L->Selected==Id;const FLinearColor Col=L->SiteColor(Id);
            FVector2D P=Anchor+FVector2D(14,-112);float BestScore=MAX_flt;
            // Search compact screen positions; reserved feeder cards and the legend take precedence.
            for(int X=0;X<7;X++)for(int Y=0;Y<8;Y++) {
                FVector2D Candidate(FMath::Clamp(Anchor.X+14+(X/2+1)*(X%2?224:-224),310.f,1324.f),
                    FMath::Clamp(Anchor.Y-112+(Y/2)*(Y%2?120:-120),MapRect.Top+6,MapRect.Bottom-116));
                if(X==0)Candidate.X=FMath::Clamp(Anchor.X+14,310.f,1324.f);
                FSlateRect Rect(Candidate.X-5,Candidate.Y-5,Candidate.X+221,Candidate.Y+115);
                float Score=FVector2D::Distance(Candidate+FVector2D(15,108),Anchor);
                for(const FSlateRect& O:Occupied)if(FSlateRect::DoRectanglesIntersect(Rect,O))Score+=100000;
                if(Score<BestScore){BestScore=Score;P=Candidate;}
            }
            PaintLevel=Layer+10+I*4;
            Line({Anchor,P+FVector2D(12,106)},Col,1.5);
            Box(Anchor-FVector2D(7,7),FVector2D(14,14),C(0xFFFFFF),7);
            Box(Anchor-FVector2D(4,4),FVector2D(8,8),Col,4);
            Box(P+FVector2D(0,4),FVector2D(216,110),C(0x0A1620),10);
            Box(P-FVector2D(1,1),FVector2D(218,112),Selected?Mint:C(0x58717B),10);
            Box(P,FVector2D(216,110),C(0x142B39),9);
            Box(P+FVector2D(9,11),FVector2D(29,36),Col,6);
            // Vector charger icon avoids font-dependent emoji/glyph fallback.
            auto IconLine=[&](TArray<FVector2D> Points){FSlateDrawElement::MakeLines(Out,PaintLevel+3,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,C(0x12303A),true,2);};
            IconLine({P+FVector2D(17,21),P+FVector2D(29,21),P+FVector2D(29,37),P+FVector2D(17,37),P+FVector2D(17,21)});
            IconLine({P+FVector2D(29,25),P+FVector2D(33,28),P+FVector2D(33,38)});
            IconLine({P+FVector2D(21,25),P+FVector2D(25,25)});
            auto Site=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(Id);
            FString Owner=Site->GetStringField(TEXT("owner"));FString Kind=Owner==TEXT("N")?TEXT("新址"):Owner==TEXT("F")?TEXT("第三方"):TEXT("既有");
            Text(Id.ToUpper()+TEXT("  ")+Kind,P+FVector2D(48,6),13,Ink);
            Text(L->SiteState(Id),P+FVector2D(48,32),10,Col);
            Text(L->WindowLabel()+TEXT("到站 ")+Num(L->WindowSum(Id,TEXT("arrivals")),2)+TEXT(" 次"),P+FVector2D(11,56),11,Ink);
            Text(Num(L->Sample(Id,TEXT("ev")))+TEXT(" kW  ·  等待 ")+Num(L->Sample(Id,TEXT("waiting")),2),P+FVector2D(11,80),9,Muted);
            auto Guns=Site->GetObjectField(TEXT("assets"))->GetObjectField(TEXT("guns"));float Capacity=Guns->GetNumberField(TEXT("slow"))+Guns->GetNumberField(TEXT("fast"));
            Box(P+FVector2D(11,103),FVector2D(194,3),C(0x314C5C),1);
            Box(P+FVector2D(11,103),FVector2D(194*FMath::Clamp(L->Sample(Id,TEXT("public_occupied"))/FMath::Max(1.f,Capacity),0.f,1.f),3),Col,1);
            Hits.Add(Id,FSlateRect(P.X,P.Y,P.X+216,P.Y+110));Occupied.Add(FSlateRect(P.X,P.Y,P.X+216,P.Y+110));
        }
        // Energy chips are anchored to the selected site, using the same actual time-slot series.
        PaintLevel=Layer+40;
        if(L->SelectionKind==TEXT("site")) {
            auto Assets=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(L->Selected)->GetObjectField(TEXT("assets"));FVector2D P;
            if(Project(L->SitePosition(L->Selected),P)&&Visible(P)&&(Assets->GetNumberField(TEXT("ess"))>0||Assets->GetNumberField(TEXT("pv"))>0)) {
                FVector2D E=P+FVector2D(-260,45);E.X=FMath::Clamp(E.X,310.f,1260.f);E.Y=FMath::Clamp(E.Y,180.f,820.f);
                Box(E,FVector2D(245,88),C(0x153739),9);
                Text(TEXT("站内能源"),E+FVector2D(12,7),11,Mint);
                Text(TEXT("光伏  ")+Num(L->Sample(L->Selected,TEXT("pv")))+TEXT(" kW"),E+FVector2D(12,31),10,Ink);
                Text(TEXT("储能  ")+Num(L->Sample(L->Selected,TEXT("soc")))+TEXT(" kWh"),E+FVector2D(12,54),10,Ink);
                FVector2D A=E+FVector2D(245,35);Line({A,P},Mint,2);
                float Net=L->Sample(L->Selected,TEXT("discharge"))+L->Sample(L->Selected,TEXT("pv"))-L->Sample(L->Selected,TEXT("charge"));
                if(FMath::Abs(Net)>.01){FVector2D D=(P-A).GetSafeNormal();float PhaseT=FMath::Fmod(Phase*.5f,1.f);Arrow(FMath::Lerp(A,P,Net>0?PhaseT:1-PhaseT),Net>0?D:-D,Mint,9);}
            }
        }
        Out.PopClip();return Layer+44;
    }
private:
    TWeakObjectPtr<UWorld> World;float Phase=0;
    mutable TMap<FString,FSlateRect> Hits;
};

class SDayChart : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SDayChart){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;}
    virtual FVector2D ComputeDesiredSize(float)const override{return FVector2D(274,164);}
    virtual FReply OnMouseMove(const FGeometry&G,const FPointerEvent&E)override{Hover=FMath::Clamp((int)((G.AbsoluteToLocal(E.GetScreenSpacePosition()).X-34)/(G.GetLocalSize().X-42)*48),0,47);return FReply::Handled();}
    virtual void OnMouseLeave(const FPointerEvent&E)override{Hover=-1;SLeafWidget::OnMouseLeave(E);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override {
        auto* L=Find(World.Get());if(!L||!L->Result)return Layer;int Day=(int)L->Minute/1440;bool Energy=L->DetailTab==TEXT("energy");
        const TCHAR* FieldsFlow[]={TEXT("arrivals"),TEXT("completed")};const TCHAR* FieldsPower[]={TEXT("ev"),TEXT("grid"),TEXT("pv")};
        const FLinearColor Colors[]={Mint,Gold,C(0x73AFF1)};int Count=Energy?3:2;
        float Values[3][336]={};float Maximum=.001;
        for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values)if(L->SelectionKind!=TEXT("site")||P.Key==L->Selected)
            for(int S=0;S<Count;S++){const auto&A=P.Value->AsObject()->GetArrayField(Energy?FieldsPower[S]:FieldsFlow[S]);for(int I=0;I<336;I++)Values[S][I]+=At(A,I);}
        for(int S=0;S<Count;S++)for(int I=0;I<336;I++)Maximum=FMath::Max(Maximum,Values[S][I]);
        Maximum*=1.12;const auto Size=G.GetLocalSize();float Left=34,Top=30,W=Size.X-42,H=Size.Y-70;
        auto Line=[&](TArray<FVector2D>P,FLinearColor Col,float Width=1){FSlateDrawElement::MakeLines(O,Layer+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Col,true,Width);};
        auto Text=[&](FString T,FVector2D P,FLinearColor Col,float S=8){FSlateDrawElement::MakeText(O,Layer+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(S),ESlateDrawEffect::None,Col);};
        const TCHAR* PowerNames[]={TEXT("充电"),TEXT("网购"),TEXT("光伏")};const TCHAR* FlowNames[]={TEXT("到站"),TEXT("完成")};
        for(int S=0;S<Count;S++){Line({{Left+S*72,10},{Left+S*72+12,10}},Colors[S],3);Text(Energy?PowerNames[S]:FlowNames[S],{Left+S*72+16,1},Colors[S]);}
        Text(Energy?TEXT("kW"):TEXT("次/半小时"),{0,16},Muted,7);
        for(int I=0;I<3;I++){float Y=Top+H*I/2;Line({{Left,Y},{Left+W,Y}},C(0x304650));Text(Num(Maximum*(1-I/2.f),Maximum<1?2:1),{0,Y-6},Muted,7);}
        for(int S=0;S<Count;S++){TArray<FVector2D>P;for(int I=0;I<48;I++)P.Add({Left+W*(I+.5)/48,Top+H-H*Values[S][Day*48+I]/Maximum});Line(P,Colors[S],S==0?2.4f:1.7f);}
        float X=Left+W*FMath::Fmod(L->Minute,1440.f)/1440;Line({{X,Top},{X,Top+H}},C(0xE8F0F4),1);
        for(int I=0;I<5;I++)Text(FString::Printf(TEXT("%02d"),I*6),{Left+W*I/4-7,Top+H+5},Muted);
        int Cursor=Hover>=0?Hover:(int)FMath::Fmod(L->Minute,1440.f)/30;
        if(Hover>=0){float HX=Left+W*(Cursor+.5)/48;Line({{HX,Top},{HX,Top+H}},Gold,1);}
        FString ValuesText=Clock(Cursor*30)+TEXT("   ");for(int S=0;S<Count;S++)ValuesText+=Num(Values[S][Day*48+Cursor],Energy?1:2)+(S<Count-1?TEXT(" / "):TEXT(""));
        Text(ValuesText+(Energy?TEXT(" kW"):TEXT(" 次")),{Left,Size.Y-17},Ink,9);
        return Layer+4;
    }
private:TWeakObjectPtr<UWorld>World;int Hover=-1;
};

class SOriginBars : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SOriginBars){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;}
    virtual FVector2D ComputeDesiredSize(float)const override{return FVector2D(274,85);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override {
        auto*L=Find(World.Get());if(!L)return Layer;float Values[3]={},Total=0;
        for(const auto&F:L->MapFlows())if(L->SelectionKind!=TEXT("site")||L->Selected==F.Site){Values[F.Region]+=F.Amount;Total+=F.Amount;}
        FSlateRoundedBoxBrush Brush(FLinearColor::White,2.f);float Width=G.GetLocalSize().X;
        for(int R=0;R<3;R++){
            auto Text=[&](FString T,FVector2D P,FLinearColor C){FSlateDrawElement::MakeText(O,Layer+1,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(9),ESlateDrawEffect::None,C);};
            Text(FString::Printf(TEXT("大区 %02d"),R+1),{0,R*27.f},Region(R));Text(Num(Values[R],2)+TEXT(" 次"),{Width-58,R*27.f},Ink);
            FVector2D P(66,R*27.f+6),S(Width-135,5);FSlateDrawElement::MakeBox(O,Layer,G.ToPaintGeometry(S,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,C(0x2D4351));
            S.X*=Values[R]/FMath::Max(.001f,Total);FSlateDrawElement::MakeBox(O,Layer,G.ToPaintGeometry(S,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,Region(R));
        }return Layer+2;
    }
private:TWeakObjectPtr<UWorld>World;
};

class SExhibit : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SExhibit){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A) {
        World=A._World;
        Panel=FSlateRoundedBoxBrush(C(0x102330),12.f,C(0x314855),1.f);
        Normal=FSlateRoundedBoxBrush(C(0x1E3343),7.f,C(0x354D5A),1.f);
        Hover=FSlateRoundedBoxBrush(C(0x2D4D5E),7.f,C(0x5C8190),1.f);
        Press=FSlateRoundedBoxBrush(C(0x136C5C),7.f,Mint,1.f);
        Style.SetNormal(Normal).SetHovered(Hover).SetPressed(Press).SetDisabled(Normal)
            .SetNormalPadding(FMargin(10,5)).SetPressedPadding(FMargin(10,6,10,4));
        FSlateBrush Rail=FSlateRoundedBoxBrush(FLinearColor::White,2.f);Rail.ImageSize=FVector2D(1,4);
        FSlateBrush Handle=FSlateRoundedBoxBrush(FLinearColor::White,7.f);Handle.ImageSize=FVector2D(14,14);
        SliderStyle.SetNormalBarImage(Rail).SetHoveredBarImage(Rail).SetDisabledBarImage(Rail)
            .SetNormalThumbImage(Handle).SetHoveredThumbImage(Handle).SetDisabledThumbImage(Handle).SetBarThickness(4);
        auto Content=SNew(SConstraintCanvas);
        Content->AddSlot().Anchors(FAnchors(0,0,1,1)).Alignment(FVector2D(0,0)).Offset(FMargin(0))[SNew(SMapLayer).World(World.Get())];
        Root=Content;
        Header=FSlateRoundedBoxBrush(C(0x102330),0.f);
        Add(0,0,1920,92,SNew(SBorder).BorderImage(&Header).Padding(0)[MakeHeader()]);
        Root->AddSlot().Anchors(FAnchors(0,0,0,1)).Alignment(FVector2D(0,0)).Offset(FMargin(18,110,264,152))[MakeLeft()];
        Root->AddSlot().Anchors(FAnchors(0,0,0,1)).Alignment(FVector2D(0,0)).Offset(FMargin(1572,110,330,152))[SNew(SScrollBox)+SScrollBox::Slot()[MakeRight()]];
        Add(300,110,1254,44,MakeToolbar());
        Root->AddSlot().Anchors(FAnchors(0,1)).Alignment(FVector2D(0,1)).Offset(FMargin(18,-12,1884,116))[MakeTimeline()];
        Add(300,164,1254,78,MakeLegend());
        auto Experiment=MakeExperiment();
        Experiment->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->ExperimentOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(0,1)).Alignment(FVector2D(0,1)).Offset(FMargin(310,-166,1232,152))[Experiment];
        ChildSlot[SNew(SDPIScaler).DPIScale_Lambda([this]{int W=1920,H=1080;if(World.IsValid())World->GetFirstPlayerController()->GetViewportSize(W,H);return FMath::Max(.3f,W/1920.f);})[Content]];
    }
private:
    TWeakObjectPtr<UWorld>World;TSharedPtr<SConstraintCanvas>Root;
    FSlateBrush Panel,Header,Normal,Hover,Press;FButtonStyle Style;FSliderStyle SliderStyle;
    ALabWorld* Lab()const{return Find(World.Get());}
    void Add(float X,float Y,float W,float H,TSharedRef<SWidget> Widget){Root->AddSlot().Alignment(FVector2D(0,0)).Offset(FMargin(X,Y,W,H))[Widget];}
    TSharedRef<STextBlock> Text(TFunction<FString()>Fn,float Size=12,FLinearColor Col=Ink){return SNew(STextBlock).Text_Lambda([Fn]{return Txt(Fn());}).Font(Font(Size)).ColorAndOpacity(Col).OverflowPolicy(ETextOverflowPolicy::Ellipsis);}
    TSharedRef<STextBlock> Text(const FString&T,float Size=12,FLinearColor Col=Ink){return Text([T]{return T;},Size,Col);}
    TSharedRef<SWidget> Card(TSharedRef<SWidget>W,FMargin Pad=FMargin(18)){return SNew(SBorder).BorderImage(&Panel).Padding(Pad)[W];}
    bool Active(const FString& K)const {
        auto*L=Lab();if(!L)return false;
        if(K==TEXT("overview"))return L->SelectionKind==K;
        if(K==TEXT("grid"))return L->GridVisible;if(K==TEXT("traffic"))return L->TrafficVisible;if(K==TEXT("boundaries"))return L->BoundariesVisible;
        if(K==TEXT("experiment"))return L->ExperimentOpen;if(K==TEXT("tour"))return L->Touring;
        if(K==TEXT("pv"))return L->PV;if(K==TEXT("ess"))return L->ESS;
        if(K.StartsWith(TEXT("map:")))return L->MapMode==K.Mid(4);
        if(K.StartsWith(TEXT("detail:")))return L->DetailTab==K.Mid(7);
        if(K==TEXT("heat-day"))return L->HeatDaily;if(K==TEXT("heat-hour"))return !L->HeatDaily;
        if(K==TEXT("heat-energy"))return L->HeatEnergy;if(K==TEXT("heat-count"))return !L->HeatEnergy;
        if(K==TEXT("bus"))return L->FollowBus;
        if(K.StartsWith(TEXT("plan:")))return L->Plan==K.Mid(5);
        if(K.StartsWith(TEXT("year:")))return L->Node==K.Mid(5);
        if(K.StartsWith(TEXT("day:")))return (int)(L->Minute/1440)==FCString::Atoi(*K.Mid(4));
        if(K.StartsWith(TEXT("region:")))return L->Region==FCString::Atoi(*K.Mid(7));
        if(K.StartsWith(TEXT("cell:")))return L->Cell==FCString::Atoi(*K.Mid(5));
        if(K.StartsWith(TEXT("site:")))return L->SelectionKind==TEXT("site")&&L->Selected==K.Mid(5);
        return false;
    }
    TSharedRef<SWidget> Button(const FString& K,TFunction<FString()>Fn,float Height=36,float Size=12) {
        return SNew(SBox).HeightOverride(Height)[SNew(SButton).ButtonStyle(&Style).HAlign(HAlign_Center).VAlign(VAlign_Center).IsFocusable(false)
            .ContentPadding(FMargin(8,3)).ButtonColorAndOpacity_Lambda([this,K]{return Active(K)?C(0x53C9AE):FLinearColor::White;})
            .ToolTipText(Txt(K==TEXT("grid")?TEXT("情景电气连接，虚线不代表实际电缆走向"):K==TEXT("traffic")?TEXT("当前小时或当日出发请求；线宽平方根映射，箭头仅表示流向"):TEXT("")))
            .IsEnabled_Lambda([this,K]{auto*L=Lab();if(!L)return false;if(K==TEXT("cancel"))return L->Busy;
                if(K==TEXT("close"))return !L->Busy&&L->SelectionKind==TEXT("site");
                return !L->Busy||K==TEXT("grid")||K==TEXT("traffic")||K==TEXT("boundaries")||K==TEXT("experiment")||K.StartsWith(TEXT("site:"))||K==TEXT("overview");})
            .OnClicked_Lambda([this,K]{if(auto*L=Lab())L->Action(K);return FReply::Handled();})
            [Text(MoveTemp(Fn),Size)]];
    }
    TSharedRef<SWidget> Button(const FString&K,const FString&T,float H=36,float Size=12){return Button(K,[T]{return T;},H,Size);}
    void Heading(TSharedRef<SVerticalBox> V,const FString&T){V->AddSlot().AutoHeight().Padding(0,5,0,10)[Text(T,11,Muted)];}
    TSharedRef<SWidget> Row(const FString&Label,TFunction<FString()>Value,FLinearColor Col=Ink) {
        return SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1)[Text(Label,11,Muted)]+SHorizontalBox::Slot().AutoWidth()[Text(MoveTemp(Value),12,Col)];
    }
    TSharedRef<SWidget> MakeHeader() {
        return Card(SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,18,0)[Text(TEXT("HARBIN"),24,Mint)]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[Text(TEXT("充电网络实验室"),19)]
                +SVerticalBox::Slot().AutoHeight()[Text(TEXT("真实地理 · 聚合车流 · 站网与能源"),10,Muted)]]
            +SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(24,0,20,0)[Text([this]{auto*L=Lab();return L?L->Status:TEXT("准备场景");},11,Muted)]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("离线演示  /  情景运行"),11,Mint)],FMargin(22,10));
    }
    TSharedRef<SWidget> MakeLeft() {
        auto V=SNew(SVerticalBox);Heading(V,TEXT("空间导航  /  SPATIAL VIEW"));
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Button(TEXT("overview"),TEXT("全片区总览   ↗"),42,13)];
        for(int R=0;R<3;R++)V->AddSlot().AutoHeight().Padding(0,0,0,7)[Button(FString::Printf(TEXT("region:%d"),R),FString::Printf(TEXT("功能大区  %02d"),R+1),39)];
        Heading(V,TEXT("内部小区"));auto Scroll=SNew(SScrollBox);
        for(int I=0;I<12;I++) {
            auto B=Button(FString::Printf(TEXT("cell:%d"),I),FString::Printf(TEXT("小区 %02d"),I),40,11);
            B->SetVisibility(TAttribute<EVisibility>::CreateLambda([this,I]{auto*L=Lab();if(!L||!L->Scene||L->Region<0)return EVisibility::Visible;
                for(const auto&Z:L->Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("id"))==I)return Z->AsObject()->GetIntegerField(TEXT("region"))==L->Region?EVisibility::Visible:EVisibility::Collapsed;return EVisibility::Collapsed;}));
            Scroll->AddSlot().Padding(0,0,4,5)[B];
        }
        V->AddSlot().FillHeight(1)[Scroll];Heading(V,TEXT("充电站  /  点击定位"));
        for(int I=0;I<6;I++) {
            FString Id=FString::Printf(TEXT("s%d"),I);
            V->AddSlot().AutoHeight().Padding(0,0,0,5)[Button(TEXT("site:")+Id,[this,Id]{auto*L=Lab();return Id.ToUpper()+TEXT("   ")+(L?L->SiteState(Id):TEXT("加载中"));},40,11)];
        }
        V->AddSlot().AutoHeight().Padding(0,10,0,0)[Button(TEXT("bus"),TEXT("H01 电动公交 · 跟随"),38,11)];
        return Card(V);
    }
    TSharedRef<SWidget> MakeToolbar() {
        auto H=SNew(SHorizontalBox);
        H->AddSlot().AutoWidth().Padding(0,0,7,0)[Button(TEXT("plan:existing"),TEXT("现网诊断"),40)];
        H->AddSlot().AutoWidth().Padding(0,0,7,0)[Button(TEXT("plan:joint"),TEXT("联合新扩建"),40)];
        H->AddSlot().AutoWidth()[Button(TEXT("plan:energy"),TEXT("能源示范"),40)];
        H->AddSlot().FillWidth(1)[SNew(SSpacer)];
        const TCHAR*Keys[]={TEXT("traffic"),TEXT("grid"),TEXT("boundaries"),TEXT("experiment"),TEXT("tour")};
        const TCHAR*Names[]={TEXT("车流"),TEXT("电网"),TEXT("分区"),TEXT("交互实验"),TEXT("自动讲解")};
        for(int I=0;I<5;I++)H->AddSlot().AutoWidth().Padding(7,0,0,0)[Button(Keys[I],Names[I],40)];
        return H;
    }
    FString ContextTitle()const {auto*L=Lab();if(!L)return TEXT("运行状态");if(L->SelectionKind==TEXT("bus"))return TEXT("H01 电动公交");if(L->SelectionKind==TEXT("site"))return L->Selected.ToUpper()+TEXT("  站点运行");if(L->Cell>=0)return FString::Printf(TEXT("小区 %02d  需求与去向"),L->Cell);if(L->Region>=0)return FString::Printf(TEXT("功能大区 %02d  服务分担"),L->Region+1);return TEXT("全片区  运行总览");}
    float Total(const FString&Field)const {auto*L=Lab();if(!L||!L->Result)return 0;float V=0;for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values)V+=L->Sample(P.Key,Field);return V;}
    TSharedRef<SWidget> MakeRight() {
        auto V=SNew(SVerticalBox);
        Heading(V,TEXT("代表周 · 请求服务率"));
        V->AddSlot().AutoHeight()[Text([this]{auto*L=Lab();return L&&L->Result?Num(L->Result->GetObjectField(TEXT("summary"))->GetNumberField(TEXT("request_service_rate"))*100,2)+TEXT(" %"):TEXT("—");},33,Mint)];
        V->AddSlot().AutoHeight().Padding(0,0,0,14)[Text([this]{auto*L=Lab();return L&&L->Result?TEXT("电量服务率  ")+Num(L->Result->GetObjectField(TEXT("summary"))->GetNumberField(TEXT("energy_service_rate"))*100,2)+TEXT(" %"):TEXT("");},11,Muted)];
        V->AddSlot().AutoHeight().Padding(0,0,0,10)[Text([this]{return ContextTitle();},17)];
        auto Tabs=SNew(SHorizontalBox);const TCHAR* Keys[]={TEXT("flow"),TEXT("energy"),TEXT("build")};const TCHAR* Labels[]={TEXT("车流"),TEXT("能源"),TEXT("建设")};
        for(int I=0;I<3;I++)Tabs->AddSlot().FillWidth(1).Padding(0,0,5,0)[Button(FString(TEXT("detail:"))+Keys[I],Labels[I],32,11)];
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Tabs];
        auto Info=Text([this]{return ContextInfo();},11,Ink);Info->SetAutoWrapText(true);
        V->AddSlot().AutoHeight()[SNew(SBox).MinDesiredHeight(122)[Info]];
        V->AddSlot().AutoHeight().Padding(0,8,0,5)[Text([this]{auto*L=Lab();return (L&&L->SelectionKind==TEXT("site")?FString(TEXT("本站")):FString(TEXT("全片区")))+(L&&L->DetailTab==TEXT("energy")?TEXT(" · 当日功率曲线"):TEXT(" · 当日到站与完成曲线"));},10,Muted)];
        V->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(168)[SNew(SDayChart).World(World.Get())]];
        auto Sources=SNew(SVerticalBox);Heading(Sources,TEXT("来源构成 · 所选小时/日出发请求"));
        Sources->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(82)[SNew(SOriginBars).World(World.Get())]];
        Sources->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return Lab()&&Lab()->DetailTab==TEXT("flow")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Sources];
        auto Feeders=SNew(SVerticalBox);Heading(Feeders,TEXT("情景馈线 · 含背景负荷"));
        for(int F=0;F<3;F++){FString Id=FString::Printf(TEXT("f%d"),F);Feeders->AddSlot().AutoHeight().Padding(0,0,0,6)[Row(Id.ToUpper(),[this,Id]{auto*L=Lab();return L?Num(L->FeederLoad(Id))+TEXT(" / ")+Num(L->FeederCapacity(Id),0)+TEXT(" kW"):TEXT("—");},Gold)];}
        Feeders->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return Lab()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Feeders];
        V->AddSlot().AutoHeight().Padding(0,10,0,0)[Text([this]{auto*L=Lab();return L&&L->Result?(L->Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible"))?TEXT("公交班次  ·  补电条件通过"):TEXT("公交班次  ·  存在冲突")):TEXT("");},11,Mint)];
        auto BusText=Text([this]{return BusInfo();},10,Muted);BusText->SetAutoWrapText(true);V->AddSlot().AutoHeight().Padding(0,5,0,0)[BusText];
        auto Note=Text(TEXT("OSM 真实地理 · 运行参数为情景设定\n小车与箭头仅示流向，不代表逐辆仿真"),9,Muted);V->AddSlot().AutoHeight().Padding(0,12,0,0)[Note];
        return Card(V);
    }
    FString ContextInfo()const {
        auto*L=Lab();if(!L||!L->Result)return TEXT("加载数据…");
        if(L->SelectionKind==TEXT("bus"))return L->BusState+TEXT("\n演示线路 H01  ·  每日四班\n车辆电量由班次与补电安排计算\n班次间停场位置为示意\n右键旋转 / 滚轮缩放 / 总览退出跟随");
        if(L->SelectionKind==TEXT("site")){
            auto S=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(L->Selected);auto A=S->GetObjectField(TEXT("assets"));auto Guns=A->GetObjectField(TEXT("guns"));
            if(L->DetailTab==TEXT("build"))return S->GetStringField(TEXT("construction_state"))+TEXT("\n")+FString::Printf(TEXT("投运慢充  %.0f 把   ·   快充  %.0f 把\n接电容量  %.0f kW\n储能模块  %.0f   ·   光伏模块  %.0f\n切换底部年份查看施工与投运"),Guns->GetNumberField(TEXT("slow")),Guns->GetNumberField(TEXT("fast")),A->GetNumberField(TEXT("grid_capacity")),A->GetNumberField(TEXT("ess")),A->GetNumberField(TEXT("pv")));
            if(L->DetailTab==TEXT("energy"))return FString::Printf(TEXT("充电负荷  %.1f kW\n网购功率  %.1f kW   ·   光伏  %.1f kW\n储能电量  %.1f kWh\n充电 / 放电  %.1f / %.1f kW"),L->Sample(L->Selected,TEXT("ev")),L->Sample(L->Selected,TEXT("grid")),L->Sample(L->Selected,TEXT("pv")),L->Sample(L->Selected,TEXT("soc")),L->Sample(L->Selected,TEXT("charge")),L->Sample(L->Selected,TEXT("discharge")));
            return L->SiteState(L->Selected)+TEXT("  ·  ")+L->WindowLabel()+TEXT("\n")+FString::Printf(TEXT("到站  %.2f 次   ·   完成  %.2f 次\n当前等待量  %.2f 次\n等效占枪  %.2f   ·   公交预留  %.0f\n完成电量  %.2f kWh"),L->WindowSum(L->Selected,TEXT("arrivals")),L->WindowSum(L->Selected,TEXT("completed")),L->Sample(L->Selected,TEXT("waiting")),L->Sample(L->Selected,TEXT("public_occupied")),L->Sample(L->Selected,TEXT("bus_reserved")),L->WindowSum(L->Selected,TEXT("completed_kwh")));
        }
        if(L->Cell>=0){auto Z=L->Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(L->Cell));FString Dest;
            for(const auto&P:Z->GetObjectField(TEXT("destinations"))->Values)Dest+=P.Key.ToUpper()+TEXT("  ")+Num(P.Value->AsNumber())+TEXT(" 次\n");
            return TEXT("整周请求 ")+Num(Z->GetNumberField(TEXT("demand")))+TEXT(" 次\n已服务 ")+Num(Z->GetNumberField(TEXT("served")))+TEXT(" 次\n服务去向\n")+Dest;
        }
        if(L->Region>=0){float Values[3]={};for(const auto&V:L->Result->GetArrayField(TEXT("cross_region"))){const auto&A=V->AsArray();if((int)A[0]->AsNumber()==L->Region)Values[(int)A[1]->AsNumber()]+=A[2]->AsNumber();}
            return TEXT("本区发出的整周服务请求\n\n")+FString::Printf(TEXT("→ 大区 01    %.2f 次\n→ 大区 02    %.2f 次\n→ 大区 03    %.2f 次"),Values[0],Values[1],Values[2]);
        }
        int Active=0;for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values){auto A=P.Value->AsObject()->GetObjectField(TEXT("assets"));if(A->GetBoolField(TEXT("active"))&&A->GetBoolField(TEXT("grid_ready")))Active++;}
        float Amount=0;for(const auto&F:L->MapFlows())Amount+=F.Amount;
        float Demand=0;for(int I=0;I<12;I++)Demand+=L->HeatValue(I);
        return FString::Printf(TEXT("已投运场地  %d / 6\n功能大区  3  ·  基础小区  12\n%s出发充电流  %.2f 次\n%s  %.2f %s\n点击站牌查看来流与运行曲线"),Active,*L->WindowLabel(),Amount,L->MapMode==TEXT("gap")?TEXT("未服务需求"):TEXT("发生需求"),Demand,L->HeatEnergy?TEXT("kWh"):TEXT("次"));
    }
    FString BusInfo()const {auto*L=Lab();if(!L||!L->Result)return TEXT("");TSharedPtr<FJsonObject>E;
        for(const auto&V:L->Result->GetObjectField(TEXT("bus"))->GetArrayField(TEXT("events")))if(V->AsObject()->GetNumberField(TEXT("start"))<=L->Minute)E=V->AsObject();
        if(!E)return TEXT("当前代表周首班尚未发车");
        return FString::Printf(TEXT("班次 %d  ·  电量 %.1f → %.1f kWh\n"),E->GetIntegerField(TEXT("q"))+1,E->GetNumberField(TEXT("soc_before")),E->GetNumberField(TEXT("soc_after")))
            +(E->GetNumberField(TEXT("charging_end"))>E->GetNumberField(TEXT("charging_start"))?TEXT("补电窗口 ")+Clock(E->GetNumberField(TEXT("charging_start")))+TEXT("—")+Clock(E->GetNumberField(TEXT("charging_end"))):TEXT("本班后无需补电"));}
    TSharedRef<SWidget> MakeLegend(){auto V=SNew(SVerticalBox);auto H=SNew(SHorizontalBox);
        const TCHAR*Keys[]={TEXT("map:region"),TEXT("map:demand"),TEXT("map:gap"),TEXT("heat-hour"),TEXT("heat-day"),TEXT("heat-count"),TEXT("heat-energy")};
        const TCHAR*Names[]={TEXT("功能分区"),TEXT("需求热力"),TEXT("未服务需求"),TEXT("当前小时"),TEXT("当日累计"),TEXT("请求次数"),TEXT("需求电量")};
        for(int I=0;I<7;I++)H->AddSlot().AutoWidth().Padding(I==3||I==5?18:0,0,7,0)[Button(Keys[I],Names[I],30,10)];
        V->AddSlot().AutoHeight()[H];
        auto Legend=SNew(SHorizontalBox);
        for(int R=0;R<3;R++)Legend->AddSlot().AutoWidth().Padding(0,0,15,0)[Text(FString::Printf(TEXT("━ 大区 %02d 来流"),R+1),9,Region(R))];
        Legend->AddSlot().FillWidth(1)[Text([this]{auto*L=Lab();if(!L)return FString();if(L->MapMode==TEXT("region"))return FString(TEXT("深色地面：功能分区  ·  小区细边界  ·  虚线：情景电网"));return FString(TEXT("蓝灰 0  →  金黄  →  红 "))+Num(L->HeatMaximum(),2)+(L->HeatEnergy?TEXT(" kWh"):TEXT(" 次"))+TEXT("  · 本结果整周固定色标");},9,Muted)];
        V->AddSlot().AutoHeight().Padding(0,9,0,0)[Legend];return Card(V,FMargin(12,6));}
    TSharedRef<SWidget> MakeTimeline() {
        auto V=SNew(SVerticalBox);auto H=SNew(SHorizontalBox);
        const TCHAR*Years[]={TEXT("root"),TEXT("y27"),TEXT("y28")};for(int I=0;I<3;I++)H->AddSlot().AutoWidth().Padding(0,0,7,0)[Button(FString(TEXT("year:"))+Years[I],FString::FromInt(2026+I),34)];
        H->AddSlot().AutoWidth().Padding(18,0,10,0)[Text(TEXT("代表周"),11,Muted)];
        const TCHAR*Days[]={TEXT("一"),TEXT("二"),TEXT("三"),TEXT("四"),TEXT("五"),TEXT("六"),TEXT("日")};for(int D=0;D<7;D++)H->AddSlot().AutoWidth().Padding(0,0,5,0)[Button(FString::Printf(TEXT("day:%d"),D),FString(TEXT("周"))+Days[D],34,11)];
        H->AddSlot().FillWidth(1)[SNew(SSpacer)];
        H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)[Text([this]{auto*L=Lab();return L?Clock(L->Minute):TEXT("09:00");},23,Mint)];
        H->AddSlot().AutoWidth().Padding(0,0,7,0)[Button(TEXT("play"),[this]{auto*L=Lab();return L&&L->Playing?TEXT("暂停"):TEXT("播放");},35)];
        H->AddSlot().AutoWidth().Padding(0,0,7,0)[Button(TEXT("speed"),[this]{auto*L=Lab();return L?Num(L->Speed,0)+TEXT(" 分/秒"):TEXT("");},35,11)];
        H->AddSlot().AutoWidth()[Button(TEXT("time:540"),TEXT("跳至 09:00"),35,11)];
        V->AddSlot().AutoHeight()[H];
        V->AddSlot().AutoHeight().Padding(0,8,0,0)[SNew(SSlider).Style(&SliderStyle).SliderBarColor(C(0x3B5662)).SliderHandleColor(Mint).IsFocusable(false)
            .Value_Lambda([this]{auto*L=Lab();return L?FMath::Fmod(L->Minute,1440.f)/1439.99f:0.f;})
            .Locked_Lambda([this]{auto*L=Lab();return !L||L->Busy;})
            .OnValueChanged_Lambda([this](float V){if(auto*L=Lab()){L->Playing=false;L->SetMinute(FMath::FloorToInt(L->Minute/1440)*1440+V*1439.99f);}})];
        V->AddSlot().AutoHeight().Padding(0,6,0,0)[Text([this]{auto*L=Lab();return FString(TEXT("00:00                 06:00                 12:00                 18:00                 24:00      |      地图统计："))+(L?L->WindowLabel():TEXT("当前小时"))+TEXT("   ·  未服务热力为该批需求最终结果，不是当前队列   ·  © OpenStreetMap contributors / ODbL");},9,Muted)];
        return Card(V,FMargin(20,12));
    }
    TSharedRef<SWidget> MakeExperiment(){auto V=SNew(SVerticalBox);
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("交互实验  /  固定建设方案，重新计算连续代表周"),13)];auto H=SNew(SHorizontalBox);
        H->AddSlot().AutoWidth()[Button(TEXT("demand-"),TEXT("−"))];H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)[Text([this]{auto*L=Lab();return TEXT("需求 × ")+Num(L?L->Multiplier:1);},12)];H->AddSlot().AutoWidth().Padding(0,0,16,0)[Button(TEXT("demand+"),TEXT("+"))];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("close"),[this]{auto*L=Lab();return L&&!L->Closed.IsEmpty()?TEXT("暂停 ")+L->Closed.ToUpper():TEXT("暂停所选站");})];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("pv"),TEXT("光伏"))];H->AddSlot().AutoWidth().Padding(0,0,18,0)[Button(TEXT("ess"),TEXT("储能"))];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("run"),[this]{auto*L=Lab();return L&&L->Busy?TEXT("计算中…"):TEXT("运行实验");})];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("cancel"),TEXT("取消"))];H->AddSlot().AutoWidth()[Button(TEXT("reset"),TEXT("恢复协调回放"))];V->AddSlot().AutoHeight()[H];
        V->AddSlot().AutoHeight().Padding(0,12,0,0)[Text([this]()->FString{auto*L=Lab();if(!L||!L->Result)return TEXT("");auto P=L->Result->GetObjectField(TEXT("parameters"));double M=1;P->TryGetNumberField(TEXT("multiplier"),M);return TEXT("当前显示结果：需求 × ")+Num(M)+TEXT("；参数修改需点击运行。暂停站点仅停止新请求，已在充电的会话继续。");},10,Muted)];return Card(V,FMargin(18,14));}
};
}
TSharedRef<SWidget> MakeLabInterface(UWorld*W){return SNew(LabUI::SExhibit).World(W);}
