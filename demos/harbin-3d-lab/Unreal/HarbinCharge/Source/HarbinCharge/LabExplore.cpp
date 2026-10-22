#include "LabWorld.h"
#include "LabInterface.h"
#include "LabStationInterior.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

namespace {
constexpr float Lengths[]={10,12,12,26,40};
float EaseE(float V){V=FMath::Clamp(V,0.f,1.f);return V*V*(3-2*V);}
float RangeE(float T,float A,float B){return EaseE((T-A)/(B-A));}
FLabFivePose MixE(const FLabFivePose&A,const FLabFivePose&B,float U){U=EaseE(U);FLabFivePose P;P.Focus=FMath::Lerp(A.Focus,B.Focus,U);P.Distance=FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(1.f,A.Distance)),FMath::Loge(FMath::Max(1.f,B.Distance)),U));P.Yaw=A.Yaw+FMath::FindDeltaAngleDegrees(A.Yaw,B.Yaw)*U;P.Pitch=FMath::Lerp(A.Pitch,B.Pitch,U);return P;}
FString RegionE(int I){return FString::Printf(TEXT("%c区"),'A'+I);}
float TimeE(const ALabWorld*L,int Candidate){int I=L->ExploreReachable.Find(Candidate);return L->ExploreTravel.IsValidIndex(I)?L->ExploreTravel[I]:-1;}
TSharedPtr<FJsonObject> VehicleE(const ALabWorld*L,const FString&Id){if(L->StationDetail)for(auto V:L->StationDetail->GetArrayField(TEXT("vehicles")))if(V->AsObject()->GetStringField(TEXT("id"))==Id)return V->AsObject();return nullptr;}
float PowerE(const TSharedPtr<FJsonObject>&V,float T){float P=0;if(V)for(auto S:V->GetArrayField(TEXT("segments"))){auto&A=S->AsArray();if(A[0]->AsNumber()<=T&&T<A[1]->AsNumber())P+=A[2]->AsNumber();}return P;}
TArray<float> ExploreCues(){return {3,9.9f,10.1f,17,21.9f,22.1f,28,33.9f,34.1f,38,43,49,54,57,59.9f,60.1f,66,74,84,94,99};}
}

void ALabWorld::LoadExplore(){
    TArray<uint8> Bytes;if(!FFileHelper::LoadFileToArray(Bytes,*(DataDir/TEXT("explore_reach.bin")))||Bytes.Num()<16||FMemory::Memcmp(Bytes.GetData(),"MOSRCH01",8)!=0){UE_LOG(LogTemp,Error,TEXT("Interactive reach data missing"));return;}
    uint32 Cells,Edges;FMemory::Memcpy(&Cells,Bytes.GetData()+8,4);FMemory::Memcpy(&Edges,Bytes.GetData()+12,4);if(Cells!=uint32(PlanningCells.Num())||int64(Bytes.Num())!=16+int64(Cells+1)*4+int64(Edges)*8)return;
    ExploreReachOffsets.SetNum(Cells+1);FMemory::Memcpy(ExploreReachOffsets.GetData(),Bytes.GetData()+16,(Cells+1)*4);
    if(ExploreReachOffsets[0]!=0||ExploreReachOffsets.Last()!=int32(Edges))return;
    for(int I=0;I<int(Cells);++I)if(ExploreReachOffsets[I]>ExploreReachOffsets[I+1])return;
    for(uint32 I=0;I<Edges;++I){const uint8*P=Bytes.GetData()+16+(Cells+1)*4+I*8;uint32 C;float T;FMemory::Memcpy(&C,P,4);FMemory::Memcpy(&T,P+4,4);if(C>=uint32(ChainCandidates.Num())||!FMath::IsFinite(T)||T>18.0001f||T<0)return;FLabChainEdge E;E.Dest=C;E.Travel=T;ExploreReachRecords.Add(E);}
    FString Text;if(FFileHelper::LoadFileToString(Text,*(DataDir/TEXT("explore_context.json"))))FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),ExploreContext);
    if(!ExploreContext){UE_LOG(LogTemp,Error,TEXT("Interactive context missing"));return;}
    VisualStory=!FParse::Param(FCommandLine::Get(),TEXT("LabExploreLegacy"))&&!FParse::Param(FCommandLine::Get(),TEXT("LabExploreQA"));
    ExploreMode=true;FiveRunning=true;FiveStep=0;FiveTime=0;FiveDuration=Lengths[0];FiveApproach=2;ExploreCurrent=FiveCity;ExploreWide=FiveCity;ExploreWide.Distance*=.92f;
    BuildExploreHeat();ExploreSource(FiveSource);for(auto*M:PlanningHeat)M->SetVisibility(false);for(auto*M:FiveMembership)M->SetVisibility(false);FiveMarkers->SetVisibility(false);
    if(auto*M=Cast<UMaterialInstanceDynamic>(FiveLinks->GetMaterial(0))){M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.08,.57,.49));M->SetScalarParameterValue(TEXT("Glow"),.75f);}if(auto*M=Cast<UMaterialInstanceDynamic>(FiveParticles->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Glow"),1.8f);
    UE_LOG(LogTemp,Display,TEXT("Interactive continuous story ready: %d complete reach edges"),ExploreReachRecords.Num());
    if(VisualStory)LoadVisualStory();
}

void ALabWorld::ExploreSource(int I){
    if(!PlanningCells.IsValidIndex(I))return;FiveSource=I;FiveRegion=PlanningCells[I].Region;ExploreReachable.Reset();ExploreTravel.Reset();ExploreChosen.Reset();FiveSourceEdges.Reset();FiveEdges.Reset();FiveChoices.Reset();
    if(ExploreReachOffsets.IsValidIndex(I+1))for(int J=ExploreReachOffsets[I];J<ExploreReachOffsets[I+1];++J){ExploreReachable.Add(ExploreReachRecords[J].Dest);ExploreTravel.Add(ExploreReachRecords[J].Travel);}
    double Best=-1;for(int J=0;J<ChainAllocation.Num();++J){auto&E=ChainAllocation[J];if(E.Cell==I){FiveSourceEdges.Add(J);ExploreChosen.AddUnique(E.Dest);FiveChoices.AddUnique(ChainStations[E.Dest].Candidate);if(E.Amount>Best){Best=E.Amount;FiveHero=E.Dest;}}}
    auto Options=ExploreReachable;Options.Sort([&](int A,int B){return TimeE(this,A)<TimeE(this,B);});for(int C:Options)if(FiveChoices.Num()<8&&ChainCandidates[C].Station<0)FiveChoices.AddUnique(C);for(int C:Options)if(FiveChoices.Num()<8)FiveChoices.AddUnique(C);
    FiveEdges=FiveSourceEdges;TArray<FVector>Points{PlanningCells[I].Position};for(int C:FiveChoices)Points.Add(ChainCandidates[C].Position);ExploreReachPose=FitFive(Points,76,56);ExploreReachPose.Distance=FMath::Max(500000.f,ExploreReachPose.Distance*1.18f);
    ExploreArea=ExploreReachPose;ExploreArea.Distance*=1.8f;ExploreArea.Pitch=62;ExploreArea.Yaw=84;
    TArray<FVector>Gather=Points;if(Best>=0)for(int J=0;J<ChainAllocation.Num();++J)if(ChainAllocation[J].Dest==FiveHero){FiveEdges.AddUnique(J);Gather.Add(PlanningCells[ChainAllocation[J].Cell].Position);}
    ExploreGatherPose=FitFive(Gather,76,55);ExploreGatherPose.Distance=FMath::Max(ExploreGatherPose.Distance,ExploreReachPose.Distance);
}

void ALabWorld::ExploreEnter(int S){
    if(!ChainStations.IsValidIndex(S))return;
    if(!FivePrepared||Selected!=ChainStations[S].Id){FivePrepared=false;StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);FiveHero=S;PrepareFiveInterior();}
    if(!FivePrepared)return;FiveHero=S;StationInterior=true;InteriorActor->SetActorHiddenInGame(false);InteriorActor->SetEquipmentReveal(ChainStations[S].Units);FiveEquipment=ChainStations[S].Units;
    if(VisualStory){HideCitySite(ChainStations[S].Id);InteriorActor->SetActorEnableCollision(true);}
    ExploreOperation.Reset();const auto&V=StationDetail->GetArrayField(TEXT("vehicles"));
    for(auto Row:V){auto R=Row->AsObject();if(R->GetStringField(TEXT("id"))==TEXT("V03838")){ExploreOperation=R;break;}if(!ExploreOperation&&R->GetNumberField(TEXT("wait_min"))>0&&R->GetStringField(TEXT("outcome"))==TEXT("completed"))ExploreOperation=R;}
    if(!ExploreOperation&&!V.IsEmpty())ExploreOperation=V[0]->AsObject();ExploreOpClock=0;
    if(ExploreOperation)SetMinute(ExploreOperation->GetNumberField(TEXT("arrival_min"))-.3);
}

