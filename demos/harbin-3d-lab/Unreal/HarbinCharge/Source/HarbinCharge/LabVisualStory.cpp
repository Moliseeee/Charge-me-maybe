#include "LabWorld.h"
#include "LabInterface.h"
#include "LabStationInterior.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace {
constexpr float DurationsV[]={10,14,16,36,76};
float EaseV(float X){X=FMath::Clamp(X,0.f,1.f);return X*X*(3-2*X);}
float RampV(float X,float A,float B){return EaseV((X-A)/(B-A));}
FLabFivePose BlendV(const FLabFivePose&A,const FLabFivePose&B,float X){X=EaseV(X);FLabFivePose P;P.Focus=FMath::Lerp(A.Focus,B.Focus,X);P.Distance=FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(1.f,A.Distance)),FMath::Loge(FMath::Max(1.f,B.Distance)),X));P.Yaw=A.Yaw+FMath::FindDeltaAngleDegrees(A.Yaw,B.Yaw)*X;P.Pitch=FMath::Lerp(A.Pitch,B.Pitch,X);return P;}
TArray<float> CuesV(){return {3,9.9f,10.1f,17,23.9f,24.1f,30,35,39.9f,40.1f,45,51,59,63,68,73,75.9f,76.1f,82,87,94,102,114,119.2f,125,134,141,146.5f,148,151.8f};}
void SetCountV(UInstancedStaticMeshComponent*M,int Count){for(int I=Count;I<M->GetInstanceCount();++I)M->UpdateInstanceTransform(I,FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector),false,false,true);M->SetVisibility(Count>0);M->MarkRenderStateDirty();}
void PutV(UInstancedStaticMeshComponent*M,int&Index,const FTransform&T){if(Index<M->GetInstanceCount())M->UpdateInstanceTransform(Index,T,false,false,true);else M->AddInstance(T);Index++;}
void StrokeV(UInstancedStaticMeshComponent*M,int&Index,FVector A,FVector B,float Width){auto D=B-A;if(D.SizeSquared()<.1f)return;PutV(M,Index,FTransform(D.Rotation(),(A+B)*.5f,FVector(D.Size()/100,Width,Width)));}
}

float ALabWorld::VisualLength(int Step)const{return DurationsV[FMath::Clamp(Step,0,4)];}
int ALabWorld::VisualUnits(int StationIndex)const{
    if(!ChainStations.IsValidIndex(StationIndex))return 0;
    if(ExploreInspect)return ChainStations[StationIndex].Units;
    if(FiveStep<3)return 0;
    if(FiveStep>3)return ChainStations[StationIndex].Units;
    return FMath::FloorToInt(ChainStations[StationIndex].Units*RampV(FiveTime,9,20)+.0001f);
}
double ALabWorld::VisualGridUse(int I)const{if(!VisualGrids.IsValidIndex(I))return 0;double Sum=0;for(int S:VisualGrids[I].Stations)Sum+=VisualUnits(S)*.15/.9;return Sum;}
FVector ALabWorld::VisualGridPosition(int I)const{return VisualGrids.IsValidIndex(I)?VisualGrids[I].Position+FVector(0,0,90000):FVector::ZeroVector;}

void ALabWorld::LoadVisualStory(){
    for(auto V:ChainData->GetArrayField(TEXT("grids"))){auto J=V->AsObject();FLabVisualGrid G;G.Name=J->GetStringField(TEXT("name"));G.Status=J->GetStringField(TEXT("status"));G.Allowed=J->GetNumberField(TEXT("allowed"));double Lon=J->GetNumberField(TEXT("lon")),Lat=J->GetNumberField(TEXT("lat"));G.Position=FVector((Lon-37.6)*111320*FMath::Cos(FMath::DegreesToRadians(55.75))*100,-(Lat-55.75)*110574*100,1000);VisualGrids.Add(G);}
    for(int S=0;S<ChainStations.Num();++S){int G=ChainCandidates[ChainStations[S].Candidate].Grid;if(VisualGrids.IsValidIndex(G)){VisualGrids[G].Stations.Add(S);VisualGrids[G].Used+=ChainStations[S].Units*.15/.9;}}
    VisualGridLinks=Instances(TEXT("Visual_Grid_Relations"),FLinearColor(.09f,.27f,.48f));VisualGridRings=Instances(TEXT("Visual_Grid_Budget"),FLinearColor(.12f,.17f,.23f));VisualGridFill=Instances(TEXT("Visual_Grid_Used"),FLinearColor(.14f,.65f,.92f));VisualGridBodies=Instances(TEXT("Visual_Grid_Node"),FLinearColor(.16f,.36f,.51f));VisualCabinets=Instances(TEXT("Visual_Installed_Cabinets"),FLinearColor(.18f,.70f,.55f));
    for(auto*M:{VisualGridLinks,VisualGridRings,VisualGridFill,VisualGridBodies,VisualCabinets})M->SetCastShadow(false);
    VisualGridBodies->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
    if(auto*M=Cast<UMaterialInstanceDynamic>(FiveLinks->GetMaterial(0)))M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.52f,.30f,.10f));
    if(auto*M=Cast<UMaterialInstanceDynamic>(FiveParticles->GetMaterial(0))){M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(1.f,.63f,.21f));M->SetScalarParameterValue(TEXT("Glow"),1.2f);}
    ExploreWide=FiveCity;ExploreWide.Distance*=.94f;VisualScope();FiveDuration=VisualLength(0);ApplyExplorePose(ExploreWide);
    UE_LOG(LogTemp,Display,TEXT("Visual five-button native story ready grids=%d"),VisualGrids.Num());
}

