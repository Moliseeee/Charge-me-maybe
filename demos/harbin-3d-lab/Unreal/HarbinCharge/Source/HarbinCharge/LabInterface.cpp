#include "LabInterface.h"
#include "LabWorld.h"
#include "LabEvent.h"
#include "LabStationInterior.h"
#include "LabGlassRenderer.h"
#include "LabLocalization.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Input/Events.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBackgroundBlur.h"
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
#include "Widgets/Input/SEditableTextBox.h"

namespace LabUI {
FLinearColor C(uint32 H) {return FLinearColor::FromSRGBColor(FColor((H>>16)&255,(H>>8)&255,H&255));}
const FLinearColor Ink=C(0xE4E7E6),Muted=C(0xAFBAC5),Mint=C(0xB8CDCC),Gold=C(0xCDB28A);
FLinearColor Region(int R){const uint32 Colors[]={0x74A6B8,0x829ED0,0xAD9FC8};return C(Colors[FMath::Clamp(R,0,2)]);}
// A readable 720p canvas. Higher resolutions scale the same hierarchy up.
constexpr float HeaderHeight=76.f,PanelTop=90.f,NavigationWidth=0.f,NavigationHeight=0.f,DirectoryWidth=232.f,DetailsWidth=264.f;
constexpr float MapLeft=268.f,MapRight=296.f,MapTop=132.f,SidebarBottom=138.f,InspectorHeight=10000.f;
constexpr float PlayerWidth=1244.f,PlayerHeight=108.f,PlayerBottom=18.f,ReplayWidth=280.f,ReplayHeight=228.f;
struct FInterfaceState {
    FString Module=TEXT("scene");
    bool DirectoryOpen=true,InspectorVisible=true,LayersOpen=false,CameraOpen=false,PlansOpen=false,YearsOpen=false,ReplayOpen=false;
    TArray<TSharedPtr<FJsonValue>> Controls;
};
TSharedPtr<FInterfaceState> InterfaceState;
TSet<FString> PaintedTexts;
FString PaintString(const FString& Text){FString Result=LabTranslate(Text);PaintedTexts.Add(Result);return Result;}
FSlateFontInfo Font(float Size,bool Medium=false) {
    static TSharedPtr<FCompositeFont> Face;
    if(!Face) {
        Face=MakeShared<FCompositeFont>();
        for(const FString Weight:{FString(TEXT("Regular")),FString(TEXT("Medium"))}){
            FTypefaceEntry Entry;Entry.Name=FName(*Weight);
            Entry.Font=FFontData(FPaths::ProjectContentDir()/(TEXT("Fonts/MiSans-")+Weight+TEXT(".ttf")),EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
            Face->DefaultTypeface.Fonts.Add(Entry);
        }
    }
    FSlateFontInfo Info(Face,Size,Medium||Size>=15?TEXT("Medium"):TEXT("Regular"));
    Info.LetterSpacing=Size>=18?-8:0;return Info;
}
ALabWorld* Find(UWorld* W){if(W)for(TActorIterator<ALabWorld>I(W);I;++I)return *I;return nullptr;}
FSlateRect MapArea(const ALabWorld* L,const FVector2D& Size){return FSlateRect(MapLeft,MapTop,Size.X-MapRight,Size.Y-SidebarBottom);}
FSlateRect DirectoryRect(const FVector2D& Size){return FSlateRect(18,PanelTop,18+DirectoryWidth,Size.Y-SidebarBottom);}
FSlateRect InspectorRect(const FVector2D& Size){return FSlateRect(Size.X-18-DetailsWidth,PanelTop,Size.X-18,Size.Y-SidebarBottom);}
FSlateRect PlayerRect(const FVector2D& Size){return FSlateRect(18,Size.Y-PlayerBottom-PlayerHeight,Size.X-18,Size.Y-PlayerBottom);}
FSlateRect ReplayRect(const FVector2D& Size){return FSlateRect(0,0,0,0);}
FSlateRect CopyrightRect(const FVector2D& Size){return FSlateRect(Size.X-306,Size.Y-19,Size.X-20,Size.Y-5);}
const FString CopyrightText=TEXT("© OpenStreetMap contributors / ODbL");
TArray<FSlateRect> FloatingOcclusions(const ALabWorld* L,const FVector2D& Size){
    TArray<FSlateRect> R;R.Add(PlayerRect(Size));R.Add(CopyrightRect(Size));
    R.Add(FSlateRect(MapLeft,PanelTop,Size.X-MapRight,MapTop-8));
    if(L&&L->ExperimentOpen&&!L->StationInterior)R.Add(FSlateRect(MapLeft,Size.Y-SidebarBottom-148,Size.X-MapRight,Size.Y-SidebarBottom-8));
    if(InterfaceState&&InterfaceState->LayersOpen)R.Add(FSlateRect(Size.X-330,84,Size.X-20,500));
    if(InterfaceState&&InterfaceState->CameraOpen)R.Add(FSlateRect(Size.X-238,84,Size.X-20,298));
    if(InterfaceState&&InterfaceState->PlansOpen)R.Add(FSlateRect(Size.X-286,84,Size.X-106,220));
    if(InterfaceState&&InterfaceState->YearsOpen)R.Add(FSlateRect(Size.X-(L&&L->Moscow?238:118),84,Size.X-20,220));
    return R;
}
bool IsFloatingCovered(const ALabWorld* L,const FVector2D& Size,FVector2D P){for(const auto& R:FloatingOcclusions(L,Size))if(R.ContainsPoint(P))return true;return false;}
FString Clock(float M){return FString::Printf(TEXT("%02d:%02d"),(int)M%1440/60,(int)M%60);}
FVector Vec(const TSharedPtr<FJsonValue>& V,float Z=0){const auto&A=V->AsArray();return FVector(A[0]->AsNumber()*100,-A[1]->AsNumber()*100,Z);}
FString Num(float V,int Digits=1){return FString::Printf(TEXT("%.*f"),Digits,V);}
FText Txt(const FString& T){return FText::FromString(LabTranslate(T));}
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
    FSlateDrawElement::MakeText(Out,Layer,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),PaintString(T),Font(Size),ESlateDrawEffect::None,Col);
}
// A vector charger pictogram: cabinet, lightning bolt and tethered connector.
// No font glyphs or numbered badges; it stays crisp at every viewport DPI.
void ChargingIcon(FSlateWindowElementList& Out,int Layer,const FGeometry&G,FVector2D P,FLinearColor Status,bool Selected,bool Hovered){
    const FLinearColor Edge=Selected?Mint:Hovered?Ink:C(0x7C929A).CopyWithNewOpacity(.65f);
    Surface(Out,Layer,G,P+FVector2D(0,2),{28,32},FLinearColor(0,0,0,.24f),FLinearColor::Transparent,10,0);
    Surface(Out,Layer+1,G,P,{28,32},C(Selected?0x334C50:Hovered?0x304049:0x1B2932),Edge,10,Selected?1.4f:.7f);
    Surface(Out,Layer+2,G,P+FVector2D(7,6),{11,19},FLinearColor::Transparent,Ink.CopyWithNewOpacity(.92f),2,1.25f);
    Stroke(Out,Layer+3,G,{P+FVector2D(14,10),P+FVector2D(10,16),P+FVector2D(14,16),P+FVector2D(11,21)},Status,1.6f);
    Stroke(Out,Layer+3,G,{P+FVector2D(18,11),P+FVector2D(22,14),P+FVector2D(22,23),P+FVector2D(19,23)},Ink.CopyWithNewOpacity(.8f),1.1f);
    Stroke(Out,Layer+3,G,{P+FVector2D(6,26),P+FVector2D(19,26)},Ink.CopyWithNewOpacity(.85f),1.25f);
    Surface(Out,Layer+4,G,P+FVector2D(22,2),{5,5},Status,C(0x162129),3,1);
}
bool PaintHoverTooltip(FSlateWindowElementList& Out,int Layer,const FGeometry&G,const FString& Caption,const FSlateRect& Target,const FSlateRect& Area,const TArray<FSlateRect>& Avoid,FSlateRect& Result){
    const FString Localized=LabTranslate(Caption);
    const FVector2D Measured=FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Localized,Font(10));
    const FVector2D Size(FMath::Clamp(20.f+(float)Measured.X,72.f,Area.GetSize().X-12),28.f),Center((Target.Left+Target.Right)*.5f,(Target.Top+Target.Bottom)*.5f);FVector2D Position;float Best=MAX_flt;
    auto Try=[&](FVector2D P){P.X=FMath::Clamp(P.X,Area.Left+4,Area.Right-Size.X-4);P.Y=FMath::Clamp(P.Y,Area.Top+4,Area.Bottom-Size.Y-4);
        const FSlateRect R(P.X-3,P.Y-3,P.X+Size.X+3,P.Y+Size.Y+3);for(const auto& Other:Avoid)if(FSlateRect::DoRectanglesIntersect(R,Other))return;
        const float Score=FVector2D::DistSquared(P+Size*.5f,Center);if(Score<Best){Best=Score;Position=P;}};
    Try(FVector2D(Center.X-Size.X*.5f,Target.Top-Size.Y-7));Try(FVector2D(Center.X-Size.X*.5f,Target.Bottom+7));
    Try(FVector2D(Target.Left-Size.X-7,Center.Y-Size.Y*.5f));Try(FVector2D(Target.Right+7,Center.Y-Size.Y*.5f));
    for(int Ring=1;Ring<5;Ring++)for(int X=-Ring;X<=Ring;X++)for(int Y=-Ring;Y<=Ring;Y++)if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))==Ring)Try(Center+FVector2D(-Size.X*.5f+X*(Size.X+8),-Size.Y*.5f+Y*34));
    if(Best==MAX_flt)for(float X=Area.Left+4;X+Size.X<Area.Right-4;X+=Size.X+8)for(float Y=Area.Top+4;Y+Size.Y<Area.Bottom-4;Y+=34)Try(FVector2D(X,Y));
    if(Best==MAX_flt){Result=FSlateRect(0,0,0,0);return false;}
    Result=FSlateRect(Position.X,Position.Y,Position.X+Size.X,Position.Y+Size.Y);
    Surface(Out,Layer,G,Position+FVector2D(0,2),Size,C(0x000000).CopyWithNewOpacity(.2f),FLinearColor::Transparent,5,0);
    Surface(Out,Layer+1,G,Position,Size,C(0x303837),C(0x626F6D).CopyWithNewOpacity(.8f),5,.65f);Label(Out,Layer+2,G,Caption,Position+FVector2D(8,5),10,Ink);return true;
}

// Blur the scene first, then paint the tint and highlights above it. Painting
// an opaque button before SBackgroundBlur would only blur its own flat fill.
bool OpaqueUI(){static const bool Value=FParse::Param(FCommandLine::Get(),TEXT("LabOpaqueUI"));return Value;}
bool LegacyGlass(){static const bool Value=FParse::Param(FCommandLine::Get(),TEXT("LabLegacyGlass"));return Value;}
class SGlassTint : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SGlassTint):_Radius(7.f){} SLATE_ATTRIBUTE(FLinearColor,Fill) SLATE_ATTRIBUTE(FLinearColor,Edge) SLATE_ARGUMENT(float,Radius) SLATE_END_ARGS()
    void Construct(const FArguments&A){Fill=A._Fill;Edge=A._Edge;Radius=A._Radius;SetVisibility(EVisibility::HitTestInvisible);}
    virtual FVector2D ComputeDesiredSize(float)const override{return FVector2D::ZeroVector;}
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool E)const override{
        const auto S=G.GetLocalSize();Surface(O,L,G,{0,0},S,Fill.Get(),Edge.Get(),Radius,.8f);
        if(S.X>Radius*2+4)Stroke(O,L+1,G,{{Radius+2,1.f},{S.X-Radius-2,1.f}},FLinearColor(1,1,1,E?.12f:.035f),.7f);
        return L+1;
    }
private:TAttribute<FLinearColor> Fill,Edge;float Radius=7.f;
};

class SLiquidSurface : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SLiquidSurface):_Panel(false),_Quiet(false){} SLATE_ARGUMENT(bool,Panel) SLATE_ARGUMENT(bool,Quiet) SLATE_ATTRIBUTE(float,Hover) SLATE_ATTRIBUTE(float,Press) SLATE_ATTRIBUTE(bool,Selected) SLATE_ATTRIBUTE(FVector2D,Pointer) SLATE_END_ARGS()
    void Construct(const FArguments&A){Quiet=A._Quiet;Pointer=A._Pointer;Panel=A._Panel;Hover=A._Hover;Press=A._Press;Selected=A._Selected;Drawer=MakeLabGlassDrawer();SetCanTick(true);SetVisibility(EVisibility::HitTestInvisible);}
    virtual FVector2D ComputeDesiredSize(float)const override{return FVector2D::ZeroVector;}
    virtual void Tick(const FGeometry&G,double Time,float Dt)override{SLeafWidget::Tick(G,Time,Dt);Invalidate(EInvalidateWidgetReason::Paint);}
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool E)const override{
        FSlateRect Bounds=G.GetRenderBoundingRect(),Clip=R;
        const auto ActiveClip=O.GetClippingManager().GetActiveClippingState();
        if(ActiveClip.IsSet()&&ActiveClip->ScissorRect.IsSet()){const auto B=ActiveClip->ScissorRect->GetBoundingBox();Clip=FSlateRect(FMath::Max(Clip.Left,B.Left),FMath::Max(Clip.Top,B.Top),FMath::Min(Clip.Right,B.Right),FMath::Min(Clip.Bottom,B.Bottom));}
        if(!FSlateRect::DoRectanglesIntersect(Bounds,Clip))return L;
        const float Opacity=Quiet?FMath::Max(Selected.Get(false)?1.f:0.f,Hover.Get(0)):1.f;if(Opacity<.01f)return L;
        if(OpaqueUI()||!FPlatformMisc::SupportsBackbufferSampling()){
            Surface(O,L,G,{0,0},G.GetLocalSize(),C(0x20272F),C(0x9AA4B0).CopyWithNewOpacity(.25f),Panel?22:15,.7f);return L;
        }
        FLabGlassPaint P;P.Rect=FVector4f(Bounds.Left,Bounds.Top,Bounds.Right,Bounds.Bottom);P.Clip=FVector4f(Clip.Left,Clip.Top,Clip.Right,Clip.Bottom);
        P.Pointer=FVector2f(G.LocalToAbsolute(Pointer.Get(FVector2D::ZeroVector)));P.Scale=G.GetAccumulatedLayoutTransform().GetScale();
        P.Hover=Hover.Get(0);P.Press=Press.Get(0);P.Selected=Selected.Get(false)?1.f:0.f;P.Panel=Panel;P.Opacity=Opacity;P.Refraction=!FParse::Param(FCommandLine::Get(),TEXT("LabNoLensing"));
        UpdateLabGlassDrawer(Drawer.ToSharedRef(),P);FSlateDrawElement::MakeCustom(O,L,Drawer);return L;
    }
private:bool Panel=false,Quiet=false;TAttribute<float> Hover,Press;TAttribute<FVector2D> Pointer;TAttribute<bool> Selected;TSharedPtr<ICustomSlateElement,ESPMode::ThreadSafe> Drawer;
};

class SFlatButton : public SButton {
public:
    SLATE_BEGIN_ARGS(SFlatButton):_Size(12),_Quiet(false),_Row(false){} SLATE_ATTRIBUTE(FText,Caption) SLATE_ATTRIBUTE(bool,Selected)
        SLATE_ARGUMENT(float,Size) SLATE_ARGUMENT(bool,Quiet) SLATE_ARGUMENT(bool,Row) SLATE_EVENT(FOnClicked,OnClicked) SLATE_END_ARGS()
    void Construct(const FArguments&A){
        Selected=A._Selected;Quiet=A._Quiet;SetCanTick(true);
        Blank.SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource()).SetDisabled(FSlateNoResource())
            .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
        Fallback=FSlateRoundedBoxBrush(C(0x29343C),7.f);
        TSharedRef<SWidget> Skin=LegacyGlass()?StaticCastSharedRef<SWidget>(SNew(SOverlay)
            +SOverlay::Slot()[SNew(SBackgroundBlur).Padding(0).bApplyAlphaToBlur(false).BlurStrength(OpaqueUI()?0.f:3.f).BlurRadius(TOptional<int32>(5)).CornerRadius(FVector4(7,7,7,7)).LowQualityFallbackBrush(&Fallback)]
            +SOverlay::Slot()[SNew(SGlassTint).Radius(7).Fill_Lambda([this]{return GlassFill();}).Edge_Lambda([this]{return GlassEdge();})]):
            StaticCastSharedRef<SWidget>(SNew(SLiquidSurface).Quiet(Quiet).Hover_Lambda([this]{return HoverAmount;}).Press_Lambda([this]{return PressAmount;}).Selected(Selected).Pointer_Lambda([this]{return PointerPosition;}));
        SButton::Construct(SButton::FArguments().ButtonStyle(&Blank).IsFocusable(false).ContentPadding(FMargin(0))
            .HAlign(HAlign_Fill).VAlign(VAlign_Fill).OnClicked(A._OnClicked)
            [SNew(SOverlay)
                +SOverlay::Slot()[Skin]
                +SOverlay::Slot().Padding(FMargin(A._Row?10:7,3)).HAlign(A._Row?HAlign_Left:HAlign_Center).VAlign(VAlign_Center)
                    [SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text_Lambda([Caption=A._Caption]{FString T=Caption.Get().ToString();int32 N;if(T.FindChar('\n',N))T=T.Left(N);return FText::FromString(T);}).Font(Font(A._Size,true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                            .ColorAndOpacity_Lambda([this]{return IsEnabled()?Ink:Muted.CopyWithNewOpacity(.45f);})]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)[SNew(STextBlock).Text_Lambda([Caption=A._Caption]{FString T=Caption.Get().ToString();int32 N;return FText::FromString(T.FindChar('\n',N)?T.Mid(N+1):FString());}).Font(Font(9)).ColorAndOpacity(Muted)
                            .Visibility_Lambda([Caption=A._Caption]{return Caption.Get().ToString().Contains(TEXT("\n"))?EVisibility::Visible:EVisibility::Collapsed;}).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]]]);
        // SButton/SBorder initialization can disable ticking. The glass hover
        // interpolation needs it enabled after the base widget is constructed.
        SetCanTick(true);
    }
    float GlassHoverAmount()const{return HoverAmount;}
    virtual FReply OnMouseMove(const FGeometry&G,const FPointerEvent&E)override{PointerPosition=G.AbsoluteToLocal(E.GetScreenSpacePosition());return SButton::OnMouseMove(G,E);}
    virtual void Tick(const FGeometry&G,double Time,float Dt)override{
        SButton::Tick(G,Time,Dt);
        HoverAmount=FMath::FInterpTo(HoverAmount,IsHovered()&&IsEnabled()?1.f:0.f,Dt,13.f);PressAmount=FMath::FInterpTo(PressAmount,IsPressed()&&IsEnabled()?1.f:0.f,Dt,20.f);
        const int32 State=(Selected.Get()?1:0)|(IsHovered()?2:0)|(IsPressed()?4:0)|(IsEnabled()?8:0);
        if(State!=LastVisualState){LastVisualState=State;Invalidate(EInvalidateWidgetReason::Paint);}
    }
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool Enabled)const override{
        if(!Quiet||Selected.Get()||HoverAmount>.01f)Surface(O,L,G,{0,2},G.GetLocalSize(),FLinearColor(0,0,0,.12f),FLinearColor::Transparent,FMath::Min(15.f,G.GetLocalSize().Y*.5f),0.f);
        return SButton::OnPaint(A,G,R,O,L+1,W,Enabled);
    }
private:
    FLinearColor GlassFill()const{
        if(!IsEnabled())return C(0x222B32).CopyWithNewOpacity(OpaqueUI()?1.f:.55f);
        const uint32 Color=IsPressed()?0x233540:IsHovered()?0x526877:Selected.Get()?0x436372:0x293C48;
        return C(Color).CopyWithNewOpacity(OpaqueUI()?1.f:IsPressed()?.82f:IsHovered()?.66f:Selected.Get()?.72f:.48f);
    }
    FLinearColor GlassEdge()const{return C(Selected.Get()?0xA3C6D4:0xBED2DF).CopyWithNewOpacity(!IsEnabled()?.08f:IsHovered()?.48f:Selected.Get()?.48f:.19f);}
    FButtonStyle Blank;FSlateRoundedBoxBrush Fallback=FSlateRoundedBoxBrush(FLinearColor::Black,7.f);TAttribute<bool> Selected;int32 LastVisualState=-1;float HoverAmount=0,PressAmount=0;FVector2D PointerPosition=FVector2D::ZeroVector;bool Quiet=false;
};

class SInstrumentPanel : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SInstrumentPanel):_Padding(16){} SLATE_DEFAULT_SLOT(FArguments,Content) SLATE_ARGUMENT(FMargin,Padding) SLATE_END_ARGS()
    void Construct(const FArguments&A){
        TSharedRef<SWidget> Skin=LegacyGlass()?StaticCastSharedRef<SWidget>(SNew(SOverlay)
            +SOverlay::Slot()[SNew(SBackgroundBlur).Padding(0).bApplyAlphaToBlur(false).BlurStrength(OpaqueUI()?0.f:7.f).BlurRadius(TOptional<int32>(9)).CornerRadius(FVector4(9,9,9,9)).LowQualityFallbackBrush(&Fallback)]
            +SOverlay::Slot()[SNew(SGlassTint).Radius(9).Fill(C(0x17232C).CopyWithNewOpacity(OpaqueUI()?1.f:.78f)).Edge(C(0xB5CDDC).CopyWithNewOpacity(.18f))]):StaticCastSharedRef<SWidget>(SNew(SLiquidSurface).Panel(true));
        ChildSlot[SNew(SOverlay)
            +SOverlay::Slot()[Skin]
            +SOverlay::Slot().Padding(A._Padding)[A._Content.Widget]];
    }
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 L,const FWidgetStyle&W,bool E)const override{
        auto S=G.GetLocalSize();Surface(O,L,G,{0,3},S,C(0x000000).CopyWithNewOpacity(.18f),FLinearColor::Transparent,LegacyGlass()?8.f:22.f,0.f);
        return SCompoundWidget::OnPaint(A,G,R,O,L+1,W,E);
    }