void ALabWorld::ExploreAction(const FString&Key){
    LastAction=Key;ExploreFrom=ExploreCurrent;ExploreTransition=0;
    if(Key==TEXT("explore:resume")){
        if(ExploreReturn){const int Source=ExploreReturn->GetIntegerField(TEXT("source")),Hero=ExploreReturn->GetIntegerField(TEXT("hero"));const float Op=ExploreReturn->GetNumberField(TEXT("op"))+ExploreClock-ExploreReturn->GetNumberField(TEXT("clock"));ExploreSource(Source);FiveHero=Hero;FiveStep=ExploreReturn->GetIntegerField(TEXT("step"));FiveTime=ExploreReturn->GetNumberField(TEXT("time"));FiveDuration=Lengths[FiveStep];if(FiveStep>=4){ExploreEnter(Hero);ExploreOpClock=Op;}else{StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);}}
        ExploreInspect=false;ExploreReturning=true;ExploreKind.Reset();ExploreObject.Reset();ExploreCell=ExploreRegion=ExploreCandidate=ExploreStation=ExploreEdge=-1;return;
    }
    if(Key.StartsWith(TEXT("explore:step:"))){FiveStep=FMath::Clamp(FCString::Atoi(*Key.Mid(13)),0,4);FiveTime=0;FiveDuration=Lengths[FiveStep];ExploreInspect=false;ExploreReturning=true;ExploreKind.Reset();ExploreCell=ExploreRegion=ExploreCandidate=ExploreStation=ExploreEdge=-1;FiveRunning=true;ExploreReturn.Reset();if(FiveStep==4&&!ExploreChosen.IsEmpty())ExploreEnter(FiveHero);else{FiveEquipment=0;StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);}return;}
    if(!ExploreInspect){ExploreReturn=MakeShared<FJsonObject>();ExploreReturn->SetNumberField(TEXT("source"),FiveSource);ExploreReturn->SetNumberField(TEXT("hero"),FiveHero);ExploreReturn->SetNumberField(TEXT("step"),FiveStep);ExploreReturn->SetNumberField(TEXT("time"),FiveTime);ExploreReturn->SetNumberField(TEXT("op"),ExploreOpClock);ExploreReturn->SetNumberField(TEXT("clock"),ExploreClock);}
    ExploreInspect=true;ExploreReturning=false;
    auto Index=[&](const TCHAR*Prefix){return FCString::Atoi(*Key.Mid(FCString::Strlen(Prefix)));};
    if(Key.StartsWith(TEXT("explore:cell:"))){int I=Index(TEXT("explore:cell:"));if(!PlanningCells.IsValidIndex(I))return;ExploreCell=I;ExploreRegion=PlanningCells[I].Region;ExploreKind=TEXT("cell");ExploreSource(I);StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);TArray<FVector>P{PlanningCells[I].Position};for(auto E:FiveSourceEdges)P.Add(ChainStations[ChainAllocation[E].Dest].Position);ExploreTarget=FitFive(P,76,58);ExploreTarget.Distance=FMath::Max(ExploreTarget.Distance*1.3f,280000.f);}
    else if(Key.StartsWith(TEXT("explore:region:"))){int R=Index(TEXT("explore:region:"));if(!PlanningRegions.IsValidIndex(R))return;ExploreRegion=R;ExploreKind=TEXT("region");TArray<FVector>P;for(auto&C:PlanningCells)if(C.Region==R)P.Add(C.Position);ExploreTarget=FitFive(P,84,64);StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);}
    else if(Key.StartsWith(TEXT("explore:candidate:"))){int C=Index(TEXT("explore:candidate:"));if(!ChainCandidates.IsValidIndex(C))return;ExploreCandidate=C;ExploreStation=ChainCandidates[C].Station;ExploreKind=TEXT("candidate");TArray<FVector>P{PlanningCells[FiveSource].Position,ChainCandidates[C].Position};ExploreTarget=FitFive(P,76,58);ExploreTarget.Distance=FMath::Max(ExploreTarget.Distance*1.25f,260000.f);}
    else if(Key.StartsWith(TEXT("explore:edge:"))){int E=Index(TEXT("explore:edge:"));if(!ChainAllocation.IsValidIndex(E))return;ExploreEdge=E;ExploreKind=TEXT("edge");auto&A=ChainAllocation[E];ExploreCell=A.Cell;ExploreStation=A.Dest;TArray<FVector>P{PlanningCells[A.Cell].Position,ChainStations[A.Dest].Position};ExploreTarget=FitFive(P,76,56);ExploreTarget.Distance*=1.3f;}
    else if(Key.StartsWith(TEXT("explore:station:"))){int S=Index(TEXT("explore:station:"));if(!ChainStations.IsValidIndex(S))return;ExploreStation=S;ExploreKind=TEXT("station");TArray<FVector>P{ChainStations[S].Position};for(auto&E:ChainAllocation)if(E.Dest==S)P.Add(PlanningCells[E.Cell].Position);ExploreTarget=FitFive(P,76,57);ExploreTarget.Distance=FMath::Max(ExploreTarget.Distance,220000.f);}
    else if(Key.StartsWith(TEXT("explore:enter:"))){int S=Index(TEXT("explore:enter:"));ExploreEnter(S);if(!FivePrepared)return;ExploreStation=S;ExploreKind=TEXT("interior");ExploreTarget.Focus=InteriorActor->OverviewFocus();ExploreTarget.Distance=13000;ExploreTarget.Yaw=InteriorActor->GetActorRotation().Yaw-90;ExploreTarget.Pitch=56;}
    else if(Key.StartsWith(TEXT("explore:charger:"))||Key.StartsWith(TEXT("explore:vehicle:"))){const bool Car=Key.StartsWith(TEXT("explore:vehicle:"));ExploreKind=Car?TEXT("vehicle"):TEXT("charger");ExploreObject=Key.Mid(Car?16:16);if(!InteriorActor)return;ExploreTarget.Focus=Car?InteriorActor->VehicleFocus(ExploreObject):InteriorActor->ChargerFocus(ExploreObject)-FVector(0,0,20);ExploreTarget.Distance=Car?2600:1500;ExploreTarget.Yaw=InteriorActor->GetActorRotation().Yaw-105;ExploreTarget.Pitch=Car?32:20;InteriorActor->SetSelection(FString(Car?TEXT("interior:vehicle:"):TEXT("interior:charger:"))+ExploreObject);}
    else if(Key==TEXT("explore:queue")){ExploreKind=TEXT("queue");if(InteriorActor){ExploreTarget.Focus=InteriorActor->QueueFocus();ExploreTarget.Distance=5500;ExploreTarget.Yaw=InteriorActor->GetActorRotation().Yaw-90;ExploreTarget.Pitch=46;}}
    UE_LOG(LogTemp,Display,TEXT("Explore selection %s kind=%s"),*Key,*ExploreKind);
}