void ALabWorld::VisualScope(){
    VisualGridScope.Reset();VisualRejected.Reset();for(int C:FiveChoices)VisualGridScope.AddUnique(ChainCandidates[C].Grid);
    TArray<int> Rejected;for(int I=0;I<ChainCandidates.Num();++I)if(!ChainCandidates[I].Eligible&&FVector::DistSquared2D(ChainCandidates[I].Position,PlanningCells[FiveSource].Position)<2500000.*2500000.)Rejected.Add(I);
    Rejected.Sort([&](int A,int B){return FVector::DistSquared2D(ChainCandidates[A].Position,PlanningCells[FiveSource].Position)<FVector::DistSquared2D(ChainCandidates[B].Position,PlanningCells[FiveSource].Position);});
    if(!Rejected.IsEmpty()){VisualRejected.Add(Rejected[0]);VisualGridScope.AddUnique(ChainCandidates[Rejected[0]].Grid);}
    TArray<FVector> Reach{PlanningCells[FiveSource].Position};for(int C:FiveChoices)Reach.Add(ChainCandidates[C].Position);for(int G:VisualGridScope)if(VisualGrids.IsValidIndex(G))Reach.Add(VisualGridPosition(G));for(int C:VisualRejected)Reach.Add(ChainCandidates[C].Position);
    VisualReach=FitFive(Reach,76,52);VisualReach.Distance=FMath::Max(VisualReach.Distance,650000.f);VisualDistrict=VisualReach;VisualDistrict.Distance*=1.65f;VisualDistrict.Pitch=62;VisualDistrict.Yaw=84;
    TArray<FVector> Gather=Reach;for(int E:FiveEdges)Gather.Add(PlanningCells[ChainAllocation[E].Cell].Position);
    if(!ExploreChosen.IsEmpty()){int G=ChainCandidates[ChainStations[FiveHero].Candidate].Grid;for(int S:VisualGrids[G].Stations)Gather.Add(ChainStations[S].Position);}
    VisualGather=FitFive(Gather,76,54);VisualGather.Distance=FMath::Max(VisualGather.Distance,VisualReach.Distance);
}

void ALabWorld::VisualAction(const FString&Key){
    if(Key.StartsWith(TEXT("explore:step:"))&&ExploreInspect)ExploreAction(TEXT("explore:resume"));
    if(ExploreInspect&&((Key==TEXT("visual:grid:")+FString::FromInt(VisualGrid))||(Key==TEXT("explore:vehicle:")+ExploreObject)||(Key==TEXT("explore:charger:")+ExploreObject))){ExploreAction(TEXT("explore:resume"));VisualGrid=-1;VisualScope();return;}
    if(Key.StartsWith(TEXT("visual:grid:"))){ExploreAction(Key);VisualGrid=FCString::Atoi(*Key.Mid(12));if(!VisualGrids.IsValidIndex(VisualGrid)){ExploreAction(TEXT("explore:resume"));return;}ExploreKind=TEXT("grid");StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);TArray<FVector>Points{VisualGridPosition(VisualGrid)};for(int S:VisualGrids[VisualGrid].Stations)Points.Add(ChainStations[S].Position);ExploreTarget=FitFive(Points,76,54);ExploreTarget.Distance=FMath::Max(ExploreTarget.Distance,450000.f);VisualGridScope={VisualGrid};return;}
    if(Key.StartsWith(TEXT("explore:station:"))){FString Suffix=Key.Mid(16);ExploreAction(TEXT("explore:enter:")+Suffix);LastAction=Key;}
    else ExploreAction(Key);
    if(Key.StartsWith(TEXT("explore:step:"))){FiveDuration=VisualLength(FiveStep);if(FiveStep==4)ExploreOpClock=0;}
    VisualGrid=-1;VisualScope();
}

