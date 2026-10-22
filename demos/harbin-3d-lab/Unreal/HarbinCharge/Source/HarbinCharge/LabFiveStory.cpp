#include "LabWorld.h"
#include "LabInterface.h"
#include "LabStationInterior.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace {
float Ease(float U){U=FMath::Clamp(U,0.f,1.f);return U*U*(3-2*U);}
float Ramp(float T,float A,float B){return Ease((T-A)/(B-A));}
FLabFivePose Blend(const FLabFivePose&A,const FLabFivePose&B,float U){U=Ease(U);FLabFivePose P;P.Focus=FMath::Lerp(A.Focus,B.Focus,U);P.Distance=FMath::Exp(FMath::Lerp(FMath::Loge(A.Distance),FMath::Loge(B.Distance),U));P.Yaw=A.Yaw+FMath::FindDeltaAngleDegrees(A.Yaw,B.Yaw)*U;P.Pitch=FMath::Lerp(A.Pitch,B.Pitch,U);return P;}
TArray<float> Cues(int S){if(S==0)return {3,15,25};if(S==1)return {9,23,35};if(S==2)return {12,28,40};if(S==3)return {12,23,35,43,50,55,60};return {6,14,21,28,38,44,49,53,60};}
TArray<TSharedPtr<FJsonValue>> VectorJSON(FVector V){return {MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)};}
}

FLabFivePose ALabWorld::FitFive(const TArray<FVector>& Points,float Y,float P)const{
    FLabFivePose R;R.Yaw=Y;R.Pitch=P;if(Points.IsEmpty())return R;
    FBox B(ForceInit);for(auto V:Points)B+=V;R.Focus=B.GetCenter();
    int W=1280,H=720;if(auto*PC=GetWorld()->GetFirstPlayerController())PC->GetViewportSize(W,H);
    const float Aspect=float(FMath::Max(W,1))/FMath::Max(H,1),TanH=FMath::Tan(FMath::DegreesToRadians(Camera?Camera->FieldOfView*.5f:21.f)),TanV=TanH/Aspect;
    const FVector Back(FMath::Cos(FMath::DegreesToRadians(P))*FMath::Cos(FMath::DegreesToRadians(Y)),FMath::Cos(FMath::DegreesToRadians(P))*FMath::Sin(FMath::DegreesToRadians(Y)),FMath::Sin(FMath::DegreesToRadians(P)));
    const auto Rot=(-Back).Rotation();const FVector Right=Rot.RotateVector(FVector::RightVector),Up=Rot.RotateVector(FVector::UpVector);
    R.Distance=5000;for(auto V:Points){auto D=V-R.Focus;R.Distance=FMath::Max(R.Distance,float(FVector::DotProduct(D,Back)+FMath::Max(FMath::Abs(FVector::DotProduct(D,Right))/(TanH*.84f),FMath::Abs(FVector::DotProduct(D,Up))/(TanV*.78f))));}
    R.Distance*=1.10f;return R;
}

