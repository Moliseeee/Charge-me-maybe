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
#include "Styling/CoreStyle.h"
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
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"

namespace LabUI {
FLinearColor C(uint32 H) {return FLinearColor::FromSRGBColor(FColor((H>>16)&255,(H>>8)&255,H&255));}
const FLinearColor Ink=C(0xE8F2FC),Muted=C(0x92A7BD),Mint=C(0x6BE0FF),Gold=C(0xF0BA70);
FLinearColor Region(int R){const uint32 Colors[]={0x59BDD5,0x6F91E8,0xB39DDE};return C(Colors[FMath::Clamp(R,0,2)]);}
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

// Shared drawing primitives keep labels, metrics and buttons on one visual system.
void Surface(FSlateWindowElementList& Out,int Layer,const FGeometry& G,FVector2D P,FVector2D S,FLinearColor Fill,FLinearColor Edge,float Radius=9.f,float Thickness=1.f){
    FSlateRoundedBoxBrush B(Fill,Radius,Edge,Thickness);
    FSlateDrawElement::MakeBox(Out,Layer,G.ToPaintGeometry(S,FSlateLayoutTransform(P)),&B,ESlateDrawEffect::None,Fill);
}
void Stroke(FSlateWindowElementList& Out,int Layer,const FGeometry&G,TArray<FVector2D>P,FLinearColor Color,float Width=1.f){
    if(P.Num()>1)FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Color,true,Width);
}
void Label(FSlateWindowElementList& Out,int Layer,const FGeometry&G,const FString&T,FVector2D P,float Size,FLinearColor Col){
    FSlateDrawElement::MakeText(Out,Layer,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(Size),ESlateDrawEffect::None,Col);
}

class SHoloButton : public SButton {
public:
    SLATE_BEGIN_ARGS(SHoloButton):_Size(12){} SLATE_ATTRIBUTE(FText,Caption) SLATE_ATTRIBUTE(bool,Selected)
        SLATE_ARGUMENT(float,Size) SLATE_EVENT(FOnClicked,OnClicked) SLATE_END_ARGS()
    void Construct(const FArguments&A){
        Selected=A._Selected;SetCanTick(true);
        Blank.SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource()).SetDisabled(FSlateNoResource())
            .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,1,0,-1));
        SButton::Construct(SButton::FArguments().ButtonStyle(&Blank).IsFocusable(false).ContentPadding(FMargin(11,4))
            .HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked(A._OnClicked)
            [SNew(STextBlock).Text(A._Caption).Font(Font(A._Size)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                .ColorAndOpacity_Lambda([this]{return IsEnabled()?(Selected.Get()?C(0x041C2C):Ink):Muted.CopyWithNewOpacity(.45f);})]);
    }
    virtual void Tick(const FGeometry&G,double Time,float Dt)override{
        SButton::Tick(G,Time,Dt);HoverAlpha=FMath::FInterpTo(HoverAlpha,IsHovered()&&IsEnabled()?1.f:0.f,Dt,10.f);PressAlpha=FMath::FInterpTo(PressAlpha,IsPressed()?1.f:0.f,Dt,22.f);SheenClock+=Dt;Invalidate(EInvalidateWidgetReason::Paint);
    }
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool Enabled)const override{
        const FVector2D S=G.GetLocalSize();const bool Active=Selected.Get(),Live=IsEnabled();
        const float Drop=1.f+PressAlpha*2.f,FaceHeight=S.Y-5.f;
        const FLinearColor Accent=C(0x61DEFF);
        FLinearColor Top=FMath::Lerp(C(Active?0xA2F0FF:0x48647E),C(Active?0xD0FAFF:0x7096B0),HoverAlpha);
        FLinearColor Mid=C(Active?0x44C7E8:0x233C55),Bottom=C(Active?0x2585A7:0x132339);
        FLinearColor Rim=Active?C(0xAFF4FF):FMath::Lerp(C(0x516D87),Accent,HoverAlpha);
        if(!Live){Top=C(0x25313F);Mid=C(0x172230);Bottom=C(0x111A27);Rim=C(0x34404D);}
        Top=FMath::Lerp(Top,Mid,PressAlpha*.65f);
        // A machined outer bezel, recessed lower edge and glass face remain visible at rest.
        Surface(O,L,G,{0,3},S-FVector2D(0,3),C(0x030912),C(0x02060C),8,1.5);
        Surface(O,L+1,G,{0,Drop},FVector2D(S.X,FaceHeight),C(0x0C1827),Rim,8,1.4f+HoverAlpha*.6f);
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2f(0,0),Top);Stops.Emplace(FVector2f(0,FaceHeight*.42f),Mid);Stops.Emplace(FVector2f(0,FaceHeight-2),Bottom);
        FSlateDrawElement::MakeGradient(O,L+2,G.ToPaintGeometry(FVector2D(S.X-4,FaceHeight-2),FSlateLayoutTransform(FVector2D(2,Drop+1))),Stops,Orient_Vertical,ESlateDrawEffect::None,FVector4f(6));
        Stroke(O,L+3,G,{{9,Drop+2},{S.X-9,Drop+2}},(Active?C(0xE7FCFF):C(0xA3BDD0)).CopyWithNewOpacity(Live?.72:.16),1.2);
        Stroke(O,L+3,G,{{9,Drop+FaceHeight-2},{S.X-9,Drop+FaceHeight-2}},C(0x061422).CopyWithNewOpacity(.85),1.8);
        if(Live&&(Active||HoverAlpha>.02)){
            const float A=Active?1.f:HoverAlpha;
            Stroke(O,L+3,G,{{2,Drop+12},{2,Drop+5},{8,Drop+1}},Accent.CopyWithNewOpacity(A),2);
            Stroke(O,L+3,G,{{S.X-8,Drop+FaceHeight},{S.X-2,Drop+FaceHeight-4},{S.X-2,Drop+FaceHeight-11}},Accent.CopyWithNewOpacity(A),2);
            if(HoverAlpha>.02){float X=10+(S.X-30)*FMath::Fmod(SheenClock*.35f,1.f);Stroke(O,L+4,G,{{X,Drop+3},{FMath::Min(X+16,(float)S.X-9),Drop+3}},FLinearColor::White.CopyWithNewOpacity(HoverAlpha*.85),2);}
        }
        return SButton::OnPaint(A,G,R,O,L+5,W,Enabled);
    }
private:FButtonStyle Blank;TAttribute<bool> Selected;float HoverAlpha=0,PressAlpha=0,SheenClock=0;
};

class SInstrumentPanel : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SInstrumentPanel):_Padding(16){} SLATE_DEFAULT_SLOT(FArguments,Content) SLATE_ARGUMENT(FMargin,Padding) SLATE_END_ARGS()
    void Construct(const FArguments&A){ChildSlot.Padding(A._Padding)[A._Content.Widget];}
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool E)const override{
        auto S=G.GetLocalSize();Surface(O,L,G,{0,3},S,C(0x060D16).CopyWithNewOpacity(.85),FLinearColor::Transparent,12);
        Surface(O,L+1,G,{0,0},S,C(0x101C2B).CopyWithNewOpacity(.98),C(0x34495F),10);
        Stroke(O,L+2,G,{{14,1},{S.X-14,1}},C(0x6C92AE).CopyWithNewOpacity(.38),1);
        Stroke(O,L+2,G,{{14,1},{FMath::Min(60.f,(float)S.X-14),1}},Mint.CopyWithNewOpacity(.7),2);
        return SCompoundWidget::OnPaint(A,G,R,O,L+3,W,E);
    }
};

