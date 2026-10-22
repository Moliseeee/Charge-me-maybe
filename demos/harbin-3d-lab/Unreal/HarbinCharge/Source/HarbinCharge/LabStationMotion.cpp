#include "LabStationInterior.h"
#include "LabEvent.h"
#include "Components/SceneComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace {
float SmoothM(float X){X=FMath::Clamp(X,0.f,1.f);return X*X*(3-2*X);}
FTransform RoadPose(const TArray<FVector>& Control,float U){
    TArray<FVector> Points;Points.Add(Control[0]);
    for(int I=1;I<Control.Num()-1;++I){auto P=Control[I];float Cut=FMath::Min(220.f,float(FMath::Min(FVector::Distance(P,Control[I-1]),FVector::Distance(P,Control[I+1]))*.30));auto A=P+(Control[I-1]-P).GetSafeNormal()*Cut,B=P+(Control[I+1]-P).GetSafeNormal()*Cut;Points.Add(A);for(int J=1;J<=12;++J){float T=J/12.f;Points.Add((1-T)*(1-T)*A+2*T*(1-T)*P+T*T*B);}}
    Points.Add(Control.Last());float Length=0;for(int I=1;I<Points.Num();++I)Length+=FVector::Distance(Points[I-1],Points[I]);float Rem=FMath::Clamp(U,0.f,1.f)*Length;
    for(int I=1;I<Points.Num();++I){auto D=Points[I]-Points[I-1];float L=D.Size();if(Rem<=L||I==Points.Num()-1)return FTransform(D.Rotation(),FMath::Lerp(Points[I-1],Points[I],FMath::Clamp(Rem/FMath::Max(1.f,L),0.f,1.f)));Rem-=L;}return FTransform(FRotator::ZeroRotator,Points.Last());
}
void VisibleGun(USceneComponent* Root,bool Show){if(!Root)return;Root->SetVisibility(Show,true);TArray<USceneComponent*> Children;Root->GetChildrenComponents(true,Children);for(auto*C:Children)if(auto*M=Cast<UPrimitiveComponent>(C))M->SetCollisionEnabled(Show?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);}
}

FVector ALabStationInterior::VisualQueuePoint(const FLabInteriorSession& S,float T)const{
    const int BayIndex=FindBay(S.BayId),Lane=BayIndex>=0?BayIndex%2:int(GetTypeHash(S.Id)%2);
    float Ahead=0;
    for(const auto&O:Sessions){if(O.Id==S.Id||O.Arrive>S.Arrive||(O.Arrive==S.Arrive&&O.Id>S.Id))continue;int B=FindBay(O.BayId),OtherLane=B>=0?B%2:int(GetTypeHash(O.Id)%2);if(OtherLane!=Lane)continue;float End=O.WaitingOnly?O.Depart:O.Enter;if(End<=S.Arrive)continue;Ahead+=1-SmoothM((T-End)/.12f);}
    const FVector Front=QueuePositions.IsValidIndex(Lane)?QueuePositions[Lane]:FVector(500,-1200-Lane*320,0);
    return Front-FVector(Ahead*510,0,0);
}

FString ALabStationInterior::VisualVehicleStage(const FLabInteriorSession&S,float T)const{
    if(T<S.Arrive)return TEXT("approach");
    if(S.WaitingOnly)return T<S.Arrive+FMath::Min(.5f,(S.Depart-S.Arrive)*.3f)?TEXT("queue-arrival"):T<S.Depart?TEXT("queue"):TEXT("departing");
    if(T<S.Enter)return T<S.Arrive+FMath::Min(.5f,(S.Enter-S.Arrive)*.3f)?TEXT("queue-arrival"):TEXT("queue");
    if(T<S.ChargeStart-.07f)return TEXT("parking");
    if(T<S.ChargeStart)return TEXT("connecting");
    if(T<S.ChargeEnd)return TEXT("charging");
    if(T<S.Depart-.08f)return TEXT("complete-hold");
    if(T<S.Depart)return TEXT("disconnecting");
    return TEXT("departing");
}