void ALabWorld::LoadFiveStory(){
    if(!Moscow||PlanningCells.IsEmpty())return;
    for(const TCHAR*K:{TEXT("LabLegacyUI"),TEXT("LabPlanningQA"),TEXT("LabChainQA"),TEXT("LabEnergyQA"),TEXT("LabBilingualQA"),TEXT("LabMoscowQA"),TEXT("LabOperations")})if(FParse::Param(FCommandLine::Get(),K))return;
    FString Text;if(!FFileHelper::LoadFileToString(Text,*(DataDir/TEXT("five_step_story.json")))||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),FiveStory)||!FiveStory){UE_LOG(LogTemp,Error,TEXT("Five-step story data missing"));return;}
    FiveSource=FiveStory->GetIntegerField(TEXT("source_cell"));FiveHero=FiveStory->GetIntegerField(TEXT("hero_station"));FiveRegion=FiveStory->GetIntegerField(TEXT("region"));
    if(!PlanningCells.IsValidIndex(FiveSource)||!ChainStations.IsValidIndex(FiveHero))return;
    auto Read=[&](const TCHAR*K,TArray<int32>&A){for(auto V:FiveStory->GetArrayField(K))A.Add(V->AsNumber());};Read(TEXT("candidate_choices"),FiveChoices);Read(TEXT("candidate_background"),FiveBackground);Read(TEXT("focus_edges"),FiveEdges);Read(TEXT("source_edges"),FiveSourceEdges);
    if(PlanningHidden.IsEmpty())PlanningAction(TEXT("planning:open"));
    PlanningView=false;PlanningRunning=false;ChainGuide=false;Playing=false;TrafficVisible=false;GridVisible=false;BoundariesVisible=false;SelectionKind=TEXT("overview");Region=Cell=-1;
    FiveMode=true;FiveMarkers=Instances(TEXT("Five_Candidate_Markers"),FLinearColor(.26,.78,.84));FiveParticles=Instances(TEXT("Five_Demand_Particles"),FLinearColor(.95,.67,.25));FiveLinks=Instances(TEXT("Five_Service_Links"),FLinearColor(.18,.43,.48));
    FiveParticles->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    TInlineComponentArray<UStaticMeshComponent*> Backdrops;GetComponents(Backdrops);for(auto*M:Backdrops)if(M->GetName()==TEXT("Base"))M->SetWorldScale3D(M->GetComponentScale()*4);
    for(auto*M:{FiveMarkers,FiveParticles,FiveLinks})M->SetCastShadow(false);
    for(int R=0;R<PlanningRegions.Num();++R){const FLinearColor Colors[]={FLinearColor(.08,.46,.40),FLinearColor(.15,.30,.53),FLinearColor(.42,.25,.52),FLinearColor(.52,.38,.12),FLinearColor(.52,.20,.22),FLinearColor(.18,.21,.24)};auto*M=Instances(FString::Printf(TEXT("Five_Membership_%d"),R),Colors[R%6]);M->SetCastShadow(false);FiveMembership.Add(M);}
    for(auto&C:PlanningCells)FiveMembership[C.Region]->AddInstance(FTransform(FRotator::ZeroRotator,C.Position-FVector(0,0,300),FVector::ZeroVector));
    TArray<FVector> All,Local,Reach;for(auto&C:PlanningCells){All.Add(C.Position);if(C.Region==FiveRegion)Local.Add(C.Position);}
    Reach.Add(PlanningCells[FiveSource].Position);for(auto I:FiveChoices)Reach.Add(ChainCandidates[I].Position);
    FiveCity=FitFive(All,90,64);FiveDistrict=FitFive(Local,83,58);FiveReachPose=FitFive(Reach,76,55);FiveDistrict.Focus=FMath::Lerp(FiveDistrict.Focus,PlanningCells[FiveSource].Position,.60f);FiveDistrict.Distance=FMath::Min(FiveDistrict.Distance,FiveCity.Distance*.48f);
    Focus=RenderFocus=FiveCity.Focus;Distance=RenderDistance=FiveCity.Distance;Yaw=RenderYaw=90;Pitch=RenderPitch=64;CameraMoving=false;FiveRunning=false;FiveTime=0;
    TickFive(0);FiveRunning=true;UE_LOG(LogTemp,Display,TEXT("Five-step native mode ready: source=%d hero=%s"),PlanningCells[FiveSource].Id,*ChainStations[FiveHero].Label);
    if(!FParse::Param(FCommandLine::Get(),TEXT("LabFiveLegacy"))&&!FParse::Param(FCommandLine::Get(),TEXT("LabFiveQA")))LoadExplore();
}

void ALabWorld::PlayFive(int32 S){
    if(!FiveMode||S<0||S>4)return;
    FiveFrom.Focus=RenderFocus;FiveFrom.Distance=RenderDistance;FiveFrom.Yaw=RenderYaw;FiveFrom.Pitch=RenderPitch;
    FiveStep=S;FiveTime=0;FiveApproach=0;FiveDuration=FiveStory->GetArrayField(TEXT("durations"))[S]->AsNumber();FiveRunning=true;FiveLastHeat=-1;FiveLastMembership=-1;FiveFrames=0;FiveFrameMax=FiveFrameSum=0;
    Playing=false;CameraMoving=false;InteriorFollowVehicle=false;LastAction=FString::Printf(TEXT("five:%d"),S);
    if(S<3){StationInterior=false;if(InteriorActor)InteriorActor->SetActorHiddenInGame(true);}
    else if(S==3){if(FivePrepared){StationInterior=true;SetMinute(0);InteriorActor->SetEquipmentReveal(0);InteriorActor->SetActorHiddenInGame(true);}FiveEquipment=0;}
    else{PrepareFiveInterior();if(FivePrepared){InteriorActor->SetActorHiddenInGame(false);InteriorActor->SetEquipmentReveal(ChainStations[FiveHero].Units);FiveEquipment=ChainStations[FiveHero].Units;SetMinute(FiveStory->GetObjectField(TEXT("operation"))->GetNumberField(TEXT("arrival"))-.25);}}
    UE_LOG(LogTemp,Display,TEXT("Five native play step %d"),S);
}