// Projected geometry is converted from viewport pixels to the allocated Slate space.
// Never apply the physical viewport DPI a second time to native Slate controls.
class SMapLayer : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SMapLayer){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;SetCanTick(true);}
    virtual FVector2D ComputeDesiredSize(float) const override{return FVector2D(1920,1080);}
    virtual void Tick(const FGeometry&G,double Time,float Dt) override {SLeafWidget::Tick(G,Time,Dt);Invalidate(EInvalidateWidgetReason::Paint);}
    virtual FReply OnMouseButtonDown(const FGeometry&G,const FPointerEvent&E) override {
        auto* L=Find(World.Get());if(!L || E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
        FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        UE_LOG(LogTemp,Display,TEXT("Harbin map pointer down: local=%s size=%s"),*P.ToString(),*G.GetLocalSize().ToString());
        for(const auto& M:Hits)if(M.Value.ContainsPoint(P)){if(M.Key.Contains(TEXT(":"))||M.Key==TEXT("bus"))L->Action(M.Key);else L->SelectSite(M.Key);return FReply::Handled();}
        const FVector2D S=G.GetLocalSize();const FSlateRect Area(288,230,S.X-358,S.Y-(L->ExperimentOpen?320:150));
        if(Area.ContainsPoint(P)){Dragging=true;LastDrag=P;DragEvents=0;return FReply::Handled().CaptureMouse(SharedThis(this));}
        return FReply::Unhandled();
    }
    virtual FReply OnMouseMove(const FGeometry&G,const FPointerEvent&E)override{
        auto*L=Find(World.Get());if(!Dragging||!HasMouseCapture()||!L)return FReply::Unhandled();
        FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());int W,H;World->GetFirstPlayerController()->GetViewportSize(W,H);
        const FVector2D Size=G.GetLocalSize(),Scale(W/Size.X,H/Size.Y);
        L->DragMap(LastDrag*Scale,P*Scale);LastDrag=P;DragEvents++;return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&G,const FPointerEvent&E)override{
        if(E.GetEffectingButton()==EKeys::LeftMouseButton&&Dragging){
            // Fast drags may coalesce move events (especially fullscreen).
            // Always commit the release position before dropping capture.
            const FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
            if(auto*L=Find(World.Get())){int W,H;World->GetFirstPlayerController()->GetViewportSize(W,H);const FVector2D Size=G.GetLocalSize(),Scale(W/Size.X,H/Size.Y);L->DragMap(LastDrag*Scale,P*Scale);}
            UE_LOG(LogTemp,Display,TEXT("Harbin map drag completed: %d moves; release delta=%s"),DragEvents,*(P-LastDrag).ToString());
            Dragging=false;return FReply::Handled().ReleaseMouseCapture();
        }return FReply::Unhandled();
    }
    virtual void OnMouseCaptureLost(const FCaptureLostEvent&E)override{if(Dragging)UE_LOG(LogTemp,Display,TEXT("Harbin map drag capture lost: %d moves"),DragEvents);Dragging=false;SLeafWidget::OnMouseCaptureLost(E);}
    virtual FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&)const override{return FCursorReply::Cursor(Dragging?EMouseCursor::GrabHandClosed:EMouseCursor::GrabHand);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&Out,int32 Layer,const FWidgetStyle&,bool) const override {
        auto* L=Find(World.Get());if(!L || !L->Scene || !L->Result)return Layer;
        auto* PC=World->GetFirstPlayerController();int VW=0,VH=0;PC->GetViewportSize(VW,VH);
        if(VW<=0||VH<=0)return Layer;
        const float Phase=L->FlowAnimationTime(),Pulse=L->SelectionPulse(),FlowBreath=L->TrafficPulse();Hits.Reset();
        const FVector2D Design=G.GetLocalSize();
        auto Project=[&](FVector V,FVector2D&P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P.X*=Design.X/VW;P.Y*=Design.Y/VH;return !P.ContainsNaN();};
        const FSlateRect MapRect(288,230,Design.X-358,Design.Y-(L->ExperimentOpen?320:150));
        L->MapPointerNormalized=FVector4(MapRect.Left/Design.X,MapRect.Top/Design.Y,MapRect.Right/Design.X,MapRect.Bottom/Design.Y);
        auto Evidence=MakeShared<FJsonObject>();Evidence->SetNumberField(TEXT("viewport_width"),VW);Evidence->SetNumberField(TEXT("viewport_height"),VH);
        Evidence->SetNumberField(TEXT("design_width"),Design.X);Evidence->SetNumberField(TEXT("design_height"),Design.Y);
        auto RectJson=[](const FSlateRect& R){TArray<TSharedPtr<FJsonValue>> A;for(float V:{R.Left,R.Top,R.Right,R.Bottom})A.Add(MakeShared<FJsonValueNumber>(V));return A;};
        Evidence->SetArrayField(TEXT("map"),RectJson(MapRect));
        Evidence->SetArrayField(TEXT("left"),RectJson(FSlateRect(18,96,270,Design.Y-150)));
        Evidence->SetArrayField(TEXT("right"),RectJson(FSlateRect(Design.X-340,96,Design.X-18,Design.Y-150)));
        Evidence->SetArrayField(TEXT("timeline"),RectJson(FSlateRect(18,Design.Y-134,Design.X-18,Design.Y-12)));
        L->LayoutEvidence=Evidence;
        auto Visible=[&](FVector2D P){return MapRect.ContainsPoint(P);};
        int32 PaintLevel=Layer;
        auto Line=[&](const TArray<FVector2D>& P,FLinearColor Col,float W=1.f){if(P.Num()>1)FSlateDrawElement::MakeLines(Out,PaintLevel+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Col,true,W);};
        auto Box=[&](FVector2D P,FVector2D Size,FLinearColor Col,float Radius=5.f){FSlateRoundedBoxBrush Brush(FLinearColor::White,Radius);FSlateDrawElement::MakeBox(Out,PaintLevel+2,G.ToPaintGeometry(Size,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,Col);};
        auto Text=[&](FString T,FVector2D P,float Size,FLinearColor Col){FSlateDrawElement::MakeText(Out,PaintLevel+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(Size),ESlateDrawEffect::None,Col);};
        auto Arrow=[&](FVector2D P,FVector2D D,FLinearColor Col,float Size=7.f){D.Normalize();FVector2D N(-D.Y,D.X);Line({P-D*Size+N*Size*.48,P,P-D*Size-N*Size*.48},Col,2.f);};
        auto Halo=[&](FVector2D P,float Radius){
            auto Ring=[&](float R,float Alpha,float Width){TArray<FVector2D> Points;for(int I=0;I<=72;I++){float A=I*2*PI/72;Points.Add(P+FVector2D(FMath::Cos(A)*R,FMath::Sin(A)*R*.58));}Line(Points,Mint.CopyWithNewOpacity(Alpha),Width);};
            Ring(Radius,.06f+.16f*Pulse,28);Ring(Radius,.14f+.35f*Pulse,12);Ring(Radius,.4f+.6f*Pulse,3.5f);
            const float Expansion=L->SelectionPhase();Ring(Radius+10+32*Expansion,(1-Expansion)*.7f,2.3f);
            for(int I=0;I<4;I++){float A=I*PI/2;FVector2D D(FMath::Cos(A),FMath::Sin(A)*.58);Line({P+D*(Radius-7),P+D*(Radius+10)},Ink.CopyWithNewOpacity(.4f+.6f*Pulse),2);}
        };
        auto FocusLine=[&](const TArray<FVector2D>&P){Line(P,Mint.CopyWithNewOpacity(.04f+.18f*Pulse),32);Line(P,Mint.CopyWithNewOpacity(.14f+.32f*Pulse),15);Line(P,Mint.CopyWithNewOpacity(.4f+.6f*Pulse),3.4f);Line(P,Ink.CopyWithNewOpacity(.14f+.72f*Pulse),1.1f);};
        const FVector2D TL=G.LocalToAbsolute(FVector2D(MapRect.Left,MapRect.Top)),BR=G.LocalToAbsolute(FVector2D(MapRect.Right,MapRect.Bottom));
        Out.PushClip(FSlateClippingZone(FSlateRect(TL.X,TL.Y,BR.X,BR.Y)));

        // A shared cell edge is internal; only the union perimeter gets the strong region line.
        struct FEdge { FVector A,B; int Region=0,Count=0; };
        TMap<FString,FEdge> RegionEdges;
        auto PointKey=[](FVector P){return FString::Printf(TEXT("%d,%d"),FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y));};
        TArray<FSlateRect> LabelRects;
        if(L->BoundariesVisible)for(const auto& V:L->Scene->GetArrayField(TEXT("zones"))) {
            auto Z=V->AsObject();int R=Z->GetIntegerField(TEXT("region")),Id=Z->GetIntegerField(TEXT("id"));
            bool Focus=L->SelectionKind==TEXT("cell")?L->Cell==Id:L->SelectionKind==TEXT("region")&&L->Region==R;TArray<FVector2D>P;
            TArray<FVector> Polygon;for(const auto& Q:Z->GetArrayField(TEXT("polygon"))){auto Vertex=Vec(Q,110);Polygon.Add(Vertex);FVector2D Pos;if(Project(Vertex,Pos))P.Add(Pos);}
            if(Polygon.Num()>2 && Polygon[0].Equals(Polygon.Last(),.1))Polygon.Pop();
            for(int E=0;E<Polygon.Num();E++){
                FVector A=Polygon[E],B=Polygon[(E+1)%Polygon.Num()];FString KA=PointKey(A),KB=PointKey(B);
                FString Key=FString::FromInt(R)+TEXT(":")+(KA<KB?KA+TEXT(":")+KB:KB+TEXT(":")+KA);
                auto& Edge=RegionEdges.FindOrAdd(Key);Edge.A=A;Edge.B=B;Edge.Region=R;Edge.Count++;
            }
            if(P.Num()>2){const FVector2D First=P[0];P.Add(First);FLinearColor Col=Region(R);Col.A=Focus?.68:.22;
                if(Focus&&L->SelectionKind==TEXT("cell"))FocusLine(P);
                else Line(P,Col,Focus?1.8f:.8f);
            }
            FVector2D Centre;if(Project(Vec(Z->GetField<EJson::Array>(TEXT("centre")),160),Centre)&&Visible(Centre)) {
                if((L->ViewDistance()<230000||L->SelectionKind==TEXT("region")&&L->Region==R||L->MapMode!=TEXT("region"))&&L->SelectionKind!=TEXT("bus")&&L->SelectionKind!=TEXT("site")) {
                    bool Heat=L->MapMode!=TEXT("region");FVector2D Size=Heat?FVector2D(116,46):FVector2D(94,30);
                    FVector2D Pos=Centre-Size*.5;
                    Pos.X=FMath::Clamp(Pos.X,MapRect.Left+4,MapRect.Right-Size.X-4);Pos.Y=FMath::Clamp(Pos.Y,MapRect.Top+4,MapRect.Bottom-Size.Y-4);
                    Surface(Out,PaintLevel+2,G,Pos,Size,C(0x101F30),Focus?Mint:C(0x3B536B),6);
                    Text(FString::Printf(TEXT("%02d  交通小区"),Id),Pos+FVector2D(9,5),9,Focus?Mint:Ink);
                    if(Heat)Text(Num(L->HeatValue(Id),2)+(L->HeatEnergy?TEXT(" kWh"):TEXT(" 次")),Pos+FVector2D(9,24),9,Gold);
                    Hits.Add(FString::Printf(TEXT("cell:%d"),Id),FSlateRect(Pos.X,Pos.Y,Pos.X+Size.X,Pos.Y+Size.Y));
                    LabelRects.Add(FSlateRect(Pos.X,Pos.Y,Pos.X+Size.X,Pos.Y+Size.Y));
                }
            }
        }
        for(const auto& Pair:RegionEdges)if(Pair.Value.Count==1){FVector2D A,B;if(Project(Pair.Value.A,A)&&Project(Pair.Value.B,B)){
            bool SelectedRegion=L->SelectionKind==TEXT("region")&&L->Region==Pair.Value.Region;
            FLinearColor Color=SelectedRegion?Mint:Region(Pair.Value.Region);Color.A=SelectedRegion?.6f+.4f*Pulse:.55f;
            if(SelectedRegion)FocusLine({A,B});else{Line({A,B},C(0x0A1624),5);Line({A,B},Color,1.8);}
        }}
        if(L->BoundariesVisible&&L->ViewDistance()>180000)for(int R=0;R<3;R++) {
            FVector Sum(0);int N=0;for(const auto&Z:L->Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("region"))==R){Sum+=Vec(Z->AsObject()->GetField<EJson::Array>(TEXT("centre")),200);N++;}
            FVector2D P;if(N&&Project(Sum/N,P)&&Visible(P)){
                const FVector2D Pos(FMath::Clamp(P.X-65,MapRect.Left+4,MapRect.Right-134),FMath::Clamp(P.Y-62,MapRect.Top+4,MapRect.Bottom-36));
                const bool Focus=L->SelectionKind==TEXT("region")&&L->Region==R;
                Surface(Out,PaintLevel+2,G,Pos,FVector2D(130,32),C(0x0F2033),Focus?Mint:Region(R).CopyWithNewOpacity(.45),6);
                Text(FString::Printf(TEXT("%02d  功能大区"),R+1),Pos+FVector2D(12,5),11,Focus?Mint:Ink);
                Hits.Add(FString::Printf(TEXT("region:%d"),R),FSlateRect(Pos.X,Pos.Y,Pos.X+130,Pos.Y+32));
                LabelRects.Add(FSlateRect(Pos.X,Pos.Y,Pos.X+130,Pos.Y+32));
            }
        }
        // Measured road names anchor the sandtable. Do not invent building identities.
        if(L->ViewDistance()>150000) {
            TSet<FString> Names;int Labels=0;
            for(const auto& V:L->Scene->GetArrayField(TEXT("roads"))) {
                auto R=V->AsObject();FString N=R->GetStringField(TEXT("name"));
                if(N.IsEmpty()||Names.Contains(N)||N.Len()>9||Labels>=5)continue;
                const auto&P=R->GetArrayField(TEXT("points"));if(P.Num()<4)continue;
                FVector2D Q;if(Project(Vec(P[P.Num()/2],300),Q)&&Visible(Q)){
                    Names.Add(N);Labels++;Text(N,Q,9,C(0xB2C4D5));
                }
            }
        }
        // One trace per route over the selected hour/day. Absolute counts stay on the cards.
        const float FlowScale=L->TrafficVisible?L->HeatMaximum(true):1.f;
        if(L->TrafficVisible)for(const FLabMapFlow& F:L->MapFlows()) {
            const auto* Route=L->MapRoutes().Find(F.Route);if(!Route||Route->Num()<2||F.Amount<=0)continue;
            bool Focus=L->SelectionKind==TEXT("overview") || (L->SelectionKind==TEXT("site")&&F.Site==L->Selected)
                || (L->SelectionKind==TEXT("region")&&F.Region==L->Region)||(L->SelectionKind==TEXT("cell")&&F.Origin==L->Cell);
            FLinearColor Col=Region(F.Region);Col.A=Focus?.82:.10;
            const float Weight=FMath::Clamp(FMath::Sqrt(F.Amount/FMath::Max(.001f,FlowScale)),0.f,1.f);
            const float Width=2.1f+4.f*Weight;TArray<FVector2D>P;
            for(const FVector& V:*Route){FVector2D Q;if(Project(V+FVector(0,0,120),Q))P.Add(Q);}
            if(P.Num()<2)continue;
            Line(P,Col.CopyWithNewOpacity(Focus?.03f+.12f*FlowBreath:.01f),Width+21);
            Line(P,Col.CopyWithNewOpacity(Focus?.09f+.26f*FlowBreath:.025f),Width+9);
            Line(P,Col.CopyWithNewOpacity(Focus?.24f+.68f*FlowBreath:.07f),Width);
            // Arc-length trails travel along the road in world metres, independent of zoom.
            // They depict aggregate direction; visual phase never enters any model statistic.
            TArray<float> Lengths;Lengths.Add(0);for(int I=1;I<Route->Num();I++)Lengths.Add(Lengths.Last()+FVector::Distance((*Route)[I-1],(*Route)[I]));
            const float Length=Lengths.Last();if(Length<1)continue;
            auto TracePoint=[&](float S,FVector2D&Q){int Seg=1;while(Seg<Lengths.Num()-1&&Lengths[Seg]<S)Seg++;
                return Project(FMath::Lerp((*Route)[Seg-1],(*Route)[Seg],FMath::Clamp((S-Lengths[Seg-1])/FMath::Max(1.f,Lengths[Seg]-Lengths[Seg-1]),0.f,1.f))+FVector(0,0,180),Q);};
            int Trails=FMath::Clamp(FMath::CeilToInt(Weight*5),1,5);const float Spacing=Length/Trails,Tail=FMath::Min(Spacing*.42f,22000.f);
            const float Offset=FMath::Fmod(Phase*4200.f+(GetTypeHash(F.Route)%1000)*37.f,Spacing);
            for(int T=0;T<Trails;T++){
                const float Head=Offset+T*Spacing;FVector2D Prev;bool PrevOk=false;
                for(int S=0;S<=12;S++){
                    float Along=Head-Tail+Tail*S/12.f;FVector2D Q;bool Ok=Along>=0&&TracePoint(Along,Q);
                    if(Ok&&PrevOk){FLinearColor Shine=FMath::Lerp(Col,Ink,S/12.f*.85f);Shine.A=(Focus?.4f+.6f*FlowBreath:.07f)*S/12.f;Line({Prev,Q},Shine.CopyWithNewOpacity(Shine.A*.28f),Width+8);Line({Prev,Q},Shine,Width+1.5f);if(S==12&&Focus)Arrow(Q,Q-Prev,Ink.CopyWithNewOpacity(.5f+.5f*FlowBreath),7.f+2.f*Weight);}
                    Prev=Q;PrevOk=Ok;
                }
            }
        }
        if(L->SelectionKind==TEXT("bus")&&L->TrafficVisible){TArray<FVector2D>P;for(const auto&V:L->MapBusRoute()){FVector2D Q;if(Project(V,Q))P.Add(Q);}FocusLine(P);}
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
        TArray<FSlateRect> Occupied=LabelRects;
        PaintLevel=Layer+5;
        if(L->GridVisible)for(int F=0;F<3;F++) {
            FString Id=FString::Printf(TEXT("f%d"),F);const auto* Hub=L->GridHubs().Find(Id);if(!Hub)continue;FVector2D P;
            if(!Project(*Hub,P)||!Visible(P))continue;
            P.X=FMath::Clamp(P.X,MapRect.Left+80,MapRect.Right-80);P.Y=FMath::Clamp(P.Y,MapRect.Top+60,MapRect.Bottom-10);
            float Load=L->FeederLoad(Id),Cap=L->FeederCapacity(Id),U=Load/FMath::Max(1.f,Cap);
            Box(P-FVector2D(6,6),FVector2D(12,12),Gold,2);
            Box(P+FVector2D(-76,-55),FVector2D(152,46),C(0x172A34),8);
            Text(Id.ToUpper()+TEXT("  情景馈线"),P+FVector2D(-66,-52),9,Gold);
            Text(Num(Load)+TEXT(" / ")+Num(Cap,0)+TEXT(" kW"),P+FVector2D(-66,-33),10,Ink);
            Box(P+FVector2D(-66,-13),FVector2D(132,2),C(0x314553),1);
            Box(P+FVector2D(-66,-13),FVector2D(132*FMath::Clamp(U,0.f,1.f),2),U>.85?C(0xED655D):Gold,1);
            Occupied.Add(FSlateRect(P.X-80,P.Y-59,P.X+80,P.Y-5));
        }
        if(L->BusIsVisible()) {
            FVector2D P;if(Project(L->BusPosition()+FVector(0,0,250),P)&&Visible(P)) {
                FVector2D Pos(FMath::Clamp(P.X-85,MapRect.Left+4,MapRect.Right-174),FMath::Clamp(P.Y-78,MapRect.Top+4,MapRect.Bottom-50));
                if(L->SelectionKind==TEXT("bus"))Halo(P,46+18*Pulse);
                Surface(Out,PaintLevel+2,G,Pos,FVector2D(170,46),C(0x13283A),L->SelectionKind==TEXT("bus")?Mint:C(0x45637C),7);Text(TEXT("H01  电动公交"),Pos+FVector2D(12,3),11,Ink);Text(L->BusState,Pos+FVector2D(12,25),9,Mint);
                Hits.Add(TEXT("bus"),FSlateRect(Pos.X,Pos.Y,Pos.X+170,Pos.Y+46));
                Occupied.Add(FSlateRect(Pos.X-4,Pos.Y-4,Pos.X+174,Pos.Y+50));
            }
        }
        // Sorted identifiers and deterministic placement avoid jitter when replay rows change order.
        for(int I=0;I<6;I++) {
            FString Id=FString::Printf(TEXT("s%d"),I);FVector2D Anchor;if(!Project(L->SitePosition(Id)+FVector(0,0,550),Anchor)||!Visible(Anchor))continue;
            bool Selected=L->SelectionKind==TEXT("site")&&L->Selected==Id;const FLinearColor Col=L->SiteColor(Id);
            if(Selected)Halo(Anchor,38+18*Pulse);
            const FVector2D CardSize=Selected?FVector2D(206,102):FVector2D(136,56);
            FVector2D P=Anchor+FVector2D(14,-CardSize.Y);float BestScore=MAX_flt;
            // Search compact screen positions; reserved feeder cards and the legend take precedence.
            for(int X=0;X<7;X++)for(int Y=0;Y<8;Y++) {
                FVector2D Candidate(FMath::Clamp(Anchor.X+14+(X/2+1)*(X%2?CardSize.X+8:-CardSize.X-8),MapRect.Left+6,MapRect.Right-CardSize.X-6),
                    FMath::Clamp(Anchor.Y-CardSize.Y+(Y/2)*(Y%2?CardSize.Y+8:-CardSize.Y-8),MapRect.Top+6,MapRect.Bottom-CardSize.Y-6));
                if(X==0)Candidate.X=FMath::Clamp(Anchor.X+14,MapRect.Left+6,MapRect.Right-CardSize.X-6);
                FSlateRect Rect(Candidate.X-5,Candidate.Y-5,Candidate.X+CardSize.X+5,Candidate.Y+CardSize.Y+5);
                float Score=FVector2D::Distance(Candidate+FVector2D(12,CardSize.Y-4),Anchor);
                for(const FSlateRect& O:Occupied)if(FSlateRect::DoRectanglesIntersect(Rect,O))Score+=100000;
                if(Score<BestScore){BestScore=Score;P=Candidate;}
            }
            PaintLevel=Layer+10+I*4;
            Line({Anchor,P+FVector2D(12,CardSize.Y-4)},Col,1.5);
            Box(Anchor-FVector2D(7,7),FVector2D(14,14),C(0xFFFFFF),7);
            Box(Anchor-FVector2D(4,4),FVector2D(8,8),Col,4);
            Box(P+FVector2D(0,3),CardSize,C(0x0A1620),9);
            Box(P-FVector2D(1,1),CardSize+FVector2D(2,2),Selected?Mint.CopyWithNewOpacity(.55+.4*Pulse):C(0x3D576F),9);
            Box(P,CardSize,C(0x102033),8);
            Box(P+FVector2D(9,9),FVector2D(29,33),Col,6);
            // Vector charger icon avoids font-dependent emoji/glyph fallback.
            auto IconLine=[&](TArray<FVector2D> Points){FSlateDrawElement::MakeLines(Out,PaintLevel+3,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,C(0x12303A),true,2);};
            IconLine({P+FVector2D(17,21),P+FVector2D(29,21),P+FVector2D(29,37),P+FVector2D(17,37),P+FVector2D(17,21)});
            IconLine({P+FVector2D(29,25),P+FVector2D(33,28),P+FVector2D(33,38)});
            IconLine({P+FVector2D(21,25),P+FVector2D(25,25)});
            auto Site=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(Id);
            FString Owner=Site->GetStringField(TEXT("owner"));FString Kind=Owner==TEXT("N")?TEXT("新址"):Owner==TEXT("F")?TEXT("第三方"):TEXT("既有");
            Text(Id.ToUpper()+TEXT("  ")+Kind,P+FVector2D(47,5),11,Ink);
            Text(Selected?L->SiteState(Id):L->SiteOperational(Id)?TEXT("到站 ")+Num(L->WindowSum(Id,TEXT("arrivals")),2):L->SiteState(Id),P+FVector2D(47,29),8,Col);
            if(Selected){Text(L->SiteOperational(Id)?L->WindowLabel()+TEXT("到站 ")+Num(L->WindowSum(Id,TEXT("arrivals")),2)+TEXT(" 次"):TEXT("规划候选 · 暂无运行数据"),P+FVector2D(10,50),10,Ink);
                Text(L->SiteOperational(Id)?Num(L->Sample(Id,TEXT("ev")))+TEXT(" kW  ·  等待 ")+Num(L->Sample(Id,TEXT("waiting")),2):TEXT("右侧查看逐年建设状态"),P+FVector2D(10,76),9,Muted);}
            auto Guns=Site->GetObjectField(TEXT("assets"))->GetObjectField(TEXT("guns"));float Capacity=Guns->GetNumberField(TEXT("slow"))+Guns->GetNumberField(TEXT("fast"));
            Box(P+FVector2D(10,CardSize.Y-5),FVector2D(CardSize.X-20,2),C(0x314C5C),1);
            Box(P+FVector2D(10,CardSize.Y-5),FVector2D((CardSize.X-20)*FMath::Clamp(L->Sample(Id,TEXT("public_occupied"))/FMath::Max(1.f,Capacity),0.f,1.f),2),Col,1);
            FSlateRect CardRect(P.X,P.Y,P.X+CardSize.X,P.Y+CardSize.Y);Hits.Add(Id,CardRect);Occupied.Add(CardRect);
            Evidence->SetArrayField(Id,RectJson(CardRect));
        }
        // Energy chips are anchored to the selected site, using the same actual time-slot series.
        PaintLevel=Layer+40;
        if(L->SelectionKind==TEXT("site")) {
            auto Assets=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(L->Selected)->GetObjectField(TEXT("assets"));FVector2D P;
            if(Project(L->SitePosition(L->Selected),P)&&Visible(P)&&(Assets->GetNumberField(TEXT("ess"))>0||Assets->GetNumberField(TEXT("pv"))>0)) {
                FVector2D E=P+FVector2D(-260,45);E.X=FMath::Clamp(E.X,MapRect.Left+8,MapRect.Right-253);E.Y=FMath::Clamp(E.Y,MapRect.Top+8,MapRect.Bottom-96);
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
    TWeakObjectPtr<UWorld> World;
    bool Dragging=false;
    int32 DragEvents=0;
    FVector2D LastDrag;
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
        float Values[3][336]={};float Maximum=0;
        const bool Origins=!Energy&&(L->SelectionKind==TEXT("cell")||L->SelectionKind==TEXT("region"));
        if(Origins){for(const auto& Z:L->Scene->GetArrayField(TEXT("zones"))){auto Zone=Z->AsObject();int Id=Zone->GetIntegerField(TEXT("id"));
            if(L->SelectionKind==TEXT("cell")?Id!=L->Cell:Zone->GetIntegerField(TEXT("region"))!=L->Region)continue;
            auto Data=L->Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(Id));
            for(int S=0;S<2;S++){const auto&A=Data->GetArrayField(S?TEXT("served_requests"):TEXT("arrivals"));for(int I=0;I<336;I++)Values[S][I]+=At(A,I);}
        }}else for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values)if(L->SelectionKind!=TEXT("site")||P.Key==L->Selected)
            for(int S=0;S<Count;S++){const auto&A=P.Value->AsObject()->GetArrayField(Energy?FieldsPower[S]:FieldsFlow[S]);for(int I=0;I<336;I++)Values[S][I]+=At(A,I);}
        for(int S=0;S<Count;S++)for(int I=0;I<336;I++)Maximum=FMath::Max(Maximum,Values[S][I]);
        Maximum*=1.12;const auto Size=G.GetLocalSize();float Left=38,Top=38,W=Size.X-48,H=Size.Y-79;
        auto Line=[&](TArray<FVector2D>P,FLinearColor Col,float Width=1){FSlateDrawElement::MakeLines(O,Layer+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Col,true,Width);};
        auto Text=[&](FString T,FVector2D P,FLinearColor Col,float S=8){FSlateDrawElement::MakeText(O,Layer+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(S),ESlateDrawEffect::None,Col);};
        if(Maximum<1.e-7){Text(TEXT("该代表周暂无运行量"),{20,Size.Y*.38f},Ink,12);Text(TEXT("零值已保留，不生成虚构曲线"),{20,Size.Y*.60f},Muted,9);return Layer+4;}
        const TCHAR* PowerNames[]={TEXT("充电"),TEXT("网购"),TEXT("光伏")};const TCHAR* FlowNames[]={Origins?TEXT("需求"):TEXT("到站"),Origins?TEXT("服务"):TEXT("完成")};
        for(int S=0;S<Count;S++){Line({{Left+S*72,10},{Left+S*72+12,10}},Colors[S],3);Text(Energy?PowerNames[S]:FlowNames[S],{Left+S*72+16,1},Colors[S]);}
        Text(Energy?TEXT("kW"):TEXT("次/半小时"),{0,16},Muted,7);
        for(int I=0;I<3;I++){float Y=Top+H*I/2;Line({{Left,Y},{Left+W,Y}},C(0x263B50));Text(Num(Maximum*(1-I/2.f),Maximum<.1?3:Maximum<1?2:1),{0,Y-6},Muted,7);}
        float DayAmount=0;
        for(int I=0;I<48;I++){DayAmount+=Values[0][Day*48+I];const float X=Left+W*(I+.5)/48;Line({{X,Top+H},{X,Top+H-H*Values[0][Day*48+I]/Maximum}},Mint.CopyWithNewOpacity(.10),W/48*.8);}
        for(int S=0;S<Count;S++){TArray<FVector2D>P;for(int I=0;I<48;I++)P.Add({Left+W*(I+.5)/48,Top+H-H*Values[S][Day*48+I]/Maximum});Line(P,Colors[S],S==0?2.4f:1.7f);}
        if(DayAmount<1.e-7)Text(Energy?TEXT("当日无充电负荷"):Origins?TEXT("当日无充电需求"):TEXT("当日无到站需求"),{Left+12,Top+H*.35f},Muted,10);
        float X=Left+W*FMath::Fmod(L->Minute,1440.f)/1440;Line({{X,Top},{X,Top+H}},C(0xE8F0F4),1);
        for(int I=0;I<5;I++)Text(FString::Printf(TEXT("%02d"),I*6),{Left+W*I/4-7,Top+H+5},Muted);
        int Cursor=Hover>=0?Hover:(int)FMath::Fmod(L->Minute,1440.f)/30;
        if(Hover>=0){float HX=Left+W*(Cursor+.5)/48;Line({{HX,Top},{HX,Top+H}},Gold,1);}
        for(int S=0;S<Count;S++){const FVector2D P(Left+W*(Cursor+.5)/48,Top+H-H*Values[S][Day*48+Cursor]/Maximum);Surface(O,Layer+2,G,P-FVector2D(3,3),{6,6},Colors[S],C(0x0B1829),3);}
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
        const bool Destinations=L->SelectionKind==TEXT("region")||L->SelectionKind==TEXT("cell");
        TMap<int,int> ZoneRegions;TMap<FString,int> SiteRegions;
        if(Destinations){for(const auto&V:L->Scene->GetArrayField(TEXT("zones"))){auto Z=V->AsObject();ZoneRegions.Add(Z->GetIntegerField(TEXT("id")),Z->GetIntegerField(TEXT("region")));}
            for(const auto&V:L->Scene->GetArrayField(TEXT("sites"))){auto S=V->AsObject();SiteRegions.Add(S->GetStringField(TEXT("id")),ZoneRegions.FindChecked(S->GetIntegerField(TEXT("zone"))));}}
        for(const auto&F:L->MapFlows()) {
            const bool Included=L->SelectionKind==TEXT("site")?L->Selected==F.Site:
                L->SelectionKind==TEXT("cell")?L->Cell==F.Origin:
                L->SelectionKind==TEXT("region")?L->Region==F.Region:true;
            if(Included){Values[Destinations?SiteRegions.FindChecked(F.Site):F.Region]+=F.Amount;Total+=F.Amount;}
        }
        FSlateRoundedBoxBrush Brush(FLinearColor::White,2.f);float Width=G.GetLocalSize().X;
        if(Total<1.e-7){Label(O,Layer+1,G,TEXT("所选时段无已分配来流"),{4,12},10,Muted);return Layer+2;}
        for(int R=0;R<3;R++){
            auto Text=[&](FString T,FVector2D P,FLinearColor C){FSlateDrawElement::MakeText(O,Layer+1,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),T,Font(9),ESlateDrawEffect::None,C);};
            Text(FString::Printf(TEXT("大区 %02d"),R+1),{0,R*27.f},Region(R));Text(Num(Values[R],2)+TEXT(" 次"),{Width-58,R*27.f},Ink);
            FVector2D P(66,R*27.f+6),S(Width-135,5);FSlateDrawElement::MakeBox(O,Layer,G.ToPaintGeometry(S,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,C(0x2D4351));
            S.X*=Values[R]/FMath::Max(.001f,Total);FSlateDrawElement::MakeBox(O,Layer,G.ToPaintGeometry(S,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,Region(R));
        }return Layer+2;
    }