private:FSlateRoundedBoxBrush Fallback=FSlateRoundedBoxBrush(C(0x17232C),9.f);
};

// Projected geometry is converted from viewport pixels to the allocated Slate space.
// Never apply the physical viewport DPI a second time to native Slate controls.
class SMapLayer : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SMapLayer){} SLATE_ARGUMENT(UWorld*,World) SLATE_EVENT(FSimpleDelegate,SelectionAttempt) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;SelectionAttempt=A._SelectionAttempt;SetCanTick(true);}
    bool SiteClickPoint(const FString& Id,FVector2D& Absolute) const {
        const FSlateRect* Rect=Hits.Find(Id);if(!Rect)return false;
        Absolute=GetCachedGeometry().LocalToAbsolute(FVector2D((Rect->Left+Rect->Right)*.5f,(Rect->Top+Rect->Bottom)*.5f));return true;
    }
    bool ObjectClickPoint(const FString& Key,bool Model,FVector2D& Absolute) const {
        if(Model){
            const FVector2D* Point=ModelHits.Find(Key);if(!Point)return false;auto* PC=World->GetFirstPlayerController();int W=0,H=0;PC->GetViewportSize(W,H);const FVector2D Design=GetCachedGeometry().GetLocalSize();
            for(int Ring=0;Ring<4;Ring++)for(int X=-Ring;X<=Ring;X++)for(int Y=-Ring;Y<=Ring;Y++)if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))==Ring){
                const FVector2D Candidate=*Point+FVector2D(X*5,Y*5);bool Covered=false;for(const auto& Hit:Hits)if(Hit.Value.ContainsPoint(Candidate)){Covered=true;break;}if(Covered)continue;
                FHitResult Hit;if(!PC->GetHitResultAtScreenPosition(Candidate*FVector2D(W/Design.X,H/Design.Y),ECC_Visibility,true,Hit)||!Hit.GetComponent()||!Hit.GetComponent()->ComponentTags.Contains(FName(*Key)))continue;
                Absolute=GetCachedGeometry().LocalToAbsolute(Candidate);return true;
            }return false;
        }
        return SiteClickPoint(Key,Absolute);
    }
    bool ObjectLabelRect(const FString& Key,FSlateRect& Rect) const {const auto* Found=Hits.Find(Key);if(!Found)return false;Rect=*Found;return true;}
    virtual FVector2D ComputeDesiredSize(float) const override{return FVector2D(1280,720);}
    virtual void Tick(const FGeometry&G,double Time,float Dt) override {SLeafWidget::Tick(G,Time,Dt);Invalidate(EInvalidateWidgetReason::Paint);}
    virtual FReply OnMouseButtonDown(const FGeometry&G,const FPointerEvent&E) override {
        auto* L=Find(World.Get());if(!L || E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
        FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        if(IsFloatingCovered(L,G.GetLocalSize(),P))return FReply::Handled();
        if(L->ViewDistance()<20000){const auto R=MapArea(L,G.GetLocalSize());if(FSlateRect(R.Left+14,R.Top+16,R.Left+214,R.Top+156).ContainsPoint(P))return FReply::Handled();}
        UE_LOG(LogTemp,Display,TEXT("Harbin map pointer down: local=%s size=%s"),*P.ToString(),*G.GetLocalSize().ToString());
        for(const auto& M:Hits)if(M.Value.ContainsPoint(P)){SelectionAttempt.ExecuteIfBound();if(M.Key.Contains(TEXT(":"))||M.Key==TEXT("bus"))L->Action(M.Key);else L->Action(TEXT("site:")+M.Key);return FReply::Handled();}
        const FVector2D S=G.GetLocalSize();const FSlateRect Area=MapArea(L,S);
        if(Area.ContainsPoint(P)){Dragging=true;MovedDuringDrag=false;LastDrag=P;DragStart=P;DragEvents=0;return FReply::Handled().CaptureMouse(SharedThis(this));}
        return FReply::Unhandled();
    }
    virtual FReply OnMouseMove(const FGeometry&G,const FPointerEvent&E)override{
        auto*L=Find(World.Get());if(!L)return FReply::Unhandled();
        FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());FString NewHover;
        if(!IsFloatingCovered(L,G.GetLocalSize(),P)){
            for(const auto& Hit:Hits)if(Hit.Value.ContainsPoint(P)){NewHover=Hit.Key;break;}
            if(NewHover.IsEmpty())for(const auto& Hover:HoverRegions)if(Hover.Value.ContainsPoint(P)){NewHover=Hover.Key;break;}
            if(NewHover.IsEmpty()&&L->ViewDistance()<20000){int W=0,H=0;auto*PC=World->GetFirstPlayerController();PC->GetViewportSize(W,H);FHitResult Hit;
                const auto S=G.GetLocalSize();if(PC->GetHitResultAtScreenPosition(P*FVector2D(W/S.X,H/S.Y),ECC_Visibility,true,Hit)&&Hit.GetComponent())
                    for(const auto& ComponentTag:Hit.GetComponent()->ComponentTags)if(ModelHits.Contains(ComponentTag.ToString())){NewHover=ComponentTag.ToString();break;}}
        }
        if(NewHover!=HoverKey){HoverKey=NewHover;Invalidate(EInvalidateWidgetReason::Paint);}
        if(!Dragging||!HasMouseCapture())return FReply::Unhandled();
        int W,H;World->GetFirstPlayerController()->GetViewportSize(W,H);
        if(!MovedDuringDrag&&(P-DragStart).SizeSquared()<25.f)return FReply::Handled();
        if(!MovedDuringDrag){MovedDuringDrag=true;LastDrag=DragStart;}
        const FVector2D Size=G.GetLocalSize(),Scale(W/Size.X,H/Size.Y);
        L->DragMap(LastDrag*Scale,P*Scale);LastDrag=P;DragEvents++;return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&G,const FPointerEvent&E)override{
        if(E.GetEffectingButton()==EKeys::LeftMouseButton&&Dragging){
            const FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
            if(auto*L=Find(World.Get())){
                if(MovedDuringDrag||(P-DragStart).SizeSquared()>=25.f){int W,H;World->GetFirstPlayerController()->GetViewportSize(W,H);const FVector2D Size=G.GetLocalSize(),Scale(W/Size.X,H/Size.Y);L->DragMap((MovedDuringDrag?LastDrag:DragStart)*Scale,P*Scale);}
                else {int W,H;World->GetFirstPlayerController()->GetViewportSize(W,H);const FVector2D Size=G.GetLocalSize();L->PickStationDetailAt(P*FVector2D(W/Size.X,H/Size.Y));if(L->PickEvidence.IsValid()&&L->PickEvidence->GetBoolField(TEXT("success")))SelectionAttempt.ExecuteIfBound();}}
            UE_LOG(LogTemp,Display,TEXT("Harbin map drag completed: %d moves; release delta=%s"),DragEvents,*(P-LastDrag).ToString());
            Dragging=false;return FReply::Handled().ReleaseMouseCapture();
        }return FReply::Unhandled();
    }
    virtual void OnMouseCaptureLost(const FCaptureLostEvent&E)override{if(Dragging)UE_LOG(LogTemp,Display,TEXT("Harbin map drag capture lost: %d moves"),DragEvents);Dragging=false;SLeafWidget::OnMouseCaptureLost(E);}
    virtual void OnMouseLeave(const FPointerEvent&E)override{HoverKey.Empty();Invalidate(EInvalidateWidgetReason::Paint);SLeafWidget::OnMouseLeave(E);}
    virtual FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&)const override{return FCursorReply::Cursor(Dragging?EMouseCursor::GrabHandClosed:HoverKey.IsEmpty()?EMouseCursor::GrabHand:EMouseCursor::Hand);}
    int32 PaintCityContext(ALabWorld* L,const FGeometry&G,FSlateWindowElementList&Out,int32 Layer,const FSlateRect& MapRect) const {
        const FVector2D Origin(MapRect.Left+14,MapRect.Top+16),Size(200,140);
        Surface(Out,Layer,G,Origin,Size,C(0x242A2B).CopyWithNewOpacity(.94f),C(0x46504F),6,.65f);
        Label(Out,Layer+1,G,TEXT("片区定位"),Origin+FVector2D(10,7),9,Muted);
        FBox2D Bounds(ForceInit);
        for(const auto& Z:L->Scene->GetArrayField(TEXT("zones")))for(const auto& Q:Z->AsObject()->GetArrayField(TEXT("polygon"))){const FVector P=Vec(Q);Bounds+=FVector2D(P.X,P.Y);}
        const FVector2D Extent=Bounds.GetSize();
        const float Scale=FMath::Min(180.f/FMath::Max(1.,Extent.X),94.f/FMath::Max(1.,Extent.Y));
        const FVector2D Center=Origin+FVector2D(100,70),WorldCenter=Bounds.GetCenter();
        auto Project=[&](FVector P){return Center+FVector2D((P.X-WorldCenter.X)*Scale,-(P.Y-WorldCenter.Y)*Scale);};
        const FSlateRect Clip(Origin.X+10,Origin.Y+26,Origin.X+190,Origin.Y+118);
        Out.PushClip(FSlateClippingZone(FSlateRect(G.LocalToAbsolute(FVector2D(Clip.Left,Clip.Top)),G.LocalToAbsolute(FVector2D(Clip.Right,Clip.Bottom)))));
        for(const auto& Z:L->Scene->GetArrayField(TEXT("zones"))){TArray<FVector2D> P;for(const auto& Q:Z->AsObject()->GetArrayField(TEXT("polygon")))P.Add(Project(Vec(Q)));Stroke(Out,Layer+1,G,P,C(0x3B536B),.8f);}
        int32 MiniRoad=0;for(const auto& R:L->Scene->GetArrayField(TEXT("roads"))){if(L->Moscow&&MiniRoad++%32!=0)continue;TArray<FVector2D> P;for(const auto& Q:R->AsObject()->GetArrayField(TEXT("points")))P.Add(Project(Vec(Q)));Stroke(Out,Layer+2,G,P,C(0x657787).CopyWithNewOpacity(.6f),.7f);}
        for(const auto& S:L->Scene->GetArrayField(TEXT("sites"))){const FString Id=S->AsObject()->GetStringField(TEXT("id"));const FVector2D P=Project(L->SitePosition(Id));
            const bool Selected=Id==L->Selected;Surface(Out,Layer+3,G,P-FVector2D(3,3),FVector2D(6,6),Selected?Mint:Gold,Selected?Mint:Gold,3,0);
            if(!L->Moscow||Selected)Label(Out,Layer+4,G,Id.ToUpper(),P+FVector2D(5,-5),8,Selected?Ink:Muted);
        }
        const FVector2D Display=Project(L->DisplaySitePosition());
        Stroke(Out,Layer+4,G,{Project(L->SitePosition(L->Selected)),Display},Gold,1.5f);
        Stroke(Out,Layer+5,G,{Display+FVector2D(0,-5),Display+FVector2D(5,0),Display+FVector2D(0,5),Display+FVector2D(-5,0),Display+FVector2D(0,-5)},Gold,1.5f);
        Out.PopClip();Label(Out,Layer+5,G,TEXT("原站点 / 示意布局"),Origin+FVector2D(10,121),8,Muted);
        return Layer+6;
    }
    int32 PaintObjectLabels(ALabWorld* L,const FGeometry&G,FSlateWindowElementList&Out,int32 Layer,const FSlateRect& MapRect,const TSharedPtr<FJsonObject>& Evidence) const {
        auto* PC=World->GetFirstPlayerController();int W=0,H=0;PC->GetViewportSize(W,H);const FVector2D Design=G.GetLocalSize();
        auto Project=[&](FVector V,FVector2D& P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P*=FVector2D(Design.X/W,Design.Y/H);return !P.ContainsNaN();};
        auto RectValues=[](const FSlateRect& R){TArray<TSharedPtr<FJsonValue>> A;for(float V:{R.Left,R.Top,R.Right,R.Bottom})A.Add(MakeShared<FJsonValueNumber>(V));return A;};
        auto PairValues=[](FVector2D P){TArray<TSharedPtr<FJsonValue>> A;A.Add(MakeShared<FJsonValueNumber>(P.X));A.Add(MakeShared<FJsonValueNumber>(P.Y));return A;};
        const FSlateRect Mini(MapRect.Left+14,MapRect.Top+16,MapRect.Left+214,MapRect.Top+156);
        Evidence->SetArrayField(TEXT("mini_map"),RectValues(Mini));
        TArray<FSlateRect> Occupied=FloatingOcclusions(L,Design);Occupied.Add(Mini);TArray<TSharedPtr<FJsonValue>> Labels,Candidates;
        TSharedPtr<FJsonObject> HoverRecord;FSlateRect HoverTarget;FString HoverCaption,HoverState;
        Evidence->SetStringField(TEXT("hovered_label_key"),HoverKey);
        auto Markers=L->InteriorObjectMarkers();
        Markers.Sort([L](const FLabInteriorMarker& A,const FLabInteriorMarker& B){const bool AS=A.Id==L->InteriorSelection,BS=B.Id==L->InteriorSelection;if(AS!=BS)return AS;if(A.Vehicle!=B.Vehicle)return !A.Vehicle;return A.Id<B.Id;});
        // Keep every visible physical object's hit point clear before placing any label.
        // The same 16px reserve protects the existing real-ray click search (up to 15px).
        TArray<FSlateRect> ModelHitRegions;TArray<TSharedPtr<FJsonValue>> HitRegionEvidence;
        auto ReserveModelHit=[&](const FString& Key,const FVector& WorldPoint){FVector2D Point;if(!Project(WorldPoint,Point)||!MapRect.ContainsPoint(Point)||Mini.ContainsPoint(Point)||IsFloatingCovered(L,Design,Point))return;
            const FSlateRect Rect(Point.X-16,Point.Y-16,Point.X+16,Point.Y+16);if(Rect.Left<MapRect.Left||Rect.Top<MapRect.Top||Rect.Right>MapRect.Right||Rect.Bottom>MapRect.Bottom||FSlateRect::DoRectanglesIntersect(Rect,Mini))return;
            for(const auto& Overlay:Occupied)if(FSlateRect::DoRectanglesIntersect(Rect,Overlay))return;ModelHitRegions.Add(Rect);ModelHits.Add(Key,Point);
            auto Record=MakeShared<FJsonObject>();Record->SetStringField(TEXT("key"),Key);Record->SetArrayField(TEXT("point"),PairValues(Point));Record->SetArrayField(TEXT("rect"),RectValues(Rect));HitRegionEvidence.Add(MakeShared<FJsonValueObject>(Record));
        };
        for(const auto& Marker:Markers)ReserveModelHit(Marker.Key,Marker.HitPoint);
        if(L->BusIsVisible())ReserveModelHit(TEXT("bus"),L->BusPosition()+FVector(0,0,250));
        Evidence->SetArrayField(TEXT("object_hit_regions"),HitRegionEvidence);
        Out.PushClip(FSlateClippingZone(FSlateRect(G.LocalToAbsolute(FVector2D(MapRect.Left,MapRect.Top)),G.LocalToAbsolute(FVector2D(MapRect.Right,MapRect.Bottom)))));
        for(const auto& Marker:Markers){
            FVector2D ModelPoint;const bool ModelVisible=Project(Marker.HitPoint,ModelPoint)&&MapRect.ContainsPoint(ModelPoint)&&!Mini.ContainsPoint(ModelPoint)&&!IsFloatingCovered(L,Design,ModelPoint);
            FVector2D Anchor;if(!Project(Marker.Anchor,Anchor)||!MapRect.ContainsPoint(Anchor)||Mini.ContainsPoint(Anchor)||IsFloatingCovered(L,Design,Anchor)){if(!ModelVisible)continue;Anchor=ModelPoint;}
            auto CandidateEvidence=MakeShared<FJsonObject>();CandidateEvidence->SetStringField(TEXT("key"),Marker.Key);CandidateEvidence->SetStringField(TEXT("id"),Marker.Id);CandidateEvidence->SetBoolField(TEXT("vehicle"),Marker.Vehicle);CandidateEvidence->SetArrayField(TEXT("anchor"),PairValues(Anchor));Candidates.Add(MakeShared<FJsonValueObject>(CandidateEvidence));
            TSharedPtr<FJsonObject> Data;for(const auto& V:L->StationDetail->GetArrayField(Marker.Vehicle?TEXT("vehicles"):TEXT("bays")))if(V->AsObject()->GetStringField(TEXT("id"))==Marker.Id){Data=V->AsObject();break;}
            if(!Data)continue;
            const FString State=Marker.Vehicle?L->InteriorVehicleState(Marker.Id):L->InteriorBayState(Marker.Id);
            FString ShortState=State;ShortState.ReplaceInline(TEXT("排队等待"),TEXT("排队"));ShortState.ReplaceInline(TEXT("正在充电"),TEXT("充电"));ShortState.ReplaceInline(TEXT("充毕占位"),TEXT("占位"));ShortState.ReplaceInline(TEXT("驶入车位"),TEXT("入位"));ShortState.ReplaceInline(TEXT("正在离场"),TEXT("离场"));
            const bool Selected=Marker.Id==L->InteriorSelection,Hovered=HoverKey==Marker.Key;
            FString ShortId=Marker.Label;
            if(Marker.Vehicle){FString Digits;for(TCHAR Ch:Marker.Label)if(FChar::IsDigit(Ch))Digits.AppendChar(Ch);ShortId=FString::Printf(TEXT("V%02d"),FCString::Atoi(*Digits));}
            const FString Caption=ShortId;FString Value;double SOC=0,Power=0;
            if(Marker.Vehicle){const double Start=Data->GetNumberField(TEXT("start_min")),End=Data->GetNumberField(TEXT("end_min"));const double Fraction=End>Start?FMath::Clamp((L->Minute-Start)/(End-Start),0.,1.):(L->Minute>=End?1.:0.);
                const double Energy=LabVehicleEnergy(Data,L->Minute),Battery=Data->GetNumberField(TEXT("battery_kwh"));SOC=Battery>0?Energy/Battery*100:0;
                Value=FString::Printf(TEXT("电量 %.0f%%"),SOC);
            }else{
                for(const auto& V:L->StationDetail->GetArrayField(TEXT("vehicles"))){auto Vehicle=V->AsObject();if(Vehicle->GetStringField(TEXT("bay_id"))==Marker.Id&&L->Minute>=Vehicle->GetNumberField(TEXT("start_min"))&&L->Minute<Vehicle->GetNumberField(TEXT("end_min")))Power+=LabVehiclePower(Vehicle,L->Minute);}
                Value=FString::Printf(TEXT("%.0f / %.0f kW"),Power,Data->GetNumberField(TEXT("power_kw")));
            }
            const FVector2D LabelTarget=Anchor+FVector2D(!Marker.Vehicle&&Marker.Id==L->InteriorSelection&&L->ViewDistance()<1000?130.f:0.f,0.f);
            const FVector2D Size(Marker.Vehicle?54.f:(L->Moscow?84.f:44.f),26.f);FVector2D Position=LabelTarget+FVector2D(-Size.X*.5f,-34);float Best=MAX_flt;
            auto TryPosition=[&](FVector2D P){P.X=FMath::Clamp(P.X,MapRect.Left+5,MapRect.Right-Size.X-5);P.Y=FMath::Clamp(P.Y,MapRect.Top+5,MapRect.Bottom-Size.Y-5);
                const FSlateRect R(P.X-3,P.Y-3,P.X+Size.X+3,P.Y+Size.Y+3);for(const auto& Other:Occupied)if(FSlateRect::DoRectanglesIntersect(R,Other))return;
                for(const auto& ModelRegion:ModelHitRegions)if(FSlateRect::DoRectanglesIntersect(R,ModelRegion))return;
                const float Score=FVector2D::DistSquared(P+FVector2D(Size.X*.5f,Size.Y),LabelTarget);if(Score<Best){Best=Score;Position=P;}};
            TryPosition(Position);
            for(int Ring=0;Ring<5;Ring++)for(int X=-Ring-1;X<=Ring+1;X++)for(int Y=-Ring-1;Y<=Ring+1;Y++)if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))==Ring+1)TryPosition(LabelTarget+FVector2D(-Size.X*.5f+X*(Size.X+8),-34+Y*34));
            if(Best==MAX_flt)for(float X=MapRect.Left+5;X+Size.X<MapRect.Right-5;X+=Size.X+8)for(float Y=MapRect.Top+5;Y+Size.Y<MapRect.Bottom-5;Y+=34)TryPosition(FVector2D(X,Y));
            if(Best==MAX_flt)continue;
            const FLinearColor Color=State==TEXT("正在充电")?C(0x8FBEAD):State==TEXT("排队等待")||State==TEXT("充毕占位")?Gold:Muted;
            const FSlateRect Rect(Position.X,Position.Y,Position.X+Size.X,Position.Y+Size.Y);Occupied.Add(Rect);Hits.Add(Marker.Key,Rect);
            const FVector2D End(FMath::Clamp(Anchor.X,Rect.Left+8,Rect.Right-8),Anchor.Y>=Rect.Bottom?Rect.Bottom:Rect.Top);
            Stroke(Out,Layer,G,{Anchor,End},Muted.CopyWithNewOpacity(Selected?.6f:.28f),.7f);Surface(Out,Layer+1,G,Anchor-FVector2D(1.5f,1.5f),FVector2D(3,3),Color,Color,2,0);
            Surface(Out,Layer+2,G,Position+FVector2D(0,2),Size,C(0x000000).CopyWithNewOpacity(.17f),FLinearColor::Transparent,5,0);
            Surface(Out,Layer+3,G,Position,Size,C(Selected?0x333D3B:0x242A2B).CopyWithNewOpacity(.97f),Selected?Mint.CopyWithNewOpacity(.8f):C(0x4A5452).CopyWithNewOpacity(.6f),5,.65f);
            Surface(Out,Layer+4,G,Position+FVector2D(8,10),FVector2D(5,5),Color,Color,3,0);
            Label(Out,Layer+4,G,Caption,Position+FVector2D(19,5),10,Ink);
            auto Record=MakeShared<FJsonObject>();Record->SetStringField(TEXT("key"),Marker.Key);Record->SetStringField(TEXT("id"),Marker.Id);Record->SetBoolField(TEXT("vehicle"),Marker.Vehicle);
            Record->SetStringField(TEXT("caption"),Caption);Record->SetStringField(TEXT("state"),State);Record->SetStringField(TEXT("value"),Value);Record->SetNumberField(TEXT("soc_pct"),SOC);Record->SetNumberField(TEXT("power_kw"),Power);
            Record->SetStringField(TEXT("short_id"),ShortId);Record->SetStringField(TEXT("painted_state"),TEXT(""));Record->SetStringField(TEXT("painted_value"),TEXT(""));Record->SetBoolField(TEXT("hovered"),Hovered);Record->SetStringField(TEXT("hover_caption"),TEXT(""));Record->SetArrayField(TEXT("hover_rect"),RectValues(FSlateRect(0,0,0,0)));
            Record->SetStringField(TEXT("tier"),Selected?TEXT("selected"):Hovered?TEXT("hover"):TEXT("compact"));Record->SetStringField(TEXT("label_variant"),TEXT("status-dot-short-id"));
            Record->SetArrayField(TEXT("rect"),RectValues(Rect));Record->SetArrayField(TEXT("anchor"),PairValues(Anchor));Record->SetBoolField(TEXT("selected"),Selected);Labels.Add(MakeShared<FJsonValueObject>(Record));
            if(Hovered&&!Selected){HoverRecord=Record;HoverTarget=Rect;HoverCaption=(Marker.Vehicle?TEXT("车 "):TEXT("桩 "))+ShortId+TEXT(" · ")+ShortState;HoverState=ShortState;}
        }
        if(L->BusIsVisible()){
            FVector2D Anchor,ModelPoint;const bool ModelVisible=Project(L->BusPosition()+FVector(0,0,250),ModelPoint)&&MapRect.ContainsPoint(ModelPoint)&&!Mini.ContainsPoint(ModelPoint)&&!IsFloatingCovered(L,Design,ModelPoint);
            bool Visible=Project(L->BusPosition()+FVector(0,0,400),Anchor)&&MapRect.ContainsPoint(Anchor)&&!Mini.ContainsPoint(Anchor)&&!IsFloatingCovered(L,Design,Anchor);
            if(!Visible&&ModelVisible){Anchor=ModelPoint;Visible=true;}
            if(Visible){
                const bool Selected=L->SelectionKind==TEXT("bus"),Hovered=HoverKey==TEXT("bus");
                const FString Caption=TEXT("H01");
                const FVector2D Size(60.f,26.f);FVector2D Position;float Best=MAX_flt;
                auto TryPosition=[&](FVector2D P){P.X=FMath::Clamp(P.X,MapRect.Left+5,MapRect.Right-Size.X-5);P.Y=FMath::Clamp(P.Y,MapRect.Top+5,MapRect.Bottom-Size.Y-5);
                    const FSlateRect R(P.X-3,P.Y-3,P.X+Size.X+3,P.Y+Size.Y+3);for(const auto& Other:Occupied)if(FSlateRect::DoRectanglesIntersect(R,Other))return;
                    for(const auto& ModelRegion:ModelHitRegions)if(FSlateRect::DoRectanglesIntersect(R,ModelRegion))return;
                    const float Score=FVector2D::DistSquared(P+FVector2D(Size.X*.5f,Size.Y),Anchor);if(Score<Best){Best=Score;Position=P;}};
                TryPosition(Anchor+FVector2D(-Size.X*.5f,-34));
                for(int Ring=1;Ring<6;Ring++)for(int X=-Ring;X<=Ring;X++)for(int Y=-Ring;Y<=Ring;Y++)if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))==Ring)TryPosition(Anchor+FVector2D(-Size.X*.5f+X*(Size.X+8),-34+Y*34));
                if(Best<MAX_flt){
                    const FLinearColor Color=C(0xA2BBB7);const FSlateRect Rect(Position.X,Position.Y,Position.X+Size.X,Position.Y+Size.Y);Hits.Add(TEXT("bus"),Rect);Occupied.Add(Rect);
                    const FVector2D End(FMath::Clamp(Anchor.X,Rect.Left+8,Rect.Right-8),Anchor.Y>=Rect.Bottom?Rect.Bottom:Rect.Top);
                    Stroke(Out,Layer,G,{Anchor,End},Muted.CopyWithNewOpacity(.3f),.7f);Surface(Out,Layer+1,G,Anchor-FVector2D(1.5f,1.5f),FVector2D(3,3),Color,Color,2,0);
                    Surface(Out,Layer+3,G,Position,Size,C(Selected?0x333D3B:0x242A2B).CopyWithNewOpacity(.97f),Selected?Mint.CopyWithNewOpacity(.8f):C(0x4A5452),5,.65f);
                    Surface(Out,Layer+4,G,Position+FVector2D(8,10),FVector2D(5,5),Color,Color,3,0);Label(Out,Layer+4,G,Caption,Position+FVector2D(19,5),10,Ink);
                    auto Record=MakeShared<FJsonObject>();Record->SetStringField(TEXT("key"),TEXT("bus"));Record->SetStringField(TEXT("caption"),Caption);Record->SetStringField(TEXT("short_id"),TEXT("H01"));Record->SetStringField(TEXT("painted_state"),TEXT(""));Record->SetStringField(TEXT("hover_caption"),TEXT(""));Record->SetArrayField(TEXT("hover_rect"),RectValues(FSlateRect(0,0,0,0)));Record->SetBoolField(TEXT("hovered"),Hovered);Record->SetStringField(TEXT("tier"),Selected?TEXT("selected"):Hovered?TEXT("hover"):TEXT("compact"));Record->SetStringField(TEXT("label_variant"),TEXT("status-dot-short-id"));Record->SetStringField(TEXT("state"),L->BusState);Record->SetArrayField(TEXT("rect"),RectValues(Rect));Record->SetArrayField(TEXT("anchor"),PairValues(Anchor));Record->SetBoolField(TEXT("selected"),Selected);Evidence->SetObjectField(TEXT("bus_label"),Record);
                    if(Hovered&&!Selected){HoverRecord=Record;HoverTarget=Rect;HoverCaption=TEXT("公交 H01 · ")+L->BusState;HoverState=L->BusState;}
                }
            }
        }
        if(HoverRecord){TArray<FSlateRect> Avoid=Occupied;Avoid.Append(ModelHitRegions);FSlateRect TooltipRect;if(PaintHoverTooltip(Out,Layer+5,G,HoverCaption,HoverTarget,MapRect,Avoid,TooltipRect)){
            HoverRecord->SetArrayField(TEXT("hover_rect"),RectValues(TooltipRect));HoverRecord->SetStringField(TEXT("hover_caption"),LabTranslate(HoverCaption));HoverRecord->SetStringField(TEXT("painted_state"),HoverState);}}
        Out.PopClip();Evidence->SetArrayField(TEXT("object_candidates"),Candidates);Evidence->SetArrayField(TEXT("object_labels"),Labels);return Layer+8;
    }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&Out,int32 Layer,const FWidgetStyle&,bool) const override {
        auto* L=Find(World.Get());if(!L || !L->Scene || !L->Result)return Layer;
        auto* PC=World->GetFirstPlayerController();int VW=0,VH=0;PC->GetViewportSize(VW,VH);
        if(VW<=0||VH<=0)return Layer;
        const float Phase=L->FlowAnimationTime(),FlowBreath=L->TrafficPulse();Hits.Reset();ModelHits.Reset();HoverRegions.Reset();
        const float Pulse=0.f;
        const FVector2D Design=G.GetLocalSize();
        auto Project=[&](FVector V,FVector2D&P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P.X*=Design.X/VW;P.Y*=Design.Y/VH;return !P.ContainsNaN();};
        const FSlateRect MapRect=MapArea(L,Design);
        L->MapPointerNormalized=FVector4(MapRect.Left/Design.X,MapRect.Top/Design.Y,MapRect.Right/Design.X,MapRect.Bottom/Design.Y);
        auto Evidence=MakeShared<FJsonObject>();Evidence->SetNumberField(TEXT("viewport_width"),VW);Evidence->SetNumberField(TEXT("viewport_height"),VH);
        Evidence->SetNumberField(TEXT("design_width"),Design.X);Evidence->SetNumberField(TEXT("design_height"),Design.Y);
        auto RectJson=[](const FSlateRect& R){TArray<TSharedPtr<FJsonValue>> A;for(float V:{R.Left,R.Top,R.Right,R.Bottom})A.Add(MakeShared<FJsonValueNumber>(V));return A;};
        Evidence->SetArrayField(TEXT("map"),RectJson(MapRect));
        const bool Directory=InterfaceState&&InterfaceState->DirectoryOpen,Inspector=InterfaceState&&InterfaceState->InspectorVisible;
        Evidence->SetArrayField(TEXT("topbar"),RectJson(FSlateRect(0,0,Design.X,HeaderHeight)));
        Evidence->SetArrayField(TEXT("rail"),RectJson(FSlateRect(0,0,0,0)));
        Evidence->SetArrayField(TEXT("directory"),RectJson(DirectoryRect(Design)));
        Evidence->SetArrayField(TEXT("inspector"),RectJson(InspectorRect(Design)));
        Evidence->SetArrayField(TEXT("left"),RectJson(DirectoryRect(Design)));
        Evidence->SetArrayField(TEXT("right"),RectJson(InspectorRect(Design)));
        Evidence->SetStringField(TEXT("layout_variant"),TEXT("permanent-perimeter"));Evidence->SetStringField(TEXT("surface_material"),OpaqueUI()?TEXT("opaque-diagnostic"):LegacyGlass()?TEXT("dark-frosted-glass"):TEXT("liquid-lens-custom"));Evidence->SetStringField(TEXT("ui_module"),InterfaceState?InterfaceState->Module:TEXT("scene"));
        Evidence->SetBoolField(TEXT("directory_open"),Directory);Evidence->SetBoolField(TEXT("inspector_visible"),Inspector);
        if(InterfaceState){Evidence->SetBoolField(TEXT("layers_open"),InterfaceState->LayersOpen);Evidence->SetBoolField(TEXT("camera_open"),InterfaceState->CameraOpen);Evidence->SetArrayField(TEXT("controls"),InterfaceState->Controls);}
        Evidence->SetArrayField(TEXT("timeline"),RectJson(PlayerRect(Design)));Evidence->SetArrayField(TEXT("player"),RectJson(PlayerRect(Design)));
        Evidence->SetArrayField(TEXT("player_menu"),RectJson(InterfaceState&&InterfaceState->ReplayOpen?ReplayRect(Design):FSlateRect(0,0,0,0)));
        Evidence->SetBoolField(TEXT("replay_open"),InterfaceState&&InterfaceState->ReplayOpen);
        Evidence->SetArrayField(TEXT("copyright_rect"),RectJson(CopyrightRect(Design)));Evidence->SetStringField(TEXT("copyright_text"),CopyrightText);
        TArray<FSlateRect> Blocked=FloatingOcclusions(L,Design);Blocked.Add(FSlateRect(0,0,Design.X,HeaderHeight));
        Blocked.Add(DirectoryRect(Design));
        Blocked.Add(InspectorRect(Design));
        if(InterfaceState&&InterfaceState->LayersOpen)Blocked.Add(FSlateRect(Design.X-330,58,Design.X-20,474));
        if(InterfaceState&&InterfaceState->CameraOpen)Blocked.Add(FSlateRect(Design.X-238,58,Design.X-20,272));
        if(InterfaceState&&InterfaceState->PlansOpen)Blocked.Add(FSlateRect(Design.X-286,58,Design.X-106,194));
        if(InterfaceState&&InterfaceState->YearsOpen)Blocked.Add(FSlateRect(Design.X-(L->Moscow?238:118),58,Design.X-20,194));
        if(L->ViewDistance()<20000)Blocked.Add(FSlateRect(MapRect.Left+14,MapRect.Top+16,MapRect.Left+214,MapRect.Top+156));
        TArray<TSharedPtr<FJsonValue>> Occlusions;for(const auto& R:Blocked)Occlusions.Add(MakeShared<FJsonValueArray>(RectJson(R)));Evidence->SetArrayField(TEXT("occlusions"),Occlusions);
        Evidence->SetStringField(TEXT("view_type"),L->StationInterior?TEXT("station"):TEXT("city"));Evidence->SetBoolField(TEXT("near_view"),L->ViewDistance()<20000);Evidence->SetStringField(TEXT("label_variant"),TEXT("charging-pictogram"));Evidence->SetStringField(TEXT("hovered_label_key"),HoverKey);
        Evidence->SetBoolField(TEXT("station_interior"),L->StationInterior);
        L->LayoutEvidence=Evidence;
        // The world draws the station itself. Geographic labels are map-only.
        if(L->ViewDistance()<20000){const int32 Next=PaintCityContext(L,G,Out,Layer,MapRect);return PaintObjectLabels(L,G,Out,Next,MapRect,Evidence);}
        auto Visible=[&](FVector2D P){return MapRect.ContainsPoint(P);};
        int32 PaintLevel=Layer;
        FSlateRect MapHoverTarget;FString MapHoverCaption;Evidence->SetArrayField(TEXT("hover_tooltip_rect"),RectJson(FSlateRect(0,0,0,0)));Evidence->SetStringField(TEXT("hover_tooltip_caption"),TEXT(""));
        auto Line=[&](const TArray<FVector2D>& P,FLinearColor Col,float W=1.f){if(P.Num()>1)FSlateDrawElement::MakeLines(Out,PaintLevel+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,Col,true,W);};
        auto Box=[&](FVector2D P,FVector2D Size,FLinearColor Col,float Radius=5.f){FSlateRoundedBoxBrush Brush(FLinearColor::White,Radius);FSlateDrawElement::MakeBox(Out,PaintLevel+2,G.ToPaintGeometry(Size,FSlateLayoutTransform(P)),&Brush,ESlateDrawEffect::None,Col);};
        auto Text=[&](FString T,FVector2D P,float Size,FLinearColor Col){FSlateDrawElement::MakeText(Out,PaintLevel+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),PaintString(T),Font(Size),ESlateDrawEffect::None,Col);};
        auto Arrow=[&](FVector2D P,FVector2D D,FLinearColor Col,float Size=7.f){D.Normalize();FVector2D N(-D.Y,D.X);Line({P-D*Size+N*Size*.48,P,P-D*Size-N*Size*.48},Col,2.f);};
        auto Halo=[&](FVector2D P,float Radius){
            auto Ring=[&](float R,float Alpha,float Width){TArray<FVector2D> Points;for(int I=0;I<=72;I++){float A=I*2*PI/72;Points.Add(P+FVector2D(FMath::Cos(A)*R,FMath::Sin(A)*R*.58));}Line(Points,Mint.CopyWithNewOpacity(Alpha),Width);};
            Ring(Radius,.65f,1.5f);
        };
        auto FocusLine=[&](const TArray<FVector2D>&P){Line(P,C(0x101827),3.f);Line(P,Mint.CopyWithNewOpacity(.8f),1.5f);};
        const FVector2D TL=G.LocalToAbsolute(FVector2D(MapRect.Left,MapRect.Top)),BR=G.LocalToAbsolute(FVector2D(MapRect.Right,MapRect.Bottom));
        Out.PushClip(FSlateClippingZone(FSlateRect(TL.X,TL.Y,BR.X,BR.Y)));

        // A shared cell edge is internal; only the union perimeter gets the strong region line.
        struct FEdge { FVector A,B; int Region=0,Count=0; };
        TMap<FString,FEdge> RegionEdges;
        auto PointKey=[](FVector P){return FString::Printf(TEXT("%d,%d"),FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y));};
        TArray<FSlateRect> LabelRects;
        if(L->Moscow&&L->TrafficVisible)LabelRects.Add(FSlateRect(MapRect.Left+8,MapRect.Top+8,MapRect.Left+318,MapRect.Top+36));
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
                    Surface(Out,PaintLevel+2,G,Pos,Size,C(0x242A2B),Focus?Mint:C(0x46504F),5,.65f);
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
                Surface(Out,PaintLevel+2,G,Pos,FVector2D(130,32),C(0x242A2B),Focus?Mint:Region(R).CopyWithNewOpacity(.45),5,.65f);
                Text(L->Moscow?FString::Printf(TEXT("%02d  显示纬度带"),R+1):FString::Printf(TEXT("%02d  功能大区"),R+1),Pos+FVector2D(12,5),11,Focus?Mint:Ink);
                Hits.Add(FString::Printf(TEXT("region:%d"),R),FSlateRect(Pos.X,Pos.Y,Pos.X+130,Pos.Y+32));
                LabelRects.Add(FSlateRect(Pos.X,Pos.Y,Pos.X+130,Pos.Y+32));
            }
        }
        // Measured road names anchor the sandtable. Do not invent building identities.
        if(L->ViewDistance()>150000) {
            TSet<FString> Names;int Labels=0;
            for(const auto& V:L->Scene->GetArrayField(TEXT("roads"))) {
                auto R=V->AsObject();FString N=R->GetStringField(TEXT("name"));
                if(Labels>=5)break;if(N.IsEmpty()||Names.Contains(N)||N.Len()>24)continue;
                const auto&P=R->GetArrayField(TEXT("points"));if(P.Num()<4)continue;
                FVector2D Q;if(Project(Vec(P[P.Num()/2],300),Q)&&Visible(Q)){
                    Names.Add(N);Labels++;Text(N,Q,9,C(0xB2C4D5));
                }
            }
        }
        // Moscow OD uses only recent departures, with a fixed visual scale across time.
        const float FlowScale=L->TrafficVisible?L->HeatMaximum(true):1.f;int32 MoscowFlow=0;
        if(L->TrafficVisible)for(const FLabMapFlow& F:L->MapFlows()) {if(L->Moscow&&(L->StationInterior||L->SelectionKind==TEXT("overview")&&MoscowFlow++>=80))continue;
            const auto* Route=L->MapRoutes().Find(F.Route);if(!Route||Route->Num()<2||F.Amount<=0)continue;
            bool Focus=L->SelectionKind==TEXT("overview") || (L->SelectionKind==TEXT("site")&&F.Site==L->Selected)
                || (L->SelectionKind==TEXT("region")&&F.Region==L->Region)||(L->SelectionKind==TEXT("cell")&&F.Origin==L->Cell);
            FLinearColor Col=Region(F.Region);Col.A=L->Moscow?(Focus?.24f:.03f):(Focus?.82f:.10f);
            const float Weight=FMath::Clamp(FMath::Sqrt(L->Moscow?F.Strength/5.f:F.Amount/FMath::Max(.001f,FlowScale)),0.f,1.f);
            const float Visibility=L->Moscow?Weight:1.f;
            const float Width=2.1f+4.f*Weight;TArray<FVector2D>P;
            for(const FVector& V:*Route){FVector2D Q;if(Project(V+FVector(0,0,120),Q))P.Add(Q);}
            if(P.Num()<2)continue;
            Line(P,Col.CopyWithNewOpacity((Focus?.03f+.12f*FlowBreath:.01f)*Visibility),Width+21);
            Line(P,Col.CopyWithNewOpacity((Focus?.09f+.26f*FlowBreath:.025f)*Visibility),Width+9);
            Line(P,Col.CopyWithNewOpacity((Focus?.24f+.68f*FlowBreath:.07f)*Visibility),Width);
            // Trails follow the stored schematic geometry, independent of zoom.
            // They depict aggregate direction; visual phase never enters any model statistic.
            TArray<float> Lengths;Lengths.Add(0);for(int I=1;I<Route->Num();I++)Lengths.Add(Lengths.Last()+FVector::Distance((*Route)[I-1],(*Route)[I]));
            const float Length=Lengths.Last();if(Length<1)continue;
            auto TracePoint=[&](float S,FVector2D&Q){int Seg=1;while(Seg<Lengths.Num()-1&&Lengths[Seg]<S)Seg++;
                return Project(FMath::Lerp((*Route)[Seg-1],(*Route)[Seg],FMath::Clamp((S-Lengths[Seg-1])/FMath::Max(1.f,Lengths[Seg]-Lengths[Seg-1]),0.f,1.f))+FVector(0,0,180),Q);};
            int Trails=FMath::Clamp(FMath::CeilToInt(Weight*5),1,5);const float Spacing=Length/Trails,Tail=FMath::Min(Spacing*.42f,22000.f);
            const float Offset=FMath::Fmod(Phase*4200.f+(GetTypeHash(F.Route)%1000)*37.f,Spacing);
            for(int T=0;T<Trails;T++){
                const float Head=Offset+T*Spacing;FVector2D Prev=FVector2D::ZeroVector;bool PrevOk=false;
                for(int S=0;S<=12;S++){
                    float Along=Head-Tail+Tail*S/12.f;FVector2D Q=FVector2D::ZeroVector;bool Ok=Along>=0&&TracePoint(Along,Q);
                    if(Ok&&PrevOk){FLinearColor Shine=FMath::Lerp(Col,Ink,S/12.f*.85f);Shine.A=(Focus?.4f+.6f*FlowBreath:.07f)*S/12.f*Visibility;Line({Prev,Q},Shine.CopyWithNewOpacity(Shine.A*.28f),Width+8);Line({Prev,Q},Shine,Width+1.5f);if(S==12&&Focus)Arrow(Q,Q-Prev,Ink.CopyWithNewOpacity((.5f+.5f*FlowBreath)*Visibility),7.f+2.f*Weight);}
                    Prev=Q;PrevOk=Ok;
                }
            }
        }
        if(L->SelectionKind==TEXT("bus")&&L->TrafficVisible){TArray<FVector2D>P;for(const auto&V:L->MapBusRoute()){FVector2D Q;if(Project(V,Q))P.Add(Q);}FocusLine(P);}
        if(L->Moscow&&L->TrafficVisible&&!L->StationInterior){
            Surface(Out,PaintLevel+4,G,{MapRect.Left+8,MapRect.Top+8},{310,28},C(0x17212A),C(0x35434D),5,.9f);PaintLevel+=4;
            Text(TEXT("OD：近15分钟出发 · 越亮需求越强"),{MapRect.Left+16,MapRect.Top+14},10,Muted);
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
        TArray<FSlateRect> Occupied=LabelRects;Occupied.Append(FloatingOcclusions(L,Design));
        PaintLevel=Layer+5;
        if(L->GridVisible)for(int F=0;F<3;F++) {
            FString Id=FString::Printf(TEXT("f%d"),F);const auto* Hub=L->GridHubs().Find(Id);if(!Hub)continue;FVector2D P;
            if(!Project(*Hub,P)||!Visible(P))continue;
            const FString Key=TEXT("feeder:")+Id;const bool Hovered=HoverKey==Key;const FVector2D Size(56.f,26.f);
            P.X=FMath::Clamp(P.X,MapRect.Left+Size.X*.5f+4,MapRect.Right-Size.X*.5f-4);P.Y=FMath::Clamp(P.Y,MapRect.Top+Size.Y+14,MapRect.Bottom-10);
            float Load=L->FeederLoad(Id),Cap=L->FeederCapacity(Id),U=Load/FMath::Max(1.f,Cap);
            FVector2D Position=P+FVector2D(-Size.X*.5f,-Size.Y-9);
            for(const auto& Reserved:Occupied)if(FSlateRect::DoRectanglesIntersect(FSlateRect(Position.X,Position.Y,Position.X+Size.X,Position.Y+Size.Y),Reserved))Position.Y=FMath::Clamp(Reserved.Top-Size.Y-8,MapRect.Top+4,MapRect.Bottom-Size.Y-4);
            const FSlateRect Rect(Position.X,Position.Y,Position.X+Size.X,Position.Y+Size.Y);HoverRegions.Add(Key,Rect);
            Surface(Out,PaintLevel+2,G,Position,Size,C(0x242A2B),C(0x46504F),5,.65f);Box(Position+FVector2D(8,10),FVector2D(5,5),U>.85?C(0xED655D):Gold,3);
            Text(Id.ToUpper(),Position+FVector2D(19,5),10,Ink);
            if(Hovered){MapHoverTarget=Rect;MapHoverCaption=Id.ToUpper()+TEXT(" · ")+Num(Load)+TEXT(" / ")+Num(Cap,0)+TEXT(" kW");}
            Occupied.Add(Rect);
        }
        if(L->BusIsVisible()) {
            FVector2D P;if(Project(L->BusPosition()+FVector(0,0,250),P)&&Visible(P)) {
                const bool Selected=L->SelectionKind==TEXT("bus"),Hovered=HoverKey==TEXT("bus");const FVector2D ChipSize(60.f,26);
                FVector2D Pos(FMath::Clamp(P.X-ChipSize.X*.5f,MapRect.Left+4,MapRect.Right-ChipSize.X-4),FMath::Clamp(P.Y-36,MapRect.Top+4,MapRect.Bottom-30));
                for(const auto& Reserved:Occupied)if(FSlateRect::DoRectanglesIntersect(FSlateRect(Pos.X,Pos.Y,Pos.X+ChipSize.X,Pos.Y+ChipSize.Y),Reserved))Pos.Y=FMath::Clamp(Reserved.Top-ChipSize.Y-8,MapRect.Top+4,MapRect.Bottom-ChipSize.Y-4);
                if(L->SelectionKind==TEXT("bus"))Halo(P,46+18*Pulse);
                Surface(Out,PaintLevel+2,G,Pos,ChipSize,C(Selected?0x333D3B:0x242A2B),Selected?Mint:C(0x46504F),5,.65f);Box(Pos+FVector2D(8,10),FVector2D(5,5),Mint,3);Text(TEXT("H01"),Pos+FVector2D(19,5),10,Ink);
                if(Hovered&&!Selected){MapHoverTarget=FSlateRect(Pos.X,Pos.Y,Pos.X+ChipSize.X,Pos.Y+ChipSize.Y);MapHoverCaption=TEXT("公交 H01 · ")+L->BusState;}
                Hits.Add(TEXT("bus"),FSlateRect(Pos.X,Pos.Y,Pos.X+ChipSize.X,Pos.Y+ChipSize.Y));
                Occupied.Add(FSlateRect(Pos.X-4,Pos.Y-4,Pos.X+ChipSize.X+4,Pos.Y+ChipSize.Y+4));
            }
        }
        // Sorted identifiers and deterministic placement avoid jitter when replay rows change order.
        TArray<TSharedPtr<FJsonValue>> StationIcons;
        const int SiteCount=L->Moscow?199:6,SelectedIndex=L->SelectionKind==TEXT("site")?FCString::Atoi(*L->Selected.Mid(1)):-1;
        for(int Order=0;Order<SiteCount;Order++) {
            const int I=SelectedIndex>=0&&SelectedIndex<SiteCount?(Order==0?SelectedIndex:Order<=SelectedIndex?Order-1:Order):Order;
            FString Id=FString::Printf(TEXT("s%d"),I);FVector2D Anchor;if(!Project(L->SitePosition(Id)+FVector(0,0,550),Anchor)||!Visible(Anchor))continue;
            bool Selected=L->SelectionKind==TEXT("site")&&L->Selected==Id;const FLinearColor Col=L->SiteColor(Id);
            if(Selected)Halo(Anchor,38+18*Pulse);
            const bool Hovered=HoverKey==Id;
            const FVector2D CardSize(28.f,32.f);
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
            if(BestScore>=100000)continue;PaintLevel=Layer+10;
            Line({Anchor,P+FVector2D(14,CardSize.Y-2)},Muted.CopyWithNewOpacity(.35f),.7f);
            Box(Anchor-FVector2D(2,2),FVector2D(4,4),Col,2);
            ChargingIcon(Out,PaintLevel+2,G,P,Col,Selected,Hovered);
            FSlateRect CardRect(P.X,P.Y,P.X+CardSize.X,P.Y+CardSize.Y);Hits.Add(Id,CardRect);Occupied.Add(CardRect);
            if(Hovered){MapHoverTarget=CardRect;MapHoverCaption=(L->Moscow?FString::Printf(TEXT("MOS %03d"),I+1):Id.ToUpper())+TEXT(" · ")+L->SiteState(Id);}
            Evidence->SetArrayField(Id,RectJson(CardRect));
            auto Icon=MakeShared<FJsonObject>();Icon->SetStringField(TEXT("id"),Id);Icon->SetStringField(TEXT("style"),TEXT("charging-pictogram"));Icon->SetBoolField(TEXT("selected"),Selected);Icon->SetArrayField(TEXT("rect"),RectJson(CardRect));StationIcons.Add(MakeShared<FJsonValueObject>(Icon));
        }
        Evidence->SetArrayField(TEXT("station_icons"),StationIcons);
        // Energy chips are anchored to the selected site, using the same actual time-slot series.
        PaintLevel=Layer+40;
        if(L->SelectionKind==TEXT("site")&&InterfaceState&&InterfaceState->Module==TEXT("analysis")&&L->DetailTab==TEXT("energy")) {
            auto Assets=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(L->Selected)->GetObjectField(TEXT("assets"));FVector2D P;
            if(Project(L->SitePosition(L->Selected),P)&&Visible(P)&&(Assets->GetNumberField(TEXT("ess"))>0||Assets->GetNumberField(TEXT("pv"))>0)) {
                FVector2D E=P+FVector2D(-260,45);E.X=FMath::Clamp(E.X,MapRect.Left+8,MapRect.Right-253);E.Y=FMath::Clamp(E.Y,MapRect.Top+8,MapRect.Bottom-96);
                Box(E,FVector2D(245,88),C(0x242E2D),7);
                Occupied.Add(FSlateRect(E.X,E.Y,E.X+245,E.Y+88));
                Text(TEXT("站内能源"),E+FVector2D(12,7),11,Mint);
                Text(TEXT("光伏  ")+Num(L->Sample(L->Selected,TEXT("pv")))+TEXT(" kW"),E+FVector2D(12,31),10,Ink);
                Text(TEXT("储能  ")+Num(L->Sample(L->Selected,TEXT("soc")))+TEXT(" kWh"),E+FVector2D(12,54),10,Ink);
                FVector2D A=E+FVector2D(245,35);Line({A,P},Mint,2);
                float Net=L->Sample(L->Selected,TEXT("discharge"))+L->Sample(L->Selected,TEXT("pv"))-L->Sample(L->Selected,TEXT("charge"));
                if(FMath::Abs(Net)>.01){FVector2D D=(P-A).GetSafeNormal();float PhaseT=FMath::Fmod(Phase*.5f,1.f);Arrow(FMath::Lerp(A,P,Net>0?PhaseT:1-PhaseT),Net>0?D:-D,Mint,9);}
            }
        }
        if(!MapHoverCaption.IsEmpty()){FSlateRect TooltipRect;if(PaintHoverTooltip(Out,Layer+44,G,MapHoverCaption,MapHoverTarget,MapRect,Occupied,TooltipRect)){Evidence->SetArrayField(TEXT("hover_tooltip_rect"),RectJson(TooltipRect));Evidence->SetStringField(TEXT("hover_tooltip_caption"),LabTranslate(MapHoverCaption));}}
        Out.PopClip();return Layer+47;
    }