FTransform ALabStationInterior::VisualVehiclePose(const FLabInteriorSession&S,float T)const{
    const int B=FindBay(S.BayId);const auto&Bay=Bays[B>=0?B:0];
    const FVector Gate(SiteWidth*.5f+240,0,0),Outside(SiteWidth*.5f+1900,0,0);
    if(T<S.Arrive)return RoadPose({Outside,Gate},SmoothM((T-(S.Arrive-.35f))/.35f));
    const bool Wait=S.WaitingOnly||S.Enter-S.Arrive>.0001f;
    auto QueueAt=[&](float Time){return VisualQueuePoint(S,Time);};
    if(S.WaitingOnly&&T>=S.Depart){auto Q=QueueAt(S.Depart);return RoadPose({Q,FVector(AccessCorridor,Q.Y,0),FVector(AccessCorridor,0,0),FVector(-SiteWidth*.5f-1900,0,0)},SmoothM((T-S.Depart)/(S.Exit-S.Depart)));}
    if(T<S.Enter||S.WaitingOnly){const float Join=FMath::Min(.5f,((S.WaitingOnly?S.Depart:S.Enter)-S.Arrive)*.3f);auto Q=QueueAt(T);if(T<S.Arrive+Join&&Join>.0001f){const float Bottom=SiteCenterY-SiteDepth*.5f+230,West=QueuePositions.IsEmpty()?-1200:QueuePositions.Last().X-540;return RoadPose({Gate,FVector(AccessCorridor,0,0),FVector(AccessCorridor,Bottom,0),FVector(West,Bottom,0),FVector(West,Q.Y,0),Q},SmoothM((T-S.Arrive)/Join));}return FTransform(FRotator::ZeroRotator,Q);}
    if(T<S.ChargeStart){auto Start=Wait?QueueAt(S.Enter):Gate;float DriveEnd=S.Enter+(S.ChargeStart-S.Enter)*.84f;auto Pose=RoadPose(Wait?TArray<FVector>{Start,FVector(AccessCorridor,Start.Y,0),FVector(AccessCorridor,0,0),FVector(Bay.Center.X,0,0),Bay.Center}:TArray<FVector>{Start,FVector(AccessCorridor,0,0),FVector(Bay.Center.X,0,0),Bay.Center},SmoothM((T-S.Enter)/FMath::Max(.001f,DriveEnd-S.Enter)));return Pose;}
    if(T<S.Depart)return FTransform(FRotator(0,Bay.Facing,0),Bay.Center);
    float U=(T-S.Depart)/FMath::Max(.001f,S.Exit-S.Depart);
    if(U<.30f)return FTransform(FRotator(0,Bay.Facing,0),FMath::Lerp(Bay.Center,FVector(Bay.Center.X,0,0),SmoothM(U/.30f)));
    auto Pose=RoadPose({FVector(Bay.Center.X,0,0),FVector(-SiteWidth*.5f-1900,0,0)},SmoothM((U-.30f)/.70f));auto R=Pose.Rotator();R.Yaw=Bay.Facing+FMath::FindDeltaAngleDegrees(Bay.Facing,180.f)*SmoothM((U-.30f)/.18f);Pose.SetRotation(R.Quaternion());return Pose;
}

void ALabStationInterior::UpdateVisualSimulation(float T){
    VisualMinute=T;if(Bays.IsEmpty())return;
    TArray<const FLabInteriorSession*> Active;TSet<FString> ActiveIds;
    for(const auto&S:Sessions)if(T>=S.Arrive-.35f&&T<S.Exit){Active.Add(&S);ActiveIds.Add(S.Id);}
    // Identity owns its render slot until it has left the view; queue reordering
    // never relabels another mesh as the selected car.
    TSet<int> Used;
    for(const auto*S:Active){int Slot=Vehicles.IndexOfByPredicate([&](const FLabInteriorVehicle&V){return V.Id==S->Id;});if(Slot<0)for(int I=0;I<Vehicles.Num();++I)if(!Used.Contains(I)&&!ActiveIds.Contains(Vehicles[I].Id)){Slot=I;break;}if(Slot<0||Used.Contains(Slot))continue;Used.Add(Slot);auto&V=Vehicles[Slot];
        if(V.Id!=S->Id){V.Id=S->Id;for(auto*PartMesh:V.Parts){PartMesh->ComponentTags.Reset();PartMesh->ComponentTags.Add(FName(*(TEXT("interior:vehicle:")+S->Id)));}if(V.BodyMaterial)V.BodyMaterial->SetVectorParameterValue(TEXT("Tint"),S->Color);}
        V.Root->SetRelativeTransform(VisualVehiclePose(*S,T));V.Root->SetVisibility(true,true);V.Visible=true;for(auto*PartMesh:V.Parts){PartMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);PartMesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);}
    }
    for(int I=0;I<Vehicles.Num();++I)if(!Used.Contains(I)){auto&V=Vehicles[I];V.Visible=false;V.Root->SetVisibility(false,true);for(auto*P:V.Parts)P->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
    int FillIndex=0;
    for(int I=0;I<Bays.Num();++I){auto&Bay=Bays[I];const FLabInteriorSession* Occupant=nullptr;for(const auto&S:Sessions)if(S.BayId==Bay.Id&&!S.WaitingOnly&&T>=S.Enter&&T<S.Depart){Occupant=&S;break;}
        FString State=TEXT("ready");float Soc=0,Power=0;
        if(Occupant){Soc=LabVehicleEnergy(Occupant->Record,T)/Occupant->BatteryKWh;Power=LabVehiclePower(Occupant->Record,T);State=T<Occupant->ChargeStart?TEXT("reserved"):T<Occupant->ChargeEnd?TEXT("charging"):TEXT("complete");}
        SetBayState(Bay,State,Soc,Power);
        if(Bay.ConnectedGun&&!VisualGunBase.Contains(Bay.Id))VisualGunBase.Add(Bay.Id,Bay.ConnectedGun->GetRelativeLocation());
        const bool Revealed=RevealedEquipment<0||I/2<RevealedEquipment;
        const bool Plug=Revealed&&Occupant&&T>=Occupant->ChargeStart-.07f&&T<Occupant->Depart;
        if(Bay.ConnectedCable)Bay.ConnectedCable->SetVisibility(Plug);
        VisibleGun(Bay.ConnectedGun,Plug);VisibleGun(Bay.DockedGun,Revealed&&!Plug);for(auto*C:Bay.RestingCables)if(C)C->SetVisibility(Revealed&&!Plug);
        if(Plug&&Bay.ConnectedGun){float Progress=T<Occupant->ChargeStart?SmoothM((T-(Occupant->ChargeStart-.07f))/.07f):T>Occupant->Depart-.08f?1-SmoothM((T-(Occupant->Depart-.08f))/.08f):1;Bay.ConnectedGun->SetRelativeLocation(VisualGunBase[Bay.Id]+FVector(0,-38*(1-Progress),0));}
        if(VisualSOCBars){const float Side=Bay.Facing>0?1.f:-1.f,GS=I%2==0?-1.f:1.f;auto P=Bay.Charger+FVector(GS*29,-Side*42,126+Soc*15);FTransform X(FRotator::ZeroRotator,P,Revealed?FVector(.30f,.025f,FMath::Max(.02f,Soc*.30f)):FVector::ZeroVector);if(FillIndex<VisualSOCBars->GetInstanceCount())VisualSOCBars->UpdateInstanceTransform(FillIndex,X,false,false,true);else VisualSOCBars->AddInstance(X);FillIndex++;}
    }
    if(VisualSOCBars)VisualSOCBars->MarkRenderStateDirty();
    for(auto*P:OwnedComponents)if(auto*Text=Cast<UTextRenderComponent>(P))Text->SetVisibility(false);
    UpdateSelectionFrame();
}