FLabFivePose ALabWorld::ExplorePose()const{
    if(ExploreInspect)return MixE(ExploreFrom,ExploreTarget,ExploreTransition/1.4f);
    FLabFivePose P=ExploreWide;const float T=FiveTime;
    if(FiveStep==0){auto B=ExploreWide;B.Distance*=.84f;P=MixE(ExploreWide,B,RangeE(T,4,10));}
    if(FiveStep==1){auto A=ExploreWide;A.Distance*=.84f;P=MixE(A,ExploreArea,RangeE(T,4,12));}
    if(FiveStep==2)P=MixE(ExploreArea,ExploreReachPose,RangeE(T,0,7));
    FLabFivePose Whole=ExploreReachPose;if(FivePrepared&&InteriorActor){Whole.Focus=InteriorActor->OverviewFocus();Whole.Distance=13000;Whole.Yaw=InteriorActor->GetActorRotation().Yaw-90;Whole.Pitch=55;}
    if(FiveStep>=3&&ExploreChosen.IsEmpty()&&!ExploreInspect)return ExploreReachPose;
    if(FiveStep==3){P=MixE(ExploreReachPose,ExploreGatherPose,RangeE(T,6,13));auto Centred=ExploreGatherPose;Centred.Focus=Whole.Focus;P=MixE(P,Centred,RangeE(T,16,19));if(T>=19)P=MixE(Centred,Whole,RangeE(T,19,23));}
    if(FiveStep==4&&FivePrepared&&ExploreOperation){const auto Car=ExploreOperation->GetStringField(TEXT("id")),Bay=ExploreOperation->GetStringField(TEXT("bay_id"));
        auto Gate=Whole;Gate.Focus=InteriorActor->EntryFocus();Gate.Distance=7200;Gate.Pitch=46;
        auto Queue=Whole;Queue.Focus=InteriorActor->VehicleFocus(Car);Queue.Distance=3200;Queue.Pitch=38;Queue.Yaw+=15;
        auto BayView=Queue;BayView.Focus=InteriorActor->BayFocus(Bay)-FVector(0,0,20);BayView.Distance=2400;BayView.Yaw+=18;
        auto Cabinet=Whole;Cabinet.Focus=InteriorActor->ChargerFocus(Bay)-FVector(0,0,20);Cabinet.Distance=1350;Cabinet.Pitch=20;Cabinet.Yaw-=15;
        if(T<5)P=MixE(Whole,Gate,T/5);else if(T<11)P=MixE(Gate,Queue,(T-5)/6);else if(T<18)P=MixE(Queue,BayView,(T-11)/7);else if(T<24)P=MixE(BayView,Cabinet,(T-18)/6);else if(T<30)P=Cabinet;else P=MixE(Cabinet,Whole,RangeE(T,30,40));
    }else if(FiveStep==4)P=Whole;
    return ExploreReturning?MixE(ExploreFrom,P,ExploreTransition/1.5f):P;
}