private:
    TWeakObjectPtr<UWorld> World;
    FSimpleDelegate SelectionAttempt;
    bool Dragging=false,MovedDuringDrag=false;
    int32 DragEvents=0;
    FVector2D LastDrag,DragStart;
    FString HoverKey;
    mutable TMap<FString,FSlateRect> Hits;
    mutable TMap<FString,FSlateRect> HoverRegions;
    mutable TMap<FString,FVector2D> ModelHits;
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
        const FLinearColor Colors[]={Mint,Gold,C(0x73AFF1)};int Count=Energy&&!L->Moscow?3:2;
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
        auto Text=[&](FString T,FVector2D P,FLinearColor Col,float S=8){FSlateDrawElement::MakeText(O,Layer+3,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),PaintString(T),Font(S),ESlateDrawEffect::None,Col);};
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
        if(Total<1.e-7){Label(O,Layer+1,G,(L->Moscow?TEXT("近15分钟无已分配出发需求"):TEXT("所选时段无已分配来流")),{4,12},10,Muted);return Layer+2;}
        for(int R=0;R<3;R++){
            auto Text=[&](FString T,FVector2D P,FLinearColor C){FSlateDrawElement::MakeText(O,Layer+1,G.ToPaintGeometry(FVector2D(1,1),FSlateLayoutTransform(P)),PaintString(T),Font(9),ESlateDrawEffect::None,C);};
            Text(FString::Printf(TEXT("大区 %02d"),R+1),{0,R*27.f},Region(R));Text(Num(Values[R],2)+(LabEnglish()?TEXT(""):TEXT(" 次")),{Width-58,R*27.f},Ink);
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
        const int Count=Energy&&L->Moscow?2:4;
        const TCHAR* Fields[]={Energy?TEXT("ev"):TEXT("arrivals"),Energy?TEXT("grid"):TEXT("completed"),Energy?TEXT("pv"):TEXT("waiting"),Energy?TEXT("soc"):TEXT("public_occupied")};
        for(const auto&S:L->Result->GetObjectField(TEXT("sites"))->Values)if(L->SelectionKind!=TEXT("site")||S.Key==L->Selected)
            for(int I=0;I<Count;I++)Values[I]+=!Energy&&I<2?L->WindowSum(S.Key,Fields[I]):L->Sample(S.Key,Fields[I]);
        if(Origins&&!Energy){for(float&V:Values)V=0;Names[0]=TEXT("发生需求 · 次");Names[1]=TEXT("最终服务 · 次");Names[2]=TEXT("未服务 · 次");Names[3]=TEXT("请求服务率 · %");
            int N=L->HeatDaily?48:2,Start=(int)(L->Minute/(N*30))*N;
            for(const auto&Z:L->Scene->GetArrayField(TEXT("zones"))){auto A=Z->AsObject();int Id=A->GetIntegerField(TEXT("id"));
                if(L->SelectionKind==TEXT("cell")?Id!=L->Cell:A->GetIntegerField(TEXT("region"))!=L->Region)continue;
                auto D=L->Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(Id));
                for(int I=Start;I<Start+N;I++){Values[0]+=At(D->GetArrayField(TEXT("arrivals")),I);Values[1]+=At(D->GetArrayField(TEXT("served_requests")),I);Values[2]+=At(D->GetArrayField(TEXT("unserved_requests")),I);}
            }Values[3]=Values[0]>1.e-7?Values[1]/Values[0]*100:0;
        }
        float W=(G.GetLocalSize().X-8)/2;
        TArray<TSharedPtr<FJsonValue>> EnergyCards;
        for(int I=0;I<Count;I++){FVector2D P((I%2)*(W+8),(I/2)*82);Surface(O,Layer,G,P,{W,74},C(0x282F2F),C(0x46504F),6,.65f);
            Label(O,Layer+1,G,Names[I],P+FVector2D(11,9),9,Muted);
            const FString ValueText=Origins&&!Energy&&I==3&&Values[0]<1.e-7?TEXT("—"):Num(Values[I],Energy?1:(L->Moscow?0:2));
            auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();float TextSize=21;
            const float Width=Measure->Measure(ValueText,Font(TextSize)).X;
            if(Width>W-22)TextSize=FMath::Clamp(FMath::FloorToFloat(TextSize*(W-22)/Width),12.f,21.f);
            Label(O,Layer+1,G,ValueText,P+FVector2D(11,28),TextSize,I==0?Mint:Ink);
            if(Energy&&L->Moscow){auto Card=MakeShared<FJsonObject>();Card->SetStringField(TEXT("field"),Fields[I]);Card->SetNumberField(TEXT("value"),Values[I]);Card->SetNumberField(TEXT("content_width"),W-22);Card->SetNumberField(TEXT("text_width"),Measure->Measure(ValueText,Font(TextSize)).X);EnergyCards.Add(MakeShared<FJsonValueObject>(Card));}
        }
        if(Energy&&L->Moscow&&L->LayoutEvidence)L->LayoutEvidence->SetArrayField(TEXT("energy_cards"),EnergyCards);
        return Layer+2;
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
        for(int I=0;I<4;I++){Surface(O,Layer+2,G,Nodes[I],{BW,50},C(0x282F2F),C(0x46504F),5,.65f);Label(O,Layer+3,G,Titles[I],Nodes[I]+FVector2D(8,4),8,Muted);Label(O,Layer+3,G,Val[I],Nodes[I]+FVector2D(8,24),10,I==0?Gold:Ink);}
        return Layer+4;
    }