private:TWeakObjectPtr<UWorld>World;
};

class SMetricGrid : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SMetricGrid){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;}
    virtual FVector2D ComputeDesiredSize(float)const override{return {280,162};}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override{
        auto*L=Find(World.Get());if(!L||!L->Result)return Layer;
        FString Names[4]={TEXT("到站量 · 次"),TEXT("完成量 · 次"),TEXT("当前等待 · 次"),TEXT("等效占枪")};float Values[4]={};
        const bool Energy=L->DetailTab==TEXT("energy"),Origins=L->SelectionKind==TEXT("region")||L->SelectionKind==TEXT("cell");
        if(Energy){Names[0]=TEXT("充电负荷 · kW");Names[1]=TEXT("网购功率 · kW");Names[2]=TEXT("光伏出力 · kW");Names[3]=TEXT("储能电量 · kWh");}
        const TCHAR* Fields[]={Energy?TEXT("ev"):TEXT("arrivals"),Energy?TEXT("grid"):TEXT("completed"),Energy?TEXT("pv"):TEXT("waiting"),Energy?TEXT("soc"):TEXT("public_occupied")};
        for(const auto&S:L->Result->GetObjectField(TEXT("sites"))->Values)if(L->SelectionKind!=TEXT("site")||S.Key==L->Selected)
            for(int I=0;I<4;I++)Values[I]+=!Energy&&I<2?L->WindowSum(S.Key,Fields[I]):L->Sample(S.Key,Fields[I]);
        if(Origins&&!Energy){for(float&V:Values)V=0;Names[0]=TEXT("发生需求 · 次");Names[1]=TEXT("最终服务 · 次");Names[2]=TEXT("未服务 · 次");Names[3]=TEXT("请求服务率 · %");
            int N=L->HeatDaily?48:2,Start=(int)(L->Minute/(N*30))*N;
            for(const auto&Z:L->Scene->GetArrayField(TEXT("zones"))){auto A=Z->AsObject();int Id=A->GetIntegerField(TEXT("id"));
                if(L->SelectionKind==TEXT("cell")?Id!=L->Cell:A->GetIntegerField(TEXT("region"))!=L->Region)continue;
                auto D=L->Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(Id));
                for(int I=Start;I<Start+N;I++){Values[0]+=At(D->GetArrayField(TEXT("arrivals")),I);Values[1]+=At(D->GetArrayField(TEXT("served_requests")),I);Values[2]+=At(D->GetArrayField(TEXT("unserved_requests")),I);}
            }Values[3]=Values[0]>1.e-7?Values[1]/Values[0]*100:0;
        }
        float W=(G.GetLocalSize().X-8)/2;
        for(int I=0;I<4;I++){FVector2D P((I%2)*(W+8),(I/2)*82);Surface(O,Layer,G,P,{W,74},C(0x142438),C(0x293F54),7);
            Label(O,Layer+1,G,Names[I],P+FVector2D(11,9),9,Muted);
            Label(O,Layer+1,G,Origins&&!Energy&&I==3&&Values[0]<1.e-7?TEXT("—"):Num(Values[I],Energy?1:2),P+FVector2D(11,28),23,I==0?Mint:Ink);
        }return Layer+2;
    }