FLabFivePose ALabWorld::VisualPose()const{
    if(ExploreInspect)return BlendV(ExploreFrom,ExploreTarget,ExploreTransition/1.5f);
    const float T=FiveTime;auto P=ExploreWide;
    if(FiveStep==0){auto Q=ExploreWide;Q.Distance*=.88f;P=BlendV(ExploreWide,Q,RampV(T,3,10));}
    if(FiveStep==1){auto Q=ExploreWide;Q.Distance*=.88f;P=BlendV(Q,VisualDistrict,RampV(T,4,14));}
    if(FiveStep==2)P=BlendV(VisualDistrict,VisualReach,RampV(T,0,9));
    FLabFivePose Whole=VisualReach;if(FivePrepared&&InteriorActor){Whole.Focus=InteriorActor->OverviewFocus();Whole.Distance=12500;Whole.Yaw=InteriorActor->GetActorRotation().Yaw-90;Whole.Pitch=55;}
    if(FiveStep>=3&&ExploreChosen.IsEmpty())return VisualReach;
    if(FiveStep==3){const float Previous=T*26.f/36.f;P=BlendV(VisualReach,ExploreGatherPose,RampV(Previous,6,13));auto Centred=ExploreGatherPose;Centred.Focus=Whole.Focus;P=BlendV(P,Centred,RampV(Previous,16,19));if(Previous>=19)P=BlendV(Centred,Whole,RampV(Previous,19,23));}
    if(FiveStep==4&&FivePrepared&&ExploreOperation){const auto Car=ExploreOperation->GetStringField(TEXT("id")),Bay=ExploreOperation->GetStringField(TEXT("bay_id"));
        auto Follow=Whole;Follow.Focus=InteriorActor->VehicleFocus(Car);Follow.Distance=5600;Follow.Pitch=48;Follow.Yaw+=12;
        auto BayView=Whole;BayView.Focus=InteriorActor->BayFocus(Bay);BayView.Distance=3600;BayView.Pitch=42;BayView.Yaw+=22;
        auto Cabinet=Whole;Cabinet.Focus=InteriorActor->ChargerFocus(Bay)-FVector(0,0,25);Cabinet.Distance=1700;Cabinet.Pitch=23;Cabinet.Yaw-=15;
        if(T<6)P=BlendV(Whole,Follow,T/6);else if(T<29)P=Follow;else if(T<40)P=BlendV(Follow,BayView,(T-29)/11);else if(T<49)P=BlendV(BayView,Cabinet,(T-40)/9);else if(T<58)P=Cabinet;else if(T<65)P=BlendV(Cabinet,Whole,(T-58)/7);else P=Whole;
    }
    return ExploreReturning?BlendV(ExploreFrom,P,ExploreTransition/1.5f):P;
}