private:TWeakObjectPtr<UWorld> World;
};

#include "LabPlanningUI.inl"
#include "LabFiveUI.inl"
#include "LabExploreUI.inl"
#include "LabVisualUI.inl"

class SExhibit : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SExhibit){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A) {
        World=A._World;LoadLabLanguage();
        CaptureAcceptanceControls=FParse::Param(FCommandLine::Get(),TEXT("LabChainQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabPlanningQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabEnergyQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabBilingualQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabLanguageRestartQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabStationClickQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabStationZoomQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabStationObjectQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabSidebarQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabRefinedQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabMoscowQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabBackdropQA"))||FParse::Param(FCommandLine::Get(),TEXT("LabPerimeterQA"));
        State=MakeShared<FInterfaceState>();InterfaceState=State;
        SetCanTick(true);
        Panel=FSlateRoundedBoxBrush(C(0x242A2B),7.f,C(0x46504F),.65f);
        Normal=FSlateRoundedBoxBrush(C(0x282D2E),5.f,C(0x373E3F),.65f);
        Hover=FSlateRoundedBoxBrush(C(0x333A3B),5.f,C(0x64716F),.65f);
        Press=FSlateRoundedBoxBrush(C(0x232829),5.f,C(0x707F7E),.65f);
        Style.SetNormal(Normal).SetHovered(Hover).SetPressed(Press).SetDisabled(Normal)
            .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,1,0,-1));
        FSlateBrush Rail=FSlateRoundedBoxBrush(FLinearColor::White,1.f);Rail.ImageSize=FVector2D(1,2);
        FSlateBrush Handle=FSlateRoundedBoxBrush(FLinearColor::White,4.f);Handle.ImageSize=FVector2D(8,8);
        SliderStyle.SetNormalBarImage(Rail).SetHoveredBarImage(Rail).SetDisabledBarImage(Rail)
            .SetNormalThumbImage(Handle).SetHoveredThumbImage(Handle).SetDisabledThumbImage(Handle).SetBarThickness(2);
        auto Content=SNew(SConstraintCanvas);
        Content->AddSlot().Anchors(FAnchors(0,0,1,1)).Alignment(FVector2D(0,0)).Offset(FMargin(0))[SAssignNew(MapLayer,SMapLayer).World(World.Get()).SelectionAttempt_Lambda([this]{InspectorDismissed=false;State->DirectoryOpen=true;CloseMenus();})];
        Root=Content;
        Header=FSlateRoundedBoxBrush(C(0x202526),0.f);
        CornerBackdrop=FSlateRoundedBoxBrush(C(0x202526).CopyWithNewOpacity(.6f),3.f);
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(0,0,0,HeaderHeight))[SNew(SInstrumentPanel).Padding(FMargin(20,9))[MakeHeader()]];
        auto MapLeftPanel=MakeLeft();MapLeftPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Collapsed:EVisibility::Visible;}));
        auto InteriorLeftPanel=MakeInteriorLeft();InteriorLeftPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));
        auto Directory=Card(SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)[MakePrimaryNavigation()]+SVerticalBox::Slot().FillHeight(1)[SNew(SOverlay)+SOverlay::Slot()[MapLeftPanel]+SOverlay::Slot()[InteriorLeftPanel]],FMargin(14));
        Root->AddSlot().Anchors(FAnchors(0,0,0,1)).Alignment(FVector2D(0,0)).Offset(FMargin(18,PanelTop,DirectoryWidth,SidebarBottom))[Directory];
        auto MapRightPanel=MakeRight();MapRightPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Collapsed:EVisibility::Visible;}));
        auto InteriorRightPanel=MakeInteriorRight();InteriorRightPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));
        auto Inspector=Card(SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("运行状态与对象详情"),12,Muted)]+SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[SNew(SOverlay)+SOverlay::Slot()[MapRightPanel]+SOverlay::Slot()[InteriorRightPanel]]],FMargin(14));
        Root->AddSlot().Anchors(FAnchors(1,0,1,1)).Alignment(FVector2D(1,0)).Offset(FMargin(-18,PanelTop,DetailsWidth,SidebarBottom))[Inspector];
        Root->AddSlot().Anchors(FAnchors(0,0,1,0)).Alignment(FVector2D(0,0)).Offset(FMargin(MapLeft,PanelTop,MapRight,34))[MakeToolbar()];
        Root->AddSlot().Anchors(FAnchors(0,1,1,1)).Alignment(FVector2D(0,1)).Offset(FMargin(18,-PlayerBottom,18,PlayerHeight))[MakeTimeline()];
        Root->AddSlot().Anchors(FAnchors(1,1)).Alignment(FVector2D(1,1)).Offset(FMargin(-20,-2,286,14))[Text(CopyrightText,9,C(0xCCD2D1))];
        Root->AddSlot().Anchors(FAnchors(0,1)).Alignment(FVector2D(0,1)).Offset(FMargin(20,-2,440,14))[Text([this]{return IsMoscow()?TEXT("199站同源事件 · 站内布局与OD流线示意"):TEXT("真实地理 · 合成运行参数");},9,Muted)];
        auto Experiment=MakeExperiment();Experiment->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->ExperimentOpen&&!L->StationInterior?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(0,1,1,1)).Alignment(FVector2D(0,1)).Offset(FMargin(MapLeft,-SidebarBottom-8,MapRight,140))[Experiment];
        auto Layers=MakeLayerMenu();Layers->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return State->LayersOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(1,0)).Alignment(FVector2D(1,0)).Offset(FMargin(-20,84,310,416))[Layers];
        auto Camera=MakeCameraMenu();Camera->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return State->CameraOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(1,0)).Alignment(FVector2D(1,0)).Offset(FMargin(-20,84,218,214))[Camera];
        auto Plans=MakePlanMenu();Plans->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return State->PlansOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(1,0)).Alignment(FVector2D(1,0)).Offset(FMargin(-106,84,180,136))[Plans];
        auto Years=MakeYearMenu();Years->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return State->YearsOpen?EVisibility::Visible:EVisibility::Collapsed;}));
        Root->AddSlot().Anchors(FAnchors(1,0)).Alignment(FVector2D(1,0)).Offset(FMargin(-20,84,IsMoscow()?218:98,136))[Years];
        ChildSlot[SNew(SDPIScaler).DPIScale_Lambda([this]{return LayoutScale;})[Content]];
    }
    virtual void Tick(const FGeometry&G,double Time,float Dt) override {
        SCompoundWidget::Tick(G,Time,Dt);
        // G is already in OS-DPI-corrected Slate units. Fit both axes, including 16:10/ultrawide.
        const FVector2D Available=G.GetLocalSize();
        if(Available.X>0&&Available.Y>0)LayoutScale=FMath::Max(.1f,FMath::Min(Available.X/1280.f,Available.Y/720.f));
        const FString Selection=SelectionFingerprint();if(Selection!=LastSelection){InspectorDismissed=false;LastSelection=Selection;}
        State->DirectoryOpen=true;State->InspectorVisible=true;
        RefreshInteriorLists();
    }
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&Out,int32 Layer,const FWidgetStyle&WidgetStyle,bool Enabled)const override {
        PaintedTexts.Reset();
        const int32 PaintedLayer=SCompoundWidget::OnPaint(A,G,R,Out,Layer,WidgetStyle,Enabled);
        // Child geometry and the hit-test grid are available after actual Slate painting.
        if(CaptureAcceptanceControls){
            RefreshControlEvidence();
            if(auto*L=Lab();L&&L->LayoutEvidence.IsValid()){
                L->LayoutEvidence->SetArrayField(TEXT("controls"),State->Controls);
                L->LayoutEvidence->SetStringField(TEXT("inspector_selection"),L->InteriorSelection);
                L->LayoutEvidence->SetStringField(TEXT("inspector_readout"),InspectorVisible()&&L->StationInterior?LabTranslate(InteriorSelectionInfo()):FString());
                L->LayoutEvidence->SetStringField(TEXT("inspector_object_title"),InspectorVisible()&&L->StationInterior?LabTranslate(InteriorObjectName(L->InteriorSelection)):FString());
                L->LayoutEvidence->SetStringField(TEXT("inspector_id_readout"),InspectorVisible()&&L->StationInterior&&!L->InteriorSelection.IsEmpty()?LabTranslate(TEXT("编号 ")+L->InteriorSelection.ToUpper()):FString());
                L->LayoutEvidence->SetStringField(TEXT("language"),LabEnglish()?TEXT("en"):TEXT("zh"));L->LayoutEvidence->SetStringField(TEXT("font_family"),TEXT("MiSans"));
                TSet<FString> Texts=PaintedTexts;
                TFunction<void(const SWidget&)> Collect=[&](const SWidget& Widget){
                    if(!Widget.GetVisibility().IsVisible())return;
                    if(Widget.GetType()==FName(TEXT("STextBlock")))Texts.Add(static_cast<const STextBlock&>(Widget).GetText().ToString());
                    FChildren* Children=const_cast<SWidget&>(Widget).GetChildren();if(Children)for(int32 I=0;I<Children->Num();I++)Collect(*Children->GetChildAt(I));
                };Collect(*this);
                TArray<TSharedPtr<FJsonValue>> Values;for(const auto& Value:Texts)if(!Value.IsEmpty())Values.Add(MakeShared<FJsonValueString>(Value));L->LayoutEvidence->SetArrayField(TEXT("rendered_text"),Values);
            }
        }
        return PaintedLayer;
    }
    bool ClickForAcceptance(UWorld* ExpectedWorld,const FString& Key){
        auto* L=Lab();if(!CaptureAcceptanceControls||!L||World.Get()!=ExpectedWorld)return false;
        auto Evidence=MakeShared<FJsonObject>();Evidence->SetStringField(TEXT("key"),Key);Evidence->SetBoolField(TEXT("dispatched"),false);Evidence->SetBoolField(TEXT("hit_target"),false);L->UIClickEvidence=Evidence;
        auto& App=FSlateApplication::Get();if(App.HasAnyMouseCaptor())return false;
        TSharedPtr<SWidget> Target;FVector2D Position;
        if(Key.StartsWith(TEXT("label:"))||Key.StartsWith(TEXT("model:"))){
            const bool Model=Key.StartsWith(TEXT("model:"));if(!MapLayer||!MapLayer->ObjectClickPoint(Key.Mid(6),Model,Position))return false;Target=MapLayer;
            const FVector2D Local=MapLayer->GetCachedGeometry().AbsoluteToLocal(Position);Evidence->SetNumberField(TEXT("local_x"),Local.X);Evidence->SetNumberField(TEXT("local_y"),Local.Y);
            if(!Model){FSlateRect Rect;if(MapLayer->ObjectLabelRect(Key.Mid(6),Rect)){TArray<TSharedPtr<FJsonValue>> Values;for(float N:{Rect.Left,Rect.Top,Rect.Right,Rect.Bottom})Values.Add(MakeShared<FJsonValueNumber>(N));Evidence->SetArrayField(TEXT("target_rect"),Values);}}
        }else if(Key.StartsWith(TEXT("map:"))){
            if(!MapLayer||!MapLayer->SiteClickPoint(Key.Mid(4),Position))return false;Target=MapLayer;
        }else if(auto* Candidates=Controls.Find(Key)){
            for(const auto& Candidate:*Candidates){auto Control=Candidate.Pin();if(!Control||!Control->IsEnabled())continue;
                const FGeometry& Geometry=Control->GetCachedGeometry();const FVector2D Point=Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5f);
                const FWidgetPath HitPath=App.LocateWindowUnderMouse(Point,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());
                if(HitPath.IsValid()&&HitPath.ContainsWidget(Control.Get())){Target=Control;Position=Point;break;}
            }
        }
        if(!Target)return false;
        const auto Window=App.FindWidgetWindow(Target.ToSharedRef());if(!Window)return false;
        const FWidgetPath HitPath=App.LocateWindowUnderMouse(Position,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());
        if(!HitPath.IsValid()||!HitPath.ContainsWidget(Target.Get()))return false;
        Evidence->SetBoolField(TEXT("hit_target"),true);Evidence->SetNumberField(TEXT("x"),Position.X);Evidence->SetNumberField(TEXT("y"),Position.Y);
        const FVector2D OriginalCursor=App.GetCursorPos();
        const uint32 User=App.GetUserIndexForMouse(),Pointer=FSlateApplication::CursorPointerIndex;
        const TSet<FKey> Released;TSet<FKey> Pressed;Pressed.Add(EKeys::LeftMouseButton);
        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))){Window->BringToFront(true);App.SetCursorPos(Position);}
        const FPointerEvent Move(User,Pointer,Position,Position,Released,EKeys::Invalid,0,FModifierKeysState());App.ProcessMouseMoveEvent(Move,false);
        const FPointerEvent Down(User,Pointer,Position,Position,Pressed,EKeys::LeftMouseButton,0,FModifierKeysState());
        const bool DownHandled=App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),Down);
        const FPointerEvent Up(User,Pointer,Position,Position,Released,EKeys::LeftMouseButton,0,FModifierKeysState());const bool UpHandled=App.ProcessMouseButtonUpEvent(Up);
        Evidence->SetBoolField(TEXT("down_handled"),DownHandled);Evidence->SetBoolField(TEXT("up_handled"),UpHandled);Evidence->SetBoolField(TEXT("dispatched"),DownHandled||UpHandled);
        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))App.SetCursorPos(OriginalCursor);
        const FPointerEvent Restore(User,Pointer,OriginalCursor,Position,Released,EKeys::Invalid,0,FModifierKeysState());App.ProcessMouseMoveEvent(Restore,false);
        UE_LOG(LogTemp,Display,TEXT("Harbin real Slate click: %s position=%s action=%s interior=%d"),*Key,*Position.ToString(),*L->LastAction,L->StationInterior);
        return DownHandled||UpHandled;
    }
    bool HoverForAcceptance(UWorld* ExpectedWorld,const FString& Key){
        auto*L=Lab();if(!CaptureAcceptanceControls||!L||World.Get()!=ExpectedWorld)return false;
        auto Evidence=MakeShared<FJsonObject>();L->UIHoverEvidence=Evidence;Evidence->SetStringField(TEXT("key"),Key);Evidence->SetStringField(TEXT("kind"),TEXT("hover"));Evidence->SetBoolField(TEXT("hit_target"),false);Evidence->SetBoolField(TEXT("dispatched"),false);
        TSharedPtr<SWidget> Target;FVector2D Position;if(!AcceptanceTarget(Key,Target,Position))return false;
        auto&App=FSlateApplication::Get();if(App.HasAnyMouseCaptor())return false;const auto Window=App.FindWidgetWindow(Target.ToSharedRef());if(!Window)return false;
        const FGeometry& Canvas=MapLayer->GetCachedGeometry();const FVector2D Local=Canvas.AbsoluteToLocal(Position),Before=App.GetCursorPos();
        Evidence->SetBoolField(TEXT("hit_target"),true);Evidence->SetNumberField(TEXT("x"),Position.X);Evidence->SetNumberField(TEXT("y"),Position.Y);Evidence->SetNumberField(TEXT("local_x"),Local.X);Evidence->SetNumberField(TEXT("local_y"),Local.Y);
        Evidence->SetNumberField(TEXT("before_x"),Before.X);Evidence->SetNumberField(TEXT("before_y"),Before.Y);Evidence->SetNumberField(TEXT("after_x"),Position.X);Evidence->SetNumberField(TEXT("after_y"),Position.Y);
        FSlateRect TargetRect;if(Key.StartsWith(TEXT("label:"))&&MapLayer->ObjectLabelRect(Key.Mid(6),TargetRect)){}else{const auto&G=Target->GetCachedGeometry();const auto A=Canvas.AbsoluteToLocal(G.LocalToAbsolute(FVector2D::ZeroVector)),B=Canvas.AbsoluteToLocal(G.LocalToAbsolute(G.GetLocalSize()));TargetRect=FSlateRect(A.X,A.Y,B.X,B.Y);}
        TArray<TSharedPtr<FJsonValue>> Rect;for(float N:{TargetRect.Left,TargetRect.Top,TargetRect.Right,TargetRect.Bottom})Rect.Add(MakeShared<FJsonValueNumber>(N));Evidence->SetArrayField(TEXT("target_rect"),Rect);
        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))){Window->BringToFront(true);App.SetCursorPos(Position);}const TSet<FKey> Released;
        bool Handled=false;
        if(FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))){
            // A virtual Slate user keeps its own pointer position; it does not
            // move the user's OS cursor or get reset by hardware cursor polling.
            if(!AcceptanceUser)AcceptanceUser=App.FindOrCreateVirtualUser(10);
            const int32 User=AcceptanceUser->GetUserIndex();App.GetUser(User)->SetCursorPosition(Position);
            const FPointerEvent Move(User,0,Position,Before,Released,EKeys::Invalid,0,FModifierKeysState());
            const FWidgetPath Path=App.LocateWindowUnderMouse(Position,App.GetInteractiveTopLevelWindows(),false,User);
            Handled=App.RoutePointerMoveEvent(Path,Move,false);
        }else{
            const FPointerEvent Move(App.GetUserIndexForMouse(),FSlateApplication::CursorPointerIndex,Position,Before,Released,EKeys::Invalid,0,FModifierKeysState());Handled=App.ProcessMouseMoveEvent(Move,false);
        }
        Evidence->SetBoolField(TEXT("hovered_after_event"),Target->IsHovered());Evidence->SetStringField(TEXT("target_type"),Target->GetType().ToString());
        Evidence->SetBoolField(TEXT("move_handled"),Handled);Evidence->SetBoolField(TEXT("dispatched"),true);return true;
    }
    bool DragForAcceptance(UWorld* ExpectedWorld,const FString& Key,float Normalized){
        auto*L=Lab();if(!CaptureAcceptanceControls||!L||World.Get()!=ExpectedWorld||Key!=TEXT("replay:progress")||!ReplayProgress||L->Busy)return false;
        auto Evidence=MakeShared<FJsonObject>();L->UIDragEvidence=Evidence;Evidence->SetStringField(TEXT("key"),Key);Evidence->SetStringField(TEXT("kind"),TEXT("drag"));Evidence->SetNumberField(TEXT("requested_fraction"),Normalized);Evidence->SetBoolField(TEXT("hit_target"),false);Evidence->SetBoolField(TEXT("dispatched"),false);
        auto&App=FSlateApplication::Get();if(App.HasAnyMouseCaptor())return false;const FGeometry&SliderGeometry=ReplayProgress->GetCachedGeometry();const FVector2D Size=SliderGeometry.GetLocalSize();if(Size.X<=16||Size.Y<=0)return false;
        // SSlider's indented eight-pixel thumb maps centers through [8, width-8].
        const FVector2D Start=SliderGeometry.LocalToAbsolute(FVector2D(8+(Size.X-16)*ReplayProgress->GetValue(),Size.Y*.5f));
        const FVector2D End=SliderGeometry.LocalToAbsolute(FVector2D(8+(Size.X-16)*FMath::Clamp(Normalized,0.f,1.f),Size.Y*.5f));
        const FWidgetPath StartPath=App.LocateWindowUnderMouse(Start,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());if(!StartPath.IsValid()||!StartPath.ContainsWidget(ReplayProgress.Get()))return false;
        const auto Window=App.FindWidgetWindow(ReplayProgress.ToSharedRef());if(!Window)return false;const FGeometry&Canvas=MapLayer->GetCachedGeometry();const FVector2D LocalStart=Canvas.AbsoluteToLocal(Start),LocalEnd=Canvas.AbsoluteToLocal(End);
        Evidence->SetBoolField(TEXT("hit_target"),true);Evidence->SetNumberField(TEXT("start_x"),LocalStart.X);Evidence->SetNumberField(TEXT("start_y"),LocalStart.Y);Evidence->SetNumberField(TEXT("end_x"),LocalEnd.X);Evidence->SetNumberField(TEXT("end_y"),LocalEnd.Y);Evidence->SetNumberField(TEXT("screen_start_x"),Start.X);Evidence->SetNumberField(TEXT("screen_start_y"),Start.Y);Evidence->SetNumberField(TEXT("screen_end_x"),End.X);Evidence->SetNumberField(TEXT("screen_end_y"),End.Y);Evidence->SetNumberField(TEXT("minute_before"),L->Minute);
        const FVector2D A=Canvas.AbsoluteToLocal(SliderGeometry.LocalToAbsolute(FVector2D::ZeroVector)),B=Canvas.AbsoluteToLocal(SliderGeometry.LocalToAbsolute(Size));TArray<TSharedPtr<FJsonValue>> Rect;for(double N:{A.X,A.Y,B.X,B.Y})Rect.Add(MakeShared<FJsonValueNumber>(N));Evidence->SetArrayField(TEXT("target_rect"),Rect);
        const uint32 User=App.GetUserIndexForMouse(),Pointer=FSlateApplication::CursorPointerIndex;const TSet<FKey> Released;TSet<FKey> Pressed;Pressed.Add(EKeys::LeftMouseButton);const FVector2D Before=App.GetCursorPos();
        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))){Window->BringToFront(true);App.SetCursorPos(Start);}const FPointerEvent Approach(User,Pointer,Start,Before,Released,EKeys::Invalid,0,FModifierKeysState());App.ProcessMouseMoveEvent(Approach,false);
        const FPointerEvent Down(User,Pointer,Start,Start,Pressed,EKeys::LeftMouseButton,0,FModifierKeysState());const bool DownHandled=App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),Down);
        if(!FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))App.SetCursorPos(End);const FPointerEvent Move(User,Pointer,End,Start,Pressed,EKeys::Invalid,0,FModifierKeysState());const bool MoveHandled=App.ProcessMouseMoveEvent(Move,false);
        const FPointerEvent Up(User,Pointer,End,Start,Released,EKeys::LeftMouseButton,0,FModifierKeysState());const bool UpHandled=App.ProcessMouseButtonUpEvent(Up);
        Evidence->SetBoolField(TEXT("down_handled"),DownHandled);Evidence->SetBoolField(TEXT("move_handled"),MoveHandled);Evidence->SetBoolField(TEXT("up_handled"),UpHandled);Evidence->SetBoolField(TEXT("dispatched"),DownHandled&&UpHandled);Evidence->SetNumberField(TEXT("minute_after"),L->Minute);return DownHandled&&UpHandled;
    }