void ALabWorld::PrepareFiveInterior(){
    if(FivePrepared){StationInterior=true;return;}
    Selected=ChainStations[FiveHero].Id;Plan=TEXT("peak_fixed");Node=TEXT("root");RequestReplay();LoadStationDetail();
    if(!StationDetail)return;
    StationDetail=MakeShared<FJsonObject>(*StationDetail);auto Layout=MakeShared<FJsonObject>(*StationDetail->GetObjectField(TEXT("layout")));Layout->SetBoolField(TEXT("paired_cabinets"),true);Layout->SetBoolField(TEXT("canopy"),false);Layout->SetBoolField(TEXT("visual_story"),VisualStory);StationDetail->SetObjectField(TEXT("layout"),Layout);
    if(!InteriorActor)InteriorActor=GetWorld()->SpawnActor<ALabStationInterior>();
    if(!InteriorActor||!ConfigureInterior())return;StationInterior=true;InteriorCanopy=false;InteriorActor->SetCanopyVisible(false);InteriorActor->SetSelection(FString());SetMinute(0);FivePrepared=true;
}

FLabFivePose ALabWorld::FivePose(float T)const{
    if(FiveStep==0){auto P=FiveCity;P.Distance*=.93f;return Blend(FiveCity,P,Ramp(T,8,23));}
    if(FiveStep==1){auto P=FiveCity;P.Distance*=.93f;return Blend(P,FiveDistrict,Ramp(T,20,34));}
    if(FiveStep==2)return Blend(FiveDistrict,FiveReachPose,Ramp(T,2,19));
    FLabFivePose Whole=FiveReachPose;if(FivePrepared&&InteriorActor){Whole.Focus=InteriorActor->OverviewFocus();Whole.Distance=13000;Whole.Yaw=InteriorActor->GetActorRotation().Yaw-90;Whole.Pitch=54;}
    if(FiveStep==3){auto M=FiveReachPose;M.Distance*=.82f;auto P=Blend(FiveReachPose,M,Ramp(T,0,38));return Blend(P,Whole,Ramp(T,42,59));}
    if(!FivePrepared||!InteriorActor)return Whole;
    const auto O=FiveStory->GetObjectField(TEXT("operation"));const FString Car=O->GetStringField(TEXT("vehicle")),Bay=O->GetStringField(TEXT("bay"));
    FLabFivePose Gate=Whole;Gate.Focus=InteriorActor->EntryFocus();Gate.Distance=6500;Gate.Pitch=43;
    FLabFivePose Queue=Whole;Queue.Focus=InteriorActor->VehicleFocus(Car);Queue.Distance=2300;Queue.Pitch=32;Queue.Yaw+=24;
    FLabFivePose BayPose=Queue;BayPose.Focus=InteriorActor->BayFocus(Bay)+FVector(0,0,-20);BayPose.Distance=2200;BayPose.Pitch=34;BayPose.Yaw=Whole.Yaw+35;
    FLabFivePose Cabinet=Whole;Cabinet.Focus=InteriorActor->ChargerFocus(Bay)+FVector(0,0,-20);Cabinet.Distance=1050;Cabinet.Pitch=17;Cabinet.Yaw=Whole.Yaw-15;
    FLabFivePose Depart=Gate;Depart.Distance=7500;Depart.Pitch=45;
    if(T<8)return Blend(Whole,Gate,T/8);
    if(T<16)return Blend(Gate,Queue,(T-8)/8);
    if(T<25)return Blend(Queue,BayPose,(T-16)/9);
    if(T<34)return Blend(BayPose,Cabinet,(T-25)/9);
    if(T<44)return Cabinet;
    if(T<52)return Blend(Cabinet,Depart,(T-44)/8);
    return Blend(Depart,FiveDistrict,(T-52)/8);
}

FVector ALabWorld::FiveCurve(FVector A,FVector B,float U)const{
    FVector P=FMath::Lerp(A,B,U);P.Z=4000+FMath::Sin(U*PI)*FMath::Min(120000.f,float(FVector::Dist2D(A,B))*.16f);return P;
}