void ALabWorld::UpdateVisualGeometry(){
    int LinkCount=0,RingCount=0,FillCount=0,BodyCount=0,CabinetCount=0;
    float Fade=FMath::Clamp((ExploreCurrent.Distance-50000)/350000,0.f,1.f),Reveal=ExploreInspect?1:FiveStep<2?0:FiveStep==2?RampV(FiveTime,2,7):1;
    const bool MapView=FiveStep!=3&&Fade>.02f&&(FiveStep>=2||ExploreInspect)&&!(ExploreInspect&&ExploreKind==TEXT("region"));
    const float Size=ExploreCurrent.Distance*.00007f*Fade,Radius=ExploreCurrent.Distance*.022f;
    TArray<int> Scope=VisualGridScope;if(FiveStep==3&&!ExploreInspect&&!ExploreChosen.IsEmpty())Scope={ChainCandidates[ChainStations[FiveHero].Candidate].Grid};
    if(MapView)for(int G:Scope){if(!VisualGrids.IsValidIndex(G))continue;auto Center=VisualGridPosition(G);auto&GridData=VisualGrids[G];
        PutV(VisualGridBodies,BodyCount,FTransform(FRotator::ZeroRotator,Center,FVector(Size*2.1f,Size*2.1f,Size*.16f)*Reveal));
        const double Fraction=GridData.Allowed>0?VisualGridUse(G)/GridData.Allowed:0;
        for(int J=0;J<96;++J){const float A=2*PI*J/96.f,B=2*PI*(J+1)/96.f;auto Point=[&](float Angle){return Center+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,0);};StrokeV(VisualGridRings,RingCount,Point(A),Point(B),Size*.55f*Reveal);const float Limit=2*PI*FMath::Clamp(float(Fraction),0.f,1.f);if(A<Limit)StrokeV(VisualGridFill,FillCount,Point(A)+FVector(0,0,40),Point(FMath::Min(B,Limit))+FVector(0,0,40),Size*1.25f*Reveal);}
        TArray<int> Destinations;
        if(FiveStep>=3||ExploreKind==TEXT("grid"))for(int S:GridData.Stations)Destinations.Add(ChainStations[S].Candidate);
        else {for(int C:FiveChoices)if(ChainCandidates[C].Grid==G)Destinations.Add(C);for(int C:VisualRejected)if(ChainCandidates[C].Grid==G)Destinations.Add(C);}
        for(int C:Destinations){if(!ChainCandidates[C].Eligible&&FiveStep==2&&FiveTime>10&&!ExploreInspect)continue;auto A=ChainCandidates[C].Position;for(int J=0;J<24;++J){float U=J/24.f,V=FMath::Min(Reveal,(J+1)/24.f);if(U>=Reveal)break;auto P=FMath::Lerp(A,Center,U),Q=FMath::Lerp(A,Center,V);P.Z+=FMath::Sin(PI*U)*30000;Q.Z+=FMath::Sin(PI*V)*30000;StrokeV(VisualGridLinks,LinkCount,P,Q,Size*.38f);}}
        if(FiveStep>=3||ExploreInspect)for(int S:GridData.Stations){auto A=ChainStations[S].Position;int Units=VisualUnits(S);for(int U=0;U<Units;++U){auto Offset=FVector((U%6-2.5f)*Size*110,(U/6)*Size*150,Size*70);PutV(VisualCabinets,CabinetCount,FTransform(FRotator::ZeroRotator,A+Offset,FVector(Size*.65f,Size*.6f,Size*1.4f)));}}
    }
    SetCountV(VisualGridLinks,LinkCount);SetCountV(VisualGridRings,RingCount);SetCountV(VisualGridFill,FillCount);SetCountV(VisualGridBodies,BodyCount);SetCountV(VisualCabinets,CabinetCount);
}