TSharedPtr<FJsonObject> ALabStationInterior::MotionEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetBoolField(TEXT("enabled"),VisualMotion);J->SetNumberField(TEXT("minute"),VisualMinute);int TextCount=0;for(auto*P:OwnedComponents)if(auto*T=Cast<UTextRenderComponent>(P))if(T->IsVisible())TextCount++;J->SetNumberField(TEXT("visible_text_components"),TextCount);
    if(VisualMotion&&!VisualMotionAudit){VisualMotionAudit=MakeShared<FJsonObject>();double MaxJump=0,HeroJump=0,HeroYaw=0;int Probes=0;for(const auto&S:Sessions){for(float T:{S.Arrive,S.Enter,S.ChargeStart,S.Depart}){auto A=VisualVehiclePose(S,T-.001f),B=VisualVehiclePose(S,T+.001f);double D=FVector::Distance(A.GetLocation(),B.GetLocation());MaxJump=FMath::Max(MaxJump,D);if(S.Id==TEXT("V03838")){HeroJump=FMath::Max(HeroJump,D);HeroYaw=FMath::Max(HeroYaw,double(FMath::Abs(FMath::FindDeltaAngleDegrees(A.Rotator().Yaw,B.Rotator().Yaw))));}Probes++;}}VisualMotionAudit->SetNumberField(TEXT("event_seam_probes"),Probes);VisualMotionAudit->SetNumberField(TEXT("max_displacement_over_0_12sec_cm"),MaxJump);VisualMotionAudit->SetNumberField(TEXT("hero_displacement_over_0_12sec_cm"),HeroJump);VisualMotionAudit->SetNumberField(TEXT("hero_yaw_over_0_12sec_deg"),HeroYaw);}if(VisualMotionAudit)J->SetObjectField(TEXT("continuity_audit"),VisualMotionAudit);
    TArray<TSharedPtr<FJsonValue>> Cars;
    for(const auto&V:Vehicles)if(V.Visible){auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("id"),V.Id);auto P=V.Root->GetRelativeLocation();R->SetArrayField(TEXT("local_cm"),{MakeShared<FJsonValueNumber>(P.X),MakeShared<FJsonValueNumber>(P.Y),MakeShared<FJsonValueNumber>(P.Z)});R->SetNumberField(TEXT("yaw"),V.Root->GetRelativeRotation().Yaw);for(const auto&S:Sessions)if(S.Id==V.Id){R->SetStringField(TEXT("stage"),VisualVehicleStage(S,VisualMinute));R->SetNumberField(TEXT("power_kw"),LabVehiclePower(S.Record,VisualMinute));R->SetNumberField(TEXT("soc"),LabVehicleEnergy(S.Record,VisualMinute)/S.BatteryKWh);R->SetNumberField(TEXT("arrival"),S.Arrive);R->SetNumberField(TEXT("enter"),S.Enter);R->SetNumberField(TEXT("start"),S.ChargeStart);R->SetNumberField(TEXT("end"),S.ChargeEnd);R->SetNumberField(TEXT("leave"),S.Depart);break;}Cars.Add(MakeShared<FJsonValueObject>(R));}
    J->SetArrayField(TEXT("vehicles"),Cars);return J;
}