void ALabWorld::TickFive(float Dt){
    if(!FiveMode)return;
    const bool QA=FParse::Param(FCommandLine::Get(),TEXT("LabFiveQA"));
    if(QA&&FiveQAStep<0){FiveQAWait+=Dt;if(FiveQAWait>2){FiveQAStep=0;FParse::Value(FCommandLine::Get(),TEXT("LabFiveQAStart="),FiveQAStep);FiveQAWait=0;ClickFiveInterface(GetWorld(),FiveQAStep);}}
    float QARate=8;FParse::Value(FCommandLine::Get(),TEXT("LabFiveQARate="),QARate);float StepDt=Dt*(QA?FMath::Clamp(QARate,1.f,12.f):1.f);
    if(QA&&FiveQAStep>=0){auto C=Cues(FiveStep);if(FiveQACapturing)StepDt=0;else if(C.IsValidIndex(FiveQACue))StepDt=FMath::Min(StepDt,FMath::Max(0.f,C[FiveQACue]-FiveTime));}
    if(FiveRunning){if(FiveApproach<2)FiveApproach=FMath::Min(2.f,FiveApproach+Dt);else FiveTime=FMath::Min(FiveDuration,FiveTime+StepDt);if(FiveTime>=FiveDuration)FiveRunning=false;}
    const float T=FiveTime;
    if(FiveStep==3&&T>=42){PrepareFiveInterior();if(FivePrepared){InteriorActor->SetActorHiddenInGame(false);FiveEquipment=FMath::Clamp(FMath::FloorToInt((T-49)/1.8f)+1,0,ChainStations[FiveHero].Units);InteriorActor->SetEquipmentReveal(FiveEquipment);}}
    if(FiveStep==4&&FivePrepared){auto O=FiveStory->GetObjectField(TEXT("operation"));
        const float Time[]={0,8,16,22,30,34,42,47,52,60};const float Min[]={float(O->GetNumberField(TEXT("arrival"))-.25),float(O->GetNumberField(TEXT("arrival"))+.05),float(O->GetNumberField(TEXT("enter"))-.1),float(O->GetNumberField(TEXT("start"))+.01),1135.39f,1136.f,1140.f,float(O->GetNumberField(TEXT("end"))+.05),float(O->GetNumberField(TEXT("leave"))+1.1),float(O->GetNumberField(TEXT("leave"))+1.1)};
        int I=0;while(I<8&&T>Time[I+1])++I;SetMinute(FMath::Lerp(Min[I],Min[I+1],Ease((T-Time[I])/(Time[I+1]-Time[I]))));
    }
    const float Near=FiveStep==3?1-Ramp(T,42,50):FiveStep==4?Ramp(T,54,60):1;
    const float Growth=(FiveStep==0?Ramp(T,1,15):1)*Near;
    if(FMath::Abs(Growth-FiveLastHeat)>.0001f){FiveLastHeat=Growth;for(const auto&C:PlanningCells){const float Local=FiveStep==0?Ramp(T,1+C.Heat*4,10+C.Heat*5):1;const float G=Growth*Local,H=(4+90*C.Heat)*G;
        PlanningHeat[C.Bucket]->UpdateInstanceTransform(C.Instance,FTransform(FRotator::ZeroRotator,C.Position+FVector(0,0,H*50),FVector((FiveStep>0?245.f:330.f)*G,(FiveStep>0?245.f:330.f)*G,H)),false,false,true);}for(auto*M:PlanningHeat){M->SetVisibility(Growth>.001);M->MarkRenderStateDirty();}}
    const float Membership=(FiveStep==1?Ramp(T,8,25):FiveStep>1?1:0)*Near;
    if(FMath::Abs(Membership-FiveLastMembership)>.0001f){FiveLastMembership=Membership;TArray<int>Indices;Indices.Init(0,PlanningRegions.Num());for(const auto&C:PlanningCells){float R=Membership;if(FiveStep==1)R=Ramp(T,8+C.Rank*9,14+C.Rank*12);R*=Near;FiveMembership[C.Region]->UpdateInstanceTransform(Indices[C.Region]++,FTransform(FRotator::ZeroRotator,C.Position-FVector(0,0,100),FVector(460*R,460*R,.8f)),false,false,true);}for(auto*M:FiveMembership)M->MarkRenderStateDirty();}
    int Marker=0,Link=0,Particle=0;FiveGathered.Reset();
    auto Put=[](UInstancedStaticMeshComponent*M,int&I,FVector P,FVector Size,FRotator R=FRotator::ZeroRotator){auto X=FTransform(R,P,Size);if(I<M->GetInstanceCount())M->UpdateInstanceTransform(I,X,false,false,true);else M->AddInstance(X);++I;};
    auto Beam=[&](FVector A,FVector B,float Width){auto D=B-A;Put(FiveLinks,Link,(A+B)*.5f,FVector(D.Size()/100,Width,Width),D.Rotation());};
    if(FiveStep>=2&&Near>.01f){
        const float Reveal=FiveStep==2?Ramp(T,3,14):1;
        for(int N=0;N<FiveBackground.Num();++N){const auto&C=ChainCandidates[FiveBackground[N]];Put(FiveMarkers,Marker,C.Position+FVector(0,0,7000),FVector(55,55,120)*Reveal*Near);}
        for(int N=0;N<FiveChoices.Num();++N){const auto&C=ChainCandidates[FiveChoices[N]];const bool Chosen=C.Station>=0;const float Fade=FiveStep==3&&!Chosen?1-Ramp(T,8,23):1;const float R=Reveal*Fade*Near;Put(FiveMarkers,Marker,C.Position+FVector(0,0,13000),FVector(115,115,250)*R);
            if(FiveStep==2){const auto A=PlanningCells[FiveSource].Position;for(int J=0;J<30;++J){float U=J/30.f;if(U>Reveal)break;Beam(FiveCurve(A,C.Position,U),FiveCurve(A,C.Position,U+.015f),8*R);}}
        }
        if(FiveStep==3){TMap<int32,double> Gathered;for(int N=0;N<FiveEdges.Num();++N){const auto&E=ChainAllocation[FiveEdges[N]];const bool Source=FiveSourceEdges.Contains(FiveEdges[N]);const float R=Ramp(T,Source?7:20+(N%7),Source?13:29+(N%7))*(1-Ramp(T,41,49));if(R<=0)continue;
            const FVector A=PlanningCells[E.Cell].Position,B=ChainStations[E.Dest].Position;const float Width=FMath::Clamp(float(FMath::Sqrt(E.Amount))*.8f,4.f,19.f)*R;
            for(int J=0;J<18;++J){const float U=J/18.f;if(U>R)break;Beam(FiveCurve(A,B,U),FiveCurve(A,B,FMath::Min(R,U+1/18.f)),Width*1.8f);}
            for(int J=0;J<5;++J){const float U=FMath::Fmod((T-(Source?7.f:20.f))*.17f+J/5.f+N*.071f,1.f);if(U<0||U>R)continue;Put(FiveParticles,Particle,FiveCurve(A,B,U),FVector(Width*6,Width*6,Width*6));}
            // Accumulation columns build at the same allocated destination.
            Gathered.FindOrAdd(E.Dest)+=E.Amount*Ramp(T,Source?9:22+(N%7),Source?20:40);
        }FiveGathered=Gathered;for(auto Pair:Gathered){const float H=Pair.Value*.25f*Near;Put(FiveMarkers,Marker,ChainStations[Pair.Key].Position+FVector(0,0,2000+H*50),FVector(160,160,H));}}
    }
    for(auto Pair:{TPair<UInstancedStaticMeshComponent*,int>(FiveMarkers,Marker),{FiveLinks,Link},{FiveParticles,Particle}}){for(int I=Pair.Value;I<Pair.Key->GetInstanceCount();++I)Pair.Key->UpdateInstanceTransform(I,FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector),false,false,true);Pair.Key->MarkRenderStateDirty();}
    if(Cars)Cars->SetVisibility(false);if(ChainCapacityMesh)ChainCapacityMesh->SetVisibility(false);for(auto&P:PlanningHidden)if(IsValid(P.Key))P.Key->SetVisibility(false);
    auto Pose=FivePose(T);if(FiveApproach<2)Pose=Blend(FiveFrom,FivePose(0),FiveApproach/2);
    Focus=RenderFocus=Pose.Focus;Distance=RenderDistance=Pose.Distance;Yaw=RenderYaw=Pose.Yaw;Pitch=RenderPitch=Pose.Pitch;CameraMoving=false;UpdateCamera();
    if(FiveRunning&&Dt>0){FiveFrames++;FiveFrameSum+=Dt;FiveFrameMax=FMath::Max(FiveFrameMax,double(Dt));}
    if(QA&&FiveQAStep>=0){auto C=Cues(FiveStep);if(C.IsValidIndex(FiveQACue)&&FiveTime>=C[FiveQACue]&&FiveApproach>=2){
        if(!FiveQACapturing){FiveQACapturing=true;FiveQAWait=.6f;}else{FiveQAWait-=Dt;if(FiveQAWait<=0){SaveStationEvidence(FString::Printf(TEXT("five-%d-%d-%02d"),FiveQAStep,FiveStep,FiveQACue));FiveQACue++;FiveQACapturing=false;FiveQAWait=-.5f;}}
    }else if(FiveQACue>=C.Num()){FiveQAWait+=Dt;if(FiveQAWait>1){if(FiveQAStep==4){SaveStationEvidence(TEXT("five-hold"));FiveQAStep=5;FiveQAWait=-1;}else if(FiveQAStep==5){ClickFiveInterface(GetWorld(),3);FiveQAStep=6;FiveQACue=0;FiveQAWait=0;}else if(FiveQAStep==6){ClickFiveInterface(GetWorld(),0);FiveQAStep=7;FiveQACue=0;FiveQAWait=0;}else if(FiveQAStep==7){UE_LOG(LogTemp,Display,TEXT("Five native QA complete"));FGenericPlatformMisc::RequestExit(false);FiveQAStep=8;}else{FiveQAStep++;FiveQACue=0;FiveQAWait=0;ClickFiveInterface(GetWorld(),FiveQAStep);}}}}
}