private:TWeakObjectPtr<UWorld> World;
};

class SEnergyFlow : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SEnergyFlow){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;}
    virtual FVector2D ComputeDesiredSize(float)const override{return {280,146};}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override{
        auto*L=Find(World.Get());if(!L||!L->Result)return Layer;
        auto Value=[&](const FString&F){float V=0;for(const auto&S:L->Result->GetObjectField(TEXT("sites"))->Values)if(L->SelectionKind!=TEXT("site")||S.Key==L->Selected)V+=L->Sample(S.Key,F);return V;};
        const float W=G.GetLocalSize().X,BW=(W-36)/2;FVector2D Nodes[]={{0,0},{W-BW,0},{0,88},{W-BW,88}};
        const FString Titles[]={TEXT("电网输入"),TEXT("光伏出力"),TEXT("储能充 / 放"),TEXT("充电负荷")};
        const float Grid=Value(TEXT("grid")),PV=Value(TEXT("pv")),Charge=Value(TEXT("charge")),Discharge=Value(TEXT("discharge")),EV=Value(TEXT("ev"));
        FString Val[]={Num(Grid)+TEXT(" kW"),Num(PV)+TEXT(" kW"),Num(Charge)+TEXT(" / ")+Num(Discharge),Num(EV)+TEXT(" kW")};
        auto Link=[&](FVector2D A,FVector2D B,float Power,FLinearColor Col){Stroke(O,Layer,G,{A,B},Col.CopyWithNewOpacity(Power>.01?.55:.12),1.5);if(Power>.01){float T=FMath::Fmod(L->FlowAnimationTime()*.24f,1.f);FVector2D P=FMath::Lerp(A,B,T);Surface(O,Layer+1,G,P-FVector2D(2.5,2.5),{5,5},Col,Col,3);}};
        const FVector2D Junction(W/2,69);
        Link(Nodes[0]+FVector2D(BW/2,50),Junction,Grid,Gold);
        Link(Nodes[1]+FVector2D(BW/2,50),Junction,PV,Mint);
        Link(Junction,Nodes[3]+FVector2D(BW/2,0),EV,Mint);
        const FVector2D ESS=Nodes[2]+FVector2D(BW/2,0);
        Link(Charge>Discharge?Junction:ESS,Charge>Discharge?ESS:Junction,FMath::Abs(Charge-Discharge),C(0xB39DDE));
        Surface(O,Layer+1,G,Junction-FVector2D(3,3),{6,6},Ink,Ink,3);
        for(int I=0;I<4;I++){Surface(O,Layer+2,G,Nodes[I],{BW,50},C(0x132337),C(0x34516A),6);Label(O,Layer+3,G,Titles[I],Nodes[I]+FVector2D(8,4),8,Muted);Label(O,Layer+3,G,Val[I],Nodes[I]+FVector2D(8,24),10,I==0?Gold:Ink);}
        return Layer+4;
    }