void ALabWorld::ApplyExplorePose(const FLabFivePose&P){ExploreCurrent=P;const float Y=FMath::DegreesToRadians(P.Yaw),A=FMath::DegreesToRadians(P.Pitch);const FVector Back(FMath::Cos(A)*FMath::Cos(Y),FMath::Cos(A)*FMath::Sin(Y),FMath::Sin(A));const FVector Right=(-Back).Rotation().RotateVector(FVector::RightVector);Focus=RenderFocus=P.Focus+Right*(P.Distance*FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5f))*.26f);Distance=RenderDistance=P.Distance;Yaw=RenderYaw=P.Yaw;Pitch=RenderPitch=P.Pitch;CameraMoving=false;UpdateCamera();}

void ALabWorld::TickExplore(float Dt){
    if(VisualStory){TickVisualStory(Dt);return;}
    const bool QA=FParse::Param(FCommandLine::Get(),TEXT("LabExploreQA"));float Rate=1;FParse::Value(FCommandLine::Get(),TEXT("LabExploreRate="),Rate);float Advance=Dt*(QA&&ExploreQAAction==0?Rate:1);ExploreClock+=Dt;ExploreTransition+=Dt;
    if(QA&&ExploreQAAction==0&&!ExploreQAFrozen){float Absolute=FiveTime;for(int I=0;I<FiveStep;++I)Absolute+=Lengths[I];auto C=ExploreCues();if(C.IsValidIndex(ExploreQACue))Advance=FMath::Min(Advance,FMath::Max(0.f,C[ExploreQACue]-Absolute));}
    if(ExploreReturning&&ExploreTransition>=1.5f)ExploreReturning=false;
    if(!ExploreInspect&&!ExploreQAFrozen){FiveTime+=Advance;if(FiveTime>=Lengths[FiveStep]&&FiveStep<4){FiveTime-=Lengths[FiveStep];FiveStep++;FiveDuration=Lengths[FiveStep];if(FiveStep==3)FiveEquipment=0;if(FiveStep==4&&!ExploreChosen.IsEmpty()){ExploreEnter(FiveHero);ExploreOpClock=0;}UE_LOG(LogTemp,Display,TEXT("Explore continuous transition to %d"),FiveStep);}FiveTime=FMath::Min(FiveTime,Lengths[FiveStep]);}
    if(FiveStep==3&&!ExploreInspect&&!ExploreChosen.IsEmpty()&&FiveTime>=16){if(!FivePrepared||Selected!=ChainStations[FiveHero].Id)ExploreEnter(FiveHero);if(FivePrepared){if(!FMath::IsNearlyZero(Minute))SetMinute(0);StationInterior=true;InteriorActor->SetActorHiddenInGame(false);FiveEquipment=FMath::Clamp(FMath::FloorToInt(RangeE(FiveTime,23,25.8f)*ChainStations[FiveHero].Units+.0001f),0,ChainStations[FiveHero].Units);InteriorActor->SetEquipmentReveal(FiveEquipment);}}
    if(FivePrepared&&StationInterior&&(FiveStep==4||ExploreInspect)&&ExploreOperation){if(!ExploreQAFrozen)ExploreOpClock+=Advance;const auto O=ExploreOperation;float T=ExploreOpClock;float A=O->GetNumberField(TEXT("arrival_min")),E=O->GetNumberField(TEXT("enter_min")),S=O->GetNumberField(TEXT("start_min")),C=O->GetNumberField(TEXT("end_min")),L=O->GetNumberField(TEXT("leave_min"));
        const float Key[]={0,4,10,16,23,29,35,40};const float M[]={A-.3f,A+.05f,E-.02f,S+.03f,S+(C-S)*.3f,S+(C-S)*.6f,C+.02f,L+1.05f};int I=0;while(I<6&&T>Key[I+1])I++;float Value=T<=40?FMath::Lerp(M[I],M[I+1],EaseE((T-Key[I])/(Key[I+1]-Key[I]))):L+1.05f+FMath::Fmod(T-40,25.f);SetMinute(Value);
    }
    if(ExploreInspect&&ExploreKind==TEXT("vehicle")&&InteriorActor){bool Visible=false;for(auto&M:InteriorActor->ObjectMarkers())if(M.Vehicle&&M.Id==ExploreObject)Visible=true;if(Visible)ExploreTarget.Focus=InteriorActor->VehicleFocus(ExploreObject);}
    const float Macro=FMath::Clamp((ExploreCurrent.Distance-30000)/220000,0.f,1.f),Growth=FiveStep==0?RangeE(FiveTime,.1f,5):1;
    if(ExploreHeatMaterial)ExploreHeatMaterial->SetScalarParameterValue(TEXT("Strength"),Growth*Macro*(FiveStep>=2?.72f:1.f)*(.88f+.12f*FMath::Sin(ExploreClock*1.4f)));
    if(ExploreRegionMaterial)ExploreRegionMaterial->SetScalarParameterValue(TEXT("Strength"),(FiveStep>1?1:FiveStep==1?RangeE(FiveTime,2,7):ExploreInspect&&ExploreKind==TEXT("region")?1:0)*Macro);
    for(auto*M:PlanningHeat)M->SetVisibility(false);for(auto*M:FiveMembership)M->SetVisibility(false);FiveMarkers->SetVisibility(false);if(ChainCapacityMesh)ChainCapacityMesh->SetVisibility(false);if(Cars)Cars->SetVisibility(false);for(auto&P:PlanningHidden)if(IsValid(P.Key))P.Key->SetVisibility(false);
    ExploreVisibleEdges.Reset();const bool Flows=(!ExploreInspect&&FiveStep==3&&FiveTime<22)||(ExploreInspect&&(ExploreKind==TEXT("cell")||ExploreKind==TEXT("edge")||ExploreKind==TEXT("station")));
    float FlowTime=ExploreInspect?14:FiveTime;if(Flows){if(ExploreKind==TEXT("station")&&ExploreInspect){for(int I=0;I<ChainAllocation.Num();++I)if(ChainAllocation[I].Dest==ExploreStation)ExploreVisibleEdges.Add(I);}else if(ExploreKind==TEXT("edge")&&ExploreInspect)ExploreVisibleEdges.Add(ExploreEdge);else{ExploreVisibleEdges=FiveSourceEdges;if(FlowTime>=6)for(int I:FiveEdges)ExploreVisibleEdges.AddUnique(I);}}
    int Links=0,Particles=0;FiveGathered.Reset();auto Put=[](UInstancedStaticMeshComponent*M,int&I,const FTransform&T){if(I<M->GetInstanceCount())M->UpdateInstanceTransform(I,T,false,false,true);else M->AddInstance(T);I++;};
    const float Width=ExploreCurrent.Distance*FMath::Tan(FMath::DegreesToRadians(21.f))/1280*6/100;
    for(int N=0;N<ExploreVisibleEdges.Num();++N){int I=ExploreVisibleEdges[N];auto&E=ChainAllocation[I];const bool Source=FiveSourceEdges.Contains(I);const float Start=Source?0:6+(N%4)*.6f;const float Reveal=ExploreInspect?1:RangeE(FlowTime,Start,Start+3);if(Reveal<=0)continue;const FVector A=PlanningCells[E.Cell].Position,B=ChainStations[E.Dest].Position;const float Stroke=Width*(Source?1.35f:.45f)*Macro;
        for(int J=0;J<28;++J){float U=J/28.f;if(U>Reveal)break;auto P=FiveCurve(A,B,U),Q=FiveCurve(A,B,FMath::Min(Reveal,U+1/28.f)),D=Q-P;Put(FiveLinks,Links,FTransform(D.Rotation(),(P+Q)*.5f,FVector(D.Size()/100,Stroke,Stroke)));}
        for(int J=0;J<(Source?8:3);++J){float U=FMath::Fmod(ExploreClock*.20f+J/(Source?8.f:3.f)+N*.12f,1.f);if(U>Reveal)continue;Put(FiveParticles,Particles,FTransform(FRotator::ZeroRotator,FiveCurve(A,B,U),FVector(Width*(Source?3.6f:2.1f)*Macro)));}
        FiveGathered.FindOrAdd(E.Dest)+=E.Amount*(ExploreInspect?1:RangeE(FlowTime,Start+1,Start+7));
    }
    for(auto Pair:{TPair<UInstancedStaticMeshComponent*,int>(FiveLinks,Links),{FiveParticles,Particles}}){for(int I=Pair.Value;I<Pair.Key->GetInstanceCount();++I)Pair.Key->UpdateInstanceTransform(I,FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector),false,false,true);Pair.Key->SetVisibility(Pair.Value>0);Pair.Key->MarkRenderStateDirty();}
    ApplyExplorePose(ExplorePose());if(QA)TickExploreQA(Dt);
    if(FParse::Param(FCommandLine::Get(),TEXT("LabExploreRecord"))){const FString Dir=FPaths::ProjectSavedDir()/TEXT("PresentationCapture");float CaptureFPS=24;FParse::Value(FCommandLine::Get(),TEXT("LabExploreRecordFps="),CaptureFPS);if(ExploreRecordFrame==0)IFileManager::Get().MakeDirectory(*Dir,true);if(ExploreClock>=ExploreRecordFrame/FMath::Max(1.f,CaptureFPS)){ExploreRecordTimes.Add(ExploreClock);FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("frame-%05d.png"),ExploreRecordFrame++),true,false);}if(ExploreClock>=64){FString CSV=TEXT("frame,seconds\n");for(int I=0;I<ExploreRecordTimes.Num();++I)CSV+=FString::Printf(TEXT("%d,%.6f\n"),I,ExploreRecordTimes[I]);FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("timings.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);UE_LOG(LogTemp,Display,TEXT("Explore native recording complete frames=%d"),ExploreRecordFrame);FPlatformMisc::RequestExit(false);}}
}

float ALabWorld::ExploreFraction()const{return FiveTime/(VisualStory?VisualLength(FiveStep):Lengths[FiveStep]);}
FString ALabWorld::ExploreHeading()const{
    if(ExploreInspect){if(ExploreKind==TEXT("cell"))return FString::Printf(TEXT("TAZ %d · 需求单元"),PlanningCells[FiveSource].Id);if(ExploreKind==TEXT("region"))return RegionE(ExploreRegion)+TEXT(" · 需求大区");if(ExploreKind==TEXT("candidate"))return ChainCandidates[ExploreCandidate].Station>=0?ChainStations[ChainCandidates[ExploreCandidate].Station].Label:TEXT("候选 ")+FString::FromInt(ExploreCandidate);if(ExploreKind==TEXT("station")||ExploreKind==TEXT("interior"))return ChainStations[ExploreStation].Label+TEXT(" · 充电站");if(ExploreKind==TEXT("edge"))return TEXT("来源 → 去向");if(ExploreKind==TEXT("vehicle"))return ExploreObject+TEXT(" · 车辆");if(ExploreKind==TEXT("charger"))return ExploreObject.Mid(ExploreObject.Find(TEXT("_u"))+1).ToUpper()+TEXT(" · 充电接口");if(ExploreKind==TEXT("queue"))return TEXT("站内等待队列");}
    const TCHAR*T[]={TEXT("需求在哪里发生"),TEXT("需求如何组成大区"),TEXT("哪些站点能够承接"),TEXT("需求汇聚，再配置设备"),TEXT("进入同一站点运行")};return T[FiveStep];
}
FString ALabWorld::ExploreDescription()const{
    const auto&C=PlanningCells[FiveSource];
    if(ExploreInspect&&ExploreKind==TEXT("region")){auto&R=PlanningRegions[ExploreRegion];return FString::Printf(TEXT("%d个基础单元，日需求%.2f MWh。点击区内单元，可继续追查它的分配去向。"),R.Count,R.Demand/1000);}
    if(ExploreInspect&&ExploreKind==TEXT("candidate")){auto&Cand=ChainCandidates[ExploreCandidate];float T=TimeE(this,ExploreCandidate);FString State=Cand.Station<0?TEXT("当前建设方案未选中"):ExploreChosen.Contains(Cand.Station)?TEXT("已建，承接当前单元需求"):TEXT("已建，未承接当前单元需求");return FString::Printf(TEXT("道路路时 %.2f 分钟\n%s。可达不等于必然入选；查看下方可核实已分配的去向。"),T,*State);}
    if(ExploreInspect&&(ExploreKind==TEXT("station")||ExploreKind==TEXT("interior"))){auto&S=ChainStations[ExploreStation];int N=0;TSet<int>Regions;for(auto&E:ChainAllocation)if(E.Dest==ExploreStation){N++;Regions.Add(PlanningCells[E.Cell].Region);}return FString::Printf(TEXT("承接%d个单元、%d个大区的来源，日分配%.1f kWh。安装%d台双枪柜、%d枪。"),N,Regions.Num(),S.Allocated,S.Units,S.Ports);}
    if(ExploreInspect&&ExploreKind==TEXT("edge")){auto&E=ChainAllocation[ExploreEdge];return FString::Printf(TEXT("TAZ %d → %s\n分配 %.1f kWh/日，道路路时 %.2f 分钟。线条表示服务关系。"),PlanningCells[E.Cell].Id,*ChainStations[E.Dest].Label,E.Amount,E.Travel);}
    if(ExploreInspect&&ExploreKind==TEXT("vehicle")){auto V=VehicleE(this,ExploreObject);if(V){double Origin=0;ExploreContext->GetObjectField(TEXT("vehicle_origins"))->TryGetNumberField(ExploreObject,Origin);return FString::Printf(TEXT("%s · 来源TAZ %.0f\n等待 %.2f 分钟，当前充电 %.0f kW。"),*InteriorVehicleState(ExploreObject),Origin,V->GetNumberField(TEXT("wait_min")),PowerE(V,Minute));}}
    if(ExploreInspect&&ExploreKind==TEXT("charger")){float P=0;for(auto V:StationDetail->GetArrayField(TEXT("vehicles")))if(V->AsObject()->GetStringField(TEXT("bay_id"))==ExploreObject)P+=PowerE(V->AsObject(),Minute);return FString::Printf(TEXT("%s，当前功率 %.0f kW。两把枪共享同一台150kW柜体，屏幕与车辆均由同一事件记录驱动。"),*InteriorBayState(ExploreObject),P);}
    if(ExploreInspect&&ExploreKind==TEXT("queue"))return FString::Printf(TEXT("当前等待 %.0f 辆，正在充电 %.0f kW。车辆按已保存的到站、入位和离场时间变化。"),InteriorMetric(TEXT("waiting")),InteriorMetric(TEXT("power_kw")));
    if(ExploreInspect&&ExploreKind==TEXT("cell")){auto D=ChainData->GetArrayField(TEXT("cells"))[FiveSource]->AsObject();return FString::Printf(TEXT("日需求%.1f kWh：私家%.1f / 出租%.1f。属于%s，已分配%.1f，缺口%.1f kWh。"),C.Demand,D->GetNumberField(TEXT("private_kwh")),D->GetNumberField(TEXT("taxi_kwh")),*RegionE(C.Region),ChainAllocated[FiveSource],ChainUnassigned[FiveSource]);}
    if(FiveStep==0)return FString::Printf(TEXT("聚焦TAZ %d：日需求 %.1f kWh，属于%s。点击热区可追查任何单元，地面色带仅平滑显示原始需求。"),C.Id,C.Demand,*RegionE(C.Region));
    if(FiveStep==1)return TEXT("需求热点保留在原处。相邻单元形成归属，边界逐渐显现，再进入代表需求所在的大区。");
    if(FiveStep==2)return FString::Printf(TEXT("当前单元有%d个合格可达候选，小点均可点。突出%d个进行对照，%d个站承接需求。"),ExploreReachable.Num(),FiveChoices.Num(),ExploreChosen.Num());
    if(FiveStep>=3&&ExploreChosen.IsEmpty()&&!ExploreInspect)return TEXT("当前单元没有已分配的站点，不展开无关设备。可返回热力图或点击其他需求单元继续查看。");
    if(FiveStep==3){const float T=VisualStory?FiveTime*26.f/36.f:FiveTime;if(T<6)return FString::Printf(TEXT("先看TAZ %d的%.1f kWh如何分流。每股需求对应实际去向与分配量。"),C.Id,C.Demand);if(T<17)return TEXT("其他来源逐步加入。对同一站的来流累加，区域之间仍保留真实的跨区分配关系。");auto&S=ChainStations[FiveHero];return FString::Printf(TEXT("%s承接%.0f kWh/日。当前算例按每台270kWh/日配置，展开%d台双枪柜。"),*S.Label,S.Allocated,S.Units);}
    return TEXT("同一站、同一套设备继续运行。点击车辆、充电接口或队列查看细节，运行事件仍继续变化。");
}
FString ALabWorld::ExploreBasis()const{
    if(ExploreInspect&&ExploreKind==TEXT("candidate"))return TEXT("初筛合格且道路路时≤18分钟。未归档逐轮淘汰日志，不把未选原因编造成算法过程。");
    if(FiveStep<=1)return TEXT("日需求由现有算例分摊；区域是计算分区。热力平滑、归属展开用于解释结果。");
    if(FiveStep==2)return TEXT("完整可达集合不截成最近8点。8个重点点仅用于比较；最终选择来自已归档建设方案。");
    if(FiveStep==3)return TEXT("汇聚使用固定装机下的LP重构分配。270kWh/日是算例服务口径，不等于瞬时充电功率。");
    return TEXT("高峰原站合成事件回放；非实时交通。布局为示意，柜体装机与两枪共享150kW保持一致。");
}
TArray<TPair<FString,FString>> ALabWorld::ExploreRows()const{
    TArray<TPair<FString,FString>>R;auto CellRow=[&](int I){R.Add({FString::Printf(TEXT("explore:cell:%d"),I),FString::Printf(TEXT("TAZ %d    %.1f kWh/日  ›"),PlanningCells[I].Id,PlanningCells[I].Demand)});};
    if(ExploreInspect&&ExploreKind==TEXT("region")){TArray<int>Cells;for(int I=0;I<PlanningCells.Num();++I)if(PlanningCells[I].Region==ExploreRegion)Cells.Add(I);Cells.Sort([&](int A,int B){return PlanningCells[A].Demand>PlanningCells[B].Demand;});for(int I=0;I<FMath::Min(5,Cells.Num());++I)CellRow(Cells[I]);return R;}
    if(ExploreInspect&&ExploreKind==TEXT("candidate")){if(ExploreStation>=0)R.Add({FString::Printf(TEXT("explore:enter:%d"),ExploreStation),TEXT("进入该站，查看真实装机与运行  ›")});CellRow(FiveSource);for(int E:FiveSourceEdges)R.Add({FString::Printf(TEXT("explore:edge:%d"),E),ChainStations[ChainAllocation[E].Dest].Label+FString::Printf(TEXT("    %.1f kWh/日  ›"),ChainAllocation[E].Amount)});return R;}
    if(ExploreInspect&&ExploreKind==TEXT("edge")){auto&E=ChainAllocation[ExploreEdge];CellRow(E.Cell);R.Add({FString::Printf(TEXT("explore:region:%d"),PlanningCells[E.Cell].Region),RegionE(PlanningCells[E.Cell].Region)+TEXT(" · 查看来源所属大区  ›")});R.Add({FString::Printf(TEXT("explore:station:%d"),E.Dest),ChainStations[E.Dest].Label+TEXT(" · 查看承接站的所有来源  ›")});return R;}
    if(ExploreInspect&&ExploreKind==TEXT("vehicle")){auto V=VehicleE(this,ExploreObject);if(V){R.Add({TEXT("explore:charger:")+V->GetStringField(TEXT("bay_id")),TEXT("查看关联充电接口  ›")});double Origin=0;if(ExploreContext->GetObjectField(TEXT("vehicle_origins"))->TryGetNumberField(ExploreObject,Origin))for(int I=0;I<PlanningCells.Num();++I)if(PlanningCells[I].Id==int(Origin)){R.Add({FString::Printf(TEXT("explore:cell:%d"),I),FString::Printf(TEXT("追查来源 TAZ %.0f  ›"),Origin)});break;}}return R;}
    if(ExploreInspect&&ExploreKind==TEXT("charger")){for(auto V:StationDetail->GetArrayField(TEXT("vehicles"))){auto O=V->AsObject();if(O->GetStringField(TEXT("bay_id"))==ExploreObject&&O->GetNumberField(TEXT("arrival_min"))<=Minute&&Minute<O->GetNumberField(TEXT("leave_min"))+1)R.Add({TEXT("explore:vehicle:")+O->GetStringField(TEXT("id")),O->GetStringField(TEXT("id"))+TEXT(" · 关联车辆  ›")});}FString Other=ExploreObject;if(Other.EndsWith(TEXT("p1")))Other=Other.LeftChop(1)+TEXT("2");else Other=Other.LeftChop(1)+TEXT("1");R.Add({TEXT("explore:charger:")+Other,TEXT("查看同柜另一把枪  ›")});return R;}
    if((ExploreInspect&&(ExploreKind==TEXT("interior")||ExploreKind==TEXT("queue")))||FiveStep==4){R.Add({TEXT("explore:queue"),TEXT("查看等待队列  ›")});if(StationDetail){int N=0;for(auto V:StationDetail->GetArrayField(TEXT("vehicles"))){auto O=V->AsObject();if(O->GetNumberField(TEXT("arrival_min"))<=Minute&&Minute<O->GetNumberField(TEXT("leave_min"))+1){R.Add({TEXT("explore:vehicle:")+O->GetStringField(TEXT("id")),O->GetStringField(TEXT("id"))+TEXT(" · ")+InteriorVehicleState(O->GetStringField(TEXT("id")))+TEXT("  ›")});if(++N>=4)break;}}}return R;}
    if(ExploreInspect&&ExploreKind==TEXT("station")){R.Add({FString::Printf(TEXT("explore:enter:%d"),ExploreStation),TEXT("进入该站，查看设备与运行  ›")});int N=0;for(auto&E:ChainAllocation)if(E.Dest==ExploreStation){CellRow(E.Cell);if(++N>=4)break;}return R;}
    if(FiveStep==2&&!ExploreInspect){for(int C:FiveChoices){int S=ChainCandidates[C].Station;R.Add({FString::Printf(TEXT("explore:candidate:%d"),C),(S>=0?ChainStations[S].Label:TEXT("候选 ")+FString::FromInt(C))+FString::Printf(TEXT(" · %.1f分 · "),TimeE(this,C))+(S>=0&&ExploreChosen.Contains(S)?TEXT("已承接"):S>=0?TEXT("已建"):TEXT("未选"))});}return R;}
    if(FiveStep==3||ExploreInspect){R.Add({FString::Printf(TEXT("explore:region:%d"),FiveRegion),RegionE(FiveRegion)+TEXT(" · 查看整个大区  ›")});for(int E:FiveSourceEdges)R.Add({FString::Printf(TEXT("explore:edge:%d"),E),ChainStations[ChainAllocation[E].Dest].Label+FString::Printf(TEXT("    %.1f kWh/日  ›"),ChainAllocation[E].Amount)});if(!ExploreChosen.IsEmpty())R.Add({FString::Printf(TEXT("explore:station:%d"),FiveHero),ChainStations[FiveHero].Label+TEXT(" · 查看所有来源  ›")});return R;}
    if(FiveStep==0)CellRow(FiveSource);for(int I=0;I<PlanningRegions.Num();++I)R.Add({FString::Printf(TEXT("explore:region:%d"),I),RegionE(I)+FString::Printf(TEXT("    %d单元 · %.2f MWh/日  ›"),PlanningRegions[I].Count,PlanningRegions[I].Demand/1000)});return R;
}

TSharedPtr<FJsonObject> ALabWorld::ExploreEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetBoolField(TEXT("continuous"),true);J->SetNumberField(TEXT("step"),FiveStep);J->SetNumberField(TEXT("seconds"),FiveTime);J->SetNumberField(TEXT("ambient_clock"),ExploreClock);J->SetNumberField(TEXT("operation_clock"),ExploreOpClock);J->SetBoolField(TEXT("inspect"),ExploreInspect);J->SetStringField(TEXT("kind"),ExploreKind);J->SetStringField(TEXT("object"),ExploreObject);J->SetStringField(TEXT("heading"),ExploreHeading());J->SetStringField(TEXT("description"),ExploreDescription());J->SetStringField(TEXT("basis"),ExploreBasis());J->SetNumberField(TEXT("source"),FiveSource);J->SetNumberField(TEXT("reachable"),ExploreReachable.Num());J->SetNumberField(TEXT("selected_candidate"),ExploreCandidate);J->SetNumberField(TEXT("selected_station"),ExploreStation);J->SetNumberField(TEXT("selected_region"),ExploreRegion);J->SetNumberField(TEXT("selected_edge"),ExploreEdge);J->SetNumberField(TEXT("heat_vertices"),ExploreHeat?ExploreHeat->GetProcMeshSection(0)->ProcVertexBuffer.Num():0);J->SetNumberField(TEXT("flow_edges"),ExploreVisibleEdges.Num());J->SetNumberField(TEXT("hero_gathered_kwh"),FiveGathered.FindRef(FiveHero));return J;
}

