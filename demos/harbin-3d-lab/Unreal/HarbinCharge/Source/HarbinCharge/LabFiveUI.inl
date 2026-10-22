// Native scene annotations, with no selectable labels or transport controls.
class SFiveScene : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SFiveScene){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;SetVisibility(EVisibility::HitTestInvisible);}
    virtual FVector2D ComputeDesiredSize(float)const override{return {1280,720};}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&G,const FSlateRect&,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&,bool)const override{
        auto*L=Find(World.Get());if(!L||!L->FiveMode)return Layer;auto*PC=World->GetFirstPlayerController();int W,H;PC->GetViewportSize(W,H);if(W<=0||H<=0)return Layer;
        const auto S=G.GetLocalSize();auto Project=[&](FVector V,FVector2D&P){if(!PC->ProjectWorldLocationToScreen(V,P))return false;P*=FVector2D(S.X/W,S.Y/H);return P.X>-S.X&&P.X<S.X*2&&P.Y>-S.Y&&P.Y<S.Y*2;};
        auto Line=[&](FVector A,FVector B,FLinearColor C,float Thick){FVector2D X,Y;if(Project(A,X)&&Project(B,Y)){TArray<FVector2D>P{X,Y};FSlateDrawElement::MakeLines(O,Layer,G.ToPaintGeometry(),P,ESlateDrawEffect::None,C,true,Thick);}};
        const float T=L->FiveTime,Near=L->FiveStep==3?1-FMath::Clamp((T-41)/7,0.f,1.f):L->FiveStep==4?FMath::Clamp((T-54)/6,0.f,1.f):1;
        if(L->FiveStep==1&&T>3&&T<24){const float A=FMath::Min(1.f,(T-3)/5)*(1-FMath::Clamp((T-18)/6,0.f,1.f));int N=0;for(auto E:L->PlanningTree){if(N++>T*150)break;Line(L->PlanningCells[E.Key].Position,L->PlanningCells[E.Value].Position,FLinearColor(.35,.65,.66,A*.28f),.6f);}}
        if(L->FiveStep>0&&Near>.001){const float Reveal=L->FiveStep==1?FMath::Clamp((T-16)/12,0.f,1.f):1;for(int R=0;R<L->PlanningRegions.Num();++R)for(const auto&Ring:L->PlanningRegions[R].Rings){int Count=FMath::FloorToInt((Ring.Num()-1)*Reveal);for(int I=0;I<Count;++I)Line(Ring[I]+FVector(0,0,14000),Ring[I+1]+FVector(0,0,14000),PlanningColor(R).CopyWithNewOpacity(.78f*Near),R==L->FiveRegion?2.f:1.f);}}
        if(L->FiveStep==2||(L->FiveStep==3&&T<40)){FVector2D P;if(Project(L->PlanningCells[L->FiveSource].Position+FVector(0,0,22000),P)){TArray<FVector2D> Ring;for(int I=0;I<=48;++I){float A=I*2*PI/48;Ring.Add(P+FVector2D(FMath::Cos(A),FMath::Sin(A))*10);}FSlateDrawElement::MakeLines(O,Layer+1,G.ToPaintGeometry(),Ring,ESlateDrawEffect::None,Gold,true,2);}}
        return Layer+2;
    }
private:TWeakObjectPtr<UWorld>World;
};