private:TWeakObjectPtr<UWorld> World;
};

class SExhibit : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SExhibit){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A) {
        World=A._World;
        SetCanTick(true);
        Panel=FSlateRoundedBoxBrush(C(0x12212E),12.f,C(0x344957),1.f);
        Normal=FSlateRoundedBoxBrush(C(0x1B2D3C),7.f,C(0x344957),1.f);
        Hover=FSlateRoundedBoxBrush(C(0x304B5B),7.f,C(0x78929F),1.f);
        Press=FSlateRoundedBoxBrush(C(0x205248),7.f,Mint,1.f);
        Style.SetNormal(Normal).SetHovered(Hover).SetPressed(Press).SetDisabled(Normal)
            .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,1,0,-1));
        FSlateBrush Rail=FSlateRoundedBoxBrush(FLinearColor::White,2.f);Rail.ImageSize=FVector2D(1,4);
        FSlateBrush Handle=FSlateRoundedBoxBrush(FLinearColor::White,7.f);Handle.ImageSize=FVector2D(14,14);
        SliderStyle.SetNormalBarImage(Rail).SetHoveredBarImage(Rail).SetDisabledBarImage(Rail)
            .SetNormalThumbImage(Handle).SetHoveredThumbImage(Handle).SetDisabledThumbImage(Handle).SetBarThickness(4);
        auto Content=SNew(SConstraintCanvas);
        Content->AddSlot().Anchors(FAnchors(0,0,1,1)).Alignment(FVector2D(0,0)).Offset(FMargin(0))[SNew(SMapLayer).World(World.Get())];
        Root=Content;
        Header=FSlateRoundedBoxBrush(C(0x0B1422),0.f);
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(0,0,0,80))[SNew(SBorder).BorderImage(&Header).Padding(FMargin(22,8))[MakeHeader()]];
        Root->AddSlot().Anchors(FAnchors(0,0,0,1)).Alignment(FVector2D(0,0)).Offset(FMargin(18,96,252,150))[MakeLeft()];
        Root->AddSlot().Anchors(FAnchors(1,0,1,1)).Alignment(FVector2D(1,0)).Offset(FMargin(-18,96,322,150))[Card(SNew(SScrollBox)+SScrollBox::Slot()[MakeRight()],FMargin(16,12))];
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(288,96,358,42))[MakeToolbar()];
        Root->AddSlot().Anchors(FAnchors(0,1,1,1)).Alignment(FVector2D(0,1)).Offset(FMargin(18,-12,18,122))[MakeTimeline()];
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(288,148,358,74))[MakeLegend()];
        auto Experiment=MakeExperiment();
        Experiment->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->ExperimentOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(0,1,1,1)).Alignment(FVector2D(0,1)).Offset(FMargin(288,-158,358,152))[Experiment];
        ChildSlot[SNew(SDPIScaler).DPIScale_Lambda([this]{return LayoutScale;})[Content]];
    }
    virtual void Tick(const FGeometry&G,double Time,float Dt) override {
        SCompoundWidget::Tick(G,Time,Dt);
        // G is already in OS-DPI-corrected Slate units. Fit both axes, including 16:10/ultrawide.
        const FVector2D Available=G.GetLocalSize();
        if(Available.X>0&&Available.Y>0)LayoutScale=FMath::Max(.1f,FMath::Min(Available.X/1920.f,Available.Y/1000.f));
    }