void ALabWorld::TickVisualStory(float Dt){
    const bool QA=FParse::Param(FCommandLine::Get(),TEXT("LabVisualQA"));float Rate=1;FParse::Value(FCommandLine::Get(),TEXT("LabVisualRate="),Rate);float Advance=Dt*(QA&&VisualQAAction==0?Rate:1);ExploreClock+=Dt;ExploreTransition+=Dt;
    if(QA&&VisualQAAction==0&&!VisualFrozen){float Absolute=FiveTime;for(int I=0;I<FiveStep;++I)Absolute+=VisualLength(I);auto Cues=CuesV();if(Cues.IsValidIndex(VisualCue))Advance=FMath::Min(Advance,FMath::Max(0.f,Cues[VisualCue]-Absolute));}
    if(ExploreReturning&&ExploreTransition>=1.5f)ExploreReturning=false;
    if(!ExploreInspect&&!VisualFrozen){FiveTime+=Advance;if(FiveTime>=VisualLength(FiveStep)&&FiveStep<4){FiveTime-=VisualLength(FiveStep);FiveStep++;if(FiveStep==3)FiveEquipment=0;if(FiveStep==4&&!ExploreChosen.IsEmpty()){ExploreEnter(FiveHero);ExploreOpClock=0;}UE_LOG(LogTemp,Display,TEXT("Visual continuous transition %d"),FiveStep);}FiveTime=FMath::Min(FiveTime,VisualLength(FiveStep));}FiveDuration=VisualLength(FiveStep);
    if(FiveStep==3&&!ExploreInspect&&!ExploreChosen.IsEmpty()&&FiveTime*26.f/36.f>=16){if(!FivePrepared||Selected!=ChainStations[FiveHero].Id)ExploreEnter(FiveHero);if(FivePrepared){SetMinute(0);StationInterior=true;InteriorActor->SetActorHiddenInGame(false);FiveEquipment=FMath::FloorToInt(ChainStations[FiveHero].Units*RampV(FiveTime*26.f/36.f,23,25.8f)+.0001f);InteriorActor->SetEquipmentReveal(FiveEquipment);}}
    if(FivePrepared&&StationInterior&&(FiveStep==4||ExploreInspect)&&ExploreOperation){if(!VisualFrozen)ExploreOpClock+=Advance;auto O=ExploreOperation;float A=O->GetNumberField(TEXT("arrival_min")),E=O->GetNumberField(TEXT("enter_min")),S=O->GetNumberField(TEXT("start_min")),C=O->GetNumberField(TEXT("end_min")),L=O->GetNumberField(TEXT("leave_min"));const float Times[]={0,8,14,25,38,48,58,64,70,76},Minutes[]={A-.40f,FMath::Min(A+.05f,E),FMath::Max(A,FMath::Min(A+.55f,E-.05f)),FMath::Max(A,E-.03f),FMath::Max(E,S-.20f),S+.07f,S+(C-S)*.35f,C+.03f,FMath::Max(C+.03f,L-.10f),L+1.05f};int I=0;while(I<8&&ExploreOpClock>Times[I+1])I++;float Value=ExploreOpClock<=76?FMath::Lerp(Minutes[I],Minutes[I+1],EaseV((ExploreOpClock-Times[I])/(Times[I+1]-Times[I]))):L+1.05f+(ExploreOpClock-76)*.25f;SetMinute(FMath::Min(Value,1800.f));}
    if(ExploreInspect&&ExploreKind==TEXT("vehicle")&&InteriorActor)for(auto&M:InteriorActor->ObjectMarkers())if(M.Vehicle&&M.Id==ExploreObject){ExploreTarget.Focus=InteriorActor->VehicleFocus(ExploreObject);break;}
    float Macro=FMath::Clamp((ExploreCurrent.Distance-40000)/280000,0.f,1.f);
    if(ExploreHeatMaterial)ExploreHeatMaterial->SetScalarParameterValue(TEXT("Strength"),(FiveStep==0?RampV(FiveTime,.1f,5):1)*Macro*(FiveStep>=2?.68f:.86f)*(.96f+.04f*FMath::Sin(ExploreClock*1.2f)));
    if(ExploreRegionMaterial)ExploreRegionMaterial->SetScalarParameterValue(TEXT("Strength"),(FiveStep>=2?1:FiveStep==1?RampV(FiveTime,1,7):0)*Macro);
    for(auto*M:PlanningHeat)M->SetVisibility(false);for(auto*M:FiveMembership)M->SetVisibility(false);FiveMarkers->SetVisibility(false);if(ChainCapacityMesh)ChainCapacityMesh->SetVisibility(false);if(Cars)Cars->SetVisibility(false);for(auto&P:PlanningHidden)if(IsValid(P.Key))P.Key->SetVisibility(false);
    ExploreVisibleEdges.Reset();const bool PreviousStep=FiveStep==3;float FlowTime=ExploreInspect?14:PreviousStep?FiveTime*26.f/36.f:FiveTime;
    if(auto*M=Cast<UMaterialInstanceDynamic>(FiveLinks->GetMaterial(0)))M->SetVectorParameterValue(TEXT("Tint"),PreviousStep?FLinearColor(.08f,.57f,.49f):FLinearColor(.52f,.30f,.10f));
    if(auto*M=Cast<UMaterialInstanceDynamic>(FiveParticles->GetMaterial(0))){M->SetVectorParameterValue(TEXT("Tint"),PreviousStep?FLinearColor(.18f,1.f,.83f):FLinearColor(1.f,.63f,.21f));M->SetScalarParameterValue(TEXT("Glow"),PreviousStep?1.8f:1.2f);}
    if((FiveStep==3&&!ExploreInspect&&FlowTime<22)||(ExploreInspect&&(ExploreKind==TEXT("cell")||ExploreKind==TEXT("edge")))){ExploreVisibleEdges=FiveSourceEdges;if(FlowTime>=(PreviousStep?6:7))for(int E:FiveEdges)ExploreVisibleEdges.AddUnique(E);if(ExploreKind==TEXT("edge")&&ExploreInspect)ExploreVisibleEdges={ExploreEdge};}
    int Links=0,Particles=0;FiveGathered.Reset();float Width=PreviousStep?ExploreCurrent.Distance*FMath::Tan(FMath::DegreesToRadians(21.f))/1280*6/100:ExploreCurrent.Distance*.000032f*Macro;
    for(int N=0;N<ExploreVisibleEdges.Num();++N){int I=ExploreVisibleEdges[N];auto&E=ChainAllocation[I];bool Source=FiveSourceEdges.Contains(I);float Start=Source?0:(PreviousStep?6+(N%4)*.6f:7+(N%4)*.5f),Reveal=ExploreInspect?1:RampV(FlowTime,Start,Start+3);auto A=PlanningCells[E.Cell].Position,B=ChainStations[E.Dest].Position;
        for(int J=0;J<36;++J){float U=J/36.f;if(U>=Reveal)break;StrokeV(FiveLinks,Links,FiveCurve(A,B,U),FiveCurve(A,B,FMath::Min(Reveal,(J+1)/36.f)),Width*(PreviousStep?(Source?1.35f:.45f):(Source?1.1f:.38f)));}
        for(int J=0;J<(Source?(PreviousStep?8:9):3);++J){float U=FMath::Fmod(ExploreClock*(PreviousStep?.20f:.16f)+J/(Source?(PreviousStep?8.f:9.f):3.f)+N*(PreviousStep?.12f:.13f),1.f);if(U<Reveal)PutV(FiveParticles,Particles,FTransform(FRotator::ZeroRotator,FiveCurve(A,B,U),FVector(Width*(PreviousStep?(Source?3.6f:2.1f):(Source?2.7f:1.8f)))));}
        FiveGathered.FindOrAdd(E.Dest)+=E.Amount*(ExploreInspect?1:RampV(FlowTime,Start+1,Start+7));
    }SetCountV(FiveLinks,Links);SetCountV(FiveParticles,Particles);
    ApplyExplorePose(VisualPose());UpdateVisualGeometry();
    if(QA)TickVisualQA(Dt);
    if(FParse::Param(FCommandLine::Get(),TEXT("LabVisualRecord"))){float FPS=12,End=153;FParse::Value(FCommandLine::Get(),TEXT("LabVisualRecordFps="),FPS);FParse::Value(FCommandLine::Get(),TEXT("LabVisualRecordEnd="),End);auto Dir=FPaths::ProjectSavedDir()/TEXT("VisualCapture");if(ExploreRecordFrame==0)IFileManager::Get().MakeDirectory(*Dir,true);if(ExploreClock>=ExploreRecordFrame/FMath::Max(1.f,FPS)){ExploreRecordTimes.Add(ExploreClock);FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("frame-%05d.png"),ExploreRecordFrame++),true,false);}if(ExploreClock>=End){FString CSV=TEXT("frame,seconds\n");for(int I=0;I<ExploreRecordTimes.Num();++I)CSV+=FString::Printf(TEXT("%d,%.6f\n"),I,ExploreRecordTimes[I]);FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("timings.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);UE_LOG(LogTemp,Display,TEXT("Visual native recording complete frames=%d"),ExploreRecordFrame);FPlatformMisc::RequestExit(false);}}
}

TSharedPtr<FJsonObject> ALabWorld::VisualEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetNumberField(TEXT("step"),FiveStep);J->SetNumberField(TEXT("seconds"),FiveTime);J->SetNumberField(TEXT("duration"),VisualLength(FiveStep));J->SetNumberField(TEXT("selected_grid"),VisualGrid);J->SetNumberField(TEXT("hero"),FiveHero);J->SetNumberField(TEXT("equipment_revealed"),StationInterior?FiveEquipment:0);
    TArray<TSharedPtr<FJsonValue>> Grids;for(int I=0;I<VisualGrids.Num();++I){auto R=MakeShared<FJsonObject>();R->SetNumberField(TEXT("index"),I);R->SetNumberField(TEXT("allowed_mva"),VisualGrids[I].Allowed);R->SetNumberField(TEXT("final_mva"),VisualGrids[I].Used);R->SetNumberField(TEXT("displayed_mva"),VisualGridUse(I));TArray<TSharedPtr<FJsonValue>> Stations;for(int S:VisualGrids[I].Stations)Stations.Add(MakeShared<FJsonValueNumber>(S));R->SetArrayField(TEXT("stations"),Stations);Grids.Add(MakeShared<FJsonValueObject>(R));}J->SetArrayField(TEXT("grids"),Grids);
    if(InteriorActor&&FivePrepared)J->SetObjectField(TEXT("motion"),InteriorActor->MotionEvidence());return J;
}