TSharedPtr<FJsonObject> ALabWorld::FiveEvidence()const{
    auto J=MakeShared<FJsonObject>();J->SetNumberField(TEXT("step"),FiveStep);J->SetNumberField(TEXT("seconds"),FiveTime);J->SetNumberField(TEXT("duration"),FiveDuration);J->SetBoolField(TEXT("running"),FiveRunning);J->SetNumberField(TEXT("approach"),FiveApproach);
    J->SetNumberField(TEXT("hero_gathered_kwh"),FiveGathered.FindRef(FiveHero));
    J->SetNumberField(TEXT("source_taz"),PlanningCells[FiveSource].Id);J->SetStringField(TEXT("station"),ChainStations[FiveHero].Id);J->SetNumberField(TEXT("units"),ChainStations[FiveHero].Units);J->SetNumberField(TEXT("ports"),ChainStations[FiveHero].Ports);J->SetNumberField(TEXT("visible_equipment"),InteriorActor?InteriorActor->EquipmentVisible():0);J->SetObjectField(TEXT("operation"),FiveStory->GetObjectField(TEXT("operation")));
    J->SetStringField(TEXT("reach_rule"),FiveStory->GetStringField(TEXT("reach_rule")));J->SetNumberField(TEXT("choices"),FiveChoices.Num());J->SetNumberField(TEXT("allocation_edges"),FiveEdges.Num());J->SetNumberField(TEXT("frame_mean_s"),FiveFrameSum/FMath::Max(1,FiveFrames));J->SetNumberField(TEXT("frame_max_s"),FiveFrameMax);
    for(auto Pair:{TPair<FString,UInstancedStaticMeshComponent*>(TEXT("particles"),FiveParticles),{TEXT("links"),FiveLinks},{TEXT("markers"),FiveMarkers}}){TArray<TSharedPtr<FJsonValue>> Samples;int N=0;for(int I=0;I<Pair.Value->GetInstanceCount();++I){FTransform T;Pair.Value->GetInstanceTransform(I,T,true);if(T.GetScale3D().IsNearlyZero())continue;N++;if(Samples.Num()<12){auto O=MakeShared<FJsonObject>();O->SetArrayField(TEXT("position"),VectorJSON(T.GetLocation()));O->SetArrayField(TEXT("scale"),VectorJSON(T.GetScale3D()));Samples.Add(MakeShared<FJsonValueObject>(O));}}J->SetNumberField(Pair.Key+TEXT("_count"),N);J->SetArrayField(Pair.Key+TEXT("_samples"),Samples);}
    if(InteriorActor&&FivePrepared){J->SetObjectField(TEXT("equipment_scene"),InteriorActor->EquipmentEvidence());const auto O=FiveStory->GetObjectField(TEXT("operation"));J->SetArrayField(TEXT("hero_vehicle_world"),VectorJSON(InteriorActor->VehicleFocus(O->GetStringField(TEXT("vehicle")))));J->SetStringField(TEXT("hero_state"),InteriorVehicleState(O->GetStringField(TEXT("vehicle"))));}
    return J;
}