private:
    TWeakObjectPtr<UWorld>World;TSharedPtr<SConstraintCanvas>Root;
    float LayoutScale=1.f;
    FSlateBrush Panel,Header,Normal,Hover,Press;FButtonStyle Style;FSliderStyle SliderStyle;
    ALabWorld* Lab()const{return Find(World.Get());}
    void Add(float X,float Y,float W,float H,TSharedRef<SWidget> Widget){Root->AddSlot().Alignment(FVector2D(0,0)).Offset(FMargin(X,Y,W,H))[Widget];}
    TSharedRef<STextBlock> Text(TFunction<FString()>Fn,float Size=12,FLinearColor Col=Ink){return SNew(STextBlock).Text_Lambda([Fn]{return Txt(Fn());}).Font(Font(Size)).ColorAndOpacity(Col).OverflowPolicy(ETextOverflowPolicy::Ellipsis);}
    TSharedRef<STextBlock> Text(const FString&T,float Size=12,FLinearColor Col=Ink){return Text([T]{return T;},Size,Col);}
    TSharedRef<SWidget> Card(TSharedRef<SWidget>W,FMargin Pad=FMargin(18)){return SNew(SInstrumentPanel).Padding(Pad)[W];}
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
        auto Control=SNew(SHoloButton).Caption_Lambda([Fn]{return Txt(Fn());}).Selected_Lambda([this,K]{return Active(K);}).Size(Size)
            .ToolTipText(Txt(K==TEXT("grid")?TEXT("情景电气连接，虚线不代表实际电缆走向"):K==TEXT("traffic")?TEXT("当前小时或当日出发请求；线宽平方根映射，箭头仅表示流向"):TEXT("")))
            .IsEnabled_Lambda([this,K]{auto*L=Lab();if(!L)return false;if(K==TEXT("cancel"))return L->Busy;
                if(K==TEXT("close"))return !L->Busy&&L->SelectionKind==TEXT("site");
                return !L->Busy||K==TEXT("fullscreen")||K==TEXT("grid")||K==TEXT("traffic")||K==TEXT("boundaries")||K==TEXT("experiment")||K.StartsWith(TEXT("site:"))||K==TEXT("overview");})
            .OnClicked_Lambda([this,K]{if(auto*L=Lab())L->Action(K);return FReply::Handled();});
        return SNew(SBox).HeightOverride(Height)[Control];
    }
    TSharedRef<SWidget> Button(const FString&K,const FString&T,float H=36,float Size=12){return Button(K,[T]{return T;},H,Size);}
    void Heading(TSharedRef<SVerticalBox> V,const FString&T){V->AddSlot().AutoHeight().Padding(0,5,0,10)[Text(T,11,Muted)];}
    TSharedRef<SWidget> Row(const FString&Label,TFunction<FString()>Value,FLinearColor Col=Ink) {
        return SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1)[Text(Label,11,Muted)]+SHorizontalBox::Slot().AutoWidth()[Text(MoveTemp(Value),12,Col)];
    }
    TSharedRef<SWidget> MakeHeader() {
        auto H=SNew(SHorizontalBox);
        H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,28,0)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Text(TEXT("HARBIN / 充电网络实验室"),21,Ink)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[Text(TEXT("城市运行控制台   ·   真实地理 / 情景运行"),9,Muted)]];
        const TCHAR*Names[]={TEXT("全区 · 周请求服务率"),TEXT("全区 · 周电量服务率"),TEXT("全区 · 当前等待"),TEXT("全区 · 网购功率")};
        for(int I=0;I<4;I++){auto V=SNew(SVerticalBox);V->AddSlot().AutoHeight()[Text(Names[I],9,Muted)];
            V->AddSlot().AutoHeight().Padding(0,3,0,0)[Text([this,I]{auto*L=Lab();if(!L||!L->Result)return FString(TEXT("—"));
                if(I<2)return Num(L->Result->GetObjectField(TEXT("summary"))->GetNumberField(I==0?TEXT("request_service_rate"):TEXT("energy_service_rate"))*100,2)+TEXT(" %");
                return Num(Total(I==2?TEXT("waiting"):TEXT("grid")),I==2?2:1)+(I==2?TEXT(" 次"):TEXT(" kW"));},19,I<2?Mint:Ink)];
            H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(22,0)[SNew(SBox).WidthOverride(150)[V]];
        }
        H->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(18,0,0,0)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Text(TEXT("LUMINOUS  /  交互增强版"),9,Mint)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[Text([this]{auto*L=Lab();return L?L->Status:TEXT("准备场景");},9,Muted)]];
        return H;
    }
    TSharedRef<SWidget> MakeLeft() {
        auto V=SNew(SVerticalBox);Heading(V,TEXT("空间导航  /  SPATIAL VIEW"));
        V->AddSlot().AutoHeight().Padding(0,0,0,10)[Button(TEXT("overview"),TEXT("全片区总览   ↗"),40,13)];
        for(int R=0;R<3;R++)V->AddSlot().AutoHeight().Padding(0,0,0,6)[Button(FString::Printf(TEXT("region:%d"),R),FString::Printf(TEXT("功能大区  %02d"),R+1),36)];
        Heading(V,TEXT("交通小区  /  点击聚焦"));auto Scroll=SNew(SScrollBox);auto Cells=SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(7,7));
        for(int I=0;I<12;I++) {
            auto B=Button(FString::Printf(TEXT("cell:%d"),I),FString::Printf(TEXT("小区 %02d"),I),32,11);
            // Query model state at the wrapper: a collapsed parent's child is
            // not guaranteed to refresh its cached Slate visibility attribute.
            Cells->AddSlot()[SNew(SBox).WidthOverride(99).Visibility_Lambda([this,I]{auto*L=Lab();if(!L||!L->Scene||L->Region<0)return EVisibility::Visible;
                for(const auto&Z:L->Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("id"))==I)return Z->AsObject()->GetIntegerField(TEXT("region"))==L->Region?EVisibility::Visible:EVisibility::Collapsed;return EVisibility::Collapsed;})[B]];
        }
        Scroll->AddSlot()[Cells];
        V->AddSlot().FillHeight(1)[Scroll];Heading(V,TEXT("充电站  /  点击定位"));
        for(int RowIndex=0;RowIndex<3;RowIndex++) {
            auto H=SNew(SHorizontalBox);
            for(int Col=0;Col<2;Col++){FString Id=FString::Printf(TEXT("s%d"),RowIndex*2+Col);
                H->AddSlot().FillWidth(1).Padding(Col?3:0,0,Col?0:3,0)[Button(TEXT("site:")+Id,[this,Id]{auto*L=Lab();return Id.ToUpper()+TEXT(" ")+(L?L->SiteState(Id):TEXT("加载"));},36,9)];}
            V->AddSlot().AutoHeight().Padding(0,0,0,6)[H];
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
        const TCHAR*Keys[]={TEXT("traffic"),TEXT("grid"),TEXT("boundaries"),TEXT("experiment"),TEXT("tour"),TEXT("fullscreen")};
        const TCHAR*Names[]={TEXT("车流"),TEXT("电网"),TEXT("分区"),TEXT("交互实验"),TEXT("自动讲解"),TEXT("全屏 F11")};
        for(int I=0;I<6;I++)H->AddSlot().AutoWidth().Padding(7,0,0,0)[Button(Keys[I],Names[I],40)];
        return H;
    }
    FString ContextTitle()const {auto*L=Lab();if(!L)return TEXT("运行状态");if(L->SelectionKind==TEXT("bus"))return TEXT("H01 电动公交");if(L->SelectionKind==TEXT("site"))return L->Selected.ToUpper()+TEXT("  充电站");if(L->Cell>=0)return FString::Printf(TEXT("小区 %02d  需求与去向"),L->Cell);if(L->Region>=0)return FString::Printf(TEXT("大区 %02d  服务分担"),L->Region+1);return TEXT("全片区  运行总览");}
    float Total(const FString&Field)const {auto*L=Lab();if(!L||!L->Result)return 0;float V=0;for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values)V+=L->Sample(P.Key,Field);return V;}
    bool ShowConstruction()const{auto*L=Lab();return L&&(L->DetailTab==TEXT("build")||(L->SelectionKind==TEXT("site")&&!L->SiteOperational(L->Selected)));}
    bool ShowOperation()const{auto*L=Lab();return L&&L->SelectionKind!=TEXT("bus")&&!ShowConstruction();}
    TSharedRef<SWidget> MakeRight() {
        auto V=SNew(SVerticalBox);
        Heading(V,TEXT("对象详情  /  INSPECTOR"));
        V->AddSlot().AutoHeight().Padding(0,0,0,6)[Text([this]{return ContextTitle();},19)];
        V->AddSlot().AutoHeight().Padding(0,0,0,14)[Text([this]{auto*L=Lab();if(!L)return FString();return L->SelectionKind==TEXT("site")?L->SiteState(L->Selected)+TEXT("  /  ")+L->WindowLabel():L->SelectionKind==TEXT("bus")?L->BusState:L->DetailTab==TEXT("energy")?FString(TEXT("能源统计范围：全片区")):L->WindowLabel()+TEXT("  /  需求发生地统计");},10,Mint)];
        auto Tabs=SNew(SHorizontalBox);const TCHAR* Keys[]={TEXT("flow"),TEXT("energy"),TEXT("build")};const TCHAR* Labels[]={TEXT("车流"),TEXT("能源"),TEXT("建设")};
        for(int I=0;I<3;I++)Tabs->AddSlot().FillWidth(1).Padding(0,0,5,0)[Button(FString(TEXT("detail:"))+Keys[I],Labels[I],32,11)];
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Tabs];
        auto Metrics=SNew(SBox).HeightOverride(162)[SNew(SMetricGrid).World(World.Get())];
        Metrics->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Metrics];
        auto Info=Text([this]{auto*L=Lab();if(!L)return FString();if(L->SelectionKind==TEXT("site")&&ShowConstruction())return (L->SiteOperational(L->Selected)?TEXT("逐年投运设备与接电能力\n\n"):TEXT("尚未投运 · 不显示零值运行图\n\n"))+L->ConstructionSummary(L->Selected);return ContextInfo();},11,Ink);Info->SetAutoWrapText(true);
        Info->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowConstruction()||Lab()&&Lab()->SelectionKind==TEXT("bus")?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight().Padding(0,8,0,10)[Info];
        auto Diagram=SNew(SBox).HeightOverride(146)[SNew(SEnergyFlow).World(World.Get())];
        Diagram->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,8,0,0)[Diagram];
        auto ChartTitle=Text([this]{auto*L=Lab();if(!L)return FString();const bool Origin=L->SelectionKind==TEXT("region")||L->SelectionKind==TEXT("cell");
            return L->DetailTab==TEXT("energy")?(L->SelectionKind==TEXT("site")?FString(TEXT("本站 · 当日功率")):FString(TEXT("全片区 · 当日功率"))):Origin?FString(TEXT("需求与最终服务 · 按发生时段")):FString(TEXT("到站与完成 · 当日运行"));},10,Muted);
        ChartTitle->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight().Padding(0,12,0,8)[ChartTitle];
        auto Chart=Card(SNew(SBox).HeightOverride(188)[SNew(SDayChart).World(World.Get())],FMargin(8));
        Chart->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight()[Chart];
        auto Sources=SNew(SVerticalBox);
        Sources->AddSlot().AutoHeight().Padding(0,14,0,9)[Text([this]{auto*L=Lab();return L&&(L->SelectionKind==TEXT("region")||L->SelectionKind==TEXT("cell"))?TEXT("服务去向 · 流入哪些大区"):TEXT("来流构成 · 来自哪些大区");},10,Muted)];
        Sources->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(82)[SNew(SOriginBars).World(World.Get())]];
        Sources->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()&&Lab()->DetailTab==TEXT("flow")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Sources];
        auto Feeders=SNew(SVerticalBox);Heading(Feeders,TEXT("情景馈线 · 含背景负荷"));
        for(int F=0;F<3;F++){FString Id=FString::Printf(TEXT("f%d"),F);Feeders->AddSlot().AutoHeight().Padding(0,0,0,6)[Row(Id.ToUpper(),[this,Id]{auto*L=Lab();return L?Num(L->FeederLoad(Id))+TEXT(" / ")+Num(L->FeederCapacity(Id),0)+TEXT(" kW"):TEXT("—");},Gold)];}
        Feeders->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Feeders];
        auto BusPanel=SNew(SVerticalBox);BusPanel->AddSlot().AutoHeight()[Text([this]{auto*L=Lab();return L&&L->Result?(L->Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible"))?TEXT("班次与补电条件通过"):TEXT("公交班次存在冲突")):TEXT("");},11,Mint)];
        auto BusText=Text([this]{return BusInfo();},11,Muted);BusText->SetAutoWrapText(true);BusPanel->AddSlot().AutoHeight().Padding(0,8,0,0)[BusText];
        BusPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->Result&&(L->SelectionKind==TEXT("bus")||!L->Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible")))?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,12,0,0)[BusPanel];
        auto Note=Text(TEXT("运行参数为情景设定 · 公共需求为聚合车流"),8,Muted);V->AddSlot().AutoHeight().Padding(0,16,0,0)[Note];
        return V;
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
        auto Ticks=SNew(SHorizontalBox);for(int I=0;I<=4;I++)Ticks->AddSlot().FillWidth(I==0||I==4?.5f:1.f).HAlign(I==0?HAlign_Left:I==4?HAlign_Right:HAlign_Center)[Text(FString::Printf(TEXT("%02d:00"),I*6),9,Muted)];
        V->AddSlot().AutoHeight().Padding(0,3,0,0)[Ticks];
        auto Footer=SNew(SHorizontalBox);
        Footer->AddSlot().FillWidth(1)[Text([this]{auto*L=Lab();return TEXT("地图统计：")+(L?L->WindowLabel():FString())+TEXT(" · 箭头表示聚合车流 · 未服务需求按最终结果统计");},8,Muted)];
        Footer->AddSlot().AutoWidth()[Text(TEXT("左键拖动 / 右键旋转 / 滚轮缩放  ·  © OpenStreetMap contributors / ODbL"),8,Muted)];
        V->AddSlot().AutoHeight().Padding(0,3,0,0)[Footer];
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