private:
    TWeakObjectPtr<UWorld>World;TSharedPtr<SConstraintCanvas>Root;
    TSharedPtr<SMapLayer> MapLayer;
    TSharedPtr<SSlider> ReplayProgress;
    TSharedPtr<FInterfaceState> State;
    bool InspectorDismissed=false;
    FString LastSelection;
    FString DirectoryGroup=TEXT("sites");
    bool CaptureAcceptanceControls=false;
    TSharedPtr<FSlateVirtualUserHandle> AcceptanceUser;
    TMap<FString,TArray<TWeakPtr<SWidget>>> Controls;
    TSharedPtr<SVerticalBox> InteriorBayList,InteriorVehicleList;
    FString InteriorBaySignature,InteriorVehicleSignature;
    float LayoutScale=1.f;
    FSlateBrush Panel,Header,Normal,Hover,Press,CornerBackdrop;FButtonStyle Style;FSliderStyle SliderStyle;
    ALabWorld* Lab()const{return Find(World.Get());}
    bool AcceptanceTarget(const FString& Key,TSharedPtr<SWidget>& Target,FVector2D& Position)const{
        if(!MapLayer)return false;auto&App=FSlateApplication::Get();
        if(Key.StartsWith(TEXT("label:"))||Key.StartsWith(TEXT("model:"))){if(!MapLayer->ObjectClickPoint(Key.Mid(6),Key.StartsWith(TEXT("model:")),Position))return false;Target=MapLayer;}
        else if(Key.StartsWith(TEXT("map:"))){if(!MapLayer->SiteClickPoint(Key.Mid(4),Position))return false;Target=MapLayer;}
        else if(const auto*Candidates=Controls.Find(Key))for(const auto&Candidate:*Candidates){auto Control=Candidate.Pin();if(!Control||!Control->IsEnabled())continue;const auto&G=Control->GetCachedGeometry();const FVector2D Point=G.LocalToAbsolute(G.GetLocalSize()*.5f);const auto Path=App.LocateWindowUnderMouse(Point,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());if(Path.IsValid()&&Path.ContainsWidget(Control.Get())){Target=Control;Position=Point;break;}}
        if(!Target)return false;const auto Path=App.LocateWindowUnderMouse(Position,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());return Path.IsValid()&&Path.ContainsWidget(Target.Get());
    }
    bool InInterior()const{auto*L=Lab();return L&&L->StationInterior;}
    FString SelectionFingerprint()const{auto*L=Lab();if(!L)return TEXT("");return L->SelectionKind+TEXT(":")+L->Selected+TEXT(":")+L->InteriorSelection+TEXT(":")+FString::FromInt(L->Cell)+TEXT(":")+FString::FromInt(L->Region);}
    bool InspectorVisible()const{return true;}
    void CloseMenus(){State->LayersOpen=State->CameraOpen=State->PlansOpen=State->YearsOpen=State->ReplayOpen=false;}
    FString OccupantOfBay(const FString& Id)const{auto*L=Lab();if(!L||Id.IsEmpty())return TEXT("");for(const auto&V:InteriorItems(TEXT("vehicles"))){auto Vehicle=V->AsObject();if(Field(Vehicle,TEXT("bay_id"))==Id&&Number(Vehicle,TEXT("enter_min"))<=L->Minute&&L->Minute<Number(Vehicle,TEXT("leave_min")))return Field(Vehicle,TEXT("id"),TEXT(""));}return TEXT("");}
    void Dispatch(const FString&K){
        auto*L=Lab();if(!L)return;
        if(K.StartsWith(TEXT("ui:"))){L->LastAction=K;
            if(K==TEXT("ui:language")){ToggleLabLanguage();Invalidate(EInvalidateWidgetReason::Layout);}
            else if(K==TEXT("ui:directory")){State->DirectoryOpen=true;CloseMenus();}
            else if(K==TEXT("ui:inspector-close"))InspectorDismissed=true;
            else if(K==TEXT("ui:scene")){if(State->Module!=TEXT("scene"))InspectorDismissed=true;State->Module=TEXT("scene");L->ExperimentOpen=false;CloseMenus();}
            else if(K==TEXT("ui:analysis")){State->Module=TEXT("analysis");L->ExperimentOpen=false;InspectorDismissed=false;CloseMenus();}
            else if(K==TEXT("ui:experiment")){if(L->StationInterior)L->Action(TEXT("interior:exit"));State->Module=TEXT("experiment");L->ExperimentOpen=true;State->DirectoryOpen=true;CloseMenus();L->LastAction=K;}
            else if(K==TEXT("ui:layers")){const bool Open=!State->LayersOpen;CloseMenus();State->LayersOpen=Open;}
            else if(K==TEXT("ui:camera")){const bool Open=!State->CameraOpen;CloseMenus();State->CameraOpen=Open;}
            else if(K==TEXT("ui:plans")){const bool Open=!State->PlansOpen;CloseMenus();State->PlansOpen=Open;}
            else if(K==TEXT("ui:years")){const bool Open=!State->YearsOpen;CloseMenus();State->YearsOpen=Open;}
            else if(K==TEXT("ui:replay")||K==TEXT("ui:replay-clock")){const bool Open=!State->ReplayOpen;CloseMenus();State->ReplayOpen=Open;}
            else if(K.StartsWith(TEXT("ui:objects-")))DirectoryGroup=K.Mid(11);
            else if(K==TEXT("ui:related-vehicle")){const FString Vehicle=OccupantOfBay(SelectedInteriorBay());if(!Vehicle.IsEmpty()){State->DirectoryOpen=true;InspectorDismissed=false;L->Action(TEXT("interior:vehicle:")+Vehicle);}}
            State->DirectoryOpen=true;State->InspectorVisible=true;return;
        }
        if(K.StartsWith(TEXT("site:"))||K.StartsWith(TEXT("region:"))||K.StartsWith(TEXT("cell:"))||K==TEXT("bus")||K.StartsWith(TEXT("interior:bay:"))||K.StartsWith(TEXT("interior:vehicle:"))||K.StartsWith(TEXT("interior:charger:"))){State->DirectoryOpen=true;InspectorDismissed=false;}
        if(K.StartsWith(TEXT("plan:"))||K.StartsWith(TEXT("year:"))||K.StartsWith(TEXT("interior:"))||K==TEXT("overview")||K==TEXT("bus"))CloseMenus();
        L->Action(K);
        if(K==TEXT("interior:exit")){InspectorDismissed=true;LastSelection=SelectionFingerprint();}
        State->DirectoryOpen=true;State->InspectorVisible=true;
    }
    void RefreshControlEvidence()const{
        if(!MapLayer)return;State->Controls.Reset();auto&App=FSlateApplication::Get();const FGeometry&Canvas=MapLayer->GetCachedGeometry();
        for(const auto&Entry:Controls)for(const auto&Weak:Entry.Value){auto Control=Weak.Pin();if(!Control||!Control->IsEnabled())continue;const FGeometry&G=Control->GetCachedGeometry();if(G.GetLocalSize().X<=0||G.GetLocalSize().Y<=0)continue;
            const FVector2D Position=G.LocalToAbsolute(G.GetLocalSize()*.5f);const FWidgetPath Path=App.LocateWindowUnderMouse(Position,App.GetInteractiveTopLevelWindows(),false,App.GetUserIndexForMouse());if(!Path.IsValid()||!Path.ContainsWidget(Control.Get()))continue;
            const FVector2D A=Canvas.AbsoluteToLocal(G.LocalToAbsolute(FVector2D::ZeroVector)),B=Canvas.AbsoluteToLocal(G.LocalToAbsolute(G.GetLocalSize()));
            auto Record=MakeShared<FJsonObject>();Record->SetStringField(TEXT("key"),Entry.Key);TArray<TSharedPtr<FJsonValue>> Rect;for(double N:{A.X,A.Y,B.X,B.Y})Rect.Add(MakeShared<FJsonValueNumber>(N));Record->SetArrayField(TEXT("rect"),Rect);Record->SetBoolField(TEXT("enabled"),true);Record->SetBoolField(TEXT("hovered"),Control->IsHovered());if(Entry.Key==TEXT("play"))Record->SetNumberField(TEXT("glass_hover"),StaticCastSharedPtr<SFlatButton>(Control)->GlassHoverAmount());State->Controls.Add(MakeShared<FJsonValueObject>(Record));
        }
    }
    void Add(float X,float Y,float W,float H,TSharedRef<SWidget> Widget){Root->AddSlot().Alignment(FVector2D(0,0)).Offset(FMargin(X,Y,W,H))[Widget];}
    TSharedRef<STextBlock> Text(TFunction<FString()>Fn,float Size=12,FLinearColor Col=Ink){return SNew(STextBlock).Text_Lambda([Fn]{return Txt(Fn());}).Font(Font(Size)).ColorAndOpacity(Col).OverflowPolicy(ETextOverflowPolicy::Ellipsis);}
    TSharedRef<STextBlock> Text(const FString&T,float Size=12,FLinearColor Col=Ink){return Text([T]{return T;},Size,Col);}
    TSharedRef<SWidget> Card(TSharedRef<SWidget>W,FMargin Pad=FMargin(18)){return SNew(SInstrumentPanel).Padding(Pad)[W];}
    bool Active(const FString& K)const {
        auto*L=Lab();if(!L)return false;
        if(K==TEXT("ui:scene"))return State->Module==TEXT("scene");if(K==TEXT("ui:analysis"))return State->Module==TEXT("analysis");if(K==TEXT("ui:experiment"))return State->Module==TEXT("experiment");
        if(K==TEXT("ui:directory"))return State->DirectoryOpen;if(K==TEXT("ui:layers"))return State->LayersOpen;if(K==TEXT("ui:camera"))return State->CameraOpen;if(K==TEXT("ui:plans"))return State->PlansOpen;if(K==TEXT("ui:years"))return State->YearsOpen;if(K==TEXT("ui:replay")||K==TEXT("ui:replay-clock"))return State->ReplayOpen;
        if(K.StartsWith(TEXT("ui:objects-")))return DirectoryGroup==K.Mid(11);
        if(K==TEXT("interior:overview"))return L->StationInterior&&L->InteriorSelection.IsEmpty();
        if(K==TEXT("interior:entry"))return L->StationInterior&&L->InteriorSelection==TEXT("entry");
        if(K==TEXT("interior:queue"))return L->StationInterior&&L->InteriorSelection==TEXT("queue");
        if(K==TEXT("interior:canopy"))return L->StationInterior&&L->InteriorCanopy;
        if(K.StartsWith(TEXT("interior:bay:")))return L->StationInterior&&L->InteriorSelection==K.Mid(13);
        if(K.StartsWith(TEXT("interior:charger:")))return L->StationInterior&&L->InteriorSelection==K.Mid(17);
        if(K.StartsWith(TEXT("interior:vehicle:")))return L->StationInterior&&L->InteriorSelection==K.Mid(17);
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
        const bool Row=K.StartsWith(TEXT("site:"))||K.StartsWith(TEXT("interior:charger:"))||K.StartsWith(TEXT("interior:vehicle:"));
        auto Control=SNew(SFlatButton).Quiet(Row||K==TEXT("ui:scene")||K==TEXT("ui:analysis")||K==TEXT("ui:experiment")).Row(Row).Caption_Lambda([Fn]{return Txt(Fn());}).Selected_Lambda([this,K]{return Active(K);}).Size(Size)
            .ToolTipText_Lambda([K]{return Txt(K.StartsWith(TEXT("site:"))?TEXT("已投运站点直接进入站内特写；未投运站点查看建设信息"):K==TEXT("grid")?TEXT("情景电气连接，虚线不代表实际电缆走向"):K==TEXT("traffic")?TEXT("当前小时或当日出发请求；线宽平方根映射，箭头仅表示流向"):K==TEXT("ui:language")?TEXT("中文 / English · MiSans UI"):TEXT(""));})
            .IsEnabled_Lambda([this,K]{auto*L=Lab();if(!L)return false;if(K.StartsWith(TEXT("ui:")))return K!=TEXT("ui:related-vehicle")||!OccupantOfBay(SelectedInteriorBay()).IsEmpty();if(K==TEXT("cancel"))return L->Busy;
                if(K==TEXT("interior:enter"))return !L->Busy&&L->SelectionKind==TEXT("site")&&L->SiteOperational(L->Selected)&&L->StationDetail.IsValid();
                if(K.StartsWith(TEXT("interior:")))return L->StationInterior;
                if(K==TEXT("close"))return !L->Busy&&L->SelectionKind==TEXT("site");
                return !L->Busy||K==TEXT("fullscreen")||K==TEXT("grid")||K==TEXT("traffic")||K==TEXT("boundaries")||K==TEXT("experiment")||K.StartsWith(TEXT("site:"))||K==TEXT("overview");})
            .OnClicked_Lambda([this,K]{Dispatch(K);return FReply::Handled();});
        if(CaptureAcceptanceControls){auto& Stored=Controls.FindOrAdd(K);Stored.RemoveAll([](const TWeakPtr<SWidget>& Widget){return !Widget.IsValid();});Stored.Add(Control);}
        return SNew(SBox).HeightOverride(Height)[Control];
    }
    TSharedRef<SWidget> Button(const FString&K,const FString&T,float H=36,float Size=12){return Button(K,[T]{return T;},H,Size);}
    void Heading(TSharedRef<SVerticalBox> V,const FString&T){V->AddSlot().AutoHeight().Padding(0,8,0,10)[Text(T,11,Muted)];}
    TSharedRef<SWidget> Row(const FString&Label,TFunction<FString()>Value,FLinearColor Col=Ink) {
        return SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1)[Text(Label,11,Muted)]+SHorizontalBox::Slot().AutoWidth()[Text(MoveTemp(Value),12,Col)];
    }
    TSharedPtr<FJsonObject> InteriorDetail()const{auto*L=Lab();return L?L->StationDetail:nullptr;}
    static FString Field(const TSharedPtr<FJsonObject>& Object,const FString& Key,const FString& Fallback=TEXT("—")){
        FString Value;return Object&&Object->TryGetStringField(Key,Value)?Value:Fallback;
    }
    static double Number(const TSharedPtr<FJsonObject>& Object,const FString& Key,double Fallback=0){
        double Value=Fallback;if(Object)Object->TryGetNumberField(Key,Value);return Value;
    }
    const TArray<TSharedPtr<FJsonValue>>& InteriorItems(const FString& Key)const{
        static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        auto Detail=InteriorDetail();return Detail&&Detail->TryGetArrayField(Key,Values)?*Values:Empty;
    }
    TSharedPtr<FJsonObject> InteriorItem(const FString& Array,const FString& Id)const{
        for(const auto& Value:InteriorItems(Array))if(Value&&Value->Type==EJson::Object){auto Object=Value->AsObject();if(Field(Object,TEXT("id"),TEXT(""))==Id)return Object;}
        return nullptr;
    }
    static FString BayKind(const TSharedPtr<FJsonObject>& Bay){return Field(Bay,TEXT("kind"))==TEXT("fast")?TEXT("快充"):TEXT("慢充");}
    FString BayName(const TSharedPtr<FJsonObject>& Bay)const{
        if(!Bay)return TEXT("充电桩");FString DisplayNumber;
        if(!Bay->TryGetStringField(TEXT("label"),DisplayNumber)||DisplayNumber.IsEmpty()){
            int Ordinal=0;for(const auto& Value:InteriorItems(TEXT("bays"))){Ordinal++;if(Field(Value->AsObject(),TEXT("id"),TEXT(""))==Field(Bay,TEXT("id"),TEXT(""))){DisplayNumber=FString::Printf(TEXT("%02d"),Ordinal);break;}}
        }
        return BayKind(Bay)+DisplayNumber;
    }
    static FString VehicleName(const FString& Id){FString Suffix=Id;int Separator=0;if(Suffix.FindLastChar(TEXT('_'),Separator))Suffix=Suffix.Mid(Separator+1);Suffix.RemoveFromStart(TEXT("v"));Suffix.RemoveFromStart(TEXT("V"));return TEXT("车辆")+Suffix;}
    FString InteriorObjectName(const FString& Id)const{
        if(Id.IsEmpty())return TEXT("本站全景");if(Id==TEXT("entry"))return TEXT("充电区");if(Id==TEXT("queue"))return TEXT("排队区");
        if(auto Bay=InteriorItem(TEXT("bays"),Id))return BayName(Bay);if(InteriorItem(TEXT("vehicles"),Id))return VehicleName(Id);return TEXT("站内对象");
    }
    static FString VehicleCategory(const TSharedPtr<FJsonObject>& Vehicle){
        const FString Kind=Field(Vehicle,TEXT("category"));
        if(Kind==TEXT("bus"))return TEXT("公交");if(Kind==TEXT("taxi"))return TEXT("出租车");
        if(Kind==TEXT("ridehail")||Kind==TEXT("ride_hailing"))return TEXT("网约车");
        if(Kind==TEXT("private"))return TEXT("私家车");if(Kind==TEXT("fleet"))return TEXT("车队");if(Kind==TEXT("public"))return TEXT("公共车");return Kind;
    }
    float VehicleEnergy(const TSharedPtr<FJsonObject>& Vehicle)const{
        auto*L=Lab();if(!L||!Vehicle)return 0;
        const double Start=Number(Vehicle,TEXT("start_min")),End=Number(Vehicle,TEXT("end_min"));
        const double Fraction=End>Start?FMath::Clamp((L->Minute-Start)/(End-Start),0.0,1.0):(L->Minute>=End?1.0:0.0);
        return LabVehicleEnergy(Vehicle,L->Minute);
    }
    static FString EventTime(double Minute){return FString::Printf(TEXT("第%d天 %s"),FMath::FloorToInt(Minute/1440)+1,*Clock(Minute));}
    void RefreshInteriorLists(){
        if(!InInterior()||!InteriorBayList||!InteriorVehicleList)return;
        auto*L=Lab();const FString Site=Field(InteriorDetail(),TEXT("site_id"),TEXT(""));FString BaySignature=Site,VehicleSignature=Site;TArray<FString> BayIds,VehicleIds;
        for(const auto& Value:InteriorItems(TEXT("bays")))if(Value&&Value->Type==EJson::Object){FString Id=Field(Value->AsObject(),TEXT("id"),TEXT(""));if(!Id.IsEmpty()){BayIds.Add(Id);BaySignature+=TEXT("|b:")+Id;}}
        for(const auto& Value:InteriorItems(TEXT("vehicles")))if(Value&&Value->Type==EJson::Object){auto Vehicle=Value->AsObject();
            if(Number(Vehicle,TEXT("arrival_min"))<=L->Minute&&L->Minute<Number(Vehicle,TEXT("leave_min"))+1){FString Id=Field(Vehicle,TEXT("id"),TEXT(""));if(!Id.IsEmpty()){VehicleIds.Add(Id);VehicleSignature+=TEXT("|v:")+Id;}}}
        if(BaySignature==InteriorBaySignature&&VehicleSignature==InteriorVehicleSignature)return;
        // Playback can cross an arrival/departure while a control is pressed.
        // Keep captured controls alive until the pointer interaction completes.
        if(FSlateApplication::Get().HasAnyMouseCaptor())return;
        if(BaySignature!=InteriorBaySignature){InteriorBaySignature=BaySignature;InteriorBayList->ClearChildren();
            for(const auto& Id:BayIds)InteriorBayList->AddSlot().AutoHeight().Padding(0,0,0,8)[SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[Button(TEXT("interior:charger:")+Id,[this,Id]{auto Bay=InteriorItem(TEXT("bays"),Id);auto*WorldState=Lab();
                return BayName(Bay)+TEXT("\n")+(WorldState?WorldState->InteriorBayState(Id):TEXT("—"))+TEXT(" · ")+Num(Number(Bay,TEXT("power_kw")),0)+TEXT(" kW");},46,10)]+SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(42)[Button(TEXT("interior:bay:")+Id,TEXT("车位"),46,10)]]];
            if(BayIds.IsEmpty())InteriorBayList->AddSlot().AutoHeight()[Text(TEXT("暂无桩位数据"),11,Muted)];}
        if(VehicleSignature!=InteriorVehicleSignature){InteriorVehicleSignature=VehicleSignature;InteriorVehicleList->ClearChildren();
            for(const auto& Id:VehicleIds)InteriorVehicleList->AddSlot().AutoHeight().Padding(0,0,0,8)[Button(TEXT("interior:vehicle:")+Id,[this,Id]{auto Vehicle=InteriorItem(TEXT("vehicles"),Id);auto*WorldState=Lab();
                const float Battery=Number(Vehicle,TEXT("battery_kwh"));const float SOC=Battery>0?VehicleEnergy(Vehicle)/Battery*100:0;
                return VehicleName(Id)+TEXT(" · ")+VehicleCategory(Vehicle)+TEXT("\n")+(WorldState?WorldState->InteriorVehicleState(Id):TEXT("—"))+TEXT(" · 电量 ")+Num(SOC,0)+TEXT("%");},46,10)];
            if(VehicleIds.IsEmpty())InteriorVehicleList->AddSlot().AutoHeight()[Text(TEXT("当前没有在站车辆"),11,Muted)];}
    }
    TSharedRef<SWidget> MakeInteriorLeft(){
        auto V=SNew(SVerticalBox);
        auto Title=Text([this]{auto*L=Lab();return L&&L->Moscow?FString::Printf(TEXT("MOS %03d"),FCString::Atoi(*L->Selected.Mid(1))+1):Field(InteriorDetail(),TEXT("label"),TEXT("充电站"));},18);
        V->AddSlot().AutoHeight().Padding(0,0,0,4)[Title];
        auto Source=Text([this]{FString Label=Field(InteriorDetail(),TEXT("label"),TEXT(""));int32 Slash;if(Label.FindChar('/',Slash))return FString(TEXT("OSM "))+Label.Mid(Slash+1).TrimStartAndEnd();return FString();},9,Muted);
        Source->SetToolTipText(TAttribute<FText>::CreateLambda([this]{return FText::FromString(Field(InteriorDetail(),TEXT("label"),TEXT("")));}));
        V->AddSlot().AutoHeight().Padding(0,0,0,8)[Source];
        auto FacilitiesHeading=Text(TEXT("充电设施 · 点击桩位"),11,Muted),VehiclesHeading=Text(TEXT("在站车辆 · 点击跟随"),11,Muted);
        V->AddSlot().AutoHeight().Padding(0,8,0,10)[FacilitiesHeading];InteriorBayList=SNew(SVerticalBox);
        TWeakPtr<SVerticalBox> WeakBody=V;TWeakPtr<STextBlock> WeakTitle=Title,WeakFacilities=FacilitiesHeading,WeakVehicles=VehiclesHeading;
        V->AddSlot().AutoHeight()[SNew(SBox).HeightOverride_Lambda([this,WeakBody,WeakTitle,WeakFacilities,WeakVehicles]{
            const auto Body=WeakBody.Pin();const float Available=Body&&Body->GetCachedGeometry().GetLocalSize().Y>0?Body->GetCachedGeometry().GetLocalSize().Y:558.f;
            float Decorations=40.f;if(const auto DisplayTitle=WeakTitle.Pin())Decorations+=DisplayTitle->GetDesiredSize().Y;if(const auto FacilitiesTitle=WeakFacilities.Pin())Decorations+=FacilitiesTitle->GetDesiredSize().Y;if(const auto VehicleTitle=WeakVehicles.Pin())Decorations+=VehicleTitle->GetDesiredSize().Y;
            const float PreviousLimit=FMath::Max(32.f,(Available-Decorations)*.55f);return FMath::Min(PreviousLimit,FMath::Max(32.f,InteriorItems(TEXT("bays")).Num()*54.f));
        })[SNew(SScrollBox)+SScrollBox::Slot()[InteriorBayList.ToSharedRef()]]];
        V->AddSlot().AutoHeight().Padding(0,8,0,10)[VehiclesHeading];InteriorVehicleList=SNew(SVerticalBox);
        V->AddSlot().FillHeight(1.f)[SNew(SScrollBox)+SScrollBox::Slot()[InteriorVehicleList.ToSharedRef()]];
        return V;
    }
    TSharedRef<SWidget> MakeInteriorToolbar(){
        auto H=SNew(SHorizontalBox);
        H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text([this]{return IsMoscow()?TEXT("站内事件回放"):TEXT("站内合成模拟");},13,Ink)];
        H->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(14,0)[Text([this]{return IsMoscow()?TEXT("与全网同源事件"):TEXT("与全网聚合结果独立");},11,Gold)];
        H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("左键选择 · 拖动平移 · 右键旋转 · 滚轮缩放"),10,Muted)];
        return Card(H,FMargin(14,8));
    }
    TSharedRef<SWidget> InteriorKPI(const FString& Label,const FString& Metric,const FString& Unit,int Digits=0){
        auto V=SNew(SVerticalBox);V->AddSlot().AutoHeight()[Text(Label,10,Muted)];
        V->AddSlot().AutoHeight().Padding(0,5,0,0)[Text([this,Metric,Unit,Digits]{auto*L=Lab();return L?Num(L->InteriorMetric(Metric),Digits)+Unit:TEXT("—");},20,Ink)];
        return Card(V,FMargin(10,9));
    }
    TSharedRef<SWidget> MakeInteriorRight(){
        auto V=SNew(SVerticalBox);
        auto Object=SNew(SVerticalBox);
        Object->AddSlot().AutoHeight().Padding(0,0,0,10)[Text([this]{auto*L=Lab();return L?InteriorObjectName(L->InteriorSelection):FString();},16,Ink)];
        auto Selection=Text([this]{return InteriorSelectionInfo();},11,Ink);Selection->SetAutoWrapText(true);Object->AddSlot().AutoHeight()[Selection];
        auto Focus=SNew(SFlatButton).Caption_Lambda([]{return Txt(TEXT("桩位特写"));}).Selected(false).Size(11)
            .IsEnabled_Lambda([this]{return InInterior()&&!SelectedInteriorBay().IsEmpty();})
            .OnClicked_Lambda([this]{const FString Bay=SelectedInteriorBay();if(!Bay.IsEmpty())Dispatch(TEXT("interior:bay:")+Bay);return FReply::Handled();});
        if(CaptureAcceptanceControls)Controls.FindOrAdd(TEXT("interior:bay-focus")).Add(Focus);
        Object->AddSlot().AutoHeight().Padding(0,12,0,0)[SNew(SBox).HeightOverride(30)[Focus]];
        auto ChargerFocus=SNew(SFlatButton).Caption_Lambda([this]{auto*L=Lab();return Txt(L&&InteriorItem(TEXT("vehicles"),L->InteriorSelection).IsValid()?TEXT("查看关联充电桩"):TEXT("充电桩细节"));}).Selected(false).Size(11)
            .IsEnabled_Lambda([this]{return !SelectedInteriorBay().IsEmpty();})
            .OnClicked_Lambda([this]{Dispatch(TEXT("interior:charger:")+SelectedInteriorBay());return FReply::Handled();});
        if(CaptureAcceptanceControls)Controls.FindOrAdd(TEXT("interior:charger-focus")).Add(ChargerFocus);
        Object->AddSlot().AutoHeight().Padding(0,6,0,0)[SNew(SBox).HeightOverride(30)[ChargerFocus]];
        auto Related=Button(TEXT("ui:related-vehicle"),[this]{const FString Id=OccupantOfBay(SelectedInteriorBay());return Id.IsEmpty()?TEXT("当前无关联车辆"):TEXT("查看关联车辆  ↗");},30,11);
        Related->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&InteriorItem(TEXT("bays"),L->InteriorSelection).IsValid()?EVisibility::Visible:EVisibility::Collapsed;}));
        Object->AddSlot().AutoHeight().Padding(0,7,0,0)[Related];
        auto Events=Text([this]{auto*L=Lab();auto Vehicle=L?InteriorItem(TEXT("vehicles"),L->InteriorSelection):nullptr;if(!Vehicle)return FString();return TEXT("会话事件时间\n\n到站  ")+EventTime(Number(Vehicle,TEXT("arrival_min")))+TEXT("\n入位  ")+EventTime(Number(Vehicle,TEXT("enter_min")))+TEXT("\n开始  ")+EventTime(Number(Vehicle,TEXT("start_min")))+TEXT("\n完成  ")+EventTime(Number(Vehicle,TEXT("end_min")))+TEXT("\n离场  ")+EventTime(Number(Vehicle,TEXT("leave_min")));},11,Muted);
        Events->SetAutoWrapText(true);Events->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&InteriorItem(TEXT("vehicles"),L->InteriorSelection).IsValid()?EVisibility::Visible:EVisibility::Collapsed;}));Object->AddSlot().AutoHeight().Padding(0,16,0,0)[Events];
        Object->AddSlot().AutoHeight().Padding(0,12,0,0)[Text([this]{auto*L=Lab();return L?TEXT("编号 ")+L->InteriorSelection.ToUpper():FString();},9,Muted)];
        Object->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&(InteriorItem(TEXT("bays"),L->InteriorSelection).IsValid()||InteriorItem(TEXT("vehicles"),L->InteriorSelection).IsValid())?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight()[Object];
        auto Analysis=SNew(SVerticalBox);Heading(Analysis,TEXT("本站 · 排队与占位"));
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("正在充电"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("charging")),0)+TEXT(" 辆"):TEXT("—");})];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("排队等待"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("waiting")),0)+TEXT(" 辆"):TEXT("—");},Gold)];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("站内功率"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("power_kw")),1)+TEXT(" kW"):TEXT("—");})];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("已完成会话"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("completed")),0)+TEXT(" 次"):TEXT("—");})];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("空闲桩位"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("idle")),0)+TEXT(" 个"):TEXT("—");})];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("充毕仍占位"),[this]{auto*L=Lab();return L?Num(L->InteriorMetric(TEXT("postcharge")),0)+TEXT(" 辆"):TEXT("—");},Gold)];
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,10)[Row(TEXT("当前最长等待"),[this]{auto*L=Lab();return L&&L->InteriorMetric(TEXT("waiting"))>0?Num(L->InteriorMetric(TEXT("current_wait_max_min")))+TEXT(" 分钟"):TEXT("无等待");})];
        Heading(Analysis,TEXT("站点配置"));
        auto Layout=Text([this]{auto Detail=InteriorDetail();const TSharedPtr<FJsonObject>* Object=nullptr;TSharedPtr<FJsonObject> Config;
            if(Detail&&Detail->TryGetObjectField(TEXT("layout"),Object))Config=*Object;
            return FString::Printf(TEXT("快充 %.0f · 慢充 %.0f · 公交预留 %.0f\n排队容量 %.0f 辆 · 接电容量 %.0f kW"),Number(Config,TEXT("fast_count")),Number(Config,TEXT("slow_count")),Number(Config,TEXT("bus_bay_count")),Number(Config,TEXT("queue_capacity")),Number(Config,TEXT("grid_capacity_kw")));},10,Muted);
        Layout->SetAutoWrapText(true);Analysis->AddSlot().AutoHeight()[Layout];
        Heading(Analysis,TEXT("已完成会话 · 等待统计"));
        Analysis->AddSlot().AutoHeight().Padding(0,0,0,8)[Row(TEXT("平均等待"),[this]{auto*L=Lab();return L&&L->InteriorMetric(TEXT("completed"))>0?Num(L->InteriorMetric(TEXT("avg_wait_min")))+TEXT(" 分钟"):TEXT("暂无样本");})];
        Analysis->AddSlot().AutoHeight()[Row(TEXT("95% 等待时长"),[this]{auto*L=Lab();return L&&L->InteriorMetric(TEXT("completed"))>0?Num(L->InteriorMetric(TEXT("p95_wait_min")))+TEXT(" 分钟"):TEXT("暂无样本");})];
        Analysis->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return EVisibility::Visible;}));V->AddSlot().AutoHeight()[Analysis];
        auto Placement=Text([this]{auto*L=Lab();return L?L->PlacementLabel():FString();},10,Muted);Placement->SetAutoWrapText(true);V->AddSlot().AutoHeight().Padding(0,16,0,0)[Placement];
        auto Note=Text([this]{return TEXT("模拟来源：")+Field(InteriorDetail(),TEXT("source"),TEXT("合成离散事件模拟"));},10,Muted);Note->SetAutoWrapText(true);V->AddSlot().AutoHeight().Padding(0,16,0,0)[Note];
        return V;
    }
    FString SelectedInteriorBay()const{
        auto*L=Lab();if(!L)return TEXT("");if(InteriorItem(TEXT("bays"),L->InteriorSelection))return L->InteriorSelection;
        return Field(InteriorItem(TEXT("vehicles"),L->InteriorSelection),TEXT("bay_id"),TEXT(""));
    }
    FString InteriorSelectionInfo()const{
        auto*L=Lab();if(!L)return TEXT("加载站内模拟…");
        auto Bay=InteriorItem(TEXT("bays"),L->InteriorSelection);
        if(Bay){FString CurrentVehicle;
            for(const auto& Value:InteriorItems(TEXT("vehicles")))if(Value&&Value->Type==EJson::Object){auto Vehicle=Value->AsObject();
                if(Field(Vehicle,TEXT("bay_id"))==L->InteriorSelection&&Number(Vehicle,TEXT("enter_min"))<=L->Minute&&L->Minute<Number(Vehicle,TEXT("leave_min"))){CurrentVehicle=Field(Vehicle,TEXT("id"));break;}}
            auto Vehicle=InteriorItem(TEXT("vehicles"),CurrentVehicle);const float Power=Vehicle&&L->Minute>=Number(Vehicle,TEXT("start_min"))&&L->Minute<Number(Vehicle,TEXT("end_min"))?LabVehiclePower(Vehicle,L->Minute):0;
            return L->InteriorBayState(L->InteriorSelection)+(L->Moscow?TEXT("\n同一U编号两枪共享150kW"):TEXT(""))+TEXT("\n实际功率  ")+Num(Power,0)+TEXT(" kW\n额定功率  ")+Num(Number(Bay,TEXT("power_kw")),0)+TEXT(" kW\n\n")+(CurrentVehicle.IsEmpty()?TEXT("当前未停放车辆"):TEXT("关联车辆  ")+VehicleName(CurrentVehicle)+TEXT("\n预计释放  ")+EventTime(Number(Vehicle,TEXT("leave_min"))));}
        auto Vehicle=InteriorItem(TEXT("vehicles"),L->InteriorSelection);
        if(Vehicle){const float Battery=Number(Vehicle,TEXT("battery_kwh")),Energy=VehicleEnergy(Vehicle);const float Progress=Battery>0?Energy/Battery*100:0;
            const float Wait=FMath::Clamp((float)(L->Minute-Number(Vehicle,TEXT("arrival_min"))),0.f,(float)Number(Vehicle,TEXT("wait_min")));
            return VehicleCategory(Vehicle)+TEXT("\n阶段：")+L->InteriorVehicleState(L->InteriorSelection)+TEXT("\n桩位：")+BayName(InteriorItem(TEXT("bays"),Field(Vehicle,TEXT("bay_id"))))+TEXT("\n电量：")+Num(Energy)+TEXT(" / ")+Num(Battery,0)+TEXT(" kWh  (")+Num(Progress,0)+TEXT("%)\n本次补电：")+Num(FMath::Max(0.f,Energy-(float)Number(Vehicle,TEXT("initial_kwh"))))+TEXT(" / ")+Num(Number(Vehicle,TEXT("delivered_kwh")))+TEXT(" kWh\n会话功率：")+Num(LabVehiclePower(Vehicle,L->Minute),0)+TEXT(" kW\n已等待：")+Num(Wait)+TEXT(" 分钟");}
        return TEXT("点击充电桩、车辆或小标签，查看状态、功率、电量和事件时间。\n\n全站概览与排队区可快速切换观察位置。");
    }
    bool IsMoscow()const{return (Lab()&&Lab()->Moscow)||FParse::Param(FCommandLine::Get(),TEXT("LabMoscow"));}
    TSharedRef<SWidget> MakeHeader() {
        auto V=SNew(SVerticalBox);auto H=SNew(SHorizontalBox);
        H->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text([this]{return IsMoscow()?TEXT("MOSCOW / 充电网络仿真"):TEXT("HARBIN / 充电网络仿真");},18,Ink)];
        H->AddSlot().AutoWidth().Padding(8,0)[Button(TEXT("ui:plans"),[this]{auto*L=Lab();return L&&L->Moscow?L->ScenarioLabel()+TEXT(" ∨"):TEXT("建设方案 ∨");},30,11)];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("ui:years"),[this]{return IsMoscow()?TEXT("199站 / 347台 ∨"):TEXT("年份 ∨");},30,11)];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[SNew(SBox).WidthOverride(62)[Button(TEXT("ui:language"),[]{return LabEnglish()?TEXT("中文"):TEXT("EN");},30,11)]];
        H->AddSlot().AutoWidth()[Button(TEXT("fullscreen"),TEXT("全屏 F11"),30,11)];V->AddSlot().AutoHeight()[H];
        auto Metrics=SNew(SHorizontalBox);const TCHAR*Names[]={TEXT("请求服务率"),TEXT("电量服务率"),TEXT("当前等待"),TEXT("网购功率")};
        for(int I=0;I<4;I++)Metrics->AddSlot().AutoWidth().Padding(0,8,24,0)[Text([this,I,Names]{auto*L=Lab();if(!L||!L->Result)return FString(TEXT("准备数据…"));FString Value=I<2?Num(L->Result->GetObjectField(TEXT("summary"))->GetNumberField(I==0?TEXT("request_service_rate"):TEXT("energy_service_rate"))*100,2)+TEXT(" %"):Num(Total(I==2?TEXT("waiting"):TEXT("grid")),I==2?0:1)+(I==2?TEXT(" 辆"):TEXT(" kW"));return FString(Names[I])+TEXT("  ")+Value;},11,I<2?Mint:Ink)];
        Metrics->AddSlot().FillWidth(1).VAlign(VAlign_Bottom)[Text([this]{auto*L=Lab();return L?L->Status:TEXT("");},9,Muted)];V->AddSlot().AutoHeight()[Metrics];return V;
    }
    TSharedRef<SWidget> MakePrimaryNavigation(){auto H=SNew(SHorizontalBox);const TCHAR*Keys[]={TEXT("planning:open"),TEXT("ui:scene"),TEXT("ui:analysis"),TEXT("ui:experiment")};const TCHAR*Names[]={TEXT("规划"),TEXT("场景"),TEXT("分析"),TEXT("实验")};for(int I=IsMoscow()?0:1;I<4;I++)H->AddSlot().FillWidth(1).Padding(0,0,I<2?5:0,0)[Button(Keys[I],Names[I],32,10)];return H;}
    TSharedRef<SWidget> MakeContextStrip(){
        auto H=SNew(SHorizontalBox);H->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text([this]{auto*L=Lab();if(!L||!L->Result)return FString(TEXT("等待仿真结果…"));
            if(L->StationInterior)return L->Selected.ToUpper()+TEXT("  充电 ")+Num(L->InteriorMetric(TEXT("charging")),0)+TEXT(" 辆  ·  等待 ")+Num(L->InteriorMetric(TEXT("waiting")),0)+TEXT(" 辆  ·  功率 ")+Num(L->InteriorMetric(TEXT("power_kw")),1)+TEXT(" kW  ·  完成 ")+Num(L->InteriorMetric(TEXT("completed")),0)+TEXT(" 次");
            auto Summary=L->Result->GetObjectField(TEXT("summary"));return (L->Moscow?TEXT("整日事件结果  请求 "):TEXT("全区周服务率  请求 "))+Num(Summary->GetNumberField(TEXT("request_service_rate"))*100,1)+TEXT("%  /  电量 ")+Num(Summary->GetNumberField(TEXT("energy_service_rate"))*100,1)+TEXT("%  ·  当前等待 ")+Num(Total(TEXT("waiting")),1)+TEXT(" 次  ·  网购 ")+Num(Total(TEXT("grid")),1)+TEXT(" kW");},11,Ink)];
        H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)[Text([this]{if(IsMoscow())return TEXT("站内与全网共用事件 · 合成需求");return InInterior()?TEXT("本站合成模拟 · 独立于全网聚合"):TEXT("公共需求为聚合车流 · 连续代表周");},10,Gold)];return Card(H,FMargin(12,4));
    }
    TSharedRef<SWidget> MakePlanMenu(){auto V=SNew(SVerticalBox);if(IsMoscow()){const TCHAR*Keys[]={TEXT("baseline"),TEXT("peak_fixed"),TEXT("peak_balanced"),TEXT("outage")};const TCHAR*Names[]={TEXT("基准运行"),TEXT("高峰 · 原站"),TEXT("高峰 · 邻站引导"),TEXT("故障 · 邻站引导")};for(int I=0;I<4;I++)V->AddSlot().AutoHeight().Padding(0,0,0,6)[Button(FString(TEXT("plan:"))+Keys[I],Names[I],32,12)];return Card(V,FMargin(10));}const TCHAR*Keys[]={TEXT("plan:existing"),TEXT("plan:joint"),TEXT("plan:energy")};const TCHAR*Names[]={TEXT("现网诊断"),TEXT("联合新扩建"),TEXT("能源示范")};for(int I=0;I<3;I++)V->AddSlot().AutoHeight().Padding(0,0,0,I<2?6:0)[Button(Keys[I],Names[I],32,12)];return Card(V,FMargin(10));}
    TSharedRef<SWidget> MakeYearMenu(){auto V=SNew(SVerticalBox);if(IsMoscow()){V->AddSlot().AutoHeight()[Text(TEXT("199站 / 347台 / 694枪\n双枪共享150kW\n固定2026规划方案"),11,Muted)];return Card(V,FMargin(12));}const TCHAR*Keys[]={TEXT("root"),TEXT("y27"),TEXT("y28")};for(int I=0;I<3;I++)V->AddSlot().AutoHeight().Padding(0,0,0,I<2?6:0)[Button(FString(TEXT("year:"))+Keys[I],FString::FromInt(2026+I),32,12)];return Card(V,FMargin(10));}
    TSharedRef<SWidget> MakeLayerMenu(){
        auto V=SNew(SVerticalBox);V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("图层与统计口径"),14)];
        auto Maps=SNew(SHorizontalBox);const TCHAR*MapKeys[]={TEXT("map:region"),TEXT("map:demand"),TEXT("map:gap")};const TCHAR*MapNames[]={TEXT("功能分区"),TEXT("需求热力"),TEXT("未服务需求")};for(int I=0;I<3;I++)Maps->AddSlot().FillWidth(1).Padding(0,0,I<2?5:0,0)[Button(MapKeys[I],MapNames[I],32,11)];V->AddSlot().AutoHeight()[Maps];
        Heading(V,TEXT("统计时间与单位"));V->AddSlot().AutoHeight().Padding(0,0,0,7)[SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[Button(TEXT("heat-hour"),TEXT("当前小时"),32,11)]+SHorizontalBox::Slot().FillWidth(1)[Button(TEXT("heat-day"),TEXT("当日累计"),32,11)]];
        V->AddSlot().AutoHeight()[SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[Button(TEXT("heat-count"),TEXT("请求次数"),32,11)]+SHorizontalBox::Slot().FillWidth(1)[Button(TEXT("heat-energy"),TEXT("需求电量"),32,11)]];
        Heading(V,TEXT("显示内容"));auto Toggles=SNew(SHorizontalBox);const TCHAR*Keys[]={TEXT("traffic"),TEXT("grid"),TEXT("boundaries")};const TCHAR*Names[]={TEXT("车流"),TEXT("电网"),TEXT("分区边界")};for(int I=0;I<3;I++)if(!(IsMoscow()&&I==1))Toggles->AddSlot().FillWidth(1).Padding(0,0,I<2?5:0,0)[Button(Keys[I],Names[I],32,11)];V->AddSlot().AutoHeight()[Toggles];
        auto Canopy=Button(TEXT("interior:canopy"),[this]{auto*L=Lab();return L&&L->InteriorCanopy?TEXT("顶棚 · 显示"):TEXT("顶棚 · 隐藏");},32,11);Canopy->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,8,0,0)[Canopy];
        auto Note=Text([this]{auto*L=Lab();return !L||L->MapMode==TEXT("region")?FString(TEXT("分区配色对应三类功能大区；虚线为情景电网。")):TEXT("蓝灰 0 → 金黄 → 红 ")+Num(L->HeatMaximum(),2)+(L->HeatEnergy?TEXT(" kWh"):TEXT(" 次"))+TEXT("，整周固定色标。");},10,Muted);Note->SetAutoWrapText(true);V->AddSlot().AutoHeight().Padding(0,10,0,0)[Note];return Card(V,FMargin(14));
    }
    TSharedRef<SWidget> MakeCameraMenu(){
        auto V=SNew(SVerticalBox);V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("镜头与演示"),14)];
        auto Interior=SNew(SVerticalBox);Interior->AddSlot().AutoHeight().Padding(0,0,0,6)[Button(TEXT("interior:entry"),TEXT("充电区特写"),32,12)];Interior->AddSlot().AutoHeight().Padding(0,0,0,6)[Button(TEXT("interior:queue"),TEXT("排队区镜头"),32,12)];Interior->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Interior];
        auto Bus=Button(TEXT("bus"),TEXT("H01 公交跟随"),32,12);Bus->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()||IsMoscow()?EVisibility::Collapsed:EVisibility::Visible;}));V->AddSlot().AutoHeight().Padding(0,0,0,6)[Bus];
        V->AddSlot().AutoHeight().Padding(0,0,0,6)[Button(TEXT("tour"),TEXT("自动讲解"),32,12)];V->AddSlot().AutoHeight()[Button(TEXT("fullscreen"),TEXT("全屏 F11"),32,12)];return Card(V,FMargin(14));
    }
    TSharedRef<SWidget> MakeLeft() {
        auto V=SNew(SVerticalBox);auto Tabs=SNew(SHorizontalBox);const TCHAR*Groups[]={TEXT("sites"),TEXT("regions"),TEXT("bus")};const TCHAR*Labels[]={TEXT("站点"),TEXT("片区"),TEXT("公交")};for(int I=0;I<(IsMoscow()?2:3);I++)Tabs->AddSlot().FillWidth(1).Padding(0,0,I<2?5:0,0)[Button(FString(TEXT("ui:objects-"))+Groups[I],Labels[I],30,11)];V->AddSlot().AutoHeight().Padding(0,0,0,12)[Tabs];
        auto Sites=SNew(SVerticalBox);Sites->AddSlot().AutoHeight().Padding(0,0,0,10)[Text(TEXT("已投运站点直接进入站内"),11,Muted)];
        for(int I=0;I<(IsMoscow()?199:6);I++){const FString Id=FString::Printf(TEXT("s%d"),I);Sites->AddSlot().AutoHeight().Padding(0,0,0,7)[Button(TEXT("site:")+Id,[this,Id]{auto*L=Lab();return (IsMoscow()?FString::Printf(TEXT("MOS %03d"),FCString::Atoi(*Id.Mid(1))+1):Id.ToUpper())+TEXT("\n")+(L?L->SiteState(Id):TEXT("加载"));},46,11)];}
        Sites->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return DirectoryGroup==TEXT("sites")?EVisibility::Visible:EVisibility::Collapsed;}));
        auto Regions=SNew(SVerticalBox);for(int R=0;R<3;R++){
            Regions->AddSlot().AutoHeight().Padding(0,0,0,5)[Button(FString::Printf(TEXT("region:%d"),R),(IsMoscow()?FString::Printf(TEXT("显示纬度带 %02d"),R+1):FString::Printf(TEXT("功能大区 %02d"),R+1)),30,11)];auto Cells=SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5,5));
            for(int I=0;I<12;I++)Cells->AddSlot()[SNew(SBox).WidthOverride(84).Visibility_Lambda([this,I,R]{auto*L=Lab();if(!L||!L->Scene)return EVisibility::Collapsed;for(const auto&Z:L->Scene->GetArrayField(TEXT("zones")))if(Z->AsObject()->GetIntegerField(TEXT("id"))==I)return Z->AsObject()->GetIntegerField(TEXT("region"))==R?EVisibility::Visible:EVisibility::Collapsed;return EVisibility::Collapsed;})[Button(FString::Printf(TEXT("cell:%d"),I),FString::Printf(TEXT("└ 小区 %02d"),I),28,10)]];
            Regions->AddSlot().AutoHeight().Padding(10,0,0,9)[Cells];
        }
        Regions->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return DirectoryGroup==TEXT("regions")?EVisibility::Visible:EVisibility::Collapsed;}));
        auto Buses=SNew(SVerticalBox);Buses->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("独立公交班次与电量模型"),11,Muted)];Buses->AddSlot().AutoHeight()[Button(TEXT("bus"),TEXT("H01 电动公交 · 跟随"),38,12)];Buses->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return DirectoryGroup==TEXT("bus")?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[SNew(SOverlay)+SOverlay::Slot()[Sites]+SOverlay::Slot()[Regions]+SOverlay::Slot()[Buses]]];return V;
    }
    TSharedRef<SWidget> MakeToolbar() {
        auto H=SNew(SHorizontalBox);

        auto Station=Button(TEXT("interior:overview"),TEXT("全景"),30,11);Station->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));H->AddSlot().AutoWidth().Padding(6,0,0,0)[Station];
        auto Exit=Button(TEXT("interior:exit"),TEXT("返回城市"),30,11);Exit->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Visible:EVisibility::Collapsed;}));H->AddSlot().AutoWidth().Padding(6,0,0,0)[Exit];
        auto Overview=Button(TEXT("overview"),TEXT("总览"),30,11);Overview->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return InInterior()?EVisibility::Collapsed:EVisibility::Visible;}));H->AddSlot().AutoWidth().Padding(6,0,0,0)[Overview];
        H->AddSlot().AutoWidth().Padding(6,0,0,0)[Button(TEXT("ui:layers"),TEXT("图层 ∨"),30,11)];H->AddSlot().AutoWidth().Padding(6,0,0,0)[Button(TEXT("ui:camera"),TEXT("镜头 ∨"),30,11)];
        return H;
    }
    FString ContextTitle()const {auto*L=Lab();if(!L)return TEXT("运行状态");if(L->SelectionKind==TEXT("bus"))return TEXT("H01 电动公交");if(L->SelectionKind==TEXT("site"))return L->Selected.ToUpper()+TEXT("  充电站");if(L->Cell>=0)return FString::Printf(TEXT("小区 %02d  需求与去向"),L->Cell);if(L->Region>=0)return FString::Printf(TEXT("大区 %02d  服务分担"),L->Region+1);return TEXT("全片区  运行总览");}
    float Total(const FString&Field)const {auto*L=Lab();if(!L||!L->Result)return 0;float V=0;for(const auto&P:L->Result->GetObjectField(TEXT("sites"))->Values)V+=L->Sample(P.Key,Field);return V;}
    bool ShowConstruction()const{auto*L=Lab();return L&&(L->DetailTab==TEXT("build")||(L->SelectionKind==TEXT("site")&&!L->SiteOperational(L->Selected)));}
    bool ShowOperation()const{auto*L=Lab();return L&&L->SelectionKind!=TEXT("bus")&&!ShowConstruction();}
    TSharedRef<SWidget> MakeRight() {
        auto V=SNew(SVerticalBox);
        V->AddSlot().AutoHeight().Padding(0,0,0,6)[Text([this]{return ContextTitle();},17)];
        auto Enter=Button(TEXT("interior:enter"),[this]{auto*L=Lab();return L&&L->SiteOperational(L->Selected)?L->StationDetail?FString(TEXT("进入站内")):FString(TEXT("站内数据加载中")):FString(TEXT("尚未投运"));},36,12);
        Enter->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->SelectionKind==TEXT("site")?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Enter];
        V->AddSlot().AutoHeight().Padding(0,0,0,14)[Text([this]{auto*L=Lab();if(!L)return FString();return L->SelectionKind==TEXT("site")?L->SiteState(L->Selected)+TEXT("  /  ")+L->WindowLabel():L->SelectionKind==TEXT("bus")?L->BusState:L->DetailTab==TEXT("energy")?FString(TEXT("能源统计范围：全片区")):L->WindowLabel()+TEXT("  /  需求发生地统计");},10,Mint)];
        auto Tabs=SNew(SHorizontalBox);const TCHAR* Keys[]={TEXT("flow"),TEXT("energy"),TEXT("build")};const TCHAR* Labels[]={TEXT("需求"),TEXT("能源"),TEXT("建设")};
        for(int I=0;I<(IsMoscow()?2:3);I++)Tabs->AddSlot().FillWidth(1).Padding(0,0,5,0)[Button(FString(TEXT("detail:"))+Keys[I],Labels[I],32,11)];
        Tabs->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return EVisibility::Visible;}));
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Tabs];
        auto Metrics=SNew(SBox).HeightOverride_Lambda([this]{return IsMoscow()&&Lab()->DetailTab==TEXT("energy")?80.f:162.f;})[SNew(SMetricGrid).World(World.Get())];
        Metrics->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowOperation()?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Metrics];
        auto Info=Text([this]{auto*L=Lab();if(!L)return FString();if(L->SelectionKind==TEXT("site")&&ShowConstruction())return (L->SiteOperational(L->Selected)?TEXT("逐年投运设备与接电能力\n\n"):TEXT("尚未投运 · 不显示零值运行图\n\n"))+L->ConstructionSummary(L->Selected);return ContextInfo();},11,Ink);Info->SetAutoWrapText(true);
        Info->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return ShowConstruction()||Lab()&&Lab()->SelectionKind==TEXT("bus")?EVisibility::Visible:EVisibility::Collapsed;}));
        V->AddSlot().AutoHeight().Padding(0,8,0,10)[Info];
        auto Diagram=SNew(SBox).HeightOverride(146)[SNew(SEnergyFlow).World(World.Get())];
        Diagram->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return !IsMoscow()&&ShowOperation()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,8,0,0)[Diagram];
        auto AvailableEnergy=Text(TEXT("电网输入 → 充电负荷\n输入含效率损耗和站用电。未提供馈线、光伏与储能数据。"),10,Muted);AvailableEnergy->SetAutoWrapText(true);
        AvailableEnergy->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return IsMoscow()&&ShowOperation()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,8,0,0)[AvailableEnergy];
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
        Feeders->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{return !IsMoscow()&&ShowOperation()&&Lab()->DetailTab==TEXT("energy")?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight()[Feeders];
        auto BusPanel=SNew(SVerticalBox);BusPanel->AddSlot().AutoHeight()[Text([this]{auto*L=Lab();return L&&L->Result?(L->Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible"))?TEXT("班次与补电条件通过"):TEXT("公交班次存在冲突")):TEXT("");},11,Mint)];
        auto BusText=Text([this]{return BusInfo();},11,Muted);BusText->SetAutoWrapText(true);BusPanel->AddSlot().AutoHeight().Padding(0,8,0,0)[BusText];
        BusPanel->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]{auto*L=Lab();return L&&L->Result&&(L->SelectionKind==TEXT("bus")||!L->Result->GetObjectField(TEXT("bus"))->GetBoolField(TEXT("feasible")))?EVisibility::Visible:EVisibility::Collapsed;}));V->AddSlot().AutoHeight().Padding(0,12,0,0)[BusPanel];
        auto Note=Text(TEXT("运行参数为情景设定 · 公共需求为聚合车流"),10,Muted);Note->SetAutoWrapText(true);V->AddSlot().AutoHeight().Padding(0,16,0,0)[Note];
        return V;
    }
    FString ContextInfo()const {
        auto*L=Lab();if(!L||!L->Result)return TEXT("加载数据…");
        if(L->SelectionKind==TEXT("bus"))return L->BusState+TEXT("\n演示线路 H01  ·  每日四班\n车辆电量由班次与补电安排计算\n班次间停场位置为示意\n右键旋转 / 滚轮缩放 / 总览退出跟随");
        if(L->SelectionKind==TEXT("site")){
            auto S=L->Result->GetObjectField(TEXT("sites"))->GetObjectField(L->Selected);auto A=S->GetObjectField(TEXT("assets"));auto Guns=A->GetObjectField(TEXT("guns"));
            if(L->DetailTab==TEXT("build"))return S->GetStringField(TEXT("construction_state"))+TEXT("\n")+FString::Printf(TEXT("投运慢充  %.0f 把   ·   快充  %.0f 把\n接电容量  %.0f kW\n储能模块  %.0f   ·   光伏模块  %.0f\n切换顶部年份查看施工与投运"),Guns->GetNumberField(TEXT("slow")),Guns->GetNumberField(TEXT("fast")),A->GetNumberField(TEXT("grid_capacity")),A->GetNumberField(TEXT("ess")),A->GetNumberField(TEXT("pv")));
            if(L->DetailTab==TEXT("energy"))return FString::Printf(TEXT("充电负荷  %.1f kW\n网购功率  %.1f kW   ·   光伏  %.1f kW\n储能电量  %.1f kWh\n充电 / 放电  %.1f / %.1f kW"),L->Sample(L->Selected,TEXT("ev")),L->Sample(L->Selected,TEXT("grid")),L->Sample(L->Selected,TEXT("pv")),L->Sample(L->Selected,TEXT("soc")),L->Sample(L->Selected,TEXT("charge")),L->Sample(L->Selected,TEXT("discharge")));
            return L->SiteState(L->Selected)+TEXT("  ·  ")+L->WindowLabel()+TEXT("\n")+FString::Printf(TEXT("到站  %.2f 次   ·   完成  %.2f 次\n当前等待量  %.2f 次\n等效占枪  %.2f   ·   公交预留  %.0f\n完成电量  %.2f kWh"),L->WindowSum(L->Selected,TEXT("arrivals")),L->WindowSum(L->Selected,TEXT("completed")),L->Sample(L->Selected,TEXT("waiting")),L->Sample(L->Selected,TEXT("public_occupied")),L->Sample(L->Selected,TEXT("bus_reserved")),L->WindowSum(L->Selected,TEXT("completed_kwh")));
        }
        if(L->Cell>=0){auto Z=L->Result->GetObjectField(TEXT("zones"))->GetObjectField(FString::FromInt(L->Cell));FString Dest;
            for(const auto&P:Z->GetObjectField(TEXT("destinations"))->Values)Dest+=P.Key.ToUpper()+TEXT("  ")+Num(P.Value->AsNumber())+TEXT(" 次\n");
            return (L->Moscow?TEXT("整日请求 "):TEXT("整周请求 "))+Num(Z->GetNumberField(TEXT("demand")))+TEXT(" 次\n已服务 ")+Num(Z->GetNumberField(TEXT("served")))+TEXT(" 次\n服务去向\n")+Dest;
        }
        if(L->Region>=0){float Values[3]={};for(const auto&V:L->Result->GetArrayField(TEXT("cross_region"))){const auto&A=V->AsArray();if((int)A[0]->AsNumber()==L->Region)Values[(int)A[1]->AsNumber()]+=A[2]->AsNumber();}
            return TEXT("本区发出的整周服务请求\n\n")+FString::Printf(TEXT("→ 大区 01    %.2f 次\n→ 大区 02    %.2f 次\n→ 大区 03    %.2f 次"),Values[0],Values[1],Values[2]);
        }
        if(L->Moscow){auto S=L->Result->GetObjectField(TEXT("mos_summary"));return FString::Printf(TEXT("固定建设 199站 / 347台 / 694枪\n合成请求 %.0f · 完成 %.0f\n交付直流电量 %.1f kWh\n已接纳会话 P95等待 %.2f分\n2503网格聚合为12显示片区\nOD近15分钟出发；非实测轨迹"),S->GetNumberField(TEXT("requests")),S->GetNumberField(TEXT("completed")),S->GetNumberField(TEXT("delivered_dc_kwh")),S->GetNumberField(TEXT("wait_p95_min")));}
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
        H->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("play"),[this]{return Lab()&&Lab()->Playing?TEXT("暂停回放"):TEXT("播放回放");},30,11)];
        H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,18,0)[Text([this]{auto*L=Lab();return L?FString(L->Minute<1440?TEXT("当日 "):TEXT("次日 "))+Clock(L->Minute):TEXT("");},13,Ink)];
        H->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("speed"),[this]{auto*L=Lab();return L?Num(L->Speed,0)+TEXT(" 分/秒"):TEXT("");},30,11)];
        H->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("time:540"),TEXT("早高峰 09:00"),30,10)];
        H->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("time:1080"),TEXT("晚高峰 18:00"),30,10)];
        auto TimeEntry=SNew(SEditableTextBox).Font(Font(11)).ForegroundColor(Ink).BackgroundColor(C(0x202526)).Padding(FMargin(8,4)).Text_Lambda([this]{return Txt(Lab()?Clock(Lab()->Minute):TEXT("09:00"));})
            .OnTextCommitted_Lambda([this](const FText&T,ETextCommit::Type Commit){if(Commit!=ETextCommit::OnEnter)return;TArray<FString>A;T.ToString().ParseIntoArray(A,TEXT(":"));if(A.Num()!=2||!A[0].IsNumeric()||!A[1].IsNumeric())return;int H=FCString::Atoi(*A[0]),M=FCString::Atoi(*A[1]);if(H>=0&&H<24&&M>=0&&M<60)Dispatch(FString::Printf(TEXT("time:%d"),H*60+M));});
        if(CaptureAcceptanceControls)Controls.FindOrAdd(TEXT("replay:time-entry")).Add(TimeEntry);
        H->AddSlot().AutoWidth().Padding(0,0,12,0)[SNew(SBox).WidthOverride(80).HeightOverride(30)[TimeEntry]];
        H->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text([this]{return IsMoscow()?TEXT("24h到站 + 6h排空 · 拖动时间轴查看同一事件状态"):TEXT("代表周回放 · 拖动时间轴查看状态");},10,Muted)];V->AddSlot().AutoHeight()[H];
        auto Progress=SNew(SSlider).Style(&SliderStyle).SliderBarColor(C(0x596463)).SliderHandleColor(Mint).IsFocusable(false)
            .Value_Lambda([this]{auto*L=Lab();return L?(L->Moscow?L->Minute/(L->Horizon()-.01f):FMath::Fmod(L->Minute,1440.f)/1439.99f):0.f;})
            .Locked_Lambda([this]{return !Lab()||Lab()->Busy;}).OnValueChanged_Lambda([this](float X){if(auto*L=Lab()){L->Playing=false;L->SetMinute(L->Moscow?X*(L->Horizon()-.01f):FMath::FloorToInt(L->Minute/1440)*1440+X*1439.99f);}});
        if(CaptureAcceptanceControls)Controls.FindOrAdd(TEXT("replay:progress")).Add(Progress);ReplayProgress=Progress;
        V->AddSlot().AutoHeight().Padding(0,10,0,4)[SNew(SBox).HeightOverride(18)[Progress]];auto Ticks=SNew(SHorizontalBox);
        for(int I=0;I<(IsMoscow()?6:7);I++)Ticks->AddSlot().FillWidth(1).HAlign(I==0?HAlign_Left:I==(IsMoscow()?5:6)?HAlign_Right:HAlign_Center)[Text([this,I]{return FString::Printf(TEXT("%02d:00"),I*(IsMoscow()?6:4));},9,Muted)];
        V->AddSlot().AutoHeight()[Ticks];return Card(V,FMargin(14,10));
    }
    TSharedRef<SWidget> MakeReplayMenu(){
        auto V=SNew(SVerticalBox);V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("回放设置"),12,Ink)];
        auto DaysRow=SNew(SHorizontalBox);const TCHAR*Days[]={TEXT("一"),TEXT("二"),TEXT("三"),TEXT("四"),TEXT("五"),TEXT("六"),TEXT("日")};
        for(int D=0;D<(IsMoscow()?2:7);D++)DaysRow->AddSlot().FillWidth(1).Padding(0,0,D<6?4:0,0)[Button(FString::Printf(TEXT("day:%d"),D),Days[D],28,10)];
        V->AddSlot().AutoHeight().Padding(0,0,0,10)[DaysRow];
        V->AddSlot().AutoHeight().Padding(0,0,0,10)[SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("播放速度"),11,Muted)]+SHorizontalBox::Slot().AutoWidth()[Button(TEXT("speed"),[this]{auto*L=Lab();return L?Num(L->Speed,0)+TEXT(" 分/秒"):TEXT("");},28,11)]];
        auto TimeEntry=SNew(SEditableTextBox).Font(Font(11)).ForegroundColor(Ink).BackgroundColor(C(0x202526)).Padding(FMargin(8,4))
            .Text_Lambda([this]{auto*L=Lab();return Txt(L?Clock(L->Minute):TEXT("09:00"));})
            .OnTextCommitted_Lambda([this](const FText& T,ETextCommit::Type Commit){if(Commit!=ETextCommit::OnEnter)return;TArray<FString> Parts;T.ToString().ParseIntoArray(Parts,TEXT(":"));
                if(Parts.Num()!=2||!Parts[0].IsNumeric()||!Parts[1].IsNumeric())return;const int Hour=FCString::Atoi(*Parts[0]),Minute=FCString::Atoi(*Parts[1]);if(Hour>=0&&Hour<24&&Minute>=0&&Minute<60)Dispatch(FString::Printf(TEXT("time:%d"),Hour*60+Minute));});
        if(CaptureAcceptanceControls)Controls.FindOrAdd(TEXT("replay:time-entry")).Add(TimeEntry);
        V->AddSlot().AutoHeight().Padding(0,0,0,10)[SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("跳转时刻"),11,Muted)]+SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(96).HeightOverride(30)[TimeEntry]]];
        V->AddSlot().AutoHeight()[Button(TEXT("time:540"),TEXT("跳至早高峰 09:00"),28,11)];
        V->AddSlot().AutoHeight().Padding(0,9,0,0)[Text(TEXT("输入 HH:MM 后按回车 · 进度条支持拖动"),9,Muted)];
        return Card(V,FMargin(14,12));
    }
    TSharedRef<SWidget> MakeExperiment(){auto V=SNew(SVerticalBox);if(IsMoscow()){
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("199站固定方案 / 同一事件模型"),13)];auto H=SNew(SHorizontalBox);
        const TCHAR*Ids[]={TEXT("baseline"),TEXT("peak_fixed"),TEXT("peak_balanced"),TEXT("outage")};const TCHAR*Labels[]={TEXT("基准"),TEXT("高峰原站"),TEXT("邻站引导"),TEXT("故障引导")};
        for(int I=0;I<4;I++)H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(FString(TEXT("plan:"))+Ids[I],Labels[I])];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("run"),[this]{return Lab()&&Lab()->Busy?TEXT("计算中…"):TEXT("重新计算所选情景");})];
        H->AddSlot().AutoWidth()[Button(TEXT("cancel"),TEXT("取消"))];V->AddSlot().AutoHeight()[H];
        V->AddSlot().AutoHeight().Padding(0,10,0,0)[Text(TEXT("到站 → 排队/放弃 → 插枪 → 共享功率充电 → 占位 → 离场。高峰两情景使用相同请求，显示实际重算结果。"),10,Muted)];return Card(V,FMargin(18,14));}
        V->AddSlot().AutoHeight().Padding(0,0,0,12)[Text(TEXT("交互实验  /  固定建设方案，重新计算连续代表周"),13)];auto H=SNew(SHorizontalBox);
        H->AddSlot().AutoWidth()[Button(TEXT("demand-"),TEXT("−"))];H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)[Text([this]{auto*L=Lab();return TEXT("需求 × ")+Num(L?L->Multiplier:1);},12)];H->AddSlot().AutoWidth().Padding(0,0,16,0)[Button(TEXT("demand+"),TEXT("+"))];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("close"),[this]{auto*L=Lab();return L&&!L->Closed.IsEmpty()?TEXT("暂停 ")+L->Closed.ToUpper():TEXT("暂停所选站");})];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("pv"),TEXT("光伏"))];H->AddSlot().AutoWidth().Padding(0,0,18,0)[Button(TEXT("ess"),TEXT("储能"))];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("run"),[this]{auto*L=Lab();return L&&L->Busy?TEXT("计算中…"):TEXT("运行实验");})];
        H->AddSlot().AutoWidth().Padding(0,0,8,0)[Button(TEXT("cancel"),TEXT("取消"))];H->AddSlot().AutoWidth()[Button(TEXT("reset"),TEXT("恢复协调回放"))];V->AddSlot().AutoHeight()[H];
        V->AddSlot().AutoHeight().Padding(0,12,0,0)[Text([this]()->FString{auto*L=Lab();if(!L||!L->Result)return TEXT("");auto P=L->Result->GetObjectField(TEXT("parameters"));double M=1;P->TryGetNumberField(TEXT("multiplier"),M);return TEXT("当前显示结果：需求 × ")+Num(M)+TEXT("；参数修改需点击运行。暂停站点仅停止新请求，已在充电的会话继续。");},10,Muted)];return Card(V,FMargin(18,14));}
};
}
namespace { TWeakPtr<LabUI::SExhibit> ActiveLabInterface; TWeakPtr<LabUI::SPlanningCanvas> ActivePlanningInterface; TWeakPtr<LabUI::SFiveHost> ActiveFiveInterface; TWeakPtr<LabUI::SExploreCanvas> ActiveExploreInterface; TWeakPtr<LabUI::SVisualCanvas> ActiveVisualInterface; }
TSharedRef<SWidget> MakeLabInterface(UWorld*W){
    auto Interface=SNew(LabUI::SExhibit).World(W);ActiveLabInterface=Interface;
    auto Planning=SNew(LabUI::SPlanningHost).World(W);ActivePlanningInterface=Planning->Canvas;
    auto Five=SNew(LabUI::SFiveHost).World(W);ActiveFiveInterface=Five;
    auto Explore=SNew(LabUI::SExploreHost).World(W);ActiveExploreInterface=Explore->Canvas;
    auto Visual=SNew(LabUI::SVisualHost).World(W);ActiveVisualInterface=Visual->Canvas;
    Interface->SetVisibility(TAttribute<EVisibility>::CreateLambda([W]{auto*L=LabUI::Find(W);return L&&(L->PlanningView||L->FiveMode)?EVisibility::Collapsed:EVisibility::Visible;}));
    Planning->SetVisibility(TAttribute<EVisibility>::CreateLambda([W]{auto*L=LabUI::Find(W);return L&&L->PlanningView&&!L->FiveMode?EVisibility::Visible:EVisibility::Collapsed;}));
    Five->SetVisibility(TAttribute<EVisibility>::CreateLambda([W]{auto*L=LabUI::Find(W);return L&&L->FiveMode&&!L->ExploreMode?EVisibility::Visible:EVisibility::Collapsed;}));
    Explore->SetVisibility(TAttribute<EVisibility>::CreateLambda([W]{auto*L=LabUI::Find(W);return L&&L->ExploreMode&&(!L->VisualStory||L->FiveStep==3)?EVisibility::Visible:EVisibility::Collapsed;}));
    Visual->SetVisibility(TAttribute<EVisibility>::CreateLambda([W]{auto*L=LabUI::Find(W);return L&&L->VisualStory&&L->FiveStep!=3?EVisibility::Visible:EVisibility::Collapsed;}));
    return SNew(SOverlay)+SOverlay::Slot()[Interface]+SOverlay::Slot()[Planning]+SOverlay::Slot()[Five]+SOverlay::Slot()[Explore]+SOverlay::Slot()[Visual];
}
bool ClickVisualInterface(UWorld*W,const FString&Key){auto*L=LabUI::Find(W);if(L&&L->VisualStory&&L->FiveStep==3)return ClickExploreInterface(W,Key==TEXT("visual:blank")?TEXT("explore:resume"):Key);auto P=ActiveVisualInterface.Pin();return P&&P->PointerTest(Key);}
bool ClickExploreInterface(UWorld*W,const FString&Key){auto P=ActiveExploreInterface.Pin();return P&&P->PointerTest(Key);}
bool ClickFiveInterface(UWorld*W,int32 Step){auto P=ActiveFiveInterface.Pin();return P&&P->PointerTest(Step);}
bool ClickLabInterface(UWorld* World,const FString& Key){auto Interface=ActiveLabInterface.Pin();return Interface&&Interface->ClickForAcceptance(World,Key);}
bool HoverLabInterface(UWorld* World,const FString& Key){auto Interface=ActiveLabInterface.Pin();return Interface&&Interface->HoverForAcceptance(World,Key);}
bool DragLabInterface(UWorld* World,const FString& Key,float Normalized){auto Interface=ActiveLabInterface.Pin();return Interface&&Interface->DragForAcceptance(World,Key,Normalized);}

bool ClickPlanningInterface(UWorld*World,const FString&Key){auto P=ActivePlanningInterface.Pin();return P&&P->PointerTest(Key);}
bool DragPlanningInterface(UWorld*World,float Normalized){auto P=ActivePlanningInterface.Pin();return P&&P->PointerTest(TEXT("planning:seek"),Normalized);}