void ALabWorld::TickExploreQA(float Dt){
    if(ExploreQAAction==0){float Absolute=FiveTime;for(int I=0;I<FiveStep;++I)Absolute+=Lengths[I];auto C=ExploreCues();if(C.IsValidIndex(ExploreQACue)&&Absolute>=C[ExploreQACue]-.001f){if(!ExploreQAFrozen){ExploreQAFrozen=true;ExploreQAWait=.5f;}else if((ExploreQAWait-=Dt)<=0){SaveStationEvidence(FString::Printf(TEXT("explore-story-%02d"),ExploreQACue));ExploreQACue++;ExploreQAFrozen=false;if(ExploreQACue==C.Num()){ExploreQAAction=1;ExploreQAWait=2;}}}return;}
    if(!ExploreQAQueued.IsEmpty()){ExploreQAWait-=Dt;if(ExploreQAWait<1.5f){auto K=ExploreQAQueued;ExploreQAQueued.Reset();if(!ClickExploreInterface(GetWorld(),K))UE_LOG(LogTemp,Error,TEXT("Explore QA click failed %s"),*K);}return;}
    if((ExploreQAWait-=Dt)>0)return;ExploreQAWait=1.8f;bool Captured=false;
    auto Shot=[&](const FString&N){SaveStationEvidence(N);Captured=true;};
    auto Click=[&](const FString& K){if(Captured){ExploreQAQueued=K;return;}if(!ClickExploreInterface(GetWorld(),K))UE_LOG(LogTemp,Error,TEXT("Explore QA click failed %s"),*K);};
    switch(ExploreQAAction++){
        case 1:Shot(TEXT("explore-live"));Click(TEXT("explore:step:0"));break;
        case 2:Click(FString::Printf(TEXT("map|explore:cell:%d"),FiveSource));break;
        case 3:Shot(TEXT("explore-cell"));Click(TEXT("explore:resume"));break;
        case 4:Click(TEXT("explore:step:1"));break;
        case 5:Click(TEXT("explore:region:2"));break;
        case 6:Shot(TEXT("explore-region"));{auto R=ExploreRows();if(!R.IsEmpty())Click(R[0].Key);}break;
        case 7:Shot(TEXT("explore-other-cell"));Click(TEXT("explore:resume"));break;
        case 8:Click(TEXT("explore:step:2"));break;
        case 9:for(int C:FiveChoices)if(ChainCandidates[C].Station<0){Click(FString::Printf(TEXT("map|explore:candidate:%d"),C));break;}break;
        case 10:Shot(TEXT("explore-unselected"));Click(TEXT("explore:resume"));break;
        case 11:Click(FString::Printf(TEXT("map|explore:candidate:%d"),FiveChoices[0]));break;
        case 12:Shot(TEXT("explore-candidate"));Click(FString::Printf(TEXT("explore:enter:%d"),ExploreStation));break;
        case 13:Shot(TEXT("explore-other-station"));{auto M=InteriorObjectMarkers();for(auto&A:M)if(!A.Vehicle){Click(TEXT("map|explore:charger:")+A.Id);break;}}break;
        case 14:Shot(TEXT("explore-charger"));{auto M=InteriorObjectMarkers();for(auto&A:M)if(A.Vehicle){Click(TEXT("map|explore:vehicle:")+A.Id);break;}}break;
        case 15:Shot(TEXT("explore-vehicle"));Click(TEXT("explore:resume"));break;
        case 16:Click(TEXT("explore:step:2"));break;
        case 17:Click(FString::Printf(TEXT("explore:candidate:%d"),FiveChoices.Last()));break;
        case 18:Click(TEXT("explore:resume"));Click(TEXT("explore:step:3"));ExploreQAWait=4;break;
        case 19:Click(FString::Printf(TEXT("map|explore:edge:%d"),FiveSourceEdges[0]));break;
        case 20:Shot(TEXT("explore-edge"));Click(TEXT("explore:resume"));break;
        case 21:Shot(TEXT("explore-resumed"));break;
        case 22:for(int I=0;I<PlanningCells.Num();++I)if(PlanningCells[I].Demand>0&&ChainAllocated[I]<.0001){ExploreAction(FString::Printf(TEXT("explore:cell:%d"),I));break;}break;
        case 23:Click(TEXT("explore:step:3"));break;
        case 24:FiveTime=18;break;
        case 25:Shot(TEXT("explore-unallocated-capacity"));Click(TEXT("explore:step:4"));break;
        case 26:Shot(TEXT("explore-unallocated-operation"));UE_LOG(LogTemp,Display,TEXT("Explore native QA complete"));FPlatformMisc::RequestExit(false);break;
    }
}