class SFiveHost : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SFiveHost){} SLATE_ARGUMENT(UWorld*,World) SLATE_END_ARGS()
    void Construct(const FArguments&A){World=A._World;auto Root=SNew(SConstraintCanvas);auto Row=SNew(SHorizontalBox);
        const TCHAR*Names[]={TEXT("01  需求热力"),TEXT("02  大区划分"),TEXT("03  可达候选"),TEXT("04  选址定容"),TEXT("05  站点运行")};
        for(int I=0;I<5;++I){auto B=SNew(SFlatButton).Caption(FText::FromString(Names[I])).Size(12).Selected_Lambda([this,I]{auto*L=Find(World.Get());return L&&L->FiveStep==I;}).OnClicked_Lambda([this,I]{if(auto*L=Find(World.Get()))L->PlayFive(I);return FReply::Handled();});Buttons.Add(B);Row->AddSlot().FillWidth(1).Padding(I?5:0,0,I<4?5:0,0)[SNew(SBox).HeightOverride(46)[B]];}
        Root->AddSlot().Anchors(FAnchors(0,0,1,1)).Offset(FMargin(0))[SNew(SFiveScene).World(A._World)];
        Root->AddSlot().Anchors(FAnchors(.5,1)).Alignment(FVector2D(.5,1)).Offset(FMargin(0,-22,790,46))[Row];
        ChildSlot[SNew(SDPIScaler).DPIScale_Lambda([this]{return Scale;})[Root]];
    }
    virtual void Tick(const FGeometry&G,double Time,float Dt)override{SCompoundWidget::Tick(G,Time,Dt);auto S=G.GetLocalSize();Scale=FMath::Max(.1f,FMath::Min(S.X/1280.f,S.Y/720.f));if(auto*L=Find(World.Get())){
        auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("variant"),TEXT("five-button-cinematic"));J->SetNumberField(TEXT("interactive_count"),5);J->SetNumberField(TEXT("sliders"),0);J->SetNumberField(TEXT("panels"),0);J->SetNumberField(TEXT("narration"),0);TArray<TSharedPtr<FJsonValue>> A;
        for(int I=0;I<Buttons.Num();++I){auto R=MakeShared<FJsonObject>();auto B=Buttons[I]->GetCachedGeometry();auto P=G.AbsoluteToLocal(B.LocalToAbsolute(FVector2D::ZeroVector));auto Ext=B.GetLocalSize()*Scale;R->SetStringField(TEXT("key"),FString::Printf(TEXT("five:%d"),I));R->SetNumberField(TEXT("left"),P.X);R->SetNumberField(TEXT("top"),P.Y);R->SetNumberField(TEXT("width"),Ext.X);R->SetNumberField(TEXT("height"),Ext.Y);A.Add(MakeShared<FJsonValueObject>(R));}J->SetArrayField(TEXT("controls"),A);L->LayoutEvidence=J;}}
    virtual int32 OnPaint(const FPaintArgs&A,const FGeometry&G,const FSlateRect&R,FSlateWindowElementList&O,int32 Layer,const FWidgetStyle&W,bool Enabled)const override{
        int32 Top=SCompoundWidget::OnPaint(A,G,R,O,Layer,W,Enabled);auto*L=Find(World.Get());if(L&&Buttons.IsValidIndex(L->FiveStep)){auto B=Buttons[L->FiveStep]->GetCachedGeometry();auto P=G.AbsoluteToLocal(B.LocalToAbsolute(FVector2D(B.GetLocalSize().X*.25f,B.GetLocalSize().Y-4)));Surface(O,Top+1,G,P,FVector2D(B.GetLocalSize().X*.5f*Scale,2*Scale),Mint,FLinearColor::Transparent,1,0);}return Top+1;
    }
    bool PointerTest(int Step){auto*L=Find(World.Get());if(!L||!Buttons.IsValidIndex(Step))return false;auto B=Buttons[Step];auto G=B->GetCachedGeometry();auto P=G.LocalToAbsolute(G.GetLocalSize()*.5f);auto&App=FSlateApplication::Get();auto Window=App.FindWidgetWindow(B.ToSharedRef());if(!Window)return false;
        TSet<FKey>None,Pressed;Pressed.Add(EKeys::LeftMouseButton);const uint32 User=App.GetUserIndexForMouse(),Pointer=FSlateApplication::CursorPointerIndex;
        App.ProcessMouseMoveEvent(FPointerEvent(User,Pointer,P,P,None,EKeys::Invalid,0,FModifierKeysState()),false);
        bool A=App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),FPointerEvent(User,Pointer,P,P,Pressed,EKeys::LeftMouseButton,0,FModifierKeysState()));bool C=App.ProcessMouseButtonUpEvent(FPointerEvent(User,Pointer,P,P,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
        auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("key"),FString::Printf(TEXT("five:%d"),Step));J->SetBoolField(TEXT("dispatched"),A&&C);L->UIClickEvidence=J;UE_LOG(LogTemp,Display,TEXT("Five real Slate click %d handled=%d action=%s"),Step,A&&C,*L->LastAction);return A&&C&&L->LastAction==FString::Printf(TEXT("five:%d"),Step);
    }
private:TWeakObjectPtr<UWorld>World;TArray<TSharedPtr<SFlatButton>>Buttons;float Scale=1;
};