void ALabWorld::TickVisualQA(float Dt){
    if(VisualQAAction==0){float Absolute=FiveTime;for(int I=0;I<FiveStep;++I)Absolute+=VisualLength(I);auto Cues=CuesV();if(Cues.IsValidIndex(VisualCue)&&Absolute>=Cues[VisualCue]-.001f){if(!VisualFrozen){VisualFrozen=true;VisualWait=.45f;}else if((VisualWait-=Dt)<=0){SaveStationEvidence(FString::Printf(TEXT("visual-story-%02d"),VisualCue));VisualCue++;VisualFrozen=false;if(VisualCue==Cues.Num()){VisualQAAction=1;VisualWait=1.8f;}}}return;}
    if(!VisualQueued.IsEmpty()){if((VisualWait-=Dt)<1.5f){auto K=VisualQueued;VisualQueued.Reset();if(!ClickVisualInterface(GetWorld(),K))UE_LOG(LogTemp,Error,TEXT("Visual QA click failed %s"),*K);}return;}
    if((VisualWait-=Dt)>0)return;VisualWait=1.8f;bool Captured=false;auto Shot=[&](const TCHAR*N){SaveStationEvidence(N);Captured=true;};auto Click=[&](FString K){if(Captured){VisualQueued=K;return;}if(!ClickVisualInterface(GetWorld(),K))UE_LOG(LogTemp,Error,TEXT("Visual QA click failed %s"),*K);};
    switch(VisualQAAction++){
        case 1:Click(TEXT("explore:step:2"));VisualWait=7;break;
        case 2:Click(TEXT("visual:grid:")+FString::FromInt(ChainCandidates[ChainStations[FiveHero].Candidate].Grid));break;
        case 3:Shot(TEXT("visual-grid"));break;
        case 4:Click(TEXT("explore:station:146"));break;
        case 5:Shot(TEXT("visual-station"));break;
        case 6:Click(TEXT("explore:charger:s146_u5_p1"));break;
        case 7:Shot(TEXT("visual-charger"));Click(TEXT("explore:charger:s146_u5_p2"));break;
        case 8:Shot(TEXT("visual-second-port"));{auto*PC=GetWorld()->GetFirstPlayerController();int VW,VH;PC->GetViewportSize(VW,VH);auto Markers=InteriorObjectMarkers();for(auto&M:Markers)if(M.Vehicle){FVector2D P;if(PC->ProjectWorldLocationToScreen(M.HitPoint,P)&&P.X>15&&P.X<VW-15&&P.Y>15&&P.Y<VH*(635.f/720.f)){Click(TEXT("explore:vehicle:")+M.Id);break;}}}break;
        case 9:Shot(TEXT("visual-vehicle"));break;
        case 10:Click(TEXT("visual:blank"));break;
        case 11:Shot(TEXT("visual-resumed"));Click(TEXT("explore:step:0"));break;
        case 12:Click(FString::Printf(TEXT("explore:cell:%d"),FiveSource));break;
        case 13:Shot(TEXT("visual-cell"));Click(TEXT("explore:step:1"));break;
        case 14:Click(FString::Printf(TEXT("explore:region:%d"),FiveRegion));break;
        case 15:Shot(TEXT("visual-region"));Click(TEXT("explore:step:3"));VisualWait=6;break;
        case 16:Click(FString::Printf(TEXT("explore:edge:%d"),FiveSourceEdges[0]));break;
        case 17:Shot(TEXT("visual-edge"));break;
        case 18:Click(TEXT("visual:blank"));break;
        case 19:Shot(TEXT("visual-resumed-flow"));Click(TEXT("explore:step:4"));break;
        case 20:Shot(TEXT("visual-button-operation"));Click(TEXT("explore:step:3"));VisualWait=6;break;
        case 21:Click(TEXT("explore:station:135"));break;
        case 22:Shot(TEXT("visual-other-station"));Click(TEXT("explore:step:3"));VisualWait=6;break;
        case 23:Shot(TEXT("visual-main-after-inspect"));UE_LOG(LogTemp,Display,TEXT("Visual native QA complete"));FPlatformMisc::RequestExit(false);break;
    }
}
